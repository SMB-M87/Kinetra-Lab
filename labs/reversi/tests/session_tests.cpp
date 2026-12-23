#include "reversi/presentation/end_screen.h"
#include "reversi/presentation/game_files.h"
#include "reversi/presentation/games_screen.h"
#include "reversi/presentation/ladder_file.h"
#include "reversi/presentation/layout.h"
#include "reversi/presentation/pace.h"
#include "reversi/presentation/screen.h"
#include "reversi/presentation/session.h"
#include "reversi/presentation/theme.h"
#include "reversi/testing/positions.h"
#include "reversi/testing/throwing_store.h"

#include "kinetra_lab/guide.h"
#include "kinetra_lab/storage.h"
#include "kinetra_lab/testing/touch_session.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/simulation/log.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

using namespace reversi;
using kinetra::Vec2;
using kinetra_lab::testing::TouchSession;
using reversi::testing::sq;
namespace ui = kinetra::ui;

namespace {
constexpr Vec2 desktop{1280, 800}, phone{390, 844};

struct Player {
    std::unique_ptr<Session> session;
    TouchSession touch;
    Layout layout;

    Player(Vec2 viewport, MatchSettings settings, bool calm = false)
        : Player(viewport, settings, memory(calm)) {}
    Player(Vec2 viewport, MatchSettings settings, std::shared_ptr<kinetra_lab::Store> store)
        : Player(viewport, settings, kinetra_lab::guide_memory(std::move(store), "reversi")) {}
    Player(Vec2 viewport, MatchSettings settings, const std::shared_ptr<kinetra_lab::GuideMemory> &guide)
        : session(create_session(settings, guide)), touch{.session = *session, .camera = {}},
          layout(layout_for(viewport)) {
        touch.camera.viewport = viewport;
        touch.frames(1);
    }
    static std::shared_ptr<kinetra_lab::GuideMemory> memory(bool calm) {
        auto made = std::make_shared<kinetra_lab::GuideMemory>();
        made->accessibility->calm = calm;
        return made;
    }
    const Table &table() const { return session->table(); }
    void wait(double seconds) { touch.frames(static_cast<int>(seconds / touch.step) + 1); }
    void reach_end_screen() {
        int frames = 0;
        while (!session->end_screen()) {
            REQUIRE(++frames < 1000);
            touch.frames(1);
        }
    }
    void click(Vec2 point) {
        touch.input.move_to(point).click();
        touch.frames(1);
    }
    void tap(Vec2 point) {
        touch.input.touch_tap(1, point);
        touch.frames(1);
    }
    Vec2 center(Square square) const { return layout.square(square).center(); }
    int unexplained() const {
        const auto missing = ui::unexplained(session->explained(), session->cards());
        for (const auto &entry : missing)
            MESSAGE("no card for '" << entry.card << "'");
        return static_cast<int>(missing.size());
    }
};

template <class Press> void play_a_game(Player &player, Press press) {
    int frames = 0;
    while (player.table().stage() != Stage::over) {
        REQUIRE(++frames < 100000);
        if (player.table().stage() == Stage::choosing) {
            const auto before = player.table().match().moves().size();
            press(player.center(static_cast<Square>(std::countr_zero(player.table().match().choices()))));
            REQUIRE(player.table().match().moves().size() == before + 1);
        } else {
            player.touch.frames(1);
        }
    }
}
void give_up_a_game(Player &player) {
    if (player.table().stage() == Stage::over) {
        player.touch.input.tap(kinetra::Key::r);
        player.touch.frames(1);
    }
    REQUIRE(player.table().stage() == Stage::choosing);
    player.click(player.center(static_cast<Square>(std::countr_zero(player.table().match().choices()))));
    player.click(player.layout.give_up.center());
    REQUIRE(player.table().match().given_up());
}

class StoreThatFills final : public kinetra_lab::Store {
  public:
    bool full{};

  private:
    std::optional<std::string> load(const std::string &name) const override { return kept_.read(name); }
    bool save(const std::string &name, std::string_view text) override {
        return !full && kept_.write(name, text);
    }
    void erase(const std::string &name) override { kept_.remove(name); }
    std::vector<kinetra_lab::StoreEntry> list() const override { return kept_.entries(); }

    kinetra_lab::MemoryStore kept_;
};

int frames_until_answered(Player &player) {
    int frames = 0;
    while (player.table().stage() == Stage::thinking) {
        REQUIRE(++frames < 2000);
        player.touch.frames(1);
    }
    return frames;
}
}

TEST_CASE("a whole game is played by mouse, by tap, and gives the same game") {
    const MatchSettings settings{.seed = 4};
    Player mouse(desktop, settings), finger(phone, settings);
    play_a_game(mouse, [&](Vec2 point) { mouse.click(point); });
    play_a_game(finger, [&](Vec2 point) { finger.tap(point); });
    CHECK(mouse.table().match().moves() == finger.table().match().moves());
    CHECK(mouse.session->status().find(" to ") != std::string::npos);
}

TEST_CASE("a whole game that holds passes is played by mouse and by tap") {
    struct Passes {
        std::uint32_t seed;
        int own, others;
        std::size_t moves;
    };
    for (const auto &[seed, own, others, moves] : {Passes{1, 0, 5, 39}, Passes{7, 1, 0, 61}}) {
        CAPTURE(seed);
        const MatchSettings settings{.seed = seed};
        Player mouse(desktop, settings), finger(phone, settings);
        play_a_game(mouse, [&](Vec2 point) { mouse.click(point); });
        play_a_game(finger, [&](Vec2 point) { finger.tap(point); });
        for (const Player *player : {&mouse, &finger}) {
            const Match &played = player->table().match();
            CHECK(played.moves().size() == moves);
            CHECK(finished(played.position()));
            Match again(settings);
            int own_passes = 0, other_passes = 0;
            for (const Move move : played.moves()) {
                if (move == pass_move)
                    ++(again.turn() == Turn::human ? own_passes : other_passes);
                again.play(move);
            }
            CHECK(own_passes == own);
            CHECK(other_passes == others);
        }
    }
}

TEST_CASE("the game is the same at any frame rate") {
    Player fast(desktop, {.seed = 4}), slow(desktop, {.seed = 4});
    slow.touch.step = 0.25;
    play_a_game(fast, [&](Vec2 point) { fast.click(point); });
    play_a_game(slow, [&](Vec2 point) { slow.click(point); });
    CHECK(fast.table().match().moves() == slow.table().match().moves());
}

TEST_CASE("NEW GAME answers a click, a tap and R") {
    Player player(phone, {.seed = 4});
    const auto seed = [&] { return player.table().match().settings().seed; };
    const auto place = [&] {
        player.tap(player.center(sq("d3")));
        REQUIRE(player.table().match().moves().size() == 1);
    };
    place();
    player.click(player.layout.new_game.center());
    CHECK(player.table().match().moves().empty());
    CHECK(seed() == 5);
    place();
    player.tap(player.layout.new_game.center());
    CHECK(player.table().match().moves().empty());
    CHECK(seed() == 6);
    place();
    player.touch.input.tap(kinetra::Key::r);
    player.touch.frames(1);
    CHECK(player.table().match().moves().empty());
    CHECK(seed() == 7);
}

TEST_CASE("PLAY WHITE and PLAY BLACK start a game in the other color, by mouse and tap, and it is kept") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    for (const Vec2 viewport : {desktop, phone, Vec2{320, 568}, Vec2{844, 390}}) {
        CAPTURE(viewport.x);
        Player player(viewport, {.seed = 4}, store);
        player.click(player.layout.swap_color.center());
        CHECK(player.table().match().settings().human == Side::white);
        CHECK(player.table().match().settings().seed == 5);
        CHECK(player.table().stage() == Stage::thinking);
        CHECK(saved_color(*store) == Side::white);
        CHECK(player.session->sounds().size() == 1);
        player.touch.input.tap(kinetra::Key::r);
        player.touch.frames(1);
        CHECK(player.table().match().settings().human == Side::white);
        player.tap(player.layout.swap_color.center());
        CHECK(player.table().match().settings().human == Side::black);
        CHECK(saved_color(*store) == Side::black);
    }
}

TEST_CASE("a finished game is on the ladder once, and still there after a restart") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    Ladder expected;
    for (const Side human : {Side::black, Side::white}) {
        Player player(phone, {.seed = 4, .human = human}, store);
        CHECK(player.session->ladder() == expected);
        play_a_game(player, [&](Vec2 point) { player.tap(point); });
        player.touch.frames(30);
        const auto result = player.table().match().result();
        REQUIRE(result);
        expected.record(Opponent::random, *result);
        CHECK(player.session->ladder() == expected);
        CHECK(load_ladder(*store).ladder == expected);
        player.tap(player.layout.give_up.center());
        CHECK(player.session->ladder() == expected);
    }
    CHECK(expected.tally(Opponent::random).games() == 2);
}

TEST_CASE("a game that ends in the frame that starts the next one counts") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    bool seen = false;
    for (std::uint32_t seed = 0; seed < 40 && !seen; ++seed) {
        Player player(desktop, {.seed = seed}, store);
        while (player.table().stage() != Stage::over && !seen) {
            const bool last = player.table().match().position().empty() != 0 &&
                              std::popcount(player.table().match().position().empty()) == 1;
            if (player.table().stage() == Stage::choosing) {
                player.click(
                    player.center(static_cast<Square>(std::countr_zero(player.table().match().choices()))));
            } else if (last && player.table().stage() == Stage::thinking) {
                const int before = player.session->ladder().tally(Opponent::random).games();
                player.touch.step = 10;
                player.touch.input.tap(kinetra::Key::r);
                player.touch.frames(1);
                CHECK(player.table().match().moves().empty());
                CHECK(player.session->ladder().tally(Opponent::random).games() == before + 1);
                seen = true;
            } else {
                player.touch.frames(1);
            }
        }
    }
    CHECK(seen);
}

TEST_CASE("GIVE UP loses the game that is under way, and does nothing without one") {
    for (const Vec2 viewport : {desktop, phone, Vec2{320, 568}, Vec2{844, 390}}) {
        CAPTURE(viewport.x);
        const auto store = std::make_shared<kinetra_lab::MemoryStore>();
        Player player(viewport, {.seed = 4, .opponent = Opponent::greedy}, store);
        player.tap(player.layout.give_up.center());
        CHECK(player.session->sounds().empty());
        CHECK(player.table().stage() == Stage::choosing);
        player.tap(player.center(sq("d3")));
        REQUIRE(player.table().stage() == Stage::thinking);
        player.tap(player.layout.give_up.center());
        CHECK(player.table().stage() == Stage::over);
        CHECK(status_line(player.table()) == "You gave up, GREEDY wins");
        CHECK(player.session->ladder().tally(Opponent::greedy) == Tally{.lost = 1});
        CHECK(load_ladder(*store).ladder == player.session->ladder());
        player.touch.frames(60);
        CHECK(player.table().match().moves().size() == 1);
        player.touch.input.tap(kinetra::Key::r);
        player.touch.frames(1);
        CHECK(player.table().stage() == Stage::choosing);
        CHECK(player.table().match().settings().opponent == Opponent::greedy);
        CHECK(player.session->ladder().tally(Opponent::greedy) == Tally{.lost = 1});
    }
}

