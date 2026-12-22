#pragma once

#include "reversi/board.h"
#include "reversi/presentation/layout.h"
#include "reversi/presentation/pace.h"
#include "reversi/presentation/table.h"

#include <kinetra/view/camera.h>
#include <kinetra/view/motion.h>
#include <kinetra/view/particles.h>
#include <kinetra/view/ui/theme.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace reversi {
enum class MomentKind : std::uint8_t { place, flip, pass, won, lost, drew };

struct Moment {
    MomentKind kind{};
    Square square{Move::no_square};
    int steps{};

    friend constexpr bool operator==(const Moment &, const Moment &) = default;
};

struct DiscPose {
    Side side{Side::black};
    float open{1};
    float swell{1};
    std::optional<float> flight{};
    bool marked{};
};

class Effects {
  public:
    explicit Effects(const Table &table);

    void advance(double elapsed, const Table &table, const kinetra::ui::Motion &motion);
    void follow(const Table &table);
    void point_at(std::optional<Square> square) { pointed_ = square; }
    void throw_sparks(const Table &table, const Layout &layout, const kinetra::Camera2D &camera,
                      const kinetra::ui::Motion &motion);

    std::span<const Moment> moments() const { return moments_; }
    void clear_moments() { moments_.clear(); }

    DiscPose disc(Square square, const Table &table, const kinetra::ui::Motion &motion) const;
    float ring_scale(Square square) const;
    float glow(const kinetra::ui::Motion &motion) const;
    const kinetra::ParticleField &sparks() const { return sparks_; }
    bool end_shown(const Table &table) const;

  private:
    void begin(const Table &table);
    void breathe(double elapsed, const kinetra::ui::Motion &motion);

    std::uint32_t seed_{};
    std::size_t moves_{};
    double since_{};
    bool settled_{};
    bool given_up_{};
    std::vector<Moment> moments_;
    kinetra::Pulse placed_;
    kinetra::Transition breath_;
    std::vector<kinetra::Transition> pointed_at_;
    std::optional<Square> pointed_;
    kinetra::ParticleField sparks_;
};
}
