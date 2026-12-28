// Tests BeatFollower on made-up audio: short notes at a steady tempo. Prints each check, and
// returns 1 if any of them fails.
#include "BeatFollower.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

static bool failed = false;

static void check(bool ok, const char *what, double rate, double value)
{
    std::printf("%s  %-24s %6.0f Hz  %.2f\n", ok ? "ok  " : "FAIL", what, rate, value);
    failed = failed || !ok;
}

static std::vector<float> notes(double rate, double bpm, double seconds)
{
    std::vector<float> audio((size_t)(rate * seconds));
    for (size_t i = 0; i < audio.size(); i++) {
        double beats = (double)i / rate * bpm / 60.0;
        double since = (beats - std::floor(beats)) * 60.0 / bpm;
        audio[i] = (float)(0.5 * std::exp(-since / 0.1) * std::sin(2764.6 * since)); // 440 Hz
    }
    return audio;
}

static void play(BeatFollower &follower, const std::vector<float> &audio, int block)
{
    for (size_t i = 0; i < audio.size(); i += (size_t)block) {
        const float *channels[] = {&audio[i], &audio[i]};
        follower.process(channels, 2, (int)std::min((size_t)block, audio.size() - i));
    }
}

int main()
{
    for (double rate : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        const auto song = notes(rate, 100.0, 20.0);

        BeatFollower follower(rate);
        check(follower.isReady(), "accepts the rate", rate, 0);
        play(follower, song, 480);
        check(follower.state() == BeatFollower::State::locked, "locks", rate, 0);
        check(std::abs(follower.bpm() - 100.0f) < 0.5f, "finds 100 bpm", rate, follower.bpm());

        // The DAW chooses the block size, so it must not change the result
        BeatFollower other(rate);
        play(other, song, 37);
        check(other.bpm() == follower.bpm(), "same in blocks of 37", rate, other.bpm());

        play(follower, std::vector<float>((size_t)(rate * 10.0)), 480);
        check(follower.state() == BeatFollower::State::silent, "silent after playing", rate, 0);
        check(follower.bpm() == 0.0f, "no tempo when silent", rate, follower.bpm());
    }

    BeatFollower bad(0.0);
    check(!bad.isReady(), "refused", 0, 0);
    play(bad, std::vector<float>(1000), 100); // must not crash
    return failed ? 1 : 0;
}
