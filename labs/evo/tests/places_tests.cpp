#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/open_world.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/session.h"
#include "evo/presentation/theme.h"
#include "evo/regions.h"

#include <kinetra/view/gestures.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/explain.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using evo::Region;
using kinetra::SyntheticInput;
using kinetra::Vec2;

constexpr std::array screens{Vec2{390, 844}, Vec2{844, 390}, Vec2{1920, 1080}};

kinetra::Aabb box_of(kinetra::ui::Rect rect) {
    return {rect.corner, rect.corner + rect.size};
}
bool inside(kinetra::Aabb outer, kinetra::Aabb inner, float slack = 0.01f) {
    return inner.min.x >= outer.min.x - slack && inner.min.y >= outer.min.y - slack &&
           inner.max.x <= outer.max.x + slack && inner.max.y <= outer.max.y + slack;
}
bool holds(kinetra::Aabb box, Vec2 point) {
    return inside(box, {point, point});
}

struct Screen {
    Screen(Region start, Vec2 viewport, int seconds = 0, std::uint32_t seed = 3) {
        evo::World world(evo::regions_settings(start), seed, evo::graduate_founders(evo::stored_schools()));
        for (int tick = 0; tick < seconds * 60; ++tick)
            world.tick();
        open(std::move(world), viewport);
    }
    Screen(evo::World world, Vec2 viewport) { open(std::move(world), viewport); }

    void run(int frames = 1) {
        for (int frame = 0; frame < frames; ++frame)
            session->advance(1.0 / 60, input.next_frame(), camera);
    }
    evo::Application &application() { return session->application(); }
    evo::MapContent content() {
        return evo::map_content(application(), evo::theme(), evo::camera_view(camera));
    }
    kinetra::ui::Rect map() {
        const auto layout = evo::map_layout(application(), evo::theme(), camera.viewport);
        REQUIRE(layout.has_value());
        return layout->map;
    }
    kinetra::ui::MinimapFit fit() {
        const kinetra::Input none{};
        kinetra::ui::FrameState state;
        const auto theme = evo::theme();
        const kinetra::ui::Frame frame(none, theme, evo::map_scale(theme, camera.viewport), state);
        return kinetra::ui::minimap_fit(frame, map(), content().world);
    }
    std::vector<evo::MapName> names() {
        const auto theme = evo::theme();
        const auto shown = content();
        return evo::map_names(theme, evo::map_name_scale(theme, camera.viewport), fit(), shown.places);
    }
    void touch(Vec2 at) {
        input.touch_down(9, at);
        run();
        input.touch_up(9);
        run(2);
    }

    kinetra::Camera2D camera;
    SyntheticInput input;
    std::unique_ptr<evo::Session> session;

  private:
    void open(evo::World world, Vec2 viewport) {
        camera.viewport = viewport;
        session = evo::create_session(std::move(world), std::make_shared<kinetra_lab::GuideMemory>());
        application().time().set_paused(true);
        input.move_to(viewport - Vec2{2, 2});
        run(3);
    }
};

const evo::MapPlace &place_at(const evo::MapContent &content, Region region) {
    return content.places.at(static_cast<std::size_t>(region));
}
}

TEST_CASE("the large world's map shows its four places, home by its own name, on every screen (#1204)") {
    for (const Vec2 viewport : screens)
        for (const auto start : evo::all_regions) {
            CAPTURE(viewport.x);
            CAPTURE(evo::region_name(start));
            Screen screen(start, viewport);
            const auto content = screen.content();
            REQUIRE(content.places.size() == evo::region_count);
            CHECK(place_at(content, Region::meadow).name == (start == Region::meadow ? "HOME" : "MEADOW"));
            CHECK(place_at(content, Region::maze).name == "MAZE");
            CHECK(place_at(content, Region::rift).name == "RIFT");
            CHECK(place_at(content, Region::river).name == "RIVER");
            for (const auto region : evo::all_regions) {
                const auto &place = place_at(content, region);
                CHECK(place.reached == (region == start));
                CHECK(inside(content.world, place.area));
                CHECK(inside(box_of(screen.map()), box_of(screen.fit().to_screen(place.area))));
            }
            CHECK(inside(content.world, screen.application().world().bounds()));
            const auto layout = evo::map_layout(screen.application(), evo::theme(), viewport);
            CHECK(layout->bounds.size.x <= viewport.x / 2);
            CHECK(layout->bounds.right() <= viewport.x / 2);
        }
}

