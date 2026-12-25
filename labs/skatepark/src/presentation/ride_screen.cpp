#include "skatepark/presentation/ride_screen.h"

#include "kinetra_lab/status.h"
#include "skatepark/feel.h"
#include "skatepark/park_change.h"
#include "skatepark/presentation/screen_parts.h"

#include <kinetra/simulation/solid_scene.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace skatepark {
namespace {

namespace ui = kinetra::ui;
using kinetra::Vec2;
using kinetra::Vec3;

std::array<ScreenButton, screen_actions.size()> screen_buttons(bool paused) {
    return {{{"BUILD", "skatepark.hud.build", 48},
             {"WATCH", "skatepark.hud.watch", 50},
             {"CAMERA", "skatepark.hud.camera", 58},
             {"RESTART", "skatepark.hud.restart", 60},
             {paused ? "RIDE" : "PAUSE", "skatepark.hud.pause", 48}}};
}

std::array<Vec3, 8> corners(const kinetra::Aabb3 &box) {
    std::array<Vec3, 8> all;
    for (std::size_t i = 0; i < all.size(); ++i)
        all[i] = {i & 1 ? box.max.x : box.min.x, i & 2 ? box.max.y : box.min.y,
                  i & 4 ? box.max.z : box.min.z};
    return all;
}

class ScreenBox {
  public:
    explicit ScreenBox(Vec2 at) : low_(at - Vec2{reach, reach}), high_(at + Vec2{reach, reach}) {}
    void add(Vec2 at) {
        low_ = {std::min(low_.x, at.x), std::min(low_.y, at.y)};
        high_ = {std::max(high_.x, at.x), std::max(high_.y, at.y)};
    }
    ui::Rect within(Vec2 viewport) const {
        const Vec2 low{std::max(low_.x, 0.f), std::max(low_.y, 0.f)};
        const Vec2 high{std::min(high_.x, viewport.x), std::min(high_.y, viewport.y)};
        return {low, high - low};
    }

  private:
    static constexpr float reach = 12;
    Vec2 low_, high_;
};

}

TouchControls ride_touch_controls() {
    return TouchControls{{ui::floating(ui::move_stick<RideAction>()),
                          ui::action_button(RideAction::pop, "POP"),
                          ui::action_button(RideAction::trick, "TRICK")}};
}

ui::Rect button_rect(RideAction action, Vec2 viewport) {
    const auto rects = button_rects(screen_buttons(false), viewport);
    const auto found = std::ranges::find(screen_actions, action);
    return found == screen_actions.end() ? ui::Rect{}
                                         : rects[static_cast<std::size_t>(found - screen_actions.begin())];
}

Vec2 ride_frame_times_origin(Vec2 viewport) {
    return frame_times_origin(button_rects(screen_buttons(false), viewport), viewport);
}

std::optional<RideAction> buttons_frame(ui::Frame &frame, const kinetra::SettingsOverlay &settings,
                                        Vec2 viewport, bool paused, ScreenWords &words) {
    const auto pressed = buttons_frame(frame, settings, screen_buttons(paused), viewport, words);
    return pressed ? std::optional{screen_actions[*pressed]} : std::nullopt;
}

std::string doing(const Rider &rider) {
    const auto &state = rider.state();
    if (state.stance == Stance::fallen)
        return "Fallen";
    if (rider.airborne())
        return "In the air";
    if (rider.grinding())
        return "Grinding";
    if (state.stance == Stance::crouching)
        return "Crouching";
    return state.travel < 0 ? "Backwards" : "Riding";
}

float told_speed(const Rider &rider) {
    const auto &state = rider.state();
    return state.air_seconds > feel::left_the_ground ? rider.speed() : std::abs(state.board.forward_speed());
}

std::vector<ui::StatusRow> status_rows(const ui::Theme &theme, const Told &told) {
    std::vector<ui::StatusRow> rows{{{"Speed", speed_text(told.speed)},
                                     kinetra_lab::running_item(theme, !told.paused),
                                     {"", told.doing}}};
    if (!told.trick.empty()) {
        const auto second = told.trick.find(" + ");
        rows.front().push_back(
            {"Trick", told.trick.substr(0, second), told.trick_is_new ? theme.colors.on : theme.colors.dim});
        if (second != std::string::npos)
            rows.front().push_back({"", told.trick.substr(second + 1)});
    }
    if (!told.started) {
        const bool touch = told.device == kinetra::Device::touch;
        rows.emplace_back().emplace_back().value =
            touch ? "Stick up pushes, hold and release POP to jump"
                  : "W pushes, A and D lean, hold and release SPACE to jump";
    }
    if (!told.notice.empty())
        rows.push_back({{"", told.notice}});
    return rows;
}

void strip_frame(ui::Frame &frame, Vec2 viewport, const TouchControls &controls,
                 const std::vector<ui::StatusRow> &rows, ScreenWords &words) {
    strip_frame(frame, viewport, controls.free_span(viewport), rows, "skatepark.hud.strip", words);
}

std::string card_of(PartKind kind) {
    std::string card = "skatepark.park." + std::string(name(kind));
    std::ranges::replace(card, ' ', '_');
    return card;
}

void explain_park(ui::Frame &frame, const kinetra::EyeCamera &eye, const Park &park, const ParkScene &place) {
    const Vec2 at = kinetra::ui_actions(frame.input()).point.position;
    const auto hit = place.scene.cast(eye.ray(at), eye.range().farthest);
    const auto part = hit ? part_of(place, hit->solid) : std::nullopt;
    if (!part)
        return;
    ScreenBox box(at);
    for (const auto solid : place.parts[*part])
        for (const Vec3 corner : corners(kinetra::bounds(place.scene.solid(solid))))
            if (const auto seen = eye.screen(corner))
                box.add(*seen);
    frame.explain(box.within(eye.viewport()), card_of(park.at(*part).kind));
}

}
