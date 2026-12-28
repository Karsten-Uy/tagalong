# Wiring

**Build this in stages.** Get a clean sine out of the DAC before adding
the ADC, so that if something is silent you know which half to look at. The
controls (stage 3) need only stage 1, so they can come before the ADC.

Unplug USB before changing any wire.

## Stage 1: DAC only

```mermaid
flowchart LR
    subgraph ESP["ESP32-S3"]
        direction TB
        E5V["5V"]
        EGND["GND"]
        E15["GPIO 15"]
        E16["GPIO 16"]
        E17["GPIO 17"]
    end

    subgraph DAC["PCM5102 DAC module"]
        direction TB
        DVIN["VIN"]
        DGND["GND"]
        DSCK["SCK"]
        DBCK["BCK"]
        DLCK["LCK"]
        DDIN["DIN"]
        DXSMT["XSMT"]
        DA3V3["A3V3 (3.3 V out)"]
        DCFG["FMT, DEMP, FLT"]
        DOUT["Line out L / R / G"]
    end

    AMP["Powered speaker or audio interface"]

    E5V -->|power| DVIN
    EGND --- DGND
    EGND --- DSCK
    E15 -->|bit clock| DBCK
    E16 -->|left/right clock| DLCK
    E17 -->|audio data| DDIN
    DA3V3 -->|unmute| DXSMT
    EGND --- DCFG
    DOUT --> AMP
```

| ESP32-S3 | PCM5102 | Signal | Notes |
|---|---|---|---|
| 5V | VIN | Power | Check the label on your module first |
| GND | GND | Ground | |
| GND | SCK | – | Grounded so the DAC makes its own master clock from BCK |
| GPIO 15 | BCK | Bit clock (BCLK) | 2.8 MHz at 44.1 kHz with 32-bit slots |
| GPIO 16 | LCK | Left/right clock (LRCK, WS) | 44.1 kHz |
| GPIO 17 | DIN | Audio data, ESP32 → DAC | |

### DAC settings

These four pins are on the long header. On our module the solder jumpers on the
back (H1L to H4L) are all open, so the pins float and the DAC stays muted until
they are wired.

| DAC pin | Connect to | Why |
|---|---|---|
| **XSMT** | **A3V3** on the DAC | Low mutes the DAC. Check this first if there is no sound |
| FMT | GND | Selects I2S format |
| DEMP | GND | De-emphasis off |
| FLT | GND | Normal filter. High is the low-latency filter, to try later |

FMT sits between XSMT and A3V3, so keep bare metal off the neighbouring pins.

For a permanent build, bridge the jumpers instead: H3L (XSMT) to H, and H1L
(FLT), H2L (DEMP) and H4L (FMT) to L. Remove the wires first: a pin wired one
way and bridged the other shorts 3.3 V to GND.

## Stage 2: add the ADC

The stage 1 wires stay as they are. The ADC **shares both clock wires** with
the DAC, so the two always run at exactly the same rate.

```mermaid
flowchart LR
    FE["Guitar input (LM358P)"]

    subgraph ADC["PCM1808 ADC module"]
        direction TB
        AIN["L in"]
        AOUT["OUT"]
        ASCK["SCK"]
        ABCK["BCK"]
        ALRC["LRC"]
        APWR["5V and 3.3V"]
        ACFG["GND, FMT, MD0, MD1"]
    end

    subgraph ESP["ESP32-S3"]
        direction TB
        E21["GPIO 21"]
        E18["GPIO 18"]
        E15["GPIO 15"]
        E16["GPIO 16"]
        E17["GPIO 17"]
        EPWR["5V and 3.3V"]
        EGND["GND"]
    end

    subgraph DAC["PCM5102 DAC module"]
        direction TB
        DBCK["BCK"]
        DLCK["LCK"]
        DDIN["DIN"]
    end

    FE -->|1 µF| AIN
    AOUT -->|audio data| E21
    E18 -->|master clock| ASCK
    E15 -->|bit clock| ABCK
    E16 -->|left/right clock| ALRC
    E15 -->|bit clock| DBCK
    E16 -->|left/right clock| DLCK
    E17 -->|audio data| DDIN
    EPWR -->|power| APWR
    EGND --- ACFG
```

