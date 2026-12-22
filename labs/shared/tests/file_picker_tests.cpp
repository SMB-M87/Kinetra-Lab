#include "kinetra_lab/file_picker.h"
#include "kinetra_lab/storage.h"

#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using State = kinetra_lab::TakenIn::State;

namespace {
constexpr std::size_t limit = 8;

struct TemporaryFolder {
    fs::path path;
    TemporaryFolder()
        : path(fs::temp_directory_path() /
               ("kinetra-lab-file-picker-" +
                std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) {
        fs::create_directories(path);
    }
    ~TemporaryFolder() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
    TemporaryFolder(const TemporaryFolder &) = delete;
    TemporaryFolder &operator=(const TemporaryFolder &) = delete;

    [[nodiscard]] std::string file(std::string_view name, std::string_view bytes) const {
        const auto file = path / kinetra_lab::utf8_path(name);
        std::ofstream(file, std::ios::binary) << bytes;
        return kinetra_lab::utf8_text(file.u8string());
    }
};

struct FakePage final : kinetra_lab::PageFiles {
    std::vector<kinetra_lab::FileWanted> wanted;
    kinetra_lab::TakenIn pick;
    int polls{};

    bool download(std::string_view, std::string_view, std::string_view) override { return true; }
    void choose(const kinetra_lab::FileWanted &asked) override { wanted.push_back(asked); }
    kinetra_lab::TakenIn chosen() override {
        ++polls;
        return pick;
    }
    void restart() override {}
};

kinetra_lab::FileWanted wanted() {
    return {"Open a test", {{"Tests", {"txt"}, "text/plain"}}, limit};
}

void check_same(const kinetra_lab::TakenIn &a, const kinetra_lab::TakenIn &b) {
    CHECK(a.state == b.state);
    CHECK(a.name == b.name);
    CHECK(a.bytes == b.bytes);
    CHECK(a.refusal == b.refusal);
}
}

TEST_CASE("a dropped file, the dialog's answer and the browser's pick are taken in alike (#475)") {
    const TemporaryFolder folder;
    const std::string bytes("a\0\xff\r\n", 5);
    const std::string name = "Zo\xc3\xab one.txt";
    struct Case {
        std::string path;
        kinetra_lab::TakenIn expected;
    };
    const std::vector<Case> cases{
        {folder.file(name, bytes), {State::chosen, name, bytes}},
        {folder.file("full.txt", "12345678"), {State::chosen, "full.txt", "12345678"}},
        {folder.file("over.txt", "123456789"),
         {State::too_large, "over.txt", {}, "over.txt is larger than 8 bytes."}},
        {kinetra_lab::utf8_text((folder.path / "none.txt").u8string()),
         {State::failed, "none.txt", {}, "Could not read none.txt."}},
    };
    const auto page = std::make_shared<FakePage>();
    kinetra_lab::FilePicker desktop(wanted(), nullptr), web(wanted(), page);
    kinetra::SyntheticInput input;
    for (const auto &[path, expected] : cases) {
        CAPTURE(path);
        const auto dropped = input.drop(path).next_frame().dropped;
        REQUIRE(dropped.size() == 1);
        check_same(desktop.take_dropped(dropped.front()), expected);
        check_same(desktop.take(input.choose_file(path).next_frame()), expected);
        CHECK(desktop.take(input.next_frame()).state == State::waiting);
        web.ask();
        page->pick = expected;
        check_same(web.take(input.next_frame()), expected);
        CHECK(web.take(input.next_frame()).state == State::waiting);
    }
}

TEST_CASE("a cancel gives no file and no refusal, in the dialog and in the browser (#475)") {
    const auto page = std::make_shared<FakePage>();
    kinetra_lab::FilePicker desktop(wanted(), nullptr), web(wanted(), page);
    kinetra::SyntheticInput input;
    check_same(desktop.take(input.cancel_file().next_frame()), {State::cancelled});
    web.ask();
    page->pick = {State::cancelled};
    check_same(web.take(input.next_frame()), {State::cancelled});
}

TEST_CASE("a dialog that broke says to drop the file instead (#475)") {
    kinetra_lab::FilePicker desktop(wanted(), nullptr);
    kinetra::SyntheticInput input;
    check_same(desktop.take(input.fail_file("zenity ended with 5").next_frame()),
               {State::failed, {}, {}, "The file dialog failed: drop the file on the window instead."});
}

TEST_CASE("the browser's picker opens in the frame of the press, waits, and answers once (#475)") {
    const auto page = std::make_shared<FakePage>();
    kinetra_lab::FilePicker web(wanted(), page);
    kinetra::SyntheticInput input;
    CHECK(web.can_ask());
    CHECK_FALSE(web.dialog());
    CHECK(web.take(input.next_frame()).state == State::waiting);
    CHECK_MESSAGE(page->polls == 0, "a page that was not asked is not read");
    web.ask();
    REQUIRE(page->wanted.size() == 1);
    CHECK(page->wanted.front().limit == limit);
    CHECK(kinetra_lab::accepted_files(page->wanted.front()) == ".txt,text/plain");
    CHECK(web.take(input.next_frame()).state == State::waiting);
    CHECK(web.take(input.next_frame()).state == State::waiting);
    page->pick = {State::chosen, "a.txt", "a"};
    CHECK(web.take(input.next_frame()).bytes == "a");
    CHECK(web.take(input.next_frame()).state == State::waiting);
    CHECK(page->polls == 3);
}

TEST_CASE("without a page and before a window says it has a dialog, a picker cannot ask (#475)") {
    kinetra_lab::FilePicker desktop(wanted(), nullptr);
    CHECK_FALSE(desktop.can_ask());
    desktop.ask();
    kinetra::SyntheticInput input;
    CHECK(desktop.take(input.next_frame()).state == State::waiting);
}

TEST_CASE(
    "a browser is offered every kind's extensions and media types, and any file without a kind (#475)") {
    CHECK(kinetra_lab::accepted_files({"Open", {}, limit}).empty());
    CHECK(kinetra_lab::accepted_files({"Open", {{"Every file"}}, limit}).empty());
    CHECK(kinetra_lab::accepted_files({"Open",
                                       {{"Every file"},
                                        {"Texts", {"txt", "tar.gz"}, "text/plain"},
                                        {"Pictures", {"png"}},
                                        {"Sounds", {}, "audio/*"}},
                                       limit}) == ".txt,.tar.gz,text/plain,.png,audio/*");
}

TEST_CASE("a press during the browser's wait asks again, and only the newest answer is taken (#475)") {
    const auto page = std::make_shared<FakePage>();
    kinetra_lab::FilePicker web(wanted(), page);
    kinetra::SyntheticInput input;
    web.ask();
    CHECK(web.take(input.next_frame()).state == State::waiting);
    web.ask();
    CHECK(page->wanted.size() == 2);
    page->pick = {State::chosen, "b.txt", "b"};
    check_same(web.take(input.next_frame()), {State::chosen, "b.txt", "b"});
    CHECK(web.take(input.next_frame()).state == State::waiting);
    page->pick = {State::cancelled};
    web.ask();
    CHECK(web.take(input.next_frame()).state == State::cancelled);
    CHECK(web.take(input.next_frame()).state == State::waiting);
}
