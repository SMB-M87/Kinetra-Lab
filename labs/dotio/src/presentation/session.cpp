#include "dotio/presentation/session.h"
#include "../cards.h"
#include "dotio/difficulty.h"
#include "dotio/presentation/presentation.h"
#include "dotio/presentation/settings_file.h"
#include "dotio/presentation/sound.h"
#include "dotio/presentation/theme.h"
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

#include <array>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace dotio {
namespace {
namespace ui = kinetra::ui;

/// The tour's steps (labs/dotio/docs/cards.md): the card each outlines, the section of
/// the debug menu it opens, the layers it switches on, its own text instead of the card's when
/// it has one, and whether it inspects the enemy nearest the player.
struct TourStop {
    std::string_view card, section;
    std::vector<Layer> layers;
    std::string_view text{};
    bool inspect{};
};
const std::vector<TourStop> &tour_stops() {
    static const std::vector<TourStop> stops{
        {"dotio.layer.ai_states",
         "LAYERS",
         {Layer::ai_states},
         "The game waits while the tour shows. Each enemy's color and glyph are its AI state: wander sky "
         "blue "
         "with a wave, attack vermilion with a cross, pursue yellow with a chevron, recover bluish green "
         "with a "
         "plus, kamikaze violet with an exclamation mark."},
        {"dotio.layer.paths",
         "LAYERS",
         {Layer::paths, Layer::wander_paths, Layer::pursue_paths, Layer::kamikaze_paths,
          Layer::recover_paths},
         "Enemies plan their routes on the maze's grid, drawn in their state's color."},
        {"dotio.menu.strength", "ENEMIES", {}},
        {"dotio.layer.forces",
         "LAYERS",
         {Layer::forces, Layer::aids, Layer::all_bodies},
         "FORCES splits what moved each enemy into its state's push, a planned pass and the push out of its "
         "neighbors; AIDS shows what it wanted and whom it passes."},
        {"dotio.layer.active_agents",
         "LAYERS",
         {Layer::active_agents},
         "Only enemies inside the activity area around you move: those have a yellow dot. Far ones freeze, "
         "and "
         "beyond retention they vanish."},
        {"dotio.menu.spawning", "SPAWNING", {}},
        {"dotio.layer.hiding_hits", "LAYERS", {Layer::hiding_hits}},
        {"dotio.inspector.panel", {}, {}, {}, true},
    };
    return stops;
}

/// The SIM CONTROLS lines of Dotio's settings panel: its own keys, then the shared time keys.
std::vector<std::string> sim_controls() {
    std::vector<std::string> lines{"WASD / ARROWS  MOVE", "HOLD CLICK  SHOOT", "MOUSE  AIM"};
    if (dotio::map_style.placement != dotio::MapPlacement::corner)
        lines.emplace_back("M  MAP");
    lines.insert(lines.end(), kinetra_lab::time_controls_help.begin(), kinetra_lab::time_controls_help.end());
    return lines;
}

class DotioSession final : public Session {
    dotio::Application application_;
    /// Whether the balance is a person's own (Session::own_scene).
    bool own_scene_;
    kinetra::TickBudget budget_;
    /// The run's accessibility settings, which the CALM MODE row borrows.
    std::shared_ptr<kinetra::Accessibility> accessibility_;
    /// The run's sound settings, which the SOUND row borrows, the effects queued for render(),
    /// and what the last frame showed of the world, to tell this frame's moments.
    kinetra_lab::SoundCues sound_;
    dotio::SoundMoments moments_;
    // Declared after the application and the settings whose flags it borrows; its toolbar
    // shows the time controls of the application's time.
    kinetra::SettingsOverlay settings_{
        kinetra_lab::with_cards(
            kinetra_lab::settings_rows(application_.statistics, application_.debug, application_.frame_times,
                                       *accessibility_, sound_.settings(), sim_controls(),
                                       {"GHOST CLICK  TELEPORT", "SHIFT + RIGHT CLICK  INSPECT"}),
            "dotio"),
        &application_.debug,
        {"DIFFICULTY", kinetra::SessionRequest::configurations},
        &application_.time()};
    kinetra::ModalPause pause_;
    /// The debug panel; the application supplies its rows.
    kinetra::DebugMenu menu_;
    kinetra::InspectorView inspector_;
    // Explain mode, the tour, the hints and the `?` button (labs/dotio/docs/cards.md).
    kinetra_lab::Guide guide_;
    // Whether the player moved and shot this run, for the play hint.
    bool moved_{}, shot_{};
    // The on-screen controls, and the actions of the frame before, which they and the pan
    // read the next frame from.
    kinetra::ui::TouchControls<dotio::Action> controls_{dotio::touch_controls()};
    dotio::Actions actions_{};
    /// The minimap's widget state, so a press held across frames stays one press.
    kinetra::ui::FrameState map_state_;

