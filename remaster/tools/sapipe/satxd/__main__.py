import argparse, json
from .txd import parse_txd
p=argparse.ArgumentParser();p.add_argument('input');a=p.parse_args();d=parse_txd(open(a.input,'rb').read());print(json.dumps({'device_id':d.device_id,'textures':[{'name':x.name,'mask':x.mask,'width':x.width,'height':x.height,'levels':len(x.levels)} for x in d.textures]},indent=2))
