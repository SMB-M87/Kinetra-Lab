#pragma once

// Dotio's sound moments (labs/dotio/README.md, "Sound"; SMB-M87/Kinetra-Lab#828): the session
// reads its world after the ticks of a frame, compares it with what it saw the frame before, and
// queues an effect from Kinetra's palette for each moment. It only reads the simulation, so a
// run with sound reaches the same state as one without.

#include "dotio/ai/state.h"
#include "dotio/simulation.h"
#include "kinetra_lab/sound.h"

#include <kinetra/runtime/sound.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace dotio {

/// What the session saw of its world in the last frame, to tell this frame's moments.
class SoundMoments {
  public:
    /// Health and mana the player regenerates per tick (Player::health, Player::mana); a frame
    /// that runs many ticks, at a high UPS, expects that much more.
    static constexpr float health_regeneration = 0.01f, mana_regeneration = 0.1f;
    /// Health below the frame's expected value that counts as a hit: an arrow takes 10, a
    /// kamikaze 30.
    static constexpr float hit_loss = 1.0f;
    /// Mana above the frame's expected value that counts as a catch (+20, +40 from a recovering
    /// enemy), even with a shot's 10 spent in the same frame.
    static constexpr float catch_gain = 5.0f;
    /// Frame seconds after a warning before the next can sound, so a swarm does not beep on.
    static constexpr double warning_gap = 2.0;

    /// Compares `simulation`, after a frame that ran `ticks` ticks, with the last call and queues
    /// on `cues`: death() when the player died (the round ended in AfterDeath::wait, or the world
    /// reset in restart; the reset that continue_round() makes is silent), else hit() when health is
    /// below what `ticks` of regeneration leave and pickup() at 0.8 when mana is above it; and
    /// warning() at 0.8 when more enemies are kamikaze than before, frozen ones included so that
    /// one coming back into the active area beeps not, at most once per warning_gap of
    /// `elapsed` frame seconds. The first call only looks. Reads, never writes.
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
                const auto regenerated = [ticks](float before, float rate, float most) {
                    return std::min(before + rate * static_cast<float>(ticks), most);
                };
                if (player.health < regenerated(health_, health_regeneration, player.max_health) - hit_loss)
                    cues.play(kinetra::sounds::hit());
                if (player.mana > regenerated(mana_, mana_regeneration, player.max_mana) + catch_gain)
                    cues.play(kinetra::sounds::pickup(), 0.8f);
            }
            if (kamikazes > kamikazes_ && since_warning_ >= warning_gap) {
                cues.play(kinetra::sounds::warning(), 0.8f);
                since_warning_ = 0.0;
            }
        }
        seen_ = true;
        health_ = player.health;
        mana_ = player.mana;
        resets_ = resets;
        over_ = over;
        kamikazes_ = kamikazes;
    }

  private:
    bool seen_{};
    float health_{};
    float mana_{};
    std::uint64_t resets_{};
    bool over_{};
    std::size_t kamikazes_{};
    double since_warning_{warning_gap};
};

} // namespace dotio
