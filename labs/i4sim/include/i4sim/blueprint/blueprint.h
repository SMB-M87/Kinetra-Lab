#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <kinetra/simulation/math.h>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace i4sim {
using kinetra::Vec2;
enum class Model {
    apm4220,
    apm4221,
    apm4230,
    apm4330,
    apm4331,
    apm4350,
    apm4550,
    kuka,
    staubli,
    viper,
    manuel
};
enum class Interaction {
    place_housing,
    place_trimmer,
    place_lever,
    place_card,
    personalize_card,
    remove_assy
};
struct MoverSpec {
    Vec2 dimension;
    float payload;
};
MoverSpec mover_spec(Model model);
bool supports(Model model, Interaction interaction);
std::string model_name(Model model);
struct MoverDefinition {
    std::string id;
    Model model;
    Vec2 position;
    bool operator==(const MoverDefinition &) const = default;
};
struct ProducerDefinition {
    std::string id;
    Model model;
    Vec2 position, processing_position;
    bool rectangular{};
    bool operator==(const ProducerDefinition &) const = default;
};
struct Zone {
    std::string id;
    Vec2 position, dimension;
    bool operator==(const Zone &) const = default;
};
struct Blueprint {
    std::string name;
    double time_cap{std::numeric_limits<double>::infinity()};
    Vec2 dimension, cell_size;
    Vec2 origin{};
    float mover_max_extent{};
    float length_scale{1};
    unsigned producer_max_queue{};
    std::vector<MoverDefinition> movers;
    std::vector<ProducerDefinition> producers;
    std::vector<Zone> zones;
    bool operator==(const Blueprint &) const = default;
};
inline constexpr std::size_t most_units = 10000;
inline constexpr std::size_t largest_blueprint_file = std::size_t{8} * 1024 * 1024;
inline constexpr std::size_t longest_text = 100;
inline constexpr float longest_side = 10000, most_cell_stretch = 10000;
inline constexpr double most_wall_layers = 10;
struct BlueprintError : std::runtime_error {
    BlueprintError(std::string_view where, const std::string &cause, std::string plain_reason)
        : std::runtime_error(std::string(where) + ": " + cause), reason(std::move(plain_reason)) {}
    std::string reason;
};
std::string_view first_characters(std::string_view text, std::size_t count);
Blueprint load_blueprint(const std::filesystem::path &path);
Blueprint parse_blueprint(std::string_view text, std::string_view where);
std::string format_blueprint(const Blueprint &blueprint);
bool on_floor(const Blueprint &blueprint, Vec2 position, Vec2 size);
bool near_floor(const Blueprint &blueprint, Vec2 position);
void check_blueprint(const Blueprint &blueprint);
std::vector<std::filesystem::path> discover_blueprints(const std::filesystem::path &directory);
struct CatalogCard {
    std::filesystem::path path;
    std::string name, text;
    bool showcase{};
};
std::vector<CatalogCard> catalog_cards(const std::filesystem::path &directory);
std::filesystem::path default_blueprint_directory();
}
