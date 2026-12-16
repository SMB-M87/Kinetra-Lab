#pragma once

// The shared guide of every Lab session (labs/README.md, "Shared Lab code"): the `?` button,
// the hint strip, the tour and explain mode of Kinetra's UI kit, run in the kit's frame order.
// The kit is Kinetra's; what is Lab's here is where the button and the strip sit, which input
// the world gets under them, and what the launcher remembers across a run's sessions.

#include "kinetra_lab/input.h"
#include "kinetra_lab/saved_settings.h"
#include "kinetra_lab/storage.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/sound.h>
#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/hints.h>
#include <kinetra/runtime/ui/tour.h>
#include <kinetra/view/accessibility.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/input.h>
#include <kinetra/view/ui/explain.h>
#include <kinetra/view/ui/layout.h>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kinetra_lab {

class RunSettings;

/// What the guide remembers across the sessions of one launcher run, kept by the launcher per
/// application and handed to each of its sessions: a skipped tour or a gone hint stays gone in
/// every scene of that application. A memory of a run a person started also keeps them between
/// runs, with CALM MODE and SOUND (`settings`, kinetra_lab/saved_settings.h).
struct GuideMemory {
    /// Whether the tour still starts by itself where the application asks for it: until it has
    /// started once, or ended (Skip or DONE) after `?` started it.
    bool tour_due{true};
    /// The hints that went this run: done, dismissed, or skipped with the tour.
    kinetra::ui::HintState hints{};
    /// The run's accessibility settings (CALM MODE in every settings panel). The launcher puts
    /// one value in the memory of every lab, so a setting holds in each lab of the run; a
    /// memory made alone has one of its own. Never null.
    std::shared_ptr<kinetra::Accessibility> accessibility{std::make_shared<kinetra::Accessibility>()};
    /// The run's sound settings (SOUND in every settings panel; labs/README.md, "Sound"), shared
    /// like `accessibility`: the launcher puts one value in the memory of every lab. Never null.
    std::shared_ptr<kinetra::SoundSettings> sound{std::make_shared<kinetra::SoundSettings>()};
    /// What the run keeps between runs (kinetra_lab/storage.h). A run a person started puts the
    /// one store of its data folder here (run_store); captures, benchmarks and tests keep this
    /// MemoryStore, so a person's saved data never changes them. Never null.
    std::shared_ptr<Store> store{std::make_shared<MemoryStore>()};
    /// The run's saved settings, which the guide hands this memory to after every frame
    /// (RunSettings::keep), or null for a memory whose settings last only the run (a test).
    std::shared_ptr<RunSettings> settings{};
    /// The lab this memory is for, by its name in the settings file (`demo`, `dotio`, `i4sim`,
    /// `evo`); empty without `settings`.
    std::string lab{};
};

/// The run's saved settings (kinetra_lab/saved_settings.h): CALM MODE and SOUND, one value of
/// each that every lab of the run shares, and each lab's tour and hints. Reads the settings
/// file of the run's store once, at construction, and writes it again when one of them changed,
/// which the guide of every lab checks after each frame (Guide::frame calls keep()).
///
/// Two runs over one store (a `kinetra` window and a `kinetra_dotio` beside it, two tabs of the
/// web page) keep each other's tours and hints: progress only moves forward, so a write merges
/// the guides in the file into its own (kinetra_lab::merged). CALM MODE and SOUND are the last
/// writer's.
class RunSettings {
  public:
    /// The settings in `which` (saved_settings) of `store`'s settings file, or Kinetra's
    /// defaults (calm mode off, sound on at volume 0.3) where it has none; a MemoryStore of its
    /// own when `store` is null. Only the settings in `which` are read and written.
    explicit RunSettings(std::shared_ptr<Store> store, SavedSet which = saved_settings)
        : store_(store ? std::move(store) : std::make_shared<MemoryStore>()), which_(which) {
        const kinetra::SoundSettings sound;
        const Settings defaults{
            .calm = kinetra::Accessibility{}.calm, .sound_on = sound.on, .volume = sound.volume};
        auto loaded = load_settings(*store_, defaults, which_);
        kept_ = std::move(loaded.settings);
        status_ = loaded.status;
        accessibility_->calm = kept_.calm;
        *sound_ = kinetra::SoundSettings{.on = kept_.sound_on, .volume = kept_.volume};
    }

