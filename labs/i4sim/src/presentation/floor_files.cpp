#include "i4sim/presentation/floor_files.h"

#include "kinetra_lab/scene_file.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <ctime>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace i4sim {
namespace {
using kinetra_lab::Document;

constexpr std::string_view file_ending = ".json";
constexpr std::int64_t last_second = 253402300799;
constexpr std::string_view no_room = "there is no room left";
constexpr std::string_view not_written = "the file cannot be written";

const Document &floor_format() {
    static const Document format("i4sim.floor");
    return format;
}

bool floor_entry(std::string_view entry) {
    return entry.starts_with(floors_folder) && entry.ends_with(file_ending);
}

std::string file_name(std::string_view entry) {
    return std::string(entry.substr(floors_folder.size()));
}

char lower(char c) {
    return char(std::tolower(static_cast<unsigned char>(c)));
}

bool same_name(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, {}, lower, lower);
}

std::string_view trimmed(std::string_view text) {
    while (!text.empty() && text.front() == ' ')
        text.remove_prefix(1);
    while (!text.empty() && text.back() == ' ')
        text.remove_suffix(1);
    return text;
}

void report(std::string_view what, const std::exception &error) {
    std::cerr << "i4sim: " << what << ": " << error.what() << '\n';
}

FloorFile unreadable(std::string entry, std::string trouble) {
    FloorFile file;
    file.name = file_name(entry);
    file.entry = std::move(entry);
    file.state = FloorState::unreadable;
    file.trouble = std::move(trouble);
    return file;
}

FloorFile decoded(std::string entry, std::string text) {
    kinetra_lab::MemoryStore copy;
    copy.write("floor", text);
    const auto document = floor_format().read(copy, "floor", {});
    if (document.status == Document::Read::newer) {
        auto file = unreadable(std::move(entry), "A newer Kinetra-Lab made this file");
        file.state = FloorState::newer;
        return file;
    }
    if (document.status == Document::Read::unreadable || !document.data.is_object())
        return unreadable(std::move(entry), "This is not a floor that i4sim saved");
    FloorFile file;
    try {
        file.floor = parse_blueprint(document.data.at("blueprint").dump(), file_name(entry));
    } catch (const std::exception &error) {
        return unreadable(std::move(entry), error.what());
    }
    const auto changed = document.data.find("changed");
    if (changed != document.data.end() && changed->is_number_integer())
        if (const auto seconds = changed->get<std::int64_t>(); seconds >= 0 && seconds <= last_second)
            file.changed = FloorTime{std::chrono::seconds{seconds}};
    file.name = file.floor->name;
    file.entry = std::move(entry);
    file.state = FloorState::saved;
    file.text = std::move(text);
    return file;
}

std::optional<std::chrono::sys_days> local_day(FloorTime time) {
    const std::time_t seconds = std::chrono::system_clock::to_time_t(time);
    std::tm local{};
#ifdef _WIN32
    const bool known = localtime_s(&local, &seconds) == 0;
#else
    const bool known = localtime_r(&seconds, &local) != nullptr;
#endif
    if (!known)
        return std::nullopt;
    return std::chrono::sys_days{std::chrono::year{local.tm_year + 1900} /
                                 std::chrono::month{unsigned(local.tm_mon + 1)} /
                                 std::chrono::day{unsigned(local.tm_mday)}};
}

int rank(FloorState state) {
    switch (state) {
    case FloorState::fresh:
    case FloorState::unsaved:
        return 0;
    case FloorState::saved:
        return 1;
    case FloorState::newer:
    case FloorState::unreadable:
        break;
    }
    return 2;
}

bool shown_before(const FloorFile &a, const FloorFile &b) {
    const auto key = [](const FloorFile &file) {
        return std::tuple(-rank(file.state), file.changed.value_or(FloorTime{}));
    };
    if (key(a) != key(b))
        return key(a) > key(b);
    return kinetra_lab::older_entry(b.entry, a.entry);
}
}

std::string changed_text(const std::optional<FloorTime> &changed, FloorTime now) {
    if (!changed)
        return "Yours.";
    const auto day = local_day(*changed), today = local_day(now);
    if (!day || !today)
        return "Yours.";
    if (*day == *today)
        return "Yours, changed today.";
    if (*day + std::chrono::days{1} == *today)
        return "Yours, changed yesterday.";
    return "Yours, changed on " + kinetra_lab::iso_date(*day) + ".";
}

FloorFiles::FloorFiles(std::shared_ptr<kinetra_lab::Store> store, Clock clock)
    : store_(std::move(store)), clock_(std::move(clock)) {
    if (!store_)
        throw std::invalid_argument("Floors need a store");
    if (!clock_)
        clock_ = [] {
            return std::chrono::time_point_cast<std::chrono::seconds>(std::chrono::system_clock::now());
        };
}

bool FloorFiles::lasting() const {
    return dynamic_cast<const kinetra_lab::MemoryStore *>(store_.get()) == nullptr;
}

std::vector<FloorFile> FloorFiles::read_all() const {
    std::vector<FloorFile> floors;
    for (auto &entry : store_->entries()) {
        if (!floor_entry(entry.name))
            continue;
        try {
            if (auto text = store_->read(entry.name))
                floors.push_back(decoded(std::move(entry.name), std::move(*text)));
        } catch (const std::exception &error) {
            floors.push_back(unreadable(std::move(entry.name), error.what()));
        }
    }
    return floors;
}

