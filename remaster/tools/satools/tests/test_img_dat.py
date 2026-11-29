import io, struct, tempfile, unittest
from pathlib import Path
from satools.img import IMGArchive, IMGError
from satools.dat import DataError, find_zones, parse_gta_dat, parse_procobj, parse_surfinfo

class ImgDatTests(unittest.TestCase):
    def test_ver2_case_insensitive_and_word_fallback(self):
        b=bytearray(b'VER2'+struct.pack('<I',2))
        b += struct.pack('<IHH24s', 2, 1, 0, b'one.DFF')
        b += struct.pack('<IHH24s', 3, 0, 1, b'two.TXD')
        b.extend(b'\0'*(4096-len(b)))
        b.extend(b'A'*2048); b.extend(b'B'*2048)
        with IMGArchive(bytes(b)) as a:
            self.assertEqual(a.names(), ('one.DFF','two.TXD'))
            self.assertEqual(a.extract('ONE.dff'), b'A'*2048)
            self.assertEqual(a.read('two.txd'), b'B'*2048)
    def test_ver1(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d); (p/'a.dir').write_bytes(struct.pack('<II24s',0,1,b'abc'))
            (p/'a.img').write_bytes(b'Z'*2048)
            with IMGArchive(p/'a.img') as a: self.assertEqual(a.read('ABC'), b'Z'*2048)
    def test_corrupt(self):
        with self.assertRaises(IMGError): IMGArchive(b'VER2\x01\x00')
    def test_dat(self):
        d='''# x\nIDE DATA/foo.ide\nCOLFILE 1 DATA/a.col\n'''
        self.assertEqual([x.keyword for x in parse_gta_dat(d)], ['IDE','COLFILE'])
        r=parse_procobj('grass,bush,4,1,0,90,1,2,1,1,0,.2,1,0')
        self.assertEqual((r[0].surface,r[0].align,r[0].usegrid), ('grass',1,0))
        s=parse_surfinfo('ROAD, HARD, 1\nSAND, LOOSE, 2')
        self.assertEqual([x.index for x in s], [0,1])
        z=find_zones('zone\nGAN1,7,1,2,3,4,5,6,1,GAN\nGAN2,7,4,5,6,7,8,9,1,GAN\nend\n','GAN')
        self.assertEqual([x.name for x in z],['GAN1','GAN2'])
    def test_procobj_error(self):
        with self.assertRaises(DataError): parse_procobj('surface object 1')

if __name__ == '__main__': unittest.main()
