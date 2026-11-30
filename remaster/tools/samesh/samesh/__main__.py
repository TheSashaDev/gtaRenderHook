"""CLI: python -m samesh {dff-info,dff2obj,simplify,meshlets,hlod}."""
import argparse,json,shutil
import numpy as np
from .dff import read_dff
from .meshlet import build_meshlets
from .simplify import simplify_mesh
from .hlod import Instance,build_hlod,write_sahl

def main(argv=None):
 p=argparse.ArgumentParser(prog='python -m samesh');sub=p.add_subparsers(dest='cmd',required=True)
 a=sub.add_parser('dff-info',help='inspect DFF geometry/chunks');a.add_argument('input')
 a=sub.add_parser('dff2obj',help='export non-native DFF geometry as OBJ');a.add_argument('input');a.add_argument('output')
 a=sub.add_parser('simplify',help='true QEM simplify npz vertices/indices');a.add_argument('input');a.add_argument('output');a.add_argument('--triangles',type=int,required=True);a.add_argument('--fast',action='store_true',help='explicit lower-quality face decimation')
 a=sub.add_parser('meshlets',help='build meshlets from npz');a.add_argument('input');a.add_argument('output');a.add_argument('--max-vertices',type=int,default=64);a.add_argument('--max-triangles',type=int,default=124)
 a=sub.add_parser('hlod',help='build SAHL from JSON instances and npz models');a.add_argument('input');a.add_argument('output');a.add_argument('--cell',type=float,default=256)
 x=p.parse_args(argv)
 if x.cmd=='dff-info':
  d=read_dff(open(x.input,'rb'));print(json.dumps({'geometries':len(d.geometries),'frames':len(d.frames),'atomics':len(d.atomics),'geometry_details':[{'vertices':len(g.vertices),'triangles':len(g.indices),'materials':len(g.materials),'meshes':len(g.meshes)} for g in d.geometries]},indent=2));return 0
 if x.cmd=='dff2obj':
  d=read_dff(open(x.input,'rb'))
  with open(x.output,'w') as f:
   off=1
   for g in d.geometries:
    for v in g.vertices:f.write('v %.9g %.9g %.9g\n'%tuple(v))
    for t in g.indices:f.write('f %d %d %d\n'%tuple((t+off)))
    off+=len(g.vertices)
  return 0
 if x.cmd=='simplify':
  z=np.load(x.input);v=z['vertices'];i=z['indices']
  sv,si=simplify_mesh(v,i,target_triangles=x.triangles,fast=x.fast);np.savez(x.output,vertices=sv,indices=si);return 0
 if x.cmd=='meshlets':
  z=np.load(x.input);v=z['vertices'];i=z['indices'];ms=build_meshlets(v,i,x.max_vertices,x.max_triangles)
  np.savez(x.output,vertices=v,indices=i,meshlet_vertices=np.array([m.vertices for m in ms],dtype=object),meshlet_triangles=np.array([m.triangles for m in ms],dtype=object));return 0
 if x.cmd=='hlod':
  cfg=json.load(open(x.input));ins=[]
  for q in cfg['instances']:
   z=np.load(q['model']);ins.append(Instance({'vertices':z['vertices'],'indices':z['indices']},q['position'],q.get('quaternion',[0,0,0,1]),q.get('name','')))
  write_sahl(build_hlod(ins,cell_sizes=(x.cell,)),x.output);return 0
 return 0
if __name__=='__main__':raise SystemExit(main())
