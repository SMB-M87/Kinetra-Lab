#pragma once

#include "kinetra_lab/storage.h"

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace reversi::testing {
class ThrowingStore final : public kinetra_lab::Store {
  public:
    kinetra_lab::MemoryStore kept;
    bool fail_read{}, fail_write{};

  private:
    std::optional<std::string> load(const std::string &name) const override {
        if (fail_read)
            throw std::runtime_error("Cannot read " + name);
        return kept.read(name);
    }
    bool save(const std::string &name, std::string_view text) override {
        if (fail_write)
            throw std::runtime_error("Cannot write " + name);
        return kept.write(name, text);
    }
    void erase(const std::string &name) override { kept.remove(name); }
    std::vector<kinetra_lab::StoreEntry> list() const override { return kept.entries(); }
};
}
