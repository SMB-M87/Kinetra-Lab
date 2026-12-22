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
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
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

namespace {
kinetra::Input tap_at(Vec2 at, float density = 1) {
    SyntheticInput input;
    auto frame = input.touch_tap(9, at).next_frame();
    frame.density = density;
    return frame;
}

float outside(kinetra::ui::Rect box, Vec2 at) {
    const Vec2 nearest{std::clamp(at.x, box.left(), box.right()), std::clamp(at.y, box.top(), box.bottom())};
    return kinetra::distance(nearest, at);
}

struct Meant {
    Vec2 look;
    bool place{}, sure{true};
};
Meant meant_by(const evo::MapContent &content, const kinetra::ui::MinimapFit &fit, float scale, float reach,
               Vec2 at) {
    Meant meant{.look = fit.to_world(at)};
    constexpr float doubt = 0.05f;
    for (const auto &group : content.marks) {
        const float past = kinetra::distance(fit.to_screen(group.at), at) - group.radius * scale;
        if (past <= doubt) {
            meant.sure = past < -doubt;
            return meant;
        }
    }
    std::array<float, evo::region_count> away{};
    for (std::size_t place = 0; place < away.size(); ++place)
        away.at(place) = outside(fit.to_screen(content.places[place].area), at);
    auto order = away;
    std::ranges::sort(order);
    if (order[0] == 0)
        return meant;
    if (std::abs(order[0] - reach) < doubt || order[0] < doubt || order[1] - order[0] < doubt) {
        meant.sure = false;
        return meant;
    }
    if (order[0] < reach) {
        const auto nearest = static_cast<std::size_t>(std::ranges::find(away, order[0]) - away.begin());
        meant.look = content.places[nearest].area.center();
        meant.place = true;
    }
    return meant;
}
}

TEST_CASE("every tap on the map means its group, the place around it, the nearest place in reach or its own "
          "point") {
    const auto theme = evo::theme();
    for (const Vec2 viewport : screens)
        for (const auto start : evo::all_regions)
            for (const float density : {1.f, 2.f}) {
                CAPTURE(viewport.x);
                CAPTURE(evo::region_name(start));
                CAPTURE(density);
                Screen screen(start, viewport);
                const auto content = screen.content();
                const auto fit = screen.fit();
                const float scale = evo::map_scale(theme, viewport);
                const auto names = screen.names();
                int at_places = 0, at_points = 0, wrong = 0;
                for (float y = fit.inner.top() + 1; y < fit.inner.bottom(); y += 5)
                    for (float x = fit.inner.left() + 1; x < fit.inner.right(); x += 5) {
                        const Vec2 at{x, y};
                        auto meant = meant_by(content, fit, scale, 22 * density, at);
                        const bool on_name = std::ranges::any_of(
                            names, [&](const auto &name) { return outside(name.rect, at) < 1; });
                        if (!meant.sure || on_name)
                            continue;
                        meant.look = {std::clamp(meant.look.x, content.world.min.x, content.world.max.x),
                                      std::clamp(meant.look.y, content.world.min.y, content.world.max.y)};
                        evo::MapState state;
                        const auto press = evo::press_map(screen.application(), tap_at(at, density),
                                                          screen.camera, theme, state);
                        const bool right = press.taken && press.look_at &&
                                           kinetra::distance(*press.look_at, meant.look) < 0.01f;
                        if (!right && ++wrong <= 3)
                            FAIL_CHECK("a tap at " << x << ", " << y << " should look at " << meant.look.x
                                                   << ", " << meant.look.y);
                        ++(meant.place ? at_places : at_points);
                    }
                CHECK(wrong == 0);
                CHECK(at_places > 20);
                CHECK(at_points > 20);
            }
}

TEST_CASE("a tap on a place leaves the line it followed, and the camera stays there while the world runs") {
    for (const bool by_mouse : {false, true}) {
        CAPTURE(by_mouse);
        Screen screen(Region::meadow, {390, 844});
        screen.application().time().set_paused(false);
        REQUIRE(screen.application().camera_locked());
        const auto maze = evo::region_place(Region::maze).area;
        const auto box = screen.fit().to_screen(maze);
        const Vec2 near{box.left() - 8, box.center().y};
        REQUIRE(screen.map().contains(near));
        if (by_mouse) {
            screen.input.move_to(near).press_button(kinetra::MouseButton::left);
            screen.run(2);
            screen.input.release_button(kinetra::MouseButton::left);
        } else {
            screen.touch(near);
        }
        screen.run(120);
        CHECK(screen.camera.position == maze.center());
        CHECK_FALSE(screen.application().camera_locked());
    }
}

