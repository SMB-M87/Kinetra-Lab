#include "../src/cards.h"
#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/newcomer.h"
#include "evo/open_world.h"
#include "evo/presentation/end_screen.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/session.h"
#include "evo/presentation/theme.h"
#include "evo/run_end.h"
#include "evo/saves.h"

#include "hand_session.h"
#include "kinetra_lab/guide.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/settings_view.h>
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
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace {
namespace ui = kinetra::ui;
using evo::Ending;
using evo::Rung;
using kinetra::Key;
using kinetra::MouseButton;
using kinetra::SyntheticInput;
using kinetra::Vec2;

constexpr double frame_seconds = 1.0 / 60;
constexpr std::uint32_t seed = 7;
constexpr std::array<Vec2, 5> windows{{{360, 800}, {390, 844}, {412, 915}, {844, 390}, {1280, 800}}};

std::vector<evo::Founder> line_founders() {
    return evo::graduate_founders(evo::stored_schools());
}

evo::WorldSettings starving_line() {
    auto settings = evo::one_line_settings();
    settings.food_per_second = 0;
    settings.food_at_start = 0;
    return settings;
}

struct Play {
    explicit Play(Vec2 viewport = {1280, 800},
                  const std::shared_ptr<kinetra_lab::GuideMemory> &guide = nullptr)
        : session(evo::create_session(seed, line_founders(), starving_line(), guide)) {
        camera.viewport = viewport;
    }
    void frames(int count) {
        for (int done = 0; done < count; ++done)
            frame();
    }
    void frame() {
        auto shown = input.next_frame();
        shown.density = density;
        session->advance(frame_seconds, shown, camera);
    }
    void run_out() {
        auto &application = session->application();
        application.ups = 600;
        for (int frame = 0; frame < 3000 && !application.run_end(); ++frame)
            frames(1);
        REQUIRE(application.run_end());
        application.ups = evo::Application::real_time_ups;
    }
    void to_card() {
        run_out();
        for (int frame = 0; frame < 120 && !session->end_screen(); ++frame)
            frames(1);
        REQUIRE(session->end_screen());
    }
    void to_open_card() {
        to_card();
        frames(40);
        REQUIRE(session->end_screen());
    }
    ui::Rect button(std::string_view card) const {
        for (const auto &entry : session->explained().entries())
            if (entry.card == card)
                return entry.rect;
        FAIL("no " << card);
        return {};
    }
    bool shows(std::string_view card) const {
        return std::ranges::any_of(session->explained().entries(),
                                   [&](const auto &entry) { return entry.card == card; });
    }
    bool began_again() const {
        return !session->end_screen() && !session->application().run_end() &&
               session->application().world().ticks() < 10;
    }

    std::unique_ptr<evo::Session> session;
    kinetra::Camera2D camera;
    SyntheticInput input;
    float density{1};
};

evo::RunEnd ended_run(Ending ending, std::uint32_t generation) {
    evo::RunEnd end;
    end.ending = ending;
    end.tick = 34200;
    end.seed = 42;
    end.generation = generation;
    end.most_alive = 41;
    for (std::uint32_t id = 1; id <= 300; ++id)
        end.family.push_back({id, 0, id == 1 ? std::nullopt : std::optional<std::size_t>{(id - 2) / 2},
                              ending == Ending::died_out ? std::optional<std::uint64_t>{id} : std::nullopt});
    return end;
}

evo::Ladder climbed() {
    evo::World world(evo::one_line_settings(), 1, line_founders());
    evo::Ladder ladder;
    while (!ladder.reached(Rung::camp)) {
        world.tick();
        ladder.observe(world);
    }
    return ladder;
}

evo::Ladder climbed_when_loaded() {
    evo::World world(evo::one_line_settings(), 1, line_founders());
    while (world.tally().births == 0 || world.tally().fires_lit == 0)
        world.tick();
    evo::Ladder ladder;
    ladder.observe(world);
    return ladder;
}

const ui::EndTable &ladder_of(const ui::EndScreen &screen) {
    return std::get<ui::EndTable>(screen.sections.at(1));
}
}

TEST_CASE("TAB changes the view behind the card at the end of a run, and presses nothing on it") {
    auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    Play play({1280, 800}, guide);
    play.to_open_card();
    const auto camera = play.camera;
    const auto ticks = play.session->application().world().ticks();
    for (const auto mode :
         {kinetra::ViewMode::angled, kinetra::ViewMode::perspective, kinetra::ViewMode::flat}) {
        play.input.tap(Key::tab);
        play.frames(60);
        CHECK(guide->chosen_view->mode == mode);
        CHECK(guide->view.mode == mode);
        CHECK(play.session->end_screen());
        CHECK_FALSE(play.session->application().lab());
        CHECK(play.session->application().world().ticks() == ticks);
        CHECK(play.camera.position == camera.position);
        CHECK(play.camera.pixels_per_unit == camera.pixels_per_unit);
    }
    CHECK(play.session->request() == kinetra::SessionRequest::none);
}

TEST_CASE("the card of a win names what was won, by whom, when and at which generation (#1206)") {
    const auto settings = evo::regions_settings();
    const auto field = evo::end_screen_of(ended_run(Ending::field, 6), "SAMI", settings);
    CHECK(field.title == "THE FIELD STANDS");
    CHECK(field.subtitle == "Sami's line laid out its first field in 9:30, at generation 6.");
    CHECK(field.action == "AGAIN");
    CHECK(field.badge.empty());
    const auto river = evo::end_screen_of(ended_run(Ending::river, 22), "SAMI", settings);
    CHECK(river.title == "THE RIVER IS REACHED");
    CHECK(river.subtitle == "Sami's line reached the river in 9:30, at generation 22.");
    const auto &figures = std::get<ui::EndFigures>(field.sections.at(0)).figures;
    REQUIRE(figures.size() == 4);
    CHECK(figures[0].value == "9:30");
    CHECK(figures[1].value == "6");
    CHECK(figures[2].value == "41");
    CHECK(figures[3].value == "42");
}

