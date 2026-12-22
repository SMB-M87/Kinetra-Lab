#include "reversi/presentation/session.h"
#include "../cards.h"
#include "reversi/presentation/ladder_file.h"
#include "reversi/presentation/layout.h"
#include "reversi/presentation/screen.h"
#include "reversi/presentation/theme.h"

#include "kinetra_lab/settings.h"
#include "kinetra_lab/sound.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/accessibility.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/input.h>
#include <kinetra/view/ui/explain.h>

#include <cstdint>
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
    rows.emplace_back(
        kinetra::HelpSection{"CONTROLS", {"CLICK OR TAP  PLACE A DISC", "R  NEW GAME", "CTRL  SETTINGS"}});
    return kinetra_lab::with_cards(std::move(rows), "reversi");
}

class ReversiSession final : public Session {
    Table table_;
    std::shared_ptr<kinetra::Accessibility> accessibility_;
    kinetra_lab::DataRows my_data_;
    kinetra_lab::SoundCues sound_;
    kinetra::SettingsOverlay settings_{settings_panel()};
    kinetra_lab::Guide guide_;
    std::shared_ptr<kinetra_lab::Store> store_;
    Ladder ladder_;
    bool end_kept_{};
    std::uint64_t frames_{};

    kinetra::SettingsOverlay settings_panel() {
        return kinetra::SettingsOverlay(settings_rows(*accessibility_, sound_.settings(), my_data_.rows()),
                                        nullptr, {"OPPONENTS", kinetra::SessionRequest::configurations});
    }

    ScreenPress ui_frame(const kinetra::Input &input, const kinetra::Camera2D &camera, double elapsed,
                         bool live, kinetra::Runtime *runtime) {
        ScreenPress press;
        guide_.frame(input, camera, elapsed, runtime, settings_.visible(), [&](ui::Frame &frame) {
            press = play_screen(frame, layout_for(camera.viewport), table_, ladder_, live);
            if (runtime)
                settings_.draw(*runtime);
            settings_.explain(frame, camera.viewport,
                              {.panel = "reversi.settings.panel",
                               .settings_button = "reversi.settings.settings_button",
                               .leave = "reversi.settings.opponents",
                               .resume = "reversi.settings.resume",
                               .exit = "reversi.settings.exit"});
        });
        return press;
    }

    void new_game(Side human) {
        table_.new_game(human);
        end_kept_ = false;
        save_color(*store_, human);
        if (log())
            log()->info("reversi.match", "new game",
                        {{"seed", table_.match().settings().seed}, {"color", std::string(side_key(human))}});
    }

    void keep_end() {
        const auto result = table_.match().result();
        if (!result || end_kept_)
            return;
        end_kept_ = true;
        const Opponent opponent = table_.match().settings().opponent;
        if (const auto kept = keep_result(*store_, opponent, *result))
            ladder_ = *kept;
        else
            ladder_.record(opponent, *result);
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
                     {"given_up", table_.match().given_up()}});
    }

  public:
    ReversiSession(MatchSettings settings, const std::shared_ptr<kinetra_lab::GuideMemory> &guide)
        : table_(settings), accessibility_(kinetra_lab::accessibility_of(guide)), my_data_(guide),
          sound_(kinetra_lab::sound_of(guide), kinetra_lab::silent_of(guide)),
          guide_(ui::CardCatalog{reversi_cards()}, guide, "reversi.hud.help"),
          store_(kinetra_lab::store_of(guide)), ladder_(load_ladder(*store_).ladder) {
        save_color(*store_, settings.human);
    }
    ReversiSession(const ReversiSession &) = delete;
    ReversiSession &operator=(const ReversiSession &) = delete;

    void advance(double elapsed, const kinetra::Input &pointer, kinetra::Camera2D &camera) override {
        log_time(frames_++);
        const kinetra::Input input = guide_.world_input(pointer, settings_.visible());
        if (my_data_.renewed(settings_, input))
            settings_ = settings_panel();
        const bool modal = settings_.update(input, camera);
        const Stage before = table_.stage();
        const bool live = !modal && !guide_.explaining();
        if (live)
            table_.advance(elapsed);
        keep_end();
        const ScreenPress press = ui_frame(pointer, camera, elapsed, live, nullptr);
        guide_.remember_shown(pointer);
        const bool playing = live && !guide_.explaining();
        bool taken = false;
        if (playing && (press.new_game || input.hit(kinetra::Key::r))) {
            new_game(table_.match().settings().human);
            taken = press.new_game;
        } else if (playing && press.swap_color) {
            new_game(opponent(table_.match().settings().human));
            taken = true;
        } else if (playing && press.give_up) {
            taken = table_.give_up();
        } else if (playing && press.square && before == Stage::choosing) {
            taken = table_.place(*press.square);
        }
        keep_end();
        sound_.click_if(taken || (kinetra_lab::pointer_pressed(pointer) &&
                                  (modal || !kinetra_lab::pointer_pressed(input))));
    }

    std::span<const kinetra_lab::SoundCues::Cue> sounds() const override { return sound_.pending(); }

    void render(kinetra::Runtime &runtime) override {
        kinetra_lab::apply_accessibility(runtime, *accessibility_, theme());
        sound_.flush(runtime);
        runtime.begin();
        ui_frame(guide_.shown_input(), runtime.camera, 0, !settings_.visible() && !guide_.explaining(),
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
