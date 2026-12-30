# The board

> These notes were made with the lean clip-playing firmware this one started
> from. Console commands (`r`, `f`), uploads, live frames and clips mentioned
> below belong to that firmware and do not exist in Badge Pets. The facts about
> the board still hold. Badge Pets has run on two badges, but nothing has been
> measured on them.

USB-C badge, 44 x 11 LEDs, CH582M, 2 keys. Chip UID of the development badge:
`CE-86-25-5A-04-DC-F7-BC`, bootloader `02.40`.

Each fact says where it comes from: **badge** (seen on the development badge),
**source** (taken from the FOSSASIA firmware or the vendor library, not yet
checked on the badge by this firmware).

## Pins

| Function | Pin | Notes | From |
|---|---|---|---|
| KEY1 | PA1 | low when pressed, internal pull-up. Wakes the badge from power off. | source, works in the FOSSASIA build with `KEY1_ACTIVE_LOW=1` |
| KEY2 | PB22 | low when pressed, internal pull-up. Next to the USB port. Also the boot pin of the chip. | source |
| Charging | PA0 | low while the battery charges, internal pull-up | source |
| Battery voltage | PA5, ADC channel 1 | through a 182k / 100k divider, 2.1 V full scale | source |
| LED pins A .. W | PA15 PB18 PB0 PB7 PA12 PA10 PA11 PB9 PB8 PB15 PB14 PB13 PB12 PB5 PA4 PB3 PB4 PB2 PB1 **PB6** PB21 PB20 PB19 | T is PB6 on this board, PB23 on other second generation boards | source, works in the FOSSASIA build with `LED_T_PB6=1` |

### The Micro USB board (`make BOARD=micro-usb`)

The first generation of the badge. Seen on one badge, chip UID
`1C-7B-BE-26-3B-38-15-DA`, bootloader `02.40`, 2 keys, no reset button.

| | USB-C board | Micro USB board |
|---|---|---|
| LED pin T | PB6 | PB23 |
| KEY1 on PA1 | to GND, pull-up, wakes on the falling edge | to VCC, pull-down, wakes on the rising edge |
| KEY2 on PB22 | next to the USB port | next to the USB port, labelled on the board |

The pins are those of the FOSSASIA source (`HARDWARE_REV1`) and of the pin
table in the original firmware of that badge (23 pairs of port and pin at
`0x25f88`). With them the checkerboard is complete and both keys work.
(badge)

**PB23 is also the reset pin of the chip, and `wchisp config reset` switches
the reset pin on.** The badge is sold with user configuration `0x4FFF0F45`,
reset pin off. wchisp 0.3.0 leaves `0x450F3F4F` behind, with `CFG_RESET_EN`
set. Then one row and one pair of columns stay dark and the badge keeps
dropping off USB once the display runs. (badge) `wchisp config set` is not
implemented. Writing `0x450F3F47` with the bootloader's command `A8` (mask
7, 12 bytes: `ffffffff ffffffff 47 3f 0f 45`) cured it. (badge)

With the reset pin off, KEY2 held for 3 seconds enters the bootloader and
the firmware comes back by itself when the bootloader ends. (badge) Before
that, with user configuration `0x4FFF0F45` and `0x450F3F47`, the firmware
three times did not come up after the bootloader had ended by itself (dark,
not on USB) and did come up after `wchisp flash`. Why is **not known**.

The battery reading drops from 3038 to 2780 when the checkerboard is shown.
(badge)

## Display

23 pins drive 22 x 22 LEDs charlieplexed, of which 44 x 11 exist. One pin is
driven high and feeds one pair of columns (22 LEDs); each lit LED of the pair
is sunk by one of the other 22 pins. The first LEDs of column 0 and 1 are
swapped on the board. See `src/scan.c`; `test/test_scan.c` checks it against
the FOSSASIA driver, which is kept in `test/ref/leddrv.c`. (source)

There are no series resistors: the pins limit the current. With more than 5
LEDs lit in a pair, the FOSSASIA driver switches all driven pins of that pair
from 5 mA to 20 mA drive. (source) This firmware always uses 20 mA.

### The LEDs of a pair share their current

An LED is far brighter on its own than among the 21 others of its pair: in a
photo of a row that is fully on, the LEDs whose pair shows nothing else are
glaring, the ones in a fully lit pair are not. (badge) All of them are fed
through the one pin of the pair. This is a property of the board; it is why
thin text looks brighter than a filled area on any firmware.

What follows from it for levels of brightness, all seen on the badge:

- Slices of 1, 2, 4, 8 units, with an LED lit in the slices of its level, do
  not work. Two columns of a pair at different levels are then lit at
  different times, each has the pin to itself, and both come out brighter
  than their neighbours: a bright strip wherever a step of a gradient runs
  through a pair.
- A picture where every LED has the same level is uniform, at every level.
- What works: all LEDs of a pair go on together, and each goes off when it
  has given its light. The time for a certain amount of light is taken as
  proportional to (LEDs lit + 1). With that a row looks the same whether its
  neighbours are on or off, and a gradient of 16 levels is smooth.
- The price: everything is as bright as a fully lit display. A lone LED is
  lit for 2/23 of its slot instead of all of it. Accepted on the badge
  ("looks totally fine" for text); `share` in `src/display.c` is the knob.
- 16 evenly spaced levels of light look almost alike from the second one
  up. (level / 15) ^ 2.6 looks even. Steeper curves ask for flashes that
  are too short, see below.
- The shortest flash is about 6 system clock cycles, 0.1 us, two port writes
  with nothing in between. The darkest level of a column that is lit alone
  in its pair needs about that and still comes out slightly brighter than
  the same level next to it. With a shortest flash of 0.4 us the difference
  was plain, and curves steeper than 3.0 showed such lines at several levels.

