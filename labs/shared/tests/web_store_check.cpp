#include "kinetra_lab/storage.h"

#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>
#include <emscripten/emscripten.h>
#endif

#include <cstddef>
#include <cstdio>
#include <exception>
#include <memory>
#include <optional>
#include <string>

namespace {

using kinetra_lab::Document;

constexpr const char *entry = "check/document.json";
constexpr const char *text_entry = "check/text.txt";
constexpr std::size_t chunk = std::size_t{256} << 10;

const Document &check_format() {
    static const Document format("lab.store-check");
    return format;
}

const std::string &check_text() {
    static const std::string text("a\0b \xc3\xbc \xe2\x9c\x93 \xf0\x9f\x8e\xb2", 15);
    return text;
}

const nlohmann::json &check_data() {
    static const nlohmann::json data{{"text", "kept ü ✓"}, {"number", 475}};
    return data;
}

int fail(const std::string &why) {
    std::printf("store check: FAIL %s\n", why.c_str());
    return 1;
}

int write(kinetra_lab::Store &store) {
    if (!check_format().write(store, entry, check_data()) || !store.write(text_entry, check_text()))
        return fail("the entries were not written");
    std::printf("store check: wrote %s and %s\n", entry, text_entry);
    return 0;
}

#ifdef __EMSCRIPTEN__
constexpr const char *bytes_entry = "check/every-byte.gif";
constexpr const char *bytes_name = "every-byte.gif";

bool written(kinetra_lab::Store &store) {
    return check_format().read(store, entry, nullptr).data == check_data() &&
           store.read(text_entry) == check_text();
}

int export_step(kinetra_lab::Store &store) {
    if (write(store) != 0)
        return 1;
    const auto bundle = kinetra_lab::export_bundle(store);
    if (bundle.entries.size() != 2 || !bundle.skipped.empty())
        return fail("the bundle does not hold both entries");
    const auto page = kinetra_lab::page_files();
    if (kinetra_lab::hand_out({kinetra_lab::export_entry, bundle.text, "application/json"},
                              kinetra_lab::downloads_place(page.get()))
            .refused)
        return fail("the page refused the download");
    std::printf("store check: downloaded %zu entries\n", bundle.entries.size());
    store.remove(entry);
    store.remove(text_entry);
    return 0;
}

int bytes_step(kinetra_lab::Store &store) {
    std::string bytes;
    for (int value = 0; value < 256; ++value)
        bytes += static_cast<char>(value);
    if (store.write(bytes_entry, bytes) || store.read(bytes_entry))
        return fail("the store did not refuse bytes that are no UTF-8");
    const auto page = kinetra_lab::page_files();
    const auto handed =
        kinetra_lab::hand_out({bytes_name, bytes, "image/gif"}, kinetra_lab::downloads_place(page.get()));
    if (handed.refused)
        return fail("the page refused the bytes");
    std::printf("store check: %s\n", handed.note.c_str());
    return 0;
}

// clang-format off
EM_JS(int, kinetra_lab_check_may_choose, (), {
    return globalThis.kinetraLabChoose === true ? 1 : 0;
});
// clang-format on

struct Import {
    std::shared_ptr<kinetra_lab::Store> store;
    std::unique_ptr<kinetra_lab::PageFiles> files{kinetra_lab::page_files()};
    bool asked{};
};

void finish(int status) {
    if (status == 0)
        std::puts("store check: ok");
    emscripten_cancel_main_loop();
}

void import_frame(void *state) {
    auto &import = *static_cast<Import *>(state);
    if (!import.asked) {
        if (kinetra_lab_check_may_choose() == 0)
            return;
        import.files->choose({"Import", {{"Kinetra-Lab data", {"json"}, "application/json"}}, chunk});
        import.asked = true;
        return;
    }
    const auto taken = import.files->chosen();
    if (taken.state == kinetra_lab::TakenIn::State::waiting)
        return;
    if (taken.state != kinetra_lab::TakenIn::State::chosen)
        return finish(fail("the picker gave no file"));
    const auto result = kinetra_lab::import_bundle(*import.store, taken.bytes);
    std::printf("store check: %s\n", result.message.c_str());
    if (result.added.size() != 2 || !written(*import.store))
        return finish(fail("the import did not bring both entries back"));
    import.store->remove(entry);
    import.store->remove(text_entry);
    finish(0);
}

struct Take {
    std::string wanted;
    std::unique_ptr<kinetra_lab::PageFiles> files{kinetra_lab::page_files()};
    bool asked{};
};

void take_frame(void *state) {
    using State = kinetra_lab::TakenIn::State;
    auto &take = *static_cast<Take *>(state);
    if (!take.asked) {
        if (kinetra_lab_check_may_choose() == 0)
            return;
        take.files->choose({"Take in", {{"Pictures", {"gif"}, "image/gif"}, {"Every file"}}, 256});
        take.asked = true;
        return;
    }
    const auto taken = take.files->chosen();
    if (taken.state == State::waiting)
        return;
    const std::string name = "every byte \xc3\xbc.gif";
    std::string bytes;
    for (int value = 0; value < 256; ++value)
        bytes += static_cast<char>(value);
    const bool right =
        take.wanted == "bytes"    ? taken.state == State::chosen && taken.name == name && taken.bytes == bytes
        : take.wanted == "empty"  ? taken.state == State::chosen && taken.name == name && taken.bytes.empty()
        : take.wanted == "cancel" ? taken.state == State::cancelled
        : take.wanted == "large"  ? taken.state == State::too_large && taken.bytes.empty() &&
                                        taken.refusal == name + " is larger than 256 bytes."
        : take.wanted == "broken"
            ? taken.state == State::failed && taken.refusal == "Could not read " + name + "."
            : false;
    if (!right)
        return finish(fail("the picker's answer '" + take.wanted + "' came as state " +
                           std::to_string(static_cast<int>(taken.state)) + ", " + taken.name + ", " +
                           std::to_string(taken.bytes.size()) + " bytes, " + taken.refusal));
    std::printf("store check: took in '%s'\n", take.wanted.c_str());
    finish(0);
}

#endif

std::size_t room(kinetra_lab::Store &store) {
    const std::string text(chunk, 'x');
    std::size_t count = 0;
    while (count < 1024 && store.write("check/room-" + std::to_string(count) + ".txt", text))
        ++count;
    for (std::size_t index = 0; index < count; ++index)
        store.remove("check/room-" + std::to_string(index) + ".txt");
    return count * chunk;
}

int read(kinetra_lab::Store &store) {
    const auto result = check_format().read(store, entry, nullptr);
    if (result.status != Document::Read::read || result.data != check_data())
        return fail("the document did not come back: " + result.data.dump());
    if (store.read(text_entry) != check_text())
        return fail("the text did not come back byte for byte");
    std::printf("store check: read %s and %s\n", entry, text_entry);
    const auto entries = store.entries();
    if (entries.size() != 2 || entries[0].name != entry ||
        entries[1] != kinetra_lab::StoreEntry{text_entry, 15})
        return fail("the store lists other entries than its two");
    store.remove(text_entry);

    const auto bytes = room(store);
    std::printf("store check: room for %zu KiB more\n", bytes >> 10);
    const std::string huge(bytes + chunk, 'x');
    if (store.write(entry, huge))
        return fail("a write past the room was not refused");
    if (check_format().read(store, entry, nullptr).data != check_data())
        return fail("a refused write changed the entry");

    store.remove(entry);
    if (!store.entries().empty())
        return fail("the entry was not removed");
    return 0;
}

}

int main(int argc, char **argv) {
    const std::string step = argc > 1 ? argv[1] : "";
    const auto store = kinetra_lab::run_store(std::nullopt);
    if (dynamic_cast<kinetra_lab::WebStore *>(store.get()) == nullptr)
        return fail("the run's store is no WebStore");
    int status = 1;
    try {
        if (step == "write")
            status = write(*store);
        else if (step == "read")
            status = read(*store);
#ifdef __EMSCRIPTEN__
        else if (step == "export")
            status = export_step(*store);
        else if (step == "bytes")
            status = bytes_step(*store);
        else if (step == "import") {
            static Import import{store};
            emscripten_set_main_loop_arg(import_frame, &import, 0, false);
            return 0;
        } else if (step == "take") {
            static Take take{argc > 2 ? argv[2] : ""};
            emscripten_set_main_loop_arg(take_frame, &take, 0, false);
            return 0;
        }
#endif
        else
            return fail("unknown step '" + step + "'");
    } catch (const std::exception &error) {
        return fail(std::string("threw: ") + error.what());
    }
    if (status == 0)
        std::puts("store check: ok");
    return status;
}
