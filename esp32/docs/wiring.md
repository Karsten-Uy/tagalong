# Wiring

**Build this in stages.** Get a clean sine out of the DAC before adding
the guitar, so that if something is silent you know which half to look at. The
controls (stage 3) need only stage 1, so they can come before the guitar.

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
        DL["Line out L"]
        DR["Line out R"]
        DG["Line out G"]
    end

    OUT["OUT: amp, speaker or audio interface"]
    CLICK["CLICK: headphone amp or mixer"]

    E5V -->|power| DVIN
    EGND --- DGND
    EGND --- DSCK
    E15 -->|bit clock| DBCK
    E16 -->|left/right clock| DLCK
    E17 -->|audio data| DDIN
    DA3V3 -->|unmute| DXSMT
    EGND --- DCFG
    DL -->|pedal output| OUT
    DR -->|click only| CLICK
    DG ---|ground| OUT
    DG ---|ground| CLICK
```

| ESP32-S3 | PCM5102 | Signal | Notes |
|---|---|---|---|
| 5V | VIN | Power | Check the label on your module first |
| GND | GND | Ground | |
| GND | SCK | – | Grounded so the DAC makes its own master clock from BCK |
| GPIO 15 | BCK | Bit clock (BCLK) | 2.67 MHz at 41.667 kHz with 32-bit slots |
| GPIO 16 | LCK | Left/right clock (LRCK, WS) | 41.667 kHz |
| GPIO 17 | DIN | Audio data, ESP32 → DAC | |

### Outputs

Each output is its own mono jack.

| DAC line out | Connect to | Sound |
|---|---|---|
| L | Tip of the OUT jack | The pedal's output: guitar with effects |
| R | Tip of the CLICK jack | Only the click |
| G | Sleeve of both jacks | Ground |

- **Keep L and R apart.** Never join them, or the two outputs drive each other.
- **This is Split mode,** the one at power-on. A short press of Level switches to Mixed, where OUT
  plays the click too. CLICK always plays only the click.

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

## Stage 2: add the guitar

The stage 1 wires stay as they are. The guitar goes through an op-amp into the **ESP32's own ADC**,
on GPIO 1.

```mermaid
flowchart LR
    JACK["Guitar jack"]
    OP["Op-amp (LM358P)"]
    RC["1 kΩ, with 10 nF to GND"]

    subgraph ESP["ESP32-S3"]
        direction TB
        E1["GPIO 1"]
        E15["GPIO 15"]
        E16["GPIO 16"]
        E17["GPIO 17"]
    end

    DAC["PCM5102 DAC module"]

    JACK -->|1 MΩ, 100 nF| OP
    OP -->|pin 7| RC
    RC --> E1
    E15 -->|bit clock| DAC
    E16 -->|left/right clock| DAC
    E17 -->|audio data| DAC
```

- **Keep the wire to GPIO 1 short,** and away from GPIO 15, 16 and 17. Their clocks leak into the
  ADC.
- **Why 41.667 kHz:** it is half of the ADC's rate. At 44.1 kHz, the leaking clocks make a steady
  hum near C3.
- **The guitar needs all of ADC1** (GPIO 1 to 10), so the pots and small buttons are on ADC2.

**The PCM1808 is not used.** The first module smoked at power-on on 2026-12-30, from its middle
capacitor. The cause is not known. Do not power a replacement until it is.

### Guitar input (LM358P)

The op-amp makes the guitar signal strong enough for the ADC. It runs from the board's 5 V, so
there is no 9 V anywhere. One LM358P holds both op-amps: **A** is a buffer, so that the guitar
keeps its treble, and **B** adds the gain.

```
POWER    ESP32 5V ──[ 100 Ω ]──┬── "5V clean" ── pin 8
                               ├──[ 100 µF ]── GND     (+ side to 5V clean)
                               └──[ 100 nF ]── GND     (close to the chip)
         GND ── pin 4

MIDPOINT 5V clean ──[ 10 kΩ ]──[ 10 kΩ ]──┬── "MID", about 1.6 V
                                          ├──[ 10 kΩ ]── GND
                                          └──[ 100 µF ]── GND  (+ side to MID)

A:       IN jack tip ──┬──[ 1 MΩ ]──[ 100 nF ]──┬── pin 3
BUFFER                 └─[ 1 MΩ ]─ GND          └──[ 1 MΩ ]── MID
         IN jack sleeve ── GND
         pin 1 ──┬── pin 2
                 ├── pin 5
                 └──[ 5.1 kΩ ]── GND

B:       pin 7 ──┬──[ 10 kΩ trim pot ]──┬── pin 6
GAIN             │                      └──[ 3.9 kΩ ]──[ 10 µF ]── GND   (+ side to 3.9 kΩ)
                 ├──[ 5.1 kΩ ]── GND
                 └──[ 1 kΩ ]──┬── GPIO 1
                              └──[ 10 nF ]── GND     (marked 103, close to GPIO 1)
