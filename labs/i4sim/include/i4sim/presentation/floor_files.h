#pragma once
#include "i4sim/blueprint/blueprint.h"
#include "kinetra_lab/storage.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace i4sim {
inline constexpr std::string_view floors_folder = "i4sim/floors/";
inline constexpr std::size_t most_kept_floors = 100;
inline constexpr std::size_t longest_floor_name = 30;

using FloorTime = std::chrono::sys_seconds;

enum class FloorState {
    fresh,
    saved,
    unsaved,
    newer,
    unreadable,
};
struct FloorFile {
    std::string entry{};
    std::string name{};
    std::optional<FloorTime> changed{};
    std::optional<Blueprint> floor{};
    FloorState state{FloorState::fresh};
    std::string trouble{};
    std::string text{};
    std::uint64_t unsaved_id{};
    std::string unchecked{};
};

bool same_floor(const FloorFile &a, const FloorFile &b);

struct OpenedFloor {
    std::optional<FloorFile> file{};
    bool left_scenario_out{};
    std::string refusal{};
};

struct FloorList {
    std::vector<FloorFile> floors;
    std::string trouble;
};

kinetra_lab::FileWanted floor_wanted();
std::string floor_file_name(std::string_view floor_name);
kinetra_lab::HandedOut hand_out_floor(const Blueprint &floor, const kinetra_lab::HandoutPlace &place);

std::string changed_text(const std::optional<FloorTime> &changed, FloorTime now);

class FloorFiles {
  public:
    using Clock = std::function<FloorTime()>;

    explicit FloorFiles(std::shared_ptr<kinetra_lab::Store> store, Clock clock = {});

    bool lasting() const;
    FloorTime now() const { return clock_(); }

    FloorList list();
    std::optional<Blueprint> open(const std::string &entry) const;
    FloorFile fresh(Blueprint floor) const;
    bool full() const;
    bool save(FloorFile &file, const Blueprint &floor);
    OpenedFloor take_in(std::string_view text, std::string_view file_name);
    void keep_unsaved(FloorFile file);
    std::vector<FloorFile> save_unsaved();
    std::optional<std::string> rename(FloorFile &file, std::string_view name);
    bool outdated(const FloorFile &file) const;
    std::optional<std::string> remove(const FloorFile &file);

  private:
    std::vector<FloorFile> read_all() const;
    std::vector<FloorFile> floors_beside(const FloorFile &file) const;
    bool changed_elsewhere(const FloorFile &file) const;
    bool still_mine(FloorFile &file) const;
    bool name_taken(std::string_view name, const FloorFile &by, const std::vector<FloorFile> &floors) const;
    std::string free_name(std::string name, const FloorFile &by, const std::vector<FloorFile> &floors) const;
    void take_free_name(FloorFile &file, const std::vector<FloorFile> &floors) const;
    bool try_to_save(FloorFile &file);
    bool store(FloorFile &file);
    bool write(FloorFile &file);
    void mark_unsaved(FloorFile &file);
    void forget_unsaved(const FloorFile &file);

    std::shared_ptr<kinetra_lab::Store> store_;
    Clock clock_;
    std::vector<FloorFile> unsaved_;
    std::uint64_t last_unsaved_id_{};
};
}
