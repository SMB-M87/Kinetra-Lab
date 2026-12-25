#include "build_helpers.h"
#include "kinetra_lab/testing/touch_session.h"
#include "ride_helpers.h"

#include "skatepark/offers.h"
#include "skatepark/pieces.h"
#include "skatepark/presentation/build_mode.h"
#include "skatepark/presentation/park_model.h"
#include "skatepark/presentation/ride_screen.h"
#include "skatepark/presentation/session.h"
#include "skatepark/presentation/surroundings_model.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using kinetra::Key;
using kinetra::Vec2;
using skatepark::BuildAction;
using skatepark::Park;
using skatepark::PartKind;
using skatepark::Size;
using skatepark::testing::offered;

namespace {

constexpr Vec2 desktop{1280, 800}, phone{390, 844}, phone_on_its_side{844, 390};
constexpr std::size_t move_tool = 0;

Park open_field() {
    return {skatepark::testing::ground(40, 40)};
}

skatepark::Part block(Vec2 place, float side = 4, float height = 1) {
    return {.kind = PartKind::platform,
            .place = place,
            .sizes = {{Size::length, side}, {Size::width, side}, {Size::height, height}}};
}

skatepark::Part rail(Vec2 place, float base) {
    return {.kind = PartKind::round_rail,
            .surface = skatepark::Surface::metal,
            .place = place,
            .base = base,
            .sizes = {{Size::length, 2}, {Size::width, 0.08f}, {Size::height, 0.4f}}};
}

enum class Way { keys, pad, mouse, finger };
constexpr std::array ways{Way::keys, Way::pad, Way::mouse, Way::finger};

struct Workshop {
    explicit Workshop(const Park &park = open_field(), Vec2 viewport = desktop, bool enter = true,
                      const skatepark::Spot &start = {.place = {-9, 0}}, std::size_t others = 0)
        : session(skatepark::create_session(park, start, {}, others)), touch{*session, {}} {
        touch.camera.viewport = viewport;
        touch.frames();
        if (enter)
            tap(Key::b);
    }

    const skatepark::BuildMode &build() const { return session->build(); }
    const Park &park() const { return session->park(); }
    std::string says() const { return build().told().message; }

    void settle(int frames = 60) { touch.frames(frames); }
    void tap(Key key) {
        touch.input.press(key);
        touch.frames(1);
        touch.input.release(key);
        touch.frames(1);
    }
    void slide(Vec2 to) {
        constexpr int frames = 20;
        const Vec2 from = std::exchange(pointer, to);
        for (int i = 1; i <= frames; ++i) {
            touch.input.move_to(from + (to - from) * (static_cast<float>(i) / frames));
            touch.frames(1);
        }
    }
    void point(Vec2 floor, float height = 0) {
        slide(on_screen(floor, height));
        touch.frames(15);
    }
    void click(Vec2 at) {
        slide(at);
        touch.input.click();
        touch.frames(2);
    }
    void finger(Vec2 at) {
        touch.input.touch_tap(7, at);
        touch.frames(2);
    }
    void press(Vec2 at, Way way) {
        if (way == Way::finger)
            finger(at);
        else
            click(at);
    }
    Vec2 on_screen(Vec2 floor, float height = 0) const {
        const auto at = build().eye(touch.camera.viewport).screen(kinetra::at_height(floor, height));
        REQUIRE(at.has_value());
        return *at;
    }
    Vec2 button(BuildAction action) const {
        const auto at = std::ranges::find(skatepark::bar_actions, action) - skatepark::bar_actions.begin();
        return build().layout().actions.at(static_cast<std::size_t>(at)).center();
    }
    void choose(std::size_t tool, Way way) {
        if (way == Way::keys) {
            for (std::size_t i = 0; i < build().tools().size() && build().tool() != tool; ++i)
                tap(Key::e);
        } else if (way == Way::pad) {
            tap(Key::pad_b);
            REQUIRE(build().focus().has_value());
            for (std::size_t i = 0; i < build().tools().size() && build().focus()->index != tool; ++i)
                tap(Key::pad_right);
            tap(Key::pad_a);
        } else {
            for (int page = 0; page < 20; ++page) {
                const auto &layout = build().layout();
                if (tool >= layout.first && tool < layout.first + layout.shown) {
                    press(layout.tools[tool - layout.first].center(), way);
                    break;
                }
                press((tool < layout.first ? layout.before : layout.after).value().center(), way);
            }
        }
        REQUIRE(build().tool() == tool);
    }
    void act(BuildAction action, Way way) {
        if (way == Way::keys) {
            tap(skatepark::build_bindings()[action].chords.front().front());
        } else if (way == Way::pad) {
            tap(Key::pad_b);
            tap(Key::pad_down);
            for (std::size_t i = 0; i < skatepark::bar_actions.size() &&
                                    skatepark::bar_actions.at(build().focus()->index) != action;
                 ++i)
                tap(Key::pad_right);
            tap(Key::pad_a);
            if (session->build().open())
                tap(Key::pad_b);
        } else {
            press(button(action), way);
        }
    }
    void go(Vec2 to, Way way) {
        if (way == Way::mouse) {
            settle();
            point(to);
            return;
        }
        if (way == Way::finger) {
            settle();
            finger(on_screen(to));
            return;
        }
        const auto left = [&] { return kinetra::distance(skatepark::on_grid(build().marker()), to); };
        const std::array keys = way == Way::keys
                                    ? std::array{Key::d, Key::w, Key::a, Key::s}
                                    : std::array{Key::pad_right, Key::pad_up, Key::pad_left, Key::pad_down};
        for (int round = 0; round < 4; ++round)
            for (std::size_t each = 0; each < keys.size(); ++each)
                for (float before = left() + 1; left() > 0.1f && left() < before;) {
                    before = left();
                    tap(keys[each]);
                    if (left() > before)
                        tap(keys[(each + 2) % keys.size()]);
                }
        REQUIRE(kinetra::distance(skatepark::on_grid(build().marker()), to) < 0.1f);
    }
    void confirm(Way way) {
        if (way == Way::keys)
            tap(Key::space);
        else if (way == Way::pad)
            tap(Key::pad_a);
        else if (way == Way::mouse) {
            touch.input.click();
            touch.frames(2);
        } else
            press(button(BuildAction::place), way);
    }

    Vec2 pointer{640, 400};
    std::unique_ptr<skatepark::RideSession> session;
    kinetra_lab::testing::TouchSession touch;
};

std::size_t tool_of(PartKind kind) {
    const auto offers = skatepark::parts_on_offer();
    return static_cast<std::size_t>(std::ranges::find(offers, kind, &skatepark::Part::kind) -
                                    offers.begin()) +
           1;
}

std::size_t triangles(const Park &park) {
    return skatepark::ParkModel(park).triangles();
}

constexpr Vec2 beside_the_stage{10, 20}, stage{20, 20};

Park filled_until(std::size_t room, Park park) {
    std::vector<skatepark::Part> fillers;
    for (const auto &part : skatepark::parts_on_offer())
        if (part.sizes[Size::drop] == 0 && part.kind != PartKind::ground && part.kind != PartKind::funbox)
            fillers.push_back(part);
    std::ranges::sort(fillers, std::greater{}, skatepark::triangles_of);
    std::vector<Vec2> bowls, others;
    for (const float y : {-20.f, -10.f, 0.f})
        for (const float x : {-21.f, -7.f, 7.f, 21.f})
            bowls.push_back({x, y});
    for (const float y : {13.f, 19.f, 25.f})
        for (const float x : {-27.f, -21.f, -15.f, -9.f, -3.f, 3.f})
            others.push_back({x, y});
    std::size_t left = skatepark::most_park_triangles - room - triangles(park);
    for (auto filler : fillers) {
        auto &spots = filler.kind == PartKind::bowl ? bowls : others;
        for (const auto each = skatepark::triangles_of(filler); each <= left; left -= each) {
            REQUIRE_FALSE(spots.empty());
            filler.place = spots.back();
            spots.pop_back();
            park.push_back(filler);
        }
    }
    REQUIRE(skatepark::park_problems(park).empty());
    return park;
}

Park with_room_for(std::size_t room, Park park) {
    constexpr std::size_t to_fill_up = 100;
    park = filled_until(room + to_fill_up, std::move(park));
    std::vector<skatepark::Part> small;
    for (const Vec2 size : {Vec2{0.5f, 0.5f}, Vec2{1, 0.5f}})
        small.push_back({.kind = PartKind::pad,
                         .sizes = {{Size::length, size.x}, {Size::width, size.y}, {Size::height, 0.25f}}});
    const auto one = skatepark::triangles_of(small[0]), other = skatepark::triangles_of(small[1]);
    const auto left = skatepark::most_park_triangles - room - triangles(park);
    std::size_t others = 0;
    while (others * other <= left && (left - others * other) % one != 0)
        ++others;
    REQUIRE(others * other <= left);
    float along = -29;
    const auto add = [&](skatepark::Part part, std::size_t count) {
        for (std::size_t each = 0; each < count; ++each) {
            part.place = {along++, -28};
            park.push_back(part);
        }
    };
    add(small[0], (left - others * other) / one);
    add(small[1], others);
    REQUIRE(skatepark::park_problems(park).empty());
    REQUIRE(triangles(park) + room == skatepark::most_park_triangles);
    return park;
}

skatepark::Part put_at(skatepark::Part part, Vec2 place, float base = 0) {
    part.place = place;
    part.base = base;
    return part;
}

std::size_t triangles_at(PartKind kind, float base) {
    return skatepark::triangles_of(put_at(offered(kind), {}, base));
}

constexpr std::string_view park_is_full = "Not here: the park is full: remove a part first.";

bool as_built_whole(const skatepark::RideSession &session) {
    const auto whole = skatepark::park_scene(session.park());
    const auto &place = session.place();
    if (whole.scene.size() != place.scene.size() || whole.parts.size() != place.parts.size())
        return false;
    for (std::size_t part = 0; part < whole.parts.size(); ++part)
        if (!std::ranges::equal(whole.parts[part], place.parts[part], [&](auto a, auto b) {
                return kinetra::bounds(whole.scene.solid(a)) == kinetra::bounds(place.scene.solid(b)) &&
                       whole.scene.solid(a).pose() == place.scene.solid(b).pose();
            }))
            return false;
    if (!std::ranges::equal(whole.around, place.around, [&](auto a, auto b) {
            return whole.scene.solid(a).pose() == place.scene.solid(b).pose();
        }))
        return false;
    const skatepark::ParkModel model(session.park());
    const auto same_mesh = [](const kinetra::LitPiece &a, const kinetra::LitPiece &b) {
        return a.pose == b.pose && a.surface.material == b.surface.material &&
               a.surface.mural.has_value() == b.surface.mural.has_value() &&
               a.mesh->mesh().indices == b.mesh->mesh().indices &&
               std::ranges::equal(a.mesh->mesh().vertices, b.mesh->mesh().vertices,
                                  [](const auto &one, const auto &other) {
                                      return one.position == other.position && one.normal == other.normal;
                                  });
    };
    auto shown = model.pieces();
    if (!session.build().open()) {
        const auto around = skatepark::SurroundingsModel(skatepark::surroundings(session.park()))
                                .pieces(skatepark::look::Hour::afternoon);
        shown.insert(shown.end(), around.begin(), around.end());
    }
    return std::ranges::equal(model.pieces(), session.model().pieces(), same_mesh) &&
           std::ranges::equal(shown, session.scene().fixed, same_mesh);
}

}

