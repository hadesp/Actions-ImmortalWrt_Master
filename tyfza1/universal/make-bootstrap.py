#!/usr/bin/env python3
"""Embed the four complete, unmodified board DTBs in a bootstrap DTB."""
import argparse
import json
import os
import subprocess
import tempfile
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument('--kdir', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
parser.add_argument('--models', type=Path, default=Path(__file__).with_name('models.json'))
args = parser.parse_args()
models = json.loads(args.models.read_text())
blobs = {p: args.kdir / ('image-' + m['dts'] + '.dtb') for p, m in models.items()}
for p, blob in blobs.items():
    compatible = subprocess.check_output(['fdtget', '-t', 's', str(blob), '/', 'compatible'], text=True).split()
    if compatible[0] != models[p]['board']:
        raise SystemExit(f'Wrong embedded board tree: {p}: {compatible}')
base = blobs['tianyi_tyfza1_2p5g_asic']
# U-Boot uses the bootstrap's memory/chosen nodes before Linux runs; all four
# boards must agree on their initial memory map. The final tree is chosen early.
reference = subprocess.check_output(['fdtget', '-t', 'x', str(base), '/memory@0', 'reg'])
for blob in blobs.values():
    memory = subprocess.check_output(['fdtget', '-t', 'x', str(blob), '/memory@0', 'reg'])
    if memory != reference:
        raise SystemExit('Board memory layouts differ; refusing a shared bootstrap')
with tempfile.TemporaryDirectory(prefix='tyfza1-dtb-', dir=args.kdir) as temp:
    temp = Path(temp)
    base_dts = subprocess.check_output(['dtc', '-q', '-I', 'dtb', '-O', 'dts', str(base)], text=True)
    additions = ['/ {', '  model = "Tianyi TYFZA1 Universal (early board selection)";',
                 '  compatible = "tianyi,tyfza1-universal", "realtek,rtl9617c";', '  tyfza1-variants {']
    for p, blob in blobs.items():
        additions += [f'    {p} {{', f'      data = /incbin/("{blob.resolve().as_posix()}");', '    };']
    additions += ['  };', '};']
    source = temp / 'bootstrap.dts'
    source.write_text(base_dts + '\n' + '\n'.join(additions) + '\n')
    output = temp / 'bootstrap.dtb'
    subprocess.run(['dtc', '-q', '-I', 'dts', '-O', 'dtb', '-o', str(output), str(source)], check=True)
    if output.stat().st_size >= 256 * 1024:
        raise SystemExit('Bootstrap DTB exceeds the reviewed early boot capacity')
    os.replace(output, args.output)
print(f'Embedded {len(blobs)} board trees into {args.output}')
