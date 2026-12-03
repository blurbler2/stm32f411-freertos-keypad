# STM32F411 FreeRTOS Keypad and LCD Demo

A small FreeRTOS project for the **STM32F411E-DISCO** (32F411EDISCOVERY, MB1115) that reads a
**4x4 key matrix** with a reusable keypad library, shows the key events on a **20x4 I2C LCD**
(HD44780 behind a PCF8574T), reads a **BMP180** pressure/temperature sensor on the same bus,
measures distances with an **HC-SR04** ultrasonic sensor and drives the four on-board LEDs.
It combines the building blocks from the RTOS course in one project: tasks, queues with a message
struct, a binary semaphore given from an interrupt, mutexes for shared resources (UART, I2C bus),
DMA with a semaphore from the "transfer complete" interrupt, a gatekeeper task for the display and
task-switch tracing for a logic analyser.

<p align="center">
  <img src="docs/3-12-26-lecture-demo.jpg" width="450"
       alt="Demo: STM32F411E-DISCO with the 20x4 LCD, keypad, BMP180 and HC-SR04; the LCD shows 'Keypad demo', 'Press a key', the BMP180 line 'T:22.6C p:1013.0hPa' and the distance 'd: 10.9 cm'">
</p>

The third LCD row shows temperature and pressure from the BMP180, the fourth row the distance
from the HC-SR04, here 10.9 cm with a hand in front of the sensor.

```mermaid
flowchart LR
    KP[4x4 keypad] --> KT[KeypadTask<br/>scan every 10 ms]
    KT -- keypad_event_t --> Q1[(key queue)]
    Q1 --> KEY[KeyTask]
    KEY -- app_led_msg_t --> Q2[(LED queue)]
    BTN[User button B1] -- EXTI0 ISR --> SEM([binary semaphore])
    SEM --> BT[ButtonTask]
    BT -- app_led_msg_t --> Q2
    Q2 --> LED[LedTask]
    LED --> LEDS[LD3..LD6]
    KEY -- "App_Display()" --> Q3[(LCD queue)]
    BT -- "App_Display()" --> Q3
    Q3 --> GK[LCD gatekeeper task<br/>lcd1602, changes every 200 ms]
    GK -- "I2C1: bus mutex + DMA" --> LCD[20x4 LCD]
    KEY -. mutex .-> UART[USART2 log]
    BT -. mutex .-> UART
```

## Status

| What | State |
|---|---|
| Keypad library logic (debounce, hold, repeat, multi-key) | Unit-tested on the PC (`tests/host`) |
| LCD driver `lcd1602` (20x4, gatekeeper task, I2C bus mutex, DMA, timing diagram) | Unit-tested on the PC against a simulated HD44780 behind a PCF8574, with mocked FreeRTOS and DMA interrupt |
| Older LCD library `lcd_i2c` (blocking, no RTOS) | Unit-tested on the PC; no longer used by the application |
| BMP180 | Compensation unit-tested on the PC (data sheet case); temperature and pressure shown on the board |
| HC-SR04 | Distance conversion unit-tested on the PC; distance shown on the board |
| Complete firmware | Compiles and links for the STM32F411VE with arm-none-eabi-gcc against ST's HAL and FreeRTOS 10.3.1 |
| Running on the real board | Keypad, LEDs, the 20x4 LCD with `lcd1602`, the BMP180 and the HC-SR04 work; the LCD is wired directly to PB7/PB8 (no level shifter needed), and its transfers run via DMA |
| `.ioc` file | Opened in STM32CubeMX 6.18.1 and generated, including the DMA channel for I2C1 (I2C1_TX, DMA1 Stream 6) and the I2C1 event/error interrupts (see [docs/cubemx-setup.md](docs/cubemx-setup.md), B5/B6) |

## What it does

| Input | Action |
|---|---|
| Keys `1` `2` `3` `4` | Toggle the green / orange / red / blue LED |
| Key `A` | All LEDs on |
| Key `B` | All LEDs off |
| Key `D` | Running light: one step per press, auto-repeat while held |
| Any key | Shown in the second LCD row and logged on USART2, e.g. `Key 5 PRESS`, `Key 5 HOLD`, `Key 5 RELEASE` |
| Blue user button B1 | Toggle all LEDs (interrupt + semaphore), `Button B1` on the LCD |
| BMP180 (I2C1, `0x77`) | Third LCD row: `T:21.3C p:989.4hPa`, updated once per second |
| HC-SR04 (TIM2/TIM3) | Fourth LCD row: `d: 42.7 cm`, about 5 times per second; errors as `d: no echo` or `d: out of range` |

