"""RenderWare DFF reader.

Layout references (verified):
* https://gtamods.com/wiki/RenderWare_binary_stream_file (12-byte LE chunks)
* https://gtamods.com/wiki/RpGeometry (triangle order v2,v1,material,v3 and geometry fields)
* https://gtamods.com/wiki/Bin_Mesh_PLG_(RW_Section) (0x50E mesh records)
* https://gtamods.com/wiki/RpMaterial (material/texture fields)

The parser is intentionally defensive: unknown chunks are retained/skipped and only
platform-independent (non-native) geometry is decoded.
"""
from __future__ import annotations
from dataclasses import dataclass, field
import io, struct
import numpy as np

CLUMP=0x10; STRUCT=1; FRAME_LIST=0x0E; GEOMETRY_LIST=0x1A; GEOMETRY=0x0F
MATERIAL_LIST=8; MATERIAL=7; TEXTURE=6; ATOMIC=0x14; EXTENSION=3; BIN_MESH=0x50E
NIGHT_COLORS=0x253F2F9
TWO_DFX=0x253F2F8
FRAME_EXTENSION=0x253F2FE
REFLECTION_MATERIAL=0x253F2FC
SPECULAR_MATERIAL=0x253F2F6
SKIN_PLG=0x116
MATERIAL_EFFECTS=0x120
# RpGeometry flags from https://gtamods.com/wiki/RpGeometry
TRISTRIP=0x1; POSITIONS=0x2; TEXTURED=0x4; PRELIT=0x8; NORMALS=0x10; LIGHT=0x20; MODULATEMATERIALCOLOR=0x40; TEXTURED2=0x80; NATIVE=0x01000000
TEXTURE2=TEXTURED2

@dataclass
class Chunk:
    type: int; size: int; library_id: int; data: bytes; children: list['Chunk']=field(default_factory=list)
    @property
    def version(self): return decode_library_id(self.library_id)

def decode_library_id(raw:int)->dict:
    """Decode the packed RW library stamp.

    RenderWare stores ``(major << 16) | (minor << 8) | revision`` in a
    non-obvious bit layout.  For example, 3.6.0.3 is stamped
    ``0x1803ffff`` and decodes to version code ``0x36003``.
    """
    raw &= 0xffffffff
    # rwLIBRARYIDFROMVERSION(v) = ((v & 0x3ff00) << 14) |
    # ((v & 0x3f) << 16) | 0xffff.  Invert that encoding.
    version = (((raw >> 14) & 0x3ff00) | (((raw >> 16) & 0x3f) << 16) |
               ((raw >> 16) & 0x3f))
    return {'raw':raw, 'major':(version >> 16) & 0xff,
            'minor':(version >> 12) & 0xf, 'revision':(version >> 8) & 0xf,
            'build':version & 0xff, 'version':version}

def _chunks(data:bytes, start=0, end=None):
    end=len(data) if end is None else end; p=start
    while p+12<=end:
        typ,size,lib=struct.unpack_from('<III',data,p); p+=12
        if size<0 or p+size>end: raise ValueError(f'invalid chunk {typ:#x} size {size}')
        payload=data[p:p+size]; p+=size
        # Container chunks generally contain child chunks. Decode opportunistically.
        children=[]
        if typ in (CLUMP,FRAME_LIST,GEOMETRY_LIST,GEOMETRY,MATERIAL_LIST,MATERIAL,TEXTURE,EXTENSION,ATOMIC):
            children=list(_chunks(payload))
            if payload and not children and typ in (CLUMP,FRAME_LIST,GEOMETRY_LIST,GEOMETRY,MATERIAL_LIST,MATERIAL,TEXTURE,EXTENSION,ATOMIC):
                raise ValueError(f'malformed children in chunk {typ:#x}')
        yield Chunk(typ,size,lib,payload,children)
    if p != end and end-p>0: raise ValueError('trailing bytes in chunk container')

def read_chunks(data:bytes)->list[Chunk]: return list(_chunks(data))
def _first(ch,c): return next((x for x in ch if x.type==c),None)
def _all(ch,c): return [x for x in ch if x.type==c]
def _cstring(b): return b.split(b'\0',1)[0].decode('utf-8','replace')

