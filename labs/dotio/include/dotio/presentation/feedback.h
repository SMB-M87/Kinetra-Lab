#pragma once

#include "dotio/simulation.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/input.h>
#include <kinetra/view/motion.h>
#include <kinetra/view/ui/theme.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

namespace dotio {

namespace feedback_color {
inline constexpr kinetra::Color hurt{1, 0.15f, 0.12f}, enemy_hit{1, 1, 1}, touch{0, 0.3f, 1};
inline constexpr std::array rings{state_color::wander,
                                  state_color::pursue,
                                  state_color::attack,
                                  state_color::recover,
                                  state_color::kamikaze,
                                  state_color::hunt,
                                  enemy_hit,
                                  touch};
}

inline constexpr float feedback_ring_radius = 0.2f * Grid::cell_size;
inline constexpr std::size_t wave_enemies = 3;
inline constexpr double wave_text_seconds = 1.5, gift_text_seconds = 1, cage_text_seconds = 1;
inline constexpr std::string_view wave_text = "WAVE CLEARED", round_text = "ROUND OVER",
                                  ally_down_text = "ALLY DOWN", one_ally_text = "ONE ALLY AT A TIME";

struct FeedbackRing {
    kinetra::Pulse pulse{kinetra::feedback_playful.pulse_seconds, kinetra::feedback_playful.pulse_growth,
                         kinetra::feedback_playful.pulse_ring};
    kinetra::Vec2 at{};
    kinetra::Color color{};
    float size{1};
};

struct GiftLabel {
    kinetra::TextPop pop{kinetra::feedback_playful.text_seconds, kinetra::feedback_playful.text_from_scale};
    kinetra::Vec2 at{};
    std::array<int, gift_kinds.size()> taken{};
    double left{};
};

struct CageLabel {
    kinetra::TextPop pop{kinetra::feedback_playful.text_seconds, kinetra::feedback_playful.text_from_scale};
    kinetra::Vec2 at{};
    double left{};
};

class Feedback {
  public:
    static constexpr std::size_t ring_count = 8;

    explicit Feedback(std::uint32_t seed);

    void clear();
    void advance(double elapsed, Simulation &simulation, const kinetra::ui::Motion &motion);

    const kinetra::Shake &shake() const { return shake_; }
    const kinetra::Flash &flash() const { return flash_; }
    const kinetra::Pulse &swell() const { return swell_; }
    const kinetra::TextPop &pop() const { return pop_; }
    std::string_view text() const { return text_; }
    const std::array<FeedbackRing, ring_count> &rings() const { return rings_; }
    const GiftLabel &gift() const { return gift_; }
    const CageLabel &cage() const { return cage_; }

  private:
    using Hunter = std::pair<std::size_t, std::uint64_t>;

    std::uint32_t seed_;
    kinetra::Shake shake_;
    kinetra::Flash flash_{kinetra::feedback_playful.flash_seconds};
    kinetra::Pulse swell_{kinetra::feedback_playful.pulse_seconds, kinetra::feedback_playful.pulse_growth,
                          kinetra::feedback_playful.pulse_ring};
    kinetra::TextPop pop_{kinetra::feedback_playful.text_seconds, kinetra::feedback_playful.text_from_scale};
    std::string_view text_{};
    double text_left_{};
    std::array<FeedbackRing, ring_count> rings_{};
    std::size_t next_ring_{};
    GiftLabel gift_;
    CageLabel cage_;
    std::vector<Hunter> wave_;
    std::uint64_t resets_{};

    void ring(kinetra::Vec2 at, kinetra::Color color, float size);
    void show(std::string_view text, double seconds);
    void join_wave(Hunter hunter);
    bool wave_cleared(Simulation &simulation);
};

}
