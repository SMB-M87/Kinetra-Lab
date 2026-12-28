#include "evo/presentation/session.h"

#include "../cards.h"
#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/destination.h"
#include "evo/picking.h"
#include "evo/presentation/creature_files.h"
#include "evo/presentation/documentary_view.h"
#include "evo/presentation/end_screen.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/newcomer_view.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/rule_panel.h"
#include "evo/presentation/theme.h"
#include "evo/presentation/zoom_bar.h"
#include "kinetra_lab/debug.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/sound.h"
#include "world_drawing.h"

#include <kinetra/simulation/clock.h>
#include <kinetra/view/long_press.h>
#include <kinetra/view/modal_pause.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/timing.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace evo {
namespace ui = kinetra::ui;
namespace {
class EvoSession final : public Session {
    evo::Application application_;
    std::optional<bool> rift_open_;
    kinetra::TickBudget budget_;
    std::shared_ptr<kinetra::Accessibility> accessibility_;
    std::shared_ptr<kinetra::ViewSettings> chosen_view_;
    kinetra_lab::DataRows my_data_;
    kinetra_lab::SoundCues sound_;
    kinetra_lab::GifToolbar gif_;
    CreatureFiles files_;
    kinetra::SettingsOverlay settings_{settings_panel()};
    kinetra::ModalPause pause_;
    kinetra::DebugMenu menu_;
    std::optional<std::string> name_draft_;
    kinetra_lab::Guide guide_;
    TerrainLook look_;
    std::vector<LiveObject> live_;
    ui::Theme theme_{evo::theme()};
    HandControls controls_{touch_controls()};
    MapState map_state_;
    kinetra::ui::FrameState census_state_;
    PlayActions actions_{};
    kinetra::LongPress long_press_;
    std::vector<std::uint64_t> spent_touches_, caption_touches_;
    bool mouse_from_caption_{};
    RuleGrips rule_grips_;
    EndCard end_card_;
    DocumentaryView documentary_;
    bool leave_{};
    std::shared_ptr<kinetra_lab::Store> store_;

    kinetra::SettingsOverlay settings_panel() {
        return gif_.on(make_settings(application_, *accessibility_, sound_.settings(), my_data_.rows(),
                                     kinetra::view_row(*chosen_view_), [this] { files_.ask(); }));
    }
    kinetra::SceneCamera eye_of(const kinetra::Camera2D &camera) const {
        return kinetra::SceneCamera{camera, guide_.view()};
    }

    bool on_chrome(kinetra::Vec2 at, const kinetra::Camera2D &camera) {
        const auto map = map_layout(application_, theme_, camera.viewport);
        const auto sheet = statistics_sheet(application_, camera.viewport, &controls_, theme_);
        return (map && map->bounds.contains(at)) || (sheet && sheet->bounds.contains(at)) ||
               camera_buttons(camera.viewport).contains(at) || on_legend(at, camera) ||
               on_newcomers(at, camera) || on_zoom_bar(at, camera) || on_debug_menu(at, camera.viewport);
    }

    ui::Rect camera_buttons(kinetra::Vec2 viewport) const {
        auto buttons = stats_button(application_);
        if (const auto cinema = top_bar(application_, viewport).cinema)
            buttons.size.x = cinema->right() - buttons.left();
        return buttons;
    }

    bool on_newcomers(kinetra::Vec2 at, const kinetra::Camera2D &camera) const {
        const auto panel = newcomer_panel(application_, eye_of(camera), &controls_, theme_);
        return panel && panel->bounds.contains(at);
    }

    bool on_zoom_bar(kinetra::Vec2 at, const kinetra::Camera2D &camera) const {
        const auto bar = zoom_bar(application_, eye_of(camera), &controls_, theme_);
        return bar && bar->bounds.contains(at);
    }

    bool on_hand(kinetra::Vec2 at, const kinetra::Camera2D &camera) const {
        return !controls_.shown() && placed_hand(application_, camera.viewport, &controls_, theme_).over(at);
    }

    bool on_caption(kinetra::Vec2 at) const {
        const auto *caption = documentary_.caption();
        return caption && caption->box.contains(at);
    }

    bool from_caption(std::uint64_t touch) const {
        return std::ranges::find(caption_touches_, touch) != caption_touches_.end();
    }

