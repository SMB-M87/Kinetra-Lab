#include "demo/presentation/session.h"
#include "../cards.h"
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
#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/runtime/ui/hints.h>
#include <kinetra/runtime/ui/tour.h>
#include <kinetra/simulation/clock.h>
#include <kinetra/view/modal_pause.h>
#include <kinetra/view/timing.h>

#include <memory>
#include <string_view>
#include <utility>
#include <variant>

namespace demo {
namespace {
namespace ui = kinetra::ui;

/// The settings rows of every lab (kinetra_lab::settings_rows), each with its Demo card.
std::vector<kinetra::SettingsRow> with_cards(std::vector<kinetra::SettingsRow> rows) {
    constexpr std::pair<std::string_view, std::string_view> cards[]{
        {"STATISTICS", "demo.settings.statistics"},
        {"DEBUG MODE", "demo.settings.debug_mode"},
        {"FRAME TIMES", "demo.settings.frame_times"},
        {"SIM CONTROLS", "demo.settings.sim_controls"},
        {"DEBUG CONTROLS", "demo.settings.debug_controls"}};
    for (auto &row : rows)
        std::visit(
            [&cards](auto &each) {
                if constexpr (requires { each.label; })
                    for (const auto &[label, card] : cards)
                        if (each.label == label)
                            each.card = card;
            },
            row);
    return rows;
}

/// `input` without its presses and button holds: for the world under the `?` button and the
/// hint strip, which take the press there. The wheel still zooms.
kinetra::Input without_presses(kinetra::Input input) {
    input.clicked = input.mouse_down = input.right_clicked = input.right_mouse_down = false;
    return input;
}

/// The `?` button: right of the toolbar's DEBUG cell, in the toolbar's own size.
constexpr ui::Rect help_rect() {
    using Overlay = kinetra::SettingsOverlay;
    const float side = Overlay::toolbar_height - 2 * Overlay::toolbar_inset;
    return {{Overlay::debug_button_right + Overlay::toolbar_inset, Overlay::toolbar_inset}, {side, side}};
}

/// The hint strip: at the bottom left, just above the statistics line, scaled as the debug menu.
ui::Rect hint_rect(kinetra::Vec2 viewport) {
    const float scale = kinetra::DebugMenu::scale(viewport);
    const kinetra::Vec2 size = kinetra::Vec2{300, 22} * scale;
    return {{8, viewport.y - 34 - size.y}, size};
}

/// The tour's steps, one per layer group, in the order of the LAYERS rows. A scene without
/// agents keeps only the groups that draw over any moving body (bodies_tour_layer()).
constexpr std::pair<Layer, std::string_view> tour_layers[]{
    {Layer::velocity, "demo.layer.velocity"},
    {Layer::forces, "demo.layer.forces"},
    {Layer::aids, "demo.layer.aids"},
    {Layer::paths, "demo.layer.paths"},
    {Layer::collision_shapes, "demo.layer.collision_shapes"},
    {Layer::active_agents, "demo.layer.active_agents"},
    {Layer::home_range, "demo.layer.home_range"},
};
/// Whether `layer` shows something in a scene without agents, such as Gravity: the others draw
/// steering, paths and home ranges, which only agents have.
constexpr bool bodies_tour_layer(Layer layer) {
    return layer == Layer::velocity || layer == Layer::collision_shapes;
}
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
        with_cards(kinetra_lab::settings_rows(statistics_, debug_, frame_times_,
                                              {"WASD / ARROWS  MOVE", "CLICK  WALK / SELECT / GOAL",
                                               "SHIFT + CLICK  WALK", "Q / E  ROTATE PLAYER",
                                               "SHIFT + LEFT / RIGHT  ROTATE"},
                                              {"GHOST CLICK  TELEPORT"})),
        &debug_,
        {"SCENARIOS", kinetra::SessionRequest::configurations}};
    kinetra::ModalPause pause_;
    kinetra::RateCounter fps_, ups_;
    kinetra::TickBudget budget_;
    // Explain mode, the tour, the hints and the `?` button (labs/demo/README.md, "On screen").
    // They take their input in advance() and draw it again, without the presses, in render().
    ui::CardCatalog catalog_{demo_cards()};
    // A Frame holds a reference to its theme, so the theme lives here.
    ui::Theme theme_{ui::default_theme()};
    ui::FrameState ui_state_;
    ui::ExplainModeState explain_;
    ui::TourState tour_;
    // What the helper remembers across the run's sessions; its hints are the hint strip's state.
    std::shared_ptr<GuideMemory> guide_memory_;
    std::vector<ui::TourStep> steps_;
    std::vector<ui::Hint> hints_;
    // The input of the last advance() without its presses, for render(); whether the wheel
    // has turned this run; what the last frame registered.
    kinetra::Input shown_input_;
    bool zoomed_{};
    ui::ExplainRegistry explained_;
    // advance() has no runtime, so explain_screen() is told by this stand-in that the graph shows.
    kinetra::FrameTimes frame_time_stand_in_;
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

