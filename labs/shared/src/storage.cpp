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
#include <stdexcept>
#include <system_error>
#include <utility>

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
    return std::runtime_error(what + " " + path.generic_string() + ": " + error.message());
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
        auto name = it->path().lexically_relative(root_).generic_string();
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
        return app_data ? fs::path(*app_data) / "Kinetra-Lab" : fs::path{};
    }
    // The XDG rule: a relative XDG_DATA_HOME is ignored. Absolute means POSIX's leading slash,
    // whatever platform the rule is read on.
    if (const auto data_home = named("XDG_DATA_HOME"); data_home && data_home->front() == '/')
        return fs::path(*data_home) / "kinetra-lab";
    const auto home = named("HOME");
    return home ? fs::path(*home) / ".local" / "share" / "kinetra-lab" : fs::path{};
}

fs::path data_folder() {
#ifdef _WIN32
    constexpr bool windows = true;
#else
    constexpr bool windows = false;
#endif
    return data_folder(windows, [](const char *name) -> std::optional<std::string> {
        const char *value = std::getenv(name);
        if (!value)
            return std::nullopt;
        return std::string(value);
    });
}

std::shared_ptr<Store> run_store(const std::optional<std::string> &data) {
    if (data) {
        if (data->empty())
            throw std::invalid_argument("--data needs a directory or memory");
        if (*data == memory_data)
            return std::make_shared<MemoryStore>();
        return std::make_shared<FolderStore>(fs::path(*data));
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

} // namespace kinetra_lab