| ESP32-S3 | PCM1808 | Signal | Notes |
|---|---|---|---|
| 5V | 5V | Analog power | |
| 3.3V | 3.3V | Digital power | Sets the OUT level to 3.3 V, which is safe for the ESP32 |
| GND | GND | Ground | |
| GPIO 18 | SCK | Master clock (MCLK) | 11.29 MHz (256 × 44.1 kHz). Keep this wire short |
| GPIO 15 | BCK | Bit clock | Same GPIO as the DAC's BCK |
| GPIO 16 | LRC | Left/right clock | Same GPIO as the DAC's LCK |
| GPIO 21 | OUT | Audio data, ADC → ESP32 | |
| GND | FMT | – | Selects I2S format |
| GND | MD0, MD1 | – | Slave mode: the ESP32 supplies the clocks |

**"SCK" is wired differently on the two boards.** On the DAC it goes to GND.
On the ADC it needs the master clock from GPIO 18, or the ADC outputs nothing.

### Guitar input (LM358P)

The op-amp makes the guitar signal strong enough for the PCM1808. It runs from the board's 5 V, so
there is no 9 V anywhere. One LM358P holds both op-amps: **A** is a buffer, so that the guitar
keeps its treble, and **B** adds the gain.

```
POWER    ESP32 5V ──[ 47 Ω ]──┬── "5V clean" ── pin 8
                              ├──[ 100 µF ]── GND      (+ side to 5V clean)
                              └──[ 100 nF ]── GND      (close to the chip)
         GND ── pin 4

MIDPOINT 5V clean ──[ 18 kΩ ]──┬── "MID", about 1.75 V
                               ├──[ 10 kΩ ]── GND
                               └──[ 47 µF ]── GND      (+ side to MID)

A:       IN jack tip ──┬──[ 100 nF ]──┬── pin 3
BUFFER                 └─[ 1 MΩ ]─ GND └──[ 1 MΩ ]── MID
         IN jack sleeve ── GND
         pin 1 ──┬── pin 2
                 ├── pin 5
                 └──[ 4.7 kΩ ]── GND

B:       pin 7 ──┬──[ 10 kΩ trim pot ]──┬── pin 6
GAIN             │                      └──[ 3.3 kΩ ]──[ 10 µF ]── GND   (+ side to 3.3 kΩ)
                 ├──[ 4.7 kΩ ]── GND
                 └──[ 1 µF ]── PCM1808 "L in"
```

The chip from above, with the notch at the top:

| Pin | Connects to | | Pin | Connects to |
|---|---|---|---|---|
| 1, out A | pins 2 and 5, 4.7 kΩ to GND | | 8, power | 5V clean |
| 2, − A | pin 1 | | 7, out B | trim pot, 4.7 kΩ to GND, 1 µF to the PCM1808 |
| 3, + A | 100 nF from the guitar, 1 MΩ to MID | | 6, − B | trim pot, 3.3 kΩ |
| 4, GND | GND | | 5, + B | pin 1 |

- **Trim pot:** use the middle leg and one outer leg, and join the unused outer leg to the middle.
  The gain is 1 + (pot / 3.3 kΩ), so 1 to 4. Start at the lowest.
- **Why 1.75 V:** on 5 V, the LM358P's output only reaches about 3.5 V. The middle of that leaves the
  most room both ways, 3.5 V in all. The PCM1808 clips at about 3 V.
- **Why the two 4.7 kΩ:** without them the LM358P adds a small glitch each time its output changes
  from pushing to pulling current. They leave it only pushing, except on the loudest peaks.
- **The 1 µF:** ceramic or film, which have no + side.

**Check before connecting the PCM1808,** with no guitar plugged in:

