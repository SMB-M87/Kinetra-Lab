#include "i4sim/blueprint/blueprint.h"
#include "i4sim/blueprint/detail/json_fields.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <fstream>
#include <kinetra/simulation/weighted_grid.h>
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>
#include <string>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace i4sim {
namespace {
using json_fields::lower;
using json_fields::normalize;
using json_fields::number;
using json_fields::vector;
using Json = nlohmann::json;
const std::array<std::string, 11> names{"APM4220", "APM4221", "APM4230", "APM4330", "APM4331", "APM4350",
                                        "APM4550", "Kuka",    "Staubli", "Viper",   "Manuel"};
std::uint64_t integer(const Json &v) {
    if (!v.is_number_unsigned() && !(v.is_number_integer() && v.get<std::int64_t>() >= 0))
        throw std::runtime_error("Expected a nonnegative integer");
    return v.get<std::uint64_t>();
}
std::string bounded_name(const Json &v) {
    return std::string(first_characters(v.get<std::string>(), longest_text));
}
Model model(const Json &v) {
    const auto name = v.get<std::string>();
    for (std::size_t i = 0; i < names.size(); ++i)
        if (lower(name) == lower(names[i]))
            return static_cast<Model>(i);
    throw std::runtime_error("Unknown unit model: " + name);
}
Model mover_model(const Json &v) {
    const auto m = model(v);
    if (m >= Model::kuka)
        throw std::runtime_error("Invalid mover model: " + model_name(m));
    return m;
}
std::string identifier(const Json &v) {
    if (v.is_string()) {
        auto id = v.get<std::string>();
        if (id.empty())
            throw std::runtime_error("Empty unit ID");
        if (first_characters(id, longest_text).size() < id.size())
            throw std::runtime_error("A unit ID has more than " + std::to_string(longest_text) +
                                     " characters");
        return id;
    }
    return std::to_string(integer(v));
}
const Json &list(const Json &v, const char *key) {
    static const Json empty = Json::array();
    if (!v.contains(key))
        return empty;
    if (!v.at(key).is_array())
        throw std::runtime_error(std::string(key) + " must be an array");
    return v.at(key);
}
void positive(Vec2 v, const char *name) {
    if (v.x <= 0 || v.y <= 0)
        throw std::runtime_error(std::string(name) + " must be positive");
}
bool within(Vec2 p, Vec2 size, Vec2 area) {
    return kinetra::finite(p) && p.x >= 0 && p.y >= 0 && p.x + size.x <= area.x + 0.01f &&
           p.y + size.y <= area.y + 0.01f;
}
void inside(Vec2 p, Vec2 size, Vec2 area) {
    if (!within(p, size, area))
        throw std::runtime_error("Unit or zone lies outside blueprint dimensions");
}
void check_grid(const Blueprint &b) {
    positive(b.dimension, "dimension");
    positive(b.cell_size, "cellSize");
    try {
        const kinetra::WeightedGrid grid(b.dimension, b.cell_size);
    } catch (const std::invalid_argument &) {
        throw std::runtime_error("dimension and cellSize must give 1 to 1000000 cells");
    }
}
void check_sides(const Blueprint &b) {
    const auto [narrow, wide] = std::minmax(b.cell_size.x, b.cell_size.y);
    if (wide > longest_side)
        throw std::runtime_error("cellSize must be at most 10000 mm on each side");
    if (wide / narrow > most_cell_stretch)
        throw std::runtime_error("One side of cellSize must be at most 10000 times the other");
    if (b.mover_max_extent > longest_side)
        throw std::runtime_error("moverMaxExtent must be at most 10000 mm");
}
void check_crowding(const Blueprint &b) {
    if (b.movers.size() > most_units || b.producers.size() > most_units)
        throw std::runtime_error("Too many movers or producers");
    if (b.zones.size() > most_units)
        throw std::runtime_error("Too many walls");
    double covered = 0;
    for (const auto &zone : b.zones)
        covered += double(zone.dimension.x) * double(zone.dimension.y);
    if (covered > most_wall_layers * double(b.dimension.x) * double(b.dimension.y))
        throw std::runtime_error("Walls cover the floor more than 10 times");
}
}
std::string_view first_characters(std::string_view text, std::size_t count) {
    std::size_t end = 0;
    for (; end < text.size(); ++end)
        if ((static_cast<unsigned char>(text[end]) & 0xc0U) != 0x80U && count-- == 0)
            break;
    return text.substr(0, end);
}
MoverSpec mover_spec(Model m) {
    static constexpr std::array<MoverSpec, 7> specs{{{{113, 113}, 0.6f},
                                                     {{127, 127}, 1},
                                                     {{115, 155}, 0.8f},
                                                     {{155, 155}, 1.8f},
                                                     {{150, 150}, 1.2f},
                                                     {{155, 235}, 3},
                                                     {{235, 235}, 4.5f}}};
    return specs.at(static_cast<std::size_t>(m));
}
std::string model_name(Model m) {
    return names.at(static_cast<std::size_t>(m));
}
bool supports(Model m, Interaction i) {
    switch (m) {
    case Model::kuka:
        return i == Interaction::place_housing || i == Interaction::place_trimmer;
    case Model::staubli:
        return i == Interaction::place_lever || i == Interaction::place_card;
    case Model::viper:
        return i == Interaction::personalize_card;
    case Model::manuel:
        return i == Interaction::place_lever || i == Interaction::remove_assy;
    default:
        return false;
    }
}
namespace {
Blueprint read_floor(const Json &root) {
    if (!root.is_object() || !root.contains("dimension"))
        throw std::runtime_error("This is not a blueprint");
    Blueprint b;
    b.name = bounded_name(root.at("name"));
    if (b.name.empty())
        throw std::runtime_error("Blueprint name is empty");
    b.dimension = vector(root.at("dimension"));
    b.cell_size = vector(root.at("cellsize"));
    check_grid(b);
    if (root.contains("tickcap"))
        throw std::runtime_error("tickCap is no longer read: give timeCap in seconds instead (ticks / 200)");
    if (root.contains("timecap")) {
        const auto &cap = root.at("timecap");
        b.time_cap = cap.is_number() ? cap.get<double>() : 0;
        if (!std::isfinite(b.time_cap) || b.time_cap <= 0)
            throw std::runtime_error("timeCap must be a positive number of seconds");
    }
    b.mover_max_extent = number(root.at("movermaxextent"));
    if (b.mover_max_extent <= 0)
        throw std::runtime_error("moverMaxExtent must be positive");
    check_sides(b);
    const auto queue = integer(root.at("producermaxqueue"));
    if (queue == 0 || queue > 100000)
        throw std::runtime_error("producerMaxQueue must be in 1..100000");
    b.producer_max_queue = unsigned(queue);
    return b;
}

class UnitReader {
  public:
    explicit UnitReader(Blueprint &blueprint) : blueprint_(blueprint) {}

