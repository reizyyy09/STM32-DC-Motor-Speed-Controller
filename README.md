# STM32F407 DC Motor Speed Controller

**English** · [Русский](README.ru.md)

Course project on smooth acceleration and speed control for a brushed DC motor.

## Project diagrams

[![Circuit schematic](docs/diagrams/buttons/circuit-en.svg)](docs/diagrams/circuit.png) [![Data flow](docs/diagrams/buttons/data-flow-en.svg)](docs/diagrams/data-flow.png)

[KOMPAS-3D drawing](docs/diagrams/circuit.cdw)

### Control algorithms

[![Main loop](docs/diagrams/buttons/main-en.svg)](docs/diagrams/main.png) [![Buttons](docs/diagrams/buttons/buttons-en.svg)](docs/diagrams/buttons.png)

[![Manual mode](docs/diagrams/buttons/manual-en.svg)](docs/diagrams/manual.png) [![Automatic cycle](docs/diagrams/buttons/automatic-en.svg)](docs/diagrams/automatic.png)

[![Acceleration and braking](docs/diagrams/buttons/ramp-en.svg)](docs/diagrams/ramp.png) [![Reversal](docs/diagrams/buttons/reverse-en.svg)](docs/diagrams/reverse.png)

[![Settings](docs/diagrams/buttons/settings-en.svg)](docs/diagrams/settings.png) [![Eco mode](docs/diagrams/buttons/eco-en.svg)](docs/diagrams/eco.png)

## Purpose

The STM32F407 reads a potentiometer through a 12-bit ADC and generates a 2 kHz PWM signal with TIM3. An L298N driver powers the motor. Two GPIO outputs select the direction of rotation.

## Operating modes

| Mode | Description |
|---|---|
| 1. Manual | The knob sets the command from zero to the configured limit. |
| 2. Automatic | The drive repeats six stages with programmed hold times. |
| 3. Settings | The drive ramps down to zero. The operator sets the speed limit and both ramp times for manual and automatic operation. |

## Controls


The board starts in manual mode with the drive disabled. Set the knob to minimum, hold BTN1 for at least **0.8 s**, then slowly turn the knob. Hold BTN1 again to stop.

| Button | Tap | Hold ≥ 0.8 s |
|---|---|---|
| PA1 | Select manual mode | Start or stop |
| PA2 | Select automatic mode at stage one | Reverse direction |
| USER | Enter or exit settings | Same as a tap |

### Adjusting the three parameters

Press USER and wait for PWM to reach zero. The blue LED indicates settings mode. Adjust the parameters in any order.

| While turning the knob | Parameter | Range | Default |
|---|---|---|---|
| No button held | Speed limit | 10–100% | 100% |
| Hold PA1 | Acceleration | 0.5–10 s | 3 s |
| Hold PA2 | Deceleration | 0.5–10 s | 2 s |

Each selection keeps its stored value until the knob moves about 1.2% of its travel. The new value then follows the knob position. Pause for about 0.2 s before releasing a button so the ADC filter can settle. Holding both buttons suspends editing.

Press USER to exit. The drive stays disabled until you hold PA1 again. Settings are stored in RAM and reset on restart.

### Automatic profile

Tap PA2 to select automatic mode. If the drive is off, hold PA1 to start. The profile repeats after the last stage. The knob has no direct effect during automatic operation.

| Stage | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---:|---:|---:|---:|---:|---:|
| Target as % of limit | 25% | 50% | 75% | 100% | 50% | 0% |
| Hold time | 3 s | 3 s | 3 s | 3 s | 2 s | 2 s |

Hold time starts when the command reaches its target. With an **80% limit** and a **4 s acceleration time**, the first stage ramps from 0% to 20% of full scale in about 1 s, then holds for 3 s. A full ramp still takes 4 s at any limit.

## Motor control details

- The control loop updates every 10 ms. Acceleration and deceleration times apply to the full span between zero and the configured limit.
- A nonzero command maps to 60–100% PWM duty. On startup, the firmware applies at least 85% duty for 80 ms. A low speed limit therefore does not cap the startup pulse.
- During reversal, the command ramps down to zero. After 100 ms the driver changes direction and the drive ramps up again if enabled.

The controller runs open loop. Percentages describe the speed command. The firmware does not measure shaft speed or confirm that the rotor has stopped.

## Wiring

The pinout targets the STM32F4DISCOVERY board with an STM32F407VG and one channel of an L298N module.

| Pin | Signal | Connection |
|---|---|---|
| PA1 | BTN1 | External button to GND, internal pull-up |
| PA2 | BTN2 | External button to GND, internal pull-up |
| PA0 | USER | Onboard button, active high |
| PA4 | ADC1_IN4 | Potentiometer wiper, outer terminals to 3.3 V and GND |
| PA6 | TIM3_CH1 | L298N ENA, 2 kHz PWM |
| PB0 / PB1 | GPIO | L298N IN1 / IN2 |
| GND | Ground | Common ground with the driver |

Remove the ENA jumper before connecting PA6. Connect the motor to OUT1 and OUT2 and supply motor power through the driver.

### Status LEDs

| Pin | LED | Meaning |
|---|---|---|
| PD12 | Green | Blinks while the main loop runs |
| PD13 | Orange | Automatic mode selected |
| PD14 | Red | Run command active |
| PD15 | Blue | Settings mode active |

## Source guide

- [main.c](Core/Src/main.c) — buttons, settings, ramps and the `g_profile` sequence
- [init.h](Core/Inc/init.h) — pin assignments and PWM frequency
- [init.c](Core/Src/init.c) — GPIO, ADC1, TIM3 and status LEDs
- [Makefile](Makefile) — build targets and OpenOCD commands

## Build and flash

Install GNU Make and the Arm GNU Toolchain (`arm-none-eabi-gcc`). Flashing also requires OpenOCD and ST-LINK. Run these commands from the project root for the **STM32F407VG**.

### Check the tools

```sh
arm-none-eabi-gcc --version
make --version
openocd --version
```

### Build the firmware

On Windows, if Make cannot run `mkdir`, create the output directory in PowerShell before building.

```powershell
New-Item -ItemType Directory -Force build_F407VG
```

```sh
make
```

For **STM32F407VE**, use `make TARGET_VERSION=VE` and `make flash TARGET_VERSION=VE`. The Makefile writes ELF, HEX and BIN files to `build_F407VG/` or `build_F407VE/`. Both builds use a 512 KiB flash linker script.

### Flash the microcontroller

Connect the board via ST-LINK. The following command builds, programs, verifies and resets the target.

```sh
make flash
```

### Build results

STM32F407VG build on Windows. Region sizes reflect the linker script.

| Memory | Used | Region size | Usage |
|---|---:|---:|---:|
| Flash | 3052 B | 512 KiB | 0.58% |
| RAM | 1680 B | 128 KiB | 1.28% |
| CCMRAM | 0 B | 64 KiB | 0% |
