#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Build U-Boot's private courbet control FDT from our kernel's compiled DTB."""
import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('kernel_dtb', type=Path)
p.add_argument('output', type=Path)
p.add_argument('--dtc', default='dtc')
a = p.parse_args()
if a.kernel_dtb.resolve() == a.output.resolve():
    p.error('Keep the Linux DTB separate from the U-Boot control FDT')
fb = '/chosen/framebuffer@9c000000'
compatible = subprocess.check_output(['fdtget', '-t', 's', str(a.kernel_dtb), '/', 'compatible'], text=True)
if 'xiaomi,courbet' not in compatible.split():
    p.error('Expected a courbet kernel DTB')
a.output.parent.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(prefix='courbet-control-') as temp:
    dtb = Path(temp) / 'control.dtb'
    shutil.copyfile(a.kernel_dtb, dtb)
    def put(*args):
        subprocess.run(['fdtput', *args[:1], str(dtb), *args[1:]], check=True)
    put('-d', fb, 'clocks')
    put('-d', '/reserved-memory/splash_region@9c000000', 'no-map')
    put('-tx', '/reserved-memory/splash_region@9c000000', 'reg', '0', '9c000000', '0', '1700000')
    put('-tx', fb, 'rot', '0')
    subprocess.run(['fdtput', str(dtb), fb, 'lunar,courbet-command-mode'], check=True)
    put('-ts', '/soc@0/usb@a6f8800/usb@a600000', 'dr_mode', 'peripheral')
    subprocess.run([a.dtc, '-I', 'dtb', '-O', 'dtb', '-p', '65536', '-o', str(a.output), str(dtb)], check=True)
