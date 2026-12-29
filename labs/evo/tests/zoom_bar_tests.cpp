#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/destination.h"
#include "evo/hand_menu.h"
#include "evo/newcomer.h"
#include "evo/open_world.h"
#include "evo/picking.h"
#include "evo/presentation/brain_in_place.h"
#include "evo/presentation/creature_plate.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/session.h"
#include "evo/presentation/theme.h"
#include "evo/presentation/zoom_bar.h"
#include "evo/zoom_levels.h"
#include "hand_session.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/storage.h"
#include "kinetra_lab/testing/scene_views.h"
#include "test_worlds.h"

#include <kinetra/runtime/bitmap_text.h>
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
#include <vector>

namespace {
namespace ui = kinetra::ui;
using kinetra::Vec2;

constexpr std::array narrow_windows{Vec2{360, 800}, Vec2{390, 844}};
constexpr std::array wide_windows{Vec2{844, 390}, Vec2{1280, 720}, Vec2{1280, 800}};
constexpr std::array<std::string_view, evo::zoom_levels.size()> level_cards{
    "evo.zoom.world", "evo.zoom.region", "evo.zoom.camp", "evo.zoom.creature"};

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
    void hold(Vec2 at, bool touch) {
        if (touch)
            input.touch_down(1, at);
        else
            input.move_to(at).press_button(kinetra::MouseButton::left);
        frames(1);
    }
    void move(Vec2 at, bool touch) {
        if (touch)
            input.touch_move(1, at);
        else
            input.move_to(at);
    }
    void let_go(bool touch) {
        if (touch)
            input.touch_up(1);
        else
            input.release_button(kinetra::MouseButton::left);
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

TEST_CASE("a press on a level that lasts several frames glides there, by mouse and by finger (#1881)") {
    for (const bool touch : {false, true}) {
        CAPTURE(touch);
        Play play(evo::testing::one_line());
        if (touch) {
            play.press(play.camera.viewport / 2 + Vec2{0, 40}, true);
            play.frames(1);
            play.application().clear_selection();
        }
        for (const std::size_t level : {0u, 1u, 2u, 3u}) {
            CAPTURE(level);
            play.camera.pixels_per_unit = level == 0 ? 20.f : evo::creatures_gone_zoom - 1;
            play.frames(1);
            REQUIRE(play.level() != evo::zoom_levels[level]);
            const auto cell = play.rect(level_cards[level]);
            REQUIRE(cell);
            const auto scattered = play.application().world().tally().scattered;
            play.hold(cell->center(), touch);
            play.frames(4);
            play.let_go(touch);
            play.glide();
            CHECK(play.level() == evo::zoom_levels[level]);
            CHECK(play.application().world().tally().scattered == scattered);
        }
    }
}

TEST_CASE("a press on the bar that is dragged off it does not drag the ground (#1881)") {
    for (const bool touch : {false, true}) {
        CAPTURE(touch);
        Play play(evo::testing::one_line());
        if (touch) {
            play.press(play.camera.viewport / 2 + Vec2{0, 40}, true);
            play.frames(1);
            play.application().clear_selection();
        }
        const auto bar = play.rect("evo.zoom.bar");
        REQUIRE(bar);
        const auto place = play.camera.position;
        const auto scattered = play.application().world().tally().scattered;
        const Vec2 edge = bar->corner + Vec2{2, 2};
        play.hold(edge, touch);
        for (const float away : {40.f, 120.f, 200.f}) {
            play.move(edge - Vec2{away, 0}, touch);
            play.frames(1);
        }
        play.let_go(touch);
        play.frames(2);
        CHECK(play.camera.position == place);
        CHECK(play.application().world().tally().scattered == scattered);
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

TEST_CASE("at WORLD a migration has its card, a click on it picks nothing, and at REGION it is gone (#630)") {
    Play play(evo::stored_open_world());
    auto &application = play.application();
    application.time().set_paused(false);
    const auto whole = [&]() -> const evo::Migration * {
        for (const auto &migration : application.migrations().shown())
            if (evo::Migrations::strength(migration, application.world().seconds()) == 1)
                return &migration;
        return nullptr;
    };
    for (int step = 0; step < 300 && !whole(); ++step)
        application.advance(0.25, {}, play.camera);
    application.time().set_paused(true);
    REQUIRE(whole());
    const auto middle = (whole()->from + whole()->to) / 2;
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(view_name);
        play.memory->view = view;
        play.press(play.rect("evo.zoom.world").value().center(), false);
        play.glide();
        REQUIRE(play.level() == evo::ZoomLevel::world);
        CHECK(play.shows("evo.zoom.migration"));
        CHECK(play.explained());
        const auto at = kinetra::SceneCamera{play.camera, view}.screen(kinetra::at_height(middle, 0));
        REQUIRE(at);
        play.press(*at, false);
        CHECK_FALSE(application.selected());
        play.press(play.rect("evo.zoom.region").value().center(), false);
        play.glide();
        REQUIRE(play.level() == evo::ZoomLevel::region);
        CHECK_FALSE(play.shows("evo.zoom.migration"));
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

namespace {
constexpr std::array hand_screens{std::pair{Vec2{1280, 800}, false}, std::pair{Vec2{390, 844}, true}};

void set_hands(Play &play, bool touch, Vec2 camera) {
    if (touch)
        evo::testing::wake_touch(*play.session, play.input, play.camera, play.camera.viewport / 2);
    play.application().clear_selection();
    play.camera.position = camera;
    play.camera.pixels_per_unit = 30;
    play.frames(2);
}

int charges(const evo::Application &application) {
    int left = 0;
    for (const auto tool : evo::hand_tools)
        left += application.charges().left(tool);
    return left;
}
}

TEST_CASE("a press on the bar of levels opens no hand's menu, by either button of the mouse, by a tap and by "
          "a finger that rests on it (#694, #630)") {
    for (const auto &[viewport, touch] : hand_screens) {
        CAPTURE(touch);
        Play play(evo::stored_open_world(), viewport);
        set_hands(play, touch, play.camera.position);
        for (const auto card : level_cards) {
            CAPTURE(card);
            const auto cell = play.rect(card);
            REQUIRE(cell);
            evo::testing::open_hand(*play.session, play.input, play.camera, cell->center());
            CHECK_FALSE(evo::testing::hand_open(*play.session));
            play.press(play.rect(card).value().center(), touch);
            CHECK(play.application().gliding());
            CHECK_FALSE(evo::testing::hand_open(*play.session));
            play.glide();
            CHECK_FALSE(evo::testing::hand_open(*play.session));
        }
        const auto bar = play.rect("evo.zoom.bar");
        REQUIRE(bar);
        play.press(bar->corner + Vec2{1, 1}, touch);
        CHECK_FALSE(evo::testing::hand_open(*play.session));
        CHECK(charges(play.application()) ==
              static_cast<int>(evo::hand_tools.size()) * evo::HandCharges::full);
    }
}

TEST_CASE(
    "with the hand's menu open a press on the bar of levels glides, closes no menu and uses no tool, by "
    "mouse and by finger (#694, #630)") {
    for (const auto &[viewport, touch] : hand_screens) {
        CAPTURE(touch);
        Play play(evo::stored_open_world(), viewport);
        const auto stands = play.application().world().camps().front().center;
        for (std::size_t level = 0; level < level_cards.size(); ++level) {
            CAPTURE(level);
            set_hands(play, touch, stands);
            evo::testing::open_hand(*play.session, play.input, play.camera, viewport * 0.4f);
            const auto menu = play.rect("evo.hand.menu"), cell = play.rect(level_cards[level]);
            REQUIRE(menu);
            REQUIRE(cell);
            REQUIRE_FALSE(menu->contains(cell->center()));
            play.press(cell->center(), touch);
            CHECK(play.application().gliding());
            CHECK(play.rect("evo.hand.menu") == menu);
            const auto edge = play.rect("evo.zoom.bar").value().corner + Vec2{1, 1};
            play.press(edge, touch);
            CHECK(play.rect("evo.hand.menu") == menu);
            CHECK(play.application().touched().empty());
            CHECK(charges(play.application()) ==
                  static_cast<int>(evo::hand_tools.size()) * evo::HandCharges::full);
            play.glide();
            evo::testing::close_hand(*play.session, play.input, play.camera);
        }
    }
}

TEST_CASE("a held press on the bar counts once, so letting go calls the view back to no level (#1881)") {
    for (const auto viewport : {narrow_windows.front(), wide_windows.back()}) {
        CAPTURE(viewport.x);
        Play play(evo::testing::one_line(), viewport);
        for (const auto card : level_cards) {
            CAPTURE(card);
            const auto cell = play.rect(card);
            REQUIRE(cell);
            play.hold(cell->center(), false);
            play.glide();
            REQUIRE_FALSE(play.application().gliding());
            play.camera.pixels_per_unit = card == level_cards.front() ? 20.f : evo::creatures_gone_zoom - 1;
            play.frames(3);
            const float elsewhere = play.camera.pixels_per_unit;
            const auto left = play.level();
            REQUIRE(card != level_cards[static_cast<std::size_t>(left)]);
            play.let_go(false);
            play.frames(2);
            CHECK_FALSE(play.application().gliding());
            CHECK(play.camera.pixels_per_unit == elsewhere);
        }
    }
}

TEST_CASE("a press that begins on one level and is let go on another glides to the first (#1881)") {
    Play play(evo::testing::one_line());
    const auto world = play.rect("evo.zoom.world"), creature = play.rect("evo.zoom.creature");
    REQUIRE(world);
    REQUIRE(creature);
    play.hold(world->center(), false);
    play.move(creature->center(), false);
    play.frames(2);
    play.let_go(false);
    play.glide();
    CHECK(play.level() == evo::ZoomLevel::world);
}

TEST_CASE("the ground dragged until the pointer lies on the bar changes no level, by mouse and by finger "
          "(#1881)") {
    for (const bool touch : {false, true}) {
        CAPTURE(touch);
        Play play(evo::testing::one_line());
        if (touch) {
            play.press(play.camera.viewport / 2 + Vec2{0, 40}, true);
            play.frames(1);
            play.application().clear_selection();
        }
        const auto cell = play.rect("evo.zoom.world");
        REQUIRE(cell);
        const float zoom = play.camera.pixels_per_unit;
        const auto place = play.camera.position;
        play.hold(cell->center() - Vec2{200, 0}, touch);
        for (const float away : {120.f, 40.f, 0.f}) {
            play.move(cell->center() - Vec2{away, 0}, touch);
            play.frames(1);
            CHECK_FALSE(play.application().gliding());
        }
        CHECK(play.camera.position != place);
        play.let_go(touch);
        play.frames(2);
        CHECK_FALSE(play.application().gliding());
        CHECK(play.camera.pixels_per_unit == zoom);
    }
}

TEST_CASE("a held press on a level ends CINEMA and glides there (#1881)") {
    Play play(evo::stored_open_world());
    auto &application = play.application();
    application.time().set_paused(false);
    application.set_documentary(true);
    play.frames(5);
    REQUIRE(application.documentary());
    const auto cell = play.rect("evo.zoom.world");
    REQUIRE(cell);
    play.hold(cell->center(), false);
    play.frames(4);
    play.let_go(false);
    CHECK_FALSE(application.documentary());
    application.time().set_paused(true);
    play.glide();
    CHECK(play.level() == evo::ZoomLevel::world);
}

TEST_CASE(
    "with the hand's menu open a held press on the bar glides, closes no menu and uses no tool (#1881)") {
    Play play(evo::stored_open_world());
    set_hands(play, false, play.application().world().camps().front().center);
    evo::testing::open_hand(*play.session, play.input, play.camera, play.camera.viewport * 0.4f);
    const auto menu = play.rect("evo.hand.menu"), cell = play.rect("evo.zoom.world");
    REQUIRE(menu);
    REQUIRE(cell);
    play.hold(cell->center(), false);
    play.frames(4);
    play.let_go(false);
    CHECK(play.application().gliding());
    CHECK(evo::testing::hand_open(*play.session));
    CHECK(play.application().touched().empty());
    CHECK(charges(play.application()) == static_cast<int>(evo::hand_tools.size()) * evo::HandCharges::full);
}

TEST_CASE("the hand's menu opened beside the bar of levels does not cover it, in PLAY and LAB, on a desktop "
          "and on a phone (#694, #630)") {
    for (const auto &[viewport, touch] : hand_screens) {
        CAPTURE(touch);
        Play play(evo::stored_open_world(), viewport);
        const auto stands = play.application().world().camps().front().center;
        for (const bool lab : {false, true}) {
            CAPTURE(lab);
            play.application().set_view(lab ? evo::View::lab : evo::View::play);
            play.application().rules_open = false;
            set_hands(play, touch, stands);
            const auto bar = play.rect("evo.zoom.bar");
            REQUIRE(bar);
            const std::array places{Vec2{bar->left() - 8, bar->center().y}, Vec2{bar->left() - 8, bar->top()},
                                    Vec2{bar->left() - 90, bar->bottom()},
                                    Vec2{bar->center().x, bar->top() - 8}};
            int opened = 0;
            for (const auto place : places) {
                CAPTURE(place.x);
                CAPTURE(place.y);
                evo::testing::open_hand(*play.session, play.input, play.camera, place);
                const auto menu = play.rect("evo.hand.menu");
                if (!menu)
                    continue;
                ++opened;
                CHECK_FALSE(overlap(*menu, play.rect("evo.zoom.bar").value()));
                evo::testing::close_hand(*play.session, play.input, play.camera);
            }
            CHECK(opened >= 3);
        }
    }
}

TEST_CASE(
    "while the view zooms out and in the hand's menu holds still, and it closes once its place leaves the "
    "window (#694, #630)") {
    for (const auto &[viewport, touch] : hand_screens) {
        CAPTURE(touch);
        Play play(evo::stored_open_world(), viewport);
        set_hands(play, touch, play.application().world().camps().front().center);
        const Vec2 at = viewport * 0.4f;
        const auto place = play.camera.screen_to_world(at);
        evo::testing::open_hand(*play.session, play.input, play.camera, at);
        const auto menu = play.rect("evo.hand.menu");
        REQUIRE(menu);
        const auto zoom = [&](int step, bool closer) {
            if (!touch) {
                play.input.scroll(closer ? 6.f : -6.f);
                play.frames(1);
                return;
            }
            const Vec2 middle{viewport.x / 2, viewport.y * 0.2f}, narrow{30, 0}, wide{150, 0};
            const std::int64_t first = 100 + 2 * step, second = first + 1;
            const auto from = closer ? narrow : wide, to = closer ? wide : narrow;
            play.input.touch_down(first, middle - from).touch_down(second, middle + from);
            play.frames(1);
            for (const float share : {0.5f, 1.f}) {
                const auto reach = kinetra::lerp(from, to, share);
                play.input.touch_move(first, middle - reach).touch_move(second, middle + reach);
                play.frames(1);
            }
            play.input.touch_up(first).touch_up(second);
            play.frames(1);
        };
        play.input.move_to(at);
        int step = 0;
        for (; step < 20 && play.camera.pixels_per_unit > evo::creatures_gone_zoom; ++step) {
            zoom(step, false);
            CHECK(play.rect("evo.hand.menu") == menu);
        }
        CHECK(play.camera.pixels_per_unit <= evo::creatures_gone_zoom);
        const auto in_window = [&] {
            return ui::Rect{{}, viewport}.contains(play.camera.world_to_screen(place));
        };
        for (const int most = step + 6; step < most && in_window(); ++step) {
            CHECK(play.rect("evo.hand.menu") == menu);
            zoom(step, true);
        }
        CHECK(play.camera.pixels_per_unit > evo::creatures_gone_zoom);
        CHECK(play.shows("evo.hand.menu") == in_window());
        play.camera.position.x += play.camera.world_length(2 * viewport.x);
        play.frames(1);
        CHECK_FALSE(play.shows("evo.hand.menu"));
    }
}

TEST_CASE(
    "on a low phone in LAB, where a creature's panel leaves no room for both, the bar of levels gives way "
    "to the hand's menu and comes back when it closes (#694, #630)") {
    Play play(evo::stored_open_world(), {932, 430});
    play.application().set_view(evo::View::lab);
    play.application().rules_open = play.application().map_folded = false;
    const Vec2 place{700, 80};
    const auto stands = play.application().world().camps().front().center;
    set_hands(play, true, stands);
    play.application().follow(play.application().world().creatures()[0].id);
    play.frames(2);
    REQUIRE(play.shows("evo.lab.panel"));
    const auto bar = play.rect("evo.zoom.bar");
    REQUIRE(bar);
    evo::testing::open_hand(*play.session, play.input, play.camera, place);
    const auto menu = play.rect("evo.hand.menu");
    REQUIRE(menu);
    CHECK(overlap(*menu, *bar));
    CHECK_FALSE(play.shows("evo.zoom.bar"));
    const Vec2 below{bar->center().x, menu->bottom() + 8};
    REQUIRE(bar->contains(below));
    const float zoom = play.camera.pixels_per_unit;
    evo::testing::hold(*play.session, play.input, play.camera, 73, below);
    CHECK_MESSAGE(play.shows("evo.hand.menu"), "the land is free where the bar gave way");
    CHECK(play.rect("evo.hand.menu") != menu);
    play.press(below, true);
    CHECK_FALSE(play.shows("evo.hand.menu"));
    evo::testing::open_hand(*play.session, play.input, play.camera, place);
    REQUIRE(play.rect("evo.hand.menu") == menu);
    play.press(below, true);
    CHECK_MESSAGE(play.camera.pixels_per_unit == zoom, "no level hides there");
    evo::testing::open_hand(*play.session, play.input, play.camera, place);
    play.press(place, true);
    CHECK_FALSE(play.shows("evo.hand.menu"));
    CHECK(play.rect("evo.zoom.bar") == bar);
}

TEST_CASE(
    "in LAB the menu of a clicked creature opens beside its panel with who is who, and a press on such a "
    "row, on a name or beside it, closes no menu and falls through to nothing (#694, #638)") {
    const auto friends = evo::testing::family_and_friends(true, 12, true);
    for (const auto viewport : {Vec2{390, 844}, Vec2{844, 390}, Vec2{1280, 720}, Vec2{1280, 800}}) {
        const bool touch = viewport.x < 1000;
        CAPTURE(viewport.x);
        Play play(friends, viewport);
        auto &application = play.application();
        application.set_view(evo::View::lab);
        application.lab_tab = evo::LabTab::goal;
        application.rules_open = false;
        const auto &clicked = application.world().creatures()[0];
        set_hands(play, touch, clicked.position);
        play.press(play.camera.world_to_screen(clicked.position), touch);
        play.frames(2);
        REQUIRE(application.selected());
        const auto chosen = application.selected()->id;
        CHECK(chosen == clicked.id);
        const auto panel = play.rect("evo.lab.panel"), menu = play.rect("evo.hand.menu");
        REQUIRE(panel);
        REQUIRE(menu);
        CHECK_FALSE(overlap(*menu, *panel));
        int names = 0;
        for (const auto card : {"evo.lab.knows", "evo.lab.children", "evo.lab.parents", "evo.lab.partner"}) {
            CAPTURE(card);
            const auto row = play.rect(card);
            REQUIRE(row);
            play.press({row->right() - 1, row->center().y}, touch);
            CHECK(application.selected());
            CHECK(play.rect("evo.hand.menu") == menu);
            const auto before = application.selected()->id;
            play.press({row->left() + 70, row->center().y}, touch);
            REQUIRE(application.selected());
            names += application.selected()->id != before;
            CHECK(play.rect("evo.hand.menu") == menu);
            application.follow(chosen);
            play.frames(2);
        }
        CHECK(names >= 1);
        CHECK(application.touched().empty());
        CHECK(charges(application) == static_cast<int>(evo::hand_tools.size()) * evo::HandCharges::full);
    }
}

TEST_CASE(
    "at REGION a click on a dot picks its creature and the dot has its card, in every view, on a desktop "
    "and on a phone (#630)") {
    for (const auto viewport : {Vec2{390, 844}, Vec2{1280, 800}})
        for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
            CAPTURE(viewport.x);
            CAPTURE(view_name);
            Play play(evo::stored_open_world(), viewport, view);
            play.press(play.rect("evo.zoom.region").value().center(), false);
            play.glide();
            REQUIRE(play.level() == evo::ZoomLevel::region);
            CHECK(play.explained());
            for (const auto card : {"evo.object.trail", "evo.object.call", "evo.object.spark",
                                    "evo.object.load", "evo.object.carried", "evo.zoom.territory"}) {
                CAPTURE(card);
                CHECK_FALSE(play.shows(card));
            }
            auto &application = play.application();
            const kinetra::SceneCamera eye{play.camera, view};
            const auto &creatures = application.world().creatures();
            const auto dot = [&](const evo::Creature &creature) {
                return eye.screen(evo::dot_place(application, creature));
            };
            int picked = 0;
            for (const auto &creature : creatures) {
                const auto at = dot(creature);
                if (!at || !ui::Rect{{}, viewport}.contains(*at) || picked == 4)
                    continue;
                const bool covered =
                    std::ranges::any_of(play.session->explained().entries(), [&](const auto &entry) {
                        return !entry.world && entry.rect.contains(*at);
                    });
                const bool alone = std::ranges::none_of(creatures, [&](const evo::Creature &other) {
                    const auto beside = dot(other);
                    return other.id != creature.id && beside &&
                           kinetra::distance(*beside, *at) < 4 * evo::dot_pixels;
                });
                if (!alone || covered)
                    continue;
                ++picked;
                const Vec2 edge{0.7f * evo::dot_pixels, 0};
                CHECK(evo::dot_at(application, eye, *at + edge) == creature.id);
                CHECK_FALSE(evo::dot_at(application, eye, *at + edge * 3));
                evo::TerrainLook look;
                CHECK(evo::creature_at(application, look, eye, *at) == creature.id);
                const auto *top = ui::explained_at(play.session->explained(), *at, eye);
                REQUIRE(top);
                CHECK(top->card ==
                      (creature.role == evo::Role::hunter ? "evo.object.hunter" : "evo.object.grazer"));
            }
            CHECK(picked == 4);
        }
}

TEST_CASE("a click or a tap on each level lights that level on the bar, CREATURE and REGION among them, and "
          "CREATURE follows one (#630)") {
    for (const auto &[viewport, touch] : hand_screens) {
        CAPTURE(touch);
        Play play(evo::stored_open_world(), viewport);
        play.application().calm = true;
        set_hands(play, touch, play.application().world().camps().front().center);
        for (std::size_t level = evo::zoom_levels.size(); level-- > 0;) {
            CAPTURE(level_cards[level]);
            const auto cell = play.rect(level_cards[level]);
            REQUIRE(cell);
            play.press(cell->center(), touch);
            play.glide();
            CHECK(play.level() == evo::zoom_levels[level]);
            CHECK(play.application().camera_locked() ==
                  (evo::zoom_levels[level] == evo::ZoomLevel::creature));
        }
    }
}

TEST_CASE("over a camp a dot is the hand's target as far as it is drawn, beside it the camp is, and of two "
          "dots the nearer one (#630)") {
    const auto stored = evo::stored_open_world();
    const auto camp = stored.camps().front().center;
    const auto &all = stored.creatures();
    const auto grazer = static_cast<std::size_t>(
        std::ranges::find(all, evo::Role::grazer, &evo::Creature::role) - all.begin());
    const std::size_t other = grazer + 1;
    const auto moved =
        evo::testing::with_creature_words(stored, [&](std::size_t index, std::vector<std::string> &words) {
            const Vec2 beside = index == other ? Vec2{0.8f, 0} : Vec2{60, static_cast<float>(index)};
            const Vec2 place = index == grazer ? camp : camp + beside;
            words[15] = evo::testing::stores::hex(place.x);
            words[16] = evo::testing::stores::hex(place.y);
        });
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(view_name);
        Play play(evo::World{moved}, {1280, 800}, view);
        auto &application = play.application();
        play.camera.position = camp;
        play.camera.pixels_per_unit = evo::region_zoom;
        play.frames(1);
        const kinetra::SceneCamera eye{play.camera, view};
        const auto &creatures = application.world().creatures();
        const auto dot = eye.screen(evo::dot_place(application, creatures[grazer]));
        const auto beside = eye.screen(evo::dot_place(application, creatures[other]));
        REQUIRE(dot);
        REQUIRE(beside);
        evo::TerrainLook look;
        const auto target = [&](Vec2 pixel) {
            return evo::thing_at(application, look, eye, pixel, std::nullopt);
        };
        const Vec2 along = kinetra::normalized(*beside - *dot);
        const auto edge = target(*dot - along * 3.3f);
        CHECK(edge.target == evo::HandTarget::creature);
        CHECK(edge.creature == creatures[grazer].id);
        CHECK(target(*dot - along * 5.5f).target == evo::HandTarget::camp);
        const float apart = kinetra::distance(*beside, *dot);
        REQUIRE(apart > 3);
        REQUIRE(apart < 2 * evo::dot_pixels);
        CHECK(target(*dot + along * (0.4f * apart)).creature == creatures[grazer].id);
        CHECK(target(*dot + along * (0.6f * apart)).creature == creatures[other].id);
    }
}

TEST_CASE("at REGION a creature larger than its dot is hit by the dot alone, so beside it the hand finds the "
          "camp, and up close by its body (#630)") {
    const auto stored = evo::stored_open_world();
    const auto camp = stored.camps().front().center;
    const auto &all = stored.creatures();
    const auto large = static_cast<std::size_t>(
        std::ranges::find(all, evo::Role::grazer, &evo::Creature::role) - all.begin());
    const auto moved =
        evo::testing::with_creature_words(stored, [&](std::size_t index, std::vector<std::string> &words) {
            const Vec2 place = index == large ? camp : camp + Vec2{60, static_cast<float>(index)};
            words[15] = evo::testing::stores::hex(place.x);
            words[16] = evo::testing::stores::hex(place.y);
            if (index == large)
                words[25].replace(0, 8, evo::testing::stores::hex(2));
        });
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(view_name);
        Play play(evo::World{moved}, {1280, 800}, view);
        auto &application = play.application();
        const auto &creature = application.world().creatures()[large];
        REQUIRE(creature.body.size == 2);
        play.camera.position = camp;
        const auto beside = [&](float zoom, float pixels) {
            play.camera.pixels_per_unit = zoom;
            play.frames(1);
            const kinetra::SceneCamera eye{play.camera, view};
            const auto middle = eye.screen(evo::dot_place(application, creature));
            REQUIRE(middle);
            const Vec2 pixel = *middle + Vec2{pixels, 0};
            REQUIRE(evo::on_body(application, eye, pixel, creature));
            evo::TerrainLook look;
            return evo::thing_at(application, look, eye, pixel, std::nullopt);
        };
        CHECK(beside(evo::region_zoom, 3.3f).creature == creature.id);
        CHECK(beside(evo::region_zoom, 5).target == evo::HandTarget::camp);
        const auto close = beside(20, 14);
        CHECK(close.target == evo::HandTarget::creature);
        CHECK(close.creature == creature.id);
    }
}

TEST_CASE(
    "what fades with the body has a card from a quarter of the body's strength on, and none while it is "
    "fainter (#630)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(view_name);
        Play play(evo::stored_open_world(), {1280, 800}, view);
        auto &application = play.application();
        play.camera.position = application.world().camps().front().center;
        int faint = 0, clear = 0;
        for (float zoom = 6.05f; zoom < 12; zoom *= 1.04f) {
            CAPTURE(zoom);
            play.camera.pixels_per_unit = zoom;
            play.frames(1);
            const float body = evo::creature_shares(application.world(), zoom).body;
            CAPTURE(body);
            const bool carded = body >= evo::explained_share;
            ++(carded ? clear : faint);
            CHECK(play.shows("evo.object.spark") == carded);
        }
        CHECK(faint > 0);
        CHECK(clear > 0);
    }
}

TEST_CASE("from WORLD to REGION a click on a fire's light finds its camp, as wide as the light is drawn "
          "(#630)") {
    Play play(evo::stored_open_world());
    const auto &camps = play.application().world().camps();
    const auto camp = std::ranges::find_if(camps, [](const evo::Camp &one) { return one.fire; });
    REQUIRE(camp != camps.end());
    play.camera.position = camp->center;
    for (const float zoom : {2.5f, 3.5f, 4.5f, 5.5f, evo::region_zoom, 7.f}) {
        CAPTURE(zoom);
        play.camera.pixels_per_unit = zoom;
        play.frames(1);
        const auto found = [&](float pixels) {
            const auto middle = play.camera.world_to_screen(camp->center);
            return evo::camp_at(play.application(), kinetra::SceneCamera{play.camera, {}},
                                middle + Vec2{0, pixels});
        };
        CHECK(found(0) == &*camp);
        CHECK(found(0.95f * evo::fire_light_pixels) == &*camp);
        CHECK(found(1.1f * std::max(evo::fire_light_pixels,
                                    zoom * play.application().world().settings().camp_radius)) != &*camp);
    }
}

TEST_CASE(
    "a click or a tap on the edge of a dot chooses its creature and leaves the zoom at REGION, in every "
    "view (#630)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views)
        for (const auto &[viewport, touch] : hand_screens) {
            CAPTURE(view_name);
            CAPTURE(touch);
            const auto stored = evo::stored_open_world();
            const auto camp = stored.camps().front().center;
            Play play(evo::testing::with_creature_at(stored, 0, camp + Vec2{0, 1}), viewport, view);
            auto &application = play.application();
            set_hands(play, touch, camp);
            play.camera.pixels_per_unit = evo::region_zoom;
            play.frames(1);
            const auto &creature = application.world().creatures().front();
            const auto dot =
                kinetra::SceneCamera{play.camera, view}.screen(evo::dot_place(application, creature));
            REQUIRE(dot);
            REQUIRE_FALSE(application.selected());
            play.press(*dot + Vec2{0, -3.3f}, touch);
            REQUIRE(application.selected());
            CHECK(application.selected()->id == creature.id);
            CHECK(play.camera.pixels_per_unit == evo::region_zoom);
            CHECK(play.level() == evo::ZoomLevel::region);
        }
}

namespace {
constexpr std::string_view brain_card = "evo.zoom.brain";

std::optional<evo::BrainInPlace> shown_brain(Play &play) {
    return evo::brain_in_place(play.application(), kinetra::SceneCamera{play.camera, play.memory->view});
}

std::string_view card_on_screen(const Play &play, Vec2 pixel) {
    const auto *top = ui::explained_at(play.session->explained(), pixel, play.camera);
    return top ? std::string_view{top->card} : std::string_view{};
}

void go_to(Play &play, evo::ZoomLevel level) {
    evo::Commands commands;
    commands.level = level;
    play.application().calm = true;
    play.application().advance(0, commands, play.camera);
    play.frames(2);
    REQUIRE(play.level() == level);
}
}

TEST_CASE("at CREATURE the followed creature's brain lies on its own body, each neuron with its card, on a "
          "desktop and on a phone (#630)") {
    constexpr std::array<std::string_view, evo::sense_groups.size()> senses{
        "evo.brain.goal",  "evo.brain.speed",   "evo.brain.hunger", "evo.brain.neighbors",
        "evo.brain.rocks", "evo.brain.hunters", "evo.brain.hear"};
    constexpr std::array<std::string_view, evo::output_count> actions{"evo.brain.forward", "evo.brain.left",
                                                                      "evo.brain.call"};
    for (const auto &[viewport, touch] : hand_screens)
        for (const auto view : {evo::View::play, evo::View::lab}) {
            CAPTURE(touch);
            CAPTURE(int(view));
            Play play(evo::stored_open_world(), viewport);
            auto &application = play.application();
            application.set_view(view);
            application.rules_open = false;
            set_hands(play, touch, application.world().camps().front().center);
            const auto &chosen = application.world().creatures()[3];
            application.follow(chosen.id);
            go_to(play, evo::ZoomLevel::camp);
            CHECK_FALSE(shown_brain(play));
            CHECK_FALSE(play.shows(brain_card));
            go_to(play, evo::ZoomLevel::creature);
            const auto shown = shown_brain(play);
            REQUIRE(shown);
            CHECK(shown->place.creature->id == chosen.id);
            CHECK(shown->place.share == 1);
            const auto shape = evo::creature_shape(application, chosen);
            CHECK(kinetra::distance(shown->place.body,
                                    play.camera.world_to_screen(shape.spine[shape.spine.size() / 2])) < 1);
            const auto on_body = [&](Vec2 pixel, std::string_view card) {
                CAPTURE(card);
                CHECK(kinetra::distance(pixel, shown->place.center) < 0.9f * shown->place.radius);
                CHECK(card_on_screen(play, pixel) == card);
            };
            for (std::size_t group = 0; group < senses.size(); ++group)
                on_body(shown->graph.inputs[group], senses[group]);
            for (const auto unit : shown->graph.hidden)
                on_body(unit, "evo.brain.hidden");
            for (std::size_t action = 0; action < actions.size(); ++action)
                on_body(shown->graph.outputs[action], actions[action]);
            on_body((shown->graph.inputs[3] + shown->graph.hidden[5]) / 2, brain_card);
            CHECK(kinetra::distance(shown->place.center,
                                    play.camera.world_to_screen(application.drawn(chosen).position)) < 1);
            CHECK(play.card_at(application.drawn(chosen).position) == "evo.object.grazer");
            CHECK(play.explained());
        }
}

TEST_CASE("with nobody chosen the nearest creature shows its brain, a hunter too, in a bounded habitat as "
          "well (#630)") {
    const std::vector<evo::Founder> founders{{evo::testing::steady(0, 0), 0},
                                             {evo::testing::chaser(), 0, evo::Role::hunter}};
    Play play(evo::World{evo::testing::bare(1, 1), 3, founders});
    REQUIRE_FALSE(play.application().world().open_terrain());
    for (const auto &creature : play.application().world().creatures()) {
        CAPTURE(int(creature.role));
        play.application().clear_selection();
        play.camera.position = creature.position;
        play.camera.pixels_per_unit = evo::rays_whole_zoom;
        play.frames(1);
        const auto shown = shown_brain(play);
        REQUIRE(shown);
        CHECK(shown->place.creature->id == creature.id);
        CHECK(play.shows(brain_card));
    }
}

TEST_CASE("in debug mode the brain on the body gives way to the marks of ENERGY and of velocity (#630)") {
    Play play(evo::stored_open_world());
    auto &application = play.application();
    application.follow(application.world().creatures().front().id);
    go_to(play, evo::ZoomLevel::creature);
    application.overlays.energy = application.layers.velocity = true;
    play.frames(1);
    CHECK_MESSAGE(play.shows(brain_card), "outside debug mode no mark lies on the body");
    application.debug = true;
    for (const auto &[energy, velocity] :
         {std::pair{true, false}, std::pair{false, true}, std::pair{false, false}}) {
        CAPTURE(energy);
        CAPTURE(velocity);
        application.overlays.energy = energy;
        application.layers.velocity = velocity;
        play.frames(1);
        CHECK(play.shows(brain_card) == (!energy && !velocity));
    }
}

TEST_CASE("the name of a chosen creature stands above its brain, and where it stood while there is none "
          "(#630)") {
    for (const auto &[viewport, touch] : hand_screens) {
        CAPTURE(touch);
        Play play(evo::stored_open_world(), viewport);
        auto &application = play.application();
        const auto &chosen = application.world().creatures().front();
        application.follow(chosen.id);
        application.rename_selected("Otto");
        go_to(play, evo::ZoomLevel::creature);
        const auto shown = shown_brain(play);
        const auto above = play.rect("evo.object.name");
        REQUIRE(shown);
        REQUIRE(above);
        CHECK(above->bottom() <= shown->place.center.y - shown->place.radius);
        CHECK(above->center().x == doctest::Approx(shown->place.center.x).epsilon(0.01));
        play.camera.pixels_per_unit = evo::rays_gone_zoom;
        play.frames(1);
        const auto before = play.rect("evo.object.name");
        REQUIRE(before);
        const auto body = play.camera.world_to_screen(chosen.position);
        CHECK(kinetra::distance(before->corner, body + Vec2{8, -20}) < 1);
    }
}

namespace {
void stand_at(Play &play, const evo::Creature &creature, float zoom) {
    play.camera.position = play.application().drawn(creature).position;
    play.camera.pixels_per_unit = zoom;
    play.frames(1);
}

void expect_words_beside_the_brain(kinetra::SceneView view) {
    for (const auto viewport : {Vec2{1280, 800}, Vec2{390, 844}}) {
        CAPTURE(viewport.x);
        Play play(evo::stored_open_world(), viewport, view);
        auto &application = play.application();
        int words = 0, over_the_brain = 0;
        for (const auto &creature : application.world().creatures()) {
            application.follow(creature.id);
            stand_at(play, creature, evo::creature_zoom(application.world().settings(), creature, viewport));
            REQUIRE(shown_brain(play));
            const auto entries = play.session->explained().entries();
            for (const auto &word : entries) {
                if (word.world || word.card != "evo.zoom.rays")
                    continue;
                ++words;
                over_the_brain += std::ranges::any_of(entries, [&](const auto &neuron) {
                    return !neuron.world && neuron.card.starts_with("evo.brain.") &&
                           overlap(word.rect, neuron.rect);
                });
            }
        }
        CHECK(words > 0);
        CHECK(over_the_brain == 0);
    }
}
}

TEST_CASE("the words of the lines of the senses cover no neuron and no word of the brain, from above "
          "(#630)") {
    expect_words_beside_the_brain({});
}

TEST_CASE("the words of the lines of the senses cover no neuron and no word of the brain, in 2.5D (#630)") {
    expect_words_beside_the_brain(kinetra::angled_view);
}

TEST_CASE("the words of the lines of the senses cover no neuron and no word of the brain, in 3D (#630)") {
    expect_words_beside_the_brain(kinetra::perspective_view);
}

TEST_CASE(
    "the brain stands upright on every body, whichever way it faces: senses left from GOAL down to HEAR, "
    "actions right from FWD down to CALL, in every view (#630)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(view_name);
        Play play(evo::stored_open_world(), {1280, 800}, view);
        auto &application = play.application();
        float most_left = 1, most_right = -1;
        for (const auto &creature : application.world().creatures()) {
            CAPTURE(creature.id);
            application.follow(creature.id);
            stand_at(play, creature, evo::rays_whole_zoom);
            const auto facing = application.drawn(creature).facing;
            most_left = std::min(most_left, facing.x);
            most_right = std::max(most_right, facing.x);
            const auto shown = shown_brain(play);
            if (!shown)
                continue;
            const auto &[place, graph, brain] = *shown;
            const auto downwards = [&](const auto &nodes) {
                return std::ranges::is_sorted(nodes, std::ranges::less_equal{}, &Vec2::y) &&
                       std::ranges::all_of(nodes, [&](Vec2 node) { return node.x == nodes[0].x; });
            };
            CHECK(downwards(graph.inputs));
            CHECK(downwards(graph.hidden));
            CHECK(downwards(graph.outputs));
            CHECK(graph.inputs[0].x < graph.hidden[0].x);
            CHECK(graph.hidden[0].x < graph.outputs[0].x);
        }
        CHECK(most_left < -0.9f);
        CHECK(most_right > 0.9f);
    }
}