TEST_CASE("a game you give up ends on the end screen with one lost sound, and a press there is a rematch") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    Player player(phone, {.seed = 4, .opponent = Opponent::greedy, .human = Side::white}, store);
    while (player.table().stage() != Stage::choosing)
        player.touch.frames(1);
    player.tap(player.center(static_cast<Square>(std::countr_zero(player.table().match().choices()))));
    player.tap(player.layout.give_up.center());
    REQUIRE(player.table().match().given_up());
    std::size_t lost = 0;
    for (int frame = 0; frame < 240; ++frame) {
        player.touch.frames(1);
        for (const Moment &moment : player.session->effects().moments())
            lost += moment.kind == MomentKind::lost ? 1 : 0;
    }
    CHECK(lost == 1);
    REQUIRE(player.session->end_screen() != nullptr);
    CHECK(player.session->end_screen()->title == "YOU GAVE UP");
    CHECK(player.session->end_screen()->action == "REMATCH");
    CHECK(player.session->end_screen()->sections.size() == 3);
    CHECK(player.unexplained() == 0);
    player.tap(phone / 2);
    CHECK(player.session->end_screen() == nullptr);
    CHECK(player.table().match().settings() ==
          MatchSettings{.seed = 5, .opponent = Opponent::greedy, .human = Side::white});
    CHECK(player.session->ladder().tally(Opponent::greedy) == Tally{.lost = 1});
}

TEST_CASE("a finger that went down on PLAY WHITE in one game changes no color in the next") {
    Player player(phone, {.seed = 4});
    player.touch.input.touch_down(1, player.layout.swap_color.center());
    player.touch.frames(2);
    player.touch.input.tap(kinetra::Key::r);
    player.touch.frames(1);
    REQUIRE(player.table().match().settings().seed == 5);
    player.touch.input.touch_up(1);
    player.touch.frames(2);
    CHECK(player.table().match().settings() == MatchSettings{.seed = 5});
    player.tap(player.layout.swap_color.center());
    CHECK(player.table().match().settings().human == Side::white);
}

TEST_CASE("a game left for a new one is not on the ladder") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    Player player(desktop, {.seed = 4}, store);
    for (const Vec2 button : {player.layout.new_game.center(), player.layout.swap_color.center()}) {
        player.click(player.center(sq("d3")));
        REQUIRE(player.table().match().under_way());
        player.click(button);
        CHECK(player.table().match().moves().empty());
    }
    CHECK(player.session->ladder() == Ladder{});
    CHECK_FALSE(store->read(ladder_entry));
}

TEST_CASE("results still count in the run when the store keeps nothing") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    const std::string newer = R"({"format": "reversi.ladder", "version": 2, "data": {}})";
    store->write(ladder_entry, newer);
    Player player(desktop, {.seed = 4}, store);
    for (int game = 1; game <= 2; ++game) {
        player.click(player.center(static_cast<Square>(std::countr_zero(player.table().match().choices()))));
        player.click(player.layout.give_up.center());
        CHECK(player.session->ladder().tally(Opponent::random).lost == game);
        player.click(player.layout.new_game.center());
    }
    CHECK(store->read(ladder_entry) == newer);
}

TEST_CASE("two windows that share their data keep each other's results") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    Player first(desktop, {.seed = 4, .opponent = Opponent::greedy}, store);
    Player second(phone, {.seed = 9, .opponent = Opponent::greedy}, store);
    give_up_a_game(first);
    give_up_a_game(second);
    CHECK(second.session->ladder().tally(Opponent::greedy) == Tally{.lost = 2});
    give_up_a_game(first);
    CHECK(first.session->ladder().tally(Opponent::greedy) == Tally{.lost = 3});
    CHECK(load_ladder(*store).ladder.tally(Opponent::greedy) == Tally{.lost = 3});
}

TEST_CASE("a result that could not be saved stays on the ladder when a later one is saved") {
    const auto store = std::make_shared<StoreThatFills>();
    Player player(desktop, {.seed = 4, .opponent = Opponent::greedy}, store);
    give_up_a_game(player);
    REQUIRE(player.session->ladder().tally(Opponent::greedy) == Tally{.lost = 1});
    store->full = true;
    give_up_a_game(player);
    REQUIRE(player.session->ladder().tally(Opponent::greedy) == Tally{.lost = 2});
    store->full = false;
    give_up_a_game(player);
    CHECK(player.session->ladder().tally(Opponent::greedy) == Tally{.lost = 3});
}

TEST_CASE("results that could not be saved reach the file once, with the next result that is saved") {
    const auto store = std::make_shared<StoreThatFills>();
    Player player(desktop, {.seed = 4, .opponent = Opponent::greedy}, store);
    store->full = true;
    give_up_a_game(player);
    give_up_a_game(player);
    CHECK(load_ladder(*store).ladder == Ladder{});
    store->full = false;
    for (const int lost : {3, 4}) {
        give_up_a_game(player);
        CHECK(load_ladder(*store).ladder.tally(Opponent::greedy) == Tally{.lost = lost});
        CHECK(player.session->ladder() == load_ladder(*store).ladder);
    }
}

TEST_CASE("the ladder shows its seven lines wherever the layout has room, else folded in four, else one") {
    Player player(phone, {.seed = 4});
    int whole = 0, folded = 0, single = 0;
    const auto look_at = [&](Vec2 window) {
        CAPTURE(window.x);
        CAPTURE(window.y);
        player.touch.camera.viewport = window;
        player.touch.frames(1);
        const auto &entries = player.session->explained().entries();
        const auto shown = std::ranges::find(entries, "reversi.hud.ladder", &ui::ExplainEntry::card);
        REQUIRE(shown != entries.end());
        const ui::Rect room = layout_for(window).insight;
        const float least = least_ladder_line * kinetra::DebugMenu::scale(window);
        const bool all = room.size.y >= least * ladder_lines;
        const bool fold = !all && room.size.y >= least * folded_ladder_lines &&
                          room.size.x >= folded_ladder_width * kinetra::DebugMenu::scale(window);
        REQUIRE(shown->rect.size.y <= room.size.y);
        REQUIRE((shown->rect.size.y >= 6 * least) == all);
        REQUIRE((shown->rect.size.y >= 3 * least) == (all || fold));
        ++(all ? whole : fold ? folded : single);
    };
    for (const float width : {320.f, 340.f, 360.f, 375.f, 390.f, 393.f, 412.f, 430.f})
        for (float height = 568; height <= 900; ++height)
            look_at({width, height});
    for (float width = 850; width <= 2000; width += 115)
        for (float height = 390; height <= 1400; height += 7)
            look_at({width, height});
    CHECK(whole > 1000);
    CHECK(folded > 500);
    CHECK(single > 0);
}

TEST_CASE("a data folder that fails costs the saving, not the game, and the end screen says so") {
    const auto notes = [](const Player &player) {
        std::vector<std::string> lines;
        for (const auto &section : player.session->end_screen()->sections)
            if (const auto *found = std::get_if<ui::EndNotes>(&section))
                lines.insert(lines.end(), found->lines.begin(), found->lines.end());
        return lines;
    };
    const auto store = std::make_shared<testing::ThrowingStore>();
    for (const bool reading : {false, true}) {
        CAPTURE(reading);
        const auto guide = kinetra_lab::guide_memory(store, "reversi");
        store->fail_read = reading;
        store->fail_write = !reading;
        Player player(desktop, {.seed = 4, .opponent = Opponent::greedy, .human = Side::white}, guide);
        while (player.table().stage() != Stage::choosing)
            player.touch.frames(1);
        give_up_a_game(player);
        player.reach_end_screen();
        CHECK(player.session->ladder().tally(Opponent::greedy) == Tally{.lost = 1});
        CHECK(notes(player) ==
              std::vector<std::string>{
                  "Against GREEDY: 0 won, 0 drawn, 1 lost.",
                  "This result could not be saved: it counts until you leave for the menu."});
        player.touch.input.tap(kinetra::Key::r);
        player.touch.frames(1);
        player.click(player.layout.swap_color.center());
        CHECK(player.table().match().settings().human == Side::black);
        CHECK(store->kept.entries().empty());
        store->fail_read = store->fail_write = false;
        give_up_a_game(player);
        player.reach_end_screen();
        CHECK(notes(player) == std::vector<std::string>{"Against GREEDY: 0 won, 0 drawn, 2 lost."});
        CHECK(load_ladder(*store).ladder.tally(Opponent::greedy) == Tally{.lost = 2});
        for (const auto &entry : store->kept.entries())
            store->kept.remove(entry.name);
    }
}

namespace {
constexpr Vec2 games_button(Vec2 viewport) {
    return {viewport.x - 40, 12};
}

bool any_note(const Player &player, std::string_view words) {
    return std::ranges::any_of(player.session->end_screen()->sections, [words](const auto &section) {
        const auto *notes = std::get_if<ui::EndNotes>(&section);
        return notes && notes->lines.front().find(words) != std::string::npos;
    });
}

Vec2 end_games_button(const Player &player) {
    const auto &entries = player.session->explained().entries();
    const auto button = std::ranges::find(entries, games_card, [](const auto &entry) { return entry.card; });
    REQUIRE(button != entries.end());
    return button->rect.center();
}
}

