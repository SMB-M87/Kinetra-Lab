#pragma once
// The screen an i4sim session shows while no blueprint is loaded: the catalog as a menu.
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/launcher.h>

#include <filesystem>
#include <kinetra/runtime/ui/frame.h>
#include <memory>
#include <string_view>
#include <vector>

namespace i4sim {
/// What the blueprint screen asks its session to do after a frame of input.
enum class ScreenAction {
    none,
    /// LAUNCHER was clicked, on either page, or Escape or M outside the SHOWCASE page: leave
    /// i4sim for the launcher.
    leave,
    /// EXIT was clicked: end the program.
    exit,
    /// A blueprint was chosen; `ScreenEvent::blueprint` is its path.
    load,
    /// Enter was pressed while the catalog is unavailable: try refresh() again.
    rediscover,
    /// The close button of the error panel over the menu was clicked: clear the message.
    dismiss,
};
/// Outcome of one frame on the blueprint screen.
struct ScreenEvent {
    ScreenAction action{ScreenAction::none};
    /// The chosen file; set only for ScreenAction::load.
    std::filesystem::path blueprint;
};

/// The blueprint catalog as a paged menu: when its `showcase/` subdirectory holds scenes,
/// a first row SHOWCASE whose second page lists them, then one row per JSON file in the
/// catalog directory. Reuses kinetra::LaunchMenu for layout, paging and picking, with a
/// LAUNCHER button on both pages (kinetra::LauncherButton::every_page) beside EXIT.
///
/// A new screen has no catalog until refresh() succeeds. Without one it draws a load-error
/// screen and waits for Enter.
class BlueprintScreen {
  public:
    /// `directory` is the catalog; it is read by refresh(), not here.
    explicit BlueprintScreen(std::filesystem::path directory);

    /// Reads the catalog again. Throws std::filesystem::filesystem_error when the directory
    /// cannot be read and std::runtime_error when it holds no blueprint; the screen then
    /// has no catalog.
    void refresh();
    /// Whether a catalog is listed.
    bool available() const { return menu_ != nullptr; }
    /// Applies one frame of input; `viewport` in logical window pixels. On the SHOWCASE
    /// page, Escape and M return to the blueprint list instead of leaving. `message` is the
    /// one draw() shows: over the menu its error panel takes the pointer first, and its close
    /// button gives ScreenAction::dismiss.
    ScreenEvent update(const kinetra::Input &input, kinetra::Vec2 viewport, std::string_view message = {});
    /// Draws a whole frame: the menu with `message` in an error panel over it, which closes
    /// with its X (kinetra::LaunchMenu::draw()), or without a catalog the load-error screen
    /// with `message` on its bottom lines (kinetra::hud::draw_error()). Both show the message
    /// in the HUD error style, wrapped to the window width.
    void draw(kinetra::Runtime &runtime, std::string_view message) const;
    /// Registers with `frame`, for explain mode, the rows of the page draw() shows and its
    /// LAUNCHER and EXIT buttons (labs/i4sim/docs/cards.md, "The rest of the screen"); nothing
    /// without a catalog.
    void explain(kinetra::ui::Frame &frame, kinetra::Vec2 viewport) const;

  private:
    std::vector<kinetra::LaunchChoice> choices() const;

    std::filesystem::path directory_;
    /// Top-level blueprints and the scenes of the showcase subdirectory, each sorted by name.
    std::vector<std::filesystem::path> files_, showcase_files_;
    std::unique_ptr<kinetra::LaunchMenu> menu_;
};
} // namespace i4sim
