#pragma once
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/blueprint/floor_problems.h"
#include "i4sim/simulation/deletion_forecast.h"
#include "i4sim/simulation/floor_change.h"

#include <kinetra/simulation/undo_history.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace i4sim {
class Simulation;

enum class FloorTool {
    kuka,
    staubli,
    viper,
    manuel,
    mover,
    wall,
};
inline constexpr std::array floor_tools{FloorTool::kuka,   FloorTool::staubli, FloorTool::viper,
                                        FloorTool::manuel, FloorTool::mover,   FloorTool::wall};
std::optional<Model> tool_model(FloorTool tool);

struct FloorSize {
    int columns{}, rows{};
    bool operator==(const FloorSize &) const = default;
};
FloorSize floor_size(const Blueprint &floor);
Vec2 cell_center(const Blueprint &floor, int cell);

std::string refusal_message(EditRefusal refusal);
std::string refusal_message(const ChangeRefusal &refusal);

struct ProblemText {
    std::string title, detail;
    bool stops{};
};
ProblemText problem_text(const Blueprint &floor, const FloorProblem &problem);

class FloorDraft {
  public:
    static constexpr std::size_t undo_steps = 100;
    static constexpr std::size_t copy_tries = 256;

    explicit FloorDraft(Blueprint floor);

    const Blueprint &recorded() const { return history_.current().floor; }
    const Blueprint &shown() const { return preview_ ? preview_->floor : recorded(); }
    const std::vector<FloorProblem> &problems() const { return problems_; }
    std::uint64_t problem_checks() const { return problem_checks_; }
    std::uint64_t changes() const { return changes_; }

    void edit_run(std::shared_ptr<const Simulation> run);
    void leave_run() { edit_run(nullptr); }
    const Simulation *run() const { return run_.get(); }
    Blueprint standing() const { return standing(shown()); }
    std::optional<std::vector<OrderForecast>> forecast() const;
    bool took_name_in_run(Piece piece) const;

    std::optional<FloorTool> tool() const { return tool_; }
    void choose(std::optional<FloorTool> tool);
    std::optional<Piece> selected() const { return selected_; }
    void select(std::optional<Piece> piece);

    void press(Vec2 position);
    void drag(Vec2 position);
    void release();
    void cancel();
    bool dragging() const { return grip_ && grip_->action != Grip::Action::none; }
    std::optional<int> refused_cell() const;

    void turn();
    void copy();
    void remove();
    void resize(FloorSize size);
    bool can_undo() const { return history_.can_undo(); }
    bool can_redo() const { return history_.can_redo(); }
    void undo();
    void redo();

    const std::string &message() const { return message_; }
    std::uint64_t message_revision() const { return message_revision_; }
    void say(std::string message);

  private:
    using Refusal = std::variant<EditRefusal, ChangeRefusal>;
    using Attempt = std::variant<Edit, Refusal>;
    using Change = std::function<EditResult(const Blueprint &)>;

    using Placings = std::map<std::pair<PieceKind, std::string>, std::uint64_t>;
    struct Step {
        Blueprint floor;
        Placings placings;
    };

    struct Grip {
        enum class Action { none, move, wall };

        explicit Grip(Vec2 at) : start(at), last(at) {}

        Vec2 start, last;
        std::optional<int> cell;
        std::optional<Piece> piece;
        Action action{Action::none};
        std::optional<int> target;
        std::optional<Refusal> refusal;
    };

    void begin_drag();
    void move_to(std::optional<int> cell);
    void draw_wall(std::optional<int> cell);
    void draw_walls_to(Vec2 position);
    void tap(Vec2 position);
    Blueprint standing(const Blueprint &floor) const;
    std::vector<Piece> pieces_under(Vec2 position) const;
    Attempt attempt(const Blueprint &from, const Change &change) const;
    std::optional<ChangeRefusal> conflict(const Blueprint &from, const Edit &edit) const;
    static std::string line(const Refusal &refusal);
    bool take(Attempt attempt);
    void record(Edit edit);
    void step(bool (kinetra::UndoHistory<Step>::*there)(), bool (kinetra::UndoHistory<Step>::*back)());
    void judge();

    kinetra::UndoHistory<Step> history_;
    std::shared_ptr<const Simulation> run_;
    Placings run_placings_;
    std::uint64_t placed_{};
    std::vector<FloorProblem> problems_;
    std::uint64_t problem_checks_{}, changes_{};
    std::optional<FloorTool> tool_;
    std::optional<Piece> selected_;
    std::optional<Grip> grip_;
    std::optional<Edit> preview_;
    std::string message_;
    std::uint64_t message_revision_{};
};
}