    /// The run's one accessibility value (CALM MODE).
    const std::shared_ptr<kinetra::Accessibility> &accessibility() const { return accessibility_; }
    /// The run's one sound value (SOUND).
    const std::shared_ptr<kinetra::SoundSettings> &sound() const { return sound_; }
    /// The run's store.
    const std::shared_ptr<Store> &store() const { return store_; }
    /// The settings this run reads and writes.
    SavedSet which() const { return which_; }
    /// What reading the settings file found.
    Document::Read status() const { return status_; }
    /// What `lab`'s guide kept as of the last read or write: its defaults when the file has
    /// none for it.
    const GuideSettings &guide(std::string_view lab) const {
        static const GuideSettings none;
        const auto found = kept_.guides.find(lab);
        return found == kept_.guides.end() ? none : found->second;
    }
    /// How often keep() wrote the file; a write the store refused does not count. For tests.
    int writes() const { return writes_; }

    /// Writes the settings file when CALM MODE or SOUND differ from what it holds, or `memory`'s
    /// lab has progress it lacks (a tour seen, a hint gone), counting only the settings in
    /// which(); returns whether it wrote. A file of a newer build, or a store without room, is
    /// left as it is, and the change counts as kept, so a refused write is not tried again
    /// every frame.
    bool keep(const GuideMemory &memory) {
        // Compared in place every frame, so an unchanged frame allocates nothing.
        const GuideSettings &was = guide(memory.lab);
        const auto new_hint = [&was](const std::string &id) {
            return std::find(was.hints_gone.begin(), was.hints_gone.end(), id) == was.hints_gone.end();
        };
        const bool changed = (which_.has(SavedSetting::calm_mode) && accessibility_->calm != kept_.calm) ||
                             (which_.has(SavedSetting::sound) &&
                              (sound_->on != kept_.sound_on || sound_->volume != kept_.volume)) ||
                             (which_.has(SavedSetting::tour_seen) && !memory.tour_due && was.tour_due) ||
                             (which_.has(SavedSetting::hints_gone) &&
                              std::any_of(memory.hints.gone.begin(), memory.hints.gone.end(), new_hint));
        if (!changed)
            return false;
        Settings next = kept_;
        next.calm = accessibility_->calm;
        next.sound_on = sound_->on;
        next.volume = sound_->volume;
        next.guides[memory.lab] =
            merged(next.guides[memory.lab],
                   GuideSettings{.tour_due = memory.tour_due, .hints_gone = memory.hints.gone});
        // Another run over the same store may have saved progress since this one read it.
        const auto on_disk = load_settings(*store_, next, which_);
        for (const auto &[lab, guide] : on_disk.settings.guides)
            next.guides[lab] = merged(next.guides[lab], guide);
        kept_ = std::move(next);
        if (!save_settings(*store_, kept_, which_))
            return false;
        ++writes_;
        return true;
    }

  private:
    std::shared_ptr<Store> store_;
    SavedSet which_;
    std::shared_ptr<kinetra::Accessibility> accessibility_{std::make_shared<kinetra::Accessibility>()};
    std::shared_ptr<kinetra::SoundSettings> sound_{std::make_shared<kinetra::SoundSettings>()};
    Settings kept_{};
    Document::Read status_{Document::Read::fresh};
    int writes_{};
};

/// A helper memory for `lab` in the run of `settings`: it shares the run's accessibility,
/// sound and store, starts with what the settings file kept of `lab`'s tour and hints, and
/// writes them back (GuideMemory::settings). `settings` must not be null.
inline std::shared_ptr<GuideMemory> lab_memory(const std::shared_ptr<RunSettings> &settings,
                                               std::string lab) {
    auto memory = std::make_shared<GuideMemory>();
    memory->accessibility = settings->accessibility();
    memory->sound = settings->sound();
    memory->store = settings->store();
    const GuideSettings &kept = settings->guide(lab);
    memory->tour_due = !settings->which().has(SavedSetting::tour_seen) || kept.tour_due;
    if (settings->which().has(SavedSetting::hints_gone))
        memory->hints.gone = kept.hints_gone;
    memory->settings = settings;
    memory->lab = std::move(lab);
    return memory;
}

