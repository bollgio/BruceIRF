#!/usr/bin/env python3
"""Generate C++ PROGMEM arrays from Flipper .ir files."""
import os, sys, textwrap

ASSETS_DIR = os.path.join(os.path.dirname(__file__), '..', 'sd_card_data', 'UniversalIR', 'assets')
OUT_CPP = os.path.join(os.path.dirname(__file__), '..', 'src', 'modules', 'ir', 'ir_embedded.cpp')
OUT_H   = os.path.join(os.path.dirname(__file__), '..', 'src', 'modules', 'ir', 'ir_embedded.h')

FILES = ['tv.ir', 'ac.ir', 'audio.ir', 'fans.ir', 'leds.ir', 'projectors.ir']

def escape_c(data: bytes) -> str:
    """Escape binary data into a C string literal body."""
    out = []
    for b in data:
        c = chr(b)
        if c == '\\':
            out.append('\\\\')
        elif c == '"':
            out.append('\\"')
        elif c == '\n':
            out.append('\\n')
        elif c == '\r':
            out.append('\\r')
        elif c == '\t':
            out.append('\\t')
        elif 32 <= b < 127:
            out.append(c)
        else:
            out.append(f'\\x{b:02x}')
    return ''.join(out)

def generate_header():
    return textwrap.dedent("""\
        #pragma once
        #include <pgmspace.h>
        #include <FS.h>
        #include <Arduino.h>

        struct EmbeddedIRFile {
            const char *filename;
            const char *data;
            size_t length;
        };

        const EmbeddedIRFile* embedded_ir_lookup(const char *filename);
        void embedded_ir_write_all(FS &fs, const String &dir_path);
    """)

def generate_source(files_data):
    lines = []
    lines.append('#include "ir_embedded.h"\n')

    var_names = []
    for fname, content in files_data:
        var = fname.replace('.', '_')  # tv_ir, ac_ir, etc.
        var_names.append((var, fname, len(content)))
        escaped = escape_c(content)
        # Split into ~72-char chunks, never breaking escape sequences
        chunks = []
        i = 0
        while i < len(escaped):
            end = min(i + 72, len(escaped))
            # Don't break a \X escape sequence
            if end < len(escaped) and escaped[end - 1] == '\\':
                end -= 1  # Pull back so the escape stays on this line
            if end <= i:
                end = i + 1  # Safety: at least 1 char
            chunks.append(escaped[i:end])
            i = end
        lines.append(f'// {fname} ({len(content)} bytes)')
        lines.append(f'static const char {var}[] PROGMEM =')
        lines.append('{')
        for chunk in chunks:
            lines.append(f'    "{chunk}"')
        lines.append('};\n')

    # Lookup table
    lines.append('static const EmbeddedIRFile embedded_ir_files[] = {')
    for var, fname, length in var_names:
        lines.append(f'    {{"{fname}", {var}, sizeof({var}) - 1}},')
    lines.append('};\n')

    lines.append(f'static const size_t EMBEDDED_IR_COUNT = sizeof(embedded_ir_files) / sizeof(embedded_ir_files[0]);\n')

    # Lookup function
    lines.append(textwrap.dedent("""\
        const EmbeddedIRFile* embedded_ir_lookup(const char *filename) {
            for (size_t i = 0; i < EMBEDDED_IR_COUNT; i++) {
                if (strcmp(filename, embedded_ir_files[i].filename) == 0) {
                    return &embedded_ir_files[i];
                }
            }
            return nullptr;
        }
    """))

    # Write function
    lines.append(textwrap.dedent("""\
        void embedded_ir_write_all(FS &fs, const String &dir_path) {
            for (size_t i = 0; i < EMBEDDED_IR_COUNT; i++) {
                const EmbeddedIRFile &f = embedded_ir_files[i];
                String path = dir_path;
                if (!path.endsWith("/")) path += "/";
                path += f.filename;

                if (fs.exists(path)) continue;

                File file = fs.open(path, FILE_WRITE);
                if (!file) continue;
                file.write((const uint8_t *)f.data, f.length);
                file.close();
            }
        }
    """))

    return '\n'.join(lines)

def main():
    files_data = []
    for fname in FILES:
        fpath = os.path.join(ASSETS_DIR, fname)
        if not os.path.exists(fpath):
            print(f'ERROR: {fpath} not found', file=sys.stderr)
            sys.exit(1)
        with open(fpath, 'rb') as f:
            files_data.append((fname, f.read()))
        print(f'  {fname}: {len(files_data[-1][1])} bytes')

    with open(OUT_H, 'w') as f:
        f.write(generate_header())
    print(f'Wrote {OUT_H}')

    with open(OUT_CPP, 'w') as f:
        f.write(generate_source(files_data))
    print(f'Wrote {OUT_CPP}')

if __name__ == '__main__':
    main()
