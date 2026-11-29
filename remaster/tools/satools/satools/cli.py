"""Command line inventory/scatter tools for the user's own GTA SA install.

Scatter output binary format: little-endian ``SASC`` header ``4s H I``
(magic, version=1, record count), followed by records ``3f 4f f I``:
position xyz, quaternion xyzw, uniform scale, model id. This is an
application format, not a Rockstar asset, and is intended for the project's
Vulkan instancing renderer. References for source formats are in img.py,
ide.py, ipl.py and col.py.
"""
from __future__ import annotations
import argparse, csv, json, math, random, struct
from pathlib import Path
from .dat import parse_gta_dat, parse_zones, find_zones, parse_surfinfo
from .ide import parse_ide, IDEFile
from .ipl import parse, IPLFile, Instance
from .img import IMGArchive
from .col import parse as parse_col

def ci_find(root, rel):
    rel=Path(rel); direct=root.joinpath(*rel.parts)
    if direct.exists(): return direct
    cur=root
    for part in rel.parts:
        if not cur.is_dir(): return None
        hits=[x for x in cur.iterdir() if x.name.casefold()==part.casefold()]
        if not hits: return None
        cur=hits[0]
    return cur

def game_files(root, suffix): return [p for p in root.rglob('*') if p.is_file() and p.suffix.casefold()==suffix.casefold()]
def _zones(root, names):
    zs=[]
    for rel in (Path('data')/'info.zon',Path('data')/'map.zon'):
        p=ci_find(root,rel)
        if p is not None: zs.extend(find_zones(p,names[0]) if len(names)==1 else [z for z in parse_zones(p) if z.name.casefold() in {n.casefold() for n in names}])
    return zs
def _in_zones(pos,zones): return any(z.contains(pos) for z in zones)

def collect(root, zone_names):
    ide_map={}; ide_by_id={}
    for p in game_files(root,'.ide'):
        try: f=parse_ide(p)
        except Exception: continue
        for r in f.records:
            if r.id is not None: ide_by_id[r.id]=r
            if r.model: ide_map[r.model.casefold()]=r
    text_ipls=[]; stream=[]
    for p in game_files(root,'.ipl'):
        try:
            f=parse(p,str(p))
            if f.binary: stream.append((p,f))
            else: text_ipls.append((p,f))
        except Exception: continue
    # SA streaming IPLs are commonly IMG members, not loose files.
    for ip in game_files(root,'.img'):
        try:
            with IMGArchive(ip) as arc:
                for name in arc.names():
                    if not name.casefold().endswith('.ipl') or '_stream' not in name.casefold(): continue
                    data=arc.read(name); f=parse(data,f'{ip}!{name}')
                    if f.binary: stream.append((Path(name),f))
        except Exception: continue
    zones=_zones(root,zone_names); rows=[]
    text_by_prefix={p.stem.casefold():f for p,f in text_ipls}
    for p,f in text_ipls:
        for i,x in enumerate(f.instances):
            if not _in_zones(x.pos,zones): continue
            r=ide_map.get(x.model.casefold()); rows.append({'model_id':x.model_id,'model_name':x.model,'txd':r.txd if r else '', 'pos':list(x.pos),'rot':list(x.rot),'lod':x.lod,'lod_link':None,'draw_dist':r.draw_dist if r else None,'source':str(p)})
    for p,f in stream:
        # stream basename commonly lae2_stream0; remove _streamN to locate LAe2.
        key=p.stem.casefold(); base=key.split('_stream',1)[0]; tf=text_by_prefix.get(base)
        if tf: f=f.link_lods(tf)
        for x in f.instances:
            if not _in_zones(x.pos,zones): continue
            r=ide_by_id.get(x.model_id); link=None
            if x.lod_instance: link=x.lod_instance.model
            rows.append({'model_id':x.model_id,'model_name':r.model if r else str(x.model_id),'txd':r.txd if r else '', 'pos':list(x.pos),'rot':list(x.rot),'lod':x.lod,'lod_link':link,'draw_dist':r.draw_dist if r else None,'source':str(p)})
    return rows,zones,ide_map,ide_by_id

def inventory(args):
    root=Path(args.game); names=[x.strip() for x in args.zone.split(',') if x.strip()]; rows,zones,_,_=collect(root,names)
    out=Path(args.out); out.parent.mkdir(parents=True,exist_ok=True)
    if out.suffix.casefold()=='.csv':
        keys=['model_id','model_name','txd','pos','rot','lod','lod_link','draw_dist','source']
        with out.open('w',newline='',encoding='utf8') as h:
            w=csv.DictWriter(h,fieldnames=keys); w.writeheader()
            for r in rows: w.writerow({**r,'pos':','.join(map(str,r['pos'])),'rot':','.join(map(str,r['rot']))})
    else: out.write_text(json.dumps({'zones':[z.__dict__ for z in zones],'instances':rows},indent=2),encoding='utf8')
    models={r['model_name'] for r in rows}; txds={r['txd'] for r in rows if r['txd']}; counts={}
    for r in rows: counts[r['model_name']]=counts.get(r['model_name'],0)+1
    print(f'unique models: {len(models)}; TXDs: {len(txds)}; instances: {len(rows)}')
    print('top models:', ', '.join(f'{k}={v}' for k,v in sorted(counts.items(),key=lambda x:-x[1])[:10]))