TEST_CASE("the card of a loss tells how long the line lasted and its last step (#1206)") {
    const auto settings = evo::regions_settings();
    auto end = ended_run(Ending::died_out, 9);
    CHECK(evo::end_reason(end, "SAMI", settings) == "Lasted 9 generations.");
    end.ladder = climbed();
    CHECK(evo::end_reason(end, "SAMI", settings) == "Lasted 9 generations and reached CAMP.");
    end.generation = 1;
    CHECK(evo::end_reason(end, "SAMI", settings) == "Lasted 1 generation and reached CAMP.");
    end.generation = 0;
    CHECK(evo::end_reason(end, "SAMI", settings) == "It ended with its founder and reached CAMP.");
    const auto screen = evo::end_screen_of(end, "SAMI", settings);
    CHECK(screen.title == "SAMI'S LINE ENDED");
    CHECK(screen.action == "TRY AGAIN");
}

TEST_CASE("the ladder on the card has every step, CART and MINE too, dim where it was not reached (#1206)") {
    auto end = ended_run(Ending::field, 6);
    end.ladder = climbed();
    const auto large = evo::end_screen_of(end, "SAMI", evo::regions_settings());
    const auto &table = ladder_of(large);
    REQUIRE(table.rows.size() == 8);
    constexpr std::array<std::string_view, 8> names{"CHILD", "CAMP",   "FIRE", "HUT",
                                                    "FIELD", "ACROSS", "CART", "MINE"};
    for (std::size_t row = 0; row < names.size(); ++row) {
        const auto &reached = end.ladder.reached(evo::all_rungs[row]);
        CHECK(table.rows[row].cells[0] == names[row]);
        CHECK(table.rows[row].dim == !reached);
        CHECK((table.rows[row].cells[1] == "-") == !reached);
        if (reached)
            CHECK(table.rows[row].cells[2] == "GEN " + std::to_string(reached->generation.value()));
    }
    REQUIRE(table.view);
    const auto dry = evo::end_screen_of(end, "SAMI", evo::one_line_settings());
    CHECK_MESSAGE(ladder_of(dry).rows.size() == 7, "a meadow without a river has no ACROSS");
}

TEST_CASE("a step on the card has the time it was reached at, not the time of the end (#1206)") {
    auto end = ended_run(Ending::field, 6);
    end.ladder = climbed();
    const auto screen = evo::end_screen_of(end, "SAMI", evo::regions_settings());
    const auto &rows = ladder_of(screen).rows;
    CHECK(rows.at(0).cells == std::vector<std::string>{"CHILD", "0:05", "GEN 1"});
    CHECK(rows.at(1).cells == std::vector<std::string>{"CAMP", "0:28", "GEN 2"});
}

TEST_CASE("a step from before a world was loaded has no generation, and CHILD is told as earlier (#1206)") {
    auto end = ended_run(Ending::field, 6);
    end.ladder = climbed_when_loaded();
    const auto screen = evo::end_screen_of(end, "SAMI", evo::regions_settings());
    const auto &rows = ladder_of(screen).rows;
    CHECK(rows.at(0).cells == std::vector<std::string>{"CHILD", "EARLIER", ""});
    CHECK_FALSE(rows.at(0).dim);
    CHECK(rows.at(1).cells == std::vector<std::string>{"CAMP", "0:28", ""});
    CHECK_FALSE(rows.at(1).dim);
    CHECK(rows.at(7).cells == std::vector<std::string>{"MINE", "-", ""});
    CHECK(rows.at(7).dim);
}

TEST_CASE("each ending has the explain card of its own (#1206)") {
    const auto settings = evo::regions_settings();
    const auto card = [&](Ending ending) {
        return evo::end_screen_of(ended_run(ending, 6), "SAMI", settings).card;
    };
    CHECK(card(Ending::field) == "evo.end.field");
    CHECK(card(Ending::river) == "evo.end.river");
    CHECK(card(Ending::died_out) == "evo.end.died_out");
}

TEST_CASE("the ladder's words fit their columns, EARLIER beside a generation too (#1206)") {
    for (const auto viewport : windows) {
        CAPTURE(viewport.x);
        const kinetra::Input input;
        ui::FrameState state;
        const auto theme = evo::theme();
        const ui::Frame frame(input, theme, kinetra::DebugMenu::scale(viewport), state);
        const ui::Rect area{{0, 0}, viewport};
        auto end = ended_run(Ending::field, 22);
        end.ladder = climbed_when_loaded();
        auto screen = evo::end_screen_of(end, "SAMI", evo::regions_settings());
        auto &rows = std::get<ui::EndTable>(screen.sections.at(1)).rows;
        rows.at(5).cells = {"ACROSS", "61:01", "GEN 122"};
        evo::fit_end_screen(screen, frame, area);
        const auto layout = ui::end_screen_layout(frame, area, screen);
        const auto &columns = layout.tables.at(1).columns;
        REQUIRE(columns.size() == 3);
        for (const auto &row : rows)
            for (std::size_t cell = 0; cell < columns.size(); ++cell)
                CHECK_MESSAGE(ui::text_width(theme, ui::TextRole::body, row.cells[cell]) * frame.scale() <=
                                  columns[cell].size.x + 0.5f,
                              row.cells[cell]);
    }
}

