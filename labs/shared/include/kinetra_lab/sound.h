#pragma once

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

inline bool pointer_pressed(const kinetra::Input &input) {
    return kinetra::ui_actions(input).point.started;
}

class SoundCues {
  public:
    static constexpr std::size_t capacity = kinetra::SoundMixer::max_voices;

    struct Cue {
        kinetra::SoundEffect effect{};
        float gain{1.0f};
    };

    explicit SoundCues(std::shared_ptr<kinetra::SoundSettings> settings, bool silent = false)
        : settings_(std::move(settings)), silent_(silent) {}

    kinetra::SoundSettings &settings() { return *settings_; }

    void play(const kinetra::SoundEffect &effect, float gain = 1.0f) {
        if (count_ == capacity) {
            for (std::size_t i = 1; i < capacity; ++i)
                cues_[i - 1] = cues_[i];
            --count_;
        }
        cues_[count_++] = Cue{effect, gain};
    }

    void click_if(bool taken) {
        if (taken && settings_->ui)
            play(kinetra::sounds::ui::click());
    }

    std::span<const Cue> pending() const { return {cues_.data(), count_}; }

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

}
