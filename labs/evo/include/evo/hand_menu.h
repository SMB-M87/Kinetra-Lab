#pragma once

#include "evo/application.h"
#include "evo/hand.h"
#include "evo/picking.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/ui/layout.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace evo {

struct HandThing {
    HandTarget target{HandTarget::ground};
    kinetra::Vec2 place;
    std::uint32_t creature{}, world{};
    bool operator==(const HandThing &) const = default;
};

HandThing thing_at(const Application &application, TerrainLook &look, const kinetra::SceneCamera &eye,
                   kinetra::Vec2 pixel, std::optional<std::uint32_t> named = std::nullopt);
bool on_creature(const Application &application, TerrainLook &look, const kinetra::SceneCamera &eye,
                 kinetra::Vec2 pixel, std::uint32_t id, float reach = 0);
std::optional<kinetra::Vec2> place_of(const Application &application, const HandThing &thing);

struct HandMenuSize {
    float scale{1}, line{}, width{};
    std::size_t lines{};

    float height() const;
};

struct HandMenuLayout {
    kinetra::ui::Rect bounds, title, sentence;
    std::vector<kinetra::ui::Rect> lines;
};
HandMenuLayout hand_menu_layout(kinetra::Vec2 corner, const HandMenuSize &size);

struct HandMenuRoom {
    kinetra::ui::Rect area;
    std::vector<kinetra::ui::Rect> taken;

    bool free(kinetra::ui::Rect box) const;
    bool operator==(const HandMenuRoom &) const = default;
};
kinetra::Vec2 hand_menu_corner(kinetra::Vec2 size, kinetra::Vec2 anchor, float clear,
                               const HandMenuRoom &room);

class HandMenu {
  public:
    HandMenu(const Application &application, const HandThing &thing, kinetra::Vec2 clicked);
    HandMenu(const Application &application, const HandThing &thing)
        : HandMenu(application, thing, thing.place) {}

    const HandThing &thing() const { return thing_; }
    kinetra::Vec2 clicked() const { return clicked_; }
    HandTool lit() const { return lit_; }
    void light(HandTool tool) { lit_ = tool; }
    bool lifted() const { return lifted_; }
    void lift(bool up);
    const std::optional<kinetra::Vec2> &aim() const { return aim_; }
    void aim(std::optional<kinetra::Vec2> place);
    kinetra::Vec2 anchor() const { return anchor_; }
    std::span<const HandTool> tools() const { return tools_; }
    void offer(bool lab);

    void place(const HandMenuSize &size, kinetra::Vec2 anchor, float clear, HandMenuRoom room);
    const HandMenuSize &size() const { return size_; }
    std::optional<HandMenuLayout> layout() const;

  private:
    HandThing thing_;
    kinetra::Vec2 clicked_;
    std::vector<HandTool> tools_;
    HandTool lit_{HandTool::food};
    bool lifted_{};
    std::optional<kinetra::Vec2> aim_;
    kinetra::Vec2 anchor_{};
    HandMenuSize size_;
    HandMenuRoom room_;
    std::optional<kinetra::Vec2> corner_;
};

struct HandSentence {
    bool ready{};
    std::string text;
};
HandSentence hand_sentence(const Application &application, HandTool tool, kinetra::Vec2 place,
                           std::optional<std::uint32_t> creature = std::nullopt);
HandSentence hand_sentence(const Application &application, const HandMenu &menu, HandTool tool);

}
