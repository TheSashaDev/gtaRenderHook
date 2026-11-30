from __future__ import annotations
import argparse, os
from pathlib import Path
from .pipeline import Pipeline, BuildError, ci_path

def resolve_ci(path):
    path=Path(path).expanduser()
    if path.exists(): return path.resolve()
    # Resolve an existing tree component-by-component, ignoring case. This is
    # needed when a Windows game tree is mounted on a case-sensitive Linux FS.
    absolute=path if path.is_absolute() else Path.cwd()/path
    cur=Path(absolute.anchor or '/')
    for part in absolute.parts[1:] if absolute.is_absolute() else absolute.parts:
        if part in ('','.'): continue
        direct=cur/part
        if direct.exists(): cur=direct; continue
        if not cur.is_dir(): return path.resolve()
        hits=[x for x in cur.iterdir() if x.name.casefold()==part.casefold()]
        if not hits: return path.resolve()
        cur=sorted(hits,key=lambda x:x.name)[0]
    return cur.resolve()

def main(argv=None):
    ap=argparse.ArgumentParser(prog='sapipe',description="Build remaster data from the player's own GTA San Andreas installation")
    sub=ap.add_subparsers(dest='command',required=True)
    b=sub.add_parser('build'); b.add_argument('--game',required=True); b.add_argument('--out',required=True); b.add_argument('--region',choices=('ganton','all'),default='all'); b.add_argument('--jobs',type=int,default=os.cpu_count() or 1); b.add_argument('--only'); b.add_argument('--force',action='store_true')
    a=ap.parse_args(argv)
    if a.command=='build':
        game=Path(a.game).expanduser(); out=Path(a.out).expanduser()
        g=resolve_ci(game); o=resolve_ci(out)
        if not g.is_dir(): ap.error(f'game directory does not exist: {game}')
        try:
            if os.path.commonpath((str(g),str(o))) == str(g): print('sapipe: error: --out must not be inside --game (the game directory is read-only)'); return 2
        except ValueError: pass
        try:
            r=Pipeline(g,o,a.region,a.jobs,set(x.strip() for x in a.only.split(',') if x.strip()) if a.only else None,a.force).run()
            for name,x in r['stages'].items(): print(f'{name}: {x.get("counts",{})} {x.get("seconds",0):.3f}s')
            print('sapipe: '+('ok' if r['ok'] else 'completed with errors'))
            return 0 if r['ok'] else 2
        except BuildError as e: print(f'sapipe: error: {e}'); return 2
if __name__=='__main__': raise SystemExit(main())
