import os, subprocess, tempfile, unittest
_REMASTER=os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','..'))
import numpy as np
from types import SimpleNamespace
from saanim.features import extract_feature_sample

class TestFeatureCrosscheck(unittest.TestCase):
    def test_same_synthetic_clip_as_cpp_runtime(self):
        root=os.path.dirname(os.path.dirname(__file__))
        source=r'''
#include "samm/samm.hpp"
#include <iomanip>
#include <iostream>
int main() {
  samm::Skeleton s; s.names={"root","hip","left","right"}; s.parents={-1,0,1,1}; s.saBoneIds={0,1,43,53};
  samm::Clip c; c.fps=30.0F;
  for (int i=0; i<65; ++i) { samm::ClipFrame f; f.localRotations.assign(4,saik::Quat::Identity()); f.localTranslations={saik::Vec3{},saik::Vec3{0,0,1},saik::Vec3{-0.2F,0,-1},saik::Vec3{0.2F,0,-1}}; f.rootTranslation=saik::Vec3{0.01F*static_cast<float>(i),0,0}; c.frames.push_back(f); }
  const samm::FeatureSample x=samm::ExtractFeatureSample(s,c,2,samm::FeatureExtractionConfig{2,3,1});
  std::cout<<std::setprecision(9);
  auto put=[](const saik::Vec3& v){std::cout<<v.x<<" "<<v.y<<" "<<v.z<<" ";};
  put(x.leftFootPosition); put(x.rightFootPosition); put(x.leftFootVelocity); put(x.rightFootVelocity); put(x.hipVelocity);
  for (const auto& v:x.futurePositions) { put(v); }
  for (const auto& v:x.futureFacing) { put(v); }
}
'''
        with tempfile.TemporaryDirectory() as d:
            cpp=os.path.join(d,'cross.cpp'); exe=os.path.join(d,'cross')
            with open(cpp,'w') as handle: handle.write(source)
            cmd=['g++','-std=c++17','-Wall','-Wextra','-Wpedantic','-Wshadow','-Wconversion','-Werror','-D_GLIBCXX_ASSERTIONS','-fsanitize=address,undefined','-I'+os.path.join(_REMASTER,'ik','include'),'-I'+os.path.join(_REMASTER,'mm','include'),cpp,'-o',exe]
            r=subprocess.run(cmd,capture_output=True,text=True); self.assertEqual(r.returncode,0,r.stderr)
            got=np.fromstring(subprocess.check_output([exe],text=True),sep=' ')
        s={'names':['root','hip','left','right'],'parents':[-1,0,1,1]}
        frames=[]
        for i in range(65):
            frames.append(SimpleNamespace(local_rotations=[np.array([0.,0.,0.,1.])]*4,local_translations=[np.zeros(3),np.array([0.,0.,1.]),np.array([-.2,0.,-1.]),np.array([.2,0.,-1.])],root_translation=np.array([.01*i,0.,0.])))
        c=SimpleNamespace(frames=frames,fps=30.)
        x=extract_feature_sample(s,c,2,2,3,1)
        expected=np.concatenate([x.leftFootPosition,x.rightFootPosition,x.leftFootVelocity,x.rightFootVelocity,x.hipVelocity,x.futurePositions.ravel(),x.futureFacing.ravel()])
        np.testing.assert_allclose(got,expected,rtol=2e-5,atol=2e-6)

if __name__=='__main__': unittest.main()
