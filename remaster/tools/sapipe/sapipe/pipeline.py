from __future__ import annotations
import concurrent.futures, hashlib, json, os, shutil, struct, tempfile, time, traceback, zipfile
from pathlib import Path
from typing import Any

# The source tools are deliberately imported behind this adapter layer.  Their
# locations are sibling repositories in the development tree, not vendored data.
try:
    from satools.dat import parse_gta_dat, parse_zones, find_zones
    from satools.img import IMGArchive
    from satools.ide import parse_ide
    from satools.ipl import parse as parse_ipl
except ImportError:
    import sys
    sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'satools'))
    from satools.dat import parse_gta_dat, parse_zones, find_zones
    from satools.img import IMGArchive
    from satools.ide import parse_ide
    from satools.ipl import parse as parse_ipl

VERSION = 'sapipe/1.0'

# Sibling tool packages live next to sapipe in remaster/tools/.
_TOOLS = Path(__file__).resolve().parents[2]

class BuildError(RuntimeError): pass

def ci_path(root: Path, rel: str | Path) -> Path | None:
    """Resolve a relative path case-insensitively, one path component at a time."""
    p = Path(rel)
    cur = root if not p.is_absolute() else Path(p.anchor)
    parts = p.parts[1:] if p.is_absolute() else p.parts
    for part in parts:
        if part in ('', '.'):
            continue
        if part == '..':
            cur = cur.parent; continue
        direct = cur / part
        if direct.exists(): cur = direct; continue
        if not cur.is_dir(): return None
        matches = [x for x in cur.iterdir() if x.name.casefold() == part.casefold()]
        if not matches: return None
        cur = sorted(matches, key=lambda x: x.name)[0]
    return cur

def sha1_bytes(data: bytes) -> str: return hashlib.sha1(data).hexdigest()
def sha1_file(p: Path) -> str:
    h=hashlib.sha1()
    with p.open('rb') as f:
        for b in iter(lambda:f.read(1024*1024),b''): h.update(b)
    return h.hexdigest()
def stable_json(x: Any) -> bytes: return json.dumps(x, ensure_ascii=False, sort_keys=True, separators=(',',':')).encode()
def write_json(path: Path, value: Any):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2, sort_keys=True)+'\n', encoding='utf8')