TEST_CASE("every neuron of the brain lies on the body itself, and none on the eye at its rim, in every view "
          "(#630)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(view_name);
        Play play(evo::stored_open_world(), {1280, 800}, view);
        auto &application = play.application();
        int neurons = 0, beside_the_body = 0, on_the_eye = 0;
        for (const auto &creature : application.world().creatures()) {
            application.follow(creature.id);
            stand_at(play, creature, evo::rays_whole_zoom);
            const auto shown = shown_brain(play);
            if (!shown)
                continue;
            const auto look = [&](const auto &nodes) {
                for (const auto node : nodes) {
                    ++neurons;
                    beside_the_body += !evo::on_body(
                        application, kinetra::SceneCamera{play.camera, play.memory->view}, node, creature);
                    on_the_eye += kinetra::distance(node, shown->place.front) < 0.1f * shown->place.radius;
                }
            };
            look(shown->graph.inputs);
            look(shown->graph.hidden);
            look(shown->graph.outputs);
        }
        CHECK(neurons > 0);
        CHECK(beside_the_body == 0);
        CHECK(on_the_eye == 0);
    }
}

namespace {
evo::World laden(bool stones) {
    return evo::testing::with_creature_words(
        evo::stored_open_world(), [&](std::size_t, std::vector<std::string> &words) {
            words[10] = stones ? "0" : "1";
            words[11] = stones ? "0" : "1";
            const auto held = std::find_if(words.begin() + 21, words.end(),
                                           [](const std::string &word) { return word.size() % 8 != 0; });
            REQUIRE(held != words.end());
            *held = std::to_string(int(stones ? evo::Materials::two_stones : evo::Materials::empty));
        });
}
}

