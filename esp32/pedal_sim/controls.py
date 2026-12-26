"""What the pedal's knobs, switches and lights mean. No audio and no window, so it can be tested alone."""

import math

NOTES = [("♩", 2), ("♪.", 3), ("♪", 4), ("trip", 5)]  # name, and its number in fx_note_t

MIX_MAX = 0.6
REPEATS_MAX = 66        # until 60 dB quieter; this many is a feedback of 0.9
KNOB_DEAD_ZONE = 0.02   # at each end, so that fully left is really 0
NOTE_OVERLAP = 0.02     # how far past a border the Note knob must go before it changes

TAP_TIMEOUT_SEC = 1.5   # a longer gap starts a new count
TAP_MIN_SEC = 0.2       # a shorter one is the switch bouncing
TAP_MAX_COUNT = 5       # taps to average over
TAP_RATIO_TOL = 0.06    # how close to half or double the tracked tempo counts as correcting it
LONG_PRESS_SEC = 1.0

BPM_MIN, BPM_MAX = 40, 300  # what the BPM buttons can reach
BPM_START = 120             # where they start with no beat and no earlier tempo
REPEAT_AFTER_SEC = 0.5      # holding a - or + button repeats it after this long
REPEAT_EVERY_SEC = 0.1
VOLUME_MAX, VOLUME_START = 9, 5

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
    return MIX_MAX * knob(turn)


def feedback(turn):
    """Equal turns multiply the number of repeats by the same amount."""
    turn = knob(turn)
    return 10 ** (-3 / REPEATS_MAX ** turn) if turn > 0 else 0.0


def note_index(turn, current):
    """Which quarter of the turn the Note knob is in. Near a border it stays at current."""
    if current / 4 - NOTE_OVERLAP <= turn <= (current + 1) / 4 + NOTE_OVERLAP:
        return current
    return min(3, int(turn * 4))


class TempoSwitch:
    """Tap = freeze the tempo, tap 2 or more times = set it, hold for 1 s = follow again.

    Times are in seconds, from any clock. tracked_bpm is None when there is no beat.
    """

    def __init__(self):
        self.held = False
        self.bpm = 0.0
        self.taps = []
        self.pressed_at = None

    def press(self, now, tracked_bpm):
        """Returns True if this tap also says where the beat is."""
        self.pressed_at = now
        if self.taps and now - self.taps[-1] < TAP_MIN_SEC:
            return False
        if self.taps and now - self.taps[-1] > TAP_TIMEOUT_SEC:
            self.taps = []
        self.taps = (self.taps + [now])[-TAP_MAX_COUNT:]

        if len(self.taps) == 1:
            # With no beat there is nothing to freeze, so wait for a second tap
            if not self.held and tracked_bpm:
                self.held, self.bpm = True, tracked_bpm
            return False

        bpm = 60 * (len(self.taps) - 1) / (self.taps[-1] - self.taps[0])
        for ratio in (0.5, 2.0):
            if tracked_bpm and abs(bpm / (tracked_bpm * ratio) - 1) < TAP_RATIO_TOL:
                bpm = tracked_bpm * ratio  # more exact than a foot
        self.held, self.bpm = True, bpm
        return True

    def nudge(self, step, tracked_bpm):
        """The BPM buttons: hold the tempo if it is not held yet, and move it to the next whole number."""
        bpm = self.bpm if self.held else tracked_bpm or self.bpm or BPM_START
        self.held, self.bpm = True, float(min(BPM_MAX, max(BPM_MIN, round(bpm) + step)))
        self.taps = []

    def release(self):
        self.pressed_at = None

    def update(self, now):
        """Call often: notices a long press while it is still down."""
        if self.pressed_at is not None and now - self.pressed_at >= LONG_PRESS_SEC:
            self.held = False
            self.taps = []
            self.pressed_at = None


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


def click_level(volume):
    """Loudness of the click for volume 0 to 9: 3 dB per step, and 0 is silent."""
    return 0.25 * 10 ** (3 * (volume - VOLUME_START) / 20) if volume else 0.0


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


def beat_light(now, held, running, state, phase, bpm):
    """Brightness 0 to 1: flashes on the beat, dimmer when it may be lost, breathes while listening."""
    if running:
        flash = math.exp(-(phase % 1.0) * 60 / bpm / 0.08)
        return flash if held or state == PLAYING else 0.35 * flash
    if state == SILENT:
        return 0.0
    return 0.15 + 0.15 * math.sin(2 * math.pi * now / 2.5)
