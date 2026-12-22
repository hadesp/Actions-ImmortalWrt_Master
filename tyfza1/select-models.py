#!/usr/bin/env python3
"""One model table for all four TYFZA1 variants; default to both 2.5G models."""
import json
import os
from pathlib import Path

models = json.loads(Path(__file__).with_name('models.json').read_text())
selection = os.environ.get('MODEL_SELECTION', '2p5g-both')
if selection == '2p5g-both':
    selected = [p for p in models if '_2p5g' in p]
elif selection == 'all-four':
    selected = list(models)
elif selection in models:
    selected = [selection]
else:
    raise SystemExit(f'Unknown model selection: {selection}')
matrix = {'include': [{'profile': p, **models[p]} for p in selected]}
out = Path('preflight')
out.mkdir(exist_ok=True)
(out / 'matrix.json').write_text(json.dumps(matrix, indent=2) + '\n')
if 'GITHUB_OUTPUT' in os.environ:
    with open(os.environ['GITHUB_OUTPUT'], 'a') as stream:
        stream.write('matrix=' + json.dumps(matrix, separators=(',', ':')) + '\n')
print(json.dumps(matrix, indent=2))
