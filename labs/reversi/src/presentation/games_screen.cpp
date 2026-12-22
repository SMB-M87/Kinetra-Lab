#include "reversi/presentation/games_screen.h"

#include "reversi/insight.h"
#include "reversi/presentation/layout.h"
#include "reversi/presentation/screen.h"
#include "reversi/presentation/table.h"
#include "reversi/presentation/theme.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/gestures.h>

#include <algorithm>
#include <string_view>
#include <utility>

namespace reversi {
namespace {
namespace ui = kinetra::ui;
using kinetra::Color;
using kinetra::Vec2;

constexpr std::string_view list_card = "reversi.games.list", board_card = "reversi.games.board",
                           about_card = "reversi.games.about", chart_card = "reversi.games.chart",
                           filter_card = "reversi.games.filter", leave_card = "reversi.games.leave",
                           steps_card = "reversi.games.steps", judgement_card = "reversi.games.judgement";
constexpr std::array<std::string_view, 4> step_labels{"START", "<", ">", "END"};

float whole_squares(float side) {
    return static_cast<float>(board_side * std::max(0, static_cast<int>(side) / board_side));
}

float snapped(float length) {
    return kinetra::overlay::snapped({length, 0}).x;
}

struct Sizes {
    float margin, gap, control, about, limit, chart, side_least, side_most, row;

