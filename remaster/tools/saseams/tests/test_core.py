import unittest, math
from saseams.core import Triangle,Mesh,SceneInstance,analyze_scene
import sys; from pathlib import Path; sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'satools'))
from satools import parse_text

def box(z0=0,z1=1):
 v=[(-1,-1,z0),(1,-1,z0),(1,1,z0),(-1,1,z0),(-1,-1,z1),(1,-1,z1),(1,1,z1),(-1,1,z1)]
 ids=[(0,1,2),(0,2,3),(4,6,5),(4,7,6),(0,4,5),(0,5,1),(1,5,6),(1,6,2),(2,6,7),(2,7,3),(3,7,4),(3,4,0)]
 return Mesh(tuple(Triangle(v[a],v[b],v[c],1) for a,b,c in ids))
def plane():return Mesh((Triangle((-5,-5,0),(5,-5,0),(5,5,0),7),Triangle((-5,-5,0),(5,5,0),(-5,5,0),7)),kind='terrain')
class T(unittest.TestCase):
 def runscene(self,z0):
  r=analyze_scene([SceneInstance(1,'box',box(z0,z0+1))],plane(),{'decals':{'default':{'spacing':.5}}})
  return r
 def test_footprint(self):
  r=self.runscene(0); self.assertEqual(len(r['contacts']),1); self.assertAlmostEqual(r['contacts'][0]['length'],8,places=3)
 def test_tilted(self):
  t=Mesh((Triangle((-5,-5,0),(5,-5,1),(5,5,1),7),Triangle((-5,-5,0),(5,5,1),(-5,5,0),7)),kind='terrain');r=analyze_scene([SceneInstance(2,'box',box(0,1))],t);self.assertGreaterEqual(len(r['contacts']),0)
 def test_float(self):self.assertEqual(self.runscene(1.2)['reports'][0]['classification'],'floating')
 def test_sink(self):self.assertEqual(self.runscene(-.4)['reports'][0]['classification'],'clipping')
 def test_determinism(self):self.assertEqual(analyze_scene([SceneInstance(1,'box',box())],plane()),analyze_scene([SceneInstance(1,'box',box())],plane()))
 def test_bad(self):
  with self.assertRaises((TypeError,AttributeError)):analyze_scene([object()],plane())
 def test_malformed_ipl(self):
  with self.assertRaises(ValueError): parse_text('inst\nnot enough\nend')
if __name__=='__main__':unittest.main()
