#include "reversi/presentation/session.h"
#include "../cards.h"
#include "reversi/presentation/effects.h"
#include "reversi/presentation/end_screen.h"
#include "reversi/presentation/game_files.h"
#include "reversi/presentation/games_screen.h"
#include "reversi/presentation/ladder_file.h"
#include "reversi/presentation/layout.h"
#include "reversi/presentation/screen.h"
#include "reversi/presentation/sound.h"
#include "reversi/presentation/theme.h"

#include "kinetra_lab/settings.h"
#include "kinetra_lab/sound.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/end_screen.h>
#include <kinetra/view/accessibility.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/input.h>
#include <kinetra/view/ui/explain.h>
#include <kinetra/view/ui/theme.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace reversi {
namespace {
namespace ui = kinetra::ui;

std::vector<kinetra::SettingsRow> settings_rows(kinetra::Accessibility &accessibility,
                                                kinetra::SoundSettings &sound,
                                                const std::vector<kinetra::ActionRow> &data) {
    std::vector<kinetra::SettingsRow> rows{kinetra::calm_mode_row(accessibility), kinetra::sound_row(sound),
                                           kinetra::volume_row(sound)};
    rows.insert(rows.end(), data.begin(), data.end());
    rows.emplace_back(kinetra::HelpSection{"CONTROLS",
                                           {"CLICK OR TAP  PLACE A DISC", "H  HINT", "V  LOOK INSIDE",
                                            "U  TAKE BACK", "R  NEW GAME", "G  YOUR GAMES",
                                            "M  COSTLIEST MOVE, IN YOUR GAMES", "CTRL  SETTINGS"}});
    return kinetra_lab::with_cards(std::move(rows), "reversi");
}

class ReversiSession final : public Session {
    Table table_;
    Effects effects_;
    Insight insight_;
    std::optional<ui::EndScreen> end_screen_;
    ui::EndScreenState end_state_;
    std::optional<Replay> end_replay_;
    std::shared_ptr<kinetra::Accessibility> accessibility_;
    kinetra_lab::DataRows my_data_;
    kinetra_lab::SoundCues sound_;
    kinetra_lab::GifToolbar gif_;
    kinetra::SettingsOverlay settings_{settings_panel()};
    kinetra_lab::Guide guide_;
    std::shared_ptr<kinetra_lab::Store> store_;
    Ladder ladder_;
    std::vector<OpponentResult> unsaved_;
    History history_;
    std::optional<GamesScreen> games_;
    bool end_kept_{};
    std::uint64_t frames_{};
    std::uint64_t touches_before_game_{}, touches_before_turn_{};
    double moved_lock_{};
    std::string ended_game_;

    kinetra::SettingsOverlay settings_panel() {
        return gif_.on(
            kinetra::SettingsOverlay(settings_rows(*accessibility_, sound_.settings(), my_data_.rows()),
                                     nullptr, {"OPPONENTS", kinetra::SessionRequest::configurations}));
    }

    Layout shown_layout(const kinetra::Camera2D &camera) const {
        return layout_for(camera.viewport, insight_.view() != View::closed);
    }

    struct Press {
        ScreenPress screen;
        bool play_again{};
        bool open_games{};
        GamesScreen::Press games{};
    };

    static ui::Rect games_button(kinetra::Vec2 viewport) {
        constexpr float width = 86, inset = kinetra::SettingsOverlay::toolbar_inset;
        return {{viewport.x - inset - width, inset},
                {width, kinetra::SettingsOverlay::toolbar_height - 2 * inset}};
    }

    static bool games_button_frame(ui::Frame &frame, kinetra::Vec2 viewport) {
        const ui::Rect drawn = games_button(viewport);
        const auto actions = kinetra::ui_actions(frame.input());
        const ui::Rect reach =
            ui::touch_target(drawn, ui::touch_minimum(actions.device, frame.input().density));
        const bool over = reach.contains(actions.point.position);
        frame.explain(drawn, games_card);
        if (kinetra::Runtime *runtime = frame.runtime())
            ui::draw_text_button(*runtime, frame.theme(), drawn, games_label, 1, over);
        return over && actions.point.started;
    }

