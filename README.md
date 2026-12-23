# IClicker · STM32 wireless remote

<img align="right" src="docs/board.webp" width="145" alt="KiCad render of the remote, with a printed antenna above the five buttons and USB-C below the MCU">

I designed a four-layer handheld remote around an **STM32F042C6T6** and an **nRF24L01**. The PCB puts the radio and printed antenna at the top, five answer buttons down the center, and the MCU and USB-C power input at the bottom. A UART header and exposed SPI test points let me check the digital interfaces on the bench.

**Hardware test.** I successfully tested over-the-air transmission with the nRF24L01 on the assembled board. The firmware for that test is separate from the diagnostic build in this repository.

**Single-board diagnostics.** With just the remote and a serial terminal, you can check two things:

- Does each button produce exactly one press and release?
- Can the STM32 write the radio's CONFIG register and read back both values?

The diagnostic build holds CE low, so it sends no radio packets. An `OK` line confirms the STM32 read back the expected CONFIG value over SPI.

[Run the tests](#run-the-tests) · [Build firmware](#build-firmware) · [Bench procedure](#bench-procedure) · [Full board render](docs/board.webp)

<br clear="right">

## Signal map

| Interface | STM32 pins | Board connection |
| --- | --- | --- |
| Answer buttons A, B, C, D, E | PB6, PB7, PB3, PB4, PB5 | Active high, external pull-downs |
| SPI1 SCK, MISO, MOSI | PA5, PA6, PA7 | Mode 0, MSB first, 1.5 MHz from 48 MHz / 32 |
| Radio CSN, CE | PB0, PB1 | Active-low SPI select and radio enable |
| Radio IRQ | PA4 | Unused by the polling diagnostic |
| USART1 TX, RX | PA9, PA10 | J2 pin 3 TX, pin 2 RX, pin 1 GND |
| USB D−, D+ | PA11, PA12 | USB peripheral initialized, no USB serial stack |

The button map follows the schematic. [Bringup_Init](PROJECT/bringup.c) configures those inputs after CubeMX initializes GPIOB. The [CubeMX project](IClicker_Final.ioc) contains the peripheral configuration. Application calls stay inside the generated [main.c](Core/Src/main.c) user sections.

## Run the tests

With GNU Make, a C11 compiler and a C++20 compiler, run from the repository root:

```sh
make -C tests test
```

The [host harness](tests/test_bringup.c) runs the same C application and C++ SPI helpers against simulated GPIO, SPI, UART and clock inputs. It checks CSN framing, read/write byte order, failed transfers, recovery, switch bounce, simultaneous presses, tick rollover and a stalled serial port. It needs neither an STM32 nor the Arm toolchain.

## Build firmware

Use CMake 3.21+, Ninja and the Arm GNU Toolchain with newlib-nano and the target C++ libraries. Put `arm-none-eabi-gcc`, `arm-none-eabi-g++` and the Arm binutils on your PATH. The STM32F0 HAL and CMSIS sources are included.

```sh
cmake --preset Debug
cmake --build --preset Debug
```

Use `Release` in both commands for a size-optimized build. Each preset writes its own build directory, including `IClicker.elf`, `IClicker.hex`, `IClicker.bin` and a linker map. The [linker script](cmake/STM32F042XX_FLASH.ld) targets 32 KiB flash and 6 KiB RAM.

## Bench procedure

1. Flash `build/Debug/IClicker.hex` with your STM32 programmer. The board uses PA14 as a GPIO after startup, so an SWD probe may need to connect under reset.
2. Connect the board's J2 TX to a **3.3 V logic** USB–UART adapter's RX and connect their grounds. Leave the adapter's power pin disconnected. Power the board via USB-C.
3. Open the adapter at **9600 baud, 8 data bits, no parity, 1 stop bit**, no flow control. On macOS, find the adapter with `ls /dev/cu.*`, then run `screen /dev/cu.YOUR_ADAPTER 9600` with its actual device name.
4. Look for alternating readbacks each second. Press, hold and release each button, then press two together. Compare the letters with the physical buttons.

Example output from simulated inputs:

```text
probe=1 OK write=0A read=0A status=0E fail=0 drop=0
button=A state=down
button=A state=up
probe=2 OK write=0B read=0B status=0E fail=0 drop=0
```

| Observation | What to check |
| --- | --- |
| No text | Check J2 TX/RX orientation, common ground, baud and board power. |
| MISMATCH | Capture CSN, SCK, MOSI and MISO. A disconnected radio can still yield a successful SPI transfer with all-zero or all-one data. |
| SPI_WRITE_ERROR or SPI_READ_ERROR | The HAL transfer failed. The next scheduled probe retries. Check peripheral setup and timing. |
| Rising `fail` or `drop` | `fail` counts unsuccessful probes since boot. `drop` counts log records discarded when the queue fills or formatting fails. |

## What to look for on a logic analyzer

[The SPI driver](PROJECT/debug.cpp) keeps CSN low for each two-byte transaction. For the first probe, MOSI sends `20 0A` to write CONFIG. The radio returns STATUS during the first byte. After a 5 ms settling interval the MCU sends `00 FF` and samples CONFIG on the **second** byte. The next probe changes only PRIM_RX, so a register stuck at one of the two expected values cannot pass both probes.

[The polling loop](PROJECT/bringup.c) samples all five inputs while waiting. Each input must remain stable for 20 ms before its state changes. A 256-byte queue drains one byte whenever the UART is ready, keeping serial output out of the button timing path. SPI transfers remain synchronous with a bounded HAL timeout.

The render shows the PCB design in KiCad. Mechanical models are illustrative. Hardware validation should include confirming pin assignments, inspecting the SPI trace and exercising every switch on the assembled board.
