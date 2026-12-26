#pragma once

#include "evo/world.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"

#include <kinetra/runtime/ui/end_screen.h>
#include <kinetra/view/camera.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace evo {
class Application;
struct ShownScene;

class Session : public kinetra_lab::Session {
  public:
    virtual Application &application() = 0;
    virtual const std::optional<kinetra::ui::ExplainCard> &shown_card() const = 0;
    virtual const kinetra::ui::EndScreen *end_screen() const = 0;
    virtual void show(const ShownScene &shown, const kinetra::Camera2D &camera) = 0;
};

std::unique_ptr<Session> create_session(std::uint32_t seed, std::vector<Founder> founders,
                                        const WorldSettings &settings = {},
                                        const std::shared_ptr<kinetra_lab::GuideMemory> &guide = nullptr,
                                        std::optional<Founder> hunter = std::nullopt);
std::unique_ptr<Session> create_session(World world,
                                        const std::shared_ptr<kinetra_lab::GuideMemory> &guide = nullptr,
                                        std::optional<Founder> hunter = std::nullopt);

}
