#pragma once
#include "i4sim/blueprint/blueprint.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/launcher.h>

#include <filesystem>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <memory>
#include <string_view>
#include <vector>

namespace i4sim {
enum class ScreenAction {
    none,
    leave,
    exit,
    load,
    new_floor,
    rediscover,
    dismiss,
};
struct ScreenEvent {
    ScreenAction action{ScreenAction::none};
    std::filesystem::path blueprint;
};

float load_error_scale(kinetra::Vec2 viewport);
kinetra::ui::MessageCardLayout load_error_card(const kinetra::ui::Theme &theme, kinetra::Vec2 viewport,
                                               std::string_view message);

class BlueprintScreen {
  public:
    explicit BlueprintScreen(std::filesystem::path directory);

    void refresh();
    bool available() const { return menu_ != nullptr; }
    ScreenEvent update(const kinetra::Input &input, kinetra::Vec2 viewport, std::string_view message = {});
    void draw(kinetra::Runtime &runtime, std::string_view message) const;
    void explain(kinetra::ui::Frame &frame, kinetra::Vec2 viewport) const;

  private:
    std::vector<kinetra::LaunchChoice> choices() const;

    std::filesystem::path directory_;
    std::vector<CatalogCard> cards_;
    std::unique_ptr<kinetra::LaunchMenu> menu_;
};
}
