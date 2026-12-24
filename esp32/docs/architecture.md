

# Hardware

```
guitar → TL081 op-amp → PCM1808 ──I2S──► ESP32-S3 ──I2S──► PCM5102 → out
         buffer/gain     ADC              runs your code      DAC
                                             └──USB──► MIDI clock to DAW
```

ESP32-S3 specs
- 2 CPU cores, 240MHz each, fast float slow double
- 512 KB internal RAM
- 8 MB PSRAM slower RAM, use for delay line

# RTOS

ESP-IDF

## Threads by priority

1. Audio Processing
2. Tempogram Thread
3. GUI/hardware interface

## Code Structure

- split into apps and drivers,
  - apps interact in the high level
  - drivers interact with the hardware iteself, they are a HAL 
    - ONLY DRIVERS CAN HAVE FreeRTOS or ESP-IDF headers