TEST_CASE("a name on the map overlaps no other name and stays inside the map, at every size of the land") {
    for (const Vec2 viewport : screens)
        for (const auto start : evo::all_regions)
            for (const int seconds : {0, 300}) {
                CAPTURE(viewport.x);
                CAPTURE(evo::region_name(start));
                CAPTURE(seconds);
                Screen screen(start, viewport, seconds);
                for (const Vec2 look :
                     {Vec2{}, Vec2{-128, 0}, Vec2{-48, 112}, Vec2{600, -900}, Vec2{9000, 0}}) {
                    CAPTURE(look.x);
                    screen.application().clear_selection();
                    screen.camera.position = look;
                    screen.run();
                    const auto names = screen.names();
                    if (kinetra::length(look) < 200)
                        REQUIRE(names.size() == evo::region_count);
                    const auto map = box_of(screen.map());
                    for (std::size_t one = 0; one < names.size(); ++one) {
                        CHECK(inside(map, box_of(names[one].rect)));
                        for (std::size_t other = one + 1; other < names.size(); ++other)
                            CHECK_FALSE(box_of(names[one].rect).overlaps(box_of(names[other].rect)));
                    }
                }
            }
}

TEST_CASE("a tap within 22 pixels of a place puts the camera inside it and changes nothing in the world") {
    for (const Vec2 viewport : screens) {
        Screen screen(Region::meadow, viewport);
        const auto before = screen.application().world().fingerprint();
        std::array<int, evo::region_count> taps{};
        for (const auto &place : evo::region_places())
            for (const Vec2 away : {Vec2{}, Vec2{21, 0}, Vec2{-21, 0}, Vec2{0, 21}, Vec2{0, -21},
                                    Vec2{14, 14}, Vec2{-14, 14}, Vec2{14, -14}, Vec2{-14, -14}}) {
                CAPTURE(viewport.x);
                CAPTURE(evo::region_name(place.region));
                CAPTURE(away.x);
                CAPTURE(away.y);
                screen.application().clear_selection();
                screen.camera.position = {};
                screen.run();
                const auto fit = screen.fit();
                const auto box = fit.to_screen(place.area);
                const Vec2 edge{away.x < 0   ? box.left()
                                : away.x > 0 ? box.right()
                                             : box.center().x,
                                away.y < 0   ? box.top()
                                : away.y > 0 ? box.bottom()
                                             : box.center().y};
                const Vec2 at = edge + away;
                if (!screen.map().contains(at))
                    continue;
                const auto shown = screen.content();
                const bool nearer = std::ranges::any_of(shown.places, [&](const evo::MapPlace &other) {
                    return other.area.min != place.area.min &&
                           kinetra::ui::distance_to(fit.to_screen(other.area), at) <=
                               kinetra::ui::distance_to(box, at);
                });
                const bool on_group = std::ranges::any_of(shown.marks, [&](const auto &mark) {
                    return kinetra::distance(fit.to_screen(mark.at), at) <= mark.radius * 2;
                });
                if (nearer || on_group)
                    continue;
                screen.touch(at);
                ++taps.at(static_cast<std::size_t>(place.region));
                CHECK(holds(place.area, screen.camera.position));
                CHECK(screen.application().world().fingerprint() == before);
            }
        for (const auto region : {Region::maze, Region::rift, Region::river})
            CHECK(taps.at(static_cast<std::size_t>(region)) >= 3);
    }
}