    void end_frame(ui::Frame &frame, ui::Rect window, Press &press) {
        end_screen_->row = games_button_row(frame);
        const EndExtras places = end_extras(frame, window, *end_screen_);
        const auto before = end_state_;
        const auto toolbar =
            kinetra::SettingsOverlay::toolbar_targets(gif_.button(), kinetra::DebugButton::hidden);
        press.play_again = ui::end_screen(frame, window, *end_screen_, end_state_, toolbar);
        press.open_games = end_extras_frame(frame, places, *end_replay_, table_.match().settings(), before);
        press.play_again = press.play_again && !press.open_games;
    }

    Press ui_frame(const kinetra::Input &input, const kinetra::Camera2D &camera, double elapsed, bool live,
                   bool pointed, kinetra::Runtime *runtime) {
        Press press;
        guide_.frame(input, camera, elapsed, runtime, settings_.visible(), [&](ui::Frame &frame) {
            const ui::Rect window{{}, camera.viewport};
            const auto actions = kinetra::ui_actions(input);
            const bool on_button = settings_.pointer_taken() ||
                                   kinetra_lab::Guide::on_help(actions.point.position, actions.device,
                                                               input.density, guide_.gif_button());
            if (games_) {
                if (on_button)
                    frame.cover(window);
                press.games =
                    games_->frame(frame, games_layout(camera.viewport), ladder_, live && !runtime, pointed);
            } else {
                if (end_screen_)
                    frame.cover(window);
                press.screen = play_screen(frame, shown_layout(camera), table_, effects_, ladder_, insight_,
                                           live && !end_screen_);
                if (!end_screen_ && !settings_.visible())
                    press.open_games = games_button_frame(frame, camera.viewport);
            }
            if (end_screen_ && !games_) {
                const ui::Rect toolbar{{}, {camera.viewport.x, kinetra::SettingsOverlay::toolbar_height}};
                frame.cover(on_button ? window : toolbar);
                end_frame(frame, window, press);
            }
            frame.cover({});
            if (runtime)
                settings_.draw(*runtime);
            settings_.explain(frame, camera.viewport,
                              {.panel = "reversi.settings.panel",
                               .settings_button = "reversi.settings.settings_button",
                               .gif_button = "reversi.settings.gif_button",
                               .leave = "reversi.settings.opponents",
                               .resume = "reversi.settings.resume",
                               .exit = "reversi.settings.exit"});
        });
        return press;
    }

    Kept kept() const {
        if (!unsaved_.empty())
            return Kept::for_now;
        return history_.waiting() ? Kept::without_moves : Kept::saved;
    }

    void open_games() {
        history_.load(*store_);
        games_.emplace(history_.games(), history_.waiting(),
                       table_.match().result() ? std::string_view(ended_game_) : std::string_view());
    }

    void follow_end(double elapsed) {
        if (end_screen_) {
            end_state_.advance(elapsed);
        } else if (effects_.end_shown(table_)) {
            const Match &match = table_.match();
            end_screen_ = end_screen_of(match, ladder_.tally(match.settings().opponent), kept());
            end_replay_.emplace(match);
            end_state_.reset();
        }
    }

    static bool lifts_from_before(std::uint64_t touches, const kinetra::Input &input) {
        return std::ranges::any_of(input.fingers, [touches](const kinetra::Finger &finger) {
            return finger.ended && finger.went_down <= touches;
        });
    }

    bool follow_insight(bool playing, bool pressed, const ScreenPress &press, const kinetra::Input &input) {
        const bool turned = pressed && press.turn_view, hint = pressed && press.hint;
        if (turned || (playing && input.hit(kinetra::Key::v)))
            insight_.turn_view();
        const bool asked = (hint || (playing && input.hit(kinetra::Key::h))) && insight_.ask_hint(table_);
        insight_.advance(0, table_);
        return turned || (asked && hint);
    }