    explicit Sizes(float scale)
        : margin(snapped(8 * scale)), gap(snapped(6 * scale)),
          control(std::max(kinetra::min_touch_target, snapped(30 * scale))),
          about(std::max(control, snapped(38 * scale))), limit(snapped(10 * scale)),
          chart(snapped(62 * scale)),
          side_least(std::max(snapped(190 * scale), 4 * kinetra::min_touch_target + 3 * gap)),
          side_most(snapped(300 * scale)), row(snapped(50 * scale)) {}
};

void place_steps(GamesLayout &layout, ui::Rect area, float gap) {
    const auto places = ui::columns(area, std::array{ui::fill, ui::fill, ui::fill, ui::fill}, gap);
    std::ranges::copy(places, layout.steps.begin());
}

void place_header(GamesLayout &layout, ui::Rect area, float gap) {
    const auto places = ui::columns(area, std::array{0.4f * area.size.x, ui::fill}, gap);
    layout.leave = places[0];
    layout.filter = places[1];
}

ui::Rect square_in(ui::Rect area, float side) {
    return {kinetra::overlay::snapped(area.center() - Vec2{side, side} / 2), {side, side}};
}

GamesLayout three_columns(ui::Rect area, const Sizes &sizes, float board) {
    const float side = std::min(sizes.side_most, snapped((area.size.x - board) / 2 - 2 * sizes.gap));
    const float across = 2 * side + board + 4 * sizes.gap;
    const ui::Rect middle{{area.center().x - across / 2, area.top()}, {across, area.size.y}};
    const auto columns = ui::columns(middle, std::array{side, board, ui::fill}, 2 * sizes.gap);
    GamesLayout layout;
    layout.beside = true;
    layout.board = square_in(columns[1], board);
    const auto left = ui::rows(columns[0], std::array{sizes.control, ui::fill, sizes.limit}, sizes.gap);
    place_header(layout, left[0], sizes.gap);
    layout.list = left[1];
    layout.limit = left[2];
    const float chart = std::min(2 * sizes.chart, area.size.y - sizes.about - sizes.control - 2 * sizes.gap);
    const auto right =
        ui::rows(columns[2], std::array{sizes.about, chart, sizes.control, ui::fill}, sizes.gap);
    layout.about = right[0];
    layout.chart = right[1];
    place_steps(layout, right[2], sizes.gap);
    layout.ladder = right[3];
    return layout;
}

GamesLayout one_column(ui::Rect area, const Sizes &sizes, float board) {
    const auto rows = ui::rows(
        area,
        std::array{sizes.control, ui::fill, sizes.limit, board, sizes.about, sizes.chart, sizes.control},
        sizes.gap);
    GamesLayout layout;
    place_header(layout, rows[0], sizes.gap);
    layout.list = rows[1];
    layout.limit = rows[2];
    layout.board = square_in(rows[3], board);
    layout.about = rows[4];
    layout.chart = rows[5];
    place_steps(layout, rows[6], sizes.gap);
    return layout;
}

std::string_view result_word(const Match &match) {
    if (match.given_up())
        return "GAVE UP";
    const auto result = match.result();
    return result == Result::won ? "WON" : result == Result::lost ? "LOST" : "DREW";
}

std::string taken_back_text(const Match &match) {
    return match.take_backs() == 0 ? "" : ", " + std::to_string(match.take_backs()) + " undone";
}

Color result_color(const ui::Palette &colors, const Match &match) {
    const auto result = match.result();
    return result == Result::won ? colors.on : result == Result::lost ? colors.danger : colors.text;
}

int discs_of(const Position &position, Side side) {
    return disc_count(position.of(side));
}

void words(ui::Frame &frame, ui::TextRole role, std::string_view text, Vec2 corner, Color color) {
    ui::draw_text(*frame.runtime(), frame.theme(), role, text, corner, frame.scale(), color);
}

void words_within(ui::Frame &frame, ui::TextRole role, std::string_view text, Vec2 corner, float width,
                  Color color) {
    const float drawn = ui::drawn_text_width(*frame.runtime(), frame.theme(), role, text) * frame.scale();
    const float fit = drawn > width ? width / drawn : 1.f;
    ui::draw_text(*frame.runtime(), frame.theme(), role, text, corner, frame.scale() * fit, color);
}

std::string discs_text(const Judgement &judgement) {
    return (judgement.exact ? "" : "about ") + std::to_string(judgement.lost) +
           (judgement.lost == 1 ? " disc" : " discs");
}

void small_board(ui::Frame &frame, ui::Rect area, const Position &position) {
    ui::draw_frame(*frame.runtime(), area, {.fill = board_color::square}, 1);
    const Vec2 cell = area.size / static_cast<float>(board_side);
    for (Square square = 0; square < square_count; ++square)
        for (const Side side : {Side::black, Side::white})
            if ((position.of(side) & square_bit(square)) != 0) {
                const int column = square % board_side, row = square / board_side;
                const Vec2 corner =
                    area.corner + Vec2{static_cast<float>(column) * cell.x, static_cast<float>(row) * cell.y};
                ui::draw_frame(*frame.runtime(), ui::inset({corner, cell}, 0.5f),
                               {.fill = side == Side::black ? board_color::black : board_color::white}, 1);
            }
}
}

GamesLayout games_layout(Vec2 viewport) {
    const Sizes sizes(kinetra::DebugMenu::scale(viewport));
    const float top = kinetra::SettingsOverlay::toolbar_height + sizes.margin;
    const ui::Rect area{
        {sizes.margin, top},
        {std::max(0.f, viewport.x - 2 * sizes.margin), std::max(0.f, viewport.y - top - sizes.margin)}};
    const float beside =
        whole_squares(std::min(area.size.y, area.size.x - 2 * sizes.side_least - 4 * sizes.gap));
    const float list = std::max(sizes.row, 0.15f * area.size.y);
    const float under =
        whole_squares(std::min(area.size.x, area.size.y - 2 * sizes.control - sizes.about - sizes.limit -
                                                sizes.chart - list - 6 * sizes.gap));
    return beside >= under ? three_columns(area, sizes, beside) : one_column(area, sizes, under);
}

std::string game_lines(const SavedGame &game) {
    const Match &match = game.match;
    const Side human = match.settings().human;
    return std::string(result_word(match)) + " " + std::to_string(discs_of(match.position(), human)) +
           " to " + std::to_string(discs_of(match.position(), opponent(human))) + taken_back_text(match) +
           "\nagainst " + std::string(card_of(match.settings().opponent).name) + "\nas " +
           (human == Side::black ? "Black" : "White") + ", " + game.date;
}

std::string step_line(const Replay &replay, const MatchSettings &settings) {
    if (replay.step() == 0)
        return "The start, before " + std::to_string(replay.last()) +
               (replay.last() == 1 ? " move" : " moves");
    const std::string who =
        replay.mover() == settings.human ? "you" : std::string(card_of(settings.opponent).name);
    return "Move " + std::to_string(replay.step()) + " of " + std::to_string(replay.last()) + ": " + who +
           ", " + move_name(replay.move());
}

std::string judgement_line(const Replay &replay, const Review &review) {
    if (replay.step() == 0)
        return "Step on to see what SOLVER thinks of each move";
    const auto &judgement = review.of_move(replay.step());
    if (!judgement)
        return "SOLVER has not looked at this move yet";
    if (judgement->forced)
        return judgement->played.is_pass() ? "No move to make: a pass" : "The only move there was";
    if (judgement->lost == 0)
        return judgement->exact ? "No move was better, searched to the end"
                                : "SOLVER's estimate: no move was better";
    return move_name(judgement->best) + (judgement->exact ? " was better by " : " looked better by ") +
           discs_text(*judgement);
}

std::string costliest_line(const Match &match, const Review &review) {
    if (!review.done())
        return "SOLVER looks back: " + std::to_string(review.judged()) + " of " +
               std::to_string(review.moves()) + " moves";
    const auto step = review.costliest();
    if (!step)
        return "SOLVER found no move that cost you a disc";
    return (match.result() == Result::lost ? "LOST AT MOVE " : "COSTLIEST: MOVE ") + std::to_string(*step) +
           ", " + discs_text(*review.of_move(*step)) + "  >";
}

std::string totals_line(const Ladder &ladder, std::optional<Opponent> opponent) {
    if (opponent)
        return std::string(card_of(*opponent).name) + ": " + tally_line(ladder.tally(*opponent));
    Tally all;
    for (std::size_t rung = 0; rung < opponent_count; ++rung) {
        const Tally &tally = ladder.tally(static_cast<Opponent>(rung));
        all.won += tally.won;
        all.drawn += tally.drawn;
        all.lost += tally.lost;
    }
    return "All: " + tally_line(all);
}

ui::Rect chart_plot(const ui::Frame &frame, ui::Rect area) {
    const float words =
        (ui::text_height(frame.theme(), ui::TextRole::small) + frame.theme().metrics.gap) * frame.scale();
    return {{area.left(), area.top() + words}, {area.size.x, std::max(0.f, area.size.y - words)}};
}

void draw_disc_chart(ui::Frame &frame, ui::Rect area, const DiscChart &chart) {
    kinetra::Runtime *runtime = frame.runtime();
    if (!runtime || chart.positions.empty())
        return;
    const ui::Theme &look = frame.theme();
    const float scale = frame.scale(), pixels = runtime->camera.pixels_per_unit;
    const ui::Rect plot = chart_plot(frame, area);
    ui::draw_frame(*runtime, plot, ui::control_frame(look, false), scale);
    const ui::Rect inner = ui::inset(plot, look.metrics.padding * scale / 2);
    const std::size_t last = chart.positions.size() - 1;
    const auto across = [&](std::size_t step) {
        return last == 0 ? inner.left()
                         : inner.left() + inner.size.x * static_cast<float>(step) / static_cast<float>(last);
    };
    const auto line = [&](Vec2 from, Vec2 to, float width, Color color) {
        runtime->renderer().line(runtime->camera.screen_to_world(from), runtime->camera.screen_to_world(to),
                                 width / pixels, color);
    };
    const auto height = [&](int discs) {
        return inner.bottom() - inner.size.y * static_cast<float>(discs) / static_cast<float>(square_count);
    };
    const float half = height(square_count / 2);
    line({inner.left(), half}, {inner.right(), half}, 1, look.colors.border);
    const auto bar = [&](std::size_t index, const Judgement &judgement) {
        const bool yours = judgement.mover == chart.human;
        const float reach =
            std::min(0.5f, 2 * static_cast<float>(judgement.lost) / static_cast<float>(square_count)) *
            inner.size.y;
        const float width = std::max(2.f, 0.6f * inner.size.x / static_cast<float>(last));
        Color color = yours ? look.colors.accent : board_color::newest;
        color.a = 0.5f;
        ui::draw_frame(*runtime, {{across(index) - width / 2, yours ? half : half - reach}, {width, reach}},
                       {.fill = color}, 1);
    };
    if (chart.review) {
        for (std::size_t index = 1; index <= last; ++index)
            if (const auto &judgement = chart.review->of_move(index); judgement && judgement->lost > 0)
                bar(index, *judgement);
        if (const auto costliest = chart.review->done() ? chart.review->costliest() : std::nullopt) {
            const float at = across(*costliest);
            line({at, plot.top()}, {at, plot.bottom()}, 1.5f * scale, look.colors.warning);
            runtime->renderer().circle(runtime->camera.screen_to_world({at, plot.top()}),
                                       3.5f * scale / pixels, look.colors.warning);
        }
    }
    const std::size_t step = std::min(chart.step, last);
    line({across(step), plot.top()}, {across(step), plot.bottom()}, std::max(1.f, scale), look.colors.dim);
    float word = area.left();
    const auto series = [&](Side side, std::string_view name, Color color) {
        const auto at = [&](std::size_t index) {
            return Vec2{across(index), height(discs_of(chart.positions[index], side))};
        };
        for (std::size_t index = 1; index <= last; ++index)
            line(at(index - 1), at(index), 2 * scale, color);
        runtime->renderer().circle(runtime->camera.screen_to_world(at(step)), 3 * scale / pixels, color);
        const float middle = area.top() + ui::text_height(look, ui::TextRole::small) * scale / 2;
        line({word, middle}, {word + 10 * scale, middle}, 2 * scale, color);
        word += 14 * scale;
        const std::string text =
            std::string(name) + " " + std::to_string(discs_of(chart.positions[step], side));
        words(frame, ui::TextRole::small, text, {word, area.top()}, look.colors.text);
        word += ui::drawn_text_width(*runtime, look, ui::TextRole::small, text) * scale + 10 * scale;
    };
    series(opponent(chart.human), card_of(chart.opponent).name, board_color::newest);
    series(chart.human, "YOU", look.colors.accent);
}

GamesScreen::GamesScreen(std::vector<SavedGame> games, bool waiting, std::string_view first_shown)
    : games_(std::move(games)), reviews_(games_.size()), waiting_(waiting) {
    show_only(std::nullopt);
    const auto first = std::ranges::find(games_, first_shown, &SavedGame::entry);
    if (first == games_.end())
        return;
    list_.selected = static_cast<std::size_t>(first - games_.begin());
    list_.scroll = static_cast<float>(list_.selected);
    show_selected();
}

const SavedGame *GamesScreen::shown() const {
    return list_.selected < listed_.size() ? &games_.at(listed_[list_.selected]) : nullptr;
}

const Review *GamesScreen::review() const {
    if (list_.selected >= listed_.size())
        return nullptr;
    const auto &review = reviews_.at(listed_[list_.selected]);
    return review ? &*review : nullptr;
}

void GamesScreen::look_back() {
    const auto now = list_.selected < listed_.size() ? std::optional(listed_[list_.selected]) : std::nullopt;
    if (reviewed_ && reviewed_ != now)
        reviews_.at(*reviewed_)->rest();
    reviewed_ = now;
    if (!now)
        return;
    auto &review = reviews_.at(*now);
    if (review)
        review->advance(nodes_per_frame);
    else
        review.emplace(games_.at(*now).match);
}

bool GamesScreen::costliest_button(ui::Frame &frame, ui::Rect area, bool live, bool pointed) {
    const Review *review = this->review();
    const auto step = review && review->done() ? review->costliest() : std::nullopt;
    frame.explain(area, step ? judgement_card : about_card);
    if (!step)
        return false;
    const auto actions = kinetra::ui_actions(frame.input());
    const bool over = area.contains(actions.point.position);
    if (kinetra::Runtime *runtime = frame.runtime())
        ui::draw_frame(*runtime, area, ui::control_frame(frame.theme(), over), frame.scale());
    const bool pressed = live && pointed && over && actions.point.started;
    if (live && (pressed || frame.input().hit(kinetra::Key::m)))
        replay_->go_to(*step);
    return pressed;
}

void GamesScreen::show_only(std::optional<Opponent> opponent) {
    filter_ = opponent;
    listed_.clear();
    rows_.clear();
    for (std::size_t index = 0; index < games_.size(); ++index)
        if (!opponent || games_[index].match.settings().opponent == *opponent) {
            listed_.push_back(index);
            rows_.push_back(game_lines(games_[index]));
        }
    if (rows_.empty())
        rows_.emplace_back("No game kept yet:\nfinish one, and you can\nreplay it here.");
    list_ = {.focused = true};
    show_selected();
}

std::optional<Opponent> GamesScreen::next_filter() const {
    for (std::size_t rung = filter_ ? static_cast<std::size_t>(*filter_) + 1 : 0; rung < opponent_count;
         ++rung)
        if (std::ranges::any_of(games_, [rung](const SavedGame &game) {
                return static_cast<std::size_t>(game.match.settings().opponent) == rung;
            }))
            return static_cast<Opponent>(rung);
    return std::nullopt;
}

void GamesScreen::show_selected() {
    if (const SavedGame *game = shown())
        replay_.emplace(game->match);
    else
        replay_.reset();
}

bool GamesScreen::step_buttons(ui::Frame &frame, const GamesLayout &layout, bool live, bool pointed) {
    std::array<bool, 4> pressed{};
    for (std::size_t index = 0; index < pressed.size(); ++index)
        pressed.at(index) =
            ui::button(frame, layout.steps.at(index), step_labels.at(index), steps_card) && pointed;
    if (!replay_ || !live)
        return false;
    const auto &input = frame.input();
    if (pressed[0])
        replay_->go_to(0);
    if (pressed[1] || input.hit(kinetra::Key::left))
        replay_->back();
    if (pressed[2] || input.hit(kinetra::Key::right))
        replay_->forward();
    if (pressed[3])
        replay_->go_to(replay_->last());
    return std::ranges::any_of(pressed, [](bool one) { return one; });
}

bool GamesScreen::seek_on_chart(ui::Frame &frame, ui::Rect area, bool live) {
    frame.explain(area, chart_card);
    const ui::WidgetId id = frame.id("", chart_card);
    const auto point = kinetra::ui_actions(frame.input()).point;
    const auto &fingers = frame.input().fingers;
    const auto held = std::ranges::find_if(fingers, [&](const kinetra::Finger &finger) {
        return chart_finger_ ? finger.went_down == *chart_finger_
                             : live && finger.started && area.contains(finger.start);
    });
    const bool by_finger = held != fingers.end();
    const bool started =
        by_finger ? !chart_finger_ : live && fingers.empty() && point.started && frame.hovered(area, id);
    if (started && !by_finger)
        frame.activate(id);
    if (!frame.runtime())
        chart_finger_ = by_finger && !held->ended ? std::optional(held->went_down) : std::nullopt;
    if (live && replay_ && (by_finger || frame.active() == id) && area.size.x > 0) {
        const float x = by_finger ? held->position.x : point.position.x;
        const float share = std::clamp((x - area.left()) / area.size.x, 0.f, 1.f);
        replay_->go_to(static_cast<std::size_t>(snapped(share * static_cast<float>(replay_->last()))));
    }
    return started;
}

void GamesScreen::draw_rows(ui::Frame &frame, ui::Rect area, const ui::ListState &list) const {
    if (!frame.runtime())
        return;
    const float scale = frame.scale(), padding = frame.theme().metrics.padding * scale;
    for (std::size_t row = 0; row < listed_.size(); ++row) {
        const ui::Rect place = ui::list_row(frame, area, list, row, list_lines);
        if (place.size.y <= 0)
            continue;
        const Match &match = games_[listed_[row]].match;
        const ui::Rect inside = ui::inset(place, 2 * scale);
        ui::draw_frame(*frame.runtime(), {inside.corner, {3 * scale, inside.size.y}},
                       {.fill = result_color(frame.theme().colors, match)}, 1);
        const float side = whole_squares(inside.size.y);
        small_board(frame,
                    {kinetra::overlay::snapped({place.right() - padding - side, place.center().y - side / 2}),
                     {side, side}},
                    match.position());
    }
}

void GamesScreen::draw_words(ui::Frame &frame, const GamesLayout &layout, const Ladder &ladder) const {
    frame.explain(layout.limit, list_card);
    if (!frame.runtime())
        return;
    const ui::Theme &look = frame.theme();
    const auto count = std::to_string(listed_.size()) + (listed_.size() == 1 ? " game" : " games");
    words_within(frame, ui::TextRole::small,
                 waiting_ ? count + ", the newest not saved yet" : totals_line(ladder, filter_),
                 layout.limit.corner, layout.limit.size.x, waiting_ ? look.colors.warning : look.colors.text);
    const SavedGame *game = shown();
    const Review *review = this->review();
    const float heading = ui::text_height(look, ui::TextRole::heading) * frame.scale();
    const float small = ui::text_height(look, ui::TextRole::small) * frame.scale();
    const float side = look.metrics.padding * frame.scale();
    const float space = std::max(0.f, (layout.about.size.y - heading - 2 * small) / 4);
    Vec2 corner = layout.about.corner + Vec2{side, space};
    const float width = layout.about.size.x - 2 * side;
    words_within(frame, ui::TextRole::heading,
                 replay_ && game ? step_line(*replay_, game->match.settings()) : "No game to replay", corner,
                 width, look.colors.bright);
    if (!replay_ || !game || !review)
        return;
    corner.y += heading + space;
    words_within(frame, ui::TextRole::small, judgement_line(*replay_, *review), corner, width,
                 look.colors.text);
    corner.y += small + space;
    words_within(frame, ui::TextRole::small, costliest_line(game->match, *review), corner, width,
                 review->done() && review->costliest() ? look.colors.warning : look.colors.dim);
}

void GamesScreen::mark_better(ui::Frame &frame, ui::Rect area) const {
    const Review *review = this->review();
    if (!frame.runtime() || !replay_ || !review || replay_->step() == 0)
        return;
    const auto &judgement = review->of_move(replay_->step());
    if (judgement && judgement->lost > 0)
        ui::draw_frame(*frame.runtime(),
                       ui::inset(Layout{.board = area}.square(judgement->best.square), area.size.x / 240),
                       {.fill = {0, 0, 0, 0},
                        .border = frame.theme().colors.warning,
                        .border_width = area.size.x / 160 + 1},
                       1);
}

GamesScreen::Press GamesScreen::frame(ui::Frame &frame, const GamesLayout &layout, const Ladder &ladder,
                                      bool live, bool pointed) {
    Press press;
    const bool pressable = live && pointed;
    press.leave = ui::button(frame, layout.leave, "TO THE GAME", leave_card) && pressable;
    const std::string shown_only(filter_ ? card_of(*filter_).name : "ALL OPPONENTS");
    const bool filtered = ui::button(frame, layout.filter, shown_only, filter_card) && pressable;
    if (filtered)
        show_only(next_filter());
    ui::ListState still = list_;
    const bool list_live = live && (pointed || !kinetra::ui_actions(frame.input()).point.started);
    ui::ListState &list = list_live ? list_ : still;
    const bool selected = ui::list(frame, layout.list, rows_, list, list_card, list_lines) && list_live;
    list.focused = true;
    if (selected)
        show_selected();
    draw_rows(frame, layout.list, list);
    frame.explain(layout.board, board_card);
    still_board(frame, layout.board, replay_ ? replay_->position() : Position{},
                replay_ ? replay_->move().square : Move::no_square);
    mark_better(frame, layout.board);
    const bool sought = seek_on_chart(frame, layout.chart, pressable);
    const bool stepped = step_buttons(frame, layout, live, pressable);
    const bool jumped = costliest_button(frame, layout.about, live, pressable);
    const SavedGame *game = shown();
    if (replay_ && game)
        draw_disc_chart(frame, layout.chart,
                        {.positions = replay_->positions(),
                         .human = game->match.settings().human,
                         .opponent = game->match.settings().opponent,
                         .step = replay_->step(),
                         .review = review()});
    draw_words(frame, layout, ladder);
    ladder_table(frame, layout.ladder, ladder, filter_);
    press.pressed = press.leave || filtered || selected || sought || stepped || jumped;
    if (live && (frame.input().hit(kinetra::Key::escape) || frame.input().hit(kinetra::Key::g)))
        press.leave = true;
    return press;
}
}