TEST_CASE("the card and its three buttons fit from 360 wide to a phone on its side (#1206)") {
    for (const auto viewport : windows)
        for (const auto ending : {Ending::field, Ending::river, Ending::died_out}) {
            CAPTURE(viewport.x);
            const kinetra::Input input;
            ui::FrameState state;
            const auto theme = evo::theme();
            const ui::Frame frame(input, theme, kinetra::DebugMenu::scale(viewport), state);
            const ui::Rect area{{0, 0}, viewport};
            auto screen = evo::end_screen_of(ended_run(ending, 22), "SAMI", evo::regions_settings());
            evo::fit_end_screen(screen, frame, area);
            const auto layout = ui::end_screen_layout(frame, area, screen);
            CHECK(layout.card.left() >= 0);
            CHECK(layout.card.top() >= 0);
            CHECK(layout.card.right() <= viewport.x);
            CHECK(layout.card.bottom() <= viewport.y);
            CHECK(ui::text_width(theme, ui::TextRole::title, screen.title) * frame.scale() <=
                  layout.title.size.x);
            CHECK(layout.subtitle.size.y > 0);
            for (const auto &section : layout.sections)
                CHECK(section.size.y > 0);
            CHECK(layout.tables.at(1).rows.size() == 8);
            CHECK(layout.views.at(1).size.x > 100);
            CHECK(layout.views.at(1).size.y > 100);
            REQUIRE(layout.row.size() == 2);
            const std::array buttons{layout.action, layout.row[0], layout.row[1]};
            const std::array<std::string_view, 3> labels{screen.action, evo::look_label, evo::launcher_label};
            for (std::size_t index = 0; index < buttons.size(); ++index) {
                CHECK(buttons[index].left() >= layout.card.left());
                CHECK(buttons[index].right() <= layout.card.right());
                CHECK(buttons[index].size.x >= kinetra::min_touch_target);
                CHECK(buttons[index].size.x >
                      ui::text_width(theme, ui::TextRole::body, labels[index]) * frame.scale());
                if (index > 0)
                    CHECK(buttons[index].left() > buttons[index - 1].right());
                const Vec2 low = buttons[index].center() + Vec2{0, kinetra::min_touch_target / 2 - 1};
                CHECK(ui::touch_hit(buttons, low) == index);
                CHECK(low.y < viewport.y);
            }
        }
}

TEST_CASE("the four buttons fit from 360 wide up with every line's name, a long one as SEND (#615)") {
    std::vector<std::string> names{std::string(24, 'W')};
    for (std::uint32_t line = 0; line < 200; ++line)
        names.emplace_back(evo::line_name(line));
    for (const auto viewport : windows)
        for (const auto &name : names)
            for (const auto ending : {Ending::field, Ending::died_out}) {
                CAPTURE(viewport.x);
                CAPTURE(name);
                const kinetra::Input input;
                ui::FrameState state;
                const auto theme = evo::theme();
                const ui::Frame frame(input, theme, kinetra::DebugMenu::scale(viewport), state);
                const ui::Rect area{{0, 0}, viewport};
                auto screen = evo::end_screen_of(ended_run(ending, 22), "SAMI", evo::regions_settings());
                auto buttons = evo::end_buttons(name);
                REQUIRE(buttons.size() == 3);
                evo::fit_end_screen(screen, frame, area, buttons);
                const auto layout = ui::end_screen_layout(frame, area, screen);
                REQUIRE(layout.row.size() == 3);
                CHECK(buttons[2].label == (name.size() <= 4 || viewport.x >= 480 ? "SEND " + name : "SEND"));
                CHECK(buttons[0].label == (viewport.x < 480 ? "LAB" : "LOOK IN LAB"));
                std::vector<ui::Rect> places{layout.action};
                places.insert(places.end(), layout.row.begin(), layout.row.end());
                for (std::size_t index = 0; index < places.size(); ++index) {
                    CHECK(places[index].left() >= layout.card.left());
                    CHECK(places[index].right() <= layout.card.right());
                    CHECK(places[index].size.x >= kinetra::min_touch_target);
                    if (index > 0) {
                        CHECK(places[index].left() > places[index - 1].right());
                        CHECK(places[index].size.x >
                              ui::text_width(theme, ui::TextRole::body, buttons[index - 1].label) *
                                  frame.scale());
                    }
                    CHECK(ui::touch_hit(places, places[index].center() +
                                                    Vec2{0, kinetra::min_touch_target / 2 - 1}) == index);
                }
            }
}

TEST_CASE("SEND takes the line to the open world by a click, a tap and a near miss, on a phone too (#615)") {
    for (const auto viewport : {Vec2{390, 844}, Vec2{1280, 800}})
        for (const int way : {0, 1, 2}) {
            CAPTURE(viewport.x);
            CAPTURE(way);
            Play play(viewport);
            play.to_open_card();
            auto &application = play.session->application();
            const std::string name(application.line_name());
            const auto send = play.button("evo.end.send").center();
            const Vec2 near{0, kinetra::min_touch_target / 2 - 1};
            if (way == 0)
                play.input.move_to(send).click();
            else
                play.input.touch_tap(1, way == 1 ? send : send + near);
            play.frames(1);
            CHECK_FALSE(play.session->end_screen());
            CHECK(play.session->request() == kinetra::SessionRequest::none);
            const auto &world = application.world();
            CHECK(world.settings().habitat == evo::Habitat::open);
            REQUIRE(world.arrivals()[0]);
            CHECK(world.arrivals()[0]->name == name);
            REQUIRE(application.selected());
            CHECK(application.selected()->id == world.arrivals()[0]->first);
            CHECK(play.camera.position == application.selected()->position);
            CHECK(play.camera.pixels_per_unit == evo::Application::line_zoom);
            const auto ticks = world.ticks();
            play.frames(60);
            CHECK(world.ticks() > ticks + 50);
            CHECK(application.selected());
            CHECK_FALSE(play.session->end_screen());
            CHECK_FALSE(play.shows("evo.end.send"));
        }
}

