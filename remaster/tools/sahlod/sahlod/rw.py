from __future__ import annotations
import struct
from pathlib import Path
import numpy as np

# RenderWare 3.6 little-endian stream chunks.  This writer intentionally emits
# platform-independent Geometry; SA accepts it and satools/samesh can round-trip it.
LIB=0x1803FFFF
CLUMP=0x10; STRUCT=1; FRAME_LIST=0x0E; GEOMETRY_LIST=0x1A; GEOMETRY=0x0F
MATERIAL_LIST=8; MATERIAL=7; TEXTURE=6; ATOMIC=0x14; EXTENSION=3; BIN_MESH=0x50E
TRISTRIP=1; POSITIONS=2; TEXTURED=4; PRELIT=8; NORMALS=16; TEXTURED2=128

def chunk(t,p,lib=LIB): return struct.pack('<III',t,len(p),lib)+p
def _str(s,n=32): return str(s or '')[:n-1].encode('latin-1','replace').ljust(n,b'\0')
def _material(m):
    col=np.asarray(getattr(m,'color',[255,255,255,255]),np.uint8).reshape(-1)[:4]
    if len(col)<4: col=np.pad(col,(0,4-len(col)),constant_values=255)
    # flags, RGBA, ambient/diffuse/specular; SA's reader only needs RGBA.
    st=struct.pack('<I',0)+bytes(col.tolist())+struct.pack('<3f',1.,1.,1.)
    st+=struct.pack('<II',0,1)
    tex=getattr(m,'texture',None)
    if tex:
        fa=(int(getattr(m,'filtering',0))&15)|((int(getattr(m,'addressing_u',0))&15)<<8)|((int(getattr(m,'addressing_v',0))&15)<<12)
        ts=struct.pack('<I',fa)+_str(tex)+_str(getattr(m,'mask',None))
        tx=chunk(TEXTURE,chunk(STRUCT,ts))
    else: tx=b''
    return chunk(MATERIAL,chunk(STRUCT,st)+tx+chunk(EXTENSION,b''))
def _geometry(g):
    v=np.asarray(g.vertices,np.float32).reshape(-1,3); tri=np.asarray(g.indices,np.uint32).reshape(-1,3)
    mids=np.asarray(getattr(g,'material_ids',np.zeros(len(tri),np.uint32)),np.uint32).reshape(-1)
    if len(mids)!=len(tri): mids=np.resize(mids,len(tri))
    uv=getattr(g,'uvs',None); uv=None if uv is None else np.asarray(uv,np.float32)
    if uv is not None and uv.ndim==2: uv=uv[:,None,:]
    nsets=0 if uv is None else min(2,uv.shape[1])
    colors=getattr(g,'colors',None); colors=None if colors is None else np.asarray(colors,np.uint8).reshape(-1,4)
    normals=getattr(g,'normals',None); normals=None if normals is None else np.asarray(normals,np.float32).reshape(-1,3)
    flags=POSITIONS
    if colors is not None and len(colors)==len(v): flags|=PRELIT
    if nsets>=1: flags|=TEXTURED
    if nsets>=2: flags|=TEXTURED2
    if normals is not None and len(normals)==len(v): flags|=NORMALS
    if nsets: flags|=(nsets<<16)
    st=struct.pack('<4I',flags,len(tri),len(v),1)
    if colors is not None and len(colors)==len(v): st+=colors.tobytes()
    if nsets: st+=uv[:,:nsets,:].astype('<f4').tobytes()
    # RpTriangle stream order is vertex2, vertex1, materialId, vertex3.
    if len(tri): st+=np.column_stack((tri[:,0],tri[:,1],mids,tri[:,2])).astype('<u2').tobytes()
    else: st+=b''
    c=(v.min(0)+v.max(0))*.5 if len(v) else np.zeros(3,np.float32)
    r=float(np.max(np.linalg.norm(v-c,axis=1))) if len(v) else 0.
    st+=struct.pack('<3ff2I',*map(float,c),r,1,1 if (normals is not None and len(normals)==len(v)) else 0)
    st+=v.astype('<f4').tobytes()
    if normals is not None and len(normals)==len(v): st+=normals.astype('<f4').tobytes()
    # BinMesh tri-list batches make material submeshes explicit.
    batches=[]
    for mid in sorted(set(map(int,mids.tolist()))):
        ix=tri[mids==mid].reshape(-1).astype(np.uint32); batches.append((mid,ix))
    bm=struct.pack('<3I',0,len(batches),len(tri)*3)
    for mid,ix in batches: bm+=struct.pack('<2I',len(ix),mid)+ix.astype('<u4').tobytes()
    ex=chunk(EXTENSION,chunk(BIN_MESH,bm))
    mats=list(getattr(g,'materials',[]) or [])
    if not mats: mats=[type('M',(),{'color':np.array([255,255,255,255],np.uint8),'texture':None,'mask':None})()]
    ml=chunk(MATERIAL_LIST,chunk(STRUCT,struct.pack('<I',len(mats))+b''.join(struct.pack('<i',-1) for _ in mats))+b''.join(_material(m) for m in mats))
    return chunk(GEOMETRY,chunk(STRUCT,st)+ml+ex+chunk(EXTENSION,b''))
