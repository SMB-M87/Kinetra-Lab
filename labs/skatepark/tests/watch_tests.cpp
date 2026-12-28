#include "watch_helpers.h"

#include "skatepark/frame_room.h"
#include "skatepark/presentation/park_model.h"
#include "skatepark/presentation/ride_screen.h"
#include "skatepark/presentation/session.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/simulation/quaternion.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

using kinetra::Key;
using kinetra::Vec2;
using kinetra::Vec3;
using skatepark::Joint;
using skatepark::SeenRider;
using skatepark::WatchAction;
using skatepark::WatchView;
using skatepark::testing::desktop;
using skatepark::testing::phone;
using skatepark::testing::phone_on_its_side;
using skatepark::testing::Player;
using skatepark::testing::Viewer;
using skatepark::testing::watched_park;

namespace {

constexpr float finger = 24;

SeenRider standing(const skatepark::ParkScene &place, Vec2 at, int turn = 0) {
    const skatepark::Rider rider(place.scene, {.place = at, .turn = turn});
    const skatepark::RiderFigure figure(place.scene, rider.state());
    return {skatepark::BoardMotion(rider.state().board).seen(1), figure.pose()};
}

kinetra::EyeCamera from(Vec3 place, Vec3 target, Vec2 viewport = desktop) {
    return skatepark::eye_camera(kinetra::looking_at({.place = place, .field_of_view = 0.8f}, target),
                                 viewport);
}

skatepark::Park with_wall() {
    return {skatepark::testing::ground(),
            {.kind = skatepark::PartKind::platform,
             .place = {0, 0},
             .sizes = {{skatepark::Size::length, 1},
                       {skatepark::Size::width, 6},
                       {skatepark::Size::height, 1.2f}}}};
}

struct Triangle {
    std::size_t rider;
    std::array<Vec3, 3> corners;
};

std::vector<Triangle> drawn(std::span<const SeenRider> riders, std::optional<Vec3> eye = {}) {
    static const skatepark::RiderModel bodies;
    static const skatepark::SkateboardModel boards;
    std::vector<Triangle> all;
    for (std::size_t rider = 0; rider < riders.size(); ++rider) {
        std::vector<kinetra::LitPiece> pieces;
        boards.show(riders[rider].board, 1, pieces);
        if (!eye || !skatepark::rider_fills_the_view(*eye, riders[rider].body))
            bodies.show(riders[rider].body, 1, pieces);
        for (const auto &piece : pieces) {
            const auto &mesh = piece.mesh->mesh();
            const auto at = [&](std::size_t corner) {
                return kinetra::to_world(piece.pose, mesh.vertices[mesh.indices[corner]].position);
            };
            for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
                all.push_back({rider, {at(i), at(i + 1), at(i + 2)}});
        }
    }
    return all;
}

std::optional<std::size_t> drawn_at(std::span<const Triangle> triangles, const kinetra::SolidScene &park,
                                    const kinetra::EyeCamera &eye, Vec2 pixel) {
    const auto ray = eye.ray(pixel);
    const auto concrete = park.cast(ray, eye.range().farthest);
    float nearest = concrete ? concrete->distance : eye.range().farthest;
    std::optional<std::size_t> rider;
    for (const auto &[of, corners] : triangles) {
        const Vec3 one = corners[1] - corners[0], other = corners[2] - corners[0];
        const Vec3 across = kinetra::cross(ray.direction, other);
        const float whole = kinetra::dot(one, across);
        if (std::abs(whole) < 1e-9f)
            continue;
        const Vec3 to_eye = ray.origin - corners[0], turned = kinetra::cross(to_eye, one);
        const float u = kinetra::dot(to_eye, across) / whole, v = kinetra::dot(ray.direction, turned) / whole;
        const float away = kinetra::dot(other, turned) / whole;
        if (u >= 0 && v >= 0 && u + v <= 1 && away > 0 && away < nearest) {
            nearest = away;
            rider = of;
        }
    }
    return rider;
}

struct Way {
    Key turn, next, camera;
};

SeenRider moved(SeenRider rider, Vec3 by) {
    for (Vec3 &joint : rider.body.joints)
        joint = joint + by;
    return rider;
}

bool on_the_picture(const kinetra::EyeCamera &eye, const SeenRider &rider) {
    return std::ranges::any_of(rider.body.joints, [&eye](Vec3 joint) {
        const auto at = eye.screen(joint);
        return at && at->x >= 0 && at->x <= eye.viewport().x && at->y >= 0 && at->y <= eye.viewport().y;
    });
}

Vec3 sun_at(skatepark::look::Hour hour) {
    return skatepark::daylight(hour).toward_sun;
}

}

TEST_CASE("A click on a rider chooses that rider, and the one in front when two stand in line") {
    const auto place = skatepark::park_scene({skatepark::testing::ground()});
    const std::vector riders{standing(place, {4, 0}), standing(place, {8, 0}), standing(place, {4, 3})};
    const auto eye = from({-4, 0, 1.2f}, {8, 0, 1});
    const auto at = [&](std::size_t rider, Joint joint) { return *eye.screen(riders[rider].body.at(joint)); };
    const auto chosen = [&](Vec2 pixel, float reach = 0) {
        return skatepark::rider_at(eye, place.scene, riders, pixel, reach);
    };
    CHECK(chosen(at(0, Joint::chest)) == 0);
    CHECK(chosen(at(1, Joint::pelvis)) == 0);
    CHECK(chosen(at(2, Joint::chest)) == 2);
    CHECK(chosen(at(2, Joint::left_knee)) == 2);
    CHECK_FALSE(chosen(at(2, Joint::chest) + Vec2{60, 0}, finger));
    const Vec2 beside = at(2, Joint::head) - Vec2{0, 18};
    CHECK_FALSE(chosen(beside));
    CHECK(chosen(beside, finger) == 2);
}

TEST_CASE("A rider who shows beside the one in front can be chosen there") {
    const auto place = skatepark::park_scene({skatepark::testing::ground()});
    const std::vector riders{standing(place, {4, 0}), standing(place, {8, 0.9f})};
    const auto eye = from({-4, 0, 1.2f}, {8, 0, 1});
    const auto chest = *eye.screen(riders[1].body.at(Joint::chest));
    REQUIRE(kinetra::distance(chest, *eye.screen(riders[0].body.at(Joint::chest))) < 80);
    CHECK(skatepark::rider_at(eye, place.scene, riders, chest, finger) == 1);
    CHECK(skatepark::rider_at(eye, place.scene, riders, *eye.screen(riders[0].body.at(Joint::chest)),
                              finger) == 0);
}

TEST_CASE("A rider who shows under the board of the one in front can be chosen there") {
    const auto place = skatepark::park_scene({skatepark::testing::ground()});
    const std::vector riders{standing(place, {0, 4}), standing(place, {0.2f, 8})};
    const auto eye = from({0, 0, 0.05f}, {0, 8, 0.05f});
    const auto triangles = drawn(riders);
    const auto under = *eye.screen(riders[1].board.pose.position - Vec3{0.2f, 0, 0});
    const auto deck = *eye.screen(riders[0].board.pose.position + Vec3{0, 0, 0.06f});
    REQUIRE(drawn_at(triangles, place.scene, eye, under) == 1);
    REQUIRE(drawn_at(triangles, place.scene, eye, deck) == 0);
    for (const float reach : {0.f, finger}) {
        CHECK(skatepark::rider_at(eye, place.scene, riders, under, reach) == 1);
        CHECK(skatepark::rider_at(eye, place.scene, riders, deck, reach) == 0);
    }
}

TEST_CASE("A limb or a board just in front of the outline of another rider is chosen there") {
    struct Close {
        SeenRider front, behind;
        Vec3 eye;
        Vec2 from, to;
    };
    const auto place = skatepark::park_scene({skatepark::testing::ground()});
    for (const auto &[front, behind, eye_place, first, last] : {Close{standing(place, {0.55f, -0.15f}, 3),
                                                                      standing(place, {0, 0}, 1),
                                                                      {1.2f, 1.5f, 1.6f},
                                                                      {588, 314},
                                                                      {600, 342}},
                                                                Close{standing(place, {-0.25f, 0.25f}, 3),
                                                                      standing(place, {0, 0}, 1),
                                                                      {-0.2f, 2.4f, 0.3f},
                                                                      {618, 684},
                                                                      {680, 694}}}) {
        CAPTURE(eye_place.z);
        const std::vector riders{front, behind};
        const auto eye = from(eye_place, {0, 0, 0.8f});
        const auto triangles = drawn(riders), hidden = drawn(std::span(riders).subspan(1));
        int hits = 0, wrong = 0;
        for (float x = first.x; x <= last.x; ++x)
            for (float y = first.y; y <= last.y; ++y)
                if (drawn_at(triangles, place.scene, eye, {x, y}) == 0 &&
                    drawn_at(hidden, place.scene, eye, {x, y})) {
                    ++hits;
                    wrong += skatepark::rider_at(eye, place.scene, riders, {x, y}, 0) != 0;
                }
        CAPTURE(hits);
        CHECK(hits > 20);
        CHECK(wrong == 0);
    }
}

