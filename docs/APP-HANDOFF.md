# Handoff: teach the app the lean firmware

For the agent that maintains the iOS app
([kanni/led-badge-lab](https://github.com/kanni/led-badge-lab)). The firmware
side is done and on the badge. This is what the app has to learn.

## You have

- This repository. **[PROTOCOL.md](PROTOCOL.md) is the specification**, exact
  to the byte, with a worked example. Build from that file. Where it and this
  page disagree, PROTOCOL.md is right.
- `tools/badge.py` (builds containers) and `tools/ble.py` (uploads them, runs
  live mode): two short Python scripts that do everything the app has to do.
  Read them when a byte is unclear.
- The owner of the badge, who sends from the phone and looks at the badge for
  you. You cannot see the badge.

## Goal

The app sends animations to the badge with the new upload: longer, with any
frame time, and with 16 levels of brightness per LED. On a badge without the
lean firmware it keeps working exactly as it does today.

## What the firmware does now

- Plays at the frame rates the app's preview already assumes, timed from a
  crystal, at 241 refreshes a second.
- Shows 16 levels per LED. A lone LED is as bright as one in a filled
  display; on the original firmware thin lines were several times brighter.
- Stores 122864 bytes: 465 frames with levels or 1395 frames on/off, in up
  to 16 clips with a frame time each.
- Takes the legacy upload on FEE1 as before, and the live mode on F057.
- Bluetooth is off until KEY2 (next to USB) is pressed, shows a Bluetooth
  symbol, and goes off after 120 s without a connection. It stays on after
  an upload.

## Steps, in this order. Check each one with the owner before the next.

1. **Regression first: change nothing, send something.** A still picture, an
   animation and a scrolling text with today's app. This has not been tried
   from the phone since the first two builds of the lean firmware. Report
   what the badge shows. If the legacy upload fails, stop and report: that
   is for the firmware side to fix.
2. **Detect the firmware.** After connecting, look for service `F055`. If it
   is there, enable notifications on `F056`, write `10` to `F057` and wait up
   to 1 second. 18 bytes starting `10 00 01` mean the new upload is
   available; keep the limits they carry (largest write, largest container,
   levels). Anything else, a single `FF`, or no service: legacy upload only.
3. **Send on/off animations with the new upload.** Container with one clip,
   1 bit per LED, frame time in ms from the speed the user chose (333, 308,
   200, 167, 143, 89, 53, 27 ms for speeds 1 to 8). Begin, data, commit,
   check the status. No guard message: it only exists for the original
   firmware. No limit of 8192 bytes: use the limit from step 2.
4. **Scrolling text.** The new upload has no scroll mode. Either keep sending
   text with the legacy upload, or render the scroll into frames (one column
   per frame) and send those. The second looks the same on the badge and
   removes a special case; it costs 88 bytes per column of travel.
5. **Levels.** Frames with 4 bits per LED. The preview must show them as the
   badge does: PROTOCOL.md has the light of each level and how to turn it
   into a grey on a screen. Ask the owner to compare preview and badge side
   by side with a gradient.
6. **Several clips and free frame times,** if the app has a use for them.
7. **Live mode with levels,** command `04`, if the app has a live mode. Three
   writes per frame, without response. Measure how many frames a second get
   through and whether the connection holds for a minute: this has failed
   from a computer and is not confirmed from a phone.

## Things that will bite

- **Enable notifications before the first command**, or the answers are
  lost. Answers to `10`, `11`, `13` and `14` start with the command byte.
  `12` (data) is only answered when something is wrong.
- **Numbers are little endian**, except the widths in the legacy header.
- **Stay within both limits per write**: the 93 bytes the badge reports and
  `maximumWriteValueLength(for: .withoutResponse)`. A data write carries 5
  bytes of its own.
- **Write data without response** and respect
  `canSendWriteWithoutResponse` / `peripheralIsReady(toSendWriteWithoutResponse:)`.
  With response it works too, several times slower.
- **Frames start at a multiple of 4** in the container. Pad behind the clip
  table.
- **The CRC-32 is the common one** (zlib, PNG). `123456789` gives `CBF43926`.
- **A commit can take up to 2 seconds** for a full container.
- **Level 1 and level 2 look alike** where few LEDs around them are lit. Do
  not build a design on that difference.
- **Frame times below 10 ms** are pointless: the display refreshes every 4 ms.
- **The user must press KEY2 on the badge first.** If the scan finds nothing,
  say so in the app rather than waiting silently.

## Report back after each step

- What the owner saw on the badge, in their words.
- **Upload speed in bytes a second from the phone**, for a container of at
  least 40000 bytes, with the size of write you used. From a computer it
  was 7600 to 10700 with writes of 93 bytes and 1760 with writes of 20.
- Whether a connection ever dropped, and during what.
- Anything in PROTOCOL.md that was unclear, wrong or missing. It gets fixed
  here, not worked around in the app.

## If something on the badge looks wrong

Holding KEY2 for 3 seconds (through the dark display, until a single LED is
lit) puts the badge in flashing mode; `wchisp flash` then takes a new build.
There is a reset button on the back. Builds of this repository are under
Releases. The firmware has a console on its USB serial port; `tools/badge.py
status` shows what it stores and plays.
