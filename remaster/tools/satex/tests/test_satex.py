import json,os,tempfile,unittest
from pathlib import Path
import numpy as np
from PIL import Image
from satex.bc import *
from satex.dds import *
from satex.ingest import *
from satex.process import *
from satex.validate import *
from satex.manifest import *

class TestBC(unittest.TestCase):
 def test_bc4_grad_edge_flat(self):
  x=np.tile(np.linspace(0,255,13,dtype=np.uint8),(9,1));d=encode_bc4(x);y=decode_bc4(d,13,9);self.assertGreater(psnr(x,y),35)
  f=np.full((4,4),77,np.uint8);self.assertTrue(np.all(decode_bc4(encode_bc4(f),4,4)==77))
  rng=np.random.default_rng(4);noise=rng.integers(0,256,(9,13),dtype=np.uint8);self.assertGreater(psnr(noise,decode_bc4(encode_bc4(noise),13,9)),25)
  edge=np.where(np.indices((9,13))[1]<6,0,255).astype(np.uint8);self.assertGreaterEqual(psnr(edge,decode_bc4(encode_bc4(edge),13,9)),50)
 def test_bc5(self):
  yy,xx=np.mgrid[:9,:13];x=np.stack([(xx*20)%256,(yy*30)%256],-1).astype(np.uint8);y=decode_bc5(encode_bc5(x),13,9);self.assertGreater(psnr(x,y),30)
 def test_bc7(self):
  yy,xx=np.mgrid[:9,:13];x=np.stack([xx*15,yy*20,np.full_like(xx,120),np.full_like(xx,255)],-1).clip(0,255).astype(np.uint8);y=decode_bc7_mode6(encode_bc7_mode6(x),13,9);self.assertGreater(psnr(x,y),25)
  f=np.full((4,4,4),[12,77,180,255],np.uint8);self.assertTrue(np.all(np.abs(decode_bc7_mode6(encode_bc7_mode6(f),4,4).astype(int)-f.astype(int))<=1))
  rng=np.random.default_rng(5);noise=rng.integers(0,256,(9,13,4),dtype=np.uint8);self.assertGreater(psnr(noise,decode_bc7_mode6(encode_bc7_mode6(noise),13,9)),10)
 def test_determinism(self):
  x=np.arange(63,dtype=np.uint8).reshape(7,9);self.assertEqual(encode_bc4(x),encode_bc4(x))

class TestDDS(unittest.TestCase):
 def test_roundtrip(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d)/'x.dds';m=[encode_bc4(np.full((7,9),42,np.uint8)),encode_bc4(np.full((3,4),42,np.uint8))];write_dds(p,9,7,'BC4_UNORM',m);q=read_dds(p);self.assertEqual((q.width,q.height,q.fmt,len(q.mips)),(9,7,'BC4_UNORM',2));self.assertEqual(q.mips,m)

class TestProcess(unittest.TestCase):
 def test_mips_non_square_srgb_normals(self):
  x=np.full((7,11,3),.5,np.float32);self.assertEqual([a.shape[:2] for a in mip_chain(x,'srgb')],[(7,11),(3,5),(1,2),(1,1)])
  n=np.zeros((4,4,3),np.float32);n[...,2]=1;n[0,0]=[1,0,0];m=mip_chain(n,normal=True)[-1];self.assertTrue(np.allclose(np.linalg.norm(m*2-1,axis=2),1,atol=1e-5))
  self.assertTrue(np.allclose(linear_to_srgb(srgb_to_linear(np.linspace(0,1,20))),np.linspace(0,1,20),atol=1e-6))
 def test_alpha(self):
  a=np.zeros((8,8),np.float32);a[:,:4]=1;self.assertAlmostEqual(np.mean(alpha_coverage_mips(a)[-2]>=.5),.5,delta=.01)
 def test_orm(self): self.assertEqual(pack_orm(np.ones((2,2)),np.zeros((2,2)),np.ones((2,2))).shape,(2,2,3))