TEST_CASE("Far away the rider drawn at a pixel is still the one chosen, in whatever order they come") {
    const auto place = skatepark::park_scene({skatepark::testing::ground()});
    const std::vector riders{standing(place, {0.25f, 1.5f}, 1), standing(place, {0, 0})};
    const std::vector turned_round{riders[1], riders[0]};
    const auto triangles = drawn(riders);
    for (const float away : {15.f, 40.f, 100.f}) {
        CAPTURE(away);
        const auto eye = from({0, -away, 0.6f}, {0.1f, 0, 0.8f});
        const float half = 1100 / away, step = half / 9;
        std::array<int, 2> hits{};
        int wrong = 0;
        for (float x = -half; x <= half; x += step)
            for (float y = -half; y <= half; y += step) {
                const Vec2 pixel = desktop / 2 + Vec2{x, y};
                const auto seen = drawn_at(triangles, place.scene, eye, pixel);
                if (!seen)
                    continue;
                ++hits.at(*seen);
                wrong += skatepark::rider_at(eye, place.scene, riders, pixel, 0) != *seen;
                wrong += skatepark::rider_at(eye, place.scene, turned_round, pixel, 0) != 1 - *seen;
            }
        CHECK(hits[0] > 10);
        CHECK(hits[1] > 10);
        CHECK(wrong == 0);
    }
}

TEST_CASE("A limb that passes close beside the camera is chosen, not the rider behind it") {
    const auto place = skatepark::park_scene({skatepark::testing::ground()});
    const std::vector riders{standing(place, {0, 0}), standing(place, {0.8f, -2.15f})};
    const auto eye = skatepark::eye_camera(
        {.place = {0.2f, 0.2f, 0.55f}, .turn = -2.26f, .tilt = 1.6f, .field_of_view = skatepark::look::lens},
        desktop);
    REQUIRE_FALSE(skatepark::rider_fills_the_view(eye.eye(), riders[0].body));
    const auto triangles = drawn(riders);
    const auto behind = drawn(std::span(riders).subspan(1));
    int hits = 0, wrong = 0;
    for (float x = 4; x < desktop.x; x += 20)
        for (float y = 4; y < desktop.y; y += 20)
            if (drawn_at(triangles, place.scene, eye, {x, y}) == 0 &&
                drawn_at(behind, place.scene, eye, {x, y})) {
                ++hits;
                wrong += skatepark::rider_at(eye, place.scene, riders, {x, y}, 0) != 0;
            }
    CHECK(hits > 50);
    CHECK(wrong == 0);
}

TEST_CASE("Behind concrete only what still shows of a rider can be chosen") {
    const auto place = skatepark::park_scene(with_wall());
    const std::vector riders{standing(place, {3, 0})};
    const auto low = from({-6, 0, 0.5f}, {3, 0, 0.8f});
    for (const auto joint : {Joint::pelvis, Joint::left_knee, Joint::head})
        for (const float reach : {0.f, finger})
            CHECK_FALSE(
                skatepark::rider_at(low, place.scene, riders, *low.screen(riders[0].body.at(joint)), reach));
    const auto higher = from({-6, 0, 1.7f}, {3, 0, 1});
    CHECK(skatepark::rider_at(higher, place.scene, riders, *higher.screen(riders[0].body.at(Joint::head)),
                              0) == 0);
    CHECK_FALSE(skatepark::rider_at(higher, place.scene, riders,
                                    *higher.screen(riders[0].body.at(Joint::left_ankle)), 0));
}

TEST_CASE("A rider is in view in the picture and up to 3 metres around it, on every side") {
    const auto place = skatepark::park_scene({skatepark::testing::ground()});
    const auto rider = standing(place, {0, 0});
    const Vec3 middle = rider.body.at(Joint::pelvis);
    const auto eye = from(middle - Vec3{0, 10, 0}, middle);
    CHECK(skatepark::in_view(eye, rider));
    struct Side {
        Vec3 way;
        float beside, beyond;
    };
    for (const auto &[way, beside, beyond] : {Side{{-1, 0, 0}, 9, 11.5f}, Side{{1, 0, 0}, 9, 11.5f},
                                              Side{{0, 0, 1}, 7, 9.5f}, Side{{0, 0, -1}, 7, 9.5f}}) {
        CAPTURE(way.x);
        CAPTURE(way.z);
        const auto near = moved(rider, way * beside);
        REQUIRE_FALSE(on_the_picture(eye, near));
        CHECK(skatepark::in_view(eye, near));
        CHECK_FALSE(skatepark::in_view(eye, moved(rider, way * beyond)));
        CHECK_FALSE(skatepark::in_view(eye, moved(rider, way * 100)));
    }
    CHECK_FALSE(skatepark::in_view(eye, moved(rider, {0, -12, 0})));
    CHECK_FALSE(skatepark::in_view(eye, moved(rider, {0, -100, 0})));
}

TEST_CASE("Under a low sun the shadow of a rider beside the picture still lies in it") {
    using skatepark::look::Hour;
    const auto place = skatepark::park_scene({skatepark::testing::ground()});
    const auto eye = from({0, -10, 2}, {0, 0, 0});
    const auto rider = standing(place, {-12.5f, 0});
    REQUIRE_FALSE(skatepark::in_view(eye, rider));
    const Vec3 head = rider.body.at(Joint::head), evening = sun_at(Hour::evening);
    const auto lands = place.scene.cast({head, -evening}, 100);
    REQUIRE(lands);
    CHECK(kinetra::distance(Vec2{head.x, head.y}, Vec2{lands->point().x, lands->point().y}) > 3.6f * head.z);
    CHECK(skatepark::shadow_in_view(eye, place.scene, rider, evening));
    CHECK_FALSE(skatepark::shadow_in_view(eye, place.scene, rider, sun_at(Hour::noon)));
    CHECK_FALSE(skatepark::shadow_in_view(eye, place.scene, standing(place, {12.5f, 0}), evening));
    CHECK_FALSE(skatepark::shadow_in_view(eye, place.scene, standing(place, {-20, 0}), evening));
}

TEST_CASE("A rider behind the camera is not in view, and the shadow ahead of it is") {
    const auto place = skatepark::park_scene({skatepark::testing::ground()});
    const Vec3 evening = sun_at(skatepark::look::Hour::evening);
    const auto rider = standing(place, {evening.x * 2, evening.y * 2});
    const auto eye = from({0, 0, 1.7f}, {-evening.x * 10, -evening.y * 10, 1});
    REQUIRE(std::ranges::none_of(rider.body.joints,
                                 [&eye](Vec3 joint) { return eye.screen(joint).has_value(); }));
    CHECK_FALSE(skatepark::in_view(eye, rider));
    CHECK(skatepark::shadow_in_view(eye, place.scene, rider, evening));
    CHECK_FALSE(skatepark::shadow_in_view(eye, place.scene, rider, {-evening.x, -evening.y, evening.z}));
}

TEST_CASE("The higher a rider is in the air, the farther away the shadow is looked for") {
    const auto place = skatepark::park_scene({skatepark::testing::ground()});
    const Vec3 afternoon = sun_at(skatepark::look::Hour::afternoon);
    const auto eye = from({0, -10, 2}, {0, 0, 0});
    const auto rider = standing(place, {13, 2});
    const auto flies = moved(rider, {0, 0, 3});
    REQUIRE_FALSE(skatepark::in_view(eye, rider));
    REQUIRE_FALSE(skatepark::in_view(eye, flies));
    CHECK_FALSE(skatepark::shadow_in_view(eye, place.scene, rider, afternoon));
    CHECK(skatepark::shadow_in_view(eye, place.scene, flies, afternoon));
}

TEST_CASE("Where the light meets nothing behind a rider there is no shadow to see") {
    const auto place = skatepark::park_scene({skatepark::testing::ground()});
    const Vec3 evening = sun_at(skatepark::look::Hour::evening);
    const auto rider = standing(place, {0, 0});
    const auto eye = from({0, -10, 2}, {0, 0, 0});
    CHECK(skatepark::shadow_in_view(eye, place.scene, rider, evening));
    CHECK_FALSE(skatepark::shadow_in_view(eye, kinetra::SolidScene{}, rider, evening));
}