    /// What render() draws over the world, for this frame's rows and inspection.
    FrameOverlays overlays(std::span<const kinetra::DebugEntry> entries,
                           const kinetra::InspectorSnapshot *inspection,
                           const kinetra::FrameTimes *times) const {
        return {.menu = &menu_,
                .entries = entries,
                .statistics = statistics_,
                .fps = fps_.rate(),
                .ups = ups_.rate(),
                .target_ups = choices_.ups,
                .settings = &settings_,
                .frame_times = frame_times_ ? times : nullptr,
                .inspector = &inspector_,
                .inspection = inspection};
    }
    /// One frame of the `?` button, the hints, the tour and explain mode, after everything else
    /// is drawn (and registered with `frame` by explain_screen()), in the UI kit's order.
    void guide(ui::Frame &frame, const kinetra::Camera2D &camera, double elapsed) {
        ui::help_button(frame, help_rect(), explain_, tour_, "demo.hud.help");
        // The open settings panel is modal: the hints wait, and keep from its buttons.
        if (!settings_.visible())
            ui::hints(frame, hint_rect(camera.viewport), hints_, guide_memory_->hints,
                      ui::InputDevice::keys_and_mouse, "demo.hud.hints");
        // A tour that ended, by Skip or DONE, no longer starts by itself this run; Skip ends the
        // whole helper, so the first-start hints go with it.
        const auto action = ui::tour(frame, steps_, tour_, catalog_, camera);
        if (action == ui::TourAction::skip || action == ui::TourAction::finish)
            guide_memory_->tour_due = false;
        if (action == ui::TourAction::skip)
            for (const auto &hint : hints_)
                if (!ui::hint_gone(guide_memory_->hints, hint.id))
                    guide_memory_->hints.gone.push_back(hint.id);
        ui::explain_mode(frame, explain_, catalog_, camera, elapsed);
        explained_ = frame.explained();
    }
    /// The frame of the UI kit over `input`: what this frame shows, registered for explain mode,
    /// then guide(). Draws with `runtime`, or nothing without one.
    void ui_frame(const kinetra::Input &input, const kinetra::Camera2D &camera, double elapsed,
                  const kinetra::FrameTimes *times, kinetra::Runtime *runtime) {
        const auto entries = menu_rows();
        const auto snapshot = settings_.visible() ? std::nullopt : inspection();
        ui::Frame frame(input, theme_, kinetra::DebugMenu::scale(camera.viewport), ui_state_, runtime);
        frame.cover(tour_.card);
        explain_screen(frame, application_, overlays(entries, snapshot ? &*snapshot : nullptr, times),
                       camera);
        guide(frame, camera, elapsed);
    }
    /// Opens the LAYERS section of the debug menu and shows the menu, for a tour step.
    void show_layers() {
        debug_ = true;
        menu_.visible = true;
        if (!choices_.folds.section_open("LAYERS"))
            for (const auto &row : demo::debug_menu(application_, choices_))
                if (row.label == "LAYERS" && row.depth == 0) {
                    row.action();
                    break;
                }
    }

