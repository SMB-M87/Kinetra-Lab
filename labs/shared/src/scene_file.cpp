#include "kinetra_lab/scene_file.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <exception>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>

namespace kinetra_lab {
namespace {

/// `name` as one token of a JSON pointer: `~` as `~0` and `/` as `~1` (RFC 6901).
std::string pointer_token(std::string_view name) {
    std::string token;
    for (const char c : name) {
        if (c == '~')
            token += "~0";
        else if (c == '/')
            token += "~1";
        else
            token += c;
    }
    return token;
}

/// Whether `value` is finite and has no fraction: a JSON number a person meant as a whole one.
bool whole(double value) {
    // Every double from 2^53 up is whole; below, casting to an integer drops only a fraction.
    constexpr double every_one_whole = 9007199254740992.0;
    if (!std::isfinite(value) || std::abs(value) >= every_one_whole)
        return std::isfinite(value);
    return static_cast<double>(static_cast<std::int64_t>(value)) == value;
}

/// A bound as a person reads it: whole numbers without a fraction, others in their shortest form.
std::string shown(double value) {
    if (whole(value) && std::abs(value) < 1e15)
        return std::to_string(static_cast<std::int64_t>(value));
    return nlohmann::json(value).dump();
}

/// What a value of the file is, for a message: `a string`, `an object`, …
std::string kind_of(const nlohmann::json &value) {
    const std::string name = value.type_name();
    if (name == "null")
        return "null";
    const bool vowel = name.front() == 'a' || name.front() == 'o';
    return (vowel ? "an " : "a ") + name;
}

/// The message of a JSON library error, without its `[json.exception.…]` tag and with a parse
/// error's position first: `line 3, column 8: syntax error …`.
std::string parse_message(const std::exception &error) {
    std::string message = error.what();
    if (const auto tag = message.find("] ");
        message.starts_with("[json.exception.") && tag != std::string::npos)
        message.erase(0, tag + 2);
    if (constexpr std::string_view at = "parse error at "; message.starts_with(at))
        message.erase(0, at.size());
    return message;
}

/// The version a scene file names, when it is a whole number; versions past int64 read as its
/// largest value, newer than any build.
std::optional<std::int64_t> version_of(const nlohmann::json &version) {
    if (!version.is_number_integer())
        return std::nullopt;
    if (version.is_number_unsigned() &&
        version.get<std::uint64_t>() > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()))
        return std::numeric_limits<std::int64_t>::max();
    return version.get<std::int64_t>();
}

bool slug_character(char c) {
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}

} // namespace

std::string describe(const SceneProblem &problem) {
    return problem.where.empty() ? problem.message : problem.where + ": " + problem.message;
}

SceneValue::SceneValue(const nlohmann::json *value, std::string where, std::vector<SceneProblem> &problems)
    : value_(value), where_(std::move(where)), problems_(&problems) {
}

void SceneValue::problem(std::string message) const {
    problems_->push_back({where_, std::move(message)});
}

double SceneValue::number(double low, double high, double fallback) const {
    if (!value_)
        return fallback;
    if (!value_->is_number()) {
        problem(kind_of(*value_) + ", expected a number");
        return fallback;
    }
    const auto value = value_->get<double>();
    if (!std::isfinite(value)) {
        problem("is not a finite number");
        return fallback;
    }
    if (value < low) {
        problem(value_->dump() + " is below " + shown(low));
        return fallback;
    }
    if (value > high) {
        problem(value_->dump() + " is above " + shown(high));
        return fallback;
    }
    return value;
}

int SceneValue::integer(int low, int high, int fallback) const {
    if (!value_)
        return fallback;
    if (!value_->is_number()) {
        problem(kind_of(*value_) + ", expected a whole number");
        return fallback;
    }
    // Compared as a double: exact for every int, and a value past int64 is still above `high`.
    const auto value = value_->get<double>();
    if (!whole(value)) {
        problem(value_->dump() + " is not a whole number");
        return fallback;
    }
    if (value < low) {
        problem(value_->dump() + " is below " + std::to_string(low));
        return fallback;
    }
    if (value > high) {
        problem(value_->dump() + " is above " + std::to_string(high));
        return fallback;
    }
    return static_cast<int>(value);
}

