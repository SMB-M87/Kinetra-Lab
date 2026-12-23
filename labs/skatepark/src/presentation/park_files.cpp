#include "skatepark/presentation/park_files.h"

#include <string>
#include <utility>

namespace skatepark {
namespace {

using State = kinetra_lab::TakenIn::State;

kinetra_lab::FileWanted park_wanted() {
    return {"Open a Skatepark park",
            {{"Skatepark parks", {"json"}, "application/json"}, {"Every file"}},
            park_file_limit};
}

}

ParkFiles::ParkFiles(std::shared_ptr<kinetra_lab::PageFiles> page)
    : page_(std::move(page)), picker_(park_wanted(), page_) {
}

void ParkFiles::hear(const kinetra::Input &input) {
    auto taken = picker_.take(input);
    if (taken.state != State::waiting && taken.state != State::cancelled)
        brought_.push_back(std::move(taken));
    if (input.dropped.size() == 1)
        brought_.push_back(picker_.take_dropped(input.dropped.front()));
    else if (!input.dropped.empty())
        brought_.push_back({State::failed, "several at once", {}, "Drop one park at a time."});
}

kinetra_lab::TakenIn ParkFiles::take() {
    auto first = std::move(brought_.front());
    brought_.pop_front();
    return first;
}

kinetra_lab::HandedOut ParkFiles::hand_out(const KeptPark &kept) const {
    const auto written = write_park(kept);
    if (!written.message.empty())
        return {written.message + '.', true};
    const auto name = handed_out_name(kept.name);
    return kinetra_lab::hand_out({name, written.text, "application/json"},
                                 kinetra_lab::downloads_place(page_.get()));
}

}
