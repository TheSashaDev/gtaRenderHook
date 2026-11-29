from __future__ import annotations
import argparse,json,sys
from pathlib import Path
import numpy as np
from PIL import Image
from .ingest import scan,ingest_set
from .validate import validate,report_text,report_json
from .process import mip_chain, toksvig_adjust_roughness
from .bc import encode_bc4,encode_bc5,encode_bc7_mode6
from .dds import write_dds,read_dds
from .manifest import save,load_validate,make_entry

def _save_mips(path,levels,fmt,enc):
 write_dds(path,levels[0].shape[1],levels[0].shape[0],fmt,[enc(x) for x in levels])
def cmd_ingest(a):
 sets=[]
 for i in scan(a.input):
  o=ingest_set(i,a.default_roughness); sets.append({'name':i['name'],'scheme':i['scheme'],'maps':sorted(k for k in o if k not in ('source',))})
 print(json.dumps(sets,indent=2,ensure_ascii=False))
def cmd_validate(a):
 maps={}
 for p in Path(a.input).glob('*'):
  if p.suffix.lower() in ('.png','.jpg','.jpeg','.tif','.tiff'):maps[p.stem]=np.asarray(Image.open(p).convert('RGBA'))
 if 'albedo' not in maps:
  found=scan(a.input)
  if found:maps=ingest_set(found[0])
 r=validate(maps,a.declared_alpha);Path(a.json).write_text(report_json(r),encoding='utf8') if a.json else None;print(report_text(r),end='');return 0 if r['ok'] else 2
def cmd_build(a):
 found=scan(a.input)
 if not found:raise SystemExit('no recognized material maps')
 o=ingest_set(found[0],a.default_roughness);out=Path(a.output);out.mkdir(parents=True,exist_ok=True)
 if 'albedo' in o:
  x=o['albedo']; rgb=x[...,:3]/255.; alpha=x[...,3:4] if x.shape[-1]>3 else np.ones(x.shape[:2]+(1,),np.float32); al=np.concatenate([rgb,alpha],2)
  _save_mips(out/(found[0]['name']+'_alb.dds'),mip_chain(al,'srgb'),'BC7_UNORM_SRGB',encode_bc7_mode6)
 if 'normal' in o:
  n=o['normal'][...,:3]/255.; _save_mips(out/(found[0]['name']+'_nrm.dds'),mip_chain(n,normal=True),'BC5_UNORM',lambda x:encode_bc5(np.clip(x[...,:2]*255,0,255).astype(np.uint8)))
 orm=np.stack([o['ao'],o['roughness'],o['metal']],-1)
 raw_nlevels=mip_chain(o['normal'][...,:3]/255.) if 'normal' in o else None
 orm_levels=mip_chain(orm)
 if raw_nlevels is not None:
  rlevels=mip_chain(o['roughness'])
  orm_levels=[np.stack([m[...,0], (rlevels[i] if i==0 else toksvig_adjust_roughness(rlevels[i],raw_nlevels[i])), m[...,2]],-1) for i,m in enumerate(orm_levels)]
 _save_mips(out/(found[0]['name']+'_orm.dds'),orm_levels,'BC7_UNORM',encode_bc7_mode6)
 if 'height' in o:_save_mips(out/(found[0]['name']+'_hgt.dds'),mip_chain(o['height']),'BC4_UNORM',encode_bc4)
 print(f'built {found[0]["name"]} -> {out}')
def cmd_inspect(a):
 d=read_dds(a.file);print(json.dumps({'width':d.width,'height':d.height,'format':d.fmt,'mips':len(d.mips),'bytes':[len(x) for x in d.mips]},indent=2))
def main():
 p=argparse.ArgumentParser(prog='python -m satex',description='Offline PBR texture pipeline')
 s=p.add_subparsers(dest='cmd',required=True)
 q=s.add_parser('ingest',help='scan source maps');q.add_argument('input');q.add_argument('--default-roughness',type=float,default=.5);q.set_defaults(fn=cmd_ingest)
 q=s.add_parser('validate',help='validate source images');q.add_argument('input');q.add_argument('--json');q.add_argument('--declared-alpha',action='store_true');q.set_defaults(fn=cmd_validate)
 q=s.add_parser('build',help='build DDS PBR set');q.add_argument('input');q.add_argument('-o','--output',required=True);q.add_argument('--default-roughness',type=float,default=.5);q.set_defaults(fn=cmd_build)
 q=s.add_parser('inspect',help='inspect a DX10 DDS');q.add_argument('file');q.set_defaults(fn=cmd_inspect)
 q=s.add_parser('manifest',help='validate or create manifest');q.add_argument('file');q.add_argument('--create',action='store_true');q.set_defaults(fn=lambda a: (save(a.file,[]) or print(a.file)) if a.create else (print('OK') if not load_validate(a.file) else None))
 a=p.parse_args();return a.fn(a) or 0
if __name__=='__main__':sys.exit(main())
