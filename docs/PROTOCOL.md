# What the app can send

Protocol version: **0**. Nothing new yet. This file describes how the lean
firmware treats what today's app sends. The new upload (longer animations,
levels of brightness) will be added here.

Bluetooth name: `LED Badge Magic`. Advertised service: `FEE0`. Bluetooth is
only on after KEY2 was pressed, and goes off after 120 s without a connection.

## Legacy upload: service FEE0, characteristic FEE1

Write, with response. Packets of exactly 16 bytes. Unchanged from the original
firmware, see [BadgeBLE.md](../BadgeBLE.md) for the header.

How the lean firmware plays it:

| | |
|---|---|
| Largest upload | 16128 bytes: 64 bytes header and 1460 blocks of 11 bytes. A larger one is refused: the write of the packet that completes the header fails, and so does every packet after it. |
| Messages | up to 8, played in turn, each one once from start to end |
| Mode 0 | scroll left by one column per step, starting and ending with a dark display |
| Mode 5 | animation. A frame is 6 blocks: 48 columns, of which the first 44 are shown. |
| Mode 4 and all other modes | fixed. Frames of 48 columns as in mode 5, each shown for 44 steps. |
| A message narrower than 44 columns | is centred |
| Speed | high nibble of the mode byte, 0 .. 7 (1 .. 8 in the app). Steps a second, as in the original firmware: 3, 3.25, 5, 6, 7, 11.25, 18.75, 37.5. In mode 5 one frame per step, in mode 0 one column per step. Timed from the crystal: no drift. |
| Flash and marquee bits | ignored |
| Timestamp | ignored |

An upload replaces all messages, and only when it is complete. If it breaks
off, or 3 seconds pass without a packet, the badge keeps what it had. A packet
that starts with `wang\0` always starts a new upload.

When the upload is complete the badge plays it at once. Bluetooth stays on.

## Live mode: service F055, write F057, notify F056

As before. Every write is answered by a notification of one byte on F056:
`00` done, `FF` refused.

| Bytes | |
|---|---|
| `02 00` | enter live mode: the display shows what the app sends |
| `02 01` | leave live mode |
| `03` + 88 bytes | one frame: 44 columns, each 16 bit little endian, bit 0 is the top row. Refused outside of live mode. |

Live mode ends when the connection ends. All other commands of the FOSSASIA
firmware on F057 (power, name, splash screen, settings) are gone and answer
`FF`.
