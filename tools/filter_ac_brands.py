#!/usr/bin/env python3
"""Filter ac.ir to keep only the most popular AC brands worldwide."""
import os

INPATH = os.path.join(os.path.dirname(__file__), '..', 'sd_card_data', 'UniversalIR', 'assets', 'ac.ir')
OUTPATH = os.path.join(os.path.dirname(__file__), '..', 'sd_card_data', 'UniversalIR', 'assets', 'ac_filtered.ir')

KEEP_BRANDS = [
    'daikin', 'mitsubishi', 'panasonic', 'lg ', 'samsung', 'fujitsu', 'toshiba',
    'hitachi', 'carrier', 'midea', 'gree', 'haier', 'hisense', 'sharp',
    'electrolux', 'ariston', 'olimpia splendid', 'royal clima',
    'friedrich', 'york', 'lennox', 'maytag', 'ge ', 'emerson',
    'tcl', 'xiaomi', 'daichi', 'aux', 'chigo', 'dyson', 'delonghi',
    'fujidenzo',
]

def filter_ac():
    with open(INPATH, 'r') as f:
        content = f.read()

    # Split by '#' separator lines (the ones that are just '#' alone)
    # Each chunk between '#' separators is either a comment block or a signal block
    sections = content.split('\n#\n')

    output = ['Filetype: IR library file\nVersion: 1\n']
    kept_brands = set()
    current_brand = None

    for section in sections:
        lines = section.strip().split('\n')
        if not lines:
            continue

        first_line = lines[0].strip()

        # Skip file header
        if first_line.startswith('Filetype:') or first_line.startswith('Version:'):
            continue

        # Comment block with brand info
        if first_line.startswith('#'):
            brand_text = first_line.lower()
            matched = False
            for b in KEEP_BRANDS:
                if b in brand_text:
                    current_brand = b
                    matched = True
                    break
            if not matched:
                current_brand = None
            continue

        # Signal block (name, type, protocol, address, command, data, etc.)
        if current_brand is not None:
            output.append('#\n')
            for line in lines:
                output.append(line + '\n')
            kept_brands.add(current_brand)

    with open(OUTPATH, 'w') as f:
        f.writelines(output)

    orig_size = os.path.getsize(INPATH)
    new_size = os.path.getsize(OUTPATH)
    print(f'Original: {orig_size} bytes ({orig_size//1024} KB)')
    print(f'Filtered: {new_size} bytes ({new_size//1024} KB)')
    print(f'Saved: {orig_size - new_size} bytes ({(orig_size-new_size)*100//orig_size}%)')
    print(f'\nKept brands ({len(kept_brands)}):')
    for b in sorted(kept_brands):
        print(f'  - {b}')

if __name__ == '__main__':
    filter_ac()
