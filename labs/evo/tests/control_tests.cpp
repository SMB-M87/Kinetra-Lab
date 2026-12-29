#include "evo/configuration.h"
#include "evo/control.h"
#include "evo/destination.h"
#include "evo/graduates.h"
#include "evo/open_world.h"
#include "kinetra_lab/record.h"

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using MakeRun = std::function<std::unique_ptr<evo::ControlledRun>()>;

static_assert(kinetra_lab::RecordedRun<evo::ControlledRun>);

std::unique_ptr<evo::ControlledRun> settlers() {
    auto settings = evo::testing::bare(3, 0);
    settings.settling = true;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    settings.sense.radii = 64;
    settings.material_per_second = 4;
    settings.discovery_chance = 1;
    settings.fire_wood_seconds = 0.5f;
    settings.food_per_second = 2;
    settings.population_limit = 90;
    settings.night.on = true;
    settings.night.edge = 2;
    settings.night.day_seconds = 8;
    settings.night.night_seconds = 4;
    return std::make_unique<evo::ControlledRun>(6, std::vector<evo::Founder>{{evo::testing::chaser(), 0}},
                                                settings, evo::stored_open_world_hunter());
}

std::unique_ptr<evo::ControlledRun> open_world() {
    return std::make_unique<evo::ControlledRun>(evo::stored_open_world(), evo::stored_open_world_hunter());
}

struct SceneSeen {
    std::uint64_t tick{};
    evo::Story story;
    bool operator==(const SceneSeen &) const = default;
};

void see_scene(std::vector<SceneSeen> &scenes, evo::ControlledRun &run) {
    if (const auto *scene = run.application().scene(); scene && scene->seconds == 0)
        scenes.push_back({run.ticks(), scene->story});
}

struct Recorded {
    std::unique_ptr<evo::ControlledRun> run;
    kinetra::RunRecord record;
    std::vector<SceneSeen> scenes;
};

struct WatchedRun {
    evo::ControlledRun &run;
    std::vector<SceneSeen> scenes{};

    kinetra::TimeControl &time() { return run.time(); }
    std::uint64_t ticks() const { return run.ticks(); }
    std::uint64_t fingerprint() const { return run.fingerprint(); }
    const bool &quit_flag() const { return run.quit_flag(); }
    kinetra::ControlTarget target() { return run.target(); }
    void frame() {
        run.frame();
        see_scene(scenes, run);
    }
};

class Session {
  public:
    explicit Session(const MakeRun &make)
        : run_(make()),
          recorder_(file_, kinetra_lab::record_header(*run_, evo::record_kind, evo::record_version, 6, {})),
          interpreter_(kinetra_lab::recorded_target(*run_, &recorder_)) {
        run_->time().set_paused(true);
    }

    evo::Application &application() { return run_->application(); }
    const evo::World &world() { return application().world(); }

    std::string ask(const std::string &line, int most_frames = 20000) {
        interpreter_.submit(line);
        for (int frame = 0; frame < most_frames; ++frame) {
            const auto answers = interpreter_.drain();
            kinetra_lab::recorded_frame(*run_, &recorder_);
            see_scene(scenes_, *run_);
            if (!answers.empty())
                return answers.front();
        }
        return "no answer";
    }

    void done(const std::string &line) {
        const auto answer = ask(line);
        INFO(line);
        CHECK_MESSAGE(answer.starts_with(R"({"ok":true)"), answer);
    }

    Recorded end() {
        recorder_.end();
        std::istringstream in(file_.str());
        return {std::move(run_), kinetra::read_run_record(in, evo::record_kind), std::move(scenes_)};
    }

  private:
    std::unique_ptr<evo::ControlledRun> run_;
    std::vector<SceneSeen> scenes_;
    std::ostringstream file_;
    kinetra::RunRecorder recorder_;
    kinetra::ControlInterpreter interpreter_;
};

std::string at(kinetra::Vec2 point) {
    return ' ' + evo::number_word(point.x) + ' ' + evo::number_word(point.y);
}

