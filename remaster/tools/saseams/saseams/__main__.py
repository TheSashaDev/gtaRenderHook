from __future__ import annotations
import argparse,json
from .analyzer import analyze_game
from .core import write_result

def main():
 p=argparse.ArgumentParser(prog='python -m saseams'); sub=p.add_subparsers(dest='cmd',required=True)
 a=sub.add_parser('analyze');a.add_argument('--game',required=True);a.add_argument('--zone',required=True);a.add_argument('--rules',required=True);a.add_argument('--out',required=True)
 x=p.parse_args()
 if x.cmd=='analyze':
  rules=json.loads(open(x.rules,encoding='utf8').read()); r=analyze_game(x.game,[z.strip() for z in x.zone.split(',') if z.strip()],rules);j,b=write_result(r,x.out);print(f'instances/contacts/decals: {len(r["terrain_blend"])}/{len(r["contacts"])}/{len(r["decals"])}');print(f'json: {j} binary: {b}')
if __name__=='__main__':main()