The BMP180 task takes the same I2C bus mutex as the LCD driver; the mutex is released while the
sensor converts. If the sensor is missing, the display shows `BMP180: not found` and the task
retries every 2 s. Whether the LCD uses DMA is reported on USART2 (`LCD found, I2C with DMA`).
The BMP180 temperature is also used for the speed of sound of the HC-SR04.

The LCD is optional. Without it the rest works the same, and the log says `LCD not found`. When
the display answers, the log says `LCD found, I2C with DMA`, or why it falls back to blocking I2C,
e.g. `LCD found, I2C blocking: no DMA channel for I2C TX`.

## Hardware

- STM32F411E-DISCO board (STM32F411VET6)
- 4x4 matrix keypad with 8-pin header, 8 jumper wires
- 20x4 character LCD TC2004A-01 (HD44780) with PCF8574T I2C module
- Bidirectional level shifter 3.3 V / 5 V (at least 2 channels), jumper wires
- Optional: 8-channel logic analyser, USB-UART adapter (3.3 V) for the log output

### Wiring

**How to count the keypad pins:** hold the keypad with the keys facing you so that the `*` key is
in the **bottom left corner**. Pin 1 is the **leftmost** pin of the 8-pin header from this view,
pin 8 the rightmost.

```
 ┌───┬───┬───┬───┐
 │ 1 │ 2 │ 3 │ A │   row 1
 ├───┼───┼───┼───┤
 │ 4 │ 5 │ 6 │ B │   row 2
 ├───┼───┼───┼───┤
 │ 7 │ 8 │ 9 │ C │   row 3
 ├───┼───┼───┼───┤
 │ * │ 0 │ # │ D │   row 4
 └───┴───┴───┴───┘
  col1 col2 col3 col4

   pin 1 2 3 4 5 6 7 8
       │ │ │ │ │ │ │ │
       └─cols┘ └─rows┘
```

On the tested keypad, pins 1-4 are the **columns** and pins 5-8 the **rows**:

| Keypad pin | Signal | STM32 pin | CubeMX setting |
|---|---|---|---|
| 1 | Column 1 (`1 4 7 *`) | PE7 | Input, pull-up |
| 2 | Column 2 (`2 5 8 0`) | PE8 | Input, pull-up |
| 3 | Column 3 (`3 6 9 #`) | PE9 | Input, pull-up |
| 4 | Column 4 (`A B C D`) | PE10 | Input, pull-up |
| 5 | Row 1 (`1 2 3 A`) | PD0 | Output open-drain, initially high |
| 6 | Row 2 (`4 5 6 B`) | PD1 | Output open-drain, initially high |
| 7 | Row 3 (`7 8 9 C`) | PD2 | Output open-drain, initially high |
| 8 | Row 4 (`* 0 # D`) | PD3 | Output open-drain, initially high |

No external resistors are needed. The internal pull-ups are used.

Not all keypads use this order. **Check yours with a multimeter** (pressing key `1` must connect
row 1 and column 1), or test it: if key `2` acts like `4` and `*` acts like `A` (all LEDs on),
rows and columns are swapped. Then swap the two groups of four wires and keep the order within
each group.

### LCD wiring

The display runs on 5 V, the STM32 on 3 V. A level shifter is optional: PB7/PB8 are 5 V tolerant
and the display module has pull-ups to its own VCC, so SDA/SCL can also be wired directly to the
STM32 (see the troubleshooting note below). With a shifter, the wiring is:

| From | To | Purpose |
|---|---|---|
| STM32 `3V` (P2 pin 5 or 6) | Shifter `LV` | 3.3 V reference for the low side |
| STM32 `5V` (P2 pin 3 or 4) | Shifter `HV` | 5 V reference for the high side |
| STM32 `5V` (the same pin) | LCD `VCC` | supply for the LCD module |
| GND | Shifter `GND` (both sides) and LCD `GND` | common ground |
| PB7 (`I2C1_SDA`) | Shifter `LV1` | SDA, low side |
| Shifter `HV1` | LCD `SDA` | SDA, high side |
| PB8 (`I2C1_SCL`) | Shifter `LV2` | SCL, low side |
| Shifter `HV2` | LCD `SCL` | SCL, high side |

