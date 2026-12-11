#pragma once

#include <kinetra/runtime/settings_view.h>

#include <cstddef>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace kinetra_lab {

/// Help lines that every Lab application shows under DEBUG CONTROLS before its own.
inline const std::string debug_menu_help = "SHIFT + CTRL  DEBUG MENU";
inline const std::string wheel_zoom_help = "WHEEL  ZOOM";

/// The settings rows every Lab application shows, in Lab's order: STATISTICS, DEBUG MODE,
/// FRAME TIMES, SIM CONTROLS and DEBUG CONTROLS. The frame rate is the FPS row of the debug
/// menu (kinetra::FrameRateSetting).
///
/// The three flags are borrowed by the rows and must outlive the overlay built from them.
/// While `frame_times` is set, the session draws kinetra::draw_frame_times over its frame. The help lines are
/// the application's own controls; DEBUG CONTROLS starts with debug_menu_help and
/// wheel_zoom_help. Zoom is not a setting: every application's debug menu has a ZOOM row
/// (kinetra_lab/debug.h).
inline std::vector<kinetra::SettingsRow> settings_rows(bool &statistics, bool &debug, bool &frame_times,
                                                       std::vector<std::string> sim_controls,
                                                       std::vector<std::string> debug_controls) {
    debug_controls.insert(debug_controls.begin(), {debug_menu_help, wheel_zoom_help});
    return {kinetra::ToggleRow{"STATISTICS", &statistics}, kinetra::ToggleRow{"DEBUG MODE", &debug},
            kinetra::ToggleRow{"FRAME TIMES", &frame_times},
            kinetra::HelpSection{"SIM CONTROLS", std::move(sim_controls)},
            kinetra::HelpSection{"DEBUG CONTROLS", std::move(debug_controls)}};
}

/// `rows` with each row of settings_rows() given the explain card `<lab>.settings.<label>`,
/// its label in lower case with `_` for spaces, such as `demo.settings.debug_mode`: every lab
/// names these cards alike in its README's "On screen".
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

/// Index of the row labelled `label` among the rows of settings_rows(), for a test or a tool
/// that clicks a settings row by its label ("STATISTICS", "DEBUG MODE", "FRAME TIMES",
/// "SIM CONTROLS", "DEBUG CONTROLS") instead of by a number kept up to date by hand. Throws
/// std::runtime_error that names the label when no row has it.
inline std::size_t settings_row(std::string_view label) {
    bool statistics{}, debug{}, frame_times{};
    const auto rows = settings_rows(statistics, debug, frame_times, {}, {});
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

} // namespace kinetra_lab
