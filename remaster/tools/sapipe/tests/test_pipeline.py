import json, os, struct, tempfile, unittest
from pathlib import Path
import sys
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from sapipe.pipeline import Pipeline, BuildError
from sapipe.cli import main
from tests.test_txd import txd, native
from satex.dds import read_dds

def chunk(typ, payload, lib=0x1803ffff):
    return struct.pack('<III',typ,len(payload),lib)+payload

def tiny_dff():
    # CLUMP -> FRAME_LIST, GEOMETRY_LIST -> one non-native triangle, ATOMIC.
    frame=struct.pack('<9f3f2i',1,0,0,0,1,0,0,0,1,0,0,0,-1,0)
    fs=chunk(1,struct.pack('<I',1)+frame)
    gs=chunk(1,struct.pack('<I',1))
    geom=struct.pack('<4I',2,1,3,1)+struct.pack('<4H',0,1,0,2)
    geom+=struct.pack('<3f f 2I',0,0,0,1,1,0)
    geom+=struct.pack('<9f',0,0,0,1,0,0,0,1,0)
    g=chunk(15,chunk(1,geom))
    gl=chunk(26,gs+g)
    atomic=chunk(20,chunk(1,struct.pack('<4I',0,0,0,0)))
    return chunk(16,chunk(1,b'')+fs+gl+atomic)

def tiny_col():
    sh=struct.pack('<HHHBBI',0,0,1,0,0,2); vo=72-4+36; fo=vo+18
    payload=sh+struct.pack('<6I',0,0,0,vo,fo,0)+struct.pack('<9h',0,0,0,128,0,0,0,128,0)+struct.pack('<3H2B',0,1,2,1,0)
    return b'COL2'+struct.pack('<I',len(payload)+64)+b'tree'+b'\0'*18+struct.pack('<H',1)+struct.pack('<10f',-1,-1,-1,1,1,1,0,0,0,1)+payload

def img(entries):
    # VER2 directory with one 2048-byte sector per entry.
    head=bytearray(b'VER2'+struct.pack('<I',len(entries)))
    data=bytearray(); offset=1+((len(entries)*32+8+2047)//2048)
    for name,payload in entries:
        n=(len(payload)+2047)//2048; data.extend(payload.ljust(n*2048,b'\0'))
        head.extend(struct.pack('<IHH24s',offset,n,0,name.encode()[:24])); offset+=n
    size=((len(head)+2047)//2048)*2048
    return bytes(head).ljust(size,b'\0')+bytes(b'\0'*(2*2048-size))+bytes(data)

class SapipeTests(unittest.TestCase):
    def game(self, td):
        g=Path(td)/'Game'; (g/'data').mkdir(parents=True)
        (g/'gta.dat').write_text('IDE DATA/test.ide\nIPL DATA/test.ipl\nIMG DATA/models.img\n')
        (g/'data'/'test.ide').write_text('objs\n1 tree veg 100 0\nend\n')
        (g/'data'/'test.ipl').write_text('inst\n1 tree 0 2300,-1700,0 0,0,0,1 -1\nend\n')
        (g/'data'/'info.zon').write_text('zone\nGANTON,7,2200,-1800,-100,2560,-1600,100,1,Ganton\nend\n')
        # DFF is deliberately a tiny fixture; malformed input exercises crash isolation.
        (g/'data'/'models.img').write_bytes(img([('GOOD.DFF',tiny_dff()),('BAD.DFF',b'not-a-dff'),('TREE.TXD',txd([native('TREE',0x0500,bytes([0,0,255,255])*4)])),('BAD.TXD',b'corrupt-txd'),('TREE.COL',tiny_col())]))
        return g
    def test_full_pipeline_outputs_and_corrupt_isolation(self):
        with tempfile.TemporaryDirectory() as td:
            g=self.game(td); out=Path(td)/'out'
            r=Pipeline(g,out,'ganton',2).run()
            self.assertTrue((out/'remaster/textures/manifest.json').exists())
            self.assertTrue((out/'remaster/hlod/world.sahl').exists())
            self.assertTrue((out/'remaster/seams/seams.bin').exists())
            self.assertTrue((out/'remaster/scatter/procobj_remaster.dat').exists())
            self.assertTrue((out/'build_report.json').exists())
            self.assertTrue(r['ok'])
            self.assertTrue(r['stages']['meshes']['failures'])
            self.assertTrue(any('BAD.TXD' in e.get('asset','') for e in r['errors']))
            self.assertEqual(r['stages']['meshes']['counts']['valid'],1)
            m=json.loads((out/'remaster/textures/manifest.json').read_text())
            self.assertIn('tree/tree',m['textures'])
            dds=out/'remaster/textures/tree/tree_albedo.dds'; self.assertEqual(dds.read_bytes()[:4],b'DDS ')
            decoded=read_dds(dds); self.assertEqual(decoded.fmt,'BC7_UNORM_SRGB'); self.assertGreaterEqual(len(decoded.mips),2)
    def test_incremental_and_changed_asset(self):
        with tempfile.TemporaryDirectory() as td:
            g=self.game(td); out=Path(td)/'out'; Pipeline(g,out).run()
            second=Pipeline(g,out).run()
            self.assertEqual(second['stages']['textures']['counts'].get('skipped'),2)
            # Change only the TXD payload in the source IMG; extraction and texture key change.
            (g/'data'/'models.img').write_bytes(img([('GOOD.DFF',tiny_dff()),('BAD.DFF',b'not-a-dff'),('TREE.TXD',txd([native('TREE',0x0500,bytes([255,0,0,255])*4)])),('BAD.TXD',b'corrupt-txd'),('TREE.COL',tiny_col())]))
            third=Pipeline(g,out).run()
            self.assertEqual(third['stages']['textures']['counts'].get('entries'),1)
            self.assertEqual(third['stages']['textures']['counts'].get('rebuilt'),1)
    def test_refuses_game_output(self):
        with tempfile.TemporaryDirectory() as td:
            g=self.game(td)
            self.assertEqual(main(['build','--game',str(g),'--out',str(g/'output')]),2)
    def test_case_insensitive_game_path(self):
        with tempfile.TemporaryDirectory() as td:
            g=self.game(td); out=Path(td)/'out'
            # The directory itself is intentionally addressed with the wrong case.
            self.assertEqual(main(['build','--game',str(g).swapcase(),'--out',str(out)]),0)
            self.assertTrue((out/'build_report.json').exists())

    def test_missing_gta(self):
        with tempfile.TemporaryDirectory() as td:
            g=Path(td)/'game';g.mkdir()
            with self.assertRaises(BuildError): Pipeline(g,Path(td)/'out').run()

if __name__=='__main__': unittest.main()