class TestIngest(unittest.TestCase):
 def test_schemes_dx(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d);Image.fromarray(np.full((4,4,3),128,np.uint8)).save(p/'Brick_Color.png');Image.fromarray(np.dstack([np.full((4,4),128,np.uint8),np.full((4,4),64,np.uint8),np.full((4,4),255,np.uint8)])).save(p/'Brick_NormalDX.png')
   x=ingest_set(scan(p)[0]);self.assertEqual(x['normal'][0,0,1],191);self.assertTrue(np.all(x['ao']==1));self.assertTrue(np.all(x['metal']==0))

class TestValidation(unittest.TestCase):
 def good(self):
  return {'albedo':np.full((8,8,4),128,np.uint8),'metal':np.zeros((8,8),np.float32),'roughness':np.full((8,8),.5,np.float32),'normal':np.dstack([np.full((8,8),.5),np.full((8,8),.5),np.full((8,8),1),np.ones((8,8))])}
 def test_good(self):self.assertTrue(validate(self.good(),declared_alpha=False)['ok'])
 def test_rules(self):
  m=self.good();m['albedo'][:]=0;m['albedo'][...,3]=np.arange(8)[None,:];m['metal'][:]=.5;m['roughness'][:]=0;m['normal'][...,:3]=128
  r=validate(m);rules={x['rule'] for x in r['issues']};self.assertTrue({'albedo_range','metal_binary','roughness_extremes','normal_convention','normal_unit','alpha_declared','tiling_seam'}.issubset(rules));self.assertFalse(r['ok'])
  self.assertIn('alpha_unused',{x['rule'] for x in validate(self.good(),declared_alpha=True)['issues']})
  bad={'albedo':np.zeros((7,8,3),np.uint8)};self.assertIn('power_of_two',{x['rule'] for x in validate(bad)['issues']})

class TestManifest(unittest.TestCase):
 def test_manifest(self):
  e=make_entry('TXD','Tex',{'albedo':'a.dds'});d={'version':1,'textures':{key('TXD','Tex'):e}};self.assertEqual(validate_manifest(d),[]);self.assertEqual(key('TXD','Tex'),'txd/tex');self.assertEqual(key('','Tex'),'tex');self.assertEqual(validate_manifest({'version':1,'textures':{'tex':make_entry('','Tex',{'albedo':'a.dds'})}}),[])

class TestIndependentBC7(unittest.TestCase):
 def test_independent_mode6_decoder_matches_encoder_and_builtin(self):
  # Independent implementation of the Khronos/MS mode-6 bit layout.  It
  # deliberately does not call satex.decode_bc7_mode6.
  import numpy as np
  from satex.bc import encode_bc7_mode6, decode_bc7_mode6
  img=np.array([[[0,32,64,255],[16,48,80,240],[32,64,96,220],[48,80,112,200]],
                [[64,96,128,180],[80,112,144,160],[96,128,160,140],[112,144,176,120]],
                [[128,160,192,100],[144,176,208,80],[160,192,224,60],[176,208,240,40]],
                [[192,224,255,20],[208,240,240,30],[224,255,220,50],[255,255,255,70]]],dtype=np.uint8)
  data=encode_bc7_mode6(img); bits=int.from_bytes(data[:16],'little')
  mode=next(i for i in range(8) if (bits>>i)&1)
  self.assertEqual(mode,6)
  q=[]; pos=7
  for _ in range(8): q.append((bits>>pos)&127); pos+=7
  p0=(bits>>pos)&1; p1=(bits>>(pos+1))&1; pos+=2
  ep=np.array([[(q[2*c]<<1)|p0 for c in range(4)],[(q[2*c+1]<<1)|p1 for c in range(4)]],dtype=int)
  idx=[(bits>>pos)&7]; pos+=3
  idx += [(bits>>(pos+4*i))&15 for i in range(15)]
  weights=[0,4,9,13,17,21,26,30,34,38,43,47,51,55,60,64]
  independent=np.array([((ep[0]*(64-weights[i])+ep[1]*weights[i]+32)//64).astype(np.uint8) for i in idx]).reshape(4,4,4)
  self.assertTrue(np.array_equal(independent,decode_bc7_mode6(data,4,4)))
