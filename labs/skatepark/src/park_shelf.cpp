#include "skatepark/park_shelf.h"

#include "kinetra_lab/scene_file.h"

#include <algorithm>
#include <charconv>
#include <optional>
#include <stdexcept>
#include <utility>

namespace skatepark {
namespace {

constexpr std::string_view file_end = ".json", nameless = "Park";

std::string_view folder() {
    static const std::string first = park_entry("a");
    return std::string_view(first).substr(0, first.rfind('/') + 1);
}

bool holds_a_park(std::string_view entry) {
    return entry.starts_with(folder()) && entry.ends_with(file_end) &&
           entry.size() > folder().size() + file_end.size() &&
           entry.find('/', folder().size()) == std::string_view::npos;
}

std::string stem(std::string_view entry) {
    return std::string(entry.substr(folder().size(), entry.size() - folder().size() - file_end.size()));
}

std::string numbered(std::string_view entry, int number) {
    entry.remove_suffix(file_end.size());
    return std::string(entry) + '-' + std::to_string(number) + std::string(file_end);
}

std::string_view take_number(std::string_view &text) {
    const auto digits = std::min(text.find_first_not_of("0123456789"), text.size());
    auto number = text.substr(0, digits);
    text.remove_prefix(digits);
    number.remove_prefix(std::min(number.find_first_not_of('0'), number.size()));
    return number;
}

bool stands_before(std::string_view one, std::string_view other) {
    const auto digit = [](char letter) { return letter >= '0' && letter <= '9'; };
    auto left = one, right = other;
    while (!left.empty() && !right.empty()) {
        if (digit(left.front()) && digit(right.front())) {
            const auto low = take_number(left), high = take_number(right);
            if (low != high)
                return low.size() != high.size() ? low.size() < high.size() : low < high;
        } else {
            if (left.front() != right.front())
                return left.front() < right.front();
            left.remove_prefix(1);
            right.remove_prefix(1);
        }
    }
    return left.empty() != right.empty() ? left.empty() : one < other;
}

std::string with_number(std::string_view name, int number) {
    const auto end = ' ' + std::to_string(number);
    return kinetra_lab::shortened(name, kinetra_lab::scene_name_longest - end.size()) + end;
}

bool stands_for(std::string_view kept, std::string_view name) {
    if (kept == name)
        return true;
    const auto digits = kept.substr(kept.find_last_not_of("0123456789") + 1);
    int number = 0;
    std::from_chars(digits.data(), digits.data() + digits.size(), number);
    return number > 0 && kept == with_number(name, number);
}

Shelved refused(std::string message) {
    return {{}, {}, std::move(message)};
}

}

ParkShelf::ParkShelf(std::shared_ptr<kinetra_lab::Store> store) : store_(std::move(store)) {
    if (!store_)
        throw std::invalid_argument("The player's parks need a store");
}

void ParkShelf::look() {
    parks_.clear();
    message_.clear();
    try {
        for (const auto &entry : store_->entries())
            if (holds_a_park(entry.name))
                parks_.push_back({.entry = entry.name, .name = stem(entry.name)});
    } catch (const std::runtime_error &error) {
        message_ = std::string("Your parks could not be listed: ") + error.what();
    }
    std::ranges::sort(parks_, stands_before, &ShelfPark::entry);
}

bool ParkShelf::read_next() {
    const auto next = std::ranges::find(parks_, false, &ShelfPark::read);
    if (next == parks_.end())
        return false;
    tell(*next, load_park(*store_, next->entry));
    return true;
}

void ParkShelf::read_all() {
    while (read_next()) {
    }
}

void ParkShelf::tell(ShelfPark &park, const ParkFile &file) {
    park.name = file.kept.name.empty() ? stem(park.entry) : file.kept.name;
    park.parts = file.kept.park.size();
    park.message = file.message;
    park.read = true;
}

bool ParkShelf::keeps(std::string_view entry) {
    return holds_a_park(entry) && kinetra_lab::valid_entry_name(entry);
}

const ShelfPark *ParkShelf::at(std::string_view entry) const {
    const auto found = std::ranges::find(parks_, entry, &ShelfPark::entry);
    return found == parks_.end() ? nullptr : &*found;
}

const ShelfPark *ParkShelf::named(std::string_view name) {
    read_all();
    const auto found =
        std::ranges::find_if(parks_, [&](const auto &park) { return park.opens() && park.name == name; });
    return found == parks_.end() ? nullptr : &*found;
}

bool ParkShelf::has(std::string_view name) {
    read_all();
    return std::ranges::find(parks_, name, &ShelfPark::name) != parks_.end();
}

std::string ParkShelf::new_name() {
    for (int number = 1;; ++number)
        if (auto name = with_number(nameless, number); !has(name))
            return name;
}

std::string ParkShelf::free_name(std::string_view name) {
    std::string free(name);
    for (int number = 2; has(free); ++number)
        free = with_number(name, number);
    return free;
}

ShelfPark &ParkShelf::row(std::string_view entry) {
    const auto after = std::ranges::lower_bound(parks_, entry, stands_before, &ShelfPark::entry);
    if (after != parks_.end() && after->entry == entry)
        return *after;
    return *parks_.insert(after, {.entry = std::string(entry)});
}

Shelved ParkShelf::keep(const KeptPark &kept) {
    const auto wanted = park_entry(kept.name);
    auto entry = wanted;
    try {
        const auto there = store_->entries();
        const auto taken = [&] {
            return std::ranges::find(there, entry, &kinetra_lab::StoreEntry::name) != there.end();
        };
        for (int number = 2; taken(); ++number)
            entry = numbered(wanted, number);
    } catch (const std::runtime_error &error) {
        return refused(std::string("This park could not be kept: ") + error.what());
    }
    return replace(entry, kept);
}

Shelved ParkShelf::replace(std::string_view entry, const KeptPark &kept) {
    if (auto message = save_park(*store_, entry, kept); !message.empty())
        return refused(std::move(message));
    row(entry) = {.entry = std::string(entry), .name = kept.name, .parts = kept.park.size(), .read = true};
    return {std::string(entry), kept.name};
}

ParkFile ParkShelf::open(std::string_view entry) {
    auto file = load_park(*store_, entry);
    if (const auto listed = std::ranges::find(parks_, entry, &ShelfPark::entry); listed != parks_.end())
        tell(*listed, file);
    return file;
}

Shelved ParkShelf::rename(std::string_view entry, std::string_view name) {
    auto file = load_park(*store_, entry);
    if (!file.ridable())
        return refused(std::move(file.message));
    file.kept.name = name;
    return replace(entry, file.kept);
}

Shelved ParkShelf::copy(std::string_view entry) {
    auto file = load_park(*store_, entry);
    if (!file.ridable())
        return refused(std::move(file.message));
    return copy(std::move(file.kept));
}

Shelved ParkShelf::copy(KeptPark kept) {
    kept.name = free_name(copied_name(kept.name));
    return keep(kept);
}

Shelved ParkShelf::bring(KeptPark kept) {
    read_all();
    kept.name = trimmed(kept.name);
    const auto name = kept.name.empty() ? std::string(nameless) : kept.name;
    for (const auto &park : parks_) {
        if (!park.opens() || park.parts != kept.park.size() || !stands_for(park.name, name))
            continue;
        const auto file = load_park(*store_, park.entry);
        if (file.ridable() && file.kept.park == kept.park && file.kept.start == kept.start)
            return {park.entry, park.name};
    }
    kept.name = kept.name.empty() ? new_name() : free_name(name);
    return keep(kept);
}

Shelved ParkShelf::remove(std::string_view entry) {
    const auto listed = std::ranges::find(parks_, entry, &ShelfPark::entry);
    const auto name = listed == parks_.end() ? stem(entry) : listed->name;
    try {
        store_->remove(entry);
        if (store_->read(entry))
            return refused("This park could not be removed");
    } catch (const std::runtime_error &error) {
        return refused(std::string("This park could not be removed: ") + error.what());
    }
    if (listed != parks_.end())
        parks_.erase(listed);
    return {std::string(entry), name};
}

std::string copied_name(std::string_view name) {
    constexpr std::string_view end = " copy";
    return kinetra_lab::shortened(name, kinetra_lab::scene_name_longest - end.size()) + std::string(end);
}

std::string trimmed(std::string_view name) {
    const auto first = name.find_first_not_of(' ');
    if (first == std::string_view::npos)
        return {};
    return std::string(name.substr(first, name.find_last_not_of(' ') - first + 1));
}

}
