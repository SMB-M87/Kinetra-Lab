#include "i4sim/blueprint/blueprint.h"

#include <nlohmann/json.hpp>

#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>

namespace i4sim {
namespace {
using Json = nlohmann::ordered_json;

Json vector(Vec2 v) {
    return {{"X", v.x}, {"Y", v.y}};
}
std::string bare_id(const std::string &id, Model model) {
    const auto prefix = model_name(model) + "_";
    if (!id.starts_with(prefix) || id.size() == prefix.size())
        throw std::runtime_error("Unit ID does not start with its model: " + id);
    return id.substr(prefix.size());
}
Json unit(const std::string &id, Model model, Vec2 position) {
    return {{"id", bare_id(id, model)}, {"model", model_name(model)}, {"position", vector(position)}};
}
}

std::string format_blueprint(const Blueprint &blueprint) {
    check_blueprint(blueprint);
    if (blueprint.length_scale != 1 || !(blueprint.origin == Vec2{}))
        throw std::runtime_error("A blueprint file holds no length scale and no origin");
    Json root;
    root["name"] = blueprint.name;
    if (std::isfinite(blueprint.time_cap))
        root["timeCap"] = blueprint.time_cap;
    root["dimension"] = vector(blueprint.dimension);
    root["cellSize"] = vector(blueprint.cell_size);
    root["moverMaxExtent"] = blueprint.mover_max_extent;
    root["producerMaxQueue"] = blueprint.producer_max_queue;
    root["producers"] = Json::array();
    for (const auto &station : blueprint.producers) {
        auto entry = unit(station.id, station.model, station.position);
        entry["processingPos"] = vector(station.processing_position);
        if (station.rectangular)
            entry["rect"] = true;
        root["producers"].push_back(std::move(entry));
    }
    root["movers"] = Json::array();
    for (const auto &mover : blueprint.movers)
        root["movers"].push_back(unit(mover.id, mover.model, mover.position));
    root["forbiddenZones"] = Json::array();
    for (const auto &zone : blueprint.zones) {
        if (zone.id.empty())
            throw std::runtime_error("Empty unit ID");
        root["forbiddenZones"].push_back(
            {{"id", zone.id}, {"position", vector(zone.position)}, {"dimension", vector(zone.dimension)}});
    }
    try {
        return root.dump(2) + "\n";
    } catch (const nlohmann::json::exception &e) {
        throw std::runtime_error(std::string("Blueprint text cannot be written: ") + e.what());
    }
}
}
