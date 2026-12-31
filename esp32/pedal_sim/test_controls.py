"""Checks the control logic. From esp32/:  make pedal_sim_test"""

import unittest

import controls as c


class Knobs(unittest.TestCase):
    def test_ends(self):
        self.assertEqual((c.mix(0), c.feedback(0)), (0, 0))
        self.assertAlmostEqual(c.mix(1), 0.6)
        self.assertAlmostEqual(c.feedback(1), 0.9, places=2)

    def test_note_does_not_flicker_at_a_border(self):
        self.assertEqual(c.note_index(0.26, 0), 0)
        self.assertEqual(c.note_index(0.24, 1), 1)
        self.assertEqual([c.note_index(t, 0) for t in (0.1, 0.4, 0.6, 1.0)], [0, 1, 2, 3])


class Notes(unittest.TestCase):
    def setUp(self):
        self.notes = c.Notes()
        self.notes.update(0.4, False, False)

    def test_the_knob_alone_sets_both(self):
        self.assertEqual((self.notes.delay, self.notes.tremolo), (1, 1))

    def test_with_tremolo_down_it_only_sets_the_tremolo(self):
        self.assertFalse(self.notes.update(0.4, False, True))
        self.assertFalse(self.notes.update(0.42, False, True))  # noise, not a turn
        self.assertTrue(self.notes.update(0.45, False, True))   # turning, but not yet at another note
        self.assertTrue(self.notes.update(0.6, False, True))
        self.assertEqual((self.notes.delay, self.notes.tremolo), (1, 2))

    def test_letting_go_of_tremolo_changes_nothing(self):
        self.notes.update(0.4, False, True)
        self.notes.update(0.6, False, True)
        self.assertFalse(self.notes.update(0.6, False, False))
        self.assertEqual((self.notes.delay, self.notes.tremolo), (1, 2))
        self.notes.update(0.9, False, False)
        self.assertEqual((self.notes.delay, self.notes.tremolo), (3, 3))

    def test_with_delay_down_it_only_sets_the_delay(self):
        self.assertFalse(self.notes.update(0.4, True, False))
        self.assertTrue(self.notes.update(0.6, True, False))
        self.assertEqual((self.notes.delay, self.notes.tremolo), (2, 1))

    def test_with_both_down_it_sets_both(self):
        self.notes.update(0.4, True, True)
        self.assertTrue(self.notes.update(0.6, True, True))
        self.assertEqual((self.notes.delay, self.notes.tremolo), (2, 2))