TEST_CASE("a press that became a drag never turns back into a tap on its place") {
    Screen screen(Region::meadow, {1920, 1080});
    const auto rift = evo::region_place(Region::rift).area;
    const auto box = screen.fit().to_screen(rift);
    const Vec2 beside{box.left() - 12, box.center().y};
    screen.input.move_to(beside).press_button(kinetra::MouseButton::left);
    screen.run();
    screen.input.move_to(beside + Vec2{0, 6});
    screen.run();
    CHECK(screen.camera.position == rift.center());
    screen.input.move_to(beside + Vec2{0, 60});
    screen.run();
    CHECK(screen.camera.position != rift.center());
    screen.input.move_to(beside + Vec2{0, 2});
    screen.run(40);
    screen.run(3);
    const auto fit = screen.fit();
    CHECK(kinetra::distance(screen.camera.position, fit.to_world(beside + Vec2{0, 2})) <
          2 / fit.pixels_per_unit);
    CHECK_FALSE(holds(rift, screen.camera.position));
    screen.input.release_button(kinetra::MouseButton::left);
    screen.run();
}

TEST_CASE(
    "only a press on the open map looks at a place: not NEXT GROUP, not a folded map, not the last one") {
    const auto theme = evo::theme();
    Screen screen(Region::meadow, {390, 844});
    auto &application = screen.application();
    const auto layout = evo::map_layout(application, theme, screen.camera.viewport);
    REQUIRE(layout.has_value());
    const auto maze = evo::region_place(Region::maze).area;
    const auto box = screen.fit().to_screen(maze);
    const Vec2 near{box.left() - 8, box.center().y};
    evo::MapState state;
    const auto pressed = [&](const kinetra::Input &input) {
        return evo::press_map(application, input, screen.camera, theme, state);
    };

    REQUIRE(pressed(tap_at(near)).look_at == maze.center());
    const auto next = pressed(tap_at(layout->button.center()));
    CHECK(next.next_cluster);
    CHECK_FALSE(next.look_at.has_value());

    REQUIRE(pressed(tap_at(near)).look_at == maze.center());
    CHECK_FALSE(pressed({}).look_at.has_value());

    SyntheticInput mouse;
    REQUIRE(pressed(mouse.move_to(near).press_button(kinetra::MouseButton::left).next_frame()).look_at ==
            maze.center());
    CHECK_FALSE(pressed(mouse.release_button(kinetra::MouseButton::left).next_frame()).look_at.has_value());
    const auto resting = pressed(mouse.next_frame());
    CHECK_FALSE(resting.taken);
    CHECK_FALSE(resting.look_at.has_value());

    application.map_folded = true;
    const auto folded = pressed(tap_at(near));
    CHECK_FALSE(folded.taken);
    CHECK_FALSE(folded.look_at.has_value());
}

TEST_CASE("a place the line reached stays filled in a stored world, and a restart empties it again") {
    evo::World world(evo::regions_settings(Region::river), 3, evo::graduate_founders(evo::stored_schools()));
    const auto new_world = world;
    for (int second = 0; !world.reached(Region::meadow) && second < 600; ++second)
        for (int tick = 0; tick < 60; ++tick)
            world.tick();
    REQUIRE(world.reached(Region::meadow));
    std::stringstream file;
    world.store(file);
    Screen stored(evo::World::restored(file, world.settings()), {390, 844});
    const auto content = stored.content();
    REQUIRE(content.places.size() == evo::region_count);
    CHECK(place_at(content, Region::meadow).name == "MEADOW");
    for (const auto region : evo::all_regions) {
        CAPTURE(evo::region_name(region));
        CHECK(place_at(content, region).reached == (region == Region::meadow || region == Region::river));
    }

    Screen fresh(new_world, {390, 844});
    fresh.application().time().set_paused(false);
    for (int second = 0; !fresh.application().world().reached(Region::meadow) && second < 600; ++second)
        fresh.run(60);
    REQUIRE(place_at(fresh.content(), Region::meadow).reached);
    fresh.application().restart();
    for (const auto region : evo::all_regions) {
        CAPTURE(evo::region_name(region));
        CHECK(place_at(fresh.content(), region).reached == (region == Region::river));
    }
}

TEST_CASE("each place's name stands against its own place, once, in every window a launcher opens") {
    for (const Vec2 viewport : {Vec2{320, 568}, Vec2{360, 640}, Vec2{390, 844}, Vec2{640, 480},
                                Vec2{844, 390}, Vec2{1280, 800}, Vec2{1920, 1080}, Vec2{3840, 2160}})
        for (const auto start : evo::all_regions) {
            CAPTURE(viewport.x);
            CAPTURE(evo::region_name(start));
            Screen screen(start, viewport);
            const auto theme = evo::theme();
            const float scale = evo::map_name_scale(theme, viewport);
            const auto fit = screen.fit();
            const auto map = box_of(screen.map());
            const auto places = screen.content().places;
            const auto names = screen.names();
            CHECK(names.size() == evo::region_count);
            std::array<int, evo::region_count> named{};
            for (const auto &name : names) {
                CAPTURE(places.at(name.place).name);
                ++named.at(name.place);
                CHECK(inside(map, box_of(name.rect)));
                CHECK(name.rect.size.y >=
                      kinetra::ui::text_height(theme, kinetra::ui::TextRole::body) * scale);
                const auto place =
                    box_of(fit.to_screen(places.at(name.place).area)).expanded({4 * scale, 4 * scale});
                CHECK(place.overlaps(box_of(name.rect)));
            }
            CHECK(std::ranges::all_of(named, [](int count) { return count <= 1; }));
        }
}

