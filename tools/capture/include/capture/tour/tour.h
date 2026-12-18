#pragma once
// The tour: the launcher and its sessions played by a scripted user, written as video
// frames with a visible pointer, click rings, keycaps and captions.
#include "capture/stage.h"
#include "capture/tour/canvas.h"
#include "capture/tour/narration.h"
#include "capture/tour/pointer_path.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/launcher.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra_lab/session.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace demo {
class Application;
}
namespace evo {
class Application;
class World;
struct Creature;
} // namespace evo

namespace capture {
/// Receives every frame of the tour, in order.
using FrameSink = std::function<void(const Canvas &)>;

/// Size and rate of the tour video.
inline constexpr int tour_width = 1920, tour_height = 1080, tour_frames_per_second = 60;

/// A scripted user in front of the bundled launcher.
///
/// The tour owns the launcher's session host and menu and drives them as
/// kinetra::run_launcher does, one frame of 1/60 s at a time, with the input a person would
/// give: a pointer that travels (PointerPath), buttons and keys that go down and up again.
/// After every frame it reads the picture back, draws the pointer, click rings, the keys
/// that are down and the caption on it, and hands it to the sink.
///
/// Besides the picture it keeps the video's chapters and the lines a voice speaks, each with
/// the frame it starts at (Narration): chapter() and say() record them, and transcript() returns
/// them for the description and the voice track.
///
/// Positions are logical window pixels. Every verb returns when it is done and has emitted
/// the frames it took. Not copyable; borrows the Runtime, which must outlive the tour and
/// have the size of the video without display scaling, and switches on its frame read-back.
class Tour {
  public:
    /// `seed` seeds the pointer's bends and the pauses between actions.
    Tour(kinetra::Runtime &runtime, FrameSink sink, std::uint32_t seed = capture_seed);
    Tour(const Tour &) = delete;
    Tour &operator=(const Tour &) = delete;

    // Time.

    /// Plays one frame with the keys and buttons that are down.
    void frame();
    /// Plays `seconds` of frames.
    void wait(double seconds);
    /// Plays a pause as a person leaves between two actions: between `shortest` and
    /// `longest` seconds, drawn from the tour's random source.
    void pause(double shortest = 0.25, double longest = 0.5);
    /// Plays `seconds` of frames and calls `before(frame)` ahead of each, counted from 0, so
    /// a script can steer by what it reads from the session: set_held(), aim_at(), press_mouse().
    void play(double seconds, const std::function<void(int frame)> &before);
    /// Fades the picture in from black, or out to black, over `seconds` of frames.
    void fade_in(double seconds);
    void fade_out(double seconds);

    // Pointer.

    kinetra::Vec2 pointer() const { return pointer_; }
    /// Moves the pointer to `point` along a planned path.
    void move_to(kinetra::Vec2 point);
    /// Moves the pointer a part of the way to `point` for the coming frame: the fraction a
    /// hand that tracks a moving target covers in one frame. For play().
    void aim_at(kinetra::Vec2 point);
    /// Presses or releases the left button for the coming frames. For play().
    void press_mouse(bool down);
    /// Presses the left button where the pointer is, holds it a moment and releases it.
    void click();
    /// The same with the right button.
    void right_click();
    /// Moves to `point`, rests a moment and clicks.
    void click_at(kinetra::Vec2 point);
    /// Follows the point `target()` returns, which may move, until the pointer is on it, and
    /// clicks. After `longest` seconds it finishes with one planned move to where the target
    /// then is.
    void click_on(const std::function<kinetra::Vec2()> &target, double longest = 3);
    /// Turns the wheel `notches` notches (negative toward the user), one every few frames.
    void scroll(int notches);

    // Keys.

    /// Presses `keys` together, holds them for `seconds` and releases them.
    void hold(std::initializer_list<kinetra::Key> keys, double seconds);
    /// A short press of `keys` together.
    void tap(std::initializer_list<kinetra::Key> keys) { hold(keys, 0.14); }
    /// Replaces the set of keys that are down for the coming frames. For play().
    void set_held(std::initializer_list<kinetra::Key> keys);

    // What the viewer reads.

    /// Shows `text` at the bottom of the picture until the next caption; empty hides it.
    void caption(std::string text);
    /// Shows `text` large in the middle of the picture for `seconds`, while frames go on.
    void title(std::string text, double seconds);
    /// Shows `text` below the caption for `seconds`, while frames go on: a term with its
    /// meaning, the first time the voice uses it.
    void term(std::string text, double seconds = 7);
    /// Dims the picture and shows `heading` over it until end_slide(): a page of text for what
    /// no application can show. slide_line() adds a line below the ones before it.
    void slide(std::string heading);
    void slide_line(std::string text);
    void end_slide();

    // What the viewer hears, and how the video is divided.

