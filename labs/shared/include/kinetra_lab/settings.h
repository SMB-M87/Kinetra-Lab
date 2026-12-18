#pragma once

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/sound.h>
#include <kinetra/view/accessibility.h>
#include <kinetra/view/ui/theme.h>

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
/// Help lines of the time keys (LabAction in kinetra_lab/input.h), which act in debug mode only:
/// settings_rows() lists them under DEBUG CONTROLS.
inline const std::vector<std::string> time_controls_help = {"SPACE  PAUSE / PLAY", "T  ONE TICK",
                                                            "V  SLOW MOTION"};

/// The settings rows every Lab application shows, in Lab's order: STATISTICS, DEBUG MODE,
/// FRAME TIMES, CALM MODE, SOUND, the action rows `data` (MY DATA's, GuideMemory::data_rows in
/// kinetra_lab/guide.h: EXPORT and IMPORT on the web page, DATA FOLDER on the desktop, none in a
/// test or a capture), SIM CONTROLS and DEBUG CONTROLS. The frame rate is the FPS row of
/// the debug menu (kinetra::FrameRateSetting). CALM MODE and SOUND are Kinetra's rows
/// (kinetra::calm_mode_row(), kinetra::sound_row()) over the run's `accessibility` and `sound`,
/// which the launcher shares with every lab (GuideMemory in kinetra_lab/guide.h).
///
/// The three flags, `accessibility` and `sound` are borrowed by the rows and must outlive the
/// overlay built from them.
/// While `frame_times` is set, the session draws kinetra::draw_frame_times over its frame. The help lines are
/// the application's own controls; DEBUG CONTROLS starts with debug_menu_help,
/// wheel_zoom_help and time_controls_help. Zoom is not a setting: every application's debug menu has a ZOOM
/// row (kinetra_lab/debug.h).
inline std::vector<kinetra::SettingsRow> settings_rows(bool &statistics, bool &debug, bool &frame_times,
                                                       kinetra::Accessibility &accessibility,
                                                       kinetra::SoundSettings &sound,
                                                       std::vector<std::string> sim_controls,
                                                       std::vector<std::string> debug_controls,
                                                       std::vector<kinetra::ActionRow> data = {}) {
    debug_controls.insert(debug_controls.begin(), time_controls_help.begin(), time_controls_help.end());
    debug_controls.insert(debug_controls.begin(), {debug_menu_help, wheel_zoom_help});
    std::vector<kinetra::SettingsRow> rows{kinetra::ToggleRow{"STATISTICS", &statistics},
                                           kinetra::ToggleRow{"DEBUG MODE", &debug},
                                           kinetra::ToggleRow{"FRAME TIMES", &frame_times},
                                           kinetra::calm_mode_row(accessibility), kinetra::sound_row(sound)};
    // Action rows go before the help sections (kinetra::SettingsOverlay).
    for (auto &row : data)
        rows.emplace_back(std::move(row));
    rows.emplace_back(kinetra::HelpSection{"SIM CONTROLS", std::move(sim_controls)});
    rows.emplace_back(kinetra::HelpSection{"DEBUG CONTROLS", std::move(debug_controls)});
    return rows;
}

/// `rows` with each row of settings_rows() given the explain card `<lab>.settings.<label>`,
/// its label in lower case with `_` for spaces, such as `demo.settings.debug_mode`: every lab
/// names these cards alike on its cards page (labs/<lab>/docs/cards.md, "The settings panel").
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
/// "CALM MODE", "SOUND", "SIM CONTROLS", "DEBUG CONTROLS") instead of by a number kept up to date by hand.
/// `data` is the number of MY DATA's action rows in the panel (data_rows_of(), kinetra_lab/guide.h),
/// which come before the help sections: none in a test or a capture.
/// Throws std::runtime_error that names the label when no row has it.
inline std::size_t settings_row(std::string_view label, std::size_t data = 0) {
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    const auto rows = settings_rows(statistics, debug, frame_times, accessibility, sound, {}, {},
                                    std::vector<kinetra::ActionRow>(data, kinetra::ActionRow{"DATA", [] {}}));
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

/// Sets the Runtime's theme to `look`, the lab's own theme, under `accessibility`
/// (kinetra::ui::theme_for()): calm motion under calm mode, `look`'s motion otherwise. A session
/// calls it at the start of every render(), so a toggle of CALM MODE shows in the next frame, and
/// Kinetra's overlays (ui::overlay_theme()) and every drawing read the lab's look from
/// Runtime::theme(), wherever the session was started: the launcher, alone, a capture or the tour.
inline void apply_accessibility(kinetra::Runtime &runtime, const kinetra::Accessibility &accessibility,
                                const kinetra::ui::Theme &look = kinetra::ui::default_theme()) {
    runtime.set_theme(kinetra::ui::theme_for(accessibility, look));
}

} // namespace kinetra_lab
