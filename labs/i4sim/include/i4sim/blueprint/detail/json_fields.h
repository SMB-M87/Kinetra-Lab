#pragma once
#include <cctype>
#include <cmath>
#include <kinetra/simulation/math.h>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace i4sim::json_fields {
using Json = nlohmann::json;
using kinetra::Vec2;
inline std::string lower(std::string s) {
    for (char &c : s)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
inline Json normalize(Json value) {
    std::vector<Json *> pending{&value};
    while (!pending.empty()) {
        auto &item = *pending.back();
        pending.pop_back();
        if (item.is_object()) {
            auto &fields = item.get_ref<Json::object_t &>();
            Json::object_t renamed;
            while (!fields.empty()) {
                auto field = fields.extract(fields.begin());
                field.key() = lower(std::move(field.key()));
                const auto added = renamed.insert(std::move(field));
                if (!added.inserted)
                    throw std::runtime_error("Duplicate case-insensitive property: " + added.node.key());
                pending.push_back(&added.position->second);
            }
            fields = std::move(renamed);
        } else if (item.is_array()) {
            for (auto &child : item)
                pending.push_back(&child);
        }
    }
    return value;
}
inline float number(const Json &v) {
    if (!v.is_number())
        throw std::runtime_error("Expected a number");
    const float result = v.get<float>();
    if (!std::isfinite(result))
        throw std::runtime_error("Number is not finite");
    return result;
}
inline Vec2 vector(const Json &v) {
    return {number(v.at("x")), number(v.at("y"))};
}
}
