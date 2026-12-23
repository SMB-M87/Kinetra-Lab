#include "skatepark/unsaved_park.h"

#include "kinetra_lab/scene_file.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace skatepark {
namespace {

constexpr std::size_t unsaved_file_limit = 2 * park_file_limit, longest_entry = 4096;

UnsavedFile refused(std::string message) {
    return {.file = {.kept = {}, .message = std::move(message), .problems = {}}, .entry = {}};
}

UnsavedFile read_unsaved(std::string_view text) {
    auto decoded = kinetra_lab::decode_scene(text, unsaved_format);
    if (decoded.status == kinetra_lab::Document::Read::newer)
        return refused("The park you did not save was made with a newer version of Skatepark: update "
                       "Skatepark to open it");
    if (decoded.status == kinetra_lab::Document::Read::unreadable)
        return refused("The park you did not save is damaged and cannot be opened");
    kinetra_lab::SceneFields data(&decoded.data, "/data", decoded.problems);
    auto entry = data.text("entry", longest_entry, "");
    const auto park = data.text("park", park_file_limit, "");
    if (!decoded.problems.empty())
        return refused("The park you did not save is damaged and cannot be opened");
    auto file = read_park(park);
    if (file.ridable() && file.kept.name.empty())
        return refused("The park you did not save is damaged and cannot be opened");
    return {.file = std::move(file), .entry = std::move(entry)};
}

bool too_large(const kinetra_lab::Store &store) {
    try {
        const auto entries = store.entries();
        const auto found = std::ranges::find(entries, unsaved_entry, &kinetra_lab::StoreEntry::name);
        return found != entries.end() && found->size > unsaved_file_limit;
    } catch (const std::runtime_error &) {
        return false;
    }
}

}

UnsavedPark::UnsavedPark(std::shared_ptr<kinetra_lab::Store> store, bool silent)
    : store_(std::move(store)), silent_(silent) {
    if (!store_)
        throw std::invalid_argument("The park that is not saved needs a store");
    if (silent_)
        return;
    constexpr auto large = "The park you did not save is too large to open";
    if (too_large(*store_)) {
        waiting_ = refused(large);
        return;
    }
    try {
        if (const auto text = store_->read(unsaved_entry))
            waiting_ = text->size() > unsaved_file_limit ? refused(large) : read_unsaved(*text);
    } catch (const std::runtime_error &) {
        unread_ = true;
    }
}

UnsavedFile UnsavedPark::resume() {
    if (!waiting_)
        throw std::logic_error("No park that was not saved is waiting");
    auto found = std::move(*waiting_);
    waiting_.reset();
    last_ = found.file.kept;
    last_entry_ = found.entry;
    here_ = true;
    return found;
}

void UnsavedPark::drop() {
    waiting_.reset();
    here_ = true;
    since_ = 0;
    message_.clear();
    try {
        store_->remove(unsaved_entry);
        here_ = store_->read(unsaved_entry).has_value();
        if (here_)
            message_ = "The park you did not save could not be removed";
    } catch (const std::runtime_error &error) {
        message_ = std::string("The park you did not save could not be removed: ") + error.what();
    }
    stuck_ = here_;
    if (!stuck_)
        since_ = unsaved_seconds;
}

void UnsavedPark::leave() {
    if (!silent_ && here_)
        drop();
    silent_ = true;
}

void UnsavedPark::follow(const UnsavedNow &now, double elapsed) {
    if (silent_ || waiting_)
        return;
    since_ += elapsed;
    looked_ += elapsed;
    const bool due = since_ >= unsaved_seconds;
    if (!now.unsaved) {
        if (!here_)
            message_.clear();
        else if (due || !stuck_)
            drop();
    } else {
        if (!message_.empty() && written(now))
            message_.clear();
        if (due && (!written(now) || removed_elsewhere()))
            write(now);
    }
}

void UnsavedPark::close(const UnsavedNow &now) {
    since_ = looked_ = unsaved_seconds;
    follow(now, 0);
}

bool UnsavedPark::removed_elsewhere() {
    if (looked_ < unsaved_seconds)
        return false;
    looked_ = 0;
    try {
        here_ = store_->read(unsaved_entry).has_value();
        return !here_;
    } catch (const std::runtime_error &) {
        return false;
    }
}

bool UnsavedPark::hides_another() {
    if (!unread_)
        return false;
    try {
        unread_ = store_->read(unsaved_entry).has_value();
    } catch (const std::runtime_error &) {
        unread_ = true;
    }
    return unread_;
}

bool UnsavedPark::written(const UnsavedNow &now) const {
    const auto &start = last_.start;
    return here_ && last_entry_ == now.entry && last_.name == now.name && start.turn == now.start.turn &&
           start.place.x == now.start.place.x && start.place.y == now.start.place.y && last_.park == now.park;
}

void UnsavedPark::write(const UnsavedNow &now) {
    since_ = looked_ = 0;
    if (hides_another()) {
        message_ = "An unsaved park of last time could not be read, so this one is not kept: save your park";
        return;
    }
    KeptPark kept{now.name, now.park, now.start};
    const auto park = write_built_park(kept);
    if (!park.message.empty()) {
        message_ = park.message;
        return;
    }
    try {
        if (!store_->write(unsaved_entry,
                           kinetra_lab::encode_scene(unsaved_format, unsaved_version, now.name, "",
                                                     {{"entry", now.entry}, {"park", park.text}}))) {
            message_ = "There is no room left to keep what you did not save: save your park";
            return;
        }
    } catch (const std::runtime_error &error) {
        message_ = std::string("What you did not save could not be kept: ") + error.what();
        return;
    }
    last_ = std::move(kept);
    last_entry_ = now.entry;
    here_ = true;
    stuck_ = false;
    message_.clear();
}

}