TEST_CASE("Every way of operating opens the builder, does everything in it, and rides on") {
    for (const Way way : ways) {
        CAPTURE(int(way));
        Workshop shop(open_field(), way == Way::finger ? phone : desktop, false);
        if (way == Way::keys) {
            shop.tap(Key::b);
        } else if (way == Way::pad) {
            shop.touch.input.press(Key::pad_down).press(Key::pad_a).press(Key::pad_b);
            shop.touch.frames(1);
            shop.touch.input.release(Key::pad_down).release(Key::pad_a).release(Key::pad_b);
            shop.touch.frames(1);
        } else {
            shop.press(
                skatepark::button_rect(skatepark::RideAction::build, shop.touch.camera.viewport).center(),
                way);
        }
        REQUIRE(shop.build().open());
        shop.settle();

        shop.choose(tool_of(PartKind::kicker), way);
        shop.go({-2, 2}, way);
        const int turned = shop.build().attempt()->parts.front().turn;
        shop.act(BuildAction::turn, way);
        CHECK(shop.build().attempt()->parts.front().turn == (turned + 1) % skatepark::turns);
        if (way == Way::mouse) {
            shop.go({4, 2}, way);
            shop.go({-2, 2}, way);
        }
        shop.confirm(way);
        REQUIRE(shop.park().size() == 2);
        const auto placed = shop.park().back();
        CHECK(placed.kind == PartKind::kicker);
        CHECK(placed.turn == (turned + 1) % skatepark::turns);
        CHECK(kinetra::distance(placed.place, {-2, 2}) < 0.8f);
        CHECK(shop.says().find("Placed the kicker") != std::string::npos);

        shop.choose(move_tool, way);
        shop.settle();
        shop.go(placed.place, way);
        CHECK(shop.build().pointed() == 1u);
        if (way != Way::finger)
            shop.confirm(way);
        REQUIRE(shop.build().held() == 1u);
        shop.go({0, -1}, way);
        shop.confirm(way);
        CHECK_FALSE(shop.build().held().has_value());
        CHECK(kinetra::distance(shop.park().back().place, {0, -1}) < 1.2f);
        CHECK(kinetra::distance(shop.park().back().place, placed.place) > 1);

        shop.act(BuildAction::undo, way);
        CHECK(shop.park().back() == placed);
        shop.go(placed.place, way);
        shop.act(BuildAction::remove, way);
        CHECK(shop.park().size() == 1);
        shop.act(BuildAction::undo, way);
        CHECK(shop.park().size() == 2);

        const auto view = shop.build().eye(desktop).view();
        shop.act(BuildAction::view, way);
        shop.settle();
        CHECK(std::abs(kinetra::wrapped_angle(shop.build().eye(desktop).view().turn - view.turn)) > 0.5f);
        shop.act(BuildAction::zoom, way);
        shop.settle();
        CHECK(shop.build().eye(desktop).view().place.z > view.place.z + 3);

        shop.act(BuildAction::ride, way);
        CHECK_FALSE(shop.build().open());
        const auto ticks = shop.session->rider().state().ticks;
        shop.settle(30);
        CHECK(shop.session->rider().state().ticks > ticks);
        CHECK(shop.session->rider().state().pops == 0);
        CHECK(as_built_whole(*shop.session));
    }
}

TEST_CASE(
    "On a phone a finger drags the part wherever it starts, two fingers zoom, the buttons do not drag") {
    for (const Vec2 viewport : {phone, phone_on_its_side}) {
        CAPTURE(viewport.x);
        Workshop shop(open_field(), viewport, false);
        shop.finger(skatepark::button_rect(skatepark::RideAction::build, viewport).center());
        shop.settle();
        auto &input = shop.touch.input;
        const auto drag = [&](Vec2 from, Vec2 by) {
            input.touch_down(1, from);
            shop.touch.frames(1);
            for (int i = 1; i <= 20; ++i) {
                input.touch_move(1, from + by * (static_cast<float>(i) / 20));
                shop.touch.frames(1);
            }
            input.touch_up(1);
            shop.settle();
        };
        const auto before = shop.build().marker();
        drag({viewport.x * 0.3f, viewport.y * 0.4f}, {0, -60});
        const auto after = shop.build().marker();
        CHECK(kinetra::distance(before, after) > 1);
        CHECK(shop.build().attempt().has_value());
        CHECK(shop.park().size() == 1);
        drag(shop.build().layout().area.center(), {30, -40});
        CHECK(kinetra::distance(shop.build().marker(), after) < 0.01f);

        const float high = shop.build().eye(viewport).view().place.z;
        input.touch_down(1, {150, 150}).touch_down(2, {200, 150});
        shop.touch.frames(1);
        input.touch_move(2, {330, 150});
        shop.touch.frames(1);
        input.touch_up(1).touch_up(2);
        shop.settle();
        CHECK(shop.build().eye(viewport).view().place.z < high - 0.5f);
    }
}

TEST_CASE("In every view the four direction keys move the part four different ways along the grid") {
    Workshop shop;
    for (int view = 0; view < skatepark::turns; ++view) {
        CAPTURE(view);
        shop.settle();
        std::vector<Vec2> ways_moved;
        for (const auto key : {Key::d, Key::w, Key::a, Key::s}) {
            const auto before = shop.build().marker();
            shop.tap(key);
            ways_moved.push_back(shop.build().marker() - before);
        }
        CHECK(std::abs(kinetra::dot(ways_moved[0], ways_moved[1])) < 0.01f);
        CHECK(kinetra::length(ways_moved[1]) == doctest::Approx(skatepark::placing_grid));
        CHECK(kinetra::length(ways_moved[0] + ways_moved[2]) < 0.01f);
        CHECK(kinetra::length(ways_moved[1] + ways_moved[3]) < 0.01f);
        shop.tap(Key::c);
    }
}

