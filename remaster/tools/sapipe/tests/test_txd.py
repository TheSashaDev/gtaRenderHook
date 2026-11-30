import struct, unittest
from pathlib import Path
import numpy as np
ROOT=Path(__file__).resolve().parents[1]
import sys;sys.path.insert(0,str(ROOT))
from satxd import parse_txd

def chunk(t,p,v=0x1803ffff): return struct.pack('<III',t,len(p),v)+p

def native(name, rf, pixels, w=2, h=2, d3d=21, platform=9, compression=0, palette=b'', levels=None, alpha=True, cube=False):
    levels=levels or [pixels]
    if platform==8: second=1 if alpha else 0; final=compression
    else: second=d3d; final=(1 if alpha else 0)|(2 if cube else 0)
    st=struct.pack('<II',platform,0x1122)+name.encode().ljust(32,b'\0')+b'mask\0'.ljust(32,b'\0')+struct.pack('<IIHHBBBB',rf,second,w,h,32,len(levels),4,final)+palette
    for payload in levels: st+=struct.pack('<I',len(payload))+payload
    return chunk(0x15,chunk(1,st))

def txd(native_chunks, device=2): return chunk(0x16,chunk(1,struct.pack('<HH',len(native_chunks),device))+b''.join(native_chunks)+chunk(3,b'unknown extension'))

class TxdTests(unittest.TestCase):
    def test_uncompressed_formats_and_palette(self):
        # D3D PC byte order for 888x is BGR(A); packed formats are little-endian.
        cases=[(0x0100,struct.pack('<4H',0xFC00,0x83E0,0x801F,0),[(255,0,0,255),(0,255,0,255),(0,0,255,255),(0,0,0,0)]),
               (0x0200,struct.pack('<4H',0xF800,0x07E0,0x001F,0),[(255,0,0,255),(0,255,0,255),(0,0,255,255),(0,0,0,255)]),
               (0x0A00,struct.pack('<4H',0x7C00,0x03E0,0x001F,0),[(255,0,0,255),(0,255,0,255),(0,0,255,255),(0,0,0,255)]),
               (0x0300,struct.pack('<4H',0xF00F,0x0F0F,0x00FF,0),[(255,0,0,255),(0,255,0,255),(0,0,255,255),(0,0,0,0)]),
               (0x0400,bytes([0,64,128,255]),[(0,0,0,255),(64,64,64,255),(128,128,128,255),(255,255,255,255)]),
               (0x0500,bytes([0,0,255,255,0,255,0,128,255,0,0,64,12,34,56,0]),[(255,0,0,255),(0,255,0,128),(0,0,255,64),(56,34,12,0)]),
               (0x0600,bytes([0,0,255,0,255,0,255,0,0,12,34,56]),[(255,0,0,255),(0,255,0,255),(0,0,255,255),(56,34,12,255)])]
        for i,(rf,pix,expected) in enumerate(cases):
            d=parse_txd(txd([native(f'T{i}',rf,pix)])); got=d.textures[0].rgba.reshape(-1,4).tolist();self.assertEqual(got,[list(x) for x in expected])
        pal=bytes([255,0,0,255,0,255,0,255,0,0,255,255,0,0,0,0])*64
        d=parse_txd(txd([native('PAL8',0x2000,bytes([0,1,2,3]),palette=pal)]));self.assertEqual(d.textures[0].rgba.reshape(-1,4).tolist(),[[255,0,0,255],[0,255,0,255],[0,0,255,255],[0,0,0,0]])
        pal4=pal[:64]; d=parse_txd(txd([native('PAL4',0x4000,bytes([0x10,0x32]),palette=pal4)]));self.assertEqual(d.textures[0].rgba.reshape(-1,4).tolist(),[[255,0,0,255],[0,255,0,255],[0,0,255,255],[0,0,0,0]])
    def test_dxt1_alpha_dxt3_dxt5_and_mips(self):
        # DXT1 c0<=c1 makes index 3 transparent; c0 red, c1 green.
        dxt1=struct.pack('<HHI',0x07E0,0xF800,sum(v << (2*i) for i,v in enumerate((3,1,2,0))))
        x=parse_txd(txd([native('Dxt1',0, dxt1,d3d=0x31545844,levels=[dxt1,dxt1])])).textures[0]
        self.assertEqual(x.rgba[0,0].tolist(),[0,0,0,0]); self.assertEqual(len(x.levels),2)
        # DXT3 alpha nibbles 0, 15, 5, 10; color red.
        dxt3=bytes.fromhex('f0a5ffff00000000')+struct.pack('<HHI',0xF800,0xF800,0)
        x=parse_txd(txd([native('Dxt3',0,dxt3,d3d=0x33545844)])).textures[0]
        self.assertEqual(x.rgba[:,:,3].reshape(-1).tolist(),[0,255,255,255])
        # DXT5 alpha endpoints 0 and 255, selector sequence 0,1,2,7.
        bits=sum(i << (3*i) for i in (0,1,2,7)); dxt5=bytes([0,255])+bits.to_bytes(6,'little')+struct.pack('<HHI',0xF800,0xF800,0)
        x=parse_txd(txd([native('Dxt5',0,dxt5,d3d=0x35545844)])).textures[0]
        self.assertEqual(x.rgba[:,:,3].reshape(-1).tolist(),[0,255,0,0])
    def test_d3d8_compression_header(self):
        dxt1=struct.pack('<HHI',0xF800,0x07E0,0)
        x=parse_txd(txd([native('D8',0,dxt1,d3d=1,platform=8,compression=1)],device=1)).textures[0]
        self.assertEqual(x.rgba[0,0].tolist(),[255,0,0,255])
    def test_case_lowering_and_reject_bad(self):
        x=parse_txd(txd([native('MiXeD',0x0600,bytes([0,0,0]*4))])).textures[0]
        self.assertEqual((x.name,x.mask),('mixed','mask'))
        with self.assertRaises(Exception): parse_txd(b'bad')
if __name__=='__main__': unittest.main()
