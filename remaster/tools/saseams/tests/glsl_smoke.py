#!/usr/bin/env python3
from pathlib import Path
import re,shutil,subprocess,sys
R=Path(__file__).resolve().parents[1]; files=sorted((R/'shaders').glob('*.frag'))+sorted((R/'shaders').glob('*.glsl'));err=[];notes=[]
for p in files:
 s=p.read_text(); h=(R/'include/seam_shared.h').read_text(); h=h.split('#else',1)[1].split('#endif',1)[0]; s=s.replace('#include \"../include/seam_shared.h\"',h)
 if not re.search(r'^#version 460',s,re.M):err.append(f'{p.name}: missing version')
 if re.search(r'std::|static_cast|constexpr|template|\binline\b',s):err.append(f'{p.name}: C++ leakage')
 if s.count('{')!=s.count('}') or s.count('(')!=s.count(')'):err.append(f'{p.name}: unbalanced')
 seen=set()
 for q in re.findall(r'layout\s*\(([^)]*)\)',s):
  m=re.search(r'set\s*=\s*(\d+)',q);b=re.search(r'binding\s*=\s*(\d+)',q)
  if m and b and (m.group(1),b.group(1)) in seen:err.append(f'{p.name}: duplicate binding')
  if m and b:seen.add((m.group(1),b.group(1)))
 v=shutil.which('glslangValidator')
 if v:
  q=subprocess.run([v,'-V','--target-env','vulkan1.2','-I'+str(R),'-S','frag',str(p)],capture_output=True,text=True)
  if q.returncode:err.append(p.name+': '+q.stdout+q.stderr)
 else:notes.append('glslangValidator not installed; lexical preflight only')
if err:
 print(*('FAIL: '+x for x in err),sep='\n');sys.exit(1)
print(f'GLSL smoke preflight: PASS ({len(files)} entry points)');print(*('NOTE: '+x for x in sorted(set(notes))),sep='\n')
