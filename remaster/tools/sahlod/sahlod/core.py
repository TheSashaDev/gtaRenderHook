from __future__ import annotations
from dataclasses import dataclass,field
from pathlib import Path
import math, json, re, hashlib
import numpy as np
from samesh.dff import read_dff, Geometry, MaterialInfo
from samesh.simplify import simplify_mesh
from satools.ide import parse_ide
from satools.ipl import parse as parse_ipl
from satools.cli import qrot
from .rw import write_dff, write_txd

@dataclass
class Candidate:
    model:str; position:tuple[float,float,float]; rotation:tuple[float,float,float,float]
    interior:int=0; lod:int=-1; source:str=''; model_id:int|None=None; draw_distance:float|None=None
    ide_section:str='objs'; source_dff:str=''; source_txd:str=''; row_index:int=-1
    reason:str=''
@dataclass
class HLODResult:
    name:str; model_id:int; center:np.ndarray; radius:float; vertices:int; triangles:int; source_triangles:int; materials:int; members:list[int]; dff:bytes; txd:bytes; draw_distance:float
@dataclass
class Options:
    grid_size: float = 300.0
    target_triangles: int = 3000
    draw_distance: float = 3000.0
    include_unlinked: bool = False
    preserve_uv: bool = True
    preserve_colors: bool = True
    emit_col: bool = False
    max_model_id: int = 19999
    model_prefix: str = 'sahlod'

def validate_hlod_children(count):
    """Reject multi-child generated LODs under the stock SA renderer.

    Renderer.cpp's current implementation clears a LOD render-list entry when
    any child has rendered, while the all-children loop is initialized false.
    Children are requested independently, so N>1 can hide the fallback while
    one child is missing/occluded. A generated HLOD is therefore only accepted
    when it has one HD child; this is intentionally stricter than vanilla map
    data and avoids holes.
    """ 
    if int(count) > 1:
        raise ValueError('unsafe HLOD: stock renderer can hide a multi-child LOD when only some children render')

def validate_visibility_family(candidates, max_lod_distance=3000.0):
    """Conservative preflight for SA's parent/child LOD render lists.

    Public reversed headers expose the child counters and separate LOD render /
    do-not-render lists, but not a complete, stable source-level transition
    proof. Therefore a cluster must have one finite child draw-distance family,
    and generated LOD distance is clamped to the documented 300..3000 range.
    """
    ds=[float(x.draw_distance) for x in candidates if x.draw_distance is not None]
    if any(not math.isfinite(x) or x<300.0 or x>max_lod_distance for x in ds):
        raise ValueError('unsafe LOD family: child IDE draw distances must be within 300..3000')
    if len({round(x,5) for x in ds})>1:
        raise ValueError('unsafe LOD family: children with different draw-distance switches cannot share one HLOD')
    return max(300.0, min(float(max_lod_distance), max(ds,default=300.0)))

def _alpha_heavy(g):
    for m in getattr(g,'materials',[]) or []:
        c=np.asarray(getattr(m,'color',[255,255,255,255])).reshape(-1)
        if len(c)>3 and int(c[3])<240:return True
        if getattr(m,'mask',None): return True
    return False
def _has_2dfx(g): return bool(getattr(g,'extensions',{}).get(0x253F2F8))
def select_instances(instances, ide_by_model=None, include_unlinked=False, script_models=None, loaded_geometries=None, external_refs=None):
    """Select static LOD targets; returns (selected, rejected reason map).

    ``instances`` accepts Candidate or satools-like dictionaries. Existing LOD
    targets are those referenced by another row's ``lod`` index; when
    include_unlinked is true rows with IDE draw distance >=300 are also used.
    """
    script_models={str(x).casefold() for x in (script_models or [])}; ide_by_model=ide_by_model or {}
    vals=[]
    for i,x in enumerate(instances):
        if isinstance(x,Candidate): vals.append(x)
        else:
            d=x; n=d.get('model_name',d.get('model','')); vals.append(Candidate(n,tuple(d.get('pos',d.get('position',(0,0,0)))),tuple(d.get('rot',d.get('rotation',(0,0,0,1)))),int(d.get('interior',0)),int(d.get('lod',-1)),str(d.get('source','')),d.get('model_id'),d.get('draw_dist'),str(d.get('ide_section','objs')),str(d.get('source_dff','')),str(d.get('source_txd','')),i))
    referenced={x.lod for x in vals if 0<=x.lod<len(vals)}; external_refs=external_refs or set()
    out=[]; rejected={}
    for i,x in enumerate(vals):
        key=x.model.casefold(); ide=ide_by_model.get(key)
        sec=(getattr(ide,'section','') if ide else x.ide_section).casefold()
        draw=x.draw_distance if x.draw_distance is not None else (getattr(ide,'draw_dist',None) if ide else None)
        if sec in {'cars','peds','weap','anim','tobj','hier'}: rejected[i]='dynamic/animated IDE section'; continue
        if key in script_models or str(x.model_id) in script_models: rejected[i]='referenced by script'; continue
        if not (i in referenced or (x.source,x.row_index) in external_refs or include_unlinked and (draw is None or draw>=300.)): rejected[i]='not an existing LOD target'; continue
        if loaded_geometries and key in loaded_geometries:
            g=loaded_geometries[key]
            if _has_2dfx(g): rejected[i]='2dfx'; continue
            if _alpha_heavy(g): rejected[i]='alpha-heavy material'; continue
        out.append(x)
    return out,rejected

