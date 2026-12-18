#include "kinetra_lab/storage.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <ios>
#include <iterator>
#include <limits>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

// After windows.h, which it needs.
#include <shellapi.h>
#endif

namespace kinetra_lab {
namespace {

namespace fs = std::filesystem;

bool entry_character(char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
}

const std::string &checked(const std::string &name) {
    if (!valid_entry_name(name))
        throw std::invalid_argument("Invalid store entry name: " + name);
    return name;
}

std::runtime_error failure(const std::string &what, const fs::path &path, const std::error_code &error) {
    return std::runtime_error(what + " " + utf8_text(path.generic_u8string()) + ": " + error.message());
}

/// The header of a stored document: its format and version, when it has both.
struct Header {
    std::string format;
    std::int64_t version{};
};

std::optional<Header> header_of(const nlohmann::json &document) {
    if (!document.is_object())
        return std::nullopt;
    const auto format = document.find("format");
    const auto version = document.find("version");
    if (format == document.end() || !format->is_string() || version == document.end() ||
        !version->is_number_integer())
        return std::nullopt;
    // A version past what int64 holds is unsigned in nlohmann: newer than any build.
    if (version->is_number_unsigned() &&
        version->get<std::uint64_t>() > std::numeric_limits<std::int64_t>::max())
        return Header{format->get<std::string>(), std::numeric_limits<std::int64_t>::max()};
    return Header{format->get<std::string>(), version->get<std::int64_t>()};
}

} // namespace

bool valid_utf8(std::string_view text) {
    std::size_t i = 0;
    while (i < text.size()) {
        const auto lead = static_cast<unsigned char>(text[i]);
        std::size_t length = 0;
        unsigned char low = 0x80;
        unsigned char high = 0xbf;
        if (lead < 0x80) {
            ++i;
            continue;
        }
        if (lead >= 0xc2 && lead <= 0xdf) {
            length = 2;
        } else if (lead >= 0xe0 && lead <= 0xef) {
            length = 3;
            if (lead == 0xe0)
                low = 0xa0; // overlong
            if (lead == 0xed)
                high = 0x9f; // surrogates
        } else if (lead >= 0xf0 && lead <= 0xf4) {
            length = 4;
            if (lead == 0xf0)
                low = 0x90; // overlong
            if (lead == 0xf4)
                high = 0x8f; // past U+10FFFF
        } else {
            return false;
        }
        if (text.size() - i < length)
            return false;
        for (std::size_t k = 1; k < length; ++k) {
            const auto next = static_cast<unsigned char>(text[i + k]);
            if (next < (k == 1 ? low : 0x80) || next > (k == 1 ? high : 0xbf))
                return false;
        }
        i += length;
    }
    return true;
}

bool valid_entry_name(std::string_view name) {
    if (name.empty() || name.ends_with(".tmp"))
        return false;
    std::size_t start = 0;
    while (true) {
        const auto end = name.find('/', start);
        const auto segment = name.substr(start, end == std::string_view::npos ? end : end - start);
        if (segment.empty() || segment == "." || segment == "..")
            return false;
        for (const char c : segment)
            if (!entry_character(c))
                return false;
        if (end == std::string_view::npos)
            return true;
        start = end + 1;
    }
}

std::optional<std::string> Store::read(std::string_view name) const {
    return load(checked(std::string(name)));
}

bool Store::write(std::string_view name, std::string_view text) {
    return save(checked(std::string(name)), text);
}

void Store::remove(std::string_view name) {
    erase(checked(std::string(name)));
}

std::optional<std::string> MemoryStore::load(const std::string &name) const {
    const auto found = entries_.find(name);
    if (found == entries_.end())
        return std::nullopt;
    return found->second;
}

bool MemoryStore::save(const std::string &name, std::string_view text) {
    entries_[name] = std::string(text);
    return true;
}

void MemoryStore::erase(const std::string &name) {
    entries_.erase(name);
}

std::vector<StoreEntry> MemoryStore::list() const {
    std::vector<StoreEntry> result;
    result.reserve(entries_.size());
    for (const auto &[name, text] : entries_)
        result.push_back({name, text.size()});
    return result;
}

FolderStore::FolderStore(fs::path root) : root_(std::move(root)) {
}

std::optional<std::string> FolderStore::load(const std::string &name) const {
    const auto path = root_ / fs::path(name);
    std::error_code error;
    const auto status = fs::status(path, error);
    if (error && error != std::errc::no_such_file_or_directory && error != std::errc::not_a_directory)
        throw failure("Cannot read", path, error);
    if (!fs::is_regular_file(status))
        return std::nullopt;
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw failure("Cannot open", path, std::make_error_code(std::errc::io_error));
    std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (in.bad())
        throw failure("Cannot read", path, std::make_error_code(std::errc::io_error));
    return text;
}

bool FolderStore::save(const std::string &name, std::string_view text) {
    const auto path = root_ / fs::path(name);
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    if (error)
        throw failure("Cannot make the folder of", path, error);
    auto temporary = path;
    temporary += ".tmp";
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();
        if (!out)
            throw failure("Cannot write", temporary, std::make_error_code(std::errc::io_error));
    }
    // Replaces an existing file by the standard ([fs.op.rename]); on a failure the old file
    // stays whole, and only the temporary goes.
    fs::rename(temporary, path, error);
    if (error) {
        std::error_code ignored;
        fs::remove(temporary, ignored);
        throw failure("Cannot replace", path, error);
    }
    return true;
}

