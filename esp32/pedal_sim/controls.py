"""What the pedal's knobs, switches and lights mean. No audio and no window, so it can be tested alone."""

import math

NOTES = [("♩", 2), ("♪.", 3), ("♪", 4), ("trip", 5)]  # name, and its number in fx_note_t

KNOB_MIX_MAX = 0.6
KNOB_REPEATS_MAX = 66   # until 60 dB quieter
KNOB_DEAD_ZONE = 0.02   # at each end, so that fully left is really 0
NOTE_OVERLAP = 0.02     # how far past a border the Note knob must go before it changes
NOTE_TURNED = 0.03      # moving the Note knob this far while Delay or Tremolo is down is on purpose

TAP_TIMEOUT_SEC = 1.5   # a longer gap starts a new count
TAP_MIN_SEC = 0.2       # a shorter one is the switch bouncing
HOLD_PRESS_SEC = 1.0    # keeping Tap / Hold down this long holds the tempo, or follows again.
                        # Click listens again, and Delay or Tremolo puts that effect first
TAP_MAX_COUNT = 5       # taps to average over
TAP_RATIO_TOL = 0.06    # how close to half or double the tracked tempo counts as correcting it
PEAK_HOLD_SEC = 2.0     # how long the input level keeps showing the loudest peak

BPM_MIN, BPM_MAX = 40, 300  # what the BPM buttons can reach
BPM_START = 120             # for the effects at power-on, until there is a beat
REPEAT_AFTER_SEC = 0.5      # holding a - or + button repeats it after this long
REPEAT_EVERY_SEC = 0.1
VOLUME_MAX, VOLUME_START = 9, 5
OUTPUT_DB_MIN, OUTPUT_DB_MAX, OUTPUT_DB_STEP = -20, 6, 2  # the output gain. 0 at power-on

DRIFT_ON = 0.006        # the slower or faster light comes on at this much drift
DRIFT_OFF = 0.004       # and goes off below this. Lower, so that it does not flicker at the limit

SETTLE_SEC = 8.0        # a tempo this steady for this long is the new normal
SETTLE_RANGE = 0.005    # steady: highest and lowest within this fraction
NEW_TEMPO = 0.08        # a sudden change this big is a new song or section, not drift

SILENT, WARMUP, PLAYING, COOLDOWN = range(4)  # tracker_fsm_state_t


def knob(turn):
    """Knob position 0 to 1, with a dead zone at each end."""
    return min(1.0, max(0.0, (turn - KNOB_DEAD_ZONE) / (1 - 2 * KNOB_DEAD_ZONE)))


def mix(turn):
    return KNOB_MIX_MAX * knob(turn)


def feedback(turn):
    """Equal turns multiply the number of repeats by the same amount."""
    turn = knob(turn)
    return 10 ** (-3 / KNOB_REPEATS_MAX ** turn) if turn > 0 else 0.0


def note_index(turn, current):
    """Which quarter of the turn the Note knob is in. Near a border it stays at current."""
    if current / 4 - NOTE_OVERLAP <= turn <= (current + 1) / 4 + NOTE_OVERLAP:
        return current
    return min(3, int(turn * 4))


class Notes:
    """The note of each effect. The Note knob sets both, or only the one whose switch is down."""

    def __init__(self):
        self.position = 0   # of the knob, as an index in NOTES
        self.delay = self.tremolo = 0
        self.pressed_at = None  # where the knob was when a switch went down

    def update(self, turn, delay_down, tremolo_down):
        """Call often. Returns True while a switch is down to set its note, and not for a press of its own."""
        any_down = delay_down or tremolo_down
        if not any_down:
            self.pressed_at = None
        elif self.pressed_at is None:
            self.pressed_at = turn

        position = note_index(turn, self.position)
        if position != self.position:
            self.position = position
            if delay_down or not any_down:
                self.delay = position
            if tremolo_down or not any_down:
                self.tremolo = position
        return any_down and abs(turn - self.pressed_at) > NOTE_TURNED


