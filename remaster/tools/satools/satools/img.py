"""Readers for GTA IMG archives.

Format references: https://gtamods.com/wiki/IMG_archive . IMG blocks are 2048
bytes.  SA VER2 directory records are ``<IHH24s`` (offset, streaming-size,
archive-size, name).  Stock archives use a zero archive-size and the streaming
size is then the data length. Older descriptions call the two 16-bit values a
single size; the reader also accepts equivalent small ``<II24s`` fixtures.
"""
from __future__ import annotations
from dataclasses import dataclass
from pathlib import Path
import io, os, struct

BLOCK_SIZE = 2048
ENTRY_SIZE = 32

class IMGError(ValueError):
    """Malformed or unsafe IMG archive."""

@dataclass(frozen=True)
class IMGEntry:
    name: str
    offset_sectors: int
    size_sectors: int
    # SA's two WORD fields; stream_size is useful for diagnostics only.
    stream_size: int = 0
    @property
    def offset(self): return self.offset_sectors * BLOCK_SIZE
    @property
    def size(self): return self.size_sectors * BLOCK_SIZE

class IMGArchive:
    """Read-only IMG archive, from a path, bytes, or binary file object.

    ``VER2`` combines directory/data in one file. ``VER1`` takes a .dir path
    and its companion .img path (or an .img path for which .dir exists).
    """
    def __init__(self, source, *, data_source=None, strict=True):
        self.strict = strict
        self._owns = False
        if isinstance(source, (bytes, bytearray, memoryview)):
            self._raw = io.BytesIO(bytes(source)); self.path = None
        elif hasattr(source, 'read'):
            self._raw = source; self.path = None
        else:
            self.path = Path(source)
            if not self.path.exists() and self.path.parent.is_dir():
                hits=[x for x in self.path.parent.iterdir() if x.name.casefold()==self.path.name.casefold()]
                if hits: self.path=hits[0]
            with self.path.open('rb') as f: head = f.read(4)
            if head == b'VER2':
                self._raw = self.path.open('rb'); self._owns = True
            else:
                # A .dir argument is convenient; otherwise infer sibling .dir.
                if self.path.suffix.lower() == '.dir':
                    dpath, ipath = self.path, self.path.with_suffix('.img')
                else:
                    ipath, dpath = self.path, self.path.with_suffix('.dir')
                if data_source is None: data_source = ipath
                def ci(p):
                    if p.exists(): return p
                    if p.parent.is_dir():
                        for x in p.parent.iterdir():
                            if x.name.casefold()==p.name.casefold(): return x
                    return p
                dpath=ci(dpath); data_source=ci(Path(data_source))
                self._dir_path = dpath
                self._data_path = Path(data_source)
                self._raw = self._data_path.open('rb'); self._owns = True
                self._entries = self._read_v1(dpath)
                self.version = 1
                self._index_entries(); return
        self.version = 2
        self._entries = self._read_v2()
        self._index_entries()

    def close(self):
        if self._owns: self._raw.close(); self._owns = False
    def __enter__(self): return self
    def __exit__(self, *exc): self.close()
    def _length(self):
        p = self._raw.tell(); self._raw.seek(0, 2); n=self._raw.tell(); self._raw.seek(p); return n
    @staticmethod
    def _name(raw):
        raw = raw.split(b'\0', 1)[0]
        try: return raw.decode('latin-1')
        except UnicodeDecodeError: return raw.decode('latin-1', 'replace')
    def _check_entry(self, e, total):
        if not e.name: raise IMGError('empty IMG entry name')
        if e.offset < 0 or e.size < 0 or e.offset + e.size > total:
            msg = f'entry {e.name!r} outside archive ({e.offset}+{e.size}>{total})'
            if self.strict: raise IMGError(msg)
    def _read_v2(self):
        self._raw.seek(0); h=self._raw.read(8)
        if len(h)!=8 or h[:4] != b'VER2': raise IMGError('missing VER2 header')
        n,=struct.unpack_from('<I', h, 4)
        if n > (self._length()-8)//ENTRY_SIZE: raise IMGError('invalid entry count')
        out=[]
        for i in range(n):
            b=self._raw.read(ENTRY_SIZE)
            if len(b)!=ENTRY_SIZE: raise IMGError(f'truncated directory entry {i}')
            off, w1, w2, name=struct.unpack('<IHH24s', b)
            # The two WORDs are distinct: streaming footprint, then on-disk
            # archive footprint.  For stock SA the latter is zero; the game
            # falls back to streaming size in that case.  A reader must use
            # archive size when present (compressed entries can differ).
            stream = w1
            size = w2 if w2 else w1
            e=IMGEntry(self._name(name), off, size, stream)
            self._check_entry(e, self._length()); out.append(e)
        return out
    def _read_v1(self, dpath):
        try: raw=dpath.read_bytes()
        except OSError as e: raise IMGError(f'cannot read VER1 directory: {e}') from e
        if len(raw)%ENTRY_SIZE: raise IMGError('truncated VER1 directory')
        out=[]
        total=self._length()
        for i in range(0,len(raw),ENTRY_SIZE):
            off,size,name=struct.unpack_from('<II24s', raw, i)
            e=IMGEntry(self._name(name),off,size)
            self._check_entry(e,total); out.append(e)
        return out
    def _index_entries(self):
        self.entries=tuple(self._entries)
        self._index={e.name.casefold():e for e in self.entries}
    def names(self): return tuple(e.name for e in self.entries)
    def entry(self,name):
        try: return self._index[str(name).casefold()]
        except KeyError: raise KeyError(f'IMG entry not found: {name}') from None
    def read(self,name):
        e=self.entry(name)
        self._raw.seek(e.offset)
        data=self._raw.read(e.size)
        if len(data)!=e.size: raise IMGError(f'truncated IMG data for {e.name!r}')
        return data
    extract=read
