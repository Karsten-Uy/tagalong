

# Real Time Operating System (RTOS)
software that decides which function runs a a specified time, without it everything runs in a while loop
- write like set up once → loop forever → sleep until there's work → do the work.

each task is then given its own loop and priority, the RTOS can pause the less important task for the important one
- Real-time = predictably on time

# Core structure

Sources:
- http://www.rossbencina.com/code/real-time-audio-programming-101-time-waits-for-nothing

## How audio is sent to and from the DAC/ADC

Sent in buffers of something like 256 samples
- latency = buffer_size / sampling_rate
  - E2E latency (uncluding though the codec) should be around 8ms
  - buffer size around 5ms is reasonable

NEED to process code faster than buffer period
- and it NEEDS to be predictable, so no blocking or inefficent code
  - so nothing that reads to disk, grabs a lock
    - so do NOT lock the data structures used by the GUI
  - ALOT of standard library stuff falls into this category
  - exception is waiting for the next I2S block
  - do NOT allocate memory, they use a lock and take ALOT of time to access data
    - so pre allocate data for the audio thread
  - TLDR avoid library code unless it has clear timing guarantees
  
How to communicate with other threads
- use lock free FIFO queues to communicate between real time and non-real time threads



