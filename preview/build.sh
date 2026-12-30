#!/bin/sh
# Builds the preview for the browser, one file: preview/badge-pets.html.
# Needs clang and wasm-ld.
set -e
cd "$(dirname "$0")"
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
mkdir "$T/inc"
cat > "$T/inc/string.h" <<'H'
#include <stddef.h>
void *memcpy(void *, const void *, size_t);
void *memset(void *, int, size_t);
void *memmove(void *, const void *, size_t);
int memcmp(const void *, const void *, size_t);
unsigned long strlen(const char *);
H
clang --target=wasm32 -Os -Wall -ffreestanding -nostdlib -fno-builtin \
	-I"$T/inc" -Wl,--no-entry -Wl,--strip-all -Wl,-z,stack-size=16384 \
	-o "$T/pets.wasm" wasm.c ../src/core/*.c
python3 - "$T/pets.wasm" <<'P'
import base64, sys
page = open('page.html', encoding='utf-8').read()
code = base64.b64encode(open(sys.argv[1], 'rb').read()).decode()
assert page.count('@WASM@') == 1
open('badge-pets.html', 'w', encoding='utf-8').write(page.replace('@WASM@', code))
print('wasm', len(code) * 3 // 4, 'bytes')
P
