#!/usr/bin/env python3
"""Apply checked RTL9617C-only dependency adjustments and record revisions."""
import json
import re
import subprocess
from pathlib import Path

root = Path.cwd()
fttr = root / 'feeds/rtl9617c/openwrt-fttr/fttr/Makefile'
text = fttr.read_text()
text, count = re.subn(r'\+dnsmasq(?![\w-])', '+dnsmasq-full', text)
if count != 1:
    raise SystemExit(f'Unexpected FTTR dnsmasq dependency: {count} matches')
# These other platforms' kernel dependencies feed back into FTTR's own choice
# through OpenWrt's generated Kconfig. This build exclusively targets RTL9617C.
text, count = re.subn(
    r'\s+\+FTTR_PLATFORM_(?:H3C_HM2004_DU|FIBERHOME_AN4475_G2):[^\s]+', '', text)
if count != 3:
    raise SystemExit(f'Unexpected foreign FTTR platform dependencies: {count}')
text, count = re.subn(r'\+FTTR_PLATFORM_TIANYI_TYFZA1:', '+', text)
if count != 2:
    raise SystemExit(f'Unexpected TYFZA1 FTTR dependencies: {count}')
fttr.write_text(text)

image = (root / 'target/linux/rtl9617c/image/Makefile').read_text()
for profile in json.loads(Path(__file__).with_name('models.json').read_text()):
    if f'define Device/{profile}\n' not in image:
        raise SystemExit(f'Missing device profile: {profile}')

revisions = {'source': subprocess.check_output(['git', 'rev-parse', 'HEAD'], text=True).strip()}
for name in ('packages', 'luci', 'routing', 'telephony', 'rtl9617c', 'rtl9617c_toys'):
    revisions[name] = subprocess.check_output(
        ['git', '-C', str(root / 'feeds' / name), 'rev-parse', 'HEAD'], text=True).strip()
revisions['rtl9617c_submodules'] = subprocess.check_output(
    ['git', '-C', str(root / 'feeds/rtl9617c'), 'submodule', 'status', '--recursive'], text=True)
revisions['local_adjustment'] = [
    'FTTR: +dnsmasq -> +dnsmasq-full; DHCPv6/RA handled by odhcpd-ipv6only',
    'FTTR: use unconditional TYFZA1 dependencies and omit other-platform dependencies on this RTL9617C-only build',
    'Legacy QoS v1 omitted from generated Kconfig to avoid reciprocal conflicts',
    'Unneeded video feed omitted: incompatible Qt Kconfig definitions',
    'Select audio-support and kmod-sound-core explicitly for built-in FXS',
]
(root / 'source-revisions.json').write_text(json.dumps(revisions, indent=2) + '\n')
print(json.dumps(revisions, indent=2))
