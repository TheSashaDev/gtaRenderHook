"""Exact Python mirror of samm::ExtractFeatureSample.

The ordering, character-space transforms, finite-value policy, derivative
endpoints, and trajectory offsets intentionally follow the reviewed C++ header.
Keep this module dependency-light so an offline database build can cross-check
against a compiled runtime extractor.
"""
from dataclasses import dataclass
import numpy as np
from .math3d import qrotate, qnorm, qinv

@dataclass
class FeatureSample:
    leftFootPosition: np.ndarray
    rightFootPosition: np.ndarray
    leftFootVelocity: np.ndarray
    rightFootVelocity: np.ndarray
    hipVelocity: np.ndarray
    futurePositions: np.ndarray  # shape (3, 3), X/Y/Z retained here
    futureFacing: np.ndarray     # shape (3, 3), X/Y/Z retained here

def _finite_vec(v):
    a=np.asarray(v,dtype=np.float64)
    return a.copy() if np.isfinite(a).all() else np.zeros(3,dtype=np.float64)

def _world_pose(skeleton, frame):
    n=len(skeleton['names']); pos=[np.zeros(3) for _ in range(n)]; rot=[np.array([0.,0.,0.,1.]) for _ in range(n)]
    for i in range(n):
        lp=_finite_vec(frame.local_translations[i] if i<len(frame.local_translations) else [0.,0.,0.])
        lq=np.asarray(frame.local_rotations[i] if i<len(frame.local_rotations) else [0.,0.,0.,1.],dtype=np.float64)
        lq=qnorm(lq) if np.isfinite(lq).all() else np.array([0.,0.,0.,1.])
        pa=skeleton['parents'][i]
        if pa < 0:
            pos[i]=_finite_vec(frame.root_translation)+lp; rot[i]=lq
        else:
            pos[i]=pos[pa]+qrotate(rot[pa],lp); rot[i]=qnorm(_qmul(rot[pa],lq))
    return pos,rot

def _qmul(a,b):
    x,y,z,w=a; X,Y,Z,W=b
    return np.array([w*X+x*W+y*Z-z*Y,w*Y-x*Z+y*W+z*X,w*Z+x*Y-y*X+z*W,w*W-x*X-y*Y-z*Z])

def extract_feature_sample(skeleton, clip, frame_index, left_foot, right_foot, hip):
    if not skeleton_valid(skeleton) or not clip.frames or frame_index<0 or frame_index>=len(clip.frames):
        return FeatureSample(*(np.zeros(3) for _ in range(5)),np.zeros((3,3)),np.zeros((3,3)))
    if any(i<0 or i>=len(skeleton['names']) for i in (left_foot,right_foot,hip)):
        return FeatureSample(*(np.zeros(3) for _ in range(5)),np.zeros((3,3)),np.zeros((3,3)))
    poses=[_world_pose(skeleton,frame) for frame in clip.frames]
    pos,rot=poses[frame_index]; root=pos[0]; inverse=qinv(rot[0])
    character=lambda bone,idx: qrotate(qinv(poses[idx][1][0]),poses[idx][0][bone]-poses[idx][0][0])
    lf=character(left_foot,frame_index); rf=character(right_foot,frame_index)
    last=len(poses)-1; prev=0 if frame_index==0 else frame_index-1; nxt=last if frame_index==last else frame_index+1
    fps=float(clip.fps) if np.isfinite(clip.fps) and clip.fps>1.0e-6 else 60.0
    scale=0.0 if prev==nxt else (fps if prev==frame_index or nxt==frame_index else .5*fps)
    def velocity(bone): return qrotate(inverse,poses[nxt][0][bone]-poses[prev][0][bone])*scale
    future_pos=[]; future_face=[]
    for off in (20,40,60):
        future=min(frame_index+off,last)
        future_pos.append(qrotate(inverse,poses[future][0][0]-root))
        future_face.append(qrotate(inverse,qrotate(poses[future][1][0],[0.,1.,0.])))
    return FeatureSample(lf,rf,velocity(left_foot),velocity(right_foot),velocity(hip),np.asarray(future_pos),np.asarray(future_face))

def skeleton_valid(s):
    n=len(s.get('names',[])); p=s.get('parents',[])
    return len(p)==n and all(x>=-1 and (x< n) for x in p)

def extract_feature_samples(skeleton, clip, left_foot, right_foot, hip):
    return [extract_feature_sample(skeleton,clip,i,left_foot,right_foot,hip) for i in range(len(clip.frames))]

def make_feature_vector(sample, mean=None, standard_deviation=None, weights=None):
    """Flatten using samm::MakeFeatureVector's exact 27-slot ordering."""
    mean=np.zeros(27,dtype=np.float64) if mean is None else np.asarray(mean,dtype=np.float64)
    std=np.ones(27,dtype=np.float64) if standard_deviation is None else np.asarray(standard_deviation,dtype=np.float64)
    w=np.ones(5,dtype=np.float64) if weights is None else np.asarray(weights,dtype=np.float64)
    raw=np.r_[sample.leftFootPosition,sample.rightFootPosition,sample.leftFootVelocity,
              sample.rightFootVelocity,sample.hipVelocity,
              np.asarray(sample.futurePositions)[:,:2].ravel(),
              np.asarray(sample.futureFacing)[:,:2].ravel()].astype(np.float64)
    out=(raw-mean)/np.where(np.isfinite(std)&(std>1.0e-6),std,1.0)
    starts=((0,6),(6,12),(12,15),(15,21),(21,27))
    for group,(a,b) in enumerate(starts): out[a:b]*=max(0.,float(w[group])) if np.isfinite(w[group]) else 0.
    out[~np.isfinite(out)]=0.
    return out