void FolderStore::erase(const std::string &name) {
    const auto path = root_ / fs::path(name);
    std::error_code error;
    fs::remove(path, error);
    if (error)
        throw failure("Cannot remove", path, error);
}

std::vector<StoreEntry> FolderStore::list() const {
    std::vector<StoreEntry> result;
    std::error_code error;
    if (!fs::is_directory(root_, error))
        return result;
    for (auto it =
             fs::recursive_directory_iterator(root_, fs::directory_options::skip_permission_denied, error);
         !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
        std::error_code ignored;
        if (!it->is_regular_file(ignored))
            continue;
        auto name = utf8_text(it->path().lexically_relative(root_).generic_u8string());
        if (!valid_entry_name(name))
            continue;
        const auto size = it->file_size(ignored);
        if (ignored)
            continue;
        result.push_back({std::move(name), static_cast<std::size_t>(size)});
    }
    if (error)
        throw failure("Cannot list", root_, error);
    std::ranges::sort(result, {}, &StoreEntry::name);
    return result;
}

Document::Document(std::string format, std::vector<Migration> migrations)
    : format_(std::move(format)), migrations_(std::move(migrations)) {
}

int Document::version() const {
    return static_cast<int>(migrations_.size()) + 1;
}

Document::Result Document::read(Store &store, std::string_view name, nlohmann::json fallback) const {
    const auto text = store.read(name);
    if (!text)
        return {std::move(fallback), Read::fresh};
    const auto unreadable = [&] {
        (void)Document::set_aside(store, name);
        return Result{std::move(fallback), Read::unreadable};
    };
    auto document = nlohmann::json::parse(*text, nullptr, false);
    const auto header = header_of(document);
    if (!header || header->format != format_ || header->version < 1 || !document.contains("data"))
        return unreadable();
    if (header->version > version())
        return {std::move(fallback), Read::newer};
    auto data = std::move(document["data"]);
    try {
        for (auto from = static_cast<std::size_t>(header->version) - 1; from < migrations_.size(); ++from)
            data = migrations_[from](std::move(data));
    } catch (const std::exception &) {
        return unreadable();
    }
    return {std::move(data), header->version == version() ? Read::read : Read::migrated};
}

bool Document::set_aside(Store &store, std::string_view name) {
    const auto text = store.read(name);
    if (!text)
        return true;
    // Without room for the copy the entry stays where it is, so the evidence is never lost.
    if (!store.write(std::string(name) + ".unreadable", *text))
        return false;
    store.remove(name);
    return true;
}

bool Document::write(Store &store, std::string_view name, const nlohmann::json &data) const {
    if (const auto text = store.read(name)) {
        const auto document = nlohmann::json::parse(*text, nullptr, false);
        const auto header = header_of(document);
        if (header && header->format == format_ && header->version > version())
            return false;
        // An entry that read() would set aside keeps its evidence here too.
        if (!header || header->format != format_ || header->version < 1 || !document.contains("data")) {
            if (!set_aside(store, name))
                return false;
        }
    }
    nlohmann::ordered_json document;
    document["format"] = format_;
    document["version"] = version();
    document["data"] = nlohmann::ordered_json(data);
    return store.write(name, document.dump(2) + "\n");
}

namespace {
/// Whether `name` is one that a bundle never carries: the bundle file itself, and the copies a
/// Document set aside.
bool local_only(std::string_view name) {
    constexpr std::string_view aside = ".unreadable";
    return name == export_entry ||
           (name.size() >= aside.size() && name.substr(name.size() - aside.size()) == aside);
}

/// `count` entries, in words: "1 entry", "3 entries".
std::string entries_text(std::size_t count) {
    return std::to_string(count) + (count == 1 ? " entry" : " entries");
}
} // namespace

