#include "skatepark/presentation/session.h"

#include "kinetra_lab/status.h"
#include "skatepark/controls.h"
#include "skatepark/pieces.h"
#include "skatepark/presentation/top_view.h"

#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/simulation/clock.h>
#include <kinetra/view/time_control.h>

#include <algorithm>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <utility>

namespace skatepark {
namespace {

namespace ui = kinetra::ui;

constexpr float margin = 2, closest_zoom = 120, metres_in_view = 14;
constexpr float km_per_hour = 3.6f, strip_margin = 16;
constexpr std::uint64_t most_ticks = 12;
constexpr std::uint32_t others_seed = 1;

float whole_park_zoom(const kinetra::Aabb &extent, kinetra::Vec2 viewport) {
    const auto room = extent.half_extents() + kinetra::Vec2{margin, margin};
    return std::min(viewport.x / room.x, viewport.y / room.y) / 2;
}

ui::TouchControls<RideAction> touch_controls() {
    return ui::TouchControls<RideAction>{{ui::floating(ui::move_stick<RideAction>()),
                                          ui::action_button(RideAction::pop, "POP"),
                                          ui::action_button(RideAction::trick, "TRICK")}};
}

std::string number(float value, int decimals, const char *unit) {
    std::ostringstream text;
    text << std::fixed << std::setprecision(decimals) << std::max(value, 0.f) << ' ' << unit;
    return text.str();
}

std::string doing(const Rider &rider) {
    const auto &state = rider.state();
    if (state.stance == Stance::fallen)
        return "Fallen";
    if (rider.airborne())
        return "In the air";
    if (state.stance == Stance::crouching)
        return "Crouching";
    return state.travel < 0 ? "Backwards" : "Riding";
}

class ParkSession final : public RideSession {
  public:
    ParkSession(Park park, const Spot &start, std::size_t others)
        : park_(std::move(park)), extent_(park_extent(park_)), place_(park_scene(park_)),
          rider_(place_.scene, start), others_(park_, others, others_seed) {}

    void advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) override {
        actions_ = controls_.read(input, bindings(), actions_, camera.viewport);
        if (actions_[RideAction::pause].started)
            time_.toggle_pause();
        if (actions_[RideAction::camera].started)
            whole_ = !whole_;
        ride(elapsed);
        look(camera);
    }

    void render(kinetra::Runtime &runtime) override {
        runtime.begin(park_surroundings);
        draw_from_above(runtime.renderer(), park_, runtime.camera.world_length(1));
        for (std::size_t i = 0; i < others_.count(); ++i)
            draw_rider(runtime.renderer(), others_.rider(i), seen_at(others_.rider(i)),
                       above_ground(others_.rider(i)), runtime.camera.world_length(1), others_color);
        draw_rider(runtime.renderer(), rider_, seen_at(rider_), above_ground(rider_),
                   runtime.camera.world_length(1));
        const auto &theme = runtime.theme();
        const auto rows = status();
        const auto span = controls_.free_span(runtime.camera.viewport);
        const float room = std::max(0.f, span.width() - 2 * strip_margin);
        float widest = 1;
        for (const auto &row :
             ui::status_strip_layout(theme, rows, {}, std::numeric_limits<float>::max(), 1).rows)
            for (const auto &item : row)
                widest = std::max(widest, item.item.size.x);
        const float scale = std::min(1.f, room / (widest + 2 * theme.metrics.padding));
        ui::draw_status_strip(
            runtime, theme, rows,
            ui::status_strip_layout(theme, rows,
                                    {span.left + strip_margin, runtime.camera.viewport.y - strip_margin},
                                    room, scale),
            scale);
        controls_.draw(runtime, theme);
        runtime.end();
    }

    std::string title() override { return "Skatepark"; }
    const Rider &rider() const override { return rider_; }
    const Riders &others() const override { return others_; }
    bool paused() const override { return time_.paused(); }

    std::vector<ui::StatusRow> status() const override {
        return {{{"Speed", number(rider_.speed() * km_per_hour, 0, "km/h")},
                 {"Height", number(rider_.height(), 2, "m")},
                 {"Air", number(above_ground(rider_), 2, "m")}},
                {kinetra_lab::running_item(ui::default_theme(), !paused()), {"", doing(rider_)}}};
    }

  private:
    void ride(double elapsed) {
        auto controls = ride_controls(actions_);
        controls.pop = controls.pop || waiting_.pop;
        controls.trick = controls.trick || waiting_.trick;
        controls.restart = controls.restart || waiting_.restart;
        const auto ticks = clock_.advance(elapsed, most_ticks, time_.mode());
        for (std::uint64_t tick = 0; tick < ticks; ++tick) {
            rider_.step(place_.scene, controls);
            others_.step();
            controls.restart = false;
        }
        waiting_ = ticks > 0 || paused() ? RideControls{.restart = ticks == 0 && controls.restart} : controls;
    }

    kinetra::Vec2 seen_at(const Rider &rider) const {
        const auto &board = rider.state().board;
        const auto at = board.pose().position;
        const float behind = (static_cast<float>(clock_.interpolation()) - 1) * feel::tick_seconds;
        return kinetra::Vec2{at.x, at.y} + kinetra::Vec2{board.velocity.x, board.velocity.y} * behind;
    }

    float above_ground(const Rider &rider) const {
        const auto at = rider.state().board.pose().position;
        const auto ground = place_.scene.cast({at, {0, 0, -1}}, most_height);
        const float wheel = kinetra::RollingSettings{}.wheel_radius;
        return ground && rider.airborne() ? std::max(ground->distance - wheel, 0.f) : 0;
    }

    void look(kinetra::Camera2D &camera) {
        const float whole = whole_park_zoom(extent_, camera.viewport);
        if (whole_) {
            camera.position = extent_.center();
            camera.pixels_per_unit = whole;
            return;
        }
        const float closest = std::max(closest_zoom, whole);
        const float usual = std::min(camera.viewport.x, camera.viewport.y) / metres_in_view;
        camera.pixels_per_unit = std::clamp(usual * zoom_, whole, closest);
        kinetra::zoom(camera, actions_.zoom, {whole, closest});
        zoom_ = camera.pixels_per_unit / usual;
        camera.position = seen_at(rider_);
    }

    static constexpr float most_height = 100;

    Park park_;
    kinetra::Aabb extent_;
    ParkScene place_;
    Rider rider_;
    Riders others_;
    ui::TouchControls<RideAction> controls_{touch_controls()};
    Actions actions_{};
    RideControls waiting_{};
    kinetra::TimeControl time_;
    kinetra::RunClock clock_{feel::ticks_per_second};
    float zoom_{1};
    bool whole_{};
};

}

std::unique_ptr<RideSession> create_session(Park park, const Spot &start, std::size_t others) {
    return std::make_unique<ParkSession>(std::move(park), start, others);
}

}
