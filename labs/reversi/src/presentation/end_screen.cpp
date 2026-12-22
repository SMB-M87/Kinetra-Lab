#include "reversi/presentation/end_screen.h"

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
    if (kept == Kept::for_now)
        screen.sections.emplace_back(
            ui::EndNotes{{"This result could not be saved: it counts until you leave for the menu."}});
    screen.action = "REMATCH";
    screen.hint = "Space, Enter, click or tap";
    screen.card = std::string(end_screen_card);
    screen.max_width = 420;
    return screen;
}
}
