from __future__ import annotations
from dataclasses import dataclass
import struct
import numpy as np

TEXDICT=0x16; TEXTURE_NATIVE=0x15; STRUCT=1; EXTENSION=3
PAL8=0x2000; PAL4=0x4000; EXT_AUTOMIPMAP=0x1000; EXT_MIPMAP=0x8000
FORMAT_MASK=0x0f00
DXT={0x31545844:'DXT1',0x33545844:'DXT3',0x35545844:'DXT5'}
# Direct3D 9 D3DFORMAT values encountered in PC GTA TXDs.
D3DFMT={20:'R8G8B8',21:'A8R8G8B8',22:'X8R8G8B8',23:'R5G6B5',24:'X1R5G5B5',25:'A1R5G5B5',26:'A4R4G4B4',28:'A8',50:'L8',51:'A8L8'}

class TXDError(ValueError): pass
@dataclass(frozen=True)
class Chunk:
    type:int; data:bytes; version:int; children:tuple['Chunk',...]
@dataclass
class Texture:
    name:str; mask:str; width:int; height:int; depth:int; levels:list[np.ndarray]
    platform:int; filter_addressing:int; raster_format:int; d3d_format:int
    compression:int; alpha:bool; cube:bool
    @property
    def rgba(self): return self.levels[0]
@dataclass
class TextureDictionary:
    textures:list[Texture]; device_id:int; version:int

def _chunks(data:bytes, start=0, end=None):
    end=len(data) if end is None else end; p=start; out=[]
    while p<end:
        if data[p:end].count(0) == end-p: break
        if end-p<12: raise TXDError('truncated RenderWare chunk header')
        typ,size,ver=struct.unpack_from('<III',data,p); p+=12
        if size > end-p: raise TXDError(f'chunk {typ:#x} exceeds parent')
        payload=data[p:p+size]; p+=size
        children=()
        if typ in (TEXDICT,TEXTURE_NATIVE,EXTENSION):
            try: children=tuple(_chunks(payload))
            except TXDError:
                if typ != EXTENSION: raise
        out.append(Chunk(typ,payload,ver,children))
    return out

def _first(chunks, typ): return next((x for x in chunks if x.type==typ),None)
def _cstring(b): return b.split(b'\0',1)[0].decode('latin-1','replace').lower()
def _ceil4(x): return (x+3)//4

def _rgb565(c):
    c=np.asarray(c,dtype=np.uint16)
    r=((c>>11)&31).astype(np.uint8); g=((c>>5)&63).astype(np.uint8); b=(c&31).astype(np.uint8)
    return np.stack(((r<<3)|(r>>2),(g<<2)|(g>>4),(b<<3)|(b>>2)),axis=-1)
def _dxt_color(block, mode):
    c0,c1=struct.unpack_from('<HH',block,0)
    ep=np.asarray(_rgb565(np.array([c0,c1],np.uint16)),dtype=np.uint16)
    p=np.empty((4,3),np.uint16); p[0]=ep[0]; p[1]=ep[1]
    if mode==1 and c0<=c1:
        p[2]=(ep[0]+ep[1])//2; p[3]=0
    else:
        p[2]=(2*ep[0]+ep[1])//3; p[3]=(ep[0]+2*ep[1])//3
    idx=int.from_bytes(block[4:8],'little'); ids=np.asarray([(idx>>(2*i))&3 for i in range(16)],np.intp)
    return p[ids], ids

def decode_dxt1(data:bytes,width:int,height:int)->np.ndarray:
    need=_ceil4(width)*_ceil4(height)*8
    if len(data)<need: raise TXDError('truncated DXT1 payload')
    out=np.empty((height,width,4),np.uint8); off=0
    for y in range(0,height,4):
      for x in range(0,width,4):
        rgb,ids=_dxt_color(data[off:off+8],1); a=np.where(ids==3,0,255).astype(np.uint8); px=np.column_stack((rgb,a)).reshape(4,4,4)
        out[y:y+min(4,height-y),x:x+min(4,width-x)]=px[:min(4,height-y),:min(4,width-x)];off+=8
    return out