def qrot(q,v):
    # SA stores placement quaternions conjugated (see map continuation).
    # Convert disk (x,y,z,w) to the active right-handed rotation first.
    x,y,z,w=-q[0],-q[1],-q[2],q[3]; vx,vy,vz=v; tx=2*(y*vz-z*vy); ty=2*(z*vx-x*vz); tz=2*(x*vy-y*vx)
    return (vx+w*tx+y*tz-z*ty, vy+w*ty+z*tx-x*tz, vz+w*tz+x*ty-y*tx)
def normal(a,b,c):
    u=[b[i]-a[i] for i in range(3)]; v=[c[i]-a[i] for i in range(3)]; n=(u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]); l=math.sqrt(sum(x*x for x in n)); return tuple(x/l for x in n) if l else (0,0,1)
def scatter(args):
    root=Path(args.game); names=[x.strip() for x in args.zone.split(',') if x.strip()]; rules=json.loads(Path(args.rules).read_text()) if args.rules else {}
    rows,zones,ide_map,ide_by_id=collect(root,names); rng=random.Random(args.seed); cols={}
    surf_names={}
    for sp in (ci_find(root,Path('data')/'surfinfo.dat'), ci_find(root,Path('surfinfo.dat'))):
        if sp is not None:
            try: surf_names={x.index:x.name for x in parse_surfinfo(sp)}
            except Exception: pass
            break
    for p in game_files(root,'.col'):
        try:
            for m in parse_col(p.read_bytes()).models: cols[m.name.casefold()]=m
        except Exception: continue
    out=[]; occupied=[]; mindefault=float(rules.get('_default',{}).get('min_spacing',2.0)) if isinstance(rules,dict) else 2.0
    for row in rows:
        cm=cols.get(row['model_name'].casefold())
        if not cm: continue
        # Rules may be keyed by numeric COL material, surfinfo name, or model.
        # Material-specific entries take precedence over model defaults.
        def choose(mat):
            return rules.get(str(mat), rules.get(surf_names.get(mat,''), rules.get(row['model_name'], rules.get('_default',{})))) if isinstance(rules,dict) else {}
        for tri in cm.triangle_samples:
            a,b,c=tri[:3]; mat=tri[3]; n=qrot(tuple(row['rot']),normal(a,b,c)); rule=choose(mat)
            if not rule: continue
            targets=rule.get('models',rule.get('model_list',[rule.get('model_id',0)])); targets=targets if isinstance(targets,list) else [targets]
            spacing=float(rule.get('min_spacing',rule.get('spacing',mindefault))); maxslope=float(rule.get('max_slope',50.0)); density=float(rule.get('density',1.0))
            if math.degrees(math.acos(max(-1,min(1,n[2]))))>maxslope: continue
            u0=[b[i]-a[i] for i in range(3)]; v0=[c[i]-a[i] for i in range(3)]
            area=.5*math.sqrt(sum((u0[(i+1)%3]*v0[(i+2)%3]-u0[(i+2)%3]*v0[(i+1)%3])**2 for i in range(3)))
            count=max(0,int(area*density));
            for j in range(count):
                u=rng.random(); v=rng.random();
                if u+v>1: u=1-u; v=1-v
                p=tuple(a[i]+u*(b[i]-a[i])+v*(c[i]-a[i]) for i in range(3)); p=qrot(tuple(row['rot']),p); p=tuple(p[i]+row['pos'][i] for i in range(3))
                if any(sum((p[i]-q[i])**2 for i in range(3))<spacing*spacing for q in occupied): continue
                occupied.append(p); sc=rng.uniform(float(rule.get('scale_min',1)),float(rule.get('scale_max',1))); ang=rng.uniform(float(rule.get('rotation_min',0)),float(rule.get('rotation_max',360))); c0=math.cos(math.radians(ang/2)); s0=math.sin(math.radians(ang/2)); out.append({'pos':list(p),'rot':[0,0,s0,c0],'scale':sc,'model_id':int(rng.choice(targets)) if targets else 0,'surface':mat})
    dest=Path(args.out)
    if dest.suffix.casefold()=='.bin':
        with dest.open('wb') as h:
            h.write(struct.pack('<4sHI',b'SASC',1,len(out)))
            for x in out: h.write(struct.pack('<3f4ffI',*x['pos'],*x['rot'],x['scale'],x['model_id']))
    else: dest.write_text(json.dumps({'instances':out},indent=2),encoding='utf8')
    print(f'scatter instances: {len(out)}')

def main(argv=None):
    ap=argparse.ArgumentParser(prog='python -m satools'); sub=ap.add_subparsers(dest='cmd',required=True)
    a=sub.add_parser('inventory'); a.add_argument('--game',required=True); a.add_argument('--zone',required=True); a.add_argument('--out',required=True); a.set_defaults(func=inventory)
    a=sub.add_parser('scatter'); a.add_argument('--game',required=True); a.add_argument('--zone',required=True); a.add_argument('--rules',required=True); a.add_argument('--seed',type=int,default=0); a.add_argument('--out',required=True); a.set_defaults(func=scatter)
    x=ap.parse_args(argv); x.func(x)
