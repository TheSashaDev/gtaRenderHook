"""Command line interface for synthetic/user-owned animation data."""
import argparse,json,sys
from .ifp import read_ifp,write_anp3,IFP,Animation,BoneTrack,Frame
from .bvh import parse_bvh
from .retarget import retarget
from .skeleton import sa_skeleton
from .export import write_mmdb,clip_to_ifp

def main(argv=None):
 p=argparse.ArgumentParser(prog='python -m saanim'); s=p.add_subparsers(dest='cmd',required=True)
 a=s.add_parser('info'); a.add_argument('file')
 a=s.add_parser('ifp2json'); a.add_argument('input'); a.add_argument('output')
 a=s.add_parser('json2ifp'); a.add_argument('input'); a.add_argument('output')
 a=s.add_parser('bvh2ifp'); a.add_argument('input'); a.add_argument('output'); a.add_argument('--scale',type=float,help='source units to metres; CMU ASF/AMC cgspeed uses 0.056444'); a.add_argument('--height',type=float,default=1.8)
 a=s.add_parser('bvh2mmdb'); a.add_argument('input'); a.add_argument('output'); a.add_argument('--scale',type=float,help='source units to metres; CMU ASF/AMC cgspeed uses 0.056444'); a.add_argument('--height',type=float,default=1.8)
 a=s.add_parser('dffskel'); a.add_argument('input'); a.add_argument('output',nargs='?')
 x=p.parse_args(argv)
 if x.cmd=='info':
  z=read_ifp(open(x.file,'rb').read()); print({'magic':z.magic.decode(),'name':z.name,'animations':len(z.animations),'size':z.declared_size})
 elif x.cmd=='ifp2json':
  z=read_ifp(open(x.input,'rb').read()); import base64
  json.dump({'schema':'saanim-ifp-json-v1','name':z.name,'time_unit':z.time_unit,'lenient':bool(getattr(z,'lenient',False)),'trailing_b64':base64.b64encode(getattr(z,'trailing',b'')).decode(),'animations':[{'name':a.name,'flag':a.flag,'frame_data_size':a.frame_data_size,'bones':[{'name':b.name,'type':b.frame_type,'id':b.bone_id,'frames':[{'rotation':f.rotation.tolist(),'time':f.time,'translation':None if f.translation is None else list(f.translation),'raw_rotation':list(f.raw_rotation) if f.raw_rotation is not None else None,'raw_translation':list(f.raw_translation) if f.raw_translation is not None else None,'raw_time':f.raw_time} for f in b.frames]} for b in a.bones]} for a in z.animations]},open(x.output,'w'),indent=2)
 elif x.cmd=='json2ifp':
  d=json.load(open(x.input));
  anims=[]
  for aa in d['animations']:
   bones=[]
   for bb in aa['bones']:
    fs=[]
    for ff in bb['frames']:
     rq=tuple(ff['raw_rotation']) if ff.get('raw_rotation') is not None else None
     rt=tuple(ff['raw_translation']) if ff.get('raw_translation') is not None else None
     fs.append(Frame(ff['rotation'],ff.get('time',0),ff.get('translation'),rq,rt,ff.get('raw_time')))
    bones.append(BoneTrack(bb['name'],bb['type'],bb['id'],fs))
   anims.append(Animation(aa['name'],bones,aa.get('flag',1),aa.get('frame_data_size')))
  z=IFP(d.get('name',''),anims,time_unit=d.get('time_unit',1/30.)); z.lenient=bool(d.get('lenient',False));
  import base64
  z.trailing=base64.b64decode(d.get('trailing_b64','')) if d.get('trailing_b64') else b''
  open(x.output,'wb').write(write_anp3(z))
 elif x.cmd in ('bvh2ifp','bvh2mmdb'):
  c=retarget(parse_bvh(open(x.input).read()),sa_skeleton(),scale=x.scale,target_height=x.height)
  if x.cmd=='bvh2ifp': open(x.output,'wb').write(write_anp3(clip_to_ifp(c)))
  else: write_mmdb([c],c.skeleton,x.output)
 elif x.cmd=='dffskel':
  from .rw import parse_dff
  sk=parse_dff(open(x.input,'rb').read()); obj={'frames':[{'name':f.name,'parent':f.parent,'position':f.position.tolist(),'rotation':f.rotation.tolist()} for f in sk.frames],'hanim':None if sk.hanim is None else {'nodes':[n.__dict__ for n in sk.hanim.nodes]}}
  txt=json.dumps(obj,indent=2); print(txt) if not x.output else open(x.output,'w').write(txt)
if __name__=='__main__': main()
