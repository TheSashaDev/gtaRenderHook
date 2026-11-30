"""Export retargeted clips to ANP3 and the SMMDB little-endian database.

SMMDB v1 layout (all little-endian): header ``SMMDB\\0\\0\\0``, u32 version,
u32 skeleton_count, clip_count; skeleton entries: u32 name length+bytes,
parent i32, SA id i32, rest local quaternion f32[4], translation f32[3].
Each clip: u32 name length+bytes, f32 fps, u32 tags, u32 frame_count. Each
frame stores per bone quaternion f32[4] and translation f32[3], then root and
pelvis translation f32[3] each, u32 tags and u64 contact bitmask. This maps
exactly to samm::Skeleton (parents/names/saBoneIds/restLocal*) and
samm::Clip/ClipFrame (local rotations/translations, rootTranslation,
pelvisTranslation, Clip::tags). Contacts are retained by the file format.
No Rockstar assets are included.
"""
import struct
import numpy as np
from .ifp import IFP,Animation,BoneTrack,Frame,write_anp3
MM_MAGIC=b'SMMDB\0\0\0'; VERSION=1

def clip_to_ifp(clip,name='retarget',time_unit=1/30.):
    s=clip.skeleton; tracks=[]
    for bi,bn in enumerate(s['names']):
        typ=4 if s['parents'][bi]<0 else 3; fs=[]
        for fi,p in enumerate(clip.frames):
            fs.append(Frame(p.local_rotations[bi],fi*time_unit,p.local_translations[bi] if typ==4 else None))
        tracks.append(BoneTrack(bn,typ,int(s['ids'][bi]),fs))
    return IFP(name,[Animation(name,tracks,1)],time_unit=time_unit)
def write_ifp_clip(clip,path,name='retarget'): 
    with open(path,'wb') as f: f.write(write_anp3(clip_to_ifp(clip,name)))
def _str(f,s):
    b=str(s).encode('utf8')
    if len(b)>0xFFFFFFFF: raise ValueError('SMMDB string too long')
    f.write(struct.pack('<I',len(b))); f.write(b)

def _finite_values(values, what):
    if not all(np.isfinite(float(v)) for v in values): raise ValueError('non-finite SMMDB ' + what)

def _check_skeleton(skeleton):
    names=skeleton.get('names',[]); n=len(names)
    if n>0xFFFFFFFF or len(skeleton.get('parents',[]))!=n or len(skeleton.get('ids',[]))!=n:
        raise ValueError('incomplete skeleton')
    for i,parent in enumerate(skeleton['parents']):
        if int(parent)<-1 or int(parent)>=n or int(parent)>=i: raise ValueError('invalid skeleton parent')
    return n

def write_mmdb(clips,skeleton,path=None):
    import io
    ns=_check_skeleton(skeleton)
    if len(clips)>0xFFFFFFFF: raise ValueError('too many clips')
    rq=skeleton.get('rest_local_rotations',[[0,0,0,1]]*ns)
    rt=skeleton.get('rest_local_translations',[[0,0,0]]*ns)
    if len(rq)!=ns or len(rt)!=ns: raise ValueError('incomplete rest pose')
    f=io.BytesIO(); f.write(MM_MAGIC+struct.pack('<III',VERSION,ns,len(clips)))
    for i,nm in enumerate(skeleton['names']):
        _str(f,nm)
        _finite_values((*rq[i], *rt[i]), 'rest pose')
        f.write(struct.pack('<ii4f3f',int(skeleton['parents'][i]),int(skeleton['ids'][i]),*map(float,rq[i]),*map(float,rt[i])))
    for c in clips:
        name=(c.skeleton.get('name','clip') if isinstance(c.skeleton,dict) and 'name' in c.skeleton else getattr(c,'name','clip'))
        _str(f,name)
        if len(c.frames)>0xFFFFFFFF: raise ValueError('too many frames')
        f.write(struct.pack('<fII',float(c.fps),int(c.tags),len(c.frames)))
        for k,frame in enumerate(c.frames):
            if len(frame.local_rotations)!=ns or len(frame.local_translations)!=ns: raise ValueError('frame skeleton size mismatch')
            for q,t in zip(frame.local_rotations,frame.local_translations):
                _finite_values((*q, *t), 'frame pose')
                f.write(struct.pack('<4f3f',*map(float,q),*map(float,t)))
            root=np3(frame.root_translation if hasattr(frame,'root_translation') else c.root_motion[k])
            pel=np3(frame.pelvis_translation if hasattr(frame,'pelvis_translation') else frame.local_translations[skeleton['names'].index('pelvis')] if 'pelvis' in skeleton['names'] else [0,0,0])
            mask=0
            for bi,nm in enumerate(skeleton['names']):
                if bi>=64: break
                if c.contacts.get(nm,[])[k] if nm in c.contacts and k<len(c.contacts[nm]) else False: mask|=1<<bi
            f.write(struct.pack('<3f3fIQ',*root,*pel,0,mask))
    data=f.getvalue()
    if path is not None:
        with open(path,'wb') as out: out.write(data)
    return data