def _rot(v,q): return np.asarray(qrot(tuple(q),tuple(v)),np.float32)
def _geom_world(dff, cand):
    vs=[]; fs=[]; mids=[]; mats=[]; uvs=[]; cols=[]; ns=[]; have_uv=True; have_col=True; have_n=True; base=0
    for ai,a in enumerate(dff.atomics or [type('A',(),{'geometry':i,'frame':0})() for i in range(len(dff.geometries))]):
        if a.geometry>=len(dff.geometries):continue
        g=dff.geometries[a.geometry]; fr=dff.frames[a.frame] if a.frame<len(dff.frames) else None
        vv=np.asarray(g.vertices,np.float32)
        if fr is not None: vv=vv@np.asarray(fr.matrix,np.float32).T+np.asarray(fr.position,np.float32)
        vv=np.array([_rot(v,cand.rotation)+np.asarray(cand.position,np.float32) for v in vv],np.float32)
        vs.extend(vv.tolist()); ix=np.asarray(g.indices,np.uint32).reshape(-1,3); fs.extend((ix+base).tolist());
        mm=np.asarray(getattr(g,'material_ids',np.zeros(len(ix),np.uint32)),np.uint32); mids.extend(mm.tolist()); mats.extend(getattr(g,'materials',[]) or [])
        uv=getattr(g,'uvs',None); uv=np.asarray(uv[:,0] if uv is not None and np.asarray(uv).ndim==3 else uv,np.float32) if uv is not None else None
        if uv is None:have_uv=False; uvs.extend([[0.,0.]]*len(vv))
        else:uvs.extend(uv.tolist())
        co=getattr(g,'colors',None); co=np.asarray(co,np.uint8) if co is not None else None
        if co is None:have_col=False; cols.extend([[255,255,255,255]]*len(vv))
        else:cols.extend(co.tolist())
        no=getattr(g,'normals',None); no=np.asarray(no,np.float32) if no is not None else None
        if no is None:have_n=False; ns.extend([[0.,0.,1.]]*len(vv))
        else:ns.extend([_rot(v,cand.rotation).tolist() for v in no])
        base+=len(vv)
    return np.asarray(vs,np.float32).reshape(-1,3),np.asarray(fs,np.uint32).reshape(-1,3),np.asarray(mids,np.uint32), mats, (np.asarray(uvs,np.float32) if have_uv else None),(np.asarray(cols,np.uint8) if have_col else None),(np.asarray(ns,np.float32) if have_n else None)

def merge_cell(candidates, dffs, target_triangles=3000, preserve_uv=True, preserve_colors=True):
    """Merge world-space candidates, material-batching and QEM-decimating."""
    V=[];F=[];M=[]; materials=[]; UV=[]; CO=[]; NO=[]; uvok=cook=True; nok=True; offs=0; matmap={}
    source_tri=0
    for c in candidates:
        d=dffs[c.model.casefold()]; v,f,m,ms,uv,co,no=_geom_world(d,c); source_tri+=len(f); keym=[]
        for x in ms:
            key=(str(getattr(x,'texture',None)).casefold(),str(getattr(x,'mask',None)).casefold(),tuple(np.asarray(getattr(x,'color',[255,255,255,255]),np.uint8).tolist()))
            if key not in matmap:matmap[key]=len(materials);materials.append(x)
            keym.append(matmap[key])
        V.extend(v.tolist()); F.extend((f+offs).tolist()); M.extend(keym); offs+=len(v)
        if uv is None:uvok=False
        else:UV.extend(uv.tolist())
        if co is None:cook=False
        else:CO.extend(co.tolist())
        if no is None:nok=False
        else:NO.extend(no.tolist())
    v=np.asarray(V,np.float32).reshape(-1,3); f=np.asarray(F,np.uint32).reshape(-1,3); m=np.asarray(M,np.uint32)
    uv=np.asarray(UV,np.float32) if uvok and UV else None; co=np.asarray(CO,np.uint8) if cook and CO else None; no=np.asarray(NO,np.float32) if nok and NO else None
    if len(f)>target_triangles:
        old_v=v.copy(); old_co=None if co is None else co.copy(); old_m=m.copy()
        out=simplify_mesh(v,f,target_triangles=target_triangles,uv=uv,normals=no,return_error=True)
        v,f,err=out[0],out[1],out[-1]
        # QEM can reorder/drop faces; material IDs and prelight are conservatively
        # assigned from the nearest source primitive/vertex.
        if len(f):
            oldc=old_v[np.asarray(F,np.uint32)].mean(1); newc=v[f].mean(1); m=np.asarray([old_m[int(np.argmin(np.sum((oldc-q)**2,axis=1)))] for q in newc],np.uint32)
        if old_co is not None and len(v):
            co=old_co[np.argmin(np.sum((old_v[:,None,:]-v[None,:,:])**2,axis=2),axis=0)]
        if uv is not None:uv=out[2]
        if no is not None:
            no=out[(3 if uv is not None else 2)]
    g=Geometry(flags=2|(4 if uv is not None else 0)|(8 if co is not None else 0)|(16 if no is not None else 0),vertices=v,indices=f,material_ids=m,uvs=uv,colors=co,normals=no,materials=materials)
    return g,source_tri,len(materials)

