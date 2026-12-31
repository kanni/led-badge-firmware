#!/bin/sh
# Builds and runs the host tests, all at the same time. Needs gcc.
cd "$(dirname "$0")/.."
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
CC="gcc -Wall -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
LIFE="src/core/genome.c src/core/breed.c src/core/world.c src/core/pet.c src/core/scene.c"
SCAN="-DSCAN_STATES=16 -Wno-unused-function -Itest/stubs_led"

fail=0
job() { # name, command
	name=$1; shift
	( sh -c "$*" > "$T/$name.log" 2>&1; echo $? > "$T/$name.status" ) &
}
job core    "$CC -DFINGERPRINT=0x6ed46c3b -o $T/core test/test_core.c $LIFE && $T/core"
job any     "$CC -DFINGERPRINT=0 -o $T/any test/test_core.c $LIFE && $T/any any"
job mate    "$CC -o $T/mate test/test_mate.c $LIFE && $T/mate"
job saved   "$CC -Itest/stubs -o $T/saved test/test_saved.c src/saved.c $LIFE && $T/saved"
job console "$CC -Itest/stubs -o $T/console test/badge_host.c src/console.c src/saved.c $LIFE && $T/console"
job scan    "$CC $SCAN -DLED_T_PB6 -o $T/scan test/test_scan.c test/ref/leddrv.c src/scan.c && $T/scan"
# The Micro USB board: pin T on PB23, as the FOSSASIA driver has it by default
job scan_mu "$CC $SCAN -DBOARD_MICRO_USB -o $T/scan_mu test/test_scan.c test/ref/leddrv.c src/scan.c && $T/scan_mu"
wait
for s in "$T"/*.status; do
	cat "${s%.status}.log"
	[ "$(cat "$s")" = 0 ] || { echo "FAILED: $(basename "${s%.status}")"; fail=1; }
done
exit $fail
