#include "i4sim/presentation/detail/floor_desk.h"

#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/blueprint/scenario.h"

#include <utility>
#include <variant>

namespace i4sim {
void FloorDesk::open(std::optional<FloorEditor> &editor, FloorFile file) {
    file_ = std::move(file);
    editor.emplace(*file_.floor);
    seen_changes_ = editor->draft().changes();
    changed_ = file_.state == FloorState::unsaved;
    editor->label(label());
}

void FloorDesk::open_new(std::optional<FloorEditor> &editor) {
    open(editor, files_.fresh(starting_floor("MY FLOOR 1")));
}

std::optional<std::string> FloorDesk::open_own(std::optional<FloorEditor> &editor, FloorFile file) {
    auto own = open_floor(*file.floor);
    if (const auto *refusal = std::get_if<EditRefusal>(&own))
        return refusal_message(*refusal);
    file.floor = std::get<Edit>(std::move(own)).floor;
    files_.take_back(file);
    open(editor, std::move(file));
    return std::nullopt;
}

std::optional<std::string> FloorDesk::open_copy(std::optional<FloorEditor> &editor,
                                                const std::filesystem::path &shipped) {
    return open_copy(editor, load_blueprint(shipped), load_scenario(shipped).has_value());
}

std::optional<std::string> FloorDesk::open_copy(std::optional<FloorEditor> &editor, const Blueprint &shipped,
                                                bool had_scenario) {
    auto copy = open_floor(shipped);
    if (const auto *refusal = std::get_if<EditRefusal>(&copy))
        return refusal_message(*refusal);
    open(editor, files_.fresh(std::get<Edit>(std::move(copy)).floor));
    if (had_scenario)
        editor->say("This copy leaves the scenario out");
    return std::nullopt;
}

void FloorDesk::follow(FloorEditor &editor) {
    if (editor.draft().changes() == seen_changes_)
        return;
    seen_changes_ = editor.draft().changes();
    changed_ = true;
    const auto before = file_;
    save(editor);
    editor.label(label());
    if (file_.state == FloorState::saved && !before.entry.empty() && before.entry != file_.entry)
        editor.say(before.name + " changed in another window: yours goes on as " + file_.name);
}

void FloorDesk::save(const FloorEditor &editor) {
    files_.save(file_, editor.draft().recorded());
}

void FloorDesk::put_away(const FloorEditor &editor) {
    if (!changed_)
        return;
    if (file_.state != FloorState::saved)
        save(editor);
    if (file_.state != FloorState::saved)
        files_.keep_unsaved(file_);
}

Blueprint FloorDesk::named(Blueprint floor) const {
    floor.name = file_.name;
    return floor;
}

FloorLabel FloorDesk::label() const {
    switch (file_.state) {
    case FloorState::saved:
        if (!files_.lasting())
            return {file_.name, "saved until you close the program", FloorKept::lost};
        return {file_.name, "saved", FloorKept::saved};
    case FloorState::unsaved:
        return {file_.name, "not saved: " + file_.trouble, FloorKept::lost};
    case FloorState::fresh:
    case FloorState::newer:
    case FloorState::unreadable:
        break;
    }
    return {file_.name, "saved at your first change", FloorKept::untouched};
}
}