TEST_CASE("your games open by mouse, tap and G, step through a game and lead back to the same board") {
    for (const Vec2 viewport : {desktop, phone, Vec2{320, 568}, Vec2{844, 390}}) {
        CAPTURE(viewport.x);
        const bool touch = viewport.x != desktop.x;
        const auto store = std::make_shared<kinetra_lab::MemoryStore>();
        Player player(viewport, {.seed = 4, .opponent = Opponent::greedy}, store);
        const auto press = [&](Vec2 point) { touch ? player.tap(point) : player.click(point); };
        play_a_game(player, press);
        const Match finished = player.table().match();
        player.touch.input.tap(kinetra::Key::r);
        player.touch.frames(1);
        press(player.center(static_cast<Square>(std::countr_zero(player.table().match().choices()))));
        const auto moves = player.table().match().moves();
        REQUIRE(moves.size() == 1);

        press(games_button(viewport));
        REQUIRE(player.session->games());
        player.wait(1);
        const GamesScreen &games = *player.session->games();
        const GamesLayout places = games_layout(viewport);
        REQUIRE(games.shown());
        CHECK(games.listed().size() == 1);
        CHECK(games.shown()->match.position() == finished.position());
        CHECK(games.replay()->position() == finished.position());
        player.touch.frames(1);
        CHECK(player.unexplained() == 0);
        press(places.steps[0].center());
        CHECK(games.replay()->step() == 0);
        press(places.steps[2].center());
        press(places.steps[2].center());
        press(places.steps[1].center());
        CHECK(games.replay()->step() == 1);
        press(places.steps[3].center());
        CHECK(games.replay()->step() == finished.moves().size());
        press(places.chart.center());
        CHECK(games.replay()->step() == (finished.moves().size() + 1) / 2);
        player.touch.input.tap(kinetra::Key::left);
        player.touch.frames(1);
        CHECK(games.replay()->step() == (finished.moves().size() + 1) / 2 - 1);
        press(places.board.center());
        player.wait(5);
        CHECK(player.table().match().moves() == moves);

        press(places.leave.center());
        CHECK_FALSE(player.session->games());
        CHECK(player.table().match().moves() == moves);
        player.touch.input.tap(kinetra::Key::g);
        player.touch.frames(2);
        CHECK(player.session->games());
        player.touch.input.tap(kinetra::Key::r);
        player.touch.frames(2);
        CHECK(player.table().match().moves() == moves);
        player.touch.input.tap(kinetra::Key::g);
        player.touch.frames(2);
        CHECK_FALSE(player.session->games());
        player.wait(5);
        CHECK(player.table().match().moves().size() == 2);
    }
}

TEST_CASE("your games can be listed per opponent, and a chosen game is the one replayed") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    for (const Opponent opponent : {Opponent::random, Opponent::greedy, Opponent::greedy, Opponent::solver}) {
        Match match({.seed = static_cast<std::uint32_t>(store->entries().size()), .opponent = opponent});
        match.play(Move{sq("d3")});
        match.give_up();
        REQUIRE(keep_game(*store, saved_game(match, std::chrono::sys_seconds{
                                                        std::chrono::seconds{store->entries().size()}})));
    }
    Player player(desktop, {.seed = 4}, store);
    player.click(games_button(desktop));
    REQUIRE(player.session->games());
    player.wait(1);
    const GamesScreen &games = *player.session->games();
    const GamesLayout places = games_layout(desktop);
    CHECK(games.listed().size() == 4);
    CHECK(games.shown()->match.settings().opponent == Opponent::solver);
    player.click(places.list.corner + Vec2{40, 100});
    CHECK(games.shown()->match.settings().opponent == Opponent::greedy);
    CHECK(games.shown()->match.settings().seed == 2);
    const auto next = [&] {
        player.click(places.filter.center());
        return games.filter();
    };
    CHECK(next() == Opponent::random);
    CHECK(games.listed().size() == 1);
    CHECK(next() == Opponent::greedy);
    CHECK(games.listed().size() == 2);
    CHECK(next() == Opponent::solver);
    CHECK(next() == std::nullopt);
    CHECK(games.listed().size() == 4);
}

TEST_CASE("the end screen leads to the game that just ended, and back to itself") {
    for (const Vec2 viewport : {desktop, phone, Vec2{320, 568}, Vec2{844, 390}}) {
        CAPTURE(viewport.x);
        const bool touch = viewport.x != desktop.x;
        Player player(viewport, {.seed = 4, .opponent = Opponent::greedy},
                      std::make_shared<kinetra_lab::MemoryStore>());
        const auto press = [&](Vec2 point) { touch ? player.tap(point) : player.click(point); };
        play_a_game(player, press);
        player.reach_end_screen();
        player.wait(1);
        const Match finished = player.table().match();
        std::optional<Vec2> button;
        for (const auto &entry : player.session->explained().entries())
            if (entry.card == games_card)
                button = entry.rect.center();
        REQUIRE(button);
        CHECK(player.unexplained() == 0);
        press(*button);
        REQUIRE(player.session->games());
        CHECK(player.session->games()->shown()->match.moves() == finished.moves());
        player.wait(1);
        press(games_layout(viewport).leave.center());
        CHECK_FALSE(player.session->games());
        CHECK(player.session->end_screen());
        CHECK(player.table().match().moves() == finished.moves());
        player.wait(1);
        press(viewport / 2);
        CHECK_FALSE(player.session->end_screen());
        CHECK(player.table().match().moves().empty());
    }
}

TEST_CASE("a second tap or click on the spot that opened or closed your games presses nothing there") {
    for (const Vec2 viewport : {desktop, phone, Vec2{320, 568}, Vec2{844, 390}}) {
        CAPTURE(viewport.x);
        const auto store = std::make_shared<kinetra_lab::MemoryStore>();
        Player player(viewport, {.seed = 4, .opponent = Opponent::greedy}, store);
        const auto press = [&](Vec2 point) {
            viewport.x == desktop.x ? player.click(point) : player.tap(point);
        };
        give_up_a_game(player);
        player.reach_end_screen();
        player.wait(1);
        const Match finished = player.table().match();
        const Vec2 leave = games_layout(viewport).leave.center();
        const Vec2 open = end_games_button(player);
        press(open);
        REQUIRE(player.session->games());
        press(leave);
        CHECK(player.session->games());
        player.wait(1);
        press(leave);
        CHECK_FALSE(player.session->games());
        press(leave);
        press(viewport / 2);
        CHECK_FALSE(player.session->games());
        CHECK(player.session->end_screen());
        CHECK(player.table().match().moves() == finished.moves());
        player.wait(1);
        press(viewport / 2);
        CHECK_FALSE(player.session->end_screen());
    }
}

TEST_CASE("a finger held while your games open or close presses nothing when it lifts") {
    Player player(phone, {.seed = 4}, std::make_shared<kinetra_lab::MemoryStore>());
    const Vec2 leave = games_layout(phone).leave.center();
    const Vec2 square = player.center(sq("d3"));
    player.touch.input.touch_down(1, leave);
    player.touch.frames(1);
    player.touch.input.tap(kinetra::Key::g);
    player.touch.frames(1);
    REQUIRE(player.session->games());
    player.wait(1);
    player.touch.input.touch_up(1);
    player.touch.frames(2);
    CHECK(player.session->games());
    player.touch.input.touch_down(1, square);
    player.touch.frames(1);
    player.touch.input.tap(kinetra::Key::g);
    player.touch.frames(1);
    REQUIRE_FALSE(player.session->games());
    player.wait(1);
    player.touch.input.touch_up(1);
    player.touch.frames(2);
    CHECK(player.table().match().moves().empty());
    player.tap(square);
    CHECK(player.table().match().moves().size() == 1);
}

TEST_CASE("the up and down keys walk your games after a press anywhere, and at once after opening") {
    for (const Vec2 viewport : {desktop, phone}) {
        CAPTURE(viewport.x);
        const auto store = std::make_shared<kinetra_lab::MemoryStore>();
        for (std::uint32_t seed = 0; seed < 8; ++seed) {
            Match match({.seed = seed, .opponent = Opponent::greedy});
            match.play(Move{sq("d3")});
            match.give_up();
            REQUIRE(
                keep_game(*store, saved_game(match, std::chrono::sys_seconds{std::chrono::seconds{seed}})));
        }
        Player player(viewport, {.seed = 4}, store);
        const auto press = [&](Vec2 point) {
            viewport.x == desktop.x ? player.click(point) : player.tap(point);
        };
        press(games_button(viewport));
        REQUIRE(player.session->games());
        const GamesScreen &games = *player.session->games();
        const GamesLayout places = games_layout(viewport);
        const auto walks = [&](kinetra::Key key, std::uint32_t seed) {
            player.touch.input.tap(key);
            player.touch.frames(2);
            CHECK(games.shown()->match.settings().seed == seed);
        };
        walks(kinetra::Key::down, 6);
        press(places.list.corner + Vec2{40, 12});
        CHECK(games.shown()->match.settings().seed == 6);
        walks(kinetra::Key::down, 5);
        player.wait(1);
        press(places.steps[1].center());
        walks(kinetra::Key::down, 4);
        press(places.chart.center());
        walks(kinetra::Key::down, 3);
        press(places.board.center());
        walks(kinetra::Key::up, 4);
        press(places.filter.center());
        REQUIRE(games.filter() == Opponent::greedy);
        walks(kinetra::Key::down, 6);
    }
}

TEST_CASE("your games without a game show an empty list, and nothing in it breaks") {
    Player player(phone, {.seed = 4}, std::make_shared<kinetra_lab::MemoryStore>());
    player.tap(games_button(phone));
    REQUIRE(player.session->games());
    player.wait(1);
    const GamesLayout places = games_layout(phone);
    for (const ui::Rect place : {places.list, places.board, places.chart, places.steps[0], places.steps[1],
                                 places.steps[2], places.steps[3], places.filter})
        player.tap(place.center());
    CHECK_FALSE(player.session->games()->shown());
    CHECK_FALSE(player.session->games()->replay());
    player.tap(places.leave.center());
    CHECK_FALSE(player.session->games());
}

TEST_CASE(
    "a game whose moves do not fit in the store is replayed until you leave, and the end screen says so") {
    const auto store = std::make_shared<StoreThatFills>();
    REQUIRE(keep_result(*store, Opponent::greedy, Result::won));
    Player player(desktop, {.seed = 4, .opponent = Opponent::greedy}, store);
    store->full = true;
    give_up_a_game(player);
    player.reach_end_screen();
    CHECK(any_note(player, "This result could not be saved"));
    player.touch.input.tap(kinetra::Key::g);
    player.touch.frames(2);
    REQUIRE(player.session->games());
    CHECK(player.session->games()->listed().size() == 1);
    CHECK(load_games(*store).empty());
    player.touch.input.tap(kinetra::Key::g);
    player.touch.frames(2);
    player.wait(1);
    store->full = false;
    give_up_a_game(player);
    player.reach_end_screen();
    CHECK(load_games(*store).size() == 2);
    CHECK_FALSE(any_note(player, "could not be saved"));
}

