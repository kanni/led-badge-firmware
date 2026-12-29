# What the app can send

Protocol version: **1**. It covers the new upload and the frame with 16
levels in live mode (`04`).

Bluetooth name: `LED Badge Magic`. Advertised service: `FEE0`. Bluetooth is
only on after KEY2 was pressed. It goes off after 120 s without a connection
and stays on after an upload.

There are two ways to put something on the badge. Whatever was uploaded last
is what plays, also after a restart.

| | Legacy upload | New upload |
|---|---|---|
| Service / characteristic | `FEE0` / `FEE1` | `F055` / write `F057`, notify `F056` |
| Brightness per LED | on or off | on or off, or 16 levels |
| Size | 8192 bytes in the app, 16128 on the badge | 122864 bytes: 465 frames of 16 levels or 1395 frames on/off |
| Frame time | one of 8 speeds | any, in ms |
| Works with the original firmware | yes | no |

All numbers of more than one byte are **little endian** unless said otherwise.

## New upload: F055

Enable notifications on `F056` first. Write to `F057`, with or without
response. The first byte of a write is the command. The first byte of a
notification is the command it answers, the second a status:

| Status | |
|---|---|
| `00` | done |
| `01` | malformed command, or the container is not valid |
| `02` | too large |
| `03` | out of order: no upload begun, or data at the wrong offset |
| `04` | the CRC-32 does not match |
| `05` | the flash could not be written |

### 10: what can you do

Write `10`. Answer, 18 bytes:

| Offset | Size | |
|---|---|---|
| 0 | 1 | `10` |
| 1 | 1 | status, `00` |
| 2 | 1 | protocol version, `01` |
| 3 | 1 | levels of brightness per LED, `10` (16) |
| 4 | 2 | largest write the badge takes, in bytes, command byte included: 93 |
| 6 | 4 | largest container, in bytes: 122864 |
| 10 | 8 | firmware version, ASCII: 7 digits of the commit, then `.` or `+` |

A firmware without this protocol answers `FF` (one byte): the FOSSASIA
firmware and the lean firmware before this version. The original firmware has
no service `F055`.

The app must also stay within what its own side of the connection allows:
`maximumWriteValueLength(for: .withoutResponse)` on iOS. Use the smaller of
the two.

### 11: begin

| Offset | Size | |
|---|---|---|
| 0 | 1 | `11` |
| 1 | 4 | size of the container in bytes |
| 5 | 4 | CRC-32 of the container (the one of zlib, PNG and Ethernet) |

Answer: `11`, status. `02` if the size is over the limit.

The display shows a bar that grows with the upload. Whatever was playing
before is kept, and plays again if the upload does not complete.
A new begin drops an upload that is in progress.

### 12: data

| Offset | Size | |
|---|---|---|
| 0 | 1 | `12` |
| 1 | 4 | offset of these bytes in the container |
| 5 | 1 .. 88 | bytes of the container |

**No answer if all is well.** Data must be sent in order and without gaps:
the offset must be the number of bytes sent so far. Otherwise, and for every
other problem, the answer is `12`, status, and (4 bytes) the offset the badge
expects next. After status `03` the app may go on from that offset. After
`05` the upload is over.

Write without response for speed. Bluetooth delivers such writes in order
and does not drop them; on iOS wait for
`peripheralIsReady(toSendWriteWithoutResponse:)` when
`canSendWriteWithoutResponse` is false. The commit tells whether everything
arrived.

### 13: commit

Write `13`. The badge checks that all bytes are there, that the CRC-32
matches and that the container is valid. If so it starts playing it.

Answer: `13`, status. Give it up to 2 seconds. `03` if bytes are missing,
`04` for a wrong CRC-32, `01` for a container that is not valid. In all of
those cases what was playing before plays on.

### 14: abort

Write `14`. Answer: `14 00`. What was playing before plays on. The same
happens when the connection ends during an upload.

## The container

| Offset | Size | |
|---|---|---|
| 0 | 4 | `4C 42 41 31`, "LBA1" |
| 4 | 1 | version, `01` |
| 5 | 1 | number of clips, 1 .. 16 |
| 6 | 2 | `00 00` |
| 8 | 12 per clip | the clips, see below |
| ... | | the frames |

One entry of 12 bytes per clip:

| Offset | Size | |
|---|---|---|
| 0 | 4 | offset of the first frame of the clip in the container. **A multiple of 4**, and behind the last entry. |
| 4 | 2 | number of frames, at least 1 |
| 6 | 2 | time per frame in ms, at least 1. See "Timing". |
| 8 | 1 | bits per LED: `01` or `04` |
| 9 | 1 | how many times the clip plays before the next one. `00` counts as 1. |
| 10 | 2 | `00 00` |

The frames of a clip follow each other without gaps. Clips are played in
the order of their entries, then from the first again. A container with one
clip just loops it. KEY1 on the badge steps through: all clips in turn, only
the first, only the second, ...

Put padding (zeros) behind the last entry so that the first frame starts at
a multiple of 4. Both frame sizes are multiples of 4, so nothing more is
needed between clips.

### A frame with 1 bit per LED: 88 bytes

44 columns from left to right, 2 bytes each, little endian. Bit 0 is the top
row, bit 10 the bottom row; bits 11 to 15 are ignored. The same as a frame
of the live mode.

### A frame with 4 bits per LED: 264 bytes

44 columns from left to right, 6 bytes each. Byte 0 of a column holds row 0
in its low 4 bits and row 1 in its high 4 bits, byte 1 the rows 2 and 3, and
so on. Byte 5 holds row 10 in its low 4 bits; its high 4 bits are ignored.

A level is 0 (off) to 15 (fully on). The light of a level is
(level / 15) ^ 2.6 of the light of level 15, which looked even on the badge:

| Level | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Light, of 1024 | 0 | 1 | 5 | 16 | 33 | 59 | 95 | 141 | 200 | 271 | 357 | 457 | 573 | 706 | 856 | 1024 |

For a preview on a screen, show level L as the grey (L / 15) ^ (2.6 / 2.2):
a screen already applies a gamma of about 2.2 of its own.

What the app should know about the display:

- An LED on its own is exactly as bright as one in a fully lit display. On
  the original firmware, and with the legacy upload on older versions of
  this one, thin lines were several times brighter than filled areas.
- The very darkest level, 1, comes out a little too bright where few LEDs
  around it are lit. Do not rely on the difference between 1 and 2.

### Timing

The time per frame is kept exactly, from a crystal: 44 frames of 27 ms take
1188 ms. The display is refreshed about 241 times a second, so a frame is
shown for a whole number of refreshes only in the long run. Frame times
below 10 ms make no sense.

The original speeds 1 to 8 are 333, 308, 200, 167, 143, 89, 53 and 27 ms.

### Worked example

Two frames with 1 bit per LED, half a second each: the leftmost column lit,
then the rightmost. One clip. The container is 196 bytes:

```
4C 42 41 31 01 01 00 00     "LBA1", version 1, 1 clip, 0 0
14 00 00 00 02 00 F4 01 01 01 00 00     frames at 20, 2 frames, 500 ms, 1 bit, plays 1 time, 0 0
FF 07 00 00 00 00 ... (84 zeros in all)     frame 0: column 0 = 07FF, the rest dark
00 00 ... (86 zeros) FF 07     frame 1: column 43 = 07FF
```

Its CRC-32 is `FB621FBF`. What the app writes to `F057` with writes of at
most 93 bytes, and what comes back on `F056`:

```
-> 10
<- 10 00 01 10 5D 00 F0 DF 01 00 .. .. .. .. .. .. .. ..     93 bytes a write, 122864 bytes of room
-> 11 C4 00 00 00 BF 1F 62 FB     begin: 196 bytes, CRC-32 FB621FBF
<- 11 00
-> 12 00 00 00 00 + bytes 0 to 87 of the container
-> 12 58 00 00 00 + bytes 88 to 175
-> 12 B0 00 00 00 + bytes 176 to 195
-> 13
<- 13 00     it plays
```

`tools/badge.py` builds containers and `tools/ble.py clips` uploads them;
both are short and can serve as a reference.

## Legacy upload: FEE0 / FEE1

Write, with response. Packets of exactly 16 bytes. Unchanged from the original
firmware. The upload is a header of 64 bytes followed by the pictures, cut
into packets of 16 bytes, the last one filled up with zeros:

| Offset | Size | |
|---|---|---|
| 0 | 6 | `77 61 6E 67 00 00`, "wang" |
| 6 | 1 | flash, one bit per message. Ignored. |
| 7 | 1 | marquee, one bit per message. Ignored. |
| 8 | 8 | one byte per message: speed (0 .. 7) in the high 4 bits, mode in the low 4 bits |
| 16 | 16 | one 16 bit number per message, **big endian**: its width in blocks of 8 columns. 0: no such message. |
| 32 | 6 | zeros |
| 38 | 6 | year modulo 256, month, day, hour, minute, second. Ignored. |
| 44 | 20 | zeros |
| 64 | 11 per block | the blocks of all messages, one after the other |

A block is 8 columns: 11 bytes, one per row from the top, the leftmost
column in the highest bit.

How the lean firmware plays it:

| | |
|---|---|
| Largest upload | 16128 bytes: 64 bytes header and 1460 blocks of 11 bytes. A larger one is refused: the write of the packet that completes the header fails, and so does every packet after it. |
| Messages | up to 8, played in turn, each one once from start to end |
| Mode 0 | scroll left by one column per step, starting and ending with a dark display |
| Mode 5 | animation. A frame is 6 blocks: 48 columns, of which the first 44 are shown. One frame per step. |
| Mode 4 and all other modes | fixed. Frames of 48 columns as in mode 5, each shown for 44 steps. |
| A message narrower than 44 columns | is centred |
| Speed | high nibble of the mode byte, 0 .. 7 (1 .. 8 in the app). Steps a second, as in the original firmware: 3, 3.25, 5, 6, 7, 11.25, 18.75, 37.5. Timed from the crystal: no drift. |
| Flash and marquee bits | ignored |
| Timestamp | ignored |

An upload replaces all messages, and only when it is complete. If it breaks
off, or 3 seconds pass without a packet, the badge keeps what it had. A packet
that starts with `wang\0` always starts a new upload.

When the upload is complete the badge plays it at once.

## Live mode: F055

Writes to `F057`. Enable notifications on `F056` to see the answers: one
byte, `00` done or `FF` refused.

| Bytes | | Answer |
|---|---|---|
| `02 00` | enter live mode: the display shows what the app sends | `00` |
| `02 01` | leave live mode: what is stored plays again | `00` |
| `03` + 88 bytes | one frame with 1 bit per LED, as in a container. Shown at once. | `00`, or `FF` outside of live mode |
| `04` *c* + 6 x *n* bytes | *n* columns of a frame with 16 levels, starting at column *c* (0 .. 43), 6 bytes per column as in a container. The frame is shown when the write that ends with column 43 has come, so send the columns from left to right. | none, or `FF` outside of live mode or if *c* + *n* is more than 44 |

A frame with 16 levels is 264 bytes and does not fit in one write of at most
93 bytes: 15 columns fit, so a frame takes 3 writes (15, 15 and 14 columns).
Write without response.

Live mode ends when the connection ends. Nothing of it runs when it is not
used. All other commands of the FOSSASIA firmware on F057 (power, name,
splash screen, settings) are gone and answer `FF`.
