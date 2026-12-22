#pragma once

#include "skatepark/park.h"
#include "skatepark/rider.h"
#include "skatepark/riders.h"

#include <kinetra/runtime/session.h>
#include <kinetra/runtime/ui/status_strip.h>

#include <cstddef>
#include <memory>
#include <vector>

namespace skatepark {

class RideSession : public kinetra::Session {
  public:
    virtual const Rider &rider() const = 0;
    virtual const Riders &others() const = 0;
    virtual bool paused() const = 0;
    virtual std::vector<kinetra::ui::StatusRow> status() const = 0;
};

std::unique_ptr<RideSession> create_session(Park park, const Spot &start = {}, std::size_t others = 0);

}
