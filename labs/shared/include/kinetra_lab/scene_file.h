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

/// Scene files: a lab's scene or balance as a JSON file a person edits, in one envelope for
/// every lab (`{"format", "version", "name", "summary", "data"}`), read by strict field readers
/// that list every problem with its place in the file. Presentation and composition roots use
/// it; logic never does, it only holds the values a file decodes to.
namespace kinetra_lab {

/// One thing wrong in a scene file: where, as a JSON pointer (`/data/agents/3/radius`, empty
/// for the whole file), and what, in words a person can act on (`0.05 is below 0.2`).
struct SceneProblem {
    std::string where;
    std::string message;
    /// Whether place and message match.
    friend bool operator==(const SceneProblem &, const SceneProblem &) = default;
};

/// `where: message`, or the message alone when `where` is empty: one problem as a line of text.
[[nodiscard]] std::string describe(const SceneProblem &problem);

class SceneFields;

/// One value of a scene file, possibly absent, at the JSON pointer `where`. Each reader returns
/// the value when it is present and valid; otherwise it adds one problem to the shared list and
/// returns the fallback. An absent value is no problem: it takes the fallback. Never throws for
/// what the file holds.
class SceneValue {
  public:
    /// A reader of `value` (nullptr when absent) at `where`, adding problems to `problems`, which
    /// must outlive the reader.
    SceneValue(const nlohmann::json *value, std::string where, std::vector<SceneProblem> &problems);

    /// Whether the file holds this value.
    [[nodiscard]] bool present() const { return value_ != nullptr; }
    /// The JSON pointer of this value.
    [[nodiscard]] const std::string &where() const { return where_; }
    /// The value as the file holds it, nullptr when absent: for a check no reader covers.
    [[nodiscard]] const nlohmann::json *raw() const { return value_; }
    /// Adds a problem at this value's place, for a check no reader covers.
    void problem(std::string message) const;

    /// A finite number in `[low, high]`.
    [[nodiscard]] double number(double low, double high, double fallback) const;
    /// A whole number in `[low, high]`; a number with a fraction is a problem, `3.0` reads as 3.
    [[nodiscard]] int integer(int low, int high, int fallback) const;
    /// `true` or `false`.
    [[nodiscard]] bool boolean(bool fallback) const;
    /// A string of at most `longest` bytes.
    [[nodiscard]] std::string text(std::size_t longest, std::string fallback) const;
    /// One of `names`, returned as its index in `names`.
    [[nodiscard]] std::size_t choice(std::initializer_list<std::string_view> names,
                                     std::size_t fallback) const;
    /// A point `[x, y]` of two finite numbers inside `area`, edges included.
    [[nodiscard]] kinetra::Vec2 vec2(kinetra::Aabb area, kinetra::Vec2 fallback) const;
    /// The fields of a JSON object; a reader of no fields when absent or not an object.
    [[nodiscard]] SceneFields object() const;
    /// The elements of a JSON array of `fewest` to `most` elements; none when it is not an
    /// array or has too many. An absent array is a problem when `fewest` is above zero, and so
    /// is one with too few elements, whose elements are still returned.
    [[nodiscard]] std::vector<SceneValue> array(std::size_t fewest, std::size_t most) const;

  private:
    const nlohmann::json *value_;
    std::string where_;
    std::vector<SceneProblem> *problems_;
};

/// A strict reader of one JSON object of a scene file. Each field is asked for by name, with its
/// range and the fallback that an absent field takes; `finish` then reports every name that was
/// not asked for, so a misspelt field is a problem rather than silently its default. A problem's
/// `where` is the object's pointer, a `/` and the field's name (`~` and `/` escaped as `~0` and
/// `~1`); an array's element adds `/<index>`.
class SceneFields {
  public:
    /// A reader of `object` (nullptr for none) at `where`, adding problems to `problems`, which
    /// must outlive the reader. Pass `where` empty for the file's top level.
    SceneFields(const nlohmann::json *object, std::string where, std::vector<SceneProblem> &problems);

    /// Field `name`, marked as asked for; absent when the object has no such field.
    [[nodiscard]] SceneValue field(std::string_view name);
    /// Whether the object holds field `name` (does not mark it as asked for).
    [[nodiscard]] bool has(std::string_view name) const;