    /// Starts a chapter: lets the voice finish, records the chapter at this frame and shows
    /// `title` on a card across the picture for a few seconds, while frames go on. A chapter
    /// for programmers is marked on the card and beside the chapter's name, which stays in a
    /// corner. Throws as Narration::begin_chapter() does.
    void chapter(std::string title, std::string summary, Audience audience = Audience::everyone);
    /// Keeps `pixels` at the right edge free of the chapter's name in the corner, for a
    /// session that draws there itself; zero puts the name back in the corner.
    void keep_corner_free(float pixels) { corner_inset_ = pixels; }
    /// The voice speaks `text`: lets it finish the line before, records this one at the frame
    /// reached, and returns, so what follows plays while the voice speaks. Throws as
    /// Narration::speak() does.
    void say(std::string text);
    /// Plays frames until the voice has finished its line.
    void listen();
    /// Whether the voice is still speaking its line at the frame reached.
    bool speaking() const { return frames_ < narration_.voice_free(); }
    /// Frames played so far.
    long frames() const { return frames_; }
    /// The chapters and spoken lines of the tour that was played. Throws as Narration::finish()
    /// does when they do not make a chapter list.
    Transcript transcript() const { return narration_.finish(frames_); }
    /// The same of a tour played in part or cut short, which need not make a chapter list.
    Transcript partial_transcript() const { return narration_.partial(frames_); }

    // The launcher and its sessions.

    /// Whether the launcher menu shows instead of a session.
    bool in_menu() const { return host_.session() == nullptr; }
    /// The launcher menu, for a script that checks which page and row it shows.
    const kinetra::LaunchMenu &menu() const { return menu_; }
    /// Whether EXIT was chosen, in the menu or in a settings panel; frames then repeat the
    /// last picture.
    bool finished() const { return finished_; }
    /// The running session. Throws std::logic_error in the menu.
    kinetra_lab::Session &session();
    kinetra::Vec2 viewport() const { return runtime_.camera.viewport; }
    const kinetra::Camera2D &camera() const { return runtime_.camera; }
    /// Current launcher layout in the launcher, or the layout of `cards` cards of i4sim's
    /// blueprint screen while i4sim runs.
    kinetra::MenuLayout menu_layout(std::size_t cards) const;
    /// Clicks the card in slot `slot` of the kinetra::LaunchMenu page that shows, of a list of
    /// `cards` cards: the launcher's own list, a configuration page, or i4sim's blueprint screen.
    void click_menu_card(std::size_t slot, std::size_t cards);
    /// Clicks the page arrow `>` (`forward`) or `<` beside the shelf of a list of `cards` cards.
    void click_menu_page(bool forward, std::size_t cards);
    /// Clicks card `card` of the launcher's page that shows, a list of `cards` cards of which a
    /// page holds kinetra::MenuLayout::page_size: first `>` or `<` until the card's page shows,
    /// as a person does. Throws std::logic_error outside the launcher's menu.
    void click_listed_card(std::size_t card, std::size_t cards);
    /// Clicks `button` in the top bar of the menu page that shows, of a list of `cards` cards:
    /// the launcher's own page, or, while i4sim runs, its blueprint screen, whose LAUNCHER shows
    /// on every page. Throws std::runtime_error when the page does not show the button, or when
    /// a session runs that is not on i4sim's blueprint screen.
    void click_menu_button(kinetra::FooterButton button, std::size_t cards);

    // The debug menu of the running session.

    /// Shows or hides the debug menu with Shift+Ctrl.
    void toggle_debug_menu();
    /// Clicks the label of the row `label`, found through kinetra_lab::Session::debug_rows().
    /// Throws std::runtime_error as kinetra_lab::debug_row_point() does: no such row, or one below the
    /// window.
    void click_row(std::string_view label);
    /// Clicks the `[+]` button of the row `label` `times` times, or with `up` false its `[-]`;
    /// throws as click_row() does.
    void step_row(std::string_view label, bool up, int times = 1);

    // The settings panel of the running session.

    /// Opens the settings panel with Ctrl. `sim_lines` and `debug_lines` are the numbers of
    /// help lines of the session's SIM CONTROLS and DEBUG CONTROLS sections, which decide
    /// where the rows and buttons below an open section are; `actions` is the number of action
    /// rows the lab adds after MY DATA's (Dotio's RESET HUD, dotio::settings_action_rows), which
    /// move every row of the centered panel.
    void open_settings(std::size_t sim_lines, std::size_t debug_lines, std::size_t actions = 0);
    /// Clicks the row labelled `label` of the open settings panel
    /// (kinetra_lab::settings_row). Throws std::runtime_error when no settings row has it.
    void click_setting(std::string_view label);
    /// Clicks the action button of the open panel whose center is at panel x `x`:
    /// SettingsOverlay::leave_x (SCENARIOS, DIFFICULTY or BLUEPRINTS), resume_x or exit_x. The
    /// panel is closed afterwards.
    void click_settings_action(float x);

