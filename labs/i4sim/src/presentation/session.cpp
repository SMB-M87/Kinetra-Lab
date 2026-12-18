#include "i4sim/presentation/session.h"
#include "../cards.h"

#include "i4sim/controller.h"
#include "i4sim/presentation/detail/blueprint_screen.h"
#include "i4sim/presentation/detail/hud.h"
#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/presentation/theme.h"
#include "i4sim/simulation/event_log_entry.h"
#include "i4sim/simulation/inspector.h"

#include "kinetra_lab/debug.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/sound.h"
#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/frame_time_graph.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/simulation/clock.h>
#include <kinetra/view/timing.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace i4sim {
namespace {
using namespace kinetra;
namespace ui = kinetra::ui;

/// The settings panel's rows, with their i4sim cards. SIM CONTROLS lists i4sim's own keys;
/// the time keys every lab shares are debug controls (kinetra_lab::settings_rows()).
std::vector<SettingsRow> settings_panel_rows(bool &statistics, bool &debug, bool &frame_times,
                                             kinetra::Accessibility &accessibility,
                                             kinetra::SoundSettings &sound,
                                             std::vector<kinetra::ActionRow> my_data) {
    std::vector<std::string> sim_controls{"WASD / ARROWS  MOVE", "CLICK SELECT / RIGHT BLOCK",
                                          "SHIFT + RIGHT CLICK  INSPECT", "SHIFT CLICK FREE MOVER GOAL",
                                          "R  RESET"};
    return kinetra_lab::with_cards(
        kinetra_lab::settings_rows(
            statistics, debug, frame_times, accessibility, sound, sim_controls,
            {"1 - 6  TOGGLE LAYERS", "Q / E  HALVE / DOUBLE UPS", "G WORKLOAD / F FIT"}, std::move(my_data)),
        "i4sim");
}

/// What the settings panel's widgets explain (labs/i4sim/docs/cards.md, "The settings panel").
const SettingsCards settings_cards =
    kinetra::SettingsCards{.panel = "i4sim.settings.panel",
                           .settings_button = "i4sim.settings.settings_button",
                           .debug_button = "i4sim.settings.debug_button",
                           .leave = "i4sim.settings.blueprints",
                           .resume = "i4sim.settings.resume",
                           .exit = "i4sim.settings.exit"};

/// The graphical i4sim session: it orders a frame and owns the panels. What a frame decides
/// is the controller's; what it shows is drawn by the blueprint screen, the world view and
/// the HUD.
class FactorySession final : public kinetra_lab::Session {
  public:
    FactorySession(std::uint32_t seed, const std::filesystem::path &directory,
                   const std::optional<std::filesystem::path> &initial, bool running, unsigned ups,
                   std::shared_ptr<kinetra_lab::GuideMemory> guide)
        : controller_(seed, running, ups), screen_(directory),
          accessibility_(kinetra_lab::accessibility_of(guide)), my_data_(kinetra_lab::data_rows_of(guide)),
          sound_(kinetra_lab::sound_of(guide), kinetra_lab::silent_of(guide)),
          guide_(ui::CardCatalog{i4sim_cards()}, std::move(guide), "i4sim.hud.help") {
        refresh_catalog();
        if (initial)
            controller_.load(*initial);
    }
    FactorySession(const FactorySession &) = delete;
    FactorySession &operator=(const FactorySession &) = delete;

    void advance(double elapsed, const Input &pointer, Camera2D &camera) override {
        const bool on_blueprint_screen = !controller_.loaded();
        if (!controller_.begin_frame(elapsed)) {
            // Start accepting blueprint-screen input on the frame after a deferred close.
            if (on_blueprint_screen) {
                advance_screen(pointer, camera.viewport);
                explain_blueprint_screen(pointer, camera.viewport);
            }
            return;
        }
        // The `?` button takes the press where it lies.
        const Input input = guide_.world_input(pointer, settings_.visible());
        sound_.click_if(kinetra_lab::pointer_pressed(pointer) && !kinetra_lab::pointer_pressed(input));
        advance_factory(elapsed, input, camera);
        // A restart that failed to replay its scene closed the blueprint.
        if (!controller_.loaded())
            return;
        ui_frame(pointer, camera, elapsed, nullptr);
        guide_registered_ = true;
        guide_.remember_shown(pointer);
    }

