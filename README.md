# Lean firmware for the 44 x 11 LED name badge

A small firmware for one LED name badge that does one thing: play the
animations sent from the [LED Lab](https://github.com/kanni/led-badge-lab) app.

It started from the [FOSSASIA Badge Magic firmware](https://github.com/fossasia/badgemagic-firmware)
and keeps its hardware code: the LED matrix, the Bluetooth and USB setup. The
games, the clock, the menu, the effects and the firmware update over Bluetooth
are gone. Licence: Apache-2.0, see [LICENSE.md](LICENSE.md).

The chip library in `CH5xx_ble_firmware_library/`, with its two binary
libraries, is not under Apache-2.0: it is from WCH (Nanjing Qinheng
Microelectronics) and under WCH's own terms, which allow its use on WCH
microcontrollers. See the header of each file.

> **This firmware is for two boards only,** both with a CH582M, 44 x 11 LEDs
> and 2 keys: the USB-C badge with KEY2 next to the USB port (KEY1 on PA1 to
> GND, LED pin T on PB6), and the first generation with Micro USB (KEY1 on PA1
> to VCC, LED pin T on PB23). On any other badge use the FOSSASIA firmware.
> See [docs/HARDWARE.md](docs/HARDWARE.md).

## Keys

| | short press | long press (half a second) |
|---|---|---|
| **KEY1** | next message | brightness, 4 levels |
| **KEY2** (next to USB) | Bluetooth on / off | the display goes dark: let go to switch off |

- **KEY2 held for 3 seconds: flashing mode.** The badge shows up on USB as
  `4348:55e0` for about ten seconds, ready for `wchisp flash`.
- When the badge is off, KEY1 switches it on. Plugging in the charger shows the
  battery; a key press starts the messages.
- Bluetooth is off until KEY2 switches it on, and goes off by itself after two
  minutes without a connection. After an upload it stays on, so that the next
  one needs no key press.
- KEY1 steps through: all messages in turn, only the first, only the second ...

## What it plays

- **Animations from the app's new upload:** several clips, each with its own
  frame time, with 16 levels of brightness per LED or just on and off. Up
  to 465 frames with levels or 1395 without. They are stored in program
  flash and played from there.
- **Uploads in the format of the original firmware,** from the app or any
  other Badge Magic client: up to 8 messages in the modes "scroll left",
  "fixed" and "animation", stored in data flash.

Whatever was uploaded last plays. [docs/PROTOCOL.md](docs/PROTOCOL.md) has
both formats, exact to the byte.

The display is refreshed 241 times a second. All LEDs are equally bright
whatever their neighbours show, which on this board takes some doing: see
[docs/HARDWARE.md](docs/HARDWARE.md).

## Build and flash

```sh
# compiler: MRS_Toolchain_Linux_x64_V1.92, RISC-V_Embedded_GCC
export PREFIX=/path/to/RISC-V_Embedded_GCC/bin/riscv-none-embed-
make                    # USB-C board
make BOARD=micro-usb    # Micro USB board; changing BOARD needs make clean first
# hold KEY2 for 3 seconds (the first time: see below), then
wchisp flash build/badgemagic-ch582.bin
```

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

### Builds and tools

Every push is built by GitHub Actions and published under Releases as the
prerelease `preview-<branch>`, with size and SHA-256: `led-badge-lean-usb-c.bin`
and `led-badge-lean-micro-usb.bin`.

`test/run.sh` runs the tests of the storage and playback code on the host.
`tools/badge.py` uploads test patterns over USB and talks to the firmware's
console on the USB serial port; `tools/ble.py` uploads over Bluetooth as the
app does.

## More

- [docs/HARDWARE.md](docs/HARDWARE.md): what is known about the board, and how
- [docs/PROTOCOL.md](docs/PROTOCOL.md): what the app can send
- [docs/UPSTREAM-README.md](docs/UPSTREAM-README.md): the README of the
  FOSSASIA firmware, with the original firmware builds and how to restore them
- [docs/APP-HANDOFF.md](docs/APP-HANDOFF.md): the brief for whoever updates
  the app
- [CH582.md](CH582.md): FOSSASIA's notes on the chip
