#pragma once

#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/view/ui/layout.h>
#include <kinetra/view/ui/theme.h>

#include <functional>
#include <span>
#include <string>
#include <vector>

namespace skatepark {

class ScreenWords {
  public:
    using Words = std::function<void(kinetra::Runtime &, const kinetra::ui::Theme &)>;

    void make_way(kinetra::ui::Frame &frame, kinetra::ui::Rect panel);
    void add(kinetra::ui::Rect area, Words words);
    void add_with_icon(std::vector<kinetra::ui::Rect> areas, Words words);
    void draw(kinetra::Runtime &runtime, const kinetra::ui::Theme &theme);

  private:
    struct Waiting {
        std::vector<kinetra::ui::Rect> areas;
        Words words;
    };
    std::vector<Waiting> waiting_;
};

void draw_button(kinetra::ui::Frame &frame, kinetra::ui::Rect rect, std::string text,
                 const kinetra::ui::FrameStyle &style, kinetra::Color color, ScreenWords &words);
void draw_button(kinetra::ui::Frame &frame, kinetra::ui::Rect rect, std::string text, bool lit,
                 ScreenWords &words);
void draw_strip(kinetra::ui::Frame &frame, const std::vector<kinetra::ui::StatusRow> &rows,
                const kinetra::ui::StatusStripLayout &layout, float scale, ScreenWords &words);
void draw_controls(kinetra::ui::Frame &frame, std::span<const kinetra::ui::TouchControlState> controls,
                   kinetra::Vec2 viewport, ScreenWords &words);
void draw_settings(kinetra::ui::Frame &frame, const kinetra::SettingsOverlay &settings, kinetra::Vec2 pointer,
                   ScreenWords &words);

}