### Timing of the display

Measured on the badge with the console command `r`, at 60 MHz:

| | |
|---|---|
| Refresh rate | 241 Hz (250 Hz minus the time the interrupts take). Was 45 Hz. |
| Longest delay of the display interrupt | 78 to 93 cycles (1.5 us) when it may interrupt the others, 200 to 560 cycles when it may not |
| ... with a Bluetooth connection that is read 2 times a second for 75 s | 83 cycles. No flicker seen in the dark levels. |

Setting the priority of an interrupt to 0x80 lets one with priority 0
interrupt it: `PFIC_SetPriority()`, bit 7. (badge, by the numbers above)

Writing the data flash holds up all interrupts for the time of the write. A
pair of columns that is lit at that moment stays lit: LEDs that flicker
brighter during an upload. (badge) The display is switched dark for the
write.

## Memory

| Range | Size | |
|---|---|---|
| `0x00000` - `0x6FFFF` | 448 KiB | program flash |
| `0x70000` - `0x77FFF` | 32 KiB | data flash, erased in pages of 256 bytes |
| `0x78000` - `0x7DFFF` | 24 KiB | ISP bootloader |
| `0x20000000` - `0x20007FFF` | 32 KiB | RAM |

## Getting into the bootloader

The bootloader stays in flashing mode (USB `4348:55e0`, about 10 seconds)
when it runs while PB22 is low. It does not run after a plain software reset
(`SYS_ResetExecute`): that starts the firmware again. (source: register
description of `RB_BOOT_LOADER`)

The FOSSASIA firmware jumps to address 0 when KEY2 is held. That restarts the
firmware with its interrupts still running; from the source, it then ends in
the vendor's `HardFault_Handler`, which resets the chip with
`R16_INT32K_TUNE = 0xFFFF` first, described there as a reset of the power-on
kind. This firmware runs that sequence on purpose (`enter_bootloader()` in
`src/power.c`), from the key interrupt.

**Confirmed on the badge** with a probe build (the FOSSASIA firmware with
only this sequence added, called from the key interrupt after 3 s on PB22,
while the charging screen was showing): the firmware's USB device was gone and
the bootloader's `4348:55e0` there 0.1 s later, without the firmware starting
in between. One LED lit. The bootloader stayed for 10.0 s, then the firmware
started again by itself.

## Power off and wake-up

`LowPower_Shutdown(0)` with a falling edge on PA1 (KEY1) or PA0 (charger) as
wake-up source. The wake-up is a reset; `R8_RESET_STATUS` then reads 5.
(badge)

The first build did not wake up on KEY1: the badge left USB at power off and
only the reset button brought it back. It was charging at the time. The build
that sets up the wake-up with all interrupts disabled does wake up; it was
tested with a full battery, not charging. So one of two things made the
difference, and which one is **not known**: the interrupts (the wake-up
registers need an unlock sequence that an interrupt can break), or the
charger holding PA0 low.

There is a reset button on the back of the board. After it,
`R8_RESET_STATUS` reads 3. (badge)

## Data flash is not memory

Reading `0x70000` as memory does not return what `EEPROM_READ(0, ...)`
returns, and does not crash either. Data flash can only be read through the
vendor's routine. (badge)

## Reset status after flashing

After `wchisp flash` the firmware starts with `R8_RESET_STATUS` = 1, a
power-on reset. (badge)

## Program flash

Measured on the badge with the console command `f`: erasing a block of
4 KiB takes 17 ms, writing a page of 256 bytes 1.6 ms. All interrupts are
held up for that time. A page of an erased block can be written a second time
as long as the second write only changes bytes that are still `FF`: the
16 bytes at the start of a slot are written that way. (badge)

`wchisp flash` erases only the blocks the firmware needs, so the animations
behind it survive a new firmware. (badge)

## Processor load and power

At 60 MHz, measured with the console command `r`:

| | Main loop | Display interrupt |
|---|---|---|
| Three clips, two of them with 16 levels, Bluetooth off | 26 % | 5 to 14 % |
| A picture that does not change | 15 % | 3 to 5 % |

The 15 % were the scheduler of the Bluetooth stack, run after each of the
5500 and more display interrupts a second; it now runs after every 8th.
Working out the port values of a frame with 16 levels takes about 1.3 ms.

With Bluetooth off the processor is stopped (`wfi`) between interrupts.
**No current has been measured.** There is no way to do that from USB.

The system clock stays at 60 MHz: the shortest flash of an LED is 6 clock
cycles, and at a lower clock the dark levels would get coarser by the same
factor. The LEDs take far more than the processor in any case.

## Bluetooth

- Sending a notification and then freeing its buffer although the stack
  had accepted it, as the FOSSASIA code did, breaks the connection after a
  few notifications: of 198 answers to live frames one arrived, then the
  link was gone. Freed only when the stack refuses it: 557 of 561 arrived
  over 12 s at 47 frames a second. (badge)
- Upload speed from a computer (BlueZ, writes of 93 bytes without response):
  7600 to 10700 bytes a second. With writes of 20 bytes: 1760. (badge)
- **Open:** from the same computer, live frames with 16 levels (3 writes a
  frame, about 50 frames a second) lost the connection within seconds,
  three times, and a legacy upload over Bluetooth did not get through,
  while the legacy upload over USB and the new upload over Bluetooth did.
  That computer also failed to connect on every other attempt after it had
  been asleep, so these are not confirmed as faults of the firmware. To be
  tested from the phone.
