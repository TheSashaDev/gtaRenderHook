from __future__ import annotations
from dataclasses import dataclass, field
from pathlib import Path
import json, math, struct, sys, zlib
import numpy as np

_EPS=1e-5
@dataclass(frozen=True)
class Triangle:
    a: tuple[float,float,float]; b: tuple[float,float,float]; c: tuple[float,float,float]
    material: int=0
    def arr(self): return np.asarray((self.a,self.b,self.c),dtype=np.float64)
    def normal(self):
        x=np.cross(np.asarray(self.b)-self.a,np.asarray(self.c)-self.a); n=np.linalg.norm(x)
        return tuple((x/n).tolist()) if n>_EPS else (0.,0.,1.)
@dataclass(frozen=True)
class Mesh:
    triangles: tuple[Triangle,...]
    material_name: dict[int,str]=field(default_factory=dict)
    kind: str='object'
@dataclass(frozen=True)
class SceneInstance:
    instance_id: int|str; model: str; mesh: Mesh; position: tuple[float,float,float]=(0.,0.,0.)
    quaternion: tuple[float,float,float,float]=(0.,0.,0.,1.); terrain: bool=False
@dataclass
class Contact:
    instance_id: int|str; points: list[tuple[float,float,float]]; normal: tuple[float,float,float]
    object_material: int; ground_material: int

# Quaternion convention: SA stores the inverse/conjugate of the intuitive local-to-world
# rotation (confirmed by gta-map-continuation's placement notes). qconj is therefore default.
def rotate(v,q, conjugate=True):
    x,y,z,w=map(float,q); 
    if conjugate: x,y,z=-x,-y,-z
    t=2*np.cross(np.array((x,y,z)),np.asarray(v,dtype=float))
    return np.asarray(v,dtype=float)+w*t+np.cross(np.array((x,y,z)),t)
def world_tri(t,inst):
    p=np.asarray(inst.position,float)
    return Triangle(*[tuple((rotate(v,inst.quaternion)+p).tolist()) for v in (t.a,t.b,t.c)],t.material)
def _plane(t):
    a=t.arr(); n=np.cross(a[1]-a[0],a[2]-a[0]); l=np.linalg.norm(n)
    if l<_EPS:return None
    n/=l; return n,float(np.dot(n,a[0]))
def _inside(p,t,eps=2e-5):
    a=t.arr(); n=np.cross(a[1]-a[0],a[2]-a[0]);
    for i in range(3):
        e=a[(i+1)%3]-a[i]; c=np.cross(e,p-a[i])
        if np.dot(c,n)<-eps:return False
    return True
def _edge_plane(a,b,n,d):
    da=float(np.dot(n,a)-d); db=float(np.dot(n,b)-d)
    if abs(da)<=_EPS and abs(db)<=_EPS:return [a,b]
    if da*db>_EPS*-_EPS and (da>_EPS)==(db>_EPS):return []
    den=da-db
    if abs(den)<_EPS:return []
    u=da/den
    if -_EPS<=u<=1+_EPS:return [a+u*(b-a)]
    return []
def _segment_pair(o,g):
    po=_plane(o); pg=_plane(g)
    if po is None or pg is None:return []
    no,do=po; ng,dg=pg
    cross=np.linalg.norm(np.cross(no,ng))
    pts=[]
    if cross<_EPS and abs(do-dg)<2e-5:
        # Coplanar: retaining object edges that lie in terrain is exact for the
        # common box-on-ground case; all points are filtered to both triangles.
        for x,y in zip(o.arr(),np.roll(o.arr(),-1,axis=0)):
            if abs(np.dot(no,x)-do)<3e-5 and _inside(x,g) and _inside(y,g): pts += [x,y]
        # Object edges define the footprint. Terrain triangulation diagonals are
        # internal seams and must not become visible contact polylines.
    else:
        for x,y in zip(o.arr(),np.roll(o.arr(),-1,axis=0)):
            for p in _edge_plane(x,y,ng,dg):
                if _inside(p,g):pts.append(p)
        for x,y in zip(g.arr(),np.roll(g.arr(),-1,axis=0)):
            for p in _edge_plane(x,y,no,do):
                if _inside(p,o):pts.append(p)
    uniq=[]
    for p in pts:
        if not any(np.linalg.norm(p-q)<3e-5 for q in uniq):uniq.append(p)
    if len(uniq)<2:return []
    # Intersection is a segment; choose its diameter to avoid duplicate edge points.
    i,j=max(((i,j) for i in range(len(uniq)) for j in range(i+1,len(uniq))), key=lambda ij:np.linalg.norm(uniq[ij[0]]-uniq[ij[1]]))
    return [tuple(uniq[i].tolist()),tuple(uniq[j].tolist())]
def _aabb(t):
    a=t.arr();return a.min(0),a.max(0)
