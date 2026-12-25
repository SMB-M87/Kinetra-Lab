#include "skatepark/presentation/watch_screen.h"

#include "kinetra_lab/status.h"
#include "skatepark/presentation/ride_screen.h"
#include "skatepark/watch_look.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/draw.h>

#include <algorithm>

namespace skatepark {
namespace {

namespace ui = kinetra::ui;
using kinetra::Vec2;

constexpr Vec2 mark_size{20, 16};

std::string hint(WatchView view, kinetra::Device device) {
    const bool touch = device == kinetra::Device::touch;
    if (view == WatchView::free)
        return touch ? "Stick flies, drag looks, tap picks a rider"
                     : "W A S D fly, drag or arrows look, click picks a rider";
    return touch ? "Drag turns, pinch zooms, tap picks a rider"
                 : "Drag or arrows turn, wheel zooms, click picks a rider";
}

}

WatchTouch watch_touch_controls(WatchView view) {
    if (view == WatchView::free)
        return WatchTouch{{ui::floating(ui::move_stick<WatchAction>())}};
    return {};
}

std::array<ScreenButton, watch_buttons.size()> watch_screen_buttons(bool paused) {
    return {{{"RIDE", "skatepark.watch.ride", 42},
             {"CAMERA", "skatepark.watch.camera", 58},
             {"NEXT", "skatepark.watch.next", 42},
             {paused ? "RUN" : "PAUSE", "skatepark.watch.pause", 48}}};
}

ui::Rect watch_button_rect(WatchAction action, Vec2 viewport) {
    const auto rects = button_rects(watch_screen_buttons(false), viewport);
    const auto found = std::ranges::find(watch_buttons, action);
    return found == watch_buttons.end() ? ui::Rect{}
                                        : rects[static_cast<std::size_t>(found - watch_buttons.begin())];
}

Vec2 watch_frame_times_origin(Vec2 viewport) {
    return frame_times_origin(button_rects(watch_screen_buttons(false), viewport), viewport);
}

std::optional<WatchAction> watch_buttons_frame(ui::Frame &frame, const kinetra::SettingsOverlay &settings,
                                               Vec2 viewport, bool paused) {
    const auto pressed = buttons_frame(frame, settings, watch_screen_buttons(paused), viewport);
    return pressed ? std::optional{watch_buttons[*pressed]} : std::nullopt;
}

std::string name(WatchView view) {
    switch (view) {
    case WatchView::drone:
        return "Drone";
    case WatchView::behind:
        return "Behind the rider";
    case WatchView::free:
    case WatchView::count:
        break;
    }
    return "Free";
}

std::vector<ui::StatusRow> watch_rows(const ui::Theme &theme, const Watched &watched) {
    std::vector<ui::StatusRow> rows;
    if (watched.chosen) {
        const auto &riders = *watched.riders;
        const auto &rider = riders.rider(*watched.chosen);
        const auto &state = rider.state();
        rows = {{{"Rider", std::to_string(*watched.chosen + 1) + " of " + std::to_string(riders.count())},
                 {"Speed", speed_text(told_speed(rider))},
                 {"Height", measured(rider.height(), 1, "m")}},
                {kinetra_lab::running_item(theme, !watched.paused),
                 {"", doing(rider)},
                 {"Jumps", std::to_string(state.pops)},
                 {"Falls", std::to_string(state.falls)}}};
        if (state.tricks.landed > 0)
            rows.push_back(
                {{"Tricks", std::to_string(state.tricks.landed)}, {"Last trick", name(state.tricks.last)}});
    } else {
        rows = {{kinetra_lab::running_item(theme, !watched.paused), {"", "No room to ride in this park"}}};
    }
    if (watched.room)
        rows.push_back({{"", "This park is big: room for " + std::to_string(*watched.room) + " riders"}});
    rows.push_back({{"Camera", name(watched.view)}});
    if (watched.explains)
        rows.push_back({{"", hint(watched.view, watched.device)}});
    if (!watched.notice.empty())
        rows.push_back({{"", watched.notice}});
    return rows;
}

std::optional<ui::Rect> mark_rect(const kinetra::EyeCamera &eye, const SeenRider &rider) {
    const auto at = eye.screen(rider.body.at(Joint::head) + kinetra::Vec3{0, 0, look::mark_above_head});
    if (!at)
        return std::nullopt;
    const ui::Rect mark{*at - mark_size / 2, mark_size};
    const Vec2 viewport = eye.viewport();
    const bool seen =
        mark.right() > 0 && mark.left() < viewport.x && mark.bottom() > 0 && mark.top() < viewport.y;
    return seen ? std::optional{mark} : std::nullopt;
}

void mark_frame(ui::Frame &frame, const kinetra::EyeCamera &eye, const SeenRider &rider, std::size_t index) {
    const auto mark = mark_rect(eye, rider);
    if (!mark)
        return;
    frame.explain(*mark, "skatepark.watch.mark");
    if (frame.runtime())
        ui::draw_text_button(*frame.runtime(), frame.theme(), *mark, std::to_string(index + 1), 1, true);
}

}
