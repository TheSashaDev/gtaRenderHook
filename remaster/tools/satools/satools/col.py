"""GTA collision archive reader for COLL/COL2/COL3/COL4.

Primary references: https://gtamods.com/wiki/Collision_File and
https://gta-reversed.github.io/gta-reversed/ColHelpers_8h_source.html . The
reference specifies 4-byte FourCC, uint32 size (bytes after the size field), a
22-byte model name, uint16 model id and 40-byte bounds. COL2+ offsets are
relative to the byte immediately after the FourCC (absolute file offset + 4).
COL2+ vertices are signed int16 divided by 128 and faces are uint16 indices,
material uint8, light uint8. COLL uses float vertices and uint32 indices.
"""
from __future__ import annotations
from dataclasses import dataclass
import struct

class COLError(ValueError): pass
@dataclass(frozen=True)
class Bounds:
    minimum: tuple[float,float,float]; maximum: tuple[float,float,float]
    center: tuple[float,float,float]; radius: float
@dataclass(frozen=True)
class Sphere:
    center: tuple[float,float,float]; radius: float; material: int=0; light: int=0
@dataclass(frozen=True)
class Box:
    minimum: tuple[float,float,float]; maximum: tuple[float,float,float]; material: int=0; light: int=0
@dataclass(frozen=True)
class Face:
    indices: tuple[int,int,int]; material: int; light: int
@dataclass(frozen=True)
class ColModel:
    fourcc: str; name: str; model_id: int; size: int; bounds: Bounds
    spheres: tuple[Sphere,...]; boxes: tuple[Box,...]; vertices: tuple[tuple[float,float,float],...]
    faces: tuple[Face,...]; shadow_vertices: tuple[tuple[float,float,float],...]=()
    shadow_faces: tuple[Face,...]=(); flags: int=0
    @property
    def triangle_samples(self):
        return tuple((self.vertices[f.indices[0]],self.vertices[f.indices[1]],self.vertices[f.indices[2]],f.material) for f in self.faces)
@dataclass(frozen=True)
class ColArchive:
    models: tuple[ColModel,...]
    def by_name(self,name): return tuple(m for m in self.models if m.name.casefold()==name.casefold())
    def by_id(self,model_id): return tuple(m for m in self.models if m.model_id==model_id)

def _vec(b,off,fmt='3f'):
    return tuple(struct.unpack_from('<'+fmt,b,off))
def _bounds(b,o,version):
    # COLL: radius, center, min, max. COL2+: min,max,center,radius.
    if o+40>len(b): raise COLError('truncated collision bounds')
    if version==1:
        r,=struct.unpack_from('<f',b,o); c=_vec(b,o+4); mn=_vec(b,o+16); mx=_vec(b,o+28)
    else:
        mn=_vec(b,o); mx=_vec(b,o+12); c=_vec(b,o+24); r,=struct.unpack_from('<f',b,o+36)
    return Bounds(mn,mx,c,r)

def _surface(b,o):
    # All known versions use material, flag/unused, brightness/unused, light.
    return b[o], b[o+3]

def _parse_v1(b,start,end,name,mid,size,bounds):
    o=start
    def take(fmt, count, unit):
        nonlocal o
        if o+4>end: raise COLError('truncated COLL count')
        n,=struct.unpack_from('<I',b,o); o+=4
        if o+n*unit>end: raise COLError('truncated COLL array')
        out=[struct.unpack_from('<'+fmt,b,o+i*unit) for i in range(n)]; o+=n*unit; return out
    # Parse explicitly; COLL arrays are sequential and count-prefixed.
    o=start
    n,=struct.unpack_from('<I',b,o); o+=4; spheres=[]
    if o+n*20>end: raise COLError('truncated COLL spheres')
    for i in range(n):
        r,*rest=struct.unpack_from('<f3f4B',b,o+i*20); spheres.append(Sphere(tuple(rest[:3]),r,rest[3],rest[6]))
    o+=n*20
    if o+4>end: raise COLError('truncated COLL unknown count')
    _,=struct.unpack_from('<I',b,o); o+=4
    if o+4>end: raise COLError('truncated COLL box count')
    n,=struct.unpack_from('<I',b,o); o+=4; boxes=[]
    if o+n*28>end: raise COLError('truncated COLL boxes')
    for i in range(n):
        vals=struct.unpack_from('<6f4B',b,o+i*28); boxes.append(Box(tuple(vals[:3]),tuple(vals[3:6]),vals[6],vals[9]))
    o+=n*28
    if o+4>end: raise COLError('truncated COLL vertex count')
    n,=struct.unpack_from('<I',b,o); o+=4
    if o+n*12>end: raise COLError('truncated COLL vertices')
    verts=tuple(_vec(b,o+i*12) for i in range(n)); o+=n*12
    if o+4>end: raise COLError('truncated COLL face count')
    n,=struct.unpack_from('<I',b,o); o+=4
    if o+n*16>end: raise COLError('truncated COLL faces')
    faces=[]
    for i in range(n):
        a,c,d=struct.unpack_from('<3I',b,o+i*16); mat,light=b[o+i*16+12],b[o+i*16+15]; faces.append(Face((a,c,d),mat,light))
    return ColModel('COLL',name,mid,size,bounds,tuple(spheres),tuple(boxes),verts,tuple(faces))