TEST_CASE(
    "what a creature carries stays in sight beside its brain, and its name clear of both, in every view "
    "(#630)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views)
        for (const auto viewport : {Vec2{1280, 800}, Vec2{390, 844}})
            for (const bool stones : {false, true}) {
                CAPTURE(view_name);
                CAPTURE(viewport.x);
                CAPTURE(stones);
                Play play(laden(stones), viewport, view);
                auto &application = play.application();
                const auto &creature = application.world().creatures().front();
                application.follow(creature.id);
                application.rename_selected("Otto");
                go_to(play, evo::ZoomLevel::creature);
                const auto shown = shown_brain(play);
                REQUIRE(shown);
                REQUIRE(shown->place.carried);
                const auto &load = *shown->place.carried;
                CHECK(load.max.y < shown->place.body.y - shown->place.height);
                const auto *card =
                    ui::explained_at(play.session->explained(),
                                     Vec2{load.min.x + 0.25f * (load.max.x - load.min.x), load.center().y},
                                     kinetra::SceneCamera{play.camera, play.memory->view});
                REQUIRE(card);
                CHECK(card->card == (stones ? "evo.object.carried" : "evo.object.load"));
                const auto name = play.rect("evo.object.name");
                REQUIRE(name);
                CHECK_FALSE(overlap(*name, ui::Rect{load.min, load.max - load.min}));
                CHECK(name->bottom() < shown->place.body.y - shown->place.height);
            }
}

