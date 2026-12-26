

# Debug numbers

## Pre PLL at c7f37e2
93.0 click
- sub 5ms offset between esitmated click and actual click
  - No significant phase jumps, just a straight line
- very stable at 93 BPM

93.5 click
- sub 5ms offset between esitmated click and actual click
  - No significant phase jumps, just a straight line
- very stable at 93.5 BPM

93_pause_120, guitar playing at 93 BPM, then a pause, then 120
- tempo started to get unstable on actual guitar, with phase correction everywhere, but it hovered aboutn the expected values (93 and 120)
- the click felt off for a while at the strat then stablelized afterwards
![alt text](image.png)
![alt text](image-1.png)

## On the board

Measured by `make esp32/integration_tests/timing_test` on the ESP32-S3 at 240 MHz. These are the longest times over 15 s of made-up audio at 100 BPM, running nothing else.

| Part | Time available | Debug build (`-Og`) | Optimised (`-O2`) | `-O2` and internal memory |
| --- | --- | --- | --- | --- |
| Novelty | | 3468 us | 2906 us | 1801 us |
| Tracker | | 34 us | 39 us | 38 us |
| Novelty + tracker, every frame | 5805 us | 3502 us (60%) | 2940 us (51%) | **1833 us (32%)** |
| Tempogram, every 64 frames | 371519 us | 45293 us (12%) | 16004 us (4%) | **15277 us (4%)** |

- the limit is 50% of the time available, so the first two builds failed on the novelty, the second one only just
- moving the novelty and tempogram from external to internal memory made the slowest frame 38% faster
- the tracker followed the beat at 100.0 BPM

| Part | Memory |
| --- | --- |
| Novelty | 24.7 KB |
| Tempogram | 27.7 KB |
| Tracker | 1.3 KB |

## C against the Python model

Measured by `make esp32/model_tests/<name>`. The model uses `double` and the firmware `float`, so tiny differences are expected.

| Part | Compared on | Largest difference |
| --- | --- | --- |
| Novelty | 3 recordings and made-up notes, 5 s each | 0.0001, where peaks are 23 to 154 |
| Tempogram | 3 recordings of up to 40 s and a 60 s made-up song | 0.004 BPM, 0.000002 of a beat (not counting the first 4 s of playing) |
| Delay | Made-up notes, 5 sets of settings, 31 s in all | 0.0003, where full volume is 1 (not counting while the time glides to a new tempo) |
| Tremolo | Made-up notes, 4 sets of settings, 28 s in all | 0.0004, where full volume is 1 |
| Tracker | 4 made-up songs, 130 s each | 0.0001 BPM, 0.00002 of a beat, every beat on the same frame |
