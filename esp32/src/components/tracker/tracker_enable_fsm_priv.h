#pragma once
#include "tracker.h"

/**
  Decides whether somebody is playing, from the novelty energy. Private to the
  tracker component.

  Starts when the energy stays above a fixed level. Stops when it stays far
  below how loud the playing was, so ringing strings count as stopped.
*/
typedef struct {
    float on_level;      // energy that counts as playing
    float off_frac;      // below this fraction of the playing level counts as stopped
    float level_tau_sec; // how slowly the playing level falls; it rises at once
    float warmup_sec;    // time above on_level before PLAYING
    float cooldown_sec;  // time stopped before SILENT
    float update_sec;    // time between tracker_enable_fsm_process calls
} tracker_enable_fsm_config_t;

typedef struct {
    // Settings
    float on_level;
    float off_frac;
    float a_level;          // how much of the playing level is kept per update
    int   warmup_updates;
    int   cooldown_updates;

    // State
    tracker_fsm_state_t state;
    float play_level;       // how loud the playing is
    int   count;            // updates spent in WARMUP or COOLDOWN
} tracker_enable_fsm_t;

/**
  Set up the FSM, starting in TRACKER_SILENT.

  @param fsm     The FSM
  @param config  Settings; only needs to stay valid during this call
 */
void tracker_enable_fsm_init(tracker_enable_fsm_t *fsm, const tracker_enable_fsm_config_t *config);

/**
  Take one step. Call every update_sec, even while silent: the timers count calls.

  @param fsm     The FSM
  @param energy  Novelty energy now, from tracker_energy_get
  @return The new state, also in fsm->state
 */
tracker_fsm_state_t tracker_enable_fsm_process(tracker_enable_fsm_t *fsm, float energy);
