#pragma once

#include "skatepark/park.h"

#include <kinetra/runtime/session.h>

#include <memory>

namespace skatepark {

std::unique_ptr<kinetra::Session> create_session(Park park);

}
