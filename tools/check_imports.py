#!/usr/bin/env python3
"""Checks that every system function the built app and kernel helper call is
in the VitaSDK NID database (vita-headers db/), i.e. exists on a real Vita.
Usage: check_imports.py <vita-headers dir> <elf>..."""
import re, subprocess, sys, glob, os

def db_functions(headers):
    names = set()
    for yml in glob.glob(os.path.join(headers, 'db', '**', '*.yml'), recursive=True):
        names.update(re.findall(r'^\s+(\w+):\s*0x[0-9A-Fa-f]+\s*$', open(yml).read(), re.M))
    return names

own = {'vitadriveSetMode', 'vitadriveGetLog', 'vitadriveGetStats', 'vdSetMode', 'vdGetLog', 'vdGetStats', 'vdMscMount', 'vdMscUnmount', 'vdMscReload', 'vdMscGetStatus', 'vdMscGetLog'}

def imports(elf, nm):
    # stub functions live in .vitalink.fstubs sections; nm shows them as T,
    # so look them up by name in the stub section list instead
    sec = subprocess.run([nm.replace('nm', 'objdump'), '-t', elf], capture_output=True, text=True).stdout
    return sorted({l.split()[-1] for l in sec.splitlines() if '.vitalink.fstubs' in l and not l.split()[-1].startswith('.')})

headers = sys.argv[1]
nm = os.path.join(os.environ['VITASDK'], 'bin', 'arm-vita-eabi-nm')
known = db_functions(headers)
taihen_h = open(os.path.join(os.environ['VITASDK'], 'arm-vita-eabi', 'include', 'taihen.h')).read()
bad = 0
for elf in sys.argv[2:]:
    names = imports(elf, nm)
    print(f'{elf}: {len(names)} imported functions')
    for n in names:
        ok = n in known or n in own or (n.startswith('tai') and n in taihen_h)
        if not ok:
            print('  NOT IN VITASDK:', n)
            bad += 1
print('all imports found' if not bad else f'{bad} missing')
sys.exit(1 if bad else 0)
