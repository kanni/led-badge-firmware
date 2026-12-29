#!/bin/sh
# Builds and runs the host tests. Needs gcc.
set -e
cd "$(dirname "$0")/.."
T="${TMPDIR:-/tmp}"
CC="gcc -Wall -g -fsanitize=address,undefined"

$CC -Itest/stubs -o "$T/test_store" test/test_store.c test/fake_flash.c \
	src/store.c src/legacy.c src/player.c src/clips.c
"$T/test_store"

$CC -Itest/stubs -o "$T/test_clips" test/test_clips.c test/fake_flash.c \
	src/store.c src/player.c src/clips.c
"$T/test_clips"

$CC -Wno-unused-function -DLED_T_PB6 -Itest/stubs_led -o "$T/test_scan" \
	test/test_scan.c test/ref/leddrv.c src/scan.c
"$T/test_scan"

# The Micro USB board: pin T on PB23, as the FOSSASIA driver has it by default
$CC -Wno-unused-function -DBOARD_MICRO_USB -Itest/stubs_led -o "$T/test_scan_musb" \
	test/test_scan.c test/ref/leddrv.c src/scan.c
"$T/test_scan_musb"