def write_dff(geometry_or_dff,path_or_file,texture_name=None):
    """Write a one-geometry RW 3.6 clump and return bytes when no file is given."""
    g=geometry_or_dff
    if hasattr(g,'geometries'): g=g.geometries[0]
    v=np.asarray(g.vertices,np.float32)
    frame=chunk(FRAME_LIST,chunk(STRUCT,struct.pack('<I',1)+struct.pack('<9f3f2i',*np.eye(3,dtype=np.float32).ravel(),0.,0.,0.,-1,0)))
    gl=chunk(GEOMETRY_LIST,chunk(STRUCT,struct.pack('<I',1))+_geometry(g))
    at=chunk(ATOMIC,chunk(STRUCT,struct.pack('<4I',0,0,0,0))+chunk(EXTENSION,b''))
    raw=chunk(CLUMP,chunk(STRUCT,struct.pack('<3I',1,1,0))+frame+gl+at)
    if hasattr(path_or_file,'write'): path_or_file.write(raw); return raw
    Path(path_or_file).write_bytes(raw); return raw

def write_txd(textures, path_or_file, device=2):
    """Write a minimal PC TXD from ``{name: RGBA ndarray}`` or Texture objects.

    Source pixels are only written when the caller explicitly supplies them from
    the player's own installation; no Rockstar texture is bundled by this repo.
    """
    items=[]
    if isinstance(textures,dict): items=list(textures.items())
    else:
        for x in textures or []: items.append((getattr(x,'name','texture'),getattr(x,'levels',[getattr(x,'rgba')])[0]))
    natives=[]
    for name,arr in items:
        a=np.asarray(arr,np.uint8); a=a if a.ndim==3 else np.full((1,1,4),255,np.uint8)
        if a.shape[2]!=4: a=np.pad(a,((0,0),(0,0),(0,4-a.shape[2])),constant_values=255)
        h,w=a.shape[:2]; raw=a[..., [2,1,0,3]].tobytes()
        st=struct.pack('<II',9,0x1100)+_str(name)+_str('')+struct.pack('<IIHHBBBB',0x0500,21,w,h,32,1,4,1)+struct.pack('<I',len(raw))+raw
        natives.append(chunk(0x15,chunk(STRUCT,st)+chunk(EXTENSION,b'')))
    raw=chunk(0x16,chunk(STRUCT,struct.pack('<HH',len(natives),int(device)))+b''.join(natives)+chunk(EXTENSION,b''))
    if hasattr(path_or_file,'write'): path_or_file.write(raw); return raw
    Path(path_or_file).write_bytes(raw); return raw

def read_roundtrip(raw):
    from samesh.dff import read_dff
    return read_dff(raw)
