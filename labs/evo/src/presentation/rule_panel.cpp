#include "evo/presentation/rule_panel.h"

#include "drawing.h"
#include "evo/presentation/documentary_view.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/presentation.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/widgets.h>

#include <algorithm>
#include <string_view>

namespace evo {
namespace {
namespace ui = kinetra::ui;
using kinetra::Color;
using kinetra::Runtime;
using kinetra::Vec2;
using ui::Rect;

constexpr float pad = 14, left_margin = 10, below_rows = 16, obstacle_gap = 6, followed_room = 40;
constexpr float close_size = 24, reset_width = 66, title_top = 10, button_gap = 10;
constexpr float title_scale = 1.4f, row_scale = 1.2f, label_width = 150;
constexpr float grip_height = 46, sheet_grip_height = 47, first_row = 50, sheet_inset = 18, column_gap = 22;
constexpr float grip_above = 6, track_top = 21, track_height = 6, furthest_rows = 76, narrowest_sheet = 250;
constexpr Vec2 mark_size{2, 14};
constexpr float knob_border = 3;

constexpr std::array<std::string_view, live_rules.size()> labels{"FOOD GROWS", "MUTATION", "HUNTERS AT NIGHT",
                                                                 "SPEED"},
    cards{"evo.lab.rule_food", "evo.lab.rule_mutation", "evo.lab.rule_hunters", "evo.lab.rule_speed"};
constexpr std::string_view no_nights_card = "evo.lab.rule_hunters_none";
constexpr std::array<Color, live_rules.size()> tones{
    {{0.482f, 0.839f, 0.353f}, {0.420f, 0.878f, 0.722f}, {0.910f, 0.518f, 0.235f}, {0.561f, 0.690f, 1.f}}};

std::size_t index_of(LiveRule rule) {
    return static_cast<std::size_t>(rule);
}

bool touched(const HandControls *controls) {
    return controls && controls->shown();
}

bool as_sheet(const Application &application, Vec2 viewport, const HandControls *controls) {
    return touched(controls) && top_bar(application, viewport).two_rows;
}

bool wanted(const Application &application, bool sheet) {
    return application.lab() && application.rules_open.value_or(!sheet);
}

bool apart(const Rect &one, const Rect &other) {
    return one.right() + obstacle_gap <= other.left() || other.right() + obstacle_gap <= one.left() ||
           one.bottom() + obstacle_gap <= other.top() || other.bottom() + obstacle_gap <= one.top();
}

std::vector<Rect> obstacles(const Application &application, Vec2 viewport, const HandControls *controls,
                            const ui::Theme &theme, const std::optional<StatisticsSheet> &sheet) {
    std::vector<Rect> taken;
    if (sheet)
        taken.push_back(sheet->bounds);
    if (const auto creature = lab_panel(application, viewport, controls, theme, sheet))
        taken.push_back(creature->bounds);
    if (const auto see = see_row(application, viewport, controls, sheet))
        taken.push_back(see->bounds);
    if (application.whole_brain())
        taken.push_back(
            rect_of(brain_panel(viewport, brain_lowered(application, viewport))
                        .bounds.merged(attention_panel(viewport, brain_lowered(application, viewport)))));
    if (touched(controls)) {
        const auto thumbs = controls->areas(theme);
        taken.insert(taken.end(), thumbs.begin(), thumbs.end());
    } else {
        taken.push_back(rect_of(placed_hand(application, viewport, controls, theme, sheet).bounds()));
    }
    return taken;
}

std::optional<Rect> panel_room(const Application &application, Vec2 viewport, const HandControls *controls,
                               const ui::Theme &theme, const std::optional<StatisticsSheet> &sheet) {
    const Vec2 size{rule_panel_width, rule_panel_height};
    const float top = chrome_bottom(application, viewport) + below_rows;
    std::vector<Vec2> corners{{left_margin, top}};
    auto taken = obstacles(application, viewport, controls, theme, sheet);
    if (const auto map = map_layout(application, theme, viewport)) {
        taken.push_back(map->bounds);
        corners.push_back({map->bounds.right() + left_margin, top});
        corners.push_back({left_margin, map->bounds.bottom() + obstacle_gap});
    }
    const auto fits = [&](const Rect &room) {
        return room.right() + left_margin <= viewport.x && room.bottom() + obstacle_gap <= viewport.y &&
               std::ranges::all_of(taken, [&](const Rect &other) { return apart(room, other); });
    };
    const Vec2 around{followed_room, followed_room};
    const Rect followed{viewport / 2 - around, around * 2};
    std::optional<Rect> over_followed;
    for (const auto corner : corners) {
        const Rect room{corner, size};
        if (!fits(room))
            continue;
        if (apart(room, followed))
            return room;
        if (!over_followed)
            over_followed = room;
    }
    return over_followed;
}

void lay_sliders(RulePanel &panel) {
    const auto &bounds = panel.bounds;
    const bool two_columns = panel.sheet && bounds.left() > 0;
    const float inset = panel.sheet ? sheet_inset : pad;
    const float grip = panel.sheet ? sheet_grip_height : grip_height;
    const float room = bounds.size.y - first_row;
    const float step = two_columns ? std::min(furthest_rows, room / 2) : grip;
    const float first = bounds.top() + first_row + (step - grip) / 2;
    const float width =
        two_columns ? (bounds.size.x - 2 * inset - column_gap) / 2 : bounds.size.x - 2 * inset;
    for (std::size_t index = 0; index < panel.sliders.size(); ++index) {
        const std::size_t row = two_columns ? index / 2 : index, column = two_columns ? index % 2 : 0;
        const Vec2 corner{bounds.left() + inset + static_cast<float>(column) * (width + column_gap),
                          first + static_cast<float>(row) * step};
        panel.sliders[index] = {{corner - Vec2{rule_knob, grip_above}, {width + 2 * rule_knob, grip}},
                                {corner + Vec2{0, track_top}, {width, track_height}}};
    }
}

void change_to(Application &application, LiveRule rule, std::size_t step) {
    if (step != rule_step(rule, application.rule(rule)))
        application.change_rule(rule, rule_at(rule, step));
}

std::size_t step_near(LiveRule rule, float share) {
    const auto last = static_cast<float>(rule_steps(rule) - 1);
    return static_cast<std::size_t>(ui::slider_value(share * last, {0, last, 1}));
}

void ask_for_camera(Application &application, std::optional<LiveRule> rule) {
    if (rule != LiveRule::speed)
        application.give_camera_back();
}

void step_by(Application &application, LiveRule rule, bool up, std::size_t steps = 1) {
    const auto at = rule_step(rule, application.rule(rule));
    change_to(application, rule, up ? std::min(at + steps, rule_steps(rule) - 1) : at - std::min(at, steps));
}

std::string_view card_of(const Application &application, LiveRule rule) {
    return application.rule_counts(rule) ? cards[index_of(rule)] : no_nights_card;
}

float label_scale(const RuleSlider &slider) {
    return std::min(row_scale, row_scale * slider.track.size.x / (label_width + 60));
}
}

Vec2 RuleSlider::at(float share) const {
    return {track.left() + track.size.x * share, track.center().y};
}

float rule_share(LiveRule rule, float value) {
    const auto last = rule_steps(rule) - 1;
    if (rule == LiveRule::speed)
        return static_cast<float>(rule_step(rule, value)) / static_cast<float>(last);
    const float least = rule_at(rule, 0), most = rule_at(rule, last);
    return std::clamp((value - least) / (most - least), 0.f, 1.f);
}

bool rules_changed(const Application &application) {
    return std::ranges::any_of(
        live_rules, [&](LiveRule rule) { return application.rule(rule) != application.own_rule(rule); });
}

std::optional<Rect> rules_button(const Application &application, Vec2 viewport) {
    if (!application.lab())
        return std::nullopt;
    auto button = stats_button(application);
    const auto bar = top_bar(application, viewport);
    button.corner.x += stats_button_width + (bar.cinema ? cinema_button_width : 0);
    if (button.right() > bar.views.front().left())
        return std::nullopt;
    return button;
}

std::optional<RulePanel> rule_panel(const Application &application, Vec2 viewport,
                                    const HandControls *controls, const ui::Theme &theme) {
    if (!wanted(application, as_sheet(application, viewport, controls)))
        return std::nullopt;
    return rule_panel(application, viewport, controls, theme,
                      statistics_sheet(application, viewport, controls, theme));
}

std::optional<RulePanel> rule_panel(const Application &application, Vec2 viewport,
                                    const HandControls *controls, const ui::Theme &theme,
                                    const std::optional<StatisticsSheet> &sheet) {
    RulePanel panel;
    panel.sheet = as_sheet(application, viewport, controls);
    if (!wanted(application, panel.sheet))
        return std::nullopt;
    std::optional<Rect> room;
    if (!panel.sheet)
        room = panel_room(application, viewport, controls, theme, sheet);
    else if (!application.statistics && !lab_panel(application, viewport, controls, theme, sheet))
        room = lab_sheet_room(application, viewport);
    if (!room || room->size.x < narrowest_sheet)
        return std::nullopt;
    panel.bounds = *room;
    panel.close = {{panel.bounds.right() - pad - close_size, panel.bounds.top() + title_top},
                   {close_size, close_size}};
    panel.reset = {{panel.close.left() - button_gap - reset_width, panel.close.top()},
                   {reset_width, close_size}};
    panel.title = {panel.bounds.left() + pad, panel.close.center().y - 7 * title_scale / 2};
    lay_sliders(panel);
    return panel;
}

void toggle_rules(Application &application, Vec2 viewport, const HandControls *controls,
                  const ui::Theme &theme) {
    const auto shown = [&] { return rule_panel(application, viewport, controls, theme).has_value(); };
    if (shown()) {
        application.rules_open = false;
        return;
    }
    application.rules_open = true;
    if (!shown())
        application.statistics = false;
    if (!shown())
        application.close_panel();
}

void keep_one_sheet(Application &application, Vec2 viewport, const HandControls *controls) {
    if (as_sheet(application, viewport, controls) && (application.statistics || application.panel_creature()))
        application.rules_open = false;
}

bool RuleGrips::grab(Application &application, const RulePanel &panel, std::optional<std::uint64_t> touch,
                     Vec2 at) {
    for (const auto rule : live_rules) {
        const auto &slider = panel.slider(rule);
        if (!slider.grip.contains(at) || !application.rule_counts(rule))
            continue;
        ask_for_camera(application, rule);
        if (std::ranges::any_of(grips_,
                                [rule](const Grip &grip) { return grip.rule == rule && grip.moves; })) {
            grips_.push_back({touch, rule, 0, false});
            return true;
        }
        const float beside = at.x - slider.at(rule_share(rule, application.rule(rule))).x;
        const bool on_knob = beside >= -rule_knob && beside <= rule_knob;
        grips_.push_back({touch, rule, on_knob ? beside : 0});
        if (!on_knob)
            change_to(application, rule, step_near(rule, (at.x - slider.track.left()) / slider.track.size.x));
        return true;
    }
    return false;
}

void RuleGrips::follow(kinetra::Input &input, Application &application,
                       const std::optional<RulePanel> &panel) {
    std::erase_if(grips_, [&](const Grip &grip) {
        std::optional<Vec2> at;
        if (grip.touch) {
            const auto finger = std::ranges::find(input.fingers, *grip.touch, &kinetra::Finger::went_down);
            if (finger != input.fingers.end()) {
                at = finger->position;
                input.fingers.erase(finger);
            }
        } else if (input.mouse_down && !input.clicked) {
            at = input.mouse;
            input.mouse_down = false;
        }
        if (at && panel && grip.moves && application.rule_counts(grip.rule)) {
            const auto &track = panel->slider(grip.rule).track;
            change_to(application, grip.rule,
                      step_near(grip.rule, (at->x - grip.beside - track.left()) / track.size.x));
        }
        return !at;
    });
}

void RuleGrips::take(kinetra::Input &input, Application &application, const RulePanel &panel, bool fingers,
                     const std::function<bool(Vec2)> &covered) {
    if (fingers)
        std::erase_if(input.fingers, [&](const kinetra::Finger &finger) {
            return finger.started && !covered(finger.start) &&
                   grab(application, panel, finger.went_down, finger.start);
        });
    if (covered(input.mouse))
        return;
    if (input.clicked && grab(application, panel, std::nullopt, input.mouse))
        input.clicked = input.mouse_down = false;
    if (!panel.bounds.contains(input.mouse)) {
        wheel_ = 0;
        return;
    }
    if (input.wheel == 0)
        return;
    wheel_ += input.wheel;
    input.wheel = 0;
    for (const auto rule : live_rules)
        if (panel.slider(rule).grip.contains(input.mouse) && application.rule_counts(rule)) {
            ask_for_camera(application, rule);
            const bool up = wheel_ > 0;
            const auto notches = static_cast<std::size_t>(up ? wheel_ : -wheel_);
            if (notches == 0)
                return;
            wheel_ -= static_cast<float>(notches) * (up ? 1.f : -1.f);
            step_by(application, rule, up, notches);
            return;
        }
    application.give_camera_back();
    wheel_ = 0;
}

void RuleGrips::press_keys(const kinetra::Input &input, Application &application) {
    if (input.hit(kinetra::Key::r)) {
        std::size_t next = chosen_ ? index_of(*chosen_) + 1 : 0;
        while (next < live_rules.size() && !application.rule_counts(live_rules[next]))
            ++next;
        chosen_ = next < live_rules.size() ? std::optional{live_rules[next]} : std::nullopt;
        ask_for_camera(application, chosen_);
    }
    if (!chosen_)
        return;
    if (input.hit(kinetra::Key::e) || input.hit(kinetra::Key::q))
        ask_for_camera(application, chosen_);
    if (input.hit(kinetra::Key::e))
        step_by(application, *chosen_, true);
    if (input.hit(kinetra::Key::q))
        step_by(application, *chosen_, false);
}

void draw_rules_button(Runtime &runtime, const Application &application, const HandControls *controls) {
    const auto viewport = runtime.camera.viewport;
    const auto &theme = ui::overlay_theme(runtime);
    if (const auto button = rules_button(application, viewport))
        ui::draw_text_button(runtime, theme, *button, "RULES", 1,
                             rule_panel(application, viewport, controls, theme).has_value());
}

void draw_rule_panel(Runtime &runtime, const Application &application, const HandControls *controls,
                     std::optional<LiveRule> chosen) {
    const auto &theme = ui::overlay_theme(runtime);
    const auto panel = rule_panel(application, runtime.camera.viewport, controls, theme);
    if (!panel)
        return;
    const auto &colors = theme.colors;
    const auto &bounds = panel->bounds;
    kinetra::overlay::draw_rectangle(runtime, bounds.corner, bounds.size, colors.surface);
    kinetra::overlay::draw_outline(runtime, bounds.corner, bounds.size, 1, colors.border);
    if (panel->sheet)
        draw_sheet_grip(runtime, bounds);
    kinetra::draw_text(runtime, "WORLD RULES", kinetra::overlay::snapped(panel->title), title_scale,
                       colors.bright);
    draw_cell(runtime, panel->reset, "RESET", row_scale, false, rules_changed(application));
    ui::draw_icon_button(runtime, theme, panel->close, ui::Icon::close, 1.5f, false);
    for (const auto rule : live_rules) {
        const auto &slider = panel->slider(rule);
        const bool counts = application.rule_counts(rule);
        const auto ink = counts ? colors.bright : colors.dim;
        const auto tone = counts ? tones[index_of(rule)] : colors.border;
        const float scale = label_scale(slider);
        const float line = slider.track.top() - track_top + 3;
        kinetra::draw_text(runtime, labels[index_of(rule)],
                           kinetra::overlay::snapped({slider.track.left(), line}), scale,
                           counts ? colors.text : colors.dim);
        const auto words = application.rule_text(rule);
        const float width = kinetra::drawn_text_width(runtime, words) * scale;
        kinetra::draw_text(runtime, words, kinetra::overlay::snapped({slider.track.right() - width, line}),
                           scale, ink);
        const auto knob = slider.at(rule_share(rule, application.rule(rule)));
        const float round = track_height / 2;
        ui::draw_frame(runtime, slider.track, {.fill = colors.border, .radius = round}, 1);
        ui::draw_frame(runtime, {slider.track.corner, {knob.x - slider.track.left(), slider.track.size.y}},
                       {.fill = tone, .radius = round}, 1);
        kinetra::overlay::draw_rectangle(runtime, rule_mark(*panel, application, rule).corner, mark_size,
                                         colors.dim);
        ui::draw_frame(runtime, {knob - Vec2{rule_knob, rule_knob}, {2 * rule_knob, 2 * rule_knob}},
                       {.fill = counts ? colors.bright : colors.button,
                        .border = tone,
                        .border_width = knob_border,
                        .radius = rule_knob},
                       1);
        if (chosen == rule)
            kinetra::overlay::draw_outline(runtime, slider.grip.corner, slider.grip.size, 1, colors.accent);
    }
}

Rect rule_mark(const RulePanel &panel, const Application &application, LiveRule rule) {
    return {panel.slider(rule).at(rule_share(rule, application.own_rule(rule))) - mark_size / 2, mark_size};
}

void explain_rules_button(ui::Frame &frame, const Application &application, Vec2 viewport) {
    if (const auto button = rules_button(application, viewport))
        frame.explain(*button, "evo.lab.rules");
}

void explain_rule_panel(ui::Frame &frame, const Application &application, Vec2 viewport,
                        const HandControls *controls) {
    const auto panel = rule_panel(application, viewport, controls, frame.theme());
    if (!panel)
        return;
    frame.explain(panel->bounds, "evo.lab.rule_panel");
    frame.explain(panel->reset, "evo.lab.rule_reset");
    frame.explain(panel->close, "evo.lab.rule_close");
    for (const auto rule : live_rules)
        frame.explain(panel->slider(rule).grip, card_of(application, rule));
}

}