    /// `field(name).number(…)`, and likewise for the readers below.
    [[nodiscard]] double number(std::string_view name, double low, double high, double fallback);
    [[nodiscard]] int integer(std::string_view name, int low, int high, int fallback);
    [[nodiscard]] bool boolean(std::string_view name, bool fallback);
    [[nodiscard]] std::string text(std::string_view name, std::size_t longest, std::string fallback);
    [[nodiscard]] std::size_t choice(std::string_view name, std::initializer_list<std::string_view> names,
                                     std::size_t fallback);
    [[nodiscard]] kinetra::Vec2 vec2(std::string_view name, kinetra::Aabb area, kinetra::Vec2 fallback);
    [[nodiscard]] SceneFields object(std::string_view name);
    [[nodiscard]] std::vector<SceneValue> array(std::string_view name, std::size_t fewest, std::size_t most);

    /// Adds the problem `is not a known field` at every field not asked for, sorted by name.
    /// Call it once, after the last field.
    void finish();

  private:
    const nlohmann::json *object_;
    std::string where_;
    std::vector<SceneProblem> *problems_;
    std::vector<std::string> asked_;
};

/// What `decode_scene` found in a scene file's text.
struct DecodedScene {
    /// The envelope's name and summary; empty when absent or invalid.
    std::string name, summary;
    /// The data in the current version (migrated when older); null unless `status` is `read` or
    /// `migrated`.
    nlohmann::json data;
    /// `read`, `migrated`, `newer` (a newer build's file: no data) or `unreadable` (no JSON, not
    /// this format, no data object, or a failed migration or one that leaves no object); never
    /// `fresh`.
    Document::Read status{Document::Read::unreadable};
    /// Every problem of the envelope. The lab's own reader adds those of `data`; a scene plays
    /// only when the list ends up empty.
    std::vector<SceneProblem> problems;
};

/// The longest name and summary a scene file holds, in bytes.
inline constexpr std::size_t scene_name_longest = 60;
inline constexpr std::size_t scene_summary_longest = 240;

/// Reads the envelope of a scene file of format `format`, whose current version is one more than
/// the number of `migrations` (as a `Document`'s). Pure: it never touches a store, so a broken or
/// newer file stays where the person keeps it. Broken JSON is one problem naming its line and
/// column; a missing or overlong name, a summary that is not text and any field besides the
/// five (except in a newer build's file) are problems too, but leave the data readable.
[[nodiscard]] DecodedScene decode_scene(std::string_view text, std::string_view format,
                                        const std::vector<Document::Migration> &migrations = {});

/// The text of a scene file: the envelope with `data` as given, two-space indented, the
/// envelope's keys in the order format, version, name, summary, data and those of `data`
/// sorted, ending in a newline. The same value always gives the same text, so a file diffs well.
[[nodiscard]] std::string encode_scene(std::string_view format, int version, std::string_view name,
                                       std::string_view summary, const nlohmann::json &data);

/// The longest slug `scene_slug` makes.
inline constexpr std::size_t scene_slug_longest = 40;

/// A scene's name as part of an entry name: ASCII letters lowercased, digits kept, every run of
/// other characters one `-`, no `-` at either end, at most `scene_slug_longest` characters;
/// `scene` when nothing remains. `Big Maze #2` gives `big-maze-2`.
[[nodiscard]] std::string scene_slug(std::string_view name);

/// The store entry of the scene `name` of lab `lab`: `<lab>/scenes/<slug>.json`. Throws
/// std::invalid_argument when `lab` is not a valid entry segment.
[[nodiscard]] std::string scene_entry(std::string_view lab, std::string_view name);

/// One of a person's scene files in a store, as a list shows it.
struct UserScene {
    /// Its entry name, `<lab>/scenes/<file>.json`.
    std::string entry;
    /// The envelope's name, or the file's name without `.json` when it has none; its summary.
    std::string name, summary;
    /// Every problem found; the scene plays only when there are none.
    std::vector<SceneProblem> problems;
};

/// Checks a decoded scene's data and adds its problems, such as a lab's reader built on
/// `SceneFields(&data, "/data", problems)`.
using SceneCheck = std::function<void(const nlohmann::json &data, std::vector<SceneProblem> &problems)>;

/// A person's scenes of lab `lab` in `store`: every entry `<lab>/scenes/<file>.json` (not in a
/// folder below it; set-aside `.unreadable` entries do not end in `.json`), decoded as format
/// `format` with `migrations`, and the data of each readable one checked by `check` when given.
/// Sorted by name, then entry. An entry the store cannot read is listed with that problem, and a
/// `check` that throws is a problem at `/data`. Only reads the store.
[[nodiscard]] std::vector<UserScene> user_scenes(const Store &store, std::string_view lab,
                                                 std::string_view format,
                                                 const std::vector<Document::Migration> &migrations = {},
                                                 const SceneCheck &check = {});

} // namespace kinetra_lab
