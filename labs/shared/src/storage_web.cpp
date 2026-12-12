#include "kinetra_lab/storage.h"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <string_view>
#include <utility>

#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>
#endif

namespace kinetra_lab {
namespace {

std::string key_of(const std::string &name) {
    return std::string(WebStore::key_prefix) + name;
}

/// Whether `text` is well-formed UTF-8 (RFC 3629): no overlong form, no surrogate, nothing past
/// U+10FFFF, no sequence cut short. Only such text crosses to a JavaScript string and back
/// byte for byte.
bool valid_utf8(std::string_view text) {
    std::size_t i = 0;
    while (i < text.size()) {
        const auto lead = static_cast<unsigned char>(text[i]);
        std::size_t length = 0;
        unsigned char low = 0x80;
        unsigned char high = 0xbf;
        if (lead < 0x80) {
            ++i;
            continue;
        }
        if (lead >= 0xc2 && lead <= 0xdf) {
            length = 2;
        } else if (lead >= 0xe0 && lead <= 0xef) {
            length = 3;
            if (lead == 0xe0)
                low = 0xa0; // overlong
            if (lead == 0xed)
                high = 0x9f; // surrogates
        } else if (lead >= 0xf0 && lead <= 0xf4) {
            length = 4;
            if (lead == 0xf0)
                low = 0x90; // overlong
            if (lead == 0xf4)
                high = 0x8f; // past U+10FFFF
        } else {
            return false;
        }
        if (text.size() - i < length)
            return false;
        for (std::size_t k = 1; k < length; ++k) {
            const auto next = static_cast<unsigned char>(text[i + k]);
            if (next < (k == 1 ? low : 0x80) || next > (k == 1 ? high : 0xbf))
                return false;
        }
        i += length;
    }
    return true;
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
    if (!valid_utf8(text))
        throw std::invalid_argument("A web store keeps only UTF-8 text: " + name);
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
// storage reads as none, a full one (QuotaExceededError) makes a set return 0. Text crosses as
// UTF-8 in buffers the C++ side owns: a size call (-1 for none), then a copy into the buffer.

// clang-format off
EM_JS_DEPS(kinetra_lab_storage, "$UTF8ToString,$stringToUTF8,$lengthBytesUTF8");

EM_JS(int, kinetra_lab_storage_available, (), {
    try {
        return typeof localStorage === "object" && localStorage !== null ? 1 : 0;
    } catch (e) {
        return 0;
    }
});

EM_JS(int, kinetra_lab_storage_value_size, (const char *key), {
    try {
        const value = localStorage.getItem(UTF8ToString(key));
        return value === null ? -1 : lengthBytesUTF8(value);
    } catch (e) {
        return -1;
    }
});

EM_JS(void, kinetra_lab_storage_value_copy, (const char *key, char *out, int capacity), {
    try {
        stringToUTF8(localStorage.getItem(UTF8ToString(key)) ?? "", out, capacity);
    } catch (e) {
    }
});

EM_JS(int, kinetra_lab_storage_set, (const char *key, const char *value, int size), {
    try {
        localStorage.setItem(UTF8ToString(key), UTF8ToString(value, size, true));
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

EM_JS(int, kinetra_lab_storage_key_size, (int index), {
    try {
        const key = localStorage.key(index);
        return key === null ? -1 : lengthBytesUTF8(key);
    } catch (e) {
        return -1;
    }
});

EM_JS(void, kinetra_lab_storage_key_copy, (int index, char *out, int capacity), {
    try {
        stringToUTF8(localStorage.key(index) ?? "", out, capacity);
    } catch (e) {
    }
});
// clang-format on

/// A text the glue hands over: `size` bytes (none when negative) that `copy` writes, with
/// its NUL, into a buffer of the given capacity.
template <class Copy> std::optional<std::string> fetched(int size, Copy copy) {
    if (size < 0)
        return std::nullopt;
    std::string text(static_cast<std::size_t>(size) + 1, '\0');
    copy(text.data(), size + 1);
    text.resize(static_cast<std::size_t>(size));
    return text;
}

class LocalStorage final : public PageStorage {
  public:
    std::optional<std::string> get(const std::string &key) const override {
        return fetched(kinetra_lab_storage_value_size(key.c_str()), [&](char *out, int capacity) {
            kinetra_lab_storage_value_copy(key.c_str(), out, capacity);
        });
    }
    bool set(const std::string &key, std::string_view value) override {
        // UTF8ToString reads all `size` bytes, NULs too (its ignoreNul); save checked the UTF-8.
        return kinetra_lab_storage_set(key.c_str(), value.data(), static_cast<int>(value.size())) != 0;
    }
    void remove(const std::string &key) override { kinetra_lab_storage_remove(key.c_str()); }
    std::vector<std::string> keys() const override {
        std::vector<std::string> result;
        const int count = kinetra_lab_storage_length();
        for (int index = 0; index < count; ++index) {
            const auto copy = [&](char *out, int capacity) {
                kinetra_lab_storage_key_copy(index, out, capacity);
            };
            if (auto key = fetched(kinetra_lab_storage_key_size(index), copy))
                result.push_back(std::move(*key));
        }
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