void step_until(Session &session, const std::function<bool()> &reached, int most_steps = 200) {
    for (int step = 0; step < most_steps && !reached(); ++step)
        REQUIRE(session.ask("run-to " + std::to_string(session.world().ticks() + 40))
                    .starts_with(R"({"ok":true)"));
    REQUIRE(reached());
}

bool ready(Session &session, evo::HandTool tool) {
    const auto camp = std::ranges::find_if(session.world().camps(), [&](const evo::Camp &each) {
        return session.application().touch_refusal(tool, each.center).empty();
    });
    return camp != session.world().camps().end();
}

kinetra::Vec2 ready_camp(Session &session, evo::HandTool tool) {
    for (const auto &camp : session.world().camps())
        if (session.application().touch_refusal(tool, camp.center).empty())
            return camp.center;
    FAIL("no camp takes this tool");
    return {};
}

kinetra::Vec2 room_for_hunters(Session &session) {
    for (const auto &creature : session.world().creatures())
        if (session.application().touch_refusal(evo::HandTool::hunters, creature.position).empty())
            return creature.position;
    FAIL("no place takes hunters");
    return {};
}

Recorded played(const MakeRun &make) {
    Session session(make);
    session.done("rule food 2.5");
    session.done("rule mutation 0.25");
    session.done("rule speed 8");
    session.done("resume");
    step_until(session, [&] { return !session.world().camps().empty(); });
    for (const auto tool : {evo::HandTool::wood, evo::HandTool::stone, evo::HandTool::fire}) {
        step_until(session, [&] {
            if (ready(session, tool))
                return true;
            const auto camps = session.world().camps();
            if (std::ranges::any_of(camps, [](const evo::Camp &camp) { return camp.hearth; }))
                return false;
            for (const auto gift : {evo::HandTool::wood, evo::HandTool::stone})
                if (ready(session, gift))
                    session.done(evo::hand_command(gift, ready_camp(session, gift)));
            return false;
        });
        session.done(evo::hand_command(tool, ready_camp(session, tool)));
        session.done("step 5");
    }
    if (session.world().settings().night.on)
        session.done("rule hunters 3");
    session.done("hand food" + at(session.world().creatures().front().position));
    session.done("hand drought" + at(session.world().creatures().front().position));
    session.done("step 20");
    session.done(evo::hand_command(evo::HandTool::hunters, room_for_hunters(session)));
    session.done("rule speed 0.25");
    session.done("resume");
    session.done("run-to " + std::to_string(session.world().ticks() + 40));
    session.done("do evo.sections.systems");
    session.done("set evo.systems.grow_food off");
    session.done("step 40");
    session.done("rule reset");
    session.done("step 40");
    return session.end();
}

void replays(const Recorded &recorded, const MakeRun &make) {
    REQUIRE(recorded.record.commands.size() > 15);
    const auto again = make();
    const auto result = kinetra_lab::replay_run(*again, recorded.record, std::nullopt, nullptr);
    CHECK(result.passed());
    CHECK(result.frames == recorded.record.end);
    CHECK(again->fingerprint() == recorded.run->fingerprint());
    CHECK(again->ticks() == recorded.run->ticks());
}

void refused(evo::ControlledRun &run, const std::string &line, std::string_view reason) {
    kinetra::ControlInterpreter control(run.target());
    const auto before = run.fingerprint();
    const auto answer = control.execute(line).value_or("");
    INFO(line);
    CHECK_MESSAGE(answer.starts_with(R"({"ok":false)"), answer);
    CHECK_MESSAGE(answer.find(reason) != std::string::npos, answer);
    CHECK(run.fingerprint() == before);
}

}

TEST_CASE("a run with every tool and every rule replays frame by frame on a new world (#1203)") {
    replays(played(settlers), settlers);
}

TEST_CASE("a run with every tool and every rule replays frame by frame on the stored open world (#1203)") {
    replays(played(open_world), open_world);
}