    std::span<const kinetra_lab::SoundCues::Cue> sounds() const override { return sound_.pending(); }
    void render(Runtime &runtime) override {
        kinetra_lab::apply_accessibility(runtime, *accessibility_, i4sim::theme());
        sound_.flush(runtime);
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
        draw_hud(runtime, simulation, hud_content());
        // Below the panels, which cover it while they are open.
        if (controller_.awaiting_start())
            draw_start_button(runtime, start_button(runtime.camera.viewport), start_lit_);
        // Over the world and the HUD, under the menu and the panels.
        controls_.draw(runtime, runtime.theme());
        if (menu_.visible)
            menu_.draw(runtime, controller_.menu(layer_color));
        const auto snapshot = inspection();
        kinetra::draw_inspector(runtime, menu_, &inspector_, snapshot ? &*snapshot : nullptr,
                                frame_times_ ? &runtime.pacer().frame_times() : nullptr,
                                kinetra_lab::statistics_space);
        settings_.draw(runtime);
        ui_frame(guide_.shown_input(), runtime.camera, 0, &runtime);
        runtime.end();
    }

    const ui::ExplainRegistry &explained() const override {
        return guide_registered_ ? guide_.explained() : screen_explained_;
    }
    const ui::CardCatalog &cards() const override { return guide_.cards(); }
    kinetra::Device device() const override { return guide_.device(); }

  private:
    /// One frame of the panels and the factory over `input`, which the guide already filtered.
    /// Writes the events of this frame's ticks to the attached log (`i4sim.events`), as a run
    /// without a window does, when the log takes them; each carries its own tick. The events are
    /// recorded only while it does: recording only observes. A simulation loaded or restarted
    /// anew has its own events, counted from its first.
    void log_events() {
        auto *log = this->log();
        if (!log || !controller_.loaded())
            return;
        const auto &simulation = controller_.simulation();
        const auto events = simulation.event_log().events();
        if (&simulation != events_of_ || events.size() < events_written_ || simulation.ticks() < events_tick_)
            events_written_ = 0;
        events_of_ = &simulation;
        events_tick_ = simulation.ticks();
        if (log->enabled(events_category, kinetra::LogLevel::info)) {
            // Each at its own tick, as the run without a window writes them tick by tick.
            const auto frame = log->time().frame;
            for (const auto &event : events.subspan(events_written_)) {
                log->set_time({event.tick, frame});
                kinetra::write_events(*log, kinetra::LogLevel::info, events_category, std::span(&event, 1),
                                      log_entry);
            }
            log->set_time({simulation.ticks(), frame});
        }
        events_written_ = events.size();
    }
    void advance_factory(double elapsed, const Input &input, Camera2D &camera) {
        if (controller_.loaded()) {
            log_time(controller_.simulation().ticks());
            controller_.record_events(log() && log()->enabled(events_category, kinetra::LogLevel::info));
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
            logged(kinetra::entries_while_visible(menu_, [this] { return controller_.menu(layer_color); }));
        const bool captured = settings_.update_debug(input, camera.viewport, menu_, entries);
        sound_.click_if(kinetra_lab::pointer_pressed(input) && (modal || captured));
        // While a number is typed into the menu, the keys are the menu's. Behind the settings
        // panel the factory gets nothing but the pointer where it is: an empty frame's pointer
        // at the origin would read as a mouse move and hide the touch controls.
        if (modal) {
            Input idle;
            idle.mouse = input.mouse;
            actions_ = controls_.read(idle, bindings(), actions_, camera.viewport);
            return;
        }
        const auto before = controller_.selected_mover();
        InspectorInput examination;
        kinetra::Aabb inspector_box{{1, 1}, {0, 0}};
        if (before && !captured) {
            const auto area =
                kinetra::inspector_area(menu_, camera.viewport, frame_times_, kinetra_lab::statistics_space);
            auto snapshot = inspect_mover(controller_.simulation(), *before);
            snapshot.lock = controller_.camera_locked();
            examination = inspector_.update(input, snapshot, area);
            inspector_box = inspector_.bounds(snapshot, area);
            if (examination.close)
                controller_.clear_selected_mover();
            else if (examination.toggle_lock)
                controller_.toggle_camera_lock();
        }
        // The debug menu and the inspector stay mouse and keyboard, but a finger that lands on
        // one while it shows is the panel's. Their own capture (`captured`, `examination`) reads
        // the pointer through Kinetra's actions, a tap's position included, so the tap does not
        // reach the floor; here the finger is also kept from a touch control drawn below the
        // panel. A finger beside them plays as everywhere else.
        const ui::Rect menu_rect{menu_.origin(camera.viewport),
                                 Vec2{DebugMenu::panel_width, DebugMenu::height(entries.size())} *
                                     DebugMenu::scale(camera.viewport)};
        const auto on_panel = [&](Vec2 at) {
            return (menu_.visible && menu_rect.contains(at)) || inspector_box.overlaps({at, at});
        };
        Input played = menu_.keys_captured() ? kinetra::without_keys(input) : input;
        std::erase_if(played.fingers, [&](const kinetra::Finger &finger) {
            return finger.started && on_panel(finger.position);
        });
        actions_ = controls_.read(played, bindings(), actions_, camera.viewport);
        // Space, T and V hold the run's time in debug mode; the ticks of handle_input() follow it.
        kinetra_lab::read_time_keys(played, controller_.time(), debug_);
        // Lit only where a click would reach it: not under the debug menu or the inspector.
        start_lit_ = !captured && !examination.captured &&
                     start_button(camera.viewport).overlaps({input.mouse, input.mouse});
        controller_.limit_ticks(frame_tick_limit(budget_, controller_.frame_rate().interval()));
        const auto first_tick = controller_.simulation().ticks();
        ups_.count(int(kinetra::timed_ticks(budget_, [&] {
            controller_.handle_input(elapsed, actions_, camera, {captured || examination.captured, debug_});
            // A restart that failed to replay its scene closed the blueprint: no ticks to count.
            if (!controller_.loaded())
                return std::uint64_t{0};
            // A restart (R, or a repeating scene) starts the count again.
            const auto last_tick = controller_.simulation().ticks();
            return last_tick >= first_tick ? last_tick - first_tick : last_tick;
        })));
        ups_.advance(elapsed);
        log_events();
        if (before != controller_.selected_mover())
            inspector_.reset();
    }

  public:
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
               (off.empty() ? std::string() : " | " + kinetra::systems_off_line(off));
    }

