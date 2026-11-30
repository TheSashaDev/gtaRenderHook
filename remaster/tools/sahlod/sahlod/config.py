from __future__ import annotations
from pathlib import Path
import json,hashlib,shutil
import numpy as np
from satools.ide import parse_ide
from satools.ipl import parse as parse_ipl
from .binary_ipl import BinaryIPL, stream_base_name
from samesh.dff import read_dff
from .core import *
from .rw import write_dff,write_txd

def load_config(path):
 d=json.loads(Path(path).read_text(encoding='utf8')); d.setdefault('_base',str(Path(path).resolve().parent)); return d
def _find(root,name):
 p=Path(name)
 if p.is_file():return p
 if root:
  q=Path(root)/name
  if q.is_file():return q
  hits=list(Path(root).rglob(p.name)); return hits[0] if hits else None
 return None

def generate(config_or_path):
    cfg=load_config(config_or_path) if isinstance(config_or_path,(str,Path)) else dict(config_or_path)
    root=Path(cfg.get('game',cfg.get('_base',''))) if cfg.get('game',cfg.get('_base','')) else Path.cwd()
    out=Path(cfg.get('output','sahlod-out')); out=root/out if not out.is_absolute() else out; out.mkdir(parents=True,exist_ok=True)
    opt=Options(**{k:v for k,v in cfg.items() if k in Options.__dataclass_fields__})
    ide_files=cfg.get('ide',cfg.get('ides',[])); ipl_files=cfg.get('ipl',cfg.get('ipls',[])); dff_dir=cfg.get('dff_dir',cfg.get('models',''))
    ide_map={}; ide_by_id={}; txd_paths={}; used=set()
    for fn in ide_files:
        p=_find(root,fn)
        if not p: continue
        for r in parse_ide(p).records:
            if r.model: ide_map[r.model.casefold()]=r
            if r.id is not None: used.add(r.id); ide_by_id[r.id]=r
            if r.txd: txd_paths.setdefault(r.txd.casefold(),_find(root,Path(cfg.get('txd_dir',''))/(r.txd+'.txd')))
    # Load configured text IPLs and preserve their source identity. Binary stream
    # entries may be loose files or IMG members; stream_base_name pairs them with
    # the matching text IPL basename (CIplStore's IplDef name is the logical IPL).
    text_files={}; binary_files={}; binary_names={}
    for fn in ipl_files:
        p=_find(root,fn)
        if not p: continue
        try:
            raw=p.read_bytes(); f=parse_ipl(raw,str(p))
        except Exception: continue
        if f.binary:
            binary_files[str(p)]=BinaryIPL.parse(raw,str(p)); binary_names[str(p)]=p.name
        else: text_files[str(p)]=f
    # gta3.img and other IMG archives commonly contain *_streamN.ipl. Names are
    # retained for mod-loader replacement; source archives are never modified.
    try:
        from satools.img import IMGArchive
        for img in sorted(root.rglob('*.img')):
            try:
                with IMGArchive(img) as arc:
                    for name in arc.names():
                        if '_stream' not in name.casefold() or not name.casefold().endswith('.ipl'): continue
                        key=f'{img}!{name}'
                        if key in binary_files: continue
                        data=arc.read(name); binary_files[key]=BinaryIPL.parse(data,key); binary_names[key]=Path(name).name
            except Exception: continue
    except Exception: pass
    text_by_name={Path(src).name.casefold():src for src in text_files}
    rows=[]; external_refs=set(); binary_links={}
    for src,f in text_files.items():
        for local,x in enumerate(f.instances):
            ir=ide_map.get(x.model.casefold()) or ide_by_id.get(x.model_id); model_name=ir.model if ir else x.model
            rows.append(Candidate(model_name,tuple(x.pos),tuple(x.rot),x.interior,x.lod,src,x.model_id,ir.draw_dist if ir else None,ir.section if ir else 'objs',source_dff=str(_find(root,Path(dff_dir)/(model_name+'.dff')) or ''),source_txd='',row_index=local))
    # Resolve each binary row's LOD index against the paired text INST block.
    for bsrc,bipl in binary_files.items():
        tname=stream_base_name(binary_names[bsrc]); tsrc=text_by_name.get(tname)
        if not tsrc:
            binary_links[bsrc]=[]; continue
        tf=text_files[tsrc]; links=[]
        for bi,x in enumerate(bipl.instances):
            ti=int(x.lod)
            if 0<=ti<len(tf.instances):
                external_refs.add((tsrc,ti)); links.append((bi,tsrc,ti))
        binary_links[bsrc]=links
    dffs={}; rej={}
    for c in rows:
        p=Path(c.source_dff) if c.source_dff else _find(root,Path(dff_dir)/(c.model+'.dff'))
        if p:
            try: dffs[c.model.casefold()]=read_dff(p.read_bytes())
            except Exception as e: rej[c.row_index]=f'DFF read failed: {e}'
    selected,reasons=select_instances(rows,ide_map,opt.include_unlinked,cfg.get('script_models'),dffs,external_refs); results=[]; cells={}; result_keys={}
    textures={}
    try:
        from satxd import parse_txd
        for tp in txd_paths.values():
            if tp and Path(tp).is_file():
                for tex in parse_txd(Path(tp).read_bytes()).textures: textures.setdefault(tex.name,tex.rgba)
    except Exception: textures={}
    for c in selected:
        k=(int(c.interior),int(np.floor(c.position[0]/opt.grid_size)),int(np.floor(c.position[1]/opt.grid_size)))
        cells.setdefault(k,[]).append(c)
    for key,mem in sorted(cells.items()):
        mem=[x for x in mem if x.model.casefold() in dffs]
        if not mem: continue
        # A cluster may only use rows with the same switch family. Existing LOD
        # targets with differing IDE distances are unsafe to collapse together.
        # Count every HD row (text and binary stream) that points at one of
        # these selected LOD rows. Stock SA independently requests children and
        # its current fallback is unsafe for partially streamed multi-child LODs.
        mem_keys={(x.source,x.row_index) for x in mem}; child_count=0
        for tsrc,tf in text_files.items():
            for i,x in enumerate(tf.instances):
                if (tsrc,x.lod) in mem_keys: child_count += 1
        for blinks in binary_links.values():
            for _bi,tsrc,ti in blinks:
                if (tsrc,ti) in mem_keys: child_count += 1
        validate_hlod_children(child_count)
        family_distance=validate_visibility_family(mem,3000.0)
        g,src,nmat=merge_cell(mem,dffs,opt.target_triangles,opt.preserve_uv,opt.preserve_colors); mid=free_model_id(used,opt.max_model_id)
        if mid is None: raise RuntimeError('model ID range is exhausted')
        used.add(mid); name=f'{opt.model_prefix}_{key[0]}_{key[1]}_{key[2]}'; center=(g.vertices.min(0)+g.vertices.max(0))*.5 if len(g.vertices) else np.zeros(3); radius=float(np.max(np.linalg.norm(g.vertices-center,axis=1))) if len(g.vertices) else 0.; g.vertices=np.asarray(g.vertices,np.float32)-center.astype(np.float32)
        write_dff(g,out/(name+'.dff')); wanted={getattr(m,'texture',None) for m in (g.materials or [])}; write_txd({k:textures[k] for k in wanted if k in textures},out/(name+'.txd'))
        source_draws=sum(max(1,len(getattr(dffs[m.model.casefold()],'meshes',[]))) for m in mem); out_draws=max(1,nmat)
        results.append({'name':name,'id':mid,'cell':key,'members':len(mem),'hd_children':child_count,'triangles':len(g.indices),'source_triangles':src,'triangle_reduction':(1-len(g.indices)/src) if src else 0.0,'vertices':len(g.vertices),'materials':nmat,'source_draw_calls':source_draws,'draw_calls':out_draws,'draw_call_reduction':(1-out_draws/source_draws) if source_draws else 0.0,'memory_estimate_bytes':int(len(g.vertices)*(12+(8 if g.uvs is not None else 0)+(4 if g.colors is not None else 0)+(12 if g.normals is not None else 0))+len(g.indices)*12),'draw_distance':max(family_distance, max(300.0,min(3000.0,float(opt.draw_distance)))),'center':center.tolist(),'radius':radius,'dff':name+'.dff','txd':name+'.txd'})
        result_keys[name]={(x.source,x.row_index) for x in mem}
    (out/'sahlod.ide').write_text('objs\n'+'\n'.join(f"{r['id']}, {r['name']}, {r['name']}, 1, {r['draw_distance']:.3f}, 0" for r in results)+'\nend\n',encoding='utf8')
    # Append generated HLODs to matching text IPLs; their row indices are the
    # indices consumed by binary stream rows according to the verified pairing.
    ipl_outputs=[]; text_hlod_index={}
    for src,parsed in text_files.items():
        original=Path(src).read_text(encoding='utf8'); adds=[]; updates={}
        for r in results:
            keys=result_keys[r['name']]; mine=[x for x in selected if (x.source,x.row_index) in keys]
            if not mine: continue
            adds.append({'model_id':r['id'],'model':r['name'],'interior':r['cell'][0],'position':r['center'],'rotation':(0.,0.,0.,1.),'lod':-1}); text_hlod_index[(src,r['name'])]=len(parsed.instances)+len(adds)-1
            for i,x in enumerate(parsed.instances):
                if x.lod>=0 and x.lod<len(parsed.instances) and (src,x.lod) in keys: updates[i]=text_hlod_index[(src,r['name'])]
        if adds:
            dest=out/Path(src).name; dest.write_text(append_hlod_instances(original,adds,updates),encoding='utf8'); ipl_outputs.append(dest.name)
    binary_outputs=[]; unpaired=[]
    for bsrc,bipl in binary_files.items():
        updates={}
        for bi,tsrc,ti in binary_links.get(bsrc,[]):
            for r in results:
                if (tsrc,ti) in result_keys[r['name']] and (tsrc,r['name']) in text_hlod_index: updates[bi]=text_hlod_index[(tsrc,r['name'])]
        if updates:
            dest=out/binary_names[bsrc]; bipl.write(dest,updates=updates); binary_outputs.append(dest.name)
        elif binary_links.get(bsrc): unpaired.append(binary_names[bsrc])
    report={'options':opt.__dict__,'cells':results,'rejected':reasons|rej,'source_rows':len(rows),'selected_rows':len(selected),'ipl_outputs':ipl_outputs,'binary_ipl_outputs':binary_outputs,'binary_ipl_unpaired':unpaired,'binary_ipl_pairing':'stream basename with _streamN removed -> text IPL basename','visibility_policy':'single HD child only; Renderer.cpp independently requests children and its current ProcessLodRenderLists fallback hides a parent after any child renders, so N>1 is refused'}
    (out/'report.json').write_text(json.dumps(report,indent=2),encoding='utf8'); return report
