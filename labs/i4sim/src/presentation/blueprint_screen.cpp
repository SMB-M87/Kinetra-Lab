#include "i4sim/presentation/detail/blueprint_screen.h"

#include "i4sim/blueprint/blueprint.h"

#include <kinetra/runtime/hud_text.h>
#include <kinetra/view/actions.h>

#include <stdexcept>
#include <string>
#include <utility>

#include <kinetra/runtime/launcher.h>

namespace i4sim {
using namespace kinetra;

BlueprintScreen::BlueprintScreen(std::filesystem::path directory) : directory_(std::move(directory)) {
}

void BlueprintScreen::refresh() {
    cards_.clear();
    menu_.reset();
    cards_ = catalog_cards(directory_);
    if (cards_.empty())
        throw std::runtime_error("No JSON blueprints found in " + directory_.string());
    // LAUNCHER leaves i4sim, so the launcher is one click away.
    menu_ = std::make_unique<LaunchMenu>(choices(), "I4SIM LOADSCREEN", LauncherButton::every_page);
}

std::vector<LaunchChoice> BlueprintScreen::choices() const {
    std::vector<LaunchChoice> result;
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
    if (choice)
        return {ScreenAction::load, cards_.at(choice->application).path};
    if (menu_->exit_requested())
        return {ScreenAction::exit, {}};
    return {menu_->launcher_requested() ? ScreenAction::leave : ScreenAction::none, {}};
}

void BlueprintScreen::explain(kinetra::ui::Frame &frame, Vec2 viewport) const {
    if (!menu_)
        return;
    const auto layout = menu_->layout(viewport);
    // The cards of the page draw() shows.
    const std::size_t first = menu_->page() * MenuLayout::page_size;
    for (std::size_t slot = 0; slot < MenuLayout::page_size && first + slot < cards_.size(); ++slot)
        frame.explain(layout.card(slot),
                      cards_[first + slot].showcase ? "i4sim.screen.scene" : "i4sim.screen.blueprint");
    if (menu_->shows(FooterButton::launcher))
        frame.explain(layout.launcher_button, "i4sim.screen.launcher");
    if (menu_->shows(FooterButton::exit))
        frame.explain(layout.exit_button, "i4sim.screen.exit");
}

void BlueprintScreen::draw(Runtime &runtime, std::string_view message) const {
    if (menu_) {
        menu_->draw(runtime, message);
        return;
    }
    runtime.begin();
    const auto top = [](int row) { return hud::margin + static_cast<float>(row) * hud::line_height; };
    draw_text(runtime, "I4SIM LOAD ERROR - ESC TO LAUNCHER", {hud::margin, top(0)}, hud::text_scale,
              hud::error_color);
    draw_text(runtime, "ENTER RETRIES BLUEPRINT DISCOVERY", {hud::margin, top(1)}, hud::text_scale,
              runtime.theme().colors.bright);
    // The message sits at the bottom, as below the menu when blueprints load, and may use
    // every line below the two above; it can hold a long path.
    hud::draw_error(runtime, message, 1, hud::lines_below(runtime.camera.viewport, top(2)));
    runtime.end();
}
} // namespace i4sim
