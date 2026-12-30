#include "dotio/presentation/session.h"
#include "../cards.h"
#include "dotio/difficulty.h"
#include "dotio/ghost.h"
#include "dotio/killcam.h"
#include "dotio/presentation/end_screen.h"
#include "dotio/presentation/feedback.h"
#include "dotio/presentation/hud_file.h"
#include "dotio/presentation/hud_grips.h"
#include "dotio/presentation/presentation.h"
#include "dotio/presentation/record_file.h"
#include "dotio/presentation/replay_file.h"
#include "dotio/presentation/replay_studio.h"
#include "dotio/presentation/settings_file.h"
#include "dotio/presentation/sound.h"
#include "dotio/presentation/theme.h"
#include "dotio/replay.h"
#include "kinetra_lab/debug.h"
#include "kinetra_lab/file_picker.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/sound.h"
#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/simulation/clock.h>
#include <kinetra/view/modal_pause.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/timing.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>
namespace dotio {
namespace {
namespace ui = kinetra::ui;

std::vector<std::string> sim_controls() {
    std::vector<std::string> lines{"WASD / ARROWS  MOVE", "HOLD CLICK  SHOOT", "MOUSE  AIM"};
    if (dotio::map_style.placement != dotio::MapPlacement::corner)
        lines.emplace_back("M  MAP");
    return lines;
}

std::vector<kinetra::SettingsRow> with_hud_rows(std::vector<kinetra::SettingsRow> rows, bool &ghost,
                                                std::function<void()> reset) {
    const auto help = std::ranges::find_if(
        rows, [](const auto &row) { return std::holds_alternative<kinetra::HelpSection>(row); });
    rows.insert(help, {kinetra::ToggleRow{"BEST RUN GHOST", &ghost},
                       kinetra::ActionRow{"RESET HUD", std::move(reset), "MAP AND BARS"}});
    return rows;
}

kinetra::Input without_pointer(kinetra::Input input, const std::vector<std::int64_t> &fingers) {
    input.clicked = input.mouse_down = false;
    input.right_clicked = input.right_mouse_down = false;
    std::erase_if(input.fingers, [&fingers](const kinetra::Finger &finger) {
        return std::ranges::find(fingers, finger.id) != fingers.end();
    });
    return input;
}

kinetra::Input idle_input(const kinetra::Input &input) {
    kinetra::Input idle;
    idle.mouse = input.mouse;
    idle.density = input.density;
    return idle;
}

kinetra::Input keys_only(const kinetra::Input &input) {
    kinetra::Input keys = idle_input(input);
    keys.held = input.held;
    keys.pressed = input.pressed;
    keys.other_pressed = input.other_pressed;
    keys.text = input.text;
    keys.focus_lost = input.focus_lost;
    return keys;
}

kinetra_lab::SavedSet saved_of(const std::shared_ptr<kinetra_lab::GuideMemory> &guide) {
    return guide && guide->settings ? guide->settings->which() : kinetra_lab::SavedSet{};
}

std::shared_ptr<kinetra_lab::Store> record_store_of(const std::shared_ptr<kinetra_lab::GuideMemory> &guide,
                                                    std::shared_ptr<kinetra_lab::Store> store) {
    if (guide && !guide->settings)
        return std::make_shared<kinetra_lab::MemoryStore>();
    return store;
}

enum class EndChoice { none, play, new_maze, launcher };

kinetra_lab::FileWanted replay_wanted() {
    return {"Open a Dotio replay",
            {{"Dotio replays", {"txt"}, "text/plain"}, {"Every file"}},
            dotio::replay_file_limit};
}

std::uint32_t random_seed() {
    return std::random_device{}();
}

class DotioSession final : public Session {
    std::uint32_t seed_;
    dotio::Balance balance_;
    dotio::Application application_;
    std::uint64_t ticks_{};
    std::shared_ptr<kinetra_lab::Store> store_;
    std::shared_ptr<kinetra_lab::PageFiles> files_;
    kinetra_lab::SavedSet saved_;
    dotio::HudPlaces places_;
    std::shared_ptr<kinetra_lab::Store> record_store_;
    dotio::RecordBook records_;
    dotio::HudGrips grips_;
    bool hud_press_{};
    bool ghost_wanted_{dotio::saved_ghost(*store_, saved_)};
    bool ghost_kept_{ghost_wanted_};
    bool ghost_sought_{};
    dotio::Ghost ghost_;
    kinetra::TickBudget budget_;
    std::shared_ptr<kinetra::Accessibility> accessibility_;
    std::shared_ptr<kinetra::ViewSettings> chosen_view_;
    kinetra_lab::DataRows my_data_;
    kinetra_lab::SoundCues sound_;
    dotio::SoundMoments moments_;
    dotio::Feedback feedback_{seed_};
    kinetra_lab::GifToolbar gif_;
    kinetra::SettingsOverlay settings_{settings_panel()};
    kinetra::ModalPause pause_;
    kinetra::DebugMenu menu_;
    kinetra::InspectorView inspector_;
    kinetra_lab::Guide guide_;
    kinetra::ui::TouchControls<dotio::Action> controls_{dotio::touch_controls()};
    dotio::Actions actions_{};
    kinetra::ui::FrameState map_state_;

