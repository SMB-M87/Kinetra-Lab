#pragma once
#include "dotio/presentation/scripted_player.h"
#include "dotio/presentation/session.h"
#include "launcher/applications.h"

#include <kinetra/runtime/attract.h>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace launcher {

inline constexpr std::string_view attract_demo_scene = "CIRCLE";
inline constexpr std::string_view attract_dotio_scene = "MEDIUM";
inline constexpr std::string_view attract_i4sim_scene = "h-crossing";
inline constexpr EvoHabitat attract_evo_scene = EvoHabitat::open_world;

std::string attract_caption(std::string_view lab);

kinetra::AttractSettings attract(const Options &options,
                                 const std::vector<kinetra::ApplicationRegistration> &registrations);

class PlayedDotio final : public kinetra::Session {
  public:
    explicit PlayedDotio(std::unique_ptr<dotio::Session> game);
    void advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) override;
    void render(kinetra::Runtime &runtime) override { game_->render(runtime); }
    std::string title() override { return game_->title(); }
    kinetra::SessionRequest request() const override { return game_->request(); }
    [[nodiscard]] dotio::Session &game() const { return *game_; }

  private:
    std::unique_ptr<dotio::Session> game_;
    dotio::ScriptedPlayer player_;
};

}
