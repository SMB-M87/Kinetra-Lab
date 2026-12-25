#pragma once

#include <kinetra/simulation/math.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/input.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace skatepark {

enum class WatchAction { ride, next, camera, pause, second, nearer, farther, count };

using WatchBindings = kinetra::Bindings<WatchAction>;
using WatchActions = kinetra::Actions<WatchAction>;

struct WatchControls {
    kinetra::Vec2 move{}, look{}, second{}, drag{};
    float zoom{}, zoom_held{};
    bool ride{}, next{}, camera{}, pause{};

    bool idle() const;
};

const WatchBindings &watch_bindings();

class BegunHere {
  public:
    kinetra::Input only(kinetra::Input input);
    void forget_fingers() { fingers_.clear(); }

  private:
    std::array<bool, static_cast<std::size_t>(kinetra::Key::count)> keys_{};
    std::vector<std::uint64_t> fingers_{};
};

class WatchHands {
  public:
    WatchControls read(const WatchActions &actions, const kinetra::Input &input);

  private:
    bool held_{}, used_{true};
};

}
