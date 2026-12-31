#pragma once

/*
  Settings of the output that are tuned by ear. Private to the output component.
*/

#define OUTPUT_FADE_SEC  0.02f // how fast a new gain or mode fades in, so that it does not click
#define LIMIT_KNEE       0.7f  // the sound is not changed below this. Above it, it is rounded off
