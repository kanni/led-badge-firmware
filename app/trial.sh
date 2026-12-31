#!/bin/sh
# Tries out the app on a Mac against a badge on a computer.
#   app/trial.sh mac APP DIR   the Mac app, leaves pictures in DIR
#   app/trial.sh ios APP DIR   the same in an iPhone simulator
set -e
cd "$(dirname "$0")/.."
kind=$1 app=$2 dir=$3
mkdir -p "$dir"
dir=$(cd "$dir" && pwd)
cc -O1 -Itest/stubs -o "$dir/badge" test/badge_host.c src/console.c src/saved.c \
	src/core/genome.c src/core/breed.c src/core/world.c src/core/pet.c src/core/scene.c
"$dir/badge" serve > "$dir/pty" &
badge=$!
trap 'kill $badge' EXIT
sleep 2
pty=$(cat "$dir/pty")
if [ "$kind" = mac ]; then
	"$app/Contents/MacOS/BadgePets" --pty "$pty" --trial "$dir" > "$dir/log" 2>&1 &
	pid=$!
	( sleep 100; kill $pid 2>/dev/null ) &
	wait $pid && ok=1 || ok=0
	cat "$dir/log"
	[ $ok = 1 ] && grep -q "app: ok" "$dir/log"
else
	phone=$(xcrun simctl list devices available | sed -n 's/^ *iPhone [^(]*(\([0-9A-F-]*\)).*/\1/p' | head -1)
	xcrun simctl boot "$phone" || true
	xcrun simctl bootstatus "$phone" -b > /dev/null
	xcrun simctl install "$phone" "$app"
	xcrun simctl launch "$phone" io.github.badge-pets --pty "$pty"
	sleep 12
	xcrun simctl io "$phone" screenshot "$dir/phone.png"
	xcrun simctl terminate "$phone" io.github.badge-pets
	xcrun simctl launch "$phone" io.github.badge-pets
	sleep 5
	xcrun simctl io "$phone" screenshot "$dir/phone-connect.png"
fi
