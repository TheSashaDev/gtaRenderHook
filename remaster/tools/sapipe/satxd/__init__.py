"""Pure Python PC RenderWare 3.6 TXD reader and RGBA8 decoder."""
from .txd import TXDError, Texture, TextureDictionary, decode_txd, parse_txd
__all__ = ['TXDError','Texture','TextureDictionary','decode_txd','parse_txd']