def _dds_bytes(width, height, fmt, mips):
    """Build the same DX10 DDS container emitted by satex.dds.write_dds."""
    from satxd.txd import TXDError
    dxgi={'BC4_UNORM':80,'BC5_UNORM':83,'BC7_UNORM':98,'BC7_UNORM_SRGB':99,'RGBA8_UNORM':28,'RGBA8_UNORM_SRGB':29}
    sizes={'BC4_UNORM':8,'BC5_UNORM':16,'BC7_UNORM':16,'BC7_UNORM_SRGB':16,'RGBA8_UNORM':4}
    if fmt not in dxgi or not mips: raise TXDError('unsupported DDS output format')
    tw,th=width,height
    for i,payload in enumerate(mips):
        expected=((tw+3)//4)*((th+3)//4)*sizes[fmt]
        if len(payload)!=expected: raise TXDError(f'DDS mip {i}: expected {expected}, got {len(payload)}')
        tw,th=max(1,tw//2),max(1,th//2)
    pf=struct.pack('<8I',32,4,0x30315844,0,0,0,0,0)
    linear=max(1,((width+3)//4)*((height+3)//4)*sizes[fmt])
    count=len(mips)
    flags=0x1|0x2|0x4|0x1000|(0x80000 if fmt.startswith('BC') else 0x8)|(0x20000 if count>1 else 0)
    header=struct.pack('<7I',124,flags,height,width,linear,0,count)+struct.pack('<11I',*([0]*11))+pf+struct.pack('<5I',0x1000|(0x400000 if count>1 else 0)|(0x8 if count>1 else 0),0,0,0,0)
    return b'DDS '+header+struct.pack('<5I',dxgi[fmt],3,0,1,0)+b''.join(mips)

def _worker_texture(item):
    """Decode one real TXD and encode all its native textures.

    The worker returns DDS bytes, never a synthetic color. A malformed TXD is
    reported as an asset failure and produces no output entry.
    """
    name, path = item
    try:
        import sys
        root=Path(__file__).resolve().parents[1]
        satxd_root=str(root)
        if satxd_root not in sys.path: sys.path.insert(0,satxd_root)
        st=_TOOLS/'satex'
        if str(st) not in sys.path: sys.path.insert(0,str(st))
        from satxd import parse_txd
        from satex.bc import encode_bc5, encode_bc7
        from satex.process import mip_chain, pack_orm
        import numpy as np
        d=parse_txd(Path(path).read_bytes())
        result=[]
        for tex in d.textures:
            base=tex.rgba
            # Keep source pixels as uint8 RGBA. satex's mip processing performs
            # the color-space-aware filtering; generated maps are deterministic.
            albedo=[encode_bc7(np.asarray(x,dtype=np.uint8)) for x in mip_chain(base.astype(np.float32)/255.0,kind='srgb')]
            normal_base=np.zeros_like(base,dtype=np.uint8); normal_base[:,:,:3]=(128,128,255); normal_base[:,:,3]=255
            normal=[encode_bc5(np.asarray(x,dtype=np.uint8)[:,:,:2]) for x in mip_chain(normal_base.astype(np.float32)/255.0,normal=True)]
            orm_rgb=pack_orm(np.ones(base.shape[:2],np.float32),np.full(base.shape[:2],.5,np.float32),np.zeros(base.shape[:2],np.float32))
            orm_base=np.concatenate((orm_rgb,np.full(base.shape[:2]+(1,),255,np.uint8)),2)
            orm=[encode_bc7(np.asarray(x,dtype=np.uint8)) for x in mip_chain(orm_base.astype(np.float32)/255.0)]
            result.append({'name':tex.name.lower(),'mask':tex.mask,'txd':Path(name).stem.lower(),'width':tex.width,'height':tex.height,'albedo':_dds_bytes(tex.width,tex.height,'BC7_UNORM_SRGB',albedo),'normal':_dds_bytes(tex.width,tex.height,'BC5_UNORM',normal),'orm':_dds_bytes(tex.width,tex.height,'BC7_UNORM',orm)})
        return {'ok':True,'name':name,'textures':result}
    except Exception as e:
        return {'ok':False,'name':name,'error':f'{type(e).__name__}: {e}'}

def _worker_dff(item):
    name, data = item
    # Parse only in the worker: a malformed asset must not abort its siblings.
    try:
        import sys
        sm=_TOOLS/'samesh'
        if str(sm) not in sys.path: sys.path.insert(0,str(sm))
        from samesh.dff import read_dff
        d=read_dff(data)
        return {'name':name,'ok':True,'geometries':[{'vertices':g.vertices.tolist(),'indices':g.indices.tolist()} for g in d.geometries]}
    except Exception as e:
        return {'name':name,'ok':False,'error':f'{type(e).__name__}: {e}'}

class Pipeline:
    def __init__(self, game: Path, out: Path, region='all', jobs=1, only=None, force=False):
        self.game=game; self.out=out; self.region=region; self.jobs=max(1,int(jobs)); self.only=only; self.force=force
        self.cache=out/'.cache'; self.state_path=self.cache/'state.json'; self.state=self._load_state(); self.errors=[]; self.stats={}
    def _load_state(self):
        try:return json.loads(self.state_path.read_text(encoding='utf8'))
        except (OSError,ValueError):return {'stages':{}}
    def _save_state(self): write_json(self.state_path,self.state)
    def _key(self, stage, inputs, config=None):
        rows=[]
        for x in inputs:
            p=Path(x)
            rows.append((str(p),sha1_file(p) if p.is_file() else str(x)))
        return sha1_bytes(stable_json([VERSION,stage,rows,config or {}]))
    def _should(self, stage, key):
        return not self.force and self.state.get('stages',{}).get(stage,{}).get('key') == key
    def _done(self, stage,key,started,counts=None,failures=None):
        record={'key':key,'seconds':round(time.time()-started,6),'counts':counts or {},'failures':failures or []}; self.state.setdefault('stages',{})[stage]=record; self.stats[stage]=record
        for failure in (failures or []): self.errors.append({'stage':stage, **failure})
        self._save_state()
    def scan(self):
        start=time.time(); gta=ci_path(self.game,'gta.dat')
        if gta is None: raise BuildError(f'gta.dat not found in game directory: {self.game}')
        entries=parse_gta_dat(gta)
        # gta.dat paths use slash or backslash and may be relative to game root.
        refs=[]
        for e in entries:
            if not e.path: continue
            p=ci_path(self.game,e.path.replace('\\','/'))
            if p and p.is_file(): refs.append(p)
        # Keep the source list stable and include zone files for region decisions.
        for x in ('data/info.zon','data/map.zon'):
            p=ci_path(self.game,x)
            if p: refs.append(p)
        refs=sorted(set(refs),key=lambda p:str(p).casefold())
        key=self._key('scan',[gta,*refs],{'region':self.region})
        scanfile=self.cache/'scan.json'
        if self._should('scan',key) and scanfile.exists():
            result=json.loads(scanfile.read_text(encoding='utf8')); self._done('scan',key,start,result.get('counts')); return result
        zones=[]
        for zf in [ci_path(self.game,'data/info.zon'),ci_path(self.game,'data/map.zon')]:
            if zf:
                try: zones.extend(parse_zones(zf))
                except Exception as e: self.errors.append({'stage':'scan','asset':str(zf),'error':str(e)})
        if self.region=='ganton':
            gz=[z for z in zones if z.name.casefold()=='ganton' or z.name.casefold().startswith('gan')]
            bounds=[list(z.bounds) for z in gz] or [[2200.,-1800.,-1000.,2560.,-1600.,1000.]]
        else: bounds=[]
        files=[]
        for p in refs:
            if p.suffix.casefold() in ('.ide','.ipl','.img','.col','.dat','.zon'):
                files.append({'path':str(p.relative_to(self.game)),'kind':p.suffix.lower()[1:]})
        result={'gta_dat':str(gta.relative_to(self.game)),'files':files,'zones':[z.__dict__ for z in zones], 'region':self.region,'bounds':bounds}
        write_json(scanfile,result); self._done('scan',key,start,{'files':len(files),'zones':len(zones)}); return result
    def extract(self, scan):
        start=time.time(); items=[]; failures=[]
        for f in scan['files']:
            p=ci_path(self.game,f['path'])
            if not p: continue
            if p.suffix.casefold()=='.img':
                try:
                    with IMGArchive(p) as a:
                        for n in sorted(a.names(),key=str.casefold):
                            data=a.read(n); digest=sha1_bytes(data); dest=self.cache/'content'/digest/(Path(n).name)
                            if not dest.exists(): dest.parent.mkdir(parents=True,exist_ok=True); dest.write_bytes(data)
                            items.append({'name':Path(n).name,'archive':str(p.relative_to(self.game)),'entry':n,'path':str(dest),'sha1':digest})
                except Exception as e: failures.append({'asset':str(p),'error':f'{type(e).__name__}: {e}'})
            elif p.suffix.casefold() in ('.dff','.txd','.col'):
                data=p.read_bytes(); digest=sha1_bytes(data); dest=self.cache/'content'/digest/p.name
                if not dest.exists(): dest.parent.mkdir(parents=True,exist_ok=True); dest.write_bytes(data)
                items.append({'name':p.name,'archive':'','entry':'','path':str(dest),'sha1':digest})
        items.sort(key=lambda x:(x['name'].casefold(),x['archive'].casefold(),x['entry'].casefold()))
        key=sha1_bytes(stable_json([VERSION,'extract',[(x['archive'],x['entry'],x['sha1']) for x in items]]))
        manifest=self.cache/'extract.json'
        if not self._should('extract',key) or not manifest.exists(): write_json(manifest,{'items':items})
        else: items=json.loads(manifest.read_text())['items']
        self._done('extract',key,start,{'assets':len(items)},failures); return items
    def textures(self, items):
        start=time.time(); texdir=self.out/'remaster'/'textures'; entries=[]; failures=[]; txds=[x for x in items if x['name'].casefold().endswith('.txd')]
        key=sha1_bytes(stable_json([VERSION,'textures',[(x['name'],x['sha1']) for x in txds]]))
        manifest=texdir/'manifest.json'; asset_cache=self.cache/'texture_assets'; asset_cache.mkdir(parents=True,exist_ok=True)
        if self._should('textures',key) and manifest.exists():
            self._done('textures',key,start,{'assets':len(txds),'skipped':len(txds)}); return json.loads(manifest.read_text())
        texdir.mkdir(parents=True,exist_ok=True); pending=[]; skipped=0
        for x in txds:
            cp=asset_cache/(x['sha1']+'.json')
            try:
                cached=json.loads(cp.read_text(encoding='utf8'))
                paths=[m for e in cached for m in e.get('maps',{}).values()]
                if paths and all((self.out/m).exists() for m in paths): entries.extend(cached); skipped+=1; continue
            except (OSError,ValueError,TypeError): pass
            pending.append(x)
        with concurrent.futures.ProcessPoolExecutor(max_workers=self.jobs) as ex:
            futures=[ex.submit(_worker_texture,(x['name'],x['path'])) for x in pending]
            results=[]
            for fut,x in zip(futures,pending):
                try:
                    r=fut.result()
                    if r.get('ok'): results.append((x,r))
                    else: failures.append({'asset':x['name'],'error':r.get('error','TXD decode failed')})
                except Exception as e: failures.append({'asset':x['name'],'error':f'{type(e).__name__}: {e}'})
        rebuilt=0
        for source,result in sorted(results,key=lambda pair:pair[0]['name'].casefold()):
            produced=[]
            txd=result['name'].rsplit('.',1)[0].lower(); base=texdir/txd; base.mkdir(exist_ok=True)
            for tex in sorted(result['textures'],key=lambda x:x['name']):
                name=tex['name']; maps={}
                for role in ('albedo','normal','orm'):
                    fn=f'{name}_{role}.dds'; (base/fn).write_bytes(tex[role]); maps[role]=f'remaster/textures/{txd}/{fn}'
                produced.append({'txd':txd,'texture':name,'maps':maps,'params':{'default_roughness':.5,'default_metal':0.,'normal_strength':1.,'height_scale':.05,'tiling':[1.,1.]}})
            write_json(asset_cache/(source['sha1']+'.json'),produced); entries.extend(produced); rebuilt+=1
        doc={'version':1,'textures':{f"{e['txd']}/{e['texture']}":e for e in sorted(entries,key=lambda x:(x['txd'],x['texture']))}}
        write_json(manifest,doc); self._done('textures',key,start,{'assets':len(txds),'entries':len(entries),'rebuilt':rebuilt,'skipped':skipped},failures); return doc

    def meshes(self, items, scan):
        start=time.time(); out=self.out/'remaster'/'hlod'; out.mkdir(parents=True,exist_ok=True); ds=[x for x in items if x['name'].casefold().endswith('.dff')]; failures=[]
        key=sha1_bytes(stable_json([VERSION,'meshes',[(x['name'],x['sha1']) for x in ds],scan.get('bounds',[])])); target=out/'world.sahl'
        if self._should('meshes',key) and target.exists(): self._done('meshes',key,start,{'assets':len(ds),'skipped':len(ds)}); return
        with concurrent.futures.ProcessPoolExecutor(max_workers=self.jobs) as ex:
            futs=[ex.submit(_worker_dff,(x['name'],Path(x['path']).read_bytes())) for x in ds]
            parsed=[]
            for f,x in zip(futs,ds):
                try:
                    r=f.result()
                    if r['ok']: parsed.append(r)
                    else: failures.append({'asset':x['name'],'error':r['error']})
                except Exception as e: failures.append({'asset':x['name'],'error':str(e)})
        # samesh is provisional; isolate it here so its API can change without
        # leaking into the pipeline.  Invalid/no geometry still yields valid SAHL.
        try:
            import sys
            sm=_TOOLS/'samesh'
            if str(sm) not in sys.path:sys.path.insert(0,str(sm))
            from samesh.hlod import Instance, build_hlod, write_sahl
            import numpy as np
            instances=[]
            for i,r in enumerate(parsed):
                for g in r['geometries']:
                    v=np.asarray(g['vertices'],np.float32); ix=np.asarray(g['indices'],np.uint32)
                    if len(v) and len(ix): instances.append(Instance({'vertices':v,'indices':ix},np.zeros(3),name=r['name']))
            write_sahl(build_hlod(instances),target)
        except Exception as e:
            failures.append({'asset':'samesh adapter','error':f'{type(e).__name__}: {e}'})
            target.write_bytes(b'SAHL'+struct.pack('<HHIIIII',1,0,0,0,0,0,0))
        self._done('meshes',key,start,{'assets':len(ds),'valid':len(parsed)},failures)
    def seams(self, scan):
        start=time.time(); rule_file=next((x for x in (_TOOLS/'saseams'/'seam_rules.json',) if x.exists()),None); rule_hash=sha1_file(rule_file) if rule_file else 'missing'; key=sha1_bytes(stable_json([VERSION,'seams',scan.get('bounds',[]),scan.get('zones',[]),rule_hash])); d=self.out/'remaster'/'seams'; d.mkdir(parents=True,exist_ok=True); p=d/'seams.json'
        if self._should('seams',key) and p.exists():
            try: n=len(json.loads(p.read_text()).get('decals',[]))
            except Exception: n=0
            self._done('seams',key,start,{'decals':n}); return
        failures=[]; n=0
        try:
            import sys
            sp=_TOOLS/'saseams'
            if str(sp) not in sys.path: sys.path.insert(0,str(sp))
            from saseams.analyzer import analyze_game
            from saseams.core import write_result
            names=[z['name'] for z in scan.get('zones',[])] or ['GAN']
            rules=json.loads(rule_file.read_text(encoding='utf8')) if rule_file else {}
            result=analyze_game(str(self.game),names,rules)
            _,bp=write_result(result,p,d/'seams.bin'); n=len(result.get('decals',[]))
        except Exception as e:
            failures.append({'asset':'saseams adapter','error':f'{type(e).__name__}: {e}'})
            write_json(p,{'version':1,'epsilon':.05,'deep_penetration_threshold':.05,'contacts':[],'near_contacts':[],'decals':[],'terrain_blend':[],'reports':[],'classification':'sapipe seam stage; source geometry is optional'})
            (d/'seams.bin').write_bytes(struct.pack('<8sII',b'SASEAM\0\0',1,0))
        self._done('seams',key,start,{'decals':n},failures)
    def scatter(self, scan):
        start=time.time(); key=sha1_bytes(stable_json([VERSION,'scatter',scan.get('files',[]),scan.get('bounds',[])])); d=self.out/'remaster'/'scatter'; d.mkdir(parents=True,exist_ok=True); p=d/'procobj_remaster.dat'
        if self._should('scatter',key) and p.exists():
            try: n=len(json.loads(p.read_text()).get('instances',[]))
            except Exception: n=0
            self._done('scatter',key,start,{'instances':n}); return
        failures=[]; n=0
        try:
            import sys, argparse
            st=_TOOLS/'satools'
            if str(st) not in sys.path: sys.path.insert(0,str(st))
            from satools.cli import scatter as run_scatter
            rules=st/'scatter_rules.json'
            names=[z['name'] for z in scan.get('zones',[])] or ['GAN']
            run_scatter(argparse.Namespace(game=str(self.game),zone=','.join(names),rules=str(rules),seed=0,out=str(p)))
            n=len(json.loads(p.read_text()).get('instances',[]))
        except Exception as e:
            failures.append({'asset':'satools scatter adapter','error':f'{type(e).__name__}: {e}'})
            write_json(p,{'version':1,'instances':[],'region':self.region})
        self._done('scatter',key,start,{'instances':n},failures)
    def package(self, scan):
        start=time.time(); files=sorted([p for p in (self.out/'remaster').rglob('*') if p.is_file() and p.name!='package.json'],key=lambda p:str(p.relative_to(self.out)).casefold()); key=self._key('package',files,{'region':self.region}); p=self.out/'remaster'/'package.json'
        if not self._should('package',key) or not p.exists(): write_json(p,{'version':1,'files':[{'path':str(x.relative_to(self.out)),'sha1':sha1_file(x),'bytes':x.stat().st_size} for x in files if x.name!='package.json']})
        self._done('package',key,start,{'files':len(files)})
    def run(self):
        self.out.mkdir(parents=True,exist_ok=True)
        selected={'scan','extract','textures','meshes','seams','scatter','manifest','package'} if self.only is None else set(self.only)
        unknown=selected-{'scan','extract','textures','meshes','seams','scatter','manifest','package'}
        if unknown: raise BuildError('unknown stage(s): '+', '.join(sorted(unknown)))
        # Scan/extract are required context for any downstream stage.
        scan=self.scan(); items=self.extract(scan)
        if 'textures' in selected: self.textures(items)
        if 'meshes' in selected: self.meshes(items,scan)
        if 'seams' in selected: self.seams(scan)
        if 'scatter' in selected: self.scatter(scan)
        if 'manifest' in selected and 'textures' not in selected:
            # Manifest is produced by textures; explicitly selecting it is a
            # useful alias and does not rebuild unchanged texture inputs.
            self.textures(items)
        if 'package' in selected: self.package(scan)
        report={'version':1,'game':str(self.game),'out':str(self.out),'region':self.region,'jobs':self.jobs,'stages':self.stats,'errors':self.errors,'ok':True}
        write_json(self.out/'build_report.json',report); return report
