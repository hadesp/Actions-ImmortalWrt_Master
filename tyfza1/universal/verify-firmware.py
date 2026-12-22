#!/usr/bin/env python3
"""Verify the single universal FIT and all four embedded original DTBs."""
import hashlib
import json
import subprocess
import sys
from pathlib import Path

package_file = Path(sys.argv[2])
here = Path(__file__).resolve().parent
models = json.loads((here / 'models.json').read_text())
out = Path('bin/targets/rtl9617c/generic')
base = 'immortalwrt-rtl9617c-generic-tianyi_tyfza1_universal'
image = out / (base + '-squashfs-sysupgrade.itb')
recovery = out / (base + '-initramfs-recovery.itb')
manifest = out / (base + '.manifest')
for path in (image, recovery, manifest):
    if not path.is_file() or not path.stat().st_size:
        raise SystemExit(f'Missing universal output: {path}')
installed = {line.split()[0] for line in manifest.read_text().splitlines() if line.strip()}
missing = sorted(set(package_file.read_text().split()) - installed)
forbidden = sorted(installed.intersection({'dnsmasq', 'odhcpd', 'tc-tiny',
    'luci-app-rtl9617c-qos', 'tyfza1-fttr-olt', 'rtl9617c-fxs-v90d', 'rtl9617c-fxs-sip'}))
if missing or forbidden:
    raise SystemExit(f'Invalid universal packages: missing={missing}, conflicting={forbidden}')
metadata_path = out / 'sysupgrade-metadata.json'
subprocess.run(['staging_dir/host/bin/fwtool', '-i', str(metadata_path), str(image)], check=True)
metadata = json.loads(metadata_path.read_text())
expected = {m['board'] for m in models.values()}
if set(metadata.get('supported_devices', [])) != expected:
    raise SystemExit('Universal metadata does not cover exactly the four requested boards')

dtb = out / 'universal-bootstrap.dtb'
subprocess.run(['staging_dir/host/bin/dumpimage', '-T', 'flat_dt', '-p', '1', '-o', str(dtb), str(image)], check=True)
compatible = subprocess.check_output(['fdtget', '-t', 's', str(dtb), '/', 'compatible'], text=True).split()
if compatible[0] != 'tianyi,tyfza1-universal':
    raise SystemExit('Universal FIT did not use the bootstrap device tree')
def verify_leds(profile, blob):
    def prop(node, name, kind='u'):
        return subprocess.check_output(['fdtget', '-t', kind, str(blob), node, name], text=True).strip()
    asic = profile.endswith('_asic')
    # Tuples specify label, absolute GPIO and active-low flag.
    lamps = {'power': ('LED_PWR_G', 11, 0) if asic else ('LED_PWR_G', 70, 1),
             'phone': ('LED_FXS', 12, 0) if asic else ('LED_FXS', 139, 1),
             'pon': ('LED_PON', 9, 1), 'los': ('LED_LOS', 10, 1)}
    pins = [0, 1, 3, 4] if asic else [11, 12, 3, 4]
    for i, pin in enumerate(pins):
        lamps[f'lan{i+1}'] = (f'LED_EPHY{3-i if asic else i}', pin, int(asic or i >= 2))
    for name, (label, pin, polarity) in lamps.items():
        path = '/leds/' + name
        bank = int(prop('/soc/gpio@4f43292c0/bank@' + str(pin // 32), 'phandle'))
        if prop(path, 'label', 's') != label or list(map(int, prop(path, 'gpios').split())) != [bank, pin % 32, polarity]:
            raise SystemExit(f'Incorrect LED mapping for {profile} {name}')
    return lamps

embedded = {}
for profile, model in models.items():
    data = subprocess.check_output(['fdtget', '-t', 'bx', str(dtb), '/tyfza1-variants/' + profile, 'data'], text=True)
    payload = bytes(int(byte, 16) for byte in data.split())
    candidates = list(Path('build_dir').glob('target-*/linux-rtl9617c_generic/image-' + model['dts'] + '.dtb'))
    if len(candidates) != 1 or payload != candidates[0].read_bytes():
        raise SystemExit(f'Embedded DTS differs from the original compiled board tree: {profile}')
    embedded[profile] = {'board': model['board'], 'size': len(payload), 'sha256': hashlib.sha256(payload).hexdigest(),
                         'leds': verify_leds(profile, candidates[0])}
report = {'profile': 'tianyi_tyfza1_universal', 'experimental': True, 'hardware_tested': False,
          'required_packages': len(package_file.read_text().split()), 'package_check': 'passed',
          'supported_devices': sorted(expected), 'embedded_original_dtbs': embedded,
          'boot_selection': 'UMM1001M double read at PHY 15, GPIO113:111 fallback and external RTL8221B PHY, before device initialization'}
(out / 'firmware-verification.json').write_text(json.dumps(report, indent=2) + '\n')
print(json.dumps(report, indent=2))