/// The accessibility settings in `memory`, or a value of its own for a session started
/// without a memory (a test). A session keeps the pointer: its CALM MODE row borrows the flag.
inline std::shared_ptr<kinetra::Accessibility> accessibility_of(const std::shared_ptr<GuideMemory> &memory) {
    return memory ? memory->accessibility : std::make_shared<kinetra::Accessibility>();
}

/// The sound settings in `memory`, or a default value of its own (sound on, volume 0.3) for a
/// session started without a memory. A session keeps the pointer: its SOUND row borrows the flag.
inline std::shared_ptr<kinetra::SoundSettings> sound_of(const std::shared_ptr<GuideMemory> &memory) {
    return memory ? memory->sound : std::make_shared<kinetra::SoundSettings>();
}

/// The store in `memory`, or a MemoryStore of its own for a session started without a memory
/// (a test), which keeps nothing past the session.
inline std::shared_ptr<Store> store_of(const std::shared_ptr<GuideMemory> &memory) {
    return memory ? memory->store : std::make_shared<MemoryStore>();
}

/// The one memory a lab started alone shares across its starts: lab_memory() for `lab` in
/// the run's settings read from `store` (a MemoryStore of its own when `store` is null).
inline std::shared_ptr<GuideMemory> guide_memory(std::shared_ptr<Store> store, std::string lab) {
    return lab_memory(std::make_shared<RunSettings>(std::move(store)), std::move(lab));
}

/// `input` without its presses and button holds: for the world under the `?` button and the
/// hint strip, which take the press there. The wheel still zooms.
inline kinetra::Input without_presses(kinetra::Input input) {
    input.clicked = input.mouse_down = input.right_clicked = input.right_mouse_down = false;
    return input;
}

/// The UI kit's helpers for one Lab session.
///
/// The session keeps one and calls frame() twice per frame: from advance() without a runtime,
/// over the window's input, where the presses act; and from render() with the runtime, over
/// shown_input(), where it draws without acting again. Tests and the capture tool call advance()
/// several times per render(), so a press handled only in render() would be lost or counted
/// twice. Everything the session shows is registered with the frame that frame() hands to its
/// `screen` callback, in drawing order, so explain mode finds the top-most element.
class Guide {
  public:
    /// The card of a registry's entry, given its index and the entry, with live values, or
    /// nothing (frame()).
    using LiveCard = std::function<std::optional<kinetra::ui::ExplainCard>(
        std::size_t index, const kinetra::ui::ExplainEntry &entry)>;

    /// `catalog` holds the application's cards; `help_card` and `hints_card` are the card ids of
    /// the `?` button and the hint strip; `memory` is the launcher's, or a fresh one when null.
    Guide(kinetra::ui::CardCatalog catalog, std::shared_ptr<GuideMemory> memory, std::string help_card,
          std::string hints_card)
        : catalog_(std::move(catalog)), memory_(memory ? std::move(memory) : std::make_shared<GuideMemory>()),
          help_card_(std::move(help_card)), hints_card_(std::move(hints_card)) {}
    Guide(const Guide &) = delete;
    Guide &operator=(const Guide &) = delete;

    /// The `?` button: right of the toolbar's time controls (whether they show or not), in the
    /// toolbar's own size.
    static constexpr kinetra::ui::Rect help_rect() {
        using Overlay = kinetra::SettingsOverlay;
        const float side = Overlay::toolbar_height - 2 * Overlay::toolbar_inset;
        return {{Overlay::time_controls_right + Overlay::toolbar_inset, Overlay::toolbar_inset},
                {side, side}};
    }
    /// How far the hint strip's bottom stays above the window's bottom by default, in logical
    /// pixels: clear of one statistics line.
    static constexpr float default_hint_lift = 34;
    /// The hint strip: at the bottom left, its bottom `lift` pixels above the window's bottom,
    /// just above the statistics, scaled as the debug menu.
    static kinetra::ui::Rect hint_rect(kinetra::Vec2 viewport, float lift = default_hint_lift) {
        const float scale = kinetra::DebugMenu::scale(viewport);
        const kinetra::Vec2 size = kinetra::Vec2{300, 22} * scale;
        return {{8, viewport.y - lift - size.y}, size};
    }
    /// Lifts the hint strip to `lift` pixels above the window's bottom, for a session whose
    /// statistics take more than one line.
    void set_hint_lift(float lift) { hint_lift_ = lift; }