TEST_CASE("Whatever rider is drawn at a pixel is the rider a click there chooses" *
          doctest::test_suite("long")) {
    const auto park = skatepark::reference_park();
    const auto place = skatepark::park_scene(park);
    skatepark::Crowd crowd(park, 8, 3);
    REQUIRE(crowd.count() == 8);
    std::mt19937 random(5);
    int hits = 0, wrong = 0, empty = 0, taken = 0;
    std::set<std::size_t> met;
    for (int view = 0; view < 60; ++view) {
        for (int tick = 0; tick < 60; ++tick)
            crowd.step();
        const auto riders = crowd.seen(1);
        const auto triangles = drawn(riders);
        const auto &target = riders[static_cast<std::size_t>(view) % riders.size()];
        Vec3 aside{};
        aside.x = 7 * kinetra::uniform_signed_unit(random);
        aside.y = 7 * kinetra::uniform_signed_unit(random);
        aside.z = 1 + 2 * kinetra::uniform_unit(random);
        const auto eye = from(target.board.middle() + aside, target.board.middle());
        if (skatepark::testing::room_around(place.scene, eye.eye()) < 0.3f)
            continue;
        for (int shot = 0; shot < 25; ++shot) {
            Vec2 pixel = desktop / 2;
            pixel.x += 90 * kinetra::uniform_signed_unit(random);
            pixel.y += 90 * kinetra::uniform_signed_unit(random);
            const auto seen = drawn_at(triangles, place.scene, eye, pixel);
            const auto chosen = skatepark::rider_at(eye, place.scene, riders, pixel, 6);
            if (seen) {
                ++hits;
                wrong += chosen != seen;
                met.insert(*seen);
            } else {
                ++empty;
                taken += skatepark::rider_at(eye, place.scene, riders, pixel, 0).has_value();
            }
        }
    }
    CAPTURE(empty);
    CHECK(met.size() == 8);
    REQUIRE(hits > 200);
    CHECK(wrong == 0);
    CHECK(taken <= empty / 10);
}

TEST_CASE("A click anywhere on a rider close by chooses that rider, seen from every side") {
    const auto place = skatepark::park_scene({skatepark::testing::ground()});
    const std::vector riders{standing(place, {0, 0})};
    const auto triangles = drawn(riders);
    const Vec3 middle = riders[0].body.at(Joint::pelvis);
    for (const Vec2 side : {Vec2{2.5f, 0}, Vec2{-2.5f, 0}, Vec2{0, 2.5f}, Vec2{0, -2.5f}, Vec2{1.8f, 1.8f},
                            Vec2{-1.8f, 1.8f}}) {
        CAPTURE(side.x);
        CAPTURE(side.y);
        const auto eye = from(middle + Vec3{side.x, side.y, 0.6f}, middle);
        int hits = 0, missed = 0;
        for (float x = 0; x < desktop.x; x += 9)
            for (float y = 0; y < desktop.y; y += 9)
                if (drawn_at(triangles, place.scene, eye, {x, y})) {
                    ++hits;
                    missed += skatepark::rider_at(eye, place.scene, riders, {x, y}, 6) != 0;
                }
        CHECK(hits > 300);
        CHECK(missed == 0);
    }
}

TEST_CASE("Watching starts as a drone that follows the first rider") {
    Viewer viewer;
    CHECK(viewer.session->view() == WatchView::drone);
    REQUIRE(viewer.session->chosen() == 0);
    CHECK(viewer.session->riders().count() == 3);
    const auto from_rider = [&] {
        return viewer.session->eye().place - viewer.session->seen().at(0).board.middle();
    };
    viewer.watch(2);
    const auto before = from_rider(), start = viewer.session->seen().at(0).board.middle();
    viewer.watch(8);
    CHECK(kinetra::length(viewer.session->seen().at(0).board.middle() - start) > 1);
    CHECK(kinetra::length(from_rider() - before) < 2.5f);
    const auto eye = viewer.eye();
    const auto at = eye.screen(viewer.session->seen().at(0).board.middle());
    REQUIRE(at);
    CHECK(kinetra::distance(*at, desktop / 2) < 80);
}

TEST_CASE("Dragging turns the drone, by mouse and by finger, and chooses nobody") {
    for (const bool by_finger : {false, true}) {
        CAPTURE(by_finger);
        Viewer viewer;
        viewer.stop();
        viewer.watch(1);
        const float turn = viewer.session->eye().turn, tilt = viewer.session->eye().tilt;
        const Vec2 start = desktop / 2;
        if (by_finger)
            viewer.touch.input.touch_down(1, start);
        else
            viewer.touch.input.move_to(start).press_button(kinetra::MouseButton::left);
        viewer.touch.frames(1);
        for (int step = 1; step <= 20; ++step) {
            const Vec2 at = start + Vec2{10.f * static_cast<float>(step), 6.f * static_cast<float>(step)};
            if (by_finger)
                viewer.touch.input.touch_move(1, at);
            else
                viewer.touch.input.move_to(at);
            viewer.touch.frames(1);
        }
        if (by_finger)
            viewer.touch.input.touch_up(1);
        else
            viewer.touch.input.release_button(kinetra::MouseButton::left);
        viewer.watch(1);
        CHECK(kinetra::wrapped_angle(viewer.session->eye().turn - turn) < -0.4f);
        CHECK(viewer.session->eye().tilt < tilt - 0.2f);
        CHECK(viewer.session->chosen() == 0);
        CHECK(viewer.session->view() == WatchView::drone);
    }
}

TEST_CASE("The wheel, a pinch, Q and E, and B with the stick bring the drone closer and farther") {
    enum class By { wheel, pinch, keys, pad };
    for (const auto by : {By::wheel, By::pinch, By::keys, By::pad}) {
        CAPTURE(static_cast<int>(by));
        Viewer viewer;
        viewer.stop();
        viewer.watch(1);
        const auto away = [&] {
            return kinetra::length(viewer.session->eye().place - viewer.session->seen().at(0).board.middle());
        };
        const auto zoom = [&](bool closer) {
            auto &input = viewer.touch.input;
            switch (by) {
            case By::wheel:
                input.scroll(closer ? 5.f : -5.f);
                break;
            case By::pinch: {
                const float wide = closer ? 60.f : 260.f, reach = closer ? 10.f : -10.f;
                input.touch_down(1, desktop / 2 - Vec2{wide, 0}).touch_down(2, desktop / 2 + Vec2{wide, 0});
                viewer.touch.frames(1);
                for (int step = 1; step <= 15; ++step) {
                    const float now = wide + reach * static_cast<float>(step);
                    input.touch_move(1, desktop / 2 - Vec2{now, 0});
                    input.touch_move(2, desktop / 2 + Vec2{now, 0});
                    viewer.touch.frames(1);
                }
                input.touch_up(1).touch_up(2);
                break;
            }
            case By::keys:
                viewer.hold(closer ? Key::e : Key::q, 0.6);
                break;
            case By::pad:
                input.press(Key::pad_b);
                viewer.hold(closer ? Key::pad_up : Key::pad_down, 0.6);
                input.release(Key::pad_b);
                break;
            }
            viewer.watch(1.5);
        };
        const float start = away();
        zoom(false);
        const float farther = away();
        CHECK(farther > start * 1.2f);
        zoom(true);
        CHECK(away() < farther * 0.85f);
        CHECK(viewer.session->view() == WatchView::drone);
        CHECK(viewer.session->chosen() == 0);
    }
}

TEST_CASE("Letters, arrows and the controller turn the drone, choose, change the camera and pause") {
    for (const auto &[turn, next, camera] :
         {Way{Key::a, Key::space, Key::c}, Way{Key::left, Key::space, Key::c},
          Way{Key::pad_left, Key::pad_a, Key::pad_b}}) {
        Viewer viewer;
        viewer.watch(0.5);
        const float before = viewer.session->eye().turn;
        viewer.hold(turn, 0.6);
        viewer.watch(0.5);
        CHECK(std::abs(kinetra::wrapped_angle(viewer.session->eye().turn - before)) > 0.5f);
        viewer.tap(next);
        CHECK(viewer.session->chosen() == 1);
        viewer.tap(next);
        viewer.tap(next);
        CHECK(viewer.session->chosen() == 0);
        viewer.tap(camera);
        CHECK(viewer.session->view() == WatchView::free);
        viewer.tap(camera);
        CHECK(viewer.session->view() == WatchView::behind);
        viewer.tap(camera);
        CHECK(viewer.session->view() == WatchView::drone);
    }
    Viewer viewer;
    viewer.tap(Key::p);
    CHECK(viewer.session->paused());
    viewer.touch.input.press(Key::pad_b);
    viewer.touch.frames(1);
    viewer.tap(Key::pad_a);
    viewer.touch.input.release(Key::pad_b);
    viewer.touch.frames();
    CHECK_FALSE(viewer.session->paused());
    CHECK(viewer.session->chosen() == 0);
    CHECK(viewer.session->view() == WatchView::drone);
}

