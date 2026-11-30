import io, tempfile, unittest
import struct
from pathlib import Path
import numpy as np
from samesh.dff import Geometry, read_dff
from satools.ide import parse_ide
from sahlod.core import Candidate, select_instances, merge_cell, append_hlod_instances
from sahlod.rw import write_dff, write_txd

class SahlodTests(unittest.TestCase):
    def test_selection_skips_dynamic_and_existing_lod(self):
        rows=[Candidate('hd',(0,0,0),(0,0,0,1),lod=1), Candidate('lod',(0,0,0),(0,0,0,1)), Candidate('car',(1,1,1),(0,0,0,1))]
        ide={r.model.casefold():r for r in parse_ide('objs\n1 hd txd 1 100 0\n2 lod txd 1 1000 0\nend\ncars\n3 car txd 1\nend\n').records}
        out,reject=select_instances(rows,ide)
        self.assertEqual([x.model for x in out],['lod']); self.assertIn(2,reject)
    def test_dff_round_trip_preserves_uv_prelight_and_material(self):
        v=np.array([[0,0,0],[1,0,0],[0,1,0]],'<f4'); f=np.array([[0,1,2]],'<u4')
        g=Geometry(2|4|8,v,f,np.array([0],'<u4'),uvs=np.array([[[0,0]],[[1,0]],[[0,1]]],'<f4'),colors=np.tile([[1,2,3,255]],(3,1)),materials=[])
        raw=write_dff(g,io.BytesIO()); x=read_dff(raw).geometries[0]
        self.assertEqual(x.indices.shape,(1,3)); self.assertEqual(x.uvs.shape,(3,1,2)); self.assertEqual(x.colors[0].tolist(),[1,2,3,255])
    def test_merge_transforms_sa_quaternion(self):
        v=np.array([[0,0,0],[1,0,0],[0,1,0]],'<f4'); f=np.array([[0,1,2]],'<u4'); d=read_dff(write_dff(Geometry(2,v,f,np.array([0],'<u4'),materials=[]),io.BytesIO()))
        c=Candidate('x',(10,0,0),(0,0,-2**-.5,2**-.5)); g,src,n=merge_cell([c],{'x':d},1)
        self.assertTrue(np.allclose(np.sort(g.vertices[:,0]),[9,10,10],atol=1e-5)); self.assertEqual(src,1)
    def test_ipl_append_preserves_link(self):
        t='inst\n1, hd, 0, 0,0,0, 0,0,0,1, 1\n2, lod, 0, 0,0,0, 0,0,0,1, -1\nend\n'
        x=append_hlod_instances(t,[{'model_id':18000,'model':'h','position':(0,0,0)}],{0:2})
        self.assertIn('1, hd, 0, 0,0,0, 0,0,0,1, 2',x); self.assertIn('18000, h,',x)


class BinaryIplTests(unittest.TestCase):
    def fixture(self):
        import struct
        counts=(2,0,0,0,1,0); offs=(76,0,0,0,156,0); sizes=(0,0,0,0,0,0)
        h=struct.pack('<4s6I12I',b'bnry',*counts,*sum(zip(offs,sizes),()))
        inst=struct.pack('<7f3i',1,2,3,0,0,0,1,101,0,7)+struct.pack('<7f3i',4,5,6,0,0,0,1,102,0,-1)
        cars=b'\xaa'*48
        return h+inst+cars
    def test_exact_round_trip_and_lod_patch(self):
        from sahlod.binary_ipl import BinaryIPL
        raw=self.fixture(); b=BinaryIPL.parse(raw,'foo_stream0.ipl'); self.assertEqual(len(b.instances),2); self.assertEqual(b.instances[0].model_id,101); self.assertEqual(b.instances[0].lod,7)
        self.assertEqual(b.write(io.BytesIO()),raw)
        patched=b.write(io.BytesIO(),{1:9}); self.assertEqual(patched[:76+40+36],raw[:76+40+36]); self.assertEqual(struct.unpack_from('<i',patched,76+40+36)[0],9); self.assertEqual(patched[156:],raw[156:])
    def test_append_shifts_later_section_and_updates_header(self):
        from sahlod.binary_ipl import BinaryIPL, BinaryHeader
        raw=self.fixture(); b=BinaryIPL.parse(raw); out=b.write(io.BytesIO(),append=[((9,8,7),(0,0,0,1),103,0,-1)])
        h=BinaryHeader.unpack(out); self.assertEqual(h.counts[0],3); self.assertEqual(h.offsets[4],196); self.assertEqual(out[196:244],b'\xaa'*48); self.assertEqual(len(BinaryIPL.parse(out).instances),3)
    def test_stream_pair_name(self):
        from sahlod.binary_ipl import stream_base_name
        self.assertEqual(stream_base_name('LAe2_stream0.ipl'),'lae2.ipl')

class BinaryGenerationTests(unittest.TestCase):
    def test_binary_parent_is_rewritten_to_text_hlod_index(self):
        import json, tempfile
        from sahlod.binary_ipl import BinaryIPL
        from sahlod.config import generate
        with tempfile.TemporaryDirectory() as td:
            p=Path(td); (p/'models').mkdir(); (p/'a.ide').write_text('objs\n1, hd, txd, 1, 299, 0\n2, lod, txd, 1, 1000, 0\nend\n')
            (p/'a.ipl').write_text('inst\n2, lod, 0, 20,0,0, 0,0,0,1, -1\nend\n')
            import struct
            h=struct.pack('<4s6I12I',b'bnry',1,0,0,0,0,0,76,0,0,0,0,0,0,0,0,0,0,0)
            b=h+struct.pack('<7f3i',1,2,3,0,0,0,1,1,0,0)
            (p/'a_stream0.ipl').write_bytes(b)
            v=np.array([[0,0,0],[1,0,0],[0,1,0]],'<f4'); f=np.array([[0,1,2]],'<u4')
            write_dff(Geometry(2,v,f,np.array([0],'<u4'),materials=[]),p/'models'/'lod.dff')
            r=generate({'_base':str(p),'ide':['a.ide'],'ipl':['a.ipl','a_stream0.ipl'],'dff_dir':'models','output':'out','target_triangles':1})
            self.assertIn('a_stream0.ipl',r['binary_ipl_outputs']); outb=BinaryIPL.parse((p/'out'/'a_stream0.ipl').read_bytes()); self.assertEqual(outb.instances[0].lod,1)
            self.assertIn('a.ipl',r['ipl_outputs']); self.assertEqual(len(BinaryIPL.parse((p/'out'/'a_stream0.ipl').read_bytes()).instances),1)

class VisibilityPolicyTests(unittest.TestCase):
    def test_mixed_switch_distances_are_refused(self):
        from sahlod.core import validate_visibility_family
        a=Candidate('a',(0,0,0),(0,0,0,1),draw_distance=800)
        b=Candidate('b',(0,0,0),(0,0,0,1),draw_distance=1200)
        with self.assertRaises(ValueError): validate_visibility_family([a,b])
    def test_invalid_lod_range_is_refused(self):
        from sahlod.core import validate_visibility_family
        with self.assertRaises(ValueError): validate_visibility_family([Candidate('a',(0,0,0),(0,0,0,1),draw_distance=299)])
    def test_multi_child_hlod_is_refused(self):
        from sahlod.core import validate_hlod_children
        with self.assertRaises(ValueError): validate_hlod_children(2)

if __name__=='__main__': unittest.main()
