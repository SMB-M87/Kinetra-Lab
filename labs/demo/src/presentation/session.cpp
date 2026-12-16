#include "demo/presentation/session.h"
#include "../cards.h"
#include "demo/application.h"
#include "demo/debug/choices.h"
#include "demo/debug/menu.h"
#include "demo/input/mapping.h"
#include "demo/presentation/renderer.h"
#include "demo/presentation/theme.h"
#include "demo/world/inspector.h"
#include "kinetra_lab/debug.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/sound.h"
#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/simulation/clock.h>
#include <kinetra/view/modal_pause.h>
#include <kinetra/view/timing.h>

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace demo {
namespace {
namespace ui = kinetra::ui;

/// The tour's steps, one per layer group but SHOWCASE (only the showcase scenes draw it), in
/// the order of the LAYERS rows. A scene without agents keeps only the groups that draw over any moving body
/// (bodies_tour_layer()).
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
/// The SIM CONTROLS lines of Demo's settings panel: its own keys, then the shared time keys.
std::vector<std::string> sim_controls() {
    std::vector<std::string> lines{"WASD / ARROWS  MOVE", "CLICK  WALK / SELECT / GOAL",
                                   "SHIFT + CLICK  WALK", "Q / E  ROTATE PLAYER",
                                   "SHIFT + LEFT / RIGHT  ROTATE"};
    lines.insert(lines.end(), kinetra_lab::time_controls_help.begin(), kinetra_lab::time_controls_help.end());
    return lines;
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
    /// The run's accessibility settings, which the CALM MODE row borrows.
    std::shared_ptr<kinetra::Accessibility> accessibility_;
    // The run's sound settings, which the SOUND row borrows, and the clicks queued for render().
    kinetra_lab::SoundCues sound_;
    // Declared after the flags and the application it borrows; its toolbar shows the time
    // controls of the application's time.
    kinetra::SettingsOverlay settings_{
        kinetra_lab::with_cards(kinetra_lab::settings_rows(statistics_, debug_, frame_times_, *accessibility_,
                                                           sound_.settings(), sim_controls(),
                                                           {"GHOST CLICK  TELEPORT"}),
                                "demo"),
        &debug_,
        {"SCENARIOS", kinetra::SessionRequest::configurations},
        &application_.time()};
    kinetra::ModalPause pause_;
    kinetra::RateCounter fps_, ups_;
    kinetra::TickBudget budget_;
    // Explain mode, the tour, the hints and the `?` button (labs/demo/docs/cards.md).
    kinetra_lab::Guide guide_;
    // Whether the wheel has turned this run, for the zoom hint.
    bool zoomed_{};
    // Whether the player was moved or sent walking this run, for the move hint.
    bool moved_{};
    // advance() has no runtime, so explain_screen() is told by this stand-in that the graph shows.
    kinetra::FrameTimes frame_time_stand_in_;
    // The on-screen controls, and the actions of the frame before, which they and the pan
    // read the next frame from.
    kinetra::ui::TouchControls<demo::Action> controls_{demo::touch_controls()};
    demo::Actions actions_{};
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
                .inspection = inspection,
                .controls = &controls_};
    }
    /// The frame of the UI kit over `input`: what this frame shows, registered for explain mode,
    /// then the guide. Draws with `runtime`, or nothing without one. The hint strip stays above
    /// the touch controls while they show.
    void ui_frame(const kinetra::Input &input, const kinetra::Camera2D &camera, double elapsed,
                  const kinetra::FrameTimes *times, kinetra::Runtime *runtime) {
        float controls_top = camera.viewport.y;
        if (controls_.shown())
            for (const auto &state : controls_.states())
                controls_top = std::min(controls_top, state.center.y - state.radius);
        guide_.set_hint_lift(
            std::max(kinetra_lab::Guide::default_hint_lift, camera.viewport.y - controls_top + 4));
        const auto entries = menu_rows();
        const auto snapshot = settings_.visible() ? std::nullopt : inspection();
        guide_.frame(input, camera, elapsed, runtime, settings_.visible(), settings_.visible(),
                     [&](ui::Frame &frame) {
                         explain_screen(frame, application_,
                                        overlays(entries, snapshot ? &*snapshot : nullptr, times), camera);
                     });
    }
    /// Shows the debug menu with its LAYERS section open and `layer` on, for a tour step, while
    /// the debug mode is on; the guide takes it all back when the step ends. With the debug mode
    /// off, the step changes nothing: the tour never switches the debug mode or its layers (#935).
    void show_layer(Layer layer) {
        if (!debug_)
            return;
        const auto rows = demo::debug_menu(application_, choices_);
        guide_.keep_undo([this, visible = menu_.visible, layers = choices_.layers,
                          section = kinetra_lab::open_section(rows)] {
            menu_.visible = visible;
            choices_.layers = layers;
            kinetra_lab::open_section(demo::debug_menu(application_, choices_), section);
        });
        menu_.visible = true;
        kinetra_lab::open_section(rows, "LAYERS");
        choices_.layers.select(layer);
    }

  public:
    /// A session of the application that `make` builds: a built-in scene's or a scene file's.
    template <class Make>
    DemoSession(Make make, std::shared_ptr<GuideMemory> guide)
        : application_(make()), accessibility_(kinetra_lab::accessibility_of(guide)),
          sound_(kinetra_lab::sound_of(guide)),
          guide_(ui::CardCatalog{demo_cards()}, std::move(guide), "demo.hud.help", "demo.hud.hints") {
        // The tour starts by itself in Learn's first scene, once per run; after that, and
        // elsewhere, the `?` button starts it.
        guide_.start_tour_if_due(application_.simulation().scenario() == Scenario::gravity);
        // Steps about agents ask for what a scene without agents cannot show (#752).
        const bool agents = !application_.simulation().population().agents().empty();
        std::vector<ui::TourStep> steps;
        for (const auto &[layer, card] : tour_layers)
            if (agents || bodies_tour_layer(layer))
                steps.push_back({.card = std::string(card), .text = {}, .on_enter = [this, layer] {
                                     show_layer(layer);
                                 }});
        guide_.set_steps(std::move(steps));
        guide_.set_hints({
            {.id = "move",
             .keys_and_mouse = "Move with WASD, or click the ground to walk there",
             .touch = "Move with the left stick, or tap the ground to walk there",
             .done = [this] { return moved_; }},
            {.id = "explain",
             .keys_and_mouse = "Press ? and rest the pointer on anything",
             .touch = "Tap ? and hold on anything",
             .done = [this] { return guide_.explaining(); }},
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
        });
    }
    DemoSession(const DemoSession &) = delete;
    DemoSession &operator=(const DemoSession &) = delete;
    void advance(double elapsed, const kinetra::Input &pointer, kinetra::Camera2D &camera) override {
        // The `?` button, the hint strip and the tour's card take the press where they lie.
        const kinetra::Input input =
            guide_.world_input(pointer, camera.viewport, settings_.visible(), settings_.visible());
        // A wheel over the open settings panel zooms nothing.
        fps_.count();
        fps_.advance(elapsed);
        ups_.advance(elapsed);
        // The panels come first: an open settings panel takes the whole frame, and the debug
        // menu takes the pointer while it is over the menu.
        const bool modal = settings_.update(input, camera);
        const auto entries = menu_rows();
        const bool captured = settings_.update_debug(input, camera.viewport, menu_, entries);
        sound_.click_if(kinetra_lab::pointer_pressed(pointer) &&
                        (!kinetra_lab::pointer_pressed(input) || modal || captured));
        const auto before = application_.simulation().selection().home();
        kinetra::InspectorInput examination;
        if (before && !modal && !captured)
            if (const auto snapshot = inspection())
                examination = inspector_.update(input, *snapshot,
                                                kinetra::inspector_area(menu_, camera.viewport, frame_times_,
                                                                        kinetra_lab::statistics_space));
        // While a number is typed into the menu, the keys are the menu's. Behind the settings
        // panel the world gets nothing but the pointer where it is: an empty frame's pointer at
        // the origin would read as a mouse move and hide the touch controls after the panel.
        kinetra::Input idle;
        idle.mouse = input.mouse;
        const kinetra::Input played = modal                   ? idle
                                      : menu_.keys_captured() ? kinetra::without_keys(input)
                                                              : input;
        actions_ = controls_.read(played, demo::bindings(), actions_, camera.viewport);
        auto commands = demo::read_commands(actions_);
        // Space, T and V hold the run's time, as the toolbar's buttons do; then the panel's
        // pause, which keeps the scene still while the panel is open.
        auto &time = application_.time();
        kinetra_lab::read_time_keys(played, time);
        if (const bool paused = pause_.update(settings_.visible(), time.paused()); paused != time.paused())
            time.set_paused(paused);
        // The wheel's notches and a pinch's steps; none behind the settings panel.
        zoomed_ = zoomed_ || (actions_.zoom != 0 && !settings_.visible());
        choices_.apply(commands, debug_, captured || examination.captured, actions_.zoom);
        // Keys that move the player or a click that still walks it after the
        // menu and the inspector took theirs, for the move hint.
        moved_ = moved_ || commands.player.direction.x != 0 || commands.player.direction.y != 0 ||
                 (commands.pointer && (commands.pointer->action == PointerAction::walk ||
                                       commands.pointer->action == PointerAction::walk_player));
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
        guide_.remember_shown(pointer);
    }
    std::span<const kinetra_lab::SoundCues::Cue> sounds() const override { return sound_.pending(); }
    void render(kinetra::Runtime &runtime) override {
        kinetra_lab::apply_accessibility(runtime, *accessibility_, demo::theme());
        sound_.flush(runtime);
        choices_.frame_rate.apply(runtime.pacer());
        const auto entries = menu_rows();
        const auto snapshot = settings_.visible() ? std::nullopt : inspection();
        auto shown = overlays(entries, snapshot ? &*snapshot : nullptr, &runtime.pacer().frame_times());
        shown.on_top = [this, &runtime](const kinetra::Camera2D &camera) {
            ui_frame(guide_.shown_input(), camera, 0, &runtime.pacer().frame_times(), &runtime);
        };
        demo::render(runtime, application_, choices_.drawn_layers(debug_), shown);
    }
    /// The settings panel's SCENARIOS, which asks for the launcher's page of scenarios, and
    /// EXIT.
    kinetra::SessionRequest request() const override { return settings_.request(); }
    std::string title() override {
        const auto &simulation = application_.simulation();
        return simulation.scenario() == Scenario::terrain ? "Demo" : "Demo - " + simulation.name();
    }
    std::string status() override { return demo::status_text(application_, choices_.drawn_layers(debug_)); }
    std::vector<kinetra::DebugRowLabel> debug_rows() override {
        return kinetra::debug_row_labels(demo::debug_menu(application_, choices_));
    }
    const Application &application() const override { return application_; }
    const ui::ExplainRegistry &explained() const override { return guide_.explained(); }
    const ui::CardCatalog &cards() const override { return guide_.cards(); }
    kinetra::Device device() const override { return guide_.device(); }
};
} // namespace
std::unique_ptr<Session> create_session(int count, std::uint32_t seed, Scenario scenario,
                                        std::shared_ptr<GuideMemory> guide) {
    return std::make_unique<DemoSession>([&] { return Application(count, seed, scenario); },
                                         std::move(guide));
}

std::unique_ptr<Session> create_session(std::uint32_t seed, const SceneLayout &layout, std::string name,
                                        std::shared_ptr<GuideMemory> guide) {
    return std::make_unique<DemoSession>([&] { return Application(seed, layout, std::move(name)); },
                                         std::move(guide));
}
} // namespace demo
