#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/destination.h"
#include "evo/newcomer.h"
#include "evo/open_world.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/session.h"
#include "evo/presentation/theme.h"
#include "evo/presentation/zoom_bar.h"
#include "evo/zoom_levels.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/storage.h"
#include "kinetra_lab/testing/scene_views.h"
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
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace {
namespace ui = kinetra::ui;
using kinetra::Vec2;

constexpr std::array narrow_windows{Vec2{360, 800}, Vec2{390, 844}};
constexpr std::array wide_windows{Vec2{844, 390}, Vec2{1280, 720}, Vec2{1280, 800}};
constexpr std::array<std::string_view, evo::zoom_levels.size()> level_cards{"evo.zoom.world", "evo.zoom.camp",
                                                                            "evo.zoom.creature"};

struct Play {
    explicit Play(evo::World world, Vec2 viewport = {1280, 800}, kinetra::SceneView view = {})
        : memory(kinetra_lab::guide_memory(std::make_shared<kinetra_lab::MemoryStore>(), "evo")) {
        memory->view = view;
        session = evo::create_session(std::move(world), memory, evo::stored_open_world_hunter());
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

    std::shared_ptr<kinetra_lab::GuideMemory> memory;
    std::unique_ptr<evo::Session> session;
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;
};

bool overlap(const ui::Rect &one, const ui::Rect &other) {
    return one.left() < other.right() && other.left() < one.right() && one.top() < other.bottom() &&
           other.top() < one.bottom();
}

void expect_free_bar(bool touch, bool one_line, std::span<const Vec2> windows) {
    const auto chrome = [](std::string_view card) {
        return card.starts_with("evo.hud.") || card.starts_with("evo.hand.") ||
               card.starts_with("evo.lab.") || card.starts_with("evo.rule") || card == "evo.overlay.legend";
    };
    for (const auto viewport : windows) {
        Play play(one_line ? evo::testing::one_line() : evo::stored_open_world(), viewport);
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
                        if ((!lab && !statistics) || (viewport == Vec2{1280, 800} && !statistics))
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

TEST_CASE("by mouse in a narrow window the bar of levels lies free of every panel and button (#630)") {
    expect_free_bar(false, false, narrow_windows);
}

TEST_CASE("by mouse in a wide window the bar of levels lies free of every panel and button (#630)") {
    expect_free_bar(false, false, wide_windows);
}

TEST_CASE("by finger in a narrow window the bar of levels lies free of every panel and button (#630)") {
    expect_free_bar(true, false, narrow_windows);
}

TEST_CASE("by finger in a wide window the bar of levels lies free of every panel and button (#630)") {
    expect_free_bar(true, false, wide_windows);
}

TEST_CASE("in the world of one line the bar of levels lies as free, by mouse and by finger (#630)") {
    for (const bool touch : {false, true})
        expect_free_bar(touch, true, std::array{Vec2{390, 844}, Vec2{1280, 800}});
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
          "in every view (#630)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(view_name);
        Play play(evo::stored_open_world(), {1280, 800}, view);
        play.press(play.rect("evo.zoom.world").value().center(), false);
        play.glide();
        REQUIRE(play.level() == evo::ZoomLevel::world);
        for (const auto card : {"evo.zoom.territory", "evo.zoom.camp_light", "evo.zoom.bar"}) {
            CAPTURE(card);
            CHECK(play.shows(card));
        }
        for (const auto card :
             {"evo.object.grazer", "evo.object.hunter", "evo.object.trail", "evo.object.parent_line",
              "evo.object.spark", "evo.object.load", "evo.object.carried", "evo.zoom.rays"}) {
            CAPTURE(card);
            CHECK_FALSE(play.shows(card));
        }
        CHECK(play.explained());
        const auto &world = play.application().world();
        const auto bar = play.rect("evo.zoom.bar").value(), map = play.rect("evo.hud.map").value();
        int pressed = 0;
        for (const auto &creature : world.creatures()) {
            const auto seen =
                kinetra::SceneCamera{play.camera, view}.screen(kinetra::at_height(creature.position, 0));
            if (!seen)
                continue;
            const auto at = *seen;
            if (bar.contains(at) || map.contains(at) || at.y < 60 || at.y > 700 || pressed == 5)
                continue;
            ++pressed;
            play.press(at, false);
            CHECK_FALSE(play.application().selected());
        }
        CHECK(pressed == 5);
    }
}

TEST_CASE("from afar LAB draws no walks, listeners or goal of creatures that are not drawn (#630)") {
    Play play(evo::stored_open_world());
    auto &application = play.application();
    const auto &world = application.world();
    const auto caller = [&]() -> const evo::Creature * {
        for (const auto &listener : world.creatures())
            for (const auto &creature : world.creatures())
                if (listener.heard_from == creature.id && world.goal_of(creature))
                    return &creature;
        return nullptr;
    };
    application.time().set_paused(false);
    for (int frame = 0; frame < 300 && (frame < 40 || !caller()); ++frame)
        play.frames(1);
    application.time().set_paused(true);
    REQUIRE(caller());
    application.set_view(evo::View::lab);
    for (const auto layer : {evo::SeeLayer::trails, evo::SeeLayer::family})
        if (!application.sees(layer))
            application.toggle(layer);
    application.follow(caller()->id);
    constexpr std::array cards{"evo.object.walk", "evo.object.listener", "evo.object.goal",
                               "evo.object.reach"};
    for (const float zoom : {20.f, evo::creatures_gone_zoom}) {
        CAPTURE(zoom);
        play.camera.pixels_per_unit = zoom;
        play.frames(2);
        for (const auto card : cards) {
            CAPTURE(card);
            CHECK(play.shows(card) == (zoom > evo::creatures_gone_zoom));
        }
        CHECK(play.shows("evo.object.selection"));
    }
    CHECK_FALSE(play.shows("evo.object.family"));
}

TEST_CASE("what fades has a card from a quarter of its strength on, and none while it is fainter (#630)") {
    Play play(evo::stored_open_world());
    const auto look = [&](float zoom) {
        play.camera.position = play.application().world().camps()[0].center;
        play.camera.pixels_per_unit = zoom;
        play.frames(1);
    };
    const auto lands = [&] { return play.shows("evo.zoom.territory") || play.shows("evo.zoom.camp_light"); };
    for (float zoom = 3; zoom < 160; zoom *= 1.1f) {
        CAPTURE(zoom);
        look(zoom);
        const auto shares = evo::zoom_shares(zoom);
        CHECK(lands() == (shares.territory >= evo::explained_share));
        if (shares.rays < evo::explained_share)
            CHECK_FALSE(play.shows("evo.zoom.rays"));
    }
    look(evo::rays_whole_zoom);
    play.press(play.rect("evo.zoom.creature").value().center(), false);
    play.glide();
    CHECK(play.shows("evo.zoom.rays"));
}

TEST_CASE("a tribe's land carries the name its line has everywhere else (#630)") {
    Play line(evo::testing::one_line());
    const auto &told = line.application();
    REQUIRE_FALSE(told.line_name().empty());
    const auto tribe = told.world().creatures().front().tribe;
    CHECK(evo::land_name(told, tribe) == evo::feed_origin(told, tribe));
    CHECK(evo::land_name(told, tribe).ends_with("'s line"));

    Play open(evo::stored_open_world());
    auto &application = open.application();
    CHECK(evo::land_name(application, 0) == evo::tribe_origin(application.world(), 0));
    const auto &creatures = application.world().creatures();
    const auto grazer = std::ranges::find(creatures, evo::Role::grazer, &evo::Creature::role);
    REQUIRE(grazer != creatures.end());
    REQUIRE(evo::let_in(application, evo::newcomer_text("Yara", *grazer)).empty());
    REQUIRE(application.selected());
    CHECK(evo::land_name(application, application.selected()->tribe) == "Yara's line");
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
    Play play(evo::testing::industry(), {180, 180});
    REQUIRE_FALSE(play.application().world().open_terrain());
    CHECK_FALSE(play.shows("evo.zoom.bar"));
    play.input.scroll(-200);
    play.frames(2);
    REQUIRE(play.camera.pixels_per_unit < evo::creatures_gone_zoom);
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

TEST_CASE("the lines of bonds and family have a card as long as creatures are drawn, and at WORLD none, own "
          "or everybody's, in every view (#638)") {
    const auto friends = evo::testing::family_and_friends(true, 12, true),
               strangers = evo::testing::family_and_friends(true, 2, true);
    REQUIRE(friends.open_terrain());
    REQUIRE(friends.creatures().size() == 4);
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views)
        for (const bool everybody : {false, true}) {
            CAPTURE(view_name);
            CAPTURE(everybody);
            const auto shown = [&](const evo::World &world, std::string_view card) {
                CAPTURE(card);
                Play play(world, {1280, 800}, view);
                auto &application = play.application();
                application.set_view(evo::View::lab);
                if (everybody)
                    application.toggle(evo::SeeLayer::bonds);
                else
                    application.follow(world.creatures()[3].id);
                for (const float zoom : {20.f, 1.05f * evo::creatures_gone_zoom, evo::creatures_gone_zoom}) {
                    CAPTURE(zoom);
                    play.camera.position = world.creatures()[0].position;
                    play.camera.pixels_per_unit = zoom;
                    play.frames(2);
                    REQUIRE(play.camera.pixels_per_unit == zoom);
                    CHECK(play.shows(card) == (zoom > evo::creatures_gone_zoom));
                    if (!everybody)
                        CHECK(play.shows("evo.lab.partner"));
                }
            };
            shown(friends, "evo.object.bond");
            shown(friends, "evo.object.family");
            shown(strangers, "evo.object.acquaintance");
        }
}

TEST_CASE("the bar of levels and the panel's rows of who is who leave each other free, on phones and in low "
          "windows (#638)") {
    const auto friends = evo::testing::family_and_friends(true, 12, true);
    constexpr std::array rows{"evo.lab.partner", "evo.lab.parents", "evo.lab.children", "evo.lab.knows"};
    int with_rows = 0, together = 0;
    for (const auto viewport :
         {Vec2{360, 640}, Vec2{390, 844}, Vec2{568, 320}, Vec2{667, 375}, Vec2{740, 360}, Vec2{844, 390},
          Vec2{640, 480}, Vec2{1280, 720}, Vec2{1280, 800}})
        for (const bool touch : {false, true}) {
            CAPTURE(viewport.x);
            CAPTURE(touch);
            Play play(friends, viewport);
            if (touch)
                play.input.touch_tap(1, viewport / 2 + Vec2{0, 40});
            play.frames(2);
            auto &application = play.application();
            application.set_view(evo::View::lab);
            application.lab_tab = evo::LabTab::goal;
            application.follow(friends.creatures()[0].id);
            play.frames(2);
            const auto bar = play.rect("evo.zoom.bar");
            int seen = 0;
            for (const auto card : rows) {
                CAPTURE(card);
                const auto row = play.rect(card);
                seen += row.has_value();
                CHECK_FALSE((bar && row && overlap(*bar, *row)));
            }
            CHECK((seen == 0 || seen == 4));
            with_rows += seen > 0;
            together += bar && seen > 0;
            CHECK(play.explained());
        }
    CHECK(with_rows > 12);
    CHECK(together > 6);
}
