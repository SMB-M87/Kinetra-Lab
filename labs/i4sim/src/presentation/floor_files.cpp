#include "i4sim/presentation/floor_files.h"

#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/control/floor_draft.h"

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
#include <variant>

namespace i4sim {
namespace {
using kinetra_lab::Document;

constexpr std::string_view file_ending = ".json";
constexpr std::int64_t last_second = 253402300799;
constexpr std::string_view json_type = "application/json";
constexpr std::string_view byte_order_mark = "\xEF\xBB\xBF";
constexpr int deepest_json = 32;
constexpr std::size_t most_name_digits = 4;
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

std::string_view first_points(std::string_view text, std::size_t count) {
    std::size_t end = 0;
    for (; end < text.size(); ++end)
        if ((static_cast<unsigned char>(text[end]) & 0xc0U) != 0x80U && count-- == 0)
            break;
    return text.substr(0, end);
}

std::string shared_name(std::string name) {
    std::ranges::replace_if(
        name, [](char c) { return std::iscntrl(static_cast<unsigned char>(c)) != 0; }, ' ');
    return std::string(trimmed(first_points(trimmed(name), longest_floor_name)));
}

nlohmann::json shallow_document(std::string_view text) {
    const auto shallow = [](int depth, nlohmann::json::parse_event_t, const nlohmann::json &) {
        return depth <= deepest_json;
    };
    if (text.size() > largest_blueprint_file)
        return nullptr;
    return nlohmann::json::parse(text, shallow, false);
}

bool has_property(const nlohmann::json &document, std::string_view name) {
    return document.is_object() && std::ranges::any_of(document.items(), [name](const auto &property) {
               return same_name(property.key(), name);
           });
}

bool kept_floor(const nlohmann::json &document) {
    const auto format = document.is_object() ? document.find("format") : document.end();
    return format != document.end() && *format == floor_format().format();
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

kinetra_lab::FileWanted floor_wanted() {
    return {"Open a floor",
            {{"Floors", {"json"}, std::string(json_type)}, {"Every file"}},
            largest_blueprint_file};
}

std::string floor_file_name(std::string_view floor_name) {
    return kinetra_lab::scene_slug("i4sim " + std::string(floor_name)) + std::string(file_ending);
}

kinetra_lab::HandedOut hand_out_floor(const Blueprint &floor, const kinetra_lab::HandoutPlace &place) {
    const auto name = floor_file_name(floor.name);
    try {
        const auto text = format_blueprint(floor);
        return kinetra_lab::hand_out({name, text, json_type}, place);
    } catch (const std::exception &error) {
        report("A floor is not saved as a file", error);
        return {"Could not save " + name + ".", true};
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

std::string FloorFiles::free_name(std::string name, const std::vector<FloorFile> &floors) const {
    if (name.empty() || !name_taken(name, floors))
        return name;
    std::string_view base = name;
    std::size_t number = 2;
    const auto end = name.find_last_not_of("0123456789");
    const std::size_t digits = end == std::string::npos ? 0 : name.size() - end - 1;
    if (digits > 0 && digits <= most_name_digits && name[end] == ' ') {
        number = std::stoul(name.substr(end + 1)) + 1;
        base = trimmed(base.substr(0, end));
    }
    for (;; ++number) {
        const std::string tail = " " + std::to_string(number);
        auto numbered = std::string(trimmed(first_points(base, longest_floor_name - tail.size()))) + tail;
        if (!name_taken(numbered, floors))
            return numbered;
    }
}

void FloorFiles::take_free_name(FloorFile &file, const std::vector<FloorFile> &floors) const {
    const auto free = [&](const std::string &slug) {
        file.entry = std::string(floors_folder) + slug + std::string(file_ending);
        return std::ranges::find(floors, file.entry, &FloorFile::entry) == floors.end() &&
               !store_->read(file.entry);
    };
    if (!file.name.empty() && !name_taken(file.name, floors)) {
        const auto slug = kinetra_lab::scene_slug(file.name);
        std::size_t number = 1;
        while (!free(number == 1 ? slug : slug + "-" + std::to_string(number)))
            ++number;
        return;
    }
    for (std::size_t number = 1;; ++number) {
        file.name = "MY FLOOR " + std::to_string(number);
        if (!name_taken(file.name, floors) && free(kinetra_lab::scene_slug(file.name)))
            return;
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

OpenedFloor FloorFiles::take_in(std::string_view text, std::string_view file_name) {
    const auto where = kinetra_lab::shortened(file_name, kinetra_lab::longest_shown_name);
    const auto refused = [&where](std::string_view reason) {
        return OpenedFloor{.refusal = where + ": " + std::string(reason)};
    };
    if (text.starts_with(byte_order_mark))
        text.remove_prefix(byte_order_mark.size());
    const auto document = shallow_document(text);
    std::optional<Blueprint> floor;
    if (kept_floor(document)) {
        auto kept = decoded(std::string(floors_folder) + where, document.dump());
        if (!kept.floor)
            return kept.trouble.starts_with(where) ? OpenedFloor{.refusal = kept.trouble}
                                                   : refused(kept.trouble);
        floor = std::move(kept.floor);
    } else {
        try {
            floor = parse_blueprint(text, where);
        } catch (const std::exception &error) {
            return {.refusal = error.what()};
        }
    }
    try {
        const auto opened = open_floor(*floor);
        if (const auto *refusal = std::get_if<EditRefusal>(&opened))
            return refused(refusal_message(*refusal));
        FloorFile file;
        file.name = free_name(shared_name(floor->name), read_all());
        if (!save(file, *floor))
            return refused("Not saved: " + file.trouble);
        return {.file = std::move(file), .left_scenario_out = has_property(document, "scenario")};
    } catch (const std::exception &error) {
        report("A file is not opened", error);
        return refused("Not saved: " + std::string(not_written));
    }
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
