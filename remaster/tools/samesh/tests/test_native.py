import unittest
import numpy as np
import samesh
from samesh import native

class NativeDifferentialTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not native.available():
            raise unittest.SkipTest("native library not loaded")

    def mesh(self, n=7):
        v=np.array([[x,y,0.03*np.sin(x+y)] for y in range(n) for x in range(n)],np.float32)
        f=[]
        for y in range(n-1):
            for x in range(n-1):
                a=y*n+x; f.extend(((a,a+1,a+n),(a+1,a+n+1,a+n)))
        return v,np.asarray(f,np.uint32)

    def test_counts_and_boundary_match(self):
        v,f=self.mesh(); a=samesh.simplify_mesh(v,f,target_triangles=24,backend='native'); b=samesh.simplify_mesh(v,f,target_triangles=24,backend='python')
        self.assertEqual(len(a[1]),len(b[1]))
        self.assertTrue(np.all(a[1] < len(a[0])))
        for t in a[1]:
            self.assertEqual(len(set(map(int,t))),3)
            n=np.cross(a[0][t[1]]-a[0][t[0]],a[0][t[2]]-a[0][t[0]])
            self.assertGreaterEqual(float(n[2]),-1e-7)
        # Boundary vertices are locked and therefore remain at their source positions.
        boundary={i for y in range(7) for x in range(7) if x in (0,6) or y in (0,6) for i in [y*7+x]}
        for j in boundary:
            self.assertTrue(any(np.allclose(v[j], p) for p in a[0]))

    def test_uv_seam_and_targets(self):
        v,f=self.mesh(4); uv=np.zeros((len(v),2),np.float32); uv[:,0]=np.arange(len(v),dtype=np.float32)
        for target in (0,1,len(f),len(f)+1):
            a=samesh.simplify_mesh(v,f,target_triangles=target,uv=uv,backend='native',return_error=True)
            b=samesh.simplify_mesh(v,f,target_triangles=target,uv=uv,backend='python',return_error=True)
            self.assertEqual(len(a[1]),len(b[1])); self.assertTrue(np.isfinite(a[-1]))
            self.assertTrue(np.all(a[1] < len(a[0])))

if __name__ == '__main__': unittest.main()