TEST_CASE("The free camera flies and looks by letters, arrows, controller, drag and finger") {
    for (const bool pad : {false, true}) {
        CAPTURE(pad);
        Viewer viewer;
        viewer.show(WatchView::free);
        const auto start = viewer.session->eye();
        viewer.hold(pad ? Key::pad_right : Key::d, 0.5);
        const auto flown = viewer.session->eye();
        CHECK(kinetra::length(flown.place - start.place) > 2);
        CHECK(flown.turn == doctest::Approx(start.turn));
        if (pad)
            viewer.touch.input.press(Key::pad_b);
        viewer.hold(pad ? Key::pad_left : Key::left, 0.5);
        if (pad)
            viewer.touch.input.release(Key::pad_b);
        viewer.touch.frames();
        CHECK(kinetra::wrapped_angle(viewer.session->eye().turn - flown.turn) > 0.5f);
        CHECK(viewer.session->view() == WatchView::free);
    }
    Viewer viewer(phone);
    viewer.show(WatchView::free);
    viewer.touch.show_controls();
    REQUIRE(viewer.touch.shows("skatepark.watch.stick"));
    const auto start = viewer.session->eye();
    viewer.touch.input.touch_down(1, {90, 740});
    viewer.touch.frames(1);
    viewer.touch.input.touch_move(1, {90, 690});
    viewer.watch(0.5);
    const auto flown = viewer.session->eye();
    CHECK(kinetra::dot(flown.place - start.place, kinetra::sight_direction(start.turn, start.tilt)) > 2);
    viewer.touch.input.touch_down(2, {300, 300});
    viewer.touch.frames(1);
    for (int step = 1; step <= 10; ++step) {
        viewer.touch.input.touch_move(2, {300 - 12.f * static_cast<float>(step), 300});
        viewer.touch.frames(1);
    }
    CHECK(kinetra::wrapped_angle(viewer.session->eye().turn - flown.turn) < -0.1f);
}

TEST_CASE("A click and a tap in the picture choose the rider under them, in every view and on every screen" *
          doctest::test_suite("long")) {
    for (const Vec2 viewport : {desktop, phone, phone_on_its_side})
        for (const auto view : {WatchView::drone, WatchView::free, WatchView::behind})
            for (const bool by_finger : {false, true}) {
                CAPTURE(viewport.x);
                CAPTURE(static_cast<int>(view));
                CAPTURE(by_finger);
                Viewer viewer(viewport);
                viewer.watch(1);
                viewer.touch.input.scroll(-9);
                viewer.watch(2);
                viewer.show(view);
                viewer.stop();
                viewer.watch(1);
                const auto riders = viewer.session->seen();
                const auto place = skatepark::park_scene(skatepark::testing::watched_park());
                for (std::size_t rider = 0; rider < riders.size(); ++rider) {
                    const auto eye = viewer.eye();
                    const auto at = eye.screen(riders[rider].body.at(Joint::chest));
                    if (!at || at->x < 0 || at->y < 30 || at->x > viewport.x || at->y > viewport.y * 0.6f ||
                        skatepark::rider_at(eye, place.scene, riders, *at, 0) != rider)
                        continue;
                    if (by_finger)
                        viewer.finger(*at);
                    else
                        viewer.click(*at);
                    CHECK(viewer.session->chosen() == rider);
                    viewer.watch(1);
                }
            }
}

TEST_CASE("In the free camera a tap where the stick appears still chooses the rider seen there") {
    Viewer viewer(phone);
    viewer.stop();
    viewer.show(WatchView::free);
    viewer.touch.show_controls();
    const auto target = viewer.session->seen().at(2).body.at(Joint::chest);
    int tries = 0;
    for (; tries < 400; ++tries) {
        const auto at = viewer.eye().screen(target);
        if (at && at->x > 40 && at->x < 150 && at->y > 690 && at->y < 760)
            break;
        const Vec2 off = at ? *at - Vec2{90, 730} : Vec2{200, 0};
        viewer.touch.input.touch_down(4, {330, 300});
        viewer.touch.frames(1);
        const float x = std::clamp(-off.x, -40.f, 40.f), y = std::clamp(-off.y, -40.f, 40.f);
        viewer.touch.input.touch_move(4, {330 + (x < 0 ? -16.f : 16.f) + x, 300 + y});
        viewer.touch.frames(1);
        viewer.touch.input.touch_up(4);
        viewer.touch.frames(1);
    }
    REQUIRE(tries < 400);
    const auto at = *viewer.eye().screen(target);
    REQUIRE(viewer.session->chosen() != 2);
    viewer.finger(at);
    CHECK(viewer.session->chosen() == 2);
}

TEST_CASE("Inside a rider who is left out of the picture a click chooses the rider who is drawn") {
    int clicks = 0, wrong = 0;
    for (const auto &[seed, target] :
         {std::pair<std::uint32_t, std::size_t>{2, 2}, std::pair<std::uint32_t, std::size_t>{5, 1}}) {
        Viewer viewer(desktop, watched_park(), {.riders = 3, .seed = seed});
        viewer.stop();
        viewer.show(WatchView::free);
        const auto riders = viewer.session->seen();
        const auto inside = [&] {
            return skatepark::rider_fills_the_view(viewer.session->eye().place, riders[0].body);
        };
        for (int push = 0; push < 200 && !inside(); ++push) {
            viewer.hold(Key::w, 0.05);
            viewer.watch(0.5);
        }
        const auto off = [&] {
            const auto now = viewer.session->eye();
            const auto wanted = kinetra::looking_at(now, riders.at(target).body.at(Joint::pelvis));
            return Vec2{kinetra::wrapped_angle(wanted.turn - now.turn), wanted.tilt - now.tilt};
        };
        for (int step = 0; step < 400 && kinetra::length(off()) > 0.1f; ++step) {
            const Vec2 away = off();
            const Key across = away.x > 0 ? Key::left : Key::right, along = away.y > 0 ? Key::up : Key::down;
            viewer.hold(std::abs(away.x) > 0.06f ? across : along, 0.02);
        }
        if (!inside())
            continue;
        const auto eye = viewer.eye();
        const auto &park = viewer.lent.place.scene;
        const auto picture = drawn(riders, eye.eye()), with_the_left_out = drawn(riders);
        for (float x = 340; x < 940; x += 9)
            for (float y = 200; y < 600; y += 9) {
                if (drawn_at(picture, park, eye, {x, y}) != target ||
                    drawn_at(with_the_left_out, park, eye, {x, y}) != 0)
                    continue;
                for (int turn = 0; turn < 3 && viewer.session->chosen() != 0; ++turn)
                    viewer.tap(Key::space);
                viewer.click({x, y});
                ++clicks;
                wrong += viewer.session->chosen() != target;
            }
    }
    CHECK(clicks > 20);
    CHECK(wrong == 0);
}

TEST_CASE("The buttons answer a click and a finger, and a press on them reaches no rider behind them") {
    for (const Vec2 viewport : {desktop, phone, phone_on_its_side})
        for (const bool by_finger : {false, true}) {
            CAPTURE(viewport.x);
            CAPTURE(by_finger);
            Viewer viewer(viewport);
            const auto press = [&](WatchAction action) {
                if (by_finger)
                    viewer.finger(viewer.button(action));
                else
                    viewer.click(viewer.button(action));
            };
            press(WatchAction::pause);
            CHECK(viewer.session->paused());
            press(WatchAction::next);
            CHECK(viewer.session->chosen() == 1);
            press(WatchAction::camera);
            CHECK(viewer.session->view() == WatchView::free);
            CHECK(viewer.session->chosen() == 1);
            press(WatchAction::pause);
            CHECK_FALSE(viewer.session->paused());
        }
}

TEST_CASE("Choosing another rider keeps the drone's distance and height, and the free camera's place") {
    Viewer viewer(desktop);
    viewer.stop();
    viewer.watch(1);
    const auto place_of = [&] { return viewer.session->seen().at(*viewer.session->chosen()).board.middle(); };
    const auto apart = [&] { return viewer.session->eye().place - place_of(); };
    const auto before = apart();
    viewer.tap(Key::space);
    viewer.watch(3);
    CHECK(viewer.session->chosen() == 1);
    CHECK(kinetra::length(apart()) == doctest::Approx(kinetra::length(before)).epsilon(0.1));
    CHECK(apart().z == doctest::Approx(before.z).epsilon(0.15));
    viewer.show(WatchView::free);
    const auto free = viewer.session->eye();
    viewer.tap(Key::space);
    viewer.watch(1);
    CHECK(viewer.session->chosen() == 2);
    CHECK(kinetra::length(viewer.session->eye().place - free.place) < 1e-3f);
}

