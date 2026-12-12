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

/// Whether `name` may name an entry: a relative path of segments split by `/`, each of the
/// characters `a-z 0-9 . _ -`, none empty, `.` or `..`, and not ending in `.tmp`, which a
/// `FolderStore` keeps for its writes in progress. For example `dotio/record.json`.
[[nodiscard]] bool valid_entry_name(std::string_view name);

/// Named entries of text that outlive a run. Every name passes `valid_entry_name`, or the call
/// throws std::invalid_argument before it touches anything. A backend that cannot read or write
/// throws std::runtime_error.
class Store {
  public:
    Store() = default;
    Store(const Store &) = delete;
    Store &operator=(const Store &) = delete;
    virtual ~Store() = default;

    /// The text of `name`, or nothing when there is no such entry.
    [[nodiscard]] std::optional<std::string> read(std::string_view name) const;
    /// Stores `text` as `name`, replacing an entry of that name whole.
    void write(std::string_view name, std::string_view text);
    /// Removes `name`; nothing happens when there is no such entry.
    void remove(std::string_view name);
    /// Every entry with its size, sorted by name.
    [[nodiscard]] std::vector<StoreEntry> entries() const { return list(); }

  private:
    [[nodiscard]] virtual std::optional<std::string> load(const std::string &name) const = 0;
    virtual void save(const std::string &name, std::string_view text) = 0;
    virtual void erase(const std::string &name) = 0;
    [[nodiscard]] virtual std::vector<StoreEntry> list() const = 0;
};

/// A store that keeps nothing past its own life: captures, benchmarks and tests use it, so a
/// person's saved data never changes them.
class MemoryStore final : public Store {
  private:
    std::optional<std::string> load(const std::string &name) const override;
    void save(const std::string &name, std::string_view text) override;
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
    void save(const std::string &name, std::string_view text) override;
    void erase(const std::string &name) override;
    std::vector<StoreEntry> list() const override;

    std::filesystem::path root_;
};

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
    /// in a newer version; returns whether it wrote. An entry `read` would set aside is set
    /// aside first, so a write without a read before it keeps the evidence too.
    bool write(Store &store, std::string_view name, const nlohmann::json &data) const;
    /// Renames entry `name` to `<name>.unreadable`, replacing an earlier one: what `read` does
    /// with an entry it cannot read, and what a caller does whose data does not decode.
    static void set_aside(Store &store, std::string_view name);

  private:
    std::string format_;
    std::vector<Migration> migrations_;
};

/// A variable of the environment: its value, or nothing when it is unset.
using EnvironmentVariable = std::function<std::optional<std::string>(const char *name)>;

/// Where a person's saved data lives on this computer, by the variables of its environment:
/// on Windows (`windows`) `%APPDATA%\Kinetra-Lab`; elsewhere `$XDG_DATA_HOME/kinetra-lab`, or
/// `$HOME/.local/share/kinetra-lab` when XDG_DATA_HOME is unset, empty or not an absolute path
/// (the XDG rule). Empty when no variable names a folder. Only reads `variable`.
[[nodiscard]] std::filesystem::path data_folder(bool windows, const EnvironmentVariable &variable);
/// The data folder of this program: this build's platform and its environment (std::getenv).
[[nodiscard]] std::filesystem::path data_folder();

/// The value of `--data` that keeps nothing: the run's store is then a MemoryStore.
inline constexpr std::string_view memory_data = "memory";

/// The store of a run a person started, by the value `data` of its `--data` option: none (no
/// option) for a FolderStore in data_folder(), `memory` for a MemoryStore, any other text for a
/// FolderStore in that directory. An empty value (an unset variable in a script) throws
/// std::invalid_argument, so only a missing option reaches a person's data folder. A
/// MemoryStore also when no variable names a data folder, and in a web build without `--data`,
/// until it keeps entries in the browser. Captures, benchmarks and tests never call it: they
/// keep a MemoryStore.
[[nodiscard]] std::shared_ptr<Store> run_store(const std::optional<std::string> &data);

/// The UTC day of `time` as `YYYY-MM-DD`, as saved records date their rounds.
[[nodiscard]] std::string iso_date(std::chrono::system_clock::time_point time);

} // namespace kinetra_lab