TEST_CASE("a refusal stands on the card with its reason, and every other button still works (#615)") {
    for (const auto viewport : windows) {
        CAPTURE(viewport.x);
        auto guide = std::make_shared<kinetra_lab::GuideMemory>();
        auto full = evo::stored_open_world();
        for (std::size_t line = 0; line < evo::newcomer_lines; ++line)
            full.admit_line(line_founders().front(), "Zed");
        REQUIRE_FALSE(evo::saves::save_world(*guide->store, full, "20261225-120000").empty());
        Play play(viewport, guide);
        play.to_open_card();
        auto &application = play.session->application();
        const auto before = application.world().fingerprint();
        for (int press = 0; press < 2; ++press) {
            play.input.move_to(play.button("evo.end.send").center()).click();
            play.frames(2);
            REQUIRE(play.session->end_screen());
            const auto &screen = *play.session->end_screen();
            REQUIRE(screen.sections.size() == 3);
            const auto &lines = std::get<ui::EndNotes>(screen.sections.back()).lines;
            REQUIRE(lines.size() == 1);
            CHECK(lines.front() == std::string(application.line_name()) +
                                       " cannot walk in: this world has no tribe left for another line.");
            CHECK_MESSAGE(play.button("evo.end.refused").size.y > 0, "the reason is in sight");
        }
        CHECK(application.world().fingerprint() == before);
        CHECK(application.run_end());
        CHECK(ui::unexplained(play.session->explained(), play.session->cards()).empty());
        play.input.tap(Key::space);
        play.frames(1);
        CHECK(play.began_again());
    }
}

TEST_CASE("a full world of your own refuses with its numbers, in sight beside every button (#615)") {
    evo::WorldSettings crowded;
    crowded.habitat = evo::Habitat::open;
    crowded.founders = evo::WorldSettings{}.population_limit - 7;
    const evo::World full(crowded, 3, line_founders());
    REQUIRE(full.creatures().size() == static_cast<std::size_t>(crowded.founders));
    for (const auto viewport : windows) {
        CAPTURE(viewport.x);
        auto guide = std::make_shared<kinetra_lab::GuideMemory>();
        REQUIRE_FALSE(evo::saves::save_world(*guide->store, full, "20261225-120000").empty());
        Play play(viewport, guide);
        play.to_open_card();
        play.input.move_to(play.button("evo.end.send").center()).click();
        play.frames(2);
        REQUIRE(play.session->end_screen());
        const auto &lines = std::get<ui::EndNotes>(play.session->end_screen()->sections.back()).lines;
        REQUIRE(lines.size() == 1);
        CHECK(lines.front() ==
              std::string(play.session->application().line_name()) +
                  " cannot walk in: this world has no room for 8 more: " + std::to_string(crowded.founders) +
                  " of at most " + std::to_string(crowded.population_limit) + " live here.");
        const auto reason = play.button("evo.end.refused");
        CHECK(reason.size.y > 0);
        for (const std::string_view card :
             {"evo.end.try_again", "evo.end.lab", "evo.end.launcher", "evo.end.send"}) {
            CAPTURE(card);
            const auto button = play.button(card);
            CHECK(button.left() >= 0);
            CHECK(button.right() <= viewport.x);
            CHECK(button.bottom() <= viewport.y);
            CHECK(reason.bottom() <= button.top());
        }
        CHECK(play.session->application().one_line());
    }
}

TEST_CASE("after SEND the line's own end has its own card, and it starts nothing again (#615)") {
    Play play;
    play.to_open_card();
    auto &application = play.session->application();
    evo::WorldSettings brief;
    brief.lifespan = 5;
    auto newcomer = evo::read_newcomer(evo::newcomer_text("Yara", *application.leaver()));
    newcomer.founder.brain = evo::Brain(evo::BrainKind::reflex,
                                        std::vector<float>(evo::gene_count_of(evo::BrainKind::reflex), 0.f));
    application.send_to(evo::stored_open_world(brief), evo::stored_open_world_hunter(), newcomer);
    play.frames(1);
    CHECK_FALSE(play.session->end_screen());
    application.ups = 1200;
    for (int frame = 0; frame < 3000 && !play.session->end_screen(); ++frame)
        play.frames(1);
    application.ups = evo::Application::real_time_ups;
    REQUIRE(play.session->end_screen());
    CHECK(play.session->end_screen()->title == "YARA'S LINE DIED OUT");
    play.frames(40);
    CHECK(play.shows("evo.end.go_on"));
    CHECK(play.shows("evo.end.launcher"));
    for (const std::string_view card : {"evo.end.send", "evo.end.lab", "evo.end.try_again"}) {
        CAPTURE(card);
        CHECK_FALSE(play.shows(card));
    }
    CHECK(ui::unexplained(play.session->explained(), play.session->cards()).empty());
    const auto ended = application.world().ticks();
    play.input.tap(Key::enter);
    play.frames(60);
    CHECK_FALSE(play.session->end_screen());
    CHECK(application.world().ticks() > ended + 50);
    REQUIRE(application.newcomers().size() == 1);
    CHECK(application.newcomers()[0].ended == ended);
}