- **`HV` is only the reference for the high side, not the LCD supply.** Run one wire from the
  STM32 `5V` pin to `HV` and a **second** wire from the same `5V` pin to the LCD `VCC`. Do not
  chain `5V -> HV -> VCC`: the module would not be powered.
- If the LCD is powered from a separate 5 V supply, `HV` must go to **that same** 5 V (and the
  grounds must be common), otherwise the high-side levels do not match.
- `LV` must be 3.3 V and `HV` must be 5 V. Never put 5 V on `LV` or 3.3 V on `HV`.

- **All grounds must be connected**: STM32, level shifter and display. Without GND the level
  shifter does not work.
- Every pin marked `3V` on the headers P1/P2 is the same supply, any of them works for LV. Any
  `GND` pin works as well.
- This project uses **PB7/PB8**, not PB6/PB9 as on the lecture slides: on the STM32F411E-DISCO,
  PB6/PB9 are the I2C bus of the on-board audio chip and accelerometer. PB7 and PB8 are 5 V
  tolerant, so the display would also work without the level shifter.
- The I2C address is set in `lcd1602.h`: `0x27` for the PCF8574T, `0x3F` for a PCF8574AT.
- If the display is initialised but no text is visible (backlight on), turn the **contrast
  potentiometer** on the module.
