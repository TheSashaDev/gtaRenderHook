import io, struct, unittest
import numpy as np
import samesh
from samesh.dff import (decode_library_id, DFFReader, NATIVE, GEOMETRY, STRUCT,
    CLUMP, GEOMETRY_LIST, EXTENSION, BIN_MESH, SKIN_PLG, TWO_DFX,
    FRAME_EXTENSION, MATERIAL_EFFECTS, REFLECTION_MATERIAL, SPECULAR_MATERIAL)

def ch(t,b,lib=0x1803ffff):
    return struct.pack('<III',t,len(b),lib)+b

def geom_struct(flags=2, nm=2):
    # Two morph targets: first has vertices+normals, second has normals only.
    tri=struct.pack('<4H',1,0,0,2)
    a=struct.pack('<3ff2I',0,0,0,1,1,1)
    av=np.array([[0,0,0],[1,0,0],[0,1,0]],'<f4')
    an=np.tile(np.array([[0,0,1]],'<f4'),(3,1))
    b=struct.pack('<3ff2I',0,0,0,1,0,1)
    bn=np.tile(np.array([[0,0,1]],'<f4'),(3,1))
    return struct.pack('<4I',flags,1,3,nm)+tri+a+av.tobytes()+an.tobytes()+b+bn.tobytes()

class BinarySpecTests(unittest.TestCase):
    def test_library_stamp_3603(self):
        d=decode_library_id(0x1803ffff)
        self.assertEqual((d['major'],d['minor'],d['revision'],d['version']),(3,6,0,0x36003))

    def test_morph_presence_and_extension_opaque_chunks(self):
        flags=2|4|0x80|(2<<16)
        uv=np.zeros((3,2,2),'<f4').tobytes(); tri=struct.pack('<4H',1,0,0,2)
        av=np.array([[0,0,0],[1,0,0],[0,1,0]],'<f4'); an=np.tile(np.array([[0,0,1]],'<f4'),(3,1))
        body=struct.pack('<3ff2I',0,0,0,1,1,1)+av.tobytes()+an.tobytes()+struct.pack('<3ff2I',0,0,0,1,0,1)+an.tobytes()
        st=struct.pack('<4I',flags,1,3,2)+uv+tri+body
        ext=b''.join(ch(t,b'payload') for t in (SKIN_PLG,TWO_DFX,FRAME_EXTENSION,MATERIAL_EFFECTS,REFLECTION_MATERIAL,SPECULAR_MATERIAL))
        g=ch(GEOMETRY,ch(1,st)+ch(EXTENSION,ext))
        root=ch(CLUMP,ch(1,struct.pack('<3I',0,1,0))+ch(GEOMETRY_LIST,ch(1,struct.pack('<I',1))+g))
        x=samesh.read_dff(root).geometries[0]
        self.assertEqual(len(x.morph_targets),2); self.assertTrue(x.morph_targets[0]['has_vertices'])
        self.assertFalse(x.morph_targets[1]['has_vertices']); self.assertEqual(set(x.extensions),{SKIN_PLG,TWO_DFX,FRAME_EXTENSION,MATERIAL_EFFECTS,REFLECTION_MATERIAL,SPECULAR_MATERIAL})

    def test_binmesh_trilist_and_bad_count(self):
        r=DFFReader()
        b=struct.pack('<3I',0,1,3)+struct.pack('<2I',3,7)+struct.pack('<3I',0,1,2)
        ms=r._binmesh(b,False); self.assertEqual(ms[0].material,7); self.assertEqual(ms[0].indices.tolist(),[[0,1,2]])
        with self.assertRaises(ValueError): r._binmesh(struct.pack('<3I',0,1,2)+struct.pack('<2I',2,0)+struct.pack('<2I',0,1),False)

class RobustnessTests(unittest.TestCase):
    def test_qem_invalid_and_degenerate_nonmanifold(self):
        v=np.array([[0.,0,0],[1,0,0],[0,1,0],[1,1,0]])
        with self.assertRaises(ValueError): samesh.simplify_mesh(v,[[0,1,99]],target_triangles=1)
        out=samesh.simplify_mesh(v,[[0,1,2],[0,1,2],[0,0,3]],target_triangles=1)
        self.assertLessEqual(len(out[1]),1)

    def test_large_deterministic_path(self):
        # >5000 triangles uses the bounded vectorized path and must be quick,
        # exact in target count, and deterministic without changing winding.
        v=np.array([[x,y,0.] for y in range(71) for x in range(71)],np.float32); f=[]
        for y in range(70):
            for x in range(70):
                a=y*71+x; f.extend(((a,a+1,a+71),(a+1,a+72,a+71)))
        f=np.asarray(f,np.uint32); a=samesh.simplify_mesh(v,f,target_triangles=1000); b=samesh.simplify_mesh(v,f,target_triangles=1000)
        self.assertEqual(len(a[1]),1000); self.assertTrue(np.array_equal(a[1],b[1])); self.assertTrue(np.allclose(a[0][:,2],0))
