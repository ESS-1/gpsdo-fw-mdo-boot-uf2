## UF2 Bootloader for Micro-DO GPSDO

This is the UF2 bootloader for the MDO-1A GPSDO.

Hardware design: [MDO-1A GPSDO](https://github.com/ESS-1/gpsdo-hw/tree/master/gpsdo-mdo-1a).

Application firmware: [gpsdo-fw-mdo-1a](https://github.com/ESS-1/gpsdo-fw-mdo-1a).

This project is a customized fork of the [uf2-stm32f103](https://github.com/mmoskal/uf2-stm32f103) bootloader (originally forked from [dapboot](https://github.com/devanlai/dapboot), with DFU replaced by USB Mass Storage and [UF2 support](https://github.com/Microsoft/uf2)).

### Features

- **UF2 USB Mass Storage flashing**: exposes a virtual FAT16 drive labeled `MDO-1A` for drag-and-drop firmware updates.
- **Application integrity verification**: before starting the application, checks the initial stack pointer, validates the hardware ID the application is intended for (`MDO-1A*001`), and validates the application software checksum (hardware CRC32).
- **Write protection & family check**: accepts only UF2 blocks matching family ID `0xCA8A701A` and prevents overwriting the bootloader region.
- **On-screen status UI**: displays boot log messages, bootloader/app version info, flash size, and a live flash memory map on the display during updates (orange: bootloader, gray: app, blue: EEPROM, magenta: erasing, green: written & verified, red: error).
- **Shared boot data (`.boot_data`)**: provides the bootloader version, LCD initialization & VCOM parameters, boot logo, and a build-time generated QR code linking to firmware releases.
- **Automatic reboot**: disconnects USB and restarts into the application shortly after flashing finishes.
- **No dynamic heap**: built with `picolibc` and `libopencm3`, with heap allocation forbidden at link time.

### Usage

#### Entering bootloader mode

- Press and hold the encoder button (`PB5`) **before** connecting USB power.
- Or, from the application UI, open `Menu` → `> Update Firmware...` and select `> Boot Mode`.
- The device also enters bootloader mode automatically if the application is missing, has a mismatched hardware ID, or fails the CRC32 check.

#### Updating application firmware

In bootloader mode, the device appears as a USB drive named `MDO-1A` containing:
- `INFO_UF2.TXT` — bootloader version, model (`MDO-1A`), and board ID (`MDO-1A*001`)
- `INDEX.HTM` — redirect to the [application firmware releases page](https://github.com/ESS-1/gpsdo-fw-mdo-1a/releases)
- `CURRENT.UF2` — readback of the MCU flash memory in UF2 format

Copy the new MDO-1A firmware `.uf2` file to the drive. Once flashing completes, the screen displays `Firmware updated` / `Restarting...` and the device automatically reboots into the new firmware.

### Flash layout

Target MCU: STM32F103CBT6 (128 KB flash, 20 KB RAM).

| Address range | Size | Region |
| --- | --- | --- |
| `0x08000000 – 0x080033E7` | 13 288 B | Bootloader code |
| `0x080033E8 – 0x080033FF` | 24 B | Bootloader code metadata (`HWID`, version, CRC32) |
| `0x08003400 – 0x080037E7` | 1 000 B | Bootloader shared data (`.boot_data`) |
| `0x080037E8 – 0x080037FF` | 24 B | Bootloader shared data metadata (`HWID`, version, CRC32) |
| `0x08003800 – 0x0801E3E7` | 109 544 B | Application firmware |
| `0x0801E3E8 – 0x0801E3FF` | 24 B | Application metadata (`HWID`, version, CRC32) |
| `0x0801E400 – 0x0801FBE7` | 6 120 B | Plugin module |
| `0x0801FBE8 – 0x0801FBFF` | 24 B | Plugin module metadata (`HWID`, version, CRC32) |
| `0x0801FC00 – 0x0801FFFF` | 1 KB | EEPROM emulation storage |

The bootloader occupies the first **14 KB** (`0x3800` bytes) of flash, so application firmware must be linked to start at `0x08003800` and include the metadata/CRC32 footer at the end of its **107 KB** region, followed by the **6 KB** plugin module region immediately before the **1 KB** EEPROM region.

### Flashing the bootloader

An SWD debug probe (e.g., ST-Link/v2 or compatible) is required to install or update the bootloader.

Download the latest release (`MDO1A-bootloader-vX.Y.Z.bin` or `.elf`, plus `checksums.sha256`) from the [Releases](https://github.com/ESS-1/gpsdo-fw-mdo-boot-uf2/releases) page, then flash it at `0x08000000` using either:

- **OpenOCD**:

```sh
openocd -f interface/stlink.cfg -f target/stm32f1x.cfg -c "program MDO1A-bootloader-vX.Y.Z.bin verify reset exit 0x08000000"
```

- **STM32CubeProgrammer**: open `MDO1A-bootloader-vX.Y.Z.bin` in the GUI, set the start address to `0x08000000`, enable verify and reset after programming, and flash — or use the CLI:

```sh
STM32_Programmer_CLI -c port=SWD -w MDO1A-bootloader-vX.Y.Z.bin 0x08000000 -v -rst
```

When building from source, you can also use the Makefile targets (default interface is `interface/stlink.cfg`):

```sh
make -C src program
make -C src OOCD_INTERFACE=interface/cmsis-dap.cfg program
make -C src erase
```

If using a compatible MCU with a different SWD IDCODE, pass `IGNORE_IDCODE=1` as a `make` argument (e.g., `make -C src IGNORE_IDCODE=1 program`) or set `IGNORE_IDCODE ?= 1` in `src/local.mk`.

### Building

Install the build dependencies used by CI: `git`, `make`, `cmake`, `ninja`, `python`, `qrencode`, `arm-none-eabi-gcc`, and `arm-none-eabi-binutils`.

Clone the repository with its submodules and build:

```sh
git clone --recurse-submodules https://github.com/ESS-1/gpsdo-fw-mdo-boot-uf2.git
cd gpsdo-fw-mdo-boot-uf2
make -C src all
```

`picolibc`, `libopencm3`, and the firmware download QR code are built/generated automatically. Build artifacts are written to `src/build/MDO1A/` (`.bin`, `.elf`, `.map`).

#### Overriding defaults

Local Makefile settings can be placed in `src/local.mk`, which is automatically included:

```make
OOCD_INTERFACE ?= interface/cmsis-dap.cfg
IGNORE_IDCODE ?= 1
```

### Licensing

All contents of the `dapboot` project are licensed under terms compatible with the GNU Lesser General Public License version 3.

Non-`libopencm3` portions of the `dapboot` project are licensed under the less restrictive ISC license, except where otherwise specified in the headers of specific files.

The UF2 parts are licensed under the MIT license.

See the [LICENSE](./LICENSE) file for full details.