- Why a level shifter is normally used and how it works:
  [docs/lcd1602-library.md](docs/lcd1602-library.md#2-wiring-with-the-level-shifter-pegelwandler).

**Display stays blank?** Test it without the level shifter: VCC to 5 V, GND to GND, SDA to PB7 and
SCL to PB8. If it works directly but not through the shifter, the shifter is the fault: check
LV = 3.3 V, HV = 5 V, **both** GND pins, and that LV1 ↔ HV1 is the SDA channel while LV2 ↔ HV2 is
the SCL channel. A lit power LED or backlight only proves VCC/GND on the module; the controller is
initialised over I2C, so without an ACK the display stays blank no matter how the contrast is set.

| Other signal | STM32 pin |
|---|---|
| LEDs green / orange / red / blue (on board) | PD12 / PD13 / PD14 / PD15 |
| User button B1 (on board) | PA0 |
| Task trace 1..4 for the logic analyser | PE11 / PE12 / PE13 / PE14 |
| USART2 TX / RX, 115200 8N1 | PA2 / PA3 |

### BMP180 wiring

The BMP180 (pressure/temperature, address `0x77`) shares I2C1 with the LCD and with it the bus
mutex. **Level warning:** the BMP180 pins are only specified up to 3.6 V, while the LCD backpack
pulls SDA/SCL to its own VCC (5 V). Either

- put the **LCD behind the level shifter** (LCD on the 5 V side, STM32 and BMP180 on the 3.3 V
  side), or
- use a BMP180 module with its own level shifter.

A direct connection to the 5 V bus is only allowed if the module explicitly supports 5 V on
SDA/SCL.

| BMP180 | Connection |
|---|---|
| VCC | 3.3 V (`3V` pin) |
| GND | GND |
| SDA | PB7 (3.3 V side) |
| SCL | PB8 (3.3 V side) |

The driver reads the chip ID (`0x55`) and the 22 calibration bytes once, then measures once per
second with `oss = 1`. The bus mutex is taken for each register transfer and released during the
conversion (about 13 ms), so the LCD keeps working. If the sensor is missing, the display shows
`BMP180: not found` and the task retries every 2 s. The temperature appears together with the
pressure in the third LCD row.

### HC-SR04 wiring

The HC-SR04 runs on 5 V and its echo output is a 5 V pulse. The trigger accepts the 3.3 V high
from the STM32.

| HC-SR04 | Connection |
|---|---|
| VCC | 5 V (`5V` pin, P2 pin 3 or 4) |
| GND | GND |
| Trig | PA15 (P2 pin 40), TIM2_CH1 |
| Echo | PC6 (P2 pin 47), TIM3_CH1 — **not directly**: 5 V output |

For the echo, use the level shifter (for example channel 3: `HV3` = echo, `LV3` = PC6) or a
1 kΩ / 2 kΩ divider to 3.3 V. PC6 is a timer input without internal pull-up.

The timers are configured at runtime by `hcsr04.c`, so a CubeMX code generation does not disturb
them:

| Timer | Setting |
|---|---|
| TIM2 (trigger) | PWM mode 1, PA15, PSC 15, ARR 59999, CCR1 10 → 10 µs high every 60 ms |
| TIM3 (echo) | PWM input, PC6, PSC 15, ARR 65535, slave reset on TI1FP1, CH1 rising, CH2 falling |
| TIM3 NVIC | priority 5 (the capture callback uses `xTaskNotifyFromISR`) |

PSC 15 assumes the 16 MHz APB1 timer clock of this project (`PSC = timer clock in MHz - 1`); the
driver computes it from `HAL_RCC_GetPCLK1Freq()` and rejects a clock that is not a multiple of
1 MHz. The CC2 interrupt sends the pulse width to the waiting task with a task notification; no
delay loop and no polling. The distance is `echo_us * (331.3 + 0.606 * T) / 2`, with `T` from the
BMP180.

### Logic analyser

Connect CH1..CH4 to PE11..PE14 and GND to GND. A trace pin is high while its task is running:

| Channel | Pin | Task |
|---|---|---|
| CH1 | PE11 | KeypadTask (a short pulse every 10 ms) |
| CH2 | PE12 | KeyTask |
| CH3 | PE13 | LedTask |
| CH4 | PE14 | ButtonTask |

With the remaining channels on PD0..PD3 you can watch the row scan: one row after the other is
pulled low. PA2 can be decoded as UART (115200 baud).

## Repository structure

```
.
├── stm32f411-freertos-keypad.ioc   STM32CubeMX configuration
├── Core
│   ├── Inc
│   │   ├── keypad.h                keypad library: core (HAL only, no RTOS)
│   │   ├── keypad_rtos.h           keypad library: FreeRTOS wrapper (scan task + queue)
│   │   ├── lcd1602.h               LCD driver used by the app: 20x4, gatekeeper task, I2C mutex, DMA
│   │   ├── lcd_i2c.h               older LCD library (blocking, no RTOS), not used by the app
│   │   ├── app.h                   application: message types, App_Init()
│   │   ├── mytrace.h               task-switch trace for the logic analyser
│   │   ├── FreeRTOSConfig.h        CubeMX file, trace hooks in the USER CODE sections
│   │   └── main.h, stm32f4xx_*.h   CubeMX files
│   └── Src
│       ├── keypad.c, keypad_rtos.c
│       ├── lcd1602.c, lcd_i2c.c
│       ├── app.c                   all tasks, queues, semaphore, mutex, EXTI callback
│       ├── mytrace.c
│       ├── main.c                  CubeMX file, calls App_Init() in a USER CODE section
│       └── stm32f4xx_*.c, system_stm32f4xx.c   CubeMX files
├── docs
│   ├── cubemx-setup.md             CubeMX settings step by step, with and without the .ioc
│   ├── architecture.md             tasks, queues, priorities, timing
│   ├── keypad-library.md           how to use the keypad library in other projects
│   ├── lcd1602-library.md          LCD driver lcd1602: level shifter wiring, concepts, API
│   ├── present-lcd-code.md         notes for presenting the LCD code
│   ├── present-lcd-code.de.md      the same in German
│   └── lcd-library.md              older LCD library lcd_i2c
└── tests/host                      PC unit tests for the libraries (mock HAL, mock FreeRTOS)
```

`Drivers/` and `Middlewares/` (HAL, CMSIS, FreeRTOS), the startup file and the linker script were
created by STM32CubeMX (*Generate Code*) and are committed. The STM32CubeIDE project files
(`.project`, `.cproject`) are not: CubeMX recreates them on every *Generate Code*. After cloning,
open the `.ioc` in STM32CubeMX and click **GENERATE CODE** once before building.

The application code is kept out of `main.c` on purpose: CubeMX can regenerate `main.c` at any
time, and only two lines there belong to the application (`#include "app.h"` and `App_Init();`).

## Getting started

1. Clone the repository.
2. Open `stm32f411-freertos-keypad.ioc` in STM32CubeMX and click **GENERATE CODE**, or create the
   configuration by hand. Both ways are described in
   [docs/cubemx-setup.md](docs/cubemx-setup.md). This also creates the STM32CubeIDE project files
   `.project` and `.cproject`, which are not in the repository.
3. Import the folder into STM32CubeIDE (*File > Import > Existing Projects into Workspace*),
   build and flash.
4. Wire the keypad and the LCD as shown above and press keys.

## Build and run

The project is an STM32CubeIDE project (no CMake). It is built with the GCC toolchain that comes
with STM32CubeIDE and flashed over the ST-LINK on the board (mini-USB connector) with OpenOCD.

| Tool | Used for |
|---|---|
| STM32CubeIDE | Build (also headless, without opening the IDE) and its GCC toolchain |
| OpenOCD (`brew install open-ocd`) | Flash and debug over the on-board ST-LINK |
| VS Code with *Cortex-Debug* (optional) | Editing, flashing and debugging with breakpoints |

### In STM32CubeIDE

After the first **GENERATE CODE** in STM32CubeMX (it creates `.project` and `.cproject`):
*File > Import > Existing Projects into Workspace*, select this folder, then *Project > Build
Project* and *Run > Run As > STM32 C/C++ Application*.

### From the command line or VS Code (macOS)

**1. Full build.** Needs the project files `.project` and `.cproject` from the first
**GENERATE CODE**. Runs STM32CubeIDE without a window and creates the makefiles and the firmware
`Debug/stm32f411-freertos-keypad.elf`. Needed once, and again after adding or removing source
files:

```bash
/Applications/STM32CubeIDE.app/Contents/MacOS/STM32CubeIDE --launcher.suppressErrors -nosplash \
  -application org.eclipse.cdt.managedbuilder.core.headlessbuild \
  -data "$HOME/.stm32cubeide-headless-ws" -import "$PWD" -build stm32f411-freertos-keypad/Debug
```

**2. Fast rebuild.** After the first full build, `make` in `Debug/` is enough. Put the
STM32CubeIDE toolchain first in `PATH`, because other `arm-none-eabi-gcc` installations (for
example Homebrew's) may be a different version or lack `arm-none-eabi-size` and the linker:

```bash
PATH="$(ls -d /Applications/STM32CubeIDE.app/Contents/Eclipse/plugins/*gnu-tools-for-stm32*/tools/bin | tail -1):$PATH" \
  make -C Debug -j8 all
```

**3. Flash.** Connect the board with the mini-USB cable (ST-LINK) and run:

```bash
openocd -f board/stm32f4discovery.cfg \
  -c "program {$PWD/Debug/stm32f411-freertos-keypad.elf} verify reset exit"
```

The firmware starts right after the reset. `Error: open failed` means that OpenOCD does not find
the ST-LINK: check the USB cable (it must be the mini-USB connector, not the micro-USB one).

**4. Debug (VS Code).** With the *Cortex-Debug* extension, a launch configuration with
`"servertype": "openocd"`, `"configFiles": ["board/stm32f4discovery.cfg"]`, `"rtos": "FreeRTOS"`
and `"gdbPath"` pointing to `arm-none-eabi-gdb` in the STM32CubeIDE toolchain folder from step 2
stops at `main()` and shows the FreeRTOS tasks. `.vscode/tasks.json` provides the steps above as
the tasks `Build` (default, incremental `make`), `Build (full, CubeIDE headless)`, `Clean` and
`Flash`; `.vscode/launch.json` is the matching debug configuration. `Flash` builds first, and
<kbd>F5</kbd> starts the debugger after a build.

### Troubleshooting the VS Code build

**`Build` exits with code 1 and prints `Project: file:/…/stm32f411-freertos-keypad can't be
found!`** – that is the *headless* STM32CubeIDE build, which imports an Eclipse project and
therefore needs `.project` and `.cproject`. Both are gitignored and only created by **GENERATE
CODE** in STM32CubeMX (step 2 of *Getting started*), so a fresh clone has neither: the import
finds no project and CubeIDE exits with 1. Because `Flash` has `"dependsOn": "Build"`, it never
starts afterwards, which makes flashing look broken as well. The default `Build` task does not use
Eclipse at all: it runs `make -C Debug` with the CubeIDE GCC, so it works as soon as `Debug/`
exists. Only `Build (full, CubeIDE headless)` needs the CubeMX project files, and it is needed
again only after source files were added or removed.

**`Build` stops with `Debug/makefile is missing`** – `Debug/` is build output and not in the
repository. Run **GENERATE CODE** in CubeMX, then `Build (full, CubeIDE headless)` once; from then
on the fast `Build` task is enough.

**Flashing does nothing** – check the `Build` task first: `Flash` runs only after a successful
build. Then check the cable (mini-USB, ST-LINK) and the OpenOCD output for `Error: open failed`.
`Target voltage` far below 3 V means the board is not powered.

### Seeing the output

- Keys `1`..`4` toggle the LEDs: the quickest check that the keypad wiring is right.
- The UART log (USART2, PA2/PA3, 115200 8N1) is **not** routed through the ST-LINK USB cable on
  this board. Connect a 3.3 V USB-UART adapter (adapter RX to PA2, TX to PA3, GND to GND) and open
  it with a serial terminal, for example the VS Code *Serial Monitor* or
  `screen /dev/tty.usbserial-* 115200`.

## Using the keypad library elsewhere

Copy `keypad.c/.h` (and `keypad_rtos.c/.h` for FreeRTOS) into another CubeMX project:

```c
static const keypad_pin_t rows[4] = { {GPIOD, GPIO_PIN_0}, {GPIOD, GPIO_PIN_1},
                                      {GPIOD, GPIO_PIN_2}, {GPIOD, GPIO_PIN_3} };
static const keypad_pin_t cols[4] = { {GPIOE, GPIO_PIN_7}, {GPIOE, GPIO_PIN_8},
                                      {GPIOE, GPIO_PIN_9}, {GPIOE, GPIO_PIN_10} };
static const keypad_config_t cfg = {
    .rows = rows, .num_rows = 4, .cols = cols, .num_cols = 4,
    .keymap = KEYPAD_KEYMAP_4X4,
    .debounce_ms = 20, .hold_ms = 800, .repeat_ms = 200,
    .configure_gpio = true, .settle_loops = 50,
};
static keypad_rtos_t keypad;

/* before the scheduler starts */
keypad_rtos_start(&keypad, &cfg, NULL, 10, 10, tskIDLE_PRIORITY + 3, 128);

/* in any task */
char key = keypad_rtos_wait_key(&keypad, portMAX_DELAY);
```

Details, the event API and the version without RTOS: [docs/keypad-library.md](docs/keypad-library.md).

## Using the LCD driver elsewhere

`lcd1602.c/.h` (used by this application) needs FreeRTOS and an I2C peripheral. Copy both files
into the other project and adapt only section 1 of `lcd1602.h` (I2C handle, address, display size):

```c
/* before the scheduler starts */
lcd1602_start(NULL);                         /* NULL = the driver creates the I2C bus mutex */

/* in any task - returns at once, the gatekeeper task writes the display */
lcd1602_write_line(0, "Hello");              /* whole row, padded with spaces */
lcd1602_print(1, 4, "world");                /* column 4, second row */
```

For DMA, add the I2C TX DMA channel and the I2C event/error interrupts in CubeMX, see the comment
at the top of `lcd1602.h`. Without them the driver works with blocking I2C.
Wiring, background and API: [docs/lcd1602-library.md](docs/lcd1602-library.md); notes for
presenting the code: [docs/present-lcd-code.md](docs/present-lcd-code.md) (German:
[docs/present-lcd-code.de.md](docs/present-lcd-code.de.md)).

The older `lcd_i2c.c/.h` needs no RTOS, but it waits for every transfer. Copy it into another
CubeMX project that has an I2C peripheral enabled:

```c
static lcd_i2c_t lcd;

lcd_i2c_config_t cfg = { .hi2c = &hi2c1, .cols = 16, .rows = 2 };
cfg.address = lcd_i2c_find(&hi2c1);          /* or fixed: 0x27 */

if (lcd_init(&lcd, &cfg) == LCD_OK) {
    lcd_write_line(&lcd, 0, "Hello");        /* whole row, padded with spaces */
    lcd_print_at(&lcd, 4, 1, "world");       /* column 4, second row */
}
```

Details and the use with FreeRTOS (display task with a queue): [docs/lcd-library.md](docs/lcd-library.md).

## Tests

The logic of the libraries (keypad, `lcd1602`, `lcd_i2c`) can be tested on a PC without the board.
The LCD tests feed every I2C byte into a simulated HD44780; for `lcd1602` the simulator also
checks the timing diagram (RS valid before E rises, data held when E falls):

```
make -C tests/host
```

## Third-party code

The files that STM32CubeMX generates (`main.c`, `stm32f4xx_*.c/.h`, `system_stm32f4xx.c`,
`FreeRTOSConfig.h`) are based on templates by STMicroelectronics and keep their licence terms.