TEST_CASE("the tree marks the living, and the cross stands at the last of the shown to die (#1206)") {
    std::vector<evo::Kin> family{{1, 0, {}, 50}, {2, 1, 0, 90}, {4, 1, 0, {}}, {5, 2, 1, 80}};
    const auto nodes = evo::family_nodes(family);
    REQUIRE(nodes.size() == 4);
    CHECK_FALSE(nodes[0].marked);
    CHECK(nodes[2].marked);
    CHECK(nodes[3].parent == std::size_t{1});
    family[2].died = 70;
    const auto places = ui::tree_rows({{0, 0}, {100, 100}}, evo::family_nodes(family));
    const auto last = evo::last_to_die(family, places);
    REQUIRE(last);
    CHECK(places[*last].node == 1);
    CHECK_FALSE(evo::last_to_die(family, {}));
    const auto shown =
        ui::tree_rows({{0, 0}, {100, 100}}, evo::family_nodes(ended_run(Ending::field, 9).family));
    CHECK(shown.front().node == 0);
    CHECK(shown.size() <= 12u * 9u);
}

TEST_CASE("the family tree draws a line from the second parent too, and gold leads to the living through "
          "either (#638)") {
    const std::vector<evo::Kin> family{{1, 0, {}, 50}, {2, 1, 0, 90}, {3, 1, 0, 90}, {4, 2, 1, {}, 2}};
    const auto nodes = evo::family_nodes(family);
    CHECK_FALSE(nodes[0].marked);
    CHECK_FALSE(nodes[1].marked);
    CHECK(nodes[2].marked);
    const auto places = ui::tree_rows({{0, 0}, {100, 100}}, nodes);
    REQUIRE(places.size() == 4);
    CHECK(std::ranges::all_of(places, &ui::TreePlace::marked));
    const auto lines = evo::second_lines(family, places);
    REQUIRE(lines.size() == 1);
    CHECK(places[lines[0].first].node == 2);
    CHECK(places[lines[0].second].node == 3);
    CHECK(evo::second_lines(family, std::span(places).last(1)).empty());
}

TEST_CASE("the family tree puts a child of two generations one row below the parent that carried it, and its "
          "card says so (#638)") {
    const std::vector<evo::Kin> family{
        {1, 0, {}, {}}, {2, 1, 0, {}}, {3, 1, 0, {}}, {4, 2, 1, {}}, {5, 3, 2, {}, 3}};
    const auto places = ui::tree_rows({{0, 0}, {100, 100}}, evo::family_nodes(family));
    REQUIRE(places.size() == family.size());
    std::vector<float> height(family.size());
    for (const auto &place : places)
        height[place.node] = place.cell.center().y;
    const float row = height[1] - height[0];
    REQUIRE(row > 0);
    CHECK(height[4] == doctest::Approx(height[2] + row));
    CHECK(height[4] == doctest::Approx(height[3]));
    const auto lines = evo::second_lines(family, places);
    REQUIRE(lines.size() == 1);
    CHECK(places[lines[0].first].node == 3);
    CHECK(places[lines[0].second].node == 4);
    const auto cards = evo::evo_cards();
    const auto *card = cards.find("evo.end.tree");
    REQUIRE(card);
    CHECK(card->what.find("one row below the parent that carried it") != std::string_view::npos);
}

TEST_CASE("gold leads through the second parent of a dead ancestor, and not to one whose children all died "
          "(#638)") {
    const std::vector<evo::Kin> family{{1, 0, {}, 50},   {2, 0, {}, 60},   {3, 0, {}, 60},
                                       {4, 1, 0, 90, 1}, {5, 1, 0, 95, 2}, {6, 2, 3, {}}};
    const auto places = ui::tree_rows({{0, 0}, {100, 100}}, evo::family_nodes(family));
    REQUIRE(places.size() == family.size());
    for (const auto &place : places) {
        CAPTURE(place.node);
        CHECK(place.marked == (place.node != 2 && place.node != 4));
    }
}

TEST_CASE("the last picture stands a second, and the card takes no press for half a second more (#1206)") {
    Play play;
    play.run_out();
    const auto ticks = play.session->application().world().ticks();
    int held = 0;
    while (!play.session->end_screen() && held < 120) {
        play.input.tap(Key::space);
        play.frames(1);
        ++held;
    }
    CHECK(held >= 59);
    CHECK(held <= 61);
    CHECK(play.session->application().world().ticks() == ticks);
    play.input.tap(Key::space).move_to({20, 400}).click();
    play.frames(1);
    play.input.touch_down(1, {20, 400});
    play.frames(25);
    CHECK(play.session->end_screen());
    play.frames(10);
    play.input.touch_up(1);
    play.frames(2);
    CHECK_MESSAGE(play.session->end_screen(), "a finger laid down before the card opened presses nothing");
    play.input.touch_tap(2, {20, 400});
    play.frames(1);
    CHECK(play.began_again());
}

