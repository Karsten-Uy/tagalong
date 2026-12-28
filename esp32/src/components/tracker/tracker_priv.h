#pragma once

/*
  The tracker's parameters, tuned in model/tempogram.ipynb. Private to the
  tracker component. Settings that depend on the device are in tracker_config_t.
*/

// Loop filter
#define LF_ALPHA          0.15f  // fraction of each phase error put into the phase
#define LF_BETA           0.005f // and into the tempo

// Phase detector
#define PD_TAU_SEC        2.0f
#define PD_CONFIDENCE_MIN 0.2f   // below this the phase error means nothing

// First lock: the last LOCK_COUNT tempos must agree
#define LOCK_COUNT        4
#define LOCK_TOL          0.02f

// Gates
#define GATE_PHASE_CYCLES 0.25f
#define GATE_TEMPO_FRAC   0.04f
#define GATE_RATIOS       {2.0f, 1.0f / 2.0f, 3.0f / 2.0f, 2.0f / 3.0f} // same music, counted differently
#define GATE_RATIO_TOL    0.03f  // how close to one of GATE_RATIOS, as a fraction of it

// Hold: a tempo this close to ours is not a reject while our beat still lands on the
// hits. A drum fill pulls the measured tempo off by 5 to 10%, but not the beat
#define HOLD_TEMPO_FRAC   0.12f
#define HOLD_PHASE_CYCLES 0.15f

// Re-lock: this long of rejects that agree with each other
#define RELOCK_SEC        3.5f
#define RELOCK_MAX_COUNT  32     // room for RELOCK_SEC of rejects
#define RELOCK_TOL        0.03f

// Energy Tracker
#define ENERGY_WINDOW_SEC 1.0f

// Enable FSM
#define FSM_OFF_FRAC      0.01f
#define FSM_LEVEL_TAU_SEC 10.0f
#define FSM_WARMUP_SEC    3.0f
#define FSM_COOLDOWN_SEC  2.0f
