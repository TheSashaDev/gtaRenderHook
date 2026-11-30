"""BVH-to-SA retargeting and locomotion extraction.

Uses quaternion delta = source_world * inverse(source_rest_world), then applies
that delta to SA rest world rotations as requested. Coordinate conversion is
implemented in bvh.convert_yup_zup; SA is Z-up. Bone IDs are documented in
https://gta-reversed.github.io/gta-reversed/eBoneTag_8h_source.html.
"""
from dataclasses import dataclass
import numpy as np
from .math3d import qmul,qinv,qnorm,qmat,matq,qrotate,euler_quat
from .bvh import convert_yup_zup,detect_scale
from .skeleton import map_bvh_name,sa_skeleton
@dataclass
class Pose:
 local_rotations:list; local_translations:list; world_rotations:list; world_positions:list
@dataclass
class RetargetClip:
 skeleton:dict; frames:list; fps:float; root_motion:list; heading:list; hip_height:list; contacts:dict; tags:int=0

def _basis_q(source_forward='+Z', sa_forward='+Y'):
    # Right-handed Y-up -> Z-up basis is (x,y,z)->(x,-z,y).  The
    # cgspeed/CMU BVHs face +Z, while samm uses local +Y as forward.  A
    # proper 180-degree Z rotation maps +Z to +Y without a mirror (and thus
    # keeps handedness); callers with another source convention can request
    # the raw converted heading explicitly.
    raw=np.array([[1,0,0],[0,0,-1],[0,1,0]],float)
    source_forward=source_forward.upper(); sa_forward=sa_forward.upper()
    if source_forward not in ('+Z','-Z') or sa_forward not in ('+Y','-Y'):
        raise ValueError('unsupported forward-axis convention')
    # Raw conversion maps source +Z to SA -Y. A proper Z half-turn is
    # required exactly when the requested sign differs from that mapping.
    if (source_forward == '+Z') != (sa_forward == '-Y'):
        raw=np.array([[-1,0,0],[0,0,1],[0,1,0]],float)
    return matq(raw)
def _src_pose(bvh,row,scale=1., convert=True, source_forward='+Z', sa_forward='+Y'):
    localq=[]; localp=[]; k=0
    B=_basis_q(source_forward,sa_forward)
    for j in bvh.joints:
        q=np.array([0.,0.,0.,1.]); p=j.offset*scale
        for c in j.channels:
            x=row[k]; k+=1
            if c.endswith('position'):
                p[['X','Y','Z'].index(c[0])]=x*scale
            else: q=qmul(q,euler_quat(c[0],x))
        if convert:
            p=qrotate(B,p); q=matq(qmat(B)@qmat(q)@qmat(B).T)
        localq.append(qnorm(q)); localp.append(p)
    wr=[]; wp=[]
    for j,q,p in zip(bvh.joints,localq,localp):
        if j.parent is None: wr.append(q); wp.append(p)
        else:
            pi=bvh.joints.index(j.parent); wr.append(qmul(wr[pi],q)); wp.append(wp[pi]+qrotate(wr[pi],p))
    return localq,localp,wr,wp
def evaluate_source(bvh, row, scale=1., convert=True, source_forward='+Z', sa_forward='+Y'): return _src_pose(bvh,row,scale,convert,source_forward,sa_forward)
def _sa_rest(skeleton):
    n=len(skeleton['names']); lr=skeleton.get('rest_local_rotations',[np.array([0.,0.,0.,1.])]*n); lp=skeleton.get('rest_local_translations',[np.zeros(3)]*n)
    wr=[]; wp=[]
    for i,(q,p) in enumerate(zip(lr,lp)):
        pa=skeleton['parents'][i]
        if pa<0: wr.append(qnorm(q)); wp.append(np.asarray(p,float))
        else: wr.append(qmul(wr[pa],q)); wp.append(wp[pa]+qrotate(wr[pa],p))
    return [qnorm(x) for x in lr], [np.asarray(x,float) for x in lp],wr,wp