ExportBundle export_bundle(const Store &store) {
    ExportBundle bundle;
    nlohmann::ordered_json entries = nlohmann::ordered_json::object();
    for (const auto &entry : store.entries()) {
        if (local_only(entry.name))
            continue;
        const auto text = store.read(entry.name);
        // Removed between the listing and the read: not part of the bundle.
        if (!text)
            continue;
        if (!valid_utf8(*text)) {
            bundle.skipped.push_back(entry.name);
            continue;
        }
        entries[entry.name] = *text;
        bundle.entries.push_back({entry.name, text->size()});
    }
    nlohmann::ordered_json document;
    document["format"] = export_format;
    document["version"] = export_version;
    document["data"] = {{"entries", std::move(entries)}};
    bundle.text = document.dump(2) + "\n";
    return bundle;
}

ImportResult import_bundle(Store &store, std::string_view text) {
    ImportResult result;
    const auto document = nlohmann::json::parse(text, nullptr, false);
    const auto header = header_of(document);
    if (!header || header->format != export_format || header->version < 1) {
        result.message = "This is not a Kinetra-Lab export: nothing was imported.";
        return result;
    }
    if (header->version > export_version) {
        result.status = ImportResult::Status::newer;
        result.message = "This export is from a newer Kinetra-Lab: update this one to import it. Nothing "
                         "was imported.";
        return result;
    }
    const auto *entries = [&document]() -> const nlohmann::json * {
        const auto data = document.find("data");
        if (data == document.end() || !data->is_object())
            return nullptr;
        const auto found = data->find("entries");
        return found != data->end() && found->is_object() ? &*found : nullptr;
    }();
    if (!entries) {
        result.message = "This export holds no entries: nothing was imported.";
        return result;
    }
    result.status = ImportResult::Status::imported;
    // An object's keys come sorted, so the lists of the result are too.
    for (const auto &item : entries->items()) {
        const auto &name = item.key();
        const auto &value = item.value();
        if (!valid_entry_name(name) || local_only(name) || !value.is_string()) {
            result.skipped.push_back(name);
            continue;
        }
        const bool existed = store.read(name).has_value();
        if (!store.write(name, value.get_ref<const std::string &>())) {
            result.full.push_back(name);
            continue;
        }
        (existed ? result.replaced : result.added).push_back(name);
    }
    const auto written = result.replaced.size() + result.added.size();
    result.message = "Imported " + entries_text(written) + ": " + std::to_string(result.replaced.size()) +
                     " replaced, " + std::to_string(result.added.size()) + " new.";
    if (!result.full.empty())
        result.message += " No room for " + entries_text(result.full.size()) + "; they stay as they were.";
    if (!result.skipped.empty())
        result.message += " Left out " + entries_text(result.skipped.size()) + " this build cannot keep.";
    return result;
}

std::string utf8_text(std::u8string_view units) {
    std::string text(units.size(), '\0');
    std::ranges::transform(units, text.begin(), [](char8_t c) { return static_cast<char>(c); });
    return text;
}

fs::path utf8_path(std::string_view text) {
    std::u8string units(text.size(), u8'\0');
    std::ranges::transform(text, units.begin(), [](char c) { return static_cast<char8_t>(c); });
    return fs::path(units);
}

#ifdef _WIN32
std::vector<std::string> utf8_arguments(const wchar_t *command_line) {
    int count = 0;
    // CommandLineToArgvW's one allocation, freed with LocalFree also when a conversion throws.
    const std::unique_ptr<wchar_t *, decltype(&LocalFree)> wide(CommandLineToArgvW(command_line, &count),
                                                                &LocalFree);
    if (!wide)
        throw std::runtime_error("Cannot read the command line");
    std::vector<std::string> arguments;
    arguments.reserve(static_cast<std::size_t>(count));
    for (const wchar_t *argument : std::span(wide.get(), static_cast<std::size_t>(count)))
        arguments.push_back(utf8_text(fs::path(argument).u8string()));
    return arguments;
}
#endif

std::vector<std::string> utf8_arguments([[maybe_unused]] int argc, [[maybe_unused]] const char *const *argv) {
#ifdef _WIN32
    // The narrow argv is the code page's (#925): the same command line, read wide.
    return utf8_arguments(GetCommandLineW());
#else
    return {argv, argv + argc};
#endif
}

