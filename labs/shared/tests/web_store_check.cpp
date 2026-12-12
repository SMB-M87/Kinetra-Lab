// The page of the web storage check (tools/web/web_store.mjs): a web build's run store keeps
// an entry in the browser across a reload. Opened with `?arg=write` it writes a document; opened
// again with `?arg=read` it reads the document back, measures how much room the storage has
// left, and removes what it wrote. Each step prints `store check: …` lines; its last line is
// `store check: ok` or `store check: FAIL …`.
#include "kinetra_lab/storage.h"

#include <cstddef>
#include <cstdio>
#include <exception>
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
        else
            return fail("unknown step '" + step + "'");
    } catch (const std::exception &error) {
        return fail(std::string("threw: ") + error.what());
    }
    if (status == 0)
        std::puts("store check: ok");
    return status;
}
