#!/usr/bin/env python3
"""Reject dropped requirements, conflicting packages, and the wrong board."""
import json
import re
import sys
from pathlib import Path

config_path, package_path, profile = map(Path, sys.argv[1:4])
profile = str(profile)
allowed = json.loads(Path(__file__).with_name('models.json').read_text())
if profile not in allowed:
    raise SystemExit(f'Unsupported profile: {profile}')
config = dict(re.findall(r'^(CONFIG_[^=\n]+)=(.*)$', config_path.read_text(), re.M))
required = package_path.read_text().split()
failures = [f'Missing package: {p}' for p in required if config.get(f'CONFIG_PACKAGE_{p}') != 'y']
for symbol in ('CONFIG_TARGET_rtl9617c', 'CONFIG_TARGET_rtl9617c_generic',
               'CONFIG_TARGET_MULTI_PROFILE', 'CONFIG_TARGET_PER_DEVICE_ROOTFS',
               'CONFIG_LUCI_LANG_zh_Hans', 'CONFIG_FTTR_PLATFORM_TIANYI_TYFZA1',
               'CONFIG_PACKAGE_dnsmasq_full_nftset'):
    if config.get(symbol) != 'y':
        failures.append(f'Required option dropped: {symbol}')
selected = [k for k, v in config.items() if k.startswith('CONFIG_TARGET_DEVICE_') and '_DEVICE_' in k and v == 'y']
expected = f'CONFIG_TARGET_DEVICE_rtl9617c_generic_DEVICE_{profile}'
if selected != [expected]:
    failures.append(f'Wrong target selection: {selected}, expected {expected}')
for package in ('dnsmasq', 'odhcpd', 'tc-tiny', 'luci-app-rtl9617c-qos',
                'tyfza1-fttr-olt', 'rtl9617c-fxs-v90d', 'rtl9617c-fxs-sip'):
    if config.get(f'CONFIG_PACKAGE_{package}') in ('y', 'm'):
        failures.append(f'Conflicting package selected: {package}')
if config.get('CONFIG_PACKAGE_dnsmasq_full_dhcpv6') == 'y':
    failures.append('dnsmasq DHCPv6 would overlap odhcpd-ipv6only')

metadata = Path('tmp/.packageinfo')
if not metadata.is_file():
    raise SystemExit('Missing generated package metadata')
enabled = {k.removeprefix('CONFIG_PACKAGE_') for k, v in config.items() if k.startswith('CONFIG_PACKAGE_') and v == 'y'}
for block in re.split(r'(?=^Package: )', metadata.read_text(errors='replace'), flags=re.M):
    name = re.search(r'^Package: (\S+)', block, re.M)
    conflicts = re.search(r'^Conflicts: (.*)', block, re.M)
    if name and conflicts and name[1] in enabled:
        for other in conflicts[1].split():
            if other in enabled:
                failures.append(f'Declared conflict: {name[1]} / {other}')
report = {'profile': profile, 'required_package_count': len(required), 'errors': failures}
Path(str(config_path) + '.checks.json').write_text(json.dumps(report, indent=2) + '\n')
print(json.dumps(report, indent=2))
if failures:
    raise SystemExit(1)
