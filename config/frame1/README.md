# Frame1 Heavy and Light (STM32F303VE)

HayBox port for the Frame1 leverless controller. One firmware build runs on both
the Heavy and the Light, as with Frame1's own firmware. It aims for parity with
the reference pico (RP2040) build: the same USB backends and plug-in button
holds, the same console backends and console detection, and the same game modes,
so nothing needs relearning coming from any other HayBox board.

## Heavy vs Light

The two models share the button-to-GPIO map but use opposite switch polarity:
the Heavy's optical switches drive a pin HIGH when pressed, the Light's
mechanical switches pull it LOW. As in the stock firmware, the board tells them
apart at boot from two strap inputs (PB12/PB13): both low means a Heavy, either
high means a Light. Buttons use the pico's 5 ms debounce on both models.

Both models have been tested on hardware with the same firmware build: USB mode
(evtest and Dolphin) and N64 (through a Raphnet N64-to-USB adapter).

## USB modes (hold while plugging in)

| Hold at plug-in | Mode | Enumerates as |
|---|---|---|
| *nothing* | **XInput** (default) | `0738:4726` Xbox 360 Controller |
| **Z** | DInput HID gamepad | `239a:cafe Adafruit FRAME1` |
| **X** | Nintendo Switch | `0f0d:0092` HORI POKKEN CONTROLLER |
| **Start** | Configurator (serial) | `239a:cafe` CDC serial port |
| **C-Left** | N64 (console mode, forced) | none: not a USB device |

Nintendo Switch mode connects directly over USB (dock or USB-C) as a wired
controller, starting in the Ultimate profile; it has been tested on a Switch.

Holding **X** also works through a GameCube controller adapter: if a GameCube
host answers instead of a USB host, the board runs the GameCube backend and
starts in the Switch backend's default profile (Ultimate), instead of the Melee
profile it starts in with nothing held. This is a Frame1 addition; stock HayBox
(the pico) does not respond at all in that case. Tested on the official
Nintendo adapter on a Switch.

