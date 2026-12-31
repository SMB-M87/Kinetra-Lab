#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/destination.h"
#include "evo/graduates.h"
#include "evo/newcomer.h"
#include "evo/open_world.h"
#include "evo/picking.h"
#include "evo/presentation/births_deaths.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/newcomer_view.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/session.h"
#include "evo/presentation/theme.h"
#include "evo/saves.h"

#include "hand_session.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/storage.h"
#include "kinetra_lab/testing/scene_views.h"
#include "test_worlds.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/explain.h>
#include <kinetra/view/ui/touch_target.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace {
namespace ui = kinetra::ui;
using kinetra::Key;
using kinetra::Vec2;

constexpr double frame_seconds = 1.0 / 60;
constexpr std::string_view panel_card = "evo.newcomer.panel";
constexpr std::array<Vec2, 6> windows{
    {{360, 800}, {390, 844}, {412, 915}, {844, 390}, {1280, 800}, {1920, 1080}}};

evo::Founder graduate() {
    return evo::graduate_founders(evo::stored_schools()).front();
}

evo::Founder still() {
    std::vector<float> genome(evo::gene_count_of(evo::BrainKind::reflex), 0.f);
    return {evo::Brain(evo::BrainKind::reflex, std::move(genome)), 0, evo::Role::grazer};
}

void swap_once(std::string &text, const std::string &from, const std::string &to) {
    const auto at = text.find(from);
    REQUIRE(at != std::string::npos);
    text.replace(at, from.size(), to);
}

evo::WorldSettings lifespan(float seconds) {
    evo::WorldSettings rules;
    rules.lifespan = seconds;
    return rules;
}

evo::World with_lines(const std::vector<std::string> &names, const evo::Founder &founder,
                      const evo::WorldSettings &rules = {}) {
    auto world = evo::stored_open_world(rules);
    for (const auto &name : names)
        world.admit_line(founder, name);
    return world;
}

evo::World aged(const evo::World &world, std::uint64_t ticks, const evo::WorldSettings &rules = {}) {
    std::ostringstream out;
    world.store(out);
    auto text = out.str();
    swap_once(text, "\nticks 36000\n", "\nticks 360000\n");
    swap_once(text, "newcomer_4 36000", "newcomer_4 " + std::to_string(360000 - ticks));
    std::istringstream in(text);
    return evo::World::restored(in, rules);
}

struct Play {
    explicit Play(evo::World world, Vec2 viewport = {1280, 800})
        : session(evo::create_session(std::move(world), nullptr, evo::stored_open_world_hunter())) {
        camera.viewport = viewport;
        frames(1);
    }
    void frames(int count) {
        for (int done = 0; done < count; ++done)
            session->advance(frame_seconds, input.next_frame(), camera);
    }
    evo::Application &application() { return session->application(); }
    const evo::World &world() { return application().world(); }
    void to_card(int most = 6000) {
        application().ups = 1200;
        for (int frame = 0; frame < most && !session->end_screen(); ++frame)
            frames(1);
        REQUIRE(session->end_screen());
        application().ups = evo::Application::real_time_ups;
        frames(40);
        REQUIRE(session->end_screen());
    }
    std::optional<ui::Rect> rect(std::string_view card) const {
        for (const auto &entry : session->explained().entries())
            if (entry.card == card)
                return entry.rect;
        return std::nullopt;
    }
    ui::Rect button(std::string_view card) const {
        const auto found = rect(card);
        REQUIRE_MESSAGE(found, "no " << card);
        return *found;
    }
    bool explained() const { return ui::unexplained(session->explained(), session->cards()).empty(); }

    std::unique_ptr<evo::Session> session;
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;
};

bool overlap(const ui::Rect &one, const ui::Rect &other) {
    return one.left() < other.right() && other.left() < one.right() && one.top() < other.bottom() &&
           other.top() < one.bottom();
}

evo::NewcomerEnd ended(std::string name, bool lasted) {
    evo::NewcomerEnd end;
    end.line = {4, {600, 90, std::move(name)}, lasted ? std::size_t{12} : 0, 41, 9, lasted, {}, 600};
    end.tick = lasted ? 108600 : 45840;
    if (!lasted)
        end.line.ended = end.tick;
    return end;
}

std::optional<evo::NewcomerPanel> panel_of(Play &play) {
    const evo::HandControls controls = evo::touch_controls();
    return evo::newcomer_panel(play.application(), kinetra::SceneCamera{play.camera, {}}, &controls,
                               evo::theme());
}