TEST_CASE("every key, the gamepad's A, a click and a tap start the run again (#1206)") {
    const auto starts = [](auto press) {
        Play play;
        play.to_open_card();
        press(play);
        play.frames(1);
        CHECK(play.began_again());
        CHECK_MESSAGE(play.session->application().seed() == seed, "TRY AGAIN keeps the seed");
        CHECK(play.session->request() == kinetra::SessionRequest::none);
        play.frames(30);
        CHECK(play.session->application().world().ticks() > 20);
    };
    SUBCASE("Space") {
        starts([](Play &play) { play.input.tap(Key::space); });
    }
    SUBCASE("Enter") {
        starts([](Play &play) { play.input.tap(Key::enter); });
    }
    SUBCASE("gamepad A") {
        starts([](Play &play) { play.input.tap(Key::pad_a); });
    }
    SUBCASE("Space with the pointer resting on LAUNCHER") {
        starts([](Play &play) {
            play.input.move_to(play.button("evo.end.launcher").center());
            play.frames(1);
            play.input.tap(Key::space);
        });
    }
    SUBCASE("a click on the button") {
        starts([](Play &play) { play.input.move_to(play.button("evo.end.try_again").center()).click(); });
    }
    SUBCASE("a tap on the button") {
        starts([](Play &play) { play.input.touch_tap(1, play.button("evo.end.try_again").center()); });
    }
    SUBCASE("a click beside the card") {
        starts([](Play &play) { play.input.move_to({20, 400}).click(); });
    }
}

TEST_CASE("LOOK IN LAB hides the card while the world goes on, and PLAY brings it back (#1206)") {
    Play play({390, 844});
    play.to_open_card();
    auto &application = play.session->application();
    const auto ticks = application.world().ticks();
    const Vec2 near{0, kinetra::min_touch_target / 2 - 1};
    play.input.touch_tap(1, play.button("evo.end.lab").center() + near);
    play.frames(1);
    CHECK_FALSE(play.session->end_screen());
    CHECK(application.lab());
    CHECK(application.seed() == seed);
    play.frames(60);
    CHECK(application.world().ticks() > ticks + 50);
    CHECK_FALSE(play.session->end_screen());
    const auto then = application.world().ticks();
    application.set_view(evo::View::play);
    play.frames(2);
    CHECK(play.session->end_screen());
    CHECK(application.world().ticks() == then);
    play.input.tap(Key::space);
    play.frames(1);
    CHECK_MESSAGE(play.session->end_screen(), "the card locks again when it returns");
    play.frames(40);
    play.input.tap(Key::space);
    play.frames(1);
    CHECK(play.began_again());
}

TEST_CASE("LAUNCHER leaves the run, by a click and by a tap that just misses it (#1206)") {
    for (const bool touch : {false, true}) {
        Play play({360, 800});
        play.to_open_card();
        const auto launcher = play.button("evo.end.launcher").center();
        if (touch)
            play.input.touch_tap(1, launcher + Vec2{0, kinetra::min_touch_target / 2 - 1});
        else
            play.input.move_to(launcher).click();
        play.frames(1);
        CHECK(play.session->request() == kinetra::SessionRequest::menu);
        CHECK(play.session->end_screen());
    }
}

TEST_CASE("a tap that just misses LAUNCHER leaves the run while a key goes down (Kinetra#731)") {
    Play play({360, 800});
    play.to_open_card();
    play.input.press(Key::d).touch_tap(1, play.button("evo.end.launcher").center() +
                                              Vec2{0, kinetra::min_touch_target / 2 - 1});
    play.frames(1);
    CHECK(play.session->request() == kinetra::SessionRequest::menu);
    CHECK(play.session->end_screen());
}

TEST_CASE(
    "a finger that just misses a toolbar button starts no new run while a key goes down (Kinetra#731)") {
    for (const float x : {20.f, kinetra::SettingsOverlay::help_rect().center().x, 112.f})
        for (const float density : {1.f, 2.f}) {
            CAPTURE(x);
            CAPTURE(density);
            const float y =
                kinetra::SettingsOverlay::toolbar_height / 2 + density * kinetra::min_touch_target / 2 - 2;
            const auto aimed = kinetra::SettingsOverlay::toolbar_at({x, y}, kinetra::Device::touch, density);
            REQUIRE(aimed);
            Play play({360, 800});
            play.to_open_card();
            play.density = density;
            play.input.press(Key::d).touch_tap(1, {x, y});
            play.frames(3);
            CHECK(play.session->end_screen());
            CHECK(play.session->explaining() == (aimed == kinetra::ToolbarButton::help));
        }
}

TEST_CASE("no input reaches the world or the hand behind the card (#1206)") {
    Play play;
    play.to_card();
    auto &application = play.session->application();
    const auto before = application.world().fingerprint();
    const auto zoom = play.camera.pixels_per_unit;
    const auto position = play.camera.position;
    play.input.move_to({20, 400}).click(MouseButton::right).tap(Key::two).scroll(3);
    play.frames(1);
    play.input.press(Key::d).press(Key::space);
    play.frames(10);
    CHECK(application.world().fingerprint() == before);
    CHECK_FALSE(application.world().tally().touched());
    CHECK_FALSE(evo::testing::hand_open(*play.session));
    CHECK(play.camera.pixels_per_unit == zoom);
    CHECK(play.camera.position == position);
}

TEST_CASE("the hand's menu closes when the run ends, and stays closed behind the card and after it (#694)") {
    Play play;
    play.frames(1);
    auto &application = play.session->application();
    application.ups = 600;
    bool open = false;
    for (int frame = 0; frame < 3000 && !application.run_end(); ++frame) {
        if (!evo::testing::hand_open(*play.session)) {
            play.input.move_to({900, 150}).click(MouseButton::right);
            play.frames(1);
        }
        open = evo::testing::hand_open(*play.session);
        play.frames(1);
    }
    REQUIRE(application.run_end());
    REQUIRE(open);
    REQUIRE_FALSE(play.session->end_screen());
    CHECK_FALSE(evo::testing::hand_open(*play.session));
    application.ups = evo::Application::real_time_ups;
    for (int frame = 0; frame < 120 && !play.session->end_screen(); ++frame)
        play.frames(1);
    REQUIRE(play.session->end_screen());
    play.frames(40);
    play.input.move_to(play.button("evo.end.lab").center()).click();
    play.frames(2);
    REQUIRE_FALSE(play.session->end_screen());
    CHECK_FALSE(evo::testing::hand_open(*play.session));
}