TEST_CASE("With a mouse the buttons act on what was pointed at, not on what the pointer passes") {
    auto park = open_field();
    park.push_back(offered(PartKind::kicker));
    for (const auto action : {BuildAction::remove, BuildAction::turn}) {
        CAPTURE(int(action));
        Workshop shop(park);
        shop.choose(move_tool, Way::mouse);
        shop.settle();
        shop.point({0, 0});
        REQUIRE(shop.build().pointed() == 1u);
        shop.click(shop.button(action));
        REQUIRE(!shop.park().empty());
        CHECK(shop.park().front() == park.front());
        if (action == BuildAction::remove) {
            CHECK(shop.park().size() == 1);
            continue;
        }
        REQUIRE(shop.park().size() == 2);
        CHECK(shop.park().back().turn == 1);
        shop.click(shop.button(action));
        CHECK(shop.park().back().turn == 2);
    }

    Workshop shop;
    shop.choose(tool_of(PartKind::kicker), Way::mouse);
    shop.settle();
    shop.point({3, 2});
    const auto shown = shop.build().attempt()->parts.front().place;
    shop.slide(shop.button(BuildAction::place));
    CHECK(kinetra::distance(shop.build().attempt()->parts.front().place, shown) < 0.01f);
    shop.click(shop.button(BuildAction::place));
    REQUIRE(shop.park().size() == 2);
    CHECK(kinetra::distance(shop.park().back().place, shown) < 0.01f);

    shop.choose(move_tool, Way::mouse);
    shop.point(shown);
    shop.click(shop.pointer);
    REQUIRE(shop.build().held() == 1u);
    shop.point({-3, -1});
    const auto carried = shop.build().attempt()->parts.front().place;
    CHECK(kinetra::distance(carried, shown) > 3);
    shop.click(shop.button(BuildAction::place));
    CHECK_FALSE(shop.build().held().has_value());
    CHECK(kinetra::distance(shop.park().back().place, carried) < 0.01f);
}

TEST_CASE("PLACE puts the part where it was shown at rest, however slowly the pointer leaves") {
    Workshop shop;
    shop.settle();
    std::mt19937 random(262);
    for (int i = 0; i < 40; ++i) {
        const Vec2 from{kinetra::uniform_between(random, 300, 980),
                        kinetra::uniform_between(random, 200, 500)};
        const int frames = i % 2 == 0 ? 36 : 90;
        CAPTURE(from.x);
        CAPTURE(from.y);
        CAPTURE(frames);
        shop.touch.input.move_to(from);
        shop.settle(20);
        const auto shown = shop.build().attempt()->parts.front().place;
        const Vec2 to = shop.button(BuildAction::place);
        for (int frame = 1; frame <= frames; ++frame) {
            const float share = static_cast<float>(frame) / static_cast<float>(frames);
            shop.touch.input.move_to(from + (to - from) * (share * share * (3 - 2 * share)));
            shop.touch.frames(1);
        }
        CHECK(kinetra::distance(shop.build().attempt()->parts.front().place, shown) < 0.01f);
    }
}

TEST_CASE("A short stop on a part is enough for REMOVE") {
    auto park = open_field();
    park.push_back(offered(PartKind::kicker));
    Workshop shop(park);
    shop.choose(move_tool, Way::mouse);
    shop.settle();
    shop.slide(shop.on_screen({0, 0}));
    shop.touch.frames(8);
    shop.click(shop.button(BuildAction::remove));
    REQUIRE(shop.park().size() == 1);
    CHECK(shop.park().front() == park.front());
}

TEST_CASE("A click after a key puts the part where it is shown while the mouse rests") {
    for (const auto key : {Key::r, Key::e, Key::c, Key::v, Key::d})
        for (const Vec2 pixel : {Vec2{640, 400}, Vec2{900, 500}, Vec2{1000, 300}}) {
            CAPTURE(int(key));
            CAPTURE(pixel.x);
            Workshop shop;
            shop.settle();
            shop.slide(pixel);
            shop.settle(15);
            const auto pointed = shop.build().attempt()->parts.front().place;
            shop.tap(key);
            shop.settle();
            const auto shown = shop.build().attempt()->parts.front().place;
            CHECK(kinetra::distance(shown, pointed) < (key == Key::d ? 0.6f : 0.01f));
            shop.touch.input.move_to(pixel + Vec2{1, 1});
            shop.touch.input.click();
            shop.touch.frames(2);
            REQUIRE(shop.park().size() == 2);
            CHECK(kinetra::distance(shop.park().back().place, shown) < 0.01f);
        }
}

TEST_CASE("The part in hand stays in sight when a key turns or zooms the view" *
          doctest::test_suite("long")) {
    for (const auto key : {Key::c, Key::v})
        for (float x = 100; x < desktop.x; x += 270)
            for (float y = 120; y < 600; y += 150) {
                CAPTURE(int(key));
                CAPTURE(x);
                CAPTURE(y);
                Workshop shop;
                shop.settle();
                shop.touch.input.move_to({x, y});
                shop.settle(15);
                for (int press = 0; press < 2; ++press) {
                    shop.tap(key);
                    shop.settle();
                    const auto part = shop.build().attempt()->parts.front().place;
                    const auto seen = shop.build().eye(desktop).screen(kinetra::at_height(part, 0));
                    REQUIRE(seen.has_value());
                    CHECK(kinetra::ui::Rect{{0, 0}, desktop}.contains(*seen));
                    CHECK_FALSE(shop.build().layout().area.contains(*seen));
                }
            }
}

TEST_CASE("G and R act on the highlighted part wherever on it the mouse points") {
    for (const auto kind : {PartKind::platform, PartKind::ledge, PartKind::kicker})
        for (const auto key : {Key::g, Key::r}) {
            CAPTURE(int(kind));
            CAPTURE(int(key));
            auto park = open_field();
            park.push_back(offered(kind));
            Workshop shop(park);
            shop.choose(move_tool, Way::keys);
            shop.settle();
            const auto middle = shop.on_screen({0, 0});
            int seen = 0;
            for (int x = -6; x <= 6; ++x)
                for (int y = -6; y <= 6; ++y) {
                    const Vec2 pixel = middle + Vec2{static_cast<float>(x), static_cast<float>(y)} * 12;
                    shop.touch.input.move_to(pixel);
                    shop.touch.frames(1);
                    if (shop.build().pointed() != 1u)
                        continue;
                    ++seen;
                    CAPTURE(pixel.x);
                    CAPTURE(pixel.y);
                    shop.tap(key);
                    REQUIRE(!shop.park().empty());
                    CHECK(shop.park().front() == park.front());
                    CHECK(shop.park() != park);
                    if (key == Key::r)
                        CHECK(shop.build().pointed() == 1u);
                    shop.tap(Key::u);
                    REQUIRE(shop.park() == park);
                }
            CHECK(seen > 10);
        }
}

TEST_CASE("After UNDO the part in hand is seen again") {
    Workshop shop;
    const auto seen = [&] {
        std::vector<kinetra::LitPiece> pieces;
        auto build = shop.build();
        build.show(shop.session->place(), pieces);
        return pieces.size();
    };
    const auto with_part = seen();
    shop.tap(Key::space);
    REQUIRE(shop.park().size() == 2);
    CHECK(seen() < with_part);
    shop.tap(Key::u);
    REQUIRE(shop.park().size() == 1);
    REQUIRE(shop.build().attempt()->allowed());
    CHECK(seen() == with_part);
}

TEST_CASE("Every button of the builder clicks once") {
    Workshop shop;
    shop.settle();
    for (const auto action : {BuildAction::turn, BuildAction::zoom, BuildAction::view, BuildAction::place,
                              BuildAction::undo, BuildAction::ride}) {
        CAPTURE(int(action));
        shop.slide(shop.button(action));
        const auto before = shop.session->sounds().size();
        shop.touch.input.click();
        shop.touch.frames(2);
        CHECK(shop.session->sounds().size() == before + 1);
    }
    CHECK_FALSE(shop.build().open());
}

TEST_CASE("The three buttons of a controller open BUILD on the ground and not in a trick") {
    Workshop shop(open_field(), desktop, false);
    auto &input = shop.touch.input;
    input.press(Key::pad_a);
    shop.settle(20);
    input.release(Key::pad_a);
    for (int i = 0; i < 30 && shop.session->rider().state().air_seconds == 0; ++i)
        shop.touch.frames(1);
    REQUIRE(shop.session->rider().state().air_seconds > 0);
    input.press(Key::pad_down).press(Key::pad_a).press(Key::pad_b);
    shop.touch.frames(1);
    CHECK_FALSE(shop.build().open());
    input.release(Key::pad_down).release(Key::pad_a).release(Key::pad_b);
    shop.tap(Key::b);
    CHECK(shop.build().open());
}

TEST_CASE("The mouse slides the view with the right button and the wheel zooms toward the pointer") {
    Workshop shop;
    shop.settle();
    auto &input = shop.touch.input;
    input.move_to({640, 300});
    shop.touch.frames(2);
    const auto before = shop.build().eye(desktop).view().place;
    input.press_button(kinetra::MouseButton::right);
    shop.touch.frames(1);
    for (int i = 1; i <= 10; ++i) {
        input.move_to({640 + 20.f * static_cast<float>(i), 300});
        shop.touch.frames(1);
    }
    input.release_button(kinetra::MouseButton::right);
    shop.settle();
    const auto slid = shop.build().eye(desktop).view().place;
    CHECK(kinetra::length(slid - before) > 1);
    CHECK(shop.park().size() == 1);
    input.scroll(2);
    shop.settle();
    CHECK(shop.build().eye(desktop).view().place.z < slid.z - 1);
}