TEST_CASE("the spark of a creature that knows fire lies beside its brain, clear of every word and neuron, in "
          "every view (#630)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(view_name);
        Play play(evo::stored_open_world(), {1280, 800}, view);
        auto &application = play.application();
        int sparks = 0;
        for (const auto &creature : application.world().creatures()) {
            if ((creature.know_how & static_cast<std::uint8_t>(evo::Craft::fire)) == 0)
                continue;
            CAPTURE(creature.id);
            application.follow(creature.id);
            stand_at(play, creature, evo::rays_whole_zoom);
            const auto shown = shown_brain(play);
            if (!shown)
                continue;
            const kinetra::SceneCamera eye{play.camera, view};
            const auto parts = evo::belongings(creature, evo::creature_shape(application, creature),
                                               evo::CampLook::standing, shown->place.aside);
            const auto spark = std::ranges::find(parts, evo::PartKind::spark, &evo::CampPart::kind);
            REQUIRE(spark != parts.end());
            const auto at = eye.screen(kinetra::at_height(spark->center, spark->rise.top()));
            REQUIRE(at);
            ++sparks;
            for (const auto &entry : play.session->explained().entries())
                if (!entry.world && entry.card.starts_with("evo.brain."))
                    CHECK_FALSE(entry.rect.contains(*at));
        }
        CHECK(sparks > 0);
    }
}

