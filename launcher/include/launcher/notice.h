#pragma once
// A notice between two pages of the launcher (SMB-M87/Kinetra-Lab#502): a panel that says what
// a row did or why it could not start, such as where SAVE AS FILE wrote a scene, until Enter,
// Space, Escape, the gamepad's A or B, or a click goes back to the page the row is on.

#include <kinetra/runtime/session.h>

#include <string>
#include <string_view>

namespace launcher {

/// A session that only shows `title` and `text` and then asks for its lab's page again.
class Notice : public kinetra::Session {
  public:
    /// A notice titled `title` (the panel's heading) saying `text`, wrapped to the panel; a line
    /// break starts a new line. `window` is the window's title while it shows.
    Notice(std::string title, std::string text, std::string window);

    /// Enter, Space, Escape, the gamepad's A or B, or a click asks for the configurations; nothing
    /// else happens.
    void advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) override;
    /// The panel in the middle of the window, in the runtime's theme.
    void render(kinetra::Runtime &runtime) override;
    std::string title() override { return window_; }
    kinetra::SessionRequest request() const override;
    /// Escape goes back to the page instead of closing the window.
    bool close_on_escape() const override { return false; }

    /// The heading and the text the notice shows.
    const std::string &heading() const { return title_; }
    const std::string &text() const { return text_; }

  private:
    std::string title_, text_, window_;
    bool leaving_{false};
};

/// Draws a notice's panel in the middle of the window, in the runtime's theme: `title` as its
/// heading, `text` wrapped to it (a line break starts a new line), and `footer`, the keys that
/// leave it, small below. Notice and the sessions that wait like one (ImportWait) draw with it.
void draw_notice(kinetra::Runtime &runtime, const std::string &title, const std::string &text,
                 std::string_view footer);

} // namespace launcher
