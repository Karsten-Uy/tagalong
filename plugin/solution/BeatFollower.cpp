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

template <auto destroy> struct Destroyer {
    template <typename T> void operator()(T *p) const { destroy(p); }
};

struct BeatFollower::Impl {
    std::unique_ptr<novelty_t, Destroyer<novelty_destroy>>     novelty;
    std::unique_ptr<tempogram_t, Destroyer<tempogram_destroy>> tempogram;
    std::unique_ptr<tracker_t, Destroyer<tracker_destroy>>     tracker;
    tracker_output_t beat{};
    uint32_t         frames = 0;

    int   divide = 1; // input samples averaged into one
    int   summed = 0;
    float sum    = 0.0f;

    float hop[STFT_HOP_SAMPLES] = {};
    int   hopCount              = 0;

    bool ready() const { return novelty && tempogram && tracker; }
    void processHop();
};

BeatFollower::BeatFollower(double sampleRate) : impl(std::make_unique<Impl>())
{
    if (!(sampleRate > 0.0)) return;
    impl->divide = (int)std::ceil(sampleRate / MAX_ANALYSIS_RATE_HZ);
    const float frameSec = (float)(STFT_HOP_SAMPLES * impl->divide / sampleRate);

    novelty_config_t noveltyConfig{};
    noveltyConfig.hop_samples = STFT_HOP_SAMPLES;
    impl->novelty.reset(novelty_create(&noveltyConfig));

    tempogram_config_t tempogramConfig{};
    tempogramConfig.frame_sec     = frameSec;
    tempogramConfig.update_frames = TEMPOGRAM_UPDATE_FRAMES;
    tempogramConfig.tempo_min_bpm = TEMPO_MIN_BPM;
    tempogramConfig.tempo_max_bpm = TEMPO_MAX_BPM;
    impl->tempogram.reset(tempogram_create(&tempogramConfig));

    tracker_config_t trackerConfig{};
    trackerConfig.frame_sec     = frameSec;
    trackerConfig.update_frames = TEMPOGRAM_UPDATE_FRAMES;
    trackerConfig.tempo_min_bpm = TEMPO_MIN_BPM;
    trackerConfig.tempo_max_bpm = TEMPO_MAX_BPM;
    trackerConfig.on_level      = TRACKER_ON_LEVEL;
    impl->tracker.reset(tracker_create(&trackerConfig));
}

BeatFollower::~BeatFollower() = default;

bool BeatFollower::isReady() const { return impl->ready(); }

void BeatFollower::process(const float *const *channels, int numChannels, int numSamples)
{
    if (!impl->ready() || numChannels < 1) return;

    for (int i = 0; i < numSamples; i++) {
        for (int c = 0; c < numChannels; c++) impl->sum += channels[c][i];
        if (++impl->summed < impl->divide) continue;

        impl->hop[impl->hopCount++] = impl->sum / (float)(impl->divide * numChannels);
        impl->sum    = 0.0f;
        impl->summed = 0;
        if (impl->hopCount == STFT_HOP_SAMPLES) {
            impl->hopCount = 0;
            impl->processHop();
        }
    }
}

// The same steps as follow() in esp32/pedal_sim/engine.c
void BeatFollower::Impl::processHop()
{
    float value;
    if (!novelty_process(novelty.get(), hop, STFT_HOP_SAMPLES, &value)) return;

    tracker_tick(tracker.get(), value, &beat);
    if (frames++ % TEMPOGRAM_UPDATE_FRAMES == 0 && beat.state == TRACKER_SILENT) {
        tempogram_reset(tempogram.get());
    }

    tempogram_measurement_t meas;
    if (tempogram_process(tempogram.get(), value, &meas)) {
        tracker_measurement_t trackerMeas{};
        trackerMeas.newest_frame      = meas.newest_frame;
        trackerMeas.centre_age_frames = meas.centre_age_frames;
        trackerMeas.centre_phase      = meas.centre_phase;
        trackerMeas.bpm               = meas.bpm;
        tracker_update(tracker.get(), &trackerMeas, &beat);
    }
}

BeatFollower::State BeatFollower::state() const
{
    if (impl->beat.active) {
        return impl->beat.state == TRACKER_PLAYING ? State::locked : State::stopping;
    }
    return impl->beat.state == TRACKER_SILENT ? State::silent : State::listening;
}

float BeatFollower::bpm() const { return impl->beat.active ? impl->beat.bpm : 0.0f; }
