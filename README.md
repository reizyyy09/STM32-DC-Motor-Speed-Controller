# STM32F407 DC Motor Speed Controller

**English** · [Русский](README.ru.md)

![STM32F407](https://img.shields.io/badge/MCU-STM32F407-03234B) ![C](https://img.shields.io/badge/C-CMSIS-146B8C) ![PWM](https://img.shields.io/badge/PWM-2%20kHz-087F70) ![L298N](https://img.shields.io/badge/Driver-L298N-555B69)

Control a brushed DC motor with three buttons and one potentiometer. Turn the knob for manual control or run a repeating six-stage profile. Both modes share the same speed limit and independent acceleration and deceleration times.

> [!NOTE]
> The controller runs open loop. Percentages describe the speed command. The firmware does not measure shaft speed or confirm that the rotor has stopped.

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

## Build and flash

Install GNU Make and the Arm GNU Toolchain (`arm-none-eabi-gcc`). Flashing also requires OpenOCD and ST-LINK. Run these commands from the project root for the **STM32F407VG**.

```sh
make
make flash
```

For **STM32F407VE**, use `make TARGET_VERSION=VE` and `make flash TARGET_VERSION=VE`. The Makefile writes ELF, HEX and BIN files to `build_F407VG/` or `build_F407VE/`. Both builds use a 512 KiB flash linker script.

## First run

The board starts in manual mode with the drive disabled. Set the knob to minimum, hold BTN1 for at least **0.8 s**, then slowly turn the knob. Hold BTN1 again to stop.

| Button | Tap | Hold ≥ 0.8 s |
|---|---|---|
| PA1 | Select manual mode | Start or stop |
| PA2 | Start the profile from stage one if enabled | Reverse direction |
| USER | Enter or exit settings | Same as a tap |

**LEDs** · Green - Main loop heartbeat · Orange - Automatic mode · Red - Drive enabled · Blue - Settings

## Adjusting the three parameters

Press USER and wait for PWM to reach zero. The blue LED indicates settings mode. Adjust the parameters in any order.

| While turning the knob | Parameter | Range | Default |
|---|---|---|---|
| No button held | Speed limit | 10–100% | 100% |
| Hold PA1 | Acceleration | 0.5–10 s | 3 s |
| Hold PA2 | Deceleration | 0.5–10 s | 2 s |

Each selection keeps its stored value until the knob moves about 1.2% of its travel. The new value then follows the knob position. Pause for about 0.2 s before releasing a button so the ADC filter can settle. Holding both buttons suspends editing.

Press USER to exit. The drive stays disabled until you hold PA1 again. Settings are stored in RAM and reset on restart.

## Automatic profile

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

## Source guide

- [main.c](Core/Src/main.c) — buttons, settings, ramps and the `g_profile` sequence
- [init.h](Core/Inc/init.h) — pin assignments and PWM frequency
- [init.c](Core/Src/init.c) — GPIO, ADC1, TIM3 and status LEDs
- [Makefile](Makefile) — build targets and OpenOCD commands
