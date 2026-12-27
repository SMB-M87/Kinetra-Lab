#pragma once

#include "kinetra_lab/storage.h"

#include <string>
#include <string_view>
#include <vector>

namespace i4sim::testing {
struct Page final : kinetra_lab::PageFiles {
    std::vector<std::string> names, texts, media_types;
    std::vector<kinetra_lab::FileWanted> wanted;
    kinetra_lab::TakenIn pick;
    bool refuses{};

    bool download(std::string_view name, std::string_view bytes, std::string_view media_type) override {
        if (refuses)
            return false;
        names.emplace_back(name);
        texts.emplace_back(bytes);
        media_types.emplace_back(media_type);
        return true;
    }
    void choose(const kinetra_lab::FileWanted &asked) override {
        wanted.push_back(asked);
        pick = {};
    }
    kinetra_lab::TakenIn chosen() override { return pick; }
    void restart() override {}
};
}
