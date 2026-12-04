#!/usr/bin/env python3
"""Copies DSPicoDrive's web UI (arm9/source/web) into third_party and adapts
the wording for the Vita. Usage: vendor_web.py <DSPicoDrive repo>"""
import sys, os, shutil
src = os.path.join(sys.argv[1], 'arm9', 'source', 'web')
dst = os.path.join(os.path.dirname(__file__), '..', 'third_party', 'dspicodrive', 'web')
files = ['webServer.cpp', 'webServer.h', 'webApp.cpp', 'webApp.h', 'webPage.cpp', 'webPage.h',
         'webBridge.h', 'httputil.c', 'httputil.h']
replace = {
    'webApp.cpp': [('It is shown on the DS top screen.', 'It is shown on the Vita screen.'),
                   ('Enter the PIN shown on the DS.', 'Enter the PIN shown on the Vita.')],
    'webPage.cpp': [('<title>DSPicoDrive</title>', '<title>VitaDrive</title>'),
                    ('<h1>DSPicoDrive <small>v0.2</small></h1>', '<h1>VitaDrive <small>v0.1</small></h1>'),
                    ('Enter the PIN shown on the DS top screen.', 'Enter the PIN shown on the Vita screen.'),
                    ("toast('Working... (see the DS)')", "toast('Working... (see the Vita)')"),
                    ("toast('No answer from the DS',true)", "toast('No answer from the Vita',true)"),
                    ('<span class="dim">sd:/images</span>', '<span class="dim">ux0:images</span>'),
                    ('Quick create: blank and ready to format on the PC or Xbox.',
                     'Blank, ready to format on the PC or Xbox. Written at the memory card\'s speed (about 10 MB/s): progress on the Vita.'),
                    ("'Delete '+n+' from the SD card?'", "'Delete '+n+' from the memory card?'"),
                    ("h+='<div class=\"dim\" style=\"margin-top:8px\">SD: '", "h+='<div class=\"dim\" style=\"margin-top:8px\">Memory card: '"),
                    # sharing the whole card isn't offered on the Vita
                    ("""\n else h+='<div class="row" style="margin-top:10px"><button onclick="act(\\'/api/sharesd\\',\\'Share the whole SD card with the PC? The DS cannot browse until it is unmounted.\\')">Share whole SD card</button></div>';""", "")],
}
for f in files:
    text = open(os.path.join(src, f), encoding='utf-8').read()
    for a, b in replace.get(f, []):
        assert a in text, (f, a)
        text = text.replace(a, b)
    open(os.path.join(dst, f), 'w', encoding='utf-8').write(text)
print('copied', len(files), 'files')
