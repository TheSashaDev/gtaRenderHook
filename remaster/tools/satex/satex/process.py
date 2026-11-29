"""Color-correct mipmaps and PBR packing."""
from __future__ import annotations
import numpy as np

def srgb_to_linear(x):
 x=np.asarray(x,dtype=np.float32);return np.where(x<=.04045,x/12.92,((x+.055)/1.055)**2.4)
def linear_to_srgb(x):
 x=np.clip(np.asarray(x,dtype=np.float32),0,1);return np.where(x<=.0031308,x*12.92,1.055*x**(1/2.4)-.055)
def _down(a):
 h,w=a.shape[:2]; nh,nw=max(1,h//2),max(1,w//2); yy=np.stack([np.minimum(np.arange(nh)*2+i,h-1) for i in (0,1)]); xx=np.stack([np.minimum(np.arange(nw)*2+i,w-1) for i in (0,1)])
 # explicit 2x2 average, supports HxWxC
 return (a[yy[0][:,None],xx[0][None,:]]+a[yy[1][:,None],xx[0][None,:]]+a[yy[0][:,None],xx[1][None,:]]+a[yy[1][:,None],xx[1][None,:]])/4

def mip_chain(img, kind='linear', normal=False, roughness=None):
 a=np.asarray(img,dtype=np.float32); levels=[a.copy()]
 while a.shape[0]>1 or a.shape[1]>1:
  if normal:
   n=a*2-1;n=_down(n); l=np.linalg.norm(n,axis=2,keepdims=True);a=np.clip(n/np.maximum(l,1e-8),-1,1)*.5+.5
  elif kind=='srgb':
   if a.ndim==3 and a.shape[2]>=4:
    a=np.concatenate([linear_to_srgb(_down(srgb_to_linear(a[...,:3]))),_down(a[...,3:4])],axis=2)
   else:a=linear_to_srgb(_down(srgb_to_linear(a)))
  else:a=_down(a)
  levels.append(a.copy())
 return levels

def pack_orm(ao,roughness,metal):
 return np.clip(np.rint(np.stack([ao,roughness,metal],-1)*255),0,255).astype(np.uint8)
def toksvig_adjust_roughness(roughness, normals):
 """Apply Toksvig: alpha'² = alpha² + (1-f)/f, f=|<N>|.

 ``normals`` is a filtered normal image (encoded RGB or signed vectors). A
 single f is used for the supplied filtered level; callers can invoke this
 once per mip level.  Do not use the length of each already-normalized texel:
 that is always one and silently disables Toksvig.
 """
 n=np.asarray(normals,dtype=np.float32)
 if n.ndim<2 or n.shape[-1] < 3: raise ValueError('normals must be HxWx3')
 if np.nanmax(n) > 1.0 or np.nanmin(n) < 0.0: n=n/255.0
 n=n[...,:3]*2-1
 f=float(np.linalg.norm(np.mean(n.reshape(-1,3),axis=0)))
 f=max(min(f,1.0),1e-6)
 rough=np.asarray(roughness,dtype=np.float32)
 return np.clip(np.sqrt(np.maximum(rough*rough+(1-f)/f,0)),0,1)

def alpha_coverage_mips(alpha, threshold=.5):
 """Average then remap each mip by binary-searching a scale to match base coverage (Castaño)."""
 levels=mip_chain(np.asarray(alpha,dtype=np.float32),kind='linear'); target=float(np.mean(levels[0]>=threshold)); out=[levels[0]]
 for a in levels[1:]:
  lo,hi=0.,4.
  for _ in range(24):
   s=(lo+hi)/2
   if np.mean(np.clip(a*s,0,1)>=threshold)<target:lo=s
   else:hi=s
  rem=np.clip(a*((lo+hi)/2),0,1)
  rem[np.abs(rem-threshold)<1e-5]=threshold
  out.append(rem)
 return out
