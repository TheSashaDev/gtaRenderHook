import io,json,os,struct,subprocess,tempfile,unittest
import numpy as np
import samesh
from samesh.dff import NATIVE

def ch(t,b,lib=0x1803ffff): return struct.pack('<III',t,len(b),lib)+b

def material(name,mask=''):
    tex=ch(6,ch(1,name.encode()+b'\0'+bytes(31-len(name))+mask.encode()+b'\0'+bytes(31-len(mask))))
    st=struct.pack('<I',0)+bytes([10,20,30,255])+struct.pack('<II',0,1)
    return ch(7,ch(1,st)+tex)

def geom(nv=4,offset=0,night=True,two_uv=True):
    flags=1|2|4|8|16|(0x80 if two_uv else 0)|(2<<16 if two_uv else 0)
    v=np.array([[0,0,0],[1,0,0],[0,1,0],[1,1,0]],'<f4')+offset
    uv=np.arange(16,dtype='<f4').reshape(4,4)[:,:4] # 2 sets, 4 floats/vertex
    colors=np.tile(np.array([1,2,3,4],dtype=np.uint8),(4,1))
    tr=struct.pack('<4H4H',1,0,0,2,3,1,0,2)
    st=struct.pack('<4I',flags,2,4,1)+colors.tobytes()+uv.tobytes()+tr+struct.pack('<3ff2I',0,0,0,2,0,0)+v.tobytes()+np.tile([0,0,1],4).astype('<f4').tobytes()
    bm=struct.pack('<3I',1,2,8)+struct.pack('<2I',5,0)+struct.pack('<5I',0,1,2,2,3)+struct.pack('<2I',5,1)+struct.pack('<5I',3,2,1,1,0)
    ml=ch(8,ch(1,struct.pack('<I2i',2,-1,-1))+material('diffuse','alpha')+material('second'))
    ex=ch(3,ch(0x50e,bm)+(ch(0x253F2F9,np.arange(16,dtype=np.uint8).tobytes()) if night else b'') )
    return ch(0xf,ch(1,st)+ml+ex)

def dff_bytes():
    frames=ch(0xe,ch(1,struct.pack('<I',1)+struct.pack('<9f3f2i',*np.eye(3).ravel(),0,0,0,-1,0)))
    gs=ch(0x1a,ch(1,struct.pack('<I',2))+geom(offset=0)+geom(offset=5,night=False))
    atomics=ch(0x14,ch(1,struct.pack('<4I',0,0,0,0)))+ch(0x14,ch(1,struct.pack('<4I',0,1,0,0)))
    return ch(0x10,ch(1,struct.pack('<3I',2,1,2))+frames+gs+atomics)

class TestDFF(unittest.TestCase):
 def test_multiple_geometry_material_uv_night_and_strip(self):
  d=samesh.read_dff(dff_bytes());self.assertEqual(len(d.geometries),2);self.assertEqual(len(d.atomics),2)
  g=d.geometries[0];self.assertEqual(g.uvs.shape,(4,2,2));self.assertEqual(g.colors.shape,(4,4));self.assertEqual(g.normals.shape,(4,3));self.assertEqual(len(g.materials),2);self.assertEqual(g.materials[0].texture,'diffuse');self.assertIsNotNone(g.night_colors)
  # strip has degenerate middle and alternating winding; two strips are per material
  self.assertEqual(sum(len(m.indices) for m in g.meshes),2);self.assertEqual([m.material for m in g.meshes],[0,1])
 def test_corrupt_and_native_rejected(self):
  with self.assertRaisesRegex(ValueError,'invalid chunk|malformed|truncated'):samesh.read_dff(dff_bytes()[:-3])
  b=bytearray(dff_bytes()); needle=struct.pack('<I',0x2009f) # first geometry format in this fixture
  self.assertIn(needle,b)
  b[b.index(needle):b.index(needle)+4]=struct.pack('<I',NATIVE|2)
  with self.assertRaisesRegex(ValueError,'native'):samesh.read_dff(bytes(b))

class TestQEM(unittest.TestCase):
 def plane(self,n=5):
  v=np.array([[x,y,0.] for y in range(n) for x in range(n)],np.float32);f=[]
  for y in range(n-1):
   for x in range(n-1):a=y*n+x;f.extend(((a,a+1,a+n),(a+1,a+n+1,a+n)))
  return v,np.array(f)
 def test_planar_boundary_target_and_deterministic(self):
  v,f=self.plane();a=samesh.simplify_mesh(v,f,target_triangles=20,return_error=True);b=samesh.simplify_mesh(v,f,target_triangles=20,return_error=True)
  self.assertEqual(len(a[1]),20);self.assertLess(a[2],1e-8);self.assertTrue(np.allclose(a[0],b[0]));self.assertTrue(np.allclose(a[1],b[1]));self.assertTrue(np.all(a[0][:,2]==0));self.assertTrue(any(np.allclose(x,[0,0,0]) for x in a[0]))
 def test_uv_seam_no_flips_and_error_budget(self):
  v,f=self.plane(4);uv=np.zeros((len(v),2),np.float32);uv[0]=[0,0];uv[1]=[1,0];uv[0]=[9,9]
  out=samesh.simplify_mesh(v,f,target_triangles=8,uv=uv,return_error=True,target_error=0.0);self.assertLessEqual(len(out[1]),len(f));self.assertTrue(np.isfinite(out[-1]))
  # output triangles retain positive z orientation
  for t in out[1]:self.assertGreater(np.cross(out[0][t[1]]-out[0][t[0]],out[0][t[2]]-out[0][t[0]])[2],-1e-8)
 def test_fast_is_explicit(self):
  v,f=self.plane(30);self.assertEqual(len(samesh.simplify_mesh(v,f,target_triangles=10,fast=True)[1]),10)

