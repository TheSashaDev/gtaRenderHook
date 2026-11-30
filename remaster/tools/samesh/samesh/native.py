"""Optional ctypes bridge for the dependency-free samesh native backend."""
from __future__ import annotations
import ctypes
import os
import sys
from pathlib import Path

_lib = None
_reason = "native library not found"

def _candidate_paths():
    env = os.environ.get("SAMESH_NATIVE_LIB")
    if env:
        yield Path(env)
    here = Path(__file__).resolve().parent / "_native"
    if sys.platform.startswith("win"):
        yield here / "samesh_native.dll"
    elif sys.platform == "darwin":
        yield here / "libsamesh_native.dylib"
    else:
        yield here / "libsamesh_native.so"

def _load():
    global _lib, _reason
    for path in _candidate_paths():
        try:
            if not path.exists():
                continue
            lib = ctypes.CDLL(str(path))
            fn = lib.samesh_simplify
            fn.argtypes = [ctypes.POINTER(ctypes.c_float), ctypes.c_uint32,
                ctypes.POINTER(ctypes.c_uint32), ctypes.c_uint32,
                ctypes.POINTER(ctypes.c_float), ctypes.POINTER(ctypes.c_float),
                ctypes.c_uint32, ctypes.c_uint32, ctypes.c_float,
                ctypes.POINTER(ctypes.c_uint32), ctypes.POINTER(ctypes.c_uint32),
                ctypes.POINTER(ctypes.c_float), ctypes.POINTER(ctypes.c_float),
                ctypes.POINTER(ctypes.c_float), ctypes.POINTER(ctypes.c_float)]
            fn.restype = ctypes.c_int
            lib.samesh_last_error.argtypes = []
            lib.samesh_last_error.restype = ctypes.c_char_p
            _lib = lib
            _reason = ""
            return
        except Exception as exc:  # optional backend must never break import
            _reason = f"{path}: {exc}"
    
_load()

def available():
    """Return whether the optional native shared library was loaded."""
    return _lib is not None

def reason():
    """Return the load failure reason, or an empty string when available."""
    return _reason

def simplify(vertices, indices, target, uv=None, normals=None,
             preserve_boundary=True, target_error=None):
    """Run the C ABI backend and return compact float32 arrays plus error."""
    import numpy as np
    if _lib is None:
        raise RuntimeError(_reason)
    v = np.ascontiguousarray(vertices, dtype=np.float32).reshape(-1, 3)
    tri = np.ascontiguousarray(indices, dtype=np.uint32).reshape(-1, 3)
    u = None if uv is None else np.ascontiguousarray(uv, dtype=np.float32).reshape(-1, 2)
    n = None if normals is None else np.ascontiguousarray(normals, dtype=np.float32).reshape(-1, 3)
    target = max(0, int(target))
    out_i = np.empty(tri.size, dtype=np.uint32)
    out_count = np.zeros(1, dtype=np.uint32)
    out_v = np.empty_like(v)
    out_u = None if u is None else np.empty_like(u)
    out_n = None if n is None else np.empty_like(n)
    out_e = np.zeros(1, dtype=np.float32)
    ptr = lambda a, typ: None if a is None else a.ctypes.data_as(ctypes.POINTER(typ))
    flags = 1 if preserve_boundary else 0
    me = float("inf") if target_error is None else float(target_error)
    rc = _lib.samesh_simplify(ptr(v, ctypes.c_float), ctypes.c_uint32(len(v)),
        ptr(tri, ctypes.c_uint32), ctypes.c_uint32(tri.size),
        ptr(u, ctypes.c_float), ptr(n, ctypes.c_float), ctypes.c_uint32(target),
        ctypes.c_uint32(flags), ctypes.c_float(me), ptr(out_i, ctypes.c_uint32),
        ptr(out_count, ctypes.c_uint32), ptr(out_v, ctypes.c_float),
        ptr(out_u, ctypes.c_float), ptr(out_n, ctypes.c_float),
        ptr(out_e, ctypes.c_float))
    if rc:
        msg = _lib.samesh_last_error() or b"native simplifier error"
        raise ValueError(msg.decode("utf-8", "replace"))
    k = int(out_count[0])
    result = (out_v[:int(out_i[:k].max())+1].copy() if k else out_v[:0].copy(),
              out_i[:k].reshape(-1, 3).copy())
    if u is not None:
        result += (out_u[:len(result[0])].copy(),)
    if n is not None:
        result += (out_n[:len(result[0])].copy(),)
    return result + (float(out_e[0]),)
