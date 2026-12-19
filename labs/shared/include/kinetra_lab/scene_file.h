#pragma once

#include "kinetra_lab/storage.h"

#include <kinetra/simulation/math.h>

#include <nlohmann/json.hpp>

#include <cstddef>
#include <functional>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace kinetra_lab {

struct SceneProblem {
    std::string where;
    std::string message;
    friend bool operator==(const SceneProblem &, const SceneProblem &) = default;
};

[[nodiscard]] std::string describe(const SceneProblem &problem);

class SceneFields;

class SceneValue {
  public:
    SceneValue(const nlohmann::json *value, std::string where, std::vector<SceneProblem> &problems);

    [[nodiscard]] bool present() const { return value_ != nullptr; }
    [[nodiscard]] const std::string &where() const { return where_; }
    [[nodiscard]] const nlohmann::json *raw() const { return value_; }
    void problem(std::string message) const;

    [[nodiscard]] double number(double low, double high, double fallback) const;
    [[nodiscard]] int integer(int low, int high, int fallback) const;
    [[nodiscard]] bool boolean(bool fallback) const;
    [[nodiscard]] std::string text(std::size_t longest, std::string fallback) const;
    [[nodiscard]] std::size_t choice(std::initializer_list<std::string_view> names,
                                     std::size_t fallback) const;
    [[nodiscard]] kinetra::Vec2 vec2(kinetra::Aabb area, kinetra::Vec2 fallback) const;
    [[nodiscard]] SceneFields object() const;
    [[nodiscard]] std::vector<SceneValue> array(std::size_t fewest, std::size_t most) const;

  private:
    const nlohmann::json *value_;
    std::string where_;
    std::vector<SceneProblem> *problems_;
};

class SceneFields {
  public:
    SceneFields(const nlohmann::json *object, std::string where, std::vector<SceneProblem> &problems);

    [[nodiscard]] SceneValue field(std::string_view name);
    [[nodiscard]] bool has(std::string_view name) const;

    [[nodiscard]] double number(std::string_view name, double low, double high, double fallback);
    [[nodiscard]] int integer(std::string_view name, int low, int high, int fallback);
    [[nodiscard]] bool boolean(std::string_view name, bool fallback);
    [[nodiscard]] std::string text(std::string_view name, std::size_t longest, std::string fallback);
    [[nodiscard]] std::size_t choice(std::string_view name, std::initializer_list<std::string_view> names,
                                     std::size_t fallback);
    [[nodiscard]] kinetra::Vec2 vec2(std::string_view name, kinetra::Aabb area, kinetra::Vec2 fallback);
    [[nodiscard]] SceneFields object(std::string_view name);
    [[nodiscard]] std::vector<SceneValue> array(std::string_view name, std::size_t fewest, std::size_t most);

    void finish();

  private:
    const nlohmann::json *object_;
    std::string where_;
    std::vector<SceneProblem> *problems_;
    std::vector<std::string> asked_;
};

struct DecodedScene {
    std::string name, summary;
    nlohmann::json data;
    Document::Read status{Document::Read::unreadable};
    std::vector<SceneProblem> problems;
};

inline constexpr std::size_t scene_name_longest = 60;
inline constexpr std::size_t scene_summary_longest = 240;

[[nodiscard]] DecodedScene decode_scene(std::string_view text, std::string_view format,
                                        const std::vector<Document::Migration> &migrations = {});

[[nodiscard]] std::string encode_scene(std::string_view format, int version, std::string_view name,
                                       std::string_view summary, const nlohmann::json &data);

inline constexpr std::size_t scene_slug_longest = 40;

[[nodiscard]] std::string scene_slug(std::string_view name);

[[nodiscard]] std::string scene_entry(std::string_view lab, std::string_view name);

struct UserScene {
    std::string entry;
    std::string name, summary;
    std::vector<SceneProblem> problems;
};

using SceneCheck = std::function<void(const nlohmann::json &data, std::vector<SceneProblem> &problems)>;

[[nodiscard]] std::vector<UserScene> user_scenes(const Store &store, std::string_view lab,
                                                 std::string_view format,
                                                 const std::vector<Document::Migration> &migrations = {},
                                                 const SceneCheck &check = {});

}