    void new_game(Side human) {
        keep_end();
        table_.new_game(human);
        end_screen_.reset();
        end_kept_ = false;
        save_color(*store_, human);
        if (log())
            log()->info("reversi.match", "new game",
                        {{"seed", table_.match().settings().seed}, {"color", std::string(side_key(human))}});
    }

    bool take_back() {
        if (!table_.take_back())
            return false;
        if (log())
            log()->info("reversi.match", "taken back",
                        {{"moves", table_.match().moves().size()}, {"count", table_.match().take_backs()}});
        return true;
    }

    void keep_end() {
        const auto result = table_.match().result();
        if (!result || end_kept_)
            return;
        end_kept_ = true;
        const Opponent opponent = table_.match().settings().opponent;
        unsaved_.push_back({opponent, *result});
        if (const auto kept = keep_results(*store_, unsaved_)) {
            ladder_ = *kept;
            unsaved_.clear();
        } else {
            ladder_.record(opponent, *result);
        }
        SavedGame ended = saved_game(table_.match(), std::chrono::system_clock::now());
        ended_game_ = ended.entry;
        history_.keep(*store_, std::move(ended));
        log_end();
    }

    void log_end() const {
        if (!log())
            return;
        const Position &position = table_.match().position();
        log()->info("reversi.match", "over",
                    {{"black", disc_count(position.of(Side::black))},
                     {"white", disc_count(position.of(Side::white))},
                     {"moves", table_.match().moves().size()},
                     {"given_up", table_.match().given_up()},
                     {"taken_back", table_.match().take_backs()}});
    }

  public:
    ReversiSession(MatchSettings settings, const std::shared_ptr<kinetra_lab::GuideMemory> &guide)
        : table_(settings), effects_(table_), accessibility_(kinetra_lab::accessibility_of(guide)),
          my_data_(guide), sound_(kinetra_lab::sound_of(guide), kinetra_lab::silent_of(guide)),
          gif_(kinetra_lab::gif_press_of(guide)),
          guide_(ui::CardCatalog{reversi_cards()}, guide, "reversi.hud.help"),
          store_(kinetra_lab::store_of(guide)), ladder_(load_ladder(*store_).ladder) {
        save_color(*store_, settings.human);
    }
    ReversiSession(const ReversiSession &) = delete;
    ReversiSession &operator=(const ReversiSession &) = delete;

