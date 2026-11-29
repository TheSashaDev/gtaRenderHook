"""DX10 DDS reader/writer for BC4, BC5 and BC7."""
from __future__ import annotations
import struct
from dataclasses import dataclass
DXGI={'BC4_UNORM':80,'BC5_UNORM':83,'BC7_UNORM':98,'BC7_UNORM_SRGB':99,'RGBA8_UNORM':28,'RGBA8_UNORM_SRGB':29}
BYTES={'BC4_UNORM':8,'BC5_UNORM':16,'BC7_UNORM':16,'BC7_UNORM_SRGB':16,'RGBA8_UNORM':4,'RGBA8_UNORM_SRGB':4}
@dataclass
class DDS:
 width:int;height:int;fmt:str;mips:list[bytes]

def _mip_count(w,h):
 n=1
 while w>1 or h>1:w=max(1,w//2);h=max(1,h//2);n+=1
 return n

def write_dds(path,width,height,fmt,mips):
 if fmt not in DXGI: raise ValueError(fmt)
 # DDS_HEADER: size, flags, height,width,pitch/linear,depth,mipmapcount,reserved[11],pixel format(8 dwords),caps[5]
 if width <= 0 or height <= 0 or not mips: raise ValueError('invalid DDS dimensions/mip list')
 count=len(mips); linear=max(1,((width+3)//4)*((height+3)//4)*BYTES[fmt]) if fmt.startswith('BC') else width*height*4
 # Every level has a format-defined payload size; reject accidental short/long blocks.
 tw,th=width,height
 for level,payload in enumerate(mips):
  expected=((tw+3)//4)*((th+3)//4)*BYTES[fmt] if fmt.startswith('BC') else tw*th*4
  if len(payload)!=expected: raise ValueError(f'mip {level}: expected {expected} bytes, got {len(payload)}')
  tw,th=max(1,tw//2),max(1,th//2)
 pf=struct.pack('<8I',32,4,0x30315844,0,0,0,0,0) # DDPF_FOURCC, DX10
 header=struct.pack('<7I',124,0x1|0x2|0x4|0x1000|((0x80000 if fmt.startswith('BC') else 0x8))|(0x20000 if count>1 else 0x0),height,width,linear,0,count)+struct.pack('<11I',*([0]*11))+pf+struct.pack('<5I',0x1000|(0x400000 if count>1 else 0)|(0x8 if count>1 else 0),0,0,0,0)
 dx10=struct.pack('<5I',DXGI[fmt],3,0,1,0)
 with open(path,'wb') as f:f.write(b'DDS '+header+dx10+b''.join(mips))

def read_dds(path):
 with open(path,'rb') as f:d=f.read()
 if d[:4]!=b'DDS ' or len(d)<148:raise ValueError('not DX10 DDS')
 h=struct.unpack_from('<31I',d,4); height,width,mips=h[2],h[3],h[6] or 1; fourcc=struct.unpack_from('<I',d,84)[0]
 if fourcc!=0x30315844:raise ValueError('DDS DX10 extension required')
 dxgi,dim,misc,array,misc2=struct.unpack_from('<5I',d,128); rev={v:k for k,v in DXGI.items()}
 if dim != 3 or array != 1 or misc != 0: raise ValueError('only a non-array 2D DX10 DDS is supported')
 if dxgi not in rev:raise ValueError('unsupported DXGI format '+str(dxgi))
 fmt=rev[dxgi]; pos=148; data=[];w,hv=width,height
 for _ in range(mips):
  n=((w+3)//4)*((hv+3)//4)*BYTES[fmt] if fmt.startswith('BC') else w*hv*4
  if n < 0 or pos+n > len(d): raise ValueError('truncated DDS mip payload')
  data.append(d[pos:pos+n]);pos+=n;w=max(1,w//2);hv=max(1,hv//2)
 return DDS(width,height,fmt,data)
