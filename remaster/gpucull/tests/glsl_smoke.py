#!/usr/bin/env python3
"""Dependency-free GLSL ABI preflight; glslang is optional locally."""
from pathlib import Path
import re,shutil,subprocess,sys
ROOT=Path(__file__).resolve().parents[1]; errors=[]; notes=[]
def expand(p,stack=()):
    lines=p.read_text().splitlines(); out=[]; active=[True]; defined=set()
    for line in lines:
        m=re.match(r"\s*#(ifdef|ifndef|else|endif)\s*(\w+)?",line)
        if m:
            if m.group(1)=="ifdef": active.append(active[-1] and m.group(2) in defined)
            elif m.group(1)=="ifndef": active.append(active[-1] and m.group(2) not in defined)
            elif m.group(1)=="else": active[-1]=active[-2] and not active[-1]
            else: active.pop()
            continue
        if not active[-1]: continue
        m=re.match(r"\s*#include\s+[\"<]([^\">]+)[\">]",line)
        if m:
            q=(p.parent/m.group(1)).resolve()
            if q not in stack: out.append(expand(q,stack+(p.resolve(),)))
        else: out.append(line)
    return "\n".join(out)

for p in sorted((ROOT/'shaders').glob('*.comp')):
 s=expand(p)
 if not re.search(r'^\s*#version\s+460\b',s,re.M):errors.append(f'{p.name}: missing #version 460')
 if re.search(r'std::|static_cast|constexpr|template|\binline\b|\bstd::|\bstatic_cast',s):errors.append(f'{p.name}: C++ leakage')
 if s.count('{')!=s.count('}'):errors.append(f'{p.name}: braces')
 seen=set()
 for q in re.findall(r'layout\s*\(([^)]*)\)',s):
  a=re.search(r'\bset\s*=\s*(\d+)',q);b=re.search(r'\bbinding\s*=\s*(\d+)',q)
  if a and b and (a.group(1),b.group(1)) in seen:errors.append(f'{p.name}: duplicate set/binding')
  if a and b:seen.add((a.group(1),b.group(1)))
 if not re.search(r'local_size_x\s*=\s*\d+',s):errors.append(f'{p.name}: missing local_size')
 if re.search(r'(?<![A-Za-z0-9_])texture\s*\(',s):errors.append(f'{p.name}: implicit LOD texture()')
 v=shutil.which('glslangValidator')
 if v:
  r=subprocess.run([v,'-V','--target-env','vulkan1.2','-I'+str(ROOT),str(p)],capture_output=True,text=True)
  if r.returncode:errors.append(f'{p.name}: glslang failed: {r.stdout}{r.stderr}')
 else:notes.append('glslangValidator not installed; lexical preflight only')
if errors:
 print('\n'.join('FAIL: '+e for e in errors));sys.exit(1)
print(f'GLSL smoke preflight: PASS ({len(list((ROOT/"shaders").glob("*.comp")))} entry points)')
for n in sorted(set(notes)):print('NOTE:',n)