TEST_CASE(
    "YOUR GAMES on the end screen opens the game that just ended, also when the clock was ahead before") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    Match earlier({.seed = 77, .opponent = Opponent::solver});
    earlier.play(Move{sq("c4")});
    earlier.give_up();
    REQUIRE(
        keep_game(*store, saved_game(earlier, std::chrono::system_clock::now() + std::chrono::hours{48})));
    Player player(desktop, {.seed = 4, .opponent = Opponent::greedy}, store);
    give_up_a_game(player);
    player.reach_end_screen();
    player.wait(1);
    std::optional<Vec2> button;
    for (const auto &entry : player.session->explained().entries())
        if (entry.card == games_card)
            button = entry.rect.center();
    REQUIRE(button);
    player.click(*button);
    REQUIRE(player.session->games());
    CHECK(player.session->games()->listed().size() == 2);
    REQUIRE(player.session->games()->shown());
    CHECK(player.session->games()->shown()->match.settings().seed == 4);
}

TEST_CASE("looking at your games at any moment changes nothing about the game you are in") {
    const auto play_through = [](bool look) {
        Player player(desktop, {.seed = 11, .opponent = Opponent::minimax},
                      std::make_shared<kinetra_lab::MemoryStore>());
        int looks = 0;
        const auto look_around = [&] {
            player.touch.input.tap(kinetra::Key::g);
            player.touch.frames(1);
            REQUIRE(player.session->games());
            const auto moves = player.table().match().moves();
            const Stage stage = player.table().stage();
            for (const kinetra::Key key : {kinetra::Key::h, kinetra::Key::v, kinetra::Key::r}) {
                player.touch.input.tap(key);
                player.touch.frames(1);
            }
            player.click(player.layout.give_up.center());
            player.wait(3);
            REQUIRE(player.session->games());
            CHECK(player.table().match().moves() == moves);
            CHECK(player.table().stage() == stage);
            CHECK_FALSE(player.table().match().given_up());
            CHECK(player.session->insight().view() == View::closed);
            player.touch.input.tap(kinetra::Key::escape);
            player.touch.frames(1);
            REQUIRE_FALSE(player.session->games());
            ++looks;
        };
        int frames = 0;
        while (player.table().stage() != Stage::over) {
            REQUIRE(++frames < 100000);
            if (look && frames % 40 == 0 && looks < 12)
                look_around();
            if (player.table().stage() == Stage::choosing)
                player.click(
                    player.center(static_cast<Square>(std::countr_zero(player.table().match().choices()))));
            else
                player.touch.frames(1);
        }
        CHECK(looks == (look ? 12 : 0));
        return player.table().match().moves();
    };
    CHECK(play_through(true) == play_through(false));
}

namespace {
template <class Down, class Move, class Up>
void run_along_the_chart(Vec2 viewport, Down down, Move move, Up up) {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    Match match({.seed = 3, .opponent = Opponent::greedy});
    while (match.turn() != Turn::over)
        match.play(testing::moves_of(match.position()).front());
    REQUIRE(keep_game(*store, saved_game(match, std::chrono::system_clock::now())));
    Player player(viewport, {.seed = 4}, store);
    player.touch.input.tap(kinetra::Key::g);
    player.touch.frames(2);
    REQUIRE(player.session->games());
    const Replay &replay = *player.session->games()->replay();
    const ui::Rect chart = games_layout(viewport).chart;
    auto &input = player.touch.input;
    const auto at = [&](float share) { return Vec2{chart.left() + share * chart.size.x, chart.center().y}; };
    const auto step_at = [&](Vec2 point) {
        move(input, point);
        player.touch.frames(1);
        return replay.step();
    };
    down(input, at(0.02f));
    player.touch.frames(1);
    std::size_t before = step_at(at(0.1f));
    CHECK(before < match.moves().size() / 5);
    for (const float share : {0.3f, 0.5f, 0.7f, 0.9f}) {
        CAPTURE(share);
        const std::size_t step = step_at(at(share));
        CHECK(step > before);
        before = step;
    }
    CHECK(step_at({viewport.x - 1, chart.center().y}) == match.moves().size());
    CHECK(step_at({1, chart.top() - 30}) == 0);
    CHECK(replay.position() == Position{});
    const std::size_t last = step_at(at(0.5f));
    up(input);
    player.touch.frames(2);
    input.move_to(at(0.9f));
    player.touch.frames(2);
    CHECK(replay.step() == last);
}
}

TEST_CASE("the board follows the mouse that is dragged along the chart, until it is let go") {
    run_along_the_chart(
        desktop,
        [](auto &input, Vec2 point) { input.move_to(point).press_button(kinetra::MouseButton::left); },
        [](auto &input, Vec2 point) { input.move_to(point); },
        [](auto &input) { input.release_button(kinetra::MouseButton::left); });
}

TEST_CASE("the board follows the finger that runs along the chart, until it is lifted") {
    run_along_the_chart(
        phone, [](auto &input, Vec2 point) { input.touch_down(1, point); },
        [](auto &input, Vec2 point) { input.touch_move(1, point); }, [](auto &input) { input.touch_up(1); });
}

TEST_CASE("the settings panel over your games takes the keys, and closing it leaves your games open") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    Player player(desktop, {.seed = 4, .opponent = Opponent::greedy}, store);
    give_up_a_game(player);
    player.touch.input.tap(kinetra::Key::g);
    player.touch.frames(2);
    REQUIRE(player.session->games());
    const auto step = player.session->games()->replay()->step();
    REQUIRE(step > 0);
    player.touch.input.tap(kinetra::Key::control);
    player.touch.frames(2);
    REQUIRE(player.touch.shows("reversi.settings.panel"));
    for (const kinetra::Key key : {kinetra::Key::g, kinetra::Key::left, kinetra::Key::r}) {
        player.touch.input.tap(key);
        player.touch.frames(2);
    }
    REQUIRE(player.session->games());
    CHECK(player.session->games()->replay()->step() == step);
    player.touch.input.tap(kinetra::Key::control);
    player.touch.frames(2);
    CHECK_FALSE(player.touch.shows("reversi.settings.panel"));
    REQUIRE(player.session->games());
    player.touch.input.tap(kinetra::Key::left);
    player.touch.frames(2);
    CHECK(player.session->games()->replay()->step() == step - 1);
    CHECK(player.table().match().given_up());
}

TEST_CASE("the oldest of 200 games is reached with the keys and with the wheel, on a phone and a desktop") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    const auto kept = static_cast<std::uint32_t>(kinetra_lab::budgets::reversi_games_kept);
    for (std::uint32_t seed = 0; seed < kept; ++seed) {
        Match match({.seed = seed, .opponent = Opponent::greedy});
        match.play(Move{sq("d3")});
        match.give_up();
        REQUIRE(keep_game(*store, saved_game(match, std::chrono::sys_seconds{std::chrono::seconds{seed}})));
    }
    for (const Vec2 viewport : {desktop, phone}) {
        CAPTURE(viewport.x);
        Player player(viewport, {.seed = 4}, store);
        player.touch.input.tap(kinetra::Key::g);
        player.touch.frames(2);
        REQUIRE(player.session->games());
        const GamesScreen &games = *player.session->games();
        REQUIRE(games.listed().size() == kept);
        CHECK(games.shown()->match.settings().seed == kept - 1);
        for (std::uint32_t press = 1; press < kept; ++press) {
            player.touch.input.tap(kinetra::Key::down);
            player.touch.frames(1);
        }
        CHECK(games.shown()->match.settings().seed == 0);
        player.touch.input.tap(kinetra::Key::g);
        player.touch.frames(2);
        player.touch.input.tap(kinetra::Key::g);
        player.touch.frames(2);
        const ui::Rect list = games_layout(viewport).list;
        for (std::uint32_t notch = 0; notch < kept; ++notch) {
            player.touch.input.move_to(list.center()).scroll(-1);
            player.touch.frames(1);
        }
        player.click(list.corner + Vec2{40, 12});
        const auto reached = player.session->games()->shown()->match.settings().seed;
        CHECK(reached < 20);
        for (std::uint32_t press = 0; press < reached; ++press) {
            player.touch.input.tap(kinetra::Key::down);
            player.touch.frames(1);
        }
        CHECK(player.session->games()->shown()->match.settings().seed == 0);
    }
}

TEST_CASE("a game you gave up counts once, whichever way you leave it") {
    for (const bool ended : {false, true})
        for (const int way : {0, 1, 2}) {
            CAPTURE(ended);
            CAPTURE(way);
            const auto store = std::make_shared<kinetra_lab::MemoryStore>();
            Player player(desktop, {.seed = 4, .opponent = Opponent::greedy}, store);
            give_up_a_game(player);
            if (ended)
                player.reach_end_screen();
            player.wait(1);
            if (way == 0) {
                player.touch.input.tap(kinetra::Key::r);
                player.touch.frames(1);
            } else {
                player.click(way == 1 ? player.layout.new_game.center() : player.layout.swap_color.center());
            }
            player.wait(1);
            CHECK_FALSE(player.table().match().given_up());
            CHECK(player.session->ladder().tally(Opponent::greedy) == Tally{.lost = 1});
            const Player restarted(desktop, {.seed = 5, .opponent = Opponent::greedy}, store);
            CHECK(restarted.session->ladder().tally(Opponent::greedy) == Tally{.lost = 1});
        }
}

TEST_CASE("the end screen counts the game that just ended along with those before it") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    REQUIRE(keep_result(*store, Opponent::greedy, Result::won));
    REQUIRE(keep_result(*store, Opponent::random, Result::drawn));
    Player player(desktop, {.seed = 4, .opponent = Opponent::greedy}, store);
    give_up_a_game(player);
    player.reach_end_screen();
    const auto &sections = player.session->end_screen()->sections;
    const auto *notes = std::get_if<ui::EndNotes>(&sections.at(1));
    REQUIRE(notes);
    CHECK(notes->lines == std::vector<std::string>{"Against GREEDY: 1 won, 0 drawn, 1 lost."});
}

TEST_CASE("a game given up while a pass is shown takes the pass no more, and counts as lost") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    Player player(phone, {.seed = 1}, store);
    int frames = 0;
    while (player.table().stage() != Stage::passing) {
        REQUIRE(++frames < 100000);
        REQUIRE(player.table().stage() != Stage::over);
        if (player.table().stage() == Stage::choosing)
            player.tap(
                player.center(static_cast<Square>(std::countr_zero(player.table().match().choices()))));
        else
            player.touch.frames(1);
    }
    const auto moves = player.table().match().moves().size();
    player.tap(player.layout.give_up.center());
    CHECK(player.table().stage() == Stage::over);
    player.wait(2 * longest_pass_seconds);
    CHECK(player.table().match().moves().size() == moves);
    CHECK(player.session->ladder().tally(Opponent::random) == Tally{.lost = 1});
}

