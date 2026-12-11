#include "i4sim/presentation/detail/blueprint_screen.h"

#include "i4sim/blueprint/blueprint.h"

#include <kinetra/runtime/hud_text.h>
#include <kinetra/view/actions.h>

#include <algorithm>
#include <stdexcept>
#include <string>
#include <utility>

namespace i4sim {
namespace {
using namespace kinetra;

/// Subdirectory of the catalog with the showcase scenes, listed under one SHOWCASE row.
constexpr const char *showcase_directory = "showcase";
} // namespace

BlueprintScreen::BlueprintScreen(std::filesystem::path directory) : directory_(std::move(directory)) {
}

void BlueprintScreen::refresh() {
    files_.clear();
    showcase_files_.clear();
    menu_.reset();
    files_ = discover_blueprints(directory_);
    const auto showcase = directory_ / showcase_directory;
    if (std::filesystem::is_directory(showcase))
        showcase_files_ = discover_blueprints(showcase);
    if (files_.empty() && showcase_files_.empty())
        throw std::runtime_error("No JSON blueprints found in " + directory_.string());
    // LAUNCHER on every page leaves i4sim, so the launcher is one click away from both pages.
    menu_ = std::make_unique<LaunchMenu>(choices(), "I4SIM LOADSCREEN", LauncherButton::every_page);
}

std::vector<LaunchChoice> BlueprintScreen::choices() const {
    std::vector<LaunchChoice> result;
    // One row whose second page lists the scenes, so the catalog stays one page per group.
    // It comes first: the scenes are what a new viewer should see first.
    if (!showcase_files_.empty()) {
        std::vector<std::string> scenes;
        for (const auto &file : showcase_files_)
            scenes.push_back(file.stem().string());
        result.push_back({"SHOWCASE", "SCENES WITH THEIR OWN SETUP", std::move(scenes), 0});
    }
    for (const auto &file : files_)
        result.push_back({file.stem().string(), "JSON BLUEPRINT", {}, 0});
    return result;
}

ScreenEvent BlueprintScreen::update(const Input &input, Vec2 viewport, std::string_view message) {
    const auto actions = kinetra::ui_actions(input);
    const bool leave = actions[UiAction::back].started || actions[UiAction::menu].started;
    if (leave && menu_ && menu_->configuring()) {
        // On the SHOWCASE page, Escape and M go back to the blueprint list, which LaunchMenu
        // does on its UiAction::menu; the launcher itself only sees that action from a session.
        Input back;
        const auto ui = kinetra::default_ui_bindings();
        for (const Key key : ui[std::size_t(UiAction::menu)].chords.front())
            back.pressed[std::size_t(key)] = true;
        back.mouse = input.mouse;
        menu_->update(back, viewport);
        return {};
    }
    if (leave)
        return {ScreenAction::leave, {}};
    if (!menu_)
        return {actions[UiAction::confirm].started ? ScreenAction::rediscover : ScreenAction::none, {}};
    const auto choice = menu_->update(input, viewport, message);
    if (menu_->error_closed())
        return {ScreenAction::dismiss, {}};
    if (choice) {
        // The SHOWCASE row, when there is one, precedes the blueprints; its configuration
        // is the scene.
        const bool showcase = !showcase_files_.empty();
        if (showcase && choice->application == 0)
            return {ScreenAction::load, showcase_files_.at(choice->configuration)};
        return {ScreenAction::load, files_.at(choice->application - (showcase ? 1 : 0))};
    }
    if (menu_->exit_requested())
        return {ScreenAction::exit, {}};
    return {menu_->launcher_requested() ? ScreenAction::leave : ScreenAction::none, {}};
}

void BlueprintScreen::explain(kinetra::ui::Frame &frame, Vec2 viewport) const {
    if (!menu_)
        return;
    const auto layout = menu_->layout(viewport);
    const Vec2 half_row = Vec2{150, 20} * layout.scale;
    // The rows of the page draw() shows: from the first row of the highlighted row's page. The
    // SHOWCASE row, when there is one, is the first of the list; its page lists the scenes.
    const std::size_t first = menu_->selected() / MenuLayout::page_size * MenuLayout::page_size;
    for (std::size_t row = 0; row < layout.visible_rows && first + row < menu_->row_count(); ++row) {
        const std::string_view card = menu_->configuring() ? "i4sim.screen.scene"
                                      : !showcase_files_.empty() && first + row == 0
                                          ? "i4sim.screen.showcase"
                                          : "i4sim.screen.blueprint";
        frame.explain({layout.row_center(row) - half_row, half_row * 2}, card);
    }
    const Vec2 half_button = Vec2{MenuLayout::footer_half_width, 14} * layout.scale;
    for (const auto &[button, card] : {std::pair{FooterButton::launcher, "i4sim.screen.launcher"},
                                       std::pair{FooterButton::exit, "i4sim.screen.exit"}})
        if (const auto x = menu_->footer_x(button))
            frame.explain({layout.footer_center(*x) - half_button, half_button * 2}, card);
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
