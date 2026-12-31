#!/usr/bin/env python3
r"""Build and run tests/btweak_host.c: answers of the remote link over a weak Bluetooth link, with the real clock, BLE backend, GATT
server and command link, a pretend controller and a pretend watchdog.

    python tests/btweak_host.py

Needs a host gcc (MSYS2 mingw64 on Windows: put C:\msys64\mingw64\bin on PATH).
"""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'src')


def main():
    out = os.path.join(ROOT, 'build', 'host')
    os.makedirs(out, exist_ok=True)
    exe = os.path.join(out, 'btweak_host.exe' if os.name == 'nt' else 'btweak_host')
    r = subprocess.run(['gcc', '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Wno-attributes', '-Wno-unused-function', '-DREMOTE_ENABLE=1', '-DPROGRAM_ENABLE=1',
                        '-DSETTINGS_ENABLE_SAVE=1', '-DPROGRAM_HOST_TEST', '-DBT_LE_ENABLE=1', '-DENABLE_BT_LE=1', '-DBT_CLASSIC_ENABLE=0',
                        '-I', SRC,
                        os.path.join(ROOT, 'tests', 'btweak_host.c'), os.path.join(ROOT, 'tests', 'btweak_le.c'), os.path.join(ROOT, 'tests', 'btweak_rest.c'),
                        os.path.join(SRC, 'app', 'monitor.c'), os.path.join(SRC, 'bt', 'gatt.c'), os.path.join(SRC, 'bt', 'smp.c'),
                        '-o', exe], capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout + r.stderr)
        print('FAIL: btweak_host.c did not build')
        return 1
    if r.stderr:
        print(r.stderr)
    sys.stdout.flush()
    return subprocess.run([exe]).returncode


if __name__ == '__main__':
    sys.exit(main())
