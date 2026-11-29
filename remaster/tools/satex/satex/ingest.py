"""Recognize ambientCG and Poly Haven texture sets."""
from __future__ import annotations
from pathlib import Path
import re, numpy as np
from PIL import Image
AMBIENT={'Color':'albedo','NormalGL':'normal','NormalDX':'normal_dx','Roughness':'roughness','Glossiness':'gloss','Gloss':'gloss','Metalness':'metal','AmbientOcclusion':'ao','Displacement':'height','Opacity':'opacity'}
POLY={'diff':'albedo','nor_gl':'normal','nor_dx':'normal_dx','rough':'roughness','gloss':'gloss','metal':'metal','ao':'ao','disp':'height','arm':'orm'}

def load(path):
 im=Image.open(path)
 return np.asarray(im.convert('RGBA' if 'A' in im.getbands() else 'RGB'))
def _files(src):
 p=Path(src)
 if not p.exists() and p.parent.is_dir():
  hits=[x for x in p.parent.iterdir() if x.name.casefold()==p.name.casefold()]
  if hits: p=hits[0]
 return [p] if p.is_file() else sorted(p for p in p.iterdir() if p.suffix.lower() in ('.png','.jpg','.jpeg','.tif','.tiff','.bmp','.webp'))
def scan(src):
 groups={}
 for p in _files(src):
  stem=p.stem
  role=None; scheme=None; base=None
  for suffix,r in AMBIENT.items():
   m=re.match(r'^(.*)_'+re.escape(suffix)+r'(?:_[0-9]+k)?$',stem,re.I)
   if m:base=m.group(1);role=r;scheme='ambientCG';break
  if role is None:
   for suffix,r in POLY.items():
    m=re.match(r'^(.*)_'+re.escape(suffix)+r'(?:_[0-9]+k)?$',stem,re.I)
    if m:base=m.group(1);role=r;scheme='Poly Haven';break
  if role: groups.setdefault(base,{'name':base,'scheme':scheme,'files':{}})['files'][role]=p
 return list(groups.values())
def _gray(x):
 a=load(x);return a[:,:,0].astype(np.float32)/255

def normal_dx_to_gl(a):
 x=np.asarray(a).copy(); x[...,1]=255-x[...,1]; return x

def ingest_set(item, default_roughness=.5):
 f=item['files']; out={}
 if 'albedo' in f:out['albedo']=load(f['albedo'])
 if 'normal' in f:out['normal']=load(f['normal'])
 elif 'normal_dx' in f:out['normal']=normal_dx_to_gl(load(f['normal_dx']))
 if 'orm' in f:
  a=load(f['orm']);out['ao'],out['roughness'],out['metal']=a[:,:,0],a[:,:,1],a[:,:,2]
 if 'ao' in f:out['ao']=_gray(f['ao'])
 if 'roughness' in f:out['roughness']=_gray(f['roughness'])
 if 'gloss' in f:out['roughness']=1-_gray(f['gloss'])
 if 'metal' in f:out['metal']=_gray(f['metal'])
 if 'height' in f:out['height']=_gray(f['height'])
 if 'opacity' in f:out['opacity']=_gray(f['opacity'])
 shape=next(iter(out.values())).shape[:2] if out else (1,1)
 out.setdefault('ao',np.ones(shape,np.float32));out.setdefault('metal',np.zeros(shape,np.float32));out.setdefault('roughness',np.full(shape,default_roughness,np.float32))
 out['source']=item;return out