    void advance(double elapsed, const kinetra::Input &pointer, kinetra::Camera2D &camera) override {
        const bool unseen = frames_ == 0;
        log_time(frames_++);
        const Layout shown = shown_layout(camera);
        const kinetra::Input panels = guide_.world_input(pointer, settings_.visible());
        if (my_data_.renewed(settings_, panels))
            settings_ = settings_panel();
        const bool modal = settings_.update(panels, camera);
        gif_.follow(settings_);
        const kinetra::Input input = gif_.left_for_game(settings_, panels);
        const Stage before = table_.stage();
        const bool live = !modal && !guide_.explaining();
        const double played = live && !games_ ? elapsed : 0;
        const ui::Motion motion = ui::theme_for(*accessibility_, theme()).motion;
        effects_.advance(played, table_, motion);
        table_.advance(played);
        insight_.advance(played, table_);
        if (games_ && live && elapsed > 0)
            games_->look_back();
        keep_end();
        const bool moving = moved_lock_ > 0;
        moved_lock_ = std::max(0.0, moved_lock_ - (live ? elapsed : 0));
        if (unseen || !live || moving)
            touches_before_game_ = touches_before_turn_ = pointer.touch_events;
        else if (table_.stage() != before)
            touches_before_turn_ = pointer.touch_events;
        effects_.follow(table_);
        follow_end(played);
        const bool fresh = !moving && !lifts_from_before(touches_before_game_, pointer);
        const Press press = ui_frame(pointer, camera, elapsed, live, fresh, nullptr);
        guide_.remember_shown(pointer);
        effects_.point_at(press.screen.pointed);
        const bool awake = live && !guide_.explaining() && !settings_.pointer_taken();
        const bool playing = awake && !games_;
        const bool pressed = playing && fresh;
        const bool again = pressed && (press.screen.new_game || press.play_again);
        const bool swapped = pressed && press.screen.swap_color;
        const bool gave_up = pressed && press.screen.give_up && table_.give_up();
        const bool took_back = pressed && press.screen.take_back;
        const bool opened = pressed && press.open_games;
        if (games_ && awake && press.games.leave) {
            games_.reset();
            if (press.games.pressed)
                moved_lock_ = ui::EndScreenState{}.lock;
            touches_before_game_ = touches_before_turn_ = pointer.touch_events;
        } else if (opened || (playing && input.hit(kinetra::Key::g))) {
            keep_end();
            open_games();
            if (opened)
                moved_lock_ = ui::EndScreenState{}.lock;
            touches_before_game_ = touches_before_turn_ = pointer.touch_events;
        } else if (again || swapped || (playing && input.hit(kinetra::Key::r))) {
            const Side human = table_.match().settings().human;
            new_game(swapped ? opponent(human) : human);
            touches_before_game_ = touches_before_turn_ = pointer.touch_events;
        } else if ((took_back || (playing && input.hit(kinetra::Key::u))) && take_back()) {
            if (took_back)
                moved_lock_ = ui::EndScreenState{}.lock;
            touches_before_game_ = touches_before_turn_ = pointer.touch_events;
        } else if (gave_up) {
            touches_before_game_ = touches_before_turn_ = pointer.touch_events;
        } else if (playing && !moving && press.screen.square && before == Stage::choosing &&
                   !lifts_from_before(touches_before_turn_, pointer) && table_.place(*press.screen.square)) {
            touches_before_turn_ = pointer.touch_events;
        }
        keep_end();
        const bool looked =
            follow_insight(playing && !end_screen_, pressed && !end_screen_, press.screen, input);
        const Layout now = shown_layout(camera);
        if (now != shown)
            touches_before_game_ = touches_before_turn_ = pointer.touch_events;
        if (now.board != shown.board)
            moved_lock_ = ui::EndScreenState{}.lock;
        effects_.follow(table_);
        effects_.throw_sparks(table_, shown_layout(camera), camera, motion);
        play_moments(effects_.moments(), sound_);
        sound_.click_if(
            again || swapped || gave_up || took_back || opened || press.games.pressed || looked ||
            (kinetra_lab::pointer_pressed(pointer) && (modal || !kinetra_lab::pointer_pressed(input))));
    }

    std::span<const kinetra_lab::SoundCues::Cue> sounds() const override { return sound_.pending(); }

    void render(kinetra::Runtime &runtime) override {
        kinetra_lab::apply_accessibility(runtime, *accessibility_, theme());
        sound_.flush(runtime);
        runtime.begin();
        ui_frame(guide_.shown_input(), runtime.camera, 0, !settings_.visible() && !guide_.explaining(), false,
                 &runtime);
        runtime.end();
    }

    kinetra::SessionRequest request() const override { return settings_.request(); }
    std::string title() override { return "Reversi"; }
    std::string status() override {
        const Position &position = table_.match().position();
        return "Black " + std::to_string(disc_count(position.of(Side::black))) + " | White " +
               std::to_string(disc_count(position.of(Side::white))) + " | " + status_line(table_);
    }
    const Table &table() const override { return table_; }
    const Ladder &ladder() const override { return ladder_; }
    const Effects &effects() const override { return effects_; }
    const Insight &insight() const override { return insight_; }
    const ui::EndScreen *end_screen() const override { return end_screen_ ? &*end_screen_ : nullptr; }
    const GamesScreen *games() const override { return games_ ? &*games_ : nullptr; }
    bool explaining() const override { return guide_.explaining(); }
    const ui::ExplainRegistry &explained() const override { return guide_.explained(); }
    const ui::CardCatalog &cards() const override { return guide_.cards(); }
    kinetra::Device device() const override { return guide_.device(); }
};
}

std::unique_ptr<Session> create_session(MatchSettings settings,
                                        const std::shared_ptr<kinetra_lab::GuideMemory> &guide) {
    return std::make_unique<ReversiSession>(settings, guide);
}
}
