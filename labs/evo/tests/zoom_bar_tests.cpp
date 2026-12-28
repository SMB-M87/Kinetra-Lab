#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/open_world.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/session.h"
#include "evo/presentation/theme.h"
#include "evo/presentation/zoom_bar.h"
#include "evo/zoom_levels.h"
#include "test_worlds.h"

#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/explain.h>
#include <kinetra/view/ui/touch_target.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>

namespace {
namespace ui = kinetra::ui;
using kinetra::Vec2;

constexpr std::array<std::string_view, evo::zoom_levels.size()> level_cards{"evo.zoom.world", "evo.zoom.camp",
                                                                            "evo.zoom.creature"};

struct Play {
    explicit Play(evo::World world, Vec2 viewport = {1280, 800})
        : session(evo::create_session(std::move(world), nullptr, evo::stored_open_world_hunter())) {
        camera.viewport = viewport;
        application().time().set_paused(true);
        frames(1);
    }
    void glide() {
        for (int frame = 0; frame < 20 && application().gliding(); ++frame)
            session->advance(0.25, input.next_frame(), camera);
        frames(1);
    }
    void frames(int count) {
        for (int done = 0; done < count; ++done)
            session->advance(1.0 / 60, input.next_frame(), camera);
    }
    void press(Vec2 at, bool touch) {
        if (touch)
            input.touch_tap(1, at);
        else
            input.move_to(at).click();
        frames(1);
    }
    evo::Application &application() { return session->application(); }
    std::optional<ui::Rect> rect(std::string_view card) const {
        for (const auto &entry : session->explained().entries())
            if (entry.card == card && !entry.world)
                return entry.rect;
        return std::nullopt;
    }
    bool shows(std::string_view card) const {
        return std::ranges::any_of(session->explained().entries(),
                                   [&](const auto &entry) { return entry.card == card; });
    }
    std::string_view card_at(Vec2 place) const {
        const auto *top = ui::explained_at(session->explained(), camera.world_to_screen(place), camera);
        return top ? std::string_view{top->card} : std::string_view{};
    }
    bool explained() const { return ui::unexplained(session->explained(), session->cards()).empty(); }
    evo::ZoomLevel level() const { return evo::zoom_level_at(camera.pixels_per_unit); }

    std::unique_ptr<evo::Session> session;
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;
};

bool overlap(const ui::Rect &one, const ui::Rect &other) {
    return one.left() < other.right() && other.left() < one.right() && one.top() < other.bottom() &&
           other.top() < one.bottom();
}

void expect_free_bar(bool touch) {
    const auto chrome = [](std::string_view card) {
        return card.starts_with("evo.hud.") || card.starts_with("evo.hand.") ||
               card.starts_with("evo.lab.") || card.starts_with("evo.rule") || card == "evo.overlay.legend";
    };
    for (const auto viewport : {Vec2{360, 800}, Vec2{844, 390}, Vec2{1280, 800}}) {
        Play play(evo::stored_open_world(), viewport);
        auto &application = play.application();
        if (touch)
            play.input.touch_tap(1, viewport / 2 + Vec2{0, 40});
        play.frames(2);
        for (const bool lab : {false, true})
            for (const bool folded : {false, true})
                for (const bool followed : {false, true})
                    for (const bool statistics : {false, true}) {
                        CAPTURE(viewport.x);
                        CAPTURE(touch);
                        CAPTURE(lab);
                        CAPTURE(folded);
                        CAPTURE(followed);
                        CAPTURE(statistics);
                        application.set_view(lab ? evo::View::lab : evo::View::play);
                        application.map_folded = folded;
                        application.statistics = statistics;
                        application.clear_selection();
                        if (followed)
                            application.follow(application.world().creatures()[0].id);
                        play.frames(2);
                        const auto bar = play.rect("evo.zoom.bar");
                        if (!lab && !statistics)
                            REQUIRE_MESSAGE(bar, "the bar shows in play");
                        if (!bar)
                            continue;
                        CHECK(bar->left() >= 0);
                        CHECK(bar->right() <= viewport.x);
                        CHECK(bar->bottom() <= viewport.y);
                        CHECK(bar->top() >= evo::chrome_bottom(application, viewport));
                        CHECK_FALSE(bar->contains(viewport / 2));
                        for (const auto &entry : play.session->explained().entries())
                            if (!entry.world && chrome(entry.card)) {
                                CAPTURE(entry.card);
                                CHECK_FALSE(overlap(*bar, entry.rect));
                            }
                        CHECK(play.explained());
                    }
    }
}
}

TEST_CASE("by mouse the bar of levels lies in the window, free of the map, the hand, the panels and the "
          "buttons (#630)") {
    expect_free_bar(false);
}

TEST_CASE("by finger the bar of levels lies in the window, free of the map, the hand, the panels and the "
          "buttons (#630)") {
    expect_free_bar(true);
}