TEST_CASE("the settings open over the card, and neither they nor the guide start a new run (#1206)") {
    Play play;
    play.to_open_card();
    play.input.move_to({20, 12}).click();
    play.frames(1);
    CHECK(play.session->end_screen());
    play.input.tap(Key::enter);
    play.frames(1);
    CHECK_MESSAGE(play.session->end_screen(), "the open panel has the keys");
    play.input.press(Key::control);
    play.frames(1);
    play.input.release(Key::control);
    play.frames(2);
    CHECK(play.session->end_screen());
    play.input.move_to(kinetra::SettingsOverlay::help_rect().center()).click();
    play.frames(1);
    REQUIRE(play.session->explaining());
    play.input.move_to(play.button("evo.end.tree").center()).click();
    play.frames(60);
    CHECK(play.session->end_screen());
    REQUIRE(play.session->shown_card());
    CHECK(play.session->shown_card()->id == "evo.end.tree");
}

TEST_CASE("a click and a tap on GIF over the card each save one GIF and start no new run (#498)") {
    auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    guide->gif = std::make_shared<kinetra_lab::GifPress>();
    Play play({1280, 800}, guide);
    play.to_open_card();
    const auto gif = kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown).center();
    play.input.move_to(gif).click();
    play.frames(1);
    CHECK(guide->gif->take());
    play.frames(2);
    play.input.touch_tap(1, gif);
    play.frames(1);
    CHECK(guide->gif->take());
    play.frames(2);
    CHECK_FALSE(guide->gif->take());
    CHECK(play.session->end_screen());
}

TEST_CASE(
    "a slow tap on GIF over the card, one that just misses it with a key down and a drag off it start no "
    "new run, and `?` still explains (#498, Kinetra#731)") {
    const auto gif = kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown).center();
    auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    guide->gif = std::make_shared<kinetra_lab::GifPress>();
    Play play({360, 800}, guide);
    play.to_open_card();
    const auto again = play.button("evo.end.try_again").center();
    play.input.touch_down(1, gif);
    play.frames(30);
    play.input.touch_up(1);
    play.frames(3);
    CHECK(guide->gif->take());
    CHECK(play.session->end_screen());
    play.input.press(Key::d).touch_tap(2, gif + Vec2{0, kinetra::min_touch_target / 2 - 2});
    play.frames(3);
    CHECK(guide->gif->take());
    CHECK(play.session->end_screen());
    play.input.release(Key::d).touch_down(3, gif);
    play.frames(2);
    play.input.touch_move(3, again);
    play.frames(2);
    play.input.touch_up(3);
    play.frames(3);
    CHECK_FALSE(guide->gif->take());
    CHECK(play.session->end_screen());
    play.input.move_to(gif).press_button(MouseButton::left);
    play.frames(2);
    play.input.move_to(again);
    play.frames(2);
    play.input.release_button(MouseButton::left);
    play.frames(3);
    CHECK(guide->gif->take());
    CHECK(play.session->end_screen());
    play.input.touch_tap(4, kinetra::SettingsOverlay::help_rect().center());
    play.frames(3);
    CHECK_FALSE(guide->gif->take());
    CHECK(play.session->explaining());
    CHECK(play.session->end_screen());
}

TEST_CASE("the panel over the card explains itself and takes its presses, at every density (#1206)") {
    for (const float density : {1.f, 2.f})
        for (const auto viewport : {Vec2{390, 844}, Vec2{1280, 800}, Vec2{2560, 1600}}) {
            CAPTURE(density);
            CAPTURE(viewport.x);
            Play play(viewport);
            play.density = density;
            play.to_open_card();
            CHECK(play.shows("evo.settings.settings_button"));
            play.input.move_to({20, 12}).click();
            play.frames(2);
            CHECK(play.shows("evo.settings.panel"));
            CHECK(ui::unexplained(play.session->explained(), play.session->cards()).empty());
            play.input.move_to(play.button("evo.settings.resume").center()).click();
            play.frames(2);
            CHECK_FALSE(play.shows("evo.settings.panel"));
            CHECK(play.session->end_screen());
            play.input.tap(Key::space);
            play.frames(1);
            CHECK(play.began_again());
        }
}

TEST_CASE("the next run is drawn from its founder in the frame of the press (#1206)") {
    Play play;
    play.to_open_card();
    play.camera.position = {500, 500};
    play.input.tap(Key::space);
    play.frames(1);
    REQUIRE(play.began_again());
    const auto &application = play.session->application();
    CHECK(application.following_line());
    CHECK(play.camera.position == application.world().creatures().front().position);
    CHECK(play.camera.pixels_per_unit == evo::Application::line_zoom);
}

