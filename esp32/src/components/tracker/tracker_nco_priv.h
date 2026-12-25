#pragma once
#include <stdbool.h>

/**
  The tracker's beat clock (NCO). Private to the tracker component.

  Phase is in cycles: 0 is on a beat, and it climbs to 1 at bpm / 60 per second.
  Read phase and bpm directly; change them only through the functions below.
*/
typedef struct {
    // Settings
    float frame_sec;     // seconds per frame
    float tempo_min_bpm;
    float tempo_max_bpm;

    // State
    float phase; // cycles since the last beat; can leave 0 to 1 after a correction
    float bpm;   // 0 = stopped
} tracker_nco_t;

/**
  Initialize an NCO.

  @param nco            The NCO
  @param frame_sec      Seconds per frame, above 0
  @param tempo_min_bpm  Lowest tempo tracker_nco_adjust_bpm can reach, above 0
  @param tempo_max_bpm  Highest tempo tracker_nco_adjust_bpm can reach
 */
void tracker_nco_init(tracker_nco_t *nco, float frame_sec, float tempo_min_bpm,
                      float tempo_max_bpm);

/**
  Advance by one frame. Does nothing while stopped.

  @param nco  The NCO
  @return true if a beat fell inside this frame; never more than one per frame
 */
bool tracker_nco_tick(tracker_nco_t *nco);

/**
  Start, or jump to a new beat. No glide from the old one.

  @param nco    The NCO
  @param phase  New phase in cycles; wrapped to 0 to 1
  @param bpm    New tempo, above 0; not limited to the tempo range
 */
void tracker_nco_lock(tracker_nco_t *nco, float phase, float bpm);

/**
  Stop. No beats until the next tracker_nco_lock.
 */
void tracker_nco_reset(tracker_nco_t *nco);

/**
  Nudge the phase. Not wrapped, so that no beat is skipped or repeated: past 1
  the beat comes on the next tick, and below 0 it just comes later.

  @param nco           The NCO
  @param delta_cycles  Amount to add; positive makes the next beat earlier
 */
void tracker_nco_adjust_phase(tracker_nco_t *nco, float delta_cycles);

/**
  Nudge the tempo, limited to the tempo range. Does nothing while stopped.

  @param nco        The NCO
  @param delta_bpm  Amount to add
 */
void tracker_nco_adjust_bpm(tracker_nco_t *nco, float delta_bpm);

/**
  @return true from tracker_nco_lock until tracker_nco_reset
 */
bool tracker_nco_is_running(const tracker_nco_t *nco);