  private:
    /// Clicks `target` of the menu that shows, card `card` of its list or no card: from the
    /// window's edge when a card's overlay other than `card`'s covers it.
    void click_menu_point(kinetra::Vec2 target, std::optional<std::size_t> card);
    /// A ring that spreads from a click.
    struct Ring {
        kinetra::Vec2 center;
        double age{};
        kinetra::Color color;
    };
    /// A settings panel with the rows of the session's, which takes the same clicks and so
    /// lays its rows out as the session's panel does; the tour asks it where they are.
    struct PanelMirror;

    static constexpr std::size_t key_count = static_cast<std::size_t>(kinetra::Key::count);

    void step(const kinetra::Input &input);
    /// What is down now, read from a copy of the device, so no event is consumed.
    kinetra::Input state() const;
    void read_frame();
    void draw_overlays();
    void press_button(bool right);

    /// A line of a slide with how far it has faded in, 0 to 1.
    struct SlideLine {
        std::string text;
        double strength{};
    };

    void draw_slide();
    void draw_chapter_card();

    kinetra::Runtime &runtime_;
    FrameSink sink_;
    kinetra::SessionHost host_;
    kinetra::LaunchMenu menu_;
    std::mt19937 random_;
    bool finished_{};
    long frames_{};
    Narration narration_{tour_frames_per_second};

    /// The keyboard, the buttons and the wheel; every frame's Input comes from it.
    kinetra::SyntheticInput input_;
    kinetra::Vec2 pointer_;

    /// The picture as it was read back, and the frame with the overlays on it.
    Canvas scene_, canvas_;
    std::string caption_, shown_caption_, title_, term_;
    double caption_strength_{}, title_remaining_{}, title_strength_{}, term_remaining_{}, term_strength_{};
    /// The running chapter's name for the corner, and its card while that shows.
    std::string chapter_title_;
    bool chapter_for_programmers_{};
    float corner_inset_{};
    double card_remaining_{}, card_strength_{};
    /// The slide over the dimmed picture, while one shows or fades.
    bool slide_shown_{};
    double slide_strength_{};
    std::string slide_heading_;
    std::vector<SlideLine> slide_lines_;
    /// How bright each key's cap is: 1 while it is down, fading after its release.
    std::array<float, key_count> key_glow_{};
    /// The wheel's cap, and which way it last turned.
    float wheel_glow_{};
    bool wheel_up_{};
    std::vector<Ring> rings_;
    float brightness_{1};
    std::shared_ptr<PanelMirror> panel_;
};

/// The Demo application of the tour's running session. Throws std::bad_cast when another
/// application runs, and std::logic_error in the launcher menu.
const demo::Application &demo_application(Tour &tour);
/// Screen position of the awake Demo agent nearest to screen point `near`, or `near` itself
/// when no agent is awake. Same requirements as demo_application().
kinetra::Vec2 nearest_demo_agent(Tour &tour, kinetra::Vec2 near);

/// The parts of the tour in the order they play, by name. Each starts on the launcher's menu
/// and returns to it, so any selection of them plays on its own.
std::span<const std::string_view> tour_parts();

/// The Evo application of the tour's running session. Throws std::bad_cast when another
/// application runs, and std::logic_error in the launcher menu.
const evo::Application &evo_application(Tour &tour);

/// The id of the creature of `world` that `rank` puts highest among those that are still alive
/// `seconds` from now, or nothing when `rank` returns nothing for every one of them. `rank` sees
/// the creatures as they are now. The future is that of a copy of the world run on by its own
/// ticks (WorldSettings::tick_seconds), which is what `world` itself does when nothing but time
/// reaches it: selecting a creature and moving the camera change no enclosed habitat. It does
/// not hold for the open world, where the camera reveals terrain. Throws std::invalid_argument
/// for negative `seconds`.
std::optional<std::uint32_t>
lasting_evo_creature(const evo::World &world, float seconds,
                     const std::function<std::optional<float>(const evo::Creature &)> &rank);

/// Throws std::invalid_argument naming the first of `names` that tour_parts() does not hold.
void require_tour_parts(std::span<const std::string> names);

/// Plays the tour: through the launcher, Demo, Dotio, i4sim and Evo, and how the project is
/// made. With `parts` it plays only those, in the tour's order, for a trial of one part. A click
/// that no longer finds what the script expects ends it with an exception from Tour or the
/// session casts. Throws std::invalid_argument for a name tour_parts() does not hold. The start
/// of Evo sends its founders to school, which takes seconds and no frame.
void play_tour(Tour &tour, std::span<const std::string> parts = {});
} // namespace capture
