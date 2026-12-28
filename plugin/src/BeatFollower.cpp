#include "BeatFollower.h"
#include "app_config.h"
#include "novelty.h"
#include "tempogram.h"
#include "tracker.h"
#include <cmath>
#include <cstdint>

// The settings are tuned for 44.1 kHz. The tempogram has room for up to 49.1 kHz, so higher
// rates are divided by a whole number to get below this
static constexpr double MAX_ANALYSIS_RATE_HZ = 49000.0;

// Given: lets a unique_ptr call the C destroy functions, so nothing has to be freed by hand
template <auto destroy> struct Destroyer {
    template <typename T> void operator()(T *p) const { destroy(p); }
};

// Given: everything the follower remembers. It is here and not in the header, so that the rest
// of the plugin does not need the firmware's headers
struct BeatFollower::Impl {
    std::unique_ptr<novelty_t, Destroyer<novelty_destroy>>     novelty;
    std::unique_ptr<tempogram_t, Destroyer<tempogram_destroy>> tempogram;
    std::unique_ptr<tracker_t, Destroyer<tracker_destroy>>     tracker;
    tracker_output_t beat{};
    uint32_t         frames = 0;

    int   divide = 1; // input samples averaged into one
    int   summed = 0; // how many are in sum so far
    float sum    = 0.0f;

    float hop[STFT_HOP_SAMPLES] = {}; // fills up, then goes to processHop
    int   hopCount              = 0;

    bool ready() const { return novelty && tempogram && tracker; }
    void processHop();
};

BeatFollower::BeatFollower(double sampleRate) : impl(std::make_unique<Impl>())
{
    // TODO 1: refuse a sample rate of 0 or below, by returning early. Then work out:
    // - impl->divide: the smallest whole number that gets the rate below MAX_ANALYSIS_RATE_HZ
    // - the seconds per frame: one hop, at the divided rate

    // TODO 2: create the novelty, tempogram and tracker, as engine_create() does in
    // esp32/pedal_sim/engine.c, but with your seconds per frame. Store each one with
    // impl->novelty.reset(novelty_create(&config)).
    // C++17 has no {.name = value}, so make an empty config{} and set its fields one by one
    (void)sampleRate;
}

BeatFollower::~BeatFollower() = default; // given: has to be here, where Impl is known

bool BeatFollower::isReady() const { return impl->ready(); }

void BeatFollower::process(const float *const *channels, int numChannels, int numSamples)
{
    if (!impl->ready() || numChannels < 1) return;

    // TODO 3: the DAW sends any number of samples, but the novelty needs whole hops. For each
    // sample:
    // - add every channel's value, channels[c][i], to sum
    // - after divide samples, put their average over samples and channels in hop, and clear sum
    // - when hop is full, call impl->processHop() and start filling it again
    // What is left over waits for the next call
    (void)channels;
    (void)numSamples;
}

void BeatFollower::Impl::processHop()
{
    // TODO 4: the same steps as follow() in esp32/pedal_sim/engine.c, without the click
}

BeatFollower::State BeatFollower::state() const
{
    // TODO 5: turn impl->beat into a State. With a beat (active) it is locked while the tracker
    // is TRACKER_PLAYING, and otherwise stopping. Without one it is silent or listening.
    // Then do bpm() below
    return State::silent;
}

float BeatFollower::bpm() const { return 0.0f; }
