#pragma once

#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include "skatepark/park.h"
#include "skatepark/presentation/build_mode.h"
#include "skatepark/presentation/parks_screen.h"
#include "skatepark/presentation/ride_sound.h"
#include "skatepark/presentation/watch_session.h"
#include "skatepark/rider.h"
#include "skatepark/riders.h"

#include <kinetra/runtime/lit_scene.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <kinetra/view/eye_camera.h>

#include <cstddef>
#include <memory>
#include <vector>

namespace skatepark {

enum class RideView { behind, map, count };

class RideSession : public kinetra_lab::Session {
  public:
    virtual const Rider &rider() const = 0;
    virtual const Riders &others() const = 0;
    virtual bool paused() const = 0;
    virtual RideView view() const = 0;
    virtual const kinetra::EyeView &eye() const = 0;
    virtual const kinetra::LitScene &scene() const = 0;
    virtual const RideSound &ride_sound() const = 0;
    virtual std::vector<kinetra::ui::StatusRow> strip() const = 0;
    virtual const BuildMode &build() const = 0;
    virtual const ParksScreen &parks() const = 0;
    virtual const Park &park() const = 0;
    virtual const ParkScene &place() const = 0;
    virtual const ParkModel &model() const = 0;
    virtual void open_watch() = 0;
    virtual void watch_by_frame_time() = 0;
    virtual const WatchSession *watch() const = 0;
};

std::unique_ptr<RideSession> create_session(Park park, const Spot &start = {},
                                            const std::shared_ptr<kinetra_lab::GuideMemory> &guide = {},
                                            std::size_t others = 0);

}
