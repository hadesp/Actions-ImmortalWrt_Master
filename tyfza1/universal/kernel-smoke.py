#!/usr/bin/env python3
"""Cross-compile the early hook with the pinned real ARM64 kernel headers."""
import hashlib
import json
import os
import re
import shutil
import subprocess
from pathlib import Path

here = Path(__file__).resolve().parent
root = Path.cwd()
details = (root / 'target/linux/generic/kernel-6.18').read_text()
minor = re.search(r'^LINUX_VERSION-6\.18\s*[:?+]?=\s*(\.[0-9.]+)', details, re.M)
if not minor:
    raise SystemExit('Cannot determine the pinned kernel version')
version = '6.18' + minor[1]
if version != '6.18.64':
    raise SystemExit(f'Kernel hook has not been reviewed for {version}')
hash_line = re.search(r'^LINUX_KERNEL_HASH-' + re.escape(version) + r'\s*[:?+]?=\s*([0-9a-f]{64})', details, re.M)
if not hash_line:
    raise SystemExit('Missing pinned kernel download hash')
archive = root / 'dl' / f'linux-{version}.tar.xz'
archive.parent.mkdir(exist_ok=True)
if not archive.exists():
    subprocess.run(['curl', '-fL', '--retry', '3', '--connect-timeout', '20',
                    f'https://cdn.kernel.org/pub/linux/kernel/v6.x/linux-{version}.tar.xz',
                    '-o', str(archive)], check=True)
if hashlib.file_digest(archive.open('rb'), 'sha256').hexdigest() != hash_line[1]:
    raise SystemExit('Kernel archive does not match the source tree hash')
smoke = Path('/workdir/kernel-object-smoke')
if smoke.exists():
    raise SystemExit('Smoke directory already exists; refusing to reuse an unknown kernel tree')
smoke.mkdir()
subprocess.run(['tar', '-xJf', str(archive), '-C', str(smoke), '--strip-components=1'], check=True)
subprocess.run(['patch', '-d', str(smoke), '-p1', '--dry-run', '-i', str(here / 'kernel.patch')], check=True)
subprocess.run(['patch', '-d', str(smoke), '-p1', '-i', str(here / 'kernel.patch')], check=True)
shutil.copyfile(here / 'tyfza1_universal.c', smoke / 'arch/arm64/kernel/tyfza1_universal.c')
command = ['make', '-C', str(smoke), 'ARCH=arm64', 'CROSS_COMPILE=aarch64-linux-gnu-']
subprocess.run(command + ['defconfig'], check=True)
subprocess.run(command + ['-j2', 'prepare'], check=True)
subprocess.run(command + ['-j2', 'KCFLAGS=-DCONFIG_ARCH_REALTEK_TAURUS=1',
                          'arch/arm64/kernel/tyfza1_universal.o', 'arch/arm64/kernel/setup.o'], check=True)
report = {'kernel': version, 'architecture': 'arm64', 'result': 'passed',
          'objects': ['arch/arm64/kernel/tyfza1_universal.o', 'arch/arm64/kernel/setup.o']}
out = Path(os.environ['GITHUB_WORKSPACE']) / 'preflight/kernel-object-smoke.json'
out.write_text(json.dumps(report, indent=2) + '\n')
print(json.dumps(report, indent=2))