class Tempo(unittest.TestCase):
    def tap(self, times, tracked):
        tempo = c.Tempo()
        for t in times:
            tempo.tap(t, tracked)
            tempo.check_hold(t + 0.1, tracked)
            tempo.release()
        return tempo

    def keep_down(self, tempo, start, tracked):
        tempo.tap(start, tracked)
        for i in range(30):  # 3 s: must act only once
            tempo.check_hold(start + i / 10, tracked)
        tempo.release()

    def test_keeping_it_down_holds_and_again_follows(self):
        tempo = c.Tempo()
        self.keep_down(tempo, 0, 104.0)
        self.assertEqual((tempo.held, tempo.bpm), (True, 104))
        self.keep_down(tempo, 5, 90.0)
        self.assertFalse(tempo.held)

    def test_keeping_it_down_without_a_beat_holds_the_starting_tempo(self):
        tempo = c.Tempo()
        self.keep_down(tempo, 0, None)
        self.assertEqual((tempo.held, tempo.bpm), (True, 120))

    def test_hint_is_the_last_tempo_you_set(self):
        tempo = c.Tempo()
        self.assertEqual(tempo.hint, 0)
        self.keep_down(tempo, 0, 90.0)            # holding what it found is not your own tempo
        tempo.update(90.0)
        self.assertEqual(tempo.hint, 0)
        self.assertAlmostEqual(self.tap([0, 0.4], None).hint, 150)
        tempo = c.Tempo()
        tempo.nudge(1, None)
        self.assertEqual(tempo.hint, 121)

    def test_listen_again_lets_go_and_keeps_the_hint(self):
        tempo = self.tap([0, 0.4], None)
        tempo.held = False
        tempo.update(75.0)                        # followed half of it by mistake
        self.assertEqual(tempo.start_bpm, 75)
        tempo.held = True
        tempo.listen_again()
        self.assertFalse(tempo.held)
        self.assertAlmostEqual(tempo.hint, 150)
        self.assertAlmostEqual(tempo.start_bpm, 150)

    def test_one_tap_does_nothing(self):
        self.assertFalse(self.tap([0], 104.0).held)
        self.assertFalse(self.tap([0, 2], 104.0).held)  # too slow to belong together
        tempo = self.tap([0, 0.5], 104.0)
        tempo.tap(5, 104.0)
        self.assertEqual((tempo.held, tempo.bpm), (True, 120))

    def test_keeping_the_last_tap_down_follows_again(self):
        for tracked in (None, 104.0):
            tempo = self.tap([0, 0.6], tracked)
            self.assertTrue(tempo.held)
            self.keep_down(tempo, 1.2, tracked)
            self.assertFalse(tempo.held)
            self.keep_down(tempo, 5, tracked)
            self.assertTrue(tempo.held)

    def test_taps_set_the_tempo_and_hold(self):
        for tracked in (None, 104.0):  # 104: not close to half or double
            for times in ([0, 0.6], [0, 0.6, 1.2], [0, 0.6, 1.2, 1.8]):
                tempo = self.tap(times, tracked)
                self.assertTrue(tempo.held)
                self.assertAlmostEqual(tempo.bpm, 100)

    def test_tapping_a_new_tempo_while_held(self):
        tempo = self.tap([0, 5, 5.5, 6], 104.0)
        self.assertEqual((tempo.held, tempo.bpm), (True, 120))

    def test_taps_correct_half_and_double(self):
        self.assertEqual(self.tap([0, 0.61, 1.2], 50.5).bpm, 101)
        self.assertEqual(self.tap([0, 0.61, 1.2], 202.0).bpm, 101)

    def test_bounce_is_ignored(self):
        self.assertAlmostEqual(self.tap([0, 0.02, 0.6, 1.2], 104.0).bpm, 100)

    def test_carries_on_when_the_beat_is_lost(self):
        tempo = c.Tempo()
        tempo.update(93.0)
        tempo.update(None)
        self.assertEqual((tempo.held, tempo.start_bpm), (False, 93))


class SmallButtons(unittest.TestCase):
    def test_nudge_moves_to_the_next_whole_number(self):
        switch = self.nudged(99.86, 1)
        self.assertEqual((switch.held, switch.bpm), (True, 101))
        switch.nudge(-1, 90)  # held, so the tracked tempo no longer matters
        self.assertEqual(switch.bpm, 100)

    def test_nudge_without_a_beat(self):
        switch = self.nudged(None, 1)
        self.assertEqual((switch.held, switch.start_bpm), (False, 121))

    def test_nudge_stops_at_the_limits(self):
        self.assertEqual((self.nudged(300, 1).bpm, self.nudged(40, -1).bpm), (300, 40))

    def nudged(self, tracked, step):
        tempo = c.Tempo()
        tempo.nudge(step, tracked)
        return tempo

    def test_repeat(self):
        button = c.RepeatButton()
        button.press(0)
        self.assertEqual(sum(button.update(i / 100) for i in range(96)), 5)  # 0.5 to 0.9 s
        button.release()
        self.assertFalse(button.update(2))

    def test_locked(self):
        self.assertTrue(c.locked(True, c.PLAYING))
        self.assertFalse(c.locked(False, c.PLAYING))   # hears playing, no beat yet
        self.assertFalse(c.locked(True, c.COOLDOWN))   # the playing may have stopped

    def test_peak_hold(self):
        hold = c.PeakHold()
        self.assertEqual([hold.update(t, p) for t, p in ((0, 0.2), (1, 0.5), (2.9, 0.1), (3.1, 0.1))],
                         [20, 50, 50, 10])

    def test_click_level(self):
        self.assertEqual((c.click_level(0), c.click_level(5)), (0, 0.25))
        self.assertLess(c.click_level(9), 1)


