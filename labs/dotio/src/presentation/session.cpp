#include "dotio/presentation/session.h"
#include "dotio/difficulty.h"
#include "dotio/presentation/presentation.h"
#include "kinetra_lab/debug.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/simulation/clock.h>
#include <kinetra/view/modal_pause.h>
#include <kinetra/view/timing.h>

#include <array>
#include <stdexcept>
#include <string>
namespace dotio {
namespace {
class DotioSession final : public Session {
    dotio::Application application_;
    kinetra::TickBudget budget_;
    // Declared after the application whose flags it borrows.
    kinetra::SettingsOverlay settings_{
        kinetra_lab::settings_rows(application_.statistics, application_.debug, application_.frame_times,
                                   {"WASD / ARROWS  MOVE", "HOLD CLICK  SHOOT", "MOUSE  AIM"},
                                   {"GHOST CLICK  TELEPORT", "SHIFT + RIGHT CLICK  INSPECT"}),
        &application_.debug,
        {"DIFFICULTY", kinetra::SessionRequest::configurations}};
    kinetra::ModalPause pause_;
    /// The debug panel; the application supplies its rows.
    kinetra::DebugMenu menu_;
    kinetra::InspectorView inspector_;

  public:
    DotioSession(std::uint32_t seed, dotio::Difficulty difficulty) : application_(seed, difficulty) {}
    DotioSession(const DotioSession &) = delete;
    DotioSession &operator=(const DotioSession &) = delete;
    void advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) override {
        const bool was_ghost = application_.ghost;
        // The panels come first: an open settings panel takes the whole frame, and the debug
        // menu takes the pointer while it is over the menu.
        const bool modal = settings_.update(input, camera);
        const auto entries =
            kinetra::entries_while_visible(menu_, [this] { return application_.debug_entries(); });
        const bool captured = settings_.update_debug(input, camera.viewport, menu_, entries);
        const auto *before = application_.selected_enemy();
        const auto generation = before ? before->generation() : 0;
        kinetra::InspectorInput examination;
        if (!modal && !captured) {
            if (const auto snapshot = application_.inspect_enemy())
                examination = inspector_.update(input, *snapshot,
                                                kinetra::inspector_area(menu_, camera.viewport,
                                                                        application_.frame_times,
                                                                        kinetra_lab::statistics_space));
            if (examination.close)
                application_.clear_selected_enemy();
            else if (examination.toggle_lock)
                application_.camera_locked = !application_.camera_locked;
            else if (!examination.captured && input.right_clicked &&
                     (input.down(kinetra::Key::shift) || input.hit(kinetra::Key::shift))) {
                application_.select_enemy(camera.screen_to_world(input.mouse) +
                                          drawn_camera_shift(application_));
            }
        }
        if (!was_ghost && application_.ghost) {
            application_.simulation().get_ghost().body.position =
                application_.simulation().get_player().body.position;
            application_.simulation().get_ghost().body.velocity = {};
        }
        // While a number is typed into the menu, the keys are the menu's.
        auto commands = dotio::read_commands(modal                   ? kinetra::Input{}
                                             : menu_.keys_captured() ? kinetra::without_keys(input)
                                                                     : input,
                                             camera);
        commands.zoom_steps =
            application_.debug && !modal && !captured && !examination.captured ? input.wheel : 0;
        application_.paused = pause_.update(settings_.visible(), application_.paused);
        if (captured || examination.captured) {
            commands.shoot = false;
            commands.teleport = false;
        }
        application_.tick_limit = frame_tick_limit(budget_, application_.frame_rate_setting.interval());
        kinetra::timed_ticks(budget_, [&] {
            application_.advance(elapsed, commands, camera);
            return application_.ticks_run();
        });
        const auto *after = application_.selected_enemy();
        if (before != after || (after && after->generation() != generation))
            inspector_.reset();
    }
    void render(kinetra::Runtime &runtime) override {
        application_.frame_rate_setting.apply(runtime.pacer());
        dotio::render(runtime, application_, settings_, menu_, &inspector_);
    }
    /// The settings panel's DIFFICULTY, which asks for the launcher's page of difficulties,
    /// and EXIT.
    kinetra::SessionRequest request() const override { return settings_.request(); }
    std::string title() override { return "Dotio"; }
    std::string status() override { return dotio::status_text(application_); }
    std::vector<kinetra::DebugRowLabel> debug_rows() override {
        return kinetra::debug_row_labels(application_.debug_entries());
    }
    Application &application() override { return application_; }
};
} // namespace
std::vector<std::string> difficulty_names() {
    std::vector<std::string> names;
    for (const auto &preset : dotio::difficulty_presets)
        names.emplace_back(preset.name);
    return names;
}
std::vector<std::string> difficulty_summaries() {
    // How the enemies move and fire, per difficulty; the counts come from the presets.
    constexpr std::array<std::string_view, dotio::difficulty_presets.size()> manner{
        "they move and fire slower and aim less far ahead.", "the balance the game is tuned for.",
        "they move and fire faster and aim where you are going."};
    std::vector<std::string> summaries;
    for (std::size_t index = 0; index < dotio::difficulty_presets.size(); ++index) {
        const auto &preset = dotio::difficulty_presets[index];
        summaries.push_back("Up to " + std::to_string(preset.active_spawn_limit) +
                            " enemies at once, each down in " + std::to_string(preset.enemy_hits) +
                            (preset.enemy_hits == 1 ? " hit" : " hits") + "; " + std::string(manner[index]));
    }
    return summaries;
}
std::size_t difficulty_index(std::string_view name) {
    return static_cast<std::size_t>(dotio::parse_difficulty(name));
}
std::unique_ptr<Session> create_session(std::uint32_t seed, std::size_t difficulty) {
    if (difficulty >= dotio::difficulty_presets.size())
        throw std::invalid_argument("Unsupported Dotio difficulty");
    return std::make_unique<DotioSession>(seed, static_cast<dotio::Difficulty>(difficulty));
}
} // namespace dotio
