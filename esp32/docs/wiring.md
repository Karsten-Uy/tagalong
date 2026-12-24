# Wiring

**Build this in two stages.** Get a clean sine out of the DAC before adding
the ADC, so that if something is silent you know which half to look at.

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
    FE["Guitar front end (TL081)"]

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

The front-end circuit is in [plan.md §3.1a](../../docs/plan.md). It runs on
9 V, so its output goes **only to the PCM1808 through the 1 µF capacitor,
never straight to an ESP32 pin**, which can take 3.3 V at most. Join the 9 V
ground and the ESP32 ground at one point.

## Pin budget

| GPIO | Use |
|---|---|
| 15, 16, 17 | I2S: BCLK, LRCK, data out |
| 18, 21 | I2S: MCLK, data in (stage 2) |
| 1–10 | Keep free for the pots. These are the ADC1 analog inputs (skip 3, below) |
| 19, 20 | Native USB, needed for USB-MIDI |
| 43, 44 | UART: flashing and `printf` |
| 35, 36, 37 | **Do not use:** taken by the PSRAM |
| 0, 3, 45, 46 | **Avoid:** they set how the chip boots |

GPIOs 15–18 are also on the board's camera connector, so leave the camera
unplugged.

## First power-up

1. With the power off, check with a multimeter that 5V and 3.3V are not
   shorted to GND.
2. Start the sine at 0.1 amplitude, with the headphones off your ears. The
   DAC's line output is loud.
3. No sound, or only a faint hum? Check in this order: XSMT reads about
   3.3 V, then SCK to GND, then BCK and LCK
   not swapped, then DIN.