class Tempo:
    """The Tap / Hold switch and the BPM buttons.

    Held: the effects keep bpm. Otherwise they follow the tracker, and use start_bpm while it
    has no beat. Keeping the switch down holds the tempo, or follows again. Tapping 2+ times
    sets the tempo and holds it; keeping the last tap down then lets go of it again. One tap
    does nothing.

    hint is the last tempo the player set, by tapping or with the buttons: the tracker prefers
    tempos near it. 0 = none yet.

    Times are in seconds, from any clock. tracked_bpm is None when there is no beat.
    """

    def __init__(self):
        self.held = False
        self.bpm = 0.0
        self.start_bpm = float(BPM_START)
        self.hint = 0.0
        self.taps = []
        self.down_since = None  # while the switch is down and may become a hold

    def tap(self, now, tracked_bpm):
        """Tap / Hold goes down. Returns True if this set the tempo, and so where the beat is."""
        if self.taps and now - self.taps[-1] < TAP_MIN_SEC:
            return False
        if self.taps and now - self.taps[-1] > TAP_TIMEOUT_SEC:
            self.taps = []
        self.down_since = now
        self.taps = (self.taps + [now])[-TAP_MAX_COUNT:]
        if len(self.taps) == 1:
            return False

        bpm = 60 * (len(self.taps) - 1) / (self.taps[-1] - self.taps[0])
        for ratio in (0.5, 2.0):
            if tracked_bpm and abs(bpm / (tracked_bpm * ratio) - 1) < TAP_RATIO_TOL:
                bpm = tracked_bpm * ratio  # more exact than a foot
        self.held, self.bpm, self.hint = True, bpm, bpm
        return True

    def release(self):
        """Tap / Hold comes up."""
        self.down_since = None

    def check_hold(self, now, tracked_bpm):
        """Call often: acts once the switch has been down long enough, without waiting for release."""
        if self.down_since is None or now - self.down_since < HOLD_PRESS_SEC:
            return
        self.down_since, self.taps = None, []
        self.held = not self.held
        if self.held:
            self.bpm = tracked_bpm or self.start_bpm

    def nudge(self, step, tracked_bpm):
        """The BPM buttons: move the tempo to the next whole number.

        Holds it if there is a beat, or the tracker would replace it at once. With no beat this
        only moves start_bpm, until the tracker finds one.
        """
        bpm = self.bpm if self.held else tracked_bpm or self.start_bpm
        bpm = float(min(BPM_MAX, max(BPM_MIN, round(bpm) + step)))
        self.taps, self.hint = [], bpm
        if self.held or tracked_bpm:
            self.held, self.bpm = True, bpm
        else:
            self.start_bpm = bpm

    def listen_again(self):
        """Click was kept down: forget the tempo, but not the hint."""
        self.held, self.taps, self.down_since = False, [], None
        self.start_bpm = self.hint or self.start_bpm

    def update(self, tracked_bpm):
        """Call often: remembers the tempo, to carry on from if the beat is lost."""
        if self.held or tracked_bpm:
            self.start_bpm = self.bpm if self.held else tracked_bpm


class HoldSwitch:
    """A switch where a short press does one thing, and keeping it down another.

    A short press only counts when it comes up, because until then it could still become a long one.
    """

    def __init__(self):
        self.down_since = None

    def press(self, now):
        self.down_since = now

    def release(self):
        """Returns True if it was a short press."""
        short, self.down_since = self.down_since is not None, None
        return short

    def cancel(self):
        """This press was for something else: it is not a short one, and will not become a long one."""
        self.down_since = None

    def check_hold(self, now):
        """Call often. Returns True once, when it has been down long enough."""
        if self.down_since is None or now - self.down_since < HOLD_PRESS_SEC:
            return False
        self.down_since = None
        return True