    void follow_caption_presses(const kinetra::Input &input) {
        if (input.clicked)
            mouse_from_caption_ = on_caption(input.mouse);
        std::erase_if(caption_touches_, [&](std::uint64_t touch) {
            return std::ranges::find(input.fingers, touch, &kinetra::Finger::went_down) ==
                   input.fingers.end();
        });
        for (const auto &finger : input.fingers)
            if (finger.started && on_caption(finger.position))
                caption_touches_.push_back(finger.went_down);
    }

    bool pressed_caption(kinetra::Vec2 at, const kinetra::Input &input) const {
        const auto tapped = std::ranges::find_if(input.fingers, [&](const kinetra::Finger &finger) {
            return finger.ended && finger.position == at;
        });
        return tapped == input.fingers.end() ? mouse_from_caption_ : from_caption(tapped->went_down);
    }

    bool on_meadow(kinetra::Vec2 at, const kinetra::Camera2D &camera) {
        const kinetra::Aabb point{at, at};
        return !on_lab_chrome(application_, at, camera.viewport, &controls_, theme_) &&
               !on_hand(at, camera) && !on_chrome(at, camera) &&
               !on_tool_name(controls_, theme_, camera.viewport, at) &&
               !(application_.whole_brain() &&
                 brain_panel(camera.viewport, brain_lowered(application_, camera.viewport))
                     .bounds.overlaps(point));
    }

    kinetra::Input beside_sheet(kinetra::Input input, const kinetra::Camera2D &camera) {
        if (!controls_.shown())
            return input;
        if (const auto sheet = statistics_sheet(application_, camera.viewport, &controls_, theme_))
            std::erase_if(input.fingers, [&](const kinetra::Finger &finger) {
                return sheet->bounds.contains(finger.start);
            });
        return input;
    }

    bool on_strip(kinetra::Vec2 at, const kinetra::Camera2D &camera) const {
        const auto row = see_row(application_, camera.viewport, &controls_, theme_);
        return row && row->strip && row->bounds.contains(at);
    }

    void drag_strip(const PlayActions &actions, const kinetra::Input &input,
                    const kinetra::Camera2D &camera) {
        const bool by_mouse = actions.dragging && on_strip(*actions.drag_from, camera);
        const bool by_finger = std::ranges::any_of(input.fingers, [&](const kinetra::Finger &finger) {
            return finger.down && !controls_.holds(finger.id) && on_strip(finger.start, camera);
        });
        if (actions.panning && (by_mouse || by_finger)) {
            application_.give_camera_back();
            scroll_see_row(application_, actions.pan.x, camera.viewport, &controls_, theme_);
        }
    }

    void press_lab_view(const LabPress &press, kinetra::Vec2 viewport, Commands &commands) {
        if (press.rules)
            toggle_rules(application_, viewport, &controls_, theme_);
        if (press.reset_rules)
            application_.reset_rules();
        if (press.view)
            application_.set_view(*press.view);
        if (press.see)
            application_.toggle(*press.see);
        if (press.tab)
            application_.lab_tab = *press.tab;
        if (press.close)
            application_.close_panel();
        commands.toggle_camera_lock = press.follow;
        if (press.rename)
            name_draft_ = std::string(application_.selected_name());
        if (press.visit)
            commands.choose = Choice{press.visit};
        if (press.keep)
            files_.keep(application_);
    }

    void make_room_for_panel(const Commands &commands, kinetra::Vec2 viewport) {
        if (commands.choose && application_.statistics && application_.panel_creature() &&
            !lab_panel(application_, viewport, &controls_, theme_))
            application_.statistics = false;
        keep_one_sheet(application_, viewport, &controls_);
    }

    std::optional<RulePanel> rules(kinetra::Vec2 viewport) const {
        return rule_panel(application_, viewport, &controls_, theme_);
    }

    void work_sliders(kinetra::Input &input, kinetra::Vec2 viewport) {
        const auto panel = rules(viewport);
        if (!panel) {
            rule_grips_.forget_keys();
            return;
        }
        rule_grips_.take(input, application_, *panel, !guide_.explaining(),
                         [&](kinetra::Vec2 at) { return on_debug_menu(at, viewport); });
        rule_grips_.press_keys(menu_.keys_captured() ? kinetra::without_keys(input) : input, application_);
    }

    std::optional<ui::Rect> debug_menu(kinetra::Vec2 viewport) {
        if (!menu_.visible)
            return std::nullopt;
        const auto rows = application_.debug_entries().size();
        const auto corner = menu_.screen_point(viewport, {});
        const auto far =
            menu_.screen_point(viewport, {kinetra::DebugMenu::panel_width, kinetra::DebugMenu::height(rows)});
        return ui::Rect{corner, far - corner};
    }