def _strip_to_triangles(indices):
    out=[]
    for i in range(len(indices)-2):
        a,b,c=map(int,indices[i:i+3])
        if i&1: a,b=b,a
        if a==b or b==c or a==c: continue
        out.append((a,b,c))
    return np.asarray(out,dtype=np.uint32).reshape((-1,3)) if out else np.empty((0,3),np.uint32)

@dataclass
class Mesh:
    indices: np.ndarray
    material: int
    strip: bool=False

@dataclass
class MaterialInfo:
    color: np.ndarray=field(default_factory=lambda: np.array([255,255,255,255],dtype=np.uint8))
    texture: str|None=None
    mask: str|None=None
    filtering: int=0
    addressing_u: int=0
    addressing_v: int=0

@dataclass
class Geometry:
    flags:int; vertices:np.ndarray; indices:np.ndarray; material_ids:np.ndarray
    uvs:np.ndarray|None=None; colors:np.ndarray|None=None; normals:np.ndarray|None=None
    bounds_center:np.ndarray|None=None; bounds_radius:float=0.0
    materials:list[MaterialInfo]=field(default_factory=list); meshes:list[Mesh]=field(default_factory=list)
    night_colors:np.ndarray|None=None
    format_raw:int=0; num_morph_targets:int=1
    morph_targets:list[dict]=field(default_factory=list)
    extensions:dict[int,list[bytes]]=field(default_factory=dict)

@dataclass
class Frame:
    matrix:np.ndarray; position:np.ndarray; parent:int; flags:int
@dataclass
class Atomic:
    frame:int; geometry:int; flags:int=0
@dataclass
class DFF:
    geometries:list[Geometry]=field(default_factory=list); frames:list[Frame]=field(default_factory=list)
    atomics:list[Atomic]=field(default_factory=list); library_id:int=0