| Measure to GND | Expect |
|---|---|
| Pin 8 | 4.7 to 5 V |
| MID | 1.7 to 1.8 V |
| Pins 1 and 7 | 1.7 to 2.0 V, both nearly the same |

**If it sounds bad, swap in an MCP602 or MCP6022.** They have the same pins. Unplug USB, put the
new chip in the same socket, and change the 18 kΩ to 10 kΩ, which moves MID to 2.5 V. The two 4.7 kΩ
can come out. **Never give those chips more than 5.5 V.**

**To test the PCM1808 without this circuit,** connect a phone or a laptop's headphone output to
L in through the 1 µF capacitor, with the grounds joined. Start at a low volume.

## Stage 3: the controls

What each control does is in [plan-tempo-pedal.md §3.5](../../docs/plan-tempo-pedal.md), and the
order to build them in is in [plan-controls.md](../../docs/plan-controls.md). Add one group at a
time.

### Pots

All four are B50K. They share one supply wire, the **pot rail**:

```
3.3V ──[ 1 kΩ ]── pot rail ── one outer leg of all four pots

each pot:   other outer leg ── GND
            middle leg ──┬── its GPIO
                         └──[ 100 nF ]── GND
```

| ESP32-S3 | Pot |
|---|---|
| GPIO 4 | Mix |
| GPIO 5 | Feedback |
| GPIO 6 | Depth |
| GPIO 7 | Note |

- **Why the 1 kΩ:** the ESP32's analog input only measures up to 3.1 V. On a full 3.3 V, the last
  6% of every knob would do nothing. Four 50 kΩ pots in parallel are 12.5 kΩ, so the rail sits at
  12.5 / 13.5 × 3.3 = 3.06 V. One resistor is enough for all four.
- Turning a knob right lowers its voltage, and `driver_control` flips that in code. If only one
  knob works backwards, swap its two outer legs.
- Put each capacitor close to the ESP32.

### Footswitches

One side to the GPIO, the other to GND. No resistor: the ESP32 has pull-ups inside.

| ESP32-S3 | Footswitch |
|---|---|
| GPIO 10 | Delay |
| GPIO 11 | Tremolo |
| GPIO 12 | Tap / Hold |
| GPIO 13 | Click |

### LEDs

GPIO → resistor → long leg; short leg → GND.

| ESP32-S3 | LED | Colour | Resistor |
|---|---|---|---|
| GPIO 42 | Delay | blue | 100 Ω |
| GPIO 41 | Tremolo | red | 330 Ω |
| GPIO 40 | Beat | green | 100 Ω |
| GPIO 39 | Locked | green | 100 Ω |
| GPIO 38 | Hold | yellow | 330 Ω |
| GPIO 47 | Slower | white | 100 Ω |
| GPIO 1 | Faster | white | 100 Ω |

Blue, white and many green LEDs need about 3 V, which leaves only 0.3 V for the resistor, so they
get a small one. If one is still too dim, use another colour. Locked may glow faintly during
start-up, because the chip pulls GPIO 39 up until the firmware takes over.

### Small buttons

Five buttons on one pin. Each connects GPIO 8 to GND through its own resistor, which gives its own
voltage:

```
3.3V ──[ 10 kΩ ]──┬── GPIO 8
                  ├──[ 100 nF ]── GND
                  ├── Level ──────────────── GND
                  ├── Volume − ──[ 2 kΩ ]──── GND
                  ├── Volume + ──[ 5.1 kΩ ]── GND
                  ├── BPM − ─────[ 10 kΩ ]── GND
                  └── BPM + ─────[ 20 kΩ ]── GND
```

| Pressed | Voltage | Read it as this button when between |
|---|---|---|
| Level | 0 V | 0 and 0.30 V |
| Volume − | 0.55 V | 0.30 and 0.82 V |
| Volume + | 1.11 V | 0.82 and 1.35 V |
| BPM − | 1.65 V | 1.35 and 1.96 V |
| BPM + | 2.20 V | 1.96 and 2.68 V |
| none | 3.3 V | above 2.68 V |