TEST_CASE("Behind the rider a drag gives the drone the picture") {
    Viewer viewer;
    viewer.show(WatchView::behind);
    viewer.watch(1);
    CHECK(viewer.session->view() == WatchView::behind);
    viewer.hold(Key::left, 0.2);
    CHECK(viewer.session->view() == WatchView::drone);
}

TEST_CASE("While paused the riders stand still and the camera moves") {
    Viewer viewer;
    viewer.watch(1);
    viewer.stop();
    const auto ticks = viewer.session->riders().ticks();
    const auto eye = viewer.session->eye().place;
    viewer.hold(Key::a, 0.5);
    CHECK(viewer.session->riders().ticks() == ticks);
    CHECK(kinetra::length(viewer.session->eye().place - eye) > 1);
    CHECK(viewer.shown("Paused"));
}

TEST_CASE("The strip tells the chosen rider's numbers, and what to do until you have done it") {
    Viewer viewer;
    CHECK(viewer.shown("1 of 3"));
    CHECK(viewer.shown("km/h"));
    CHECK(viewer.shown("Jumps"));
    CHECK(viewer.shown("Falls"));
    CHECK(viewer.shown("Drone"));
    CHECK(viewer.shown("wheel zooms"));
    viewer.hold(Key::a, 0.2);
    CHECK_FALSE(viewer.shown("wheel zooms"));
    viewer.tap(Key::space);
    CHECK(viewer.shown("2 of 3"));
    viewer.tap(Key::c);
    CHECK(viewer.shown("W A S D fly"));
    viewer.touch.show_controls();
    CHECK(viewer.shown("Stick flies"));
}

TEST_CASE("Everything shown has a card, in every view, on a phone and a desktop") {
    for (const Vec2 viewport : {desktop, phone, phone_on_its_side})
        for (const auto view : {WatchView::drone, WatchView::free, WatchView::behind}) {
            CAPTURE(viewport.x);
            CAPTURE(static_cast<int>(view));
            Viewer viewer(viewport);
            viewer.show(view);
            viewer.touch.show_controls();
            CHECK(viewer.unexplained() == 0);
            viewer.tap(Key::control);
            CHECK(viewer.unexplained() == 0);
        }
}

TEST_CASE("On a phone the strip, the stick and the buttons stay on the screen and off each other") {
    for (const Vec2 viewport : {phone, phone_on_its_side, Vec2{360, 640}, Vec2{320, 568}, Vec2{568, 320}}) {
        CAPTURE(viewport.x);
        Viewer viewer(viewport);
        viewer.show(WatchView::free);
        viewer.touch.show_controls();
        const kinetra::ui::Rect screen{{0, 0}, viewport};
        std::vector<kinetra::ui::Rect> all{kinetra_lab::Guide::help_rect()};
        for (const std::string_view card :
             {"skatepark.watch.strip", "skatepark.watch.stick", "skatepark.watch.ride",
              "skatepark.watch.camera", "skatepark.watch.next", "skatepark.watch.pause"}) {
            const auto &entries = viewer.session->explained().entries();
            const auto found = std::ranges::find(entries, card, &kinetra::ui::ExplainEntry::card);
            REQUIRE(found != entries.end());
            all.push_back(found->rect);
        }
        for (std::size_t one = 0; one < all.size(); ++one) {
            CAPTURE(one);
            CHECK(screen.contains(all[one].corner));
            CHECK(screen.contains(all[one].corner + all[one].size));
            for (std::size_t other = one + 1; other < all.size(); ++other) {
                CAPTURE(other);
                CHECK_FALSE(kinetra_lab::testing::covers(all[one], all[other]));
            }
        }
    }
}

TEST_CASE("Explain mode names the rider under the pointer and holds the riders") {
    Viewer viewer;
    viewer.watch(1);
    viewer.click(kinetra_lab::Guide::help_rect().center());
    REQUIRE(viewer.session->explaining());
    const auto ticks = viewer.session->riders().ticks();
    const auto chest = viewer.eye().screen(viewer.session->seen().at(0).body.at(Joint::chest));
    REQUIRE(chest);
    viewer.touch.input.move_to(*chest);
    viewer.touch.frames();
    CHECK(viewer.touch.shows("skatepark.watch.rider"));
    CHECK(viewer.session->riders().ticks() == ticks);
}

TEST_CASE("A park without room for riders is watched with the free camera") {
    for (const auto &park : {skatepark::Park{}, skatepark::Park{skatepark::testing::ground(1, 1)}}) {
        Viewer viewer(desktop, park);
        CHECK_FALSE(viewer.session->chosen());
        CHECK(viewer.session->view() == WatchView::free);
        CHECK(viewer.shown("No room to ride"));
        const auto start = viewer.session->eye().place;
        viewer.hold(Key::d, 0.5);
        CHECK(kinetra::length(viewer.session->eye().place - start) > 1);
        viewer.tap(Key::c);
        viewer.tap(Key::space);
        viewer.click(desktop / 2);
        CHECK(viewer.session->view() == WatchView::free);
        CHECK_FALSE(viewer.session->chosen());
        CHECK(viewer.unexplained() == 0);
    }
}

TEST_CASE("WATCH opens with four riders, and RIDERS in the settings panel brings eight") {
    Viewer viewer(desktop, skatepark::reference_park(), {});
    REQUIRE(viewer.session->riders().count() == 4);
    CHECK(viewer.shown("1 of 4"));
    viewer.tap(Key::space);
    viewer.tap(Key::control);
    REQUIRE(viewer.touch.shows("skatepark.settings.riders"));
    viewer.tap(Key::down);
    viewer.tap(Key::left);
    viewer.tap(Key::control);
    CHECK(viewer.session->riders().count() == 8);
    CHECK(viewer.session->chosen() == 0);
    CHECK(viewer.shown("1 of 8"));
    viewer.watch(0.2);
}

TEST_CASE("The number of riders you chose is still there after riding yourself") {
    Player player;
    player.tap(Key::v);
    REQUIRE(player.watching());
    REQUIRE(player.session->watch()->riders().count() == 4);
    for (const Key key : {Key::control, Key::down, Key::left, Key::control})
        player.tap(key);
    REQUIRE(player.session->watch()->riders().count() == 8);
    player.tap(Key::v);
    REQUIRE_FALSE(player.watching());
    player.tap(Key::v);
    REQUIRE(player.watching());
    CHECK(player.session->watch()->riders().count() == 8);
}

namespace {

struct Drawn {
    std::size_t draws{}, triangles{}, riders{};
};

Drawn drawn_by(const kinetra::LitScene &scene) {
    constexpr std::size_t sky = 1, still = 1;
    const auto triangles = [](const kinetra::LitPiece &piece) {
        return piece.mesh->mesh().indices.size() / 3;
    };
    Drawn drawn{.draws = sky + still};
    for (const auto &piece : scene.fixed)
        drawn.triangles += triangles(piece);
    std::set<const kinetra::LitMesh *> meshes;
    for (const auto &piece : scene.moving) {
        CHECK(piece.surface.color.a == 1);
        drawn.triangles += 2 * triangles(piece);
        meshes.insert(piece.mesh.get());
    }
    drawn.draws += 2 * meshes.size();
    return drawn;
}

skatepark::Park crowded(std::size_t triangles) {
    using skatepark::Size;
    constexpr std::size_t in_row = 6;
    constexpr float apart = 6, corner = -15;
    skatepark::Park park{skatepark::testing::ground(40, 40)};
    skatepark::Part quarter{
        .kind = skatepark::PartKind::quarter,
        .sizes = {{Size::radius, 2}, {Size::height, 1.5f}, {Size::width, 4}, {Size::deck, 1}}};
    const auto bare = skatepark::ParkModel(park).triangles();
    const auto each = skatepark::ParkModel({park.front(), quarter}).triangles() - bare;
    const std::size_t parts = (triangles - bare) / each;
    for (std::size_t made = 0; made < parts; ++made) {
        quarter.place = {static_cast<float>(made % in_row) * apart + corner,
                         static_cast<float>(made / in_row % in_row) * apart + corner};
        quarter.turn = static_cast<int>(made / (in_row * in_row)) * 2;
        park.push_back(quarter);
    }
    return park;
}

}

