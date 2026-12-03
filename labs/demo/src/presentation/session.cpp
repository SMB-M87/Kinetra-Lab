#include "demo/presentation/session.h"
#include "demo/application.h"
#include "demo/debug/choices.h"
#include "demo/debug/menu.h"
#include "demo/input/mapping.h"
#include "demo/presentation/renderer.h"
#include "demo/world/inspector.h"
#include "kinetra_lab/debug.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/simulation/clock.h>
#include <kinetra/view/modal_pause.h>
#include <kinetra/view/timing.h>

namespace demo {
namespace {
/// The graphical Demo session: it orders a frame and owns the panels. What the debug menu
/// has chosen and decides is the DebugChoices'; its rows are debug_menu()'s; the simulation is
/// drawn by the renderer.
class DemoSession final : public Session {
    demo::Application application_;
    // The debug menu's rows borrow it and the application.
    demo::DebugChoices choices_;
    kinetra::DebugMenu menu_;
    kinetra::InspectorView inspector_;
    bool debug_{true}, statistics_{true}, frame_times_{};
    // Declared after the flags it borrows.
    kinetra::SettingsOverlay settings_{
        kinetra_lab::settings_rows(statistics_, debug_, frame_times_,
                                   {"WASD / ARROWS  MOVE", "CLICK  WALK / SELECT / GOAL",
                                    "SHIFT + CLICK  WALK", "Q / E  ROTATE PLAYER",
                                    "SHIFT + LEFT / RIGHT  ROTATE"},
                                   {"GHOST CLICK  TELEPORT"}),
        &debug_,
        {"SCENARIOS", kinetra::SessionRequest::configurations}};
    kinetra::ModalPause pause_;
    kinetra::RateCounter fps_, ups_;
    kinetra::TickBudget budget_;
    std::vector<kinetra::DebugEntry> menu_rows() {
        return kinetra::entries_while_visible(menu_,
                                              [this] { return demo::debug_menu(application_, choices_); });
    }
    /// The selected agent's inspector, with the check LOCKED.
    std::optional<kinetra::InspectorSnapshot> inspection() const {
        auto snapshot = inspect_agent(application_.simulation());
        if (snapshot)
            snapshot->lock = application_.camera_locked();
        return snapshot;
    }

  public:
    DemoSession(int count, std::uint32_t seed, Scenario scenario) : application_(count, seed, scenario) {}
    DemoSession(const DemoSession &) = delete;
    DemoSession &operator=(const DemoSession &) = delete;
    void advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) override {
        fps_.count();
        fps_.advance(elapsed);
        ups_.advance(elapsed);
        // The panels come first: an open settings panel takes the whole frame, and the debug
        // menu takes the pointer while it is over the menu.
        const bool modal = settings_.update(input, camera);
        const auto entries = menu_rows();
        const bool captured = settings_.update_debug(input, camera.viewport, menu_, entries);
        const auto before = application_.simulation().selection().home();
        kinetra::InspectorInput examination;
        if (before && !modal && !captured)
            if (const auto snapshot = inspection())
                examination = inspector_.update(input, *snapshot,
                                                kinetra::inspector_area(menu_, camera.viewport, frame_times_,
                                                                        kinetra_lab::statistics_space));
        // While a number is typed into the menu, the keys are the menu's.
        auto commands = demo::read_commands(modal                   ? kinetra::Input{}
                                            : menu_.keys_captured() ? kinetra::without_keys(input)
                                                                    : input);
        commands.toggle_pause =
            pause_.update(settings_.visible(), application_.paused()) != application_.paused();
        choices_.apply(commands, debug_, captured || examination.captured, modal ? 0 : input.wheel);
        if (examination.close)
            commands.pointer = PointerCommand{PointerAction::clear_selection, input.mouse};
        commands.toggle_lock = examination.toggle_lock;
        commands.tick_limit = frame_tick_limit(budget_, choices_.frame_rate.interval());
        ups_.count(int(kinetra::timed_ticks(budget_, [&] {
            application_.advance(elapsed, commands, camera);
            return application_.ticks_run();
        })));
        const auto after = application_.simulation().selection().home();
        if (before != after)
            inspector_.reset();
        choices_.zoom.observe(camera);
    }
    void render(kinetra::Runtime &runtime) override {
        choices_.frame_rate.apply(runtime.pacer());
        const auto entries = menu_rows();
        const auto snapshot = settings_.visible() ? std::nullopt : inspection();
        demo::render(runtime, application_, choices_.drawn_layers(debug_),
                     {.menu = &menu_,
                      .entries = entries,
                      .statistics = statistics_,
                      .fps = fps_.rate(),
                      .ups = ups_.rate(),
                      .target_ups = choices_.ups,
                      .settings = &settings_,
                      .frame_times = frame_times_ ? &runtime.pacer().frame_times() : nullptr,
                      .inspector = &inspector_,
                      .inspection = snapshot ? &*snapshot : nullptr});
    }
    /// The settings panel's SCENARIOS, which asks for the launcher's page of scenarios, and
    /// EXIT.
    kinetra::SessionRequest request() const override { return settings_.request(); }
    std::string title() override {
        const auto scenario = application_.simulation().scenario();
        return scenario == Scenario::terrain ? "Demo" : "Demo - " + std::string(scenario_label(scenario));
    }
    std::string status() override { return demo::status_text(application_, choices_.drawn_layers(debug_)); }
    std::vector<kinetra::DebugRowLabel> debug_rows() override {
        return kinetra::debug_row_labels(demo::debug_menu(application_, choices_));
    }
    const Application &application() const override { return application_; }
};
} // namespace
std::unique_ptr<Session> create_session(int count, std::uint32_t seed, Scenario scenario) {
    return std::make_unique<DemoSession>(count, seed, scenario);
}
} // namespace demo
