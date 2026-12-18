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
inline Json normalize(const Json &value) {
    Json result;
    std::vector<std::pair<const Json *, Json *>> pending{{&value, &result}};
    while (!pending.empty()) {
        const auto [from, to] = pending.back();
        pending.pop_back();
        if (from->is_object()) {
            *to = Json::object();
            for (auto it = from->begin(); it != from->end(); ++it) {
                const auto key = lower(it.key());
                if (to->contains(key))
                    throw std::runtime_error("Duplicate case-insensitive property: " + key);
                pending.emplace_back(&it.value(), &(*to)[key]);
            }
        } else if (from->is_array()) {
            *to = Json::array();
            auto &items = to->get_ref<Json::array_t &>();
            items.resize(from->size());
            for (std::size_t i = 0; i < items.size(); ++i)
                pending.emplace_back(&(*from)[i], &items[i]);
        } else {
            *to = *from;
        }
    }
    return result;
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
