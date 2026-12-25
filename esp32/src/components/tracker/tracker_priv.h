#pragma once

/*
  The tracker's parameters, tuned in model/tempogram.ipynb. Private to the
  tracker component. Settings that depend on the device are in tracker_config_t.
*/

// Loop filter
#define LF_ALPHA          0.1f   // fraction of each phase error put into the phase
#define LF_BETA           0.005f // and into the tempo

// Phase detector
#define PD_TAU_SEC        2.0f
#define PD_CONFIDENCE_MIN 0.2f   // below this the phase error means nothing

// First lock: the last LOCK_COUNT tempos must agree
#define LOCK_COUNT        4
#define LOCK_TOL          0.02f

// Gates
#define GATE_PHASE_CYCLES 0.25f
#define GATE_TEMPO_FRAC   0.10f
#define GATE_RATIOS       {2.0f, 1.0f / 2.0f, 3.0f / 2.0f, 2.0f / 3.0f} // same music, counted differently
#define GATE_RATIO_TOL    0.03f  // for x2, x1/2, x3/2 and x2/3

// Re-lock: this long of rejects that agree with each other
#define RELOCK_SEC        3.5f
#define RELOCK_MAX_COUNT  32     // room for RELOCK_SEC of rejects
#define RELOCK_TOL        0.03f

// Enable FSM
#define ENERGY_WINDOW_SEC 1.0f
#define OFF_FRAC          0.01f
#define LEVEL_TAU_SEC     10.0f
#define WARMUP_SEC        4.0f
#define COOLDOWN_SEC      2.0f