TEST_CASE("A refused place shows its reason, what is in the way, and stays as it is when pressed") {
    auto park = open_field();
    park.push_back(block({0, 0}));
    Workshop shop(park);
    const auto refusal = [&](PartKind kind, Vec2 at) {
        shop.choose(tool_of(kind), Way::keys);
        shop.go(at, Way::keys);
        const auto told = shop.build().told();
        CHECK(told.refused);
        const auto pieces = shop.session->scene().fixed.size();
        shop.tap(Key::space);
        CHECK(shop.park().size() == 2);
        CHECK(shop.session->scene().fixed.size() == pieces);
        return told.message;
    };
    CHECK(refusal(PartKind::quarter, {2, 0}) == "Not here: quarter hangs over the edge of the platform.");
    CHECK(shop.build().attempt()->in_the_way == 1u);
    CHECK(refusal(PartKind::ground, {0, 0}).find("take the same place") != std::string::npos);
    shop.go({10, 5}, Way::keys);
    shop.choose(tool_of(PartKind::kicker), Way::keys);
    CHECK_FALSE(shop.build().told().refused);
}

TEST_CASE("A place under higher grass is refused with its reason") {
    Workshop shop(skatepark::reference_park(), desktop, true, skatepark::reference_start());
    shop.choose(tool_of(PartKind::pad), Way::keys);
    shop.go({13, -30}, Way::keys);
    CHECK(shop.build().told().refused);
    CHECK(shop.says() == "Not here: the grass is higher here.");
    const auto parts = shop.park().size();
    shop.tap(Key::space);
    CHECK(shop.park().size() == parts);
    shop.go({3, -25}, Way::keys);
    CHECK_FALSE(shop.build().told().refused);
}

TEST_CASE("Drawing and collision change in the same frame, whatever is done" * doctest::test_suite("long")) {
    std::mt19937 random{5};
    Workshop shop;
    std::set<BuildAction> changed;
    for (int step = 0; step < 60; ++step) {
        CAPTURE(step);
        shop.choose(kinetra::uniform_index(random, 4) == 0
                        ? move_tool
                        : 1 + static_cast<std::size_t>(kinetra::uniform_index(
                                  random, static_cast<int>(tool_of(PartKind::down_ledge)))),
                    Way::keys);
        const float x = kinetra::uniform_between(random, 200, 1000);
        const float y = kinetra::uniform_between(random, 100, 600);
        shop.touch.input.move_to({x, y});
        shop.touch.frames(1);
        constexpr std::array actions{BuildAction::place, BuildAction::place,  BuildAction::place,
                                     BuildAction::turn,  BuildAction::remove, BuildAction::undo};
        const auto action = actions[static_cast<std::size_t>(kinetra::uniform_index(random, 6))];
        const auto before = shop.park();
        shop.touch.input.tap(skatepark::build_bindings()[action].chords.front().front());
        shop.touch.frames(1);
        if (before != shop.park())
            changed.insert(action);
        REQUIRE(as_built_whole(*shop.session));
    }
    CHECK(changed.size() == 4);
}

TEST_CASE("A removed platform takes its rail, says so, and undo brings both back") {
    auto park = open_field();
    park.push_back(block({0, 0}));
    park.push_back(rail({0, 0}, 1));
    Workshop shop(park);
    shop.choose(move_tool, Way::keys);
    shop.go({1.5f, 1.5f}, Way::keys);
    REQUIRE(shop.build().pointed() == 1u);
    shop.tap(Key::g);
    CHECK(shop.park().size() == 1);
    CHECK(shop.says().find("platform and what stood on it: 2 parts") != std::string::npos);
    shop.tap(Key::u);
    CHECK(shop.park() == park);
    CHECK_FALSE(shop.build().told().refused);
    shop.tap(Key::u);
    CHECK(shop.says() == "Nothing to undo.");
}

TEST_CASE("The start goes to the nearest level place when its part goes, and comes back with undo") {
    auto park = open_field();
    auto side = skatepark::testing::ground(8, 8);
    side.place = {30, 0};
    park.push_back(side);
    Workshop shop(park, desktop, true, {.place = {30, 0}});
    shop.choose(move_tool, Way::keys);
    REQUIRE(shop.build().pointed() == 1u);
    shop.tap(Key::g);
    REQUIRE(shop.park().size() == 1);
    CHECK(shop.build().start().place.x == doctest::Approx(19.5));
    CHECK(shop.says().find("The start moved") != std::string::npos);
    shop.tap(Key::u);
    CHECK(shop.build().start().place.x == doctest::Approx(30));
    CHECK(shop.says().find("back in its place") != std::string::npos);
    shop.tap(Key::g);
    shop.tap(Key::b);
    shop.settle(5);
    CHECK(shop.session->rider().state().board.pose().position.x == doctest::Approx(19.5).epsilon(0.02));
}

TEST_CASE("The ride goes on where it was, in the changed park, unless a part now stands there") {
    for (const bool over : {false, true}) {
        CAPTURE(over);
        Workshop shop(open_field(), desktop, false);
        shop.touch.input.press(Key::w);
        shop.settle(90);
        shop.touch.input.release(Key::w);
        shop.touch.frames(1);
        REQUIRE(shop.session->rider().speed() > 1);
        shop.tap(Key::b);
        const auto before = shop.session->rider().state();
        shop.settle(120);
        CHECK(shop.session->rider().state() == before);
        shop.choose(tool_of(PartKind::pad), Way::keys);
        const auto at = skatepark::on_grid({before.board.position.x, before.board.position.y});
        shop.go(over ? at : at + Vec2{0, 6}, Way::keys);
        shop.tap(Key::space);
        REQUIRE(shop.park().size() == 2);
        shop.touch.input.tap(Key::b);
        shop.touch.frames(1);
        const auto after = shop.session->rider().state();
        CHECK(after.ticks == before.ticks);
        if (over)
            CHECK(after.board.pose().position.x == doctest::Approx(-9).epsilon(0.02));
        else
            CHECK(after.board == before.board);
    }
}

TEST_CASE("A controller opens BUILD whichever button goes down last, without a pop after RIDE") {
    const std::array buttons{Key::pad_down, Key::pad_a, Key::pad_b};
    for (std::size_t last = 0; last < buttons.size(); ++last) {
        CAPTURE(last);
        Workshop shop(open_field(), desktop, false);
        for (std::size_t each = 1; each <= buttons.size(); ++each) {
            shop.touch.input.press(buttons[(last + each) % buttons.size()]);
            shop.settle(6);
        }
        REQUIRE(shop.build().open());
        for (const auto button : buttons)
            shop.touch.input.release(button);
        shop.settle(20);
        shop.tap(Key::b);
        shop.settle(60);
        CHECK_FALSE(shop.build().open());
        CHECK(shop.session->rider().state().pops == 0);
    }
}

TEST_CASE("After RIDE the camera and the board are together, also when the ride begins at the start") {
    Workshop shop(open_field(), desktop, false);
    shop.touch.input.press(Key::w);
    shop.settle(90);
    shop.touch.input.release(Key::w);
    shop.tap(Key::b);
    shop.choose(tool_of(PartKind::pad), Way::keys);
    const auto board = shop.session->rider().state().board.position;
    shop.go(skatepark::on_grid({board.x, board.y}), Way::keys);
    shop.tap(Key::space);
    REQUIRE(shop.park().size() == 2);
    shop.tap(Key::b);
    const auto now = shop.session->rider().state().board.position;
    CHECK(kinetra::length(now - board) > 1);
    CHECK(kinetra::length(shop.session->eye().place - now) < 8);
}

TEST_CASE("The surroundings are gone while BUILD is open, and follow the changed park after RIDE") {
    Workshop shop(open_field(), desktop, false);
    const auto riding = shop.session->scene().fixed.size();
    const auto park = shop.session->model().pieces().size();
    CHECK(riding > park);
    shop.tap(Key::b);
    CHECK(shop.session->scene().fixed.size() == park);
    shop.choose(tool_of(PartKind::ground), Way::keys);
    shop.go({25, 0}, Way::keys);
    shop.tap(Key::space);
    REQUIRE(shop.park().size() == 2);
    CHECK(as_built_whole(*shop.session));
    shop.tap(Key::b);
    REQUIRE_FALSE(shop.build().open());
    CHECK(as_built_whole(*shop.session));
}

TEST_CASE("Rolling is silent while BUILD is open, and sounds as the same ground after it came back") {
    Workshop shop(open_field(), desktop, false);
    const auto rolling = [&] { return shop.session->ride_sound().rolling(); };
    shop.touch.input.press(Key::w);
    shop.settle(60);
    shop.touch.input.release(Key::w);
    shop.touch.frames(1);
    REQUIRE(rolling().volume > 0);
    shop.touch.input.tap(Key::b);
    shop.touch.frames(1);
    REQUIRE(shop.build().open());
    CHECK(rolling().volume == 0);
    shop.choose(move_tool, Way::keys);
    REQUIRE(shop.build().pointed() == 0u);
    shop.tap(Key::g);
    REQUIRE(shop.park().empty());
    shop.tap(Key::u);
    REQUIRE(shop.park() == open_field());
    CHECK(rolling().volume == 0);
    shop.tap(Key::b);
    shop.touch.frames(2);
    REQUIRE_FALSE(shop.build().open());
    CHECK(rolling().volume > 0);
    const float speed = std::abs(shop.session->rider().state().board.forward_speed());
    CHECK(rolling().cutoff_hz ==
          doctest::Approx(skatepark::rolling_tone(skatepark::Surface::asphalt, speed, 1).controls.cutoff_hz));
}

