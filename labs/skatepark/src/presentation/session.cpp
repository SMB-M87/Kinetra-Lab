#include "skatepark/presentation/session.h"

#include "kinetra_lab/input.h"
#include "skatepark/presentation/top_view.h"

#include <algorithm>
#include <string>
#include <utility>

namespace skatepark {
namespace {

constexpr float margin = 2, closest_zoom = 120, pan_speed = 700;

float whole_park_zoom(const kinetra::Aabb &extent, kinetra::Vec2 viewport) {
    const auto room = extent.half_extents() + kinetra::Vec2{margin, margin};
    return std::min(viewport.x / room.x, viewport.y / room.y) / 2;
}

class ParkSession final : public kinetra::Session {
  public:
    explicit ParkSession(Park park) : park_(std::move(park)), extent_(park_extent(park_)) {}

    void advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) override {
        const float whole = whole_park_zoom(extent_, camera.viewport);
        if (!looked_at_) {
            camera.position = extent_.center();
            zoom_ = 1;
            looked_at_ = true;
        }
        const float closest = std::max(closest_zoom, whole);
        camera.pixels_per_unit = std::clamp(whole * zoom_, whole, closest);
        kinetra::zoom(camera, input.wheel, {whole, closest});
        zoom_ = camera.pixels_per_unit / whole;
        const auto moved =
            camera.position + kinetra_lab::direction(input) * kinetra::pan_step(camera, elapsed, pan_speed);
        camera.position = {std::clamp(moved.x, extent_.min.x, extent_.max.x),
                           std::clamp(moved.y, extent_.min.y, extent_.max.y)};
    }

    void render(kinetra::Runtime &runtime) override {
        runtime.begin(park_surroundings);
        draw_from_above(runtime.renderer(), park_, runtime.camera.world_length(1));
        runtime.end();
    }

    std::string title() override { return "Skatepark"; }

  private:
    Park park_;
    kinetra::Aabb extent_;
    float zoom_{1};
    bool looked_at_{};
};

}

std::unique_ptr<kinetra::Session> create_session(Park park) {
    return std::make_unique<ParkSession>(std::move(park));
}

}
