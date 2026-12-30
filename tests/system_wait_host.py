#!/usr/bin/env python3
r"""Build and run tests/system_wait_host.c (the resting waits of src/driver/system.c over made-up timers).

    python tests/system_wait_host.py
"""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
out = os.path.join(ROOT, 'build', 'host')
os.makedirs(out, exist_ok=True)
exe = os.path.join(out, 'system_wait_host' + ('.exe' if os.name == 'nt' else ''))
subprocess.run(['gcc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Werror', '-I', os.path.join(ROOT, 'src'),
                os.path.join(ROOT, 'tests', 'system_wait_host.c'), '-o', exe], check=True)
sys.exit(subprocess.run([exe]).returncode)
