#pragma once

#include "evo/hand.h"

#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/view/actions.h>

#include <cstdint>
#include <span>
#include <vector>

namespace evo {

enum class PlayAction { food, wood, stone, fire, drought, hunters, next_cluster, cinema, count };
using PlayActions = kinetra::Actions<PlayAction>;

class HandControls : public kinetra::ui::TouchControls<PlayAction> {
  public:
    static constexpr float column_gap = 8;
    static float column_step(kinetra::Vec2 viewport);

    HandControls();

    PlayActions read(const kinetra::Input &input, const kinetra::Bindings<PlayAction> &bindings,
                     const PlayActions &previous, kinetra::Vec2 viewport);
    PlayActions read(const kinetra::Input &input, const kinetra::Bindings<PlayAction> &bindings,
                     const PlayActions &previous, kinetra::Vec2 viewport, const kinetra::Input &frame);

    void set_lab(bool lab);
    bool lab() const { return lab_; }
    bool shown() const { return TouchControls::shown() || (lab_ && second_.shown()); }
    bool holds(std::int64_t finger) const;
    std::span<const kinetra::ui::TouchControlState> lab_states() const { return lab_states_; }
    std::vector<kinetra::ui::Rect> areas(const kinetra::ui::Theme &theme) const;
    void draw(kinetra::Runtime &runtime, const kinetra::ui::Theme &theme) const;

  private:
    kinetra::Input without_resting(kinetra::Input input, const kinetra::Input &frame);
    kinetra::Input take_second(kinetra::Input &input, bool claims, float step);

    kinetra::ui::TouchControls<PlayAction> second_;
    std::vector<std::uint64_t> second_fingers_;
    std::vector<std::int64_t> resting_;
    std::vector<kinetra::ui::TouchControlState> lab_states_;
    float scale_{1};
    bool lab_{};
};

}