  public:
    DemoSession(int count, std::uint32_t seed, Scenario scenario, std::shared_ptr<GuideMemory> guide)
        : application_(count, seed, scenario), guide_memory_(std::move(guide)) {
        // The tour starts by itself in Learn's first scene, once per run; after that, and
        // elsewhere, the `?` button starts it.
        tour_.running = scenario == Scenario::gravity && guide_memory_->tour_due;
        if (tour_.running)
            guide_memory_->tour_due = false;
        // Steps about agents ask for what a scene without agents cannot show (#752).
        const bool agents = !application_.simulation().population().agents().empty();
        for (const auto &[layer, card] : tour_layers)
            if (agents || bodies_tour_layer(layer))
                steps_.push_back({.card = std::string(card), .text = {}, .on_enter = [this, layer] {
                                      show_layers();
                                      choices_.layers.select(layer);
                                  }});
        hints_ = {
            {.id = "explain",
             .keys_and_mouse = "Press ? and rest the pointer on anything",
             .touch = "Tap ? and hold on anything",
             .done = [this] { return explain_.on; }},
            {.id = "select",
             .keys_and_mouse = "Click an agent to inspect it",
             .touch = "Tap an agent to inspect it",
             .done = [this] { return application_.simulation().selection().home().has_value(); }},
            {.id = "debug",
             .keys_and_mouse = "Press DEBUG to see the layers",
             .touch = "Tap DEBUG to see the layers",
             .done = [this] { return menu_.visible; }},
            {.id = "zoom",
             .keys_and_mouse = "Turn the wheel to zoom",
             .touch = "Pinch to zoom",
             .done = [this] { return zoomed_; }},
        };
    }
    DemoSession(const DemoSession &) = delete;
    DemoSession &operator=(const DemoSession &) = delete;
    void advance(double elapsed, const kinetra::Input &pointer, kinetra::Camera2D &camera) override {
        // The `?` button, the hint strip and the tour's card take the press where they lie;
        // everything else gets the input without it. The strip can lie over the debug menu's
        // lowest rows, which a press there must not reach unseen.
        const bool guided = help_rect().contains(pointer.mouse) ||
                            (!settings_.visible() && ui::current_hint(hints_, guide_memory_->hints) &&
                             hint_rect(camera.viewport).contains(pointer.mouse));
        const kinetra::Input input = guided ? without_presses(pointer) : ui::beside_tour(tour_, pointer);
        // A wheel over the open settings panel zooms nothing.
        zoomed_ = zoomed_ || (input.wheel != 0 && !settings_.visible());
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
        // The camera render() draws with, so a card rests on what the pointer is over there.
        kinetra::Camera2D drawn = camera;
        drawn.position = drawn.position + drawn_camera_shift(application_);
        ui_frame(pointer, drawn, elapsed, &frame_time_stand_in_, nullptr);
        shown_input_ = without_presses(pointer);
        shown_input_.mouse_down = pointer.mouse_down;
        shown_input_.right_mouse_down = pointer.right_mouse_down;
    }
    void render(kinetra::Runtime &runtime) override {
        choices_.frame_rate.apply(runtime.pacer());
        const auto entries = menu_rows();
        const auto snapshot = settings_.visible() ? std::nullopt : inspection();
        auto shown = overlays(entries, snapshot ? &*snapshot : nullptr, &runtime.pacer().frame_times());
        shown.on_top = [this, &runtime](const kinetra::Camera2D &camera) {
            ui_frame(shown_input_, camera, 0, &runtime.pacer().frame_times(), &runtime);
        };
        demo::render(runtime, application_, choices_.drawn_layers(debug_), shown);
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
    const ui::ExplainRegistry &explained() const override { return explained_; }
    const ui::CardCatalog &cards() const override { return catalog_; }
};
} // namespace
std::unique_ptr<Session> create_session(int count, std::uint32_t seed, Scenario scenario,
                                        std::shared_ptr<GuideMemory> guide) {
    if (!guide)
        guide = std::make_shared<GuideMemory>();
    return std::make_unique<DemoSession>(count, seed, scenario, std::move(guide));
}
} // namespace demo