class TestMeshlets(unittest.TestCase):
 def test_limits_once_sphere_cone(self):
  v=np.array([[x,y,0.] for y in range(9) for x in range(9)],np.float32);f=[]
  for y in range(8):
   for x in range(8):a=y*9+x;f.extend(((a,a+1,a+9),(a+1,a+10,a+9)))
  f=np.array(f);ms=samesh.build_meshlets(v,f);seen=[]
  for m in ms:
   self.assertLessEqual(len(m.vertices),64);self.assertLessEqual(len(m.triangles),124);self.assertTrue(np.all(np.linalg.norm(v[m.vertices]-m.center,axis=1)<=m.radius+1e-5))
   for t in m.triangles:
    n=np.cross(v[m.vertices[t[1]]]-v[m.vertices[t[0]]],v[m.vertices[t[2]]]-v[m.vertices[t[0]]]);
    if np.linalg.norm(n)>1e-8:self.assertGreaterEqual(float(n@ m.cone_axis/np.linalg.norm(n)),m.cone_cutoff-1e-5)
   seen.extend(tuple(sorted(map(int,m.vertices[t]))) for t in m.triangles)
  self.assertEqual(sorted(seen),sorted(tuple(sorted(map(int,t))) for t in f))

class TestHLOD(unittest.TestCase):
 def scene(self):
  v=np.array([[0,0,0],[1,0,0],[0,1,0]],np.float32);f=np.array([[0,1,2]])
  return samesh.build_hlod([samesh.Instance({'vertices':v,'indices':f},[0,0,0]),samesh.Instance({'vertices':v,'indices':f},[300,0,0])])
 def test_coverage_switch_and_roundtrip(self):
  sc=self.scene();self.assertEqual(len(sc.clusters),2)
  for c in sc.clusters:
   self.assertGreaterEqual(c.radius,0);self.assertEqual(len(c.members),1);self.assertTrue(all(c.levels[i].switch_distance<=c.levels[i+1].switch_distance for i in range(len(c.levels)-1)))
  b=io.BytesIO();samesh.write_sahl(sc,b);raw=b.getvalue();b.seek(0);self.assertTrue(samesh.validate_sahl(samesh.read_sahl(b)))
  with self.assertRaises((ValueError,struct.error)):samesh.read_sahl(raw[:-1])

class TestCLI(unittest.TestCase):
 def test_help_every_command(self):
  root=os.path.dirname(os.path.dirname(__file__))
  for cmd in ('dff-info','dff2obj','simplify','meshlets','hlod'):
   r=subprocess.run(['python','-m','samesh',cmd,'--help'],cwd=root,env={**os.environ,'PYTHONPATH':root},capture_output=True,text=True);self.assertEqual(r.returncode,0,(cmd,r.stderr));self.assertIn('usage',r.stdout.lower())
 def test_execute_every_command(self):
  root=os.path.dirname(os.path.dirname(__file__))
  with tempfile.TemporaryDirectory() as td:
   dff=os.path.join(td,'x.dff')
   with open(dff,'wb') as df: df.write(dff_bytes())
   obj=os.path.join(td,'x.obj')
   env={**os.environ,'PYTHONPATH':root}
   for args in ([ 'dff-info',dff],[ 'dff2obj',dff,obj]):
    r=subprocess.run(['python','-m','samesh',*args],cwd=root,env=env,capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr)
   v=np.array([[0,0,0],[1,0,0],[0,1,0]],np.float32);f=np.array([[0,1,2]],np.uint32);npz=os.path.join(td,'m.npz');np.savez(npz,vertices=v,indices=f)
   for args in ([ 'simplify',npz,os.path.join(td,'s.npz'),'--triangles','1'],[ 'meshlets',npz,os.path.join(td,'mlets.npz')]):
    r=subprocess.run(['python','-m','samesh',*args],cwd=root,env=env,capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr)
   cfg=os.path.join(td,'i.json');
   with open(cfg,'w') as cf: json.dump({'instances':[{'model':npz,'position':[0,0,0]}]},cf)
   r=subprocess.run(['python','-m','samesh','hlod',cfg,os.path.join(td,'w.sahl')],cwd=root,env=env,capture_output=True,text=True);self.assertEqual(r.returncode,0,r.stderr)

if __name__=='__main__':unittest.main()
