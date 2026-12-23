# Frame1 replacement boot stub

A recovery tool, not part of the firmware. It is for a Frame1 whose vendor
bootloader can no longer start (see "Bootloader, flash layout and recovery" in
[`config/frame1/README.md`](../../config/frame1/README.md)) when no backup of
that bootloader is available. A healthy board does not need it, and installing
it on one replaces the first page of the vendor bootloader.

It fits in the first 2 KB flash page and on every power-up:

1. drives PC7, PC8 and PC14 high and PC10 low, as the vendor bootloader does;
2. waits about 100 ms and reads **Up** (16 samples, Heavy/Light polarity from
   the PB12/PB13 straps);
3. if Up is held, or there is no plausible app at `0x08020000`, enters the ST
   ROM bootloader (`0483:df11`, "STM32  BOOTLOADER");
4. otherwise switches to the 72 MHz crystal clock with a 1 ms SysTick, the
   state the vendor bootloader hands over, and starts the app. If the crystal
   does not start it falls back to the power-on clock.

So hold-**Up** still means "flash me", but through the ST ROM bootloader. That
one writes wherever it is told: only flash the app at `0x08020000`.

Tested on a Frame1 Heavy with HayBox and with stock firmware 2.3.1, over USB
and through an official GameCube adapter. Not tried on a Light or on a console.

## Build

```sh
arm-none-eabi-gcc -mcpu=cortex-m4 -mthumb -Os -ffreestanding -nostdlib \
    -Wall -Wextra -T boot_stub.ld -o boot_stub.elf boot_stub.c
arm-none-eabi-objcopy -O binary boot_stub.elf boot_stub.bin
```

PlatformIO's copy of the compiler is in
`~/.platformio/packages/toolchain-gccarmnoneeabi/bin/`. The result is about
600 bytes and must stay under 2048.

## Install

With the board in the ST ROM bootloader (BOOT0 high at power-up; `dfu-util -l`
shows `256*0002Kg`). Take a full backup first:

```sh
dfu-util -a 0 -s 0x08000000:524288 -U full_backup.bin
dfu-util -a 0 -s 0x08000000 -D boot_stub.bin
dfu-util -a 0 -s 0x08000000:2048 -U check.bin   # compare with boot_stub.bin
```

Then unplug and replug with no buttons held.
