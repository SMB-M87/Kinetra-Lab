#include "i4sim/presentation/floor_files.h"

#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/control/floor_draft.h"

#include "kinetra_lab/scene_file.h"

#include <kinetra/runtime/font.h>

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
constexpr int deepest_json = 32;
constexpr std::size_t most_name_digits = 4;
constexpr std::string_view no_floor = "This file is not a floor, or it is damaged";
constexpr std::size_t longest_reason = 100;
constexpr std::string_view no_room = "there is no room left";
constexpr std::string_view not_written = "the file cannot be written";
constexpr std::string_view too_large = "a floor's file is at most 8 MB";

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

bool capital(char32_t letter) {
    return (letter >= U'A' && letter <= U'Z') ||
           (letter >= U'\u00C0' && letter <= U'\u00DE' && letter != U'\u00D7');
}

char32_t next_small_letter(std::string_view text, std::size_t &at) {
    constexpr char32_t to_small = U'a' - U'A';
    const char32_t letter = kinetra::font::next_code_point(text, at);
    return capital(letter) ? letter + to_small : letter;
}

bool same_name(std::string_view a, std::string_view b) {
    std::size_t at_a = 0, at_b = 0;
    while (at_a < a.size() && at_b < b.size())
        if (next_small_letter(a, at_a) != next_small_letter(b, at_b))
            return false;
    return at_a == a.size() && at_b == b.size();
}

std::string numbered_name(std::size_t number) {
    return "MY FLOOR " + std::to_string(number);
}

std::string_view trimmed(std::string_view text) {
    while (!text.empty() && text.front() == ' ')
        text.remove_prefix(1);
    while (!text.empty() && text.back() == ' ')
        text.remove_suffix(1);
    return text;
}

std::string shared_name(std::string name) {
    std::ranges::replace_if(
        name, [](char c) { return std::iscntrl(static_cast<unsigned char>(c)) != 0; }, ' ');
    return std::string(trimmed(first_characters(trimmed(name), longest_floor_name)));
}

class TopLevelReader final : public nlohmann::json_sax<nlohmann::json> {
  public:
    nlohmann::json take() { return std::move(top_); }

    bool null() override { return add(nullptr); }
    bool boolean(bool value) override { return add(value); }
    bool number_integer(number_integer_t value) override { return add(value); }
    bool number_unsigned(number_unsigned_t value) override { return add(value); }
    bool number_float(number_float_t value, const string_t &) override { return add(value); }
    bool string(string_t &value) override { return add(std::move(value)); }
    bool binary(binary_t &) override { return false; }
    bool key(string_t &name) override {
        if (depth_ == 1)
            name_ = std::move(name);
        return true;
    }
    bool start_object(std::size_t) override { return open(nlohmann::json::value_t::object); }
    bool start_array(std::size_t) override { return open(nlohmann::json::value_t::array); }
    bool end_object() override { return close(); }
    bool end_array() override { return close(); }
    bool parse_error(std::size_t, const std::string &, const nlohmann::json::exception &) override {
        return false;
    }

  private:
    template <class Value> bool add(Value &&value) {
        if (depth_ == 1 && top_.is_object())
            top_[name_] = std::forward<Value>(value);
        return true;
    }
    bool open(nlohmann::json::value_t kind) {
        if (depth_ == 0)
            top_ = kind;
        add(nullptr);
        ++depth_;
        return true;
    }
    bool close() {
        --depth_;
        return true;
    }

    std::size_t depth_{};
    std::string name_;
    nlohmann::json top_;
};

nlohmann::json top_level(std::string_view text) {
    TopLevelReader reader;
    return nlohmann::json::sax_parse(text, &reader) ? reader.take() : nlohmann::json();
}

