#pragma once

#include <kinetra/simulation/math.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/input.h>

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

class WatchHands {
  public:
    WatchControls read(const WatchActions &actions, const kinetra::Input &input);

  private:
    bool held_{}, used_{true};
};

}