TEST_CASE("every part of the card has its own explain card (#1206)") {
    for (const auto viewport : windows) {
        CAPTURE(viewport.x);
        Play play(viewport);
        play.to_card();
        play.frames(1);
        CHECK(ui::unexplained(play.session->explained(), play.session->cards()).empty());
        for (const auto card :
             {"evo.end.died_out", "evo.end.figures", "evo.end.ladder", "evo.end.tree", "evo.end.try_again",
              "evo.end.lab", "evo.end.launcher", "evo.line.child", "evo.line.cart", "evo.line.mine"})
            CHECK_MESSAGE(play.shows(card), card);
        for (const auto card : {"evo.end.field", "evo.end.river", "evo.end.again"})
            CHECK(play.session->cards().contains(card));
    }
}

TEST_CASE("a film runs past an ending without a card (#1206)") {
    Play play;
    play.session->run_every_due_tick();
    play.run_out();
    const auto ticks = play.session->application().world().ticks();
    play.frames(120);
    CHECK_FALSE(play.session->end_screen());
    CHECK(play.session->application().world().ticks() >= ticks + 110);
}

TEST_CASE("the debug menu's RESTART takes the card away with the run that ended (#1206)") {
    Play play;
    play.to_open_card();
    play.session->application().restart();
    play.frames(1);
    CHECK_FALSE(play.session->end_screen());
    CHECK(play.session->application().seed() == seed + 1);
}

TEST_CASE("a second run that ends stands its own second, and its card locks anew (#1206)") {
    Play play;
    play.to_open_card();
    play.input.tap(Key::space);
    play.frames(1);
    REQUIRE(play.began_again());
    play.run_out();
    play.frames(55);
    CHECK_FALSE(play.session->end_screen());
    play.frames(10);
    REQUIRE(play.session->end_screen());
    play.input.tap(Key::space);
    play.frames(1);
    CHECK(play.session->end_screen());
    play.frames(40);
    play.input.tap(Key::space);
    play.frames(1);
    CHECK(play.began_again());
}

TEST_CASE("the press that starts the next run does nothing in its world (#1206)") {
    Play play;
    play.to_open_card();
    auto &application = play.session->application();
    SUBCASE("a click held and moved") {
        play.input.move_to(play.button("evo.end.try_again").center()).press_button(MouseButton::left);
        play.frames(1);
        REQUIRE(play.began_again());
        for (int moved = 1; moved <= 10; ++moved) {
            play.input.move_to(Vec2{640, 400} + Vec2{4, 3} * static_cast<float>(moved));
            play.frames(1);
        }
        play.input.release_button(MouseButton::left);
    }
    SUBCASE("a tap") {
        play.input.touch_down(1, play.button("evo.end.try_again").center());
        play.frames(3);
        play.input.touch_up(1);
    }
    SUBCASE("Space held") {
        play.input.press(Key::space);
        play.frames(30);
        play.input.release(Key::space);
    }
    SUBCASE("Space, after the settings were open over the card") {
        play.input.move_to({20, 12}).click();
        play.frames(2);
        play.input.press(Key::control);
        play.frames(1);
        play.input.release(Key::control);
        play.frames(2);
        REQUIRE(play.session->end_screen());
        play.input.move_to({20, 400}).tap(Key::space);
    }
    play.frames(5);
    REQUIRE_FALSE(play.session->end_screen());
    CHECK_FALSE(application.run_end());
    CHECK(application.following_line());
    CHECK_FALSE(application.time().paused());
    CHECK_FALSE(application.world().tally().touched());
}

TEST_CASE("the title of a loss holds the name of every line, also at 360 wide (#1206)") {
    const kinetra::Input input;
    const auto theme = evo::theme();
    const Vec2 viewport{360, 800};
    ui::FrameState state;
    const ui::Frame frame(input, theme, kinetra::DebugMenu::scale(viewport), state);
    const ui::Rect area{{0, 0}, viewport};
    for (std::uint32_t line = 0; line < 200; ++line) {
        const auto name = evo::line_name(line);
        CAPTURE(name);
        auto screen = evo::end_screen_of(ended_run(Ending::died_out, 22), name, evo::one_line_settings());
        evo::fit_end_screen(screen, frame, area);
        const auto layout = ui::end_screen_layout(frame, area, screen);
        CHECK(ui::text_width(theme, ui::TextRole::title, screen.title) * frame.scale() <=
              layout.title.size.x);
    }
}

TEST_CASE(
    "a run from the maze that reaches the river is won on its card, with ACROSS still to climb (#1206)") {
    auto session = evo::create_session(1, line_founders(), evo::regions_settings(evo::Region::maze));
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    SyntheticInput input;
    auto &application = session->application();
    application.ups = 6000;
    while (!application.run_end() && application.world().seconds() < 3600)
        session->advance(frame_seconds, input.next_frame(), camera);
    REQUIRE(application.run_end());
    for (int frame = 0; frame < 90; ++frame)
        session->advance(frame_seconds, input.next_frame(), camera);
    REQUIRE(session->end_screen());
    const auto &screen = *session->end_screen();
    CHECK(screen.title == "THE RIVER IS REACHED");
    CHECK(screen.action == "AGAIN");
    const auto shown = [&](std::string_view card) {
        return std::ranges::any_of(session->explained().entries(),
                                   [&](const auto &entry) { return entry.card == card; });
    };
    CHECK(shown("evo.end.river"));
    CHECK(shown("evo.end.again"));
    CHECK_FALSE(shown("evo.end.try_again"));
    const auto &rows = ladder_of(screen).rows;
    REQUIRE(rows.size() == 8);
    CHECK(rows[5].cells.front() == "ACROSS");
    CHECK(rows[5].dim);
    CHECK(rows[5].cells.at(1) == "-");
    session->application().play_again();
    CHECK(application.seed() == 2);
    CHECK(application.world().settings().start == evo::Region::maze);
}