TEST_CASE("a flood is a command: a recorded run replays it, and a second one is refused (#694)") {
    Session session(settlers);
    session.done("step 5");
    const auto place = session.world().creatures().front().position;
    session.done("hand flood" + at(place));
    REQUIRE(session.world().flood());
    CHECK(session.world().flood()->center == place);
    CHECK(session.world().tally().floods == 1);
    CHECK(session.ask("hand flood" + at(place)).find("A flood runs: 60 s to go.") != std::string::npos);
    session.done("step 15");
    const auto recorded = session.end();
    CHECK(std::ranges::count(recorded.record.commands, "hand flood" + at(place),
                             &kinetra::RunCommand::line) == 1);
    const auto again = settlers();
    CHECK(kinetra_lab::replay_run(*again, recorded.record, std::nullopt, nullptr).passed());
    CHECK(again->application().world().tally().floods == 1);
    CHECK(again->fingerprint() == recorded.run->fingerprint());
}

TEST_CASE("a move is a command: a recorded run replays it, and one that names no creature or no place is "
          "refused (#694)") {
    Session session(settlers);
    session.done("step 5");
    const auto id = session.world().creatures().front().id;
    const auto word = "hand move " + std::to_string(id);
    const auto half = session.world().settings().half_extents;
    std::optional<kinetra::Vec2> place;
    for (float x = 0; x < half.x && !place; x += 1)
        if (const kinetra::Vec2 there{x, half.y / 2};
            session.application().touch_refusal(evo::HandTool::move, there, id).empty())
            place = there;
    REQUIRE(place);
    session.done(word + at(*place));
    CHECK(session.world().creatures().front().position == *place);
    session.done("step 15");
    const auto recorded = session.end();
    CHECK(std::ranges::count(recorded.record.commands, word + at(*place), &kinetra::RunCommand::line) == 1);
    const auto again = settlers();
    CHECK(kinetra_lab::replay_run(*again, recorded.record, std::nullopt, nullptr).passed());
    CHECK(again->application().world().tally().moved == 1);
    CHECK(again->fingerprint() == recorded.run->fingerprint());

    const auto run = settlers();
    for (const auto &[line, reason] : std::vector<std::pair<std::string, std::string>>{
             {"hand move", "usage: hand move <creature> <x> <y>"},
             {"hand move 1 2", "usage: hand move <creature> <x> <y>"},
             {"hand move ada 1 2", "not a creature's number: ada"},
             {"hand move -1 1 2", "not a creature's number: -1"},
             {"hand move 1.5 1 2", "not a creature's number: 1.5"},
             {"hand move 99999999999 1 2", "not a creature's number: 99999999999"},
             {"hand move 4000000000 1 2", "This creature is gone."},
             {word + " 0 here", "not a number: here"},
             {word + " 900 0", "This lies outside the world."}})
        refused(*run, line, reason);
}

TEST_CASE("a newcomer sent by a command walks in, and the run replays with it (#615)") {
    const auto made = open_world();
    const auto code = evo::newcomer_text("", made->application().world().creatures().front());
    const auto newcomer = evo::read_newcomer("Yara II " + code);
    Session session(open_world);
    session.done("step 7");
    session.done(evo::send_command(newcomer));
    REQUIRE(session.world().arrivals()[0]);
    CHECK(session.world().arrivals()[0]->name == "Yara II");
    CHECK(session.world().tally().newcomers == evo::newcomer_count);
    session.done("step 120");
    const auto recorded = session.end();
    REQUIRE(recorded.record.commands.size() >= 3);
    const auto again = open_world();
    CHECK(kinetra_lab::replay_run(*again, recorded.record, std::nullopt, nullptr).passed());
    CHECK(again->fingerprint() == recorded.run->fingerprint());

    refused(*made, "send Yara", "usage: send <name> <code>");
    refused(*made, "send Yara EVO1-abc", "Invalid creature code");
    for (std::size_t line = 0; line < evo::newcomer_lines; ++line)
        made->application().send(newcomer);
    refused(*made, evo::send_command(newcomer), "no tribe left");
}