def _chain(segments):
    # deterministic endpoint chaining, joining only collinear/near endpoints.
    segs=[(tuple(a),tuple(b)) for a,b in segments]; out=[]
    while segs:
        segs.sort(key=lambda s:(s[0],s[1])); a,b=segs.pop(0); line=[a,b]
        changed=True
        while changed:
            changed=False
            for i,(u,v) in enumerate(segs):
                if np.linalg.norm(np.asarray(line[-1])-u)<5e-4 or np.linalg.norm(np.asarray(line[-1])-v)<5e-4:
                    x=v if np.linalg.norm(np.asarray(line[-1])-u)<5e-4 else u; line.append(x); segs.pop(i); changed=True; break
                if np.linalg.norm(np.asarray(line[0])-u)<5e-4 or np.linalg.norm(np.asarray(line[0])-v)<5e-4:
                    x=v if np.linalg.norm(np.asarray(line[0])-u)<5e-4 else u; line.insert(0,x); segs.pop(i); changed=True; break
        clean=[]
        for p in line:
            if not clean or np.linalg.norm(np.asarray(p)-clean[-1])>5e-4:clean.append(p)
        if len(clean)>1:out.append(clean)
    return out
def _length(points):return float(sum(np.linalg.norm(np.asarray(b)-a) for a,b in zip(points,points[1:])))
def _terrain_plane_at(p,terrain):
    best=None
    for t in terrain:
        mn,mx=_aabb(t)
        if p[0]<mn[0]-1e-4 or p[0]>mx[0]+1e-4 or p[1]<mn[1]-1e-4 or p[1]>mx[1]+1e-4:continue
        pl=_plane(t)
        if pl and _inside(np.asarray(p),t,1e-3):
            n,d=pl; z=(d-n[0]*p[0]-n[1]*p[1])/n[2] if abs(n[2])>_EPS else p[2]
            best=(z,n,d,t.material);break
    return best
def analyze_scene(instances, terrain=None, rules=None, epsilon=.05, deep=.05, spacing=1.0, quaternion_conjugate=True):
    """Analyze world-space mesh contacts. ``terrain`` may be Mesh or instances.
    Returns JSON-compatible dict and a deterministic binary renderer payload.
    """
    rules=rules or {}; terrains=[]; objs=[]
    for x in instances:
        wt=[world_tri(t,x) if quaternion_conjugate else Triangle(*[tuple((np.asarray(v)+x.position).tolist()) for v in (t.a,t.b,t.c)],t.material) for t in x.mesh.triangles]
        (terrains if x.terrain or x.mesh.kind=='terrain' else objs).append((x,wt))
    if terrain is not None:
        terrains += [(SceneInstance('terrain','terrain',terrain,terrain=True),list(terrain.triangles))]
    ground=[t for _,ts in terrains for t in ts]
    contacts=[]; reports=[]; near_contacts=[]
    for inst,ots in sorted(objs,key=lambda q:str(q[0].instance_id)):
        segs=[]; other_segs=[]; cmats=[]
        for o in ots:
            omn,omx=_aabb(o); handled_coplanar=False
            for g in ground:
                gmn,gmx=_aabb(g)
                if np.any(omx < gmn-1e-5) or np.any(gmx < omn-1e-5):continue
                po,pg=_plane(o),_plane(g)
                if po and pg and np.linalg.norm(np.cross(po[0],pg[0]))<_EPS and abs(po[1]-pg[1])<2e-5:
                    oa=o.arr()
                    if handled_coplanar: continue
                    handled_coplanar=True
                    for u,v in zip(oa,np.roll(oa,-1,axis=0)):
                        if True: segs.append([tuple(u.tolist()),tuple(v.tolist())]);cmats.append((o.material,g.material))
                    continue
                else:
                    s=_segment_pair(o,g)
                    if s:other_segs.append(s);cmats.append((o.material,g.material))
        # Shared coplanar triangulation edges occur twice; cancel them.
        counts={}
        for a,b in segs:
            k=tuple(sorted((tuple(a),tuple(b)))); counts[k]=counts.get(k,0)+1
        segs=[list(k) for k,n in counts.items() if n%2]
        # Deduplicate ordinary intersections against the coplanar boundary.
        present={tuple(sorted((tuple(a),tuple(b)))) for a,b in segs}
        for a,b in other_segs:
            k=tuple(sorted((tuple(a),tuple(b))))
            if k not in present: segs.append([a,b]);present.add(k)
        lines=_chain(segs)
        for li,line in enumerate(lines):
            om,gm=cmats[min(li,len(cmats)-1)] if cmats else (0,0)
            n=np.asarray((0.,0.,1.));
            if len(line)>1:n=np.asarray(line[-1])-line[0]; n=np.cross(n,np.asarray((0.,1.,0.))); n=n/(np.linalg.norm(n) or 1)
            # Prefer terrain face normal at first segment.
            for g in ground:
                if _inside(np.asarray(line[0]),g,1e-3):n=np.asarray(g.normal());break
            contacts.append({'instance_id':inst.instance_id,'model':inst.model,'points':line,'length':_length(line),'normal':tuple(n.tolist()),'object_material':om,'ground_material':gm,'materials':{'object':inst.mesh.material_name.get(om,str(om)),'ground':next((x.mesh.material_name.get(gm,str(gm)) for x,_ in terrains if gm in x.mesh.material_name),str(gm))}})
        # signed plane diagnostics at object vertices whose xy falls on terrain.
        vals=[]
        for o in ots:
            for p in o.arr():
                hit=_terrain_plane_at(p,ground)
                if hit: vals.append(float(p[2]-hit[0]))
        gap=max(vals) if vals and min(vals)>epsilon else 0.; near=max(vals) if vals and 0 <= min(vals) <= epsilon else 0.; pen=-min(vals) if vals and min(vals)<-deep else 0.
        if near: near_contacts.append({'instance_id':inst.instance_id,'model':inst.model,'gap':near})
        if gap or pen:reports.append({'instance_id':inst.instance_id,'model':inst.model,'floating_gap':gap,'clipping_depth':pen,'classification':'floating' if gap else 'clipping'})
    contacts.sort(key=lambda c:(str(c['instance_id']),c['points']))
    decals=[]
    for c in contacts:
        rule=_rule(rules,c['materials']['object'],c['materials']['ground'],c['object_material'],c['ground_material'])
        typ=rule.get('type','dirt'); step=float(rule.get('spacing',spacing)); pts=c['points']; total=c['length']; d=0.
        while d<=total+1e-6:
            pos=_along(pts,d); tangent=_tangent(pts,d); decals.append({'instance_id':c['instance_id'],'position':pos,'axis':tangent,'normal':c['normal'],'half_extents':rule.get('half_extents',[.45,.12,.015]),'type':typ,'object_material':c['object_material'],'ground_material':c['ground_material']});d+=max(step,1e-4)
    blends=[]
    for inst,_ in sorted(objs,key=lambda q:str(q[0].instance_id)):
        cs=[c for c in contacts if c['instance_id']==inst.instance_id]; gm=cs[0]['ground_material'] if cs else int(rules.get('default_ground_material',0)); r=_model_rule(rules,inst.model)
        blends.append({'instance_id':inst.instance_id,'model':inst.model,'blend_band_height':float(r.get('blend_band_height',r.get('band_height',.5))),'ground_material_id':gm,'noise_scale':float(r.get('noise_scale',1.0))})
    result={'version':1,'epsilon':epsilon,'deep_penetration_threshold':deep,'contacts':contacts,'near_contacts':near_contacts,'decals':decals,'terrain_blend':blends,'reports':reports,'classification':'explicit terrain instances plus COL/model material names and horizontal large surfaces; game loader records the decision'}
    return result
