#pragma once

#include "kinetra_lab/storage.h"

#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace i4sim::testing {
class FailingStore final : public kinetra_lab::Store {
  public:
    enum class Fault { none, full, throws, lost, unread, unlisted };
    Fault fault{Fault::none};
    std::map<std::string, std::string> kept;

  private:
    std::optional<std::string> load(const std::string &name) const override {
        if (std::exchange(read_fails_, false))
            throw std::runtime_error("another program holds the file");
        const auto found = kept.find(name);
        return found == kept.end() ? std::nullopt : std::optional{found->second};
    }
    bool save(const std::string &name, std::string_view text) override {
        if (fault == Fault::throws)
            throw std::runtime_error("the disk is read-only");
        if (fault == Fault::full)
            return false;
        if (fault != Fault::lost)
            kept[name] = std::string(text);
        read_fails_ = fault == Fault::unread;
        return true;
    }
    void erase(const std::string &name) override {
        if (fault == Fault::throws)
            throw std::runtime_error("the disk is read-only");
        if (fault != Fault::lost)
            kept.erase(name);
    }
    std::vector<kinetra_lab::StoreEntry> list() const override {
        if (fault == Fault::unlisted)
            throw std::runtime_error("no access");
        std::vector<kinetra_lab::StoreEntry> entries;
        for (const auto &[name, text] : kept)
            entries.push_back({name, text.size()});
        return entries;
    }

    mutable bool read_fails_{};
};
}
