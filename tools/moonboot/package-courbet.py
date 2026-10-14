#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Package MoonBoot using a stock courbet Android v2 boot backup. No phone I/O."""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def align(value, page):
    return (value + page - 1) // page * page


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--u-boot', type=Path, required=True)
    parser.add_argument('--stock-boot', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True, help='RAM-boot image')
    parser.add_argument('--dualboot-output', type=Path, help='Optional full partition file')
    parser.add_argument('--partition-size', type=lambda x: int(x, 0), default=128 * 1024 * 1024)
    parser.add_argument('--android-offset', type=lambda x: int(x, 0), default=32 * 1024 * 1024)
    args = parser.parse_args()
    outputs = [args.output, args.output.with_suffix(args.output.suffix + '.json')]
    if args.dualboot_output:
        outputs.append(args.dualboot_output)
    if len({p.resolve() for p in outputs}) != len(outputs):
        parser.error('Output paths must be distinct')
    for p in outputs:
        if p.exists() or p.resolve() in (args.u_boot.resolve(), args.stock_boot.resolve()):
            parser.error(f'Refusing to overwrite an existing input/output: {p}')
    image = args.u_boot.read_bytes()
    if image[56:60] != b'ARM\x64' or b'xiaomi,courbet\0' not in image:
        parser.error('Expected an ARM64 U-Boot binary containing the courbet control DTB')
    stock = args.stock_boot.read_bytes()
    if len(stock) < 1660 or stock[:8] != b'ANDROID!':
        parser.error('Expected a stock Android boot.img with a v2 header')
    (kernel_size, kernel_addr, ramdisk_size, ramdisk_addr, second_size,
     second_addr, tags_addr, page, version, os_version) = struct.unpack_from('<10I', stock, 8)
    if version != 2 or page != 4096 or not kernel_size or not ramdisk_size:
        parser.error('Only courbet Android v2 images with 4096-byte pages are supported')
    recovery_size = struct.unpack_from('<I', stock, 1632)[0]
    if second_size or recovery_size:
        parser.error('Second-stage and recovery-DTBO sections are not supported')
    dtb_size, dtb_addr = struct.unpack_from('<IQ', stock, 1648)
    ramdisk_start = align(page + kernel_size, page)
    dtb_start = align(ramdisk_start + ramdisk_size, page)
    payload_end = align(dtb_start + dtb_size, page)
    if not dtb_size or payload_end > len(stock):
        parser.error('Stock boot image is truncated or has no DTB')
    dtb = stock[dtb_start:dtb_start + dtb_size]
    if dtb[:4] != b'\xd0\x0d\xfe\xed':
        parser.error('Invalid Android DTB section')
    cmdline = (stock[64:576].split(b'\0', 1)[0] +
               stock[608:1632].split(b'\0', 1)[0]).decode('ascii')
    board = stock[48:64].split(b'\0', 1)[0].decode('ascii')
    release = os_version >> 11
    release_text = f'{(release >> 14) & 127}.{(release >> 7) & 127}.{release & 127}'
    patch_text = f'{2000 + ((os_version >> 4) & 127):04d}-{os_version & 15:02d}'
    mkbootimg = Path(__file__).resolve().parent / 'vendor/mkbootimg.py'
    with tempfile.TemporaryDirectory(prefix='moonboot-package-') as tmp:
        work = Path(tmp)
        (work / 'kernel.gz').write_bytes(gzip.compress(image, mtime=0))
        (work / 'ramdisk').write_bytes(stock[ramdisk_start:ramdisk_start + ramdisk_size])
        (work / 'dtb').write_bytes(dtb)
        command = [sys.executable, str(mkbootimg), '--kernel', str(work / 'kernel.gz'),
                   '--ramdisk', str(work / 'ramdisk'), '--dtb', str(work / 'dtb'),
                   '--header_version', '2', '--pagesize', str(page), '--base', '0',
                   '--kernel_offset', hex(kernel_addr), '--ramdisk_offset', hex(ramdisk_addr),
                   '--second_offset', hex(second_addr), '--tags_offset', hex(tags_addr),
                   '--dtb_offset', hex(dtb_addr), '--cmdline', cmdline, '--board', board,
                   '--output', str(work / 'boot.img')]
        if os_version:
            command += ['--os_version', release_text, '--os_patch_level', patch_text]
        subprocess.run(command, check=True)
        outer = (work / 'boot.img').read_bytes()
    report = {
        'u_boot_sha256': sha256(image),
        'outer_bytes': len(outer), 'outer_sha256': sha256(outer),
        'android_bytes': payload_end, 'android_sha256': sha256(stock[:payload_end]),
        'android_offset': args.android_offset,
        'stock_header_version': version, 'page_size': page,
    }
    dual = None
    if args.dualboot_output:
        if (args.android_offset < len(outer) or args.android_offset % page or
                args.partition_size < args.android_offset + payload_end):
            parser.error('Outer image and Android payload overlap or exceed the partition file')
        dual = bytearray(args.partition_size)
        dual[:len(outer)] = outer
        dual[args.android_offset:args.android_offset + payload_end] = stock[:payload_end]
        assert sha256(dual[args.android_offset:args.android_offset + payload_end]) == report['android_sha256']
        report.update(partition_bytes=len(dual), partition_sha256=sha256(dual))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(outer)
    if dual is not None:
        args.dualboot_output.parent.mkdir(parents=True, exist_ok=True)
        args.dualboot_output.write_bytes(dual)
    outputs[1].write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
