#include "evo/presentation/session.h"

#include "evo/application.h"
#include "evo/presentation/presentation.h"
#include "kinetra_lab/debug.h"
#include "kinetra_lab/input.h"

#include <kinetra/simulation/clock.h>
#include <kinetra/view/modal_pause.h>
#include <kinetra/view/timing.h>

#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace evo {
namespace {
class EvoSession final : public Session {
    evo::Application application_;
    kinetra::TickBudget budget_;
    // Declared after the application whose flags it borrows.
    kinetra::SettingsOverlay settings_{make_settings(application_)};
    kinetra::ModalPause pause_;
    kinetra::DebugMenu menu_;
    std::optional<std::string> name_draft_;

    void edit_name(const kinetra::Input &input) {
        if (input.hit(kinetra::Key::escape)) {
            name_draft_.reset();
            return;
        }
        if (input.hit(kinetra::Key::backspace) && !name_draft_->empty())
            name_draft_->pop_back();
        if (!input.text.empty())
            *name_draft_ = creature_name(*name_draft_ + input.text);
        if (input.hit(kinetra::Key::enter)) {
            application_.rename_selected(*name_draft_);
            name_draft_.reset();
        }
    }

    Commands play_input(const kinetra::Input &input, const kinetra::Camera2D &camera, bool captured) {
        Commands commands;
        // While a number is typed into the menu, the keys are the menu's.
        const auto keys = menu_.keys_captured() ? kinetra::without_keys(input) : input;
        commands.pan = kinetra_lab::direction(keys);
        commands.toggle_pause = keys.hit(kinetra::Key::space);
        if (captured)
            return commands;

        const auto panel = brain_panel(camera.viewport);
        const kinetra::Aabb pointer{input.mouse, input.mouse};
        const bool over_brain = application_.selected() && panel.bounds.overlaps(pointer);
        if (input.clicked && over_brain && panel.name_button.overlaps(pointer)) {
            name_draft_ = std::string(application_.selected_name());
            return {};
        }
        commands.zoom_steps = input.wheel;
        commands.pick = picked_tool(keys, application_.fire_available());
        const bool on_toolbar = over_toolbar(input.mouse);
        if (input.clicked && !on_toolbar) {
            if (over_brain)
                commands.toggle_camera_lock = panel.camera_button.overlaps(pointer);
            else
                commands.select = camera.screen_to_world(input.mouse);
        }
        if (input.right_clicked && !over_brain && !on_toolbar)
            commands.hand = camera.screen_to_world(input.mouse);
        return commands;
    }

  public:
    EvoSession(std::uint32_t seed, std::vector<Founder> founders, const WorldSettings &settings)
        : application_(seed, std::move(founders), settings) {}
    explicit EvoSession(World world) : application_(std::move(world)) {}
    EvoSession(const EvoSession &) = delete;
    EvoSession &operator=(const EvoSession &) = delete;

    void advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) override {
        Commands commands;
        if (name_draft_ && !application_.selected())
            name_draft_.reset();
        if (name_draft_) {
            edit_name(input);
        } else {
            // A settings modal takes the frame, and the debug menu takes its own pointer input.
            const bool modal = settings_.update(input, camera);
            const auto entries =
                kinetra::entries_while_visible(menu_, [this] { return application_.debug_entries(); });
            const bool captured = settings_.update_debug(input, camera.viewport, menu_, entries);
            if (!modal)
                commands = play_input(input, camera, captured);
        }
        application_.paused =
            pause_.update(settings_.visible() || name_draft_.has_value(), application_.paused);
        application_.tick_limit = frame_tick_limit(budget_, application_.frame_rate_setting.interval());
        kinetra::timed_ticks(budget_, [&] {
            application_.advance(elapsed, commands, camera);
            return application_.ticks_run();
        });
    }
    void render(kinetra::Runtime &runtime) override {
        application_.frame_rate_setting.apply(runtime.pacer());
        const auto name_draft = name_draft_ ? std::optional<std::string_view>{*name_draft_} : std::nullopt;
        evo::render(runtime, application_, settings_, menu_, name_draft);
    }
    bool close_on_escape() const override { return !name_draft_; }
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