TEST_CASE("Opening and closing without a change leaves the ride exactly as it was") {
    Workshop shop(open_field(), desktop, false);
    shop.touch.input.press(Key::w);
    shop.settle(60);
    shop.touch.input.release(Key::w);
    shop.touch.frames(1);
    const auto pieces = shop.session->scene().fixed;
    shop.touch.input.tap(Key::b);
    shop.touch.frames(1);
    const auto before = shop.session->rider().state();
    shop.settle(30);
    shop.touch.input.tap(Key::b);
    shop.touch.frames(1);
    CHECK(shop.session->rider().state() == before);
    CHECK(pieces.size() == shop.session->scene().fixed.size());
}

TEST_CASE("The settings panel and explain mode hold the builder, and no press reaches it behind them") {
    for (const bool explain : {false, true}) {
        CAPTURE(explain);
        Workshop shop;
        shop.settle();
        const auto toggle = [&] {
            if (explain)
                shop.click(kinetra_lab::Guide::help_rect().center());
            else
                shop.tap(Key::control);
        };
        toggle();
        const auto marker = shop.build().marker();
        for (const auto key : {Key::w, Key::space, Key::e, Key::r, Key::g, Key::u, Key::b})
            shop.tap(key);
        shop.click({640, 620});
        CHECK(shop.build().open());
        CHECK(shop.park().size() == 1);
        CHECK(kinetra::distance(shop.build().marker(), marker) < 0.01f);
        toggle();
        shop.tap(Key::space);
        CHECK(shop.park().size() == 2);
    }
}

TEST_CASE("Everything shown has a card, on a phone and a desktop, with every tool") {
    for (const Vec2 viewport : {desktop, phone, phone_on_its_side}) {
        CAPTURE(viewport.x);
        Workshop shop(open_field(), viewport);
        shop.finger({viewport.x / 2, viewport.y / 3});
        for (std::size_t tool = 0; tool < shop.build().tools().size(); ++tool) {
            CHECK(kinetra::ui::unexplained(shop.session->explained(), shop.session->cards()).empty());
            CHECK(shop.session->cards().contains(shop.build().tools()[tool].card));
            shop.tap(Key::e);
        }
        CHECK(shop.touch.shows("skatepark.build.strip"));
    }
}

TEST_CASE("The bar stays on the screen, its cells apart and large enough for a finger, with every part") {
    const auto tools = skatepark::build_tools();
    const auto theme = kinetra::ui::default_theme();
    for (const Vec2 viewport : {desktop, phone, phone_on_its_side, Vec2{320, 568}, Vec2{1920, 1080}})
        for (const bool touch : {false, true}) {
            CAPTURE(viewport.x);
            CAPTURE(touch);
            std::set<std::size_t> seen;
            for (std::size_t first = 0; first < tools.size(); ++first) {
                const auto layout = skatepark::bar_layout(theme, tools, viewport, touch, first);
                auto cells = layout.tools;
                cells.insert(cells.end(), layout.actions.begin(), layout.actions.end());
                for (const auto &arrow : {layout.before, layout.after})
                    if (arrow)
                        cells.push_back(*arrow);
                for (std::size_t one = 0; one < cells.size(); ++one) {
                    CHECK(cells[one].left() >= 0);
                    CHECK(cells[one].right() <= viewport.x);
                    CHECK(cells[one].bottom() <= viewport.y);
                    CHECK(cells[one].size.y >= (touch ? kinetra::min_touch_target : 20));
                    CHECK(layout.area.contains(cells[one].center()));
                    for (std::size_t other = one + 1; other < cells.size(); ++other)
                        CHECK_FALSE(kinetra_lab::testing::covers(cells[one], cells[other]));
                }
                for (std::size_t each = 0; each < layout.shown; ++each)
                    seen.insert(layout.first + each);
                for (std::size_t tool = 0; tool < tools.size(); ++tool) {
                    const auto shown = skatepark::bar_layout(theme, tools, viewport, touch,
                                                             skatepark::first_with(layout, tool));
                    CHECK(tool >= shown.first);
                    CHECK(tool < shown.first + shown.shown);
                }
            }
            CHECK(seen.size() == tools.size());
        }
}

TEST_CASE("The message fits on the screen in as many lines as it needs") {
    const auto theme = kinetra::ui::default_theme();
    const skatepark::BuildTold told{.holding = "Place a down ledge",
                                    .parts = 200,
                                    .full = 1.3f,
                                    .message = "Not here: down ledge hangs over the edge of the platform.",
                                    .refused = true};
    CHECK(skatepark::build_rows(theme, told, 600).size() == 2);
    const auto narrow = skatepark::build_rows(theme, told, 200);
    CHECK(narrow.size() > 2);
    CHECK(narrow.front().back().value == "100%");
    CHECK(narrow[1].front().dot.has_value());
}

TEST_CASE("A full park says so before a part is refused, and stays within the budget" *
          doctest::test_suite("long")) {
    auto ground = skatepark::testing::ground(60, 60);
    Workshop shop({ground});
    shop.choose(tool_of(PartKind::bowl), Way::keys);
    float full = shop.build().full();
    CHECK(full < 0.5f);
    const auto cost = [&] {
        std::vector<kinetra::LitPiece> moving;
        skatepark::BuildMode mode = shop.build();
        mode.show(shop.session->place(), moving);
        std::set<const kinetra::LitMesh *> meshes;
        std::size_t triangles = 0;
        for (const auto &piece : moving) {
            meshes.insert(piece.mesh.get());
            triangles += piece.mesh->mesh().indices.size() / 3;
        }
        return std::pair{meshes.size(), 2 * triangles};
    };
    std::size_t most = 0, draws = 0;
    for (float y = -24; y <= 24; y += 8)
        for (float x = -24; x <= 24; x += 12) {
            shop.go({x, y}, Way::keys);
            const auto told = shop.build().told();
            const auto [ghosts, triangles] = cost();
            most = std::max(most, triangles);
            draws = std::max(draws, 2 * ghosts);
            if (told.refused) {
                CHECK(told.message == "Not here: the park is full: remove a part first.");
                CHECK(told.full > 0.85f);
                shop.tap(Key::space);
                CHECK(shop.build().full() == full);
                continue;
            }
            shop.tap(Key::space);
            CHECK(shop.build().full() > full);
            full = shop.build().full();
            CHECK(full <= 1);
        }
    CHECK(shop.build().told().refused);
    CHECK(shop.session->model().triangles() + most + skatepark::player_triangles <=
          skatepark::most_triangles);
    CHECK(shop.session->model().triangles() + skatepark::surroundings_triangles +
              skatepark::player_triangles <=
          skatepark::most_triangles);
    constexpr std::size_t most_draws = 40, draws_of_the_ride = 33;
    CHECK(draws_of_the_ride + draws <= most_draws);
    shop.choose(tool_of(PartKind::kicker), Way::keys);
    shop.choose(move_tool, Way::keys);
    shop.go({-24, -24}, Way::keys);
    shop.tap(Key::g);
    CHECK(shop.build().full() < full);
}

TEST_CASE(
    "In a nearly full park a part goes on the ground, but not where it needs more shapes than are left" *
    doctest::test_suite("long")) {
    const auto funbox = offered(PartKind::funbox);
    const auto on_the_ground = skatepark::triangles_of(funbox);
    Workshop shop(filled_until(on_the_ground, {skatepark::testing::ground(), block(stage, 6)}));
    shop.choose(tool_of(PartKind::funbox), Way::keys);
    shop.go(stage, Way::keys);
    const auto parts = shop.park().size();
    REQUIRE(shop.build().attempt().has_value());
    REQUIRE(shop.build().attempt()->parts.front().base == 1);
    CHECK(shop.says() == "Not here: the park is full: remove a part first.");
    shop.tap(Key::space);
    CHECK(shop.park().size() == parts);
    CHECK(triangles(shop.park()) <= skatepark::most_park_triangles);
    shop.go(beside_the_stage, Way::keys);
    shop.tap(Key::space);
    CHECK(shop.park().size() == parts + 1);
    CHECK(triangles(shop.park()) <= skatepark::most_park_triangles);
}

TEST_CASE("In a full park a part moves along the ground, but not to where it needs more shapes" *
          doctest::test_suite("long")) {
    auto funbox = offered(PartKind::funbox);
    funbox.place = beside_the_stage;
    Workshop shop(filled_until(0, {skatepark::testing::ground(), block(stage, 6), funbox}));
    constexpr std::size_t moved = 2;
    shop.choose(move_tool, Way::keys);
    shop.go(beside_the_stage, Way::keys);
    shop.tap(Key::space);
    REQUIRE(shop.build().held() == moved);
    shop.go(stage, Way::keys);
    REQUIRE(shop.build().attempt().has_value());
    REQUIRE(shop.build().attempt()->parts.front().base == 1);
    CHECK(shop.says() == "Not here: the park is full: remove a part first.");
    shop.tap(Key::space);
    CHECK(shop.park()[moved] == funbox);
    CHECK(triangles(shop.park()) <= skatepark::most_park_triangles);
    REQUIRE(shop.build().held() == moved);
    shop.go(beside_the_stage + Vec2{1, 0}, Way::keys);
    shop.tap(Key::space);
    CHECK_FALSE(shop.build().held().has_value());
    CHECK(shop.park()[moved].place.x == beside_the_stage.x + 1);
    CHECK(triangles(shop.park()) <= skatepark::most_park_triangles);
}