bool SceneValue::boolean(bool fallback) const {
    if (!value_)
        return fallback;
    if (!value_->is_boolean()) {
        problem(kind_of(*value_) + ", expected true or false");
        return fallback;
    }
    return value_->get<bool>();
}

std::string SceneValue::text(std::size_t longest, std::string fallback) const {
    if (!value_)
        return fallback;
    if (!value_->is_string()) {
        problem(kind_of(*value_) + ", expected text");
        return fallback;
    }
    auto value = value_->get<std::string>();
    if (value.size() > longest) {
        problem("is " + std::to_string(value.size()) + " bytes long, at most " + std::to_string(longest));
        return fallback;
    }
    return value;
}

std::size_t SceneValue::choice(std::initializer_list<std::string_view> names, std::size_t fallback) const {
    if (!value_)
        return fallback;
    std::string listed;
    for (const auto name : names)
        listed += (listed.empty() ? "" : ", ") + nlohmann::json(name).dump();
    if (!value_->is_string()) {
        problem(kind_of(*value_) + ", expected one of " + listed);
        return fallback;
    }
    const auto &value = value_->get_ref<const std::string &>();
    const auto found = std::find(names.begin(), names.end(), value);
    if (found == names.end()) {
        problem(value_->dump() + " is not one of " + listed);
        return fallback;
    }
    return static_cast<std::size_t>(found - names.begin());
}

kinetra::Vec2 SceneValue::vec2(kinetra::Aabb area, kinetra::Vec2 fallback) const {
    if (!value_)
        return fallback;
    const auto finite = [](const nlohmann::json &part) {
        return part.is_number() && std::isfinite(part.get<double>());
    };
    if (!value_->is_array() || value_->size() != 2 || !finite((*value_)[0]) || !finite((*value_)[1])) {
        problem("is not a point [x, y] of two numbers");
        return fallback;
    }
    const auto x = (*value_)[0].get<double>();
    const auto y = (*value_)[1].get<double>();
    if (x < area.min.x || x > area.max.x || y < area.min.y || y > area.max.y) {
        problem(value_->dump() + " is outside [" + shown(area.min.x) + ", " + shown(area.min.y) + "] to [" +
                shown(area.max.x) + ", " + shown(area.max.y) + "]");
        return fallback;
    }
    return {static_cast<float>(x), static_cast<float>(y)};
}

SceneFields SceneValue::object() const {
    if (value_ && !value_->is_object()) {
        problem(kind_of(*value_) + ", expected an object");
        return {nullptr, where_, *problems_};
    }
    return {value_, where_, *problems_};
}

std::vector<SceneValue> SceneValue::array(std::size_t fewest, std::size_t most) const {
    if (!value_) {
        if (fewest > 0)
            problem("is missing");
        return {};
    }
    if (!value_->is_array()) {
        problem(kind_of(*value_) + ", expected an array");
        return {};
    }
    if (value_->size() > most) {
        problem("has " + std::to_string(value_->size()) + " elements, at most " + std::to_string(most));
        return {};
    }
    if (value_->size() < fewest)
        problem("has " + std::to_string(value_->size()) + " elements, at least " + std::to_string(fewest));
    std::vector<SceneValue> elements;
    elements.reserve(value_->size());
    for (std::size_t index = 0; index < value_->size(); ++index)
        elements.emplace_back(&(*value_)[index], where_ + "/" + std::to_string(index), *problems_);
    return elements;
}

SceneFields::SceneFields(const nlohmann::json *object, std::string where, std::vector<SceneProblem> &problems)
    : object_(object && object->is_object() ? object : nullptr), where_(std::move(where)),
      problems_(&problems) {
}