def np3(v):
    x=tuple(float(x) for x in v)
    if len(x)!=3 or not all(np.isfinite(x)): raise ValueError('non-finite vector')
    return x

def read_mmdb(data):
    b=memoryview(data); p=0; max_count=10_000_000
    def get(fmt):
        nonlocal p; n=struct.calcsize(fmt)
        if p+n>len(b): raise ValueError('truncated SMMDB')
        x=struct.unpack_from(fmt,b,p); p+=n; return x
    def blob(n):
        nonlocal p
        if n>len(b)-p: raise ValueError('truncated SMMDB string')
        x=bytes(b[p:p+n]); p+=n; return x
    if len(b)<8 or bytes(b[:8])!=MM_MAGIC: raise ValueError('bad SMMDB magic')
    p=8; ver,ns,nc=get('<III')
    if ver!=VERSION: raise ValueError('unsupported SMMDB version')
    if ns>max_count or nc>max_count: raise ValueError('SMMDB count limit exceeded')
    names=[]; parents=[]; ids=[]; rq=[]; rt=[]
    for i in range(ns):
        n=get('<I')[0]; names.append(blob(n).decode('utf8')); x=get('<ii4f3f'); _finite_values(x[2:], 'rest pose'); parents.append(x[0]); ids.append(x[1]); rq.append(x[2:6]); rt.append(x[6:9])
        if parents[-1]<-1 or parents[-1]>=ns or parents[-1]>=i: raise ValueError('invalid SMMDB parent')
    clips=[]
    for _ in range(nc):
        n=get('<I')[0]; nm=blob(n).decode('utf8'); fps,tags,nf=get('<fII')
        if nf>max_count: raise ValueError('SMMDB frame count limit exceeded')
        frames=[]
        # Check the fixed per-frame footprint before looping to avoid huge work.
        footprint=ns*28+28
        if nf and footprint>0 and nf>(len(b)-p)//footprint: raise ValueError('truncated SMMDB frames')
        for k in range(nf):
            lq=[];lt=[]
            for __ in range(ns): x=get('<4f3f'); _finite_values(x, 'frame pose'); lq.append(x[:4]); lt.append(x[4:7])
            root=get('<3f'); pel=get('<3f'); _finite_values((*root, *pel), 'translation'); ft,mask=get('<IQ'); frames.append({'local_rotations':lq,'local_translations':lt,'root_translation':root,'pelvis_translation':pel,'tags':ft,'contacts':mask})
        clips.append({'name':nm,'fps':fps,'tags':tags,'frames':frames})
    if p!=len(b): raise ValueError('trailing SMMDB bytes')
    return {'skeleton':{'names':names,'parents':parents,'ids':ids,'rest_local_rotations':rq,'rest_local_translations':rt},'clips':clips}
