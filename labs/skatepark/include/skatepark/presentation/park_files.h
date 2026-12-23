#pragma once

#include "kinetra_lab/file_picker.h"
#include "kinetra_lab/storage.h"
#include "skatepark/park_file.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/view/input.h>

#include <deque>
#include <memory>

namespace skatepark {

class ParkFiles {
  public:
    explicit ParkFiles(std::shared_ptr<kinetra_lab::PageFiles> page);

    void hear(const kinetra::Input &input);
    [[nodiscard]] bool brought() const { return !brought_.empty(); }
    [[nodiscard]] kinetra_lab::TakenIn take();
    void let_go() { brought_.clear(); }

    [[nodiscard]] bool can_ask() const { return picker_.can_ask(); }
    void ask() { picker_.ask(); }
    void render(kinetra::Runtime &runtime) { picker_.render(runtime); }

    [[nodiscard]] kinetra_lab::HandedOut hand_out(const KeptPark &kept) const;

  private:
    std::shared_ptr<kinetra_lab::PageFiles> page_;
    kinetra_lab::FilePicker picker_;
    std::deque<kinetra_lab::TakenIn> brought_;
};

}
