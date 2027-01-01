#!/usr/bin/env python3
"""Build and run tests/txkill_host.c for both kinds of radio: the real src/driver/bk4819.c on a model of the chip's bus."""
import os, subprocess, sys, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
T = lambda *p: os.path.join(ROOT, *p)
rc = 0
with tempfile.TemporaryDirectory() as d:
    for kind in ('nrf', 'nrfb'):
        exe = os.path.join(d, kind)
        r = subprocess.run(['gcc', '-std=c11', '-O1', '-Wall', '-Wextra', '-Werror', '-include', T('tests', 'trim_wire_gpio.h'), '-I', T('tests', 'stubs'), '-I', T('src'),
                            T('tests', 'txkill_host.c'), T('src', 'driver', 'bk4819.c'), T('src', 'driver', 'crash.c'), T('src', 'store', 'calib.c'), T('src', 'variant', kind + '.c'), T('tests', 'trim_wire_stubs.c'), '-o', exe])
        rc |= r.returncode or subprocess.run([exe]).returncode
sys.exit(rc)