TEST_CASE("the name of a creature and the words of its lines keep clear of its spark and its load, whichever "
          "way it faces, in every view (#630)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views)
        for (const bool stones : {false, true}) {
            CAPTURE(view_name);
            CAPTURE(stones);
            const Vec2 phone{390, 844};
            Play play(stones ? laden(true) : evo::stored_open_world(), phone, view);
            auto &application = play.application();
            int downwards = 0;
            for (const auto &creature : application.world().creatures()) {
                if ((creature.know_how & static_cast<std::uint8_t>(evo::Craft::fire)) == 0)
                    continue;
                CAPTURE(creature.id);
                application.follow(creature.id);
                application.rename_selected("Otto");
                stand_at(play, creature, evo::creature_zoom(application.world().settings(), creature, phone));
                const auto shown = shown_brain(play);
                if (!shown)
                    continue;
                REQUIRE(shown->place.spark);
                REQUIRE((shown->place.carried || !stones));
                downwards += application.drawn(creature).facing.y < -0.9f;
                for (const auto &box : {shown->place.spark, shown->place.carried})
                    for (const auto &entry : play.session->explained().entries())
                        if (box && !entry.world &&
                            (entry.card == "evo.object.name" || entry.card == "evo.zoom.rays"))
                            CHECK_FALSE(overlap(entry.rect, ui::Rect{box->min, box->max - box->min}));
            }
            CHECK(downwards > 0);
        }
}

TEST_CASE(
    "in its camp a press on the spark or the load of a creature takes the creature, where they are drawn, "
    "in every view (#630)") {
    const auto world = laden(true);
    const auto &creatures = world.creatures();
    const auto knows = std::ranges::find_if(creatures, [](const evo::Creature &one) {
        return (one.know_how & static_cast<std::uint8_t>(evo::Craft::fire)) != 0;
    });
    REQUIRE(knows != creatures.end());
    const auto place = world.camps().front().center + Vec2{0, -0.5f * world.settings().camp_radius};
    const auto index = static_cast<std::size_t>(knows - creatures.begin());
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(view_name);
        Play play(evo::testing::with_creature_at(world, index, place), {1280, 800}, view);
        auto &application = play.application();
        const auto &creature = application.world().creatures()[index];
        application.follow(creature.id);
        stand_at(play, creature, evo::rays_whole_zoom);
        const auto shown = shown_brain(play);
        REQUIRE(shown);
        REQUIRE(shown->place.spark);
        REQUIRE(shown->place.carried);
        const auto &load = *shown->place.carried;
        const kinetra::SceneCamera eye{play.camera, view};
        for (const auto pixel : {shown->place.spark->center(),
                                 Vec2{load.min.x + 0.25f * (load.max.x - load.min.x), load.center().y}}) {
            CAPTURE(pixel.y);
            evo::TerrainLook look;
            REQUIRE(evo::camp_at(application, eye, pixel));
            CHECK_FALSE(evo::on_body(application, eye, pixel, creature));
            const auto thing = evo::thing_at(application, look, eye, pixel);
            CHECK(thing.target == evo::HandTarget::creature);
            CHECK(thing.creature == creature.id);
        }
    }
}

TEST_CASE("the smoke of a kiln drifts before a brain and leaves it whole, in 2.5D and 3D (#630)") {
    auto world = evo::testing::industry();
    int before = 0;
    for (int phase = 0; phase < 6; ++phase) {
        CAPTURE(phase);
        evo::testing::run(world, 7);
        const auto parts = evo::camp_parts(world, evo::CampLook::standing);
        const evo::CampPart *highest = nullptr;
        for (const auto &part : parts)
            if (part.kind == evo::PartKind::smoke && !part.of_engine &&
                (!highest || part.rise.top() > highest->rise.top()))
                highest = &part;
        if (!highest)
            continue;
        for (const auto &[view_name, view] : kinetra_lab::testing::tilted_views) {
            CAPTURE(view_name);
            Play play(evo::testing::with_creature_at(world, 0, highest->center + Vec2{0, highest->rise.base}),
                      {1280, 800}, view);
            const auto &creature = play.application().world().creatures().front();
            play.application().follow(creature.id);
            stand_at(play, creature, evo::rays_whole_zoom);
            const auto shown = shown_brain(play);
            REQUIRE(shown);
            CHECK(shown->place.share == 1);
            const auto puff = kinetra::SceneCamera{play.camera, view}.screen(
                kinetra::at_height(highest->center, highest->rise.top()));
            before += puff && shown->place.box().overlaps({*puff, *puff});
        }
    }
    CHECK(before > 0);
}

