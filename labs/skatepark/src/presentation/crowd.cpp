#include "skatepark/presentation/crowd.h"

#include "skatepark/feel.h"
#include "skatepark/pieces.h"

#include <kinetra/simulation/solid3.h>

#include <algorithm>
#include <array>
#include <utility>

namespace skatepark {
namespace {

using kinetra::Vec2;
using kinetra::Vec3;

constexpr Vec3 board_half{0.40f, 0.117f, 0.076f}, board_middle{0, 0, 0.049f};
constexpr float ring_apart = 2, around_the_picture = 3;

struct Part {
    Vec3 from, to;
    float radius;
};

constexpr std::array shirt{Part{{0, -0.055f, -0.40f}, {0, -0.055f, -0.05f}, 0.12f},
                           Part{{0, 0.055f, -0.40f}, {0, 0.055f, -0.05f}, 0.12f}};
constexpr std::array helmet{Part{{-0.02f, 0, 0.04f}, {0.02f, 0, 0.04f}, 0.085f},
                            Part{{0.04f, 0, 0.015f}, {0.12f, 0, 0.015f}, 0.045f},
                            Part{{0.085f, -0.035f, 0.015f}, {0.085f, 0.035f, 0.015f}, 0.045f}};
constexpr Part shoe{{-0.03f, 0, -0.03f}, {0.19f, 0, -0.04f}, 0.045f};

class Bodies {
  public:
    explicit Bodies(std::span<const SeenRider> riders) {
        for (std::size_t rider = 0; rider < riders.size(); ++rider) {
            const auto &[board, body, travel] = riders[rider];
            add(rider, kinetra::Solid{kinetra::box_block(board_half),
                                      {kinetra::to_world(board.pose, board_middle), board.pose.rotation}});
            for (const auto &limb : limbs)
                add(rider, kinetra::tube_between(body.at(limb.from), body.at(limb.to),
                                                 std::max(limb.from_radius, limb.to_radius)));
            const auto widen = [&](Joint joint, kinetra::Quaternion turn, const Part &part) {
                const kinetra::Pose at{body.at(joint), turn};
                add(rider, kinetra::tube_between(kinetra::to_world(at, part.from),
                                                 kinetra::to_world(at, part.to), part.radius));
            };
            for (const auto &part : shirt)
                widen(Joint::chest, body.chest, part);
            for (const auto &part : helmet)
                widen(Joint::head, body.head, part);
            widen(Joint::left_ankle, body.feet[0], shoe);
            widen(Joint::right_ankle, body.feet[1], shoe);
        }
    }

    std::optional<std::size_t> first(const kinetra::SolidScene &park, const kinetra::Ray3 &ray,
                                     float farthest) const {
        const auto body = scene_.cast(ray, farthest);
        if (!body)
            return std::nullopt;
        const auto concrete = park.cast(ray, body->distance);
        if (concrete && concrete->distance < body->distance)
            return std::nullopt;
        const auto of =
            std::ranges::find(owners_, body->solid, &std::pair<kinetra::SolidHandle, std::size_t>::first);
        return of->second;
    }

  private:
    void add(std::size_t rider, kinetra::Solid solid) {
        owners_.emplace_back(scene_.insert(std::move(solid)), rider);
    }

    kinetra::SolidScene scene_;
    std::vector<std::pair<kinetra::SolidHandle, std::size_t>> owners_;
};

bool near_the_picture(const kinetra::EyeCamera &eye, Vec3 point) {
    const auto at = eye.screen(point);
    const float around = eye.pixels_per_unit(point) * around_the_picture;
    return at && at->x > -around && at->x < eye.viewport().x + around && at->y > -around &&
           at->y < eye.viewport().y + around;
}

}

Filmed SeenRider::filmed() const {
    return {.point = board.middle(),
            .velocity = board.velocity,
            .ahead = kinetra::rotated({travel, 0, 0}, board.pose.rotation)};
}

Crowd::Crowd(const Park &park, std::size_t count, std::uint32_t seed) : riders_(park, count, seed) {
    for (std::size_t i = 0; i < riders_.count(); ++i) {
        const auto &state = riders_.rider(i).state();
        const RiderFigure figure(riders_.scene(), state);
        shown_.push_back({BoardMotion(state.board), figure, RiderMotion(figure.pose())});
    }
}

void Crowd::step() {
    riders_.step();
    for (std::size_t i = 0; i < shown_.size(); ++i) {
        auto &[board, figure, body, lay] = shown_[i];
        const auto &state = riders_.rider(i).state();
        figure.step(riders_.scene(), state, moves_of(state));
        const bool lies = state.stance == Stance::fallen;
        if (riders_.controls(i).restart || (std::exchange(lay, lies) && !lies)) {
            board.put(state.board);
            body.put(figure.pose());
        } else {
            board.ticked(state.board, feel::tick_seconds);
            body.ticked(figure.pose());
        }
    }
}

std::vector<SeenRider> Crowd::seen(float share) const {
    std::vector<SeenRider> all;
    all.reserve(shown_.size());
    for (std::size_t i = 0; i < shown_.size(); ++i)
        all.push_back(
            {shown_[i].board.seen(share), shown_[i].body.seen(share), riders_.rider(i).state().travel});
    return all;
}

bool in_view(const kinetra::EyeCamera &eye, const SeenRider &rider) {
    return std::ranges::any_of(rider.body.joints,
                               [&eye](Vec3 joint) { return near_the_picture(eye, joint); });
}

bool shadow_in_view(const kinetra::EyeCamera &eye, const kinetra::SolidScene &park, const SeenRider &rider,
                    Vec3 toward_sun) {
    return std::ranges::any_of(rider.body.joints, [&](Vec3 joint) {
        const auto lands = park.cast({joint, -toward_sun}, eye.range().farthest);
        return lands && near_the_picture(eye, lands->point());
    });
}

std::optional<std::size_t> rider_at(const kinetra::EyeCamera &eye, const kinetra::SolidScene &park,
                                    std::span<const SeenRider> riders, Vec2 pixel, float reach) {
    const Bodies bodies(riders);
    const float farthest = eye.range().farthest;
    if (const auto hit = bodies.first(park, eye.ray(pixel), farthest))
        return hit;
    std::optional<std::size_t> nearest;
    for (std::size_t rider = 0; rider < riders.size(); ++rider)
        for (const Vec3 joint : riders[rider].body.joints) {
            const auto at = eye.screen(joint);
            if (!at)
                continue;
            const float away = kinetra::distance(*at, pixel);
            if (away <= reach && bodies.first(park, eye.ray(*at), farthest) == rider) {
                reach = away;
                nearest = rider;
            }
        }
    for (int ring = 1; static_cast<float>(ring) * ring_apart <= reach; ++ring)
        for (int way = 0; way < turns; ++way) {
            const Vec2 beside = pixel + heading(way) * (static_cast<float>(ring) * ring_apart);
            if (const auto hit = bodies.first(park, eye.ray(beside), farthest))
                return hit;
        }
    return nearest;
}

}
