#pragma once

#include "skatepark/build_controls.h"
#include "skatepark/builder.h"
#include "skatepark/park_change.h"
#include "skatepark/presentation/build_bar.h"
#include "skatepark/presentation/build_camera.h"
#include "skatepark/presentation/build_ghost.h"
#include "skatepark/presentation/park_model.h"

#include <kinetra/runtime/lit_scene.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/eye_camera.h>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace skatepark {

inline constexpr std::size_t most_triangles = 150000, surroundings_triangles = 14568,
                             player_triangles = std::size_t{2} * 4326, ghost_triangles = 2780;
inline constexpr std::size_t most_park_triangles =
    most_triangles - surroundings_triangles - player_triangles - ghost_triangles;

struct BuiltPark {
    Park &park;
    ParkScene &place;
    ParkModel &model;

    void change(const Park &after);
};

struct BuildStep {
    bool changed{}, ride{}, parks{};
};

class BuildMode {
  public:
    explicit BuildMode(const Spot &start) : wanted_start_(start), start_(start) {}

    bool open() const { return open_; }
    bool enter(const BuiltPark &built, const RiderState &ride, const kinetra::EyeView &from,
               kinetra::Device device, bool calm);
    BarPress frame(kinetra::ui::Frame &frame, kinetra::Vec2 viewport, ScreenWords &words);
    BuildStep advance(const kinetra::Input &input, const BarPress &pressed, double elapsed,
                      kinetra::Vec2 viewport, BuiltPark built);
    void hold(const kinetra::Input &input);
    void show(const ParkScene &place, std::vector<kinetra::LitPiece> &pieces);

    kinetra::EyeCamera eye(kinetra::Vec2 viewport) const { return camera_.eye(viewport); }
    const Spot &start() const { return start_; }
    kinetra::Vec2 marker() const { return marker_; }
    std::size_t tool() const { return tool_; }
    const std::vector<Tool> &tools() const { return tools_; }
    std::optional<std::size_t> held() const { return held_; }
    std::optional<std::size_t> pointed() const { return pointed_; }
    const std::optional<Attempt> &attempt() const { return attempt_; }
    const std::optional<BarPlace> &focus() const { return focus_; }
    const BarLayout &layout() const { return layout_; }
    float full() const { return full_; }
    BuildTold told() const;

  private:
    struct Asked {
        std::size_t tool{};
        kinetra::Vec2 place{};
        int turn{};
        std::optional<std::size_t> held{};
        std::uint64_t change{};
        bool operator==(const Asked &other) const {
            return tool == other.tool && place.x == other.place.x && place.y == other.place.y &&
                   turn == other.turn && held == other.held && change == other.change;
        }
    };
    struct Aim {
        kinetra::Vec2 marker{};
        std::optional<kinetra::SolidHandle> solid{};
    };
    struct Counted {
        Part part{};
        std::size_t triangles{};
    };
    struct Note {
        std::string text{};
        double left{};
        bool refused{}, passed{};
    };

    void point(const kinetra::Input &input, const BuildActions &before, double elapsed,
               kinetra::Vec2 viewport, const BuiltPark &built);
    void point_with_mouse(const BuildActions &before, double elapsed, kinetra::Vec2 viewport,
                          const BuiltPark &built);
    void point_at(kinetra::Vec2 pixel, kinetra::Vec2 viewport, const BuiltPark &built);
    void settle();
    bool step(double elapsed, const BuildActions &before);
    void move_focus(const BuildActions &before);
    void mark(kinetra::Vec2 at, const Park &park);
    void find_pointed(const BuiltPark &built);
    void press(const BarPlace &on, BuiltPark &built, BuildStep &done);
    void act(BuildAction action, BuiltPark &built, BuildStep &done);
    void choose(std::size_t tool);
    void put(BuiltPark &built, BuildStep &done);
    void turn(BuiltPark &built, BuildStep &done);
    void remove(BuiltPark &built, BuildStep &done);
    void changed(BuiltPark &built, BuildStep &done, std::string note);
    void tell(std::string what, bool refused = false);
    void pass();
    std::optional<std::size_t> removable(const BuiltPark &built) const;
    void ask(const BuiltPark &built);
    void measure(const BuiltPark &built);
    std::size_t triangles_in(Part part);
    std::size_t triangles_after(const Attempt &attempt);
    bool on_screen_controls(kinetra::Vec2 pixel) const;
    kinetra::Vec2 held_place(const Park &park) const;
    std::string holding(const Park &park) const;

    Spot wanted_start_, start_;
    std::optional<Builder> builder_;
    BuildCamera camera_;
    std::vector<Tool> tools_{build_tools()};
    std::vector<Counted> counted_;
    BarLayout layout_;
    BuildActions actions_{};
    Ghost ghost_, marked_;
    StartFlag flag_;
    FloorMark mark_;
    Asked asked_{};
    std::optional<Attempt> attempt_;
    Note note_;
    kinetra::Vec2 marker_{}, grip_{};
    std::optional<kinetra::Vec2> rests_at_;
    kinetra::Vec2 still_at_{};
    double still_{};
    Aim settled_;
    std::optional<kinetra::SolidHandle> aimed_;
    std::optional<std::size_t> held_, pointed_, removable_;
    std::optional<BarPlace> focus_;
    std::size_t tool_{1}, first_{};
    int turn_{}, held_turn_{};
    std::uint64_t changes_{};
    double wait_{};
    float full_{};
    std::size_t parts_{}, drawn_{};
    std::string holding_;
    kinetra::ui::Rect strip_{};
    bool open_{}, resting_{}, can_undo_{}, bar_by_tab_{};
};

}