TEST_CASE("Whatever is put on the ground or on another part in a nearly full park, the park can be opened" *
          doctest::test_suite("long")) {
    const auto room = skatepark::triangles_of(offered(PartKind::platform));
    Workshop shop(filled_until(room, {skatepark::testing::ground(), block(stage, 6)}));
    int placed = 0, refused = 0;
    for (std::size_t tool = 1; tool < shop.build().tools().size(); ++tool) {
        CAPTURE(tool);
        shop.choose(tool, Way::keys);
        for (const Vec2 at : {stage, beside_the_stage}) {
            shop.go(at, Way::keys);
            const auto before = shop.park();
            shop.tap(Key::space);
            const auto now = triangles(shop.park());
            CHECK(now <= skatepark::most_park_triangles);
            CHECK(now == shop.session->model().triangles());
            if (shop.park() == before) {
                ++refused;
                continue;
            }
            ++placed;
            shop.tap(Key::u);
            CHECK(shop.park() == before);
        }
    }
    CHECK(placed > 10);
    CHECK(refused > 5);
}

TEST_CASE("A part needs as many shapes wherever it lies and however it is turned") {
    for (auto part : skatepark::parts_on_offer()) {
        CAPTURE(name(part.kind));
        for (const float base : {0.f, 1.f}) {
            part.base = base;
            part.place = {};
            part.turn = 0;
            const auto needed = skatepark::triangles_of(part);
            for (int turn = 1; turn < skatepark::turns; ++turn) {
                part.turn = turn;
                part.place = Vec2{-23.5f, 11} * static_cast<float>(turn);
                CHECK(skatepark::triangles_of(part) == needed);
            }
        }
    }
}

TEST_CASE("Turning and removing never need more shapes, and undo needs as many as before") {
    const auto standing = [](const Park &park) { return triangles({park.begin() + 1, park.end()}); };
    std::mt19937 random{1610};
    skatepark::Builder builder({skatepark::testing::wide_ground()});
    int turned = 0, removed = 0, undone = 0;
    for (int step = 0; step < 100; ++step) {
        const auto last = builder.park();
        const auto before = standing(last);
        if (step % 3 != 0 || last.size() < 2) {
            skatepark::testing::random_step(builder, random);
        } else {
            const auto others = static_cast<int>(last.size()) - 1;
            const int chosen = 1 + kinetra::uniform_index(random, others);
            const auto part = static_cast<std::size_t>(chosen);
            if (step % 2 == 0) {
                turned += builder.turn(part).allowed() ? 1 : 0;
            } else {
                builder.remove(part);
                ++removed;
            }
            CHECK(standing(builder.park()) <= before);
        }
        if (step % 5 == 0 && builder.park() != last) {
            REQUIRE(builder.undo());
            CHECK(standing(builder.park()) == before);
            ++undone;
        }
    }
    CHECK(turned > 5);
    CHECK(removed > 5);
    CHECK(undone > 5);
}

TEST_CASE("A part that brings the park to exactly the limit is placed, and one with two shapes more is not" *
          doctest::test_suite("long")) {
    const auto raised = triangles_at(PartKind::funbox, 1);
    for (const std::size_t short_of : {std::size_t{0}, std::size_t{2}}) {
        CAPTURE(short_of);
        Workshop shop(with_room_for(raised - short_of, {skatepark::testing::ground(), block(stage, 6)}));
        const auto before = shop.park();
        shop.choose(tool_of(PartKind::funbox), Way::keys);
        shop.go(stage, Way::keys);
        CHECK((shop.says() == park_is_full) == (short_of > 0));
        shop.tap(Key::space);
        if (short_of > 0) {
            CHECK(shop.park() == before);
            continue;
        }
        CHECK(shop.park().size() == before.size() + 1);
        CHECK(triangles(shop.park()) == skatepark::most_park_triangles);
        CHECK(shop.build().full() == 1);
    }
}

TEST_CASE("What stands on a moved part counts with it at its new height" * doctest::test_suite("long")) {
    constexpr Vec2 wide_stage{20, 22}, on_the_stage{18, 22};
    constexpr std::size_t moved = 2;
    const auto platform = block(beside_the_stage);
    const auto ledge = put_at(offered(PartKind::down_ledge), beside_the_stage + Vec2{2, 0}, 1);
    const auto more = skatepark::triangles_of(put_at(platform, {}, 1)) - skatepark::triangles_of(platform) +
                      triangles_at(PartKind::down_ledge, 2) - triangles_at(PartKind::down_ledge, 1);
    REQUIRE(triangles_at(PartKind::down_ledge, 2) > triangles_at(PartKind::down_ledge, 1));
    for (const std::size_t short_of : {std::size_t{0}, std::size_t{2}, more}) {
        CAPTURE(short_of);
        Workshop shop(with_room_for(more - short_of,
                                    {skatepark::testing::ground(), block(wide_stage, 10), platform, ledge}));
        shop.choose(move_tool, Way::keys);
        shop.go(beside_the_stage + Vec2{-1.5f, 0}, Way::keys);
        REQUIRE(shop.build().pointed() == moved);
        shop.tap(Key::space);
        REQUIRE(shop.build().held() == moved);
        shop.go(on_the_stage + Vec2{-1.5f, 0}, Way::keys);
        REQUIRE(shop.build().attempt().has_value());
        REQUIRE(shop.build().attempt()->parts.size() == 2);
        CHECK((shop.says() == park_is_full) == (short_of > 0));
        shop.tap(Key::space);
        if (short_of > 0) {
            CHECK(shop.build().held() == moved);
            CHECK(shop.park()[moved] == platform);
            shop.go(beside_the_stage + Vec2{-1.5f, -4}, Way::keys);
            CHECK(shop.build().attempt()->allowed());
            shop.tap(Key::space);
            CHECK(shop.park()[moved].place == beside_the_stage + Vec2{0, -4});
            CHECK(shop.park()[moved + 1].place == ledge.place + Vec2{0, -4});
            continue;
        }
        CHECK(shop.park()[moved].base == 1);
        CHECK(shop.park()[moved + 1].base == 2);
        CHECK(triangles(shop.park()) == skatepark::most_park_triangles);
    }
}

TEST_CASE("Stairs count for the height they stand at, whichever height was tried first" *
          doctest::test_suite("long")) {
    constexpr float low = 0.25f;
    const auto on_a_pad = triangles_at(PartKind::stairs, low);
    REQUIRE(triangles_at(PartKind::stairs, 0) < on_a_pad);
    REQUIRE(on_a_pad < triangles_at(PartKind::stairs, 1));
    const skatepark::Part pad{.kind = PartKind::pad,
                              .place = beside_the_stage,
                              .sizes = {{Size::length, 4}, {Size::width, 4}, {Size::height, low}}};
    const auto park = with_room_for(on_a_pad, {skatepark::testing::ground(), block(stage, 6), pad});
    for (const bool high_first : {true, false}) {
        CAPTURE(high_first);
        Workshop shop(park);
        shop.choose(tool_of(PartKind::stairs), Way::keys);
        if (!high_first) {
            shop.go(beside_the_stage, Way::keys);
            CHECK(shop.build().attempt()->allowed());
        }
        shop.go(stage, Way::keys);
        CHECK(shop.says() == park_is_full);
        shop.go(beside_the_stage, Way::keys);
        shop.tap(Key::space);
        REQUIRE(shop.park().size() == park.size() + 1);
        CHECK(shop.park().back().base == low);
        CHECK(triangles(shop.park()) == skatepark::most_park_triangles);
    }
}

TEST_CASE("A full park takes a part again at the same place after UNDO, also after a ride" *
          doctest::test_suite("long")) {
    constexpr Vec2 next_to_it{10, 14};
    const auto park = with_room_for(triangles_at(PartKind::kicker, 0), {skatepark::testing::ground()});
    Workshop shop(park);
    shop.choose(tool_of(PartKind::kicker), Way::keys);
    shop.go(beside_the_stage, Way::keys);
    shop.tap(Key::space);
    REQUIRE(shop.park().size() == park.size() + 1);
    shop.go(next_to_it, Way::keys);
    CHECK(shop.says() == park_is_full);
    shop.tap(Key::b);
    REQUIRE_FALSE(shop.build().open());
    shop.tap(Key::b);
    REQUIRE(shop.build().open());
    shop.go(next_to_it, Way::keys);
    CHECK(shop.says() == park_is_full);
    shop.tap(Key::u);
    CHECK(shop.park() == park);
    CHECK(shop.build().attempt()->allowed());
    shop.tap(Key::space);
    REQUIRE(shop.park().size() == park.size() + 1);
    CHECK(shop.park().back().place == next_to_it);
}

