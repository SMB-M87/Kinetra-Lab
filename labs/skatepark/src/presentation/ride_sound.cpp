#include "skatepark/presentation/ride_sound.h"

#include "skatepark/feel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace skatepark {
namespace {

using kinetra::Decay;
using kinetra::Filter;
using kinetra::HeldTone;
using kinetra::Tone;
using kinetra::Waveform;

constexpr float still = 0.1f, full_speed = 9, full_grind_speed = 5, hard_landing = 5;

struct Rough {
    float volume, grain_hz, cutoff_hz, cutoff_per_speed, resonance;
};

constexpr std::array<Rough, static_cast<std::size_t>(Surface::count)> rolling_on{{
    {.volume = 0.62f, .grain_hz = 5000, .cutoff_hz = 320, .cutoff_per_speed = 150, .resonance = 0.7f},
    {.volume = 0.5f, .grain_hz = 9000, .cutoff_hz = 260, .cutoff_per_speed = 110, .resonance = 0.8f},
    {.volume = 0.42f, .grain_hz = 14000, .cutoff_hz = 700, .cutoff_per_speed = 160, .resonance = 2.5f},
    {.volume = 0.6f, .grain_hz = 7000, .cutoff_hz = 180, .cutoff_per_speed = 45, .resonance = 2},
    {.volume = 0.4f, .grain_hz = 3500, .cutoff_hz = 150, .cutoff_per_speed = 40, .resonance = 0.6f},
    {.volume = 0.45f, .grain_hz = 12000, .cutoff_hz = 400, .cutoff_per_speed = 60, .resonance = 0.5f},
}};

constexpr Rough on_metal{
    .volume = 1, .grain_hz = 7000, .cutoff_hz = 1900, .cutoff_per_speed = 170, .resonance = 2.5f};
constexpr Rough on_stone{
    .volume = 0.9f, .grain_hz = 5000, .cutoff_hz = 900, .cutoff_per_speed = 120, .resonance = 1.2f};

constexpr Tone knock(float from, float to, float volume, float ring, float delay = 0) {
    return {.wave = Waveform::sine,
            .start_hz = from,
            .end_hz = to,
            .delay = delay,
            .attack = 0.001f,
            .release = ring,
            .volume = volume,
            .decay = Decay::exponential};
}

constexpr Tone burst(Filter filter, float cutoff_hz, float volume, float ring, float delay = 0) {
    return {.wave = Waveform::noise,
            .start_hz = 18000,
            .end_hz = 18000,
            .delay = delay,
            .attack = 0.001f,
            .release = ring,
            .volume = volume,
            .decay = Decay::exponential,
            .filter = filter,
            .cutoff_hz = cutoff_hz};
}

float share_of(float full, float speed) {
    return std::clamp((speed - still) / (full - still), 0.f, 1.f);
}

}

HeldTone rolling_tone(Surface surface, float speed, float wheels_down) {
    const auto &sound = rolling_on.at(static_cast<std::size_t>(surface));
    return {.wave = Waveform::noise,
            .filter = Filter::lowpass,
            .controls = {.hz = sound.grain_hz,
                         .volume = sound.volume * share_of(full_speed, speed) * wheels_down,
                         .cutoff_hz = sound.cutoff_hz + sound.cutoff_per_speed * speed,
                         .resonance = sound.resonance}};
}

HeldTone grinding_tone(Surface surface, float speed) {
    const auto &sound = surface == Surface::metal ? on_metal : on_stone;
    return {.wave = Waveform::noise,
            .filter = Filter::bandpass,
            .controls = {.hz = sound.grain_hz,
                         .volume = sound.volume * share_of(full_grind_speed, speed),
                         .cutoff_hz = sound.cutoff_hz + sound.cutoff_per_speed * speed,
                         .resonance = sound.resonance}};
}

RideCue pop_cue() {
    return {.effect = {{burst(Filter::highpass, 1400, 0.45f, 0.05f), knock(420, 170, 0.5f, 0.09f)}, 2},
            .gain = 0.8f};
}

RideCue landing_cue(float speed) {
    constexpr float softest = 0.2f;
    return {.effect = {{burst(Filter::lowpass, 1100, 0.5f, 0.09f), knock(190, 75, 0.55f, 0.13f),
                        burst(Filter::lowpass, 1600, 0.35f, 0.05f, 0.03f)},
                       3},
            .gain = std::clamp(speed / hard_landing, softest, 1.f)};
}