    kinetra::Slowdown slowdown_{end_slowdown(false)};
    std::optional<ui::EndScreen> end_screen_;
    ui::EndScreenState end_state_;
    dotio::RoundTime round_time_;
    std::uint64_t round_resets_{};
    ui::TextFieldState seed_field_;
    bool seed_refused_{};
    ui::Rect end_card_;
    dotio::Killcam killcam_;
    kinetra::Camera2D killcam_live_;
    dotio::ReplayRecorder replay_recorder_;
    std::optional<std::string> last_replay_;
    dotio::StudioNote end_note_;
    std::unique_ptr<dotio::ReplayStudio> studio_;
    std::string studio_text_;
    std::optional<dotio::ReplayList> list_;
    bool studio_from_list_{};
    kinetra_lab::FilePicker picker_{replay_wanted(), files_};
    std::optional<kinetra_lab::TakenIn> picked_;
    bool open_studio_{}, open_list_{};
    dotio::StudioChoice studio_choice_{};
    dotio::ListChoice list_choice_{};
    kinetra::Camera2D saved_camera_;
    bool leave_{};

    static constexpr bool web() {
#ifdef __EMSCRIPTEN__
        return true;
#else
        return false;
#endif
    }
    void follow_ghost() {
        if (ghost_wanted_ != ghost_kept_) {
            ghost_kept_ = ghost_wanted_;
            dotio::save_ghost(*store_, ghost_kept_, saved_);
        }
        if (!ghost_wanted_ || end_screen_) {
            drop_ghost();
            return;
        }
        if (!ghost_sought_) {
            ghost_sought_ = true;
            if (auto best = dotio::best_replay(*record_store_, records_, seed_, balance_.difficulty))
                ghost_.start(std::move(*best));
        }
        ghost_.follow(application_);
    }
    void drop_ghost() {
        ghost_.clear();
        ghost_sought_ = false;
    }
    void keep_run_replay(const dotio::RoundEnd &end, bool new_record) {
        last_replay_.reset();
        end_note_ = {};
        if (!dotio::counts(end, round_time_)) {
            replay_recorder_.clear();
            return;
        }
        const auto now = std::chrono::system_clock::now();
        last_replay_ = replay_recorder_.finish(application_, kinetra_lab::iso_date(now));
        if (!last_replay_)
            return;
        const auto kept =
            dotio::keep_replay(*record_store_, web(), *last_replay_, kinetra_lab::time_stamp(now), seed_,
                               new_record ? std::optional(balance_.difficulty) : std::nullopt);
        if (!kept.kept)
            end_note_ = {std::string(dotio::not_kept_note), true};
    }
    dotio::StudioNote download(std::string_view text) {
        const auto opening = dotio::open_replay(text);
        if (!opening.replay)
            return {opening.refusal, true};
        const auto name = dotio::replay_download_name(*opening.replay);
        auto handed =
            kinetra_lab::hand_out({name, text, "text/plain"}, kinetra_lab::downloads_place(files_.get()));
        return {std::move(handed.note), handed.refused};
    }
    void enter_studio(dotio::OpenedReplay replay, std::string text, bool from_list,
                      kinetra::Camera2D &camera) {
        if (!studio_)
            saved_camera_ = camera;
        studio_ = std::make_unique<dotio::ReplayStudio>(std::move(replay));
        studio_text_ = std::move(text);
        studio_from_list_ = from_list;
        list_.reset();
    }
    void leave_studio(kinetra::Camera2D &camera) {
        if (!studio_)
            return;
        studio_.reset();
        studio_text_.clear();
        camera = saved_camera_;
        if (studio_from_list_)
            show_list(camera);
    }
    void show_list(kinetra::Camera2D &camera) {
        if (studio_) {
            studio_from_list_ = false;
            leave_studio(camera);
        }
        list_.emplace(dotio::list_replays(*record_store_, records_), picker_.can_ask(), picker_.dialog());
    }
    void open_text(std::string_view text, kinetra::Camera2D &camera) {
        constexpr std::string_view byte_order_mark = "\xEF\xBB\xBF";
        if (text.starts_with(byte_order_mark))
            text.remove_prefix(byte_order_mark.size());
        auto opening = dotio::open_replay(text);
        if (!opening.replay) {
            show_list(camera);
            list_->set_note({opening.refusal, true});
            return;
        }
        const auto kept = dotio::keep_replay(*record_store_, web(), text,
                                             kinetra_lab::time_stamp(std::chrono::system_clock::now()),
                                             opening.replay->seed, std::nullopt);
        enter_studio(std::move(*opening.replay), std::string(text), true, camera);
        if (studio_->note().text.empty())
            studio_->set_note(kept.kept ? dotio::StudioNote{"Opened and kept with your replays."}
                                        : dotio::StudioNote{std::string(dotio::not_kept_note), true});
    }
    void open_taken(const kinetra_lab::TakenIn &taken, kinetra::Camera2D &camera) {
        if (taken.state == kinetra_lab::TakenIn::State::chosen)
            return open_text(taken.bytes, camera);
        show_list(camera);
        list_->set_note({taken.refusal, true});
    }
    void take_files(const kinetra::Input &pointer, kinetra::Camera2D &camera) {
        using State = kinetra_lab::TakenIn::State;
        auto taken = picker_.take(pointer);
        const bool broken_dialog = taken.state == State::failed && taken.name.empty();
        const bool answered =
            taken.state != State::waiting && taken.state != State::cancelled && (list_ || !broken_dialog);
        if (answered)
            picked_ = std::move(taken);
        const bool free = end_screen_ || studio_ || list_;
        if (free && !pointer.dropped.empty()) {
            for (const auto &path : pointer.dropped)
                open_taken(picker_.take_dropped(path), camera);
            return;
        }
        const bool unread_note = list_ && !list_->note().text.empty();
        if (picked_ && ((free && answered) || (list_ && !unread_note)))
            open_taken(*std::exchange(picked_, std::nullopt), camera);
    }
    void take_end_replay(kinetra::Camera2D &camera) {
        if (open_studio_ && last_replay_) {
            auto opening = dotio::open_replay(*last_replay_);
            if (opening.replay) {
                enter_studio(std::move(*opening.replay), *last_replay_, false, camera);
                if (studio_->note().text.empty())
                    studio_->set_note(end_note_);
            }
        } else if (open_list_) {
            show_list(camera);
        }
        open_studio_ = open_list_ = false;
    }
    void take_replay_choice(kinetra::Camera2D &camera) {
        if (studio_) {
            if (studio_choice_ == dotio::StudioChoice::back)
                leave_studio(camera);
            else if (studio_choice_ == dotio::StudioChoice::download)
                studio_->set_note(download(studio_text_));
        } else if (list_) {
            const auto choice = list_choice_;
            const auto entry = [this, &choice]() -> std::optional<std::string> {
                if (choice.index >= list_->replays().size())
                    return std::nullopt;
                try {
                    return record_store_->read(list_->replays()[choice.index].entry);
                } catch (const std::exception &) {
                    return std::nullopt;
                }
            };
            switch (choice.action) {
            case dotio::ListAction::none:
                break;
            case dotio::ListAction::back:
                list_.reset();
                break;
            case dotio::ListAction::play:
                if (const auto text = entry())
                    if (auto opening = dotio::open_replay(*text); opening.replay)
                        enter_studio(std::move(*opening.replay), *text, true, camera);
                break;
            case dotio::ListAction::download:
                if (const auto text = entry())
                    list_->set_note(download(*text));
                break;
            case dotio::ListAction::open:
                picker_.ask();
                break;
            }
        }
        studio_choice_ = {};
        list_choice_ = {};
    }
    void replay_advance(double elapsed, const kinetra::Input &pointer, kinetra::Camera2D &camera) {
        if (studio_)
            guide_.take_next_view_key(pointer);
        if (studio_)
            studio_->advance(elapsed, guide_.world_input(pointer, false), camera, guide_.view(),
                             guide_.settled_view());
        studio_choice_ = {};
        list_choice_ = {};
        ui_frame(pointer, camera, elapsed, nullptr);
        guide_.remember_shown(pointer);
        take_replay_choice(camera);
    }

