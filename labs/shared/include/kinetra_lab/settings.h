#pragma once

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/sound.h>
#include <kinetra/view/accessibility.h>
#include <kinetra/view/ui/theme.h>

#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace kinetra_lab {

inline const std::string debug_menu_help = "SHIFT + CTRL  DEBUG MENU";
inline const std::string wheel_zoom_help = "WHEEL  ZOOM";
inline const std::vector<std::string> time_controls_help = {"SPACE  PAUSE / PLAY", "T  ONE TICK",
                                                            "V  SLOW MOTION"};

inline std::vector<kinetra::SettingsRow>
settings_rows(bool &statistics, bool &debug, bool &frame_times, kinetra::Accessibility &accessibility,
              kinetra::SoundSettings &sound, std::vector<std::string> sim_controls,
              std::vector<std::string> debug_controls, std::vector<kinetra::ActionRow> data = {},
              std::optional<kinetra::ChoiceRow> view = {}) {
    debug_controls.insert(debug_controls.begin(), time_controls_help.begin(), time_controls_help.end());
    debug_controls.insert(debug_controls.begin(), {debug_menu_help, wheel_zoom_help});
    std::vector<kinetra::SettingsRow> rows{kinetra::ToggleRow{"STATISTICS", &statistics},
                                           kinetra::ToggleRow{"DEBUG MODE", &debug},
                                           kinetra::ToggleRow{"FRAME TIMES", &frame_times},
                                           kinetra::calm_mode_row(accessibility),
                                           kinetra::sound_row(sound),
                                           kinetra::volume_row(sound)};
    if (view)
        rows.insert(rows.begin(), std::move(*view));
    for (auto &row : data)
        rows.emplace_back(std::move(row));
    rows.emplace_back(kinetra::HelpSection{"SIM CONTROLS", std::move(sim_controls)});
    rows.emplace_back(kinetra::HelpSection{"DEBUG CONTROLS", std::move(debug_controls)});
    return rows;
}

inline std::vector<kinetra::SettingsRow> with_cards(std::vector<kinetra::SettingsRow> rows,
                                                    std::string_view lab) {
    for (auto &row : rows)
        std::visit(
            [lab](auto &each) {
                if constexpr (requires { each.label; }) {
                    std::string name(each.label);
                    for (char &c : name)
                        c = c == ' ' ? '_' : static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
                    each.card = std::string(lab) + ".settings." + name;
                }
            },
            row);
    return rows;
}

inline std::size_t settings_row(std::string_view label, std::size_t data = 0, bool with_view = false) {
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    const auto rows =
        settings_rows(statistics, debug, frame_times, accessibility, sound, {}, {},
                      std::vector<kinetra::ActionRow>(data, kinetra::ActionRow{"DATA", [] {}}),
                      with_view ? std::optional(kinetra::ChoiceRow{"VIEW", {}, {}, {}}) : std::nullopt);
    for (std::size_t index = 0; index < rows.size(); ++index) {
        const bool found = std::visit(
            [label](const auto &row) {
                if constexpr (requires { row.label; })
                    return row.label == label;
                else
                    return false;
            },
            rows[index]);
        if (found)
            return index;
    }
    throw std::runtime_error("The settings panel has no row '" + std::string(label) + "'");
}

inline void apply_accessibility(kinetra::Runtime &runtime, const kinetra::Accessibility &accessibility,
                                const kinetra::ui::Theme &look = kinetra::ui::default_theme()) {
    runtime.set_theme(kinetra::ui::theme_for(accessibility, look));
}

}