TEST_CASE("the documentary is a command: a recorded run replays it with the same scenes, and it changes no "
          "creature (#647)") {
    const auto film = [](bool on) {
        Session session(settlers);
        session.done("rule speed 8");
        if (on)
            session.done("documentary on");
        session.done("resume");
        step_until(session, [&] { return session.world().ticks() >= 480; });
        CHECK(session.application().documentary() == on);
        CHECK((session.application().scene() != nullptr) == on);
        session.done("hand food 1 1");
        CHECK_FALSE(session.application().documentary());
        if (on)
            session.done("documentary on");
        step_until(session, [&] { return session.world().ticks() >= 960; });
        return session.end();
    };
    const auto recorded = film(true), plain = film(false);
    CHECK(recorded.run->fingerprint() == plain.run->fingerprint());
    CHECK(std::ranges::count(recorded.record.commands, "documentary on", &kinetra::RunCommand::line) == 2);

    const auto again = settlers();
    WatchedRun watched{*again};
    CHECK(kinetra_lab::replay_run(watched, recorded.record, std::nullopt, nullptr).passed());
    CHECK(again->fingerprint() == recorded.run->fingerprint());
    CHECK(recorded.scenes.size() > 1);
    CHECK(watched.scenes == recorded.scenes);
    CHECK(plain.scenes.empty());
    const auto &filmed = recorded.run->application(), &shown = again->application();
    CHECK(shown.documentary());
    REQUIRE((filmed.scene() && shown.scene()));
    CHECK(shown.scene()->story == filmed.scene()->story);
    CHECK(shown.scene()->seconds == filmed.scene()->seconds);
    CHECK(shown.scene_place() == filmed.scene_place());

    for (const std::string line : {"documentary", "documentary maybe", "documentary on now"})
        refused(*again, line, "usage: documentary on|off");
    CHECK(again->application().documentary());
}

TEST_CASE("a line sent from the end of its run is one command, which replays the open world it left for "
          "(#615)") {
    auto line = evo::one_line_settings();
    line.food_per_second = 0;
    evo::ControlledRun window(7, evo::graduate_founders(evo::stored_schools()), line,
                              evo::stored_open_world_hunter());
    auto &application = window.application();
    application.ups = 600;
    for (int frame = 0; frame < 6000 && !application.run_end(); ++frame)
        window.frame();
    REQUIRE(application.run_end());
    application.ups = evo::Application::real_time_ups;
    const auto text = evo::leaving_text(application);
    REQUIRE(text);
    std::string command;
    application.executed = [&](std::string_view told) { command = told; };
    CHECK(evo::walk_in(application, *text, nullptr).refused.empty());
    REQUIRE(command.starts_with("send "));
    const auto entered = application.world().ticks();
    while (application.world().ticks() < entered + 300)
        window.frame();

    Session session(open_world);
    session.done(command);
    session.done("step 300");
    const auto recorded = session.end();
    CHECK(recorded.run->application().world().ticks() == application.world().ticks());
    CHECK(recorded.run->fingerprint() == window.fingerprint());
    const auto again = open_world();
    CHECK(kinetra_lab::replay_run(*again, recorded.record, std::nullopt, nullptr).passed());
    CHECK(again->fingerprint() == window.fingerprint());
}

