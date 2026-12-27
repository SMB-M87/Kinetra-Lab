#pragma once
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/presentation/detail/floor_panel.h"
#include "i4sim/presentation/start_cards.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/launcher.h>

#include <cstddef>
#include <filesystem>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace i4sim {
enum class ScreenAction {
    none,
    leave,
    exit,
    load,
    new_floor,
    open_file,
    run_own,
    edit_own,
    edit_copy,
    rename,
    save_file,
    remove,
    rediscover,
    dismiss,
};
struct ScreenEvent {
    ScreenAction action{ScreenAction::none};
    std::filesystem::path blueprint{};
    std::optional<FloorFile> floor{};
    std::string name{};
    bool clicked{};
};

float load_error_scale(kinetra::Vec2 viewport);
kinetra::ui::MessageCardLayout load_error_card(const kinetra::ui::Theme &theme, kinetra::Vec2 viewport,
                                               std::string_view message);

class BlueprintScreen {
  public:
    explicit BlueprintScreen(std::filesystem::path directory);

    void refresh(std::vector<StartCard> own);
    void renew(std::vector<StartCard> own, const std::optional<FloorFile> &left = {});
    bool available() const { return menu_ != nullptr; }
    bool open_floor(const FloorFile &floor, kinetra::Vec2 mouse = {-1, -1});
    void light_open_file();
    bool panel_open() const { return panel_.has_value(); }
    void close_panel() { panel_.reset(); }
    void renamed(std::vector<StartCard> own, const FloorFile &floor);
    void changed_elsewhere(std::vector<StartCard> own, const FloorFile &floor, std::string reason);
    void refuse(const FloorFile &floor, std::string reason);
    void saved_file(const kinetra_lab::HandedOut &handed);
    void opened(std::vector<StartCard> own, const OpenedFloor &opened, kinetra::Vec2 mouse);
    void removed(std::vector<StartCard> own);
    void still_there(std::vector<StartCard> own, const FloorFile &floor, std::string reason);

    ScreenEvent update(const kinetra::Input &input, kinetra::Vec2 viewport, std::string_view message = {});
    void draw(kinetra::Runtime &runtime, std::string_view message);
    void explain(kinetra::ui::Frame &frame, kinetra::Vec2 viewport) const;

  private:
    void show(std::vector<StartCard> own, std::size_t selected);
    void paint_shipped();
    void relist(std::vector<StartCard> own, const FloorFile &floor);
    void open_panel(std::size_t card, kinetra::Vec2 mouse);
    ScreenEvent choose(std::size_t card, const kinetra::Input &input, std::string_view message);
    ScreenEvent read_panel(const kinetra::Input &input, kinetra::Vec2 viewport);

    std::filesystem::path directory_;
    std::vector<StartCard> shipped_, cards_;
    std::unique_ptr<kinetra::LaunchMenu> menu_;
    std::optional<FloorPanel> panel_;
    std::size_t opened_{};
    bool touched_{}, unpainted_{};
};
}
