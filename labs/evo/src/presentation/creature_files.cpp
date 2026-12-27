#include "evo/presentation/creature_files.h"

#include "evo/destination.h"
#include "evo/newcomer.h"

#include <kinetra/runtime/ui/widgets.h>

#include <algorithm>
#include <utility>

namespace evo {
namespace ui = kinetra::ui;

namespace {
constexpr std::string_view note_card = "evo.file.note", not_let_in = "NOT LET IN";
constexpr float widest = 380, clearance = 8;

kinetra_lab::FileWanted creature_wanted() {
    return {"Let a creature into the open world",
            {{"Evo creatures", {"txt", "evo"}, "text/plain"}, {"Every file"}},
            newcomer_text_limit};
}
}

bool takes_creatures(const Application &application) {
    return application.world().settings().habitat == Habitat::open;
}

CreatureFiles::CreatureFiles(std::shared_ptr<kinetra_lab::PageFiles> page)
    : page_(std::move(page)), picker_(creature_wanted(), page_) {
}

void CreatureFiles::keep(const Application &application) {
    const auto kept = kept_creature(application);
    if (!kept)
        return;
    auto handed = kinetra_lab::hand_out({kept->file_name, kept->text, "text/plain"},
                                        kinetra_lab::downloads_place(page_.get()));
    tell(handed.refused ? "NOT KEPT" : "KEPT", std::move(handed.note));
}

void CreatureFiles::ask() {
    if (!picker_.can_ask()) {
        tell(let_one_in_label, "Drop the creature's file on this window.");
        return;
    }
    asked_ = true;
    picker_.ask();
}

bool CreatureFiles::take(const kinetra::Input &input, Application &application) {
    earlier_refusal_ = title_ == not_let_in;
    bool walked = false;
    if (asked_) {
        const auto taken = picker_.take(input);
        asked_ = taken.state == kinetra_lab::TakenIn::State::waiting;
        walked = read(taken, application);
    }
    for (const auto &path : input.dropped)
        walked = read(picker_.take_dropped(path), application) || walked;
    return walked;
}

void CreatureFiles::advance(double elapsed, bool pressed) {
    if (note_.empty())
        return;
    shown_ += elapsed;
    if (shown_ >= file_note_seconds || (pressed && shown_ >= file_note_least_seconds))
        note_.clear();
}

void CreatureFiles::frame(ui::Frame &frame, ui::Rect room) const {
    if (note_.empty())
        return;
    const float width = std::min(widest * frame.scale(), room.size.x - 2 * clearance);
    const float height = ui::card_height(frame, width, title_, note_);
    ui::card(frame, {{room.center().x - width / 2, room.top() + clearance}, {width, height}}, title_, note_,
             note_card);
}

void CreatureFiles::tell(std::string_view title, std::string note) {
    title_ = title;
    note_ = std::move(note);
    shown_ = 0;
    earlier_refusal_ = false;
}

bool CreatureFiles::read(const kinetra_lab::TakenIn &taken, Application &application) {
    using State = kinetra_lab::TakenIn::State;
    if (taken.state == State::waiting || taken.state == State::cancelled)
        return false;
    auto refused = taken.state == State::chosen ? let_in(application, taken.bytes) : taken.refusal;
    if (refused.empty()) {
        if (earlier_refusal_)
            note_.clear();
        return true;
    }
    tell(not_let_in, std::move(refused));
    return false;
}

}