void empty_below(nlohmann::json &value, int levels) {
    if (!value.is_structured())
        return;
    if (levels == 0) {
        value = nullptr;
        return;
    }
    for (auto &child : value)
        empty_below(child, levels - 1);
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

std::string damage(const BlueprintError &error) {
    return "This floor is damaged: " + kinetra_lab::shortened(error.reason, longest_reason);
}

std::optional<std::string> file_text(const Blueprint &floor) {
    auto text = format_blueprint(floor);
    return text.size() > largest_blueprint_file ? std::nullopt : std::optional(std::move(text));
}

FloorFile decoded(std::string entry, std::string text) {
    kinetra_lab::MemoryStore copy;
    copy.write("floor", text);
    auto document = floor_format().read(copy, "floor", {});
    empty_below(document.data, deepest_json);
    if (document.status == Document::Read::newer) {
        auto file = unreadable(std::move(entry), "A newer Kinetra-Lab made this file");
        file.state = FloorState::newer;
        return file;
    }
    if (document.status == Document::Read::unreadable || !document.data.is_object() ||
        !document.data.contains("blueprint") || !has_property(document.data["blueprint"], "dimension"))
        return unreadable(std::move(entry), std::string(no_floor));
    FloorFile file;
    const auto name = file_name(entry);
    try {
        file.floor = parse_blueprint(document.data.at("blueprint").dump(), name);
    } catch (const BlueprintError &error) {
        return unreadable(std::move(entry), damage(error));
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

std::string saved_text(const nlohmann::json &data) {
    kinetra_lab::MemoryStore copy;
    floor_format().write(copy, "floor", data);
    return copy.read("floor").value();
}

bool wrote(const FloorFile &file, std::string_view text) {
    return text == file.text || (!file.unchecked.empty() && text == file.unchecked);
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
    if (a.unsaved_id != b.unsaved_id)
        return a.unsaved_id > b.unsaved_id;
    return kinetra_lab::older_entry(b.entry, a.entry);
}
}

bool same_floor(const FloorFile &a, const FloorFile &b) {
    if (a.unsaved_id != 0 && a.unsaved_id == b.unsaved_id)
        return true;
    const bool both_saved = a.state != FloorState::unsaved && b.state != FloorState::unsaved;
    return both_saved && !a.entry.empty() && a.entry == b.entry;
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
        const auto text = file_text(floor);
        if (!text)
            return {"Not saved: " + std::string(too_large), true};
        return kinetra_lab::hand_out({name, *text, json_type}, place);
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

std::vector<FloorFile> FloorFiles::floors_beside(const FloorFile &file) const {
    auto floors = read_all();
    std::erase_if(floors, [&file](const FloorFile &other) { return other.entry == file.entry; });
    return floors;
}

FloorList FloorFiles::list() {
    const auto now_saved = save_unsaved();
    FloorList result;
    try {
        result.floors = read_all();
    } catch (const std::exception &error) {
        result.trouble = std::string("Your floors cannot be listed: ") + error.what();
    }
    std::erase_if(result.floors, [this](const FloorFile &file) {
        return std::ranges::any_of(unsaved_, [&file](const FloorFile &mine) {
            return !file.entry.empty() && mine.entry == file.entry && wrote(mine, file.text);
        });
    });
    for (auto &file : result.floors)
        for (const auto &saved : now_saved)
            if (same_floor(file, saved))
                file.unsaved_id = saved.unsaved_id;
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
    return text && !wrote(file, *text);
}

bool FloorFiles::still_mine(FloorFile &file) const {
    auto text = file.entry.empty() ? std::nullopt : store_->read(file.entry);
    const bool mine = text && wrote(file, *text);
    if (mine)
        file.text = std::move(*text);
    file.unchecked.clear();
    return mine;
}

bool FloorFiles::outdated(const FloorFile &file) const {
    try {
        const auto text = store_->read(file.entry);
        return !text || !wrote(file, *text);
    } catch (const std::exception &) {
        return false;
    }
}

bool FloorFiles::name_taken(std::string_view name, const FloorFile &by,
                            const std::vector<FloorFile> &floors) const {
    const auto named = [name](const FloorFile &file) { return same_name(file.name, name); };
    return std::ranges::any_of(floors, named) || std::ranges::any_of(unsaved_, [&](const FloorFile &file) {
               return !same_floor(file, by) && named(file);
           });
}

std::string FloorFiles::free_name(std::string name, const FloorFile &by,
                                  const std::vector<FloorFile> &floors) const {
    if (name.empty() || !name_taken(name, by, floors))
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
        auto numbered = std::string(trimmed(first_characters(base, longest_floor_name - tail.size()))) + tail;
        if (!name_taken(numbered, by, floors))
            return numbered;
    }
}

void FloorFiles::take_free_name(FloorFile &file, const std::vector<FloorFile> &floors) const {
    const auto free = [&](const std::string &slug) {
        file.entry = std::string(floors_folder) + slug + std::string(file_ending);
        return std::ranges::find(floors, file.entry, &FloorFile::entry) == floors.end() &&
               !store_->read(file.entry);
    };
    if (!file.name.empty() && !name_taken(file.name, file, floors)) {
        const auto slug = kinetra_lab::scene_slug(file.name);
        std::size_t number = 1;
        while (!free(number == 1 ? slug : slug + "-" + std::to_string(number)))
            ++number;
        return;
    }
    for (std::size_t number = 1;; ++number) {
        file.name = numbered_name(number);
        if (!name_taken(file.name, file, floors) && free(kinetra_lab::scene_slug(file.name)))
            return;
    }
}

FloorFile FloorFiles::fresh(Blueprint floor) const {
    FloorFile file;
    try {
        take_free_name(file, read_all());
    } catch (const std::exception &error) {
        report("Your floors cannot be listed", error);
        std::size_t number = 1;
        while (name_taken(numbered_name(number), file, {}))
            ++number;
        file.name = numbered_name(number);
    }
    file.entry.clear();
    floor.name = file.name;
    file.floor = std::move(floor);
    return file;
}

bool FloorFiles::write(FloorFile &file) {
    file.floor->name = file.name;
    file.trouble = no_room;
    const auto blueprint = file_text(*file.floor);
    if (!blueprint) {
        file.trouble = too_large;
        return false;
    }
    nlohmann::json data;
    if (file.changed)
        data["changed"] = file.changed->time_since_epoch().count();
    data["blueprint"] = nlohmann::json::parse(*blueprint);
    if (!floor_format().write(*store_, file.entry, data))
        return false;
    std::optional<std::string> text;
    try {
        text = store_->read(file.entry);
    } catch (const std::exception &) {
        file.unchecked = saved_text(data);
        throw;
    }
    if (!text) {
        file.unchecked.clear();
        return false;
    }
    if (decoded(file.entry, *text).floor != file.floor) {
        file.unchecked = saved_text(data);
        return false;
    }
    file.text = std::move(*text);
    file.unchecked.clear();
    file.state = FloorState::saved;
    file.trouble.clear();
    return true;
}

bool FloorFiles::save(FloorFile &file, const Blueprint &floor) {
    file.floor = floor;
    file.changed = now();
    return try_to_save(file);
}

bool FloorFiles::try_to_save(FloorFile &file) {
    if (store(file)) {
        forget_unsaved(file);
        return true;
    }
    mark_unsaved(file);
    return false;
}

bool FloorFiles::store(FloorFile &file) {
    FloorFile next = file;
    const bool unchecked = !next.unchecked.empty();
    try {
        if (!still_mine(next)) {
            if (full()) {
                file.trouble = std::to_string(most_kept_floors) + " floors is the most";
                return false;
            }
            take_free_name(next, read_all());
        } else if (unchecked && name_taken(next.name, next, floors_beside(next)))
            next.name = decoded(next.entry, next.text).name;
        if (write(next)) {
            file = std::move(next);
            return true;
        }
    } catch (const std::exception &error) {
        report("A floor is not saved", error);
        next.trouble = not_written;
    }
    if (next.unchecked.empty())
        file.trouble = std::move(next.trouble);
    else
        file = std::move(next);
    return false;
}

OpenedFloor FloorFiles::take_in(std::string_view text, std::string_view file_name) {
    const auto where = kinetra_lab::shortened(file_name, kinetra_lab::longest_shown_name);
    const auto refused = [&where](std::string_view reason) {
        return OpenedFloor{.refusal = where + ": " + std::string(reason)};
    };
    if (text.size() > largest_blueprint_file)
        return refused("This file is larger than 8 MB");
    const auto document = top_level(text);
    std::optional<Blueprint> floor;
    if (kept_floor(document)) {
        auto kept = decoded(std::string(floors_folder) + where, std::string(text));
        if (!kept.floor)
            return refused(kept.trouble);
        floor = std::move(kept.floor);
    } else if (!has_property(document, "dimension"))
        return refused(no_floor);
    else {
        try {
            floor = parse_blueprint(text, where);
        } catch (const BlueprintError &error) {
            return refused(damage(error));
        }
    }
    try {
        const auto opened = open_floor(*floor);
        if (const auto *refusal = std::get_if<EditRefusal>(&opened))
            return refused(refusal_message(*refusal));
        FloorFile file;
        file.name = free_name(shared_name(floor->name), file, read_all());
        if (!save(file, *floor)) {
            if (file.unchecked.empty())
                return refused("Not saved: " + file.trouble);
            keep_unsaved(file);
        }
        return {.file = std::move(file), .left_scenario_out = has_property(document, "scenario")};
    } catch (const std::exception &error) {
        report("A file is not opened", error);
        return refused("Not saved: " + std::string(not_written));
    }
}

void FloorFiles::mark_unsaved(FloorFile &file) {
    file.floor->name = file.name;
    file.state = FloorState::unsaved;
    if (file.unsaved_id == 0)
        file.unsaved_id = ++last_unsaved_id_;
}

void FloorFiles::keep_unsaved(FloorFile file) {
    mark_unsaved(file);
    const auto kept = std::ranges::find(unsaved_, file.unsaved_id, &FloorFile::unsaved_id);
    if (kept == unsaved_.end())
        unsaved_.push_back(std::move(file));
    else
        *kept = std::move(file);
}

void FloorFiles::forget_unsaved(const FloorFile &file) {
    std::erase_if(unsaved_, [&file](const FloorFile &kept) { return kept.unsaved_id == file.unsaved_id; });
}

std::vector<FloorFile> FloorFiles::save_unsaved() {
    std::vector<FloorFile> saved;
    for (auto &file : std::vector(unsaved_)) {
        if (try_to_save(file))
            saved.push_back(std::move(file));
        else
            keep_unsaved(std::move(file));
    }
    return saved;
}

std::optional<std::string> FloorFiles::rename(FloorFile &file, std::string_view name) {
    name = trimmed(name);
    if (name.empty())
        return "A floor needs a name";
    if (name == file.name && file.unchecked.empty())
        return std::nullopt;
    FloorFile next = file;
    try {
        if (name_taken(name, file, floors_beside(file)))
            return "Another floor has that name";
        if (!still_mine(next))
            return "It changed in another window";
        next.name = name;
        if (write(next)) {
            file = std::move(next);
            return std::nullopt;
        }
    } catch (const std::exception &error) {
        report("A floor keeps its old name", error);
        next.trouble = not_written;
    }
    if (!next.unchecked.empty()) {
        file.text = std::move(next.text);
        file.unchecked = std::move(next.unchecked);
    }
    return "Not saved: " + next.trouble;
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
        forget_unsaved(file);
        return std::nullopt;
    } catch (const std::exception &error) {
        report("A floor is not deleted", error);
        return "It could not be deleted";
    }
}
}
