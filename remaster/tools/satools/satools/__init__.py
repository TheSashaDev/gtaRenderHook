"""Read-only format parsers for GTA San Andreas.

Format references: https://gtamods.com/wiki/IMG_archive,
https://gtamods.com/wiki/Item_Definition,
https://gtamods.com/wiki/Item_Placement, and
https://gtamods.com/wiki/Collision_File.
"""
from .img import IMGArchive, IMGEntry, IMGError
from .dat import parse_gta_dat, parse_procobj, parse_surfinfo, parse_zones, find_zones, ProcObjRule, SurfaceInfo, Zone, DataError
from .ide import parse_ide, IDEFile, IDERecord, IDEError
from .ipl import parse as parse_ipl, parse_text, parse_binary, IPLFile, Instance, IPLError
from .col import parse as parse_col, ColArchive, ColModel, COLError
__all__=['IMGArchive','IMGEntry','IMGError','parse_gta_dat','parse_procobj','parse_surfinfo','parse_zones','find_zones','ProcObjRule','SurfaceInfo','Zone','DataError','parse_ide','IDEFile','IDERecord','IDEError','parse_ipl','parse_text','parse_binary','IPLFile','Instance','IPLError','parse_col','ColArchive','ColModel','COLError']