TEST_CASE(
    "a creature behind a hut keeps its brain hidden with it in 2.5D and 3D, and one before the hut shows "
    "it (#630)") {
    const auto &world = evo::testing::industry();
    const auto parts = evo::camp_parts(world, evo::CampLook::standing);
    const auto hut = std::ranges::find(parts, evo::PartKind::hut, &evo::CampPart::kind);
    REQUIRE(hut != parts.end());
    const float radius = world.settings().creature_radius;
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views)
        for (const bool behind : {false, true}) {
            CAPTURE(view_name);
            CAPTURE(behind);
            const float away = hut->half_extents.y + 1.1f * radius;
            Play play(evo::testing::with_creature_at(world, 0, hut->center + Vec2{0, behind ? away : -away}),
                      {1280, 800}, view);
            const auto &creature = play.application().world().creatures().front();
            play.application().follow(creature.id);
            stand_at(play, creature, evo::rays_whole_zoom);
            const auto shown = shown_brain(play);
            CHECK(shown.has_value() == (!behind || view.mode == kinetra::ViewMode::flat));
            CHECK(play.shows("evo.zoom.brain") == shown.has_value());
        }
}

TEST_CASE("the words of the senses never overlap each other, at any size and in every view, and all of them "
          "are there up close (#630)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(view_name);
        Play play(evo::stored_open_world(), {844, 390}, view);
        const auto &creature = play.application().world().creatures().front();
        play.application().follow(creature.id);
        std::ptrdiff_t words = 0;
        for (float zoom = evo::rays_gone_zoom; zoom <= 2 * evo::rays_whole_zoom; zoom *= 1.1f) {
            CAPTURE(zoom);
            stand_at(play, creature, zoom);
            std::vector<ui::Rect> senses;
            for (const auto &entry : play.session->explained().entries())
                if (!entry.world && std::ranges::count(evo::sense_cards, entry.card) > 0)
                    senses.push_back(entry.rect);
            for (std::size_t next = 1; next < senses.size(); ++next)
                CHECK_FALSE(overlap(senses[next - 1], senses[next]));
            words = std::ranges::count_if(
                senses, [](const ui::Rect &sense) { return sense.size.x > 2 * sense.size.y; });
        }
        CHECK(words == std::ssize(evo::sense_cards));
    }
}

TEST_CASE("in 2.5D and 3D each neuron has its card too, and the middle of the brain keeps the creature's own "
          "(#630)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::tilted_views) {
        CAPTURE(view_name);
        for (const auto role : {evo::Role::grazer, evo::Role::hunter}) {
            CAPTURE(int(role));
            const bool hunts = role == evo::Role::hunter;
            Play play(evo::World{evo::testing::bare(hunts ? 0 : 1, hunts ? 1 : 0), 3,
                                 std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0, role}}},
                      {1280, 800}, view);
            REQUIRE(play.application().world().creatures().size() == 1);
            const auto &creature = play.application().world().creatures().front();
            stand_at(play, creature, 2 * evo::rays_whole_zoom);
            const auto shown = shown_brain(play);
            REQUIRE(shown);
            for (std::size_t group = 0; group < shown->graph.inputs.size(); ++group)
                CHECK(card_on_screen(play, shown->graph.inputs[group]) == evo::sense_cards[group]);
            for (const auto unit : shown->graph.hidden)
                CHECK(card_on_screen(play, unit) == "evo.brain.hidden");
            for (std::size_t action = 0; action < shown->graph.outputs.size(); ++action)
                CHECK(card_on_screen(play, shown->graph.outputs[action]) == evo::action_cards[action]);
            CHECK(card_on_screen(play, shown->place.center) ==
                  (hunts ? "evo.object.hunter" : "evo.object.grazer"));
        }
    }
}

TEST_CASE("the brain belongs to the followed creature while it is in view, however near another stands, and "
          "else to the nearest (#630)") {
    const std::vector<evo::Founder> founders{{evo::testing::steady(0, 0), 0},
                                             {evo::testing::steady(0, 0), 0}};
    Play play(evo::World{evo::testing::bare(2, 0), 3, founders});
    auto &application = play.application();
    REQUIRE(application.world().creatures().size() == 2);
    const auto followed = application.world().creatures()[0].id,
               other = application.world().creatures()[1].id;
    const auto apart =
        application.world().creatures()[1].position - application.world().creatures()[0].position;
    application.follow(followed);
    auto eye = play.camera;
    eye.pixels_per_unit = evo::rays_whole_zoom;
    eye.position = application.world().creatures()[1].position;
    const auto owner = [&](float width) {
        eye.viewport = {width, width};
        const auto shown = evo::brain_in_place(application, kinetra::SceneCamera{eye});
        REQUIRE(shown);
        return shown->place.creature->id;
    };
    const float reach = 2 * evo::rays_whole_zoom * kinetra::length(apart);
    CHECK(owner(reach + 100) == followed);
    CHECK(owner(evo::rays_whole_zoom) == other);
}

TEST_CASE(
    "a body of less than 28 pixels in radius shows no brain, one of 44 a whole one, and from 64 on it has "
    "its words (#630)") {
    auto settings = evo::testing::bare(1, 0);
    settings.creature_radius = 0.15f;
    Play play(evo::World{settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}}});
    const auto &creature = play.application().world().creatures().front();
    const float outer = evo::creature_shape(play.application(), creature).outer();
    const auto at_radius = [&](float pixels) {
        stand_at(play, creature, pixels / outer);
        REQUIRE(play.camera.pixels_per_unit >= evo::rays_whole_zoom);
        return shown_brain(play);
    };
    CHECK_FALSE(at_radius(27.5f));
    CHECK_FALSE(play.shows("evo.brain.goal"));
    const auto faint = at_radius(36);
    REQUIRE(faint);
    CHECK(faint->place.share == doctest::Approx(0.5f).epsilon(0.02));
    const auto whole = at_radius(44.5f);
    REQUIRE(whole);
    CHECK(whole->place.share == 1);
    const auto width = [&](float pixels) {
        REQUIRE(at_radius(pixels));
        const auto goal = play.rect("evo.brain.goal");
        REQUIRE(goal);
        return goal->size.x;
    };
    const float word = kinetra::text_width("GOAL");
    CHECK(width(63.5f) < word);
    CHECK(width(64.5f) > word);
}

TEST_CASE("a click or a tap on a neuron takes the creature whose brain it is, in every view (#630)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views)
        for (const bool touch : {false, true}) {
            CAPTURE(view_name);
            CAPTURE(touch);
            Play play(evo::World{evo::testing::bare(1, 0), 3,
                                 std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}}},
                      {1280, 800}, view);
            const auto &creature = play.application().world().creatures().front();
            stand_at(play, creature, evo::rays_whole_zoom);
            const auto shown = shown_brain(play);
            REQUIRE(shown);
            REQUIRE_FALSE(play.application().selected());
            play.press(shown->graph.hidden.back(), touch);
            play.frames(30);
            REQUIRE(play.application().selected());
            CHECK(play.application().selected()->id == creature.id);
        }
}

TEST_CASE("in 2.5D and 3D the name of a chosen creature stands clear of its brain as well (#630)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::tilted_views)
        for (const auto viewport : {Vec2{1280, 800}, Vec2{390, 844}}) {
            CAPTURE(view_name);
            CAPTURE(viewport.x);
            Play play(evo::stored_open_world(), viewport, view);
            auto &application = play.application();
            application.follow(application.world().creatures().front().id);
            application.rename_selected("Bartholomew");
            go_to(play, evo::ZoomLevel::creature);
            const auto name = play.rect("evo.object.name");
            REQUIRE(name);
            for (const auto &entry : play.session->explained().entries())
                if (!entry.world && entry.card.starts_with("evo.brain.")) {
                    CAPTURE(entry.card);
                    CHECK_FALSE(overlap(*name, entry.rect));
                }
        }
}

TEST_CASE(
    "at REGION in LAB the menu of the ground holds FLOOD, whole in the window, and the water has its card "
    "there (#694, #630)") {
    for (const auto &[viewport, touch] : hand_screens) {
        CAPTURE(viewport.x);
        Play play(evo::stored_open_world(), viewport);
        auto &application = play.application();
        application.set_view(evo::View::lab);
        application.rules_open = false;
        const auto camp = application.world().camps().front().center;
        const Vec2 ground = camp + Vec2{0, application.world().settings().camp_radius + 2};
        set_hands(play, touch, camp);
        play.camera.pixels_per_unit = evo::region_zoom;
        play.frames(1);
        const auto card = [&] {
            const auto *top = kinetra::ui::explained_at(play.session->explained(),
                                                        play.camera.world_to_screen(ground), play.camera);
            return top ? top->card : std::string();
        };
        CHECK(card() != "evo.object.flood");
        evo::testing::open_hand(*play.session, play.input, play.camera, play.camera.world_to_screen(ground));
        const auto menu = play.rect("evo.hand.menu"), line = play.rect("evo.hand.flood");
        REQUIRE(menu);
        REQUIRE(line);
        CHECK(menu->left() >= 0);
        CHECK(menu->top() >= 0);
        CHECK(menu->right() <= viewport.x);
        CHECK(menu->bottom() <= viewport.y);
        for (int press = 0; press < (touch ? 2 : 1); ++press)
            evo::testing::press_line(*play.session, play.input, play.camera, "evo.hand.flood");
        REQUIRE(application.world().flood());
        CHECK(kinetra::distance(application.world().flood()->center, ground) < 0.5f);
        play.frames(1);
        CHECK(play.level() == evo::ZoomLevel::region);
        CHECK(card() == "evo.object.flood");
    }
}

