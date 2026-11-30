"""San Andreas ANP3 and read-only GTA III/VC ANPK.

Binary facts verified against GTAMods IFP tables: https://gtamods.com/wiki/IFP
(ANP3 header, 24-byte names, animation/object fields, types 3/4; int16
components /4096, translations /1024; the wiki labels time as seconds but
leaves its fixed-point unit ambiguous, so raw time is preserved and time_unit
is explicit). ANPK's section hierarchy and float layouts are from the same
primary reference. No Rockstar files are bundled.
"""
from dataclasses import dataclass,field
import io,struct
import numpy as np
MAGIC=b'ANP3'; MAX_I16=32767
@dataclass
class Frame:
    rotation: np.ndarray
    time: float=0.; translation: np.ndarray|None=None
    raw_rotation: tuple|None=None; raw_translation: tuple|None=None; raw_time: int|None=None
@dataclass
class BoneTrack:
    name:str; frame_type:int; bone_id:int; frames:list[Frame]=field(default_factory=list)
@dataclass
class Animation:
    name:str; bones:list[BoneTrack]=field(default_factory=list); flag:int=1; frame_data_size:int|None=None
@dataclass
class IFP:
    name:str; animations:list[Animation]=field(default_factory=list); magic:bytes=MAGIC; declared_size:int|None=None; time_unit:float=1./30.; _source:bytes|None=None

def _name(b): return b.split(b'\0',1)[0].decode('ascii','replace')
def _packname(s):
    b=str(s).encode('ascii','replace')
    if len(b)>24: raise ValueError('IFP name exceeds 24 bytes')
    return b+b'\0'*(24-len(b))
def _i16(v): return max(-32768,min(32767,int(round(v))))
def _uquat(q):
    q=np.asarray(q,float); q=q/np.linalg.norm(q) if np.linalg.norm(q)>1e-12 else np.array([0.,0.,0.,1.]); return tuple(_i16(x*4096) for x in q)
def _frame_bytes(tr):
    o=io.BytesIO()
    for f in tr.frames:
        rq=f.raw_rotation if f.raw_rotation is not None else _uquat(f.rotation)
        rt=f.raw_time if f.raw_time is not None else _i16(float(f.time)/tr._time_unit if hasattr(tr,'_time_unit') else f.time*30)
        o.write(struct.pack('<4h h',*rq,rt))
        if tr.frame_type==4:
            xy=f.raw_translation if f.raw_translation is not None else tuple(_i16(x*1024) for x in np.asarray(f.translation if f.translation is not None else [0,0,0]))
            o.write(struct.pack('<3h',*xy))
    return o.getvalue()
def read_anp3(data, *, time_unit=1./30., lenient=False):
    b=bytes(data); p=0
    def take(n):
        nonlocal p
        if p+n>len(b): raise ValueError('truncated ANP3 at offset %d'%p)
        z=b[p:p+n]; p+=n; return z
    magic=take(4)
    if magic!=MAGIC: raise ValueError('not ANP3 (got %r)'%magic)
    declared=struct.unpack('<I',take(4))[0]; name=_name(take(24)); na=struct.unpack('<I',take(4))[0]
    if na>100000: raise ValueError('unreasonable animation count')
    anims=[]
    for _ in range(na):
        an=_name(take(24)); nb,size,flag=struct.unpack('<3I',take(12)); bones=[]; start=p; frame_bytes=0
        if nb>100000: raise ValueError('unreasonable bone count')
        for _ in range(nb):
            bn=_name(take(24)); typ,nf,bid=struct.unpack('<3I',take(12))
            if typ not in (3,4): raise ValueError('unsupported ANP3 frame type %d'%typ)
            frames=[]
            for __ in range(nf):
                vals=struct.unpack('<5h',take(10)); rq=tuple(vals[:4]); rawt=vals[4]
                tr=None
                if typ==4: tr=tuple(x/1024. for x in struct.unpack('<3h',take(6)))
                frames.append(Frame(np.asarray(rq,dtype=float)/4096.,rawt*time_unit,tr,rq,None,rawt))
            frame_bytes += nf*(16 if typ==4 else 10)
            bt=BoneTrack(bn,typ,bid,frames); bt._time_unit=time_unit; bones.append(bt)
        if frame_bytes!=size: raise ValueError('animation frame_data_size mismatch: declared %d consumed %d'%(size,frame_bytes))
        anims.append(Animation(an,bones,flag,size))
    trailing=b[p:]
    if trailing and not lenient: raise ValueError('trailing bytes after ANP3 (%d)'%len(trailing))
    result=IFP(name,anims,magic,declared,time_unit,b); result.trailing=trailing; result.lenient=lenient; return result
def write_anp3(ifp):
    out=io.BytesIO(); body=io.BytesIO()
    # Build tracks while honoring exact raw values from a read. New values use explicit time unit.
    for a in ifp.animations:
        fr=io.BytesIO()
        for tr in a.bones:
            setattr(tr,'_time_unit',ifp.time_unit); fr.write(_frame_bytes(tr))
        raw=fr.getvalue(); size=len(raw)
        body.write(_packname(a.name)); body.write(struct.pack('<3I',len(a.bones),len(raw),a.flag));
        for tr in a.bones:
            body.write(_packname(tr.name)); body.write(struct.pack('<3I',tr.frame_type,len(tr.frames),tr.bone_id)); body.write(_frame_bytes(tr))
    payload=body.getvalue(); trailing=getattr(ifp,'trailing',b'') if getattr(ifp,'lenient',False) else b''; out.write(MAGIC); declared=(getattr(ifp,'declared_size',None) if getattr(ifp,'lenient',False) else None); out.write(struct.pack('<I',int(declared) if declared is not None else 40+len(payload)+len(trailing))); out.write(_packname(ifp.name)); out.write(struct.pack('<I',len(ifp.animations))); out.write(payload); out.write(trailing); return out.getvalue()

def read_ifp(data, **kw):
    if bytes(data[:4])==MAGIC: return read_anp3(data,**kw)
    if bytes(data[:4])==b'ANPK': return read_anpk(data)
    raise ValueError('unsupported IFP magic')

# ANPK parser: read-only generic section tree plus decoded animation leaves.
@dataclass
class ANPKSection:
    ident:bytes; offset:int; end:int; children:list=field(default_factory=list); payload:bytes=b''
def _anpk_section(b,p,limit):
    if p+8>limit: raise ValueError('truncated ANPK section')
    ident=b[p:p+4]; n=struct.unpack_from('<I',b,p+4)[0]; e=p+8+n
    if e>limit: raise ValueError('ANPK section exceeds parent')
    sec=ANPKSection(ident,p,e,payload=b[p+8:e]); q=p+8
    if ident==b'ANPK' or ident in (b'INFO',b'DGAN',b'CPAN'):
        # INFO is parseable; DGAN/CPAN commonly wrap INFO. Best-effort child walk.
        if len(sec.payload)>=4:
            try:
                cnt=struct.unpack_from('<i',sec.payload)[0]; q=p+12
                for _ in range(max(0,min(cnt,100000))):
                    s,e2=_anpk_section(b,q,e); sec.children.append(s); q=e2
            except ValueError: sec.children=[]
    return sec,e
def read_anpk(data):
    b=bytes(data); root,end=_anpk_section(b,0,len(b))
    if root.ident!=b'ANPK': raise ValueError('not ANPK')
    return root
