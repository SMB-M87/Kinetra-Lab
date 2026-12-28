#include "evo/presentation/end_screen.h"

#include "evo/configuration.h"
#include "evo/presentation/newcomer_view.h"
#include "evo/presentation/presentation.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <array>
#include <unordered_map>
#include <utility>

namespace evo {
namespace ui = kinetra::ui;
using kinetra::Vec2;

namespace {
constexpr std::size_t ladder_section = 1, refusal_section = 2;
constexpr float tree_share = 0.5f, tree_aspect = 1.25f;
constexpr float founder_dot = 5, dot = 3, dot_share = 0.35f, tree_line = 1.5f, cross = 5;
constexpr float least_beside = 3;

ui::EndFigure figure(std::string label, std::string value) {
    ui::EndFigure shown;
    shown.label = std::move(label);
    shown.value = std::move(value);
    return shown;
}

std::string family_name(std::string_view line) {
    return written_name(line) + "'s line";
}

ui::EndTable ladder_table(const RunEnd &end, const WorldSettings &settings) {
    ui::EndTable table;
    table.label = "THE LADDER";
    for (const auto rung : card_rungs_of(settings.habitat)) {
        const auto &reached = end.ladder.reached(rung);
        const auto step = reached.value_or(Reached{});
        table.rows.push_back({{std::string(rung_name(rung)),
                               step.tick ? run_time(*step.tick, settings.tick_seconds)
                               : reached ? std::string(earlier_label)
                                         : "-",
                               step.generation ? "GEN " + std::to_string(*step.generation) : ""},
                              !reached});
    }
    table.view =
        ui::EndView{end.won() ? "FAMILY TREE: GOLD WHERE IT LIVES" : "FAMILY TREE", tree_share, tree_aspect};
    return table;
}
}

std::vector<EndButton> end_buttons(std::string_view leaver) {
    std::vector<EndButton> buttons{
        {std::string(look_label), std::string(brief_look_label), "evo.end.lab", EndChoice::lab},
        {std::string(launcher_label), std::string(launcher_label), "evo.end.launcher", EndChoice::launcher}};
    if (!leaver.empty())
        buttons.push_back({std::string(send_label) + ' ' + std::string(leaver), std::string(send_label),
                           "evo.end.send", EndChoice::send});
    return buttons;
}

std::string_view end_card(Ending ending) {
    switch (ending) {
    case Ending::field:
        return "evo.end.field";
    case Ending::river:
        return "evo.end.river";
    case Ending::died_out:
        break;
    }
    return "evo.end.died_out";
}

std::string end_title(const RunEnd &end, std::string_view line) {
    switch (end.ending) {
    case Ending::field:
        return "THE FIELD STANDS";
    case Ending::river:
        return "THE RIVER IS REACHED";
    case Ending::died_out:
        break;
    }
    return std::string(line) + "'S LINE ENDED";
}

std::string end_reason(const RunEnd &end, std::string_view line, const WorldSettings &settings) {
    if (end.won()) {
        const auto built = built_words(Craft::farming);
        const auto deed = end.ending == Ending::river
                              ? std::string("reached the river")
                              : std::string(built.verb) + " its first " + std::string(built.thing);
        return family_name(line) + " " + deed + " in " + run_time(end.tick, settings.tick_seconds) +
               ", at generation " + std::to_string(end.generation) + ".";
    }
    std::string reason = end.generation == 0   ? "It ended with its founder"
                         : end.generation == 1 ? "Lasted 1 generation"
                                               : "Lasted " + std::to_string(end.generation) + " generations";
    std::optional<Rung> last;
    for (const auto rung : card_rungs_of(settings.habitat))
        if (end.ladder.reached(rung))
            last = rung;
    if (last)
        reason += " and reached " + std::string(rung_name(*last));
    return reason + ".";
}

ui::EndScreen end_screen_of(const RunEnd &end, std::string_view line, const WorldSettings &settings) {
    ui::EndScreen screen;
    screen.title = end_title(end, line);
    screen.subtitle = end_reason(end, line, settings);
    ui::EndFigures figures;
    figures.figures = {figure("TIME", run_time(end.tick, settings.tick_seconds)),
                       figure("GENERATIONS", std::to_string(end.generation)),
                       figure("MOST ALIVE", std::to_string(end.most_alive)),
                       figure("SEED", std::to_string(end.seed))};
    screen.sections.emplace_back(std::move(figures));
    screen.sections.emplace_back(ladder_table(end, settings));
    screen.action = end.won() ? "AGAIN" : "TRY AGAIN";
    screen.hint = "SPACE, ENTER, CLICK OR TAP";
    screen.card = std::string(end_card(end.ending));
    return screen;
}

void fit_end_screen(ui::EndScreen &screen, const ui::Frame &frame, ui::Rect area) {
    auto buttons = end_buttons();
    fit_end_screen(screen, frame, area, buttons);
}

void fit_end_screen(ui::EndScreen &screen, const ui::Frame &frame, ui::Rect area,
                    std::vector<EndButton> &buttons) {
    const auto &theme = frame.theme();
    const float scale = frame.scale(), pad = theme.metrics.padding * scale;
    screen.narrow_width = end_narrow_width * scale;
    screen.row.reset();
    const auto layout = ui::end_screen_layout(frame, area, screen);
    const float all = layout.card.size.x - 4 * pad - layout.action.size.x;
    ui::EndRow row;
    const auto room_beside = [&] {
        float room = all;
        row.widths.clear();
        for (const auto &button : buttons) {
            row.widths.push_back(scale * std::max(ui::text_width(theme, ui::TextRole::body, button.label),
                                                  2 * theme.metrics.row_height));
            room -= row.widths.back() + theme.metrics.gap * scale;
        }
        return room / (2 * static_cast<float>(buttons.size()));
    };
    for (auto &button : buttons)
        button.label = button.full;
    float beside = room_beside();
    for (auto &button : buttons)
        if (beside < least_beside * scale) {
            button.label = button.brief;
            beside = room_beside();
        }
    beside = std::clamp(beside, 0.f, 2 * pad);
    for (auto &width : row.widths)
        width += 2 * beside;
    screen.row = std::move(row);
}

std::vector<ui::TreeNode> family_nodes(const std::vector<Kin> &family) {
    std::vector<ui::TreeNode> nodes;
    nodes.reserve(family.size());
    for (const auto &kin : family)
        nodes.push_back({kin.parent, !kin.died});
    std::vector<bool> leads(family.size());
    for (std::size_t child = family.size(); child-- > 0;) {
        const auto &kin = family[child];
        if (kin.died && !leads[child])
            continue;
        if (kin.parent)
            leads[*kin.parent] = true;
        if (kin.second_parent)
            leads[*kin.second_parent] = nodes[*kin.second_parent].marked = true;
    }
    return nodes;
}

std::vector<std::pair<std::size_t, std::size_t>> second_lines(const std::vector<Kin> &family,
                                                              std::span<const ui::TreePlace> places) {
    std::unordered_map<std::size_t, std::size_t> shown;
    for (std::size_t place = 0; place < places.size(); ++place)
        shown.emplace(places[place].node, place);
    std::vector<std::pair<std::size_t, std::size_t>> lines;
    for (std::size_t child = 0; child < places.size(); ++child)
        if (const auto second = family[places[child].node].second_parent)
            if (const auto parent = shown.find(*second); parent != shown.end())
                lines.emplace_back(parent->second, child);
    return lines;
}

std::optional<std::size_t> last_to_die(const std::vector<Kin> &family,
                                       const std::vector<ui::TreePlace> &places) {
    std::optional<std::size_t> last;
    for (std::size_t place = 0; place < places.size(); ++place)
        if (!last || family[places[*last].node].died < family[places[place].node].died)
            last = place;
    return last;
}

void EndCard::follow(const Application &application, double elapsed, bool modal) {
    const auto &end = application.run_end();
    const auto *line = application.line_end();
    if (!end && !line) {
        clear();
        return;
    }
    if (!application.ended()) {
        screen_.reset();
        return;
    }
    if (!hold_.started()) {
        hold_.start();
        return;
    }
    if (modal)
        return;
    if (screen_) {
        state_.advance(elapsed);
        return;
    }
    hold_.advance(elapsed);
    if (!hold_.done())
        return;
    const auto &settings = application.world().settings();
    if (!end) {
        const auto &world = application.world();
        newcomer_ = as_it_is_now(*line, application.newcomers(), world.ticks());
        screen_ = line_end_screen(*newcomer_, settings);
        buttons_ = line_end_buttons();
        state_ = {};
        state_.lock = end_lock_seconds;
        return;
    }
    screen_ = end_screen_of(*end, application.line_name(), settings);
    buttons_ = end_buttons(application.leaver() ? application.line_name() : std::string_view{});
    state_ = {};
    state_.lock = end_lock_seconds;
    rungs_ = card_rungs_of(settings.habitat);
    family_ = end->family;
    won_ = end->won();
    places_.clear();
}

void EndCard::refuse(std::string reason) {
    if (!screen_)
        return;
    screen_->sections.resize(refusal_section);
    screen_->sections.emplace_back(ui::EndNotes{{std::move(reason)}});
}

void EndCard::place_family(ui::Rect view) {
    if (!places_.empty() && placed_in_.corner == view.corner && placed_in_.size == view.size)
        return;
    placed_in_ = view;
    places_ = ui::tree_rows(view, family_nodes(family_));
}

void EndCard::draw_family(ui::Frame &frame, ui::Rect view) {
    if (view.size.y <= 0)
        return;
    place_family(view);
    auto &runtime = *frame.runtime();
    const auto &colors = frame.theme().colors;
    const auto &camera = runtime.camera;
    const float unit = frame.scale() / camera.pixels_per_unit;
    const kinetra::ScopedOpacity fade(runtime.renderer(), state_.opacity(frame.theme().motion));
    const auto color = [&](const ui::TreePlace &place) { return place.marked ? colors.warning : colors.dim; };
    const auto line = [&](Vec2 from, Vec2 to, kinetra::Color painted) {
        runtime.renderer().line(camera.screen_to_world(from), camera.screen_to_world(to), tree_line * unit,
                                painted);
    };
    for (const bool living : {false, true}) {
        for (const auto &[parent, child] : second_lines(family_, places_))
            if (places_[child].marked == living)
                line(places_[parent].cell.center(), places_[child].cell.center(), color(places_[child]));
        for (const auto &place : places_)
            if (place.above && place.marked == living)
                line(places_[*place.above].cell.center(), place.cell.center(), color(place));
    }
    for (const auto &place : places_) {
        const float largest = dot_share * std::min(place.cell.size.x, place.cell.size.y);
        const float radius = std::min((place.above ? dot : founder_dot) * frame.scale(), largest);
        runtime.renderer().circle(camera.screen_to_world(place.cell.center()),
                                  radius / camera.pixels_per_unit, color(place));
    }
    const auto last = won_ ? std::nullopt : last_to_die(family_, places_);
    if (!last)
        return;
    const auto &cell = places_[*last].cell;
    const float reach = std::min(cross * frame.scale(), std::min(cell.size.x, cell.size.y) / 2);
    line(cell.center() - Vec2{reach, reach}, cell.center() + Vec2{reach, reach}, colors.danger);
    line(cell.center() - Vec2{reach, -reach}, cell.center() + Vec2{reach, -reach}, colors.danger);
}

void EndCard::explain(ui::Frame &frame, const ui::EndScreenLayout &layout) const {
    frame.explain(layout.sections.front(), "evo.end.figures");
    const auto &steps = layout.tables.at(ladder_section);
    frame.explain(steps.table, "evo.end.ladder");
    for (std::size_t row = 0; row < steps.rows.size(); ++row)
        frame.explain(steps.rows[row], rung_card(rungs_[row]));
    frame.explain(layout.views.at(ladder_section), "evo.end.tree");
    if (layout.sections.size() > refusal_section)
        frame.explain(layout.sections[refusal_section], "evo.end.refused");
    frame.explain(layout.action, won_ ? "evo.end.again" : "evo.end.try_again");
}

EndChoice EndCard::frame(ui::Frame &frame, Vec2 viewport, const kinetra::SettingsOverlay &settings,
                         bool explaining) {
    const ui::Rect area{{0, 0}, viewport};
    if (newcomer_)
        fit_line_end(*screen_, frame, area, *newcomer_, buttons_);
    else
        fit_end_screen(*screen_, frame, area, buttons_);
    const auto layout = ui::end_screen_layout(frame, area, *screen_);
    const auto &input = frame.input();
    const auto point = kinetra::ui_actions(input).point;
    const auto device = ui::pointing_device(input);
    const bool locked_tap = std::ranges::any_of(input.fingers, [&](const kinetra::Finger &finger) {
        return finger.ended &&
               std::ranges::find(state_.locked_fingers, finger.id) != state_.locked_fingers.end();
    });
    std::vector<ui::Rect> buttons{layout.action};
    buttons.insert(buttons.end(), layout.row.begin(), layout.row.end());
    const auto hit = ui::touch_hit(buttons, point.position, ui::touch_minimum(device, input.density));
    const bool beside = hit && *hit > 0;
    if (beside || kinetra::SettingsOverlay::toolbar_at(point.position, device, input.density,
                                                       settings.gif_button(), settings.debug_button()))
        frame.cover({point.position - Vec2{1, 1}, {2, 2}});
    const bool again = ui::end_screen(frame, area, *screen_, state_);
    if (frame.runtime() && !newcomer_)
        draw_family(frame, layout.views.at(ladder_section));
    frame.cover({});
    if (newcomer_)
        explain_line_end(frame, layout);
    else
        explain(frame, layout);
    for (std::size_t place = 0; place < buttons_.size(); ++place)
        ui::button(frame, layout.row[place], buttons_[place].label, buttons_[place].card);
    if (frame.runtime() || explaining || !state_.unlocked())
        return EndChoice::none;
    if (beside && point.started && !locked_tap)
        return buttons_[*hit - 1].choice;
    if (!again)
        return EndChoice::none;
    return newcomer_ ? EndChoice::go_on : EndChoice::again;
}

}