void expect_panel_free(bool touch) {
    const auto chrome = [](std::string_view card) {
        return card.starts_with("evo.hud.") || card.starts_with("evo.hand.") ||
               card.starts_with("evo.lab.") || card == "evo.overlay.legend";
    };
    for (const std::size_t lines : {1u, 2u, 4u}) {
        std::vector<std::string> names{"YARA", std::string(24, 'W'), "Zed", "SAMI"};
        names.resize(lines);
        const auto world = with_lines(names, graduate());
        for (const auto viewport : windows) {
            Play play(world, viewport);
            auto &application = play.application();
            application.time().set_paused(true);
            application.follow(application.world().arrivals()[0]->first);
            if (touch)
                evo::testing::wake_touch(*play.session, play.input, play.camera, viewport / 2 + Vec2{0, 40});
            play.frames(2);
            for (const bool lab : {false, true})
                for (const bool folded : {false, true})
                    for (const bool statistics : {false, true}) {
                        CAPTURE(viewport.x);
                        CAPTURE(lines);
                        CAPTURE(touch);
                        CAPTURE(lab);
                        CAPTURE(folded);
                        CAPTURE(statistics);
                        application.set_view(lab ? evo::View::lab : evo::View::play);
                        application.map_folded = folded;
                        application.statistics = statistics;
                        application.overlays.territory = lab;
                        play.frames(1);
                        const auto panel = play.rect(panel_card);
                        if (!lab && !statistics) {
                            REQUIRE_MESSAGE(panel, "the panel shows in play");
                            CHECK(play.rect("evo.hud.map"));
                            evo::testing::open_hand(*play.session, play.input, play.camera, viewport / 2);
                            CHECK(play.rect("evo.hand.menu"));
                        }
                        if (!panel)
                            continue;
                        CHECK(panel->left() >= 0);
                        CHECK(panel->right() <= viewport.x);
                        CHECK(panel->bottom() <= viewport.y);
                        CHECK(panel->top() >= evo::chrome_bottom(application, viewport));
                        CHECK_FALSE(panel->contains(viewport / 2));
                        for (const auto &entry : play.session->explained().entries())
                            if (chrome(entry.card)) {
                                CAPTURE(entry.card);
                                CHECK_FALSE(overlap(*panel, entry.rect));
                            }
                        CHECK(play.explained());
                    }
        }
    }
}

