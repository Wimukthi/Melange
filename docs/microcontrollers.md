# Microcontrollers in C

[Documentation](README.md) › Microcontrollers in C

Melange has 31 real microcontrollers and boards, from an ATtiny13A to an ESP32. You draw one into your circuit like any
other chip, write its program in C, and both run together: the program reads the voltages of your circuit, and its pins
drive real loads through the resistance that a real pin has.

![An Arduino Uno with an LED, a button and a knob](images/mcu.png)

- [Your first program](#your-first-program)
- [The chips](#the-chips)
- [The program editor](#the-program-editor)
- [What a program can use](#what-a-program-can-use)
- [How close to a real chip it is](#how-close-to-a-real-chip-it-is)
- [Adding a chip of your own](#adding-a-chip-of-your-own)

## Your first program

1. In the palette under **Digital**, click **Arduino Uno** and place it.
2. Connect its **GND** pin to a ground. The board gets its power from USB, so nothing else is needed.
3. From **D9** draw a resistor of 330 Ω and an LED to ground.
4. **Double-click the Uno.** The program editor opens. It already has a program that blinks the LED on the board.
5. Change it to this:

   ```c
   const int led = 9;

   void setup() {
     pinMode(led, OUTPUT);
   }

   void loop() {
     digitalWrite(led, HIGH);
     delay(100);                  // milliseconds
     digitalWrite(led, LOW);
     delay(400);
   }
   ```

6. Press **Upload** (**Ctrl+U**), then **Run** in the main window. The LED flashes twice a second.

Change a number and press Upload again: the chip starts anew with the new program. The
[examples](examples.md#microcontroller-and-control) show fourteen more, from a traffic light to two boards that talk to each other.

> **It does nothing?** Look at the line at the bottom of the editor. It says whether the chip runs, waits for a supply, is held
> in reset, or stopped, and why.

## The chips

The palette has the Arduino Uno and **More micros…**, which lists them all. The part search (**Ctrl+F**) finds them by name or
by words such as *avr*, *pic*, *stm32* or *board*.

| Family | Bare chips | Boards |
|---|---|---|
| **AVR** (8 bits) | ATmega328P, ATmega8, ATmega32, ATtiny85, ATtiny13A, ATtiny84A, ATtiny2313, ATtiny412, ATtiny1614 | Arduino Uno, Nano, Leonardo |
| **PIC** (8 bits) | PIC12F675, PIC16F84A, PIC16F628A, PIC16F877A, PIC16F887, PIC18F2550, PIC18F4550 | |
| **8051** (8 bits) | AT89S51 | |
| **MSP430** (16 bits) | MSP430G2553 | |
| **ARM Cortex-M** (32 bits) | STM32F030F4P6, STM32F103C8T6, STM32G030F6P6 | Blue Pill, Black Pill, Raspberry Pi Pico |
| **RISC-V** (32 bits) | CH32V003F4P6 | ESP32-C3 DevKit |
| **Espressif** (32 bits) | | ESP32 DevKit, NodeMCU (ESP8266) |

**A board** is powered from its USB socket. Its 5V and 3V3 pins feed your circuit; connect a GND to the circuit's ground.

**A bare chip needs a supply:** 5 V or 3.3 V between VCC (or VDD) and GND (or VSS), as its datasheet says. Without one it waits.
Where a chip runs from a crystal, its frequency is the part's **Clock** setting; the crystal itself is not drawn.

Pins you do not use may stay open.

## The program editor

A double click on the chip opens it, and so does **Edit the program…** in its right-click menu. It is a window of its own, so it can stay
open beside the circuit, or on a second monitor.

![The program editor](images/code-editor.png)

- **Colours and line numbers.** Words of C, functions, pins, numbers and comments each have their colour, in every colour scheme.
- **Suggestions while you type.** The list has the functions, the chip's pins and registers, and the names of your own program.
  **Tab** or **Enter** takes one, **Ctrl+Space** opens the list.
- **Help with values.** Inside the brackets of a call, a line shows what each value means.
- **Point at a word** to read what it is.
- **Mistakes are marked while you type,** with a sentence that says what is wrong. **F8** goes to the next one.
- **Problems** and **Serial** are below the program. Serial shows the text that the program sends.
- **Pins, Functions, Programs** at the right:
  - *Pins* shows every pin, what it can do and its voltage at this moment. A click writes its name.
  - *Functions* lists all you can call.
  - *Programs* has ready ones to begin with. Only those that work with your chip are shown.
- **Upload** puts the program into the chip and starts it. Until then the chip goes on with the one before. One Ctrl+Z in the
  circuit takes an upload back.

| Key | Does |
|---|---|
| **Ctrl+U**, **F5** or **Ctrl+Enter** | upload |
| **Ctrl+Space** | suggestions |
| **F8**, **Shift+F8** | next, previous mistake |
| **Ctrl+F**, **Ctrl+H** | find, replace |
| **F3**, **Shift+F3** | find next, previous |
| **Ctrl+/** or **Ctrl+K** | make the lines a comment, or undo that |
| **Tab**, **Shift+Tab** | indent the selected lines, or less |
| **Alt+Up**, **Alt+Down** | move the lines |
| **Ctrl+D** | write the line once more below |
| **Shift+Delete** | delete the line |
| **Ctrl+L** | select the line |
| **Ctrl+Z**, **Ctrl+Y** | undo, redo |
| **Ctrl +**, **Ctrl −**, **Ctrl+0** | larger, smaller, normal text |
| **Ctrl+S** | upload, and save the circuit |
| **Ctrl+O**, **Ctrl+Shift+S** | open a sketch, save the program as one |

The program is kept in the circuit's `.ohm` file, so whoever gets the file has it too.

If you have [set up an AI](ai.md), **Write it for me…** in the chip's right-click menu [writes a program](ai/write.md) from your own words and
tries it on a copy of your circuit.

## Your own Arduino sketches

A sketch that you have as a file runs in Melange as it is:

- **Drop the `.ino` file on Melange's window,** or open it with **Ctrl+O**. It goes into the selected chip, or into the only one on the
  sheet; when there is none, a new Arduino Uno is placed for it. Your circuit stays as it is around it.
- **Or press Open… in the program editor.** There the sketch waits until you press **Upload**, and **Undo** brings your program back.

A sketch with several tabs comes in whole: the other `.ino` files of its folder, its own headers and its `.cpp` files become one
program, and a line like `// ---- Motor.ino ----` shows where each begins. As in the Arduino IDE, the folder has to have the name of the main file.

**Save…** writes the program as a sketch of its own, for the Arduino IDE and the real board. If something in a sketch cannot be simulated, the editor
marks the line and says why; the program before goes on running until that is solved.

![A sketch with a servo, opened from its file](images/sketch.png)

### Libraries

| `#include` | What it does here |
|---|---|
| `<Servo.h>` | real pulses every 20 ms, 544 to 2400 µs, on any pins |
| `<LiquidCrystal.h>` | drives all the pins of a text display (HD44780) with the right times; look at them with probes |
| `<SoftwareSerial.h>` | sends and receives real bits on any two pins |
| `<EEPROM.h>` | bytes that stay through a reset, and start at 255 when the simulation starts anew |
| `<Stepper.h>` | stepper motors on 2 or 4 wires |

They are plain files in `lib\Code\Libraries` beside the program, written like any Arduino library, so you can read them. **A library of your own**, or
a simple one from the internet, goes into `Documents\Melange\Code\Libraries` as one `.h` file; every program can include it from the next start on.

`Wire`, `SPI`, WiFi, and the libraries built on them, such as those for OLED displays and most sensor boards, are not there yet, because the parts of the chip that they
use are not simulated.

## What a program can use

A program has `setup()` and `loop()`, as with Arduino, or a `main()`, as with every other chip. Use whichever you like, on any chip.

### Functions

| For | Functions |
|---|---|
| Pins | `pinMode`, `digitalWrite`, `digitalRead` |
| Voltages and PWM | `analogRead`, `analogWrite`, `analogReadResolution`, `analogWriteResolution`, `analogWriteFrequency` |
| Time | `delay`, `delayMicroseconds`, `delayCycles`, `millis`, `micros` |
| Sound and pulses | `tone`, `noTone`, `pulseIn` |
| Shift registers | `shiftOut`, `shiftIn` |
| Interrupts | `attachInterrupt`, `detachInterrupt`, `interrupts`, `noInterrupts`, `everyMicros` |
| Serial | `Serial.begin`, `print`, `println`, `write`, `available`, `read`, `peek`, `flush`, `parseInt`, `parseFloat`, `readString`, `readStringUntil`, `readBytes`, `setTimeout` |
| Text | `String` with `length`, `substring`, `indexOf`, `toInt`, `toUpperCase`, `trim`, `replace` …; `printf`, `sprintf`, `snprintf`, `puts`, `putchar` |
| Numbers | `map`, `constrain`, `min`, `max`, `abs`, `random`, `randomSeed`, `isqrt`, and the usual ones: `sin`, `sqrt`, `pow`, `log`, `floor`, `round` … |
| Memory and characters | `strlen`, `strcpy`, `strcmp`, `memcpy`, `memset`, `atoi`, `atof`, `itoa`, `dtostrf`, `strtok`, `isdigit`, `toupper` … |

Two of them are Melange's own: **`everyMicros(1000, function)`** calls a function each 1000 µs, as a timer interrupt does on a real
chip, and **`analogWriteFrequency(20000)`** sets the PWM frequency for the pins that `analogWrite` starts after it. On a real chip you
would set timer registers for these; keep that in mind when you take a program from Melange to the bench.

### Pins

A pin has the number that Arduino gives it, and names: `13`, `LED_BUILTIN`, `A0`, `PB5`, `PA5`, `P1_0`, `PIN_PA3`. The Pins list of the editor
shows the ones of your chip.

### Registers

The port registers work as in the datasheet, so programs for the bare chips look the way they do elsewhere:

| Chip | Turn a pin on |
|---|---|
| AVR | `DDRB \|= 1 << PB5; PORTB \|= 1 << PB5;` |
| PIC | `TRISB = 0; RB0 = 1;`, with `__delay_ms(100)` |
| 8051 | `sbit led = P1^0; led = 0;` |
| STM32 | `GPIOA->ODR \|= 1 << 5;` or `HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, 1)` |
| MSP430 | `P1DIR \|= BIT0; P1OUT \|= BIT0;` |
| Raspberry Pi Pico | `gpio_init(2); gpio_set_dir(2, GPIO_OUT); gpio_put(2, 1);` |

`#include <Arduino.h>`, `<avr/io.h>`, `<xc.h>` and the other usual headers may stay in the program; what they bring is already known.

### The language

It is C99: all types with the sizes they have on that chip, pointers, arrays, structs, enums, typedefs, function pointers,
`switch`, `goto`, `static`, `volatile`, and `#define` and `#if`. Mind that `int` has 16 bits on AVR, PIC, 8051 and MSP430: `1000 * 60` is too much for it, and
the editor says so.

Of C++ it knows what sketches use: classes with constructors and one base class, `String`, references, functions of one name with different
parameters, default values, `enum class`, `auto` and `for (int x : list)`. The texts of `String` need room in the chip's RAM, as on a real one, and a program
that runs out of it stops and says so.

Not there: templates, `virtual`, `new`, operators of your own, functions that return a struct, unions, bit fields and assembler.

## How close to a real chip it is

**Simulated:**

- **Time.** Every step costs the clock cycles that such a chip needs: a division on an AVR takes far longer than on a 32-bit ARM, and
  `digitalWrite` longer than a register. The cycles are typical figures and not those of one particular compiler, so a loop without
  `delay` runs at about the right speed, not to the cycle. `delay`, `millis`, PWM, `tone` and Serial are exact to the clock.
- **Pins.** An output has the resistance of a real one, so it sags under a load; inputs have the chip's thresholds and pull-ups; some pins only pull
  low, as RA4 of a PIC or port 0 of an 8051.
- **The converter** has the chip's bits and conversion time, and measures against its supply.
- **Serial** sends real bits at the TX pin and reads them at the RX pin.
- **Supply and reset.** The chip draws its own current, stops when the supply is too low, starts anew when it comes back, and is held while its reset pin
  is active.
- **Memory.** A program that uses up the RAM, writes outside an array or divides by zero stops, and the editor shows the line.

**Not simulated:** the registers of timers, converters and serial ports (use the functions above), a chip's own interrupts such as `ISR(TIMER1_COMPA_vect)` (use
`attachInterrupt` and `everyMicros`), SPI and I²C, sleep modes, EEPROM, the watchdog, USB, Wi-Fi and Bluetooth. The editor says so when a program uses
such a register or interrupt.

**Speed:** a chip whose program waits in `delay` costs almost nothing. One that never waits is worked out step by step; at 240 MHz that can be
slower than real time.

## Adding a chip of your own

A chip is text in a `.lib` file, nothing is built into the program. All of Melange's are in `lib\Microcontrollers.lib`; copy one that is
similar to a file in `Documents\Melange\Libraries`, change it, and it appears in the part search. This is a complete one:

```spice
* A small made-up microcontroller with six pins. This line is its description in the part search.
.subckt MYCHIP pa0 pa1 pa2 rst vcc gnd params: clock=8meg
.drawing shape=box place=L0,L1,L2,R0,R1,R2 labels=PA0,PA1,PA2,RST,VCC,GND
U1 pa0 pa1 pa2 rst vcc gnd micro code=chip clock={clock}
.code chip
chip MYCHIP AVR
core int=2 pointer=2 double=4 word=1 op=1 mem=2 branch=2 call=8 mul=2 div=200 fadd=110 fmul=130 fdiv=480 io=1 digital=56
clock 8meg most=20meg
memory ram=256 flash=4096
supply least=1.8 most=5.5 current=5m at=5
pins rout=25 pullup=35k low=0.42 high=0.52 latchpulls
adc bits=10 time=104u
pwm bits=8 freq=490
serial tx=PA0 rx=PA1
pin PA0 number=0 pwm
pin PA1 number=1 adc=0
pin PA2 number=2 adc=1 pwm=976
pin RST reset
port PORTA out PA0 PA1 PA2
port DDRA dir PA0 PA1 PA2
port PINA in PA0 PA1 PA2
define LED_BUILTIN 0
define A0 1
.endcode
.ends MYCHIP
```

The **U line** lists the pins in the order of the `pin` lines, then the supply and the ground, then `micro code=` with the name of the
block. `clock=` is optional.

Each line of the **`.code` block** says one thing:

| Line | Says |
|---|---|
| `chip NAME FAMILY` | its name and family |
| `core` | the bytes of an `int`, a `pointer` and a `double`, and of a machine `word`; then the clock cycles of its operations: a simple one (`op`), reading or writing a variable (`mem`), a `branch`, a `call`, `mul` and `div`, the ones with fractions (`fadd`, `fmul`, `fdiv`), a register (`io`), and `digitalWrite` (`digital`). `op` and `mem` are for one word, so an `int` on an 8-bit chip costs twice as much. |
| `clock HZ most=HZ` | its usual and its highest clock |
| `memory ram= flash=` | in bytes |
| `supply least= most=` | the voltages it runs from; `current= at=` what it draws itself, at which voltage |
| `pins` | `rout` the resistance of an output, `pullup` that of a pull-up; `low` and `high` the input thresholds as shares of the supply. `latchpulls`: writing 1 to an input switches its pull-up on (AVR). `latchturns`: the output bit chooses pull-up or pull-down (STM32F1, MSP430). `weakhigh`: a high pin is only pulled up (8051). |
| `adc bits= time=` | the converter: bits, seconds for one conversion. `ref=` its reference in volts, without it the supply. `channels`: `analogRead(2)` is channel 2, not pin 2. |
| `pwm bits= freq=` | what `analogWrite` does |
| `serial tx= rx=` | the pins of Serial |
| `pin NAME` | a pin: `number=` for `pinMode` and the like, `adc=` its analog channel, `pwm` or `pwm=HZ` for one with a frequency of its own, `input` (only an input), `opendrain` (only pulls low), `reset` (low resets the chip) or `resethigh` |
| `port REGISTER WHAT PINS…` | a register whose bits are pins, the lowest bit first, `-` for a bit without one |
| `bits NAME REGISTER` | names for the single bits: `bits RB PORTB` gives RB0, RB1 … |
| `keep REGISTER BYTES` | a register that only keeps its value, so that programs which set it can be read |
| `define NAME VALUE` | as `#define` in every program |
| `header TEXT` | a line of C that every program begins with |

`WHAT` of a port is one of:

| Word | A bit … |
|---|---|
| `out`, `in` | is the output level; reads the pin |
| `dir`, `dirinv` | 1 makes an output; 0 makes an output |
| `dirset`, `dirclear` | writing 1 makes an output; an input |
| `set`, `clear`, `toggle` | writing 1 makes the pin high; low; turns it over |
| `setclear` | the low half sets, the high half clears (BSRR of an STM32) |
| `pullup`, `pull` | 1 switches the pull-up on; the pull up or down, as the output bit says |
| `mode2`, `pull2`, `mode4` | two or four bits for each pin (MODER, PUPDR, CRL and CRH of an STM32) |

A mistake in the file is reported when the library is read, with the line.

### Your own programs and words

The programs of the editor's list are files as well, `lib\Code\*.c`. Put your own `.c` files into **`Documents\Melange\Code`** and they appear there too.
The first comment is what the list says about it. `$LED`, `$OUT`, `$PWM`, `$ANALOG` and `$BUTTON` in a program stand for
a pin that the chip has; the program is offered for the chips that have them all.

`lib\Code\words.txt` holds the explanations and what a suggestion puts in; a `words.txt` in your folder adds to it.
