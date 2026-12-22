#!/usr/bin/env python3
"""Apply the one dependency adjustment needed by FTTR and OpenClash."""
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
fttr.write_text(text)

image = (root / 'target/linux/rtl9617c/image/Makefile').read_text()
for profile in json.loads(Path(__file__).with_name('models.json').read_text()):
    if f'define Device/{profile}\n' not in image:
        raise SystemExit(f'Missing device profile: {profile}')

revisions = {'source': subprocess.check_output(['git', 'rev-parse', 'HEAD'], text=True).strip()}
for name in ('packages', 'luci', 'routing', 'telephony', 'video', 'rtl9617c', 'rtl9617c_toys'):
    revisions[name] = subprocess.check_output(
        ['git', '-C', str(root / 'feeds' / name), 'rev-parse', 'HEAD'], text=True).strip()
revisions['rtl9617c_submodules'] = subprocess.check_output(
    ['git', '-C', str(root / 'feeds/rtl9617c'), 'submodule', 'status', '--recursive'], text=True)
revisions['local_adjustment'] = 'FTTR: +dnsmasq -> +dnsmasq-full; dnsmasq DHCPv6 disabled, odhcpd-ipv6only selected'
(root / 'source-revisions.json').write_text(json.dumps(revisions, indent=2) + '\n')
print(json.dumps(revisions, indent=2))
