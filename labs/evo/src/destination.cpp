#include "evo/destination.h"

#include "evo/configuration.h"
#include "evo/open_world.h"
#include "evo/saves.h"

#include <algorithm>
#include <exception>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace evo {
namespace {
constexpr std::string_view open_line = "\nhabitat open\n";
constexpr std::size_t heading = 256;

World restored(const std::string &text) {
    std::istringstream in(text);
    auto world = World::restored(in, {});
    if (world.settings().food_patches == 0)
        return world;
    std::istringstream again(text);
    return World::restored(again, with_patches({}));
}

std::optional<Founder> own_hunter(const World &world) {
    const auto founders = world.founders();
    const auto own = std::ranges::find(founders, Role::hunter, &Founder::role);
    return own == founders.end() ? std::nullopt : std::optional{*own};
}

std::vector<std::string> newest_worlds(const kinetra_lab::Store &store) {
    std::vector<std::string> names;
    for (const auto &entry : store.entries())
        if (entry.name.starts_with(saves::worlds_folder))
            names.push_back(entry.name);
    std::ranges::sort(names, [](const std::string &one, const std::string &other) {
        return kinetra_lab::older_entry(other, one);
    });
    return names;
}

std::optional<Destination> own_open_world(const kinetra_lab::Store &store) {
    for (const auto &name : newest_worlds(store)) {
        const auto text = store.read(name);
        if (!text || std::string_view(*text).substr(0, heading).find(open_line) == std::string_view::npos)
            continue;
        try {
            auto world = restored(*text);
            auto hunter = own_hunter(world);
            return Destination{std::move(world), std::move(hunter), name};
        } catch (const std::exception &) {
            continue;
        }
    }
    return std::nullopt;
}
}

Destination open_world_destination(const kinetra_lab::Store *store) {
    if (store)
        if (auto own = own_open_world(*store))
            return std::move(*own);
    auto world = stored_open_world();
    auto hunter = own_hunter(world);
    return {std::move(world), hunter ? std::move(hunter) : stored_open_world_hunter(), {}};
}

std::optional<std::string> leaving_text(const Application &application) {
    const auto *creature = application.leaver();
    return creature ? std::optional{newcomer_text(application.line_name(), *creature)} : std::nullopt;
}

WalkIn walk_in(Application &application, std::string_view newcomer_text, const kinetra_lab::Store *store) {
    std::string name = "This creature";
    try {
        const auto newcomer = read_newcomer(newcomer_text);
        name = newcomer.name;
        auto destination = open_world_destination(store);
        application.send_to(std::move(destination.world), std::move(destination.hunter), newcomer);
        return {{}, std::move(destination.entry)};
    } catch (const std::invalid_argument &reason) {
        return {refusal(name, reason.what()), {}};
    }
}

}
