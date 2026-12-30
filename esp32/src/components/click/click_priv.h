#pragma once

/*
  The click's parameters. Private to the click component.
*/

#define CLICK_FREQ_HZ    1000.0f // pitch
#define CLICK_TAU_SEC    0.01f   // how fast it fades out: after this long, 37% is left
#define CLICK_LENGTH_SEC 0.1f    // it has faded to almost nothing by then
