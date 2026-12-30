#!/usr/bin/env python3
"""Build and run tests/tonewait_host.c: the scan and signals without the receive tone (src/radio/tonewait.c)."""
import os, subprocess, sys, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
with tempfile.TemporaryDirectory() as d:
    exe = os.path.join(d, 't')
    r = subprocess.run(['gcc', '-std=c11', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=undefined', '-I', os.path.join(ROOT, 'src'),
                        os.path.join(ROOT, 'tests', 'tonewait_host.c'), os.path.join(ROOT, 'src', 'radio', 'tonewait.c'), '-o', exe])
    sys.exit(r.returncode or subprocess.run([exe]).returncode)