    /// The tour's steps and the hints, in the order they show. Their callbacks may borrow the
    /// session, which outlives its guide's use of them.
    void set_steps(std::vector<kinetra::ui::TourStep> steps) {
        for (auto &step : steps)
            step.on_enter = [this, enter = std::move(step.on_enter)] {
                take_back();
                if (enter)
                    enter();
            };
        steps_ = std::move(steps);
    }
    /// Records how to take back a change that a step's on_enter makes to the view, such as a
    /// debug layer it switches on. The guide takes the changes back, latest first, before it
    /// enters the next step and when the tour ends, so a step's changes last only while that
    /// step shows (#935).
    void keep_undo(std::function<void()> undo) { undo_.push_back(std::move(undo)); }
    void set_hints(std::vector<kinetra::ui::Hint> hints) { hints_ = std::move(hints); }
    /// Starts the tour when `here` and it is still due this run; it is then no longer due.
    void start_tour_if_due(bool here) {
        tour_.running = here && memory_->tour_due;
        if (tour_.running)
            memory_->tour_due = false;
    }

    /// `pointer` for everything under the guide. A press on `?` while not `panel` (the open
    /// settings panel hides it, as frame() does), or on the current hint while not `modal` (an
    /// open settings panel hides the strip), is the guide's: the rest gets the
    /// input without it, because the strip can lie over the debug menu's lowest rows, which a
    /// press there must not reach unseen. Otherwise the tour's card of last frame keeps its
    /// presses (ui::beside_tour). A finger that went down on any of the three is the guide's
    /// too: the rest gets the input without it, so its tap reaches no Actions::point. The
    /// wheel always passes.
    kinetra::Input world_input(const kinetra::Input &pointer, kinetra::Vec2 viewport, bool modal,
                               bool panel = false) const {
        const bool hint = !modal && kinetra::ui::current_hint(hints_, memory_->hints);
        const bool help = !panel;
        const auto guide_holds = [&](kinetra::Vec2 at) {
            return (help && help_rect().contains(at)) ||
                   (hint && hint_rect(viewport, hint_lift_).contains(at)) ||
                   (tour_.running && tour_.card.contains(at));
        };
        kinetra::Input input = pointer;
        std::erase_if(input.fingers,
                      [&](const kinetra::Finger &finger) { return guide_holds(finger.start); });
        const bool guided = (help && help_rect().contains(pointer.mouse)) ||
                            (hint && hint_rect(viewport, hint_lift_).contains(pointer.mouse));
        return guided ? without_presses(input) : kinetra::ui::beside_tour(tour_, input);
    }

    /// One frame of the kit over `input`: covers last frame's tour card, lets `screen` register
    /// what the session shows, then the `?` button (not while `panel`, the settings panel, is
    /// open: it hides with the rest of the toolbar), the hints (not while `modal`), the tour and
    /// explain mode, in the kit's order. Draws with `runtime`, or nothing without one. A tour
    /// that ends, by Skip or DONE, no longer starts by itself this run; Skip ends the whole
    /// helper, so the hints go with it. Last, the memory's run settings keep what changed
    /// (RunSettings::keep): a toggle of CALM MODE or SOUND, a tour seen, a hint gone.
    ///
    /// `live`, when given, gives the card of a world object with what it holds now, such as a
    /// creature's energy: called with the top-most entry under the pointer and its index, while
    /// explain mode is on, it returns that card or nothing. Its id is a card of the catalog,
    /// which it replaces for this frame only.
    void frame(const kinetra::Input &input, const kinetra::Camera2D &camera, double elapsed,
               kinetra::Runtime *runtime, bool modal, bool panel,
               const std::function<void(kinetra::ui::Frame &)> &screen, const LiveCard &live = {}) {
        if (runtime)
            theme_ = runtime->theme();
        actions_ = actions(input, actions_);
        kinetra::ui::Frame frame(input, theme_, kinetra::DebugMenu::scale(camera.viewport), state_, runtime);
        frame.cover(tour_.card);
        const bool touring = tour_.running;
        screen(frame);
        if (!panel)
            kinetra::ui::help_button(frame, help_rect(), explain_, tour_, help_card_);
        if (!modal)
            kinetra::ui::hints(frame, hint_rect(camera.viewport, hint_lift_), hints_, memory_->hints,
                               kinetra::ui::hint_device(actions_.device), hints_card_);
        const auto action = kinetra::ui::tour(frame, steps_, tour_, catalog_, camera);
        if (touring && !tour_.running)
            take_back();
        if (action == kinetra::ui::TourAction::skip || action == kinetra::ui::TourAction::finish)
            memory_->tour_due = false;
        if (action == kinetra::ui::TourAction::skip)
            for (const auto &hint : hints_)
                if (!kinetra::ui::hint_gone(memory_->hints, hint.id))
                    memory_->hints.gone.push_back(hint.id);
        const kinetra::ui::CardCatalog *catalog = &catalog_;
        kinetra::ui::CardCatalog with_live;
        if (explain_.on && live) {
            const auto &entries = frame.explained().entries();
            // The kit's own point, a finger's where one touches (ui::explain_mode does the same).
            const auto pointer = kinetra::ui_actions(input).point.position;
            if (const auto *hit = kinetra::ui::explained_at(frame.explained(), pointer, camera))
                if (auto card = live(static_cast<std::size_t>(hit - entries.data()), *hit)) {
                    std::vector<kinetra::ui::ExplainCard> cards{std::move(*card)};
                    cards.insert(cards.end(), catalog_.cards().begin(), catalog_.cards().end());
                    with_live = kinetra::ui::CardCatalog{std::move(cards)};
                    catalog = &with_live;
                }
        }
        const auto shown = kinetra::ui::explain_mode(frame, explain_, *catalog, camera, elapsed);
        shown_ = shown.card ? std::optional{*shown.card} : std::nullopt;
        explained_ = frame.explained();
        if (memory_->settings)
            memory_->settings->keep(*memory_);
    }