class Output(unittest.TestCase):
    def test_gain_stops_at_both_ends(self):
        self.assertEqual(c.output_step(0, 1), 2)
        self.assertEqual(c.output_step(6, 1), 6)
        self.assertEqual(c.output_step(-20, -1), -20)

    def test_gain(self):
        self.assertEqual(c.output_gain(0), 1)
        self.assertAlmostEqual(c.output_gain(6), 2, places=2)
        self.assertAlmostEqual(c.output_gain(-20), 0.1)


class ClickSwitch(unittest.TestCase):
    def test_short_press(self):
        switch = c.HoldSwitch()
        switch.press(0)
        self.assertFalse(switch.check_hold(0.9))
        self.assertTrue(switch.release())
        self.assertFalse(switch.check_hold(5))

    def test_long_press_acts_once_and_is_not_a_short_one(self):
        switch = c.HoldSwitch()
        switch.press(0)
        self.assertEqual([switch.check_hold(t) for t in (0.5, 1.0, 1.1, 3)], [False, True, False, False])
        self.assertFalse(switch.release())


class CancelledPress(unittest.TestCase):
    def test_is_neither_short_nor_long(self):
        switch = c.HoldSwitch()
        switch.press(0.0)
        switch.cancel()
        self.assertFalse(switch.check_hold(2.0))
        self.assertFalse(switch.release())


class Settled(unittest.TestCase):
    def run_tempos(self, tempos):
        """One tempo per 0.1 s. Returns the settled tempo after each."""
        settled = c.SettledTempo()
        return [settled.update(i / 10, bpm) for i, bpm in enumerate(tempos)]

    def test_speeding_up_does_not_move_it(self):
        self.assertEqual(self.run_tempos([100 + i / 20 for i in range(100)])[-1], 100)

    def test_moves_after_settling(self):
        result = self.run_tempos([100] * 10 + [104] * 100)
        self.assertEqual((result[80], result[-1]), (100, 104))

    def test_new_song_starts_again(self):
        self.assertEqual(self.run_tempos([93] * 20 + [120])[-1], 120)


class Lights(unittest.TestCase):
    def test_drift(self):
        self.assertAlmostEqual(c.drift(104, 100), 0.04)
        self.assertAlmostEqual(c.drift(49, 100), -0.02)
        self.assertAlmostEqual(c.drift(200, 100), 0)

    def test_drift_lights(self):
        lights = c.DriftLights()
        steps = [(0.005, (0, 0)), (0.007, (0, 1)), (0.005, (0, 1)), (0.003, (0, 0)),
                 (-0.007, (1, 0)), (0.005, (0, 0)), (0.05, (0, 1)), (None, (0, 0))]
        for amount, expected in steps:
            self.assertEqual(lights.update(amount), expected, amount)

    def test_beat_light(self):
        self.assertEqual(c.beat_light(True, True, c.SILENT, 0, 100), 1)      # held: a metronome
        self.assertEqual(c.beat_light(False, True, c.PLAYING, 0, 100), 1)    # locked
        self.assertLess(c.beat_light(False, True, c.PLAYING, 0.5, 100), 0.1)  # dark between two beats
        dim = c.beat_light(False, True, c.COOLDOWN, 0, 100)                  # may be lost
        self.assertTrue(0 < dim < 0.5)
        for state in (c.SILENT, c.WARMUP, c.PLAYING, c.COOLDOWN):            # no tempo yet: never lit
            self.assertEqual(c.beat_light(False, False, state, 0, 100), 0)


if __name__ == "__main__":
    unittest.main()
