"""Offline contact-seam analysis for a GTA San Andreas renderer.

The public geometry API is deliberately independent of game files so it can be
used by unit tests and asset tools. :func:`analyze_scene` consumes triangles in
world space; :func:`analyze_game` discovers SA assets through satools.
"""
from .core import Triangle, Mesh, SceneInstance, Contact, analyze_scene, write_result
__all__ = ['Triangle','Mesh','SceneInstance','Contact','analyze_scene','write_result']
