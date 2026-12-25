#pragma once

#define TRACKER_ENERGY_MAX_FRAMES 256 // 1.5 s at 172 frames per second

/**
  How much has been played lately: the sum of novelty^2 over the last few
  frames. Private to the tracker component. Change it only through the
  functions below.
*/
typedef struct {
    int   win_frames; // window length
    int   index;      // where the next frame goes
    float squares[TRACKER_ENERGY_MAX_FRAMES]; // novelty^2, a ring buffer
} tracker_energy_t;

/**
  Set up an empty window.

  @param energy      The energy window
  @param win_frames  Window length, 1 to TRACKER_ENERGY_MAX_FRAMES
 */
void tracker_energy_init(tracker_energy_t *energy, int win_frames);

/**
  Add one frame; the oldest one drops out. Call on every frame.

  @param energy   The energy window
  @param novelty  This frame's novelty value
 */
void tracker_energy_process(tracker_energy_t *energy, float novelty);

/**
  Adds up the whole window, so call it once per update, not on every frame.

  @return Sum of novelty^2 over the window
 */
float tracker_energy_get(const tracker_energy_t *energy);
