#pragma once

#include "evo/world.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace evo {
class Application;

class Session : public kinetra_lab::Session {
  public:
    virtual Application &application() = 0;
    virtual const std::optional<kinetra::ui::ExplainCard> &shown_card() const = 0;
};

std::unique_ptr<Session> create_session(std::uint32_t seed, std::vector<Founder> founders,
                                        const WorldSettings &settings = {},
                                        const std::shared_ptr<kinetra_lab::GuideMemory> &guide = nullptr,
                                        std::optional<Founder> hunter = std::nullopt);
std::unique_ptr<Session> create_session(World world,
                                        const std::shared_ptr<kinetra_lab::GuideMemory> &guide = nullptr,
                                        std::optional<Founder> hunter = std::nullopt);

}
