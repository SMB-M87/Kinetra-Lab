#pragma once

#include "evo/application.h"
#include "evo/captions.h"
#include "evo/presentation/hand_controls.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/input.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/ui/layout.h>
#include <kinetra/view/ui/theme.h>

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace evo {

struct CaptionRoom {
    kinetra::ui::Rect window;
    kinetra::Vec2 subject;
    float reach{};
    std::vector<kinetra::ui::Rect> taken;
    std::vector<kinetra::ui::Rect> panels;
    std::vector<kinetra::ui::Rect> better_seen;
};
kinetra::ui::Rect caption_place(const CaptionRoom &room, kinetra::Vec2 size, float scale,
                                std::optional<kinetra::Vec2> beside = {});

struct CaptionLine {
    kinetra::Vec2 from, to;
};
CaptionLine caption_line(const CaptionRoom &room, const kinetra::ui::Rect &box);

struct Caption {
    std::vector<std::string> lines;
    kinetra::ui::Rect box;
    CaptionLine line;
    float scale{1};
};

class DocumentaryView {
  public:
    void follow(const Application &application, const kinetra::SceneCamera &eye, const HandControls *controls,
                const kinetra::ui::Theme &theme, bool covered = false,
                std::span<const kinetra::ui::Rect> also_taken = {}) {
        follow(application, application.shown_scene(), eye, controls, theme, covered, also_taken);
    }
    void follow(const Application &application, const ShownScene &shown, const kinetra::SceneCamera &eye,
                const HandControls *controls, const kinetra::ui::Theme &theme, bool covered = false,
                std::span<const kinetra::ui::Rect> also_taken = {});
    const Caption *caption() const { return caption_ ? &*caption_ : nullptr; }

  private:
    std::optional<Story> told_;
    kinetra::Vec2 beside_;
    std::optional<Caption> caption_;
};

void draw_caption(kinetra::Runtime &runtime, const Caption &caption);
void explain_caption(kinetra::ui::Frame &frame, const Caption &caption);

inline constexpr float cinema_button_width = 56;
bool press_cinema(const Application &application, const kinetra::Input &input, kinetra::Vec2 viewport,
                  const HandControls *controls, const kinetra::ui::Theme &theme);
void draw_cinema_button(kinetra::Runtime &runtime, const Application &application);
void explain_cinema_button(kinetra::ui::Frame &frame, const Application &application, kinetra::Vec2 viewport);

}
