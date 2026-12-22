#pragma once

#include "kinetra_lab/storage.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kinetra_lab::testing {

struct KeepAnswer {
    Keeping keeping{Keeping::unknown};
    int asked{};
};

class FakePageStorage final : public PageStorage {
  public:
    using Keys = std::map<std::string, std::string>;

    explicit FakePageStorage(std::shared_ptr<Keys> keys, std::size_t room = 1 << 20,
                             std::shared_ptr<KeepAnswer> answer = std::make_shared<KeepAnswer>())
        : keys_(std::move(keys)), room_(room), answer_(std::move(answer)) {}

    std::optional<std::string> get(const std::string &key) const override {
        const auto found = keys_->find(key);
        if (found == keys_->end())
            return std::nullopt;
        return found->second;
    }
    bool set(const std::string &key, std::string_view value) override {
        std::size_t used = key.size() + value.size();
        for (const auto &[other, text] : *keys_)
            if (other != key)
                used += other.size() + text.size();
        if (used > room_)
            return false;
        (*keys_)[key] = std::string(value);
        return true;
    }
    void remove(const std::string &key) override { keys_->erase(key); }
    std::vector<std::string> keys() const override {
        std::vector<std::string> result;
        for (const auto &[key, text] : *keys_)
            result.push_back(key);
        std::ranges::reverse(result);
        return result;
    }
    void ask_to_keep() override { ++answer_->asked; }
    Keeping keeping() const override { return answer_->keeping; }

  private:
    std::shared_ptr<Keys> keys_;
    std::size_t room_;
    std::shared_ptr<KeepAnswer> answer_;
};

}