TEST_CASE("In a full park a part still turns, comes down and goes back up" * doctest::test_suite("long")) {
    const auto kicker = put_at(offered(PartKind::kicker), stage, 1);
    constexpr std::size_t moved = 2;
    Workshop shop(with_room_for(0, {skatepark::testing::ground(), block(stage, 6), kicker}));
    shop.choose(move_tool, Way::keys);
    const auto carry = [&](Vec2 from, Vec2 to) {
        shop.go(from, Way::keys);
        REQUIRE(shop.build().pointed() == moved);
        shop.tap(Key::space);
        shop.go(to, Way::keys);
        shop.tap(Key::space);
        CHECK_FALSE(shop.build().held().has_value());
        CHECK(shop.park()[moved].place == to);
    };
    shop.go(stage, Way::keys);
    REQUIRE(shop.build().pointed() == moved);
    shop.tap(Key::r);
    CHECK(shop.park()[moved].turn == 1);
    CHECK(shop.build().full() == 1);
    carry(stage, beside_the_stage);
    CHECK(shop.park()[moved].base == 0);
    CHECK(shop.build().full() < 1);
    carry(beside_the_stage, stage);
    CHECK(shop.park()[moved].base == 1);
    CHECK(triangles(shop.park()) == skatepark::most_park_triangles);
}

TEST_CASE("A place is refused as full exactly when the park with the part there could not be opened" *
          doctest::test_suite("long")) {
    std::mt19937 random{262};
    constexpr Vec2 corner{9, 11};
    Workshop shop(with_room_for(1200, {skatepark::testing::ground(), block(stage, 6), block({12, 26}),
                                       put_at(offered(PartKind::kicker), {12, 26}, 1)}));
    const auto pick = [&](std::size_t count) {
        return static_cast<std::size_t>(kinetra::uniform_index(random, static_cast<int>(count)));
    };
    int full = 0, allowed = 0, moves = 0;
    for (int step = 0; step < 100; ++step) {
        CAPTURE(step);
        shop.choose(step % 2 == 0 ? move_tool : 1 + pick(tool_of(PartKind::speed_bump)), Way::keys);
        const auto place = [&] {
            return corner + Vec2{static_cast<float>(1 + pick(17)), static_cast<float>(1 + pick(16))};
        };
        if (shop.build().tool() == move_tool) {
            std::vector<Vec2> to_move;
            for (const auto &part : shop.park())
                if (part.place.x > corner.x && part.place.y > corner.y)
                    to_move.push_back(skatepark::on_grid(part.place));
            shop.go(to_move[pick(to_move.size())], Way::keys);
            if (!shop.build().pointed() || shop.park()[*shop.build().pointed()].kind == PartKind::ground)
                continue;
            shop.tap(Key::space);
            for (auto turn = pick(3); turn > 0; --turn)
                shop.tap(Key::r);
        }
        shop.go(place(), Way::keys);
        REQUIRE(shop.build().attempt().has_value());
        const auto attempt = *shop.build().attempt();
        auto after = shop.park();
        after.resize(std::max(after.size(), attempt.at.back() + 1));
        for (std::size_t each = 0; each < attempt.at.size(); ++each)
            after[attempt.at[each]] = attempt.parts[each];
        const bool fits = triangles(after) <= skatepark::most_park_triangles;
        const bool refused_as_full = attempt.refusal == "the park is full: remove a part first";
        if (attempt.allowed() || refused_as_full)
            CHECK(refused_as_full == !fits);
        const auto before = shop.park();
        shop.tap(Key::space);
        CHECK(shop.park() == (attempt.allowed() ? after : before));
        full += refused_as_full ? 1 : 0;
        allowed += attempt.allowed() ? 1 : 0;
        moves += attempt.allowed() && attempt.at.front() < before.size() ? 1 : 0;
    }
    CHECK(full > 3);
    CHECK(allowed > 10);
    CHECK(moves > 3);
}

TEST_CASE("Choosing another part and pressing PLACE in one frame adds nothing uncounted" *
          doctest::test_suite("long")) {
    auto funbox = put_at(offered(PartKind::funbox), beside_the_stage);
    const auto park = with_room_for(0, {skatepark::testing::ground(), funbox});
    for (int later = 0; later < 4; ++later) {
        CAPTURE(later);
        Workshop shop(park);
        shop.choose(move_tool, Way::keys);
        shop.go(beside_the_stage, Way::keys);
        shop.tap(Key::space);
        REQUIRE(shop.build().held() == 1u);
        shop.go(stage, Way::keys);
        REQUIRE(shop.build().attempt()->allowed());
        shop.slide(shop.build().layout().tools.at(tool_of(PartKind::kicker)).center());
        REQUIRE(shop.build().held() == 1u);
        shop.touch.input.click();
        shop.touch.frames(later);
        shop.touch.input.press(Key::space);
        shop.touch.frames(3);
        CHECK(shop.park().size() == park.size());
        CHECK(triangles(shop.park()) <= skatepark::most_park_triangles);
    }
}

TEST_CASE("TURN and PLACE in one frame put down the part in hand only where the turned part fits") {
    constexpr std::size_t moved = 2;
    const auto kicker = put_at(offered(PartKind::kicker), {0, 10});
    const Park park{skatepark::testing::ground(), block({10, 0}, 4), kicker};
    const skatepark::Builder plain(park);
    int refused = 0, turned = 0;
    for (float x = 5; x <= 8; x += skatepark::placing_grid) {
        const Vec2 to{x, 0};
        CAPTURE(x);
        if (!plain.try_move(moved, to).allowed())
            continue;
        const bool fits = plain.try_move(moved, to, 1).allowed();
        Workshop shop(park);
        shop.choose(move_tool, Way::keys);
        shop.go(kicker.place, Way::keys);
        shop.tap(Key::space);
        REQUIRE(shop.build().held() == moved);
        shop.go(to, Way::keys);
        shop.slide(shop.button(BuildAction::turn));
        REQUIRE(shop.build().attempt()->allowed());
        shop.touch.input.click();
        shop.touch.input.press(Key::space);
        shop.touch.frames(1);
        if (fits) {
            ++turned;
            CHECK(shop.says() == "Put down the kicker.");
            CHECK(shop.park()[moved].place == to);
            CHECK(shop.park()[moved].turn == 1);
        } else {
            ++refused;
            CHECK(shop.says().starts_with("Not here: "));
            CHECK(shop.build().held() == moved);
            CHECK(shop.park() == park);
        }
    }
    CHECK(refused > 0);
    CHECK(turned > 0);
}

TEST_CASE("Choosing another part or turning it and pressing PLACE in one frame places what was chosen") {
    Workshop shop;
    shop.choose(tool_of(PartKind::kicker), Way::keys);
    shop.go({10, 0}, Way::keys);
    const auto click_and_place = [&](Vec2 button) {
        shop.slide(button);
        shop.touch.input.click();
        shop.touch.input.press(Key::space);
        shop.touch.frames(1);
        shop.touch.input.release(Key::space);
        shop.touch.frames(1);
    };
    const auto parts = shop.park().size();
    click_and_place(shop.build().layout().tools.at(tool_of(PartKind::bank)).center());
    REQUIRE(shop.park().size() == parts + 1);
    CHECK(shop.park().back().kind == PartKind::bank);
    shop.go({10, 15}, Way::keys);
    click_and_place(shop.button(BuildAction::turn));
    REQUIRE(shop.park().size() == parts + 2);
    CHECK(shop.park().back().turn == 1);
}

TEST_CASE("The park that comes with Skatepark needs the shapes of its land and of each part by itself") {
    const auto park = skatepark::reference_park();
    std::size_t sum = 0;
    Park land;
    for (const auto &part : park) {
        if (part.kind == PartKind::terrain) {
            land.push_back(part);
            continue;
        }
        auto alone = put_at(part, {}, part.base);
        alone.turn = 0;
        sum += skatepark::triangles_of(alone);
    }
    CHECK(triangles(land) + sum == triangles(park));
}

TEST_CASE("After a change only the sky near it is worked out again, and the rest keeps its light") {
    Park park{skatepark::testing::ground(60, 12), block({-20, 0}), block({20, 0})};
    skatepark::Builder builder(park);
    auto place = skatepark::park_scene(park);
    skatepark::ParkModel model(park);
    while (!model.shaded())
        model.shade(place.scene, 4096);
    const auto before = model.pieces();
    REQUIRE(builder.place(block({26, 0}, 2)).allowed());
    skatepark::BuiltPark{park, place, model}.change(builder.park());
    CHECK_FALSE(model.shaded());
    const auto openness = [](const std::vector<kinetra::LitPiece> &pieces) {
        float least = 1;
        for (const auto &piece : pieces)
            for (const float open : piece.mesh->openness())
                least = std::min(least, open);
        return least;
    };
    CHECK(openness(model.pieces()) < 1);
    while (!model.shaded())
        model.shade(place.scene, 4096);
    std::size_t kept = 0;
    for (const auto &piece : model.pieces())
        kept +=
            std::ranges::any_of(before, [&](const auto &old) { return old.mesh == piece.mesh; }) ? 1u : 0u;
    CHECK(kept > before.size() / 2);
    CHECK(kept < before.size());
    skatepark::ParkModel fresh(park);
    while (!fresh.shaded())
        fresh.shade(place.scene, 4096);
    for (std::size_t each = 0; each < fresh.pieces().size(); ++each) {
        const auto &mine = model.pieces()[each].mesh->openness(),
                   &theirs = fresh.pieces()[each].mesh->openness();
        REQUIRE(mine.size() == theirs.size());
        for (std::size_t at = 0; at < mine.size(); ++at)
            CHECK(std::abs(mine[at] - theirs[at]) < 0.1f);
    }
}

