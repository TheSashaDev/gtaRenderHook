"""Text and binary GTA San Andreas IPL parser.

Sources: https://gtamods.com/wiki/Item_Placement and its Binary IPL header and
INST sections. The documented binary header is ``bnry`` plus 18 little-endian
uint32 values (76 bytes total), with 40-byte INST and 48-byte CARS records;
section offsets are absolute file offsets. Stream IPL INST LOD values are
indices into the matching text IPL INST list (see the continuation reference:
https://github.com/FatalityDevelopment/SocomMapBuilder/blob/master/docs/gta-map-continuation.md).
"""
from __future__ import annotations
from dataclasses import dataclass
import struct
from .dat import fields

class IPLError(ValueError): pass
@dataclass(frozen=True)
class RawRow:
    section: str; values: tuple[str,...]; line: int
@dataclass(frozen=True)
class Instance:
    model_id: int | None; model: str; interior: int; pos: tuple[float,float,float]
    rot: tuple[float,float,float,float]; lod: int; section: str='inst'; source: str=''
    lod_instance: 'Instance|None'=None
@dataclass(frozen=True)
class BinaryHeader:
    counts: tuple[int,...]; offsets: tuple[int,...]; sizes: tuple[int,...]
@dataclass(frozen=True)
class IPLFile:
    instances: tuple[Instance,...]
    sections: dict[str,tuple[RawRow,...]]
    raw: tuple[RawRow,...]
    binary: bool=False
    header: BinaryHeader|None=None
    def link_lods(self, text: 'IPLFile') -> 'IPLFile':
        linked=[]
        for x in self.instances:
            y=text.instances[x.lod] if 0 <= x.lod < len(text.instances) else None
            linked.append(Instance(x.model_id,x.model,x.interior,x.pos,x.rot,x.lod,x.section,x.source,y))
        return IPLFile(tuple(linked),self.sections,self.raw,self.binary,self.header)
    def by_model(self,name): return tuple(x for x in self.instances if x.model.casefold()==name.casefold())

def _text(source):
    if hasattr(source,'read'): return source.read()
    if isinstance(source,(bytes,bytearray)): return bytes(source).decode('utf8','replace')
    from pathlib import Path
    p=Path(source)
    try: exists=p.exists()
    except OSError: exists=False
    if not exists and p.parent.is_dir():
        hits=[x for x in p.parent.iterdir() if x.name.casefold()==p.name.casefold()]
        if hits: p=hits[0]; exists=True
    return p.read_text(encoding='utf8',errors='replace') if exists else str(source)

def parse_text(source, source_name=''):
    sec=''; allrows=[]; by={}; inst=[]
    for no,line in enumerate(_text(source).splitlines(),1):
        line=line.split('#',1)[0].strip()
        if not line: continue
        f=fields(line)
        if not f: continue
        key=f[0].casefold()
        if len(f)==1 and key=='end': sec=''; continue
        if len(f)==1:
            sec=key; by.setdefault(sec,[]); continue
        vals=tuple(f); row=RawRow(sec,vals,no); allrows.append(row); by.setdefault(sec,[]).append(row)
        if sec=='inst':
            if len(f)<11: raise IPLError(f'inst line {no}: expected 11 fields')
            try:
                ident=int(f[0]); model=f[1]; interior=int(f[2]); pos=tuple(float(x) for x in f[3:6]); rot=tuple(float(x) for x in f[6:10]); lod=int(f[10])
            except (ValueError,TypeError) as e: raise IPLError(f'inst line {no}: invalid field') from e
            inst.append(Instance(ident,model,interior,pos,rot,lod,source=source_name))
    return IPLFile(tuple(inst),{k:tuple(v) for k,v in by.items()},tuple(allrows),False,None)

def parse_binary(data, source_name=''):
    b=bytes(data)
    if len(b)<76 or b[:4]!=b'bnry': raise IPLError('binary IPL requires 76-byte bnry header')
    vals=struct.unpack_from('<18I',b,4); counts=vals[:6]; offs=vals[6::2]; sizes=vals[7::2]
    h=BinaryHeader(tuple(counts),tuple(offs),tuple(sizes)); n=counts[0]; off=offs[0]
    if off==0: off=76
    if n and (off<76 or n > (len(b)-off)//40): raise IPLError('truncated binary IPL INST array')
    inst=[]
    for i in range(n):
        p=struct.unpack_from('<7f3i',b,off+i*40)
        inst.append(Instance(p[7],str(p[7]),p[8],tuple(p[:3]),tuple(p[3:7]),p[9],source=source_name))
    # CARS are retained as raw rows with decoded numeric values where present.
    rows=[]; co=counts[4]; oo=offs[4]
    if co:
        if oo<76 or co > (len(b)-oo)//48: raise IPLError('truncated binary IPL CARS array')
        for i in range(co):
            vals=struct.unpack_from('<3f9i',b,oo+i*48); rows.append(RawRow('cars',tuple(map(str,vals)),i+1))
    return IPLFile(tuple(inst),{'cars':tuple(rows)},tuple(rows),True,h)

def parse(source, source_name=''):
    data=source.read() if hasattr(source,'read') else (bytes(source) if isinstance(source,(bytes,bytearray)) else None)
    if data is not None and data[:4]==b'bnry': return parse_binary(data,source_name)
    if isinstance(source,(str,)):
        from pathlib import Path
        p=Path(source)
        if p.exists():
            b=p.read_bytes()
            if b[:4]==b'bnry': return parse_binary(b,str(p))
    return parse_text(source,source_name)