    /// Whether the hint strip hides: behind the settings panel, and while the debug menu shows,
    /// whose lowest rows the strip would cover where it stands above the bars.
    bool hints_hidden() const { return settings_.visible() || menu_.visible || application_.large_map; }
    /// The frame of the UI kit over `input`, with `camera` as render() draws: what this frame
    /// shows, registered for explain mode, then the guide. Draws with `runtime`, or nothing
    /// without one. The hint strip stays above the HUD and the touch controls.
    void ui_frame(const kinetra::Input &input, const kinetra::Camera2D &camera, double elapsed,
                  kinetra::Runtime *runtime) {
        const auto top = hud_layout(
                             application_, camera.viewport,
                             [](std::string_view text) { return hud_text_width(text); }, &controls_)
                             .top;
        guide_.set_hint_lift(std::max(kinetra_lab::Guide::default_hint_lift, camera.viewport.y - top + 4));
        guide_.frame(
            input, camera, elapsed, runtime, hints_hidden(), settings_.visible(), [&](ui::Frame &frame) {
                explain_screen(frame, application_, settings_, menu_, &inspector_, camera, &controls_);
            });
    }
    /// What a tour step shows: while the debug mode is on, the menu with its section open and
    /// its layers on, which the guide takes back when the step ends; and for the inspector's
    /// step the enemy nearest the player inspected. With the debug mode off, the tour never
    /// switches the debug mode or its layers (#935).
    void show(const TourStop &stop) {
        if (application_.debug) {
            const auto rows = application_.debug_entries();
            guide_.keep_undo([this, visible = menu_.visible, layers = application_.layers,
                              section = kinetra_lab::open_section(rows)] {
                menu_.visible = visible;
                application_.layers = layers;
                kinetra_lab::open_section(application_.debug_entries(), section);
            });
            menu_.visible = true;
            if (!stop.section.empty())
                kinetra_lab::open_section(rows, stop.section);
            for (const auto layer : stop.layers)
                application_.layers.select(layer);
        }
        if (stop.inspect && !application_.selected_enemy()) {
            const auto &player = application_.simulation().get_player().body.position;
            const Enemy *nearest = nullptr;
            float best = std::numeric_limits<float>::infinity();
            for (const auto &enemy : application_.simulation().get_enemies()) {
                const auto distance = kinetra::length(enemy.body.position - player);
                if (enemy.is_active && distance < best) {
                    best = distance;
                    nearest = &enemy;
                }
            }
            if (nearest)
                application_.select_enemy(to_world(nearest->body.position));
        }
    }

