#include "skatepark/park_file.h"
#include "skatepark/pieces.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <utility>

namespace skatepark {
namespace {

using kinetra_lab::SceneFields;
using kinetra_lab::SceneProblem;
using kinetra_lab::SceneValue;
using nlohmann::json;

constexpr double farthest = 2000;
constexpr std::size_t deepest_nesting = 64;
constexpr std::size_t most_numbers = std::size_t{256} * 256;
constexpr std::size_t most_problems = 20;
constexpr std::size_t longest_detail = 200;
constexpr std::string_view damaged = "This file is not a park, or it is damaged";
constexpr std::string_view refused = "This park cannot be ridden: ";

struct Refusal {
    std::string where, text;
};

json number(float value) {
    if (value == 0 && std::signbit(value))
        return -0.0;
    std::array<char, 32> text{};
    const auto end = std::to_chars(text.data(), text.data() + text.size(), value).ptr;
    return json::parse(text.data(), end);
}

json point(kinetra::Vec2 value) {
    return json::array({number(value.x), number(value.y)});
}

json numbers(std::span<const float> values) {
    auto list = json::array();
    for (const float value : values)
        list.push_back(number(value));
    return list;
}

json part_json(const Part &part) {
    json sizes = json::object();
    for (const auto &limit : size_limits(part.kind))
        sizes[std::string(name(limit.size))] = number(part.sizes[limit.size]);
    json data{{"kind", name(part.kind)},    {"surface", name(part.surface)},
              {"place", point(part.place)}, {"base", number(part.base)},
              {"turn", part.turn},          {"sizes", std::move(sizes)}};
    if (part.kind == PartKind::terrain)
        data["grid"] = {{"across", numbers(part.grid.across)},
                        {"along", numbers(part.grid.along)},
                        {"heights", numbers(part.grid.heights)}};
    return data;
}

SceneValue required(SceneFields &fields, std::string_view name) {
    auto value = fields.field(name);
    if (!value.present())
        value.problem("is missing");
    return value;
}

float read_number(const SceneValue &value) {
    return static_cast<float>(value.number(-farthest, farthest, 0));
}

kinetra::Vec2 read_point(const SceneValue &value) {
    constexpr auto reach = static_cast<float>(farthest);
    return value.vec2({{-reach, -reach}, {reach, reach}}, {});
}

int read_turn(const SceneValue &value) {
    return value.integer(0, turns - 1, 0);
}

std::vector<float> read_numbers(const SceneValue &value) {
    std::vector<float> list;
    for (const auto &element : value.array(0, most_numbers))
        list.push_back(read_number(element));
    return list;
}

template <class Name> Name read_name(const SceneValue &value) {
    const auto text = value.text(kinetra_lab::scene_name_longest, "");
    for (std::size_t at = 0; at < static_cast<std::size_t>(Name::count); ++at)
        if (name(static_cast<Name>(at)) == text)
            return static_cast<Name>(at);
    if (!text.empty())
        value.problem("has the unknown name " + json(text).dump());
    else if (value.present() && value.raw()->is_string())
        value.problem("is empty or too long");
    return Name{};
}

Part read_part(const SceneValue &value) {
    auto fields = value.object();
    Part part;
    part.kind = read_name<PartKind>(required(fields, "kind"));
    part.surface = read_name<Surface>(required(fields, "surface"));
    part.place = read_point(required(fields, "place"));
    part.base = read_number(required(fields, "base"));
    part.turn = read_turn(required(fields, "turn"));
    auto sizes = required(fields, "sizes").object();
    for (const auto &limit : size_limits(part.kind))
        part.sizes[limit.size] = read_number(required(sizes, name(limit.size)));
    sizes.finish();
    if (part.kind == PartKind::terrain) {
        auto grid = required(fields, "grid").object();
        part.grid = {.across = read_numbers(required(grid, "across")),
                     .along = read_numbers(required(grid, "along")),
                     .heights = read_numbers(required(grid, "heights"))};
        grid.finish();
    }
    fields.finish();
    return part;
}

void read_data(const json &data, KeptPark &kept, std::vector<SceneProblem> &problems) {
    SceneFields fields(&data, "/data", problems);
    auto start = required(fields, "start").object();
    kept.start.place = read_point(required(start, "place"));
    kept.start.turn = read_turn(required(start, "turn"));
    start.finish();
    for (const auto &part : required(fields, "parts").array(0, most_parts))
        kept.park.push_back(read_part(part));
    fields.finish();
}

std::string part_place(std::size_t part) {
    return "/data/parts/" + std::to_string(part);
}

std::optional<Refusal> too_many(std::size_t parts) {
    if (parts <= most_parts)
        return std::nullopt;
    return Refusal{"/data/parts", "it has " + std::to_string(parts) + " parts, and a park holds at most " +
                                      std::to_string(most_parts)};
}

bool starts_in(const Park &park, kinetra::Vec2 place) {
    if (!std::isfinite(place.x) || !std::isfinite(place.y))
        return false;
    const auto start = kinetra::convex_hull(std::array{place});
    return std::ranges::any_of(park, [&](const Part &part) {
        return kinetra::distance(footprint(part), start).distance <= touching;
    });
}

std::optional<Refusal> start_refusal(const KeptPark &kept) {
    if (kept.start.turn < 0 || kept.start.turn >= turns)
        return Refusal{"/data/start", "its start has an unknown turn"};
    if (!starts_in(kept.park, kept.start.place))
        return Refusal{"/data/start", "its start is beside the park"};
    return std::nullopt;
}

std::optional<Refusal> refusal(const KeptPark &kept) {
    if (auto many = too_many(kept.park.size()))
        return many;
    if (const auto found = park_problems(kept.park); !found.empty()) {
        const auto &first = found.front();
        const auto number = std::to_string(first.part + 1);
        return Refusal{part_place(first.part), first.other ? first.text + " (parts " + number + " and " +
                                                                 std::to_string(*first.other + 1) + ")"
                                                           : first.text + " (part " + number + ")"};
    }
    return start_refusal(kept);
}

bool nested_too_deep(std::string_view text) {
    std::size_t depth = 0;
    bool quoted = false;
    for (std::size_t at = 0; at < text.size(); ++at) {
        const char c = text[at];
        if (quoted) {
            if (c == '\\')
                ++at;
            else if (c == '"')
                quoted = false;
        } else if (c == '"') {
            quoted = true;
        } else if (c == '[' || c == '{') {
            if (++depth > deepest_nesting)
                return true;
        } else if ((c == ']' || c == '}') && depth > 0) {
            --depth;
        }
    }
    return false;
}

std::string without_controls(std::string_view text) {
    std::string clean;
    while (!text.empty()) {
        const auto code = static_cast<unsigned char>(text.front());
        const auto second = text.size() > 1 ? static_cast<unsigned char>(text[1]) : 0U;
        const bool second_set = code == 0xC2 && second >= 0x80 && second < 0xA0;
        const bool control = code < ' ' || code == 0x7F || second_set;
        clean += control ? ' ' : text.front();
        text.remove_prefix(second_set ? 2 : 1);
    }
    return clean;
}

std::string shown(std::string_view text) {
    const auto brief = kinetra_lab::shortened(text, longest_detail);
    return kinetra_lab::valid_utf8(brief) ? without_controls(brief) : "is not readable text";
}

bool from_newer_version(std::string_view text) {
    return !nested_too_deep(text) &&
           kinetra_lab::decode_scene(text, park_format).status == kinetra_lab::Document::Read::newer;
}

ParkFile refused_file(std::string message, std::string problem) {
    return {.kept = {}, .message = std::move(message), .problems = {{"", std::move(problem)}}};
}

ParkFile too_large() {
    return refused_file("This file is too large to be a park",
                        "is more than " + std::to_string(park_file_limit) + " bytes long");
}

ParkFile refused_file(std::vector<SceneProblem> problems, std::string message) {
    problems.resize(std::min(problems.size(), most_problems));
    for (auto &problem : problems)
        problem = {shown(problem.where), shown(problem.message)};
    return {.kept = {}, .message = std::move(message), .problems = std::move(problems)};
}

ParkText written(const KeptPark &kept, const std::optional<Refusal> &reason) {
    if (kept.name.empty())
        return {{}, "A park needs a name"};
    if (kept.name.size() > kinetra_lab::scene_name_longest || !kinetra_lab::valid_utf8(kept.name))
        return {{}, "The name of this park is too long or has unreadable letters"};
    if (reason)
        return {{}, std::string(refused) + reason->text};
    auto parts = json::array();
    for (const auto &part : kept.park)
        parts.push_back(part_json(part));
    const json data{{"start", {{"place", point(kept.start.place)}, {"turn", kept.start.turn}}},
                    {"parts", std::move(parts)}};
    auto text = kinetra_lab::encode_scene(park_format, park_version, kept.name, "", data);
    if (text.size() > park_file_limit)
        return {{}, "This park is too large to keep"};
    return {std::move(text), {}};
}

}

ParkText write_park(const KeptPark &kept) {
    return written(kept, refusal(kept));
}

ParkText write_built_park(const KeptPark &kept) {
    auto many = too_many(kept.park.size());
    return written(kept, many ? many : start_refusal(kept));
}

ParkFile read_park(std::string_view text) {
    if (text.size() > park_file_limit)
        return too_large();
    if (!kinetra_lab::valid_utf8(text) || nested_too_deep(text))
        return refused_file(std::string(damaged), "is not the text of a park");
    auto decoded = kinetra_lab::decode_scene(text, park_format);
    if (decoded.status == kinetra_lab::Document::Read::newer) {
        auto file =
            refused_file(std::move(decoded.problems),
                         "This park was made with a newer version of Skatepark: update Skatepark to open it");
        file.kept.name = std::move(decoded.name);
        file.newer = true;
        return file;
    }
    if (decoded.status == kinetra_lab::Document::Read::unreadable)
        return refused_file(std::move(decoded.problems), std::string(damaged));
    if (const auto parts = decoded.data.find("parts"); parts != decoded.data.end() && parts->is_array())
        if (const auto many = too_many(parts->size()))
            return refused_file({{many->where, many->text}}, std::string(refused) + many->text);
    ParkFile file;
    file.kept.name = std::move(decoded.name);
    read_data(decoded.data, file.kept, decoded.problems);
    if (!decoded.problems.empty()) {
        auto message = std::string(damaged) + ": " + shown(kinetra_lab::describe(decoded.problems.front()));
        return refused_file(std::move(decoded.problems), std::move(message));
    }
    if (const auto reason = refusal(file.kept))
        return refused_file({{reason->where, reason->text}}, std::string(refused) + reason->text);
    return file;
}

ParkFile read_park_from_outside(std::string_view bytes) {
    constexpr std::string_view byte_order_mark = "\xEF\xBB\xBF";
    if (bytes.starts_with(byte_order_mark))
        bytes.remove_prefix(byte_order_mark.size());
    auto file = read_park(bytes);
    file.kept.name = without_controls(file.kept.name);
    return file;
}

std::string handed_out_name(std::string_view name) {
    return "skatepark-" + kinetra_lab::scene_slug(name) + ".json";
}

std::string park_entry(std::string_view name) {
    return kinetra_lab::scene_entry("skatepark", name);
}

std::string save_park(kinetra_lab::Store &store, std::string_view entry, const KeptPark &kept) {
    const auto written = write_park(kept);
    if (!written.message.empty())
        return written.message;
    try {
        if (const auto there = store.read(entry); there && from_newer_version(*there))
            return "A park of this name was made with a newer version of Skatepark: update Skatepark or "
                   "choose another name";
        return store.write(entry, written.text) ? "" : "There is no room left to keep this park";
    } catch (const std::runtime_error &error) {
        return std::string("This park could not be kept: ") + error.what();
    }
}

ParkFile load_park(const kinetra_lab::Store &store, std::string_view entry) {
    try {
        const auto entries = store.entries();
        const auto found = std::ranges::find(entries, entry, &kinetra_lab::StoreEntry::name);
        if (found != entries.end() && found->size > park_file_limit)
            return too_large();
        if (const auto text = store.read(entry))
            return read_park(*text);
        return refused_file("This park is no longer there", "is missing");
    } catch (const std::runtime_error &error) {
        auto file = refused_file("This park could not be read", error.what());
        file.unread = true;
        return file;
    }
}

}
