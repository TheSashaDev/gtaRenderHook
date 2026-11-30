#!/usr/bin/env python3
"""Dependency-free preflight for the module's Vulkan GLSL entry points.

This is deliberately not a substitute for glslangValidator: it expands the
Google include locally and catches known stage/ABI hazards, then invokes
 glslangValidator when the SDK is installed.
"""
from pathlib import Path
import re, shutil, subprocess, sys

ROOT = Path(__file__).resolve().parents[1]
SHADERS = sorted((ROOT / "shaders").glob("*.comp")) + sorted((ROOT / "shaders").glob("*.frag"))
errors=[]; notes=[]
def expanded(path):
    text=path.read_text()
    text=text.replace('#include "../include/atmosphere_shared.h"',(ROOT/'include/atmosphere_shared.h').read_text())
    # Simulate only the GLSL side of the stage macros.
    text=re.sub(r'#ifdef ATMOSPHERE_CPP.*?#else', '', text, flags=re.S)
    text=text.replace('#endif','')
    text=text.replace('#define ATM_FLOAT(x) x','').replace('#define ATM_INLINE','')
    text=re.sub(r'ATM_FLOAT\(([^()]*)\)',r'\1',text)
    text=text.replace('ATM_PI','3.14159265358979323846')
    text=text.replace('ATM_ATAN2(y,x)','atan((y),(x))')
    return text
for p in SHADERS:
    s=expanded(p)
    if not re.search(r'^\s*#version\s+45[06]\b',s,re.M): errors.append(f'{p.name}: missing #version 450/460')
    if re.search(r'std::|static_cast|constexpr|template|\binline\b|\w+\s*&\s*\w+',s): errors.append(f'{p.name}: C++ token leaked into GLSL')
    if s.count('{') != s.count('}'): errors.append(f'{p.name}: unbalanced braces')
    if s.count('(') != s.count(')'): errors.append(f'{p.name}: unbalanced parentheses')
    binds=re.findall(r'layout\s*\(([^)]*)\)',s)
    seen={}
    for q in binds:
        mset=re.search(r'\bset\s*=\s*(\d+)',q); mb=re.search(r'\bbinding\s*=\s*(\d+)',q)
        if mset and mb:
            k=(mset.group(1),mb.group(1))
            if k in seen: errors.append(f'{p.name}: duplicate set={k[0]} binding={k[1]}')
            seen[k]=1
    if p.suffix=='.comp':
        if not re.search(r'local_size_x\s*=\s*\d+',s): errors.append(f'{p.name}: no local_size_x')
        if re.search(r'(?<![A-Za-z0-9_])texture\s*\(',s): errors.append(f'{p.name}: implicit-LOD texture() in compute stage')
for p in SHADERS:
    validator=shutil.which('glslangValidator')
    if validator:
        r=subprocess.run([validator,'-V','--target-env','vulkan1.2','-I'+str(ROOT),str(p)],capture_output=True,text=True)
        if r.returncode: errors.append(f'{p.name}: glslangValidator failed:\n{r.stdout}{r.stderr}')
    else: notes.append('glslangValidator not installed; lexical preflight only')
if errors:
    for e in errors: print('FAIL:',e)
    sys.exit(1)
print(f'GLSL smoke preflight: PASS ({len(SHADERS)} entry points)')
for n in sorted(set(notes)): print('NOTE:',n)
