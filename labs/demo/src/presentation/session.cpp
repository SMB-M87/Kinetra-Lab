#include "demo/presentation/session.h"
#include "../cards.h"
#include "demo/application.h"
#include "demo/debug/choices.h"
#include "demo/debug/menu.h"
#include "demo/input/mapping.h"
#include "demo/presentation/effects.h"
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
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/timing.h>

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace demo {
namespace {
namespace ui = kinetra::ui;

std::vector<std::string> sim_controls() {
    std::vector<std::string> lines{"WASD / ARROWS  MOVE", "CLICK  WALK / SELECT / GOAL",
                                   "SHIFT + CLICK  WALK", "Q / E  ROTATE PLAYER",
                                   "SHIFT + LEFT / RIGHT  ROTATE"};
    return lines;
}
class DemoSession final : public Session {
    demo::Application application_;
    demo::Effects effects_{application_.seed()};
    demo::DebugChoices choices_;
    kinetra::DebugMenu menu_;
    kinetra::InspectorView inspector_;
    bool debug_{true}, statistics_{true}, frame_times_{};
    std::shared_ptr<kinetra::Accessibility> accessibility_;
    std::shared_ptr<kinetra::ViewSettings> chosen_view_;
    kinetra_lab::DataRows my_data_;
    kinetra_lab::SoundCues sound_;
    kinetra_lab::GifToolbar gif_;
    kinetra::SettingsOverlay settings_{settings_panel()};
    kinetra::ModalPause pause_;
    kinetra::RateCounter fps_, ups_{1};
    kinetra::TickBudget budget_;
    kinetra_lab::Guide guide_;
    kinetra::FrameTimes frame_time_stand_in_;
    kinetra::ui::TouchControls<demo::Action> controls_{demo::touch_controls()};
    demo::Actions actions_{};
    std::uint64_t ticks_{};
    std::vector<kinetra::DebugEntry> menu_rows() {
        return kinetra::entries_while_visible(menu_,
                                              [this] { return demo::debug_menu(application_, choices_); });
    }
    std::optional<kinetra::InspectorSnapshot> inspection() const {
        auto snapshot = inspect_agent(application_.simulation());
        if (snapshot)
            snapshot->lock = application_.camera_locked();
        return snapshot;
    }

    kinetra::SettingsOverlay settings_panel() {
        return gif_.on(kinetra::SettingsOverlay(
            kinetra_lab::with_cards(
                kinetra_lab::settings_rows(statistics_, debug_, frame_times_, *accessibility_,
                                           sound_.settings(), sim_controls(), {"GHOST CLICK  TELEPORT"},
                                           my_data_.rows(), kinetra::view_row(*chosen_view_)),
                "demo"),
            &debug_, {"SCENARIOS", kinetra::SessionRequest::configurations}));
    }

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
                .controls = &controls_,
                .particles = &effects_.sparks,
                .shake = &effects_.shake,
                .rings = effects_.rings};
    }
    void ui_frame(const kinetra::Input &input, const kinetra::Camera2D &camera, double elapsed,
                  const kinetra::FrameTimes *times, kinetra::Runtime *runtime) {
        const auto entries = menu_rows();
        const auto snapshot = settings_.visible() ? std::nullopt : inspection();
        guide_.keep_clear(controls_.areas(guide_.theme()));
        guide_.frame(input, kinetra::SceneCamera{camera, guide_.view()}, elapsed, runtime,
                     settings_.visible(), [&](ui::Frame &frame) {
                         explain_screen(frame, application_,
                                        overlays(entries, snapshot ? &*snapshot : nullptr, times), camera);
                     });
    }

  public:
    template <class Make>
    DemoSession(Make make, std::shared_ptr<GuideMemory> guide)
        : application_(make()), accessibility_(kinetra_lab::accessibility_of(guide)),
          chosen_view_(kinetra_lab::chosen_view_of(guide)), my_data_(guide),
          sound_(kinetra_lab::sound_of(guide), kinetra_lab::silent_of(guide)),
          gif_(kinetra_lab::gif_press_of(guide)),
          guide_(ui::CardCatalog{demo_cards()}, std::move(guide), "demo.hud.help") {}
    DemoSession(const DemoSession &) = delete;
    DemoSession &operator=(const DemoSession &) = delete;
    void advance(double elapsed, const kinetra::Input &pointer, kinetra::Camera2D &camera) override {
        const kinetra::Input panels = guide_.world_input(pointer, settings_.visible());
        log_time(ticks_);
        fps_.count();
        fps_.advance(elapsed);
        ups_.advance(elapsed);
        if (my_data_.renewed(settings_, panels))
            settings_ = settings_panel();
        const bool modal = settings_.update(panels, camera);
        gif_.follow(settings_);
        const kinetra::Input input = gif_.left_for_game(settings_, panels);
        const auto entries = logged(menu_rows());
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
        kinetra::Input idle;
        idle.mouse = input.mouse;
        const kinetra::Input played = modal                   ? idle
                                      : menu_.keys_captured() ? kinetra::without_keys(input)
                                                              : input;
        actions_ = controls_.read(played, demo::bindings(), actions_, camera.viewport, input);
        auto commands = demo::read_commands(actions_);
        auto &time = application_.time();
        kinetra_lab::read_time_keys(played, time, debug_);
        if (const bool paused = pause_.update(settings_.visible(), time.paused()); paused != time.paused())
            time.set_paused(paused);
        choices_.apply(commands, debug_, captured || examination.captured, actions_.zoom);
        if (examination.close)
            commands.pointer = PointerCommand{PointerAction::clear_selection, input.mouse};
        commands.toggle_lock = examination.toggle_lock;
        commands.tick_limit = frame_tick_limit(budget_, choices_.frame_rate.interval());
        ups_.count(int(kinetra::timed_ticks(budget_, [&] {
            application_.advance(elapsed, commands, camera, guide_.view());
            return application_.ticks_run();
        })));
        ticks_ += application_.ticks_run();
        effects_.advance(elapsed, application_,
                         kinetra::ui::theme_for(*accessibility_, demo::theme()).motion);
        const auto after = application_.simulation().selection().home();
        if (before != after)
            inspector_.reset();
        choices_.zoom.observe(camera);
        kinetra::Camera2D drawn = camera;
        drawn.position = drawn.position + drawn_camera_shift(application_);
        const kinetra::SceneView streamed = guide_.view();
        ui_frame(pointer, drawn, elapsed, &frame_time_stand_in_, nullptr);
        if (guide_.view() != streamed)
            application_.see(kinetra::SceneCamera{camera, guide_.view()});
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
        demo::render(runtime, application_, choices_.drawn_layers(debug_), shown, guide_.view());
    }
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
    bool explaining() const override { return guide_.explaining(); }
    const ui::ExplainRegistry &explained() const override { return guide_.explained(); }
    const ui::CardCatalog &cards() const override { return guide_.cards(); }
    kinetra::Device device() const override { return guide_.device(); }
};
}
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
}