TEST_CASE("GIVE UP gives up nothing behind the settings panel or in explain mode") {
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    Player player(desktop, {.seed = 4}, store);
    player.click(player.center(sq("d3")));
    REQUIRE(player.table().match().under_way());
    player.touch.input.tap(kinetra::Key::control);
    player.touch.frames(2);
    REQUIRE(player.touch.shows("reversi.settings.panel"));
    player.click(player.layout.give_up.center());
    CHECK_FALSE(player.table().match().given_up());
    player.touch.input.tap(kinetra::Key::control);
    player.touch.frames(2);
    player.touch.tap_help();
    REQUIRE(player.session->explaining());
    player.click(player.layout.give_up.center());
    CHECK_FALSE(player.table().match().given_up());
    CHECK(player.session->ladder() == Ladder{});
    CHECK_FALSE(store->read(ladder_entry));
    player.touch.tap_help();
    REQUIRE_FALSE(player.session->explaining());
    player.click(player.layout.give_up.center());
    CHECK(player.table().match().given_up());
}

TEST_CASE("a press that takes something clicks, a press that does nothing is silent") {
    Player player(phone, {.seed = 4});
    player.tap(player.center(sq("a1")));
    CHECK(player.session->sounds().empty());
    player.tap(player.center(sq("d3")));
    CHECK(player.session->sounds().size() == 1);
}

TEST_CASE("a finger that drags over the board places no disc") {
    Player player(phone, {.seed = 4});
    player.touch.input.touch_down(1, player.center(sq("a3")));
    player.touch.frames(2);
    player.touch.input.touch_move(1, player.center(sq("d3")));
    player.touch.frames(2);
    player.touch.input.touch_up(1);
    player.touch.frames(2);
    CHECK(player.table().match().moves().empty());
}

TEST_CASE("the settings panel holds the game, and no press reaches the board behind it") {
    Player player(desktop, {.seed = 4});
    player.click(player.center(sq("d3")));
    REQUIRE(player.table().stage() == Stage::thinking);
    player.touch.input.tap(kinetra::Key::control);
    player.touch.frames(200);
    CHECK(player.touch.shows("reversi.settings.panel"));
    CHECK(player.unexplained() == 0);
    CHECK(player.table().stage() == Stage::thinking);
    player.click(player.layout.new_game.center());
    CHECK(player.table().match().moves().size() == 1);
    player.touch.input.tap(kinetra::Key::control);
    player.touch.frames(200);
    CHECK(player.table().stage() == Stage::choosing);
}

TEST_CASE("explain mode has a card for everything drawn and places no disc") {
    for (const Vec2 viewport : {desktop, phone}) {
        Player player(viewport, {.seed = 4});
        player.tap(player.center(sq("d3")));
        player.touch.frames(60);
        REQUIRE(player.table().stage() == Stage::choosing);
        for (const char *card :
             {"reversi.board.squares", "reversi.board.disc", "reversi.board.newest_disc",
              "reversi.board.legal_move", "reversi.hud.score", "reversi.hud.turn", "reversi.hud.new_game",
              "reversi.hud.swap_color", "reversi.hud.give_up", "reversi.hud.ladder", "reversi.hud.help",
              "reversi.settings.settings_button"})
            CHECK_MESSAGE(player.touch.shows(card), card);
        CHECK(player.unexplained() == 0);
        player.touch.tap_help();
        REQUIRE(player.session->explaining());
        const auto moves = player.table().match().moves().size();
        player.tap(player.center(static_cast<Square>(std::countr_zero(player.table().match().choices()))));
        player.tap(player.layout.new_game.center());
        CHECK(player.table().match().moves().size() == moves);
        CHECK(player.table().match().settings().seed == 4);
        player.touch.tap_help();
        player.tap(player.center(static_cast<Square>(std::countr_zero(player.table().match().choices()))));
        CHECK(player.table().match().moves().size() == moves + 1);
    }
}

TEST_CASE("the longest lines fit their places on a phone and a desktop") {
    for (const Vec2 viewport : {desktop, phone, Vec2{320, 568}, Vec2{844, 390}}) {
        CAPTURE(viewport.x);
        const Layout layout = layout_for(viewport);
        const float scale = kinetra::DebugMenu::scale(viewport);
        const auto width = [&](ui::TextRole role, std::string_view text) {
            return ui::text_width(theme(), role, text) * scale;
        };
        for (const auto &opponent : opponent_cards)
            for (const char *said : {" has no move: it passes", " wins, 64 to 0", " is thinking"})
                CHECK(width(ui::TextRole::heading, std::string(opponent.name) + said) <=
                      layout.status.size.x);
        CHECK(width(ui::TextRole::heading, "You have no move: you pass") <= layout.status.size.x);
        CHECK(width(ui::TextRole::heading, "You gave up, ALPHA-BETA 4 wins") <= layout.status.size.x);
        const float border = 2 * theme().metrics.gap * scale;
        CHECK(width(ui::TextRole::body, "NEW GAME") + border <= layout.new_game.size.x);
        CHECK(width(ui::TextRole::body, "PLAY WHITE") + border <= layout.swap_color.size.x);
        CHECK(width(ui::TextRole::body, "GIVE UP") + border <= layout.give_up.size.x);
    }
}

TEST_CASE("the same presses give the same game with and without effects, in a hurry and at ease") {
    const MatchSettings settings{.seed = 4};
    Table plain(settings);
    while (plain.stage() != Stage::over)
        if (plain.stage() == Stage::choosing)
            plain.place(static_cast<Square>(std::countr_zero(plain.match().choices())));
        else
            plain.advance(1.0 / 60);
    Player hurried(desktop, settings), at_ease(desktop, settings), calm(phone, settings, true);
    play_a_game(hurried, [&](Vec2 point) { hurried.click(point); });
    play_a_game(at_ease, [&](Vec2 point) {
        at_ease.wait(longest_turn_seconds);
        at_ease.click(point);
    });
    play_a_game(calm, [&](Vec2 point) { calm.tap(point); });
    CHECK(hurried.table().match().moves() == plain.match().moves());
    CHECK(at_ease.table().match().moves() == plain.match().moves());
    CHECK(calm.table().match().moves() == plain.match().moves());
}

TEST_CASE("a press on a legal square is taken at once while discs still fly or turn over") {
    for (const Vec2 viewport : {desktop, phone}) {
        Player player(viewport, {.seed = 4});
        const auto &motion = theme().motion;
        REQUIRE(player.session->effects().disc(sq("e5"), player.table(), motion).flight);
        player.tap(player.center(sq("d3")));
        CHECK(player.table().match().moves().size() == 1);
        CHECK_FALSE(player.session->effects().disc(sq("e5"), player.table(), motion).flight);
        const auto waiting = player.table().match().choices();
        player.tap(player.center(static_cast<Square>(std::countr_zero(waiting))));
        CHECK_MESSAGE(player.table().match().moves().size() == 1, "the opponent's turn takes no press");
        int frames = 0;
        while (player.table().stage() == Stage::thinking) {
            REQUIRE(++frames < 1000);
            player.touch.frames(1);
        }
        REQUIRE(player.table().stage() == Stage::choosing);
        player.tap(player.center(static_cast<Square>(std::countr_zero(player.table().match().choices()))));
        CHECK(player.table().match().moves().size() == 3);
    }
}

TEST_CASE("the end screen comes after the last discs turned, and a press on it starts one new game") {
    for (const Vec2 viewport : {desktop, phone, Vec2{320, 568}, Vec2{844, 390}}) {
        CAPTURE(viewport.x);
        Player player(viewport, {.seed = 4});
        play_a_game(player, [&](Vec2 point) { player.tap(point); });
        CHECK(player.session->end_screen() == nullptr);
        const auto seed = [&] { return player.table().match().settings().seed; };
        const double wait = turn_seconds(player.table().newest_turn()) + end_hold_seconds;
        player.touch.frames(static_cast<int>(wait * 60) - 2);
        CHECK(player.session->end_screen() == nullptr);
        player.touch.frames(4);
        REQUIRE(player.session->end_screen() != nullptr);
        CHECK(player.touch.shows(end_screen_card));
        CHECK(player.unexplained() == 0);
        player.tap(viewport / 2);
        CHECK_MESSAGE(seed() == 4, "a press at once is not meant for the end screen");
        player.wait(1);
        player.touch.tap_help();
        REQUIRE(player.session->explaining());
        player.tap(viewport / 2);
        CHECK(seed() == 4);
        player.touch.tap_help();
        CHECK(seed() == 4);
        player.tap(player.layout.new_game.center());
        CHECK(seed() == 5);
        CHECK(player.session->end_screen() == nullptr);
        CHECK(player.table().stage() == Stage::choosing);
        CHECK(player.table().match().moves().empty());
    }
}

TEST_CASE("Space, Enter and R leave the end screen, the settings panel holds it") {
    for (const auto key : {kinetra::Key::space, kinetra::Key::enter, kinetra::Key::r}) {
        Player player(desktop, {.seed = 4});
        play_a_game(player, [&](Vec2 point) { player.click(point); });
        player.reach_end_screen();
        player.wait(1);
        player.touch.input.tap(kinetra::Key::control);
        player.touch.frames(2);
        REQUIRE(player.touch.shows("reversi.settings.panel"));
        player.touch.input.tap(key);
        player.touch.frames(2);
        CHECK(player.table().match().settings().seed == 4);
        player.touch.input.tap(kinetra::Key::control);
        player.touch.frames(2);
        player.touch.input.tap(key);
        player.touch.frames(2);
        CHECK(player.table().match().settings().seed == 5);
        CHECK(player.session->end_screen() == nullptr);
    }
}