  public:
    DotioSession(std::uint32_t seed, const dotio::Balance &balance, bool own_scene,
                 std::shared_ptr<kinetra_lab::GuideMemory> guide)
        : application_(seed, balance), own_scene_(own_scene),
          accessibility_(kinetra_lab::accessibility_of(guide)), sound_(kinetra_lab::sound_of(guide)),
          guide_(ui::CardCatalog{dotio_cards()}, std::move(guide), "dotio.hud.help", "dotio.hud.hints") {
        // Dotio is played: only `?` starts the tour, never the start of a game.
        guide_.start_tour_if_due(false);
        std::vector<ui::TourStep> steps;
        for (const auto &stop : tour_stops())
            steps.push_back({.card = std::string(stop.card),
                             .text = std::string(stop.text),
                             .on_enter = [this, &stop] { show(stop); }});
        guide_.set_steps(std::move(steps));
        guide_.set_hints({
            {.id = "play",
             .keys_and_mouse = "Move with WASD and hold the left button to shoot",
             .touch = "Move with the left stick and point the FIRE stick to shoot",
             .done = [this] { return moved_ && shot_; }},
            {.id = "explain",
             .keys_and_mouse = "Press ? and rest the pointer on anything",
             .touch = "Tap ? and hold on anything",
             .done = [this] { return guide_.explaining(); }},
            {.id = "inspect",
             .keys_and_mouse = "Shift+right-click an enemy to inspect it",
             .touch = "Hold an enemy to inspect it",
             .done = [this] { return application_.selected_enemy() != nullptr; }},
            {.id = "states",
             .keys_and_mouse = "Turn DEBUG MODE on in SETTINGS, then AI STATES in LAYERS",
             .touch = "Turn DEBUG MODE on in SETTINGS, then AI STATES in LAYERS",
             .done = [this] { return application_.debug && application_.layers.selected(Layer::ai_states); }},
            {.id = "difficulty",
             .keys_and_mouse = "Open SETTINGS and try another DIFFICULTY",
             .touch = "Open SETTINGS and try another DIFFICULTY",
             .done = [this] { return settings_.visible(); }},
        });
    }
    DotioSession(const DotioSession &) = delete;
    DotioSession &operator=(const DotioSession &) = delete;
    void advance(double elapsed, const kinetra::Input &pointer, kinetra::Camera2D &camera) override {
        // The `?` button, the hint strip and the tour's card take the press where they lie.
        const kinetra::Input input =
            guide_.world_input(pointer, camera.viewport, hints_hidden(), settings_.visible());
        const bool was_ghost = application_.ghost;
        // The panels come first: an open settings panel takes the whole frame, and the debug
        // menu takes the pointer while it is over the menu.
        const bool modal = settings_.update(input, camera);
        const auto entries =
            kinetra::entries_while_visible(menu_, [this] { return application_.debug_entries(); });
        const bool captured = settings_.update_debug(input, camera.viewport, menu_, entries);
        // The minimap: a press on the small map opens the large one, and any press closes it;
        // neither reaches the world.
        dotio::MapPress map;
        if (!modal && !captured) {
            const bool inspecting = application_.inspect_enemy().has_value();
            map = dotio::press_map(application_, kinetra::ui::theme_for(*accessibility_, dotio::theme()),
                                   input, camera, inspecting, map_state_);
            if (map.toggle)
                application_.large_map = !application_.large_map;
        }
        sound_.click_if(kinetra_lab::pointer_pressed(pointer) &&
                        (!kinetra_lab::pointer_pressed(input) || modal || captured || map.taken));
        const auto *before = application_.selected_enemy();
        const auto generation = before ? before->generation() : 0;
        kinetra::InspectorInput examination;
        if (!modal && !captured && !map.taken) {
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
        // While a number is typed into the menu, the keys are the menu's. Behind the settings
        // panel the game gets nothing but the pointer where it is: an empty frame's pointer at
        // the origin would read as a mouse move and hide the touch controls after the panel.
        kinetra::Input idle;
        idle.mouse = input.mouse;
        const kinetra::Input played = modal                   ? idle
                                      : menu_.keys_captured() ? kinetra::without_keys(input)
                                                              : input;
        actions_ = controls_.read(played, dotio::bindings(), actions_, camera.viewport);
        if (actions_[dotio::Action::map].started && dotio::map_style.placement != dotio::MapPlacement::corner)
            application_.large_map = !application_.large_map;
        auto commands = dotio::read_commands(
            actions_, played, camera, dotio::to_world(application_.simulation().get_player().body.position));
        commands.zoom_steps =
            application_.debug && !modal && !captured && !examination.captured ? input.wheel : 0;
        // Space, T and V hold the run's time, as the toolbar's buttons do; then the world waits
        // behind the settings panel and while the tour shows. The tour takes no time keys, and
        // drops a tick the toolbar queued behind it: resuming drops a queued tick, and the
        // pause comes straight back, so the world shows no tick it did not run.
        auto &time = application_.time();
        const bool touring = guide_.touring();
        if (!touring && !application_.large_map)
            kinetra_lab::read_time_keys(played, time);
        if (const bool paused =
                pause_.update(settings_.visible() || touring || application_.large_map, time.paused());
            paused != time.paused())
            time.set_paused(paused);
        // The large map holds the world against the toolbar's time buttons too, which the
        // settings overlay applies before this: ModalPause pauses only on the frame it opens.
        if (application_.large_map && !time.paused())
            time.set_paused(true);
        if ((touring || application_.large_map) && time.step_pending()) {
            time.set_paused(false);
            time.set_paused(true);
        }
        if (captured || examination.captured || map.taken) {
            commands.shoot = false;
            commands.teleport = false;
        }
        // The player moved and shot this run, for the play hint.
        moved_ = moved_ || commands.direction.x != 0 || commands.direction.y != 0;
        shot_ = shot_ || commands.shoot;
        application_.tick_limit = frame_tick_limit(budget_, application_.frame_rate_setting.interval());
        kinetra::timed_ticks(budget_, [&] {
            application_.advance(elapsed, commands, camera);
            return application_.ticks_run();
        });
        moments_.observe(application_.simulation(), application_.ticks_run(), elapsed, sound_);
        const auto *after = application_.selected_enemy();
        if (before != after || (after && after->generation() != generation))
            inspector_.reset();
        // The camera render() draws with, so a card rests on what the pointer is over there.
        kinetra::Camera2D drawn = camera;
        drawn.position = drawn.position + drawn_camera_shift(application_);
        ui_frame(pointer, drawn, elapsed, nullptr);
        guide_.remember_shown(pointer);
    }
    std::span<const kinetra_lab::SoundCues::Cue> sounds() const override { return sound_.pending(); }
    void render(kinetra::Runtime &runtime) override {
        kinetra_lab::apply_accessibility(runtime, *accessibility_, dotio::theme());
        sound_.flush(runtime);
        application_.frame_rate_setting.apply(runtime.pacer());
        dotio::render(
            runtime, application_, settings_, menu_, &inspector_,
            [this, &runtime](const kinetra::Camera2D &camera) {
                ui_frame(guide_.shown_input(), camera, 0, &runtime);
            },
            &controls_);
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
    bool own_scene() const override { return own_scene_; }
    const ui::ExplainRegistry &explained() const override { return guide_.explained(); }
    const ui::CardCatalog &cards() const override { return guide_.cards(); }
    kinetra::Device device() const override { return guide_.device(); }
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
std::unique_ptr<Session> create_session(std::uint32_t seed, std::size_t difficulty,
                                        std::shared_ptr<kinetra_lab::GuideMemory> guide) {
    if (difficulty >= dotio::difficulty_presets.size())
        throw std::invalid_argument("Unsupported Dotio difficulty");
    // The difficulty last started, which the next run starts with (settings_file.h): only in a
    // run that keeps its settings (GuideMemory::settings), never a test's own memory.
    if (guide && guide->settings)
        save_difficulty(*guide->store, difficulty, guide->settings->which());
    return std::make_unique<DotioSession>(seed, dotio::Balance(static_cast<dotio::Difficulty>(difficulty)),
                                          false, std::move(guide));
}
std::unique_ptr<Session> create_session(std::uint32_t seed, const Balance &balance, bool own_scene,
                                        std::shared_ptr<kinetra_lab::GuideMemory> guide) {
    dotio::validate(balance.settings);
    dotio::validate(balance.tuning);
    return std::make_unique<DotioSession>(seed, balance, own_scene, std::move(guide));
}
} // namespace dotio
