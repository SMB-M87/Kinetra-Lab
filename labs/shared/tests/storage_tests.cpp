#include "kinetra_lab/storage.h"
#include "kinetra_lab/testing/page_storage.h"
#include "kinetra_lab/testing/temporary_path.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <latch>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace {

namespace fs = std::filesystem;
using kinetra_lab::Document;
using kinetra_lab::FolderStore;
using kinetra_lab::MemoryStore;
using kinetra_lab::Store;
using kinetra_lab::StoreEntry;
using kinetra_lab::WebStore;
using kinetra_lab::testing::FakePageStorage;

struct TemporaryFolder {
    explicit TemporaryFolder(const std::string &name)
        : path(kinetra_lab::testing::unique_temporary_path(name)) {
        fs::remove_all(path);
    }
    ~TemporaryFolder() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
    TemporaryFolder(const TemporaryFolder &) = delete;
    TemporaryFolder &operator=(const TemporaryFolder &) = delete;

    fs::path path;
};

std::string every_byte() {
    std::string bytes = "GIF89a";
    for (int round = 0; round < 2; ++round)
        for (int value = 0; value < 256; ++value)
            bytes += static_cast<char>(value);
    return bytes;
}

std::string file_text(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void put_file(const fs::path &path, const std::string &text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

Document test_format() {
    return Document("lab.test", {[](nlohmann::json data) {
                        return nlohmann::json{{"title", data.at("name").get<std::string>()}};
                    }});
}

std::string stored(const std::string &format, int version, const nlohmann::json &data) {
    return nlohmann::json{{"format", format}, {"version", version}, {"data", data}}.dump();
}

std::unique_ptr<WebStore> web_store(const std::shared_ptr<FakePageStorage::Keys> &keys,
                                    std::size_t room = 1 << 20) {
    return std::make_unique<WebStore>(std::make_unique<FakePageStorage>(keys, room));
}

std::vector<std::unique_ptr<Store>> stores(const TemporaryFolder &folder) {
    std::vector<std::unique_ptr<Store>> result;
    result.push_back(std::make_unique<MemoryStore>());
    result.push_back(std::make_unique<FolderStore>(folder.path));
    result.push_back(web_store(std::make_shared<FakePageStorage::Keys>()));
    return result;
}

}

TEST_CASE("a temporary path of a test is its own, also when threads ask for one at the same time (#1658)") {
    constexpr std::size_t threads = 4, paths = 10000;
    std::array<std::vector<fs::path>, threads> made;
    std::latch start(threads);
    std::vector<std::thread> askers;
    for (auto &own : made)
        askers.emplace_back([&own, &start] {
            own.reserve(paths);
            start.arrive_and_wait();
            for (std::size_t path = 0; path < paths; ++path)
                own.push_back(kinetra_lab::testing::unique_temporary_path("kinetra-lab-unique", ".txt"));
        });
    for (auto &asker : askers)
        asker.join();
    std::set<fs::path> different;
    for (const auto &own : made)
        different.insert(own.begin(), own.end());
    CHECK(different.size() == threads * paths);
    const auto &path = made.front().front();
    CHECK(path.parent_path() == (fs::temp_directory_path() / "file").parent_path());
    CHECK(path.filename().string().starts_with("kinetra-lab-unique-" +
                                               std::to_string(kinetra_lab::testing::process_id()) + "-"));
    CHECK(path.extension() == ".txt");
}

TEST_CASE("a temporary path names nothing that exists, and asking for one creates nothing (#1658)") {
    const auto path = kinetra_lab::testing::unique_temporary_path("kinetra-lab-untouched");
    CHECK_FALSE(fs::exists(path));
    CHECK(fs::is_directory(path.parent_path()));
    CHECK(path.extension().empty());
}

#ifndef _WIN32
TEST_CASE("a second process names its temporary paths by its own process id and by the clock (#1658)") {
    const std::string name = "kinetra-lab-process";
    std::array<int, 2> channel{};
    REQUIRE(pipe(channel.data()) == 0);
    const auto child = fork();
    REQUIRE(child >= 0);
    if (child == 0) {
        const auto made = kinetra_lab::testing::unique_temporary_path(name).filename().string();
        const auto sent = write(channel[1], made.data(), made.size());
        _exit(sent == static_cast<ssize_t>(made.size()) ? 0 : 1);
    }
    close(channel[1]);
    std::array<char, 256> buffer{};
    const auto received = read(channel[0], buffer.data(), buffer.size());
    close(channel[0]);
    int status = -1;
    REQUIRE(waitpid(child, &status, 0) == child);
    REQUIRE(status == 0);
    REQUIRE(received > 0);
    const std::string theirs(buffer.data(), static_cast<std::size_t>(received));
    const auto ours = kinetra_lab::testing::unique_temporary_path(name).filename().string();
    const auto their_start = name + "-" + std::to_string(child) + "-";
    const auto our_start = name + "-" + std::to_string(getpid()) + "-";
    REQUIRE(theirs.starts_with(their_start));
    REQUIRE(ours.starts_with(our_start));
    CHECK_MESSAGE(
        theirs.substr(their_start.size()) != ours.substr(our_start.size()),
        "Only the process id separates the names, so a later process with the same id gets them again");
}
#endif

TEST_CASE("entry names are relative paths of lower-case letters, digits, dots, dashes and underscores") {
    CHECK(kinetra_lab::valid_entry_name("dotio/record.json"));
    CHECK(kinetra_lab::valid_entry_name("settings.json"));
    CHECK(kinetra_lab::valid_entry_name("evo/worlds/world-1_a.txt"));
    CHECK(kinetra_lab::valid_entry_name("dotio/record.json.unreadable"));
    for (const char *name : {"", "/settings.json", "../settings.json", "dotio/../settings.json", "./a",
                             "a//b", "a/", "Settings.json", "a b", "a\\b", "C:/a", "a/record.json.tmp", "a?"})
        CHECK_MESSAGE(!kinetra_lab::valid_entry_name(name), name);
}

TEST_CASE("every store refuses an invalid name before it touches anything") {
    const TemporaryFolder folder("kinetra_lab_storage_names");
    for (const auto &store : stores(folder)) {
        CHECK_THROWS_AS(store->write("../outside.json", "x"), std::invalid_argument);
        CHECK_THROWS_AS((void)store->read("/etc/passwd"), std::invalid_argument);
        CHECK_THROWS_AS(store->remove("a/../b"), std::invalid_argument);
        CHECK(store->entries().empty());
    }
    CHECK(!fs::exists(folder.path));
    CHECK(!fs::exists(folder.path.parent_path() / "outside.json"));
}

TEST_CASE("every store writes, reads, lists and removes entries") {
    const TemporaryFolder folder("kinetra_lab_storage_entries");
    for (const auto &store : stores(folder)) {
        CHECK(!store->read("dotio/record.json"));
        store->write("settings.json", "{}");
        store->write("dotio/record.json", "first");
        store->write("dotio/record.json", "second");
        CHECK(store->read("dotio/record.json") == "second");
        CHECK(store->entries() == std::vector<StoreEntry>{{"dotio/record.json", 6}, {"settings.json", 2}});
        store->remove("dotio/record.json");
        store->remove("dotio/record.json");
        CHECK(!store->read("dotio/record.json"));
        CHECK(store->entries() == std::vector<StoreEntry>{{"settings.json", 2}});
    }
}

TEST_CASE("a folder store keeps each entry as a file, and a left-over .tmp never shadows it") {
    const TemporaryFolder folder("kinetra_lab_storage_folder");
    FolderStore store(folder.path);
    CHECK(store.root() == folder.path);
    store.write("dotio/record.json", "kept");
    CHECK(file_text(folder.path / "dotio" / "record.json") == "kept");
    CHECK(!fs::exists(folder.path / "dotio" / "record.json.tmp"));

    put_file(folder.path / "dotio" / "record.json.tmp", "cut o");
    CHECK(store.read("dotio/record.json") == "kept");
    CHECK(store.entries() == std::vector<StoreEntry>{{"dotio/record.json", 4}});
    store.write("dotio/record.json", "new");
    CHECK(store.read("dotio/record.json") == "new");
    CHECK(!fs::exists(folder.path / "dotio" / "record.json.tmp"));

    put_file(folder.path / "Notes.TXT", "mine");
    CHECK(store.entries() == std::vector<StoreEntry>{{"dotio/record.json", 3}});
    CHECK(FolderStore(folder.path).read("dotio/record.json") == "new");
}

TEST_CASE("a folder store's failed write keeps the old entry and leaves no .tmp") {
    const TemporaryFolder folder("kinetra_lab_storage_failed_write");
    FolderStore store(folder.path);
    put_file(folder.path / "record.json" / "inside.txt", "kept");
    CHECK_THROWS_AS(store.write("record.json", "new"), std::runtime_error);
    CHECK(file_text(folder.path / "record.json" / "inside.txt") == "kept");
    CHECK(!fs::exists(folder.path / "record.json.tmp"));
}

TEST_CASE("line files make their folder, start each file empty and append one line per call") {
    const TemporaryFolder folder("kinetra_lab_storage_line_files");
    {
        kinetra_lab::LineFiles files(folder.path / "run");
        CHECK(files.folder() == folder.path / "run");
        files.open("run.json");
        files.open("logs/events.jsonl");
        files.open("empty.jsonl");
        files.line("run.json", "{\"format\":1}");
        files.line("logs/events.jsonl", "a");
        files.line("logs/events.jsonl", "b");
        files.flush();
        CHECK(files.written());
        CHECK(file_text(folder.path / "run" / "run.json") == "{\"format\":1}\n");
        CHECK(file_text(folder.path / "run" / "logs" / "events.jsonl") == "a\nb\n");
        CHECK(fs::exists(folder.path / "run" / "empty.jsonl"));
        CHECK(file_text(folder.path / "run" / "empty.jsonl").empty());
        CHECK_THROWS_AS(files.line("other.jsonl", "c"), std::invalid_argument);
        CHECK_THROWS_AS(files.open("../outside.jsonl"), std::invalid_argument);
        files.open("run.json");
        files.flush();
        CHECK(file_text(folder.path / "run" / "run.json").empty());
    }
    CHECK(!fs::exists(folder.path / "outside.jsonl"));
}

TEST_CASE("line files write each line whole at once, so another program can read them (#1203)") {
    const TemporaryFolder folder("kinetra_lab_storage_line_files_whole");
    kinetra_lab::LineFiles files(folder.path);
    files.open("run.jsonl");
    std::string expected;
    for (const std::size_t length : {1u, 700u, 5000u, 20000u, 3u}) {
        const std::string text(length, 'x');
        files.line("run.jsonl", text);
        expected += text + '\n';
        CHECK(file_text(folder.path / "run.jsonl") == expected);
    }
}

TEST_CASE("line files refuse a folder or a file they cannot make") {
    const TemporaryFolder folder("kinetra_lab_storage_line_files_refused");
    put_file(folder.path / "file", "not a folder");
    CHECK_THROWS_AS(kinetra_lab::LineFiles{folder.path / "file" / "inside"}, std::runtime_error);
    kinetra_lab::LineFiles files(folder.path / "run");
    fs::create_directories(folder.path / "run" / "taken.jsonl");
    CHECK_THROWS_AS(files.open("taken.jsonl"), std::runtime_error);
}

TEST_CASE(
    "line files refuse an absolute name and an empty one, and write nothing outside their folder (#475)") {
    const TemporaryFolder folder("kinetra_lab_storage_line_files_names");
    kinetra_lab::LineFiles files(folder.path / "run");
    const auto outside = folder.path / "outside.jsonl";
    CHECK_THROWS_AS(files.open(outside.string()), std::invalid_argument);
    CHECK_THROWS_AS(files.open(""), std::invalid_argument);
    CHECK_THROWS_AS(files.line(outside.string(), "a"), std::invalid_argument);
    CHECK(!fs::exists(outside));
    CHECK(fs::is_empty(folder.path / "run"));
}

TEST_CASE(
    "line files keep the other files when one is opened again, and each line goes to its own file (#475)") {
    const TemporaryFolder folder("kinetra_lab_storage_line_files_reopen");
    kinetra_lab::LineFiles files(folder.path);
    files.open("a.jsonl");
    files.open("b.jsonl");
    files.line("a.jsonl", "a first line, longer than the next");
    files.line("b.jsonl", "2");
    files.open("a.jsonl");
    files.line("a.jsonl", "3");
    files.line("b.jsonl", "4");
    files.flush();
    CHECK(file_text(folder.path / "a.jsonl") == "3\n");
    CHECK(file_text(folder.path / "b.jsonl") == "2\n4\n");
    CHECK(files.written());
}

TEST_CASE("line files report a line the disk refused as not written (#475)") {
    if (!fs::exists("/dev/full"))
        return;
    const TemporaryFolder folder("kinetra_lab_storage_line_files_full");
    kinetra_lab::LineFiles files(folder.path);
    fs::create_symlink("/dev/full", folder.path / "full.jsonl");
    files.open("fine.jsonl");
    files.open("full.jsonl");
    files.line("fine.jsonl", "kept");
    files.line("full.jsonl", "refused");
    files.flush();
    CHECK(!files.written());
    CHECK(file_text(folder.path / "fine.jsonl") == "kept\n");
}

TEST_CASE("a folder store reads a missing entry as none, and an entry it cannot examine as an error") {
    const TemporaryFolder folder("kinetra_lab_storage_read_errors");
    FolderStore store(folder.path);
    put_file(folder.path / "dotio", "a file");
    CHECK(!store.read("dotio/record.json"));
    std::error_code error;
    fs::create_symlink("loop.json", folder.path / "loop.json", error);
    if (!error) {
        CHECK_THROWS_AS((void)store.read("loop.json"), std::runtime_error);
        CHECK_THROWS_AS((void)test_format().read(store, "loop.json", nullptr), std::runtime_error);
    }
}

TEST_CASE("a web store keeps entry a/b as the page's key kinetra-lab/a/b and leaves other keys alone") {
    const auto keys = std::make_shared<FakePageStorage::Keys>(FakePageStorage::Keys{
        {"other-app", "theirs"},
        {"kinetra-lab", "no entry"},
        {"kinetra-labs/a", "no entry"},
        {"kinetra-lab/Bad Name", "no entry"},
        {"kinetra-lab/a/b.tmp", "no entry"},
    });
    const auto before = *keys;
    const auto store = web_store(keys);
    CHECK(store->entries().empty());
    CHECK(store->write("dotio/record.json", "{\"best\": 1}"));
    CHECK(keys->at("kinetra-lab/dotio/record.json") == "{\"best\": 1}");
    (*keys)["kinetra-lab/settings.json"] = "{}";
    CHECK(store->read("settings.json") == "{}");
    CHECK(store->entries() == std::vector<StoreEntry>{{"dotio/record.json", 11}, {"settings.json", 2}});
    store->remove("dotio/record.json");
    store->remove("settings.json");
    CHECK(*keys == before);
    CHECK_THROWS_AS(WebStore{nullptr}, std::invalid_argument);
}

TEST_CASE(
    "a web store asks its page once to keep the data, and works the same whatever the answer is (#475)") {
    using kinetra_lab::Keeping;
    const auto answer = std::make_shared<kinetra_lab::testing::KeepAnswer>();
    const auto keys = std::make_shared<FakePageStorage::Keys>();
    WebStore store(std::make_unique<FakePageStorage>(keys, 1 << 20, answer));
    CHECK(answer->asked == 1);
    CHECK(store.keeping() == Keeping::unknown);
    for (const auto keeping : {Keeping::unknown, Keeping::may_clear, Keeping::kept}) {
        CAPTURE(static_cast<int>(keeping));
        answer->keeping = keeping;
        CHECK(store.keeping() == keeping);
        CHECK(store.write("settings.json", "{}"));
        CHECK(store.read("settings.json") == "{}");
        CHECK(store.entries() == std::vector<StoreEntry>{{"settings.json", 2}});
        store.remove("settings.json");
        CHECK(keys->empty());
    }
    CHECK(answer->asked == 1);
}

TEST_CASE("the bytes a store keeps are those of its own entries (#475)") {
    const TemporaryFolder folder("kinetra-lab-kept-bytes");
    for (const auto &store : stores(folder)) {
        CHECK(kinetra_lab::kept_bytes(*store) == 0);
        REQUIRE(store->write("a.txt", "12345"));
        REQUIRE(store->write("b/c.txt", "\xc3\xbc"));
        CHECK(kinetra_lab::kept_bytes(*store) == 7);
        store->remove("a.txt");
        CHECK(kinetra_lab::kept_bytes(*store) == 2);
    }
    const auto shared =
        web_store(std::make_shared<FakePageStorage::Keys>(FakePageStorage::Keys{{"other-app", "theirs"}}));
    CHECK(kinetra_lab::kept_bytes(*shared) == 0);
}

TEST_CASE("a web store keeps any UTF-8 text, NULs included, and refuses other bytes") {
    const auto store = web_store(std::make_shared<FakePageStorage::Keys>());
    const std::string text = std::string("a\0b \xc3\xbc \xe2\x9c\x93 \xf0\x9f\x8e\xb2", 15);
    CHECK(store->write("text.txt", text));
    CHECK(store->read("text.txt") == text);
    for (const std::string bytes : {"\xff", "\xc3", "\xc0\xaf", "\xe0\x80\xaf", "\xed\xa0\x80",
                                    "\xf4\x90\x80\x80", "\xf8\x88\x80\x80\x80", "a\x80"}) {
        CHECK_FALSE(store->write("text.txt", bytes));
        CHECK(store->read("text.txt") == text);
    }
}

TEST_CASE("a web store keeps the characters at the edges of UTF-8 and refuses one that is cut off (#475)") {
    const auto store = web_store(std::make_shared<FakePageStorage::Keys>());
    for (const std::string text : {"", "\x7f", "\xc2\x80", "\xdf\xbf", "\xe0\xa0\x80", "\xed\x9f\xbf",
                                   "\xee\x80\x80", "\xf0\x90\x80\x80", "\xf4\x8f\xbf\xbf"}) {
        CHECK(store->write("text.txt", text));
        CHECK(store->read("text.txt") == text);
    }
    CHECK(store->write("text.txt", "kept"));
    for (const std::string cut : {"a\xe2\x82", "a\xf0\x9f\x98", "\xe2\x82 ", "\xf0\x9f\x98 "}) {
        CHECK_FALSE(store->write("text.txt", cut));
        CHECK(store->read("text.txt") == "kept");
    }
}

TEST_CASE("the memory and folder stores keep any bytes, which a web store refuses (#475)") {
    const auto picture = every_byte();
    const TemporaryFolder folder("kinetra-lab-bytes");
    FolderStore on_disk(folder.path);
    MemoryStore in_memory;
    for (Store *store : {static_cast<Store *>(&on_disk), static_cast<Store *>(&in_memory)}) {
        CHECK(store->write("gifs/a.gif", picture));
        CHECK(store->read("gifs/a.gif") == picture);
        CHECK(store->entries() == std::vector<StoreEntry>{{"gifs/a.gif", picture.size()}});
        CHECK(kinetra_lab::export_bundle(*store).skipped == std::vector<std::string>{"gifs/a.gif"});
    }
    CHECK(file_text(folder.path / "gifs" / "a.gif") == picture);

    const auto web = web_store(std::make_shared<FakePageStorage::Keys>());
    CHECK_FALSE(web->write("gifs/a.gif", picture));
    CHECK_FALSE(web->read("gifs/a.gif"));
    CHECK(web->write("gifs/a.gif", "text"));
    CHECK_FALSE(kinetra_lab::write_within(*web, kinetra_lab::budgets::gifs(), "gifs/a.gif", picture));
    CHECK(web->read("gifs/a.gif") == "text");
}

TEST_CASE("a full web store refuses a write without throwing and keeps the old entry") {
    const auto keys = std::make_shared<FakePageStorage::Keys>();
    const auto store = web_store(keys, 61);
    CHECK(store->write("test.json", "old"));
    CHECK(!store->write("test.json", std::string(41, 'x')));
    CHECK(store->read("test.json") == "old");
    CHECK(store->write("test.json", std::string(40, 'x')));

    store->write("test.json", "not json");
    CHECK(!test_format().write(*store, "test.json", {{"title", std::string(60, 'x')}}));
    CHECK(store->read("test.json") == "not json");
    CHECK(!store->read("test.json.unreadable"));
    CHECK(test_format().read(*store, "test.json", nullptr).status == Document::Read::unreadable);
    CHECK(store->read("test.json") == "not json");
}

TEST_CASE("a document survives a write and a read in the current version") {
    const TemporaryFolder folder("kinetra_lab_storage_document");
    const auto format = test_format();
    CHECK(format.format() == "lab.test");
    CHECK(format.version() == 2);
    const nlohmann::json data{{"title", "a"}, {"scores", {1, 2, 3}}};
    for (const auto &store : stores(folder)) {
        const auto fresh = format.read(*store, "test.json", {{"title", "default"}});
        CHECK(fresh.status == Document::Read::fresh);
        CHECK(fresh.data == nlohmann::json{{"title", "default"}});

        CHECK(format.write(*store, "test.json", data));
        const auto text = store->read("test.json");
        REQUIRE(text);
        CHECK(text->starts_with("{\n  \"format\": \"lab.test\",\n  \"version\": 2,\n  \"data\": "));
        const auto result = format.read(*store, "test.json", nullptr);
        CHECK(result.status == Document::Read::read);
        CHECK(result.data == data);
    }
}

TEST_CASE("an older document is migrated on read and written back in the current version") {
    MemoryStore store;
    const auto format = test_format();
    store.write("test.json", stored("lab.test", 1, {{"name", "old"}}));
    const auto result = format.read(store, "test.json", nullptr);
    CHECK(result.status == Document::Read::migrated);
    CHECK(result.data == nlohmann::json{{"title", "old"}});
    CHECK(store.read("test.json") == stored("lab.test", 1, {{"name", "old"}}));
    CHECK(format.write(store, "test.json", result.data));
    const auto again = format.read(store, "test.json", nullptr);
    CHECK(again.status == Document::Read::read);
    CHECK(again.data == nlohmann::json{{"title", "old"}});
}

TEST_CASE("a newer document gives the fallback and is never overwritten") {
    MemoryStore store;
    const auto format = test_format();
    const auto newer = stored("lab.test", 3, {{"title", "from a newer build"}, {"colour", "red"}});
    store.write("test.json", newer);
    const auto result = format.read(store, "test.json", {{"title", "default"}});
    CHECK(result.status == Document::Read::newer);
    CHECK(result.data == nlohmann::json{{"title", "default"}});
    CHECK(!format.write(store, "test.json", result.data));
    CHECK(store.read("test.json") == newer);
    CHECK(store.entries().size() == 1);
}

TEST_CASE("a version past what a signed 64-bit number holds is newer, not unreadable") {
    MemoryStore store;
    const std::string huge = R"({"format": "lab.test", "version": 18446744073709551615, "data": {}})";
    store.write("test.json", huge);
    CHECK(test_format().read(store, "test.json", nullptr).status == Document::Read::newer);
    CHECK(!test_format().write(store, "test.json", {{"title", "x"}}));
    CHECK(store.read("test.json") == huge);
}

TEST_CASE("a write without a read before it sets an unreadable entry aside too") {
    MemoryStore store;
    store.write("test.json", "not json");
    CHECK(test_format().write(store, "test.json", {{"title", "new"}}));
    CHECK(store.read("test.json.unreadable") == "not json");
    CHECK(test_format().read(store, "test.json", nullptr).data == nlohmann::json{{"title", "new"}});
}

TEST_CASE("an unreadable document is set aside, the latest one kept, and the fallback returned") {
    const TemporaryFolder folder("kinetra_lab_storage_unreadable");
    const auto format = test_format();
    for (const auto &store : stores(folder)) {
        store->write("test.json", R"({"format": "lab.test", "vers)");
        const auto truncated = format.read(*store, "test.json", {{"title", "default"}});
        CHECK(truncated.status == Document::Read::unreadable);
        CHECK(truncated.data == nlohmann::json{{"title", "default"}});
        CHECK(!store->read("test.json"));
        CHECK(store->read("test.json.unreadable") == R"({"format": "lab.test", "vers)");

        const auto other = stored("lab.other", 1, {{"title", "x"}});
        store->write("test.json", other);
        CHECK(format.read(*store, "test.json", nullptr).status == Document::Read::unreadable);
        CHECK(store->read("test.json.unreadable") == other);
        CHECK(store->entries() == std::vector<StoreEntry>{{"test.json.unreadable", other.size()}});

        for (const auto &text :
             {std::string(R"({"format": "lab.test", "version": 2})"), stored("lab.test", 0, {}),
              stored("lab.test", 1, {{"no name", 1}}), std::string("[]")}) {
            store->write("test.json", text);
            CHECK_MESSAGE(format.read(*store, "test.json", nullptr).status == Document::Read::unreadable,
                          text);
            CHECK(store->read("test.json.unreadable") == text);
        }
        CHECK(format.write(*store, "test.json", {{"title", "new"}}));
        CHECK(format.read(*store, "test.json", nullptr).status == Document::Read::read);
    }
}

TEST_CASE("an export imported into an empty store gives the same entries, byte for byte") {
    const TemporaryFolder folder("kinetra_lab_storage_export");
    for (const auto &source : stores(folder)) {
        source->write("settings.json", stored("kinetra-lab.settings", 1, {{"calm", true}}));
        source->write("evo/worlds/meadow.txt", "line one\r\nline \"two\"\t\xc3\xa9\n");
        source->write("dotio/record.json", "");
        const auto bundle = kinetra_lab::export_bundle(*source);
        CHECK(bundle.entries == source->entries());
        CHECK(bundle.skipped.empty());
        const auto document = nlohmann::json::parse(bundle.text);
        CHECK(document["format"] == "kinetra-lab.export");
        CHECK(document["version"] == 1);

        MemoryStore target;
        const auto result = kinetra_lab::import_bundle(target, bundle.text);
        CHECK(result.status == kinetra_lab::ImportResult::Status::imported);
        CHECK(target.entries() == source->entries());
        for (const auto &entry : source->entries())
            CHECK(target.read(entry.name) == source->read(entry.name));
        CHECK(result.added ==
              std::vector<std::string>{"dotio/record.json", "evo/worlds/meadow.txt", "settings.json"});
        CHECK(result.replaced.empty());
        CHECK(result.message == "Imported 3 entries: 0 replaced, 3 new.");
    }
}

TEST_CASE("an export leaves out the bundle file, set-aside copies and text that is not UTF-8") {
    MemoryStore store;
    store.write("settings.json", "{}");
    store.write(std::string(kinetra_lab::export_entry), "an earlier export");
    store.write("dotio/record.json.unreadable", "broken");
    store.write("replay.bin", std::string("\xff\x00\x01", 3));
    const auto bundle = kinetra_lab::export_bundle(store);
    CHECK(bundle.entries == std::vector<StoreEntry>{{"settings.json", 2}});
    CHECK(bundle.skipped == std::vector<std::string>{"replay.bin"});
    CHECK(nlohmann::json::parse(bundle.text)["data"]["entries"].size() == 1);
}

TEST_CASE("an import replaces entries of the same name and keeps the others") {
    MemoryStore source;
    source.write("settings.json", "new settings");
    source.write("dotio/record.json", "new record");
    MemoryStore target;
    target.write("settings.json", "old settings");
    target.write("demo/scenes/maze.json", "my maze");
    const auto result = kinetra_lab::import_bundle(target, kinetra_lab::export_bundle(source).text);
    CHECK(result.replaced == std::vector<std::string>{"settings.json"});
    CHECK(result.added == std::vector<std::string>{"dotio/record.json"});
    CHECK(result.message == "Imported 2 entries: 1 replaced, 1 new.");
    CHECK(target.read("settings.json") == "new settings");
    CHECK(target.read("dotio/record.json") == "new record");
    CHECK(target.read("demo/scenes/maze.json") == "my maze");
}

TEST_CASE("an import of a newer bundle, or of what is no bundle, is refused and changes nothing") {
    MemoryStore store;
    store.write("settings.json", "mine");
    const auto refused = [&store](const std::string &text, kinetra_lab::ImportResult::Status status) {
        const auto result = kinetra_lab::import_bundle(store, text);
        CHECK(result.status == status);
        CHECK(result.added.empty());
        CHECK(result.replaced.empty());
        CHECK(!result.message.empty());
        CHECK(store.entries() == std::vector<StoreEntry>{{"settings.json", 4}});
        CHECK(store.read("settings.json") == "mine");
        return result.message;
    };
    using Status = kinetra_lab::ImportResult::Status;
    const nlohmann::json entries = {{"entries", {{"settings.json", "theirs"}}}};
    CHECK(refused(stored("kinetra-lab.export", 2, entries), Status::newer) ==
          "This export is from a newer Kinetra-Lab: update this one to import it. Nothing was imported.");
    refused(R"({"format": "kinetra-lab.export", "version": 18446744073709551615, "data": {}})",
            Status::newer);
    CHECK(refused("{\"format\": \"kinetra-lab.export\", \"vers", Status::unreadable) ==
          "This is not a Kinetra-Lab export: nothing was imported.");
    refused(stored("dotio.record", 1, entries), Status::unreadable);
    refused(stored("kinetra-lab.export", 0, entries), Status::unreadable);
    CHECK(refused(stored("kinetra-lab.export", 1, {{"entries", {1, 2}}}), Status::unreadable) ==
          "This export holds no entries: nothing was imported.");
    refused(stored("kinetra-lab.export", 1, nullptr), Status::unreadable);
}

TEST_CASE("an import leaves out names this build cannot keep, and says what had no room") {
    const auto keys = std::make_shared<FakePageStorage::Keys>();
    const auto store = web_store(keys, 21);
    const nlohmann::json entries = {{"entries",
                                     {{"a.json", "abc"},
                                      {"b.json", std::string(40, 'x')},
                                      {"../outside", "x"},
                                      {"kinetra-lab-data.json", "x"},
                                      {"c.json.unreadable", "x"},
                                      {"number.json", 4}}}};
    const auto result = kinetra_lab::import_bundle(*store, stored("kinetra-lab.export", 1, entries));
    CHECK(result.status == kinetra_lab::ImportResult::Status::imported);
    CHECK(result.added == std::vector<std::string>{"a.json"});
    CHECK(result.full == std::vector<std::string>{"b.json"});
    CHECK(result.skipped == std::vector<std::string>{"../outside", "c.json.unreadable",
                                                     "kinetra-lab-data.json", "number.json"});
    CHECK(result.message ==
          "Imported 1 entry: 0 replaced, 1 new. No room for 1 entry; they stay as they were. "
          "Left out 4 entries this build cannot keep.");
    CHECK(store->entries() == std::vector<StoreEntry>{{"a.json", 3}});
}

TEST_CASE("a date is the UTC day of a time") {
    using namespace std::chrono;
    CHECK(kinetra_lab::iso_date(sys_days{2026y / December / 12d}) == "2026-12-12");
    CHECK(kinetra_lab::iso_date(sys_days{2027y / January / 3d} + 23h + 59min) == "2027-01-03");
    CHECK(kinetra_lab::iso_date(system_clock::time_point{}) == "1970-01-01");
}

TEST_CASE("a time stamp is the UTC second of a time, valid in an entry name") {
    using namespace std::chrono;
    const auto stamp = kinetra_lab::time_stamp(sys_days{2026y / December / 17d} + 23h + 45min + 7s + 900ms);
    CHECK(stamp == "20261217-234507");
    CHECK(kinetra_lab::valid_entry_name("evo/worlds/" + stamp + ".world"));
    CHECK(kinetra_lab::time_stamp(system_clock::time_point{}) == "19700101-000000");
}

namespace {
std::vector<std::string> names(const kinetra_lab::Store &store) {
    std::vector<std::string> result;
    for (const auto &entry : store.entries())
        result.push_back(entry.name);
    return result;
}
}

TEST_CASE("a budget removes its family's oldest entries first, never a pinned one or another family's") {
    kinetra_lab::MemoryStore store;
    store.write("dotio/record.json", std::string(100, 'r'));
    for (const auto *name : {"r/1", "r/2", "r/3", "r/4"})
        store.write(name, std::string(10, 'x'));
    CHECK(kinetra_lab::trim(store, {"r/", 1000, 3, {}}) == std::vector<std::string>{"r/1"});
    CHECK(kinetra_lab::trim(store, {"r/", 25, 0, {"r/2"}}) == std::vector<std::string>{"r/3"});
    CHECK(names(store) == std::vector<std::string>{"dotio/record.json", "r/2", "r/4"});
    CHECK(kinetra_lab::trim(store, {"r/", 20, 2, {}}).empty());
    CHECK(kinetra_lab::trim(store, {"r/", 5, 0, {"r/2"}}, "r/4").empty());
    CHECK(names(store).size() == 3);
}

TEST_CASE("a write within a budget makes room for itself and refuses what can never fit") {
    kinetra_lab::MemoryStore store;
    const kinetra_lab::Budget budget{"evo/", 25, 0, {}};
    CHECK(kinetra_lab::write_within(store, budget, "evo/a", std::string(10, 'a')));
    CHECK(kinetra_lab::write_within(store, budget, "evo/b", std::string(10, 'b')));
    CHECK(kinetra_lab::write_within(store, budget, "evo/c", std::string(10, 'c')));
    CHECK(names(store) == std::vector<std::string>{"evo/b", "evo/c"});
    CHECK(kinetra_lab::write_within(store, budget, "evo/0", std::string(20, '0')));
    CHECK(names(store) == std::vector<std::string>{"evo/0"});
    CHECK_FALSE(kinetra_lab::write_within(store, budget, "evo/d", std::string(26, 'd')));
    CHECK(names(store) == std::vector<std::string>{"evo/0"});
    CHECK_THROWS_AS(kinetra_lab::write_within(store, budget, "dotio/x", "x"), std::invalid_argument);
}

TEST_CASE("the large entries' budgets are O4's advice") {
    using namespace kinetra_lab::budgets;
    CHECK(evo().prefix == "evo/");
    CHECK(evo().bytes == 200 * megabyte);
    CHECK(dotio_replays(true).bytes == 2 * megabyte);
    CHECK(dotio_replays(false, {"dotio/replays/best-hard"}).keep == 10);
    CHECK(dotio_replays(false, {"dotio/replays/best-hard"}).pinned.size() == 1);
}

TEST_CASE("past 50 GIFs or 200 MB the oldest GIF goes first, and other entries stay (#475)") {
    const auto budget = kinetra_lab::budgets::gifs();
    CHECK(budget.prefix == "gifs/");
    CHECK(budget.bytes == 200 * kinetra_lab::budgets::megabyte);
    CHECK(budget.keep == 50);
    const auto name = [](int number) { return "gifs/" + std::to_string(1000 + number) + ".gif"; };
    MemoryStore store;
    CHECK(store.write("evo/old.txt", "x"));
    for (int number = 0; number < 50; ++number)
        CHECK(kinetra_lab::write_within(store, budget, name(number), every_byte()));
    CHECK(store.entries().size() == 51);
    CHECK(kinetra_lab::write_within(store, budget, name(50), every_byte()));
    CHECK(store.entries().size() == 51);
    CHECK_FALSE(store.read(name(0)));
    CHECK(store.read(name(1)));

    MemoryStore large;
    auto lowered = budget;
    lowered.bytes = 2000;
    const std::string half(lowered.bytes / 2, 'x');
    for (int number = 0; number < 3; ++number)
        CHECK(kinetra_lab::write_within(large, lowered, name(number), half));
    CHECK(large.entries() == std::vector<StoreEntry>{{name(1), half.size()}, {name(2), half.size()}});
    CHECK_FALSE(kinetra_lab::write_within(large, lowered, name(3), std::string(lowered.bytes + 1, 'x')));
    CHECK(large.entries().size() == 2);
}

namespace {
class SizesStore final : public kinetra_lab::Store {
  public:
    explicit SizesStore(std::map<std::string, std::size_t> sizes) : sizes_(std::move(sizes)) {}

  private:
    [[nodiscard]] std::optional<std::string> load(const std::string &) const override { return std::nullopt; }
    bool save(const std::string &, std::string_view) override { return false; }
    void erase(const std::string &name) override { sizes_.erase(name); }
    [[nodiscard]] std::vector<StoreEntry> list() const override {
        std::vector<StoreEntry> result;
        for (const auto &[name, size] : sizes_)
            result.push_back({name, size});
        return result;
    }

    std::map<std::string, std::size_t> sizes_;
};
}

TEST_CASE("GIFs of exactly 200 MB together stay, and one byte more removes only the oldest (#1779)") {
    using kinetra_lab::budgets::megabyte;
    const auto budget = kinetra_lab::budgets::gifs();
    SizesStore full(
        {{"evo/line", 300 * megabyte}, {"gifs/1.gif", 100 * megabyte}, {"gifs/2.gif", 100 * megabyte}});
    CHECK(kinetra_lab::trim(full, budget).empty());
    CHECK(names(full) == std::vector<std::string>{"evo/line", "gifs/1.gif", "gifs/2.gif"});

    SizesStore over({{"evo/line", 300 * megabyte},
                     {"gifs/1.gif", 1},
                     {"gifs/2.gif", 100 * megabyte},
                     {"gifs/3.gif", 100 * megabyte}});
    CHECK(kinetra_lab::trim(over, budget) == std::vector<std::string>{"gifs/1.gif"});
    CHECK(names(over) == std::vector<std::string>{"evo/line", "gifs/2.gif", "gifs/3.gif"});
}

TEST_CASE("GIFs past both limits go oldest first until they are within both (#1779)") {
    using kinetra_lab::budgets::megabyte;
    const auto budget = kinetra_lab::budgets::gifs();
    const auto name = [](int number) { return "gifs/" + std::to_string(1000 + number) + ".gif"; };
    const auto gifs = [&name](std::size_t size) {
        std::map<std::string, std::size_t> sizes;
        for (int number = 0; number < 52; ++number)
            sizes[name(number)] = size;
        return sizes;
    };
    SizesStore many(gifs(4 * megabyte));
    CHECK(kinetra_lab::trim(many, budget) == std::vector<std::string>{name(0), name(1)});
    SizesStore heavy(gifs(5 * megabyte));
    CHECK(kinetra_lab::trim(heavy, budget).size() == 12);
    CHECK(heavy.entries().size() == 40);
    CHECK(heavy.entries().front() == StoreEntry{name(12), 5 * megabyte});
}

TEST_CASE("time stamps sort by name as their times sort, across a year and before 1970") {
    using namespace std::chrono;
    const auto new_year = sys_days{2027y / January / 1d};
    CHECK(kinetra_lab::time_stamp(new_year - 1s) == "20261231-235959");
    CHECK(kinetra_lab::time_stamp(new_year) == "20270101-000000");
    CHECK(kinetra_lab::time_stamp(new_year - 1s) < kinetra_lab::time_stamp(new_year));
    CHECK(kinetra_lab::time_stamp(sys_days{2028y / February / 29d} + 12h) == "20280229-120000");
    CHECK(kinetra_lab::time_stamp(system_clock::time_point{} - 1ms) == "19691231-235959");
}

TEST_CASE("a limit that says what it counts leaves every other file alone, and orders names by number") {
    kinetra_lab::MemoryStore store;
    for (const char *name : {"r/9.json", "r/10.json", "r/11.json"})
        REQUIRE(store.write(name, "0123456789"));
    REQUIRE(store.write("r/1.txt", std::string(1000, 'x')));
    kinetra_lab::Budget budget{"r/", 25, 0, {}};
    budget.counted = [](const kinetra_lab::StoreEntry &entry) { return entry.name.ends_with(".json"); };
    CHECK(kinetra_lab::trim(store, budget) == std::vector<std::string>{"r/9.json"});
    CHECK(store.read("r/1.txt"));
    CHECK(kinetra_lab::older_entry("r/9.json", "r/10.json"));
    CHECK_FALSE(kinetra_lab::older_entry("r/10.json", "r/9.json"));
}

TEST_CASE("a budget's bytes and count are bounds it may reach, and a count of 0 bounds nothing") {
    kinetra_lab::MemoryStore store;
    for (const auto *name : {"r/1", "r/2", "r/3"})
        store.write(name, std::string(10, 'x'));
    CHECK(kinetra_lab::trim(store, {"r/", 30, 3, {}}).empty());
    CHECK(kinetra_lab::trim(store, {"r/", 30, 0, {}}).empty());
    CHECK(names(store).size() == 3);
    CHECK(kinetra_lab::trim(store, {"r/", 29, 0, {}}) == std::vector<std::string>{"r/1"});
    store.write("r/1", std::string(10, 'x'));
    CHECK(kinetra_lab::trim(store, {"r/", 10, 0, {}}) == std::vector<std::string>{"r/1", "r/2"});
    CHECK(names(store) == std::vector<std::string>{"r/3"});
}

TEST_CASE("a budget's family is the entries under its prefix, not those whose names merely begin alike") {
    kinetra_lab::MemoryStore store;
    store.write("evo", "e");
    store.write("evolution/old", std::string(50, 'o'));
    store.write("evo/a", std::string(10, 'a'));
    store.write("evo/b", std::string(10, 'b'));
    CHECK(kinetra_lab::trim(store, {"evo/", 20, 0, {}}).empty());
    CHECK(names(store) == std::vector<std::string>{"evo", "evo/a", "evo/b", "evolution/old"});
}

TEST_CASE(
    "a write within a budget of exactly its size stays, and replacing an entry counts its new size only") {
    kinetra_lab::MemoryStore store;
    const kinetra_lab::Budget budget{"evo/", 20, 0, {}};
    CHECK(kinetra_lab::write_within(store, budget, "evo/a", std::string(5, 'a')));
    CHECK(kinetra_lab::write_within(store, budget, "evo/b", std::string(15, 'b')));
    CHECK(names(store) == std::vector<std::string>{"evo/a", "evo/b"});
    CHECK(kinetra_lab::write_within(store, budget, "evo/b", std::string(15, 'B')));
    CHECK(names(store) == std::vector<std::string>{"evo/a", "evo/b"});
    CHECK(store.read("evo/b") == std::string(15, 'B'));
    CHECK(kinetra_lab::write_within(store, budget, "evo/c", std::string(20, 'c')));
    CHECK(names(store) == std::vector<std::string>{"evo/c"});
}

namespace {
class FullStore final : public kinetra_lab::Store {
  public:
    std::map<std::string, std::string> kept;

  private:
    [[nodiscard]] std::optional<std::string> load(const std::string &name) const override {
        const auto found = kept.find(name);
        return found == kept.end() ? std::nullopt : std::optional<std::string>(found->second);
    }
    bool save(const std::string &, std::string_view) override { return false; }
    void erase(const std::string &name) override { kept.erase(name); }
    [[nodiscard]] std::vector<StoreEntry> list() const override {
        std::vector<StoreEntry> result;
        for (const auto &[name, text] : kept)
            result.push_back({name, text.size()});
        return result;
    }
};
}

TEST_CASE("a write within a budget that the backend has no room for removes nothing") {
    FullStore store;
    store.kept = {{"evo/a", std::string(10, 'a')}, {"evo/b", std::string(10, 'b')}};
    CHECK_FALSE(kinetra_lab::write_within(store, {"evo/", 15, 0, {}}, "evo/c", "c"));
    CHECK_FALSE(kinetra_lab::write_within(store, {"evo/", 15, 1, {}}, "evo/a", "a"));
    CHECK(names(store) == std::vector<std::string>{"evo/a", "evo/b"});
    CHECK(store.read("evo/a") == std::string(10, 'a'));
}

namespace {
kinetra_lab::EnvironmentVariable environment(std::map<std::string, std::string> variables) {
    return [variables = std::move(variables)](const char *name) -> std::optional<std::string> {
        const auto found = variables.find(name);
        if (found == variables.end())
            return std::nullopt;
        return found->second;
    };
}
}

TEST_CASE("the data folder is APPDATA's on Windows and XDG's elsewhere, with HOME's as the fallback") {
    using kinetra_lab::data_folder;
    CHECK(data_folder(true, environment({{"APPDATA", "C:/Users/a/AppData/Roaming"}, {"HOME", "/home/a"}})) ==
          fs::path("C:/Users/a/AppData/Roaming") / "Kinetra-Lab");
    CHECK(data_folder(true, environment({{"APPDATA", "C:/Users/Zo\u00eb/AppData/Roaming"}}))
              .generic_u8string() == u8"C:/Users/Zo\u00eb/AppData/Roaming/Kinetra-Lab");
    CHECK(data_folder(true, environment({{"HOME", "/home/a"}})).empty());
    CHECK(data_folder(true, environment({{"APPDATA", ""}})).empty());

    CHECK(data_folder(false, environment({{"XDG_DATA_HOME", "/data"}, {"HOME", "/home/a"}})) ==
          fs::path("/data") / "kinetra-lab");
    CHECK(data_folder(false, environment({{"HOME", "/home/a"}, {"APPDATA", "C:/x"}})) ==
          fs::path("/home/a") / ".local" / "share" / "kinetra-lab");
    CHECK(data_folder(false, environment({{"XDG_DATA_HOME", ""}, {"HOME", "/home/a"}})) ==
          fs::path("/home/a") / ".local" / "share" / "kinetra-lab");
    CHECK(data_folder(false, environment({{"XDG_DATA_HOME", "data"}, {"HOME", "/home/a"}})) ==
          fs::path("/home/a") / ".local" / "share" / "kinetra-lab");
    CHECK(data_folder(false, environment({{"HOME", ""}})).empty());
    CHECK(data_folder(false, environment({})).empty());
}

TEST_CASE("the downloads folder is the profile's on Windows and XDG's or HOME's elsewhere (#477)") {
    using kinetra_lab::downloads_folder;
    const kinetra_lab::TextOfFile no_file = [](const fs::path &) { return std::optional<std::string>{}; };
    CHECK(downloads_folder(true, environment({{"USERPROFILE", "C:/Users/a"}, {"HOME", "/home/a"}}),
                           no_file) == fs::path("C:/Users/a") / "Downloads");
    CHECK(downloads_folder(true, environment({{"HOME", "/home/a"}}), no_file).empty());
    CHECK(downloads_folder(false, environment({{"XDG_DOWNLOAD_DIR", "/down"}, {"HOME", "/home/a"}}),
                           no_file) == fs::path("/down"));
    CHECK(downloads_folder(false, environment({{"XDG_DOWNLOAD_DIR", "down"}, {"HOME", "/home/a"}}),
                           no_file) == fs::path("/home/a") / "Downloads");
    CHECK(downloads_folder(false, environment({{"HOME", ""}}), no_file).empty());
}

TEST_CASE("on Linux the downloads folder is the one the desktop names in user-dirs.dirs (#1129)") {
    using kinetra_lab::downloads_folder;
    const std::string user_dirs = "# written by xdg-user-dirs-update\n"
                                  "XDG_DESKTOP_DIR=\"$HOME/Bureaublad\"\n"
                                  "XDG_DOWNLOAD_DIR=\"$HOME/Hente \\\"nu\\\"\"\n";
    std::vector<fs::path> asked;
    const kinetra_lab::TextOfFile config = [&asked, &user_dirs](const fs::path &path) {
        asked.push_back(path);
        return std::optional<std::string>(user_dirs);
    };
    CHECK(downloads_folder(false, environment({{"HOME", "/home/a"}}), config) ==
          fs::path("/home/a") / "Hente \"nu\"");
    CHECK(asked.back() == fs::path("/home/a/.config/user-dirs.dirs"));
    CHECK(downloads_folder(false, environment({{"HOME", "/home/a"}, {"XDG_CONFIG_HOME", "/etc/a"}}),
                           config) == fs::path("/home/a") / "Hente \"nu\"");
    CHECK(asked.back() == fs::path("/etc/a/user-dirs.dirs"));
    CHECK(downloads_folder(false, environment({{"HOME", "/home/a"}, {"XDG_DOWNLOAD_DIR", "/down"}}),
                           config) == fs::path("/down"));

    using kinetra_lab::user_dirs_download;
    const fs::path home("/home/a");
    CHECK(user_dirs_download("XDG_DOWNLOAD_DIR=\"/mnt/files\"\n", home) == fs::path("/mnt/files"));
    CHECK(user_dirs_download("XDG_DOWNLOAD_DIR=\"$HOME/\"", home) == home);
    CHECK(user_dirs_download("XDG_DOWNLOAD_DIR=\"$HOME/a\"\nXDG_DOWNLOAD_DIR=\"$HOME/b\"\n", home) ==
          home / "b");
    CHECK_FALSE(user_dirs_download("# XDG_DOWNLOAD_DIR=\"/mnt\"\n", home));
    CHECK_FALSE(user_dirs_download("XDG_DOWNLOAD_DIR=\"files\"\n", home));
    CHECK_FALSE(user_dirs_download("XDG_DOWNLOAD_DIR=\"$HOMEWORK/a\"\n", home));
    CHECK_FALSE(user_dirs_download("XDG_DOWNLOAD_DIR=\"/mnt", home));
    CHECK_FALSE(user_dirs_download("XDG_DOWNLOAD_DIR=\"$HOME/a\"", {}));
    CHECK(downloads_folder(false, environment({{"HOME", "/home/a"}}), [](const fs::path &) {
              return std::optional<std::string>("XDG_DOWNLOAD_DIR=\"x\"");
          }) == fs::path("/home/a") / "Downloads");
}

TEST_CASE("on Windows the downloads folder never comes from a user-dirs.dirs file (#1129)") {
    std::vector<fs::path> asked;
    const kinetra_lab::TextOfFile config = [&asked](const fs::path &path) {
        asked.push_back(path);
        return std::optional<std::string>("XDG_DOWNLOAD_DIR=\"/mnt/files\"\n");
    };
    CHECK(kinetra_lab::downloads_folder(true,
                                        environment({{"USERPROFILE", "C:/Users/a"}, {"HOME", "/home/a"}}),
                                        config) == fs::path("C:/Users/a") / "Downloads");
    CHECK(asked.empty());
}

TEST_CASE("a relative or empty XDG_CONFIG_HOME reads user-dirs.dirs from HOME's .config (#1129)") {
    std::vector<fs::path> asked;
    const kinetra_lab::TextOfFile config = [&asked](const fs::path &path) {
        asked.push_back(path);
        return std::optional<std::string>("XDG_DOWNLOAD_DIR=\"$HOME/Files\"\n");
    };
    CHECK(kinetra_lab::downloads_folder(false, environment({{"HOME", "/home/a"}, {"XDG_CONFIG_HOME", "cfg"}}),
                                        config) == fs::path("/home/a") / "Files");
    CHECK(asked.back() == fs::path("/home/a/.config/user-dirs.dirs"));
    CHECK(kinetra_lab::downloads_folder(false, environment({{"HOME", "/home/a"}, {"XDG_CONFIG_HOME", ""}}),
                                        config) == fs::path("/home/a") / "Files");
    CHECK(asked.back() == fs::path("/home/a/.config/user-dirs.dirs"));
}

TEST_CASE("without HOME an absolute XDG_CONFIG_HOME still names the downloads folder, and without both none "
          "is read (#1129)") {
    std::vector<fs::path> asked;
    const kinetra_lab::TextOfFile config = [&asked](const fs::path &path) {
        asked.push_back(path);
        return std::optional<std::string>("XDG_DOWNLOAD_DIR=\"/mnt/files\"\nXDG_DOWNLOAD_DIR=\"$HOME/x\"\n");
    };
    CHECK(kinetra_lab::downloads_folder(false, environment({{"XDG_CONFIG_HOME", "/etc/a"}}), config) ==
          fs::path("/mnt/files"));
    CHECK(asked.back() == fs::path("/etc/a/user-dirs.dirs"));
    asked.clear();
    CHECK(kinetra_lab::downloads_folder(false, environment({}), config).empty());
    CHECK(asked.empty());
}

TEST_CASE("a later line that names no usable folder keeps the earlier one in user-dirs.dirs (#1129)") {
    using kinetra_lab::user_dirs_download;
    const fs::path home("/home/a");
    CHECK(user_dirs_download("XDG_DOWNLOAD_DIR=\"$HOME/a\"\nXDG_DOWNLOAD_DIR=\"files\"\n", home) ==
          home / "a");
    CHECK(user_dirs_download("XDG_DOWNLOAD_DIR=\"$HOME/a\"\nXDG_DOWNLOAD_DIR=\"/mnt\n", home) == home / "a");
    CHECK(user_dirs_download("XDG_DOWNLOAD_DIR=\"$HOME/a\"\nXDG_DOWNLOAD_DIR=\"\"\n", home) == home / "a");
    CHECK_FALSE(user_dirs_download("XDG_DOWNLOAD_DIR=\"\"\n", home));
    CHECK(kinetra_lab::downloads_folder(false, environment({{"HOME", "/home/a"}}), [](const fs::path &) {
              return std::optional<std::string>("XDG_DOWNLOAD_DIR=\"\"\n");
          }) == fs::path("/home/a") / "Downloads");
}

TEST_CASE("user-dirs.dirs takes a bare $HOME, an escaped backslash and Windows line ends (#1129)") {
    using kinetra_lab::user_dirs_download;
    const fs::path home("/home/a");
    CHECK(user_dirs_download("XDG_DOWNLOAD_DIR=\"$HOME\"\n", home) == home);
    CHECK(user_dirs_download("XDG_DOWNLOAD_DIR=\"$HOME/a\\\\b\"\n", home) == home / "a\\b");
    CHECK(user_dirs_download("XDG_DOWNLOAD_DIR=\"$HOME/Files\"\r\nXDG_MUSIC_DIR=\"$HOME/Music\"\r\n", home) ==
          home / "Files");
    CHECK_FALSE(user_dirs_download("XDG_DOWNLOAD_DIRS=\"/mnt\"\n", home));
}

#ifndef _WIN32
TEST_CASE("the downloads folder reads the real user-dirs.dirs under XDG_CONFIG_HOME (#1129)") {
    TemporaryFolder folder("kinetra-lab-user-dirs");
    fs::create_directories(folder.path / "config");
    std::ofstream(folder.path / "config" / "user-dirs.dirs") << "XDG_DOWNLOAD_DIR=\"$HOME/Hente\"\n";
    const auto saved = [](const char *name) -> std::optional<std::string> {
        const char *value = std::getenv(name);
        return value ? std::optional<std::string>(value) : std::nullopt;
    };
    const auto home = saved("HOME");
    const auto config_home = saved("XDG_CONFIG_HOME");
    const auto download = saved("XDG_DOWNLOAD_DIR");
    ::setenv("HOME", folder.path.c_str(), 1);
    ::setenv("XDG_CONFIG_HOME", (folder.path / "config").c_str(), 1);
    ::unsetenv("XDG_DOWNLOAD_DIR");
    const auto found = kinetra_lab::downloads_folder();
    const auto restore = [](const char *name, const std::optional<std::string> &value) {
        if (value)
            ::setenv(name, value->c_str(), 1);
        else
            ::unsetenv(name);
    };
    restore("HOME", home);
    restore("XDG_CONFIG_HOME", config_home);
    restore("XDG_DOWNLOAD_DIR", download);
    CHECK(found == folder.path / "Hente");
}
#endif

TEST_CASE("a download never overwrites a file of the same name, and a text file reads back within its limit "
          "(#477)") {
    const TemporaryFolder folder("kinetra-lab-downloads");
    const auto first = kinetra_lab::save_download(folder.path / "Downloads", "run.txt", "one");
    const auto second = kinetra_lab::save_download(folder.path / "Downloads", "run.txt", "two");
    REQUIRE(first);
    REQUIRE(second);
    CHECK(*first == folder.path / "Downloads" / "run.txt");
    CHECK(*second == folder.path / "Downloads" / "run-2.txt");
    CHECK(file_text(*first) == "one");
    CHECK(file_text(*second) == "two");
    CHECK_FALSE(kinetra_lab::save_download({}, "run.txt", "x"));
    CHECK(kinetra_lab::read_text_file(*second, 3) == "two");
    CHECK_FALSE(kinetra_lab::read_text_file(*second, 2));
    CHECK_FALSE(kinetra_lab::read_text_file(folder.path / "none.txt", 100));
}

namespace {
struct FakePage final : kinetra_lab::PageFiles {
    std::string name, bytes, media_type;
    bool refuse{};

    bool download(std::string_view file_name, std::string_view file_bytes, std::string_view type) override {
        name = file_name;
        bytes = file_bytes;
        media_type = type;
        return !refuse;
    }
    void choose(const kinetra_lab::FileWanted &) override {}
    kinetra_lab::TakenIn chosen() override { return {kinetra_lab::TakenIn::State::cancelled}; }
    void restart() override {}
};
}

TEST_CASE("a file handed out on the desktop lands in the place its caller names, and the note gives its full "
          "path (#475)") {
    const TemporaryFolder folder("kinetra-lab-hand-out");
    const auto picture = every_byte();
    const kinetra_lab::HandoutPlace place{
        nullptr, folder.path / fs::path(u8"Zo\u00eb \u0396\u03c9\u03ae \u6771\u4eac"), "the data folder"};
    const auto path_text = [&place](const char *name) {
        return kinetra_lab::utf8_text((place.folder / name).u8string());
    };
    const auto first = kinetra_lab::hand_out({"a.gif", picture, "image/gif"}, place);
    CHECK_FALSE(first.refused);
    CHECK(first.note == "Saved to " + path_text("a.gif") + ".");
    const auto second = kinetra_lab::hand_out({"a.gif", "other", "image/gif"}, place);
    CHECK_FALSE(second.refused);
    CHECK(second.note == "Saved to " + path_text("a-2.gif") + ".");
    CHECK(file_text(place.folder / "a.gif") == picture);
    CHECK(file_text(place.folder / "a-2.gif") == "other");

    put_file(folder.path / "file", "in the way");
    const auto blocked = kinetra_lab::hand_out({"a.gif", picture, "image/gif"},
                                               {nullptr, folder.path / "file", "the data folder"});
    CHECK(blocked.refused);
    CHECK(blocked.note == "Could not save a.gif in the data folder.");
    CHECK(
        kinetra_lab::hand_out({"a.gif", picture, "image/gif"}, {nullptr, {}, "the Downloads folder"}).note ==
        "Could not save a.gif in the Downloads folder.");
}

TEST_CASE("a file handed out on a page is the page's download, bytes and media type as given (#475)") {
    const auto picture = every_byte();
    FakePage page;
    const auto place = kinetra_lab::downloads_place(&page);
    CHECK(place.folder.empty());
    const auto handed = kinetra_lab::hand_out({"a.gif", picture, "image/gif"}, place);
    CHECK_FALSE(handed.refused);
    CHECK(handed.note == "Downloaded a.gif.");
    CHECK(page.name == "a.gif");
    CHECK(page.bytes == picture);
    CHECK(page.media_type == "image/gif");
    page.refuse = true;
    const auto refused = kinetra_lab::hand_out({"a.gif", picture, "image/gif"}, place);
    CHECK(refused.refused);
    CHECK(refused.note == "This browser refused the download.");

    const auto desktop = kinetra_lab::downloads_place(nullptr);
    CHECK(desktop.page == nullptr);
    CHECK(desktop.folder == kinetra_lab::downloads_folder());
    CHECK(desktop.folder_name == "the Downloads folder");
}

namespace {
std::vector<std::string> file_names(const fs::path &folder) {
    std::vector<std::string> result;
    if (fs::exists(folder))
        for (const auto &file : fs::directory_iterator(folder))
            result.push_back(kinetra_lab::utf8_text(file.path().filename().u8string()));
    std::ranges::sort(result);
    return result;
}
}

TEST_CASE("a file handed out on a page never lands on the disk, also when the page refuses it (#475)") {
    const TemporaryFolder folder("kinetra-lab-hand-out-page");
    FakePage page;
    const kinetra_lab::HandoutPlace place{&page, folder.path, "the data folder"};
    CHECK_FALSE(kinetra_lab::hand_out({"a.gif", "bytes", "image/gif"}, place).refused);
    CHECK(page.bytes == "bytes");
    page.refuse = true;
    CHECK(kinetra_lab::hand_out({"a.gif", "bytes", "image/gif"}, place).refused);
    CHECK_FALSE(fs::exists(folder.path));
}

TEST_CASE("an empty file is handed out as an empty file, not refused (#475)") {
    const TemporaryFolder folder("kinetra-lab-hand-out-empty");
    CHECK_FALSE(
        kinetra_lab::hand_out({"empty.txt", {}, "text/plain"}, {nullptr, folder.path, "the data folder"})
            .refused);
    REQUIRE(fs::exists(folder.path / "empty.txt"));
    CHECK(fs::file_size(folder.path / "empty.txt") == 0);

    FakePage page;
    page.bytes = "older";
    CHECK_FALSE(
        kinetra_lab::hand_out({"empty.txt", {}, "text/plain"}, kinetra_lab::downloads_place(&page)).refused);
    CHECK(page.name == "empty.txt");
    CHECK(page.bytes.empty());
}

TEST_CASE("when all 99 names of a handed-out file are taken it is refused, and no file changes (#475)") {
    const TemporaryFolder folder("kinetra-lab-hand-out-taken");
    const kinetra_lab::HandoutPlace place{nullptr, folder.path, "the data folder"};
    for (int copy = 1; copy <= 99; ++copy)
        REQUIRE_FALSE(kinetra_lab::hand_out({"a.gif", std::to_string(copy), "image/gif"}, place).refused);
    CHECK(file_names(folder.path).size() == 99);
    const auto refused = kinetra_lab::hand_out({"a.gif", "one too many", "image/gif"}, place);
    CHECK(refused.refused);
    CHECK(refused.note == "Could not save a.gif in the data folder.");
    CHECK(file_names(folder.path).size() == 99);
    CHECK(file_text(folder.path / "a.gif") == "1");
    for (int copy = 2; copy <= 99; ++copy)
        CHECK(file_text(folder.path / ("a-" + std::to_string(copy) + ".gif")) == std::to_string(copy));
}

TEST_CASE(
    "a handed-out file whose name is no file name is refused, or its note gives where it landed (#475)") {
    const TemporaryFolder folder("kinetra-lab-hand-out-names");
    const auto place_folder = folder.path / "a" / "gifs";
    const kinetra_lab::HandoutPlace place{nullptr, place_folder, "the data folder"};
    for (const std::string name : {"", ".", "..", "sub/", "../.."}) {
        CAPTURE(name);
        const auto handed = kinetra_lab::hand_out({name, "bytes", "image/gif"}, place);
        CHECK(handed.refused);
        CHECK(handed.note == "Could not save " + name + " in the data folder.");
    }
    CHECK(file_names(place_folder).empty());
    const auto outside = kinetra_lab::hand_out({"../../b.gif", "bytes", "image/gif"}, place);
    CHECK_FALSE(fs::exists(folder.path / "b.gif"));
    CHECK_FALSE(outside.refused);
    CHECK(outside.note == "Saved to " + kinetra_lab::utf8_text((place_folder / "b.gif").u8string()) + ".");
    CHECK(file_names(place_folder) == std::vector<std::string>{"b.gif"});
    CHECK(file_text(place_folder / "b.gif") == "bytes");
}

TEST_CASE("GIFs handed out into a folder store's gifs folder are its entries, trimmed by the budget (#475)") {
    using namespace std::chrono;
    const TemporaryFolder folder("kinetra-lab-hand-out-gifs");
    FolderStore store(folder.path);
    CHECK(store.write("dotio/record.json", "{}"));
    const kinetra_lab::HandoutPlace place{nullptr, store.root() / "gifs", "the data folder"};
    const auto start = sys_days{2026y / December / 31d} + hours{23} + minutes{59} + seconds{30};
    const auto name = [start](int second) {
        return kinetra_lab::time_stamp(start + seconds{second}) + ".gif";
    };
    const auto picture = every_byte();
    for (int second = 0; second < 52; ++second)
        REQUIRE_FALSE(kinetra_lab::hand_out({name(second), picture, "image/gif"}, place).refused);
    CHECK(store.read("gifs/" + name(51)) == picture);
    CHECK(kinetra_lab::trim(store, kinetra_lab::budgets::gifs()) ==
          std::vector<std::string>{"gifs/" + name(0), "gifs/" + name(1)});
    CHECK(file_names(store.root() / "gifs").size() == 50);
    CHECK(store.read("gifs/" + name(2)) == picture);
    CHECK(store.read("dotio/record.json") == "{}");
}

TEST_CASE("of two GIFs handed out in the same second, the budget removes the older first (#475)") {
    using namespace std::chrono;
    const TemporaryFolder folder("kinetra-lab-hand-out-second");
    FolderStore store(folder.path);
    const kinetra_lab::HandoutPlace place{nullptr, store.root() / "gifs", "the data folder"};
    const auto start = sys_days{2026y / December / 22d} + hours{10};
    const auto stamp = kinetra_lab::time_stamp(start);
    REQUIRE_FALSE(kinetra_lab::hand_out({stamp + ".gif", "older", "image/gif"}, place).refused);
    REQUIRE_FALSE(kinetra_lab::hand_out({stamp + ".gif", "newer", "image/gif"}, place).refused);
    for (int second = 1; second < 50; ++second)
        REQUIRE_FALSE(
            kinetra_lab::hand_out(
                {kinetra_lab::time_stamp(start + seconds{second}) + ".gif", "later", "image/gif"}, place)
                .refused);
    CHECK(kinetra_lab::trim(store, kinetra_lab::budgets::gifs()) ==
          std::vector<std::string>{"gifs/" + stamp + ".gif"});
    CHECK(store.read("gifs/" + stamp + "-2.gif") == "newer");
}

TEST_CASE("copies of one second go in the order of their numbers, past nine too (#475)") {
    MemoryStore store;
    const std::string stamp = "gifs/20261222-100000";
    for (int copy = 12; copy >= 2; --copy)
        REQUIRE(store.write(stamp + "-" + std::to_string(copy) + ".gif", "x"));
    REQUIRE(store.write(stamp + ".gif", "x"));
    REQUIRE(store.write("gifs/20261222-095959-2.gif", "x"));
    CHECK(kinetra_lab::trim(store, {"gifs/", 100, 2, {}}) ==
          std::vector<std::string>{"gifs/20261222-095959-2.gif", stamp + ".gif", stamp + "-2.gif",
                                   stamp + "-3.gif", stamp + "-4.gif", stamp + "-5.gif", stamp + "-6.gif",
                                   stamp + "-7.gif", stamp + "-8.gif", stamp + "-9.gif", stamp + "-10.gif"});
}

TEST_CASE("a handed-out file names its path, so the budget can spare it (#475)") {
    const TemporaryFolder folder("kinetra-lab-hand-out-spare");
    FolderStore store(folder.path);
    const kinetra_lab::HandoutPlace place{nullptr, store.root() / "gifs", "the data folder"};
    REQUIRE_FALSE(kinetra_lab::hand_out({"20261222-100000.gif", "a", "image/gif"}, place).refused);
    REQUIRE_FALSE(kinetra_lab::hand_out({"20261222-100001.gif", "b", "image/gif"}, place).refused);
    const auto saved = kinetra_lab::hand_out({"20261221-100000.gif", "c", "image/gif"}, place);
    CHECK(saved.path == store.root() / "gifs" / "20261221-100000.gif");
    CHECK(kinetra_lab::trim(store, {"gifs/", 100, 2, {}}, "gifs/" + saved.path.filename().string()) ==
          std::vector<std::string>{"gifs/20261222-100000.gif"});
    CHECK(store.read("gifs/20261221-100000.gif") == "c");
    CHECK(kinetra_lab::hand_out({"..", "d", "image/gif"}, place).path.empty());
}

TEST_CASE("a download is written only inside its folder, whatever name it is given (#477)") {
    const TemporaryFolder folder("kinetra-lab-downloads-inside");
    const auto downloads = folder.path / "a" / "Downloads";
    for (const std::string name : {"../escaped.txt", "../../escaped.txt", "sub/../../escaped.txt"}) {
        CAPTURE(name);
        const auto saved = kinetra_lab::save_download(downloads, name, "text");
        if (saved)
            CHECK(fs::weakly_canonical(*saved).parent_path() == fs::weakly_canonical(downloads));
    }
    CHECK_FALSE(fs::exists(folder.path / "a" / "escaped.txt"));
    CHECK_FALSE(fs::exists(folder.path / "escaped.txt"));
}

#ifdef _WIN32
namespace {
struct ScopedAppData {
    explicit ScopedAppData(const std::wstring &value) {
        if (const wchar_t *old = _wgetenv(L"APPDATA"))
            previous = old;
        static_cast<void>(_wputenv_s(L"APPDATA", value.c_str()));
    }
    ~ScopedAppData() { static_cast<void>(_wputenv_s(L"APPDATA", previous ? previous->c_str() : L"")); }
    ScopedAppData(const ScopedAppData &) = delete;
    ScopedAppData &operator=(const ScopedAppData &) = delete;

    std::optional<std::wstring> previous;
};
}

TEST_CASE("on Windows a user name outside ASCII keeps its data folder, in the code page and outside it") {
    for (const std::wstring &user :
         {std::wstring(L"Zo\u00eb"), std::wstring(L"Zo\u00eb \u0396\u03c9\u03ae \u6771\u4eac")}) {
        const TemporaryFolder folder("kinetra-lab-app-data");
        const auto app_data = folder.path / user / L"AppData" / L"Roaming";
        const ScopedAppData scoped(app_data.wstring());

        const auto here = kinetra_lab::data_folder();
        CHECK(here == app_data / L"Kinetra-Lab");
        const auto run = kinetra_lab::run_store(std::nullopt);
        const auto *store = dynamic_cast<FolderStore *>(run.get());
        REQUIRE(store != nullptr);
        CHECK(store->root() == app_data / L"Kinetra-Lab");
        CHECK(run->write("settings.json", "{\"zo\u00eb\": 1}"));
        CHECK(run->read("settings.json") == "{\"zo\u00eb\": 1}");
        CHECK(file_text(app_data / L"Kinetra-Lab" / L"settings.json") == "{\"zo\u00eb\": 1}");
        CHECK(run->entries() == std::vector<StoreEntry>{{"settings.json", 11}});
    }
}
#endif

TEST_CASE(
    "the run's store is memory for --data memory and a folder for --data DIR, or else the data folder") {
    const auto memory = kinetra_lab::run_store(std::string(kinetra_lab::memory_data));
    CHECK(dynamic_cast<MemoryStore *>(memory.get()) != nullptr);

    const TemporaryFolder folder("kinetra-lab-run-store");
    const auto given = kinetra_lab::run_store(kinetra_lab::utf8_text(folder.path.u8string()));
    const auto *store = dynamic_cast<FolderStore *>(given.get());
    REQUIRE(store != nullptr);
    CHECK(store->root() == folder.path);
    CHECK_FALSE(fs::exists(folder.path));

    CHECK_THROWS_AS(static_cast<void>(kinetra_lab::run_store(std::string())), std::invalid_argument);

    const auto run = kinetra_lab::run_store(std::nullopt);
    if (const auto here = kinetra_lab::data_folder(); here.empty()) {
        CHECK(dynamic_cast<MemoryStore *>(run.get()) != nullptr);
    } else {
        const auto *home = dynamic_cast<FolderStore *>(run.get());
        REQUIRE(home != nullptr);
        CHECK(home->root() == here);
    }
}

TEST_CASE("a --data folder outside ASCII, in UTF-8 as the command line gives it, gets the files (#925)") {
    const std::vector<std::string> names{"Zo\u00eb", "Zo\u00eb \u0396\u03c9\u03ae \u6771\u4eac"};
    const std::vector<std::u8string> wide{u8"Zo\u00eb", u8"Zo\u00eb \u0396\u03c9\u03ae \u6771\u4eac"};
    for (std::size_t i = 0; i < names.size(); ++i) {
        CHECK(kinetra_lab::utf8_path(names[i]).u8string() == wide[i]);
        CHECK(kinetra_lab::utf8_text(kinetra_lab::utf8_path(names[i]).u8string()) == names[i]);

        const TemporaryFolder folder("kinetra-lab-run-store-utf8");
        const auto data = folder.path / fs::path(wide[i]) / "data";
        const auto run = kinetra_lab::run_store(kinetra_lab::utf8_text(data.u8string()));
        const auto *store = dynamic_cast<FolderStore *>(run.get());
        REQUIRE(store != nullptr);
        CHECK(store->root().u8string() == data.u8string());
        CHECK(run->write("settings.json", "{}"));
        CHECK(file_text(data / "settings.json") == "{}");
    }
}

#ifdef _WIN32
TEST_CASE("on Windows the command line is read wide and split into UTF-8 arguments (#925)") {
    const auto arguments =
        kinetra_lab::utf8_arguments(L"kinetra.exe --data \"C:\\Users\\Zo\u00eb \u0396\u03c9\u03ae "
                                    L"\u6771\u4eac\\data\" --scene Zo\u00eb.json");
    CHECK(arguments == std::vector<std::string>{"kinetra.exe", "--data",
                                                "C:\\Users\\Zo\u00eb \u0396\u03c9\u03ae \u6771\u4eac\\data",
                                                "--scene", "Zo\u00eb.json"});
    const char *const narrow[] = {"ignored"};
    const auto own = kinetra_lab::utf8_arguments(1, narrow);
    REQUIRE_FALSE(own.empty());
    CHECK(own.front().find("kinetra_lab_storage_tests") != std::string::npos);
}
#else
TEST_CASE("outside Windows the command line is argv as given, already UTF-8") {
    const char *const argv[] = {"kinetra", "--data", "/home/zo\u00eb/\u6771\u4eac"};
    CHECK(kinetra_lab::utf8_arguments(3, argv) ==
          std::vector<std::string>{"kinetra", "--data", "/home/zo\u00eb/\u6771\u4eac"});
}
#endif

TEST_CASE("a file taken in keeps its bytes and its name, and its size is checked before it is read (#475)") {
    using State = kinetra_lab::TakenIn::State;
    const TemporaryFolder folder("kinetra-lab-take-in");
    const auto bytes = every_byte();
    const auto path = folder.path / fs::path(u8"Zo\u00eb \u6771.gif");
    put_file(path, bytes);
    const auto taken = kinetra_lab::take_in(path, bytes.size());
    CHECK(taken.state == State::chosen);
    CHECK(taken.name == "Zo\xc3\xab \xe6\x9d\xb1.gif");
    CHECK(taken.bytes == bytes);
    CHECK(taken.refusal.empty());

    const auto over = kinetra_lab::take_in(path, bytes.size() - 1);
    CHECK(over.state == State::too_large);
    CHECK(over.name == taken.name);
    CHECK(over.bytes.empty());
    CHECK(over.refusal == taken.name + " is larger than " + std::to_string(bytes.size() - 1) + " bytes.");

    const auto huge = folder.path / "huge.txt";
    put_file(huge, "");
    CHECK(kinetra_lab::take_in(huge, 0).state == State::chosen);
    fs::resize_file(huge, std::uintmax_t{9} * kinetra_lab::budgets::megabyte);
    CHECK(kinetra_lab::take_in(huge, 8 * kinetra_lab::budgets::megabyte).refusal ==
          "huge.txt is larger than 8 MB.");

    for (const auto &unread : {folder.path / "none.txt", folder.path}) {
        const auto failed = kinetra_lab::take_in(unread, 100);
        CHECK(failed.state == State::failed);
        CHECK(failed.bytes.empty());
        CHECK(failed.refusal ==
              "Could not read " + kinetra_lab::utf8_text(unread.filename().u8string()) + ".");
    }
}

TEST_CASE("a shortened text fits its limit, ends in dots and never splits a character (#475)") {
    using kinetra_lab::shortened;
    CHECK(shortened("", 0).empty());
    CHECK(shortened("12345678", 8) == "12345678");
    CHECK(shortened("123456789", 8) == "12345...");
    for (const std::string_view character : {"\xc3\xab", "\xe6\x9d\xb1", "\xf0\x9f\x8e\xae"}) {
        std::string text;
        while (text.size() < 60)
            text += character;
        for (std::size_t limit = 3; limit < text.size(); ++limit) {
            CAPTURE(limit);
            const auto shown = shortened(text, limit);
            CHECK(shown.size() <= limit);
            CHECK(shown.size() + character.size() > limit);
            CHECK(shown.ends_with("..."));
            CHECK(kinetra_lab::valid_utf8(shown));
        }
    }
}

TEST_CASE("a refusal quotes the start of a long file name and keeps its reason (#475)") {
    const std::string name = std::string(400, 'n') + ".txt";
    const auto quoted = kinetra_lab::shortened(name, kinetra_lab::longest_shown_name);
    const auto large = kinetra_lab::taken_too_large(name, 8 * kinetra_lab::budgets::megabyte);
    CHECK(large.name == name);
    CHECK(large.refusal == quoted + " is larger than 8 MB.");
    const auto unread = kinetra_lab::taken_unread(name);
    CHECK(unread.name == name);
    CHECK(unread.refusal == "Could not read " + quoted + ".");
}

TEST_CASE("the browser's picker gets every extension and media type wanted (#475)") {
    CHECK(kinetra_lab::accepted_files({}) == "");
    CHECK(kinetra_lab::accepted_files({"Open", {{"Every file"}}, 1}) == "");
    CHECK(kinetra_lab::accepted_files(
              {"Open", {{"Pictures", {"gif", "png"}, "image/*"}, {"Text", {"txt"}}, {"Every file"}}, 1}) ==
          ".gif,.png,image/*,.txt");
}