def append_hlod_instances(text, additions, updates=None):
    """Append text INST rows before its ``end`` and update parent LOD indices.

    ``additions`` are dictionaries with model, interior, position, rotation and
    lod (normally -1).  Existing formatting/sections are retained; this is a
    text-IPL-only writer because binary IPL offsets need a full section rebuild.
    """
    updates=updates or {}; lines=text.splitlines(True); out=[]; sec=''; row=0; inserted=False
    for line in lines:
        st=line.split('#',1)[0].strip(); toks=re.split(r'[ ,\t]+',st) if st else []
        if sec=='inst' and toks and len(toks)>=11:
            if row in updates:
                eol='\n' if line.endswith('\n') else ''; body=line[:-len(eol)] if eol else line
                # Preserve comma style while replacing the last token.
                lead=re.match(r'^(.*?)([-+]?\d+(?:\.\d+)?)[ \t]*(?:#.*)?$',body)
                if lead: body=lead.group(1)+str(int(updates[row]))
                line=body+eol
            row+=1
        if len(toks)==1 and toks[0].casefold()=='end' and sec=='inst' and not inserted:
            for a in additions:
                pos=a['position']; rot=a.get('rotation',(0,0,0,1)); line0=(f"{int(a['model_id'])}, {a['model']}, {int(a.get('interior',0))}, "
                    f"{float(pos[0]):.6f}, {float(pos[1]):.6f}, {float(pos[2]):.6f}, "
                    f"{float(rot[0]):.8f}, {float(rot[1]):.8f}, {float(rot[2]):.8f}, {float(rot[3]):.8f}, {int(a.get('lod',-1))}\n")
                out.append(line0)
            inserted=True
        if len(toks)==1 and toks[0].casefold()=='inst':sec='inst'
        elif len(toks)==1 and toks[0].casefold()=='end':sec=''
        out.append(line)
    if additions and not inserted:
        out.append('inst\n')
        for a in additions:
            p=a['position']; r=a.get('rotation',(0,0,0,1)); out.append(f"{a['model_id']}, {a['model']}, {a.get('interior',0)}, {p[0]}, {p[1]}, {p[2]}, {r[0]}, {r[1]}, {r[2]}, {r[3]}, {a.get('lod',-1)}\n")
        out.append('end\n')
    return ''.join(out)

def free_model_id(used,max_id=19999,start=18000):
    used={int(x) for x in used if x is not None}; return next((i for i in range(max(1,start),max_id+1) if i not in used),None)

def rewrite_text_ipl(text, updates):
    """Rewrite only LOD index field of text INST rows; updates maps row index->index."""
    lines=text.splitlines(True); sec=''; row=0; out=[]
    for line in lines:
        raw=line; stripped=line.split('#',1)[0].strip(); toks=re.split(r'[ ,\t]+',stripped) if stripped else []
        if len(toks)==1 and toks[0].casefold()=='inst':sec='inst'; out.append(raw);continue
        if len(toks)==1 and toks[0].casefold()=='end':sec='';out.append(raw);continue
        if sec=='inst' and toks and len(toks)>=11:
            if row in updates:
                nl=re.sub(r'([,\s]+)[^,\s]+(\s*(?:#.*)?(?:\r?\n)?)$',lambda z:z.group(1)+str(int(updates[row]))+z.group(2),raw.rstrip('\r\n'))
                nl+=raw[len(raw.rstrip('\r\n')):]; raw=nl
            row+=1
        out.append(raw)
    return ''.join(out)