SceneValue SceneFields::field(std::string_view name) {
    if (std::find(asked_.begin(), asked_.end(), name) == asked_.end())
        asked_.emplace_back(name);
    const nlohmann::json *value = nullptr;
    if (object_) {
        if (const auto found = object_->find(name); found != object_->end())
            value = &*found;
    }
    return {value, where_ + "/" + pointer_token(name), *problems_};
}

bool SceneFields::has(std::string_view name) const {
    return object_ && object_->contains(name);
}

double SceneFields::number(std::string_view name, double low, double high, double fallback) {
    return field(name).number(low, high, fallback);
}

int SceneFields::integer(std::string_view name, int low, int high, int fallback) {
    return field(name).integer(low, high, fallback);
}

bool SceneFields::boolean(std::string_view name, bool fallback) {
    return field(name).boolean(fallback);
}

std::string SceneFields::text(std::string_view name, std::size_t longest, std::string fallback) {
    return field(name).text(longest, std::move(fallback));
}

std::size_t SceneFields::choice(std::string_view name, std::initializer_list<std::string_view> names,
                                std::size_t fallback) {
    return field(name).choice(names, fallback);
}

kinetra::Vec2 SceneFields::vec2(std::string_view name, kinetra::Aabb area, kinetra::Vec2 fallback) {
    return field(name).vec2(area, fallback);
}

SceneFields SceneFields::object(std::string_view name) {
    return field(name).object();
}

std::vector<SceneValue> SceneFields::array(std::string_view name, std::size_t fewest, std::size_t most) {
    return field(name).array(fewest, most);
}

void SceneFields::finish() {
    if (!object_)
        return;
    for (const auto &[name, value] : object_->items()) {
        if (std::find(asked_.begin(), asked_.end(), name) == asked_.end())
            problems_->push_back({where_ + "/" + pointer_token(name), "is not a known field"});
    }
}

DecodedScene decode_scene(std::string_view text, std::string_view format,
                          const std::vector<Document::Migration> &migrations) {
    DecodedScene scene;
    auto &problems = scene.problems;
    nlohmann::json document;
    try {
        document = nlohmann::json::parse(text);
    } catch (const nlohmann::json::exception &error) {
        problems.push_back({"", "is not valid JSON: " + parse_message(error)});
        return scene;
    }
    if (!document.is_object()) {
        problems.push_back({"", kind_of(document) + ", expected an object"});
        return scene;
    }
    SceneFields envelope(&document, "", problems);
    const auto expected = nlohmann::json(format).dump();
    const auto named = envelope.field("format");
    if (!named.present() || !named.raw()->is_string() ||
        named.raw()->get_ref<const std::string &>() != format) {
        named.problem(named.present() ? named.raw()->dump() + " is not " + expected
                                      : "is missing, expected " + expected);
        return scene;
    }
    const auto current = static_cast<std::int64_t>(migrations.size()) + 1;
    const auto numbered = envelope.field("version");
    const auto version = numbered.present() ? version_of(*numbered.raw()) : std::nullopt;
    if (!version || *version < 1) {
        numbered.problem(numbered.present() ? numbered.raw()->dump() + " is not a version (1 or more)"
                                            : "is missing");
        return scene;
    }
    const auto name = envelope.field("name");
    scene.name = name.text(scene_name_longest, "");
    if (!name.present())
        name.problem("is missing");
    else if (name.raw()->is_string() && name.raw()->get_ref<const std::string &>().empty())
        name.problem("is empty");
    scene.summary = envelope.text("summary", scene_summary_longest, "");
    const auto data = envelope.field("data");
    // A newer build's file may hold fields this build does not know: only its version is reported.
    if (*version > current) {
        numbered.problem(std::to_string(*version) + " is newer than this build reads (" +
                         std::to_string(current) + ")");
        scene.status = Document::Read::newer;
        return scene;
    }
    envelope.finish();
    if (!data.present() || !data.raw()->is_object()) {
        data.problem(data.present() ? kind_of(*data.raw()) + ", expected an object" : "is missing");
        return scene;
    }
    auto values = std::move(document["data"]);
    for (auto from = static_cast<std::size_t>(*version) - 1; from < migrations.size(); ++from) {
        try {
            values = migrations[from](std::move(values));
        } catch (const std::exception &error) {
            data.problem("could not be updated from version " + std::to_string(from + 1) + ": " +
                         error.what());
            return scene;
        }
    }
    if (!values.is_object()) {
        data.problem("is " + kind_of(values) + " after the update from version " + std::to_string(*version) +
                     ", expected an object");
        return scene;
    }
    scene.data = std::move(values);
    scene.status = *version == current ? Document::Read::read : Document::Read::migrated;
    return scene;
}