TEST_CASE("each command Evo cannot obey is refused with its reason and changes nothing (#1203)") {
    const auto run = settlers();
    for (const auto &[line, reason] : std::vector<std::pair<std::string, std::string_view>>{
             {"rule", "usage: rule <name> <value> | rule reset"},
             {"rule food", "usage: rule <name> <value> | rule reset"},
             {"rule rain 1", "no rule rain"},
             {"rule food much", "not a number: much"},
             {"rule food nan", "not a number: nan"},
             {"rule food auto", "not a number: auto"},
             {"rule food 2.6", "food takes a share of the world's own growth from 0 to 2.5"},
             {"rule food -1", "food takes a share of the world's own growth from 0 to 2.5"},
             {"rule mutation 0.3", "mutation takes a chance from 0 to 0.25"},
             {"rule hunters 9", "hunters takes auto or a whole number from 0 to 8"},
             {"rule hunters 1.5", "hunters takes auto or a whole number from 0 to 8"},
             {"rule hunters -1", "hunters takes auto or a whole number from 0 to 8"},
             {"rule speed 3", "speed takes 0.125, 0.25, 0.5, 1, 2, 4 or 8"},
             {"hand food 1", "usage: hand <tool> <x> <y>"},
             {"hand rain 0 0", "no tool rain"},
             {"hand food 0 here", "not a number: here"},
             {"hand food 900 0", "This lies outside the world."},
             {"hand wood 0 0", "WOOD needs a camp"},
             {"hand stone 0 0", "STONE needs a camp"}})
        refused(*run, line, reason);

    evo::ControlledRun plain(1, evo::graduate_founders(evo::stored_schools()), evo::testing::bare(2, 0),
                             std::nullopt);
    refused(plain, "rule hunters 3", "hunters: this world has no nights");
    refused(plain, "hand hunters 0 0", "This world has no hunter to release.");
    refused(plain, "hand fire 0 0", "FIRE needs a world that settles");
}

TEST_CASE("a tool without a charge is refused until it refills (#1203)") {
    const auto run = settlers();
    kinetra::ControlInterpreter control(run->target());
    const auto &charges = run->application().charges();
    while (charges.left(evo::HandTool::food) > 0)
        REQUIRE(control.execute("hand food 0 0").value_or("").starts_with(R"({"ok":true)"));
    refused(*run, "hand food 0 0", "No charge left: the next comes in 10 s.");
}

TEST_CASE("only the commands that were obeyed reach the record (#1203)") {
    Session session(settlers);
    session.ask("rule food 9");
    session.done("rule food 2");
    session.ask("hand food 900 0");
    session.done("hand food 1.5 -2");
    const auto recorded = session.end();
    REQUIRE(recorded.record.commands.size() == 2);
    CHECK(recorded.record.commands[0].line == "rule food 2");
    CHECK(recorded.record.commands[1].line == "hand food 1.5 -2");
}

TEST_CASE(
    "in the window a touch that is refused changes nothing, and each that counts is told once (#1203)") {
    Session session(settlers);
    session.done("resume");
    step_until(session, [&] { return !session.world().camps().empty(); });
    session.done("pause");
    auto &application = session.application();
    std::vector<std::string> told;
    application.executed = [&](std::string_view line) { told.emplace_back(line); };
    const auto half = session.world().settings().half_extents;
    const std::vector<kinetra::Vec2> points{session.world().camps().front().center,
                                            {0, 0},
                                            half,
                                            {-half.x, half.y},
                                            {half.x + 1, 0},
                                            {0, -half.y - 100}};
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    std::size_t taken = 0, refusals = 0;
    for (int round = 0; round < 4; ++round)
        for (const auto tool : evo::hand_tools)
            for (const auto point : points) {
                CAPTURE(evo::hand_tool_label(tool));
                CAPTURE(point.x);
                CAPTURE(point.y);
                const bool refused = !application.touch_refusal(tool, point).empty();
                const auto before = application.world().fingerprint();
                told.clear();
                evo::Commands commands;
                commands.hand = evo::HandUse{tool, point};
                application.advance(0, commands, camera);
                if (refused) {
                    ++refusals;
                    CHECK(told.empty());
                    CHECK(application.world().fingerprint() == before);
                } else {
                    ++taken;
                    CHECK(told == std::vector<std::string>{evo::hand_command(tool, point)});
                    CHECK(application.world().fingerprint() != before);
                }
            }
    CHECK(taken > 5);
    CHECK(refusals > 20);
}
