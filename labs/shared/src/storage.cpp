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
    if (version->is_number_unsigned() &&
        version->get<std::uint64_t>() > std::numeric_limits<std::int64_t>::max())
        return Header{format->get<std::string>(), std::numeric_limits<std::int64_t>::max()};
    return Header{format->get<std::string>(), version->get<std::int64_t>()};
}

}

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
                low = 0xa0;
            if (lead == 0xed)
                high = 0x9f;
        } else if (lead >= 0xf0 && lead <= 0xf4) {
            length = 4;
            if (lead == 0xf0)
                low = 0x90;
            if (lead == 0xf4)
                high = 0x8f;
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

std::string shortened(std::string_view text, std::size_t limit) {
    if (text.size() <= limit)
        return std::string(text);
    constexpr std::string_view ellipsis = "...";
    const auto continues = [&text](std::size_t at) {
        return (static_cast<unsigned char>(text[at]) & 0xc0U) == 0x80U;
    };
    std::size_t end = limit - std::min(limit, ellipsis.size());
    while (end > 0 && continues(end))
        --end;
    return std::string(text.substr(0, end)) + std::string(ellipsis);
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

LineFiles::LineFiles(fs::path folder) : folder_(std::move(folder)) {
    std::error_code error;
    fs::create_directories(folder_, error);
    if (error)
        throw std::runtime_error("Cannot make " + utf8_text(folder_.u8string()) + ": " + error.message());
}

LineFiles::~LineFiles() = default;

void LineFiles::open(std::string_view name) {
    const auto entry = checked(std::string(name));
    const auto path = folder_ / fs::path(utf8_path(entry));
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    files_.erase(entry);
    auto file = std::make_unique<std::ofstream>(path, std::ios::binary);
    if (!*file)
        throw std::runtime_error("Cannot write " + utf8_text(path.u8string()));
    files_.insert_or_assign(entry, std::move(file));
}

void LineFiles::line(std::string_view name, std::string_view text) {
    const auto found = files_.find(name);
    if (found == files_.end())
        throw std::invalid_argument("No open file " + std::string(name) + " in " +
                                    utf8_text(folder_.u8string()));
    std::string whole(text);
    whole += '\n';
    found->second->write(whole.data(), static_cast<std::streamsize>(whole.size())).flush();
}

void LineFiles::flush() {
    for (auto &[name, file] : files_)
        file->flush();
}

bool LineFiles::written() const {
    return std::ranges::all_of(files_, [](const auto &file) { return static_cast<bool>(*file.second); });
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
bool local_only(std::string_view name) {
    constexpr std::string_view aside = ".unreadable";
    return name == export_entry ||
           (name.size() >= aside.size() && name.substr(name.size() - aside.size()) == aside);
}

std::string entries_text(std::size_t count) {
    return std::to_string(count) + (count == 1 ? " entry" : " entries");
}
}

std::size_t kept_bytes(const Store &store) {
    std::size_t bytes = 0;
    for (const auto &entry : store.entries())
        bytes += entry.size;
    return bytes;
}

ExportBundle export_bundle(const Store &store) {
    ExportBundle bundle;
    nlohmann::ordered_json entries = nlohmann::ordered_json::object();
    for (const auto &entry : store.entries()) {
        if (local_only(entry.name))
            continue;
        const auto text = store.read(entry.name);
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
    return utf8_arguments(GetCommandLineW());
#else
    return {argv, argv + argc};
#endif
}

fs::path data_folder(bool windows, const EnvironmentVariable &variable) {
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
    if (const auto data_home = named("XDG_DATA_HOME"); data_home && data_home->front() == '/')
        return utf8_path(*data_home) / "kinetra-lab";
    const auto home = named("HOME");
    return home ? utf8_path(*home) / ".local" / "share" / "kinetra-lab" : fs::path{};
}

namespace {

std::optional<std::string> environment_variable(const char *name) {
#ifdef _WIN32
    const std::string_view narrow(name);
    std::wstring wide(narrow.size(), L'\0');
    std::ranges::transform(narrow, wide.begin(), [](char c) { return static_cast<wchar_t>(c); });
    const wchar_t *value = _wgetenv(wide.c_str());
    if (!value)
        return std::nullopt;
    return utf8_text(fs::path(value).u8string());
#else
    const char *value = std::getenv(name);
    if (!value)
        return std::nullopt;
    return std::string(value);
#endif
}

constexpr bool on_windows() {
#ifdef _WIN32
    return true;
#else
    return false;
#endif
}

}

fs::path data_folder() {
    return data_folder(on_windows(), environment_variable);
}

std::optional<fs::path> user_dirs_download(std::string_view user_dirs, const fs::path &home) {
    constexpr std::string_view key = "XDG_DOWNLOAD_DIR=\"";
    std::optional<fs::path> found;
    while (!user_dirs.empty()) {
        const auto end = user_dirs.find('\n');
        auto line = user_dirs.substr(0, end);
        user_dirs = end == std::string_view::npos ? std::string_view{} : user_dirs.substr(end + 1);
        line.remove_prefix(std::min(line.find_first_not_of(" \t"), line.size()));
        if (!line.starts_with(key))
            continue;
        line.remove_prefix(key.size());
        std::string value;
        bool closed = false;
        for (std::size_t at = 0; at < line.size(); ++at) {
            if (line[at] == '"') {
                closed = true;
                break;
            }
            if (line[at] == '\\' && at + 1 < line.size())
                ++at;
            value += line[at];
        }
        if (!closed)
            continue;
        constexpr std::string_view home_word = "$HOME";
        if (value.starts_with(home_word) &&
            (value.size() == home_word.size() || value[home_word.size()] == '/')) {
            if (home.empty())
                continue;
            const auto rest = std::string_view(value).substr(home_word.size());
            found = rest.size() <= 1 ? home : home / utf8_path(rest.substr(1));
        } else if (value.starts_with('/')) {
            found = utf8_path(value);
        }
    }
    return found;
}

fs::path downloads_folder(bool windows, const EnvironmentVariable &variable, const TextOfFile &text_of) {
    const auto named = [&variable](const char *name) -> std::optional<std::string> {
        auto value = variable(name);
        if (value && value->empty())
            return std::nullopt;
        return value;
    };
    if (windows) {
        const auto profile = named("USERPROFILE");
        return profile ? utf8_path(*profile) / "Downloads" : fs::path{};
    }
    if (const auto chosen = named("XDG_DOWNLOAD_DIR"); chosen && chosen->front() == '/')
        return utf8_path(*chosen);
    const auto home_text = named("HOME");
    const fs::path home = home_text ? utf8_path(*home_text) : fs::path{};
    fs::path config;
    if (const auto config_home = named("XDG_CONFIG_HOME"); config_home && config_home->front() == '/')
        config = utf8_path(*config_home);
    else if (!home.empty())
        config = home / ".config";
    if (!config.empty())
        if (const auto user_dirs = text_of(config / "user-dirs.dirs"))
            if (auto chosen = user_dirs_download(*user_dirs, home))
                return *chosen;
    return home.empty() ? fs::path{} : home / "Downloads";
}

fs::path downloads_folder() {
    return downloads_folder(on_windows(), environment_variable, [](const fs::path &path) {
        return read_text_file(path, std::size_t{64} * 1024);
    });
}

std::optional<fs::path> save_download(const fs::path &folder, std::string_view file_name,
                                      std::string_view bytes) {
    if (folder.empty() || file_name.empty())
        return std::nullopt;
    std::error_code error;
    fs::create_directories(folder, error);
    const auto name = utf8_path(file_name).filename();
    if (name.empty() || name == "." || name == "..")
        return std::nullopt;
    for (int copy = 1; copy <= 99; ++copy) {
        auto numbered = name.stem();
        numbered += "-" + std::to_string(copy);
        numbered += name.extension();
        auto path = folder / (copy == 1 ? name : numbered);
        if (fs::exists(path, error))
            continue;
        std::ofstream out(path, std::ios::binary);
        out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
        out.close();
        if (!out) {
            fs::remove(path, error);
            return std::nullopt;
        }
        return path;
    }
    return std::nullopt;
}

HandoutPlace downloads_place(PageFiles *page) {
    return {page, page ? fs::path{} : downloads_folder(), "the Downloads folder"};
}

HandedOut hand_out(const Handout &file, const HandoutPlace &place) {
    const std::string name(file.name);
    if (place.page)
        return place.page->download(file.name, file.bytes, file.media_type)
                   ? HandedOut{"Downloaded " + name + "."}
                   : HandedOut{"This browser refused the download.", true};
    if (const auto path = save_download(place.folder, file.name, file.bytes))
        return {"Saved to " + utf8_text(path->u8string()) + ".", false, *path};
    return {"Could not save " + name + " in " + place.folder_name + ".", true};
}

std::optional<std::string> read_text_file(const fs::path &path, std::size_t limit) {
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error || size > limit)
        return std::nullopt;
    std::ifstream in(path, std::ios::binary);
    std::string text(static_cast<std::size_t>(size), '\0');
    in.read(text.data(), static_cast<std::streamsize>(text.size()));
    if (!in)
        return std::nullopt;
    return text;
}

std::string accepted_files(const FileWanted &wanted) {
    std::string accepted;
    const auto add = [&accepted](std::string_view part) {
        accepted += (accepted.empty() ? "" : ",") + std::string(part);
    };
    for (const auto &kind : wanted.kinds) {
        for (const auto &extension : kind.extensions)
            add("." + extension);
        if (!kind.media_type.empty())
            add(kind.media_type);
    }
    return accepted;
}

TakenIn taken_too_large(std::string name, std::size_t limit) {
    const auto size = limit >= budgets::megabyte ? std::to_string(limit / budgets::megabyte) + " MB"
                                                 : std::to_string(limit) + " bytes";
    auto refusal = shortened(name, longest_shown_name) + " is larger than " + size + ".";
    return {TakenIn::State::too_large, std::move(name), {}, std::move(refusal)};
}

TakenIn taken_unread(std::string name) {
    auto refusal = "Could not read " + shortened(name, longest_shown_name) + ".";
    return {TakenIn::State::failed, std::move(name), {}, std::move(refusal)};
}

TakenIn take_in(const fs::path &path, std::size_t limit) {
    auto name = utf8_text((path.has_filename() ? path.filename() : path).u8string());
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error)
        return taken_unread(std::move(name));
    if (size > limit)
        return taken_too_large(std::move(name), limit);
    auto bytes = read_text_file(path, limit);
    if (!bytes)
        return taken_unread(std::move(name));
    return {TakenIn::State::chosen, std::move(name), std::move(*bytes)};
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

namespace {
std::string_view leading_number(std::string_view text) {
    return text.substr(0, std::min(text.find_first_not_of("0123456789"), text.size()));
}

bool stem_before(std::string_view a, std::string_view b) {
    while (!a.empty() && !b.empty()) {
        auto left = leading_number(a), right = leading_number(b);
        if (left.empty() || right.empty()) {
            if (a.front() != b.front())
                return a.front() < b.front();
            a.remove_prefix(1);
            b.remove_prefix(1);
            continue;
        }
        a.remove_prefix(left.size());
        b.remove_prefix(right.size());
        left.remove_prefix(std::min(left.find_first_not_of('0'), left.size()));
        right.remove_prefix(std::min(right.find_first_not_of('0'), right.size()));
        if (left.size() != right.size())
            return left.size() < right.size();
        if (left != right)
            return left < right;
    }
    return a.empty() && !b.empty();
}

std::string_view stem_of(std::string_view name) {
    const auto file = name.substr(name.rfind('/') + 1);
    return file.substr(0, file.rfind('.'));
}
}

bool older_entry(std::string_view a, std::string_view b) {
    return stem_before(stem_of(a), stem_of(b));
}

std::vector<std::string> trim(Store &store, const Budget &budget, std::string_view spare) {
    std::vector<StoreEntry> family;
    std::size_t bytes = 0;
    for (auto &entry : store.entries())
        if (entry.name.starts_with(budget.prefix) && (!budget.counted || budget.counted(entry))) {
            bytes += entry.size;
            family.push_back(std::move(entry));
        }
    std::ranges::stable_sort(
        family, [](const StoreEntry &a, const StoreEntry &b) { return older_entry(a.name, b.name); });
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

}