namespace {
constexpr std::string_view plate_card = "evo.zoom.plate", hearing_card = "evo.zoom.hearing";

std::vector<ui::Rect> rects(const Play &play, std::string_view card) {
    std::vector<ui::Rect> found;
    for (const auto &entry : play.session->explained().entries())
        if (!entry.world && entry.card == card)
            found.push_back(entry.rect);
    return found;
}

void expect_plates_in_the_free(kinetra::SceneView view, bool lab) {
    for (const auto viewport : {Vec2{1280, 800}, Vec2{390, 844}, Vec2{844, 390}})
        for (const bool stones : {false, true}) {
            CAPTURE(viewport.x);
            CAPTURE(stones);
            Play play(stones ? laden(true) : evo::stored_open_world(), viewport, view);
            auto &application = play.application();
            application.set_view(lab ? evo::View::lab : evo::View::play);
            for (const auto &creature : application.world().creatures()) {
                CAPTURE(creature.id);
                application.follow(creature.id);
                stand_at(play, creature,
                         evo::creature_zoom(application.world().settings(), creature, viewport));
                const auto plates = rects(play, plate_card);
                REQUIRE(plates.size() == 1);
                const auto &plate = plates.front();
                CHECK(plate.left() >= 0);
                CHECK(plate.top() >= 0);
                CHECK(plate.right() <= viewport.x);
                for (const std::string_view panel : {"evo.hud.map", "evo.lab.rule_panel"})
                    for (const auto &other : rects(play, panel))
                        CHECK_FALSE(overlap(plate, other));
                for (const std::string_view words : {std::string_view("evo.zoom.rays"), hearing_card})
                    for (const auto &word : rects(play, words))
                        CHECK_FALSE(overlap(plate, word));
                const auto shown = shown_brain(play);
                if (!shown)
                    continue;
                CHECK(plate.bottom() < shown->place.body.y - shown->place.height + 1);
                for (const auto &thing : {shown->place.carried, shown->place.spark})
                    if (thing)
                        CHECK_FALSE(overlap(plate, ui::Rect{thing->min, thing->max - thing->min}));
            }
        }
}
}

TEST_CASE("up close the plate of a creature lies above it, clear of its load, the map and every word, from "
          "above (#630)") {
    expect_plates_in_the_free({}, false);
}

TEST_CASE(
    "up close the plate of a creature lies above it, clear of its load, the map and every word, in 2.5D "
    "(#630)") {
    expect_plates_in_the_free(kinetra::angled_view, false);
}

TEST_CASE("up close the plate of a creature lies above it, clear of its load, the map and every word, in 3D "
          "(#630)") {
    expect_plates_in_the_free(kinetra::perspective_view, false);
}

TEST_CASE("in LAB the plate of a creature lies clear of the panel of the RULES as well (#630)") {
    expect_plates_in_the_free({}, true);
}

TEST_CASE("the plate comes with the lines of the senses, and carries the name instead of the label beside "
          "the body (#630)") {
    Play play(evo::stored_open_world());
    auto &application = play.application();
    const auto &chosen = application.world().creatures()[3];
    application.follow(chosen.id);
    go_to(play, evo::ZoomLevel::camp);
    CHECK(rects(play, plate_card).empty());
    go_to(play, evo::ZoomLevel::creature);
    CHECK(rects(play, plate_card).size() == 1);
    CHECK(rects(play, "evo.object.name").empty());
    const kinetra::SceneCamera eye{play.camera, play.memory->view};
    const auto plate = evo::creature_plate(application, eye, std::nullopt);
    REQUIRE(plate);
    CHECK(plate->title == "GRAZER " + std::to_string(chosen.id));
    CHECK(plate->share == 1);

    application.rename_selected("Otto");
    play.frames(1);
    CHECK(evo::creature_plate(application, eye, std::nullopt)->title == "Otto");
    for (float zoom = evo::rays_gone_zoom - 10; zoom <= evo::rays_whole_zoom; zoom += 5) {
        CAPTURE(zoom);
        stand_at(play, chosen, zoom);
        CHECK(rects(play, "evo.object.name").size() == 1);
    }
    CHECK(play.explained());
}

TEST_CASE("a click or a tap on a plate takes the creature it is about (#630)") {
    for (const auto &[viewport, touch] : hand_screens) {
        CAPTURE(touch);
        Play play(evo::stored_open_world(), viewport);
        auto &application = play.application();
        const auto camp = application.world().camps().front().center;
        set_hands(play, touch, camp);
        const auto &creature = application.world().creatures()[3];
        stand_at(play, creature, evo::rays_whole_zoom);
        REQUIRE_FALSE(application.selected());
        const auto plates = rects(play, plate_card);
        REQUIRE(plates.size() == 1);
        play.press(plates.front().center(), touch);
        REQUIRE(application.selected());
        CHECK(application.selected()->id == creature.id);
    }
}

TEST_CASE("up close a dashed line goes to the one whose call a creature hears, in every view, and no line "
          "while it hears nobody (#630)") {
    auto calling = evo::stored_open_world();
    for (int tick = 0; tick < 30; ++tick)
        calling.tick();
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(view_name);
        Play play(calling, {1280, 800}, view);
        auto &application = play.application();
        const auto &world = application.world();
        int hearing = 0, deaf = 0;
        for (const auto &creature : world.creatures()) {
            CAPTURE(creature.id);
            application.follow(creature.id);
            stand_at(play, creature, evo::rays_whole_zoom);
            const auto heard = evo::creature_details(world, creature).heard;
            std::vector<std::array<Vec2, 2>> lines;
            for (const auto &entry : play.session->explained().entries())
                if (entry.world && entry.card == hearing_card) {
                    const auto core = play.session->explained().core(entry);
                    lines.push_back({core.front(), core.back()});
                }
            if (!heard) {
                ++deaf;
                CHECK(lines.empty());
                CHECK(rects(play, hearing_card).empty());
                continue;
            }
            const auto &caller = *evo::creature_with(world.creatures(), heard->caller);
            const auto from = application.drawn(creature).position, to = application.drawn(caller).position;
            const float gap =
                evo::body_radius(creature, world.settings()) + evo::body_radius(caller, world.settings());
            if (kinetra::distance(from, to) <= gap)
                continue;
            ++hearing;
            REQUIRE(lines.size() == 1);
            CHECK(kinetra::distance(lines[0][0], from) ==
                  doctest::Approx(evo::body_radius(creature, world.settings())).epsilon(0.01));
            CHECK(kinetra::distance(lines[0][1], to) ==
                  doctest::Approx(evo::body_radius(caller, world.settings())).epsilon(0.01));
        }
        CHECK(hearing > 0);
        CHECK(deaf > 0);
        CHECK(play.explained());
    }
}

TEST_CASE(
    "in the world of one line the plate carries the line's name above the body, once, in every view, on a "
    "desktop and on a phone (#630)") {
    for (const auto viewport : {Vec2{1280, 800}, Vec2{390, 844}})
        for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
            CAPTURE(viewport.x);
            CAPTURE(view_name);
            Play play(evo::testing::one_line(), viewport, view);
            auto &application = play.application();
            REQUIRE(application.selected());
            const auto &creature = *application.selected();
            const auto given = std::string(application.name_of(creature.id));
            REQUIRE_FALSE(given.empty());
            stand_at(play, creature, 100);
            const auto names = rects(play, "evo.object.name"), plates = rects(play, plate_card);
            REQUIRE(names.size() == 1);
            REQUIRE(plates.size() == 1);
            CHECK(plates.front().contains(names.front().center()));
            const kinetra::SceneCamera eye{play.camera, view};
            const auto plate = evo::creature_plate(application, eye, evo::brain_place(application, eye));
            REQUIRE(plate);
            CHECK(plate->title == given);
            const auto top = eye.screen(
                kinetra::at_height(application.drawn(creature).position,
                                   evo::creature_rise(creature, application.world().settings()).top()));
            REQUIRE(top);
            CHECK(names.front().bottom() < top->y);
        }
}

namespace {
int neurons_under_the_plate(const Play &play) {
    const auto plates = rects(play, plate_card);
    REQUIRE(plates.size() == 1);
    return int(std::ranges::count_if(play.session->explained().entries(), [&](const auto &entry) {
        return !entry.world && std::string_view(entry.card).starts_with("evo.brain.") &&
               overlap(entry.rect, plates.front());
    }));
}

evo::World stored_world_with_calls() {
    auto world = evo::stored_open_world();
    evo::testing::run(world, 30);
    return world;
}
}

TEST_CASE("in LAB the plate of the followed creature covers no neuron of its brain, in every view, also on a "
          "phone on its side (#630)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views)
        for (const auto viewport : {Vec2{1280, 800}, Vec2{844, 390}}) {
            CAPTURE(view_name);
            CAPTURE(viewport.x);
            Play play(evo::stored_open_world(), viewport, view);
            auto &application = play.application();
            application.set_view(evo::View::lab);
            const auto &creature = application.world().creatures()[3];
            application.follow(creature.id);
            stand_at(play, creature, evo::creature_zoom(application.world().settings(), creature, viewport));
            REQUIRE(shown_brain(play));
            CHECK(neurons_under_the_plate(play) == 0);
        }
}

TEST_CASE("wherever a creature stands whole in the window, its plate lies in the window and covers no neuron "
          "of its brain (#630)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views)
        for (const auto viewport : {Vec2{1280, 800}, Vec2{390, 844}, Vec2{844, 390}}) {
            Play play(evo::stored_open_world(), viewport, view);
            auto &application = play.application();
            const auto stands = application.drawn(application.world().creatures()[3]).position;
            int whole = 0;
            for (const float across : {0.2f, 0.5f, 0.8f})
                for (const float down : {0.2f, 0.3f, 0.5f, 0.7f}) {
                    play.camera.pixels_per_unit = evo::rays_whole_zoom;
                    play.camera.position = stands;
                    play.camera.position = kinetra::SceneCamera{play.camera, view}.ground(
                        {viewport.x * (1 - across), viewport.y * (1 - down)});
                    play.frames(1);
                    const auto shown = shown_brain(play);
                    if (!shown)
                        continue;
                    const auto &body = shown->place;
                    if (body.body.x < body.radius || body.body.x + body.radius > viewport.x ||
                        body.body.y - body.height < evo::clock_bottom(application, viewport) ||
                        body.body.y + body.height > viewport.y)
                        continue;
                    ++whole;
                    CAPTURE(view_name);
                    CAPTURE(viewport.x);
                    CAPTURE(across);
                    CAPTURE(down);
                    CHECK(neurons_under_the_plate(play) == 0);
                    const auto plate = rects(play, plate_card).front();
                    CHECK(plate.left() >= 0);
                    CHECK(plate.top() >= 0);
                    CHECK(plate.right() <= viewport.x);
                    CHECK(plate.bottom() <= viewport.y);
                }
            CHECK(whole > 0);
        }
}

