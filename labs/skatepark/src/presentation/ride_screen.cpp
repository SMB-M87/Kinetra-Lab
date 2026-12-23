#include "skatepark/presentation/ride_screen.h"

#include "kinetra_lab/status.h"
#include "skatepark/feel.h"
#include "skatepark/park_change.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/simulation/solid_scene.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iomanip>
#include <limits>
#include <numeric>
#include <span>
#include <sstream>
#include <string_view>
#include <utility>

namespace skatepark {
namespace {

namespace ui = kinetra::ui;
using kinetra::Vec2;
using kinetra::Vec3;

constexpr float km_per_hour = 3.6f, strip_margin = 16, button_gap = 5;
constexpr std::array<float, screen_actions.size()> button_widths{48, 58, 60, 48};
constexpr std::array<std::string_view, screen_actions.size()> button_cards{
    "skatepark.hud.build", "skatepark.hud.camera", "skatepark.hud.restart", "skatepark.hud.pause"};

constexpr float buttons_width = std::accumulate(button_widths.begin(), button_widths.end(), 0.f);

std::string_view label(RideAction action, bool paused) {
    if (action == RideAction::build)
        return "BUILD";
    if (action == RideAction::camera)
        return "CAMERA";
    if (action == RideAction::restart)
        return "RESTART";
    return paused ? "RIDE" : "PAUSE";
}

std::string whole_number(float value, std::string_view unit) {
    std::ostringstream text;
    text << std::fixed << std::setprecision(0) << std::max(value, 0.f) << ' ' << unit;
    return text.str();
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
    constexpr float inset = kinetra::SettingsOverlay::toolbar_inset;
    const float room = viewport.x - inset -
                       kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown).right() - button_gap;
    const float gaps = button_gap * (screen_actions.size() - 1);
    const float share = std::clamp((room - gaps) / buttons_width, 0.f, 1.f);
    float right = viewport.x - inset;
    for (std::size_t i = screen_actions.size(); i-- > 0;) {
        const float width = share * button_widths[i], left = right - width;
        if (screen_actions[i] == action)
            return {{left, inset}, {width, kinetra::SettingsOverlay::toolbar_height - 2 * inset}};
        right = left - button_gap;
    }
    return {};
}

std::optional<RideAction> buttons_frame(ui::Frame &frame, Vec2 viewport, bool paused) {
    const auto actions = kinetra::ui_actions(frame.input());
    const Vec2 at = actions.point.position;
    std::optional<RideAction> pointed;
    float nearest = std::numeric_limits<float>::infinity();
    for (std::size_t i = 0; i < screen_actions.size(); ++i) {
        const ui::Rect drawn = button_rect(screen_actions[i], viewport);
        frame.explain(drawn, button_cards[i]);
        const ui::Rect reach =
            ui::touch_target(drawn, ui::touch_minimum(actions.device, frame.input().density));
        const float away = std::abs(at.x - drawn.center().x);
        if (reach.contains(at) && away < nearest) {
            nearest = away;
            pointed = screen_actions[i];
        }
    }
    if (kinetra::Runtime *runtime = frame.runtime())
        for (const auto action : screen_actions)
            ui::draw_text_button(*runtime, frame.theme(), button_rect(action, viewport),
                                 label(action, paused), 1, pointed == action);
    return actions.point.started ? pointed : std::nullopt;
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
    std::vector<ui::StatusRow> rows{{{"Speed", whole_number(told.speed * km_per_hour, "km/h")},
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
    return rows;
}

void strip_frame(ui::Frame &frame, Vec2 viewport, const TouchControls &controls,
                 const std::vector<ui::StatusRow> &rows) {
    const auto &theme = frame.theme();
    const auto span = controls.free_span(viewport);
    const float room = std::max(0.f, span.width() - 2 * strip_margin);
    float widest = 1;
    for (const auto &row :
         ui::status_strip_layout(theme, rows, {}, std::numeric_limits<float>::max(), 1).rows)
        for (const auto &item : row)
            widest = std::max(widest, item.item.size.x);
    const float scale = std::min(1.f, room / (widest + 2 * theme.metrics.padding));
    const auto layout = ui::status_strip_layout(
        theme, rows, {span.left + strip_margin, viewport.y - strip_margin}, room, scale);
    frame.explain(layout.panel, "skatepark.hud.strip");
    if (frame.runtime())
        ui::draw_status_strip(*frame.runtime(), theme, rows, layout, scale);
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