fs::path data_folder(bool windows, const EnvironmentVariable &variable) {
    // An empty variable counts as unset.
    const auto named = [&variable](const char *name) -> std::optional<std::string> {
        auto value = variable(name);
        if (value && value->empty())
            return std::nullopt;
        return value;
    };
    if (windows) {
        const auto app_data = named("APPDATA");
        return app_data ? utf8_path(*app_data) / "Kinetra-Lab" : fs::path{};
    }
    // The XDG rule: a relative XDG_DATA_HOME is ignored. Absolute means POSIX's leading slash,
    // whatever platform the rule is read on.
    if (const auto data_home = named("XDG_DATA_HOME"); data_home && data_home->front() == '/')
        return utf8_path(*data_home) / "kinetra-lab";
    const auto home = named("HOME");
    return home ? utf8_path(*home) / ".local" / "share" / "kinetra-lab" : fs::path{};
}

fs::path data_folder() {
#ifdef _WIN32
    // Read wide: the narrow getenv gives the code page, where a character outside it is `?` (#920).
    return data_folder(true, [](const char *name) -> std::optional<std::string> {
        const std::string_view narrow(name);
        std::wstring wide(narrow.size(), L'\0');
        std::ranges::transform(narrow, wide.begin(), [](char c) { return static_cast<wchar_t>(c); });
        const wchar_t *value = _wgetenv(wide.c_str());
        if (!value)
            return std::nullopt;
        return utf8_text(fs::path(value).u8string());
    });
#else
    return data_folder(false, [](const char *name) -> std::optional<std::string> {
        const char *value = std::getenv(name);
        if (!value)
            return std::nullopt;
        return std::string(value);
    });
#endif
}

std::shared_ptr<Store> run_store(const std::optional<std::string> &data) {
    if (data) {
        if (data->empty())
            throw std::invalid_argument("--data needs a directory or memory");
        if (*data == memory_data)
            return std::make_shared<MemoryStore>();
        return std::make_shared<FolderStore>(utf8_path(*data));
    }
#ifdef __EMSCRIPTEN__
    if (auto storage = local_storage())
        return std::make_shared<WebStore>(std::move(storage));
    return std::make_shared<MemoryStore>();
#else
    auto folder = data_folder();
    if (folder.empty())
        return std::make_shared<MemoryStore>();
    return std::make_shared<FolderStore>(std::move(folder));
#endif
}

std::string iso_date(std::chrono::system_clock::time_point time) {
    const std::chrono::year_month_day day{std::chrono::floor<std::chrono::days>(time)};
    char text[16]{};
    std::snprintf(text, sizeof text, "%04d-%02u-%02u", static_cast<int>(day.year()),
                  static_cast<unsigned>(day.month()), static_cast<unsigned>(day.day()));
    return text;
}

std::string time_stamp(std::chrono::system_clock::time_point time) {
    const auto days = std::chrono::floor<std::chrono::days>(time);
    const std::chrono::year_month_day day{days};
    const std::chrono::hh_mm_ss clock{std::chrono::floor<std::chrono::seconds>(time - days)};
    char text[24]{};
    std::snprintf(text, sizeof text, "%04d%02u%02u-%02d%02d%02d", static_cast<int>(day.year()),
                  static_cast<unsigned>(day.month()), static_cast<unsigned>(day.day()),
                  static_cast<int>(clock.hours().count()), static_cast<int>(clock.minutes().count()),
                  static_cast<int>(clock.seconds().count()));
    return text;
}

std::vector<std::string> trim(Store &store, const Budget &budget, std::string_view spare) {
    std::vector<StoreEntry> family;
    std::size_t bytes = 0;
    for (auto &entry : store.entries())
        if (entry.name.starts_with(budget.prefix)) {
            bytes += entry.size;
            family.push_back(std::move(entry));
        }
    // From oldest to newest: by file name, which begins with its time stamp, then by whole name.
    const auto file_name = [](const std::string &name) {
        return std::string_view(name).substr(name.rfind('/') + 1);
    };
    std::ranges::stable_sort(family, [&](const StoreEntry &a, const StoreEntry &b) {
        return file_name(a.name) < file_name(b.name);
    });
    auto count = family.size();
    std::vector<std::string> removed;
    for (const auto &entry : family) {
        const bool over = bytes > budget.bytes || (budget.keep != 0 && count > budget.keep);
        if (!over)
            break;
        if (entry.name == spare ||
            std::find(budget.pinned.begin(), budget.pinned.end(), entry.name) != budget.pinned.end())
            continue;
        store.remove(entry.name);
        bytes -= entry.size;
        --count;
        removed.push_back(entry.name);
    }
    return removed;
}

bool write_within(Store &store, const Budget &budget, std::string_view name, std::string_view text) {
    if (!name.starts_with(budget.prefix))
        throw std::invalid_argument("Entry " + std::string(name) + " is not under " + budget.prefix);
    if (text.size() > budget.bytes || !store.write(name, text))
        return false;
    trim(store, budget, name);
    return true;
}

} // namespace kinetra_lab
