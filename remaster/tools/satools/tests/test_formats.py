import json, struct, tempfile, unittest
from pathlib import Path
from satools.ide import parse_ide
from satools.ipl import parse, parse_binary, IPLError
from satools.col import parse as parse_col, COLError

class FormatTests(unittest.TestCase):
 def test_ide(self):
  x=parse_ide('''objs\r\n1, tree, veg, 100.0, 1, 0\r\nend\n tObj\n2 bush txd 25 1 0 3 4\nend\nweap\n3 gun txd 1\nend\ncustom\na,b,c,\nend\n''')
  self.assertEqual(x.lookup_id(1).model, 'tree'); self.assertEqual(x.lookup_model('BUSH').id,2); self.assertTrue(any(r[0]=='custom' for r in x.raw))
 def test_ipl_text_binary_link(self):
  t=parse('inst\n1, tree, 0, 1,2,3, 0,0,0,1, -1\n2,bush,0,4,5,6,0,0,0,1,0\nend\n')
  self.assertEqual(t.instances[0].pos,(1.,2.,3.))
  vals=[1,0,0,0,0,0,76,0,0,0,0,0,0,0,0,0,0,0]
  b=b'bnry'+struct.pack('<18I',*vals)+struct.pack('<3f4f3i',9,8,7,0,0,0,1,20,3,1)
  q=parse_binary(b).link_lods(t); self.assertEqual(q.instances[0].lod_instance.model, 'bush')
  with self.assertRaises(IPLError): parse_binary(b'bnry')
 def test_col2(self):
  # one COL2 model: header offsets are relative to +4, vertices then faces
  base=4; head=72; sh=struct.pack('<HHHBBI',0,0,1,0,0,2)
  vo=72-4+36; fo=vo+18
  h=sh+struct.pack('<6I',0,0,0,vo,fo,0)
  verts=struct.pack('<9h',0,0,0,128,0,0,0,128,0); face=struct.pack('<3H2B',0,1,2,5,9)
  payload=h+verts+face; entry=b'COL2'+struct.pack('<I',len(payload)+64)+b'test'+b'\0'*18+struct.pack('<H',7)+struct.pack('<10f',-1,-1,-1,1,1,1,0,0,0,1)+payload
  a=parse_col(entry); self.assertEqual(a.models[0].faces[0].material,5); self.assertEqual(a.models[0].vertices[1],(1.,0.,0.))
 def test_col_bad(self):
  with self.assertRaises(COLError): parse_col(b'COL2\x01')

if __name__=='__main__': unittest.main()

class ScatterTests(unittest.TestCase):
 def test_determinism_slope_spacing(self):
  from satools.cli import scatter
  import argparse
  with tempfile.TemporaryDirectory() as td:
   r=Path(td); (r/'data').mkdir()
   (r/'data'/'info.zon').write_text('zone\nGAN1,7,0,0,-10,20,20,10,1,GAN\nend\n')
   (r/'x.ide').write_text('objs\n1 tree txd 100 0\nend\n')
   (r/'x.ipl').write_text('inst\n1 tree 0 0,0,0 0,0,0,1 0\nend\n')
   sh=struct.pack('<HHHBBI',0,0,1,0,0,2); vo=72-4+36; fo=vo+18
   payload=sh+struct.pack('<6I',0,0,0,vo,fo,0)+struct.pack('<9h',0,0,0,128,0,0,0,128,0)+struct.pack('<3H2B',0,1,2,1,0)
   (r/'tree.col').write_bytes(b'COL2'+struct.pack('<I',len(payload)+64)+b'tree'+b'\0'*18+struct.pack('<H',1)+struct.pack('<10f',-1,-1,-1,1,1,1,0,0,0,1)+payload)
   rules=r/'rules.json'; rules.write_text(json.dumps({'tree':{'density':5,'min_spacing':.1,'max_slope':5,'models':[9]}}))
   a=r/'a.json'; b=r/'b.json'; ns=lambda out: argparse.Namespace(game=str(r),zone='GAN1',rules=str(rules),seed=4,out=str(out))
   scatter(ns(a)); scatter(ns(b)); self.assertEqual(a.read_bytes(),b.read_bytes())
   got=json.loads(a.read_text())['instances']; self.assertTrue(got); self.assertTrue(all(abs(x['pos'][2])<1e-6 for x in got))
   for i,x in enumerate(got):
    for y in got[:i]: self.assertGreaterEqual(sum((x['pos'][k]-y['pos'][k])**2 for k in range(3)),.1*.1-1e-8)

class ConventionTests(unittest.TestCase):
 def test_sa_text_quaternion_is_conjugated_for_active_transform(self):
  # SA disk value is the conjugate of the active right-handed quaternion.
  from satools.cli import qrot
  import math
  q=(0,0,-math.sqrt(.5),math.sqrt(.5)) # stored +90 degrees around Z
  self.assertAlmostEqual(qrot(q,(1,0,0))[0],0,places=6)
  self.assertAlmostEqual(qrot(q,(1,0,0))[1],1,places=6)
 def test_binary_ipl_has_same_stored_quaternion_convention(self):
  import struct
  from satools.ipl import parse_binary
  vals=[1,0,0,0,0,0,76,0,0,0,0,0,0,0,0,0,0,0]
  b=b'bnry'+struct.pack('<18I',*vals)+struct.pack('<3f4f3i',0,0,0,0,0,-1,1,7,0,-1)
  self.assertEqual(parse_binary(b).instances[0].rot[2],-1.0)

class IDEVariantTests(unittest.TestCase):
 def test_all_sa_object_count_forms(self):
  from satools.ide import parse_ide
  x=parse_ide('''objs
 1 one txd 1 100 7
 2 two txd 2 100 200 8
 3 three txd 3 100 200 300 9
 4 four txd 100 10
 end
 tobj
 5 timed txd 100 11 6 18
 end
 ''')
  self.assertEqual([r.draw_dist for r in x.records],[100.,100.,100.,100.,100.])
  self.assertEqual([r.flags for r in x.records],[7,8,9,10,11])
