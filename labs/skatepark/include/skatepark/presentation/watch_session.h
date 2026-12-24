#pragma once

#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include "skatepark/park.h"
#include "skatepark/presentation/appearance.h"
#include "skatepark/presentation/crowd.h"
#include "skatepark/presentation/park_model.h"
#include "skatepark/presentation/surroundings_model.h"
#include "skatepark/presentation/watch_camera.h"
#include "skatepark/shown_riders.h"
#include "skatepark/watch_look.h"

#include <kinetra/runtime/lit_scene.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/eye_camera.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace skatepark {

class WatchSession : public kinetra_lab::Session {
  public:
    virtual bool left() const = 0;
    virtual bool occupied() const = 0;
    virtual std::size_t asked_riders() const = 0;
    virtual bool rides_by_frame_time() const = 0;
    virtual void worked(double seconds) = 0;
    virtual const Riders &riders() const = 0;
    virtual std::vector<SeenRider> seen() const = 0;
    virtual const ShownRiders &shown() const = 0;
    virtual std::optional<std::size_t> chosen() const = 0;
    virtual bool paused() const = 0;
    virtual WatchView view() const = 0;
    virtual const kinetra::EyeView &eye() const = 0;
    virtual const kinetra::LitScene &scene() const = 0;
    virtual std::vector<kinetra::ui::StatusRow> strip() const = 0;
};

struct WatchedPark {
    const Park &park;
    const ParkScene &place;
    ParkModel &model;
    const SurroundingsModel &surroundings;
    Appearance &appearance;
    bool &frame_times;
    std::shared_ptr<const kinetra::RgbaImage> murals;
};

struct WatchStart {
    std::size_t riders{look::first_riders};
    std::uint32_t seed{1};
    kinetra::Device device{};
    bool by_frame_time{};
};

std::unique_ptr<WatchSession> create_watch(const WatchedPark &watched,
                                           const std::shared_ptr<kinetra_lab::GuideMemory> &guide = {},
                                           const WatchStart &start = {});

}
