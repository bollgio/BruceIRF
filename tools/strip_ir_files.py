#!/usr/bin/env python3
"""Strip non-essential data from Flipper .ir files to minimize embedded size.
Keeps only: name, protocol, address, command (parsed) or name, frequency, data (raw).
"""
import os, sys

ASSETS_DIR = os.path.join(os.path.dirname(__file__), '..', 'sd_card_data', 'UniversalIR', 'assets')
OUT_DIR = os.path.join(os.path.dirname(__file__), '..', 'sd_card_data', 'UniversalIR', 'assets_stripped')

FILES = ['tv.ir', 'ac.ir', 'audio.ir', 'fans.ir', 'leds.ir', 'projectors.ir']

def strip_ir(inpath, outpath):
    with open(inpath, 'r') as f:
        lines = f.readlines()

    out = []
    skip_next_blank = False
    for line in lines:
        stripped = line.strip()
        # Skip headers, comments, blank lines
        if stripped.startswith('Filetype:') or stripped.startswith('Version:'):
            continue
        if stripped == '#' or stripped == '':
            continue
        if stripped.startswith('# '):
            continue
        # Skip type: (inferred from protocol or data)
        if stripped.lower().startswith('type:'):
            continue
        # Skip duty_cycle when it's the default
        if stripped.lower().startswith('duty_cycle:'):
            val = stripped.split(':')[1].strip()
            if val in ('0.33', '0.330000', '0.5'):
                continue
        # Keep everything else: name, protocol, address, command, frequency, data
        out.append(line)

    os.makedirs(os.path.dirname(outpath), exist_ok=True)
    with open(outpath, 'w') as f:
        f.writelines(out)
    return len(''.join(out).encode())

def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    total_orig = 0
    total_stripped = 0
    for fname in FILES:
        inpath = os.path.join(ASSETS_DIR, fname)
        outpath = os.path.join(OUT_DIR, fname)
        orig = os.path.getsize(inpath)
        stripped = strip_ir(inpath, outpath)
        total_orig += orig
        total_stripped += stripped
        saved = orig - stripped
        print(f'{fname}: {orig} -> {stripped} (saved {saved} = {saved*100//orig}%)')
    print(f'\nTotal: {total_orig} -> {total_stripped} (saved {total_orig - total_stripped} = {(total_orig-total_stripped)*100//total_orig}%)')

if __name__ == '__main__':
    main()