Holding **C-Left** starts the N64 backend directly, without console
detection. A real N64 is detected without it; the hold is for adapters that
speak both GameCube and N64 (such as the Raphnet), which answer the GameCube
probe first and would otherwise always get GameCube mode. Like the other
holds it applies whatever the board is plugged into, so over USB or on a
GameCube the controller does not respond until it is replugged without the
hold. This is a Frame1 addition: stock HayBox lists C-Left for N64 in its
default config but leaves the hold switched off. It is part of the default
config, so a board that already has a saved config keeps its old holds until
that config is reset (see
[Resetting the saved config](#resetting-the-saved-config)).

**Up** is reserved: it enters the DFU bootloader (a hardware check that runs
before the firmware). Game-mode profiles and their combos (Mod X + Start + L /
Left / Down / Right / B / R, Mod Y + Start + L) are identical to stock HayBox.

## Console support (wired)

Plugged into a console instead of a PC, the board detects the console the same
way the pico does (no USB host after 500 ms, then a GameCube probe, then N64)
and runs that backend. No wiring is needed: the Frame1's USB-C port follows the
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
pulsing level on hole 4. Soldering a cable to J7 has not been tried, and the
Light's board has not been checked.

| Console | Status |
|---|---|
| **N64** | Working. Validated through a Raphnet N64-to-USB adapter (HID mode, and the raphnetraw emulator plugin with Super Mario 64 and Ocarina of Time); not yet on a real console. |
| **GameCube / Wii** | Working on a real GameCube and a real Wii (GameCube controller ports), and through a Wii U style GameCube adapter (Input Integrity Lossless adapter) in Dolphin, with exact stick and trigger values. |
| **NES / SNES** | Not wired, as on the reference pico board (`nes_*` pins are `-1`). NES/SNES need three data lines and the USB-C port has no spare ones, so this needs a hardware change. |

The STM32F303 has no PIO, so the Joybus protocol is a cycle-timed bit-bang
implementation of what the pico does with PIO. Like the pico, it answers the
console's identify and poll commands and leaves controller-pak commands
unanswered (no pak emulated).

> **Testing N64 through a GameCube/N64 adapter:** adapters that speak both
> protocols (such as the Raphnet) answer the GameCube probe, so the board starts
> in GameCube mode on them. A real N64 never does, so this only affects testing.
> To get N64 mode on such an adapter, hold **C-Left** while plugging in (see
> [USB modes](#usb-modes-hold-while-plugging-in)). Tested on a Raphnet N64 to
> USB adapter (v3.6): with C-Left held the adapter reports an N64 controller,
> with nothing held a GameCube one. The older way, which was used for the N64
> validation above, is to skip the GameCube probe temporarily on your machine
> (don't commit this):
>
> ```sh
> sed -i 's/} else if (GamecubeConsole(pinout.joybus_data)/} else if (false \&\& GamecubeConsole(pinout.joybus_data)/' HAL/stm32/src/comms/console_detection.cpp
> ```
>
> Undo it afterwards with
> `git checkout -- HAL/stm32/src/comms/console_detection.cpp`.

## Configurator and saved config

Hold **Start** while plugging in to enter configurator mode. HayBox has no
official hosted configurator; use a HayBox-compatible one such as
[remapp.ing](https://remapp.ing/) (tested with the Frame1: remapping and saving
both work). It uses Web Serial, so open it in a Chromium-based browser (Chrome,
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

Saved settings
are stored in a 16 KB region reserved at the top of flash
(`0x0807C000`-`0x0807FFFF`), which is above anything `dfu-util` writes when
flashing `firmware.bin`, so **your config survives firmware updates**. On first
boot (or if the stored config fails its CRC check) the firmware writes the
defaults there.

### Resetting the saved config

A firmware update can change the defaults (for example, adding the C-Left hold
for N64), but a board that already has a saved config keeps using it. To get
the new defaults, erase the saved config; the firmware rewrites the defaults on
the next boot. **This discards your saved remaps and settings.**

1. Enter configurator mode (hold **Start** while plugging in) and use the
   configurator's "Reboot to bootloader" (the Power button on remapp.ing). The
   board enumerates as `0483:df11` "STM32 BOOTLOADER".
2. Write 16 KB of blank flash over the config region:

   ```sh
   head -c 16384 /dev/zero | tr '\0' '\377' > blank16k.bin
   dfu-util -a 0 -s 0x0807C000 -D blank16k.bin
   ```

3. Unplug and replug with no buttons held.

This was done through the "STM32 BOOTLOADER" entered from the configurator,
which erases in 2 KB pages. It has not been tried through the hold-**Up**
bootloader, so use the configurator route. Take care with the address: nothing
else should be written at `0x0807C000`.

## Build & flash

```sh
pio run -e frame1
```

The controller uses a protected DFU bootloader at `0x08000000`; the app lives
above it at `0x08020000`. To flash:

1. Hold **Up** and plug in the USB cable (this enters DFU — it enumerates as
   `0483:df11`).
2. Flash the firmware:

   ```sh
   dfu-util -a 0 -s 0x08020000 -D .pio/build/frame1/firmware.bin
   ```

Recovery is always hold-**Up** at power-on, so a bad flash cannot brick the
board.

DFU can also be entered without replugging: in configurator mode, a
configurator's "Reboot to bootloader" command (in remapp.ing: the Power button)
restarts the board into the STM32's built-in ROM bootloader. It also enumerates
as `0483:df11` ("STM32 BOOTLOADER") and takes the same `dfu-util` command.
Unlike the hold-**Up** bootloader it is not known to protect the Frame1
bootloader at `0x08000000`, so only flash at `0x08020000` through it.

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
  on "STM32 BOOTLOADER", then: `dfu-util -a 0 -s 0x08020000 -D firmware.bin`.

On Windows a bare plug-in (XInput) is recognised as an Xbox 360 controller and
works in Dolphin through its native XInput backend with no extra mapping.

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

## Diagnostic build

`pio run -e frame1_pinfinder` builds the tool that was used to find the
console data pin. It is not needed for normal use; flash the `frame1` build for
that.
