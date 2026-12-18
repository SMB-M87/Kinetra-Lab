#pragma once

#include <nlohmann/json.hpp>

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/// What a Lab program keeps between runs: named entries of text in a `Store` (in memory, in a
/// folder), and versioned JSON documents on top of them (`Document`). Only presentation targets
/// and composition roots link `kinetra_lab_storage`; logic never does.
namespace kinetra_lab {

/// One stored entry: its name and its size in bytes.
struct StoreEntry {
    std::string name;
    std::size_t size{};
    /// Whether name and size match.
    friend bool operator==(const StoreEntry &, const StoreEntry &) = default;
};

/// Whether `text` is well-formed UTF-8 (RFC 3629): no overlong form, no surrogate, nothing past
/// U+10FFFF, no sequence cut short. Only such text crosses to a JavaScript string and back
/// byte for byte (a WebStore), and only such text a JSON string holds (an export bundle).
[[nodiscard]] bool valid_utf8(std::string_view text);

/// Whether `name` may name an entry: a relative path of segments split by `/`, each of the
/// characters `a-z 0-9 . _ -`, none empty, `.` or `..`, and not ending in `.tmp`, which a
/// `FolderStore` keeps for its writes in progress. For example `dotio/record.json`.
[[nodiscard]] bool valid_entry_name(std::string_view name);

/// Named entries of text that outlive a run. Every name passes `valid_entry_name`, or the call
/// throws std::invalid_argument before it touches anything. A backend that has no room for an
/// entry says so with `write`'s result (a full browser storage); one that cannot read or write
/// for any other reason throws std::runtime_error.
class Store {
  public:
    Store() = default;
    Store(const Store &) = delete;
    Store &operator=(const Store &) = delete;
    virtual ~Store() = default;

    /// The text of `name`, or nothing when there is no such entry.
    [[nodiscard]] std::optional<std::string> read(std::string_view name) const;
    /// Stores `text` as `name`, replacing an entry of that name whole; false when the backend
    /// has no room for it, and the entry of that name, if any, then stays as it was.
    bool write(std::string_view name, std::string_view text);
    /// Removes `name`; nothing happens when there is no such entry.
    void remove(std::string_view name);
    /// Every entry with its size, sorted by name.
    [[nodiscard]] std::vector<StoreEntry> entries() const { return list(); }

  private:
    [[nodiscard]] virtual std::optional<std::string> load(const std::string &name) const = 0;
    virtual bool save(const std::string &name, std::string_view text) = 0;
    virtual void erase(const std::string &name) = 0;
    [[nodiscard]] virtual std::vector<StoreEntry> list() const = 0;
};

/// A store that keeps nothing past its own life: captures, benchmarks and tests use it, so a
/// person's saved data never changes them.
class MemoryStore final : public Store {
  private:
    std::optional<std::string> load(const std::string &name) const override;
    bool save(const std::string &name, std::string_view text) override;
    void erase(const std::string &name) override;
    std::vector<StoreEntry> list() const override;

    std::map<std::string, std::string, std::less<>> entries_;
};

/// A store in a folder: entry `a/b.json` is the file `<root>/a/b.json`. A write goes to
/// `<name>.tmp` first, is flushed, and then renamed over `<name>`, so a crash or a failed write
/// leaves the old file whole (no fsync: a power loss may still lose the latest write); a
/// left-over `.tmp` file is never read or listed. Two programs writing one entry at once share
/// its `.tmp`, so the entry may hold bytes of both writes, which a `Document` read then sets
/// aside. A read whose file exists but cannot be examined throws, rather than reading as no
/// entry. The folder is made at the first write; files whose names are no valid entry names are
/// not listed.
class FolderStore final : public Store {
  public:
    /// A store over `root`, which need not exist yet.
    explicit FolderStore(std::filesystem::path root);
    /// The folder this store keeps its entries in.
    [[nodiscard]] const std::filesystem::path &root() const { return root_; }

  private:
    std::optional<std::string> load(const std::string &name) const override;
    bool save(const std::string &name, std::string_view text) override;
    void erase(const std::string &name) override;
    std::vector<StoreEntry> list() const override;

    std::filesystem::path root_;
};

/// The key-value storage of a web page, as `WebStore` uses it: `localStorage` in a web build
/// (`local_storage()`), a fake in a test. Keys and values are text; the page's other scripts
/// may keep keys of their own beside a store's.
class PageStorage {
  public:
    PageStorage() = default;
    PageStorage(const PageStorage &) = delete;
    PageStorage &operator=(const PageStorage &) = delete;
    virtual ~PageStorage() = default;