TEST_CASE("a tap where the touch target of `?` or SETTINGS meets the board opens it and places no disc") {
    using kinetra::ToolbarButton;
    struct Window {
        Vec2 size;
        float density;
        std::uint32_t seed;
    };
    int on_settings = 0;
    for (const auto &[viewport, density, seed] :
         {Window{{1000, 700}, 1.5f, 2}, Window{{960, 640}, 2, 3}, Window{{1366, 1024}, 2, 1}}) {
        CAPTURE(viewport.x);
        Player player(viewport, {.seed = seed});
        const auto frame = [&, density = density] {
            auto input = player.touch.input.next_frame();
            input.density = density;
            player.session->advance(1.0 / 60, input, player.touch.camera);
        };
        const auto tap = [&](Vec2 point) {
            player.touch.input.touch_tap(1, point);
            frame();
            frame();
        };
        const auto meeting = [&, density = density](ToolbarButton button) -> std::optional<Vec2> {
            for (Square square = 0; square < board_side; ++square) {
                if ((player.table().match().choices() & square_bit(square)) == 0)
                    continue;
                const ui::Rect place = player.layout.square(square);
                for (float x = place.left() + 0.5f; x < place.right(); ++x)
                    if (const Vec2 point{x, place.top() + 0.5f};
                        kinetra::SettingsOverlay::toolbar_at(point, kinetra::Device::touch, density) ==
                        button)
                        return point;
            }
            return std::nullopt;
        };
        int on_help = 0, frames = 0;
        while (player.table().stage() != Stage::over) {
            REQUIRE(++frames < 100000);
            if (player.table().stage() != Stage::choosing) {
                frame();
                continue;
            }
            const auto moves = player.table().match().moves().size();
            if (const auto point = meeting(ToolbarButton::help)) {
                ++on_help;
                tap(*point);
                CHECK(player.session->explaining());
                REQUIRE(player.table().match().moves().size() == moves);
                tap(*point);
                CHECK_FALSE(player.session->explaining());
                REQUIRE(player.table().match().moves().size() == moves);
            }
            if (const auto point = meeting(ToolbarButton::settings)) {
                ++on_settings;
                tap(*point);
                CHECK(player.touch.shows("reversi.settings.panel"));
                player.touch.input.tap(kinetra::Key::control);
                frame();
                frame();
                CHECK_FALSE(player.touch.shows("reversi.settings.panel"));
                REQUIRE(player.table().match().moves().size() == moves);
            }
            tap(player.center(static_cast<Square>(std::countr_zero(player.table().match().choices()))));
            REQUIRE(player.table().match().moves().size() == moves + 1);
        }
        CHECK(on_help > 0);
    }
    CHECK(on_settings > 0);
}

TEST_CASE("the game waits in explain mode: the opponent places no disc while you read") {
    Player player(phone, {.seed = 4});
    player.tap(player.center(sq("d3")));
    player.touch.tap_help();
    REQUIRE(player.session->explaining());
    REQUIRE(player.table().stage() == Stage::thinking);
    player.touch.frames(300);
    CHECK(player.table().match().moves().size() == 1);
    CHECK(player.table().stage() == Stage::thinking);
    player.touch.tap_help();
    player.touch.frames(60);
    CHECK(player.table().stage() == Stage::choosing);
}

TEST_CASE("a disc half way through its turn waits in explain mode, silent, and then finishes it") {
    for (const Vec2 viewport : {desktop, phone}) {
        CAPTURE(viewport.x);
        Player player(viewport, {.seed = 4});
        player.wait(start_seconds);
        player.tap(player.center(sq("d3")));
        REQUIRE(player.table().newest_turn().flipped == square_bit(sq("d4")));
        const Effects &effects = player.session->effects();
        const auto turning = [&] { return effects.disc(sq("d4"), player.table(), theme().motion); };
        player.wait(first_flip_seconds + flip_seconds / 2);
        player.touch.tap_help();
        REQUIRE(player.session->explaining());
        const DiscPose held = turning();
        const float ring = effects.ring_scale(sq("d3"));
        const auto heard = player.session->sounds().size();
        REQUIRE(held.open > 0);
        REQUIRE(held.open < 1);
        for (int frame = 0; frame < 300; ++frame) {
            player.touch.frames(1);
            REQUIRE(turning().open == held.open);
            REQUIRE(turning().side == held.side);
            REQUIRE(effects.ring_scale(sq("d3")) == ring);
            REQUIRE(player.session->sounds().size() == heard);
        }
        CHECK(player.table().match().moves().size() == 1);
        player.touch.tap_help();
        REQUIRE_FALSE(player.session->explaining());
        CHECK(turning().open != held.open);
        CHECK(turning().open < 1);
        player.wait(flip_seconds);
        CHECK(turning().open == 1);
        CHECK(turning().side == Side::black);
        CHECK(player.table().stage() == Stage::thinking);
    }
}

TEST_CASE("the end screen waits while you read, and a tap that opens explain mode starts no new game") {
    Player player(phone, {.seed = 4});
    play_a_game(player, [&](Vec2 point) { player.tap(point); });
    player.touch.tap_help();
    REQUIRE(player.session->explaining());
    player.touch.frames(600);
    CHECK(player.session->end_screen() == nullptr);
    player.touch.tap_help();
    player.reach_end_screen();
    player.wait(1);
    const ui::Rect help = kinetra_lab::Guide::help_rect();
    const Vec2 edge{help.center().x, kinetra::SettingsOverlay::toolbar_height + 4};
    REQUIRE(kinetra::SettingsOverlay::toolbar_at(edge, kinetra::Device::touch, 1) ==
            kinetra::ToolbarButton::help);
    for (const bool explaining : {true, false}) {
        player.tap(edge);
        player.touch.frames(2);
        CHECK(player.session->explaining() == explaining);
        CHECK(player.session->end_screen() != nullptr);
        CHECK(player.table().match().settings().seed == 4);
    }
    player.tap(phone / 2);
    CHECK(player.table().match().settings().seed == 5);
}

TEST_CASE("a tap just below SETTINGS over the end screen opens the panel and starts no new game") {
    Player player(phone, {.seed = 4});
    play_a_game(player, [&](Vec2 point) { player.tap(point); });
    player.reach_end_screen();
    player.wait(1);
    const Vec2 below{20, kinetra::SettingsOverlay::toolbar_height + 6};
    REQUIRE(kinetra::SettingsOverlay::toolbar_at(below, kinetra::Device::touch, 1) ==
            kinetra::ToolbarButton::settings);
    player.tap(below);
    player.touch.frames(2);
    CHECK(player.session->end_screen() != nullptr);
    CHECK(player.table().match().settings().seed == 4);
}

TEST_CASE("a finger that just misses a toolbar button starts no new game, with a key down in the same frame "
          "(Kinetra#731)") {
    const ui::Rect help = kinetra_lab::Guide::help_rect();
    for (const float x : {20.f, help.center().x}) {
        CAPTURE(x);
        Player player(phone, {.seed = 4});
        give_up_a_game(player);
        player.reach_end_screen();
        player.wait(1);
        player.touch.input.press(kinetra::Key::d);
        player.tap({x, kinetra::SettingsOverlay::toolbar_height + 6});
        player.touch.frames(2);
        CHECK(player.session->end_screen() != nullptr);
        CHECK(player.table().match().settings().seed == 4);
        CHECK(player.session->explaining() == (x == help.center().x));
    }
}

TEST_CASE("a click, a tap, a tap that just misses it with a key down and a drag off GIF over the end screen "
          "start no new game (#498, Kinetra#731)") {
    const Vec2 gif = kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown).center();
    auto guide = Player::memory(false);
    guide->gif = std::make_shared<kinetra_lab::GifPress>();
    Player player(phone, {.seed = 4}, guide);
    give_up_a_game(player);
    player.reach_end_screen();
    player.wait(1);
    auto &input = player.touch.input;
    const auto kept = [&] {
        player.touch.frames(2);
        return player.session->end_screen() != nullptr && player.table().match().settings().seed == 4;
    };
    player.click(gif);
    CHECK(guide->gif->take());
    CHECK(kept());
    player.tap(gif);
    CHECK(guide->gif->take());
    CHECK(kept());
    input.press(kinetra::Key::d);
    player.tap(gif + Vec2{0, kinetra::min_touch_target / 2 - 2});
    input.release(kinetra::Key::d);
    CHECK(guide->gif->take());
    CHECK(kept());
    input.touch_down(1, gif);
    player.touch.frames(2);
    input.touch_move(1, phone / 2);
    player.touch.frames(2);
    input.touch_up(1);
    CHECK(kept());
    CHECK_FALSE(guide->gif->take());
    player.tap(phone / 2);
    CHECK(player.table().match().settings().seed == 5);
}

TEST_CASE("a tap below the toolbar where no button is drawn starts the next game (Kinetra#731)") {
    Player player(phone, {.seed = 4});
    give_up_a_game(player);
    player.reach_end_screen();
    player.wait(1);
    const Vec2 below_no_button{120, kinetra::SettingsOverlay::toolbar_height + 4};
    REQUIRE(kinetra::SettingsOverlay::toolbar_at(below_no_button, kinetra::Device::touch, 1) ==
            kinetra::ToolbarButton::debug);
    player.tap(below_no_button);
    CHECK(player.session->end_screen() == nullptr);
    CHECK(player.table().match().settings().seed == 5);
}

TEST_CASE("a tap that just misses YOUR GAMES on the end screen opens them while a key goes down "
          "(Kinetra#731)") {
    for (const bool key : {false, true}) {
        CAPTURE(key);
        Player player(phone, {.seed = 4}, std::make_shared<kinetra_lab::MemoryStore>());
        give_up_a_game(player);
        player.reach_end_screen();
        player.wait(1);
        const Vec2 missed = end_games_button(player) + Vec2{0, kinetra::min_touch_target / 2 - 1};
        if (key)
            player.touch.input.press(kinetra::Key::d);
        player.tap(missed);
        CHECK(player.session->games());
        CHECK(player.table().match().settings().seed == 4);
    }
}

TEST_CASE("a press on `?` over the end screen opens explain mode and never reaches REMATCH" *
          doctest::test_suite("long")) {
    struct Pointer {
        kinetra::Device device;
        float density;
    };
    constexpr double at_once = 0, open = 1;
    constexpr int past_the_lock = 40;
    const ui::Rect help = kinetra_lab::Guide::help_rect();
    for (const Vec2 viewport : {desktop, phone})
        for (const auto &[device, density] :
             {Pointer{kinetra::Device::mouse, 1}, Pointer{kinetra::Device::touch, 1},
              Pointer{kinetra::Device::touch, 2}}) {
            const bool touch = device == kinetra::Device::touch;
            Vec2 lowest = help.center();
            while (kinetra_lab::Guide::on_help(lowest + Vec2{0, 1}, device, density))
                ++lowest.y;
            REQUIRE((lowest.y > kinetra::SettingsOverlay::toolbar_height) == touch);
            for (const Vec2 point : {help.center(), lowest})
                for (const double shown : {at_once, open})
                    for (const int held : {0, past_the_lock}) {
                        CAPTURE(viewport.x);
                        CAPTURE(touch);
                        CAPTURE(density);
                        CAPTURE(point.y);
                        CAPTURE(shown);
                        CAPTURE(held);
                        Player player(viewport, {.seed = 4});
                        play_a_game(player, [&](Vec2 square) { player.tap(square); });
                        player.reach_end_screen();
                        player.wait(shown);
                        const auto seed = [&] { return player.table().match().settings().seed; };
                        const auto frames = [&, density = density](int count) {
                            for (int frame = 0; frame < count; ++frame) {
                                auto input = player.touch.input.next_frame();
                                input.density = density;
                                player.session->advance(player.touch.step, input, player.touch.camera);
                                REQUIRE(seed() == 4);
                                REQUIRE(player.session->end_screen() != nullptr);
                            }
                        };
                        auto &input = player.touch.input;
                        for (const bool explaining : {true, false}) {
                            if (touch)
                                input.touch_down(1, point);
                            else
                                input.move_to(point).press_button(kinetra::MouseButton::left);
                            frames(held);
                            if (touch)
                                input.touch_up(1);
                            else
                                input.release_button(kinetra::MouseButton::left);
                            frames(2);
                            REQUIRE(player.session->explaining() == explaining);
                        }
                        frames(60);
                        player.click(viewport / 2);
                        CHECK(seed() == 5);
                    }
        }
}