def _rule(r,o,g,om,gm):
    dec=r.get('decals',r) if isinstance(r,dict) else {}
    keys=[f'{o}:{g}',f'{om}:{gm}',f'{o}|{g}',f'{om}|{gm}','default','_default']
    for k in keys:
        if isinstance(dec,dict) and isinstance(dec.get(k),dict):return dec[k]
    return {}
def _model_rule(r,m):
    x=r.get('models',{}) if isinstance(r,dict) else {};return x.get(m,x.get('_default',{})) if isinstance(x,dict) else {}
def _along(ps,d):
    left=d
    for a,b in zip(ps,ps[1:]):
        l=float(np.linalg.norm(np.asarray(b)-a))
        if left<=l:return tuple((np.asarray(a)+(np.asarray(b)-a)*(left/(l or 1))).tolist())
        left-=l
    return tuple(ps[-1])
def _tangent(ps,d):
    left=d
    for a,b in zip(ps,ps[1:]):
        l=np.linalg.norm(np.asarray(b)-a)
        if left<=l:return tuple(((np.asarray(b)-a)/(l or 1)).tolist())
        left-=l
    return tuple((np.asarray(ps[-1])-ps[-2])/(np.linalg.norm(np.asarray(ps[-1])-ps[-2]) or 1))
def write_result(result,path,bin_path=None):
    p=Path(path);p.write_text(json.dumps(result,indent=2,sort_keys=True),encoding='utf8')
    if bin_path is None:bin_path=p.with_suffix('.bin')
    # SASEAM v1: header 8s/version/count, then pos xyz, axis xyz, normal xyz,
    # half extents xyz, type id, instance hash. JSON remains authoritative for strings.
    types={'dirt':1,'grime':2,'grass_edge':3,'wet_edge':4,'sand_drift':5}; ds=result.get('decals',[])
    with open(bin_path,'wb') as f:
        f.write(struct.pack('<8sII',b'SASEAM\0\0',1,len(ds)))
        for d in ds:
            vals=list(d['position'])+list(d['axis'])+list(d['normal'])+list(d['half_extents'])
            f.write(struct.pack('<9f3fII',*vals,types.get(d['type'],0),zlib.crc32(str(d['instance_id']).encode('utf8'))&0xffffffff))
    return p,Path(bin_path)
