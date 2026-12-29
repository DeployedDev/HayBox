# Frame1 Heavy and Light (STM32F303VET6) - ruleset-compliant build

Port of the **ruleset-compliant HayBox** (CarVac's tree, the firmware line
approved under the GENESIS / Melee controller ruleset) for the Frame1 Heavy and
Light leverless controllers (one firmware build for both, as with Frame1's own). The game modes, SOCD handling and the Melee output
limiter are the shared `src/` code of that tree, used unchanged; this port only
adds the STM32 hardware layer and the board definition. The USB and console
backends and the plug-in holds are the same as that tree's RP2040 boards, so
nothing needs relearning coming from one of them. The hardware layer is shared
with the upstream-HayBox Frame1 port (branch `frame1-stm32-port`), where it was
validated on hardware.

## What "ruleset-compliant" means here

In **Melee mode** the shared code enforces the controller ruleset regardless of
the stored config:

- **Neutral SOCD** on both axes (the configured SOCD type is overridden to
  neutral for Melee).
- **Travel time** and the ruleset's **input-rate limits** (SDI / pivot / tap
  limits with coordinate fuzzing), applied by the output limiter
  (`src/modes/MeleeLimits.cpp`).

On the RP2040 the limiter runs on the second core at exactly 2 kHz. The F303
has a single core, so the same scan / game mode / limiter sequence runs on a
fixed 500 us schedule (`HAL/stm32/src/comms/MeleeTicker.cpp`, driven from
`config/frame1/config.cpp`). The USB backends never block in Melee mode, so the
main loop keeps that schedule. In GameCube mode the backend runs the ticks
itself while it waits for the console's poll, keeping them clear of the time
the next poll is expected (learned from the console's own polling); a tick
held back for a poll runs right after the reply. Other game modes are
unaffected by the limiter, as on the RP2040 boards.

Tested on hardware with this build: USB mode with the Melee limiter active,
and GameCube mode on a real GameCube and a real Wii, and (including Melee)
through a Wii U style GameCube adapter (Input Integrity Lossless adapter) in
Slippi Dolphin. The GameCube reply timing was changed after those tests, for
the official Nintendo adapter (WUP-028). With that change, a Frame1 Heavy in
Melee mode was tested on the official adapter on a PC: every button and
modifier read correctly, with no dropouts in about 9,000 readings. It has not
been retested on a real console or the Lossless adapter since. If inputs ever drop or
the controller disconnects in Melee on a GameCube adapter or console, please
report it.

This build is based on the **Legacy** release line (`Build23.1_RP2040_Legacy`,
the Melee coordinate set the stock mode has always used). CarVac's tree also
publishes a **Wider** line (`Build23.1_RP2040_Wider`); the two differ only in
`src/modes/Melee20Button.cpp`, so a Wider Frame1 build is that one file swapped.

## Heavy vs Light

The two models share the button-to-GPIO map but use opposite switch polarity:
the Heavy's optical switches drive a pin HIGH when pressed, the Light's
mechanical switches pull it LOW. As in the stock firmware, the board tells them
apart at boot from two strap inputs (PB12/PB13): both low means a Heavy, either
high means a Light. Buttons use the pico's 5 ms debounce on both models.

Both models have been tested on hardware with one firmware build of the
upstream-HayBox Frame1 port, which uses the same strap logic: USB mode (evtest
and Dolphin) and N64 (through a Raphnet N64-to-USB adapter).

### Board differences

From photos of one of each, a Heavy marked `FRAME1-HEAVY-V2` and a Light marked
`FRAME1 LIGHT v2`. The table was read from the visible copper and part
markings; the notes below it were measured with a test build of the
upstream-HayBox Frame1 port, which shares this hardware layer:

| | Heavy | Light |
|---|---|---|
| Switches | 20 optical: an infrared LED (`IR1`-`IR20`) facing a light sensor (`PT1`-`PT20`) | 20 mechanical, in sockets |
| Extra power supply (`U5`, coil `L1`) | Fitted, apparently for the optical switches | Not fitted |
| `PC7`, `PC8` | Switch supply enables, half the switches each | No visible connection |
| `PC14` | Runs to transistor `Q3`; not needed by the switches | Same |
| USB-C socket | On a daughterboard, by ribbon cable (`J3`) | On the main board (`J2`) |
| Main chip, 8 MHz crystal, 24C64 memory chip, `J6`, `J7`, programming port | Fitted (`J7` is empty holes) | Same |

For the firmware, only the switch polarity and the Heavy's switch supply matter,
and one build handles both. The power-up lines are driven on the Light too, as
the vendor bootloader does. The debounce adds no delay to a press on either
model: a change is reported at once, and only further changes in the next 5 ms
are ignored.

Measured on the Heavy:

- With `PC7` low or not driven, R, Y, LS, MS, B, X, Z, Up, C-Up and C-Right
  read as pressed. With `PC8` low or not driven, L, Left, Down, Right, Mod X,
  Mod Y, Start, A, C-Down and C-Left do. `PC14` makes no difference. Once the
  line is driven high again, the buttons read correctly within 0.5 ms.
- The optical switches do not bounce: in about 2,300 recorded presses and
  releases, no button changed twice within 2 ms.
- Scanning the 20 buttons takes 15 us (it took 51 us before the scan read each
  GPIO port once). In Melee mode that scan runs 2,000 times a second.

The same recording on a Light (bought used) shows its mechanical switches do
bounce: about half of all presses and releases, usually for under 0.1 ms, and
for less than 7 ms in 99% of cases. Replaying about 3,100 of them against the
5 ms debounce, 1.5% would still let through a brief flicker: the button
registers, drops out for about 5 ms, then registers again. Three switches
(Down, Left and Y) accounted for most of those, and most buttons had none, so
a Light that shows double inputs on a button most likely has a worn switch
there. The switches sit in sockets and can be replaced.

### Measured on both boards with a diagnostic build

A test build (not in this repository) was run on one Heavy and one Light. On
USB it tested each chip pin with the chip's weak internal pull-up and
pull-down, read the memory chip without writing to it, and drove six control
pins low and high one at a time while the PC logged whether the controller
stayed on USB. On an official GameCube adapter it then went through every
combination of `PC9`, `PC10` and `PC11`, and `PC14` low, and counted the
adapter's pulses arriving on the console data pin `PD3`.

| | Heavy | Light |
|---|---|---|
| Chip ID, flash size, option bytes | `0x10036446`, 512 KB, no read or write protection | Same |
| Vendor bootloader | Identical on both (same checksum) | |
| Straps `PB12`, `PB13` | Both held low by the board | Not connected; the chip's pull-ups read them high |
| Button lines, not pressed | Held low by the board | Not connected; the chip's pull-ups read them high |
| `PC7` / `PC8` low | 10 buttons each read as pressed | No button changes |
| Buttons valid after `PC7` / `PC8` go high | 0.33 to 0.48 ms | Not applicable |
| `PC10` high, `PC9` high or `PC11` low | Controller leaves USB, and returns when the pin is released | Same |
| `PC9`, `PC10`, `PC11` in all eight combinations, on the adapter | `PD3` receives the adapter's signal in every one (1,795 to 1,809 pulses in 0.2 s) | Same (1,800 to 1,809) |
| `PC14` low or high | No effect on USB, on any button or on `PD3` | Same |
| `PB7`, `PB8`, `PB9` | Held high by the board | Same |
| Memory chip | Answers at I2C address `0x57` on `PB8`/`PB9`, 8 KB | Same |
| 8 MHz crystal against the PC's USB frames | 71,999 cycles per ms (72,000 nominal) | Same |
| Supply, from the chip's internal reference | 3.26 V | 3.28 V |

Notes:

- `PC9`, `PC10` and `PC11` only switch the USB lines, and behaved the same on
  both boards. As the board leaves them, `PC9` and `PC10` are low and `PC11`
  is high, and USB works; `PC10` high, `PC9` high or `PC11` low each take the
  controller off USB. The console line reaches `PD3` whatever they are set to,
  and no other chip pin showed any activity on the adapter.
  [bennynaftali's hardware notes](https://github.com/bennynaftali/HayBox/blob/frame1-light/config/frame1/docs/hardware.md)
  describe `PC9`/`PC11` as selecting between USB and the console line; here
  they did not affect the console line. Why the stock firmware switches USB
  off is not known. This was measured on the official adapter with one cable,
  not on a console. The firmware leaves `PC9` and `PC11` as the board sets
  them, and drives `PC10` low, the level it already sits at (see "What the
  vendor bootloader sets up before starting the app").
- The Light relies on the chip's internal pull-ups for its buttons and its two
  strap pins. The firmware turns them on, as the vendor bootloader does for the
  straps.
- No protection is set on the bootloader area, on either board. That is why it
  can be erased (see
  [Never write outside the app area through the hold-Up bootloader](#never-write-outside-the-app-area-through-the-hold-up-bootloader)).
- Only about the first 290 bytes of the memory chip are in use. They hold the
  stock firmware's eight profile records (see
  [Stock firmware profiles on the memory chip](#stock-firmware-profiles-on-the-memory-chip)).
  `PB7` is the chip's write-protect pin, and the board holds it high.
- No two unused pins are connected to each other.

## USB modes (hold while plugging in)

| Hold at plug-in | Mode | Enumerates as |
|---|---|---|
| *nothing* | **XInput** (default) | `0738:4726` Xbox 360 Controller |
| **Z** | DInput HID gamepad | `239a:cafe Adafruit FRAME1` |
| **X** | Nintendo Switch | `0f0d:0092` HORI POKKEN CONTROLLER |
| **C-Down** | Configurator (serial) | `239a:cafe` CDC serial port |
| **C-Left** | N64 (console mode, forced) | none: not a USB device |
| **Mod X** | NES (console mode). Not usable on this board | none: not a USB device |
| **Mod Y** | SNES (console mode). Not usable on this board | none: not a USB device |

**Do not hold Mod X or Mod Y while plugging in.** Those two holds come from
HayBox's default config and select the NES and SNES backends, whose lines are
not wired on the Frame1. From reading the code, the controller then does
nothing until it is unplugged and plugged in again; this has not been tried on
a board.

(The Configurator hold is **C-Down** in this tree, matching its RP2040 boards;
upstream HayBox uses Start.) **Up** is reserved: it enters the DFU bootloader
(a hardware check that runs before the firmware). Game-mode profiles and their
combos (Mod X + Start + L / Left / Down / Right / B, Mod Y + Start + L) are
identical to the tree's RP2040 defaults.

Nintendo Switch mode connects directly over USB (dock or USB-C) as a wired
controller, starting in the Ultimate profile.

Holding **X** also works through a GameCube controller adapter: if a GameCube
host answers instead of a USB host, the board runs the GameCube backend and
starts in the Switch backend's default profile (Ultimate), instead of the Melee
profile it starts in with nothing held. This is a Frame1 addition; the tree's
RP2040 boards do not respond at all in that case.

Holding **C-Left** starts the N64 backend directly, without console
detection. A real N64 is detected without it; the hold is for adapters that
speak both GameCube and N64 (such as the Raphnet), which answer the GameCube
probe first and would otherwise always get GameCube mode. Like the other
holds it applies whatever the board is plugged into, so over USB or on a
GameCube the controller does not respond until it is replugged without the
hold. This is a Frame1 addition; the tree's RP2040 boards have no N64 hold.
It is part of the default config, so a board that already has a saved config
keeps its old holds until that config is reset (see
[Resetting the saved config](#resetting-the-saved-config)).

## Console support (wired)

Plugged into a console instead of a PC, the board detects the console the same
way the pico does (no USB host after 500 ms, then a GameCube probe, then N64)
and runs that backend. (The pico also counts NES/SNES clock pulses first; the
Frame1 has no NES/SNES lines and this tree's pinout cannot mark them unwired,
so that step is skipped.) No wiring is needed: the Frame1's USB-C port follows the
[Retro-C](https://docs.handheldlegend.com/s/portal/doc/gamecube-retro-c-cable-information-PdlHLu5LBR)
pinout, so a Retro-C-compatible USB-C to GameCube or N64 cable plugs straight in,
either way up:

| USB-C pins | Retro-C role | On the Frame1 |
|---|---|---|
| A11, B11 | Console data | Joybus data line, `PD3` |
| A2, B2 | Console 3.3 V | Connected |
| VBUS / GND | 5 V / ground | Normal USB power and ground |

This was checked with a multimeter through a breakout board: those four pins
are the only ones connected besides USB 2.0 (D+/D-, CC); SBU and the other
high-speed pins are unused.

Status below is from the upstream-HayBox Frame1 port, which shares this
hardware layer. On this build, GameCube has also been tested on a real
GameCube and a real Wii, and (including Melee mode with the limiter
scheduling described above) through the same adapter; N64 has not been
tested on this build yet.

| Console | Status |
|---|---|
| **N64** | Working. Validated through a Raphnet N64-to-USB adapter (HID mode, and the raphnetraw emulator plugin with Super Mario 64 and Ocarina of Time); not yet on a real console. |
| **GameCube / Wii** | Working on a real GameCube and a real Wii (GameCube controller ports), and through a Wii U style GameCube adapter (Input Integrity Lossless adapter) in Dolphin, with exact stick and trigger values. |
| **NES / SNES** | Not wired. NES/SNES need three data lines and the USB-C port has no spare ones, so this needs a hardware change. |

The STM32F303 has no PIO, so the Joybus protocol is a cycle-timed bit-bang
implementation of what the pico does with PIO. Like the pico, it answers the
console's identify and poll commands and leaves controller-pak commands
unanswered (no pak emulated).

> **Testing N64 through a GameCube/N64 adapter:** adapters that speak both
> protocols (such as the Raphnet) answer the GameCube probe, so the board starts
> in GameCube mode on them. A real N64 never does, so this only affects testing.
> To get N64 mode on such an adapter, hold **C-Left** while plugging in (see
> [USB modes](#usb-modes-hold-while-plugging-in)). The older way is to
> temporarily skip the GameCube probe on your machine (don't commit this):
>
> ```sh
> sed -i 's/} else if (GamecubeConsole(pinout.joybus_data)/} else if (false \&\& GamecubeConsole(pinout.joybus_data)/' HAL/stm32/src/comms/console_detection.cpp
> ```
>
> Undo it afterwards with
> `git checkout -- HAL/stm32/src/comms/console_detection.cpp`.

### Official GameCube adapter: right trigger flickers by one step

Read raw from an official GameCube adapter (WUP-028), the right trigger's
analog value has its lowest bit set about 90% of the time whatever the
controller sends: 1 instead of 0 at rest, 141 instead of 140 on a full press,
dropping to the true value for two polls at a time in a repeating pattern. It
is one step in 255 and has no effect in a game. It is not a firmware fault and
there is nothing to fix on the controller:

- It is the same with the upstream-HayBox Frame1 port, with stock firmware 2.3.1, and with a
  Pico-based HayBox controller on the same adapter.
- A test build that sent that bit as 0 and as 1, moved and lengthened the stop
  bit (1 to 3 us), started the reply up to 20 us late and stretched the bit
  cell to 4.5 us got the same 90% in every case.

Only one adapter was tried, and not yet with an original GameCube controller.
The same tests give the reply timing some measured margin on that adapter: it
accepted every variation above, and rejected a 5 us bit cell.

### What two adapters send, and the supply voltage on a console cable

Recorded on a Heavy with a test build (not in this repository). For one
second it only listened on `PD3`; for the next five it answered as a controller
with nothing pressed and logged every command.

| | Official GameCube adapter (WUP-028) | Raphnet N64-to-USB adapter |
|---|---|---|
| With no controller answering | Probe (`00`) every 0.96 ms | Probe (`00`) every 5.0 ms |
| Once answered | Probe once, origin (`41`) once, then polls | Probe and poll alternate, 2.75 ms apart |
| Poll command | `40 03 00` | `01` |
| Poll to poll | 1.198 ms (1.178 to 1.219), about 835 a second | 5.05 ms, about 198 a second |
| Bit period | 5.0 us | 5.3 us |
| Low time of a 1 / of a 0 | 1.24 us / 3.5 us | 1.24 us / 3.8 us |
| Commands read / framing errors | 4,170 / 0 | 1,978 / 0 |
| Chip supply while connected | 2.73 V | 2.61 V |

- Both adapters use a longer bit than the 4 us a controller replies with. The
  transport measures the host's bit period from each command, and does not
  assume it.
- The Raphnet adapter sends a probe before every poll. N64 detection restarts
  its count on each probe, as the pico's does, which suits that.
- The chip measured its own supply, from its internal reference, as 3.26 V on
  USB and 2.6 to 2.7 V on the two adapters. This Heavy's console 3.3 V line
  measured 3.1 V on the official adapter (see
  [J7 solder header](#j7-solder-header)), so the chip sits about 0.4 V below
  it. That would fit a diode between that line and the chip's supply, but the
  path was not traced. Both values are inside the chip's 2.0 to 3.6 V range.
- One Heavy, one of each adapter and one cable. Consoles may poll at other
  rates. How soon the reply starts after a command was not measured.

### J7 solder header

The main board has an unpopulated six-hole header, `J7`, next to the ribbon
socket (`J3`) that leads to the USB-C daughterboard. It carries the wire set of
a GameCube controller cable. Hole 1 is the one nearest the ribbon socket, as
marked on the component side:

| J7 hole | Signal | Same net as daughterboard hole |
|---|---|---|
| 1, 2, 3 | Ground | 1 |
| 4 | Console data (Joybus, `PD3`) | 2 |
| 5 | Console 3.3 V | 5 |
| 6 | 5 V | 6 |

Holes 4 and 5 are joined by a 1 kΩ resistor (the data line's pull-up). The
daughterboard's holes 3 and 4 are the USB data lines and are not on J7.

This was measured with a multimeter on a Frame1 Heavy (board marked
`FRAME1-HEAVY-V2`): continuity between the two headers and to ground, 5 V on
hole 6 over USB, and on a GameCube adapter 3.1 V on hole 5 against a lower,
pulsing level on hole 4. Soldering a cable to J7 has not been tried.

The Light (board marked `FRAME1 LIGHT v2`) has a `J7` with the same hole
numbering and, measured the same way, the same signals: holes 1 to 3 at under
1 Ω to ground, 1 kΩ between holes 4 and 5, 5.1 V on hole 6 over USB, and on a
GameCube adapter 3.3 V on hole 5, 3.2 V on hole 4 and 4.9 V on hole 6. Its
USB-C socket is on the main board, so there is no daughterboard header to
compare with.

## Configurator and saved config

Hold **C-Down** while plugging in to enter configurator mode. HayBox has no
official hosted configurator; use a HayBox-compatible one such as
[remapp.ing](https://remapp.ing/) (remapping and saving were tested on the
upstream-HayBox Frame1 port; on this build, connecting and "Reboot to
bootloader" were). It uses Web Serial, so open it in a Chromium-based browser (Chrome,
Chromium, Brave, Edge), click Connect and pick the Frame1's serial port.

remapp.ing does not auto-detect the Frame1 (the firmware reports its device
name as `frame1`), so choose the **Open Frame1** layout when asked. It has the
same buttons in the same positions with the same HayBox button assignments, so
it is an exact match, not an approximation.

**Linux: serial port permissions.** Your user must be able to open the port
(`/dev/ttyACM0`), or the browser logs `Failed to open serial port:
FILE_ERROR_ACCESS_DENIED` in `chrome://device-log` and the configurator fails
to get device info. On Arch the device belongs to the `uucp` group (`dialout`
on Debian/Ubuntu):

```sh
sudo usermod -aG uucp "$USER"   # then log out and back in
```

or, to avoid re-logging in, a udev rule for this device (takes effect on
re-plug):

```sh
sudo tee /etc/udev/rules.d/51-haybox.rules >/dev/null <<'EOF'
SUBSYSTEM=="tty", ATTRS{idVendor}=="239a", ATTRS{idProduct}=="cafe", MODE="0666"
EOF
sudo udevadm control --reload-rules && sudo udevadm trigger
```

**Updating from an earlier build of this branch:** settings saved by the
earlier USB-only build list only the USB backends. On a console the board
still detects GameCube/N64, but starts with no game mode selected, so nothing
responds until you pick one with its combo (e.g. Mod X + Start + L for Melee),
which is needed again after each plug-in until the saved settings are reset to
the new defaults.

Saved settings are stored in a 16 KB region reserved at the top of flash
(`0x0807C000`-`0x0807FFFF`). On first boot (or if the stored config fails its
CRC check) the firmware writes the defaults there.

**Flashing through the hold-Up bootloader erases the saved config**, even
though the firmware file does not reach that region: that bootloader erases more
than it is asked to. Export or write down your remaps before updating. This was
checked with `dfu-util` on a Heavy: the config was there just before flashing
`firmware.bin` at `0x08020000`, and blank right after. Frame1's updater goes
through the same bootloader, so expect the same from it, but that has not been
checked. Flashing through the ST ROM bootloader (the configurator's "Reboot to
bootloader"), which erases in the chip's real 2 KB pages, keeps the config; this
was checked on a Heavy too.

### Resetting the saved config

A board that already has a saved config keeps using it after an update that
leaves it in place, even if the new firmware has different defaults. To get the
defaults, erase the saved config; the firmware rewrites them on the next boot.
**This discards your saved remaps and settings.**

The simplest way is to flash the firmware with `dfu-util` through the hold-Up
bootloader, as for any update: that erases the saved config too (see above).
Unplug and replug with no buttons held, and the defaults are back.

To erase only the saved config, without reflashing the firmware:

1. Enter configurator mode (hold **C-Down** while plugging in) and use the
   configurator's "Reboot to bootloader" (the Power button on remapp.ing). The
   board enumerates as `0483:df11` "STM32 BOOTLOADER".
2. Write 16 KB of blank flash over the config region:

   ```sh
   head -c 16384 /dev/zero | tr '\0' '\377' > blank16k.bin
   dfu-util -a 0 -s 0x0807C000 -D blank16k.bin
   ```

3. Unplug and replug with no buttons held.

Only do this through the "STM32 BOOTLOADER" entered from the configurator.
**Never do it through the hold-Up bootloader**: writing at `0x0807C000` there
erased that bootloader's own first page and left the board unable to start
(see [Bootloader, flash layout and recovery](#bootloader-flash-layout-and-recovery)).

## Build & flash

```sh
pio run -e frame1
```

The controller has a vendor DFU bootloader at `0x08000000`; the app lives
above it at `0x08020000`. To flash:

1. Hold **Up** and plug in the USB cable (this enters DFU — it enumerates as
   `0483:df11`).
2. Flash the firmware:

   ```sh
   dfu-util -a 0 -s 0x08020000 -D .pio/build/frame1/firmware.bin
   ```

A bad flash of the app cannot brick the board: hold **Up** at power-on and
flash again. That only holds while everything you write through this
bootloader stays inside the app area (`0x08020000`-`0x0807BFFF`) **and the
file is no larger than 131,072 bytes (128 KB)**. A larger file erases the
bootloader's first page even though it starts at the right address (see
[Never write outside the app area through the hold-Up bootloader](#never-write-outside-the-app-area-through-the-hold-up-bootloader)).
The normal build is about 105 KB, so `firmware.bin` or `firmware.hex` flashed
as described here stays inside; check the size of anything you have added to.

DFU can also be entered without replugging: in configurator mode, a
configurator's "Reboot to bootloader" command (in remapp.ing: the Power button)
restarts the board into the STM32's built-in ROM bootloader. It also enumerates
as `0483:df11` ("STM32 BOOTLOADER") and takes the same `dfu-util` command.
It will write anywhere it is told to, including over the vendor bootloader at
`0x08000000`, so only flash at `0x08020000` through it.

### Flashing a prebuilt image (Windows, or without PlatformIO)

Every build produces two images in `.pio/build/frame1/`:

- **`firmware.hex`** - Intel HEX. It **embeds the `0x08020000` load address**,
  so GUI flashers place it correctly with nothing to type. Use this one.
- **`firmware.bin`** - raw image for `dfu-util`, which needs the address given
  explicitly (`-s 0x08020000`).

The board uses standard STM32 DFU, so any DFU tool works. Options, easiest
first (pick **one** DFU-driver-based tool per PC - they install different
drivers for the DFU device and conflict):

- **Frame1 firmware updater** (the vendor's tool). Confirmed to work. The
  updater only accepts files whose name starts with **`Frame1`** (capital F),
  so first rename `firmware.hex`, e.g. to `Frame1_HayBox.hex`. Then hold
  **Up**, plug in, and load the renamed file. This is the simplest path for
  most people.
- **STM32CubeProgrammer** (ST's official GUI). Install it, hold **Up** and plug
  in, connection type **USB** -> Refresh -> Connect. In *Erasing &
  Programming*, browse to `firmware.hex` (the address is read from the file;
  with `firmware.bin` you must set Start address `0x08020000`), tick Verify,
  Start Programming. Re-plug when done.
- **dfu-util**. With the board in DFU, run Zadig once and install **WinUSB**
  on the DFU device, then: `dfu-util -a 0 -s 0x08020000 -D firmware.bin`.
  Zadig lists it as "STM32 DownLoad Firmware Update" when entered by holding
  Up, and as "STM32 BOOTLOADER" when it is the chip's ROM bootloader.

On Windows a bare plug-in (XInput) is recognised as an Xbox 360 controller and
works in Dolphin through its native XInput backend with no extra mapping.

## Bootloader, flash layout and recovery

Found the hard way on a Heavy, then confirmed by reading the vendor bootloader
out of a Light. For a normal firmware update, only two things here matter:
write the firmware at `0x08020000` and nowhere else, and expect the hold-Up
bootloader to erase your saved config.

### Memory map

Flash, 512 KB in 2 KB pages. The last column is the block each range falls in
according to the hold-Up bootloader, which reports
`02*016Ka,02*016Kg,01*064Kg,03*128Kg` (`a` = read-only, `g` = readable,
erasable and writable):

| Range | Size | Contents | Hold-Up bootloader's block |
|---|---|---|---|
| `0x08000000`-`0x080007FF` | 2 KB | Vendor bootloader, first page (vector table) | 16 KB, "read-only" |
| `0x08000800`-`0x08007FFF` | 30 KB | Vendor bootloader | 2 x 16 KB, "read-only" |
| `0x08008000`-`0x08008ACF` | 2.7 KB | Vendor bootloader, end | 16 KB, writable |
| `0x08008AD0`-`0x0800BFFF` | 13.3 KB | Blank | same 16 KB block |
| `0x0800C000`-`0x0800FFFF` | 16 KB | Blank | 16 KB, writable |
| `0x08010000`-`0x0801FFFF` | 64 KB | Blank | 64 KB, writable |
| `0x08020000`-`0x0803FFFF` | 128 KB | App. A HayBox build is about 105 KB | 128 KB, writable |
| `0x08040000`-`0x0805FFFF` | 128 KB | App area, unused | 128 KB, writable |
| `0x08060000`-`0x0807BFFF` | 112 KB | App area, unused | 128 KB, writable |
| `0x0807C000`-`0x0807FFFF` | 16 KB | HayBox saved config (under 1 KB used) | same 128 KB block |

The hold-Up bootloader's blocks are not the chip's real 2 KB pages, and its
"read-only" label is not reliable: it has erased its own first page (see
[below](#never-write-outside-the-app-area-through-the-hold-up-bootloader)).
The map was read over USB from one Heavy and one Light, and the same text is
stored in the bootloader at `0x08008978`. It applies to boards that show up as
`STM32 DownLoad Firmware Update` with Up held; other Frame1s may have a
different bootloader.

The app area is 368 KB, with more than 260 KB free, but only the first 128 KB
of it can be flashed through the hold-Up bootloader: a file over 131,072 bytes
makes it erase its own first page (see
[below](#never-write-outside-the-app-area-through-the-hold-up-bootloader)).
A larger build has to go through the ST ROM bootloader. Leave the blank part
of the bootloader area alone.

Other memory in the chip (sizes and addresses from ST's documentation for the
STM32F303xE):

| Range | Size | Contents |
|---|---|---|
| `0x10000000`-`0x10003FFF` | 16 KB | CCM RAM. HayBox uses the first word to request "Reboot to bootloader" |
| `0x1FFFD800`-`0x1FFFF7FF` | 8 KB | ST ROM bootloader, cannot be erased |
| `0x1FFFF800`-`0x1FFFF80F` | 16 bytes | Option bytes (chip-level settings). Do not write here |
| `0x20000000`-`0x2000FFFF` | 64 KB | Main RAM |
| `0x40000000` and up | | Peripheral registers, not storage |

The board also has a separate 8 KB I2C EEPROM (U2, 24C64). According to
[bennynaftali's hardware notes](https://github.com/bennynaftali/HayBox/blob/frame1-light/config/frame1/docs/hardware.md)
the stock firmware keeps its profiles there. That was confirmed here, and the
format is described below. HayBox does not use the chip.

### Stock firmware profiles on the memory chip

For reference only: HayBox neither reads nor writes this chip. Worked out for
stock firmware 2.3.1 from the chip's contents on a Heavy and a Light, the
firmware itself and the names in Frame1's web Remapper, then checked by
changing three settings in the Remapper (a Melee button, an Ult SOCD setting
and a Keyboard key) and reading the chip again; each change appeared where
this describes.

The chip answers at I2C address `0x57` on `PB8` (SCL) and `PB9` (SDA). Records
are 32 bytes, and record N is at address N x 32. To write, the stock firmware
pulls `PB7` (write-protect) low, writes, waits 5 ms and releases it.

| Record | Address | Tag | Remapper name |
|---|---|---|---|
| 1 | `0x020` | `MELE` | Melee |
| 2 | `0x040` | `PPLS` | PM |
| 3 | `0x060` | `ULTI` | Ult |
| 4 | `0x080` | `BROK` | Brook |
| 5 | `0x0A0` | `KEYB` | Keyboard |
| 6 | `0x0C0` | `XINP` | FGC |
| 7 | `0x0E0` | `KSOC` | - (the Remapper has no tab for it) |
| 8 | `0x100` | `ROA2` | Rivals 2 |

Record 0 is unused. The firmware also has routines for record 20 and for
"script" pages from record 21 up; both were blank on both boards and were not
worked out.

A profile is 30 bytes:

| Bytes | Meaning |
|---|---|
| 0-3 | Tag, four ASCII letters |
| 4-7 | SOCD: left stick left/right, left stick up/down, C-stick left/right, C-stick up/down |
| 8-27 | One byte per physical button: what that button does |
| 28-29 | Zero |

- SOCD values: 0 = 2ip no reac, 1 = 2ip with reac, 2 = Neutral, 3 = Up
  overrides down.
- Button order: L, Left, Down, Right, Mod X, Mod Y, Start, C-Left, C-Down,
  C-Up, A, C-Right, R, B, Y, X, LS, Z, MS, Up. This is not the order of this
  firmware's pin table.
- In the Melee, PM, Ult and Rivals 2 profiles a button's value is the function
  of the button at that position plus 1 (1 = L ... 20 = Up), 0 for nothing,
  and 21 to 24 for D-pad Up, Left, Right and Down. The default Melee table is
  therefore 1 to 20 in order.
- The Keyboard profile holds USB keyboard usage codes. FGC and Brook have their
  own numbering.
- The `KSOC` record is 12 bytes: the tag, then eight bytes. The Remapper reads
  and saves it with the profiles but shows no tab for it; its script calls it
  `keyboardSOCD` and treats the eight bytes as the buttons that count as left,
  right, down, up and the four C directions (position plus 1, or 0). All eight
  were zero on both boards, so this layout comes from the script only and was
  not confirmed by test.
- The firmware always transfers 32 bytes, so the last two bytes of each
  30-byte record (and the last 20 of `KSOC`) are a copy of whatever follows it
  in the firmware's memory, the start of another profile. They mean nothing.
- On start-up the firmware checks the SOCD bytes and rewrites its built-in
  defaults if one is not allowed for that profile.


### The two bootloaders

| | Hold **Up** at plug-in | Configurator "Reboot to bootloader", or BOOT0 high at power-up |
|---|---|---|
| What it is | Vendor bootloader in flash | ST's ROM bootloader, built into the chip |
| USB product string | `STM32 DownLoad Firmware Update` | `STM32  BOOTLOADER` |
| `dfu-util -l` layout | `02*016Ka,02*016Kg,01*064Kg,03*128Kg` | `256*0002Kg` |
| Can it be erased? | Yes, it lives in flash | No |

The vendor bootloader build is the same on a Heavy and a Light: 33 KB that
survived on the Heavy matched the Light byte for byte, and the Light's first
2 KB page, written to the Heavy, brought its bootloader back to full working
order. One build serves both boards and reads the PB12/PB13 straps at start-up.

### Never write outside the app area through the hold-Up bootloader

The vendor bootloader advertises a flash layout that does not match the chip's
2 KB pages. A `dfu-util` write at `0x0807C000` through it (an attempt to reset
the saved config) made it erase `0x08060000`-`0x0807FFFF` **and its own first
page at `0x08000000`**, then hang. That page holds its vector table, so the
board no longer started in any mode: no USB, no hold-Up, no console.

A normal app flash at `0x08020000` through it is safe for the board as long as
the file is small enough (see below), but also erases the saved config at
`0x0807C000` (see
[Configurator and saved config](#configurator-and-saved-config)). The first
page of the bootloader was checked after such a flash and was intact.

**Check the size of `firmware.bin` before flashing it this way.** The firmware
must be no larger than 131,072 bytes (128 KB). A 143,492 byte file flashed at
`0x08020000` did the same damage as the write above: the bootloader hung on an
erase command and its first page at `0x08000000` was erased, so the board no
longer started in any mode. Nothing of the file had been written yet. The
normal build is about 105 KB. A larger file goes through the ST ROM
bootloader, which has no such limit.

The cause, read out of the vendor bootloader's erase routine: for every erase
command it erases 192 pages of 2 KB (384 KB) from the address it is given,
whatever block sizes it advertises, and it does not check where flash ends.

| Erase command at | Range erased | Result |
|---|---|---|
| `0x08020000` | `0x08020000`-`0x0807FFFF` | Ends exactly at the end of flash. Safe, but takes the saved config with it |
| `0x08040000` | runs 128 KB past the end | Wraps to `0x08000000` and erases the bootloader's first page (the 143,492 byte file) |
| `0x08060000` | runs 256 KB past the end | Same (the write at `0x0807C000`) |

The erase routine is itself in that first page, so the bootloader stops as
soon as the page is gone. That is why only the first page is lost each time.
The wrap past the end of flash is what the chip did both times; it is not
something the code asks for.

`dfu-util` sends one erase command per advertised block the firmware reaches,
and the first block is the 128 KB at `0x08020000`, so a second erase command
is sent as soon as the firmware is one byte over 131,072. (`firmware.bin` ends
with a 16 byte DFU suffix that is not written, so the file itself may be 16
bytes larger.) Files up to 121,612 bytes have been flashed this way many
times; sizes between that and the limit have not been tried. The limit is for
`dfu-util`: a tool that sends erase commands for other addresses could trigger
this at any size.

Through the hold-Up bootloader, only ever flash the app at `0x08020000`.
Anything else (saved config, the bootloader area) goes through the ST ROM
bootloader, with care.

### Back up your bootloader

Reading is safe and worth doing once. Hold **Up**, plug in, then:

```sh
dfu-util -a 0 -s 0x08000000:131072 -U frame1_bootloader.bin
sha256sum frame1_bootloader.bin
```

Note the capital `-U` (read from the board). `-D` writes; never use `-D` with
an address below `0x08020000`. The Light this was read from gives
`179067b596bbb200597661cf31ef4df88ad1b5256d3842171b0ecea4a1a1a5d0`.
The bootloader is the vendor's code, so keep your copy to yourself; compare
hashes instead of sharing files.

### Recovering a board whose bootloader is damaged

The ST ROM bootloader cannot be erased, so the board is recoverable as long as
BOOT0 can be held high while power is applied.

- **BOOT0** is LQFP pin 94. On the Heavy (`FRAME1-HEAVY-V2`) its 100 kΩ
  pull-down is **R8**, above U1 next to R11/R12. One pad of R8 is ground (under
  1 Ω to the USB-C shell); the other is BOOT0 (about 100 kΩ to ground).
- BOOT0 is read only at power-up. Connect the BOOT0 pad of R8 to 5 V (J7 hole
  6) through a few kΩ **before** plugging in, and keep it there while the cable
  goes in. A multimeter in its low-impedance (Lo-Z) voltage mode across those
  two points works as that resistor. Do not use a bare wire.
- The board then enumerates as `STM32  BOOTLOADER`. Take a full backup first
  (`dfu-util -a 0 -s 0x08000000:524288 -U full.bin`), then write back whatever
  was lost. Here that was the first 2 KB page, restored from a backup of the
  same page.

Without a bootloader backup, a small replacement boot stub in that first page
is enough to run the board. One was written and tested on the Heavy with both
HayBox and stock firmware 2.3.1, on USB and through a GameCube adapter: it does
the board setup below, enters the ST ROM bootloader if Up is held, and
otherwise starts the app at `0x08020000`. Its source and instructions are in
[`tools/frame1_boot_stub/`](https://github.com/DeployedDev/HayBox/tree/frame1-stm32-port/tools/frame1_boot_stub)
on the `frame1-stm32-port` branch.

### What the vendor bootloader sets up before starting the app

Read out of the vendor bootloader. The first item matters to anyone starting
the app some other way (a different bootloader, a debugger):

- **PC7, PC8 and PC14 driven high, PC10 driven low**, and left that way. On the
  Heavy, without this every button reads as pressed (observed with PC7/PC8/PC14
  not driven). PC7 and PC8 are the cause: each enables the supply for half of
  the Heavy's optical switches (measured one line at a time, see "Board
  differences"). PC14 runs to transistor `Q3`, which appears to switch a contact
  of the unused `J6` connector, and is not needed by the switches. This
  firmware drives the same four lines itself at start-up (`config.cpp`,
  `frame1_board_power_up()`), so it also works when started some other way.
- PE9 (Up) and PB12/PB13 (Heavy/Light straps) as inputs with pull-ups. After
  100 ms, Up is read once, with the same Heavy/Light polarity rule the app uses.
- System clock already on the 8 MHz crystal x9 PLL (72 MHz) with a 1 ms
  SysTick running. HayBox also starts correctly from the power-on clock state;
  stock 2.3.1 was only tried with the 72 MHz state.
- Holding Up enters the bootloader on a console or adapter too, not only on a
  PC.

## Using with Dolphin (DInput mode - hold Z at plug-in)

In DInput mode the board enumerates as **`Adafruit FRAME1`**. In Dolphin (Slippi
or the Project+ build; each has its own controller settings), set Port 1 to
**Standard Controller**, select the device, and map it as below. This matches
HayBox's own profile, `dolphin/HayBox_DInput_Linux.ini`; only the device name
differs. Tested on Linux with Slippi and Project+.

| Dolphin input | Mapping | Dolphin input | Mapping |
|---|---|---|---|
| A | `Button 1` | Main Stick Up / Down | `Axis 1-` / `Axis 1+` |
| B | `Button 0` | Main Stick Left / Right | `Axis 0-` / `Axis 0+` |
| X | `Button 3` | C-Stick Up / Down | `Axis 4-` / `Axis 4+` |
| Y | `Button 2` | C-Stick Left / Right | `Axis 3-` / `Axis 3+` |
| Z | `Button 4` | D-Pad Up / Down | `Axis 7-` / `Axis 7+` |
| Start | `Button 9` | D-Pad Left / Right | `Axis 6-` / `Axis 6+` |
| L (digital) | `Button 7` | L-Analog | `` `Axis 2-+` `` |
| R (digital) | `Button 5` | R-Analog | `` `Axis 5-+` `` |

Newer Dolphin builds name the buttons instead (`SOUTH` = B, `EAST` = A, `C` =
Y, `NORTH` = X, `WEST` = Z, `Z` = R, `TR` = L, `TR2` = Start). Clicking a box
and pressing the Frame1 button fills it in either way.

Settings that are not obvious:

- **Analog triggers: type `` `Axis 2-+` `` and `` `Axis 5-+` `` (with the
  backticks), Range 100%, Trigger Threshold 0.** `-+` makes Dolphin read the
  trigger's full range, from rest (0) to full. Check in **Tools -> TAS Input**:
  the R slider reads 0 at rest, **49** for LS and **95** for MS (Melee mode);
  R reads 255 because the digital R press makes Dolphin report a full trigger.
  Hard shield and airdodge come from the digital L/R.
- **Stick Dead Zone 0.**
- **Background Input on** (in the Controllers window's options). Otherwise
  Dolphin ignores the controller whenever its game window is not focused,
  including while the TAS Input window is.

### Stick values over USB are scaled by Dolphin

HayBox's stick values are raw GameCube values, and over a GameCube connection
Dolphin passes them through unchanged. Over USB (DInput or XInput), Dolphin
converts the gamepad's axes into its emulated stick and the values come out
**shorter**: angles are preserved, but distances are scaled down (most on
diagonals). For example, Mod X + Up-Right + C-Right in Project+ mode sends
(72, 61) and reads about (42, 36) in TAS Input. This applies to any HayBox
controller over USB, not just the Frame1. For exact values in Dolphin, connect
through a Wii U style GameCube adapter (port set to "GameCube Adapter for Wii
U") with a USB-C to GameCube cable, so the board runs its GameCube mode.
Tested this way, values arrive exactly as sent (e.g. Mod X + Right reads 181,
LS 49, MS 94 in TAS Input).