TEST_CASE("a frame holds at most one move, also when you click before the opponent has answered") {
    const MatchSettings settings{.seed = 4};
    Player patient(desktop, settings), hasty(desktop, settings);
    patient.click(patient.center(sq("d3")));
    patient.touch.frames(60);
    REQUIRE(patient.table().stage() == Stage::choosing);
    const Vec2 next =
        patient.center(static_cast<Square>(std::countr_zero(patient.table().match().choices())));
    hasty.click(hasty.center(sq("d3")));
    for (int frame = 0; frame < 60; ++frame) {
        CAPTURE(frame);
        const auto moves = hasty.table().match().moves().size();
        hasty.click(next);
        CHECK(hasty.table().match().moves().size() <= moves + 1);
    }
}

TEST_CASE("only a left click and a tap of one finger place a disc") {
    Player player(phone, {.seed = 4});
    const auto untouched = [&] { return player.table().match().moves().empty(); };
    const Vec2 ring = player.center(sq("d3"));
    player.touch.input.move_to(ring).click(kinetra::MouseButton::right);
    player.touch.frames(2);
    CHECK(untouched());
    player.touch.input.move_to(player.center(sq("a3"))).press_button(kinetra::MouseButton::left);
    player.touch.frames(2);
    player.touch.input.move_to(ring);
    player.touch.frames(2);
    player.touch.input.release_button(kinetra::MouseButton::left);
    player.touch.frames(2);
    CHECK(untouched());
    player.touch.input.touch_down(1, ring).touch_down(2, player.center(sq("e6")));
    player.touch.frames(2);
    player.touch.input.touch_up(1);
    player.touch.frames(2);
    player.touch.input.touch_up(2);
    player.touch.frames(2);
    CHECK(untouched());
    player.tap(ring);
    CHECK(player.table().match().moves().size() == 1);
}

TEST_CASE("a phone that is turned keeps the game, and takes a tap where the ring now is") {
    Player player(phone, {.seed = 4});
    player.tap(player.center(sq("d3")));
    player.touch.frames(60);
    REQUIRE(player.table().stage() == Stage::choosing);
    const auto ring = static_cast<Square>(std::countr_zero(player.table().match().choices()));
    const auto moves = player.table().match().moves();
    player.touch.camera.viewport = {844, 390};
    player.layout = layout_for(player.touch.camera.viewport);
    player.touch.frames(1);
    CHECK(player.table().match().moves() == moves);
    player.tap(player.center(ring));
    REQUIRE(player.table().match().moves().size() == moves.size() + 1);
    CHECK(player.table().match().moves().back() == Move{ring});
}

TEST_CASE("R starts no new game behind the settings panel or in explain mode") {
    Player player(desktop, {.seed = 4});
    player.click(player.center(sq("d3")));
    const auto press_r = [&] {
        player.touch.input.tap(kinetra::Key::r);
        player.touch.frames(1);
    };
    player.touch.input.tap(kinetra::Key::control);
    player.touch.frames(2);
    REQUIRE(player.touch.shows("reversi.settings.panel"));
    press_r();
    CHECK(player.table().match().settings().seed == 4);
    player.touch.input.tap(kinetra::Key::control);
    player.touch.frames(2);
    player.touch.tap_help();
    REQUIRE(player.session->explaining());
    press_r();
    CHECK(player.table().match().settings().seed == 4);
    player.touch.tap_help();
    press_r();
    CHECK(player.table().match().settings().seed == 5);
}

TEST_CASE("the run's log tells each game's end once with its count, and the seed of the next") {
    kinetra::Log log;
    const auto &ring = log.add_sink<kinetra::RingLogSink>(1000);
    Player player(phone, {.seed = 4, .human = Side::white});
    player.session->attach_log(&log);
    const auto told = [&](std::string_view message) {
        std::vector<kinetra::LogRecord> found;
        for (const auto &record : ring.records())
            if (record.category == "reversi.match" && record.message == message)
                found.push_back(record);
        return found;
    };
    play_a_game(player, [&](Vec2 point) { player.tap(point); });
    player.touch.frames(200);
    const Match ended = player.table().match();
    const auto over = told("over");
    REQUIRE(over.size() == 1);
    const std::vector<kinetra::LogField> counts{{"black", disc_count(ended.position().of(Side::black))},
                                                {"white", disc_count(ended.position().of(Side::white))},
                                                {"moves", ended.moves().size()},
                                                {"given_up", false},
                                                {"taken_back", 0}};
    CHECK(over.front().fields == counts);
    CHECK(told("new game").empty());
    player.tap(player.layout.new_game.center());
    REQUIRE(told("new game").size() == 1);
    CHECK(told("new game").front().fields ==
          std::vector<kinetra::LogField>{{"seed", 5u}, {"color", std::string("white")}});
    CHECK(told("over").size() == 1);
}

TEST_CASE("a side's name and its count never meet in the score, on a phone, a tablet and a small window") {
    const auto look = theme();
    for (const Vec2 viewport :
         {desktop, phone, Vec2{320, 568}, Vec2{844, 390}, Vec2{768, 1024}, Vec2{1024, 768}, Vec2{800, 600}}) {
        CAPTURE(viewport.x);
        CAPTURE(viewport.y);
        const Layout layout = layout_for(viewport);
        const float scale = kinetra::DebugMenu::scale(viewport);
        const auto width = [&](ui::TextRole role, std::string_view text) {
            return ui::text_width(look, role, text) * scale;
        };
        for (const ui::Rect score : {layout.human, layout.opponent}) {
            const float disc = score.size.y / 2, inset = look.metrics.padding * scale;
            for (const auto &opponent : opponent_cards)
                CHECK(3 * inset + disc + width(ui::TextRole::body, opponent.name) +
                          width(ui::TextRole::title, "64") <=
                      score.size.x);
        }
    }
}

TEST_CASE(
    "the longest opponent's name fits beside two digits, and its pass on the line, at any window size") {
    constexpr std::string_view longest = "ALPHA-BETA 4";
    const auto look = theme();
    for (float width = 320; width <= 2000; width += 13)
        for (float height = 390; height <= 1400; height += 17) {
            CAPTURE(width);
            CAPTURE(height);
            const Layout layout = layout_for({width, height});
            const float scale = kinetra::DebugMenu::scale({width, height});
            const auto role = layout.beside ? ui::TextRole::body : ui::TextRole::small;
            const float words = 4 * look.metrics.padding + ui::text_width(look, role, longest) +
                                ui::text_width(look, ui::TextRole::title, "64");
            for (const ui::Rect score : {layout.human, layout.opponent})
                REQUIRE(score.size.y / 2 + words * scale <= score.size.x);
            REQUIRE(ui::text_width(look, ui::TextRole::heading,
                                   std::string(longest) + " has no move: it passes") *
                        scale <=
                    layout.status.size.x);
        }
}

TEST_CASE("a shown pass waits while you read in explain mode, and is taken after it") {
    Player player(phone, {.seed = 1});
    int frames = 0;
    while (player.table().stage() != Stage::passing) {
        REQUIRE(++frames < 100000);
        REQUIRE(player.table().stage() != Stage::over);
        if (player.table().stage() == Stage::choosing)
            player.tap(
                player.center(static_cast<Square>(std::countr_zero(player.table().match().choices()))));
        else
            player.touch.frames(1);
    }
    const auto moves = player.table().match().moves().size();
    player.touch.tap_help();
    REQUIRE(player.session->explaining());
    player.touch.frames(600);
    CHECK(player.table().stage() == Stage::passing);
    CHECK(player.table().match().moves().size() == moves);
    player.touch.tap_help();
    player.touch.frames(130);
    CHECK(player.table().match().moves().size() > moves);
}

TEST_CASE("a finger put down in the opponent's turn and lifted in yours places no disc") {
    const MatchSettings settings{.seed = 4};
    Player ahead(phone, settings);
    ahead.tap(ahead.center(sq("d3")));
    const int answered = frames_until_answered(ahead);
    REQUIRE(ahead.table().stage() == Stage::choosing);
    const Square next = static_cast<Square>(std::countr_zero(ahead.table().match().choices()));

    Player player(phone, settings);
    player.tap(player.center(sq("d3")));
    player.touch.frames(answered - 2);
    REQUIRE(player.table().stage() == Stage::thinking);
    player.touch.input.touch_down(1, player.center(next));
    player.touch.frames(1);
    REQUIRE(player.table().stage() == Stage::thinking);
    player.touch.frames(3);
    REQUIRE(player.table().stage() == Stage::choosing);
    player.touch.input.touch_up(1);
    player.touch.frames(5);
    CHECK(player.table().match().moves().size() == 2);
    player.tap(player.center(next));
    CHECK(player.table().match().moves().size() == 3);
}

