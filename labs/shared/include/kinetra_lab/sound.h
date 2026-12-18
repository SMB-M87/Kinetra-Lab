#pragma once

// The sound cues of one Lab session (labs/README.md, "Sound"; SMB-M87/Kinetra-Lab#828). A session
// queues an effect from advance(), where it sees its moments but has no Runtime, and hands the
// queue to Runtime::audio() from render(). Presentation code only: nothing here reads or writes
// a simulation, so a run with sound reaches the same state as one without.

#include <kinetra/runtime/audio.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/sound.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/input.h>

#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <utility>

namespace kinetra_lab {

/// Whether `input` starts a press of the pointer as the UI kit's widgets read it: a click or a
/// touch tap (kinetra::ui_actions(), Actions::point). Kinetra turns no tap into a click, so a
/// session asks this, not Input::clicked, whether the interface may have taken a press.
inline bool pointer_pressed(const kinetra::Input &input) {
    return kinetra::ui_actions(input).point.started;
}

/// The effects a session queued since its last render(), and the run's sound settings that
/// render() applies. Keeps the run's settings by pointer (GuideMemory::sound in
/// kinetra_lab/guide.h), so the SOUND row of any lab switches every lab.
class SoundCues {
  public:
    /// The most cues one frame keeps, as many as Kinetra's mixer sounds at once; a further one
    /// drops the oldest.
    static constexpr std::size_t capacity = kinetra::SoundMixer::max_voices;

    /// One queued effect and its gain (0 to 1), on top of the effect's own volume and the
    /// master volume of the settings.
    struct Cue {
        kinetra::SoundEffect effect{};
        float gain{1.0f};
    };

    /// `settings` must not be null; the session shares it with its SOUND row. A `silent` queue
    /// (a launcher preview's, GuideMemory::silent) still queues, for tests, but flush() plays
    /// nothing and leaves the runtime's audio as it is.
    explicit SoundCues(std::shared_ptr<kinetra::SoundSettings> settings, bool silent = false)
        : settings_(std::move(settings)), silent_(silent) {}

    /// The run's sound settings, which the SOUND row borrows.
    kinetra::SoundSettings &settings() { return *settings_; }

    /// Queues `effect` at `gain` for the next flush().
    void play(const kinetra::SoundEffect &effect, float gain = 1.0f) {
        if (count_ == capacity) {
            for (std::size_t i = 1; i < capacity; ++i)
                cues_[i - 1] = cues_[i];
            --count_;
        }
        cues_[count_++] = Cue{effect, gain};
    }

    /// Queues kinetra::sounds::ui::click(), the UI kit's felt click, when `taken`: for a frame
    /// where the pointer pressed (pointer_pressed()) and the lab's interface took the press (the
    /// guide, the settings toolbar or panel, the debug menu), never for a press on the world. A UI
    /// cue: it queues nothing while the settings' `ui` is off (on by default since
    /// SMB-M87/Kinetra-Lab#946).
    void click_if(bool taken) {
        if (taken && settings_->ui)
            play(kinetra::sounds::ui::click());
    }

    /// The cues queued since the last flush(), oldest first; for tests.
    std::span<const Cue> pending() const { return {cues_.data(), count_}; }

    /// Applies the settings to `runtime`'s audio when they changed since the last call (the
    /// SOUND row toggles `on` and `volume`; `ui` has no row), then plays every queued cue and
    /// empties the queue. Call once per render(), before anything that can throw is drawn. A
    /// silent queue only empties.
    void flush(kinetra::Runtime &runtime) {
        if (silent_) {
            count_ = 0;
            return;
        }
        kinetra::Audio &audio = runtime.audio();
        const kinetra::SoundSettings &now = audio.settings();
        if (now.on != settings_->on || now.volume != settings_->volume || now.ui != settings_->ui)
            audio.apply(*settings_);
        for (std::size_t i = 0; i < count_; ++i)
            audio.play(cues_[i].effect, cues_[i].gain);
        count_ = 0;
    }

  private:
    std::shared_ptr<kinetra::SoundSettings> settings_;
    bool silent_{};
    std::array<Cue, capacity> cues_{};
    std::size_t count_{};
};

} // namespace kinetra_lab