    /// Remembers `pointer` without its presses, its buttons still held, for render()'s frame().
    void remember_shown(const kinetra::Input &pointer) {
        shown_input_ = without_presses(pointer);
        shown_input_.mouse_down = pointer.mouse_down;
        shown_input_.right_mouse_down = pointer.right_mouse_down;
    }
    const kinetra::Input &shown_input() const { return shown_input_; }

    /// What the last frame registered, and the cards it is checked against (ui::unexplained).
    const kinetra::ui::ExplainRegistry &explained() const { return explained_; }
    const kinetra::ui::CardCatalog &cards() const { return catalog_; }
    /// The card explain mode showed in the last frame, with its live values; nothing when it
    /// showed none.
    const std::optional<kinetra::ui::ExplainCard> &shown() const { return shown_; }
    /// Whether explain mode is on, for a hint's `done`.
    bool explaining() const { return explain_.on; }
    /// The device the user acted with last, as of the latest frame(): a key, typed text, a
    /// click, the wheel or a pointer move (kinetra::Actions::device).
    kinetra::Device device() const { return actions_.device; }
    /// Whether the tour shows a step.
    bool touring() const { return tour_.running; }

  private:
    /// Takes back the shown step's view changes, latest first.
    void take_back() {
        while (!undo_.empty()) {
            const auto undo = std::move(undo_.back());
            undo_.pop_back();
            undo();
        }
    }

    kinetra::ui::CardCatalog catalog_;
    std::optional<kinetra::ui::ExplainCard> shown_;
    std::shared_ptr<GuideMemory> memory_;
    std::string help_card_, hints_card_;
    float hint_lift_{default_hint_lift};
    // The actions of the latest frame(), kept for the next one so a pointer move counts as an
    // event: their device chooses the hint's words (ui::hint_device()). render()'s frame() over
    // shown_input() sees the same pointer, so it adds no move.
    Actions actions_{};
    // A Frame holds a reference to its theme, so the theme lives here: the runtime's theme
    // (Runtime::theme()) as of the last frame with a runtime, so a frame without one lays out
    // as the drawn ones did.
    kinetra::ui::Theme theme_{kinetra::ui::default_theme()};
    kinetra::ui::FrameState state_;
    kinetra::ui::ExplainModeState explain_;
    kinetra::ui::TourState tour_;
    std::vector<kinetra::ui::TourStep> steps_;
    // How to take back the shown step's view changes, in the order they were made (keep_undo()).
    std::vector<std::function<void()>> undo_;
    std::vector<kinetra::ui::Hint> hints_;
    kinetra::Input shown_input_;
    kinetra::ui::ExplainRegistry explained_;
};

} // namespace kinetra_lab