TEST_CASE(
    "the plate is about the followed creature while it is in view and else about the nearest, and calls "
    "a hunter a hunter (#630)") {
    const std::vector<evo::Founder> founders{{evo::testing::steady(0, 0), 0},
                                             {evo::testing::steady(0, 0), 0, evo::Role::hunter}};
    Play play(evo::World{evo::testing::bare(1, 1), 3, founders});
    auto &application = play.application();
    const auto &creatures = application.world().creatures();
    REQUIRE(creatures.size() == 2);
    const auto &hunter = creatures[creatures[0].role == evo::Role::hunter ? 0 : 1];
    const auto &grazer = creatures[creatures[0].role == evo::Role::hunter ? 1 : 0];
    REQUIRE(hunter.role == evo::Role::hunter);
    REQUIRE(grazer.role == evo::Role::grazer);
    auto eye = play.camera;
    eye.pixels_per_unit = evo::rays_whole_zoom;
    eye.position = hunter.position;
    const auto title = [&](float width) {
        eye.viewport = {width, width};
        const auto plate = evo::creature_plate(application, kinetra::SceneCamera{eye}, std::nullopt);
        REQUIRE(plate);
        return plate->title;
    };
    const float whole = 2 * evo::rays_whole_zoom * kinetra::distance(hunter.position, grazer.position) + 100;
    CHECK(title(whole) == "HUNTER " + std::to_string(hunter.id));
    application.follow(grazer.id);
    CHECK(title(whole) == "GRAZER " + std::to_string(grazer.id));
    CHECK(title(evo::rays_whole_zoom) == "HUNTER " + std::to_string(hunter.id));
}

TEST_CASE("a plate that is still too faint for its card takes no press, and one with its card does (#630)") {
    for (const bool faint : {true, false}) {
        CAPTURE(faint);
        Play play(evo::stored_open_world());
        auto &application = play.application();
        const auto &creature = application.world().creatures()[3];
        float zoom = evo::rays_gone_zoom;
        while (evo::zoom_shares(zoom).rays < evo::explained_share)
            zoom += 0.5f;
        stand_at(play, creature, faint ? zoom - 0.5f : zoom);
        const kinetra::SceneCamera eye{play.camera};
        const auto plate = evo::creature_plate(application, eye, evo::brain_place(application, eye));
        REQUIRE(plate);
        CHECK(rects(play, plate_card).size() == (faint ? 0 : 1));
        const auto id = plate->creature->id;
        play.press({plate->box.min.x + 4, plate->box.min.y + 4}, false);
        CHECK((application.selected() && application.selected()->id == id) == !faint);
    }
}

TEST_CASE("the longest name a player can give stays on a plate inside the narrowest phone (#630)") {
    Play play(evo::stored_open_world(), {360, 800});
    auto &application = play.application();
    const auto &creature = application.world().creatures()[3];
    application.follow(creature.id);
    application.rename_selected(std::string(40, 'W'));
    stand_at(play, creature, evo::rays_whole_zoom);
    const kinetra::SceneCamera eye{play.camera};
    const auto plate = evo::creature_plate(application, eye, evo::brain_place(application, eye));
    REQUIRE(plate);
    CHECK(plate->title == application.name_of(creature.id));
    CHECK(plate->box.min.x >= 0);
    CHECK(plate->box.max.x <= 360);
    CHECK(plate->box.max.x - plate->box.min.x >= kinetra::text_width(plate->title));
}

TEST_CASE(
    "every call that is heard from beyond the body has its word whole in the window, clear of the other "
    "words, and on a desktop the word names the caller (#630)") {
    const auto calling = stored_world_with_calls();
    const auto word_width = [](const std::string &word) { return kinetra::text_width(word) * 1.4f + 12; };
    for (const auto viewport : {Vec2{1280, 800}, Vec2{390, 844}, Vec2{844, 390}}) {
        Play play(calling, viewport);
        auto &application = play.application();
        const auto &world = application.world();
        int hearing = 0;
        for (const auto &creature : world.creatures()) {
            const auto heard = evo::creature_details(world, creature).heard;
            if (!heard)
                continue;
            const auto &caller = *evo::creature_with(world.creatures(), heard->caller);
            if (kinetra::distance(application.drawn(creature).position, application.drawn(caller).position) <=
                evo::body_radius(creature, world.settings()) + evo::body_radius(caller, world.settings()))
                continue;
            ++hearing;
            CAPTURE(viewport.x);
            CAPTURE(creature.id);
            application.follow(creature.id);
            stand_at(play, creature, evo::creature_zoom(world.settings(), creature, viewport));
            const auto words = rects(play, hearing_card);
            REQUIRE(words.size() == 1);
            const auto &word = words.front();
            CHECK(word.left() >= 0);
            CHECK(word.top() >= 0);
            CHECK(word.right() <= viewport.x);
            CHECK(word.bottom() <= viewport.y);
            for (const auto &other : rects(play, "evo.zoom.rays"))
                CHECK_FALSE(overlap(word, other));
            if (viewport.x == 1280)
                CHECK(word.size.x ==
                      doctest::Approx(word_width("CALL OF " + evo::creature_title(application, caller))));
        }
        CHECK(hearing > 0);
    }
}

namespace {
constexpr std::array<std::string_view, 6> panel_cards{"evo.hud.map",        "evo.lab.rule_panel",
                                                      "evo.lab.panel",      "evo.zoom.bar",
                                                      "evo.hud.statistics", "evo.newcomer.panel"};

void expect_clear_of_panels(const Play &play) {
    const auto plates = rects(play, plate_card);
    REQUIRE(plates.size() == 1);
    for (const auto panel : panel_cards) {
        CAPTURE(panel);
        for (const auto &other : rects(play, panel))
            CHECK_FALSE(overlap(plates.front(), other));
    }
}
}

TEST_CASE(
    "in LAB with touch controls the plate keeps clear of the panels that are shown, and stays above the "
    "body while the rules are closed (#630)") {
    for (const bool rules : {false, true}) {
        CAPTURE(rules);
        Play play(evo::stored_open_world(), {390, 844});
        auto &application = play.application();
        application.set_view(evo::View::lab);
        const auto &creature = application.world().creatures()[3];
        set_hands(play, true, application.drawn(creature).position);
        if (rules)
            application.rules_open = true;
        application.map_folded = true;
        stand_at(play, creature, evo::rays_whole_zoom);
        REQUIRE_FALSE(application.selected());
        CHECK(rects(play, "evo.lab.rule_panel").empty() == !rules);
        expect_clear_of_panels(play);
        const auto shown = shown_brain(play);
        REQUIRE(shown);
        if (!rules)
            CHECK(rects(play, plate_card).front().bottom() < shown->place.body.y - shown->place.height + 1);
    }
}

TEST_CASE("the plate keeps clear of the panel of the followed creature and of the statistics in a narrow "
          "desktop window (#630)") {
    for (const bool statistics : {false, true}) {
        CAPTURE(statistics);
        Play play(evo::stored_open_world(), {800, 800});
        auto &application = play.application();
        application.set_view(evo::View::lab);
        application.statistics = statistics;
        const auto &creature = application.world().creatures()[3];
        if (!statistics)
            application.follow(creature.id);
        stand_at(play, creature, evo::rays_whole_zoom);
        CHECK_FALSE(rects(play, statistics ? "evo.hud.statistics" : "evo.lab.panel").empty());
        expect_clear_of_panels(play);
    }
}

TEST_CASE(
    "zoomed in as far as it goes the plate of a large creature lies over its body and not under a panel "
    "(#630)") {
    for (const auto viewport : {Vec2{1024, 768}, Vec2{1280, 800}, Vec2{390, 844}, Vec2{844, 390}}) {
        CAPTURE(viewport.x);
        auto settings = evo::testing::bare(0, 1);
        settings.habitat = evo::Habitat::open;
        settings.half_extents = {32, 32};
        evo::Founder large{evo::testing::steady(0, 0), 0, evo::Role::hunter};
        large.body.size = 1.5f;
        Play play(evo::World{settings, 3, std::vector{large}}, viewport);
        auto &application = play.application();
        const auto &world = application.world();
        const auto &creature = world.creatures().front();
        stand_at(play, creature, evo::closest_zoom(world.settings(), viewport));
        REQUIRE_FALSE(rects(play, "evo.hud.map").empty());
        expect_clear_of_panels(play);
        const auto plate = rects(play, plate_card).front();
        CHECK(plate.left() >= 0);
        CHECK(plate.top() >= evo::clock_bottom(application, viewport));
        CHECK(plate.right() <= viewport.x);
        CHECK(plate.bottom() <= viewport.y);
    }
}

TEST_CASE(
    "every word beside a line of a creature in the middle lies in the window under the top row, also on "
    "a phone on its side (#630)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views)
        for (const auto viewport : {Vec2{390, 844}, Vec2{844, 390}}) {
            CAPTURE(view_name);
            CAPTURE(viewport.x);
            Play play(stored_world_with_calls(), viewport, view);
            auto &application = play.application();
            const float top = evo::clock_bottom(application, viewport);
            int words = 0;
            for (const auto &creature : application.world().creatures()) {
                CAPTURE(creature.id);
                stand_at(play, creature, evo::rays_whole_zoom);
                for (const auto card : {std::string_view("evo.zoom.rays"), hearing_card})
                    for (const auto &word : rects(play, card)) {
                        ++words;
                        CHECK(word.left() >= 0);
                        CHECK(word.top() >= top);
                        CHECK(word.right() <= viewport.x);
                        CHECK(word.bottom() <= viewport.y);
                    }
            }
            CHECK(words > 50);
        }
}