TEST_CASE("names without room are left out, and the first one always stands") {
    const auto theme = evo::theme();
    const kinetra::ui::MinimapFit fit{{{10, 50}, {180, 120}}, {{-90, -60}, {90, 60}}, 1};
    CHECK(evo::map_names(theme, 1, fit, {}).empty());
    std::vector<evo::MapPlace> crowd;
    for (int place = 0; place < 60; ++place)
        crowd.push_back({"MEADOW", {{-1, -1}, {1, 1}}, {}, false});
    const auto names = evo::map_names(theme, 1, fit, crowd);
    REQUIRE_FALSE(names.empty());
    CHECK(names.size() < crowd.size());
    CHECK(names.front().place == 0);
    for (std::size_t one = 0; one < names.size(); ++one) {
        CHECK(inside(box_of(fit.inner), box_of(names[one].rect)));
        for (std::size_t other = one + 1; other < names.size(); ++other)
            CHECK_FALSE(box_of(names[one].rect).overlaps(box_of(names[other].rect)));
    }
}

TEST_CASE("a tap on a place's name looks at that place, as the map's card says") {
    const auto theme = evo::theme();
    for (const Vec2 viewport :
         {Vec2{360, 640}, Vec2{390, 844}, Vec2{844, 390}, Vec2{1280, 800}, Vec2{1920, 1080}})
        for (const auto start : evo::all_regions) {
            CAPTURE(viewport.x);
            CAPTURE(evo::region_name(start));
            Screen screen(start, viewport);
            const auto content = screen.content();
            const auto fit = screen.fit();
            const float scale = evo::map_scale(theme, viewport);
            for (const auto &name : screen.names()) {
                const auto &place = content.places.at(name.place);
                CAPTURE(place.name);
                int tried = 0, elsewhere = 0;
                for (const float down : {0.2f, 0.5f, 0.8f})
                    for (const float along : {0.1f, 0.3f, 0.5f, 0.7f, 0.9f}) {
                        const Vec2 at =
                            name.rect.corner + Vec2{name.rect.size.x * along, name.rect.size.y * down};
                        const bool on_group = std::ranges::any_of(content.marks, [&](const auto &group) {
                            return kinetra::distance(fit.to_screen(group.at), at) <= group.radius * scale + 1;
                        });
                        const bool in_other =
                            std::ranges::any_of(content.places, [&](const evo::MapPlace &other) {
                                return other.name != place.name &&
                                       outside(fit.to_screen(other.area), at) == 0;
                            });
                        if (on_group || in_other)
                            continue;
                        ++tried;
                        evo::MapState state;
                        const auto press =
                            evo::press_map(screen.application(), tap_at(at), screen.camera, theme, state);
                        REQUIRE(press.look_at.has_value());
                        elsewhere += holds(place.area, *press.look_at) ? 0 : 1;
                    }
                CHECK(tried > 0);
                CHECK(elsewhere == 0);
            }
        }
}

TEST_CASE(
    "a tap on a group under a place's name looks at the group, and beside it on the name at the place") {
    const auto theme = evo::theme();
    for (const auto &[region, camera] :
         {std::pair{Region::maze, Vec2{0, -200}}, std::pair{Region::river, Vec2{-200, -120}}}) {
        CAPTURE(evo::region_name(region));
        Screen screen(region, {390, 844});
        screen.application().clear_selection();
        screen.camera.position = camera;
        screen.run();
        const auto content = screen.content();
        const auto fit = screen.fit();
        const auto &place = place_at(content, region);
        const auto names = screen.names();
        const auto name = std::ranges::find_if(names, [&](const evo::MapName &shown) {
            return content.places.at(shown.place).name == place.name;
        });
        REQUIRE(name != names.end());
        REQUIRE(content.marks.size() == 1);
        const auto &mark = content.marks.front();
        const float radius = mark.radius * evo::map_scale(theme, screen.camera.viewport);
        const Vec2 dot = fit.to_screen(mark.at);
        REQUIRE(name->rect.contains(dot));
        const auto look = [&](Vec2 at) {
            evo::MapState state;
            const auto press = evo::press_map(screen.application(), tap_at(at), screen.camera, theme, state);
            REQUIRE(press.look_at.has_value());
            return *press.look_at;
        };
        for (const Vec2 away : {Vec2{}, Vec2{radius - 1, 0}, Vec2{1 - radius, 0}}) {
            CAPTURE(away.x);
            CHECK(kinetra::distance(fit.to_screen(look(dot + away)), dot + away) < 0.1f);
        }
        int beside = 0;
        for (const float along : {0.05f, 0.95f}) {
            CAPTURE(along);
            const Vec2 at = name->rect.corner + Vec2{name->rect.size.x * along, name->rect.size.y / 2};
            if (kinetra::distance(at, dot) <= radius + 1)
                continue;
            ++beside;
            CHECK(holds(place.area, look(at)));
        }
        CHECK(beside > 0);
    }
}