```

The chip from above, with the notch at the top:

| Pin | Connects to | | Pin | Connects to |
|---|---|---|---|---|
| 1, out A | pins 2 and 5, 5.1 kΩ to GND | | 8, power | 5V clean |
| 2, − A | pin 1 | | 7, out B | trim pot, 5.1 kΩ to GND, 1 kΩ to GPIO 1 |
| 3, + A | 1 MΩ and 100 nF from the guitar, 1 MΩ to MID | | 6, − B | trim pot, 3.9 kΩ |
| 4, GND | GND | | 5, + B | pin 1 |

- **The 1 MΩ before the 100 nF:** halves the signal, together with the 1 MΩ to MID, so that a loud
  guitar at full volume does not clip. If the loudest pickup still clips, put another 1 MΩ in a row
  with it, which cuts the signal to a third.
- **Trim pot:** use the middle leg and one outer leg, and join the unused outer leg to the middle.
  The gain of B is 1 + (pot / 3.9 kΩ), so 1 to 3.6, or 0.5 to 1.8 with the halving. Start at the lowest,
  which reads about 0 Ω between pins 6 and 7 with the power off. The hardest strum should peak
  around -6 dB in `audio_in_test`.
- **Why 1.6 V:** the LM358P's output only gets to about 1.5 V below its supply, so about 3.3 V here.
  The middle of that leaves the most room both ways. The ADC measures up to about 3.1 V.
- **Why the two 5.1 kΩ:** without them the LM358P adds a small glitch each time its output changes
  from pushing to pulling current. They leave it only pushing, except on the loudest peaks.
- **No capacitor between pin 7 and the 1 kΩ:** the ADC cannot measure below 0 V, so it needs the
  1.6 V. The firmware takes it off.
- **The 100 µF at MID:** keeps MID steady. Anything from 10 µF works. MID takes a few seconds to
  settle after power-on.
- **The values are not exact:** 20% off is fine. Only the three 10 kΩ at MID should be alike.

**Check before connecting GPIO 1,** with no guitar plugged in:

| Measure to GND | Expect |
|---|---|
| Pin 8 | 4.5 to 5 V |
| MID | 1.5 to 1.7 V |
| Pins 1 and 7 | 1.5 to 1.9 V, both nearly the same. **Never above 3.3 V** |

**Do not swap in an MCP602 or MCP6022.** Their output can reach 5 V, which can damage GPIO 1.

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
| GPIO 11 | Mix |
| GPIO 12 | Feedback |
| GPIO 13 | Depth |
| GPIO 14 | Note |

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
| GPIO 4 | Tremolo |
| GPIO 5 | Tap / Hold |
| GPIO 6 | Click |

### LEDs

GPIO → resistor → long leg; short leg → GND.

| ESP32-S3 | LED | Colour | Resistor |
|---|---|---|---|
| GPIO 42 | Delay | blue | 100 Ω |
| GPIO 41 | Tremolo | red | 330 Ω |
| GPIO 40 | Click | green | 100 Ω |
| GPIO 39 | Beat | yellow | 330 Ω |
| GPIO 38 | Hold | green | 100 Ω |
| GPIO 47 | Slower | white | 100 Ω |
| GPIO 2 | Faster | white | 100 Ω |

Blue, white and many green LEDs need about 3 V, which leaves only 0.3 V for the resistor, so they
get a small one. If one is still too dim, use another colour. The board's own IO2 LED lights up
with Faster. Beat may glow faintly during
start-up, because the chip pulls GPIO 39 up until the firmware takes over.

### Small buttons

Five buttons on one pin. Each connects GPIO 18 to GND through its own resistor, which gives its own
voltage:

```
3.3V ──[ 10 kΩ ]──┬── GPIO 18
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
| GPIO 7 | DIO |

**VCC must be 3.3 V, not 5 V.** The module can pull CLK and DIO up to its VCC, and 5 V can damage
the ESP32's pins.

## Power

**One USB cable powers everything.** It is also used for flashing or MIDI. Without a laptop, use a
phone charger or a power bank.

```mermaid
flowchart LR
    USB["USB: laptop, charger or power bank"] --> ESP["ESP32 board"]
    ESP -->|5V| DAC["DAC"]
    ESP -->|"5V through 100 Ω"| OP["LM358P"]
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
| Free after the DAC, USB and the pins to avoid | 1, 2, 4–14, 18, 21, 38–42, 47, 48 | 22 |
| Used by the guitar | 1 | 1 |
| Used by the controls and display | 2, 4–7, 9–14, 18, 38–42, 47 | 18 |
| **Left over** | **8, 21, 48** | **3** |

GPIO 48 also drives the RGB LED on the board, so it is best as an output. Use 21 for the relay
bypass later.

In the order of the board's pins, from the end with the antenna:

| Left side | Use | Right side | Use |
|---|---|---|---|
| 3V3 | 3.3 V supply | 43 | UART: flashing and `printf` |
| EN | – | 44 | UART |
| **4** | Tremolo switch | **1** | **Guitar** |
| **5** | Tap / Hold switch | **2** | Faster LED |
| **6** | Click switch | **42** | Delay LED |
| **7** | Display DIO | **41** | Tremolo LED |
| **15** | I2S bit clock to the DAC | **40** | Click LED |
| **16** | I2S left/right clock to the DAC | **39** | Beat LED |
| **17** | I2S data to the DAC | **38** | Hold LED |
| **18** | Small buttons | 37, 36, 35 | **do not use:** PSRAM |
| 8 | *spare* | 0 | avoid: boot |
| 3 | avoid: boot | 45 | avoid: boot |
| 46 | avoid: boot | 48 | *spare* |
| **9** | Display CLK | **47** | Slower LED |
| **10** | Delay switch | 21 | *spare* |
| **11** | Mix pot | 20, 19 | native USB, for USB-MIDI |
| **12** | Feedback pot | GND | ground |
| **13** | Depth pot | | |
| **14** | Note pot | | |
| 5V | 5 V supply | | |

The guitar has to stay on GPIO 1–10, which belong to ADC1, and the pots and small buttons on
GPIO 11–18, which belong to ADC2. The other pins can be swapped if the wiring is easier: change them
in `app_config.h` too.

## First power-up

1. With the power off, check with a multimeter that 5V and 3.3V are not
   shorted to GND.
2. Start the sine at 0.1 amplitude, with the headphones off your ears. The
   DAC's line output is loud.
3. No sound, or only a faint hum? Check in this order: XSMT reads about
   3.3 V, then SCK to GND, then BCK and LCK
   not swapped, then DIN.
