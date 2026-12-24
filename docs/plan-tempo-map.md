# Tempo map from a lead performance

**Status: idea, output format verified (2026-12-22).**
Tags: **[owner]** your decision · **[Claude]** a proposal or a fact, not decided.

## Goal

**[owner]** Make it easier to line up other instruments with ritardandos and
other natural tempo changes in a lead instrument or vocal.

## The problem

A lead part recorded freely, with no click, slows down, pushes and pulls.
Everything added afterwards (MIDI parts, loops, overdubs to a click) is laid
out on the DAW's fixed grid, so it drifts away from the lead. Making the grid
follow the lead by hand means placing tempo points beat by beat.

## The idea

Analyse the lead track and write out a **tempo map** that makes the DAW's grid
follow it. Drop the map in, and the bars and beats sit on the lead's beats, so
the other parts follow the ritardando without any further work.

```
lead audio ──► beat times ──► tempo per beat ──► tempo-map .mid ──► DAW tempo track
```

## Output format (verified in Studio One)

**[owner]** A Standard MIDI File holding only a tempo map. You place the .mid
and the audio both at bar 1.

- Format 1, 480 PPQ. The first track is the tempo map.
- **One tempo event per detected beat**, set to 60 / (time to the next beat).
- **A pickup bar for the lead-in:** a 1/4 bar whose tempo makes it last exactly
  from 0:00 to the first beat (0.8 s of silence → one beat at 75 BPM). Beat 1 of
  bar 2 then lands on the first beat of the audio.
- **The last tempo is held** after the final beat.
- An optional click track (drum notes, channel 10), used to check alignment.
- In Studio One, drop the .mid onto the **tempo track** and set the audio clip to
  **Don't Follow** tempo, so the clip isn't stretched.

Verified on 2026-12-22 with the test files in
[data/midi_test/](../data/midi_test/) (the script that generated them is not in
the repo). Studio One imported both a hand-made
ritardando map and a beat-by-beat map with a lead-in, and both stayed aligned
with their audio.

## Analysis: what changes from the pedal algorithm

**[Claude]** Keep the novelty front end of
[tempogram.ipynb](../model/tempogram.ipynb) (STFT → log compression → HWR
derivative → local-mean subtraction). Change the back end, because the pedal's
is built to *ignore* tempo change:

| Pedal (real time) | Tempo map (offline) |
|---|---|
| 8 s trailing window, so output lags about 4 s | Centred window of about 3–4 s, so no lag |
| Hold logic refuses to leave a settled tempo | Allows a smooth change, penalises jumps (Viterbi / DP) |
| One tempo per update on a 1 BPM grid | Beat times from PLP (FMP C6S3), using the tempogram phase, or DP beat tracking |
| Output: BPM | Output: beat times → 60 / IBI, lightly smoothed |

Running offline is the right shape: the audio is already recorded, and most
DAWs don't let a plugin set the host tempo anyway.

## Open questions

- **[Claude]** Test material: real recordings of ritardandos, with hand-tapped
  beat times as ground truth.
- **[Claude]** Downbeats and metre: the tool currently assumes the first beat is
  a downbeat in 4/4. Detect the metre, or let the user pick the downbeat.
- **[Claude]** Half-time or double-time beat levels: provide a ×2 / ÷2 switch.
- **[Claude]** Sparse endings (fermatas, held chords) leave few onsets. Let the
  user set the last beat by hand.
- **[Claude]** Other DAWs: Reaper, Cubase, Logic and Pro Tools should import
  tempo from .mid (untested). Ableton Live does too, according to
  [its help page](https://help.ableton.com/hc/en-us/articles/360003387979-Importing-a-tempo-map)
  (untested): drop the .mid on an Arrangement view MIDI track and accept the
  tempo import prompt. The file reportedly needs a note, or notes, spanning the
  whole length of the tempo changes, so the click track may have to stay in.
- **[owner]** Delivery: a command-line tool, or a small app that lets you drag
  the .mid straight into the DAW.