    bool on_debug_menu(kinetra::Vec2 at, kinetra::Vec2 viewport) {
        const auto menu = debug_menu(viewport);
        return menu && menu->contains(at);
    }

    void follow_story(const kinetra::Camera2D &camera, bool covered) {
        std::vector<ui::Rect> also_taken;
        if (application_.documentary())
            if (const auto menu = debug_menu(camera.viewport))
                also_taken.push_back(*menu);
        documentary_.follow(application_, eye_of(camera), &controls_, theme_, covered, also_taken);
    }

    EndChoice ui_frame(const kinetra::Input &input, const kinetra::Camera2D &camera, double elapsed,
                       kinetra::Runtime *runtime) {
        EndChoice choice = EndChoice::none;
        live_.clear();
        guide_.keep_clear(controls_.areas(guide_.theme()));
        guide_.frame(
            input, eye_of(camera), elapsed, runtime, settings_.visible(),
            [&](ui::Frame &frame) {
                if (end_card_.screen()) {
                    choice = end_card_.frame(frame, camera.viewport, settings_, guide_.explaining());
                    if (runtime)
                        settings_.draw(*runtime);
                    explain_settings(frame, settings_, camera.viewport);
                    show_file_note(frame, camera.viewport);
                    return;
                }
                explain_screen(frame, application_, settings_, menu_, eye_of(camera), look_,
                               name_draft_.has_value(), &live_, &controls_, documentary_.caption());
                show_file_note(frame, camera.viewport);
            },
            [this](std::size_t index, const ui::ExplainEntry &entry) -> std::optional<ui::ExplainCard> {
                const auto object = std::ranges::find(live_, index, &LiveObject::entry);
                const auto *card = guide_.cards().find(entry.card);
                if (object == live_.end() || card == nullptr)
                    return std::nullopt;
                const auto values = live_values(application_, *object);
                if (values.empty())
                    return std::nullopt;
                auto shown = *card;
                shown.what = values + "\n\n" + shown.what;
                return shown;
            });
        return choice;
    }

    void show_file_note(ui::Frame &frame, kinetra::Vec2 viewport) const {
        const float top = chrome_bottom(application_, viewport);
        files_.frame(frame, {{0, top}, {viewport.x, viewport.y - top}});
    }

    static kinetra::Input idle_input(const kinetra::Input &input) {
        kinetra::Input idle;
        idle.mouse = input.mouse;
        idle.density = input.density;
        return idle;
    }

    void send_line(kinetra::Camera2D &camera) {
        const auto text = leaving_text(application_);
        if (!text)
            return;
        const auto walked = walk_in(application_, *text, store_.get());
        if (!walked.refused.empty()) {
            end_card_.refuse(walked.refused);
            return;
        }
        if (log())
            log()->info("evo.world", "a line walked into the open world",
                        {{"world", walked.entry.empty() ? std::string("open") : walked.entry},
                         {"tick", application_.world().ticks()}});
        rift_open_.reset();
        settings_ = settings_panel();
        look_at_newcomers(camera);
    }

    void look_at_newcomers(kinetra::Camera2D &camera) {
        application_.advance(0, {}, camera);
        camera.pixels_per_unit = Application::line_zoom;
        application_.zoom.observe(camera);
    }

    void take_files(const kinetra::Input &input, kinetra::Camera2D &camera) {
        if (!files_.take(input, application_))
            return;
        name_draft_.reset();
        settings_ = settings_panel();
        look_at_newcomers(camera);
    }

    void take(EndChoice choice, kinetra::Camera2D &camera) {
        if (choice == EndChoice::none)
            return;
        if (choice == EndChoice::launcher)
            leave_ = true;
        else if (choice == EndChoice::lab) {
            application_.give_camera_back();
            application_.set_view(View::lab);
        } else if (choice == EndChoice::send)
            send_line(camera);
        else if (choice == EndChoice::go_on) {
            application_.tell_line_end();
            end_card_.clear();
        } else {
            application_.play_again();
            application_.advance(0, {}, camera);
        }
        end_card_.follow(application_, 0, false);
    }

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

