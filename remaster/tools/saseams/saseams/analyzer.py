from __future__ import annotations
from pathlib import Path
import json,sys,math
import numpy as np
SAT=str(Path(__file__).resolve().parents[2]/'satools')  # remaster/tools/satools
if SAT not in sys.path:sys.path.insert(0,SAT)
from satools import parse_ide, parse_ipl, parse_col, IMGArchive, parse_zones, find_zones, parse_surfinfo
from .core import *

def _files(root,suf):return [p for p in Path(root).rglob('*') if p.is_file() and p.suffix.lower()==suf]
def _load(root, names):
    root=Path(root); zones=[]
    for p in [root/'data'/'info.zon',root/'data'/'map.zon']:
        if p.exists():
            z=parse_zones(p); zones.extend([x for x in z if any(x.name.lower()==n.lower() or x.name.lower().startswith(n.lower()) for n in names)])
    idem={}; ideid={}
    for p in _files(root,'.ide'):
        try:
            for r in parse_ide(p).records:
                if r.model:idem[r.model.lower()]=r
                if r.id is not None:ideid[r.id]=r
        except Exception:pass
    rows=[]
    for p in _files(root,'.ipl'):
        try:
            f=parse_ipl(p,str(p))
            if not f.binary:
                for x in f.instances:
                    if not zones or any(z.contains(x.pos) for z in zones): rows.append((x,idem.get(x.model.lower()),str(p)))
        except Exception:pass
    # Streaming IPL records carry model IDs and belong to a parent text IPL by name.
    parents={p.stem.lower():p for p in _files(root,'.ipl')}
    for p in _files(root,'.img'):
        try:
            with IMGArchive(p) as a:
                for n in a.names():
                    if '_stream' not in n.lower() or not n.lower().endswith('.ipl'):continue
                    f=parse_ipl(a.read(n),f'{p}!{n}')
                    for x in f.instances:
                        if not zones or any(z.contains(x.pos) for z in zones): rows.append((x,ideid.get(x.model_id),f'{p}!{n}'))
        except Exception:pass
    cols={}
    for p in _files(root,'.col'):
        try:
            for m in parse_col(p.read_bytes()).models:cols[m.name.lower()]=m
        except Exception:pass
    surfaces={}
    for p in [root/'data'/'surfinfo.dat',root/'surfinfo.dat']:
        if p.exists():
            try:surfaces={x.index:x.name for x in parse_surfinfo(p)}
            except Exception:pass
            break
    terrain_names=('terrain','ground','grass','road','street','land','sand','dirt','park','field','shore','beach','water')
    inst=[];iid=0
    for x,ide,src in rows:
        model=ide.model if ide and ide.model else x.model
        cm=cols.get(model.lower())
        if not cm or not cm.vertices or not cm.faces:continue
        tris=tuple(Triangle(cm.vertices[f.indices[0]],cm.vertices[f.indices[1]],cm.vertices[f.indices[2]],f.material) for f in cm.faces)
        # Explicit names/surface names win. Large near-horizontal triangles are fallback terrain.
        namestr=model.lower(); matnames={i:n for i,n in surfaces.items()}
        explicit=any(k in namestr for k in terrain_names) or any(k in n.lower() for i,n in matnames.items() if i in {t.material for t in tris} for k in terrain_names)
        horizontal=sum(abs(t.normal()[2])>.98 for t in tris)/max(1,len(tris))>.7
        ext=np.ptp(np.asarray(cm.vertices),axis=0); large=max(ext[:2])>30 and horizontal
        terrain=explicit or large
        inst.append(SceneInstance(iid,model,Mesh(tris,matnames,'terrain' if terrain else 'object'),x.pos,x.rot,terrain));iid+=1
    # If no explicit terrain survived, classify the broadest horizontal meshes as terrain.
    if inst and not any(x.terrain for x in inst):
        best=max(inst,key=lambda x:max(np.ptp(np.asarray([v for t in x.mesh.triangles for v in (t.a,t.b,t.c)]),axis=0)[:2]))
        inst=[SceneInstance(x.instance_id,x.model,x.mesh,x.position,x.quaternion,x is best) for x in inst]
    return inst,zones

def analyze_game(game,zone_names,rules):
    inst,zones=_load(game,zone_names); result=analyze_scene(inst,rules=rules)
    result['zones']=[{'name':z.name,'min':z.min,'max':z.max,'level':z.level} for z in zones]
    return result