    void follow_round_end(double elapsed, bool modal) {
        const auto *over = application_.simulation().round_over();
        if (!over)
            return;
        if (!slowdown_.started()) {
            slowdown_ = end_slowdown(accessibility_->calm);
            slowdown_.start();
            killcam_.start(application_);
        } else if (!modal) {
            slowdown_.advance(elapsed);
        }
        if (slowdown_.done() && !end_screen_) {
            const auto record = keep_record(*over);
            end_screen_ = end_screen_of(*over, round_time_, record, seed_);
            keep_run_replay(*over, record.new_record);
            end_state_ = end_screen_state();
            if (killcam_.ready())
                dotio::show_killcam(*end_screen_, killcam_.window_seconds());
            seed_field_ = {};
            seed_field_.text = std::to_string(seed_);
            seed_field_.caret = seed_field_.text.size();
            seed_field_.max_length = dotio::seed_digits;
            seed_refused_ = false;
            application_.large_map = false;
        } else if (end_screen_ && !modal) {
            end_state_.advance(elapsed);
            if (killcam_.ready()) {
                killcam_.advance(elapsed);
                dotio::show_killcam_at(*end_screen_, killcam_.progress(), killcam_.window_seconds());
            }
        }
    }
    dotio::RecordShown keep_record(const dotio::RoundEnd &end) {
        dotio::RecordShown shown{records_.best(end.numbers.difficulty)};
        try {
            shown.new_record = records_.offer(end.numbers, dotio::counts(end, round_time_),
                                              kinetra_lab::iso_date(std::chrono::system_clock::now()));
            shown.save_failed = shown.new_record && !dotio::save_records(*record_store_, records_);
        } catch (const std::exception &) {
            shown.save_failed = shown.new_record;
        }
        return shown;
    }
    bool end_card_has(const kinetra::Input &pointer) const {
        if (!end_screen_)
            return false;
        const kinetra::Vec2 at = kinetra::ui_actions(pointer).point.position;
        return end_card_.contains(at) &&
               !kinetra::SettingsOverlay::toolbar_at(at, ui::pointing_device(pointer), pointer.density,
                                                     settings_.gif_button(), settings_.debug_button());
    }
    kinetra::Input end_screen_input(const kinetra::Input &pointer, bool modal, bool captured) const {
        if (modal)
            return idle_input(pointer);
        const kinetra::Input taken = captured ? keys_only(pointer) : pointer;
        return menu_.keys_captured() ? kinetra::without_keys(taken) : taken;
    }
    void take(EndChoice choice) {
        if (choice == EndChoice::none)
            return;
        if (choice == EndChoice::launcher) {
            leave_ = true;
            return;
        }
        const auto entry =
            choice == EndChoice::play ? dotio::parse_seed_entry(seed_field_.text) : dotio::SeedEntry{};
        if (entry.kind == dotio::SeedEntry::Kind::refused) {
            seed_refused_ = true;
            dotio::show_seed_refused(*end_screen_, true);
            return;
        }
        start_run(entry.kind == dotio::SeedEntry::Kind::seed ? entry.seed : random_seed());
    }
    void start_run(std::uint32_t seed) {
        seed_ = seed;
        application_.restart(seed_, balance_);
        inspector_.reset();
        application_.time().set_paused(false);
        application_.run_factor = 1;
        slowdown_ = end_slowdown(accessibility_->calm);
        end_screen_.reset();
        end_card_ = {};
        killcam_.clear();
        feedback_.clear();
        drop_ghost();
        replay_recorder_.clear();
        last_replay_.reset();
        seed_field_.focused = false;
        round_time_ = {};
        round_resets_ = application_.simulation().reset_count();
    }
    void select_enemy(kinetra::Vec2 pixel, const kinetra::Camera2D &camera) {
        const auto pointed = dotio::pointed_at(application_, camera, guide_.view(), pixel);
        if (guide_.view().mode == kinetra::ViewMode::flat)
            application_.select_enemy(pointed.at + drawn_camera_shift(application_));
        else if (pointed.enemy)
            application_.select_enemy_in(*pointed.enemy);
    }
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

