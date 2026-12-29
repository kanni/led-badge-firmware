#!/bin/sh
# Builds and runs the host test. Needs gcc.
set -e
cd "$(dirname "$0")/.."
gcc -Wall -g -fsanitize=address,undefined -Itest/stubs -o "${TMPDIR:-/tmp}/test_store" \
	test/test_store.c src/store.c src/legacy.c src/player.c
"${TMPDIR:-/tmp}/test_store"
