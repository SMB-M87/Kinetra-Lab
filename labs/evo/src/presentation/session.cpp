#include "evo/presentation/session.h"

#include "evo/application.h"
#include "evo/presentation/presentation.h"
#include "kinetra_lab/debug.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/settings.h"

#include <kinetra/simulation/clock.h>
#include <kinetra/view/modal_pause.h>
#include <kinetra/view/timing.h>

#include <utility>

namespace evo {
namespace {
class EvoSession final : public Session {
    evo::Application application_;
    kinetra::TickBudget budget_;
    // Declared after the application whose flags it borrows.
    kinetra::SettingsOverlay settings_{
        kinetra_lab::settings_rows(application_.statistics, application_.debug, application_.frame_times,
                                   {"CLICK  FOLLOW A CREATURE", "RIGHT CLICK  SCATTER FOOD", "SPACE  PAUSE",
                                    "WASD / ARROWS  FREE CAMERA"},
                                   {}),
        &application_.debug,
        {"HABITATS", kinetra::SessionRequest::configurations}};
    kinetra::ModalPause pause_;
    kinetra::DebugMenu menu_;

  public:
    EvoSession(std::uint32_t seed, std::vector<Founder> founders, const WorldSettings &settings)
        : application_(seed, std::move(founders), settings) {}
    explicit EvoSession(World world) : application_(std::move(world)) {}
    EvoSession(const EvoSession &) = delete;
    EvoSession &operator=(const EvoSession &) = delete;

    void advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) override {
        // The panels come first: an open settings panel takes the whole frame, and the debug
        // menu takes the pointer while it is over the menu.
        const bool modal = settings_.update(input, camera);
        const auto entries =
            kinetra::entries_while_visible(menu_, [this] { return application_.debug_entries(); });
        const bool captured = settings_.update_debug(input, camera.viewport, menu_, entries);
        Commands commands;
        if (!modal) {
            // While a number is typed into the menu, the keys are the menu's.
            const auto keys = menu_.keys_captured() ? kinetra::without_keys(input) : input;
            commands.pan = kinetra_lab::direction(keys);
            commands.toggle_pause = keys.hit(kinetra::Key::space);
            if (!captured) {
                commands.zoom_steps = input.wheel;
                if (input.clicked) {
                    const auto panel = brain_panel(camera.viewport);
                    const kinetra::Aabb pointer{input.mouse, input.mouse};
                    if (application_.selected() && panel.bounds.overlaps(pointer))
                        commands.toggle_camera_lock = panel.camera_button.overlaps(pointer);
                    else
                        commands.select = camera.screen_to_world(input.mouse);
                }
                // The hand: food where the pointer is, unless a panel lies under it.
                if (input.right_clicked) {
                    const kinetra::Aabb pointer{input.mouse, input.mouse};
                    if (!application_.selected() || !brain_panel(camera.viewport).bounds.overlaps(pointer))
                        commands.scatter = camera.screen_to_world(input.mouse);
                }
            }
        }
        application_.paused = pause_.update(settings_.visible(), application_.paused);
        application_.tick_limit = frame_tick_limit(budget_, application_.frame_rate_setting.interval());
        kinetra::timed_ticks(budget_, [&] {
            application_.advance(elapsed, commands, camera);
            return application_.ticks_run();
        });
    }
    void render(kinetra::Runtime &runtime) override {
        application_.frame_rate_setting.apply(runtime.pacer());
        evo::render(runtime, application_, settings_, menu_);
    }
    kinetra::SessionRequest request() const override { return settings_.request(); }
    std::string title() override { return "Evo"; }
    std::string status() override { return application_.status(); }
    std::vector<kinetra::DebugRowLabel> debug_rows() override {
        return kinetra::debug_row_labels(application_.debug_entries());
    }
    Application &application() override { return application_; }
};
} // namespace

std::unique_ptr<Session> create_session(std::uint32_t seed, std::vector<Founder> founders,
                                        const WorldSettings &settings) {
    return std::make_unique<EvoSession>(seed, std::move(founders), settings);
}

std::unique_ptr<Session> create_session(World world) {
    return std::make_unique<EvoSession>(std::move(world));
}

} // namespace evo