class RepeatButton:
    """A small - or + button: acts once when pressed, then repeats while it is held down."""

    def __init__(self):
        self.next_at = None

    def press(self, now):
        self.next_at = now + REPEAT_AFTER_SEC

    def release(self):
        self.next_at = None

    def update(self, now):
        """Call often. Returns True when it is time to act again."""
        if self.next_at is None or now < self.next_at:
            return False
        self.next_at += REPEAT_EVERY_SEC
        return True


class PeakHold:
    """The loudest input peak of the last PEAK_HOLD_SEC, to set the input gain by."""

    def __init__(self):
        self.recent = []  # (time, peak)

    def update(self, now, peak):
        """Call often. peak: 0 to 1, where 1 is clipping. Returns the loudest in percent."""
        self.recent = [(t, p) for t, p in self.recent if now - t < PEAK_HOLD_SEC] + [(now, peak)]
        return round(100 * max(p for _, p in self.recent))


def click_level(volume):
    """Loudness of the click for volume 0 to VOLUME_MAX. 0 is silent."""
    return 0.25 * 10 ** (3 * (volume - VOLUME_START) / 20) if volume else 0.0


def output_step(db, step):
    """The output gain in dB after one press of - or +, for step -1 or 1. Stops at both ends."""
    after = db + step * OUTPUT_DB_STEP
    return after if OUTPUT_DB_MIN <= after <= OUTPUT_DB_MAX else db


def output_gain(db):
    """What to multiply the sound by. 1 for 0 dB."""
    return 10 ** (db / 20)


class SettledTempo:
    """The player's own steady tempo, to compare with while the pedal follows.

    Starts at the first tempo found. Moves only once the player has settled at another one.
    """

    def __init__(self):
        self.bpm = None
        self.recent = []  # (time, bpm) of the last SETTLE_SEC

    def update(self, now, tracked_bpm):
        """Call often while there is a beat. Returns the settled tempo."""
        if self.bpm is None or abs(drift(tracked_bpm, self.recent[-1][1])) > NEW_TEMPO:
            self.bpm, self.recent = tracked_bpm, []
        self.recent.append((now, tracked_bpm))
        if now - self.recent[0][0] >= SETTLE_SEC:
            tempos = [bpm for _, bpm in self.recent]
            if max(tempos) / min(tempos) - 1 <= SETTLE_RANGE:
                self.bpm = tracked_bpm
            while now - self.recent[0][0] >= SETTLE_SEC:
                self.recent.pop(0)
        return self.bpm


def drift(tracked_bpm, held_bpm):
    """How much faster the playing is than the held or settled tempo: 0.04 = 4%. Half and double count as the same."""
    octaves = math.log2(tracked_bpm / held_bpm)
    return 2 ** (octaves - round(octaves)) - 1


class DriftLights:
    """The slower and the faster light: each fully on or off."""

    def __init__(self):
        self.side = 0  # -1 = slower, 1 = faster, 0 = both off

    def update(self, amount):
        """amount: from drift, or None when unsure. Returns (slower, faster), each 0 or 1."""
        if amount is None or abs(amount) < DRIFT_OFF or amount * self.side < 0:
            self.side = 0
        if amount is not None and abs(amount) >= DRIFT_ON:
            self.side = 1 if amount > 0 else -1
        return int(self.side < 0), int(self.side > 0)


def locked(active, state):
    """Whether the pedal is following your beat now: it found one, and you are still playing."""
    return bool(active and state == PLAYING)


def beat_light(held, running, state, phase, bpm):
    """Brightness 0 to 1: flashes on the beat, dimmer when it may be lost. Off until there is a real tempo.

    running: the tempo is tracked or held, not just the starting one.
    """
    if not running:
        return 0.0
    flash = math.exp(-(phase % 1.0) * 60 / bpm / 0.08)
    return flash if held or state == PLAYING else 0.35 * flash