def retarget(bvh,skeleton=None,*,scale=None,target_height=1.80,source_rest=None,fps=None,contact_height=.08,contact_velocity=.25,source_forward='+Z',sa_forward='+Y'):
    s=skeleton or sa_skeleton(); n=len(s['names']); sr,sp,sw,swp=_sa_rest(s)
    scale=detect_scale(bvh,target_height,scale)
    base=evaluate_source(bvh,bvh.frames[0],scale,True,source_forward,sa_forward); src_rest=source_rest or base[2]
    mapping={}
    for i,j in enumerate(bvh.joints):
        a=map_bvh_name(j.name)
        if a in s['names']: mapping[i]=s['names'].index(a)
    out=[]; roots=[]
    for row in bvh.frames:
        lq,lp,wq,wp=evaluate_source(bvh,row,scale,True,source_forward,sa_forward)
        # fill SA world orientations from aligned source deltas; unmapped = rest.
        sworld=list(sw)
        for si,di in mapping.items(): sworld[di]=qmul(qmul(wq[si],qinv(src_rest[si])),sw[di])
        worldq=list(sw)
        for i in range(n):
            pa=s['parents'][i]; worldq[i]=qnorm(sworld[i]) if pa<0 else qnorm(sworld[i])
        local=[]
        for i in range(n):
            pa=s['parents'][i]; local.append(worldq[i] if pa<0 else qnorm(qmul(qinv(worldq[pa]),worldq[i])))
        # Rest offsets plus retargeted local rotations, evaluated by FK. Root carries source translation.
        trans=[np.asarray(x,float).copy() for x in sp]; root_i=s['names'].index('root') if 'root' in s['names'] else 0
        srcroot=wp[0]; trans[root_i]=srcroot
        fkq=[]; fkp=[]
        for i,(q,tp) in enumerate(zip(local,trans)):
            pa=s['parents'][i]
            if pa < 0: fkq.append(qnorm(q)); fkp.append(np.asarray(tp,float))
            else: fkq.append(qnorm(qmul(fkq[pa],q))); fkp.append(fkp[pa]+qrotate(fkq[pa],tp))
        out.append(Pose(local,trans,fkq,fkp)); roots.append(srcroot)
    roots=np.asarray(roots); ground=np.min(roots[:,2]) if len(roots) else 0.; hip=np.asarray([p[s['names'].index('pelvis')][2]-ground for p in [x.world_positions for x in out]])
    # Heading from root delta quaternion projected around Z.
    heading=[]
    for i in range(len(out)):
        q=out[i].world_rotations[0]; f=qrotate(q,[0,1,0]); heading.append(float(np.arctan2(f[1],f[0])))
    root_motion=[np.array([r[0],r[1],0.]) for r in roots]
    contacts={}
    for nm in ('l_foot','r_foot'):
        if nm not in s['names']: continue
        bi=s['names'].index(nm); pos=np.array([x.world_positions[bi] for x in out]); vel=np.vstack((np.zeros((1,3)),np.diff(pos,axis=0)))*float(fps or (1/bvh.frame_time))
        contacts[nm]=((pos[:,2]-ground)<=contact_height)&(np.linalg.norm(vel,axis=1)<=contact_velocity)
    return RetargetClip(s,out,float(fps or 1/bvh.frame_time),root_motion,heading,hip,contacts)

def extract_root_motion(clip): return clip.root_motion,clip.heading,clip.hip_height
def detect_contacts(positions,ground=0.,height_threshold=.08,velocity_threshold=.25,fps=30.):
    p=np.asarray(positions,float); v=np.vstack((np.zeros((1,3)),np.diff(p,axis=0)))*fps; return ((p[:,2]-ground)<=height_threshold)&(np.linalg.norm(v,axis=1)<=velocity_threshold)
