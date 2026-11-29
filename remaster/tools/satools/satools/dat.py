"""Readers for San Andreas map/data text files.

Sources: https://gtamods.com/wiki/Gta.dat (gta.dat records),
https://gtamods.com/wiki/ZONE (zone record layout), and the procobj column
documentation at https://gtaforums.com/topic/980558-increase-foliage-draw-distance/.
Files are read from the user's installation; this module never embeds assets.
"""
from __future__ import annotations
from dataclasses import dataclass, asdict
from pathlib import Path
import csv, shlex

class DataError(ValueError): pass

def _lines(source):
    if hasattr(source, 'read'): text=source.read()
    elif isinstance(source,(bytes,bytearray)): text=bytes(source).decode('utf-8','replace')
    elif isinstance(source, str):
        candidate=Path(source)
        # Newline-containing strings are fixtures, not filesystem paths.
        try: exists=candidate.exists()
        except OSError: exists=False
        if not exists and candidate.parent.is_dir():
            hits=[x for x in candidate.parent.iterdir() if x.name.casefold()==candidate.name.casefold()]
            if hits: candidate=hits[0]; exists=True
        text=candidate.read_text(encoding='utf-8',errors='replace') if exists else source
    else: text=Path(source).read_text(encoding='utf-8',errors='replace')
    for no,line in enumerate(text.splitlines(),1):
        # Rockstar files use # comments. Commas are whitespace for these formats.
        line=line.split('#',1)[0].strip()
        if line: yield no,line

def fields(line):
    """Split GTA's comma/space-delimited fields while retaining quoted names."""
    line=line.replace(',', ' ')
    return shlex.split(line, comments=False, posix=True)

@dataclass(frozen=True)
class DatEntry:
    keyword: str
    path: str
    line: int
    args: tuple[str,...] = ()

def parse_gta_dat(source):
    """Return all gta.dat entries, including unknown keywords for forward compatibility."""
    out=[]
    for no,line in _lines(source):
        f=fields(line)
        if not f: continue
        out.append(DatEntry(f[0].upper(), f[1] if len(f)>1 else '', no, tuple(f[2:])))
    return out

@dataclass(frozen=True)
class ProcObjRule:
    surface: str; object_name: str; spacing: float; mindist: float
    minrot: int; maxrot: int; minscale: float; maxscale: float
    minscalez: float; maxscalez: float; zoffmin: float; zoffmax: float
    align: int; usegrid: int; line: int = 0
    @property
    def fields(self): return asdict(self)

def parse_procobj(source):
    """Parse the 14 procobj.dat columns (comma or whitespace separated)."""
    out=[]
    for no,line in _lines(source):
        f=fields(line)
        if len(f)<14: raise DataError(f'procobj line {no}: expected 14 fields, got {len(f)}')
        try:
            out.append(ProcObjRule(f[0],f[1],float(f[2]),float(f[3]),int(f[4]),int(f[5]),
                float(f[6]),float(f[7]),float(f[8]),float(f[9]),float(f[10]),float(f[11]),int(f[12]),int(f[13]),no))
        except (ValueError,TypeError) as e: raise DataError(f'procobj line {no}: invalid numeric field') from e
    return out

@dataclass(frozen=True)
class SurfaceInfo:
    index: int; name: str; values: tuple[str,...]; line: int

def parse_surfinfo(source):
    """Parse surfinfo.dat preserving all columns.

    The file's first token is SurfaceName; subsequent columns are documented by
    the reverse-engineered SurfaceInfo structure and have changed over game
    revisions. Consequently values are retained verbatim instead of guessing
    a fragile fixed schema. ``surface_index`` gives the stable file-order id.
    """
    out=[]
    for no,line in _lines(source):
        f=fields(line)
        if not f: continue
        # Header/comment lines in stock files do not begin with a surface token;
        # accepting all records is safer for custom surfaces.
        out.append(SurfaceInfo(len(out),f[0],tuple(f[1:]),no))
    return out

def surface_index(source):
    return {s.name.casefold():s.index for s in parse_surfinfo(source)}

@dataclass(frozen=True)
class Zone:
    name: str; type: int; min: tuple[float,float,float]; max: tuple[float,float,float]
    level: int; text: str = ''; line: int = 0
    @property
    def bounds(self): return self.min + self.max
    def contains(self,p): return all(self.min[i] <= p[i] <= self.max[i] for i in range(3))

def parse_zones(source):
    """Parse info.zon/map.zon ZONE sections; returns records in file order."""
    out=[]; section=False
    for no,line in _lines(source):
        f=fields(line)
        if not f: continue
        key=f[0].casefold()
        if key in ('zone','zones'): section=True; continue
        if key=='end': section=False; continue
        if not section: continue
        if len(f)<9: raise DataError(f'zone line {no}: expected at least 9 fields')
        try:
            out.append(Zone(f[0],int(f[1]),tuple(map(float,f[2:5])),tuple(map(float,f[5:8])),int(f[8]),f[9] if len(f)>9 else '',no))
        except (ValueError,TypeError): raise DataError(f'zone line {no}: malformed zone')
    return out

def find_zones(source, name='GAN'):
    """Find exact zone id or prefix (GAN returns GAN1/GAN2)."""
    wanted=name.casefold(); zs=parse_zones(source)
    exact=[z for z in zs if z.name.casefold()==wanted]
    return exact if exact else [z for z in zs if z.name.casefold().startswith(wanted)]
