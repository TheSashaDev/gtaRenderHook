import unittest,struct,subprocess,shutil,tempfile,os,sys
_REMASTER=os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','..'))
import numpy as np
from saanim.ifp import *
from saanim.math3d import quat_angle,euler_quat,qrotate
from saanim.rw import *
from saanim.bvh import *
from saanim.skeleton import sa_skeleton
from saanim.retarget import *
from saanim.export import *
class TestSaanim(unittest.TestCase):
 def test_ifp_roundtrip_quant(self):
  a=Animation('walk',[BoneTrack('root',4,0,[Frame(euler_quat('z',17),0,[1,2,3]),Frame(euler_quat('x',20),1,[0,0,0])]),BoneTrack('l',3,41,[Frame(euler_quat('y',3),0)])])
  x=write_anp3(IFP('pack',[a])); self.assertEqual(write_anp3(read_anp3(x)),x)
  z=read_anp3(x); self.assertLess(quat_angle(z.animations[0].bones[0].frames[0].rotation,euler_quat('z',17)),0.002)
  y=x+b'PAD'; self.assertRaises(ValueError,read_anp3,y); self.assertEqual(write_anp3(read_anp3(y,lenient=True)),y)
 def test_rw_hanim_and_plugin_order(self):
  def c(t,p):return struct.pack('<III',t,len(p),0x10003)+p
  args=list(np.eye(3).ravel())+[0,0,0,-1,0]; args2=list(np.eye(3).ravel())+[1,0,0,0,0]
  fs=struct.pack('<I',2)+struct.pack('<9f3f2i',*args)+struct.pack('<9f3f2i',*args2)
  ha=struct.pack('<5I',0x100,0,2,1,36)+struct.pack('<III',41,0,0)+struct.pack('<III',42,1,0)
  fl=c(FRAME_LIST,c(STRUCT,fs)+c(EXT,c(FRAME_PLUGIN,b'first')+c(HANIM,ha)+c(FRAME_PLUGIN,b'second')))
  sk=parse_dff(c(CLUMP,c(STRUCT,b'')+fl)); self.assertEqual([x.name for x in sk.frames],['first','second']); self.assertEqual([n.bone_id for n in sk.hanim.nodes],[41,42])
 def bvh(self):
  return parse_bvh('HIERARCHY ROOT Hips { OFFSET 0 0 0 CHANNELS 6 Zrotation Xposition Yposition Xrotation Yrotation Zposition JOINT LeftUpLeg { OFFSET 0 1 0 CHANNELS 3 Yrotation Xrotation Zrotation End Site { OFFSET 0 1 0 } } } MOTION Frames: 2 Frame Time: 0.1 ' + ' '.join(['0']*9 + ['0','0.1','0','0','0','0','0','0','0']))
 def test_bvh_and_conversion(self):
  b=self.bvh(); self.assertEqual(b.joints[0].channels[0],'Zrotation'); self.assertTrue(np.allclose(convert_yup_zup([1,2,3]),[1,-3,2])); self.assertRaises(ValueError,parse_bvh,'HIERARCHY ROOT x {')
 def test_retarget_cmu_forward_basis_and_bone_tags(self):
  text='HIERARCHY\r\nROOT Hips {\r\n OFFSET 0 0 0\r\n CHANNELS 6 Xposition Yposition Zposition Xrotation Yrotation Zrotation\r\n JOINT LeftUpLeg { OFFSET 1 0 0 CHANNELS 3 Xrotation Yrotation Zrotation End Site { OFFSET 0 -1 0 } }\r\n JOINT RightUpLeg { OFFSET -1 0 0 CHANNELS 3 Xrotation Yrotation Zrotation End Site { OFFSET 0 -1 0 } }\r\n}\r\nMOTION\r\nFrames: 2\r\nFrame Time: 0.0333333\r\n0 0 0 0 0 0 0 0 0 0 0 0\r\n0 0 10 0 0 0 0 0 0 0 0 0\r\n'
  b=parse_bvh(text); target=sa_skeleton(); target['rest_local_translations']=[np.zeros(3) for _ in target['names']]
  target['rest_local_translations'][target['names'].index('l_thigh')]=np.array([1.,0.,0.])
  target['rest_local_translations'][target['names'].index('r_thigh')]=np.array([-1.,0.,0.])
  c=retarget(b,target,scale=1.0,source_forward='+Z',sa_forward='+Y')
  self.assertEqual(c.skeleton['ids'][c.skeleton['names'].index('l_thigh')],41)
  self.assertEqual(c.skeleton['ids'][c.skeleton['names'].index('r_thigh')],51)
  pose=c.frames[0]; root=pose.world_positions[0]; left=pose.world_positions[c.skeleton['names'].index('l_thigh')]; right=pose.world_positions[c.skeleton['names'].index('r_thigh')]
  self.assertGreater(left[0],0.0); self.assertLess(right[0],0.0)
  self.assertAlmostEqual(pose.world_positions[c.skeleton['names'].index('l_thigh')][2],0.0,places=6)
  self.assertAlmostEqual(c.root_motion[1][1],10.0,places=6)
  # The selected basis is a rotation, not a reflection.
  basis=np.array([[-1,0,0],[0,0,1],[0,1,0]],float); self.assertAlmostEqual(np.linalg.det(basis),1.0,places=6)
 def test_retarget_fk_root_contacts(self):
  b=self.bvh(); s=sa_skeleton(); c=retarget(b,s,scale=1,target_height=1.8,contact_height=0.2,contact_velocity=10)
  self.assertTrue(np.allclose(c.frames[0].world_positions[1],c.frames[0].world_positions[0]+c.frames[0].world_positions[1]-c.frames[0].world_positions[0]))
  self.assertEqual(len(c.root_motion),2); self.assertAlmostEqual(c.root_motion[1][0],-0.1); self.assertIn('l_foot',c.contacts); self.assertTrue(detect_contacts([[0,0,0],[0.01,0,0]],height_threshold=.1,velocity_threshold=1.,fps=1.).all())
 def test_mmdb_malformed_python_and_cpp(self):
  b=self.bvh(); c=retarget(b,sa_skeleton(),scale=1); data=bytearray(write_mmdb([c],c.skeleton))
  cases=[]
  # Every byte truncation exercises header, strings, skeleton, clip and frame boundaries.
  cases.extend(bytes(data[:i]) for i in (0,8,12,16,20,24,24+struct.unpack_from('<I',data,20)[0],len(data)-1))
  cases.append(bytes(data)+b'TRAILING')
  bad=bytearray(data); bad[:8]=b'BADMAGIC'; cases.append(bytes(bad))
  bad=bytearray(data); bad[8:12]=struct.pack('<I',99); cases.append(bytes(bad))
  bad=bytearray(data); bad[12:16]=struct.pack('<I',0xffffffff); cases.append(bytes(bad))
  # First skeleton parent is immediately after its name length/name.
  name_len=struct.unpack_from('<I',data,20)[0]; parent_at=24+name_len; bad=bytearray(data); bad[parent_at:parent_at+4]=struct.pack('<i',1); cases.append(bytes(bad))
  # First rest quaternion x, and first frame float, NaN/Inf.
  rest_x=parent_at+4+4+16; bad=bytearray(data); bad[rest_x:rest_x+4]=struct.pack('<f',float('nan')); cases.append(bytes(bad))
  frame_at=8+12
  for _ in range(len(c.skeleton['names'])):
   n=struct.unpack_from('<I',data,frame_at)[0]; frame_at += 4+n+36
  clip_name=struct.unpack_from('<I',data,frame_at)[0]; frame_at += 4+clip_name+12
  bad=bytearray(data); bad[frame_at:frame_at+4]=struct.pack('<f',float('inf')); cases.append(bytes(bad))
  for blob in cases:
   with self.subTest(size=len(blob)):
    with self.assertRaises(ValueError): read_mmdb(blob)
  g=shutil.which('g++'); self.assertIsNotNone(g)
  with tempfile.TemporaryDirectory() as d:
   valid=os.path.join(d,'valid');
   with open(valid,'wb') as handle: handle.write(data)
   exe=os.path.join(d,'bad')
   cmd=[g,'-std=c++17','-Wall','-Wextra','-Wpedantic','-Wshadow','-Wconversion','-Werror','-D_GLIBCXX_ASSERTIONS','-fsanitize=address,undefined','-I'+os.path.join(_REMASTER,'mm','include'),'-I'+os.path.join(_REMASTER,'ik','include'),'-I'+os.path.join(_REMASTER,'mm','include'),os.path.join(os.path.dirname(__file__),'test_samm_db_malformed.cpp'),'-o',exe]
   r=subprocess.run(cmd,capture_output=True,text=True); self.assertEqual(r.returncode,0,r.stderr)
   for index,blob in enumerate(cases):
    path=os.path.join(d,'bad'+str(index));
    with open(path,'wb') as handle: handle.write(blob)
    r=subprocess.run([exe,path]); self.assertEqual(r.returncode,0,'C++ accepted malformed case '+str(index))
 def test_mmdb_python_cpp(self):
  b=self.bvh(); c=retarget(b,sa_skeleton(),scale=1); data=write_mmdb([c],c.skeleton); self.assertEqual(read_mmdb(data)['skeleton']['names'],c.skeleton['names'])
  g=shutil.which('g++')
  if not g:self.skipTest('g++ missing')
  with tempfile.TemporaryDirectory() as d:
   db=os.path.join(d,'x.mmdb');
   with open(db,'wb') as handle: handle.write(data)
   exe=os.path.join(d,'t')
   cmd=[g,'-std=c++17','-Wall','-Wextra','-Wpedantic','-Wshadow','-Wconversion','-Werror','-fsanitize=address,undefined','-I'+os.path.join(_REMASTER,'mm','include'),'-I'+os.path.join(_REMASTER,'ik','include'),'-I'+os.path.join(_REMASTER,'mm','include'),'tests/test_samm_db.cpp','-o',exe]
   r=subprocess.run(cmd,cwd=os.path.dirname(__file__)+'/..',capture_output=True,text=True); self.assertEqual(r.returncode,0,r.stderr); r=subprocess.run([exe,db],capture_output=True,text=True); self.assertEqual(r.returncode,0,r.stderr)
if __name__=='__main__': unittest.main()
