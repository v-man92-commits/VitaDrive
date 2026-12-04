#!/usr/bin/env python3
"""Checks that every loadable segment of the ELFs starts on a page. The Vita
loads each segment at a page boundary, so a segment that starts mid-page moves
all its data off the alignment the compiler assumed (04 Dec 13:06: a NEON load
of an 8-byte aligned array faulted). Usage: check_segments.py <elf>..."""
import struct, sys
bad = 0
for path in sys.argv[1:]:
    d = open(path, 'rb').read()
    phoff, = struct.unpack_from('<I', d, 28)
    phnum, = struct.unpack_from('<H', d, 44)
    for i in range(phnum):
        t, off, va, pa, fs, ms, fl, al = struct.unpack_from('<8I', d, phoff + i * 32)
        if t == 1 and va % 0x1000:
            print('%s: segment at %#x is not page aligned' % (path, va))
            bad += 1
print('segments: %s' % ('all page aligned' if not bad else '%d misaligned' % bad))
sys.exit(1 if bad else 0)
