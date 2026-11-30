"""Meshlet generation and bounds.

Reference: https://github.com/zeux/meshoptimizer (64 vertices and 124 triangles
are the recommended NVIDIA-friendly limits; computeMeshletBounds supplies a
sphere and normal cone).
"""
from __future__ import annotations
from dataclasses import dataclass
import numpy as np
@dataclass
class Meshlet:
    vertices:np.ndarray; triangles:np.ndarray; center:np.ndarray; radius:float
    cone_axis:np.ndarray; cone_cutoff:float

def _bounds(ids, tris, pos):
    p=pos[np.asarray(ids,dtype=np.int64)]
    if len(p):
        lo=p.min(0);hi=p.max(0); center=(lo+hi)*.5; radius=float(np.max(np.linalg.norm(p-center,axis=1)))
    else:center=np.zeros(3,np.float32);radius=0.
    ns=[]
    for t in tris:
        n=np.cross(pos[ids[t[1]]]-pos[ids[t[0]]],pos[ids[t[2]]]-pos[ids[t[0]]]); l=np.linalg.norm(n)
        if l>1e-12:ns.append(n/l)
    if ns:
        nn=np.asarray(ns); axis=nn.mean(0); l=np.linalg.norm(axis)
        axis=axis/l if l>1e-12 else nn[0]; cutoff=float(np.min(nn@axis))
    else:axis=np.array([0.,0.,1.],np.float32);cutoff=-1.
    return center.astype(np.float32),radius,axis.astype(np.float32),cutoff

def build_meshlets(vertices, indices, max_vertices=64, max_triangles=124):
    """Greedily partition triangles; every source triangle appears exactly once."""
    if max_vertices<3 or max_vertices>65535 or max_triangles<1:raise ValueError('invalid meshlet limits')
    pos=np.asarray(vertices,dtype=np.float32); idx=np.asarray(indices,dtype=np.int64).reshape(-1,3)
    # Stable adjacency and deterministic frontier: prioritise triangle index.
    remaining=np.ones(len(idx),bool); incident=[[] for _ in range(len(pos))]
    for i,t in enumerate(idx):
        for x in t:
            if 0<=x<len(pos):incident[x].append(i)
    result=[]
    for seed in range(len(idx)):
        if not remaining[seed]:continue
        gl=[]; local={}; lt=[]; frontier=[seed]
        while frontier and len(lt)<max_triangles:
            # pick first eligible; seed scan keeps output deterministic
            ti=frontier.pop(0)
            if not remaining[ti]:continue
            t=idx[ti]; new=sum(int(x not in local) for x in t)
            if gl and len(local)+new>max_vertices: continue
            remaining[ti]=False
            for x in t:
                if int(x) not in local:local[int(x)]=len(local);gl.append(int(x))
            lt.append(tuple(local[int(x)] for x in t))
            # candidates sharing vertices, sorted to avoid set-order nondeterminism
            cand=set()
            for x in t:cand.update(incident[int(x)])
            for x in sorted(cand):
                if remaining[x] and x not in frontier:frontier.append(x)
            frontier.sort()
        # If frontier was blocked due to vertex cap, later outer loop starts it.
        lta=np.asarray(lt,dtype=np.uint8 if max_vertices<=256 else np.uint16).reshape(-1,3)
        c,r,a,co=_bounds(gl,lta,pos)
        result.append(Meshlet(np.asarray(gl,dtype=np.uint32),lta,c,r,a,co))
    return result

meshlets=build_meshlets
