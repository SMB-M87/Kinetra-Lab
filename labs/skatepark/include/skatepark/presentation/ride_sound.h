#pragma once

#include "kinetra_lab/sound.h"
#include "skatepark/pieces.h"
#include "skatepark/rider.h"

#include <kinetra/runtime/audio.h>
#include <kinetra/runtime/sound.h>

#include <optional>
#include <utility>
#include <vector>

namespace skatepark {

kinetra::HeldTone rolling_tone(Surface surface, float speed, float wheels_down);
kinetra::HeldTone grinding_tone(Surface surface, float speed);

struct RideCue {
    kinetra::SoundEffect effect{};
    float gain{1};
};

RideCue pop_cue();
RideCue landing_cue(float speed);
RideCue grind_cue(Surface surface);
RideCue fall_cue();

class RideSound {
  public:
    RideSound(const Park &park, const ParkScene &place, bool silent);

    void hear(const Park &park, const ParkScene &place);
    void ticked(const Rider &rider, const RideEvents &events, kinetra_lab::SoundCues &cues);
    void framed(bool rides);
    void flush(kinetra::Audio &audio);

    const kinetra::HeldControls &rolling() const { return rolling_.tone.controls; }
    const kinetra::HeldControls &grinding() const { return grinding_.tone.controls; }

  private:
    struct Voice {
        kinetra::HeldTone tone;
        kinetra::HeldSound sound{};
    };

    Surface surface_of(kinetra::SolidHandle solid) const;
    std::optional<Surface> under_the_wheels(const kinetra::RollingState &board) const;
    std::optional<Surface> under_the_trucks(const kinetra::RollingState &board) const;

    std::vector<std::pair<kinetra::SolidHandle, Surface>> surfaces_;
    Surface floor_{Surface::concrete}, edge_{Surface::concrete};
    Voice rolling_, grinding_;
    float speed_{}, off_the_edge_seconds_;
    int ticks_{}, wheels_down_{};
    bool grinds_{}, silent_;
};

}