TEST_CASE("a click or a tap on a level glides there, and nothing falls through the bar (#630)") {
    for (const auto viewport : {Vec2{390, 844}, Vec2{1280, 800}})
        for (const bool touch : {false, true}) {
            CAPTURE(viewport.x);
            CAPTURE(touch);
            Play play(evo::stored_open_world(), viewport);
            if (touch) {
                play.input.touch_tap(1, viewport / 2 + Vec2{0, 40});
                play.frames(2);
                play.application().clear_selection();
            }
            for (const std::size_t level : {0u, 2u, 1u}) {
                CAPTURE(level);
                play.frames(1);
                const auto cell = play.rect(level_cards[level]);
                REQUIRE(cell);
                const auto scattered = play.application().world().tally().scattered;
                play.press(cell->center(), touch);
                CHECK(play.application().gliding());
                play.glide();
                CHECK_FALSE(play.application().gliding());
                CHECK(play.level() == evo::zoom_levels[level]);
                CHECK(play.application().world().tally().scattered == scattered);
                CHECK(play.explained());
            }
            play.input.move_to(viewport / 2);
            play.frames(2);
            const auto bar = play.rect("evo.zoom.bar");
            REQUIRE(bar);
            const auto scattered = play.application().world().tally().scattered;
            const auto place = play.camera.position;
            play.input.move_to(bar->corner + Vec2{2, 2}).click(kinetra::MouseButton::right);
            play.frames(1);
            play.press(bar->corner + Vec2{2, 2}, false);
            CHECK(play.application().world().tally().scattered == scattered);
            CHECK(play.camera.position == place);
        }
}

TEST_CASE("from afar a click picks no creature that is not drawn, and the land and the camps have cards "
          "(#630)") {
    Play play(evo::stored_open_world());
    play.press(play.rect("evo.zoom.world").value().center(), false);
    play.glide();
    REQUIRE(play.level() == evo::ZoomLevel::world);
    for (const auto card : {"evo.zoom.territory", "evo.zoom.camp_light", "evo.zoom.bar"}) {
        CAPTURE(card);
        CHECK(play.shows(card));
    }
    for (const auto card : {"evo.object.grazer", "evo.object.hunter", "evo.object.trail",
                            "evo.object.parent_line", "evo.zoom.rays"}) {
        CAPTURE(card);
        CHECK_FALSE(play.shows(card));
    }
    CHECK(play.explained());
    const auto &world = play.application().world();
    const auto bar = play.rect("evo.zoom.bar").value(), map = play.rect("evo.hud.map").value();
    int pressed = 0;
    for (const auto &creature : world.creatures()) {
        const auto at = play.camera.world_to_screen(creature.position);
        if (bar.contains(at) || map.contains(at) || at.y < 60 || at.y > 700 || pressed == 5)
            continue;
        ++pressed;
        play.press(at, false);
        CHECK_FALSE(play.application().selected());
    }
    CHECK(pressed == 5);
}

TEST_CASE("up close the lines to what one creature senses have a card, and only that one draws them "
          "(#630)") {
    Play play(evo::stored_open_world());
    CHECK_FALSE(play.shows("evo.zoom.rays"));
    play.press(play.rect("evo.zoom.creature").value().center(), false);
    play.glide();
    REQUIRE(play.level() == evo::ZoomLevel::creature);
    const auto count = std::ranges::count_if(play.session->explained().entries(), [](const auto &entry) {
        return entry.world && entry.card == "evo.zoom.rays";
    });
    CHECK(count >= 8);
    CHECK(count <= 9);
    CHECK_FALSE(play.shows("evo.zoom.territory"));
    CHECK(play.explained());
    REQUIRE(play.application().selected());
    CHECK(play.card_at(play.application().drawn(*play.application().selected()).position) ==
          "evo.object.grazer");
}

TEST_CASE("a bounded habitat has no bar, and its creatures stay in view at every zoom (#630)") {
    Play play(evo::testing::industry());
    REQUIRE_FALSE(play.application().world().open_terrain());
    CHECK_FALSE(play.shows("evo.zoom.bar"));
    play.input.scroll(-200);
    play.frames(2);
    CHECK(play.shows("evo.object.grazer"));
    CHECK_FALSE(play.shows("evo.zoom.territory"));
}

TEST_CASE("a tap on a level ends CINEMA and glides there (#630)") {
    Play play(evo::stored_open_world());
    auto &application = play.application();
    application.time().set_paused(false);
    application.set_documentary(true);
    play.frames(5);
    REQUIRE(application.documentary());
    const auto cell = play.rect("evo.zoom.world");
    REQUIRE(cell);
    play.press(cell->center(), false);
    CHECK_FALSE(application.documentary());
    application.time().set_paused(true);
    play.glide();
    CHECK(play.level() == evo::ZoomLevel::world);
}
