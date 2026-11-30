"""Strict BVH parser and coordinate conversion. BVH grammar reference:
https://research.cs.wisc.edu/graphics/Courses/559-s2004/docs/char anim.pdf;
conversion follows GTA's Z-up convention (IFP/RW coordinate data are XYZ)."""
from dataclasses import dataclass,field
import numpy as np
from .math3d import qmul,euler_quat,qnorm
@dataclass
class Joint:
 name:str; offset:np.ndarray; channels:list[str]; children:list=field(default_factory=list); parent:object=None; end_site:np.ndarray|None=None
@dataclass
class BVH:
 root:Joint; joints:list; frames:np.ndarray; frame_time:float

def parse_bvh(text):
    t=text.replace('\r',' ').replace('\n',' ').split(); i=0
    def need(x):
        nonlocal i
        if i>=len(t) or t[i].upper()!=x.upper(): raise ValueError('expected %s at token %d'%(x,i))
        i+=1
    need('HIERARCHY'); joints=[]
    def joint(parent=None):
        nonlocal i
        if i>=len(t): raise ValueError('missing joint name')
        name=t[i]; i+=1; need('{'); need('OFFSET')
        try: off=np.array([float(t[i]),float(t[i+1]),float(t[i+2])]); i+=3
        except (ValueError,IndexError): raise ValueError('invalid OFFSET for '+name)
        need('CHANNELS');
        try: n=int(t[i]); i+=1
        except: raise ValueError('invalid channel count')
        ch=t[i:i+n]; i+=n
        if len(ch)!=n or any(c not in ('Xposition','Yposition','Zposition','Xrotation','Yrotation','Zrotation') for c in ch): raise ValueError('invalid channels for '+name)
        j=Joint(name,off,ch,[],parent); joints.append(j)
        while i<len(t) and t[i].upper()!='}':
            if t[i].upper()=='JOINT': i+=1; j.children.append(joint(j))
            elif t[i].upper()=='END':
                i+=1; need('SITE'); need('{'); need('OFFSET')
                try: j.end_site=np.array([float(t[i]),float(t[i+1]),float(t[i+2])]); i+=3
                except: raise ValueError('invalid End Site')
                need('}')
            else: raise ValueError('expected JOINT or End Site')
        need('}'); return j
    need('ROOT'); root=joint()
    need('MOTION'); need('Frames:')
    try: nf=int(t[i]); i+=1; need('Frame'); need('Time:'); dt=float(t[i]); i+=1
    except (ValueError,IndexError): raise ValueError('invalid MOTION header')
    if nf < 0 or not np.isfinite(dt) or dt <= 0.0:
        raise ValueError('invalid frame count or frame time')
    width=sum(len(j.channels) for j in joints)
    if width <= 0 and nf > 0:
        raise ValueError('BVH has no channels')
    vals=[]
    for k in range(nf):
        if i+width>len(t): raise ValueError('truncated frame %d'%k)
        try: vals.append([float(x) for x in t[i:i+width]])
        except: raise ValueError('non-numeric frame %d'%k)
        i+=width
    if i!=len(t): raise ValueError('trailing BVH tokens')
    return BVH(root,joints,np.asarray(vals,float),dt)
def convert_yup_zup(v):
    """Y-up -> Z-up, preserving right-handedness: (x,y,z)->(x,-z,y)."""
    v=np.asarray(v); return np.stack((v[...,0],-v[...,2],v[...,1]),axis=-1)
def detect_scale(bvh,target_height=1.80,override=None):
    """Return a uniform source-unit to metre scale.

    The auto mode measures cumulative rest-pose joint positions, not the
    extent of local OFFSET values.  For CMU ASF/AMC data converted by cgspeed,
    use ``override=0.056444``: CMU's FAQ derives (1/0.45)*2.54/100 metres per
    source unit (https://mocap.cs.cmu.edu/faqs.php).  BVH files from other
    sources must provide their own unit scale or use the explicit target
    height policy.
    """
    if override is not None:
        value=float(override)
        if not np.isfinite(value) or value <= 0.0:
            raise ValueError('scale must be finite and positive')
        return value
    target=float(target_height)
    if not np.isfinite(target) or target <= 0.0:
        raise ValueError('target_height must be finite and positive')
    points=[]
    def rec(j,parent):
        world=parent+np.asarray(j.offset,dtype=float)
        points.append(world)
        if j.end_site is not None:
            points.append(world+np.asarray(j.end_site,dtype=float))
        for child in j.children:
            rec(child,world)
    rec(bvh.root,np.zeros(3,dtype=float))
    if not points:
        return 1.0
    pts=np.asarray(points)
    extent=np.ptp(pts,axis=0)
    height=float(np.max(extent))
    return target/height if np.isfinite(height) and height>1.0e-9 else 1.0