    void add_mover(const std::string &id, Model model, Vec2 position) {
        if (blueprint_.movers.size() >= most_units)
            throw std::runtime_error("Too many movers");
        inside(position, mover_spec(model).dimension, blueprint_.dimension);
        blueprint_.movers.push_back({qualified(id, model), model, position});
    }
    void add_producer(const std::string &id, Model model, Vec2 position, Vec2 processing, bool rectangular) {
        if (model < Model::kuka || blueprint_.producers.size() >= most_units)
            throw std::runtime_error("Invalid producer model or count");
        if (!near_floor(blueprint_, position))
            throw std::runtime_error("Producer position exceeds supported envelope");
        inside(processing, {blueprint_.mover_max_extent, blueprint_.mover_max_extent}, blueprint_.dimension);
        blueprint_.producers.push_back({qualified(id, model), model, position, processing, rectangular});
    }
    void add_mover_group(const Json &group) {
        const auto m = mover_model(group.at("model"));
        const auto size = mover_spec(m).dimension, p = vector(group.at("position")),
                   extent = vector(group.at("dimension"));
        const float spacing = group_spacing(group);
        check_group(extent, {size.x + spacing, size.y + spacing});
        auto id = integer(group.at("id"));
        bool first = true;
        const auto &movers = blueprint_.movers;
        for (float y = p.y; y + (first ? 0 : size.y) < p.y + extent.y; y += size.y + spacing) {
            const auto before = movers.size();
            for (float x = p.x; x + (first ? 0 : size.x) < p.x + extent.x; x += size.x + spacing) {
                add_mover(std::to_string(id++), m, {x, y});
                first = false;
            }
            if (movers.size() == before)
                break;
        }
    }
    void add_producer_group(const Json &group) {
        const auto m = model(group.at("model"));
        const auto p = vector(group.at("position")), extent = vector(group.at("dimension")),
                   processing = vector(group.at("processingpos"));
        const float spacing = group_spacing(group);
        const auto cell = blueprint_.cell_size;
        const float size = std::max(cell.x, cell.y);
        check_group(extent, {size + spacing, size + spacing});
        auto id = integer(group.at("id"));
        const auto &producers = blueprint_.producers;
        for (float y = p.y; y + size + spacing <= p.y + extent.y; y += size + spacing) {
            const auto before = producers.size();
            for (float x = p.x; x + size + spacing <= p.x + extent.x; x += size + spacing)
                add_producer(std::to_string(id++), m, {x, y},
                             processing + Vec2{x - cell.x / 2, y - cell.y / 2}, false);
            if (producers.size() == before)
                break;
        }
    }