This 10 kΩ goes to 3.3V itself, not to the pot rail.

### Display (TM1637)

| ESP32-S3 | TM1637 |
|---|---|
| 3.3V | VCC |
| GND | GND |
| GPIO 9 | CLK |
| GPIO 14 | DIO |

**VCC must be 3.3 V, not 5 V.** The module can pull CLK and DIO up to its VCC, and 5 V can damage
the ESP32's pins.

## Power

**One USB cable powers everything.** It is also used for flashing or MIDI. Without a laptop, use a
phone charger or a power bank.

```mermaid
flowchart LR
    USB["USB: laptop, charger or power bank"] --> ESP["ESP32 board"]
    ESP -->|5V| DAC["DAC"]
    ESP -->|5V| ADCA["PCM1808, analog side"]
    ESP -->|"5V through 47 Ω"| OP["LM358P"]
    ESP -->|3.3V| ADCD["PCM1808, digital side"]
    ESP -->|3.3V| CTRL["Pots, small buttons, display"]
```

- **Never connect 5V to 3.3V.** Both are measured from the same GND, so they do not add up. Joining
  them would push 5 V into the 3.3 V parts and can destroy the ESP32.
- **Never connect a second 5 V supply to the 5V pin while USB is plugged in.**
- A whine or hum that changes with the charger or laptop comes from the USB power. Try another one.

## Pin budget

**It all fits.** The board is a Freenove ESP32-S3-WROOM **Lite** (FNK0099), which has no camera
and no SD card, so those cannot take any pins
([its pinout](https://github.com/Freenove/Freenove_ESP32_S3_WROOM_Board_Lite)).

| | GPIOs | Count |
|---|---|---|
| Free after audio, USB and the pins to avoid | 1, 2, 4–14, 38–42, 47, 48 | 20 |
| Used by the controls | all of those except 2 and 48 | 18 |
| **Left over** | **2, 48** | **2** |

GPIO 2 also drives the small IO2 LED on the board, and 48 the RGB LED. Both are best as outputs,
such as GPIO 2 for the relay bypass later. Do not put a pot on 2.

In the order of the board's pins, from the end with the antenna:

| Left side | Use | Right side | Use |
|---|---|---|---|
| 3V3 | 3.3 V supply | 43 | UART: flashing and `printf` |
| EN | – | 44 | UART |
| **4** | Mix pot | **1** | Faster LED |
| **5** | Feedback pot | 2 | *spare* |
| **6** | Depth pot | **42** | Delay LED |
| **7** | Note pot | **41** | Tremolo LED |
| **15** | I2S bit clock, DAC and ADC | **40** | Beat LED |
| **16** | I2S left/right clock, DAC and ADC | **39** | Locked LED |
| **17** | I2S data to the DAC | **38** | Hold LED |
| **18** | Master clock to the ADC (stage 2) | 37, 36, 35 | **do not use:** PSRAM |
| **8** | Small buttons | 0 | avoid: boot |
| 3 | avoid: boot | 45 | avoid: boot |
| 46 | avoid: boot | 48 | *spare* |
| **9** | Display CLK | **47** | Slower LED |
| **10** | Delay switch | **21** | Data from the ADC (stage 2) |
| **11** | Tremolo switch | 20, 19 | native USB, for USB-MIDI |
| **12** | Tap / Hold switch | GND | ground |
| **13** | Click switch | | |
| **14** | Display DIO | | |
| 5V | 5 V supply | | |

The pots and the small buttons have to stay on GPIO 1–10, which belong to ADC1. The other pins can
be swapped if the wiring is easier: change them in `app_config.h` too.

## First power-up

1. With the power off, check with a multimeter that 5V and 3.3V are not
   shorted to GND.
2. Start the sine at 0.1 amplitude, with the headphones off your ears. The
   DAC's line output is loud.
3. No sound, or only a faint hum? Check in this order: XSMT reads about
   3.3 V, then SCK to GND, then BCK and LCK
   not swapped, then DIN.
