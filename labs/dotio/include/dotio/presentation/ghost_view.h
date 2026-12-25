#pragma once

#include "dotio/ghost.h"
#include "dotio/presentation/presentation.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/scene_camera.h>

#include <optional>
#include <string>

namespace dotio {

inline constexpr kinetra::Color ghost_color{0.72f, 0.6f, 1};
inline constexpr kinetra::Color ghost_text_color{0.8f, 0.72f, 1};
inline constexpr kinetra::Color ghost_ahead_color{0.75f, 1, 0.55f};
inline constexpr kinetra::Color ghost_behind_color{1, 0.6f, 0.5f};
inline constexpr float ghost_opacity = 0.45f;
inline constexpr float ghost_outline = 1;
inline constexpr MomentTextStyle ghost_text{.scale = 0.85f, .highest_share = 0.128f};

std::string ghost_label(const Ghost &ghost);
std::string ghost_standing(int kills_ahead);

void draw_ghost_trail(kinetra::Runtime &runtime, const Ghost &ghost, kinetra::Vec2 offset);
void draw_ghost_body(kinetra::Runtime &runtime, const Ghost &ghost, kinetra::Vec2 offset);
void draw_ghost_ring(kinetra::Runtime &runtime, const Ghost &ghost, kinetra::Vec2 offset);

struct GhostText {
    kinetra::ui::Rect area{};
    float scale{};
};
std::optional<GhostText> ghost_label_place(const kinetra::SceneCamera &eye, const Ghost &ghost,
                                           kinetra::Vec2 offset, float text_width);
void draw_ghost_label(kinetra::Runtime &runtime, const Ghost &ghost, kinetra::Vec2 offset,
                      kinetra::SceneView view);
void explain_ghost(kinetra::ui::Frame &frame, const Ghost &ghost, kinetra::Vec2 offset);

}
