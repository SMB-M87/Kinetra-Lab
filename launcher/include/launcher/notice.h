#pragma once

#include <kinetra/runtime/session.h>

#include <string>
#include <string_view>

namespace launcher {

class Notice : public kinetra::Session {
  public:
    Notice(std::string title, std::string text, std::string window);

    void advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) override;
    void render(kinetra::Runtime &runtime) override;
    std::string title() override { return window_; }
    kinetra::SessionRequest request() const override;
    bool close_on_escape() const override { return false; }

    const std::string &heading() const { return title_; }
    const std::string &text() const { return text_; }

  private:
    std::string title_, text_, window_;
    bool leaving_{false};
};

void draw_notice(kinetra::Runtime &runtime, const std::string &title, const std::string &text,
                 std::string_view footer);

}