std::string encode_scene(std::string_view format, int version, std::string_view name,
                         std::string_view summary, const nlohmann::json &data) {
    nlohmann::ordered_json document;
    document["format"] = format;
    document["version"] = version;
    document["name"] = name;
    document["summary"] = summary;
    document["data"] = nlohmann::ordered_json(data);
    return document.dump(2) + "\n";
}

std::string scene_slug(std::string_view name) {
    std::string slug;
    for (const char c : name) {
        const char lower = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
        if (slug_character(lower))
            slug += lower;
        else if (!slug.empty() && slug.back() != '-')
            slug += '-';
        if (slug.size() >= scene_slug_longest)
            break;
    }
    slug.resize(std::min(slug.size(), scene_slug_longest));
    while (!slug.empty() && slug.back() == '-')
        slug.pop_back();
    return slug.empty() ? "scene" : slug;
}

std::string scene_entry(std::string_view lab, std::string_view name) {
    if (lab.empty() || lab.find('/') != std::string_view::npos || !valid_entry_name(lab))
        throw std::invalid_argument("Invalid lab name for a scene entry: " + std::string(lab));
    return std::string(lab) + "/scenes/" + scene_slug(name) + ".json";
}

std::vector<UserScene> user_scenes(const Store &store, std::string_view lab, std::string_view format,
                                   const std::vector<Document::Migration> &migrations,
                                   const SceneCheck &check) {
    const auto folder = std::string(lab) + "/scenes/";
    constexpr std::string_view extension = ".json";
    std::vector<UserScene> scenes;
    for (const auto &entry : store.entries()) {
        const auto &name = entry.name;
        if (!name.starts_with(folder) || !name.ends_with(extension) ||
            name.size() <= folder.size() + extension.size() ||
            name.find('/', folder.size()) != std::string::npos)
            continue;
        UserScene scene;
        scene.entry = name;
        const auto stem = name.substr(folder.size(), name.size() - folder.size() - extension.size());
        std::optional<std::string> text;
        try {
            text = store.read(name);
        } catch (const std::runtime_error &error) {
            scene.problems.push_back({"", std::string("could not be read: ") + error.what()});
        }
        if (text) {
            auto decoded = decode_scene(*text, format, migrations);
            if (check &&
                (decoded.status == Document::Read::read || decoded.status == Document::Read::migrated)) {
                try {
                    check(decoded.data, decoded.problems);
                } catch (const std::exception &error) {
                    decoded.problems.push_back(
                        {"/data", std::string("could not be checked: ") + error.what()});
                }
            }
            scene.name = std::move(decoded.name);
            scene.summary = std::move(decoded.summary);
            scene.problems = std::move(decoded.problems);
        } else if (scene.problems.empty()) {
            continue;
        }
        if (scene.name.empty())
            scene.name = stem;
        scenes.push_back(std::move(scene));
    }
    std::sort(scenes.begin(), scenes.end(), [](const UserScene &a, const UserScene &b) {
        return a.name != b.name ? a.name < b.name : a.entry < b.entry;
    });
    return scenes;
}

} // namespace kinetra_lab
