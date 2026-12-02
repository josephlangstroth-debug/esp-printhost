# SPDX-License-Identifier: GPL-3.0-only
"""Writes the macros_raw shape of a real chain: export_chain_macros.py <chain dir> <out json> [main]  (main defaults to printer.cfg).

Uses host/tools/ratos_oracle/runtime_oracle.macros_raw_dict (the function that made host/test/ratos/golden/macros_raw.json) over the
chain's main file read in place, so the include paths are the chain's own. Run it with the oracle venv:
host/tools/ratos_oracle/.venv/bin/python -I -X utf8 export_chain_macros.py <chain dir> <out json> [main]"""
import os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), 'ratos_oracle'))
import runtime_oracle


def export(chain_dir, main='printer.cfg'):
    return runtime_oracle.macros_raw_text(runtime_oracle.macros_raw_dict(os.path.join(chain_dir, main)))


if __name__ == '__main__':
    a = sys.argv[1:]
    if len(a) not in (2, 3):
        sys.exit(__doc__)
    text = export(a[0], a[2] if len(a) == 3 else 'printer.cfg')
    with open(a[1], 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)