    std::optional<dotio::SeedEntryLayout> seed_rects(const ui::Frame &frame, ui::Rect area) const {
        if (!end_screen_ || end_state_.opacity(frame.theme().motion) < 1)
            return std::nullopt;
        return dotio::seed_entry_layout(frame, area, *end_screen_);
    }
    EndChoice end_screen_frame(ui::Frame &frame, ui::Rect area, bool drawn_only) {
        dotio::fit_end_screen(*end_screen_, frame, area, last_replay_.has_value());
        const auto rects = seed_rects(frame, area);
        end_card_ = ui::end_screen_layout(frame, area, *end_screen_).card;
        const auto actions = kinetra::ui_actions(frame.input());
        const kinetra::Vec2 pointer = actions.point.position;
        const bool typing = rects && seed_field_.focused;
        const ui::Rect launcher = dotio::launcher_layout(frame, area, *end_screen_);
        const auto replays =
            dotio::replay_buttons_layout(frame, area, *end_screen_, launcher, last_replay_.has_value());
        const ui::Rect watch = replays.watch;
        bool submitted = false;
        frame.cover(rects && rects->row.contains(pointer) ? rects->row
                    : launcher.contains(pointer)          ? launcher
                    : watch.contains(pointer)             ? watch
                    : replays.list.contains(pointer)      ? replays.list
                                                          : ui::Rect{});
        const auto toolbar = kinetra::SettingsOverlay::toolbar_targets(
            gif_.button(), application_.debug ? kinetra::DebugButton::shown : kinetra::DebugButton::hidden);
        const auto seed = dotio::seed_entry_layout(frame, area, *end_screen_);
        const bool go_on = ui::end_screen(
            frame, area, seed && drawn_only ? dotio::without_seed_tip(*end_screen_) : *end_screen_,
            end_state_, toolbar);
        if (seed && drawn_only && frame.runtime()) {
            kinetra::ScopedOpacity fade(frame.runtime()->renderer(),
                                        end_state_.opacity(frame.theme().motion));
            dotio::draw_seed_tip(frame, *seed, *end_screen_);
        }
        if (drawn_only && killcam_.ready() && frame.runtime())
            if (const auto view = dotio::killcam_view(frame, area, *end_screen_)) {
                kinetra::ScopedOpacity fade(frame.runtime()->renderer(),
                                            end_state_.opacity(frame.theme().motion));
                dotio::draw_killcam(frame, *view, *killcam_.shown(), killcam_live_, killcam_.progress(),
                                    guide_.view());
            }
        frame.cover({});
        const bool leave =
            launcher.size.x > 0 && ui::button(frame, launcher, dotio::launcher_label, dotio::end_screen_card);
        const bool watched =
            watch.size.x > 0 && ui::button(frame, watch, dotio::watch_button_label, dotio::studio_card);
        const bool listed = replays.list.size.x > 0 &&
                            ui::button(frame, replays.list, dotio::replays_button_label, dotio::replays_card);
        bool fresh = false;
        if (rects) {
            ui::TextFieldState copy = seed_field_;
            auto &field = drawn_only ? copy : seed_field_;
            const auto edit = ui::text_field(frame, rects->field, "RANDOM", field, dotio::end_screen_card);
            submitted = edit == ui::TextFieldEvent::submitted;
            if (!drawn_only && edit == ui::TextFieldEvent::changed && seed_refused_) {
                seed_refused_ = false;
                dotio::show_seed_refused(*end_screen_, false);
            }
            fresh = ui::button(frame, rects->fresh, "NEW", dotio::end_screen_card);
        }
        if (drawn_only || guide_.explaining() || !end_state_.unlocked())
            return EndChoice::none;
        if (watched || listed) {
            open_studio_ = watched;
            open_list_ = listed;
            return EndChoice::none;
        }
        if (leave || (!typing && frame.input().hit(kinetra::Key::escape)))
            return EndChoice::launcher;
        if (fresh)
            return EndChoice::new_maze;
        const bool taken = typing ? submitted || (go_on && actions.point.started) : go_on;
        return taken ? EndChoice::play : EndChoice::none;
    }

