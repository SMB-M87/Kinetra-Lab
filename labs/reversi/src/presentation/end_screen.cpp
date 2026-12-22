#include "reversi/presentation/end_screen.h"

#include "reversi/presentation/games_screen.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <cstddef>
#include <variant>

#include <string>
#include <utility>

namespace reversi {
namespace {
namespace ui = kinetra::ui;

ui::EndFigure figure(std::string label, int value) {
    ui::EndFigure shown;
    shown.label = std::move(label);
    shown.value = std::to_string(value);
    return shown;
}

std::string more_discs(int discs) {
    return std::to_string(discs) + (discs == 1 ? " more disc" : " more discs");
}
}

ui::EndScreen end_screen_of(const Match &match, const Tally &tally, Kept kept) {
    const Side human = match.settings().human;
    const int own = disc_count(match.position().of(human));
    const int other = disc_count(match.position().of(opponent(human)));
    const auto end = match.result();
    const std::string name(card_of(match.settings().opponent).name);
    ui::EndScreen screen;
    if (match.given_up()) {
        screen.title = "YOU GAVE UP";
        screen.subtitle = name + " wins; the game counts as lost.";
    } else if (end == Result::won) {
        screen.title = "YOU WON";
        screen.subtitle = "You have " + more_discs(own - other) + " than " + name + ".";
    } else if (end == Result::lost) {
        screen.title = "YOU LOST";
        screen.subtitle = name + " has " + more_discs(other - own) + " than you.";
    } else {
        screen.title = "YOU DREW";
        screen.subtitle = "You and " + name + " have the same number of discs.";
    }
    screen.sections.emplace_back(ui::EndFigures{{figure("YOU", own), figure(name, other)}, 2});
    if (tally.games() > 0)
        screen.sections.emplace_back(ui::EndNotes{{"Against " + name + ": " + tally_line(tally) + "."}});
    if (match.take_backs() > 0)
        screen.sections.emplace_back(ui::EndNotes{{"You took back " + std::to_string(match.take_backs()) +
                                                   (match.take_backs() == 1 ? " move." : " moves.")}});
    if (kept == Kept::for_now)
        screen.sections.emplace_back(
            ui::EndNotes{{"This result could not be saved: it counts until you leave for the menu."}});
    if (kept == Kept::without_moves)
        screen.sections.emplace_back(
            ui::EndNotes{{"Its moves could not be saved: you can replay it until you leave for the menu."}});
    ui::EndSeries moves;
    screen.sections.emplace_back(std::move(moves));
    screen.action = "REMATCH";
    screen.hint = "Space, Enter, click or tap";
    screen.card = std::string(end_screen_card);
    screen.max_width = 420;
    return screen;
}

ui::EndRow games_button_row(const ui::Frame &frame) {
    const ui::Theme &look = frame.theme();
    return {.widths = {(ui::text_width(look, ui::TextRole::body, games_label) + 4 * look.metrics.padding) *
                       frame.scale()},
            .action = 1};
}

EndExtras end_extras(const ui::Frame &frame, ui::Rect area, const ui::EndScreen &screen) {
    const ui::EndScreenLayout layout = ui::end_screen_layout(frame, area, screen);
    EndExtras places;
    for (std::size_t index = 0; index < screen.sections.size(); ++index)
        if (std::holds_alternative<ui::EndSeries>(screen.sections[index]))
            places.chart = layout.sections[index];
    if (!layout.row.empty())
        places.games = layout.row.front();
    return places;
}

bool end_extras_frame(ui::Frame &frame, const EndExtras &places, const Replay &replay,
                      const MatchSettings &settings, const ui::EndScreenState &state) {
    std::optional<kinetra::ScopedOpacity> fade;
    if (kinetra::Runtime *runtime = frame.runtime()) {
        fade.emplace(runtime->renderer(), state.opacity(frame.theme().motion));
        if (places.chart.size.y > 0)
            ui::draw_frame(*runtime, places.chart, {.fill = frame.theme().colors.surface}, 1);
    }
    if (places.chart.size.y > 0) {
        frame.explain(places.chart, end_chart_card);
        draw_disc_chart(frame, places.chart,
                        {.positions = replay.positions(),
                         .human = settings.human,
                         .opponent = settings.opponent,
                         .step = replay.last()});
    }
    if (places.games.size.x <= 0)
        return false;
    const bool pressed = ui::button(frame, places.games, games_label, games_card);
    const auto actions = kinetra::ui_actions(frame.input());
    const ui::Rect reach =
        ui::touch_target(places.games, ui::touch_minimum(actions.device, frame.input().density));
    const bool locked = std::ranges::any_of(state.locked_fingers, [&](std::int64_t id) {
        return std::ranges::any_of(frame.input().fingers, [id](const kinetra::Finger &finger) {
            return finger.id == id && finger.ended;
        });
    });
    return state.unlocked() && !locked &&
           (pressed || (actions.point.started && reach.contains(actions.point.position)));
}
}
