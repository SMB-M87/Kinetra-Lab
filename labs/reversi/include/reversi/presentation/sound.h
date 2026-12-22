#pragma once

#include "kinetra_lab/sound.h"
#include "reversi/presentation/effects.h"

#include <kinetra/runtime/sound.h>

#include <span>

namespace reversi {
namespace sounds {
constexpr kinetra::Tone note(float hz, float delay, float ring) {
    return {.wave = kinetra::Waveform::triangle,
            .start_hz = hz,
            .end_hz = hz,
            .delay = delay,
            .attack = 0.004f,
            .hold = 0.04f,
            .release = ring,
            .volume = 0.35f,
            .decay = kinetra::Decay::exponential};
}

constexpr kinetra::SoundEffect place() {
    return {{kinetra::sounds::ui::thump(260.0f, 130.0f, 0.55f, 0.09f),
             kinetra::Tone{.wave = kinetra::Waveform::noise,
                           .start_hz = 20000.0f,
                           .end_hz = 20000.0f,
                           .attack = 0.001f,
                           .release = 0.02f,
                           .volume = 0.2f,
                           .decay = kinetra::Decay::exponential,
                           .filter = kinetra::Filter::lowpass,
                           .cutoff_hz = 1400.0f}},
            2};
}

constexpr kinetra::SoundEffect flip(int steps) {
    const float hz = 380.0f + 50.0f * static_cast<float>(steps);
    return {{kinetra::sounds::ui::thump(hz, hz * 0.8f, 0.3f, 0.06f)}, 1};
}

constexpr kinetra::SoundEffect pass() {
    return {{note(330.0f, 0.0f, 0.10f), note(262.0f, 0.14f, 0.16f)}, 2};
}

constexpr kinetra::SoundEffect won() {
    return {{note(392.0f, 0.0f, 0.12f), note(494.0f, 0.10f, 0.12f), note(587.0f, 0.20f, 0.12f),
             note(784.0f, 0.30f, 0.45f)},
            4};
}

constexpr kinetra::SoundEffect lost() {
    return {{note(392.0f, 0.0f, 0.14f), note(330.0f, 0.14f, 0.14f), note(262.0f, 0.28f, 0.45f)}, 3};
}

constexpr kinetra::SoundEffect drew() {
    return {{note(392.0f, 0.0f, 0.12f), note(392.0f, 0.18f, 0.30f)}, 2};
}
}

inline void play_moments(std::span<const Moment> moments, kinetra_lab::SoundCues &cues) {
    Bitboard steps_heard = 0;
    for (const Moment &moment : moments)
        switch (moment.kind) {
        case MomentKind::place:
            cues.play(sounds::place());
            break;
        case MomentKind::flip:
            if ((steps_heard & square_bit(static_cast<Square>(moment.steps))) == 0)
                cues.play(sounds::flip(moment.steps));
            steps_heard |= square_bit(static_cast<Square>(moment.steps));
            break;
        case MomentKind::pass:
            cues.play(sounds::pass());
            break;
        case MomentKind::won:
            cues.play(sounds::won());
            break;
        case MomentKind::lost:
            cues.play(sounds::lost());
            break;
        case MomentKind::drew:
            cues.play(sounds::drew());
            break;
        }
}
}
