#!/usr/bin/env python3
"""Build and run tests/scantwin_host.c: the memory scan and channels on one frequency (src/radio/scantwin.c with the scan of
src/app/app.c, on made-up channel lists)."""
import os, re, subprocess, sys, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
app = open(os.path.join(ROOT, 'src', 'app', 'app.c'), encoding='utf-8').read()

def function(name):
    m = re.search(r'^static (?:void|bool) ' + name + r'\(void\)\n\{', app, re.M)
    assert m, name
    return app[m.start():app.index('\n}', m.end()) + 2]

with tempfile.TemporaryDirectory() as d:
    with open(os.path.join(d, 'app_scan.inc'), 'w') as f:
        f.write(re.search(r'^static uint32_t scan_key\(void\).*$', app, re.M).group() + '\n' +
                '\n'.join(function(n) for n in ('scan_map', 'scan_next', 'scan_hit', 'scan_hop')) + '\n')
    assert re.search(r'SCAN_Active\(\) && SCANTWIN_Changed\(\)\)\n\t+scan_map\(\);', app)    # once a second
    exe = os.path.join(d, 't')
    r = subprocess.run(['gcc', '-std=c11', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-DFAST_SCAN=1',
                        '-I', os.path.join(ROOT, 'src'), '-I', d, os.path.join(ROOT, 'tests', 'scantwin_host.c')] +
                       [os.path.join(ROOT, 'src', 'radio', n) for n in ('scantwin.c', 'tonewait.c', 'scan.c')] + ['-o', exe])
    sys.exit(r.returncode or subprocess.run([exe]).returncode)
