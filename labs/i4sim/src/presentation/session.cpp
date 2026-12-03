#include "i4sim/presentation/session.h"

#include "i4sim/controller.h"
#include "i4sim/presentation/detail/blueprint_screen.h"
#include "i4sim/presentation/detail/hud.h"
#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/simulation/inspector.h"

#include "kinetra_lab/debug.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/simulation/clock.h>
#include <kinetra/view/timing.h>

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace i4sim {
namespace {
using namespace kinetra;

/// The graphical i4sim session: it orders a frame and owns the panels. What a frame decides
/// is the controller's; what it shows is drawn by the blueprint screen, the world view and
/// the HUD.
class FactorySession final : public kinetra_lab::Session {
  public:
    FactorySession(std::uint32_t seed, const std::filesystem::path &directory,
                   const std::optional<std::filesystem::path> &initial, bool running, unsigned ups)
        : controller_(seed, running, ups), screen_(directory) {
        refresh_catalog();
        if (initial)
            controller_.load(*initial);
    }

    void advance(double elapsed, const Input &input, Camera2D &camera) override {
        const bool on_blueprint_screen = !controller_.loaded();
        if (!controller_.begin_frame(elapsed)) {
            // Start accepting blueprint-screen input on the frame after a deferred close.
            if (on_blueprint_screen)
                advance_screen(input, camera.viewport);
            return;
        }
        // The panels come first: an open settings panel takes the whole frame, and the
        // debug menu takes the pointer while it is over the menu.
        const bool modal = settings_.update(input, camera);
        controller_.suspend(settings_.visible());
        if (settings_.request() == SessionRequest::configurations) {
            // BLUEPRINTS: i4sim's configuration page is its own blueprint screen, so the
            // session serves the request instead of its host. The overlay outlives the
            // blueprint, so the request is cleared for the next one.
            controller_.close_later();
            settings_.clear_request();
        }
        const auto entries =
            kinetra::entries_while_visible(menu_, [this] { return controller_.menu(layer_color); });
        const bool captured = settings_.update_debug(input, camera.viewport, menu_, entries);
        if (modal)
            return;
        const auto before = controller_.selected_mover();
        InspectorInput inspection;
        if (before && !captured) {
            const auto area =
                kinetra::inspector_area(menu_, camera.viewport, frame_times_, kinetra_lab::statistics_space);
            auto snapshot = inspect_mover(controller_.simulation(), *before);
            snapshot.lock = controller_.camera_locked();
            inspection = inspector_.update(input, snapshot, area);
            if (inspection.close)
                controller_.clear_selected_mover();
            else if (inspection.toggle_lock)
                controller_.toggle_camera_lock();
        }
        // Lit only where a click would reach it: not under the debug menu or the inspector.
        start_lit_ = !captured && !inspection.captured &&
                     start_button(camera.viewport).overlaps({input.mouse, input.mouse});
        // While a number is typed into the menu, the keys are the menu's.
        const auto &keys = menu_.keys_captured() ? kinetra::without_keys(input) : input;
        controller_.limit_ticks(frame_tick_limit(budget_, controller_.frame_rate().interval()));
        const auto first_tick = controller_.simulation().ticks();
        ups_.count(int(kinetra::timed_ticks(budget_, [&] {
            controller_.handle_input(elapsed, keys, camera, {captured || inspection.captured, debug_});
            // A restart that failed to replay its scene closed the blueprint: no ticks to count.
            if (!controller_.loaded())
                return std::uint64_t{0};
            // A restart (R, or a repeating scene) starts the count again.
            const auto last_tick = controller_.simulation().ticks();
            return last_tick >= first_tick ? last_tick - first_tick : last_tick;
        })));
        ups_.advance(elapsed);
        if (before != controller_.selected_mover())
            inspector_.reset();
    }

    void render(Runtime &runtime) override {
        controller_.frame_rate().apply(runtime.pacer());
        if (!controller_.loaded()) {
            screen_.draw(runtime, controller_.message());
            return;
        }
        controller_.update_camera(runtime.camera);
        const auto &simulation = controller_.simulation();
        runtime.begin(world_background);
        // Outside debug mode the layers keep their selection but are not drawn.
        draw_world(runtime, simulation, debug_ ? controller_.layers() : ViewLayers::none(),
                   controller_.selected_mover(),
                   [this](std::size_t mover) { return controller_.trail(mover); });
        draw_hud(runtime, simulation,
                 {statistics_, controller_.selected_producer(), controller_.description(),
                  controller_.message(), ups_.rate()});
        // Below the panels, which cover it while they are open.
        if (controller_.awaiting_start())
            draw_start_button(runtime, start_button(runtime.camera.viewport), start_lit_);
        if (menu_.visible)
            menu_.draw(runtime, controller_.menu(layer_color));
        const auto selected = controller_.selected_mover();
        auto snapshot = selected && !settings_.visible() ? std::optional{inspect_mover(simulation, *selected)}
                                                         : std::nullopt;
        if (snapshot)
            snapshot->lock = controller_.camera_locked();
        kinetra::draw_inspector(runtime, menu_, &inspector_, snapshot ? &*snapshot : nullptr,
                                frame_times_ ? &runtime.pacer().frame_times() : nullptr,
                                kinetra_lab::statistics_space);
        settings_.draw(runtime);
        runtime.end();
    }

    SessionRequest request() const override {
        if (exit_ || settings_.request() == SessionRequest::exit)
            return SessionRequest::exit;
        // Only the blueprint screen asks for the menu: the settings panel's first button is
        // BLUEPRINTS, whose request the session serves itself in advance().
        if (leave_)
            return SessionRequest::menu;
        return SessionRequest::none;
    }

    std::string title() override { return "i4sim"; }

    std::vector<kinetra::DebugRowLabel> debug_rows() override {
        // The menu belongs to a loaded blueprint; the blueprint screen has none.
        return controller_.loaded() ? kinetra::debug_row_labels(controller_.menu())
                                    : std::vector<kinetra::DebugRowLabel>{};
    }

    std::string status() override {
        if (!controller_.loaded())
            return controller_.message().empty() ? "Loadscreen" : "Loadscreen | " + controller_.message();
        const auto &simulation = controller_.simulation();
        const auto off = simulation.systems_off();
        return simulation.blueprint().name + (simulation.running() ? " | RUNNING" : " | PAUSED") +
               (off.empty() ? std::string() : " | " + kinetra_lab::systems_off_line(off));
    }

  private:
    void refresh_catalog() {
        try {
            screen_.refresh();
            controller_.clear_message();
        } catch (const std::exception &e) {
            controller_.report_error(e.what());
        }
    }

    void advance_screen(const Input &input, Vec2 viewport) {
        const auto event = screen_.update(input, viewport, controller_.message());
        switch (event.action) {
        case ScreenAction::leave:
            leave_ = true;
            break;
        case ScreenAction::exit:
            exit_ = true;
            break;
        case ScreenAction::load:
            controller_.load(event.blueprint);
            break;
        case ScreenAction::rediscover:
            refresh_catalog();
            break;
        case ScreenAction::dismiss:
            controller_.clear_message();
            break;
        case ScreenAction::none:
            break;
        }
    }

    FactoryController controller_;
    BlueprintScreen screen_;
    /// Requests from the blueprint screen: back to the launcher, and end the program.
    bool leave_{}, exit_{};
    DebugMenu menu_;
    InspectorView inspector_;
    bool statistics_{true}, debug_{true}, frame_times_{};
    /// The ticks a frame may run, and the ticks per second the clock reached.
    kinetra::TickBudget budget_;
    kinetra::RateCounter ups_;
    /// Whether the pointer was over the RUN button in the last advance(), which lights it.
    bool start_lit_{};
    // Declared after the flags it borrows.
    SettingsOverlay settings_{
        kinetra_lab::settings_rows(
            statistics_, debug_, frame_times_,
            {"WASD / ARROWS  MOVE", "CLICK SELECT / RIGHT BLOCK", "SHIFT + RIGHT CLICK  INSPECT",
             "SHIFT CLICK FREE MOVER GOAL", "SPACE PAUSE / R RESET"},
            {"1 - 6  TOGGLE LAYERS", "Q / E  HALVE / DOUBLE UPS", "G WORKLOAD / F FIT"}),
        &debug_,
        {"BLUEPRINTS", SessionRequest::configurations}};
};
} // namespace

std::unique_ptr<kinetra_lab::Session> create_session(std::uint32_t seed,
                                                     const std::filesystem::path &directory,
                                                     const std::optional<std::filesystem::path> &initial,
                                                     bool running, unsigned ups) {
    return std::make_unique<FactorySession>(seed, directory, initial, running, ups);
}
} // namespace i4sim
