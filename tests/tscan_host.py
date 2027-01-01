#!/usr/bin/env python3
"""Build and run tests/tscan_host.c: TONE SCAN of src/app/app.c with BK4819_CssScanRead of src/driver/bk4819.c, taken from the sources."""
import os, re, subprocess, sys, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
T = lambda *p: os.path.join(ROOT, *p)
def functions(path, *names):
    with open(path, encoding='utf-8') as f:
        s = f.read()
    for n in names:
        m = re.search(r'^[\w ]+\b' + n + r'\([^;\n]*\)\n\{', s, re.M)
        assert m, n
        yield s[m.start():s.index('\n}', m.end()) + 2] + '\n'
with tempfile.TemporaryDirectory() as d:
    with open(os.path.join(d, 'tscan.inc'), 'w', encoding='utf-8') as f:
        f.writelines(functions(T('src', 'driver', 'bk4819.c'), 'BK4819_CssScanStart', 'BK4819_CssCtcss', 'BK4819_CssScanRead'))
        f.writelines(functions(T('src', 'app', 'app.c'), 'tscan_start', 'tscan_stop', 'tscan_tick'))
    exe = os.path.join(d, 'tscan')
    r = subprocess.run([os.environ.get('CC', 'gcc'), '-std=c11', '-O1', '-Wall', '-Wextra', '-Werror', '-I', T('tests', 'stubs'), '-I', T('src'), '-I', d,
                        T('tests', 'tscan_host.c'), T('src', 'radio', 'tones.c'), '-o', exe])
    sys.exit(r.returncode or subprocess.run([exe]).returncode)
