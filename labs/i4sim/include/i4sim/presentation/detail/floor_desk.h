#pragma once
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/control/floor_draft.h"
#include "i4sim/presentation/detail/floor_editor.h"
#include "i4sim/presentation/floor_files.h"
#include "i4sim/presentation/start_cards.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace i4sim {
class FloorDesk {
  public:
    explicit FloorDesk(std::shared_ptr<kinetra_lab::Store> store, FloorFiles::Clock clock = {})
        : files_(std::move(store), std::move(clock)) {}

    FloorFiles &files() { return files_; }
    std::vector<StartCard> cards() { return own_cards(files_); }

    void open_new(std::optional<FloorEditor> &editor);
    std::optional<std::string> open_own(std::optional<FloorEditor> &editor, FloorFile file);
    std::optional<std::string> open_copy(std::optional<FloorEditor> &editor,
                                         const std::filesystem::path &shipped);
    std::optional<std::string> open_copy(std::optional<FloorEditor> &editor, const Blueprint &shipped,
                                         bool had_scenario);
    void follow(FloorEditor &editor);
    void put_away(const FloorEditor &editor);
    Blueprint named(Blueprint floor) const;

  private:
    void open(std::optional<FloorEditor> &editor, FloorFile file);
    void save(const FloorEditor &editor);
    FloorLabel label() const;

    FloorFiles files_;
    FloorFile file_;
    std::uint64_t seen_changes_{};
    bool changed_{};
};
}