  private:
    static void check_group(Vec2 extent, Vec2 step) {
        positive(extent, "group dimension");
        if (std::max(extent.x / step.x, extent.y / step.y) > float(most_units))
            throw std::runtime_error("Too many units in a group");
    }
    static float group_spacing(const Json &group) {
        const float spacing = group.contains("spacing") ? number(group.at("spacing")) : 0;
        if (spacing < 0)
            throw std::runtime_error("Negative group spacing");
        return spacing;
    }
    std::string qualified(const std::string &id, Model model) {
        auto name = model_name(model) + "_" + id;
        if (!ids_.insert(name).second)
            throw std::runtime_error("Duplicate unit ID: " + name);
        return name;
    }

    Blueprint &blueprint_;
    std::set<std::string> ids_;
};

void read_zones(const Json &root, Blueprint &b) {
    for (const auto &v : list(root, "forbiddenzones")) {
        if (b.zones.size() >= most_units)
            throw std::runtime_error("Too many walls");
        const auto p = vector(v.at("position")), size = vector(v.at("dimension"));
        positive(size, "zone dimension");
        inside(p, size, b.dimension);
        b.zones.push_back({identifier(v.at("id")), p, size});
    }
}
}
bool on_floor(const Blueprint &blueprint, Vec2 position, Vec2 size) {
    return within(position, size, blueprint.dimension);
}
bool near_floor(const Blueprint &blueprint, Vec2 position) {
    return kinetra::finite(position) && std::abs(position.x) <= blueprint.dimension.x * 2 &&
           std::abs(position.y) <= blueprint.dimension.y * 2;
}
void check_blueprint(const Blueprint &b) {
    if (b.name.empty())
        throw std::runtime_error("Blueprint name is empty");
    check_grid(b);
    if (!(b.time_cap > 0))
        throw std::runtime_error("timeCap must be a positive number of seconds");
    if (!(b.mover_max_extent > 0) || !std::isfinite(b.mover_max_extent))
        throw std::runtime_error("moverMaxExtent must be positive");
    if (!(b.length_scale > 0) || !std::isfinite(b.length_scale) || !kinetra::finite(b.origin))
        throw std::runtime_error("Invalid length scale or origin");
    if (b.producer_max_queue == 0 || b.producer_max_queue > 100000)
        throw std::runtime_error("producerMaxQueue must be in 1..100000");
    std::set<std::string> ids;
    const auto unique = [&ids](const std::string &id) {
        if (id.empty() || !ids.insert(id).second)
            throw std::runtime_error("Empty or duplicate unit ID: " + id);
    };
    for (const auto &m : b.movers) {
        if (m.model >= Model::kuka)
            throw std::runtime_error("Invalid mover model");
        inside(m.position, mover_spec(m.model).dimension, b.dimension);
        unique(m.id);
    }
    for (const auto &p : b.producers) {
        if (p.model < Model::kuka)
            throw std::runtime_error("Invalid producer model");
        if (!near_floor(b, p.position))
            throw std::runtime_error("Producer position exceeds supported envelope");
        inside(p.processing_position, {b.mover_max_extent, b.mover_max_extent}, b.dimension);
        unique(p.id);
    }
    for (const auto &z : b.zones) {
        positive(z.dimension, "zone dimension");
        inside(z.position, z.dimension, b.dimension);
    }
    check_crowding(b);
}