TEST_CASE("The number of riders follows from what the park leaves, and the surroundings go before riders") {
    using skatepark::FrameRoom, skatepark::room_for;
    constexpr std::size_t limit = 150000, around = 14000, rider = 8000;
    const auto room = [](std::size_t park, std::size_t wanted = 8) {
        return room_for({.park = park, .surroundings = around, .rider = rider}, wanted);
    };
    const auto filled = [](std::size_t riders, bool surroundings) {
        return limit - riders * rider - (surroundings ? around : 0);
    };
    CHECK(room(0) == FrameRoom{8, true});
    CHECK(room(filled(8, true)) == FrameRoom{8, true});
    CHECK(room(filled(8, true) + 1) == FrameRoom{8, false});
    CHECK(room(filled(8, false)) == FrameRoom{8, false});
    CHECK(room(filled(8, false) + 1) == FrameRoom{4, true});
    CHECK(room(filled(4, true) + 1) == FrameRoom{4, false});
    CHECK(room(filled(4, false) + 1) == FrameRoom{2, true});
    CHECK(room(filled(2, true) + 1) == FrameRoom{2, false});
    CHECK(room(limit) == FrameRoom{2, false});
    CHECK(room(0, 4) == FrameRoom{4, true});
    CHECK(room(filled(8, false), 4) == FrameRoom{4, true});
    CHECK(room(filled(8, false), 2) == FrameRoom{2, true});
}

TEST_CASE("Watching keeps the frame budget in the reference park, and drawing it takes what was counted") {
    Viewer viewer(desktop, skatepark::reference_park(), {.riders = 8});
    viewer.watch(1);
    const auto drawn = drawn_by(viewer.session->scene());
    MESSAGE(drawn.draws << " draws, " << drawn.triangles << " triangles");
    CHECK(viewer.session->riders().count() == 8);
    CHECK(drawn.draws <= 40);
    CHECK(drawn.triangles <= skatepark::look::most_triangles);
    CHECK_FALSE(viewer.shown("park is big"));
}

TEST_CASE("A bigger park gets fewer riders, says so, and stays within the budget" *
          doctest::test_suite("long")) {
    struct Step {
        std::size_t triangles, riders;
        bool surroundings;
    };
    for (const auto &[triangles, riders, surroundings] :
         {Step{78000, 8, false}, Step{110000, 4, false}, Step{124000, 2, false}}) {
        CAPTURE(triangles);
        Viewer viewer(desktop, crowded(triangles), {.riders = 8});
        const auto parks = viewer.lent.model.triangles();
        REQUIRE(parks > triangles - 1000);
        REQUIRE(parks <= triangles);
        const auto &scene = viewer.session->scene();
        const auto drawn = drawn_by(scene);
        MESSAGE(parks << " in the park: " << drawn.draws << " draws, " << drawn.triangles << " triangles");
        CHECK(viewer.session->riders().count() == riders);
        CHECK((scene.fixed.size() > viewer.lent.model.pieces().size()) == surroundings);
        CHECK(drawn.draws <= 40);
        CHECK(drawn.triangles <= skatepark::look::most_triangles);
        CHECK(viewer.shown("park is big") == (riders < 8));
        CHECK(viewer.shown("room for " + std::to_string(riders)) == (riders < 8));
        if (riders == 4) {
            const Viewer fewer(desktop, viewer.lent.park, {.riders = 2});
            CHECK(fewer.session->riders().count() == 2);
            CHECK(fewer.shown("room for 4"));
        }
        viewer.tap(Key::control);
        CHECK(viewer.touch.shows("skatepark.settings.riders") == (riders > 2));
    }
}

TEST_CASE("Asking for fewer riders in a big park brings the surroundings back, within the budget" *
          doctest::test_suite("long")) {
    Viewer viewer(desktop, crowded(78000), {.riders = 8});
    const auto &scene = viewer.session->scene();
    const auto park_alone = viewer.lent.model.pieces().size();
    REQUIRE(viewer.session->riders().count() == 8);
    REQUIRE(scene.fixed.size() == park_alone);
    const auto choose = [&](Key way) {
        viewer.tap(Key::control);
        viewer.tap(Key::down);
        viewer.tap(way);
        viewer.tap(Key::control);
    };
    choose(Key::right);
    CHECK(viewer.session->riders().count() == 4);
    CHECK(scene.fixed.size() > park_alone);
    CHECK(drawn_by(scene).triangles <= skatepark::look::most_triangles);
    choose(Key::left);
    CHECK(viewer.session->riders().count() == 8);
    CHECK(scene.fixed.size() == park_alone);
    CHECK(drawn_by(scene).triangles <= skatepark::look::most_triangles);
}

TEST_CASE("Keys, controller, mouse and finger each open watching from the ride and go back") {
    for (const Vec2 viewport : {desktop, phone, phone_on_its_side, Vec2{320, 568}})
        for (int way = 0; way < 4; ++way) {
            CAPTURE(viewport.x);
            if (way != 3 && viewport != desktop)
                continue;
            CAPTURE(way);
            Player player(viewport);
            const auto ask = [&](Vec2 button) {
                if (way == 0)
                    player.tap(Key::v);
                else if (way == 1)
                    player.press({Key::pad_up, Key::pad_a, Key::pad_b});
                else
                    player.press(button, way == 3);
            };
            for (int again = 0; again < 2; ++again) {
                ask(skatepark::button_rect(skatepark::RideAction::watch, viewport).center());
                REQUIRE(player.watching());
                CHECK(player.session->watch()->view() == WatchView::drone);
                CHECK_FALSE(player.session->watch()->paused());
                CHECK(player.session->title().find("watch") != std::string::npos);
                player.touch.frames(30);
                REQUIRE(player.watching());
                CHECK(player.session->watch()->view() == WatchView::drone);
                ask(skatepark::watch_button_rect(WatchAction::ride, viewport).center());
                REQUIRE_FALSE(player.watching());
                player.touch.frames(30);
                CHECK_FALSE(player.watching());
            }
        }
}

TEST_CASE("A park changed in BUILD is the park WATCH shows, and its riders ride there") {
    Player player;
    const auto parts = player.session->park().size();
    const auto solids = player.session->place().scene.size();
    const auto watched_as_built = [&] {
        player.tap(Key::v);
        REQUIRE(player.watching());
        const auto *watch = player.session->watch();
        const auto &place = player.session->place();
        const auto &built = place.scene, &ridden = watch->riders().scene();
        CHECK(ridden.size() + place.around.size() == built.size());
        for (const auto &part : player.session->park()) {
            const kinetra::Ray3 down{{part.place.x, part.place.y, 5}, {0, 0, -1}};
            const auto here = built.cast(down, 10), there = ridden.cast(down, 10);
            REQUIRE((here && there));
            CHECK(there->distance == doctest::Approx(here->distance));
        }
        for (const auto &piece : player.session->model().pieces())
            CHECK(std::ranges::any_of(watch->scene().fixed,
                                      [&](const auto &shown) { return shown.mesh == piece.mesh; }));
        CHECK(watch->riders().count() > 0);
        player.touch.frames(60);
        player.tap(Key::v);
        REQUIRE_FALSE(player.watching());
    };
    player.tap(Key::b);
    REQUIRE(player.session->build().open());
    for (std::size_t tool = 0;
         tool < player.session->build().tools().size() && player.session->park().size() == parts; ++tool) {
        player.tap(Key::e);
        player.tap(Key::space);
    }
    REQUIRE(player.session->park().size() == parts + 1);
    REQUIRE(player.session->place().scene.size() > solids);
    player.tap(Key::b);
    REQUIRE_FALSE(player.session->build().open());
    watched_as_built();
    player.tap(Key::b);
    player.tap(Key::u);
    player.tap(Key::b);
    REQUIRE(player.session->park().size() == parts);
    watched_as_built();
}

TEST_CASE("BUILD and WATCH never open inside each other") {
    Player player;
    const auto building = [&] { return player.session->build().open(); };
    player.tap(Key::b);
    REQUIRE(building());
    player.tap(Key::v);
    CHECK((building() && !player.watching()));
    player.session->open_watch();
    CHECK((building() && !player.watching()));
    player.tap(Key::b);
    REQUIRE_FALSE(building());
    player.press({Key::pad_down, Key::pad_a, Key::pad_b});
    REQUIRE(building());
    player.press({Key::pad_up, Key::pad_a, Key::pad_b});
    CHECK((building() && !player.watching()));
    player.tap(Key::b);
    REQUIRE_FALSE(building());
    player.tap(Key::v);
    REQUIRE(player.watching());
    player.tap(Key::b);
    CHECK((player.watching() && !building()));
    player.press({Key::pad_down, Key::pad_a, Key::pad_b});
    CHECK((player.watching() && !building()));
    player.tap(Key::v);
    REQUIRE_FALSE(player.watching());
    player.press({Key::b, Key::v});
    CHECK(building() != player.watching());
}