  private:
    HudContent hud_content() const {
        return {statistics_,
                controller_.selected_producer(),
                controller_.description(),
                controller_.message(),
                ups_.rate(),
                &controls_};
    }
    /// The selected mover's inspector, with the check LOCKED; none while the settings panel is open.
    std::optional<InspectorSnapshot> inspection() const {
        const auto selected = controller_.selected_mover();
        if (!selected || settings_.visible())
            return std::nullopt;
        auto snapshot = inspect_mover(controller_.simulation(), *selected);
        snapshot.lock = controller_.camera_locked();
        return snapshot;
    }

    /// The frame of the UI kit over `input`: what this frame shows, registered for explain
    /// mode, then the guide. Draws with `runtime`, or nothing without one.
    void ui_frame(const Input &input, const Camera2D &camera, double elapsed, Runtime *runtime) {
        const auto entries =
            kinetra::entries_while_visible(menu_, [this] { return controller_.menu(layer_color); });
        guide_.frame(input, camera, elapsed, runtime, settings_.visible(),
                     [&](ui::Frame &frame) { explain_screen(frame, entries, camera.viewport); });
    }
    /// Registers what render() draws over a loaded blueprint, in its order.
    void explain_screen(ui::Frame &frame, std::span<const DebugEntry> entries, Vec2 viewport) const {
        const auto &simulation = controller_.simulation();
        explain_world(frame, simulation);
        explain_hud(frame, viewport, simulation, hud_content());
        if (controller_.awaiting_start())
            explain_start_button(frame, start_button(viewport));
        menu_.explain(frame, viewport, entries, "i4sim.menu.panel");
        // Where draw_inspector() puts the inspector and the frame-time graph.
        const float scale = kinetra::inspector_graph_scale(menu_, viewport);
        auto graph = kinetra::FrameTimeGraph::origin(viewport);
        graph.x += kinetra::FrameTimeGraph::width * (1 - scale);
        if (const auto snapshot = inspection()) {
            const auto area =
                kinetra::inspector_area(menu_, viewport, frame_times_, kinetra_lab::statistics_space);
            const auto box = inspector_.bounds(*snapshot, area);
            if (box.min.x < box.max.x) {
                inspector_.explain(frame, *snapshot, area,
                                   {.panel = "i4sim.inspector.panel",
                                    .close = "i4sim.inspector.close",
                                    .lock = "i4sim.inspector.lock"});
                graph.y = box.max.y + 12;
            }
        }
        if (frame_times_ && scale > 0)
            frame.explain(
                {graph - Vec2{4, 4} * scale,
                 Vec2{kinetra::FrameTimeGraph::width + 8, kinetra::FrameTimeGraph::total_height} * scale},
                "i4sim.hud.frame_times");
        settings_.explain(frame, viewport, settings_cards);
    }
    /// Registers the blueprint screen's rows and footer buttons. Kinetra's LaunchMenu draws a
    /// whole frame of its own, so the guide neither draws nor acts here; the registry still
    /// tells which card each element has.
    void explain_blueprint_screen(const Input &input, Vec2 viewport) {
        ui::Frame frame(input, theme_, kinetra::DebugMenu::scale(viewport), screen_state_);
        screen_.explain(frame, viewport);
        screen_explained_ = frame.explained();
        guide_registered_ = false;
    }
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
    /// What log_events() wrote: the simulation, the events of it already written, and its tick.
    const Simulation *events_of_{};
    std::size_t events_written_{};
    std::uint64_t events_tick_{};
    BlueprintScreen screen_;
    /// Requests from the blueprint screen: back to the launcher, and end the program.
    bool leave_{}, exit_{};
    DebugMenu menu_;
    InspectorView inspector_;
    bool statistics_{true}, debug_{true}, frame_times_{};
    /// The ticks a frame may run, and the ticks per second the clock reached.
    kinetra::TickBudget budget_;
    kinetra::RateCounter ups_;
    // The on-screen controls, and the actions of the frame before, which they and the device
    // read the next frame from.
    kinetra::ui::TouchControls<FactoryAction> controls_{touch_controls()};
    FactoryActions actions_{};
    /// Whether the pointer was over the RUN button in the last advance(), which lights it.
    bool start_lit_{};
    /// The run's accessibility settings, which the CALM MODE row borrows.
    std::shared_ptr<kinetra::Accessibility> accessibility_;
    /// MY DATA's rows of the run (kinetra_lab::data_rows_of()), which the settings panel copies.
    std::vector<kinetra::ActionRow> my_data_;
    /// The run's sound settings, which the SOUND row borrows, and the clicks queued for render().
    kinetra_lab::SoundCues sound_;
    // Declared after the flags it borrows.
    SettingsOverlay settings_{
        settings_panel_rows(statistics_, debug_, frame_times_, *accessibility_, sound_.settings(), my_data_),
        &debug_,
        {"BLUEPRINTS", SessionRequest::configurations}};
    // Explain mode and the `?` button (labs/i4sim/docs/cards.md).
    kinetra_lab::Guide guide_;
    // The blueprint screen's registry, and the frame state and theme its frame borrows.
    ui::Theme theme_{i4sim::theme()};
    ui::FrameState screen_state_;
    ui::ExplainRegistry screen_explained_;
    // Whether the guide's registry is the newer one, so explained() is the last frame's screen
    // also on the frame a blueprint loads or closes.
    bool guide_registered_{};
};
} // namespace

std::unique_ptr<kinetra_lab::Session> create_session(std::uint32_t seed,
                                                     const std::filesystem::path &directory,
                                                     const std::optional<std::filesystem::path> &initial,
                                                     bool running, unsigned ups,
                                                     std::shared_ptr<kinetra_lab::GuideMemory> guide) {
    return std::make_unique<FactorySession>(seed, directory, initial, running, ups, std::move(guide));
}
} // namespace i4sim