namespace {
void check_size(std::uintmax_t bytes) {
    if (bytes > largest_blueprint_file)
        throw std::runtime_error("Blueprint exceeds 8 MiB");
}
Blueprint read_blueprint(const Json &root) {
    Blueprint b = read_floor(root);
    UnitReader units(b);
    for (const auto &v : list(root, "movers"))
        units.add_mover(identifier(v.at("id")), mover_model(v.at("model")), vector(v.at("position")));
    for (const auto &v : list(root, "producers"))
        units.add_producer(identifier(v.at("id")), model(v.at("model")), vector(v.at("position")),
                           vector(v.at("processingpos")), v.value("rect", false));
    for (const auto &group : list(root, "movergroups"))
        units.add_mover_group(group);
    for (const auto &group : list(root, "producergroups"))
        units.add_producer_group(group);
    read_zones(root, b);
    check_crowding(b);
    return b;
}
}
Blueprint load_blueprint(const std::filesystem::path &path) {
    try {
        check_size(std::filesystem::file_size(path));
        std::ifstream stream(path);
        if (!stream)
            throw std::runtime_error("Cannot open file");
        return read_blueprint(normalize(Json::parse(stream)));
    } catch (const std::exception &e) {
        throw std::runtime_error(path.string() + ": " + e.what());
    }
}
Blueprint parse_blueprint(std::string_view text, std::string_view where) {
    try {
        check_size(text.size());
        return read_blueprint(normalize(Json::parse(text)));
    } catch (const std::runtime_error &e) {
        throw BlueprintError(where, e.what(), e.what());
    } catch (const std::exception &e) {
        throw BlueprintError(where, e.what(), "a value is missing or is not what it should be");
    }
}
#ifndef __EMSCRIPTEN__
namespace {
std::filesystem::path executable_path() {
#ifdef _WIN32
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), DWORD(buffer.size()));
        if (length == 0)
            throw std::runtime_error("GetModuleFileNameW failed with error " +
                                     std::to_string(GetLastError()));
        if (length < buffer.size()) {
            buffer.resize(length);
            return buffer;
        }
        buffer.resize(buffer.size() * 2);
    }
#else
    return std::filesystem::read_symlink("/proc/self/exe");
#endif
}
}
#endif
std::vector<std::filesystem::path> discover_blueprints(const std::filesystem::path &directory) {
    std::vector<std::filesystem::path> result;
    for (const auto &entry : std::filesystem::directory_iterator(directory))
        if (entry.is_regular_file() && lower(entry.path().extension().string()) == ".json")
            result.push_back(entry.path());
    std::sort(result.begin(), result.end());
    return result;
}
std::vector<CatalogCard> catalog_cards(const std::filesystem::path &directory) {
    std::vector<CatalogCard> cards;
    const auto showcase = directory / "showcase";
    if (std::filesystem::is_directory(showcase))
        for (auto &file : discover_blueprints(showcase))
            cards.push_back(
                {file, file.stem().string(),
                 "A scene with its own setup: movers that pass, cross or make way in a few seconds.", true});
    for (auto &file : discover_blueprints(directory))
        cards.push_back({file, file.stem().string(),
                         "A factory floor from a JSON blueprint: movers carry products between producers."});
    return cards;
}
std::filesystem::path default_blueprint_directory() {
#ifdef __EMSCRIPTEN__
    return "/i4sim-blueprints";
#else
    return executable_path().parent_path() / "i4sim-blueprints";
#endif
}
}