    bool on_name_field(kinetra::Vec2 at, const kinetra::Camera2D &camera) const {
        if (application_.whole_brain())
            return brain_panel(camera.viewport, brain_lowered(application_, camera.viewport))
                .name_button.overlaps({at, at});
        const auto panel = lab_panel(application_, camera.viewport, &controls_, theme_);
        return panel && panel->name_field && panel->name_field->contains(at);
    }

    bool leave_name(const kinetra::Input &input, const kinetra::Camera2D &camera) {
        bool leaves = (input.clicked || input.right_clicked) && !on_name_field(input.mouse, camera);
        for (const auto &finger : input.fingers)
            if (finger.started && !on_name_field(finger.position, camera)) {
                spent_touches_.push_back(finger.went_down);
                leaves = true;
            }
        if (leaves)
            name_draft_.reset();
        return leaves;
    }

    bool on_legend(kinetra::Vec2 at, const kinetra::Camera2D &camera) const {
        const auto rows = overlay_legend_rows(application_, theme_, visible_floor(eye_of(camera)));
        return !rows.empty() &&
               overlay_legend_rect(application_, theme_, camera.viewport, rows, &controls_).contains(at);
    }

    Commands play_input(const PlayActions &actions, const kinetra::Input &input,
                        const kinetra::Camera2D &camera, bool captured,
                        const std::optional<kinetra::LongPressed> &long_pressed) {
        Commands commands;
        const auto eye = eye_of(camera);
        commands.next_cluster = actions[PlayAction::next_cluster].started;
        const auto drags_meadow = [&](const kinetra::Finger &finger) {
            return finger.down && !controls_.holds(finger.id) && on_meadow(finger.start, camera);
        };
        const bool mouse_drags_meadow = actions.dragging && on_meadow(*actions.drag_from, camera);
        const auto dragging_finger = std::ranges::find_if(input.fingers, drags_meadow);
        if (actions.panning && (mouse_drags_meadow || dragging_finger != input.fingers.end())) {
            commands.drag = actions.pan;
            commands.drag_at = mouse_drags_meadow ? input.mouse : dragging_finger->position;
            commands.view = guide_.view();
        }
        if (captured)
            return commands;
        if (actions[PlayAction::cinema].started)
            application_.set_documentary(!application_.documentary());
        drag_strip(actions, input, camera);
        const auto at = actions.point.position;
        const auto panel = brain_panel(camera.viewport, brain_lowered(application_, camera.viewport));
        const kinetra::Aabb pointer{at, at};
        const bool on_toolbar = on_hand(at, camera);
        const bool over_brain = application_.whole_brain() && !on_toolbar && panel.bounds.overlaps(pointer);
        const auto map_place = map_layout(application_, theme_, camera.viewport);
        const bool map_above = !controls_.shown() && map_place && map_place->bounds.contains(at);
        if (!on_toolbar && !over_brain && !map_above &&
            press_cinema(application_, input, camera.viewport, &controls_, theme_)) {
            application_.set_documentary(!application_.documentary());
            return commands;
        }
        if (const auto sheet = press_statistics(application_, input, camera.viewport, &controls_, theme_);
            sheet.taken && !on_toolbar && !over_brain && !map_above) {
            application_.give_camera_back();
            if (sheet.toggle)
                application_.statistics = !application_.statistics;
            return commands;
        }
        if (actions.point.started && !on_toolbar && !over_brain && !map_above)
            if (const auto press =
                    press_lab(application_, at, ui::touch_minimum(actions.device, input.density),
                              camera.viewport, &controls_, theme_);
                press.taken) {
                application_.give_camera_back();
                press_lab_view(press, camera.viewport, commands);
                return commands;
            }
        if (!on_toolbar && press_overlay_legend(application_, input, eye, theme_, &controls_)) {
            application_.give_camera_back();
            return commands;
        }
        if (const auto map = press_map(application_, input, camera, theme_, map_state_); map.taken) {
            application_.give_camera_back();
            if (map.fold)
                application_.map_folded = !application_.map_folded;
            commands.look_at = map.look_at;
            commands.next_cluster = commands.next_cluster || map.next_cluster;
            return commands;
        }
        if (const auto line = press_newcomers(application_, input, eye, &controls_, theme_); line.taken) {
            application_.give_camera_back();
            if (line.follow)
                commands.choose = Choice{line.follow};
            return commands;
        }
        if (actions.point.started && !on_toolbar && !over_brain)
            if (const auto press =
                    press_zoom_bar(application_, at, ui::touch_minimum(actions.device, input.density), eye,
                                   &controls_, theme_);
                press.taken) {
                application_.give_camera_back();
                commands.level = press.level;
                return commands;
            }
        const bool pressed = actions.point.started && (on_toolbar || !on_legend(at, camera));
        const bool told = pressed_caption(at, input) && !on_toolbar && !over_brain;
        if (pressed && (on_toolbar || over_brain || told))
            application_.give_camera_back();
        if (pressed && told)
            return commands;
        if (pressed && over_brain && panel.name_button.overlaps(pointer)) {
            name_draft_ = std::string(application_.selected_name());
            return {};
        }
        commands.zoom_steps = actions.zoom;
        const auto use_hand = [&](kinetra::Vec2 place, bool on_words) {
            if (on_words)
                application_.give_camera_back();
            else
                commands.hand = eye.ground(place);
        };
        if (long_pressed && on_meadow(long_pressed->at, camera)) {
            spent_touches_.push_back(long_pressed->touch);
            use_hand(long_pressed->at, from_caption(long_pressed->touch));
            return commands;
        }
        const auto available = application_.available_tools();
        HandToolFlags started{}, holding{};
        for (std::size_t index = 0; index < hand_tools.size(); ++index) {
            const auto action = tool_action(hand_tools[index]);
            started[index] = actions[action].started;
            holding[index] = actions[action].held && available[index];
            if (started[index] && index < shown_tool_count(application_.lab()))
                application_.give_camera_back();
        }
        commands.pick =
            picked_tool(started, pressed && on_toolbar ? std::optional{at} : std::nullopt, available,
                        placed_hand(application_, camera.viewport, &controls_, theme_));
        std::optional<HandTool> held;
        std::optional<kinetra::Vec2> landing;
        std::uint64_t landing_touch{};
        for (const auto &finger : input.fingers)
            if (finger.started && !controls_.holds(finger.id) && !on_legend(finger.position, camera)) {
                landing = finger.position;
                landing_touch = finger.went_down;
            }
        if (landing && on_meadow(*landing, camera)) {
            for (std::size_t index = 0; index < hand_tools.size(); ++index)
                if (holding[index])
                    held = hand_tools[index];
        }
        if (held) {
            spent_touches_.push_back(landing_touch);
            commands.pick = held;
            use_hand(*landing, on_caption(*landing));
            return commands;
        }
        if (pressed && !on_toolbar) {
            if (over_brain)
                commands.toggle_camera_lock = panel.camera_button.overlaps(pointer);
            else {
                const auto creature = creatures_shown(application_, eye)
                                          ? creature_at(application_, look_, eye, at)
                                          : std::nullopt;
                const bool on_creature = creature && on_body(application_, eye, at);
                const auto bearer = on_creature || !on_meadow(at, camera)
                                        ? std::nullopt
                                        : pressed_name(application_, eye, at,
                                                       ui::touch_minimum(actions.device, input.density));
                commands.choose = Choice{bearer ? bearer : creature};
            }
        }
        if (input.right_clicked && !over_brain && !on_toolbar && !on_chrome(input.mouse, camera) &&
            !on_lab_chrome(application_, input.mouse, camera.viewport, &controls_, theme_))
            use_hand(input.mouse, on_caption(input.mouse));
        return commands;
    }

