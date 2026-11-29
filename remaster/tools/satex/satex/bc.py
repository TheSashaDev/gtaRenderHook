"""Small deterministic numpy BC4/BC5 and BC7 mode-6 codecs.

BC7 mode 6 is intentionally a reference-quality fallback; use an external
production encoder where available.
"""
from __future__ import annotations
import numpy as np

def _interp(num, den): return (num + den//2)//den

def _palette(a,b):
    a,b=int(a),int(b)
    if a>b: return np.array([a,b,_interp(6*a+b,7),_interp(5*a+2*b,7),_interp(4*a+3*b,7),_interp(3*a+4*b,7),_interp(2*a+5*b,7),_interp(a+6*b,7)],dtype=np.uint8)
    return np.array([a,b,_interp(4*a+b,5),_interp(3*a+2*b,5),_interp(2*a+3*b,5),_interp(a+4*b,5),0,255],dtype=np.uint8)

def encode_bc4(img: np.ndarray) -> bytes:
    x=np.asarray(img); x=np.clip(np.rint(x*255 if x.dtype.kind=='f' and x.max()<=1.0 else x),0,255).astype(np.uint8)
    h,w=x.shape[:2]; out=bytearray()
    for y in range(0,h,4):
      for xx in range(0,w,4):
        block=np.pad(x[y:min(y+4,h),xx:min(xx+4,w)],((0,4-min(4,h-y)),(0,4-min(4,w-xx))),mode='edge').reshape(-1)
        lo,hi=int(block.min()),int(block.max()); a,b=(hi,lo) if hi!=lo else (lo,lo)
        pal=_palette(a,b); idx=np.argmin(abs(block[:,None].astype(int)-pal[None,:].astype(int)),axis=1)
        bits=sum(int(v)<<(3*i) for i,v in enumerate(idx))
        out += bytes((a,b)) + bits.to_bytes(6,'little')
    return bytes(out)

def decode_bc4(data: bytes, width:int, height:int) -> np.ndarray:
    if width<0 or height<0 or len(data) < ((width+3)//4)*((height+3)//4)*8: raise ValueError('truncated BC4 data')
    out=np.empty((height,width),np.uint8); off=0
    for y in range(0,height,4):
      for x in range(0,width,4):
        a,b=data[off],data[off+1]; bits=int.from_bytes(data[off+2:off+8],'little'); pal=_palette(a,b)
        vals=np.array([pal[(bits>>(3*i))&7] for i in range(16)],np.uint8).reshape(4,4); out[y:min(y+4,height),x:min(x+4,width)]=vals[:min(4,height-y),:min(4,width-x)]; off+=8
    return out

def encode_bc5(img: np.ndarray) -> bytes:
    a=np.asarray(img)
    if a.ndim!=3 or a.shape[2]<2: raise ValueError('BC5 needs HxWx2')
    return b''.join(encode_bc4(a[:,:,c]) for c in (0,1)) if False else _encode_bc5_blocks(a)

def _encode_bc5_blocks(a):
    h,w=a.shape[:2]; out=bytearray()
    for y in range(0,h,4):
      for x in range(0,w,4):
        for c in (0,1):
          block=a[y:min(y+4,h),x:min(x+4,w),c]
          out += encode_bc4(block)
    return bytes(out)

def decode_bc5(data:bytes,width:int,height:int)->np.ndarray:
    if width<0 or height<0 or len(data) < ((width+3)//4)*((height+3)//4)*16: raise ValueError('truncated BC5 data')
    out=np.empty((height,width,2),np.uint8); off=0
    for y in range(0,height,4):
      for x in range(0,width,4):
        n=min(4,height-y)*min(4,width-x)
        for c in (0,1):
          vals=decode_bc4(data[off:off+8],min(4,width-x),min(4,height-y)); out[y:min(y+4,height),x:min(x+4,width),c]=vals; off+=8
    return out

def _put(v, pos, n): return v << pos

def _quant7(v):
    # Find the p-bit representation with the lowest 8-bit error.
    best=None
    for p in (0,1):
      q=int(np.clip(np.rint((int(v)-p)/2),0,127)); z=(q<<1)|p; e=abs(z-int(v))
      if best is None or e<best[0]: best=(e,q,p)
    return best

def encode_bc7_mode6(img:np.ndarray)->bytes:
    a=np.asarray(img)
    if a.dtype.kind=='f': a=np.clip(np.rint(a*255 if a.max()<=1 else a),0,255).astype(np.uint8)
    a=np.asarray(a,np.uint8); h,w=a.shape[:2]
    if a.ndim==2: a=np.repeat(a[:,:,None],4,2); a[:,:,3]=255
    if a.shape[2]==3: a=np.concatenate([a,np.full((h,w,1),255,np.uint8)],2)
    out=bytearray()
    for y in range(0,h,4):
      for x in range(0,w,4):
        b=np.pad(a[y:min(y+4,h),x:min(x+4,w)],((0,4-min(4,h-y)),(0,4-min(4,w-x)),(0,0)),mode='edge').reshape(16,4)
        # Principal endpoints from extrema along the largest channel range.
        axis=int(np.argmax(np.ptp(b.astype(int),axis=0))); lo=int(np.argmin(b[:,axis])); hi=int(np.argmax(b[:,axis])); e0=b[lo]; e1=b[hi]
        q0=[];q1=[];p0=[];p1=[]
        for c in range(4):
          z=_quant7(e0[c]); q0.append(z[1]);p0.append(z[2]); z=_quant7(e1[c]);q1.append(z[1]);p1.append(z[2])
        # one P bit per endpoint, shared across RGBA channels; choose p minimizing total error.
        def pick(e):
          best=None
          for p in (0,1):
            q=[int(np.clip(np.rint((int(v)-p)/2),0,127)) for v in e]; z=np.array([(u<<1)|p for u in q]); err=np.sum((z-e.astype(int))**2)
            if best is None or err<best[0]: best=(err,q,p,z)
          return best
        z0=pick(e0);z1=pick(e1); q0,q1=z0[1],z1[1]; p0,p1=z0[2],z1[2]
        ep=np.array([[(u<<1)|p0 for u in q0],[(u<<1)|p1 for u in q1]],dtype=int)
        weights=np.array([0,4,9,13,17,21,26,30,34,38,43,47,51,55,60,64])
        pal=np.array([((ep[0]*(64-weights[i])+ep[1]*weights[i]+32)//64) for i in range(16)],dtype=int)
        idx=np.argmin(np.sum((b[:,None,:].astype(int)-pal[None,:,:])**2,axis=2),axis=1)
        bits=1<<6 # unary mode 6
        pos=7
        # Khronos stores each component's endpoint pair contiguously:
        # R0,R1,G0,G1,B0,B1,A0,A1.
        for c in range(4):
            bits|=int(q0[c])<<pos;pos+=7; bits|=int(q1[c])<<pos;pos+=7
        bits|=p0<<pos;pos+=1;bits|=p1<<pos;pos+=1
        bits|=int(idx[0]&7)<<pos;pos+=3
        for i in range(1,16): bits|=int(idx[i]&15)<<pos;pos+=4
        out += bits.to_bytes(16,'little')
    return bytes(out)

def decode_bc7_mode6(data:bytes,width:int,height:int)->np.ndarray:
    if width<0 or height<0 or len(data) < ((width+3)//4)*((height+3)//4)*16: raise ValueError('truncated BC7 data')
    out=np.empty((height,width,4),np.uint8); off=0
    for y in range(0,height,4):
      for x in range(0,width,4):
        bits=int.from_bytes(data[off:off+16],'little');off+=16
        mode=0
        while mode<8 and ((bits>>mode)&1)==0: mode+=1
        if mode!=6: raise ValueError('decoder only supports BC7 mode 6')
        pos=7; q=[]
        for _ in range(8): q.append((bits>>pos)&127);pos+=7
        p0=(bits>>pos)&1;pos+=1;p1=(bits>>pos)&1;pos+=1
        ep=np.array([[(q[2*c]<<1)|p0 for c in range(4)],[(q[2*c+1]<<1)|p1 for c in range(4)]],int)
        idx=[(bits>>pos)&7];pos+=3
        idx += [(bits>>pos+i*4)&15 for i in range(15)]
        weights=np.array([0,4,9,13,17,21,26,30,34,38,43,47,51,55,60,64])
        vals=np.array([((ep[0]*(64-weights[i])+ep[1]*weights[i]+32)//64).astype(np.uint8) for i in idx]).reshape(4,4,4)
        out[y:min(y+4,height),x:min(x+4,width)]=vals[:min(4,height-y),:min(4,width-x)]
    return out

def psnr(a,b):
    a=np.asarray(a,dtype=float);b=np.asarray(b,dtype=float);m=np.mean((a-b)**2)
    return float('inf') if m==0 else float(20*np.log10(255/np.sqrt(m)))

def encode_external(image_path, output_path, tool='compressonatorcli'):
    """Optional production hook: invoke Compressonator CLI/texconv if on PATH."""
    import shutil, subprocess
    exe=shutil.which(tool) or shutil.which('texconv')
    if not exe: return False
    subprocess.run([exe,str(image_path),'-o',str(output_path)],check=True)
    return True

# concise public aliases
encode_bc7 = encode_bc7_mode6
decode_bc7 = decode_bc7_mode6
