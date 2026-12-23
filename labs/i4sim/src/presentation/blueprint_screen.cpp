#include "i4sim/presentation/detail/blueprint_screen.h"

#include "i4sim/blueprint/blueprint.h"
#include "i4sim/presentation/theme.h"

#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <kinetra/view/actions.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <utility>

#include <kinetra/runtime/launcher.h>

namespace i4sim {
using namespace kinetra;

namespace {
constexpr std::size_t own_cards = 1;

constexpr int picture_width = 320, picture_height = 180, plus_reach = 20, plus_half_width = 3;

std::shared_ptr<const RgbaImage> new_floor_picture() {
    const auto &colors = theme().colors;
    const std::array channels{colors.accent.r, colors.accent.g, colors.accent.b};
    std::vector<std::uint8_t> pixels;
    pixels.reserve(std::size_t(picture_width) * picture_height * 4);
    for (int y = 0; y < picture_height; ++y)
        for (int x = 0; x < picture_width; ++x) {
            const int across = std::abs(2 * x + 1 - picture_width),
                      down = std::abs(2 * y + 1 - picture_height);
            const bool plus =
                std::max(across, down) < 2 * plus_reach && std::min(across, down) < 2 * plus_half_width;
            for (const float channel : channels)
                pixels.push_back(plus ? std::uint8_t(channel * 255) : std::uint8_t{8});
            pixels.push_back(255);
        }
    return std::make_shared<const RgbaImage>(picture_width, picture_height, pixels);
}
}

BlueprintScreen::BlueprintScreen(std::filesystem::path directory) : directory_(std::move(directory)) {
}

void BlueprintScreen::refresh() {
    cards_.clear();
    menu_.reset();
    cards_ = catalog_cards(directory_);
    if (cards_.empty())
        throw std::runtime_error("No JSON blueprints found in " + directory_.string());
    menu_ = std::make_unique<LaunchMenu>(choices(), "I4SIM LOADSCREEN", LauncherButton::every_page);
}

std::vector<LaunchChoice> BlueprintScreen::choices() const {
    std::vector<LaunchChoice> result;
    result.push_back(
        {"NEW FLOOR", "Start from a small floor that already runs.", {}, 0, new_floor_picture(), {}, {}});
    for (const auto &card : cards_)
        result.push_back({card.name, card.text, {}, 0});
    return result;
}

ScreenEvent BlueprintScreen::update(const Input &input, Vec2 viewport, std::string_view message) {
    const auto actions = kinetra::ui_actions(input);
    if (actions[UiAction::back].started || actions[UiAction::menu].started)
        return {ScreenAction::leave, {}};
    if (!menu_)
        return {actions[UiAction::confirm].started ? ScreenAction::rediscover : ScreenAction::none, {}};
    const auto choice = menu_->update(input, viewport, message);
    if (menu_->error_closed())
        return {ScreenAction::dismiss, {}};
    if (choice && choice->application < own_cards)
        return {ScreenAction::new_floor, {}};
    if (choice)
        return {ScreenAction::load, cards_.at(choice->application - own_cards).path};
    if (menu_->exit_requested())
        return {ScreenAction::exit, {}};
    return {menu_->launcher_requested() ? ScreenAction::leave : ScreenAction::none, {}};
}

void BlueprintScreen::explain(kinetra::ui::Frame &frame, Vec2 viewport) const {
    if (!menu_)
        return;
    const auto layout = menu_->layout(viewport);
    const std::size_t first = menu_->page() * MenuLayout::page_size;
    for (std::size_t slot = 0; slot < MenuLayout::page_size && first + slot < own_cards + cards_.size();
         ++slot) {
        const std::size_t choice = first + slot;
        frame.explain(layout.card(slot), choice < own_cards                    ? "i4sim.screen.new_floor"
                                         : cards_[choice - own_cards].showcase ? "i4sim.screen.scene"
                                                                               : "i4sim.screen.blueprint");
    }
    if (menu_->shows(FooterButton::launcher))
        frame.explain(layout.launcher_button, "i4sim.screen.launcher");
    if (menu_->shows(FooterButton::exit))
        frame.explain(layout.exit_button, "i4sim.screen.exit");
}

float load_error_scale(Vec2 viewport) {
    return std::min(hud::text_scale, viewport.x / 270);
}

kinetra::ui::MessageCardLayout load_error_card(const kinetra::ui::Theme &theme, Vec2 viewport,
                                               std::string_view message) {
    const float top = hud::margin + hud::line_height;
    return kinetra::ui::message_card_layout(theme, {"The blueprints did not load", std::string(message)},
                                            {{0, top}, {viewport.x, std::max(0.f, viewport.y - top)}},
                                            load_error_scale(viewport));
}

void BlueprintScreen::draw(Runtime &runtime, std::string_view message) const {
    if (menu_) {
        menu_->draw(runtime, message);
        return;
    }
    const auto &theme = runtime.theme();
    runtime.begin();
    kinetra::ui::draw_text(runtime, theme, kinetra::ui::TextRole::body,
                           "Enter tries again, Esc goes to the launcher", {hud::margin, hud::margin},
                           load_error_scale(runtime.camera.viewport), theme.colors.text);
    kinetra::ui::draw_message_card(runtime, theme, load_error_card(theme, runtime.camera.viewport, message),
                                   load_error_scale(runtime.camera.viewport), 1);
    runtime.end();
}
}
