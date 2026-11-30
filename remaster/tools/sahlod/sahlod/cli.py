from __future__ import annotations
import argparse,json
from .config import generate

def main(argv=None):
 ap=argparse.ArgumentParser(prog='python -m sahlod'); ap.add_argument('config'); ap.add_argument('-o','--output'); a=ap.parse_args(argv); c=json.loads(open(a.config,encoding='utf8').read());
 if a.output:c['output']=a.output
 r=generate(c); print(json.dumps(r,indent=2))
