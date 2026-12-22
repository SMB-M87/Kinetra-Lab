#include "skatepark/presentation/rider_model.h"

#include "skatepark/look.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/surface_mesh.h>

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <span>
#include <utility>

namespace skatepark {
namespace {

using kinetra::Vec2;
using kinetra::Vec3;
using Outline = std::vector<Vec3>;

constexpr int corners = 16, dome_rows = 3;
constexpr float crease = 1.2f;
constexpr float sole = -body::ankle_height;
constexpr float wrist = 0.8f, wrist_radius = 0.03f;
constexpr float sleeve_length = 0.9f, sleeve_room = 0.009f;

struct Ring {
    float height, deep, wide, forward{};
};

Vec2 around(float share) {
    return kinetra::unit_vector(4 * kinetra::asin(1) * share);
}

float part_of(int step, int steps) {
    return static_cast<float>(step) / static_cast<float>(steps);
}

kinetra::SurfaceMesh upright(std::span<const Ring> rings) {
    std::vector<Outline> outlines;
    for (const auto &ring : rings) {
        auto &outline = outlines.emplace_back();
        for (int corner = 0; corner < corners; ++corner) {
            const Vec2 at = around(part_of(corner, corners));
            outline.emplace_back(ring.forward + ring.deep * at.x, ring.wide * at.y, ring.height);
        }
    }
    return kinetra::loft_mesh(outlines, crease);
}

std::vector<Ring> dome(float height, float radius, float way) {
    std::vector<Ring> rings;
    for (int row = 0; row < dome_rows; ++row) {
        const Vec2 at = around(part_of(row, 4 * dome_rows)) * radius;
        rings.push_back({height + way * at.x, at.y, at.y});
    }
    return rings;
}

kinetra::SurfaceMesh bone(float length, float from, float to, std::initializer_list<Ring> between = {}) {
    auto rings = dome(0, from, -1);
    rings.push_back({0, from, from});
    rings.insert(rings.end(), between.begin(), between.end());
    rings.push_back({length, to, to});
    const auto end = dome(length, to, 1);
    rings.insert(rings.end(), end.rbegin(), end.rend());
    return upright(rings);
}

kinetra::SurfaceMesh sleeve(const Limb &arm) {
    auto rings = dome(0, arm.from_radius, -1);
    const float hem = arm.to_radius + sleeve_room;
    rings.push_back({0, arm.from_radius, arm.from_radius});
    rings.push_back({sleeve_length * body::upper_arm, hem, hem});
    return upright(rings);
}

struct Slice {
    float along, half_width, top;
};

kinetra::SurfaceMesh shoe() {
    constexpr std::array slices{Slice{-0.075f, 0.026f, -0.03f}, Slice{-0.06f, 0.041f, 0.01f},
                                Slice{-0.01f, 0.046f, 0.03f},   Slice{0.05f, 0.046f, 0.005f},
                                Slice{0.12f, 0.050f, -0.02f},   Slice{0.19f, 0.046f, -0.033f},
                                Slice{0.225f, 0.030f, -0.048f}, Slice{0.236f, 0.012f, -0.062f}};
    std::vector<Outline> outlines;
    for (const auto &slice : slices) {
        auto &outline = outlines.emplace_back();
        const float middle = (sole + slice.top) / 2, half = (slice.top - sole) / 2;
        for (int corner = 0; corner < corners; ++corner) {
            const Vec2 at = around(part_of(corner, corners));
            const bool under = 2 * corner > corners;
            outline.emplace_back(slice.along, slice.half_width * at.x, under ? sole : middle + half * at.y);
        }
    }
    return kinetra::loft_mesh(outlines);
}

std::shared_ptr<const kinetra::LitMesh> lit(kinetra::SurfaceMesh mesh) {
    return std::make_shared<kinetra::LitMesh>(std::move(mesh));
}

std::shared_ptr<const kinetra::LitMesh> lit(std::initializer_list<Ring> rings) {
    return lit(upright(std::span(rings.begin(), rings.size())));
}

kinetra::Pose along(Vec3 from, Vec3 to) {
    return {from, kinetra::rotation_between({0, 0, 1}, to - from)};
}

constexpr const Limb &limb_from(Joint joint) {
    for (const auto &limb : limbs)
        if (limb.from == joint)
            return limb;
    return limbs.front();
}

Joint after(Joint joint, std::size_t steps) {
    return static_cast<Joint>(static_cast<std::size_t>(joint) + steps);
}

}

void RiderMotion::ticked(const RiderPose &pose) {
    before_ = now_;
    now_ = pose;
}

RiderPose RiderMotion::seen(float share) const {
    RiderPose pose = now_;
    for (std::size_t joint = 0; joint < joint_count; ++joint)
        pose.joints[joint] = kinetra::lerp(before_.joints[joint], now_.joints[joint], share);
    pose.pelvis = kinetra::slerp(before_.pelvis, now_.pelvis, share);
    pose.chest = kinetra::slerp(before_.chest, now_.chest, share);
    pose.head = kinetra::slerp(before_.head, now_.head, share);
    for (std::size_t foot = 0; foot < pose.feet.size(); ++foot)
        pose.feet[foot] = kinetra::slerp(before_.feet[foot], now_.feet[foot], share);
    return pose;
}

RiderModel::RiderModel()
    : hips_{lit({{-0.10f, 0.070f, 0.110f},
                 {-0.05f, 0.105f, 0.155f},
                 {0.02f, 0.106f, 0.148f},
                 {0.10f, 0.080f, 0.115f}}),
            look::trousers},
      chest_{lit({{-0.44f, 0.130f, 0.176f},
                  {-0.30f, 0.114f, 0.152f},
                  {-0.12f, 0.122f, 0.168f},
                  {-0.02f, 0.115f, 0.185f},
                  {0.040f, 0.086f, 0.165f},
                  {0.085f, 0.060f, 0.075f}}),
             look::shirt},
      head_{lit({{-0.18f, 0.052f, 0.050f},
                 {-0.10f, 0.050f, 0.048f, 0.005f},
                 {-0.095f, 0.062f, 0.050f, 0.022f},
                 {-0.05f, 0.092f, 0.074f, 0.010f},
                 {0.02f, 0.100f, 0.082f},
                 {0.08f, 0.070f, 0.060f}}),
            look::skin},
      helmet_{lit({{-0.005f, 0.110f, 0.094f, -0.004f},
                   {0.012f, 0.142f, 0.100f, 0.026f},
                   {0.022f, 0.118f, 0.102f, 0.002f},
                   {0.060f, 0.108f, 0.094f},
                   {0.100f, 0.076f, 0.066f},
                   {0.122f, 0.034f, 0.030f},
                   {0.126f, 0, 0}}),
              look::helmet},
      shoe_{lit(shoe()), look::shoes} {
    const auto &forearm = limb_from(Joint::left_elbow);
    const auto &thigh = limb_from(Joint::left_hip), &shin = limb_from(Joint::left_knee);
    arm_ = {{{lit(sleeve(limb_from(Joint::left_shoulder))), look::shirt},
             {lit(bone(body::lower_arm, forearm.from_radius, forearm.to_radius,
                       {{wrist * body::lower_arm, wrist_radius, wrist_radius}})),
              look::skin}}};
    leg_ = {{{lit(bone(body::upper_leg, thigh.from_radius, thigh.to_radius)), look::trousers},
             {lit(bone(body::lower_leg, shin.from_radius, shin.to_radius)), look::trousers}}};
}

void RiderModel::show(const RiderPose &pose, float sky, std::vector<kinetra::LitPiece> &pieces) const {
    const auto add = [&](const Drawn &drawn, const kinetra::Pose &at) {
        pieces.push_back({.mesh = drawn.shape, .surface = {.color = drawn.color}, .pose = at, .sky = sky});
    };
    add(hips_, {pose.at(Joint::pelvis), pose.pelvis});
    add(chest_, {pose.at(Joint::chest), pose.chest});
    add(head_, {pose.at(Joint::head), pose.head});
    add(helmet_, {pose.at(Joint::head), pose.head});
    const auto add_limb = [&](const std::array<Drawn, 2> &limb, Joint first) {
        for (std::size_t half = 0; half < limb.size(); ++half)
            add(limb[half], along(pose.at(after(first, half)), pose.at(after(first, half + 1))));
    };
    for (const auto shoulder : {Joint::left_shoulder, Joint::right_shoulder})
        add_limb(arm_, shoulder);
    for (const auto hip : {Joint::left_hip, Joint::right_hip})
        add_limb(leg_, hip);
    add(shoe_, {pose.at(Joint::left_ankle), pose.feet[0]});
    add(shoe_, {pose.at(Joint::right_ankle), pose.feet[1]});
}

std::optional<kinetra::ui::Rect> rider_on_screen(const kinetra::EyeCamera &eye, const RiderPose &pose) {
    std::optional<kinetra::ui::Rect> box;
    for (const Vec3 joint : pose.joints) {
        const auto at = eye.screen(joint);
        if (!at)
            return std::nullopt;
        if (!box)
            box = {*at, {}};
        const Vec2 low{std::min(box->left(), at->x), std::min(box->top(), at->y)};
        const Vec2 high{std::max(box->right(), at->x), std::max(box->bottom(), at->y)};
        box = {low, high - low};
    }
    return box;
}

}
