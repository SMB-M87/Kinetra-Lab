#pragma once
#include "demo/scenario.h"
#include "demo/world/scene_layout.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include <cstdint>
#include <memory>
#include <string>

namespace demo {
class Application;

class Session : public kinetra_lab::Session {
  public:
    virtual const Application &application() const = 0;
};

using GuideMemory = kinetra_lab::GuideMemory;

std::unique_ptr<Session> create_session(int count, std::uint32_t seed, Scenario scenario = Scenario::terrain,
                                        std::shared_ptr<GuideMemory> guide = {});
std::unique_ptr<Session> create_session(std::uint32_t seed, const SceneLayout &layout, std::string name,
                                        std::shared_ptr<GuideMemory> guide = {});
}
