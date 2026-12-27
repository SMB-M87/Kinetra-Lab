#include "dotio/application.h"
#include "dotio/difficulty.h"
#include "dotio/ghost.h"
#include "dotio/presentation/ghost_view.h"
#include "dotio/presentation/record_file.h"
#include "dotio/presentation/replay_file.h"
#include "dotio/presentation/session.h"
#include "dotio/presentation/settings_file.h"
#include "dotio/record.h"
#include "dotio/zoom.h"

#include "kinetra_lab/guide.h"
#include "kinetra_lab/storage.h"
#include "kinetra_lab/testing/explain_session.h"

#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>

using dotio::Difficulty;
using kinetra::Key;
using kinetra::Vec2;
using kinetra_lab::testing::rect_of;

namespace {

constexpr std::uint32_t seed = 42;
constexpr auto hard = static_cast<std::size_t>(Difficulty::hard);
constexpr std::string_view ghost_switch = "dotio.settings.best_run_ghost";

std::string kept_run() {
    std::ifstream in(DOTIO_TEST_DATA "/replay-v3-seed-42.txt");
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

dotio::Record record_of_kept_run() {
    const auto opening = dotio::open_replay(kept_run());
    REQUIRE(opening.replay);
    return {.seconds_survived = float(opening.replay->last_tick - opening.replay->first_tick) / 60.f,
            .kills = opening.replay->kills,
            .date = "2026-12-20"};
}

void keep_record(kinetra_lab::Store &store, Difficulty difficulty, const dotio::Record &record) {
    dotio::RecordBook book;
    book.set(difficulty, record);
    REQUIRE(dotio::save_records(store, book));
}

std::shared_ptr<kinetra_lab::MemoryStore> store_with(const std::string &text,
                                                     Difficulty difficulty = Difficulty::hard) {
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    REQUIRE(store->write(dotio::best_replay_entry(difficulty), text));
    keep_record(*store, difficulty, record_of_kept_run());
    return store;
}

struct Played {
    std::shared_ptr<kinetra_lab::Store> store;
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;
    std::unique_ptr<dotio::Session> session;

    explicit Played(std::shared_ptr<kinetra_lab::Store> kept, std::uint32_t maze = seed,
                    std::size_t difficulty = hard, Vec2 viewport = {1280, 720})
        : store(std::move(kept)) {
        camera.viewport = viewport;
        camera.pixels_per_unit = dotio::initial_zoom;
        input.move_to({viewport.x / 2, viewport.y * 0.8f});
        session = dotio::create_session(maze, difficulty, kinetra_lab::guide_memory(store, "dotio"));
    }
    void run(int frames) {
        for (int frame = 0; frame < frames; ++frame)
            session->advance(1.0 / 60, input.next_frame(), camera);
    }
    bool shown() const { return session->best_run_ghost().shown(); }
    void outlive_the_kept_run() {
        const auto longer = record_of_kept_run().seconds_survived + 2;
        auto &world = session->application().simulation();
        for (int frame = 0; frame < 60 * 180 && !session->end_screen(); ++frame) {
            if (world.survival_seconds() < double(longer))
                world.get_player().health = world.get_player().max_health;
            run(1);
        }
        REQUIRE(session->end_screen());
    }
    void play_again() {
        for (int frame = 0; frame < 600 && session->end_screen(); ++frame) {
            if (frame % 60 == 59)
                input.tap(Key::enter);
            run(1);
        }
        REQUIRE_FALSE(session->end_screen());
        CHECK(session->seed() == seed);
    }
    void press_switch() {
        input.tap(Key::control);
        run(2);
        const auto row = rect_of(*session, ghost_switch);
        REQUIRE(row);
        input.move_to(row->center()).click();
        run(1);
        input.move_to({camera.viewport.x / 2, camera.viewport.y * 0.8f});
        input.tap(Key::control);
        run(2);
    }
};

}

TEST_CASE("the best run's ghost shows only in its own maze at its own difficulty (#1120)") {
    const auto text = kept_run();
    const auto shows = [](std::shared_ptr<kinetra_lab::Store> store, std::uint32_t maze,
                          Difficulty difficulty) {
        Played played(std::move(store), maze, static_cast<std::size_t>(difficulty));
        played.run(20);
        CHECK(played.session->best_run_ghost().running() == played.shown());
        return played.shown();
    };
    CHECK(shows(store_with(text), seed, Difficulty::hard));
    CHECK_FALSE(shows(store_with(text), seed + 1, Difficulty::hard));
    CHECK_FALSE(shows(store_with(text), seed, Difficulty::medium));
    CHECK_FALSE(shows(store_with(text, Difficulty::medium), seed, Difficulty::medium));
    CHECK_FALSE(shows(std::make_shared<kinetra_lab::MemoryStore>(), seed, Difficulty::hard));
}

TEST_CASE("a best run of an older version or a damaged file shows no ghost and stays as it is (#1120)") {
    const auto older = [](char version) {
        auto run = kept_run();
        const auto at = run.find("dotio-replay 3");
        REQUIRE(at != std::string::npos);
        run[at + 13] = version;
        return run;
    };
    for (const auto &text : {older('1'), older('2'), kept_run().substr(0, 2000), std::string("no replay")}) {
        const auto store = store_with(text);
        Played played(store);
        played.run(20);
        CHECK_FALSE(played.shown());
        CHECK(store->read(dotio::best_replay_entry(Difficulty::hard)) == text);
    }
}

TEST_CASE("BEST RUN GHOST hides the ghost at once, brings it back in step and is saved (#1120)") {
    const auto store = store_with(kept_run());
    {
        Played played(store);
        played.run(120);
        REQUIRE(played.shown());
        CHECK(dotio::saved_ghost(*store));
        played.press_switch();
        CHECK_FALSE(played.shown());
        CHECK_FALSE(dotio::saved_ghost(*store));
        CHECK(dotio::saved_difficulty(*store) == hard);
        played.run(60);
        CHECK_FALSE(played.session->best_run_ghost().running());
    }
    Played again(store);
    again.run(60);
    CHECK_FALSE(again.session->best_run_ghost().running());
    again.press_switch();
    again.run(30);
    CHECK(again.shown());
    CHECK(dotio::saved_ghost(*store));
}

TEST_CASE("the switch stands on the settings panel within a phone and a desktop window (#1120)") {
    for (const Vec2 viewport : {Vec2{1280, 720}, Vec2{390, 844}}) {
        CAPTURE(viewport.x);
        Played played(store_with(kept_run()), seed, hard, viewport);
        played.run(2);
        played.input.tap(Key::control);
        played.run(2);
        const auto panel = rect_of(*played.session, "dotio.settings.panel");
        const auto row = rect_of(*played.session, ghost_switch);
        REQUIRE(panel);
        REQUIRE(row);
        CHECK(panel->left() >= 0);
        CHECK(panel->top() >= 0);
        CHECK(panel->right() <= viewport.x);
        CHECK(panel->bottom() <= viewport.y);
        CHECK(row->top() >= panel->top());
        CHECK(row->bottom() <= panel->bottom());
    }
}

TEST_CASE("a session's round is the same with the ghost, without it and with nothing kept (#1120)") {
    Played with(store_with(kept_run())), off(store_with(kept_run())),
        none(std::make_shared<kinetra_lab::MemoryStore>());
    REQUIRE(dotio::save_ghost(*off.store, false));
    off.session = dotio::create_session(seed, hard, kinetra_lab::guide_memory(off.store, "dotio"));
    for (auto *played : {&with, &off, &none})
        played->input.press(Key::d).press_button(kinetra::MouseButton::left);
    for (int frame = 0; frame < 400; ++frame) {
        for (auto *played : {&with, &off, &none})
            played->run(1);
        CAPTURE(frame);
        const auto expected = none.session->application().fingerprint();
        REQUIRE(with.session->application().fingerprint() == expected);
        REQUIRE(off.session->application().fingerprint() == expected);
    }
    CHECK(with.shown());
    CHECK_FALSE(off.shown());
}

TEST_CASE("a new best is saved while the ghost plays the old one, and is the next round's ghost (#1120)" *
          doctest::test_suite("long")) {
    const auto old = kept_run();
    const auto store = store_with(old);
    Played played(store);
    played.run(30);
    REQUIRE(played.shown());
    const auto before = played.session->best_run_ghost().best_seconds();
    played.outlive_the_kept_run();
    CHECK_FALSE(played.shown());
    const auto saved = store->read(dotio::best_replay_entry(Difficulty::hard));
    REQUIRE(saved);
    CHECK(*saved != old);
    played.play_again();
    played.run(5);
    CHECK(played.shown());
    const auto opened = dotio::open_replay(*saved);
    REQUIRE(opened.replay);
    CHECK(played.session->best_run_ghost().best_seconds() ==
          doctest::Approx(double(opened.replay->last_tick) / 60));
    CHECK(played.session->best_run_ghost().best_seconds() != before);
}

TEST_CASE("an older run that is not the current record shows no ghost, and its file stays (#1120)") {
    auto longer = record_of_kept_run(), killer = longer;
    longer.seconds_survived = 300;
    killer.kills += 1;
    for (const auto &record : {longer, killer}) {
        const auto store = store_with(kept_run());
        keep_record(*store, Difficulty::hard, record);
        Played played(store);
        played.run(20);
        CHECK_FALSE(played.session->best_run_ghost().running());
        CHECK(store->read(dotio::best_replay_entry(Difficulty::hard)) == kept_run());
    }
}

TEST_CASE("a new record without a replay gives the next round no ghost (#1120)" *
          doctest::test_suite("long")) {
    const auto store = store_with(kept_run());
    Played played(store);
    played.run(30);
    REQUIRE(played.shown());
    played.session->application().debug = true;
    played.run(5);
    played.session->application().debug = false;
    played.outlive_the_kept_run();
    const auto record = dotio::load_records(*store).book.best(Difficulty::hard);
    REQUIRE(record);
    REQUIRE(record->seconds_survived > record_of_kept_run().seconds_survived);
    CHECK(store->read(dotio::best_replay_entry(Difficulty::hard)) == kept_run());
    played.play_again();
    played.run(20);
    CHECK_FALSE(played.session->best_run_ghost().running());
}

TEST_CASE("the line over the round counts the kills ahead of or behind the best run (#1120)") {
    CHECK(dotio::ghost_standing(3) == "3 KILLS AHEAD OF YOUR BEST");
    CHECK(dotio::ghost_standing(1) == "1 KILL AHEAD OF YOUR BEST");
    CHECK(dotio::ghost_standing(-1) == "1 KILL BEHIND YOUR BEST");
    CHECK(dotio::ghost_standing(-12) == "12 KILLS BEHIND YOUR BEST");
    CHECK(dotio::ghost_standing(0).empty());
}

TEST_CASE("a damaged number in the best run's file does not end the round (#1120)") {
    for (const std::string number : {"7fc00000", "7f800000", "7f7fffff"}) {
        CAPTURE(number);
        auto damaged = kept_run();
        const auto at = damaged.find("command 0 go ");
        REQUIRE(at != std::string::npos);
        damaged.replace(at + 13, 8, number);
        Played played(store_with(damaged));
        CHECK_NOTHROW(played.run(90));
        CHECK_FALSE(played.shown());
        CHECK(played.session->application().ticks_total() >= 80);
    }
}
