#pragma once

// The shared guide of every Lab session (labs/README.md, "Shared Lab code"): the `?` button and
// explain mode of Kinetra's UI kit, run in the kit's frame order. The kit is Kinetra's; what is
// Lab's here is where the button sits, which input the world gets under it, and what the
// launcher remembers across a run's sessions.

#include "kinetra_lab/input.h"
#include "kinetra_lab/saved_settings.h"
#include "kinetra_lab/storage.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/sound.h>
#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/accessibility.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/input.h>
#include <kinetra/view/ui/explain.h>
#include <kinetra/view/ui/layout.h>

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kinetra_lab {

class RunSettings;

/// What the guide remembers across the sessions of one launcher run, kept by the launcher per
/// application and handed to each of its sessions: the run's CALM MODE, SOUND and store. A
/// memory of a run a person started also keeps CALM MODE and SOUND between runs (`settings`,
/// kinetra_lab/saved_settings.h).
struct GuideMemory {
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
    /// Whether the sessions of this memory are silent (SoundCues): a launcher preview's, which
    /// plays in the menu's card overlay and must not sound or change the run's audio.
    bool silent{};
    /// MY DATA's rows of the settings panel (SMB-M87/Kinetra-Lab#937): EXPORT and IMPORT on the web
    /// page, DATA FOLDER on the desktop. The launcher fills it for the memory of every lab of a run a
    /// person started; empty (the default) for a memory of a test, a capture or a preview, whose
    /// panels have no MY DATA. Called each time a session builds its settings panel.
    std::function<std::vector<kinetra::ActionRow>()> data_rows{};
};

/// The run's saved settings (kinetra_lab/saved_settings.h): CALM MODE and SOUND, one value of
/// each that every lab of the run shares. Reads the settings file of the run's store once, at
/// construction, and writes it again when one of them changed, which the guide of every lab
/// checks after each frame (Guide::frame calls keep()). Two runs over one store (a `kinetra`
/// window and a `kinetra_dotio` beside it, two tabs of the web page) each write their own: the
/// last writer's CALM MODE and SOUND hold.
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
        kept_ = loaded.settings;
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
    /// How often keep() wrote the file; a write the store refused does not count. For tests.
    int writes() const { return writes_; }

    /// Writes the settings file when CALM MODE or SOUND differ from what it holds, counting only
    /// the settings in which(); returns whether it wrote. A file of a newer build, or a store
    /// without room, is left as it is, and the change counts as kept, so a refused write is not
    /// tried again every frame.
    bool keep() {
        const bool changed = (which_.has(SavedSetting::calm_mode) && accessibility_->calm != kept_.calm) ||
                             (which_.has(SavedSetting::sound) &&
                              (sound_->on != kept_.sound_on || sound_->volume != kept_.volume));
        if (!changed)
            return false;
        kept_.calm = accessibility_->calm;
        kept_.sound_on = sound_->on;
        kept_.volume = sound_->volume;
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
/// sound and store, and writes CALM MODE and SOUND back (GuideMemory::settings). `settings`
/// must not be null.
inline std::shared_ptr<GuideMemory> lab_memory(const std::shared_ptr<RunSettings> &settings,
                                               std::string lab) {
    auto memory = std::make_shared<GuideMemory>();
    memory->accessibility = settings->accessibility();
    memory->sound = settings->sound();
    memory->store = settings->store();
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

/// MY DATA's rows of the settings panel in `memory` (GuideMemory::data_rows); none without a
/// memory or without rows. A session passes them to settings_rows() (kinetra_lab/settings.h).
inline std::vector<kinetra::ActionRow> data_rows_of(const std::shared_ptr<GuideMemory> &memory) {
    return memory && memory->data_rows ? memory->data_rows() : std::vector<kinetra::ActionRow>{};
}

/// Whether `memory` silences its sessions (GuideMemory::silent); false without a memory.
inline bool silent_of(const std::shared_ptr<GuideMemory> &memory) {
    return memory && memory->silent;
}

/// The memory of a launcher preview (kinetra::ApplicationRegistration::preview) of a lab whose
/// run memory is `run`: the run's CALM MODE, a copy of its SOUND that the preview cannot change,
/// a MemoryStore of its own, so the preview reads none of the run's data and writes nothing to
/// it, no saved settings, so it writes no settings file, and silent. A null `run` reads as a
/// fresh memory.
inline std::shared_ptr<GuideMemory> preview_memory(const std::shared_ptr<GuideMemory> &run) {
    auto memory = std::make_shared<GuideMemory>();
    if (run) {
        memory->accessibility = run->accessibility;
        memory->sound = std::make_shared<kinetra::SoundSettings>(*run->sound);
    }
    memory->silent = true;
    return memory;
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

/// `input` without its presses and button holds: for the world under the `?` button, which
/// takes the press there. The wheel still zooms.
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

    /// `catalog` holds the application's cards; `help_card` is the card id of the `?` button;
    /// `memory` is the launcher's, or a fresh one when null.
    Guide(kinetra::ui::CardCatalog catalog, std::shared_ptr<GuideMemory> memory, std::string help_card)
        : catalog_(std::move(catalog)), memory_(memory ? std::move(memory) : std::make_shared<GuideMemory>()),
          help_card_(std::move(help_card)) {}
    Guide(const Guide &) = delete;
    Guide &operator=(const Guide &) = delete;

    /// The `?` button: in the toolbar's help cell, right of SETTINGS and left of DEBUG
    /// (kinetra::SettingsOverlay::help_button_right), in the toolbar's own size.
    static constexpr kinetra::ui::Rect help_rect() {
        using Overlay = kinetra::SettingsOverlay;
        const float side = Overlay::toolbar_height - 2 * Overlay::toolbar_inset;
        return {{Overlay::settings_button_right + Overlay::toolbar_inset, Overlay::toolbar_inset},
                {side, side}};
    }

    /// `pointer` for everything under the guide. A press on `?` while not `panel` (the open
    /// settings panel hides it, as frame() does) is the guide's: the rest gets the input without
    /// it. A finger that went down on `?` is the guide's too: the rest gets the input without
    /// it, so its tap reaches no Actions::point. The wheel always passes.
    kinetra::Input world_input(const kinetra::Input &pointer, bool panel = false) const {
        if (panel)
            return pointer;
        kinetra::Input input = pointer;
        std::erase_if(input.fingers,
                      [](const kinetra::Finger &finger) { return help_rect().contains(finger.start); });
        return help_rect().contains(pointer.mouse) ? without_presses(input) : input;
    }

    /// One frame of the kit over `input`: lets `screen` register what the session shows, then
    /// the `?` button (not while `panel`, the settings panel, is open: it hides with the rest of
    /// the toolbar) and explain mode, in the kit's order. Draws with `runtime`, or nothing
    /// without one. Last, the memory's run settings keep what changed (RunSettings::keep): a
    /// toggle of CALM MODE or SOUND.
    ///
    /// `live`, when given, gives the card of a world object with what it holds now, such as a
    /// creature's energy: called with the top-most entry under the pointer and its index, while
    /// explain mode is on, it returns that card or nothing. Its id is a card of the catalog,
    /// which it replaces for this frame only.
    void frame(const kinetra::Input &input, const kinetra::Camera2D &camera, double elapsed,
               kinetra::Runtime *runtime, bool panel, const std::function<void(kinetra::ui::Frame &)> &screen,
               const LiveCard &live = {}) {
        if (runtime)
            theme_ = runtime->theme();
        actions_ = actions(input, actions_);
        kinetra::ui::Frame frame(input, theme_, kinetra::DebugMenu::scale(camera.viewport), state_, runtime);
        screen(frame);
        if (!panel)
            kinetra::ui::help_button(frame, help_rect(), explain_, help_card_);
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
            memory_->settings->keep();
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
    /// Whether explain mode is on.
    bool explaining() const { return explain_.on; }
    /// The device the user acted with last, as of the latest frame(): a key, typed text, a
    /// click, the wheel or a pointer move (kinetra::Actions::device).
    kinetra::Device device() const { return actions_.device; }

  private:
    kinetra::ui::CardCatalog catalog_;
    std::optional<kinetra::ui::ExplainCard> shown_;
    std::shared_ptr<GuideMemory> memory_;
    std::string help_card_;
    // The actions of the latest frame(), kept for the next one so a pointer move counts as an
    // event (device()). render()'s frame() over shown_input() sees the same pointer, so it adds
    // no move.
    Actions actions_{};
    // A Frame holds a reference to its theme, so the theme lives here: the runtime's theme
    // (Runtime::theme()) as of the last frame with a runtime, so a frame without one lays out
    // as the drawn ones did.
    kinetra::ui::Theme theme_{kinetra::ui::default_theme()};
    kinetra::ui::FrameState state_;
    kinetra::ui::ExplainModeState explain_;
    kinetra::Input shown_input_;
    kinetra::ui::ExplainRegistry explained_;
};

} // namespace kinetra_lab
