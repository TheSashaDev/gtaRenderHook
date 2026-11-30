"""Offline GTA San Andreas HLOD generator.

This package only reads a user's game assets and writes mod-loader overrides;
it never contains Rockstar assets.  Public entry points are :func:`generate`,
:func:`select_instances`, and :func:`write_dff`.
"""
from .core import *
from .rw import write_dff, write_txd, read_roundtrip
from .config import generate, load_config
__all__ = ["generate", "load_config", "select_instances", "write_dff", "write_txd", "read_roundtrip"]
