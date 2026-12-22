#pragma once

#include <nlohmann/json.hpp>

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <iosfwd>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kinetra_lab {

struct StoreEntry {
    std::string name;
    std::size_t size{};
    friend bool operator==(const StoreEntry &, const StoreEntry &) = default;
};

[[nodiscard]] bool valid_utf8(std::string_view text);

[[nodiscard]] std::string shortened(std::string_view text, std::size_t limit);

[[nodiscard]] bool valid_entry_name(std::string_view name);

class Store {
  public:
    Store() = default;
    Store(const Store &) = delete;
    Store &operator=(const Store &) = delete;
    virtual ~Store() = default;

    [[nodiscard]] std::optional<std::string> read(std::string_view name) const;
    bool write(std::string_view name, std::string_view text);
    void remove(std::string_view name);
    [[nodiscard]] std::vector<StoreEntry> entries() const { return list(); }

  private:
    [[nodiscard]] virtual std::optional<std::string> load(const std::string &name) const = 0;
    virtual bool save(const std::string &name, std::string_view text) = 0;
    virtual void erase(const std::string &name) = 0;
    [[nodiscard]] virtual std::vector<StoreEntry> list() const = 0;
};

class MemoryStore final : public Store {
  private:
    std::optional<std::string> load(const std::string &name) const override;
    bool save(const std::string &name, std::string_view text) override;
    void erase(const std::string &name) override;
    std::vector<StoreEntry> list() const override;

    std::map<std::string, std::string, std::less<>> entries_;
};

class FolderStore final : public Store {
  public:
    explicit FolderStore(std::filesystem::path root);
    [[nodiscard]] const std::filesystem::path &root() const { return root_; }

  private:
    std::optional<std::string> load(const std::string &name) const override;
    bool save(const std::string &name, std::string_view text) override;
    void erase(const std::string &name) override;
    std::vector<StoreEntry> list() const override;

    std::filesystem::path root_;
};

class LineFiles {
  public:
    explicit LineFiles(std::filesystem::path folder);
    LineFiles(const LineFiles &) = delete;
    LineFiles &operator=(const LineFiles &) = delete;
    ~LineFiles();

    [[nodiscard]] const std::filesystem::path &folder() const { return folder_; }
    void open(std::string_view name);
    void line(std::string_view name, std::string_view text);
    void flush();
    [[nodiscard]] bool written() const;

  private:
    std::filesystem::path folder_;
    std::map<std::string, std::unique_ptr<std::ofstream>, std::less<>> files_;
};

enum class Keeping {
    unknown,
    may_clear,
    kept,
};

class PageStorage {
  public:
    PageStorage() = default;
    PageStorage(const PageStorage &) = delete;
    PageStorage &operator=(const PageStorage &) = delete;
    virtual ~PageStorage() = default;

    [[nodiscard]] virtual std::optional<std::string> get(const std::string &key) const = 0;
    virtual bool set(const std::string &key, std::string_view value) = 0;
    virtual void remove(const std::string &key) = 0;
    [[nodiscard]] virtual std::vector<std::string> keys() const = 0;
    virtual void ask_to_keep() = 0;
    [[nodiscard]] virtual Keeping keeping() const = 0;
};

class WebStore final : public Store {
  public:
    static constexpr std::string_view key_prefix = "kinetra-lab/";

    explicit WebStore(std::unique_ptr<PageStorage> storage);
    [[nodiscard]] Keeping keeping() const { return storage_->keeping(); }

  private:
    std::optional<std::string> load(const std::string &name) const override;
    bool save(const std::string &name, std::string_view text) override;
    void erase(const std::string &name) override;
    std::vector<StoreEntry> list() const override;

    std::unique_ptr<PageStorage> storage_;
};

#ifdef __EMSCRIPTEN__
[[nodiscard]] std::unique_ptr<PageStorage> local_storage();
#endif

struct FileKind {
    std::string name;
    std::vector<std::string> extensions{};
    std::string media_type{};
};

struct FileWanted {
    std::string title;
    std::vector<FileKind> kinds{};
    std::size_t limit{};
};

[[nodiscard]] std::string accepted_files(const FileWanted &wanted);

struct TakenIn {
    enum class State {
        waiting,
        cancelled,
        chosen,
        too_large,
        failed,
    };
    State state{State::waiting};
    std::string name{};
    std::string bytes{};
    std::string refusal{};
};

inline constexpr std::size_t longest_shown_name = 80;

[[nodiscard]] TakenIn taken_too_large(std::string name, std::size_t limit);
[[nodiscard]] TakenIn taken_unread(std::string name);
[[nodiscard]] TakenIn take_in(const std::filesystem::path &path, std::size_t limit);

class PageFiles {
  public:
    PageFiles() = default;
    PageFiles(const PageFiles &) = delete;
    PageFiles &operator=(const PageFiles &) = delete;
    virtual ~PageFiles() = default;

    virtual bool download(std::string_view file_name, std::string_view bytes,
                          std::string_view media_type) = 0;
    virtual void choose(const FileWanted &wanted) = 0;
    [[nodiscard]] virtual TakenIn chosen() = 0;
    virtual void restart() = 0;
};

#ifdef __EMSCRIPTEN__
[[nodiscard]] std::unique_ptr<PageFiles> page_files();
#endif

class Document {
  public:
    using Migration = std::function<nlohmann::json(nlohmann::json)>;
    enum class Read {
        fresh,
        read,
        migrated,
        newer,
        unreadable,
    };
    struct Result {
        nlohmann::json data;
        Read status{Read::fresh};
    };

    explicit Document(std::string format, std::vector<Migration> migrations = {});

    [[nodiscard]] const std::string &format() const { return format_; }
    [[nodiscard]] int version() const;

    [[nodiscard]] Result read(Store &store, std::string_view name, nlohmann::json fallback) const;
    bool write(Store &store, std::string_view name, const nlohmann::json &data) const;
    [[nodiscard]] static bool set_aside(Store &store, std::string_view name);

  private:
    std::string format_;
    std::vector<Migration> migrations_;
};

[[nodiscard]] std::size_t kept_bytes(const Store &store);

inline constexpr std::string_view export_format = "kinetra-lab.export";
inline constexpr int export_version = 1;
inline constexpr std::string_view export_entry = "kinetra-lab-data.json";

struct ExportBundle {
    std::string text;
    std::vector<StoreEntry> entries;
    std::vector<std::string> skipped;
};

[[nodiscard]] ExportBundle export_bundle(const Store &store);

struct ImportResult {
    enum class Status {
        imported,
        newer,
        unreadable,
    };
    Status status{Status::unreadable};
    std::vector<std::string> replaced, added;
    std::vector<std::string> skipped;
    std::vector<std::string> full;
    std::string message;
};

ImportResult import_bundle(Store &store, std::string_view text);

[[nodiscard]] std::string utf8_text(std::u8string_view units);
[[nodiscard]] std::filesystem::path utf8_path(std::string_view text);

[[nodiscard]] std::vector<std::string> utf8_arguments(int argc, const char *const *argv);
#ifdef _WIN32
[[nodiscard]] std::vector<std::string> utf8_arguments(const wchar_t *command_line);
#endif

using EnvironmentVariable = std::function<std::optional<std::string>(const char *name)>;

[[nodiscard]] std::filesystem::path data_folder(bool windows, const EnvironmentVariable &variable);
[[nodiscard]] std::filesystem::path data_folder();
using TextOfFile = std::function<std::optional<std::string>(const std::filesystem::path &path)>;

[[nodiscard]] std::optional<std::filesystem::path> user_dirs_download(std::string_view user_dirs,
                                                                      const std::filesystem::path &home);
[[nodiscard]] std::filesystem::path downloads_folder(bool windows, const EnvironmentVariable &variable,
                                                     const TextOfFile &text_of);
[[nodiscard]] std::filesystem::path downloads_folder();
[[nodiscard]] std::optional<std::filesystem::path>
save_download(const std::filesystem::path &folder, std::string_view file_name, std::string_view bytes);

struct Handout {
    std::string_view name;
    std::string_view bytes;
    std::string_view media_type;
};

struct HandoutPlace {
    PageFiles *page{};
    std::filesystem::path folder{};
    std::string folder_name{};
};

struct HandedOut {
    std::string note;
    bool refused{};
    std::filesystem::path path{};
};

[[nodiscard]] HandoutPlace downloads_place(PageFiles *page);
[[nodiscard]] HandedOut hand_out(const Handout &file, const HandoutPlace &place);

[[nodiscard]] std::optional<std::string> read_text_file(const std::filesystem::path &path, std::size_t limit);

inline constexpr std::string_view memory_data = "memory";

[[nodiscard]] std::shared_ptr<Store> run_store(const std::optional<std::string> &data);

[[nodiscard]] std::string iso_date(std::chrono::system_clock::time_point time);
[[nodiscard]] std::string time_stamp(std::chrono::system_clock::time_point time);

struct Budget {
    std::string prefix;
    std::size_t bytes{};
    std::size_t keep{};
    std::vector<std::string> pinned{};
    std::function<bool(const StoreEntry &)> counted{};
};

bool older_entry(std::string_view a, std::string_view b);

std::vector<std::string> trim(Store &store, const Budget &budget, std::string_view spare = {});

bool write_within(Store &store, const Budget &budget, std::string_view name, std::string_view text);

namespace budgets {
inline constexpr std::size_t megabyte = std::size_t{1} << 20U;
inline constexpr std::size_t evo_bytes = 200 * megabyte;
inline constexpr std::size_t dotio_replays_kept = 10;
inline constexpr std::size_t dotio_replay_bytes = 200 * megabyte;
inline constexpr std::size_t dotio_web_replay_bytes = 2 * megabyte;
inline constexpr std::size_t reversi_games_kept = 200;
inline constexpr std::size_t reversi_game_bytes = megabyte;
inline constexpr std::size_t gif_bytes = 200 * megabyte;
inline constexpr std::size_t gifs_kept = 50;
[[nodiscard]] inline Budget evo() {
    return {"evo/", evo_bytes, 0, {}};
}
[[nodiscard]] inline Budget dotio_replays(bool web, std::vector<std::string> pinned = {}) {
    return {"dotio/replays/", web ? dotio_web_replay_bytes : dotio_replay_bytes, dotio_replays_kept,
            std::move(pinned)};
}
[[nodiscard]] inline Budget reversi_games() {
    return {"reversi/games/", reversi_game_bytes, reversi_games_kept, {}};
}
[[nodiscard]] inline Budget gifs() {
    return {"gifs/", gif_bytes, gifs_kept, {}};
}
}

}
