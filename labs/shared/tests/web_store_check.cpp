// The page of the web storage check (tools/web/web_store.mjs): a web build's run store keeps
// an entry in the browser across a reload. Opened with `?arg=write` it writes a document; opened
// again with `?arg=read` it reads the document back, measures how much room the storage has
// left, and removes what it wrote. Each step prints `store check: …` lines; its last line is
// `store check: ok` or `store check: FAIL …`. Opened with `?arg=export` it writes both entries and
// downloads them as one export bundle; with `?arg=import` it waits until the page sets
// `globalThis.kinetraLabChoose` (after a click, so the browser opens the picker), takes the bundle
// through the file picker, checks both entries came back, and removes them.
#include "kinetra_lab/storage.h"

// Only a web build has the page's files and main loop; a native build (clang-tidy) reads the
// steps that need neither.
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

/// The check's format, with text outside ASCII so UTF-8 crosses to the browser and back.
const Document &check_format() {
    static const Document format("lab.store-check");
    return format;
}

/// Raw text with a NUL and characters of two, three and four bytes, which must come back byte
/// for byte.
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
/// Whether both entries hold what write() wrote.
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
    if (!kinetra_lab::page_files()->download(kinetra_lab::export_entry, bundle.text))
        return fail("the page refused the download");
    std::printf("store check: downloaded %zu entries\n", bundle.entries.size());
    store.remove(entry);
    store.remove(text_entry);
    return 0;
}

// clang-format off
EM_JS(int, kinetra_lab_check_may_choose, (), {
    return globalThis.kinetraLabChoose === true ? 1 : 0;
});
// clang-format on

/// The import step's state between frames of the page's main loop.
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

/// One frame of the import step: ask once the page allows it, then wait for the file.
void import_frame(void *state) {
    auto &import = *static_cast<Import *>(state);
    if (!import.asked) {
        if (kinetra_lab_check_may_choose() == 0)
            return;
        import.files->choose();
        import.asked = true;
        return;
    }
    std::string text;
    const auto choice = import.files->chosen(text);
    if (choice == kinetra_lab::PageFiles::Choice::waiting)
        return;
    if (choice == kinetra_lab::PageFiles::Choice::cancelled)
        return finish(fail("the picker gave no file"));
    const auto result = kinetra_lab::import_bundle(*import.store, text);
    std::printf("store check: %s\n", result.message.c_str());
    if (result.added.size() != 2 || !written(*import.store))
        return finish(fail("the import did not bring both entries back"));
    import.store->remove(entry);
    import.store->remove(text_entry);
    finish(0);
}

#endif

/// Fills the storage with entries of `chunk` bytes until a write is refused, and returns how
/// many bytes went in; removes them again.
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

    // A full storage refuses a write without throwing, and the entry keeps its text.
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

} // namespace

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
        else if (step == "import") {
            // Lives as long as the page: the main loop's frames use it after main returns.
            static Import import{store};
            emscripten_set_main_loop_arg(import_frame, &import, 0, false);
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
