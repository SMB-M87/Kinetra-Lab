#include "dotio/presentation/session.h"
#include "../cards.h"
#include "dotio/difficulty.h"
#include "dotio/presentation/end_screen.h"
#include "dotio/presentation/hud_file.h"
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
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace dotio {
namespace {
namespace ui = kinetra::ui;

/// The SIM CONTROLS lines of Dotio's settings panel: its own keys. The shared time keys are
/// debug controls (kinetra_lab::settings_rows()).
std::vector<std::string> sim_controls() {
    std::vector<std::string> lines{"WASD / ARROWS  MOVE", "HOLD CLICK  SHOOT", "MOUSE  AIM"};
    if (dotio::map_style.placement != dotio::MapPlacement::corner)
        lines.emplace_back("M  MAP");
    return lines;
}

/// The saved settings a session of `guide` reads and writes: those of its run, or none for a
/// memory whose settings last only the run (a test's, a capture's), like the difficulty.
kinetra_lab::SavedSet saved_of(const std::shared_ptr<kinetra_lab::GuideMemory> &guide) {
    return guide && guide->settings ? guide->settings->which() : kinetra_lab::SavedSet{};
}

class DotioSession final : public Session {
    dotio::Application application_;
    /// The run's store and the settings it keeps, for the HUD's places (hud_file.h), and the
    /// places, read when the session starts.
    std::shared_ptr<kinetra_lab::Store> store_;
    kinetra_lab::SavedSet saved_;
    dotio::HudPlaces places_;
    kinetra::TickBudget budget_;
    /// The run's accessibility settings, which the CALM MODE row borrows.
    std::shared_ptr<kinetra::Accessibility> accessibility_;
    /// MY DATA's rows of the run (kinetra_lab::data_rows_of()), which the settings panel copies.
    std::vector<kinetra::ActionRow> my_data_;
    /// The run's sound settings, which the SOUND row borrows, the effects queued for render(),
    /// and what the last frame showed of the world, to tell this frame's moments.
    kinetra_lab::SoundCues sound_;
    dotio::SoundMoments moments_;
    // Declared after the application and the settings whose flags it borrows.
    kinetra::SettingsOverlay settings_{
        kinetra_lab::with_cards(
            kinetra_lab::settings_rows(application_.statistics, application_.debug, application_.frame_times,
                                       *accessibility_, sound_.settings(), sim_controls(),
                                       {"GHOST CLICK  TELEPORT", "SHIFT + RIGHT CLICK  INSPECT"}, my_data_),
            "dotio"),
        &application_.debug,
        {"DIFFICULTY", kinetra::SessionRequest::configurations}};
    kinetra::ModalPause pause_;
    /// The debug panel; the application supplies its rows.
    kinetra::DebugMenu menu_;
    kinetra::InspectorView inspector_;
    // Explain mode and the `?` button (labs/dotio/docs/cards.md).
    kinetra_lab::Guide guide_;
    // The on-screen controls, and the actions of the frame before, which they and the pan
    // read the next frame from.
    kinetra::ui::TouchControls<dotio::Action> controls_{dotio::touch_controls()};
    dotio::Actions actions_{};
    /// The minimap's widget state, so a press held across frames stays one press.
    kinetra::ui::FrameState map_state_;
    /// The end of a round (#476): the slow-down started at the death, then the card and its
    /// state once the slow-down is done, and what the round's time did that keeps it from
    /// counting. reset_count() of the round that runs, to start round_time_ over.
    kinetra::Slowdown slowdown_{end_slowdown(false)};
    std::optional<ui::EndScreen> end_screen_;
    ui::EndScreenState end_state_;
    dotio::RoundTime round_time_;
    std::uint64_t round_resets_{};

    /// Starts the slow-down at a death, runs it by `elapsed` real seconds and shows the card
    /// once it is done. Nothing runs while `modal`: the settings panel holds the moment.
    void follow_round_end(double elapsed, bool modal) {
        const auto *over = application_.simulation().round_over();
        if (!over)
            return;
        if (!slowdown_.started()) {
            slowdown_ = end_slowdown(accessibility_->calm);
            slowdown_.start();
        } else if (!modal) {
            slowdown_.advance(elapsed);
        }
        if (slowdown_.done() && !end_screen_) {
            end_screen_ = end_screen_of(*over, round_time_);
            end_state_ = end_screen_state(accessibility_->calm);
        } else if (end_screen_ && !modal) {
            end_state_.advance(elapsed);
        }
    }
    /// What the end screen may act on this frame: nothing but the pointer's place while the
    /// settings panel is open or the debug menu holds the pointer (keys, fingers and presses are
    /// theirs), and no keys while the menu takes a typed number.
    kinetra::Input end_screen_input(const kinetra::Input &pointer, bool modal, bool captured) const {
        if (modal || captured) {
            kinetra::Input idle;
            idle.mouse = pointer.mouse;
            return idle;
        }
        return menu_.keys_captured() ? kinetra::without_keys(pointer) : pointer;
    }
    /// Starts the next round after the card: the world, the slow-down and the round's time. The
    /// new round runs: a pause or a single step queued while the world stood still is dropped,
    /// so it does not count against the new round.
    void continue_round() {
        application_.simulation().continue_round();
        application_.time().set_paused(false);
        application_.run_factor = 1;
        slowdown_ = end_slowdown(accessibility_->calm);
        end_screen_.reset();
        round_time_ = {};
        round_resets_ = application_.simulation().reset_count();
    }
    /// Notes what this frame's time does to the round that runs, before its ticks.
    void watch_round_time() {
        auto &world = application_.simulation();
        if (world.reset_count() != round_resets_) {
            round_time_ = {};
            round_resets_ = world.reset_count();
        }
        if (world.round_over())
            return;
        const auto &time = application_.time();
        if (!time.paused() && (time.speed() < 1 || application_.ups < dotio::Application::real_time_ups))
            round_time_.slowed = true;
        if (time.step_pending())
            round_time_.stepped = true;
    }

    /// The frame of the UI kit over `input`, with `camera` as render() draws: what this frame
    /// shows, registered for explain mode, then the guide. Draws with `runtime`, or nothing
    /// without one.
    /// While the end screen shows it is the frame's only widget before the guide's `?`: the HUD
    /// under its backdrop takes no press (kinetra::ui::end_screen()). Returns whether the
    /// screen's action was taken; `input` without presses takes none.
    bool ui_frame(const kinetra::Input &input, const kinetra::Camera2D &camera, double elapsed,
                  kinetra::Runtime *runtime) {
        bool go_on = false;
        guide_.frame(input, camera, elapsed, runtime, settings_.visible(), [&](ui::Frame &frame) {
            if (end_screen_) {
                // The guide's `?` comes after the card in the frame: covered, it keeps its press.
                frame.cover(kinetra_lab::Guide::help_rect());
                go_on = ui::end_screen(frame, {{0, 0}, camera.viewport}, *end_screen_, end_state_);
            } else
                explain_screen(frame, application_, settings_, menu_, &inspector_, camera, &controls_,
                               places_);
        });
        return go_on;
    }

  public:
    DotioSession(std::uint32_t seed, const dotio::Balance &balance,
                 std::shared_ptr<kinetra_lab::GuideMemory> guide)
        : application_(seed, balance), store_(kinetra_lab::store_of(guide)), saved_(saved_of(guide)),
          places_(dotio::saved_hud(*store_, saved_)), accessibility_(kinetra_lab::accessibility_of(guide)),
          my_data_(kinetra_lab::data_rows_of(guide)),
          sound_(kinetra_lab::sound_of(guide), kinetra_lab::silent_of(guide)),
          guide_(ui::CardCatalog{dotio_cards()}, std::move(guide), "dotio.hud.help") {}
    DotioSession(const DotioSession &) = delete;
    DotioSession &operator=(const DotioSession &) = delete;
    void advance(double elapsed, const kinetra::Input &pointer, kinetra::Camera2D &camera) override {
        // The `?` button takes the press where it lies.
        const kinetra::Input input = guide_.world_input(pointer, settings_.visible());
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
        if (!modal && !captured && !end_screen_) {
            const bool inspecting = application_.inspect_enemy().has_value();
            map = dotio::press_map(application_, kinetra::ui::theme_for(*accessibility_, dotio::theme()),
                                   input, camera, inspecting, map_state_, places_);
            if (map.toggle)
                application_.large_map = !application_.large_map;
            if (map.minimize) {
                places_.map_minimized = !places_.map_minimized;
                dotio::save_hud(*store_, places_, saved_);
            }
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
        // Space, T and V hold the run's time in debug mode only; the world waits behind the
        // settings panel. The large map is part of play: the world runs on while it shows (#942).
        auto &time = application_.time();
        // Over the end screen Space continues: it holds no time then.
        if (!end_screen_)
            kinetra_lab::read_time_keys(played, time, application_.debug);
        if (const bool paused = pause_.update(settings_.visible(), time.paused()); paused != time.paused())
            time.set_paused(paused);
        if (captured || examination.captured || map.taken) {
            commands.shoot = false;
            commands.teleport = false;
        }
        watch_round_time();
        follow_round_end(elapsed, modal);
        application_.run_factor = slowdown_.started() ? slowdown_.rate_factor() : 1;
        application_.tick_limit = frame_tick_limit(budget_, application_.frame_rate_setting.interval());
        kinetra::timed_ticks(budget_, [&] {
            application_.advance(elapsed, commands, camera);
            return application_.ticks_run();
        });
        // A death in this frame's ticks starts the slow-down for the next frame.
        follow_round_end(0, modal);
        moments_.observe(application_.simulation(), application_.ticks_run(), elapsed, sound_);
        const auto *after = application_.selected_enemy();
        if (before != after || (after && after->generation() != generation))
            inspector_.reset();
        // The camera render() draws with, so a card rests on what the pointer is over there.
        kinetra::Camera2D drawn = camera;
        drawn.position = drawn.position + drawn_camera_shift(application_);
        const bool go_on = ui_frame(end_screen_         ? end_screen_input(pointer, modal, captured)
                                    : modal || captured ? kinetra_lab::without_presses(pointer)
                                                        : pointer,
                                    drawn, elapsed, nullptr);
        guide_.remember_shown(pointer);
        if (go_on)
            continue_round();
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
            &controls_, places_);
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
    const ui::EndScreen *end_screen() const override { return end_screen_ ? &*end_screen_ : nullptr; }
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
        "they move and fire faster and aim where you are going.",
        "they move and fire fastest, aim where you are going and plan furthest."};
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
    auto session = std::make_unique<DotioSession>(
        seed, dotio::Balance(static_cast<dotio::Difficulty>(difficulty)), std::move(guide));
    // A person plays: the round waits at the death for the end screen (#476).
    session->application().simulation().set_after_death(dotio::AfterDeath::wait);
    return session;
}
} // namespace dotio
