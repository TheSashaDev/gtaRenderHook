"""San Andreas binary IPL (``bnry``) reader/writer.

The format is documented by GTAMods' Item Placement/Binary IPL pages: a 76-byte
little-endian header has six section counts followed by offset/unused-size pairs;
INST records are 40 bytes (3 position floats, 4 quaternion floats, model ID,
interior, LOD), and CARS records are 48 bytes.  Unknown sections are preserved.
"""
from __future__ import annotations
from dataclasses import dataclass
import struct
from pathlib import Path
from satools.ipl import Instance, IPLError

MAGIC=b"bnry"; HEADER_SIZE=76; INST_SIZE=40; CARS_SIZE=48
SECTION_NAMES=("inst","cull","grge","enex","cars","pick")

@dataclass(frozen=True)
class BinaryHeader:
    counts: tuple[int,...]
    offsets: tuple[int,...]
    sizes: tuple[int,...]
    @classmethod
    def unpack(cls,data):
        if len(data)<HEADER_SIZE or data[:4]!=MAGIC: raise IPLError("binary IPL requires 76-byte bnry header")
        vals=struct.unpack_from('<18I',data,4)
        return cls(tuple(vals[:6]),tuple(vals[6::2]),tuple(vals[7::2]))
    def pack(self):
        vals=[]
        for o,s in zip(self.offsets,self.sizes): vals.extend((int(o),int(s)))
        return MAGIC+struct.pack('<6I',*self.counts)+struct.pack('<12I',*vals)

@dataclass
class BinaryIPL:
    header: BinaryHeader
    instances: list[Instance]
    raw: bytes
    source: str=''
    @classmethod
    def parse(cls,source,source_name=''):
        data=source.read() if hasattr(source,'read') else (Path(source).read_bytes() if isinstance(source,(str,Path)) else bytes(source))
        h=BinaryHeader.unpack(data); n=h.counts[0]; off=h.offsets[0] or HEADER_SIZE
        if n and (off<HEADER_SIZE or off+n*INST_SIZE>len(data)): raise IPLError('truncated binary IPL INST array')
        inst=[]
        for i in range(n):
            p=struct.unpack_from('<7f3i',data,off+i*INST_SIZE)
            inst.append(Instance(p[7],str(p[7]),p[8],tuple(p[:3]),tuple(p[3:7]),p[9],source=source_name))
        return cls(h,inst,data,source_name)
    def _section_end(self,index):
        start=self.header.offsets[index]
        if not start:return 0
        following=[x for x in self.header.offsets if x>start]
        return min(following) if following else len(self.raw)
    def with_lod_updates(self,updates):
        """Return bytes with only INST lod int32 fields changed; exact otherwise."""
        out=bytearray(self.raw); off=self.header.offsets[0] or HEADER_SIZE
        for i,lod in updates.items():
            if not 0<=int(i)<len(self.instances): raise IndexError(i)
            struct.pack_into('<i',out,off+int(i)*INST_SIZE+36,int(lod))
        return bytes(out)
    def write(self,path_or_file,updates=None,append=()):
        """Write a binary IPL, preserving unknown sections and header fields.

        ``append`` contains ``(position, quaternion, model_id, interior, lod)``
        tuples. Appends are placed in INST; offsets of later sections are shifted
        and updated. With no append this is byte-for-byte identical when no
        updates are supplied.
        """
        updates=updates or {}; append=list(append)
        if not append:
            raw=self.with_lod_updates(updates)
        else:
            inst_i=0; old_start=self.header.offsets[0] or HEADER_SIZE; old_end=self._section_end(0)
            payload=bytearray(self.raw[old_start:old_end])
            for p,q,mid,interior,lod in append:
                payload.extend(struct.pack('<7f3i',*map(float,p),*map(float,q),int(mid),int(interior),int(lod)))
            # Apply updates to the replacement INST section.
            for i,lod in updates.items(): struct.pack_into('<i',payload,int(i)*INST_SIZE+36,int(lod))
            delta=len(payload)-(old_end-old_start); out=bytearray(self.raw[:old_start])+payload+bytearray(self.raw[old_end:])
            counts=list(self.header.counts); counts[0]+=len(append); offsets=list(self.header.offsets)
            if delta:
                offsets=[(x+delta if x>old_start else x) for x in offsets]
            offsets[0]=old_start
            h=BinaryHeader(tuple(counts),tuple(offsets),self.header.sizes); out[:HEADER_SIZE]=h.pack(); raw=bytes(out)
        if hasattr(path_or_file,'write'): path_or_file.write(raw)
        else: Path(path_or_file).write_bytes(raw)
        return raw

def stream_base_name(name):
    """Map ``foo_stream0.ipl`` to its matching text ``foo.ipl`` stem."""
    import re
    n=Path(name).name
    return re.sub(r'_stream\d+(?=\.ipl$)','',n,flags=re.I).casefold()