    EndChoice ui_frame(const kinetra::Input &input, const kinetra::Camera2D &camera, double elapsed,
                       kinetra::Runtime *runtime) {
        EndChoice choice = EndChoice::none;
        guide_.keep_clear(controls_.areas(guide_.theme()));
        const kinetra::SceneCamera eye{camera, guide_.view()};
        guide_.frame(input, eye, elapsed, runtime, settings_.visible(), [&](ui::Frame &frame) {
            const ui::Rect area{{0, 0}, camera.viewport};
            if (studio_) {
                const auto taken = studio_->frame(frame, area, runtime != nullptr);
                if (!runtime)
                    studio_choice_ = taken;
            } else if (list_) {
                const auto taken = list_->frame(frame, area, runtime != nullptr);
                if (!runtime)
                    list_choice_ = taken;
            } else if (end_screen_) {
                choice = end_screen_frame(frame, area, runtime != nullptr);
            } else {
                explain_screen(frame, application_, settings_, menu_, &inspector_, camera, &controls_,
                               shown_places(camera.viewport), guide_.view(), &ghost_, &feedback_);
            }
        });
        return choice;
    }
    dotio::HudPlaces shown_places(kinetra::Vec2 viewport) const {
        return dotio::shown_places(grips_, places_, viewport);
    }
    kinetra::SettingsOverlay settings_panel() {
        return gif_.on(kinetra::SettingsOverlay(
            kinetra_lab::with_cards(
                with_hud_rows(kinetra_lab::settings_rows(
                                  application_.statistics, application_.debug, application_.frame_times,
                                  *accessibility_, sound_.settings(), sim_controls(),
                                  {"GHOST CLICK  TELEPORT", "SHIFT + RIGHT CLICK  INSPECT"}, my_data_.rows(),
                                  kinetra::view_row(*chosen_view_)),
                              ghost_wanted_, [this] { reset_hud(); }),
                "dotio"),
            &application_.debug, {"DIFFICULTY", kinetra::SessionRequest::configurations}));
    }
    void reset_hud() {
        places_ = {};
        grips_ = {};
        dotio::save_hud(*store_, places_, saved_);
    }

