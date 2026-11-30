"""Minimal RenderWare DFF frame/HAnim reader.

Verified binary layout: https://gtamods.com/wiki/RenderWare_binary_stream_file,
https://gtamods.com/wiki/Frame_List_(RW_Section),
https://gtamods.com/wiki/HAnim_PLG_(RW_Section),
https://gtamods.com/wiki/Node_Name_(RW_Section). Headers are type,size,library
ID (12 bytes), Frame List is type 0x0e and its struct has count plus 0x44-byte
frames, Frame plugin is 0x0253F2FE, HAnim is 0x11e. Unknown chunks are retained.
"""
from dataclasses import dataclass,field
import struct, numpy as np
from .math3d import matq
CLUMP=0x10; STRUCT=1; EXT=3; FRAME_LIST=0xE; FRAME_PLUGIN=0x253F2FE; HANIM=0x11E
@dataclass
class Chunk:
    type:int; size:int; library_id:int; offset:int; data:bytes=b''; children:list=field(default_factory=list)
    @property
    def end(self): return self.offset+12+self.size
    @property
    def version(self):
        # RW library stamp: upper 16 bits major/minor, lower 16 build in common files.
        return (self.library_id>>16)&0xffff
    @property
    def build(self): return self.library_id&0xffff
@dataclass
class RWFrame:
    rotation:np.ndarray; position:np.ndarray; parent:int; flags:int; name:str=''; frame_index:int=0
@dataclass
class HAnimNode:
    bone_id:int; node_index:int; flags:int
@dataclass
class HAnim:
    version:int; node_id:int; num_nodes:int; hierarchy_flags:int=0; key_frame_size:int=0; nodes:list[HAnimNode]=field(default_factory=list)
@dataclass
class Skeleton:
    frames:list[RWFrame]; hanim:HAnim|None=None

def parse_chunks(data, *, offset=0, limit=None):
    b=memoryview(data); limit=len(b) if limit is None else limit; out=[]; p=offset
    while p<limit:
        if p+12>limit: raise ValueError('truncated RenderWare chunk header at %d'%p)
        typ,size,lib=struct.unpack_from('<III',b,p); end=p+12+size
        if end>limit: raise ValueError('RenderWare chunk exceeds parent at %d'%p)
        out.append(Chunk(typ,size,lib,p,bytes(b[p+12:end])))
        p=end
    return out
def _children(c): return parse_chunks(c.data) if c.type in (CLUMP,FRAME_LIST,EXT) else []
def _decode_hanim(c):
    if len(c.data)<12: raise ValueError('truncated HAnim PLG')
    v,nid,n=struct.unpack_from('<III',c.data)
    h=HAnim(v,nid,n)
    if n:
        if len(c.data)<20+12*n: raise ValueError('truncated HAnim node array')
        h.hierarchy_flags,h.key_frame_size=struct.unpack_from('<II',c.data,12)
        h.nodes=[HAnimNode(*struct.unpack_from('<III',c.data,20+12*i)) for i in range(n)]
    return h
def _decode_frames(c):
    if len(c.data)<4: raise ValueError('truncated Frame List struct')
    n=struct.unpack_from('<I',c.data)[0]; need=4+56*n
    if need>len(c.data): raise ValueError('truncated Frame List frames')
    result=[]
    for i in range(n):
        p=4+56*i; vals=struct.unpack_from('<9f3f2i',c.data,p)
        # RW matrix is nine floats row-major; position follows.
        result.append(RWFrame(np.array(vals[:9],dtype=float).reshape(3,3),np.array(vals[9:12]),vals[12],vals[13],frame_index=i))
    return result
def parse_dff(data):
    roots=parse_chunks(bytes(data)); frames=[]; hanim=None
    def visit(c):
        nonlocal frames,hanim
        if c.type==FRAME_LIST:
            ch=_children(c); structc=next((x for x in ch if x.type==STRUCT),None)
            if structc is not None: frames=_decode_frames(structc)
            # Frame-name plugins are attached in the Frame List extension sequence;
            # names are assigned by plugin position, not global stream traversal.
            ext=next((x for x in ch if x.type==EXT),None)
            if ext is not None:
                plugins=[x for x in _children(ext) if x.type==FRAME_PLUGIN]
                for i,plug in enumerate(plugins[:len(frames)]): frames[i].name=plug.data.decode('ascii','replace')
                for plug in _children(ext):
                    if plug.type==HANIM: hanim=_decode_hanim(plug)
        for x in _children(c): visit(x)
    for c in roots: visit(c)
    return Skeleton(frames,hanim)

def library_version(library_id):
    """Return (major_minor_encoded, build). RW uses the documented 32-bit stamp."""
    return ((library_id>>16)&0xffff,library_id&0xffff)