  public:
    EvoSession(std::uint32_t seed, std::vector<Founder> founders, const WorldSettings &settings,
               const std::shared_ptr<kinetra_lab::GuideMemory> &guide, std::optional<Founder> hunter)
        : application_(seed, std::move(founders), settings),
          accessibility_(kinetra_lab::accessibility_of(guide)),
          chosen_view_(kinetra_lab::chosen_view_of(guide)), my_data_(guide),
          sound_(kinetra_lab::sound_of(guide), kinetra_lab::silent_of(guide)),
          gif_(kinetra_lab::gif_press_of(guide)),
          guide_(ui::CardCatalog{evo_cards()}, guide, "evo.hud.help") {
        prepare(guide, std::move(hunter));
    }
    EvoSession(World world, const std::shared_ptr<kinetra_lab::GuideMemory> &guide,
               std::optional<Founder> hunter)
        : application_(std::move(world)), accessibility_(kinetra_lab::accessibility_of(guide)),
          chosen_view_(kinetra_lab::chosen_view_of(guide)), my_data_(guide),
          sound_(kinetra_lab::sound_of(guide), kinetra_lab::silent_of(guide)),
          gif_(kinetra_lab::gif_press_of(guide)),
          guide_(ui::CardCatalog{evo_cards()}, guide, "evo.hud.help") {
        prepare(guide, std::move(hunter));
    }
    EvoSession(const EvoSession &) = delete;
    EvoSession &operator=(const EvoSession &) = delete;