RideCue grind_cue(Surface surface) {
    if (surface == Surface::metal)
        return {.effect = {{burst(Filter::bandpass, 3200, 0.45f, 0.06f), knock(1270, 1240, 0.22f, 0.28f),
                            knock(2130, 2090, 0.14f, 0.2f), knock(240, 120, 0.3f, 0.07f)},
                           4},
                .gain = 0.7f};
    return {.effect = {{burst(Filter::bandpass, 1500, 0.55f, 0.08f), knock(260, 110, 0.45f, 0.09f)}, 2},
            .gain = 0.7f};
}

RideCue fall_cue() {
    return {
        .effect = {{knock(120, 45, 0.6f, 0.22f), burst(Filter::lowpass, 700, 0.5f, 0.25f),
                    knock(380, 210, 0.3f, 0.07f, 0.14f), burst(Filter::bandpass, 1300, 0.3f, 0.06f, 0.14f),
                    knock(330, 190, 0.2f, 0.06f, 0.27f), burst(Filter::bandpass, 1100, 0.2f, 0.05f, 0.27f)},
                   6}};
}

RideSound::RideSound(const Park &park, const ParkScene &place, bool silent)
    : rolling_{.tone = rolling_tone(floor_, 0, 0)}, grinding_{.tone = grinding_tone(edge_, 0)},
      off_the_edge_seconds_(feel::grind_break_seconds), silent_(silent) {
    hear(park, place);
}

void RideSound::hear(const Park &park, const ParkScene &place) {
    surfaces_.clear();
    for (std::size_t part = 0; part < park.size(); ++part) {
        const auto built = solids(park[part]);
        for (std::size_t each = 0; each < built.size(); ++each)
            surfaces_.emplace_back(place.parts.at(part).at(each), built[each].surface);
    }
    for (const auto solid : place.land)
        surfaces_.emplace_back(solid, Surface::grass);
}

Surface RideSound::surface_of(kinetra::SolidHandle solid) const {
    const auto found = std::ranges::find(surfaces_, solid, [](const auto &each) { return each.first; });
    return found == surfaces_.end() ? Surface::concrete : found->second;
}

std::optional<Surface> RideSound::under_the_wheels(const kinetra::RollingState &board) const {
    for (const auto &wheel : board.wheels)
        if (wheel)
            return surface_of(wheel->solid);
    return std::nullopt;
}

std::optional<Surface> RideSound::under_the_trucks(const kinetra::RollingState &board) const {
    for (const auto &slide : board.slides)
        if (slide)
            return surface_of(slide->solid);
    return std::nullopt;
}

void RideSound::ticked(const Rider &rider, const RideEvents &events, kinetra_lab::SoundCues &cues) {
    const auto &board = rider.state().board;
    const auto play = [&cues](const RideCue &cue) { cues.play(cue.effect, cue.gain); };
    ++ticks_;
    speed_ = std::abs(board.forward_speed());
    grinds_ = rider.grinding();
    if (grinds_)
        edge_ = under_the_trucks(board).value_or(edge_);
    else
        wheels_down_ += static_cast<int>(board.wheels_touching());
    floor_ = under_the_wheels(board).value_or(floor_);
    if (events.popped)
        play(pop_cue());
    if (events.fell)
        play(fall_cue());
    else if (events.landing_speed)
        play(landing_cue(*events.landing_speed));
    if (!events.fell && events.grind_started && off_the_edge_seconds_ >= feel::grind_break_seconds)
        play(grind_cue(edge_));
    off_the_edge_seconds_ = grinds_ ? 0 : off_the_edge_seconds_ + feel::tick_seconds;
}

void RideSound::framed(bool rides) {
    if (!rides) {
        rolling_.tone.controls.volume = grinding_.tone.controls.volume = 0;
    } else if (ticks_ > 0) {
        const auto most = static_cast<float>(ticks_ * static_cast<int>(kinetra::RollingState::wheel_count));
        rolling_.tone = rolling_tone(floor_, speed_, static_cast<float>(wheels_down_) / most);
        grinding_.tone = grinding_tone(edge_, grinds_ ? speed_ : 0);
    }
    ticks_ = wheels_down_ = 0;
}

void RideSound::flush(kinetra::Audio &audio) {
    if (silent_)
        return;
    for (auto *voice : {&rolling_, &grinding_})
        if (voice->sound.held())
            voice->sound.change(voice->tone.controls);
        else if (voice->tone.controls.volume > 0)
            voice->sound = audio.hold(voice->tone);
}

}
