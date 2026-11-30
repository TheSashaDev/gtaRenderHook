from __future__ import annotations
import json
SCHEMA={'$schema':'https://json-schema.org/draft/2020-12/schema','type':'object','required':['version','textures'],'properties':{'version':{'type':'integer'},'textures':{'type':'object','additionalProperties':{'type':'object','required':['txd','texture','maps','params'],'properties':{'txd':{'type':'string'},'texture':{'type':'string'},'maps':{'type':'object'},'params':{'type':'object'}}}}}}
def key(txd,texture):
 # Generic entries (empty txd) are keyed by the texture name alone, like the renderer.
 return f'{txd.lower()}/{texture.lower()}' if txd else texture.lower()
def make_entry(txd,texture,files,params=None):
 p={'default_roughness':.5,'default_metal':0.,'normal_strength':1.,'height_scale':.05,'tiling':[1.,1.]};p.update(params or {})
 return {'txd':txd.lower(),'texture':texture.lower(),'maps':files,'formats':{'albedo':'BC7_UNORM_SRGB','normal':'BC5_UNORM','orm':'BC7_UNORM','height':'BC4_UNORM'},'mips':True,'params':p}
def save(path,entries):
 d={'version':1,'textures':{key(e['txd'],e['texture']):e for e in entries},'schema':SCHEMA};open(path,'w',encoding='utf8').write(json.dumps(d,ensure_ascii=False,indent=2,sort_keys=True))
def validate_manifest(d):
 errs=[]
 if not isinstance(d,dict) or d.get('version')!=1:errs.append('version must be 1')
 if not isinstance(d.get('textures'),dict):return ['textures must be an object']
 for k,e in d['textures'].items():
  for q in ('txd','texture','maps','params'):
   if q not in e:errs.append(f'{k}: missing {q}')
  if k!=key(e.get('txd',''),e.get('texture','')):errs.append(f'{k}: key must be lowercase txd/texture')
  if 'tiling' in e.get('params',{}) and len(e['params']['tiling'])!=2:errs.append(f'{k}: tiling must have 2 values')
 return errs
def load_validate(path):
 d=json.load(open(path,encoding='utf8'));e=validate_manifest(d)
 if e:raise ValueError('; '.join(e))
 return d