TEST_CASE("A finger anywhere on a button of the ride presses that button, on every phone") {
    using skatepark::RideAction;
    constexpr std::array buttons{std::pair{RideAction::build, Key::b}, std::pair{RideAction::watch, Key::v},
                                 std::pair{RideAction::camera, Key::c}, std::pair{RideAction::pause, Key::p}};
    for (const Vec2 viewport : {Vec2{320, 568}, Vec2{360, 640}, phone}) {
        CAPTURE(viewport.x);
        Player player(viewport);
        for (const auto &[action, back] : buttons)
            for (const float across : {0.05f, 0.95f})
                for (const float down : {0.05f, 0.95f}) {
                    CAPTURE(static_cast<int>(action));
                    CAPTURE(across);
                    CAPTURE(down);
                    const auto rect = skatepark::button_rect(action, viewport);
                    player.press(rect.corner + Vec2{rect.size.x * across, rect.size.y * down}, true);
                    REQUIRE(player.session->build().open() == (action == RideAction::build));
                    REQUIRE(player.watching() == (action == RideAction::watch));
                    REQUIRE((player.session->view() == skatepark::RideView::map) ==
                            (action == RideAction::camera));
                    REQUIRE(player.session->paused() == (action == RideAction::pause));
                    player.tap(back);
                }
    }
}

TEST_CASE("The player's ride stands still while watching and goes on after it") {
    Player player;
    player.touch.input.press(Key::w);
    player.touch.frames(90);
    player.touch.input.release(Key::w);
    player.touch.frames(1);
    const auto before = player.session->rider().state();
    REQUIRE(player.session->rider().speed() > 1);
    player.tap(Key::v);
    REQUIRE(player.watching());
    const auto held = player.session->rider().state();
    CHECK(held.ticks <= before.ticks + 4);
    player.touch.frames(120);
    CHECK(player.session->rider().state().ticks == held.ticks);
    CHECK(player.session->watch()->riders().ticks() > 200);
    player.tap(Key::v);
    player.touch.frames(10);
    CHECK_FALSE(player.watching());
    CHECK_FALSE(player.session->paused());
    CHECK(player.session->rider().state().ticks > held.ticks + 10);
    CHECK(player.session->rider().state().falls == before.falls);
}

TEST_CASE("The rolling sound of the ride stops while watching and comes back with it") {
    Player player;
    const auto rolls = [&] { return player.session->ride_sound().rolling().volume; };
    player.touch.input.press(Key::w);
    player.touch.frames(90);
    player.touch.input.release(Key::w);
    player.touch.frames(1);
    REQUIRE(rolls() > 0);
    player.tap(Key::v);
    REQUIRE(player.watching());
    CHECK(rolls() == 0);
    player.touch.frames(30);
    CHECK(rolls() == 0);
    player.tap(Key::v);
    player.touch.frames(10);
    REQUIRE_FALSE(player.watching());
    CHECK(rolls() > 0);
}

TEST_CASE("Going back with a finger shows the stick, POP and TRICK at once") {
    Player player(phone);
    const auto shown = [&](std::string_view card) {
        return std::ranges::any_of(player.session->explained().entries(),
                                   [&](const auto &entry) { return entry.card == card; });
    };
    player.press(skatepark::button_rect(skatepark::RideAction::watch, phone).center(), true);
    REQUIRE(player.watching());
    player.press(skatepark::watch_button_rect(WatchAction::ride, phone).center(), true);
    REQUIRE_FALSE(player.watching());
    player.touch.frames(10);
    for (const std::string_view card : {"skatepark.hud.stick", "skatepark.hud.pop", "skatepark.hud.trick"}) {
        CAPTURE(card);
        CHECK(shown(card));
    }
}

TEST_CASE("Watching from the ride runs every due tick when the ride was told to") {
    for (const bool every : {false, true}) {
        CAPTURE(every);
        Player player;
        if (every)
            player.session->run_every_due_tick();
        player.tap(Key::v);
        const auto before = player.session->watch()->riders().ticks();
        player.session->advance(0.5, player.touch.input.next_frame(), player.touch.camera);
        const auto ran = player.session->watch()->riders().ticks() - before;
        CHECK((ran >= 59) == every);
    }
}

TEST_CASE("Going back with A held does not make the player jump") {
    Player player;
    player.tap(Key::v);
    REQUIRE(player.watching());
    for (const Key key : {Key::pad_up, Key::pad_a, Key::pad_b})
        player.touch.input.press(key);
    player.touch.frames(40);
    REQUIRE_FALSE(player.watching());
    for (const Key key : {Key::pad_a, Key::pad_up, Key::pad_b})
        player.touch.input.release(key);
    player.touch.frames(30);
    CHECK(player.session->rider().state().pops == 0);
    player.touch.input.press(Key::pad_a);
    player.touch.frames(30);
    player.touch.input.release(Key::pad_a);
    player.touch.frames(10);
    CHECK(player.session->rider().state().pops == 1);
}

TEST_CASE("Opened by a finger, watching tells what fingers do before the first touch in it") {
    Player player(phone);
    player.press(skatepark::button_rect(skatepark::RideAction::watch, phone).center(), true);
    REQUIRE(player.watching());
    bool told = false;
    for (const auto &row : player.session->watch()->strip())
        for (const auto &item : row)
            told = told || item.value.find("pinch zooms") != std::string::npos;
    CHECK(told);
}

TEST_CASE("The hour chosen while watching stays for the ride") {
    Player player;
    player.tap(Key::v);
    const auto before = player.session->watch()->scene().light.toward_sun;
    player.tap(Key::control);
    for (const auto &entry : player.session->explained().entries())
        if (entry.card == "skatepark.settings.hour") {
            const Vec2 right = entry.rect.corner + Vec2{entry.rect.size.x, entry.rect.size.y / 2};
            player.touch.input.move_to(right - Vec2{26, 0}).click();
            break;
        }
    player.touch.frames();
    player.tap(Key::control);
    const auto chosen = player.session->watch()->scene().light.toward_sun;
    CHECK(chosen != before);
    player.tap(Key::v);
    REQUIRE_FALSE(player.watching());
    CHECK(player.session->scene().light.toward_sun == chosen);
}

TEST_CASE("The buttons of the ride keep off each other and the settings on every phone") {
    using skatepark::RideAction;
    for (const float width : {320.f, 360.f, 390.f, 568.f, 1280.f}) {
        CAPTURE(width);
        const Vec2 viewport{width, 640};
        std::vector<kinetra::ui::Rect> all{
            kinetra::SettingsOverlay::toolbar_cell(0, kinetra::SettingsOverlay::help_button_right),
            kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown)};
        for (const auto action : skatepark::screen_actions)
            all.push_back(skatepark::button_rect(action, viewport));
        for (std::size_t one = 0; one < all.size(); ++one)
            for (std::size_t other = one + 1; other < all.size(); ++other)
                CHECK_FALSE(kinetra_lab::testing::covers(all[one], all[other]));
        for (const auto &rect : all) {
            CHECK(rect.left() >= 0);
            CHECK(rect.right() <= width);
            CHECK(rect.bottom() < 80);
            for (const auto &below : all)
                if (below.top() > rect.bottom())
                    CHECK(below.top() - rect.bottom() >= 12);
        }
    }
}

TEST_CASE("The free camera stays near the park and above the ground") {
    const auto park = skatepark::testing::watched_park();
    const auto place = skatepark::park_scene(park);
    const auto extent = skatepark::park_extent(park);
    for (const Vec3 way : {Vec3{1, 0, 0}, Vec3{-1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}, Vec3{0, 0, -1}}) {
        skatepark::WatchCamera camera(park, place);
        const auto view = kinetra::looking_at(camera.view(), camera.view().place + way);
        camera.show(WatchView::free);
        skatepark::WatchControls turn;
        camera.advance(std::nullopt, turn, 0, false, desktop);
        const float per_pixel = camera.view().field_of_view / desktop.y;
        turn.drag = {kinetra::wrapped_angle(view.turn - camera.view().turn) / per_pixel,
                     (view.tilt - camera.view().tilt) / per_pixel};
        camera.advance(std::nullopt, turn, 0, false, desktop);
        for (int frame = 0; frame < 60 * 40; ++frame)
            camera.advance(std::nullopt, {.move = {0, 1}}, 1.0 / 60, false, desktop);
        const auto at = camera.view().place;
        CHECK(at.x < extent.max.x + skatepark::look::room_around);
        CHECK(at.x > extent.min.x - skatepark::look::room_around);
        CHECK(at.y < extent.max.y + skatepark::look::room_around);
        CHECK(at.z < skatepark::look::room_above + 1);
        CHECK(skatepark::testing::room_around(place.scene, at) > skatepark::look::camera_radius * 0.45f);
    }
}

