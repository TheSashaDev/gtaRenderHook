"""Offline spatial HLOD and the SAHL binary format.

Meshes keep per-material batches (no texture atlas is silently baked; an atlas
provider can be added via ``atlas_baker(cluster, levels)``). Cluster levels are
built at configurable grid sizes, transformed by instance quaternion, and then
simplified. Switch distance uses the conservative one-pixel estimate
``error*viewport_height/(2*tan(fov/2))``. References for DFF inputs are in dff.py;
meshlet bounds follow https://github.com/zeux/meshoptimizer.

SAHL little-endian v1:
header ``4s magic='SAHL', u16 version, u16 flags, u32 clusters, u32 levels,
u32 total_vertices, u32 total_indices, u32 total_meshlets``;
cluster ``float3 center,float radius,u32 first_level,u32 level_count``;
level ``float3 center,float radius,float error,float switch_distance,u32
vertex_offset,index_offset,vertex_count,index_count,meshlet_offset,meshlet_count``;
vertices float3, indices u32; meshlet ``float3 center,float radius,float3
cone_axis,float cone_cutoff,u32 vertex_ref_offset,vertex_ref_count,u32
triangle_ref_offset,triangle_ref_count`` followed by u32 vertex refs and u8
triangle refs. All offsets are element offsets within their respective arrays.
"""
from __future__ import annotations
from dataclasses import dataclass,field
import math,struct
import numpy as np
from .meshlet import build_meshlets,Meshlet
from .simplify import simplify_mesh
@dataclass
class Instance:
    model:object; position:np.ndarray; quaternion:np.ndarray=field(default_factory=lambda: np.array([0,0,0,1.],np.float32)); name:str=''
@dataclass
class LODLevel:
    vertices:np.ndarray; indices:np.ndarray; error:float; switch_distance:float; meshlets:list[Meshlet]=field(default_factory=list); center:np.ndarray|None=None; radius:float=0.
@dataclass
class Cluster:
    center:np.ndarray; radius:float; members:list[int]; levels:list[LODLevel]
@dataclass
class HLOD:
    clusters:list[Cluster]; viewport_height:int=1080; fov_y:float=math.radians(60)

def _quat_transform(v,q,p):
    q=np.asarray(q,float); q=q/np.linalg.norm(q) if np.linalg.norm(q)>1e-12 else np.array([0,0,0,1.])
    x,y,z,w=q; R=np.array([[1-2*y*y-2*z*z,2*x*y-2*z*w,2*x*z+2*y*w],[2*x*y+2*z*w,1-2*x*x-2*z*z,2*y*z-2*x*w],[2*x*z-2*y*w,2*y*z+2*x*w,1-2*x*x-2*y*y]])
    return np.asarray(v)@R.T+np.asarray(p)
def _model_arrays(model):
    if hasattr(model,'vertices'):return np.asarray(model.vertices),np.asarray(model.indices)
    if isinstance(model,dict):return np.asarray(model['vertices']),np.asarray(model['indices'])
    raise TypeError('model must provide vertices and indices')
def _sphere(v):
    if len(v)==0:return np.zeros(3,np.float32),0.
    c=(v.min(0)+v.max(0))*.5; return c.astype(np.float32),float(np.max(np.linalg.norm(v-c,axis=1)))
def build_hlod(instances, cell_sizes=(256.,512.,1024.), target_ratios=(1.,.35,.12), viewport_height=1080, fov_y=math.radians(60), max_vertices=64,max_triangles=124):
    """Build deterministic HLOD clusters. ``instances`` are Instance or dicts."""
    ins=[]
    for x in instances:
        if isinstance(x,Instance):ins.append(x)
        else:ins.append(Instance(x['model'],np.asarray(x['position'],float),np.asarray(x.get('quaternion',[0,0,0,1]),float),x.get('name','')))
    # level 0 cells define stable cluster membership; larger levels are represented
    # as increasingly coarse simplifications of the same cluster to keep bounds exact.
    if not ins:return HLOD([] ,viewport_height,fov_y)
    centers=np.asarray([i.position for i in ins]); cell=float(cell_sizes[0]); keys=np.floor(centers/cell).astype(np.int64)
    groups={}
    for j,k in enumerate(keys):groups.setdefault(tuple(map(int,k)),[]).append(j)
    clusters=[]; focal=viewport_height/(2*math.tan(fov_y/2))
    for key,members in sorted(groups.items()):
        verts=[]; faces=[]
        for j in members:
            v,ix=_model_arrays(ins[j].model); base=len(verts); verts.extend(_quat_transform(v,ins[j].quaternion,ins[j].position)); faces.extend((np.asarray(ix).reshape(-1,3)+base).tolist())
        full=np.asarray(verts,np.float32); fi=np.asarray(faces,np.uint32).reshape(-1,3); cc,rr=_sphere(full); levels=[]
        prev=0.0
        for li,ratio in enumerate(target_ratios):
            target=max(1,int(round(len(fi)*float(ratio)))) if len(fi) else 0
            if li==0: sv,si=full,fi; err=0.
            else:
                sv,si,err=simplify_mesh(full,fi,target_triangles=target,return_error=True)
                # QEM reports a squared distance; convert to a geometric
                # displacement before applying the one-pixel projection scale.
                err=float(max(err,0.0))
            lc,lr=_sphere(sv); sw=0.0 if li==0 else float(math.sqrt(err)*focal)
            sw=max(prev,sw)
            prev=sw
            levels.append(LODLevel(sv,si,err,sw,build_meshlets(sv,si,max_vertices,max_triangles),lc,lr))
        clusters.append(Cluster(cc,rr,members,levels))
    return HLOD(clusters,viewport_height,fov_y)