    /// The value of `key`, or nothing when there is no such key.
    [[nodiscard]] virtual std::optional<std::string> get(const std::string &key) const = 0;
    /// Sets `key` to `value`; false when the storage is full, and `key` then keeps its value.
    virtual bool set(const std::string &key, std::string_view value) = 0;
    /// Removes `key`; nothing happens when there is no such key.
    virtual void remove(const std::string &key) = 0;
    /// Every key of the storage, a store's and any other script's, in no particular order.
    [[nodiscard]] virtual std::vector<std::string> keys() const = 0;
};

/// A store in a web page's storage (the browser's `localStorage`, about 5 MB per site): entry
/// `a/b.json` is the key `kinetra-lab/a/b.json`, so other keys of the page are never read,
/// listed or changed. A write to a full storage returns false and leaves the old entry. It
/// keeps only well-formed UTF-8 text (NUL characters included), which crosses to the browser's
/// strings and back byte for byte: a write of other bytes throws std::invalid_argument and
/// changes nothing, so binary data needs an encoding first. A size is in bytes of UTF-8.
class WebStore final : public Store {
  public:
    /// What every key of an entry starts with.
    static constexpr std::string_view key_prefix = "kinetra-lab/";

    /// A store over `storage`, which must not be null.
    explicit WebStore(std::unique_ptr<PageStorage> storage);

  private:
    std::optional<std::string> load(const std::string &name) const override;
    bool save(const std::string &name, std::string_view text) override;
    void erase(const std::string &name) override;
    std::vector<StoreEntry> list() const override;

    std::unique_ptr<PageStorage> storage_;
};

#ifdef __EMSCRIPTEN__
/// This page's `localStorage`, or null when the browser refuses it (storage switched off, or a
/// sandboxed frame). Only in a web build.
[[nodiscard]] std::unique_ptr<PageStorage> local_storage();
#endif

/// One file in and out of a web page, as the web build's EXPORT and IMPORT use it
/// (SMB-M87/Kinetra-Lab#475, step 5): a download, and an upload that the browser's file picker
/// delivers frames later. `page_files()` in a web build, a fake in a test.
class PageFiles {
  public:
    /// What became of the last choose().
    enum class Choice {
        /// The picker is open, or the file is still being read.
        waiting,
        /// The person closed the picker without a file, or the file could not be read.
        cancelled,
        /// The file's text is ready.
        chosen,
    };

    PageFiles() = default;
    PageFiles(const PageFiles &) = delete;
    PageFiles &operator=(const PageFiles &) = delete;
    virtual ~PageFiles() = default;

    /// Hands `text` to the browser as a download named `file_name`; false when the page cannot.
    virtual bool download(std::string_view file_name, std::string_view text) = 0;
    /// Opens the browser's file picker for one file, forgetting an earlier choice. A browser
    /// opens it only shortly after a click or a key, so call it in the frame of one.
    virtual void choose() = 0;
    /// Where the last choose() stands; with `chosen`, `text` holds the file's text.
    [[nodiscard]] virtual Choice chosen(std::string &text) = 0;
    /// Loads the page again, so the program starts over and reads its store anew.
    virtual void restart() = 0;
};

#ifdef __EMSCRIPTEN__
/// This page's download, file picker and reload. Only in a web build.
[[nodiscard]] std::unique_ptr<PageFiles> page_files();
#endif

/// A versioned JSON format kept in one entry: `{"format": <format>, "version": <n>, "data": …}`.
///
/// Its current version is one more than the number of its migrations; migration `i` turns the
/// data of version `i + 1` into that of version `i + 2`. Reading never throws for what an entry
/// holds: an older entry is migrated (and written back in the current version only at the next
/// `write`); a newer one is left untouched and never overwritten by `write`; an entry that does
/// not parse, has another format or whose migration fails is renamed to `<name>.unreadable`
/// (replacing an earlier one), so the evidence stays.
class Document {
  public:
    /// Turns the data of one version into that of the next.
    using Migration = std::function<nlohmann::json(nlohmann::json)>;
    /// What `read` found.
    enum class Read {
        /// No entry: the fallback.
        fresh,
        /// An entry in the current version.
        read,
        /// An entry in an older version, migrated to the current one.
        migrated,
        /// An entry of a newer build: the fallback, and the entry is kept as it is.
        newer,
        /// An entry that could not be read, now set aside: the fallback.
        unreadable,
    };
    /// The data `read` returns and what it found.
    struct Result {
        nlohmann::json data;
        Read status{Read::fresh};
    };

    /// The format named `format` (such as `dotio.record`) with its chain of migrations.
    explicit Document(std::string format, std::vector<Migration> migrations = {});

