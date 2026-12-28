# Tempo Flow: see the tempo move, or have effects follow it

**Status: raw ideas (2026-12-24).** The only thing built is [a first plugin](../plugin/README.md) that
shows the BPM.
Tags: **[owner]** your decision or idea · **[Claude]** a proposal or a fact, not decided.

## Goal

**[owner]** An audio plugin that listens to someone play and shows how their
tempo is moving, live. It is **informative**: it indicates the flow of tempo
changes. Think about the users first, then the algorithm.

**[Claude]** "Tempo Flow", "Show" and "Follow" are working names.

## The problem

**[Claude]** It is hard to hear your own tempo move while you play. And when it
does move, tempo-synced effects stay on the DAW's fixed grid and drift off the
beat.

## The idea: two modes, one tracker

**[owner]** Two modes: one shows the tempo, the other follows it.

```
                             ┌──► Show:   live picture of the tempo, optional click
audio in ──► tempo tracker ──┤
                             └──► Follow: BPM + phase ──► delay, phaser, tremolo
```

**[Claude]**

| | Show | Follow |
|---|---|---|
| Question it answers | "What is my tempo doing?" | "Can my effects stay with me?" |
| Output | A visual | BPM and beat phase |
| Target tempo | Optional reference line | Not used |
| When unsure | Fades out | Holds the last tempo |

## Who it's for

**[Claude]**
- **Solo player at the DAW** (best fit): one clean input, practising or tracking
  without a click. Follow suits them too, if they use synced effects.
- **Band in rehearsal:** a mix shows that the band moved, not who moved it.
- **Player already on a click:** a different problem, since it needs per-note
  timing rather than tempo.

## Raw ideas

All **[Claude]** unless tagged.

### Show mode

**The visual**
- **A scrolling tempo line:** rises when you speed up, falls when you slow down.
  It shows the shape of the change, not just the current number.
- **Strobe tuner for tempo:** stripes drift right when you're faster than the
  reference, left when slower, and stand still when you match it. Readable out of
  the corner of your eye.
- Neutral words ("faster" / "slower") and neutral colours. No red and green, no
  score: a planned speed-up or ritardando isn't a mistake.
- Ignore changes under about ±2%, so normal wobble doesn't look like movement.
- Fade out when unsure, so stillness always means "steady".

**The reference**
- By default, your own settled tempo.
- **[owner]** Optionally, a target tempo you set.
- Type the target, tap it, or take the DAW's tempo.
- Different targets per song section.

**The click**
- **[owner]** Optional, once the tracker is confident, to help people get started
  with one.
- Offer it, don't start it. It comes in on the player's beat.
- Fixed at the target or settled tempo. If it followed the player, it would hide
  the movement.
- Optional drop-outs: it goes silent for a bar or two, then comes back.
- Keep it out of recordings: headphones, and mute on export.

**After the take**
- A tempo curve over the waveform: "120 → 125 from 0:26".
- Patterns over many takes: "choruses usually run faster".
- Hand the same beat data to the [tempo map](plan-tempo-map.md): keep the
  movement, and make the grid follow it.

### Follow mode

**[owner]** Feed the detected BPM and phase to other plugins that need them, such
as delay and phaser.