void expect_lasted_card_after_lab(bool dies, bool card_first) {
    CAPTURE(card_first);
    const auto rules = lifespan(5);
    Play play(aged(with_lines({"YARA"}, dies ? still() : graduate(), rules), 107'940, rules));
    auto &application = play.application();
    if (card_first)
        play.to_card();
    application.set_view(evo::View::lab);
    application.ups = 1200;
    for (int frame = 0; frame < 600 && !application.line_end(); ++frame)
        play.frames(1);
    REQUIRE(application.line_end());
    const auto then = application.line_end()->line.living;
    REQUIRE(then > 0);
    const auto &line = application.newcomers()[0];
    for (int frame = 0; frame < 6000 && (dies ? !line.ended : line.living == then); ++frame)
        play.frames(1);
    REQUIRE(line.ended.has_value() == dies);
    REQUIRE(line.living != then);
    CHECK_FALSE(play.session->end_screen());
    application.ups = evo::Application::real_time_ups;
    play.frames(20);
    application.set_view(evo::View::play);
    play.to_card(120);
    const auto time = evo::run_time(line.ended.value_or(play.world().ticks()) - line.arrival.tick,
                                    play.world().settings().tick_seconds);
    const auto &screen = *play.session->end_screen();
    CHECK(screen.title == "YARA'S LINE LASTED");
    CHECK(screen.card == "evo.end.line_lasted");
    CHECK(screen.subtitle ==
          (dies ? "Yara's line lasted 30 minutes by its own strength. It has died out since, after " + time +
                      " in the open world."
                : "Yara's line has lived " + time + " in the open world by its own strength."));
    std::vector<std::string> shown;
    for (const auto &figure : std::get<ui::EndFigures>(screen.sections.at(0)).figures)
        shown.push_back(figure.label + " " + figure.value);
    CHECK(shown == std::vector<std::string>{"TIME " + time, "GENERATIONS " + std::to_string(line.generation),
                                            "MOST ALIVE " + std::to_string(line.most),
                                            "ALIVE NOW " + std::to_string(line.living)});
    CHECK(play.explained());
    play.input.tap(Key::space);
    play.frames(120);
    CHECK_FALSE(play.session->end_screen());
}
}

TEST_CASE("the panel counts one line and its time, and two to four lines in a row each (#615)") {
    Play one(with_lines({"YARA"}, graduate()));
    one.frames(120);
    const auto living = one.application().newcomers()[0].living;
    const auto alone = panel_of(one);
    REQUIRE(alone);
    CHECK(alone->title == "YARA'S LINE");
    REQUIRE(alone->rows.size() == 2);
    CHECK(alone->rows[0].words == std::to_string(living) + " alive in the open world");
    CHECK(alone->rows[1].words == "Here for 0:02");
    CHECK(alone->rows[0].swatch.size.x > 0);
    CHECK(alone->rows[1].swatch.size.x == 0);
    Play four(with_lines({"YARA", "Zed", "Newcomer 4f2a", std::string(24, 'W')}, graduate()), {390, 844});
    const auto many = panel_of(four);
    REQUIRE(many);
    CHECK(many->title == "LINES FROM ELSEWHERE");
    REQUIRE(many->rows.size() == 4);
    CHECK(many->rows[1].words == "ZED");
    CHECK(many->rows[1].beside == "8 alive, 0:00");
    CHECK(many->rows[2].words == "NEWCOMER 4F2A");
    CHECK(many->rows[3].words.starts_with("WWW"));
    CHECK(many->rows[3].words.ends_with("."));
    CHECK_MESSAGE(many->bounds.size.y < 844.f / 6, "four lines stay small");
}

TEST_CASE("the panel says when a line lasted or died out, and leaves out one that was dead when the world "
          "was loaded (#615)") {
    const auto rules = lifespan(5);
    Play old(aged(with_lines({"YARA"}, graduate()), 108'000));
    auto panel = panel_of(old);
    REQUIRE(panel);
    CHECK(panel->rows[1].words == "Here for 30:00, it lasted");
    Play play(with_lines({"YARA"}, still(), rules));
    play.to_card();
    panel = panel_of(play);
    REQUIRE(panel);
    CHECK(panel->rows[0].words == "None left in the open world");
    CHECK(panel->rows[1].words.starts_with("Died out after 0:"));
    std::ostringstream out;
    play.world().store(out);
    std::istringstream in(out.str());
    Play loaded(evo::World::restored(in, rules));
    REQUIRE(loaded.world().arrivals()[0]);
    CHECK_FALSE(panel_of(loaded));
    loaded.frames(120);
    CHECK_FALSE(loaded.session->end_screen());
    CHECK_FALSE(loaded.application().line_end());
}

TEST_CASE("a world without newcomers shows no panel, no name and no card (#615)") {
    Play play(evo::stored_open_world());
    play.frames(120);
    CHECK_FALSE(play.rect(panel_card));
    CHECK_FALSE(play.rect("evo.newcomer.name"));
    CHECK_FALSE(play.session->end_screen());
}

TEST_CASE("the panel lies free of the map, the hand's menu, the sheets and the followed creature, "
          "narrow and wide, by mouse (#615)") {
    expect_panel_free(false);
}

TEST_CASE("the panel lies free of the map, the hand's menu, the sheets and the followed creature, "
          "narrow and wide, by finger (#615)") {
    expect_panel_free(true);
}

TEST_CASE("a click or a tap on a line in the panel goes to the one that carries its name, and nothing falls "
          "through it (#615)") {
    for (const auto viewport : {Vec2{390, 844}, Vec2{1280, 800}})
        for (const bool touch : {false, true})
            for (const std::size_t lines : {1u, 4u}) {
                CAPTURE(viewport.x);
                CAPTURE(touch);
                CAPTURE(lines);
                std::vector<std::string> names{"YARA", "Zed", "SAMI", "KAI"};
                names.resize(lines);
                Play play(with_lines(names, graduate()), viewport);
                auto &application = play.application();
                application.time().set_paused(true);
                play.frames(1);
                const auto panel = panel_of(play);
                REQUIRE(panel);
                const std::size_t last = lines - 1;
                const auto at = panel->rows[last].bounds.center();
                if (touch)
                    play.input.touch_tap(1, at);
                else
                    play.input.move_to(at).click();
                play.frames(1);
                REQUIRE(application.selected());
                CHECK(application.selected()->id == play.world().arrivals()[last]->first);
                CHECK(application.camera_locked());
                CHECK(play.camera.position == application.selected()->position);
                CHECK(application.selected_name() == names[last]);
                play.frames(1);
                CHECK(play.rect("evo.newcomer.name"));
                CHECK(play.world().tally().scattered == 0);
                play.input.move_to(panel->bounds.center()).click(kinetra::MouseButton::right);
                play.frames(1);
                CHECK_FALSE(play.rect("evo.hand.menu"));
            }
}

TEST_CASE("the card tells that a line died out with its time, most alive and generation, or that it lasted "
          "(#615)") {
    const evo::WorldSettings settings;
    const auto died = evo::line_end_screen(ended("YARA", false), settings);
    CHECK(died.title == "YARA'S LINE DIED OUT");
    CHECK(died.subtitle == "Yara's line lived 12:34 in the open world, and none of it is left.");
    CHECK(died.card == "evo.end.line_died_out");
    CHECK(died.action == "KEEP WATCHING");
    const auto figures = [](const ui::EndScreen &screen) {
        std::vector<std::string> shown;
        for (const auto &figure : std::get<ui::EndFigures>(screen.sections.at(0)).figures)
            shown.push_back(figure.label + " " + figure.value);
        return shown;
    };
    CHECK(figures(died) ==
          std::vector<std::string>{"TIME 12:34", "GENERATIONS 9", "MOST ALIVE 41", "LASTS AT 30:00"});
    CHECK(died.sections.size() == 1);
    const auto lasted = evo::line_end_screen(ended("Yara II", true), settings);
    CHECK(lasted.title == "YARA II'S LINE LASTED");
    CHECK(lasted.subtitle == "Yara II's line has lived 30:00 in the open world by its own strength.");
    CHECK(lasted.card == "evo.end.line_lasted");
    CHECK(figures(lasted) ==
          std::vector<std::string>{"TIME 30:00", "GENERATIONS 9", "MOST ALIVE 41", "ALIVE NOW 12"});
    auto loaded = ended("YARA", true);
    loaded.line.watched = 60'600;
    const auto noted = evo::line_end_screen(loaded, settings);
    REQUIRE(noted.sections.size() == 2);
    CHECK(std::get<ui::EndNotes>(noted.sections[1]).lines ==
          std::vector<std::string>{
              "This world was loaded when the line was at 16:40: MOST ALIVE counts from there."});
}

TEST_CASE("the card of a line's end fits from 360 wide up, with the longest name too (#615)") {
    for (const auto viewport : windows)
        for (const bool lasted : {false, true})
            for (const auto &name : {std::string("YARA"), std::string(24, 'W')}) {
                CAPTURE(viewport.x);
                CAPTURE(name);
                const kinetra::Input input;
                ui::FrameState state;
                const auto theme = evo::theme();
                const ui::Frame frame(input, theme, kinetra::DebugMenu::scale(viewport), state);
                const ui::Rect area{{0, 0}, viewport};
                auto end = ended(name, lasted);
                end.line.watched = 60'600;
                auto screen = evo::line_end_screen(end, {});
                auto buttons = evo::line_end_buttons();
                evo::fit_line_end(screen, frame, area, end, buttons);
                const auto layout = ui::end_screen_layout(frame, area, screen);
                CHECK(layout.card.left() >= 0);
                CHECK(layout.card.top() >= 0);
                CHECK(layout.card.right() <= viewport.x);
                CHECK(layout.card.bottom() <= viewport.y);
                CHECK(ui::text_width(theme, ui::TextRole::title, screen.title) * frame.scale() <=
                      layout.title.size.x);
                if (name == "YARA")
                    CHECK(screen.title.starts_with("YARA'S LINE"));
                CHECK(layout.subtitle.size.y > 0);
                for (const auto &section : layout.sections)
                    CHECK(section.size.y > 0);
                REQUIRE(layout.row.size() == 1);
                CHECK(layout.row[0].left() > layout.action.right());
                CHECK(layout.row[0].right() <= layout.card.right());
                CHECK(layout.action.size.x >= kinetra::min_touch_target);
                CHECK(layout.row[0].size.x >= kinetra::min_touch_target);
            }
}

TEST_CASE("a line that dies out stops the world with its card once, and KEEP WATCHING goes on (#615)") {
    const auto rules = lifespan(5);
    for (const auto viewport : {Vec2{390, 844}, Vec2{1280, 800}})
        for (const std::string_view way : {"space", "click", "tap", "beside"}) {
            CAPTURE(viewport.x);
            CAPTURE(way);
            Play play(with_lines({"YARA"}, still(), rules), viewport);
            play.to_card();
            CHECK(play.session->end_screen()->title == "YARA'S LINE DIED OUT");
            CHECK(play.explained());
            CHECK(play.rect("evo.end.line_figures"));
            const auto ticks = play.world().ticks();
            play.frames(30);
            CHECK(play.world().ticks() == ticks);
            const auto action = play.button("evo.end.go_on").center();
            if (way == "space")
                play.input.tap(Key::space);
            else if (way == "click")
                play.input.move_to(action).click();
            else if (way == "tap")
                play.input.touch_tap(1, action);
            else
                play.input.move_to({20, 500}).click();
            play.frames(1);
            CHECK_FALSE(play.session->end_screen());
            CHECK(play.session->request() == kinetra::SessionRequest::none);
            play.frames(200);
            CHECK(play.world().ticks() > ticks + 150);
            CHECK_FALSE(play.session->end_screen());
            CHECK(play.rect(panel_card));
        }
}

TEST_CASE("a line that lives thirty minutes lasted: its card comes once, also when it dies out later "
          "(#615)") {
    const auto rules = lifespan(5);
    Play play(aged(with_lines({"YARA"}, still(), rules), 107'940, rules));
    CHECK_FALSE(play.application().line_end());
    play.to_card();
    CHECK(play.session->end_screen()->title == "YARA'S LINE LASTED");
    CHECK(play.session->end_screen()->subtitle ==
          "Yara's line has lived 30:00 in the open world by its own strength.");
    play.input.tap(Key::space);
    play.frames(1);
    CHECK_FALSE(play.session->end_screen());
    play.application().ups = 1200;
    for (int frame = 0; frame < 6000 && !play.application().newcomers()[0].ended; ++frame)
        play.frames(1);
    REQUIRE(play.application().newcomers()[0].ended);
    play.frames(120);
    CHECK_FALSE(play.session->end_screen());
    CHECK(panel_of(play)->rows[1].words.ends_with(", it lasted"));
    Play old(aged(with_lines({"YARA"}, still(), rules), 108'000, rules));
    old.frames(120);
    CHECK_MESSAGE(!old.session->end_screen(), "a world loaded after the thirty minutes tells no end");
}

TEST_CASE("two lines each tell their own end, one card after the other (#615)") {
    const auto rules = lifespan(5);
    Play play(with_lines({"YARA", "Zed"}, still(), rules));
    std::vector<std::string> titles;
    for (int card = 0; card < 2; ++card) {
        play.to_card();
        titles.push_back(play.session->end_screen()->title);
        play.input.tap(Key::space);
        play.frames(1);
        CHECK_FALSE(play.session->end_screen());
    }
    std::ranges::sort(titles);
    CHECK(titles == std::vector<std::string>{"YARA'S LINE DIED OUT", "ZED'S LINE DIED OUT"});
    play.frames(200);
    CHECK_FALSE(play.session->end_screen());
}

TEST_CASE("the card of a line's end waits while LAB is open, and LAUNCHER on it leaves (#615)") {
    Play play(with_lines({"YARA"}, still(), lifespan(5)));
    auto &application = play.application();
    application.set_view(evo::View::lab);
    application.ups = 1200;
    for (int frame = 0; frame < 6000 && !application.line_end(); ++frame)
        play.frames(1);
    REQUIRE(application.line_end());
    application.ups = evo::Application::real_time_ups;
    const auto ticks = play.world().ticks();
    play.frames(120);
    CHECK_FALSE(play.session->end_screen());
    CHECK(play.world().ticks() > ticks + 60);
    application.set_view(evo::View::play);
    play.to_card(120);
    play.input.move_to(play.button("evo.end.launcher").center()).click();
    play.frames(1);
    CHECK(play.session->request() == kinetra::SessionRequest::menu);
}

TEST_CASE("a lasted card that waited in LAB counts the line as it is, alive in another number (#615)") {
    for (const bool card_first : {false, true})
        expect_lasted_card_after_lab(false, card_first);
}

TEST_CASE("a lasted card that waited in LAB says that the line died out since, and when (#615)") {
    for (const bool card_first : {false, true})
        expect_lasted_card_after_lab(true, card_first);
}

TEST_CASE("the card of a line that lasted and died out since fits from 360 wide up (#615)") {
    for (const auto viewport : windows)
        for (const auto &name : {std::string("YARA"), std::string(24, 'W')}) {
            CAPTURE(viewport.x);
            CAPTURE(name);
            const kinetra::Input input;
            ui::FrameState state;
            const auto theme = evo::theme();
            const ui::Frame frame(input, theme, kinetra::DebugMenu::scale(viewport), state);
            const ui::Rect area{{0, 0}, viewport};
            auto end = ended(name, true);
            end.line.watched = 60'600;
            end.line.living = 0;
            end.line.ended = end.tick = 360'600;
            auto screen = evo::line_end_screen(end, {});
            auto buttons = evo::line_end_buttons();
            evo::fit_line_end(screen, frame, area, end, buttons);
            const auto layout = ui::end_screen_layout(frame, area, screen);
            CHECK(screen.subtitle.find("died out since, after 100:00") != std::string::npos);
            CHECK(layout.card.left() >= 0);
            CHECK(layout.card.top() >= 0);
            CHECK(layout.card.right() <= viewport.x);
            CHECK(layout.card.bottom() <= viewport.y);
            CHECK(layout.subtitle.size.y > 0);
            for (const auto &section : layout.sections)
                CHECK(section.size.y > 0);
            CHECK(layout.subtitle.bottom() <= layout.sections.front().top());
        }
}

TEST_CASE("a press on a line's name follows the one that carries it, at every zoom, by mouse and finger "
          "(#615)") {
    for (const auto viewport : {Vec2{390, 844}, Vec2{1280, 800}})
        for (const bool touch : {false, true})
            for (const float zoom : {0.f, 14.f, evo::Application::line_zoom}) {
                CAPTURE(viewport.x);
                CAPTURE(touch);
                CAPTURE(zoom);
                Play play(with_lines({"YARA"}, graduate()), viewport);
                auto &application = play.application();
                application.time().set_paused(true);
                const auto *bearer = evo::name_bearer(play.world(), evo::first_newcomer_tribe);
                REQUIRE(bearer);
                const auto id = bearer->id;
                if (zoom > 0) {
                    play.camera.position = bearer->position;
                    play.camera.pixels_per_unit = zoom;
                    application.zoom.observe(play.camera);
                } else
                    CHECK(play.camera.pixels_per_unit == application.fit_zoom(viewport));
                play.frames(1);
                const auto name = play.button("evo.newcomer.name");
                std::vector<Vec2> presses{name.center(), {name.left() + 1, name.center().y}};
                if (touch)
                    presses.push_back({name.left() - 8, name.top() - 10});
                for (const auto at : presses) {
                    CAPTURE(at.x);
                    CAPTURE(at.y);
                    REQUIRE(
                        std::ranges::none_of(application.world().creatures(), [&](const evo::Creature &each) {
                            return evo::on_body(application, kinetra::SceneCamera{play.camera, {}}, at, each);
                        }));
                    const auto camera = play.camera;
                    if (touch)
                        play.input.touch_tap(1, at);
                    else
                        play.input.move_to(at).click();
                    play.frames(1);
                    REQUIRE(application.selected());
                    CHECK(application.selected()->id == id);
                    CHECK(application.camera_locked());
                    CHECK(play.camera.position == application.selected()->position);
                    play.frames(1);
                    application.clear_selection();
                    play.camera = camera;
                    application.zoom.observe(play.camera);
                    play.frames(1);
                }
                const Vec2 above{name.center().x, name.top() - 2};
                CHECK_FALSE(evo::pressed_name(application, kinetra::SceneCamera{play.camera, {}}, above, 0));
            }
}

TEST_CASE("a creature right under the pointer goes before a name around it (#615)") {
    for (const auto viewport : {Vec2{390, 844}, Vec2{1280, 800}}) {
        CAPTURE(viewport.x);
        Play play(with_lines({"YARA", "Zed", "SAMI", "KAI"}, graduate()), viewport);
        play.session->run_every_due_tick();
        auto &application = play.application();
        const auto stranger = [&]() -> std::optional<std::uint32_t> {
            const kinetra::SceneCamera eye{play.camera, {}};
            const auto panel = panel_of(play);
            const auto map = play.button("evo.hud.map");
            for (const auto &creature : play.world().creatures()) {
                const auto at = play.camera.world_to_screen(creature.position);
                const auto named = evo::pressed_name(application, eye, at, kinetra::min_touch_target);
                if (named && named != creature.id && !(panel && panel->bounds.contains(at)) &&
                    !map.contains(at) && application.creature_near(creature.position) == creature.id)
                    return creature.id;
            }
            return std::nullopt;
        };
        application.ups = 600;
        for (int frame = 0; frame < 360 && !stranger(); ++frame)
            play.frames(1);
        application.time().set_paused(true);
        play.frames(1);
        const auto met = stranger();
        REQUIRE(met);
        const auto &creatures = play.world().creatures();
        const auto creature = std::ranges::find(creatures, *met, &evo::Creature::id);
        play.input.touch_tap(1, play.camera.world_to_screen(creature->position));
        play.frames(1);
        REQUIRE(application.selected());
        CHECK(application.selected()->id == *met);
    }
}

TEST_CASE("a name under the map, the hand or a sheet leaves the press to them (#615)") {
    for (const auto viewport : {Vec2{390, 844}, Vec2{1280, 800}})
        for (const bool touch : {false, true})
            for (const std::string_view card : {"evo.hud.map", "hand", "evo.hud.statistics"}) {
                CAPTURE(viewport.x);
                CAPTURE(touch);
                CAPTURE(card);
                Play play(with_lines({"YARA"}, graduate()), viewport);
                auto &application = play.application();
                application.time().set_paused(true);
                application.statistics = card == "evo.hud.statistics";
                if (touch)
                    evo::testing::wake_touch(*play.session, play.input, play.camera,
                                             viewport / 2 + Vec2{0, 40});
                play.frames(2);
                application.clear_selection();
                const auto name = play.button("evo.newcomer.name").center();
                const bool hand = card == "hand";
                if (hand)
                    evo::testing::open_hand(*play.session, play.input, play.camera,
                                            viewport / 2 + Vec2{0, 40});
                const auto over = play.button(hand ? "evo.hand.menu" : card).center();
                play.camera.position += play.camera.screen_to_world(name) - play.camera.screen_to_world(over);
                play.frames(1);
                REQUIRE(evo::pressed_name(application, kinetra::SceneCamera{play.camera, {}}, over, 0));
                REQUIRE(evo::testing::hand_open(*play.session) == hand);
                if (touch)
                    play.input.touch_tap(1, over);
                else
                    play.input.move_to(over).click();
                play.frames(2);
                CHECK_FALSE(application.selected());
            }
}

TEST_CASE("the panel of a line lies free of GROUND's button, its legend and a chronicle with a named death, "
          "narrow and wide (#615, #632, #637)") {
    const std::vector<std::string> names{"YARA", std::string(24, 'W'), "Zed", "SAMI"};
    int shown_beside_legend = 0;
    for (const std::size_t lines : {1u, 4u}) {
        const auto layered = evo::testing::with_richness(
            with_lines({names.begin(), names.begin() + std::ptrdiff_t(lines)}, graduate()), {{0, 0}}, 0.5f);
        const auto &rules = layered.settings();
        const float end = rules.lifespan * evo::lifetime_of(layered.creatures()[0].body);
        const auto world = evo::testing::with_age(layered, 0, end - 3 * rules.tick_seconds);
        for (const auto viewport : windows) {
            Play play(world, viewport);
            auto &application = play.application();
            application.follow(world.creatures()[0].id);
            application.rename_selected("Tom");
            play.frames(6);
            REQUIRE(application.births_deaths().told().size() == 1);
            application.time().set_paused(true);
            application.set_view(evo::View::lab);
            application.toggle(evo::SeeLayer::ground);
            REQUIRE(application.sees(evo::SeeLayer::ground));
            for (const bool statistics : {false, true})
                for (const bool folded : {false, true}) {
                    CAPTURE(lines);
                    CAPTURE(viewport.x);
                    CAPTURE(statistics);
                    CAPTURE(folded);
                    application.statistics = statistics;
                    application.map_folded = folded;
                    play.frames(1);
                    CHECK(play.explained());
                    const auto panel = play.rect(panel_card);
                    if (!panel)
                        continue;
                    const evo::HandControls controls = evo::touch_controls();
                    const auto see = evo::see_row(application, viewport, &controls, evo::theme());
                    REQUIRE(see);
                    REQUIRE(see->ground);
                    ++shown_beside_legend;
                    CHECK_FALSE(overlap(*panel, see->bounds));
                    for (const auto &entry : play.session->explained().entries())
                        if (entry.card.starts_with("evo.lab.") || entry.card.starts_with("evo.hud.") ||
                            entry.card.starts_with("evo.chronicle.")) {
                            CAPTURE(entry.card);
                            CHECK_FALSE(overlap(*panel, entry.rect));
                        }
                }
        }
    }
    CHECK(shown_beside_legend >= 8);
}

namespace {
struct Overlaid {
    std::shared_ptr<kinetra_lab::GuideMemory> memory =
        kinetra_lab::guide_memory(std::make_shared<kinetra_lab::MemoryStore>(), "evo");
    std::unique_ptr<evo::Session> session;
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;

    Overlaid(evo::World world, kinetra::SceneView view) {
        memory->view = view;
        session = evo::create_session(std::move(world), memory, evo::stored_open_world_hunter());
        camera.viewport = {1280, 800};
        frame();
    }
    void frame() { session->advance(0, input.next_frame(), camera); }
};
}

TEST_CASE("over a body and its mark a line's name keeps its own card, and a press there follows the line, in "
          "every view (#615, #637)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(view_name);
        auto settings = evo::testing::calm(1, 20);
        settings.carcasses.on = true;
        evo::World world(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
        world.admit_line(still(), "YARA");
        world = evo::testing::with_last_days(world, {{0, evo::Cause::aged}});
        world.tick();
        REQUIRE(world.carcasses()->lying().size() == 1);
        const auto bearer = world.arrivals()[0]->first;
        for (std::size_t other = 0; other < world.creatures().size(); ++other)
            world = evo::testing::with_creature_at(world, other, {-11, -9 + 2 * float(other)});
        const auto body = world.carcasses()->lying()[0].position;
        std::size_t index = 0;
        while (world.creatures()[index].id != bearer)
            ++index;
        Vec2 place = body;
        std::unique_ptr<Overlaid> seen;
        std::optional<ui::Rect> name;
        Vec2 pixel;
        for (int step = 0; step < 4; ++step) {
            seen = std::make_unique<Overlaid>(evo::testing::with_creature_at(world, index, place), view);
            auto &application = seen->session->application();
            application.time().set_paused(true);
            application.clear_selection();
            seen->camera.position = body;
            seen->camera.pixels_per_unit = 40;
            application.zoom.observe(seen->camera);
            seen->frame();
            const kinetra::SceneCamera eye{seen->camera, view};
            pixel = kinetra_lab::testing::pixel_at(seen->camera, view, body);
            name.reset();
            for (const auto &entry : seen->session->explained().entries())
                if (entry.card == "evo.newcomer.name")
                    name = entry.rect;
            REQUIRE(name);
            const auto stands = kinetra_lab::testing::pixel_at(seen->camera, view, place);
            place = eye.ground(stands + pixel - name->center());
        }
        REQUIRE(name->contains(pixel));
        auto &application = seen->session->application();
        const kinetra::SceneCamera eye{seen->camera, view};
        REQUIRE_FALSE(evo::fallen_bodies(application, eye, evo::visible_floor(eye)).empty());
        const auto *top = ui::explained_at(seen->session->explained(), pixel, eye);
        REQUIRE(top);
        CHECK(top->card == "evo.newcomer.name");
        const Vec2 below{pixel.x, name->bottom() + 4};
        const auto *body_there = ui::explained_at(seen->session->explained(), below, eye);
        REQUIRE(body_there);
        CHECK(body_there->card == "evo.object.body_aged");
        seen->input.move_to(pixel).click();
        seen->frame();
        REQUIRE(application.selected());
        CHECK(application.selected()->id == bearer);
    }
}

TEST_CASE(
    "the card of a line that died out comes with its last bodies still on the ground, and they are gone "
    "a minute after KEEP WATCHING (#615, #637)") {
    for (const bool carcasses : {false, true}) {
        CAPTURE(carcasses);
        auto settings = evo::testing::calm(2, 20);
        settings.carcasses.on = carcasses;
        settings.lifespan = 1e5f;
        evo::World world(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
        world.admit_line(still(), "YARA");
        std::vector<evo::testing::LastDay> ends;
        for (std::size_t member = 2; member < world.creatures().size(); ++member)
            ends.push_back({member, evo::Cause::aged});
        Play play(evo::testing::with_last_days(world, ends));
        play.to_card();
        const auto of_line = [&] {
            return std::ranges::count(play.application().bodies(), evo::first_newcomer_tribe,
                                      &evo::Carcass::tribe);
        };
        CHECK(play.session->end_screen()->card == "evo.end.line_died_out");
        CHECK(of_line() == evo::newcomer_count);
        CHECK_MESSAGE(play.application().births_deaths().told().empty(),
                      "nobody gave the line a name in this run");
        CHECK(play.explained());
        const auto panel = panel_of(play);
        REQUIRE(panel);
        CHECK(panel->rows[0].words == "None left in the open world");
        const auto census = evo::census_panel(play.application());
        CHECK(std::ranges::count(census.tribes, evo::first_newcomer_tribe, &evo::CensusTribe::tribe) == 0);
        play.input.tap(Key::space);
        play.frames(2);
        CHECK_FALSE(play.session->end_screen());
        CHECK(of_line() == evo::newcomer_count);
        play.application().ups = 1200;
        const auto until = play.world().ticks() + std::uint64_t{61} * 60;
        while (play.world().ticks() < until)
            play.frames(1);
        CHECK(of_line() == 0);
        CHECK_FALSE(play.session->end_screen());
    }
}

TEST_CASE("GROUND lit in a run goes out in an open world without a ground and shows in one that has it "
          "(#615, #632)") {
    const auto text = evo::newcomer_text("Yara", evo::stored_open_world().creatures().front());
    const auto lit = evo::testing::with_richness(evo::testing::with_every_death(), {{0, 0}}, 0.5f);
    for (const bool ground : {false, true}) {
        CAPTURE(ground);
        Play play(lit);
        auto &application = play.application();
        application.set_view(evo::View::lab);
        application.toggle(evo::SeeLayer::ground);
        play.frames(1);
        REQUIRE(play.rect("evo.lab.see_ground"));
        kinetra_lab::MemoryStore store;
        if (ground)
            evo::saves::save_world(store, evo::testing::with_richness(evo::stored_open_world(), {}, 1),
                                   "20261226-120000");
        REQUIRE(evo::walk_in(application, text, &store).refused.empty());
        application.set_view(evo::View::lab);
        play.frames(1);
        const evo::HandControls controls = evo::touch_controls();
        const auto see = evo::see_row(application, {1280, 800}, &controls, evo::theme());
        REQUIRE(see);
        CHECK(application.sees(evo::SeeLayer::ground) == ground);
        CHECK(see->buttons.size() == (ground ? 6u : 5u));
        CHECK(see->ground.has_value() == ground);
        CHECK(play.rect("evo.lab.see_ground").has_value() == ground);
        CHECK(play.explained());
    }
}