FloorList FloorFiles::list() {
    for (auto &file : std::exchange(unsaved_, {})) {
        const Blueprint floor = *file.floor;
        if (!save(file, floor))
            unsaved_.push_back(std::move(file));
    }
    FloorList result;
    try {
        result.floors = read_all();
    } catch (const std::exception &error) {
        result.trouble = std::string("Your floors cannot be listed: ") + error.what();
    }
    std::erase_if(result.floors, [this](const FloorFile &file) {
        return !file.entry.empty() &&
               std::ranges::find(unsaved_, file.entry, &FloorFile::entry) != unsaved_.end();
    });
    result.floors.insert(result.floors.end(), unsaved_.begin(), unsaved_.end());
    std::ranges::sort(result.floors, shown_before);
    return result;
}

std::optional<Blueprint> FloorFiles::open(const std::string &entry) const {
    try {
        if (auto text = store_->read(entry))
            return decoded(entry, std::move(*text)).floor;
    } catch (const std::exception &error) {
        report("A floor cannot be opened", error);
    }
    return std::nullopt;
}

bool FloorFiles::full() const {
    try {
        return std::cmp_greater_equal(
            std::ranges::count_if(store_->entries(), floor_entry, &kinetra_lab::StoreEntry::name),
            most_kept_floors);
    } catch (const std::exception &) {
        return false;
    }
}

bool FloorFiles::changed_elsewhere(const FloorFile &file) const {
    const auto text = store_->read(file.entry);
    return text && *text != file.text;
}

bool FloorFiles::name_taken(std::string_view name, const std::vector<FloorFile> &floors) const {
    const auto named = [name](const FloorFile &file) { return same_name(file.name, name); };
    return std::ranges::any_of(floors, named) || std::ranges::any_of(unsaved_, named);
}

void FloorFiles::take_free_name(FloorFile &file, const std::vector<FloorFile> &floors) const {
    const auto free = [&](std::string name) {
        file.name = std::move(name);
        file.entry =
            std::string(floors_folder) + kinetra_lab::scene_slug(file.name) + std::string(file_ending);
        return std::ranges::find(floors, file.entry, &FloorFile::entry) == floors.end() &&
               !name_taken(file.name, floors) && !store_->read(file.entry);
    };
    if (!file.name.empty() && free(file.name))
        return;
    for (std::size_t number = 1; !free("MY FLOOR " + std::to_string(number)); ++number) {
    }
}

FloorFile FloorFiles::fresh(Blueprint floor) const {
    FloorFile file;
    try {
        take_free_name(file, read_all());
    } catch (const std::exception &error) {
        report("Your floors cannot be listed", error);
        file.name = "MY FLOOR 1";
    }
    file.entry.clear();
    floor.name = file.name;
    file.floor = std::move(floor);
    return file;
}

bool FloorFiles::write(FloorFile &file, std::optional<FloorTime> changed) {
    file.floor->name = file.name;
    nlohmann::json data;
    if (changed)
        data["changed"] = changed->time_since_epoch().count();
    data["blueprint"] = nlohmann::json::parse(format_blueprint(*file.floor));
    if (!floor_format().write(*store_, file.entry, data))
        return false;
    auto text = store_->read(file.entry);
    if (!text || decoded(file.entry, *text).floor != file.floor)
        return false;
    file.text = std::move(*text);
    file.changed = changed;
    file.state = FloorState::saved;
    file.trouble.clear();
    return true;
}

bool FloorFiles::save(FloorFile &file, const Blueprint &floor) {
    file.floor = floor;
    file.floor->name = file.name;
    file.state = FloorState::unsaved;
    try {
        FloorFile next = file;
        const bool kept = !next.entry.empty() && store_->read(next.entry).has_value();
        if (!kept || changed_elsewhere(next)) {
            if (full()) {
                file.trouble = std::to_string(most_kept_floors) + " floors is the most";
                return false;
            }
            take_free_name(next, read_all());
        }
        if (write(next, now())) {
            file = std::move(next);
            return true;
        }
        file.trouble = no_room;
    } catch (const std::exception &error) {
        report("A floor is not saved", error);
        file.trouble = not_written;
    }
    return false;
}

void FloorFiles::keep_unsaved(FloorFile file) {
    take_back(file);
    unsaved_.push_back(std::move(file));
}

void FloorFiles::take_back(const FloorFile &file) {
    std::erase_if(unsaved_, [&file](const FloorFile &other) { return same_name(other.name, file.name); });
}

std::optional<std::string> FloorFiles::rename(FloorFile &file, std::string_view name) {
    name = trimmed(name);
    if (name.empty())
        return "A floor needs a name";
    if (name == file.name)
        return std::nullopt;
    try {
        if (!same_name(name, file.name) && name_taken(name, read_all()))
            return "Another floor has that name";
        if (changed_elsewhere(file) || !store_->read(file.entry))
            return "It changed in another window";
        FloorFile next = file;
        next.name = name;
        if (!write(next, file.changed))
            return "Not saved: " + std::string(no_room);
        file = std::move(next);
        return std::nullopt;
    } catch (const std::exception &error) {
        report("A floor keeps its old name", error);
        return "Not saved: " + std::string(not_written);
    }
}

std::optional<std::string> FloorFiles::remove(const FloorFile &file) {
    try {
        const bool theirs = !file.entry.empty() && changed_elsewhere(file);
        if (theirs && file.state != FloorState::unsaved)
            return "It changed in another window";
        if (!theirs && !file.entry.empty()) {
            store_->remove(file.entry);
            if (store_->read(file.entry))
                return "It could not be deleted";
        }
        take_back(file);
        return std::nullopt;
    } catch (const std::exception &error) {
        report("A floor is not deleted", error);
        return "It could not be deleted";
    }
}
}