  public:
    DotioSession(std::uint32_t seed, const dotio::Balance &balance,
                 std::shared_ptr<kinetra_lab::GuideMemory> guide)
        : seed_(seed), balance_(balance), application_(seed_, balance_), store_(kinetra_lab::store_of(guide)),
          files_(guide ? guide->files : nullptr), saved_(saved_of(guide)),
          places_(dotio::saved_hud(*store_, saved_)), record_store_(record_store_of(guide, store_)),
          records_(dotio::load_records(*record_store_).book),
          accessibility_(kinetra_lab::accessibility_of(guide)),
          chosen_view_(kinetra_lab::chosen_view_of(guide)), my_data_(guide),
          sound_(kinetra_lab::sound_of(guide), kinetra_lab::silent_of(guide)),
          gif_(kinetra_lab::gif_press_of(guide)),
          guide_(ui::CardCatalog{dotio_cards()}, std::move(guide), "dotio.hud.help") {}
    DotioSession(const DotioSession &) = delete;
    DotioSession &operator=(const DotioSession &) = delete;
    void advance(double elapsed, const kinetra::Input &pointer, kinetra::Camera2D &camera) override {
        take_files(pointer, camera);
        if (studio_ || list_) {
            replay_advance(elapsed, pointer, camera);
            return;
        }
        const kinetra::Input on_screen = guide_.world_input(pointer, settings_.visible());
        log_time(ticks_);
        const bool was_ghost = application_.ghost;
        const kinetra::Input panels =
            end_screen_ ? kinetra_lab::GifToolbar::only_on_button(settings_, on_screen) : on_screen;
        if (my_data_.renewed(settings_, panels))
            settings_ = settings_panel();
        const bool modal = settings_.update(panels, camera);
        gif_.follow(settings_);
        const kinetra::Input input = gif_.left_for_game(settings_, on_screen);
        if (end_screen_)
            guide_.take_next_view_key(input);
        const auto entries =
            logged(kinetra::entries_while_visible(menu_, [this] { return application_.debug_entries(); }));
        const bool on_menu =
            settings_.update_debug(gif_.left_for_game(settings_, panels), camera.viewport, menu_, entries);
        const bool on_end_card = end_card_has(pointer);
        if (on_end_card)
            menu_.discard_typing();
        const bool captured = on_menu && !on_end_card;
        const auto *before = application_.selected_enemy();
        const auto generation = before ? before->generation() : 0;
        kinetra::InspectorInput examination;
        if (!modal && !end_screen_ && !captured && !application_.large_map) {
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
                select_enemy(input.mouse, camera);
            }
        }
        dotio::MapPress map;
        dotio::HudPress hud;
        const bool dragging = grips_.map.dragging || grips_.bars.dragging;
        if (!modal && !end_screen_ && ((!captured && !examination.captured) || dragging)) {
            const bool inspecting = application_.inspect_enemy().has_value();
            const auto theme = kinetra::ui::theme_for(*accessibility_, dotio::theme());
            hud = dotio::press_hud(application_, theme, input, camera.viewport, inspecting, &controls_,
                                   grips_, places_);
            if (!hud.taken && !captured && !examination.captured)
                map = dotio::press_map(application_, theme, input, camera, inspecting, map_state_, places_);
            if (map.toggle)
                application_.large_map = !application_.large_map;
            if (map.minimize)
                places_.map_minimized = !places_.map_minimized;
            if (map.fade)
                places_.map.opacity = dotio::next_hud_opacity(places_.map.opacity);
            if (hud.changed || map.minimize || map.fade)
                dotio::save_hud(*store_, places_, saved_);
        } else {
            grips_ = {};
        }
        hud_press_ = (hud_press_ || ((hud.taken || map.taken) && kinetra_lab::pointer_pressed(input))) &&
                     input.mouse_down;
        const bool hud_holds = hud.taken || hud_press_;
        map.taken = map.taken || hud_holds;
        sound_.click_if(kinetra_lab::pointer_pressed(pointer) &&
                        (!kinetra_lab::pointer_pressed(input) || modal || captured || map.taken));
        if (!was_ghost && application_.ghost) {
            application_.simulation().get_ghost().body.position =
                application_.simulation().get_player().body.position;
            application_.simulation().get_ghost().body.velocity = {};
        }
        const kinetra::Input played = modal || end_screen_    ? idle_input(input)
                                      : menu_.keys_captured() ? kinetra::without_keys(input)
                                      : hud_holds             ? without_pointer(input, hud.fingers)
                                                              : input;
        actions_ = controls_.read(played, dotio::bindings(), actions_, camera.viewport, input);
        if (actions_[dotio::Action::map].started && dotio::map_style.placement != dotio::MapPlacement::corner)
            application_.large_map = !application_.large_map;
        auto commands = dotio::read_commands(
            actions_, played, dotio::pointed_at(application_, camera, guide_.view(), played.mouse),
            dotio::to_world(application_.simulation().get_player().body.position));
        commands.zoom_steps =
            application_.debug && !modal && !captured && !examination.captured ? played.wheel : 0;
        auto &time = application_.time();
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
        killcam_.before_frame(application_);
        replay_recorder_.before_frame(application_, seed_, balance_.difficulty);
        kinetra::timed_ticks(budget_, [&] {
            application_.advance(elapsed, commands, camera);
            return application_.ticks_run();
        });
        killcam_.after_frame(application_);
        replay_recorder_.after_frame(application_);
        if (!end_screen_)
            killcam_live_ = camera;
        ticks_ += application_.ticks_run();
        follow_round_end(0, modal);
        follow_ghost();
        moments_.observe(application_.simulation(), application_.ticks_run(), elapsed, sound_);
        if (end_screen_)
            feedback_.clear();
        else
            feedback_.advance(elapsed, application_.simulation(),
                              ui::theme_for(*accessibility_, dotio::theme()).motion);
        const auto *after = application_.selected_enemy();
        if (before != after || (after && after->generation() != generation))
            inspector_.reset();
        kinetra::Camera2D drawn = camera;
        drawn.position = drawn.position + drawn_camera_shift(application_);
        const EndChoice choice =
            ui_frame(end_screen_ ? end_screen_input(gif_.left_for_game(settings_, pointer), modal, captured)
                     : modal || captured ? kinetra_lab::without_presses(pointer)
                                         : pointer,
                     drawn, elapsed, nullptr);
        if (end_screen_)
            actions_.device = guide_.device();
        guide_.remember_shown(pointer);
        take(choice);
        take_end_replay(camera);
    }
    std::span<const kinetra_lab::SoundCues::Cue> sounds() const override { return sound_.pending(); }
    void render(kinetra::Runtime &runtime) override {
        kinetra_lab::apply_accessibility(runtime, *accessibility_, dotio::theme());
        sound_.flush(runtime);
        picker_.render(runtime);
        if (studio_) {
            studio_->render(runtime, guide_.view());
            ui_frame(guide_.shown_input(), runtime.camera, 0, &runtime);
            runtime.end();
            return;
        }
        application_.frame_rate_setting.apply(runtime.pacer());
        dotio::render(
            runtime, application_, settings_, menu_, &inspector_,
            [this, &runtime](const kinetra::Camera2D &camera) {
                ui_frame(guide_.shown_input(), camera, 0, &runtime);
            },
            &controls_, shown_places(runtime.camera.viewport), &feedback_, guide_.view(), &ghost_);
    }
    kinetra::SessionRequest request() const override {
        return leave_ ? kinetra::SessionRequest::menu : settings_.request();
    }
    std::string title() override { return "Dotio"; }
    std::string status() override { return dotio::status_text(application_); }
    std::vector<kinetra::DebugRowLabel> debug_rows() override {
        return kinetra::debug_row_labels(application_.debug_entries());
    }
    Application &application() override { return application_; }
    std::uint32_t seed() const override { return seed_; }
    const Ghost &best_run_ghost() const override { return ghost_; }
    const ui::EndScreen *end_screen() const override { return end_screen_ ? &*end_screen_ : nullptr; }
    bool explaining() const override { return guide_.explaining(); }
    const ui::ExplainRegistry &explained() const override { return guide_.explained(); }
    const ui::CardCatalog &cards() const override { return guide_.cards(); }
    kinetra::Device device() const override { return guide_.device(); }
};
}
std::vector<std::string> difficulty_names() {
    std::vector<std::string> names;
    for (const auto &preset : dotio::difficulty_presets)
        names.emplace_back(preset.name);
    return names;
}
std::vector<std::string> difficulty_summaries() {
    constexpr std::array<std::string_view, dotio::difficulty_presets.size()> manner{
        "they move and fire slower and aim less far ahead.", "the balance the game is tuned for.",
        "they move and fire faster and aim where you are going.",
        "they move and fire fastest, aim where you are going and plan furthest."};
    std::vector<std::string> summaries;
    for (std::size_t index = 0; index < dotio::difficulty_presets.size(); ++index) {
        const auto &preset = dotio::difficulty_presets[index];
        summaries.push_back("Up to " + std::to_string(preset.active_spawn_limit) +
                            " enemies at once, most down in " + std::to_string(preset.enemy_hits) +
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
    if (guide && guide->settings)
        save_difficulty(*guide->store, difficulty, guide->settings->which());
    auto session = std::make_unique<DotioSession>(
        seed, dotio::Balance(static_cast<dotio::Difficulty>(difficulty)), std::move(guide));
    session->application().simulation().set_after_death(dotio::AfterDeath::wait);
    return session;
}
}
