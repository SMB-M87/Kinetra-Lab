#include "launcher/attract.h"

#include "kinetra_lab/guide.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <stdexcept>
#include <utility>

namespace launcher {
namespace {
using Create = std::function<std::unique_ptr<kinetra::Session>(kinetra::Camera2D &)>;

Create preview_of(const kinetra::ApplicationRegistration &lab, std::string_view card) {
    const auto &cards = lab.choice.configurations;
    const auto found = std::ranges::find(cards, card);
    if (found == cards.end())
        return [](kinetra::Camera2D &) { return nullptr; };
    return [preview = lab.preview, index = static_cast<std::size_t>(found - cards.begin())](
               kinetra::Camera2D &camera) { return preview(camera, index); };
}

Create played_dotio(Create preview) {
    return [preview = std::move(preview)](kinetra::Camera2D &camera) -> std::unique_ptr<kinetra::Session> {
        auto session = preview(camera);
        if (!dynamic_cast<dotio::Session *>(session.get()))
            return nullptr;
        std::unique_ptr<dotio::Session> game(dynamic_cast<dotio::Session *>(session.release()));
        return std::make_unique<PlayedDotio>(std::move(game));
    };
}
}

std::string attract_caption(std::string_view lab) {
    return std::string(lab) + "  -  PRESS ANY KEY OR TAP";
}

PlayedDotio::PlayedDotio(std::unique_ptr<dotio::Session> game) : game_(std::move(game)) {
    if (!game_)
        throw std::invalid_argument("PlayedDotio needs a game");
}

void PlayedDotio::advance(double elapsed, const kinetra::Input &, kinetra::Camera2D &camera) {
    game_->advance(elapsed, player_.next(elapsed, game_->application(), camera), camera);
}

kinetra::AttractSettings attract(const Options &options,
                                 const std::vector<kinetra::ApplicationRegistration> &registrations) {
    kinetra::AttractSettings result;
    const auto lab = [&](Variant variant) -> const kinetra::ApplicationRegistration & {
        return registrations.at(static_cast<std::size_t>(variant));
    };
    const auto add = [&](Variant variant, Create create) {
        result.scenes.push_back(
            {attract_caption(lab(variant).choice.name), std::move(create), lab(variant).theme});
    };
    add(Variant::demo, preview_of(lab(Variant::demo), attract_demo_scene));
    add(Variant::dotio, played_dotio(preview_of(lab(Variant::dotio), attract_dotio_scene)));
    add(Variant::i4sim, preview_of(lab(Variant::i4sim), attract_i4sim_scene));
    const auto run = options.guide      ? options.guide
                     : options.settings ? kinetra_lab::lab_memory(options.settings, "evo")
                                        : nullptr;
    add(Variant::evo,
        [seed = options.seed, guide = kinetra_lab::preview_memory(run)](kinetra::Camera2D &camera) {
            camera.position = {};
            return start_evo(seed, static_cast<std::size_t>(attract_evo_scene), guide);
        });
    return result;
}
}
