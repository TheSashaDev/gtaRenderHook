"""GTA San Andreas IDE text parser.

Sources: https://gtamods.com/wiki/Item_Definition and
https://gtamods.com/wiki/Item_Definition#Sections . IDE files are sectioned
comma/space-delimited text; section-specific field layouts vary between game
builds, so unknown/trailing values are retained rather than discarded.
"""
from __future__ import annotations
from dataclasses import dataclass
from typing import Iterable, Any
from .dat import fields

class IDEError(ValueError): pass

@dataclass(frozen=True)
class IDERecord:
    section: str
    id: int | None
    model: str
    txd: str
    draw_dist: float | None
    flags: int | None
    values: tuple[str, ...]
    line: int
    @property
    def name(self): return self.model

@dataclass(frozen=True)
class IDEFile:
    records: tuple[IDERecord,...]
    raw: tuple[tuple[str,tuple[str,...],int],...]
    def by_id(self, model_id: int): return tuple(r for r in self.records if r.id == model_id)
    def by_model(self, name: str):
        n=name.casefold(); return tuple(r for r in self.records if r.model.casefold()==n)
    def lookup_id(self, model_id: int):
        rs=self.by_id(model_id); return rs[0] if rs else None
    def lookup_model(self, name: str):
        rs=self.by_model(name); return rs[0] if rs else None

# Common SA sections. All records are preserved, including unrecognized sections.
_KNOWN={'objs','tobj','anim','weap','cars','peds','hier','txdp','2dfx','path'}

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

def _record(section: str, f: list[str], no: int) -> IDERecord:
    try: ident=int(f[0]) if f else None
    except ValueError: ident=None
    model=f[1] if len(f)>1 else ''
    txd=f[2] if len(f)>2 else ''
    draw=None; flags=None
    if section in {'objs','tobj','anim'} and len(f) >= 4:
        # SA accepts the historical mesh-count forms (1/2/3 meshes) and
        # its type-4 form (no MeshCount).  The first draw distance is always
        # field 4 in the count forms; Flags follows the final draw distance.
        try: mesh=int(f[3])
        except ValueError: mesh=0
        if mesh in (1,2,3) and len(f) >= 5+mesh-1:
            try: draw=float(f[4])
            except ValueError: pass
            flag_i=4+mesh
        else: # SA type 4: id, model, txd, draw, flags, [times]
            try: draw=float(f[3])
            except ValueError: pass
            flag_i=4
        if len(f)>flag_i:
            try: flags=int(float(f[flag_i]))
            except ValueError: pass
    elif section=='txdp':
        model=f[0] if f else ''; txd=f[1] if len(f)>1 else ''
    elif section in {'cars','peds','weap','hier'}:
        model=f[1] if len(f)>1 else (f[0] if f else '')
        txd=f[2] if len(f)>2 else ''
    return IDERecord(section,ident,model,txd,draw,flags,tuple(f),no)

def parse_ide(source) -> IDEFile:
    records=[]; raw=[]; section=''
    for no,line in enumerate(_text(source).splitlines(),1):
        line=line.split('#',1)[0].strip()
        if not line: continue
        f=fields(line)
        if not f: continue
        key=f[0].casefold()
        if len(f)==1 and key=='end': section=''; continue
        if len(f)==1 and (key in _KNOWN or key.isalnum() or key=='2dfx'):
            section=key; continue
        vals=tuple(f); raw.append((section,vals,no))
        if section:
            records.append(_record(section,f,no))
    return IDEFile(tuple(records),tuple(raw))

# Friendly alias
parse = parse_ide