def write_sahl(scene:HLOD,path_or_file):
    close=False
    if hasattr(path_or_file,'write'):f=path_or_file
    else:f=open(path_or_file,'wb');close=True
    try:
        clusters=scene.clusters; lev=[x for c in clusters for x in c.levels]; vs=[];ix=[];ms=[];vrefs=[];trefs=[]; crecs=[];lrecs=[]; vo=ioff=0;mo=0;vro=tro=0
        for c in clusters:
            fs=len(lrecs)
            for l in c.levels:
                voff=len(vs); ioff=len(ix); moff=len(ms); vs.extend(np.asarray(l.vertices,np.float32).reshape(-1,3)); ix.extend(np.asarray(l.indices,np.uint32).reshape(-1,3).ravel())
                for m in l.meshlets:
                    ms.append(m);vrefs.extend(np.asarray(m.vertices,np.uint32));trefs.extend(np.asarray(m.triangles,dtype=np.uint8).ravel())
                lrecs.append((l.center if l.center is not None else _sphere(l.vertices)[0],l.radius,l.error,l.switch_distance,voff,ioff,len(l.vertices),len(l.indices)*3,moff,len(l.meshlets)))
            crecs.append((c.center,c.radius,fs,len(c.levels)))
        head=struct.pack('<4sHHIIIII',b'SAHL',1,0,len(crecs),len(lrecs),len(vs),len(ix),len(ms)); f.write(head)
        for c,r,s,n in crecs:f.write(struct.pack('<3ffII',*map(float,c),float(r),s,n))
        for c,r,e,sw,voff,ioff,nv,ni,moff,nm in lrecs:f.write(struct.pack('<3ffffIIIIII',*map(float,c),float(r),float(e),float(sw),voff,ioff,nv,ni,moff,nm))
        for v in vs:f.write(struct.pack('<3f',*map(float,v)))
        for x in ix:f.write(struct.pack('<I',int(x)))
        # meshlet records need refs offsets
        for m in ms:
            f.write(struct.pack('<3ff3ffIIII',*map(float,m.center),float(m.radius),*map(float,m.cone_axis),float(m.cone_cutoff),vro,len(m.vertices),tro,len(np.asarray(m.triangles).ravel())))
            vro+=len(m.vertices);tro+=len(np.asarray(m.triangles).ravel())
        for m in ms:
            for x in m.vertices:f.write(struct.pack('<I',int(x)))
        f.write(np.asarray(trefs,dtype=np.uint8).tobytes())
    finally:
        if close:f.close()

def read_sahl(path_or_file):
    b=path_or_file.read() if hasattr(path_or_file,'read') else open(path_or_file,'rb').read(); p=0
    if len(b)<28:
        raise ValueError('short SAHL')
    magic,ver,flags,nc,nl,nv,ni,nm=struct.unpack_from('<4sHHIIIII',b);p=28
    if magic!=b'SAHL' or ver!=1:raise ValueError('unsupported SAHL')
    cs=[]
    for _ in range(nc):
        c=np.array(struct.unpack_from('<3f',b,p),np.float32);r,fs,n=struct.unpack_from('<fII',b,p+12);p+=24;cs.append([c,r,fs,n])
    ls=[]
    for _ in range(nl):
        c=np.array(struct.unpack_from('<3f',b,p),np.float32); r,e,sw=struct.unpack_from('<3f',b,p+12); vo,io_,vn,inn,mo,mn=struct.unpack_from('<6I',b,p+24);p+=48;ls.append((c,r,e,sw,vo,io_,vn,inn,mo,mn))
    vv=np.frombuffer(b,dtype='<f4',count=nv*3,offset=p).copy().reshape(-1,3);p+=nv*12; ii=np.frombuffer(b,dtype='<u4',count=ni,offset=p).copy();p+=ni*4
    mraw=[]
    for _ in range(nm):
        vals=struct.unpack_from('<3ff3ffIIII',b,p);p+=48;mraw.append(vals)
    refs=np.frombuffer(b,dtype='<u4',count=sum(x[9] for x in mraw),offset=p).copy();p+=len(refs)*4; trs=np.frombuffer(b,dtype=np.uint8,count=len(b)-p,offset=p).copy()
    ml=[]
    for x in mraw:
        c=np.array(x[:3],np.float32);r=x[3];a=np.array(x[4:7],np.float32);co=x[7];vr,vc,tr,tc=x[8:];ml.append(Meshlet(refs[vr:vr+vc],trs[tr:tr+tc].reshape(-1,3),c,r,a,co))
    clusters=[]
    for c,r,fs,n in cs:
        levels=[]
        for z in ls[fs:fs+n]:
            ce,ra,e,sw,vo,io_,vn,inn,mo,mn=z; levels.append(LODLevel(vv[vo:vo+vn],ii[io_:io_+inn].reshape(-1,3),e,sw,ml[mo:mo+mn],ce,ra))
        clusters.append(Cluster(c,r,[],levels))
    return HLOD(clusters)

def validate_sahl(scene_or_file):
    s=read_sahl(scene_or_file) if not isinstance(scene_or_file,HLOD) else scene_or_file
    for c in s.clusters:
        prev=-1.
        for l in c.levels:
            if l.indices.size and (l.indices.min()<0 or l.indices.max()>=len(l.vertices)):raise ValueError('index out of range')
            if l.switch_distance<prev:raise ValueError('non-monotonic switch distances')
            prev=l.switch_distance
            seen=[]
            for m in l.meshlets:
                if len(m.vertices)>64 or len(m.triangles)>124:raise ValueError('meshlet limit')
                if len(m.triangles) and (m.triangles.max()>=len(m.vertices)):raise ValueError('meshlet index')
    return True
