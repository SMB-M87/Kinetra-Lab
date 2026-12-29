#include "evo/presentation/session.h"

#include "../cards.h"
#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/destination.h"
#include "evo/picking.h"
#include "evo/presentation/creature_files.h"
#include "evo/presentation/documentary_view.h"
#include "evo/presentation/end_screen.h"
#include "evo/presentation/hand_menu_view.h"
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
constexpr float leave_reach = 7;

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
    std::optional<HandMenu> hand_;
    bool hand_used_{};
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
        const auto bar =
            zoom_bar(application_, eye_of(camera), &controls_, theme_, hand_ ? &*hand_ : nullptr);
        return bar && bar->bounds.contains(at);
    }

    bool on_hand(kinetra::Vec2 at) const { return hand_ && on_hand_menu(*hand_, at); }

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
        return !on_lab_chrome(application_, at, camera.viewport, &controls_, theme_) && !on_hand(at) &&
               !on_chrome(at, camera) &&
               !(application_.whole_brain() &&
                 brain_panel(camera.viewport, brain_lowered(application_, camera.viewport))
                     .bounds.overlaps(point));
    }

    kinetra::Input free_of_panels(kinetra::Input input, const kinetra::Camera2D &camera) {
        if (!controls_.shown())
            return input;
        if (const auto sheet = statistics_sheet(application_, camera.viewport, &controls_, theme_))
            std::erase_if(input.fingers, [&](const kinetra::Finger &finger) {
                return sheet->bounds.contains(finger.start) && !on_hand(finger.start);
            });
        for (auto &finger : input.fingers)
            if (finger.started && on_hand(finger.start)) {
                finger.started = false;
                finger.company = 0;
            }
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
                         [&](kinetra::Vec2 at) { return on_hand(at) || on_debug_menu(at, viewport); });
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
                               name_draft_.has_value(), &live_, &controls_, documentary_.caption(),
                               hand_ ? &*hand_ : nullptr);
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

    void open_hand(const HandThing &thing, kinetra::Vec2 clicked) {
        application_.give_camera_back();
        hand_.emplace(application_, thing, clicked);
    }

    void use_hand(Commands &commands, HandTool tool, kinetra::Vec2 place) {
        auto &use = commands.hand.emplace();
        use.tool = tool;
        use.point = place;
        hand_used_ = true;
    }

    void press_hand(kinetra::Vec2 at, bool pressed, bool by_touch, bool explaining, Commands &commands) {
        const auto line = hand_menu_line(*hand_, at);
        if (!line)
            return;
        const bool shown = hand_->lit() == *line;
        if (pressed || !by_touch)
            hand_->light(*line);
        const auto place = place_of(application_, hand_->thing());
        if (pressed && *line != HandTool::move)
            hand_->lift(false);
        if (!pressed || !place || (by_touch && (!shown || explaining)))
            return;
        if (*line == HandTool::move) {
            hand_->lift(!hand_->lifted());
            return;
        }
        if (!application_.touch_refusal(*line, *place).empty())
            return;
        use_hand(commands, *line, *place);
    }

    bool on_lifted(kinetra::Vec2 at, const kinetra::Camera2D &camera, float touch_target) {
        const auto eye = eye_of(camera);
        const auto id = hand_->thing().creature;
        return on_creature(application_, look_, eye, at, id, std::max(leave_reach, touch_target / 2)) ||
               pressed_name(application_, eye, at, touch_target, &controls_) == id;
    }

    void put_down(kinetra::Vec2 at, const kinetra::Camera2D &camera, float touch_target, Commands &commands) {
        const auto eye = eye_of(camera);
        const auto id = hand_->thing().creature;
        if (on_lifted(at, camera, touch_target)) {
            hand_.reset();
            return;
        }
        hand_->light(HandTool::move);
        hand_->aim(eye.ground(at));
        if (!hand_->aim() || !application_.touch_refusal(HandTool::move, *hand_->aim(), id).empty())
            return;
        use_hand(commands, HandTool::move, *hand_->aim());
        commands.hand->creature = id;
    }

    void aim_hand(const kinetra::Camera2D &camera) {
        if (!hand_ || !hand_->lifted() || actions_.device != kinetra::Device::mouse)
            return;
        const auto at = actions_.point.position;
        const bool on_world = on_meadow(at, camera) && !on_lifted(at, camera, 0);
        hand_->aim(on_world ? std::optional{eye_of(camera).ground(at)} : std::nullopt);
        if (!on_hand(at))
            hand_->light(HandTool::move);
    }

    void click_world(const HandThing &thing, kinetra::Vec2 clicked, bool on_world, Commands &commands) {
        const auto open = hand_ ? std::optional{hand_->thing()} : std::nullopt;
        const bool of_creature = thing.target == HandTarget::creature;
        if (open && (thing.target == HandTarget::ground || thing == *open)) {
            hand_.reset();
            if (!of_creature)
                return;
        } else if (on_world) {
            open_hand(thing, clicked);
        }
        commands.choose = Choice{of_creature ? std::optional{thing.creature} : std::nullopt};
    }

    void follow_hand(const kinetra::Camera2D &camera, float density, bool hidden) {
        const bool done = std::exchange(hand_used_, false) && hand_ &&
                          (!play_tool(hand_->lit()) || application_.charges().left(hand_->lit()) == 0);
        if (hand_ && (hidden || done || application_.documentary() || application_.ended() ||
                      !place_hand_menu(application_, eye_of(camera), controls_, theme_, density,
                                       debug_menu(camera.viewport), *hand_)))
            hand_.reset();
        aim_hand(camera);
    }

    Commands play_input(const PlayActions &actions, const kinetra::Input &input,
                        const kinetra::Camera2D &camera, bool captured,
                        const std::optional<kinetra::LongPressed> &long_pressed, bool explaining) {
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
        const bool on_menu = on_hand(at);
        const bool over_brain = application_.whole_brain() && !on_menu && panel.bounds.overlaps(pointer);
        const auto map_place = map_layout(application_, theme_, camera.viewport);
        const bool map_above = !controls_.shown() && map_place && map_place->bounds.contains(at);
        if (!on_menu && !over_brain && !map_above &&
            press_cinema(application_, input, camera.viewport, &controls_, theme_)) {
            application_.set_documentary(!application_.documentary());
            return commands;
        }
        if (const auto sheet = press_statistics(application_, input, camera.viewport, &controls_, theme_);
            sheet.taken && !on_menu && !over_brain && !map_above) {
            application_.give_camera_back();
            if (sheet.toggle)
                application_.statistics = !application_.statistics;
            return commands;
        }
        if (actions.point.started && !on_menu && !over_brain && !map_above)
            if (const auto press =
                    press_lab(application_, at, ui::touch_minimum(actions.device, input.density),
                              camera.viewport, &controls_, theme_);
                press.taken) {
                application_.give_camera_back();
                press_lab_view(press, camera.viewport, commands);
                return commands;
            }
        if (!on_menu && press_overlay_legend(application_, input, eye, theme_, &controls_)) {
            application_.give_camera_back();
            return commands;
        }
        if (const auto map =
                on_menu ? MapPress{} : press_map(application_, input, camera, theme_, map_state_);
            map.taken) {
            application_.give_camera_back();
            if (map.fold)
                application_.map_folded = !application_.map_folded;
            commands.look_at = map.look_at;
            commands.next_cluster = commands.next_cluster || map.next_cluster;
            return commands;
        }
        if (const auto line =
                on_menu ? NewcomerPress{} : press_newcomers(application_, input, eye, &controls_, theme_);
            line.taken) {
            application_.give_camera_back();
            if (line.follow)
                commands.choose = Choice{line.follow};
            return commands;
        }
        if ((input.clicked || actions.point.started) && !over_brain)
            if (const auto press =
                    press_zoom_bar(application_, at, ui::touch_minimum(actions.device, input.density), eye,
                                   &controls_, theme_, hand_ ? &*hand_ : nullptr);
                press.taken) {
                application_.give_camera_back();
                commands.level = press.level;
                return commands;
            }
        const bool pressed = actions.point.started && (on_menu || !on_legend(at, camera));
        const bool told = pressed_caption(at, input) && !on_menu && !over_brain;
        if (pressed && (on_menu || over_brain || told))
            application_.give_camera_back();
        if (pressed && told)
            return commands;
        if (pressed && over_brain && panel.name_button.overlaps(pointer)) {
            name_draft_ = std::string(application_.selected_name());
            return {};
        }
        commands.zoom_steps = actions.zoom;
        const bool by_touch = actions.device == kinetra::Device::touch;
        const auto thing = [&](kinetra::Vec2 place) {
            const auto named =
                on_meadow(place, camera)
                    ? pressed_name(application_, eye, place, ui::touch_minimum(actions.device, input.density),
                                   &controls_)
                    : std::nullopt;
            return thing_at(application_, look_, eye, place, named);
        };
        const auto open_beside = [&](kinetra::Vec2 place, bool on_words) {
            if (on_words)
                application_.give_camera_back();
            else if (hand_ && hand_->lifted())
                hand_.reset();
            else
                open_hand(thing(place), eye.ground(place));
        };
        if (long_pressed && on_meadow(long_pressed->at, camera)) {
            spent_touches_.push_back(long_pressed->touch);
            if (!explaining)
                open_beside(long_pressed->at, from_caption(long_pressed->touch));
            return commands;
        }
        if (on_menu) {
            if (pressed || actions.device == kinetra::Device::mouse)
                press_hand(at, pressed, by_touch, explaining, commands);
        } else if (pressed && over_brain)
            commands.toggle_camera_lock = panel.camera_button.overlaps(pointer);
        else if (pressed && hand_ && hand_->lifted()) {
            if (on_meadow(at, camera) && !(by_touch && explaining))
                put_down(at, camera, ui::touch_minimum(actions.device, input.density), commands);
        } else if (pressed)
            click_world(thing(at), eye.ground(at), on_meadow(at, camera), commands);
        if (input.right_clicked && !over_brain && !on_menu && !on_chrome(input.mouse, camera) &&
            !on_lab_chrome(application_, input.mouse, camera.viewport, &controls_, theme_))
            open_beside(input.mouse, on_caption(input.mouse));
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
        const kinetra::Vec2 ground{camera.viewport.x,
                                   thumb_floor(application_, camera.viewport, &controls_, theme_)};
        actions_ = controls_.read(free_of_panels(played, camera), bindings(), actions_, ground, input);
        if (actions_.drag_from && !grabbing && (captured || on_chrome(*actions_.drag_from, camera)))
            actions_.drag_from.reset();
        const auto long_pressed = long_press_.update(actions_.press, elapsed);
        if (!naming && !modal)
            commands = play_input(actions_, input, camera, captured, long_pressed, guide_.explaining());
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
        follow_hand(camera, raw.density, covered || name_draft_.has_value());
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
            runtime, application_, guide_.view(), look_, settings_, menu_, census_state_, name_draft,
            [this, &runtime](const kinetra::Camera2D &camera) {
                if (!end_card_.screen())
                    settings_.draw(runtime);
                if (const auto &pressing = long_press_.pressing();
                    pressing && pressing->share >= hold_ring_from && !guide_.explaining() &&
                    !from_caption(pressing->touch) && on_meadow(pressing->at, camera))
                    draw_hold_ring(runtime, pressing->at, pressing->share);
                ui_frame(guide_.shown_input(), camera, 0, &runtime);
            },
            &controls_, rule_grips_.chosen(), documentary_.caption(), hand_ ? &*hand_ : nullptr);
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
