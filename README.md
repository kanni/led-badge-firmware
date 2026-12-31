# Badge Pets

A firmware for the 44 x 11 LED name badge. Every badge hatches a pixel creature
of its own that lives in a little world of its own, a cellular automaton. When
two badges look for a mate next to each other, the two creatures have a child,
and the child replaces both of them.

> **Prototype.** The rules of life, the handshake and the storage are tested on
> a computer. Two real badges have run it and mated. For what is still open see
> [What is not known yet](#what-is-not-known-yet).

It is for two boards only, both with a CH582M, 44 x 11 LEDs and 2 keys: the
USB-C badge with KEY2 next to the USB port, and the first generation with Micro
USB. See [docs/HARDWARE.md](docs/HARDWARE.md).

## Keys

| | short press | long press (half a second) |
|---|---|---|
| **KEY1** | next view | brightness |
| **KEY2** (next to USB) | look for a mate, on / off | the display goes dark: let go to switch off |

- Views: the pet in its world, the world only, the pet only, the name card, and
  the stats: generation (GEN), children this badge has had (MET), oddities and
  the generation of the next one, temper (PEP and JOY), and the genes as a
  pattern.
- **To mate, press KEY2 on both badges** and hold them together. The search
  ends after a minute. Without it the radio is off, so nobody can change your
  pet as you walk past.
- KEY2 held for 3 seconds: flashing mode, USB `4348:55e0` for ten seconds.
- When the badge is off, KEY1 switches it on. The charger shows the battery.

## How it works

**A genome is 48 bytes:** 8 of header, 16 for the body, and 8 instructions of 3
bytes. The first one comes from the unique number of the chip.

**The world is a program, not a set of parameters.** The 8 instructions work on
four planes of 44 x 11 bits, and there are 15 operations: rules in the manner
of the Game of Life, shifts, waves, noise, and combinations of planes.

**The pet is drawn from the body genes:** outline, filling, eyes, mouth, ears,
arms, legs, tail, gait. It grows with each generation, up to the 6th.

**With age it gets weird.** At generation 10, 20, 50, 100 and 200 a pet gets one
more oddity, out of eight: eyes all over, eyes on stalks, six arms, a second
head, glitches, a see-through body, a moon, a loose head. Its genes say which.

**A child** takes body genes and instructions from both parents, with a few
mutations and at times an instruction neither had. Most random programs die
out or flicker, so up to 24 candidates are run for a moment, and the first one
is taken that stays alive, is calm, and looks different without either parent.

**Worlds stay different.** Without help, a few operations that pass the trials
easily take over a whole hall within 100 generations. So 5 of 8 children get a
program of a wild family on top. `preview/generations.c` simulates such a hall.

**Both badges work out the child for themselves.** Only the genomes and two
random numbers cross the air. All arithmetic is in integers and gives the same
result on every machine.

### Why Bluetooth and not the cable

Both badges are USB *devices*. To talk over a cable one would have to become
the host, find out that it is the one, and supply the 5 V. That needs C-to-C
cables, does not work for Micro USB without adapters, and people would have to
carry the cable.

Bluetooth needs nothing but the badges, and not even a connection: each one
repeats its genome in advertisements, in three parts, and listens for others.
A badge prefers the strongest signal and waits longer the weaker it is, so that
it finds the one it is held against and not somebody at the next table. See
`src/core/mate.c`.

## Try it without a badge

`preview/build.sh` (needs clang and wasm-ld) builds `preview/badge-pets.html`, a
page that runs the code of `src/core` in the browser: two badges that go through
the real handshake, a crowd of wild pets, and a line of descendants.

## Build and flash

```sh
# compiler: MRS_Toolchain_Linux_x64_V1.92, RISC-V_Embedded_GCC
export PREFIX=/path/to/RISC-V_Embedded_GCC/bin/riscv-none-embed-
make                    # USB-C board
make BOARD=micro-usb    # Micro USB board; changing BOARD needs make clean first
wchisp flash build/badge-pets.bin
```

Every push is built by GitHub Actions and published under Releases as the
prerelease `preview-<branch>`: `badge-pets-usb-c.bin` and
`badge-pets-micro-usb.bin`.

### The first time: getting the badge into flashing mode

The firmware the badge came with has no flashing mode, so KEY2 held for 3
seconds does nothing yet. The chip only starts its bootloader when it powers
up with KEY2 held down, and with the battery soldered on it never powers
down. The board is inside the case, which you have to open. There are two
ways:

1. **Disconnect the battery.** Unsolder one battery wire, hold KEY2 (the key
   next to the USB port) and plug in the USB cable. This is the reliable way,
   and it needs a soldering iron.
2. **Bridge the capacitor C3.** Plug in the USB cable, hold KEY2, and touch
   both ends of C3 for a moment with metal tweezers or a piece of wire. C3
   sits on the power rail of the board: bridging it makes the voltage dip far
   enough that the chip restarts, sees KEY2 held, and starts its bootloader.
   No soldering, but it may take a few tries.

![Where C3 is: next to KEY1 on the Micro USB board, next to the RESET pads on the USB-C board](assets/c3.jpg)

*C3 on the Micro USB board (left) and on the USB-C board (right). Photos from the [FOSSASIA Badge Magic firmware](https://github.com/fossasia/badgemagic-firmware).*

Touch C3 only. The board is live, and bridging the parts next to it can
damage it for good.

When it has worked, a single LED near the middle of the display lights up and
the badge is on USB as `4348:55e0` for about ten seconds. Flash within that
time. Once this firmware is on the badge you never need this again: KEY2 held
for 3 seconds does it.

### Micro USB board

On the Micro USB board never run `wchisp config reset`: it switches on the
reset pin of the chip, which is an LED pin there. See
[docs/HARDWARE.md](docs/HARDWARE.md).

## Console

A command is a line, and so is its answer. It works over USB (HID, and a serial
port on Linux) and over Bluetooth, as Nordic's UART service, **while the badge
shows its stats**. Turning the page with KEY1 ends a Bluetooth connection.
[The app](app/README.md) for Mac and iPhone uses it.

| | |
|---|---|
| `s` | status: name, generation, children, advertisements heard, radio errors, strongest signal in dBm, late frames, free stack |
| `g` | the genome in hex |
| `h 5` | the creature 5 births ago: its number, the children the badge had by then, its genome |
| `n` / `n some text` | a new wild pet, by chance or from the text |
| `t` | a test mating: a child with a made-up stranger |
| `a 50` | the same pet, of generation 50 |
| `u` / `b 5` | back to the creature before / 5 births ago |
| `m` | look for a mate, as KEY2 |
| `v` | next view |
| `reset` | forgets everything, then the first pet of this badge hatches again |

**Flashing does not reset a badge.** The pets are in data flash, which the
flashing tool leaves alone. Use `reset`.

The last 32 creatures are kept in data flash.

## Code

| | |
|---|---|
| `src/core/` | all rules of life, no hardware: `genome`, `world`, `pet`, `breed` (finding a child), `mate` (handshake), `scene` (what is on the display) |
| `src/ble/radio.c` | advertises and scans at the same time |
| `src/saved.c` | creatures in data flash, safe against losing power |
| `src/console.c` | the commands |
| `src/ble/link.c` | the console over Bluetooth |
| `src/main.c` | keys, display |
| `app/` | the app for Mac and iPhone |
| `test/run.sh` | tests on the host, about 10 seconds |

**Badges only have the same child if they run the same rules.** The test keeps
a fingerprint of 60 children. If it changes, raise `VERSION_` in
`src/core/mate.c`; badges with different versions do not see each other.

## What is not known yet

- How well pairing works with many badges in one room. On two badges it does.
- The signal strength of two badges held together. `NEAR` in `src/core/mate.c`
  (-52 dBm) and `MATE_RSSI_MIN` in `src/core/mate.h` (-75 dBm) are guesses.
  `s` shows the strongest signal heard.
- How much stack is used. 3970 bytes are free for it; `s` shows what was
  never touched as `ramfree`.
- Bluetooth connections from a phone and the USB HID channel, which are new.
- The battery life.

## Licence

Apache-2.0, see [LICENSE.md](LICENSE.md). The hardware code comes from the
[FOSSASIA Badge Magic firmware](https://github.com/fossasia/badgemagic-firmware).
The chip library in `CH5xx_ble_firmware_library/`, with its two binary
libraries, is from WCH (Nanjing Qinheng Microelectronics) and under WCH's own
terms, which allow its use on WCH microcontrollers. See the header of each file.
[CH582.md](CH582.md) has FOSSASIA's notes on the chip.