TEST_CASE("The cameras never enter concrete on a short random flight" * doctest::test_suite("long")) {
    int near = 0;
    for (std::uint32_t seed = 1; seed <= 8; ++seed) {
        CAPTURE(seed);
        skatepark::testing::Flight flight;
        flight.fly(with_wall(), seed, 40);
        CHECK(flight.closest > skatepark::look::camera_radius * 0.45f);
        near += flight.near;
    }
    CHECK(near > 0);
}

TEST_CASE("Watching on slow frames lowers the detail and tells it, a capture never does") {
    for (const bool captured : {false, true}) {
        CAPTURE(captured);
        Viewer viewer(desktop, watched_park(), {.riders = 1});
        if (captured)
            viewer.session->run_every_due_tick();
        viewer.touch.step = 0;
        while (!viewer.lent.model.shaded())
            viewer.touch.frames(1);
        CHECK(viewer.session->scene().resolution.scale == 1);
        viewer.touch.step = 0.272;
        viewer.touch.frames(35);
        CHECK(viewer.session->scene().resolution.scale == (captured ? 1 : 0.5f));
        CHECK(viewer.shown("DETAIL is now LOW") != captured);
        CHECK(viewer.unexplained() == 0);
    }
}

TEST_CASE("Watching lowers the detail within ten seconds on slow frames, while the park is still shading") {
    Viewer viewer(desktop, skatepark::reference_park(), {.riders = 1});
    viewer.touch.step = 0.272;
    viewer.touch.frames(36);
    REQUIRE_FALSE(viewer.lent.model.shaded());
    CHECK(viewer.session->scene().resolution.scale == 0.5f);
}

TEST_CASE("Slow frames behind the panel and in explain mode do not count while watching") {
    for (const bool explains : {false, true}) {
        CAPTURE(explains);
        Viewer viewer(desktop, watched_park(), {.riders = 1});
        viewer.touch.step = 0;
        while (!viewer.lent.model.shaded())
            viewer.touch.frames(1);
        if (explains)
            viewer.click(kinetra_lab::Guide::help_rect().center());
        else
            viewer.tap(Key::control);
        REQUIRE(viewer.session->explaining() == explains);
        viewer.touch.step = 0.272;
        viewer.touch.frames(100);
        CHECK(viewer.session->scene().resolution.scale == 1);
        if (explains)
            viewer.click(kinetra_lab::Guide::help_rect().center());
        else
            viewer.tap(Key::control);
        viewer.touch.frames(35);
        CHECK(viewer.session->scene().resolution.scale == 0.5f);
    }
}

TEST_CASE("On a phone the strip that tells of the detail stays off the stick and the buttons of watching") {
    for (const Vec2 viewport : {phone, phone_on_its_side, Vec2{360, 640}, Vec2{320, 568}, Vec2{568, 320}})
        for (const auto view : {WatchView::drone, WatchView::free, WatchView::behind}) {
            CAPTURE(viewport.x);
            CAPTURE(static_cast<int>(view));
            Viewer viewer(viewport);
            viewer.show(view);
            viewer.touch.show_controls();
            viewer.touch.step = 0;
            while (!viewer.lent.model.shaded())
                viewer.touch.frames(1);
            viewer.touch.step = 0.272;
            viewer.touch.frames(35);
            REQUIRE(viewer.shown("DETAIL is now LOW"));
            const kinetra::ui::Rect screen{{0, 0}, viewport};
            const auto &entries = viewer.session->explained().entries();
            const auto strip =
                std::ranges::find(entries, "skatepark.watch.strip", &kinetra::ui::ExplainEntry::card);
            REQUIRE(strip != entries.end());
            CHECK(screen.contains(strip->rect.corner));
            CHECK(screen.contains(strip->rect.corner + strip->rect.size));
            for (const std::string_view card :
                 {"skatepark.watch.stick", "skatepark.watch.ride", "skatepark.watch.camera",
                  "skatepark.watch.next", "skatepark.watch.pause"}) {
                CAPTURE(card);
                const auto other = std::ranges::find(entries, card, &kinetra::ui::ExplainEntry::card);
                if (other != entries.end())
                    CHECK_FALSE(kinetra_lab::testing::covers(strip->rect, other->rect));
            }
        }
}

TEST_CASE("The longest line of the detail stays on a narrow and a wide screen, off the buttons") {
    for (const Vec2 viewport : {Vec2{320, 568}, desktop, Vec2{2560, 1080}})
        for (const bool watches : {false, true}) {
            CAPTURE(viewport.x);
            CAPTURE(watches);
            Player player(viewport);
            player.touch.step = 0;
            while (!player.session->model().shaded())
                player.touch.frames(1);
            if (watches)
                player.tap(Key::v);
            REQUIRE(player.watching() == watches);
            const auto told = [&] {
                const auto rows = watches ? player.session->watch()->strip() : player.session->strip();
                for (const auto &row : rows)
                    for (const auto &item : row)
                        if (item.value == "Less was no faster: DETAIL is FULL again")
                            return true;
                return false;
            };
            player.touch.step = 0.100;
            for (int frame = 0; frame < 200 && !told(); ++frame)
                player.touch.frames(1);
            REQUIRE(told());
            const auto &entries = player.session->explained().entries();
            const auto strip =
                std::ranges::find(entries, watches ? "skatepark.watch.strip" : "skatepark.hud.strip",
                                  &kinetra::ui::ExplainEntry::card);
            REQUIRE(strip != entries.end());
            const kinetra::ui::Rect screen{{0, 0}, viewport};
            CHECK(screen.contains(strip->rect.corner));
            CHECK(screen.contains(strip->rect.corner + strip->rect.size));
            std::vector<kinetra::ui::Rect> buttons;
            if (watches)
                for (const auto action : skatepark::watch_buttons)
                    buttons.push_back(skatepark::watch_button_rect(action, viewport));
            else
                for (const auto action : skatepark::screen_actions)
                    buttons.push_back(skatepark::button_rect(action, viewport));
            for (const auto &button : buttons)
                CHECK_FALSE(kinetra_lab::testing::covers(strip->rect, button));
        }
}

TEST_CASE("Watching at sixty frames a second keeps the full picture") {
    Viewer viewer(desktop, watched_park(), {.riders = 1});
    viewer.touch.step = 0;
    while (!viewer.lent.model.shaded())
        viewer.touch.frames(1);
    viewer.touch.step = 1.0 / 60;
    viewer.watch(8);
    CHECK(viewer.session->scene().resolution.scale == 1);
}

TEST_CASE("The detail and the choice by hand go along from the ride to watching and back") {
    const auto slow = [](Player &player) {
        player.touch.step = 0.272;
        player.touch.frames(35);
        player.touch.step = 1.0 / 60;
    };
    const auto shade = [](Player &player) {
        player.touch.step = 0;
        while (!player.session->model().shaded())
            player.touch.frames(1);
        player.touch.step = 1.0 / 60;
    };
    Player stepped;
    shade(stepped);
    slow(stepped);
    REQUIRE(stepped.session->scene().resolution.scale == 0.5f);
    stepped.tap(Key::v);
    REQUIRE(stepped.watching());
    CHECK(stepped.session->watch()->scene().resolution.scale == 0.5f);
    stepped.tap(Key::v);
    REQUIRE_FALSE(stepped.watching());
    CHECK(stepped.session->scene().resolution.scale == 0.5f);

    Player chosen;
    shade(chosen);
    chosen.tap(Key::v);
    REQUIRE(chosen.watching());
    chosen.tap(Key::control);
    std::optional<Vec2> low;
    for (const auto &entry : chosen.session->explained().entries())
        if (entry.card == "skatepark.settings.detail")
            low = Vec2{entry.rect.right() - 26, entry.rect.center().y};
    REQUIRE(low);
    chosen.press(*low, false);
    chosen.tap(Key::control);
    CHECK(chosen.session->watch()->scene().resolution.scale == 0.5f);
    slow(chosen);
    CHECK(chosen.session->watch()->scene().resolution.scale == 0.5f);
    chosen.tap(Key::v);
    REQUIRE_FALSE(chosen.watching());
    slow(chosen);
    slow(chosen);
    CHECK(chosen.session->scene().resolution.scale == 0.5f);
    for (const auto &row : chosen.session->strip())
        for (const auto &item : row)
            CHECK(item.value.find("DETAIL") == std::string::npos);
}
