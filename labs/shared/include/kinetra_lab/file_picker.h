#pragma once

#include "kinetra_lab/storage.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/file_dialog.h>
#include <kinetra/view/input.h>

#include <cstddef>
#include <memory>
#include <string>
#include <utility>

namespace kinetra_lab {

[[nodiscard]] inline TakenIn take_in(const kinetra::FileAnswer &answer, std::size_t limit) {
    switch (answer.outcome) {
    case kinetra::FileOutcome::chosen:
        return take_in(utf8_path(answer.path), limit);
    case kinetra::FileOutcome::cancelled:
        return {TakenIn::State::cancelled};
    case kinetra::FileOutcome::failed:
        break;
    }
    return {TakenIn::State::failed, {}, {}, "The file dialog failed: drop the file on the window instead."};
}

class FilePicker {
  public:
    FilePicker(FileWanted wanted, std::shared_ptr<PageFiles> page)
        : wanted_(std::move(wanted)), page_(std::move(page)) {}

    [[nodiscard]] bool can_ask() const { return page_ || dialog_; }
    [[nodiscard]] bool dialog() const { return dialog_; }

    void ask() {
        asked_ = can_ask();
        if (page_)
            page_->choose(wanted_);
    }

    void render(kinetra::Runtime &runtime) {
        if (page_)
            return;
        dialog_ = runtime.can_open_file();
        if (!std::exchange(asked_, false) || !dialog_)
            return;
        kinetra::FileRequest request{wanted_.title};
        for (const auto &kind : wanted_.kinds)
            request.filters.push_back({kind.name, kind.extensions});
        runtime.open_file(request);
    }

    [[nodiscard]] TakenIn take(const kinetra::Input &input) {
        if (!page_)
            return input.file ? take_in(*input.file, wanted_.limit) : TakenIn{};
        if (!asked_)
            return {};
        auto taken = page_->chosen();
        asked_ = taken.state == TakenIn::State::waiting;
        return taken;
    }

    [[nodiscard]] TakenIn take_dropped(const std::string &path) const {
        return take_in(utf8_path(path), wanted_.limit);
    }

  private:
    FileWanted wanted_;
    std::shared_ptr<PageFiles> page_;
    bool dialog_{};
    bool asked_{};
};

}