TEST_CASE("a finger that went down before the turn, the game or a held screen takes nothing when it lifts") {
    Player player(phone, {.seed = 4});
    auto &input = player.touch.input;
    const auto first_choice = [&] {
        return static_cast<Square>(std::countr_zero(player.table().match().choices()));
    };
    const auto moves = [&] { return player.table().match().moves().size(); };
    const auto seed = [&] { return player.table().match().settings().seed; };
    const auto key = [&](kinetra::Key pressed) {
        input.tap(pressed);
        player.touch.frames(3);
    };
    const auto toggle = [&](bool panel) {
        if (panel)
            key(kinetra::Key::control);
        else
            player.click(kinetra_lab::Guide::help_rect().center());
    };
    const auto down = [&](Vec2 point) {
        input.touch_down(1, point);
        player.touch.frames(2);
    };
    const auto lift = [&] {
        input.touch_up(1);
        player.touch.frames(2);
    };
    SUBCASE("a finger held for a second of your own turn places its disc") {
        down(player.center(first_choice()));
        player.wait(1);
        lift();
        CHECK(moves() == 1);
    }
    SUBCASE("your turn before this one, ended by the mouse") {
        Player ahead(phone, {.seed = 4});
        ahead.click(ahead.center(sq("d3")));
        frames_until_answered(ahead);
        const auto later = static_cast<Square>(std::countr_zero(ahead.table().match().choices()));
        down(player.center(later));
        player.click(player.center(sq("d3")));
        REQUIRE(moves() == 1);
        frames_until_answered(player);
        REQUIRE(first_choice() == later);
        lift();
        CHECK(moves() == 2);
    }
    SUBCASE("the game before this one") {
        down(player.center(first_choice()));
        key(kinetra::Key::r);
        REQUIRE(seed() == 5);
        lift();
        CHECK(moves() == 0);
    }
    SUBCASE("NEW GAME, when R has started one already") {
        down(player.layout.new_game.center());
        key(kinetra::Key::r);
        lift();
        CHECK(seed() == 5);
    }
    SUBCASE("NEW GAME in the opponent's turn stays yours to press") {
        player.tap(player.center(sq("d3")));
        down(player.layout.new_game.center());
        frames_until_answered(player);
        lift();
        CHECK(seed() == 5);
    }
    SUBCASE("explain mode closed by the mouse and the settings panel closed by its key") {
        for (const bool panel : {false, true})
            for (const bool new_game : {true, false}) {
                CAPTURE(panel);
                CAPTURE(new_game);
                toggle(panel);
                REQUIRE((player.session->explaining() || player.touch.shows("reversi.settings.panel")));
                down(new_game ? player.layout.new_game.center() : player.center(first_choice()));
                toggle(panel);
                REQUIRE_FALSE(player.session->explaining());
                REQUIRE_FALSE(player.touch.shows("reversi.settings.panel"));
                lift();
                CHECK(moves() == 0);
                CHECK(seed() == 4);
            }
        player.tap(player.center(first_choice()));
        CHECK(moves() == 1);
    }
    SUBCASE("REMATCH, by a finger from the settings panel, explain mode or the game before") {
        play_a_game(player, [&](Vec2 point) { player.tap(point); });
        player.reach_end_screen();
        player.wait(1);
        for (const bool panel : {false, true}) {
            CAPTURE(panel);
            toggle(panel);
            down(phone / 2);
            toggle(panel);
            lift();
            CHECK(seed() == 4);
            CHECK(player.session->end_screen() != nullptr);
        }
        down(player.center(sq("d3")));
        key(kinetra::Key::enter);
        REQUIRE(seed() == 5);
        lift();
        CHECK(seed() == 5);
        CHECK(moves() == 0);
        player.tap(player.center(first_choice()));
        CHECK(moves() == 1);
    }
}

TEST_CASE("a finger held since before the lab opened places no disc, the next tap does") {
    const auto session = create_session({.seed = 4});
    kinetra::SyntheticInput fingers;
    kinetra::Camera2D camera;
    camera.viewport = phone;
    const Vec2 ring = layout_for(phone).square(sq("d3")).center();
    const auto frames = [&](int count) {
        for (int frame = 0; frame < count; ++frame)
            session->advance(1.0 / 60, fingers.next_frame(), camera);
    };
    fingers.touch_down(1, ring);
    fingers.next_frame();
    frames(5);
    fingers.touch_up(1);
    frames(2);
    CHECK(session->table().match().moves().empty());
    fingers.touch_tap(1, ring);
    frames(1);
    CHECK(session->table().match().moves().size() == 1);
}

TEST_CASE("a press in the opponent's turn is not kept for yours, on a square you may take then") {
    for (const Vec2 viewport : {desktop, phone}) {
        CAPTURE(viewport.x);
        Player ahead(viewport, {.seed = 4}), player(viewport, {.seed = 4});
        ahead.click(ahead.center(sq("d3")));
        const int answered = frames_until_answered(ahead);
        const Bitboard choices = ahead.table().match().choices();
        REQUIRE(choices != 0);
        player.click(player.center(sq("d3")));
        for (int frame = 0; frame < answered; ++frame) {
            REQUIRE(player.table().stage() == Stage::thinking);
            Square square = static_cast<Square>(frame % square_count);
            while ((choices & square_bit(square)) == 0)
                square = static_cast<Square>((square + 1) % square_count);
            if (frame % 2 == 0)
                player.click(player.center(square));
            else
                player.tap(player.center(square));
        }
        REQUIRE(player.table().stage() == Stage::choosing);
        player.wait(2);
        CHECK(player.table().match().moves().size() == 2);
        CHECK(player.table().stage() == Stage::choosing);
    }
}

TEST_CASE("a new game tells nothing of the game it ends, on whatever frame it starts") {
    const auto check_quiet = [](Player &player, std::uint32_t seed) {
        const auto heard = player.session->sounds().size();
        player.touch.input.tap(kinetra::Key::r);
        player.touch.frames(1);
        REQUIRE(player.table().match().settings().seed == seed + 1);
        REQUIRE(player.table().match().moves().empty());
        CHECK(player.session->effects().moments().empty());
        CHECK(player.session->effects().sparks().particles().empty());
        CHECK(player.session->sounds().size() == heard);
    };
    SUBCASE("while the board is still") {
        Player player(desktop, {.seed = 4});
        check_quiet(player, 4);
    }
    SUBCASE("around the frame in which the opponent places its disc") {
        Player ahead(desktop, {.seed = 4});
        ahead.click(ahead.center(sq("d3")));
        const int answered = frames_until_answered(ahead);
        for (const int frames : {answered - 2, answered - 1, answered}) {
            CAPTURE(frames - answered);
            Player player(desktop, {.seed = 4});
            player.click(player.center(sq("d3")));
            player.touch.frames(frames);
            check_quiet(player, 4);
        }
    }
    SUBCASE("around the frame in which a won game is told") {
        std::uint32_t seed = 0;
        for (bool won = false; !won; ++seed) {
            REQUIRE(seed < 100);
            Player player(desktop, {.seed = seed});
            play_a_game(player, [&](Vec2 point) { player.click(point); });
            won = disc_difference(player.table().match().position()) > 0;
            if (!won)
                continue;
            int told = 0;
            while (player.session->effects().moments().empty() ||
                   player.session->effects().moments().back().kind != MomentKind::won) {
                REQUIRE(++told < 1000);
                player.touch.frames(1);
            }
            REQUIRE(told > 1);
            for (const int frames : {told - 2, told - 1, told}) {
                CAPTURE(frames - told);
                Player leaving(desktop, {.seed = seed});
                play_a_game(leaving, [&](Vec2 point) { leaving.click(point); });
                leaving.touch.frames(frames);
                check_quiet(leaving, seed);
            }
        }
    }
}

TEST_CASE("NEW GAME by mouse and by tap in the frame of a placement gives only its click") {
    for (const Vec2 viewport : {desktop, phone})
        for (const bool calm : {false, true}) {
            CAPTURE(viewport.x);
            CAPTURE(calm);
            const MatchSettings settings{.seed = 4};
            Player ahead(viewport, settings, calm), player(viewport, settings, calm);
            ahead.click(ahead.center(sq("d3")));
            const int answered = frames_until_answered(ahead);
            player.click(player.center(sq("d3")));
            player.touch.frames(answered - 1);
            REQUIRE(player.table().stage() == Stage::thinking);
            const auto heard = player.session->sounds().size();
            if (viewport.x == desktop.x)
                player.click(player.layout.new_game.center());
            else
                player.tap(player.layout.new_game.center());
            CHECK(player.table().match().settings().seed == 5);
            CHECK(player.table().match().moves().empty());
            CHECK(player.session->effects().moments().empty());
            CHECK(player.session->effects().sparks().empty());
            CHECK(player.session->sounds().size() == heard + 1);
        }
}

TEST_CASE("the log tells the end of a game that R leaves in the frame in which it ends") {
    const auto play = [](Player &player, std::size_t until) {
        int since_press = 0;
        while (player.table().stage() != Stage::over && player.table().match().moves().size() < until)
            if (player.table().stage() == Stage::choosing) {
                player.click(
                    player.center(static_cast<Square>(std::countr_zero(player.table().match().choices()))));
                since_press = 0;
            } else {
                player.touch.frames(1);
                ++since_press;
            }
        return since_press;
    };
    for (std::uint32_t seed = 0;; ++seed) {
        REQUIRE(seed < 100);
        Player ahead(desktop, {.seed = seed});
        const int last = play(ahead, 1000);
        const std::size_t moves = ahead.table().match().moves().size();
        if (last == 0)
            continue;
        CAPTURE(seed);
        kinetra::Log log;
        const auto &ring = log.add_sink<kinetra::RingLogSink>(1000);
        Player player(desktop, {.seed = seed});
        player.session->attach_log(&log);
        const int waited = play(player, moves - 1);
        player.touch.frames(last - waited - 1);
        REQUIRE(player.table().stage() == Stage::thinking);
        player.touch.input.tap(kinetra::Key::r);
        player.touch.frames(1);
        REQUIRE(player.table().match().settings().seed == seed + 1);
        std::vector<std::string> told;
        for (const auto &record : ring.records())
            if (record.category == "reversi.match")
                told.push_back(record.message);
        CHECK(told == std::vector<std::string>{"over", "new game"});
        return;
    }
}

TEST_CASE("a turn held behind the settings panel goes on where it was, to the same answer" *
          doctest::test_suite("long")) {
    for (const Opponent opponent : {Opponent::random, Opponent::alpha_beta, Opponent::solver}) {
        CAPTURE(card_of(opponent).name);
        const MatchSettings settings{.seed = 4, .opponent = opponent};
        Player straight(desktop, settings), held(desktop, settings);
        straight.click(straight.center(sq("d3")));
        const int whole = frames_until_answered(straight);
        held.click(held.center(sq("d3")));
        const int before = static_cast<int>((first_flip_seconds + flip_seconds / 2) * 60);
        held.touch.frames(before);
        const auto turning = [&] {
            return held.session->effects().disc(sq("d4"), held.table(), theme().motion);
        };
        held.touch.input.tap(kinetra::Key::control);
        held.touch.frames(1);
        const DiscPose pose = turning();
        REQUIRE(pose.open < 1);
        for (int frame = 0; frame < 300; ++frame) {
            held.touch.frames(1);
            REQUIRE(turning().open == pose.open);
            REQUIRE(held.session->effects().moments().empty());
        }
        CHECK(held.table().match().moves().size() == 1);
        held.touch.input.tap(kinetra::Key::control);
        const int after = frames_until_answered(held);
        CHECK(before + after >= whole);
        CHECK(before + after <= whole + 2);
        CHECK(held.table().match().moves() == straight.table().match().moves());
    }
}
