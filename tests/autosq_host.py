#!/usr/bin/env python3
"""Build and run tests/autosq_host.c: the AUTO squelch's learning (src/radio/autosq.c), with address and undefined checks."""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
out = os.path.join(ROOT, 'build', 'host')
os.makedirs(out, exist_ok=True)
exe = os.path.join(out, 'autosq_host' + ('.exe' if os.name == 'nt' else ''))
flags = [] if os.name == 'nt' else ['-fsanitize=address,undefined', '-fno-sanitize-recover']
subprocess.run(['gcc', '-std=c11', '-O1', '-Wall', '-Wextra', '-Werror', *flags, '-I', os.path.join(ROOT, 'src'),
                os.path.join(ROOT, 'tests', 'autosq_host.c'), os.path.join(ROOT, 'src', 'radio', 'autosq.c'), '-o', exe], check=True)
sys.exit(subprocess.run([exe]).returncode)