The catch: synced effects take their tempo from the DAW, and the standard plugin
formats [don't let a plugin set it](https://forum.juce.com/t/setting-tempo-bpm-from-the-plugin/59803).
Ways round that:
- **Host the effects inside this plugin** (suggested): load a delay or phaser and
  [give it our own playhead](https://forum.juce.com/t/juce-vst3-host-with-tempo-driven-plugins/65995)
  with the detected BPM and position. The rest of the project is untouched. Cost:
  plugin scanning, windows and saved state.
- **Built-in delay and tremolo:** simplest, but not the user's favourite effects.
- **Sync the whole DAW** by MIDI clock or Ableton Link: everything follows, not
  just one effect. Studio One Pro 7 is [reported to support Link](https://frontendaudio.com/blog/introducing-presonus-studio-one-pro-7-music-production-software)
  (untested); whether it follows MIDI clock is **unconfirmed**.
- **MIDI control:** BPM as a knob value, and a note per beat to restart an LFO.
  Fiddly, and only where the effect allows it.

What each effect needs:
- **Delay:** BPM only, changed slowly, since jumps in delay time can click or bend
  the pitch.
- **Phaser or tremolo:** BPM and phase, with corrections spread out.
- **Bar-long sweeps:** where bar 1 is. The tracker doesn't know, so the player
  taps it.

This is close to the [pedal](plan-tempo-pedal.md) as a plugin, so most of the
tracking carries over.

### Wilder

- A buzz on the wrist or foot instead of a visual.
- Follow drives other things: lights, visuals, a drum machine.
- Compare against a reference recording's tempo curve instead of one number.
- One instance per track, to see who is pulling the band.

## Does this already exist?

**[Claude]** **Show mode: partly, as phone apps.** Checked 2026-12-24 from store
pages, not by using them.

| Product | Form | Target tempo | Rushing / dragging visual | Click |
|---|---|---|---|---|
| [BeatMirror](https://apps.apple.com/app/id1086730929) | iOS app | Yes | Red "slow down", blue "speed up", green "perfect", plus a tempo graph | Count-in only |
| [Live BPM](https://apps.apple.com/app/id6480474508) | iOS app | Yes, with a tolerance band | Live chart that flashes when you leave the band | None stated |
| [Kizamu](https://apps.apple.com/app/id6762701401) | iOS / Mac app | Yes | Says on target, rushing or dragging; look not stated | Yes, and it can turn a detected tempo into a metronome |
| [liveBPM](https://apps.apple.com/us/app/-beat-detector/id554766778) | iOS app | A range only | Tempo curve | None stated |
| [Tempi](https://apps.apple.com/us/app/tempi-bpm-beat-tracking/id1257590915) | iOS / Mac app | Not stated | BPM graph | None stated |
| [Timing Judge](https://www.kvraudio.com/product/timingjudge-by-timing-judge) | Windows VST3, in testing | Unclear | Measures each guitar note against the beat | Unclear |

- BeatMirror is the closest on the visual, and Kizamu on the click.
- Timing Judge is the closest plugin. Its row comes from search results only: its
  [own site](https://timingjudge.netlify.app/) returned a 404.

**[Claude]** **Follow mode: the idea exists, mostly in other forms.** Checked
2026-12-24 from product pages and search results, not by using them.

| Product | Form | Follows continuously? | What follows |
|---|---|---|---|
| [Tempo Follower](https://www.ableton.com/en/live-manual/12/synchronizing-with-link-tempo-follower-and-midi) | Built into Ableton Live | Yes | The whole Live project |
| [BeatSeeker](https://www.ableton.com/en/packs/beatseeker/) | Max for Live device, $23 | Yes, made for live drums | The whole Live project |
| [Pacemaker](https://github.com/djshellshoxxx/pacemaker) | Open-source engine; plugin only planned | Yes, made for live drums | Anything on Link, MIDI clock or OSC |
| [Stark, Plumbley and Davies, 2007](https://zenodo.org/records/1177249) | Research VST plugins; no download found | Real-time beat tracking | Their own delay, tremolo, vibrato and auto-wah |
| [CLOCKstep:MULTI](https://jmkmusicpedals.com/products/clockstep-multi) * | Hardware box | Yes, "Follow Beat" | Gear on MIDI clock or analog sync |
| [Gamechanger AUTO Delay / Chorus](https://gamechangeraudio.com/auto/) | Pedals, $329 each | No, only while you hold both switches | Its own effect |
| [TC Nova Delay](https://forum.loopypro.com/discussion/67760/delay-app-plugin-with-tempo-detection-from-audio-signal-like-tc-nd-1-nova-delay) * | Pedal | No, only while you hold the tap switch | Its own delay |

\* From search results or a forum post only.

- The 2007 paper is the closest to Follow mode. It also covers the pedal's delay
  and tremolo, so **read it first**.
- The continuous products are mostly made for drums, and move a whole project or
  rig.
- The guitar pedals only listen when asked.

**What I didn't find for Follow mode:**
- a current plugin that follows one player and drives other people's effects,
  leaving the rest of the project alone;
- a pedal that keeps following a guitar without a switch being held.

**What I didn't find for Show mode:**
- a DAW plugin that shows tempo drift against a reference;
- a strobe-style tempo display.

This was a quick search, so "not found" doesn't mean it doesn't exist.

## What changes from the pedal algorithm

**[Claude]** Follow can start from the pedal's tracker as it is. Show reuses the
front end of [tempogram.ipynb](../model/tempogram.ipynb), with these differences:

| Pedal | Show mode |
|---|---|
| Has to work out the tempo | If a target is set, half/double-time errors are easier to catch |
| Follows the player | Compares the player with a steady reference |
| 8 s window, which steers a tracker that keeps its own beat | A live visual needs a faster signal |

A quick run of the current pipeline (2026-12-24, not a full evaluation):
- On synthetic 100 → 104 BPM over 10 s, the reading ran **about 5 s late**.
- Steady real playing (the 90 BPM clip) wandered about ±1%.
- With 15 ms of random timing error at a steady 100 BPM, it read 95 for several
  seconds. That false reading would need fixing.

Possible way round the lag (untested): run the I/Q phase detector against a fixed
beat at the reference tempo. If the player is faster, their notes slide earlier
and earlier against it, and that slide drives the visual.

## Open questions

- **[Claude]** Show overlaps with BeatMirror and Kizamu. Is having both modes in
  the DAW the real reason for this to exist?
- **[Claude]** Scrolling line, strobe, or both?
- **[Claude]** Can both modes run at once (watch the tempo while effects follow)?
- **[Claude]** Does watching a visual distract people from playing?
- **TODO [owner]** Which mode comes first?
- **TODO [owner]** Who is the first user: solo player, or band?
- **TODO [owner]** Is this a side idea for after the Jan 3 pedal sprint?

## Cheapest next steps

**[Claude]**
1. Try BeatMirror and Kizamu for an evening, and note what annoys you.
2. **Show:** record a few players without a click, ask where the tempo moved, then
   show them the curve. Does it match what they felt?
3. **Show:** test the phase idea in the notebook on the rushing clip.
4. **Follow:** render a delay offline from the tracker's BPM on that clip. Does it
   sound better than the same delay at a fixed tempo?