TEST_CASE("The other riders ride the park as built, and go on where they were when nothing changed") {
    Workshop shop(open_field(), desktop, false, {.place = {-9, 0}}, 4);
    const auto height = [&shop](Vec2 place) {
        const auto below =
            shop.session->others().scene().cast({kinetra::at_height(place, 10), {0, 0, -1}}, 20);
        REQUIRE(below);
        return below->point().z;
    };
    const auto others = [&shop]() -> const skatepark::Riders & { return shop.session->others(); };
    shop.settle(120);
    REQUIRE(others().count() == 4);
    const auto before = others().ticks();
    CHECK(before > 100);

    shop.tap(Key::b);
    REQUIRE(shop.build().open());
    const auto print = others().fingerprint();
    shop.settle();
    CHECK(others().fingerprint() == print);
    shop.tap(Key::b);
    REQUIRE_FALSE(shop.build().open());
    shop.settle(10);
    CHECK(others().ticks() > before);

    shop.tap(Key::b);
    shop.choose(tool_of(PartKind::kicker), Way::keys);
    shop.go({2, 2}, Way::keys);
    shop.confirm(Way::keys);
    REQUIRE(shop.park().size() == 2);
    const auto placed = shop.park().back().place;
    CHECK(height(placed) == doctest::Approx(height({-15, -15})));
    shop.tap(Key::b);
    REQUIRE_FALSE(shop.build().open());
    CHECK(height(placed) > height({-15, -15}) + 0.1f);
    CHECK(others().count() == 4);
    CHECK(others().ticks() < before);
    shop.settle();
    CHECK(others().rides(0).size() == shop.park().size());
}

TEST_CASE("The other riders ride on when the player restarts, and wait while the player builds") {
    Workshop shop(open_field(), desktop, false, {.place = {-9, 0}}, 3),
        alone(open_field(), desktop, false, {.place = {-9, 0}}, 3);
    const auto &others = shop.session->others(), &undisturbed = alone.session->others();
    REQUIRE(others.count() == 3);
    shop.settle(30);
    shop.tap(Key::r);
    const auto before = others.ticks();
    CHECK(before > 40);
    shop.tap(Key::b);
    REQUIRE(shop.build().open());
    const auto waiting = others.ticks();
    shop.settle();
    CHECK(others.ticks() == waiting);
    shop.tap(Key::b);
    REQUIRE_FALSE(shop.build().open());
    shop.settle(30);
    CHECK(others.ticks() > waiting);
    while (undisturbed.ticks() < others.ticks())
        alone.settle(1);
    REQUIRE(undisturbed.ticks() == others.ticks());
    CHECK(undisturbed.fingerprint() == others.fingerprint());
}

TEST_CASE("Buttons that stay down while the builder opens or closes do nothing in the other screen") {
    Workshop shop(open_field(), desktop, false);
    auto &input = shop.touch.input;
    input.press(Key::pad_down).press(Key::pad_a).press(Key::pad_b);
    shop.touch.frames(40);
    REQUIRE(shop.build().open());
    CHECK_FALSE(shop.build().focus().has_value());
    input.release(Key::pad_a).release(Key::pad_b).release(Key::pad_down);
    shop.settle();
    CHECK(shop.build().open());
    CHECK(shop.park().size() == 1);

    shop.tap(Key::pad_b);
    shop.tap(Key::pad_down);
    shop.tap(Key::pad_left);
    REQUIRE(skatepark::bar_actions.at(shop.build().focus()->index) == BuildAction::ride);
    input.press(Key::pad_a);
    shop.touch.frames(40);
    CHECK_FALSE(shop.build().open());
    input.release(Key::pad_a);
    shop.settle(30);
    CHECK(shop.session->rider().state().pops == 0);
    CHECK(shop.park().size() == 1);

    for (const bool open : {true, false}) {
        input.press(Key::b);
        shop.touch.frames(40);
        CHECK(shop.build().open() == open);
        input.release(Key::b);
        shop.touch.frames(5);
        CHECK(shop.build().open() == open);
    }
}

TEST_CASE("Opening the builder with a controller gives no pop, whichever button of the three comes first") {
    std::array order{Key::pad_a, Key::pad_b, Key::pad_down};
    std::ranges::sort(order);
    do {
        CAPTURE(int(order[0]));
        CAPTURE(int(order[1]));
        CAPTURE(int(order[2]));
        Workshop shop(open_field(), desktop, false);
        shop.settle(10);
        auto &input = shop.touch.input;
        for (const auto key : order) {
            input.press(key);
            shop.touch.frames(3);
        }
        REQUIRE(shop.build().open());
        CHECK(shop.session->rider().state().pops == 0);
        for (const auto key : order)
            input.release(key);
        shop.settle(10);
        CHECK(shop.park().size() == 1);
        shop.act(BuildAction::ride, Way::pad);
        REQUIRE_FALSE(shop.build().open());
        shop.settle();
        CHECK(shop.session->rider().state().pops == 0);
    } while (std::ranges::next_permutation(order).found);
}

TEST_CASE("A park can be emptied, ridden and filled again, and undo walks back through every visit") {
    const auto park = open_field();
    Workshop shop(park);
    shop.choose(move_tool, Way::keys);
    REQUIRE(shop.build().pointed() == 0u);
    shop.tap(Key::g);
    CHECK(shop.park().empty());
    CHECK(shop.build().full() < 0.01f);
    shop.tap(Key::b);
    shop.settle(30);
    CHECK_FALSE(shop.build().open());
    shop.tap(Key::b);
    REQUIRE(shop.build().open());
    shop.choose(tool_of(PartKind::ground), Way::keys);
    shop.go({0, 0}, Way::keys);
    shop.tap(Key::space);
    REQUIRE(shop.park().size() == 1);
    CHECK(as_built_whole(*shop.session));
    CHECK(shop.session->place().parts.size() == 1);
    CHECK(skatepark::part_under(shop.session->place(), shop.build().start().place) == 0u);
    shop.tap(Key::b);
    shop.settle(30);
    CHECK(shop.session->rider().height() < 0.1f);
    shop.tap(Key::b);
    shop.tap(Key::u);
    CHECK(shop.park().empty());
    shop.tap(Key::u);
    CHECK(shop.park() == park);
    CHECK(shop.build().start().place.x == -9);
    CHECK(as_built_whole(*shop.session));
    shop.tap(Key::u);
    CHECK(shop.says() == "Nothing to undo.");
}

TEST_CASE("A part put on the flag moves the start to level floor beside it, and says so") {
    for (const Vec2 flag : {Vec2{-9, 0}, Vec2{0, 0}}) {
        CAPTURE(flag.x);
        Workshop shop(open_field(), desktop, true, {.place = flag});
        shop.choose(tool_of(PartKind::kicker), Way::keys);
        shop.go(flag, Way::keys);
        shop.tap(Key::space);
        REQUIRE(shop.park().size() == 2);
        CHECK(shop.says().find("The start moved") != std::string::npos);
        const auto start = shop.build().start().place;
        CHECK(skatepark::part_under(shop.session->place(), start) == 0u);
        CHECK(kinetra::distance(start, flag) < 3);
        shop.tap(Key::u);
        CHECK(kinetra::distance(shop.build().start().place, flag) < 0.01f);
    }
}

TEST_CASE("Two fingers that zoom leave the part where it is, also when one lifts before the other") {
    Workshop shop(open_field(), phone, false);
    shop.finger(skatepark::button_rect(skatepark::RideAction::build, phone).center());
    shop.settle();
    const auto before = shop.build().marker();
    auto &input = shop.touch.input;
    input.touch_down(1, {120, 250});
    shop.touch.frames(1);
    input.touch_down(2, {220, 250});
    shop.touch.frames(1);
    for (int i = 1; i <= 10; ++i) {
        const float apart = 8.f * static_cast<float>(i);
        input.touch_move(1, {120 - apart, 250 - apart}).touch_move(2, {220 + apart, 250 + apart});
        shop.touch.frames(1);
    }
    input.touch_up(1);
    shop.touch.frames(5);
    input.touch_up(2);
    shop.settle();
    CHECK(kinetra::distance(shop.build().marker(), before) < 0.01f);
    CHECK(shop.park().size() == 1);
}
