#pragma once

#include "evo/application.h"
#include "kinetra_lab/file_picker.h"
#include "kinetra_lab/storage.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/input.h>
#include <kinetra/view/ui/layout.h>

#include <memory>
#include <string>
#include <string_view>

namespace evo {

inline constexpr std::string_view let_one_in_label = "LET ONE IN";
inline constexpr double file_note_seconds = 10, file_note_least_seconds = 0.5;

bool takes_creatures(const Application &application);

class CreatureFiles {
  public:
    explicit CreatureFiles(std::shared_ptr<kinetra_lab::PageFiles> page = nullptr);

    void keep(const Application &application);
    void ask();
    bool take(const kinetra::Input &input, Application &application);
    void advance(double elapsed, bool pressed);
    void render(kinetra::Runtime &runtime) { picker_.render(runtime); }
    void frame(kinetra::ui::Frame &frame, kinetra::ui::Rect room) const;
    const std::string &note() const { return note_; }

  private:
    void tell(std::string_view title, std::string note);
    bool read(const kinetra_lab::TakenIn &taken, Application &application);

    std::shared_ptr<kinetra_lab::PageFiles> page_;
    kinetra_lab::FilePicker picker_;
    bool asked_{}, earlier_refusal_{};
    std::string title_, note_;
    double shown_{};
};

}
