#include "kinetra_lab/storage.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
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

}

WebStore::WebStore(std::unique_ptr<PageStorage> storage) : storage_(std::move(storage)) {
    if (!storage_)
        throw std::invalid_argument("A WebStore needs a page storage");
    storage_->ask_to_keep();
}

std::optional<std::string> WebStore::load(const std::string &name) const {
    return storage_->get(key_of(name));
}

bool WebStore::save(const std::string &name, std::string_view text) {
    if (!valid_utf8(text))
        return false;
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
        if (const auto text = storage_->get(key))
            result.push_back({std::move(name), text->size()});
    }
    std::ranges::sort(result, {}, &StoreEntry::name);
    return result;
}

#ifdef __EMSCRIPTEN__
namespace {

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

EM_JS(void, kinetra_lab_storage_ask_to_keep, (), {
    if (globalThis.kinetraLabKeeping)
        return;
    const keeping = {state: 0};
    globalThis.kinetraLabKeeping = keeping;
    try {
        navigator.storage.persist().then((kept) => {
            keeping.state = kept === true ? 2 : 1;
        }, () => {
            keeping.state = 1;
        });
    } catch (e) {
        keeping.state = 1;
    }
});

EM_JS(int, kinetra_lab_storage_keeping, (), {
    const keeping = globalThis.kinetraLabKeeping;
    return keeping ? keeping.state : 0;
});
// clang-format on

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
    void ask_to_keep() override { kinetra_lab_storage_ask_to_keep(); }
    Keeping keeping() const override {
        switch (kinetra_lab_storage_keeping()) {
        case 1:
            return Keeping::may_clear;
        case 2:
            return Keeping::kept;
        default:
            return Keeping::unknown;
        }
    }
};

// clang-format off
EM_JS(int, kinetra_lab_files_download, (const char *name, const char *bytes, int size, const char *type), {
    try {
        const blob = new Blob([HEAPU8.slice(bytes, bytes + size)], {type: UTF8ToString(type)});
        const url = URL.createObjectURL(blob);
        const link = document.createElement("a");
        link.href = url;
        link.download = UTF8ToString(name);
        document.body.appendChild(link);
        link.click();
        link.remove();
        setTimeout(() => URL.revokeObjectURL(url), 60000);
        return 1;
    } catch (e) {
        return 0;
    }
});

EM_JS(void, kinetra_lab_files_choose, (const char *accept, double limit), {
    const upload = {state: 1, name: "", bytes: null};
    globalThis.kinetraLabUpload = upload;
    try {
        const input = document.createElement("input");
        input.type = "file";
        input.accept = UTF8ToString(accept);
        input.addEventListener("change", () => {
            const file = input.files && input.files[0];
            if (!file) {
                upload.state = 2;
                return;
            }
            upload.name = file.name;
            if (file.size > limit) {
                upload.state = 4;
                return;
            }
            file.arrayBuffer().then((buffer) => {
                upload.bytes = new Uint8Array(buffer);
                upload.state = 3;
            }, () => {
                upload.state = 5;
            });
        });
        input.addEventListener("cancel", () => {
            upload.state = 2;
        });
        input.click();
    } catch (e) {
        upload.state = 2;
    }
});

EM_JS(int, kinetra_lab_files_state, (), {
    const upload = globalThis.kinetraLabUpload;
    return upload ? upload.state : 0;
});

EM_JS(int, kinetra_lab_files_name_size, (), {
    return lengthBytesUTF8(globalThis.kinetraLabUpload.name);
});

EM_JS(void, kinetra_lab_files_name_copy, (char *out, int capacity), {
    stringToUTF8(globalThis.kinetraLabUpload.name, out, capacity);
});

EM_JS(int, kinetra_lab_files_bytes_size, (), {
    const bytes = globalThis.kinetraLabUpload.bytes;
    return bytes ? bytes.length : 0;
});

EM_JS(void, kinetra_lab_files_bytes_take, (char *out), {
    HEAPU8.set(globalThis.kinetraLabUpload.bytes, out);
    globalThis.kinetraLabUpload.bytes = null;
});

EM_JS(void, kinetra_lab_files_restart, (), {
    location.reload();
});
// clang-format on

class BrowserFiles final : public PageFiles {
  public:
    bool download(std::string_view file_name, std::string_view bytes, std::string_view media_type) override {
        const std::string name(file_name), type(media_type);
        return kinetra_lab_files_download(name.c_str(), bytes.data(), static_cast<int>(bytes.size()),
                                          type.c_str()) != 0;
    }
    void choose(const FileWanted &wanted) override {
        limit_ = wanted.limit;
        kinetra_lab_files_choose(accepted_files(wanted).c_str(), static_cast<double>(limit_));
    }
    TakenIn chosen() override {
        const int state = kinetra_lab_files_state();
        if (state == picker_waiting)
            return {};
        if (state != picker_chosen && state != picker_too_large && state != picker_failed)
            return {TakenIn::State::cancelled};
        auto name = fetched(kinetra_lab_files_name_size(), kinetra_lab_files_name_copy).value_or("");
        if (state == picker_too_large)
            return taken_too_large(std::move(name), limit_);
        if (state == picker_failed)
            return taken_unread(std::move(name));
        TakenIn taken{TakenIn::State::chosen, std::move(name)};
        taken.bytes.resize(static_cast<std::size_t>(kinetra_lab_files_bytes_size()));
        if (!taken.bytes.empty())
            kinetra_lab_files_bytes_take(taken.bytes.data());
        return taken;
    }
    void restart() override { kinetra_lab_files_restart(); }

  private:
    static constexpr int picker_waiting = 1, picker_chosen = 3, picker_too_large = 4, picker_failed = 5;
    std::size_t limit_{};
};

}

std::unique_ptr<PageStorage> local_storage() {
    if (kinetra_lab_storage_available() == 0)
        return nullptr;
    return std::make_unique<LocalStorage>();
}

std::unique_ptr<PageFiles> page_files() {
    return std::make_unique<BrowserFiles>();
}
#endif

}