    void prepare(const std::shared_ptr<kinetra_lab::GuideMemory> &guide, std::optional<Founder> hunter) {
        store_ = guide ? guide->store : nullptr;
        files_ = CreatureFiles(guide ? guide->files : nullptr);
        application_.gif_button = gif_.button() == kinetra::GifButton::shown;
        if (hunter)
            application_.give_hunter_founder(std::move(*hunter));
        application_.executed = [this](std::string_view line) {
            if (log())
                log()->info("evo.command", std::string(line));
        };
    }
    void log_rift() {
        const auto &world = application_.world();
        const bool open = world.beyond_rift().has_value();
        if (open && rift_open_ == false && log()) {
            log()->set_time({world.ticks(), log()->time().frame});
            log()->info("evo.world", "rift opened",
                        {{"hits", static_cast<std::uint64_t>(world.rift_hits())},
                         {"useful_wedges", static_cast<std::uint64_t>(world.tally().useful_wedges)}});
        }
        rift_open_ = open;
    }
    void advance(double elapsed, const kinetra::Input &raw, kinetra::Camera2D &camera) override {
        census_state_.advance(elapsed);
        const kinetra::Input pointer = settings_.visible() ? raw : kinetra_lab::pointer_only(raw);
        const kinetra::Input world = guide_.world_input(pointer, settings_.visible());
        kinetra::Input input = world;
        std::erase_if(spent_touches_, [&](std::uint64_t touch) {
            return std::ranges::none_of(
                input.fingers, [&](const kinetra::Finger &finger) { return finger.went_down == touch; });
        });
        std::erase_if(input.fingers, [&](const kinetra::Finger &finger) {
            return std::ranges::find(spent_touches_, finger.went_down) != spent_touches_.end();
        });
        follow_caption_presses(input);
        log_time(application_.world().ticks());
        files_.advance(elapsed, kinetra_lab::pointer_pressed(raw));
        take_files(raw, camera);
        application_.stop_at_end = !runs_every_due_tick();
        application_.calm = accessibility_->calm;
        const bool ended = application_.ended(), settings_open = settings_.visible();
        kinetra::Input panels = input;
        const auto stats = camera_buttons(camera.viewport);
        if (!settings_open)
            std::erase_if(panels.fingers,
                          [&](const kinetra::Finger &finger) { return stats.contains(finger.position); });
        if (ended) {
            name_draft_.reset();
            input = idle_input(input);
        }
        Commands commands;
        if (name_draft_ && !application_.inspected())
            name_draft_.reset();
        const bool naming = name_draft_.has_value();
        bool modal = false, captured = false;
        rule_grips_.follow(input, application_, rules(camera.viewport));
        if (naming) {
            if (!leave_name(input, camera))
                edit_name(input);
        } else {
            if (my_data_.renewed(settings_, panels))
                settings_ = settings_panel();
            const bool statistics = application_.statistics;
            modal = settings_.update(panels, camera);
            if (application_.statistics != statistics)
                application_.give_camera_back();
            gif_.follow(settings_);
            input = gif_.left_for_game(settings_, input, stats);
            const auto entries = logged(
                kinetra::entries_while_visible(menu_, [this] { return application_.debug_entries(); }));
            captured = settings_.update_debug(input, camera.viewport, menu_, entries);
        }
        sound_.click_if(kinetra_lab::pointer_pressed(pointer) &&
                        (!kinetra_lab::pointer_pressed(world) || modal || captured));
        if (!naming && !modal && !captured)
            work_sliders(input, camera.viewport);
        const kinetra::Input played = naming || modal         ? idle_input(input)
                                      : menu_.keys_captured() ? kinetra::without_keys(input)
                                                              : input;
        const bool grabbing = actions_.drag_from.has_value();
        controls_.set_lab(application_.lab());
        const kinetra::Vec2 ground{camera.viewport.x,
                                   thumb_floor(application_, camera.viewport, &controls_, theme_)};
        actions_ = controls_.read(beside_sheet(played, camera), bindings(), actions_, ground, input);
        if (actions_.drag_from && !grabbing && (captured || on_chrome(*actions_.drag_from, camera)))
            actions_.drag_from.reset();
        const auto long_pressed = long_press_.update(actions_.press, elapsed);
        if (!naming && !modal)
            commands = play_input(actions_, input, camera, captured,
                                  guide_.explaining() ? std::nullopt : long_pressed);
        auto &time = application_.time();
        kinetra_lab::read_time_keys(played, time, application_.debug);
        if (const bool paused = pause_.update(settings_.visible() || name_draft_.has_value(), time.paused());
            paused != time.paused())
            time.set_paused(paused);
        application_.tick_limit = frame_tick_limit(budget_, application_.frame_rate_setting.interval());
        kinetra::timed_ticks(budget_, [&] {
            application_.advance(elapsed, commands, camera);
            return application_.ticks_run();
        });
        make_room_for_panel(commands, camera.viewport);
        log_rift();
        const bool covered = settings_open || modal || settings_.visible();
        end_card_.follow(application_, elapsed, covered);
        follow_story(camera, covered || end_card_.screen() != nullptr);
        const auto choice = ui_frame(!end_card_.screen() ? pointer
                                     : covered           ? idle_input(raw)
                                                         : raw,
                                     camera, elapsed, nullptr);
        guide_.remember_shown(pointer);
        take(choice, camera);
    }
    void show(const ShownScene &shown, const kinetra::Camera2D &camera) override {
        look_.show_whole_land();
        documentary_.follow(application_, shown, eye_of(camera), &controls_, theme_);
        ui_frame({}, camera, 0, nullptr);
    }
    std::span<const kinetra_lab::SoundCues::Cue> sounds() const override { return sound_.pending(); }
    void render(kinetra::Runtime &runtime) override {
        files_.render(runtime);
        kinetra_lab::apply_accessibility(runtime, *accessibility_, evo::theme());
        sound_.flush(runtime);
        application_.frame_rate_setting.apply(runtime.pacer());
        theme_ = runtime.theme();
        const auto name_draft = name_draft_ ? std::optional<std::string_view>{*name_draft_} : std::nullopt;
        evo::render(
            runtime, application_, guide_.view(), look_, settings_, menu_, census_state_,
            guide_.shown_input(), name_draft, guide_.explaining(),
            [this, &runtime](const kinetra::Camera2D &camera) {
                if (!end_card_.screen())
                    settings_.draw(runtime);
                if (const auto &pressing = long_press_.pressing();
                    pressing && pressing->share >= hold_ring_from && !guide_.explaining() &&
                    !from_caption(pressing->touch) && on_meadow(pressing->at, camera))
                    draw_hold_ring(runtime, pressing->at, pressing->share);
                ui_frame(guide_.shown_input(), camera, 0, &runtime);
            },
            &controls_, rule_grips_.chosen(), documentary_.caption());
    }
    bool close_on_escape() const override { return !name_draft_; }
    kinetra::SessionRequest request() const override {
        return leave_ ? kinetra::SessionRequest::menu : settings_.request();
    }
    std::string title() override { return "Evo"; }
    std::string status() override { return application_.status(); }
    std::vector<kinetra::DebugRowLabel> debug_rows() override {
        return kinetra::debug_row_labels(application_.debug_entries());
    }
    Application &application() override { return application_; }
    bool explaining() const override { return guide_.explaining(); }
    const ui::ExplainRegistry &explained() const override { return guide_.explained(); }
    const ui::CardCatalog &cards() const override { return guide_.cards(); }
    const std::optional<ui::ExplainCard> &shown_card() const override { return guide_.shown(); }
    const ui::EndScreen *end_screen() const override { return end_card_.screen(); }
    kinetra::Device device() const override { return guide_.device(); }
};
}

std::unique_ptr<Session> create_session(std::uint32_t seed, std::vector<Founder> founders,
                                        const WorldSettings &settings,
                                        const std::shared_ptr<kinetra_lab::GuideMemory> &guide,
                                        std::optional<Founder> hunter) {
    return std::make_unique<EvoSession>(seed, std::move(founders), settings, guide, std::move(hunter));
}

std::unique_ptr<Session> create_session(World world, const std::shared_ptr<kinetra_lab::GuideMemory> &guide,
                                        std::optional<Founder> hunter) {
    return std::make_unique<EvoSession>(std::move(world), guide, std::move(hunter));
}

}