class DFFReader:
    def read(self, source)->DFF:
        data=source.read() if hasattr(source,'read') else bytes(source)
        roots=read_chunks(data)
        clump=next((c for c in roots if c.type==CLUMP), None)
        if clump is None: raise ValueError('not a RenderWare clump')
        out=DFF(library_id=clump.library_id)
        cs=clump.children
        fl=_first(cs,FRAME_LIST)
        if fl:
            st=_first(fl.children,STRUCT) or fl
            out.frames=self._frames(st.data)
        gl=_first(cs,GEOMETRY_LIST)
        if gl:
            for gc in _all(gl.children,GEOMETRY): out.geometries.append(self._geometry(gc))
        for ac in _all(cs,ATOMIC):
            st=_first(ac.children,STRUCT) or ac
            if len(st.data)>=16:
                f,g,flags,_=struct.unpack_from('<4I',st.data)
                out.atomics.append(Atomic(f,g,flags))
        return out
    def _frames(self,b):
        if len(b)<4:return []
        n=struct.unpack_from('<I',b)[0]; p=4; result=[]
        for _ in range(n):
            if p+56>len(b): break
            m=np.array(struct.unpack_from('<9f',b,p),np.float32).reshape(3,3); pos=np.array(struct.unpack_from('<3f',b,p+36),np.float32)
            parent,flags=struct.unpack_from('<2i',b,p+48); result.append(Frame(m,pos,parent,flags)); p+=56
        return result
    def _geometry(self,gc):
        st=_first(gc.children,STRUCT)
        if st is None: raise ValueError('geometry has no Struct')
        b=st.data
        if len(b)<16: raise ValueError('short geometry struct')
        fmt,nt,nv,nm=struct.unpack_from('<4I',b,0); p=16
        def need(n, label):
            if n < 0 or p + n > len(b): raise ValueError(f'truncated Geometry Struct while reading {label}')
        if fmt & NATIVE:
            raise ValueError('native RenderWare geometry is unsupported; platform-independent Geometry is required')
        if not (fmt & POSITIONS):
            raise ValueError('Geometry has no vertex positions (rpGEOMETRYPOSITIONS is clear)')
        old=st.version['version'] < 0x34000
        # Pre-3.4 geometry structs carry ambient/diffuse/specular floats before
        # the optional prelit/UV/triangle data.  3.6.0.3 (0x1803ffff) is new.
        if old:
            need(12,'legacy surface properties'); p+=12
        flags=fmt; uv_count=(fmt>>16)&0xff
        if not uv_count:
            uv_count=2 if (flags&TEXTURED2) else (1 if flags&TEXTURED else 0)
        colors=None
        if flags&PRELIT:
            need(nv*4,'prelit colors'); colors=np.frombuffer(b,dtype=np.uint8,count=nv*4,offset=p).copy().reshape(nv,4); p+=nv*4
        uvs=None
        # numTexSets is authoritative when supplied; old files infer it from
        # TEXTURED/TEXTURED2.  Do not accidentally consume UVs for untextured data.
        if uv_count and (flags&(TEXTURED|TEXTURED2)):
            need(nv*uv_count*8,'texture coordinates'); uvs=np.frombuffer(b,dtype='<f4',count=nv*2*uv_count,offset=p).copy().reshape(nv,uv_count,2); p+=nv*uv_count*8
        need(nt*8,'triangles'); tri_raw=np.frombuffer(b,dtype='<u2',count=nt*4,offset=p).copy().reshape(-1,4); p+=nt*8
        # Exact RpTriangle order is vertex2, vertex1, materialId, vertex3.
        indices=tri_raw[:,[0,1,3]].astype(np.uint32) if nt else np.empty((0,3),np.uint32)
        if len(indices) and indices.max()>=nv: raise ValueError('triangle vertex index out of range')
        mids=tri_raw[:,2].astype(np.uint32) if nt else np.empty(0,np.uint32)
        morph=[]; center=np.zeros(3,np.float32); radius=0.; verts=np.empty((0,3),np.float32); norms=None
        # Every morph target has its own sphere and hasVertices/hasNormals flags.
        # Keep all targets for callers, while exposing target zero via the legacy
        # Geometry vertices/normals fields.
        for mi in range(nm):
            need(24,f'morph target {mi} header')
            mc=np.array(struct.unpack_from('<3f',b,p),np.float32); mr=float(struct.unpack_from('<f',b,p+12)[0]); hv,hn=struct.unpack_from('<2I',b,p+16); p+=24
            mv=None; mn=None
            # A number of pre-3.4 exporters wrote the arrays unconditionally
            # while leaving both presence words zero.  Accept this unambiguous
            # legacy shape for target zero, but honor the flags for conforming
            # streams and later targets.
            legacy_arrays=(mi==0 and not hv and p+nv*12+(nv*12 if (flags&NORMALS) else 0)<=len(b) and nm==1)
            if hv or legacy_arrays:
                need(nv*12,f'morph target {mi} vertices'); mv=np.frombuffer(b,dtype='<f4',count=nv*3,offset=p).copy().reshape(nv,3); p+=nv*12
            if hn or legacy_arrays:
                need(nv*12,f'morph target {mi} normals'); mn=np.frombuffer(b,dtype='<f4',count=nv*3,offset=p).copy().reshape(nv,3); p+=nv*12
            morph.append({'center':mc,'radius':mr,'has_vertices':bool(hv),'has_normals':bool(hn),'vertices':mv,'normals':mn})
        if morph:
            first=morph[0]; center=first['center']; radius=first['radius']; verts=first['vertices'] if first['vertices'] is not None else np.empty((0,3),np.float32); norms=first['normals']
        # A target may legally omit positions (hasVertices=0); retain an empty
        # vertex array rather than consuming bytes that belong to the next chunk.
        mats=[]; ml=_first(gc.children,MATERIAL_LIST)
        if ml:
            lst=_first(ml.children,STRUCT)
            if lst and len(lst.data)>=4:
                cnt=struct.unpack_from('<I',lst.data)[0]
                refs=list(struct.unpack_from('<'+('i'*cnt),lst.data,4)) if len(lst.data)>=4+cnt*4 else [-1]*cnt
                base=[self._material(mc) for mc in _all(ml.children,MATERIAL)]
                inline=0
                for r in refs:
                    if r < 0:
                        # -1 means that the next Material chunk is an inline
                        # definition; it is not an index into the material list.
                        mats.append(base[inline] if inline<len(base) else MaterialInfo()); inline+=1
                    elif r < len(base):
                        mats.append(base[r])
                    else:
                        mats.append(MaterialInfo())
        meshes=[]; night=None; extensions={}
        ex=_first(gc.children,EXTENSION)
        if ex:
            for x in ex.children:
                raw=x.data; q=_first(x.children,STRUCT)
                if q: raw=q.data
                extensions.setdefault(x.type,[]).append(raw)
                if x.type==BIN_MESH: meshes=self._binmesh(raw, bool(flags&TRISTRIP))
                elif x.type==NIGHT_COLORS and len(raw)>=nv*4:
                    night=np.frombuffer(raw,dtype=np.uint8,count=nv*4).copy().reshape(nv,4)
        if not meshes:
            for mid in sorted(set(map(int,mids))): meshes.append(Mesh(indices=indices[mids==mid].reshape(-1),material=mid,strip=False))
        return Geometry(flags,verts,indices,mids,uvs,colors,norms,center,radius,mats,meshes,night,fmt,nm,morph,extensions)
    def _material(self,mc):
        st=_first(mc.children,STRUCT); color=np.array([255,255,255,255],np.uint8)
        if st and len(st.data)>=8: color=np.frombuffer(st.data,dtype=np.uint8,count=4,offset=4).copy()
        tex=None; mask=None; filtering=address_u=address_v=0; tc=_first(mc.children,TEXTURE)
        if tc:
            ts=_first(tc.children,STRUCT) or tc
            # Texture Struct is filterAddressing (u32), name[32], mask[32].
            if len(ts.data)>=68:
                packed=struct.unpack_from('<I',ts.data,0)[0]; filtering=packed&0xf; address_u=(packed>>8)&0xf; address_v=(packed>>12)&0xf
                tex=_cstring(ts.data[4:36]); mask=_cstring(ts.data[36:68])
            elif len(ts.data)>=64:
                # Compact legacy fixtures omit filterAddressing.
                tex=_cstring(ts.data[:32]); mask=_cstring(ts.data[32:64])
        return MaterialInfo(color,tex,mask,filtering,address_u,address_v)
    def _binmesh(self,b,strip):
        if len(b)<12: raise ValueError('truncated Bin Mesh PLG header')
        f,n,total=struct.unpack_from('<3I',b); p=12; out=[]
        for _ in range(n):
            if p+8>len(b): raise ValueError('truncated Bin Mesh PLG mesh header')
            ni,mat=struct.unpack_from('<2I',b,p); p+=8
            if p+4*ni>len(b): raise ValueError('truncated Bin Mesh PLG indices')
            ix=np.frombuffer(b,dtype='<u4',count=ni,offset=p).copy(); p+=4*ni
            is_strip=bool(f&1 or strip)
            if not is_strip and ni%3: raise ValueError('Bin Mesh PLG tri-list index count is not divisible by 3')
            out.append(Mesh(_strip_to_triangles(ix) if is_strip else ix.reshape(-1,3),mat,is_strip))
        if p != len(b): raise ValueError('trailing bytes in Bin Mesh PLG')
        return out

def read_dff(source): return DFFReader().read(source)

def read_dff_from_img(archive_path, name):
    """Read one DFF entry through the workspace satools IMG reader.

    satools is imported lazily from the sibling ``remaster/tools/satools`` package
    when present; callers may also put their own satools package on sys.path.
    No archive data is copied into this package.
    """
    import sys
    try:
        from satools.img import IMGArchive
    except ImportError:
        from pathlib import Path as _Path
        root=str(_Path(__file__).resolve().parents[2]/'satools')
        if root not in sys.path: sys.path.insert(0,root)
        from satools.img import IMGArchive
    with IMGArchive(archive_path) as img:
        return read_dff(img.read(name))
