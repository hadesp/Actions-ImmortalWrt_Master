#!/usr/bin/env python3
"""Check the actual image manifest and its sysupgrade board metadata."""
import json
import subprocess
import sys
from pathlib import Path

profile, package_file = sys.argv[1:3]
out = Path('bin/targets/rtl9617c/generic')
base = f'immortalwrt-rtl9617c-generic-{profile}'
image = out / f'{base}-squashfs-sysupgrade.itb'
recovery = out / f'{base}-initramfs-recovery.itb'
manifest = out / f'{base}.manifest'
for path in (image, recovery, manifest):
    if not path.is_file() or not path.stat().st_size:
        raise SystemExit(f'Missing firmware output: {path}')
installed = {line.split()[0] for line in manifest.read_text().splitlines() if line.strip()}
missing = sorted(set(Path(package_file).read_text().split()) - installed)
forbidden = sorted(installed.intersection({'dnsmasq', 'odhcpd', 'tc-tiny',
    'luci-app-rtl9617c-qos', 'tyfza1-fttr-olt', 'rtl9617c-fxs-v90d', 'rtl9617c-fxs-sip'}))
if missing or forbidden:
    raise SystemExit(f'Invalid image packages: missing={missing}, conflicting={forbidden}')
metadata_path = out / 'sysupgrade-metadata.json'
subprocess.run(['staging_dir/host/bin/fwtool', '-i', str(metadata_path), str(image)], check=True)
metadata = json.loads(metadata_path.read_text())
models = json.loads(Path(__file__).with_name('models.json').read_text())
expected = models[profile]['board']
if metadata.get('supported_devices') != [expected]:
    raise SystemExit(f'Wrong sysupgrade board ID: {metadata.get("supported_devices")}')
report = {'profile': profile, 'supported_devices': metadata['supported_devices'],
          'required_packages': len(Path(package_file).read_text().split()), 'package_check': 'passed'}
(out / 'firmware-verification.json').write_text(json.dumps(report, indent=2) + '\n')
print(json.dumps(report, indent=2))
