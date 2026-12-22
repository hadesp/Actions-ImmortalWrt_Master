#!/usr/bin/env python3
"""Exercise the actual early selector with a simulated GPIO/MDIO interface."""
import json
import subprocess
import tempfile
from pathlib import Path

here = Path(__file__).resolve().parent
models = json.loads((here / 'models.json').read_text())
with tempfile.TemporaryDirectory(prefix='tyfza1-selector-') as temp:
    temp = Path(temp)
    for index, (profile, model) in enumerate(models.items()):
        source = temp / (profile + '.dts')
        source.write_text(f'''/dts-v1/;
/ {{
  #address-cells = <2>; #size-cells = <2>;
  compatible = "{model['board']}", "realtek,rtl9617c";
  chosen {{
    bootargs = "board-default-{index}";
    rootdisk = <{0x100 + index}>;
  }};
  memory@0 {{device_type="memory"; reg=<0 0 0 0x20000000>;}};
}};
''')
        subprocess.run(['dtc', '-q', '-I', 'dts', '-O', 'dtb', '-o', str(temp / ('image-' + model['dts'] + '.dtb')), str(source)], check=True)
    bootstrap = temp / 'bootstrap.dtb'
    subprocess.run(['python3', str(here / 'make-bootstrap.py'), '--kdir', str(temp), '--output', str(bootstrap)], check=True)
    program = temp / 'selector-test'
    subprocess.run(['cc', '-std=gnu11', '-Wall', '-Wextra', '-Werror', '-O2',
                    str(here / 'host-test.c'), '-lfdt', '-o', str(program)], check=True)
    subprocess.run([str(program), str(bootstrap)], check=True)
