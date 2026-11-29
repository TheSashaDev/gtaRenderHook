"""Non-fatal PBR checks returning machine and human reports."""
from __future__ import annotations
import json, numpy as np
from .process import srgb_to_linear

def _issue(rule,severity,message):return {'rule':rule,'severity':severity,'message':message}
def validate(maps, declared_alpha=None, seam_threshold=.08):
 issues=[]
 alb=maps.get('albedo');
 if alb is not None:
  rgb=np.asarray(alb)[...,:3]/255.; lum=np.dot(srgb_to_linear(rgb),[.2126,.7152,.0722]); bad=(rgb<30/255).any(2)|(rgb>243/255).any(2)
  if np.mean(bad)>.01:issues.append(_issue('albedo_range','warning',f'{np.mean(bad)*100:.2f}% pixels outside Substance/Khronos 30..243 sRGB safe range'))
 metal=maps.get('metal');
 if metal is not None:
  x=np.asarray(metal,dtype=float); mid=np.mean((x>.05)&(x<.95))
  if mid>.20:issues.append(_issue('metal_binary','warning',f'{mid*100:.1f}% metalness pixels are mid-grey'))
 rough=maps.get('roughness');
 if rough is not None:
  x=np.asarray(rough,dtype=float); extreme=np.mean((x<.01)|(x>.99))
  if extreme>.25:issues.append(_issue('roughness_extremes','warning',f'{extreme*100:.1f}% roughness is clamped near 0/1'))
 n=maps.get('normal');
 if n is not None:
  nn=np.asarray(n); nn=nn*255 if nn.dtype.kind=='f' and nn.max()<=1.0 else nn; v=nn[...,:2]/255.*2-1
  if nn.ndim==3 and nn.shape[2]>=3:
   vv=nn[...,:3]/255.*2-1; ln=np.linalg.norm(vv,axis=2); z=vv[...,2]
  else:
   z=np.sqrt(np.maximum(0,1-(v*v).sum(2))); ln=np.sqrt((v*v).sum(2)+z*z)
  if np.mean(np.abs(ln-1)>.03)>.01:issues.append(_issue('normal_unit','error','decoded normal vectors are not unit length'))
  # Convention heuristic: a typical normal has positive Z and green direction correlated with a supplied hint.
  raw_z=nn[...,2]/255. if nn.ndim==3 and nn.shape[2]>=3 else np.ones(nn.shape[:2])
  green_bias=float(np.mean(v[...,1]))
  if np.mean((z<0.1)|(raw_z<0.1))>.5 or green_bias < -0.65:
   issues.append(_issue('normal_convention','warning','normal map has weak Z or strongly negative green; verify OpenGL +Y vs DirectX -Y convention'))
 for key,x in maps.items():
  if isinstance(x,np.ndarray) and key not in ('source',):
   if x.ndim>=2 and ((x.shape[0]&(x.shape[0]-1)) or (x.shape[1]&(x.shape[1]-1))):issues.append(_issue('power_of_two','warning',f'{key} size {x.shape[1]}x{x.shape[0]} is not power-of-two'))
   if x.ndim>=2:
    a=np.asarray(x,dtype=float); d=np.mean(np.abs(a[0].astype(float)-a[-1].astype(float))) / (np.ptp(a)+1e-6)
    d2=np.mean(np.abs(a[:,0].astype(float)-a[:,-1].astype(float))) / (np.ptp(a)+1e-6)
    if max(d,d2)>seam_threshold:issues.append(_issue('tiling_seam','warning',f'{key} wrap edge mismatch {max(d,d2):.3f}'))
 if alb is not None and np.asarray(alb).shape[-1]>=4:
  used=np.ptp(np.asarray(alb)[...,3])>0
  if used and not declared_alpha:issues.append(_issue('alpha_declared','error','alpha varies but material did not declare alpha'))
  if declared_alpha and not used:issues.append(_issue('alpha_unused','warning','alpha declared but channel is opaque'))
 sev={'error':2,'warning':1,'info':0}; return {'ok':not any(sev[i['severity']]>=2 for i in issues),'issues':issues}
def report_json(r):return json.dumps(r,ensure_ascii=False,indent=2)
def report_text(r):
 if not r['issues']:return 'OK: no validation issues\n'
 return '\n'.join(f"{i['severity'].upper():7} {i['rule']}: {i['message']}" for i in r['issues'])+'\n'