    /// The format's name.
    [[nodiscard]] const std::string &format() const { return format_; }
    /// The version `write` stores: one more than the number of migrations.
    [[nodiscard]] int version() const;

    /// The data of entry `name` in the current version, or `fallback` with the reason.
    [[nodiscard]] Result read(Store &store, std::string_view name, nlohmann::json fallback) const;
    /// Stores `data` as entry `name` in the current version, unless the entry holds this format
    /// in a newer version or the store has no room; returns whether it wrote. An entry `read`
    /// would set aside is set aside first, so a write without a read before it keeps the
    /// evidence too, and nothing is written when it cannot be set aside.
    bool write(Store &store, std::string_view name, const nlohmann::json &data) const;
    /// Renames entry `name` to `<name>.unreadable`, replacing an earlier one: what `read` does
    /// with an entry it cannot read, and what a caller does whose data does not decode. False
    /// when the store has no room for the copy: the entry then stays as it is.
    [[nodiscard]] static bool set_aside(Store &store, std::string_view name);

  private:
    std::string format_;
    std::vector<Migration> migrations_;
};

/// The format of an export bundle: every entry of a store in one JSON document,
/// `{"format": "kinetra-lab.export", "version": 1, "data": {"entries": {<name>: <text>, …}}}`,
/// each entry's text kept as a string, byte for byte (SMB-M87/Kinetra-Lab#475, step 5).
inline constexpr std::string_view export_format = "kinetra-lab.export";
/// The version of export_format this build writes, and the newest it imports.
inline constexpr int export_version = 1;
/// The bundle's file name: on the desktop it is also an entry of the data folder, which an
/// export never puts in a bundle and an import never writes.
inline constexpr std::string_view export_entry = "kinetra-lab-data.json";

/// What export_bundle() made.
struct ExportBundle {
    /// The bundle, as JSON text.
    std::string text;
    /// The entries it holds, sorted by name.
    std::vector<StoreEntry> entries;
    /// Entries left out because their text is not UTF-8, which a JSON string cannot hold.
    std::vector<std::string> skipped;
};

/// Every entry of `store` in one bundle of export_format, except export_entry and the
/// `.unreadable` copies Document sets aside: those are this computer's own evidence. Throws
/// what the store throws when it cannot read.
[[nodiscard]] ExportBundle export_bundle(const Store &store);

/// What import_bundle() did.
struct ImportResult {
    /// Whether the bundle was read. When it was not, nothing in the store changed.
    enum class Status {
        /// Read: its entries are written, but for those in `skipped` and `full`.
        imported,
        /// The bundle of a newer build: refused.
        newer,
        /// Not a bundle: no JSON, another format, or no entries: refused.
        unreadable,
    };
    Status status{Status::unreadable};
    /// Entries that replaced one of the same name, and entries that were new, sorted by name.
    std::vector<std::string> replaced, added;
    /// Entries of the bundle not written: an invalid name or export_entry, or no text.
    std::vector<std::string> skipped;
    /// Entries the store had no room for; an entry of that name stays as it was.
    std::vector<std::string> full;
    /// One or two sentences for a person: what was imported, or why nothing was.
    std::string message;
};

/// Writes every entry of the bundle `text` into `store`: an entry replaces one of the same name,
/// and the store's other entries stay. A bundle that is not export_format, or of a newer
/// version than export_version, changes nothing. Throws what the store throws when it cannot
/// write for another reason than room.
ImportResult import_bundle(Store &store, std::string_view text);

/// The UTF-8 text of `units` (a path's u8string() or generic_u8string()) as std::string, for a path
/// shown or written as text. path::string() gives the code page on Windows, and libc++ throws on a
/// character outside it (#920).
[[nodiscard]] std::string utf8_text(std::u8string_view units);
/// The path of UTF-8 `text`, such as an argument of utf8_arguments(). A narrow string means the
/// code page on Windows (#920), so the path is built from char8_t; elsewhere it is the same path.
[[nodiscard]] std::filesystem::path utf8_path(std::string_view text);

/// The command line of this program in UTF-8, the program's name first, for `main`'s `argc` and
/// `argv`. On Windows the narrow `argv` holds the code page, where a character outside it is `?`
/// (#925), so the command line is read wide (GetCommandLineW) and split by Windows' rules; elsewhere
/// `argv` is UTF-8 already and is kept as given. A path among them is opened through utf8_path().
[[nodiscard]] std::vector<std::string> utf8_arguments(int argc, const char *const *argv);
#ifdef _WIN32
/// The Windows command line `command_line` split by Windows' rules (CommandLineToArgvW), in UTF-8.
[[nodiscard]] std::vector<std::string> utf8_arguments(const wchar_t *command_line);
#endif

/// A variable of the environment: its value in UTF-8, or nothing when it is unset.
using EnvironmentVariable = std::function<std::optional<std::string>(const char *name)>;

/// Where a person's saved data lives on this computer, by the variables of its environment:
/// on Windows (`windows`) `%APPDATA%\Kinetra-Lab`; elsewhere `$XDG_DATA_HOME/kinetra-lab`, or
/// `$HOME/.local/share/kinetra-lab` when XDG_DATA_HOME is unset, empty or not an absolute path
/// (the XDG rule). Empty when no variable names a folder. Only reads `variable`.
[[nodiscard]] std::filesystem::path data_folder(bool windows, const EnvironmentVariable &variable);
/// The data folder of this program: this build's platform and its environment (std::getenv;
/// on Windows _wgetenv, so a user name outside the code page keeps its folder).
[[nodiscard]] std::filesystem::path data_folder();

/// The value of `--data` that keeps nothing: the run's store is then a MemoryStore.
inline constexpr std::string_view memory_data = "memory";

/// The store of a run a person started, by the value `data` of its `--data` option: none (no
/// option) for a FolderStore in data_folder(), `memory` for a MemoryStore, any other text for a
/// FolderStore in that directory, named in UTF-8 as utf8_arguments() gives it. An empty value (an
/// unset variable in a script) throws std::invalid_argument, so only a missing option reaches a
/// person's data folder. A MemoryStore also when no variable names a data folder. In a web build,
/// no option means a WebStore in the page's `localStorage`, or a MemoryStore when the browser
/// refuses it. Captures, benchmarks and tests never call it: they keep a MemoryStore.
[[nodiscard]] std::shared_ptr<Store> run_store(const std::optional<std::string> &data);

/// The UTC day of `time` as `YYYY-MM-DD`, as saved records date their rounds.
[[nodiscard]] std::string iso_date(std::chrono::system_clock::time_point time);
/// The UTC second of `time` as `YYYYMMDD-HHMMSS`, valid in an entry name: large entries begin
/// their file names (the part after the last `/`) with it, so that their order by file name is
/// their order by age (`Budget`).
[[nodiscard]] std::string time_stamp(std::chrono::system_clock::time_point time);

/// The room of a family of large entries (replays, saved worlds, recordings): the entries whose
/// names begin with `prefix` hold `bytes` at most, and `keep` of them at most when it is not 0.
/// Too much is made room for by removing the oldest first, where the oldest is the first by file
/// name, the part after the last `/` (so such entries begin it with time_stamp()), then by whole
/// name; so a family may keep its entries in folders, such as Evo's `evo/generations/` and
/// `evo/worlds/`. Never a name of `pinned`, which counts toward the room but stays.
struct Budget {
    std::string prefix;
    std::size_t bytes{};
    std::size_t keep{};
    std::vector<std::string> pinned{};
};

/// Removes the oldest entries of `budget`'s family, never a pinned one nor `spare`, until the
/// family fits, or only those are left. Returns the names removed, oldest first.
std::vector<std::string> trim(Store &store, const Budget &budget, std::string_view spare = {});

/// Stores `text` as `name`, which begins with `budget.prefix`, and then trims the family with
/// `name` spared. False, with nothing written or removed, when `text` alone is larger than the
/// budget or the backend has no room for it.
bool write_within(Store &store, const Budget &budget, std::string_view name, std::string_view text);

/// The budgets of the Lab's large entries, in one place: the advice of O4 (#475), until a
/// measurement says otherwise. Evo's saved generations and worlds share 200 MB. Dotio keeps its
/// last 10 replays, in 2 MB at most in a browser's storage (`web`), and its best replay per
/// difficulty pinned (#477 writes them).
namespace budgets {
inline constexpr std::size_t megabyte = std::size_t{1} << 20U;
inline constexpr std::size_t evo_bytes = 200 * megabyte;
inline constexpr std::size_t dotio_replays_kept = 10;
inline constexpr std::size_t dotio_replay_bytes = 200 * megabyte;
inline constexpr std::size_t dotio_web_replay_bytes = 2 * megabyte;
/// Evo's saved generations and worlds, under `evo/`.
[[nodiscard]] inline Budget evo() {
    return {"evo/", evo_bytes, 0, {}};
}
/// Dotio's replays under `dotio/replays/`, with `pinned` (its best per difficulty) kept.
[[nodiscard]] inline Budget dotio_replays(bool web, std::vector<std::string> pinned = {}) {
    return {"dotio/replays/", web ? dotio_web_replay_bytes : dotio_replay_bytes, dotio_replays_kept,
            std::move(pinned)};
}
} // namespace budgets

} // namespace kinetra_lab