def decode_dxt3(data:bytes,width:int,height:int)->np.ndarray:
    need=_ceil4(width)*_ceil4(height)*16
    if len(data)<need: raise TXDError('truncated DXT3 payload')
    out=np.empty((height,width,4),np.uint8);off=0
    for y in range(0,height,4):
      for x in range(0,width,4):
        b=data[off:off+16]; rgb,_=_dxt_color(b[8:],0); ab=int.from_bytes(b[:8],'little'); a=np.asarray([(ab>>(4*i)&15)*17 for i in range(16)],np.uint8); px=np.column_stack((rgb,a)).reshape(4,4,4);out[y:y+min(4,height-y),x:x+min(4,width-x)]=px[:min(4,height-y),:min(4,width-x)];off+=16
    return out

def decode_dxt5(data:bytes,width:int,height:int)->np.ndarray:
    need=_ceil4(width)*_ceil4(height)*16
    if len(data)<need: raise TXDError('truncated DXT5 payload')
    out=np.empty((height,width,4),np.uint8);off=0
    for y in range(0,height,4):
      for x in range(0,width,4):
        b=data[off:off+16]; a0,a1=b[0],b[1]; ap=np.empty(8,np.uint8);ap[:2]=(a0,a1)
        if a0>a1:
            ap[2:]=[((7-i)*a0+i*a1)//7 for i in range(1,7)]
        else:
            ap[2:6]=[((5-i)*a0+i*a1)//5 for i in range(1,5)];ap[6:]=(0,255)
        bits=int.from_bytes(b[2:8],'little'); ai=np.asarray([(bits>>(3*i))&7 for i in range(16)],np.intp); rgb,_=_dxt_color(b[8:],0); px=np.column_stack((rgb,ap[ai])).reshape(4,4,4);out[y:y+min(4,height-y),x:x+min(4,width-x)]=px[:min(4,height-y),:min(4,width-x)];off+=16
    return out

def _unpack(data,w,h,fmt,alpha=True):
    n=w*h
    if fmt==0x0100: # A1R5G5B5, little-endian
        if len(data)<n*2: raise TXDError('truncated 1555 payload')
        q=np.frombuffer(data,dtype='<u2',count=n).reshape(h,w); return np.stack((((q>>10)&31)*255//31,((q>>5)&31)*255//31,(q&31)*255//31,np.where((q>>15)&1,255,0) if alpha else np.full((h,w),255)),2).astype(np.uint8)
    if fmt==0x0A00: # X1R5G5B5 / 555, unused high bit
        if len(data)<n*2: raise TXDError('truncated 555 payload')
        q=np.frombuffer(data,dtype='<u2',count=n).reshape(h,w); return np.stack((((q>>10)&31)*255//31,((q>>5)&31)*255//31,(q&31)*255//31,np.full((h,w),255)),2).astype(np.uint8)
    if fmt==0x0200:
        if len(data)<n*2: raise TXDError('truncated 565 payload')
        q=np.frombuffer(data,dtype='<u2',count=n).reshape(h,w); return np.stack((((q>>11)&31)*255//31,((q>>5)&63)*255//63,(q&31)*255//31,np.full((h,w),255)),2).astype(np.uint8)
    if fmt==0x0300:
        if len(data)<n*2: raise TXDError('truncated 4444 payload')
        q=np.frombuffer(data,dtype='<u2',count=n).reshape(h,w); return np.stack((((q>>12)&15)*17,((q>>8)&15)*17,((q>>4)&15)*17,(q&15)*17),2).astype(np.uint8)
    if fmt==0x0400:
        if len(data)<n: raise TXDError('truncated LUM8 payload')
        q=np.frombuffer(data,dtype=np.uint8,count=n).reshape(h,w); return np.stack((q,q,q,np.full((h,w),255,np.uint8)),2)
    if fmt in (0x0500,0x0600):
        ch=4 if fmt==0x0500 else 3
        if len(data)<n*ch: raise TXDError('truncated 888x payload')
        q=np.frombuffer(data,dtype=np.uint8,count=n*ch).reshape(h,w,ch)
        if ch==4: rgb=q[...,2::-1]; a=q[...,3] if alpha else np.full((h,w),255,np.uint8)
        else: rgb=q[...,2::-1]; a=np.full((h,w),255,np.uint8)
        return np.concatenate((rgb,a[...,None]),2)
    raise TXDError(f'unsupported raster format {fmt:#x}')

def _decode_level(raw,w,h,fmt,d3d,compression,palette,alpha):
    four=DXT.get(d3d)
    if four=='DXT1' or compression==1:return decode_dxt1(raw,w,h)
    if four=='DXT3' or compression==3:return decode_dxt3(raw,w,h)
    if four=='DXT5' or compression==5:return decode_dxt5(raw,w,h)
    if fmt & PAL8:
        if len(palette)<1024 or len(raw)<w*h: raise TXDError('truncated PAL8 data')
        pal=np.frombuffer(palette[:1024],dtype=np.uint8).reshape(256,4); ix=np.frombuffer(raw,dtype=np.uint8,count=w*h).reshape(h,w); return pal[ix]
    if fmt & PAL4:
        if len(palette)<64 or len(raw)<(w*h+1)//2: raise TXDError('truncated PAL4 data')
        pal=np.frombuffer(palette[:64],dtype=np.uint8).reshape(16,4); b=np.frombuffer(raw,dtype=np.uint8,count=(w*h+1)//2); ix=np.empty(w*h,np.uint8); ix[0::2]=b&15;ix[1::2]=b>>4;return pal[ix[:w*h]].reshape(h,w,4)
    return _unpack(raw,w,h,fmt & FORMAT_MASK,alpha)

def _native(chunk:Chunk)->Texture:
    st=_first(chunk.children,STRUCT)
    if st is None: raise TXDError('Texture Native has no Struct')
    b=st.data
    if len(b)<88: raise TXDError(f'Texture Native Struct too short: {len(b)}')
    platform,fa=struct.unpack_from('<II',b,0); name=_cstring(b[8:40]); mask=_cstring(b[40:72]); rf,d3d=struct.unpack_from('<II',b,72);w,h,depth,levels,rtype,flags=struct.unpack_from('<HHBBBB',b,80)
    if platform not in (8,9): raise TXDError(f'unsupported PC platform {platform}')
    if w<=0 or h<=0 or levels<=0: raise TXDError('invalid texture dimensions or mip count')
    p=88; palette=b''
    if rf & PAL8: palette=b[p:p+1024];p+=1024
    elif rf & PAL4: palette=b[p:p+64];p+=64
    out=[]; cw,ch=w,h
    # D3D8 stores hasAlpha in the second u32 and the final byte is the
    # compression selector; D3D9 stores D3DFORMAT there and packs alpha/cube
    # in the final flags byte.
    alpha = bool(d3d) if platform == 8 else bool(flags & 1)
    compression=flags if platform==8 else 0
    dxt=DXT.get(d3d)
    for level in range(levels):
        if p+4>len(b): raise TXDError('missing mip size prefix')
        size,=struct.unpack_from('<I',b,p);p+=4
        if p+size>len(b): raise TXDError('truncated mip payload')
        raw=b[p:p+size];p+=size
        # Cube levels commonly contain six faces. Decode the first face, which
        # is the 2D texture used by the GTA material path.
        expected=(_ceil4(cw)*_ceil4(ch)*(8 if dxt=='DXT1' else 16)) if dxt else None
        if expected and size>=expected*6: raw=raw[:expected]
        out.append(_decode_level(raw,cw,ch,rf,d3d,compression,palette,alpha or rf in (0x0100,0x0300)))
        cw=max(1,cw//2);ch=max(1,ch//2)
    return Texture(name,mask,w,h,depth,out,platform,fa,rf,d3d,compression,alpha,bool(flags&2) if platform==9 else bool(rtype & 2))

def parse_txd(data:bytes)->TextureDictionary:
    roots=_chunks(bytes(data)); root=next((x for x in roots if x.type==TEXDICT),None)
    if root is None: raise TXDError('not a Texture Dictionary (0x16)')
    st=_first(root.children,STRUCT)
    if st is None or len(st.data)<4: raise TXDError('Texture Dictionary has no count Struct')
    if len(st.data)>=4:
        count,device=struct.unpack_from('<HH',st.data,0)
    else: count,device=struct.unpack_from('<I',st.data,0),0
    natives=[x for x in root.children if x.type==TEXTURE_NATIVE]
    if count and len(natives)<count: raise TXDError(f'TXD declares {count} textures, found {len(natives)}')
    return TextureDictionary([_native(x) for x in natives[:count or None]],device,root.version)

def decode_txd(data:bytes)->TextureDictionary: return parse_txd(data)
