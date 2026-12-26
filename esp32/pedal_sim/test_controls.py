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


class Tempo(unittest.TestCase):
    def tap(self, times, tracked):
        switch = c.TempoSwitch()
        for t in times:
            switch.press(t, tracked)
            switch.release()
        return switch

    def test_one_tap_freezes(self):
        switch = self.tap([0], 104.0)
        self.assertEqual((switch.held, switch.bpm), (True, 104.0))

    def test_one_tap_without_a_beat_does_nothing(self):
        self.assertFalse(self.tap([0], None).held)

    def test_taps_set_the_tempo(self):
        self.assertAlmostEqual(self.tap([0, 0.6, 1.2, 1.8], None).bpm, 100)
        self.assertAlmostEqual(self.tap([0, 0.6, 1.2, 1.8], 104.0).bpm, 100)  # not half or double

    def test_taps_correct_half_and_double(self):
        self.assertEqual(self.tap([0, 0.61, 1.2], 50.5).bpm, 101)
        self.assertEqual(self.tap([0, 0.61, 1.2], 202.0).bpm, 101)

    def test_slow_second_tap_is_a_new_one(self):
        self.assertEqual(self.tap([0, 2], 104.0).bpm, 104)

    def test_bounce_is_ignored(self):
        self.assertAlmostEqual(self.tap([0, 0.02, 0.6, 1.2], None).bpm, 100)

    def test_long_press_follows_again(self):
        switch = self.tap([0], 104.0)
        switch.press(5, 104.0)
        switch.update(5.9)
        self.assertTrue(switch.held)
        switch.update(6)
        self.assertFalse(switch.held)


class SmallButtons(unittest.TestCase):
    def test_nudge_moves_to_the_next_whole_number(self):
        switch = self.nudged(99.86, 1)
        self.assertEqual((switch.held, switch.bpm), (True, 101))
        switch.nudge(-1, 90)  # held, so the tracked tempo no longer matters
        self.assertEqual(switch.bpm, 100)

    def test_nudge_without_a_beat(self):
        self.assertEqual(self.nudged(None, 1).bpm, 121)

    def test_nudge_stops_at_the_limits(self):
        self.assertEqual((self.nudged(300, 1).bpm, self.nudged(40, -1).bpm), (300, 40))

    def nudged(self, tracked, step):
        switch = c.TempoSwitch()
        switch.nudge(step, tracked)
        return switch

    def test_repeat(self):
        button = c.RepeatButton()
        button.press(0)
        self.assertEqual(sum(button.update(i / 100) for i in range(96)), 5)  # 0.5 to 0.9 s
        button.release()
        self.assertFalse(button.update(2))

    def test_click_level(self):
        self.assertEqual((c.click_level(0), c.click_level(5)), (0, 0.25))
        self.assertLess(c.click_level(9), 1)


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
        self.assertEqual(c.beat_light(0, True, True, c.SILENT, 0, 100), 1)      # held: a metronome
        self.assertLess(c.beat_light(0, False, True, c.COOLDOWN, 0, 100), 0.5)  # may be lost
        self.assertEqual(c.beat_light(0, False, False, c.SILENT, 0, 100), 0)


if __name__ == "__main__":
    unittest.main()