TEST_CASE("a mouse held still on a place keeps the camera there, and a drag from it looks where it points") {
    Screen screen(Region::meadow, {1920, 1080});
    const auto rift = evo::region_place(Region::rift).area;
    const auto box = screen.fit().to_screen(rift);
    const Vec2 beside{box.left() - 12, box.center().y};
    screen.input.move_to(beside).press_button(kinetra::MouseButton::left);
    screen.run(5);
    CHECK(screen.camera.position == rift.center());
    const auto fit = screen.fit();
    const Vec2 target{-60, 40};
    screen.input.move_to(fit.to_screen(target));
    screen.run(2);
    CHECK(kinetra::distance(screen.camera.position, target) < 3 / fit.pixels_per_unit);
    screen.input.release_button(kinetra::MouseButton::left);
    screen.run();
}

TEST_CASE("a tap inside a place, or on a group near one, looks exactly there") {
    Screen screen(Region::rift, {1920, 1080});
    const Vec2 corner{-88, 72};
    auto fit = screen.fit();
    screen.touch(fit.to_screen(corner));
    CHECK(kinetra::distance(screen.camera.position, corner) < 2 / fit.pixels_per_unit);
    REQUIRE_FALSE(screen.application().clusters().empty());
    const auto group = screen.application().clusters().front().center;
    const auto rift = evo::region_place(Region::rift).area;
    REQUIRE_FALSE(holds(rift, group));
    fit = screen.fit();
    screen.touch(fit.to_screen(group));
    CHECK(kinetra::distance(screen.camera.position, group) < 2 / fit.pixels_per_unit);
}

TEST_CASE("a place fills on the map when the line reaches it, and not when the view gets there") {
    evo::World world(evo::regions_settings(Region::river), 3, evo::graduate_founders(evo::stored_schools()));
    Screen looking(world, {390, 844});
    looking.application().clear_selection();
    looking.camera.position = evo::region_place(Region::maze).area.center();
    looking.run(3);
    CHECK_FALSE(place_at(looking.content(), Region::maze).reached);

    int seconds = 0;
    while (!world.reached(Region::meadow) && seconds < 600) {
        for (int tick = 0; tick < 60; ++tick)
            world.tick();
        ++seconds;
    }
    REQUIRE(world.reached(Region::meadow));
    Screen reached(std::move(world), {390, 844});
    CHECK(place_at(reached.content(), Region::meadow).reached);
}

TEST_CASE("the stored open world keeps a map without places, fitted to the ground it knows") {
    Screen screen(evo::stored_open_world(), {390, 844});
    const auto content = screen.content();
    CHECK(content.places.empty());
    CHECK_FALSE(content.areas.empty());
    CHECK(screen.names().empty());
}

TEST_CASE("the guide explains each start with its own card, and leaves nothing unexplained") {
    const std::array<std::pair<Region, std::string_view>, evo::region_count> starts{
        {{Region::meadow, "evo.start.meadow"},
         {Region::maze, "evo.start.maze"},
         {Region::rift, "evo.start.rift"},
         {Region::river, "evo.start.river"}}};
    std::vector<std::string> told;
    for (const auto &[start, card] : starts) {
        CAPTURE(card);
        CHECK(evo::world_card(evo::regions_settings(start)) == card);
        told.push_back(evo::world_explain_card(evo::regions_settings(start)).what);
        Screen screen(start, {1280, 800});
        const auto &entries = screen.session->explained().entries();
        CHECK(std::ranges::any_of(entries, [&](const auto &entry) { return entry.card == card; }));
        CHECK(kinetra::ui::unexplained(screen.session->explained(), screen.session->cards()).empty());
    }
    std::ranges::sort(told);
    CHECK(std::ranges::adjacent_find(told) == told.end());
    CHECK(evo::world_card(evo::one_line_settings()) == "evo.habitat.one_line");
    CHECK(evo::world_card(evo::river_settings()) == "evo.habitat.river");
}
