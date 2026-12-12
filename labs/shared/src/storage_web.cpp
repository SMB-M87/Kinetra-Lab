#include "kinetra_lab/storage.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>

#include <cstdlib>
#endif

namespace kinetra_lab {
namespace {

std::string key_of(const std::string &name) {
    return std::string(WebStore::key_prefix) + name;
}

} // namespace

WebStore::WebStore(std::unique_ptr<PageStorage> storage) : storage_(std::move(storage)) {
    if (!storage_)
        throw std::invalid_argument("A WebStore needs a page storage");
}

std::optional<std::string> WebStore::load(const std::string &name) const {
    return storage_->get(key_of(name));
}

bool WebStore::save(const std::string &name, std::string_view text) {
    return storage_->set(key_of(name), text);
}

void WebStore::erase(const std::string &name) {
    storage_->remove(key_of(name));
}

std::vector<StoreEntry> WebStore::list() const {
    std::vector<StoreEntry> result;
    for (const auto &key : storage_->keys()) {
        if (!key.starts_with(key_prefix))
            continue;
        auto name = key.substr(key_prefix.size());
        if (!valid_entry_name(name))
            continue;
        // A key another tab removed since keys() is no entry.
        if (const auto text = storage_->get(key))
            result.push_back({std::move(name), text->size()});
    }
    std::ranges::sort(result, {}, &StoreEntry::name);
    return result;
}

#ifdef __EMSCRIPTEN__
namespace {

// The glue to the page's localStorage. Every call catches what the browser throws: a refused
// storage reads as none, a full one (QuotaExceededError) makes a set return 0. Strings cross as
// UTF-8 the C++ side frees; null when there is no value.

// clang-format off
EM_JS_DEPS(kinetra_lab_storage, "$UTF8ToString,$stringToNewUTF8");

EM_JS(int, kinetra_lab_storage_available, (), {
    try {
        return typeof localStorage === 'object' && localStorage !== null ? 1 : 0;
    } catch (e) {
        return 0;
    }
});

EM_JS(char *, kinetra_lab_storage_get, (const char *key), {
    try {
        const value = localStorage.getItem(UTF8ToString(key));
        return value === null ? 0 : stringToNewUTF8(value);
    } catch (e) {
        return 0;
    }
});

EM_JS(int, kinetra_lab_storage_set, (const char *key, const char *value, int size), {
    try {
        localStorage.setItem(UTF8ToString(key), UTF8ToString(value, size));
        return 1;
    } catch (e) {
        return 0;
    }
});

EM_JS(void, kinetra_lab_storage_remove, (const char *key), {
    try {
        localStorage.removeItem(UTF8ToString(key));
    } catch (e) {
    }
});

EM_JS(int, kinetra_lab_storage_length, (), {
    try {
        return localStorage.length;
    } catch (e) {
        return 0;
    }
});

EM_JS(char *, kinetra_lab_storage_key, (int index), {
    try {
        const key = localStorage.key(index);
        return key === null ? 0 : stringToNewUTF8(key);
    } catch (e) {
        return 0;
    }
});
// clang-format on

/// Takes a string the glue allocated: its text, or nothing for null.
std::optional<std::string> taken(char *text) {
    if (text == nullptr)
        return std::nullopt;
    std::string result(text);
    std::free(text);
    return result;
}

class LocalStorage final : public PageStorage {
  public:
    std::optional<std::string> get(const std::string &key) const override {
        return taken(kinetra_lab_storage_get(key.c_str()));
    }
    bool set(const std::string &key, std::string_view value) override {
        // UTF8ToString reads `size` bytes and stops early only at a NUL, which text has none of.
        const std::string text(value);
        return kinetra_lab_storage_set(key.c_str(), text.c_str(), static_cast<int>(text.size())) != 0;
    }
    void remove(const std::string &key) override { kinetra_lab_storage_remove(key.c_str()); }
    std::vector<std::string> keys() const override {
        std::vector<std::string> result;
        const int count = kinetra_lab_storage_length();
        for (int index = 0; index < count; ++index)
            if (auto key = taken(kinetra_lab_storage_key(index)))
                result.push_back(std::move(*key));
        return result;
    }
};

} // namespace

std::unique_ptr<PageStorage> local_storage() {
    if (kinetra_lab_storage_available() == 0)
        return nullptr;
    return std::make_unique<LocalStorage>();
}
#endif

} // namespace kinetra_lab