def _parse_v2(b,start,end,fourcc,name,mid,size,bounds):
    # COL2/3/4 body header (after the common 72-byte header).
    if start+36>end: raise COLError('truncated COL2+ header')
    ns,nb,nf,nlines,pad,flags=struct.unpack_from('<HHHBBI',b,start)
    offsets=struct.unpack_from('<6I',b,start+12)
    o=start+36; nshadow=sv=sf=0
    if fourcc in ('COL3','COL4'):
        if o+12>end: raise COLError('truncated COL3 shadow header')
        nshadow,sv,sf=struct.unpack_from('<3I',b,o); o+=12
    if fourcc=='COL4':
        if o+4>end: raise COLError('truncated COL4 header')
        o+=4
    base=4                         # offsets are relative to after FourCC
    def span(idx,n,unit):
        off=offsets[idx]
        if n==0: return b''
        a=base+off
        if a<0 or n > (end-a)//unit: raise COLError('COL offset outside model')
        return b[a:a+n*unit]
    spheres=[]
    q=span(0,ns,20)
    for i in range(ns):
        z=q[i*20:(i+1)*20]; c=struct.unpack_from('<3f',z,0); r,=struct.unpack_from('<f',z,12)
        spheres.append(Sphere(c,r,z[16],z[19]))
    boxes=[]; q=span(1,nb,28)
    for i in range(nb):
        z=struct.unpack_from('<6f4B',q,i*28); boxes.append(Box(tuple(z[:3]),tuple(z[3:6]),z[6],z[9]))
    voff=base+offsets[3]; foff=base+offsets[4]
    if not (0 <= voff <= foff <= end): raise COLError('invalid COL vertex/face offsets')
    # Face groups sit immediately before the face array and are discoverable
    # from the uint32 count at foff-4 (the format has no group offset).
    group_start=foff
    ng=0
    if flags & 8:
        if foff < 4: raise COLError('invalid COL face-group offset')
        ng,=struct.unpack_from('<I',b,foff-4)
        if ng > (foff-4)//28: raise COLError('invalid COL face-group count')
        group_start=foff-4-ng*28
        if group_start < voff: raise COLError('invalid COL face-group span')
    # Vertex arrays are followed by 2-byte alignment padding when needed.
    nv=None
    for candidate in range(0,(group_start-voff)//6+1):
        used=6*candidate
        aligned=used + (2 if used%4 else 0)
        if voff+aligned==group_start or voff+used==group_start: nv=candidate; break
    if nv is None: raise COLError('invalid COL vertex padding/face-group span')
    vraw=span(3,nv,6)
    fraw=span(4,nf,8); faces=[]; maxidx=-1
    for i in range(nf):
        a,c,d,mat,light=struct.unpack_from('<3H2B',fraw,i*8)
        faces.append(Face((a,c,d),mat,light)); maxidx=max(maxidx,a,c,d)
    if maxidx >= nv: raise COLError('COL face index outside vertex array')
    verts=tuple(tuple(x/128.0 for x in struct.unpack_from('<3h',vraw,i*6)) for i in range(nv))
    sverts=(); sfaces=()
    if fourcc in ('COL3','COL4') and nshadow:
        sva=base+sv; sfa=base+sf
        if not (voff <= sva <= sfa <= end): raise COLError('invalid COL3 shadow offsets')
        # Shadow vertex count is similarly inferred, with face count explicit.
        snv=None
        for candidate in range(0,(sfa-sva)//6+1):
            used=6*candidate; aligned=used+(2 if used%4 else 0)
            if sva+aligned==sfa or sva+used==sfa: snv=candidate; break
        if snv is None: raise COLError('invalid COL3 shadow vertex padding')
        svraw=b[sva:sva+snv*6]
        sfraw=b[sfa:sfa+nshadow*8]
        if len(sfraw)!=nshadow*8: raise COLError('truncated COL3 shadow faces')
        sverts=tuple(tuple(x/128.0 for x in struct.unpack_from('<3h',svraw,i*6)) for i in range(snv))
        ss=[]
        for i in range(nshadow):
            a,c,d=struct.unpack_from('<3H',sfraw,i*8); mat,light=sfraw[i*8+6:i*8+8]
            if max(a,c,d)>=snv: raise COLError('COL3 shadow index outside vertex array')
            ss.append(Face((a,c,d),mat,light))
        sfaces=tuple(ss)
    return ColModel(fourcc,name,mid,size,bounds,tuple(spheres),tuple(boxes),verts,tuple(faces),sverts,sfaces,flags)

def parse(data) -> ColArchive:
    b=bytes(data); models=[]; o=0
    while o<len(b):
        if o+8>len(b): raise COLError('truncated collision entry header')
        fourcc=b[o:o+4].decode('ascii','replace')
        if fourcc not in {'COLL','COL2','COL3','COL4'}: raise COLError(f'unknown collision FourCC {fourcc!r}')
        size,=struct.unpack_from('<I',b,o+4); end=o+8+size
        if end>len(b) or end<o+72: raise COLError('collision entry size outside archive')
        name=b[o+8:o+30].split(b'\0',1)[0].decode('latin1','replace'); mid,=struct.unpack_from('<H',b,o+30)
        ver=1 if fourcc=='COLL' else 2; bounds=_bounds(b,o+32,ver)
        model=_parse_v1(b,o+72,end,name,mid,size,bounds) if ver==1 else _parse_v2(b,o+72,end,fourcc,name,mid,size,bounds)
        models.append(model); o=end
    return ColArchive(tuple(models))
