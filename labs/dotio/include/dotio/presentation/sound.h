#pragma once

#include "dotio/ai/state.h"
#include "dotio/simulation.h"
#include "kinetra_lab/sound.h"

#include <kinetra/runtime/sound.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace dotio {

class SoundMoments {
  public:
    static constexpr float mana_regeneration = 0.1f;
    static constexpr float catch_gain = 5.0f;
    static constexpr double warning_gap = 2.0;

    void observe(Simulation &simulation, std::uint64_t ticks, double elapsed, kinetra_lab::SoundCues &cues) {
        const Player &player = simulation.get_player();
        const std::uint64_t resets = simulation.reset_count();
        const bool over = simulation.round_over() != nullptr;
        std::size_t kamikazes = 0;
        for (const Enemy &enemy : simulation.get_enemies())
            if (enemy.is_active && enemy.is<Kamikaze>())
                ++kamikazes;
        since_warning_ += elapsed;
        if (seen_) {
            if (!over_ && (over || resets != resets_)) {
                cues.play(kinetra::sounds::death());
            } else if (!over && resets == resets_) {
                if (std::ranges::any_of(simulation.moments(), [](const Moment &moment) {
                        return moment.kind == MomentKind::player_hit;
                    }))
                    cues.play(kinetra::sounds::hit());
                const float regenerated =
                    std::min(mana_ + mana_regeneration * static_cast<float>(ticks), player.max_mana);
                if (player.mana > regenerated + catch_gain)
                    cues.play(kinetra::sounds::pickup(), 0.8f);
            }
            if (kamikazes > kamikazes_ && since_warning_ >= warning_gap) {
                cues.play(kinetra::sounds::warning(), 0.8f);
                since_warning_ = 0.0;
            }
        }
        seen_ = true;
        mana_ = player.mana;
        resets_ = resets;
        over_ = over;
        kamikazes_ = kamikazes;
    }

  private:
    bool seen_{};
    float mana_{};
    std::uint64_t resets_{};
    bool over_{};
    std::size_t kamikazes_{};
    double since_warning_{warning_gap};
};

}
