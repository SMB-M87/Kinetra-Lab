#include "i4sim/control/floor_draft.h"
#include "i4sim/simulation/simulation.h"

#include <kinetra/simulation/weighted_grid.h>

#include <algorithm>
#include <numeric>
#include <set>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <variant>

namespace i4sim {
namespace {
using kinetra::WeightedGrid;

WeightedGrid grid_of(const Blueprint &floor) {
    return {floor.dimension, floor.cell_size};
}

Vec2 center_of(const Blueprint &floor, Piece piece) {
    switch (piece.kind) {
    case PieceKind::station:
        return floor.producers.at(piece.index).position;
    case PieceKind::mover: {
        const auto &mover = floor.movers.at(piece.index);
        return mover.position + mover_spec(mover.model).dimension / 2;
    }
    case PieceKind::wall:
        break;
    }
    const auto &zone = floor.zones.at(piece.index);
    return zone.position + zone.dimension / 2;
}

std::size_t pieces_of(const Blueprint &floor, PieceKind kind) {
    switch (kind) {
    case PieceKind::station:
        return floor.producers.size();
    case PieceKind::mover:
        return floor.movers.size();
    case PieceKind::wall:
        break;
    }
    return floor.zones.size();
}

std::vector<int> free_cells_around(const Blueprint &floor, Vec2 position) {
    const auto grid = grid_of(floor);
    std::vector<int> cells(std::size_t(grid.width()) * std::size_t(grid.height()));
    std::iota(cells.begin(), cells.end(), 0);
    std::vector<bool> taken(cells.size());
    for (const auto kind : {PieceKind::station, PieceKind::mover, PieceKind::wall})
        for (std::size_t i = 0; i < pieces_of(floor, kind); ++i)
            if (const auto cell = floor_cell(floor, center_of(floor, {kind, i})))
                taken[std::size_t(*cell)] = true;
    std::erase_if(cells, [&taken](int cell) { return taken[std::size_t(cell)]; });
    std::ranges::stable_sort(cells, {},
                             [&](int cell) { return kinetra::distance(grid.center(cell), position); });
    return cells;
}

std::optional<Piece> piece_named(const Blueprint &floor, PieceKind kind, const std::string &id) {
    for (std::size_t i = 0; i < pieces_of(floor, kind); ++i)
        if (const Piece piece{kind, i}; piece_id(floor, piece) == id)
            return piece;
    return std::nullopt;
}

template <class Units, class Definition> bool has_unit(const Units &units, const Definition &piece) {
    return std::ranges::any_of(units, [&piece](const auto &unit) {
        return unit.definition.id == piece.id && unit.definition.model == piece.model;
    });
}

bool wall_at(const Blueprint &floor, int cell) {
    return std::ranges::any_of(pieces_in(floor, cell),
                               [](Piece piece) { return piece.kind == PieceKind::wall; });
}

std::string missing_station_detail(Model model) {
    switch (model) {
    case Model::kuka:
        return "No order can start.";
    case Model::viper:
        return "Personalized orders never finish.";
    case Model::staubli:
        return "Personalized orders wait for their card.";
    default:
        return "No order can finish.";
    }
}
}

std::optional<Model> tool_model(FloorTool tool) {
    switch (tool) {
    case FloorTool::kuka:
        return Model::kuka;
    case FloorTool::staubli:
        return Model::staubli;
    case FloorTool::viper:
        return Model::viper;
    case FloorTool::manuel:
        return Model::manuel;
    case FloorTool::mover:
        return Model::apm4220;
    case FloorTool::wall:
        break;
    }
    return std::nullopt;
}

FloorSize floor_size(const Blueprint &floor) {
    const auto grid = grid_of(floor);
    return {grid.width(), grid.height()};
}

Vec2 cell_center(const Blueprint &floor, int cell) {
    return grid_of(floor).center(cell);
}

std::string refusal_message(EditRefusal refusal) {
    switch (refusal) {
    case EditRefusal::no_such_piece:
        return "That piece is gone.";
    case EditRefusal::outside_floor:
        return "That is outside the floor.";
    case EditRefusal::cell_occupied:
        return "Something already stands there.";
    case EditRefusal::station_stop:
        return "A mover stops there for a station.";
    case EditRefusal::too_large_for_cell:
        return "That is too large for one cell.";
    case EditRefusal::no_free_side:
        return "No free cell beside it for a mover to stop.";
    case EditRefusal::not_a_station:
        return "Only a station can turn.";
    case EditRefusal::floor_size:
        return "A floor has 1 to " + std::to_string(most_floor_cells) + " cells.";
    case EditRefusal::cell_size:
        return "A cell of a floor is at least 1 mm on each side.";
    case EditRefusal::too_many_units:
        return "The floor has " + std::to_string(most_units) + " of these, the most it can hold.";
    }
    throw std::invalid_argument("Unknown refusal of an edit");
}

std::string refusal_message(const ChangeRefusal &refusal) {
    switch (refusal.conflict) {
    case FloorConflict::mover_there:
        return "A mover is there now.";
    case FloorConflict::mover_parks:
        return "A mover parks there.";
    case FloorConflict::mover_outside:
        return "A mover is still there.";
    case FloorConflict::mover_without_room:
        return "A mover has no room there.";
    case FloorConflict::station_stop:
        return refusal_message(EditRefusal::station_stop);
    case FloorConflict::aisle_closed:
        return "That aisle is closed. Open it first.";
    case FloorConflict::aisle_scheduled:
        return "An aisle there is still to be closed or opened.";
    case FloorConflict::settings:
        return "The cells, scale, queues and time cap of a run stay as they are.";
    }
    throw std::invalid_argument("Unknown conflict of a floor with a run");
}

ProblemText problem_text(const Blueprint &floor, const FloorProblem &problem) {
    const auto name = [&floor](const std::optional<Piece> &piece) { return piece_id(floor, piece.value()); };
    switch (problem.kind) {
    case FloorProblemKind::no_movers:
        return {"There are no movers.", "Nothing carries the orders.", false};
    case FloorProblemKind::station_missing:
        return {"There is no " + model_name(problem.model.value()) + ".",
                missing_station_detail(*problem.model), false};
    case FloorProblemKind::mover_blocked:
        return {name(problem.piece) + " cannot move.", "It stands in a closed cell.", true};
    case FloorProblemKind::stop_unreachable:
        return {"No mover can reach " + name(problem.piece) + ".", "Every way to its stop is closed.", true};
    case FloorProblemKind::stations_apart:
        return {"No way from " + name(problem.from) + " to " + name(problem.piece) + ".",
                "An order that needs both gets stuck.", true};
    }
    throw std::invalid_argument("Unknown problem of a floor");
}

FloorDraft::FloorDraft(Blueprint floor) : history_({std::move(floor), {}}, undo_steps) {
    judge();
}

void FloorDraft::judge() {
    problems_ = floor_problems(recorded());
    ++problem_checks_;
}

void FloorDraft::edit_run(std::shared_ptr<const Simulation> run) {
    if (run && changed_floor(*run, recorded()).floor_changes() != run->floor_changes())
        throw std::invalid_argument("A draft edits only a run of its own floor");
    cancel();
    run_ = std::move(run);
    run_placings_ = run_ ? history_.current().placings : Placings{};
}

Blueprint FloorDraft::standing(const Blueprint &floor) const {
    return run_ ? standing_floor(*run_, floor) : floor;
}

std::optional<std::vector<OrderForecast>> FloorDraft::forecast() const {
    return run_ && selected_ ? deletion_forecast(*run_, recorded(), *selected_) : std::nullopt;
}

bool FloorDraft::took_name_in_run(Piece piece) const {
    if (!run_ || piece.kind == PieceKind::wall)
        return false;
    const auto &floor = recorded();
    const bool in_run = piece.kind == PieceKind::mover
                            ? has_unit(run_->fleet().movers, floor.movers.at(piece.index))
                            : has_unit(run_->production().producers(), floor.producers.at(piece.index));
    const std::pair key{piece.kind, piece_id(floor, piece)};
    const auto placing = [&key](const Placings &placings) {
        const auto found = placings.find(key);
        return found == placings.end() ? 0 : found->second;
    };
    return in_run && placing(history_.current().placings) != placing(run_placings_);
}

std::optional<ChangeRefusal> FloorDraft::conflict(const Blueprint &from, const Edit &edit) const {
    if (edit.piece && edit.piece->kind == PieceKind::mover &&
        floor_cell(edit.floor, center_of(standing(edit.floor), *edit.piece)) !=
            floor_cell(edit.floor, center_of(edit.floor, *edit.piece)))
        return ChangeRefusal{FloorConflict::mover_parks, piece_id(edit.floor, *edit.piece)};
    return step_refusal(*run_, from, edit.floor);
}

FloorDraft::Attempt FloorDraft::attempt(const Blueprint &from, const Change &change) const {
    auto result = change(from);
    if (const auto *refusal = std::get_if<EditRefusal>(&result)) {
        const bool taken = *refusal == EditRefusal::cell_occupied || *refusal == EditRefusal::no_free_side;
        const bool only_parks = run_ && taken && std::holds_alternative<Edit>(change(standing(from)));
        return only_parks ? Refusal{ChangeRefusal{FloorConflict::mover_parks, {}}} : Refusal{*refusal};
    }
    auto &edit = std::get<Edit>(result);
    if (run_)
        if (auto refusal = conflict(from, edit))
            return Refusal{*std::move(refusal)};
    return std::move(edit);
}

std::string FloorDraft::line(const Refusal &refusal) {
    return std::visit([](const auto &why) { return refusal_message(why); }, refusal);
}

void FloorDraft::say(std::string message) {
    message_ = std::move(message);
    ++message_revision_;
}

void FloorDraft::choose(std::optional<FloorTool> tool) {
    cancel();
    tool_ = tool == tool_ ? std::nullopt : tool;
    say({});
}

void FloorDraft::select(std::optional<Piece> piece) {
    cancel();
    selected_ = piece;
    say({});
}

std::optional<int> FloorDraft::refused_cell() const {
    return grip_ && grip_->action == Grip::Action::move && grip_->refusal ? grip_->target : std::nullopt;
}

std::vector<Piece> FloorDraft::pieces_under(Vec2 position) const {
    if (run_)
        return pieces_at(standing(recorded()), position);
    const auto cell = floor_cell(recorded(), position);
    return cell ? pieces_in(recorded(), *cell) : std::vector<Piece>{};
}

void FloorDraft::press(Vec2 position) {
    cancel();
    grip_.emplace(position);
    grip_->cell = floor_cell(recorded(), position);
    if (!grip_->cell)
        return;
    const auto pieces = pieces_under(position);
    if (selected_ && std::ranges::find(pieces, *selected_) != pieces.end())
        grip_->piece = selected_;
    else if (!pieces.empty())
        grip_->piece = pieces.front();
}

void FloorDraft::begin_drag() {
    const bool on_wall = grip_->piece && grip_->piece->kind == PieceKind::wall;
    if (grip_->piece && !(on_wall && tool_ == FloorTool::wall)) {
        grip_->action = Grip::Action::move;
        grip_->target = grip_->cell;
        selected_ = grip_->piece;
    } else if (grip_->cell && tool_ == FloorTool::wall) {
        grip_->action = Grip::Action::wall;
        selected_.reset();
        draw_wall(grip_->cell);
    }
    say({});
}

void FloorDraft::drag(Vec2 position) {
    if (!grip_)
        return;
    if (grip_->action == Grip::Action::none) {
        if (floor_cell(recorded(), position) == grip_->cell) {
            grip_->last = position;
            return;
        }
        begin_drag();
    }
    if (grip_->action == Grip::Action::move)
        move_to(floor_cell(recorded(), position));
    else if (grip_->action == Grip::Action::wall)
        draw_walls_to(position);
    grip_->last = position;
}

void FloorDraft::move_to(std::optional<int> cell) {
    if (cell == grip_->target)
        return;
    grip_->target = cell;
    grip_->refusal.reset();
    preview_.reset();
    if (cell == grip_->cell)
        return;
    auto result = attempt(recorded(), [&](const Blueprint &floor) {
        return move_piece(floor, *grip_->piece, cell.value_or(-1));
    });
    if (auto *edit = std::get_if<Edit>(&result))
        preview_ = std::move(*edit);
    else
        grip_->refusal = std::get<Refusal>(std::move(result));
}

void FloorDraft::draw_wall(std::optional<int> cell) {
    if (!cell || (cell == grip_->target && preview_))
        return;
    grip_->target = cell;
    if (wall_at(shown(), *cell))
        return;
    auto result = attempt(shown(), [&](const Blueprint &floor) { return place_wall(floor, *cell); });
    if (auto *edit = std::get_if<Edit>(&result))
        preview_ = std::move(*edit);
    else
        grip_->refusal = std::get<Refusal>(std::move(result));
}

void FloorDraft::draw_walls_to(Vec2 position) {
    for (const int crossed : grid_of(recorded()).crossed_cells(grip_->last, position))
        if (crossed != grip_->target)
            draw_wall(crossed);
}

void FloorDraft::release() {
    if (!grip_)
        return;
    const Grip grip = *std::exchange(grip_, std::nullopt);
    auto preview = std::exchange(preview_, std::nullopt);
    if (grip.action == Grip::Action::none) {
        if (floor_cell(recorded(), grip.last) == grip.cell)
            tap(grip.start);
        return;
    }
    if (preview)
        record(std::move(*preview));
    if (grip.action == Grip::Action::wall)
        selected_.reset();
    if (grip.refusal)
        say(line(*grip.refusal));
}

void FloorDraft::cancel() {
    grip_.reset();
    preview_.reset();
}

void FloorDraft::tap(Vec2 position) {
    const auto cell = floor_cell(recorded(), position);
    if (!cell) {
        select(std::nullopt);
        return;
    }
    const auto pieces = pieces_under(position);
    if (!pieces.empty()) {
        const auto at = selected_ ? std::ranges::find(pieces, *selected_) : pieces.end();
        select(at == pieces.end() || at + 1 == pieces.end() ? pieces.front() : *(at + 1));
        return;
    }
    if (tool_) {
        const auto model = tool_model(*tool_);
        take(attempt(recorded(), [&](const Blueprint &floor) {
            return model ? place_unit(floor, *model, *cell) : place_wall(floor, *cell);
        }));
        return;
    }
    const bool selected = selected_.has_value();
    select(std::nullopt);
    if (!selected)
        say("Choose a piece from the list first.");
}

bool FloorDraft::take(Attempt attempt) {
    if (const auto *refusal = std::get_if<Refusal>(&attempt)) {
        say(line(*refusal));
        return false;
    }
    record(std::get<Edit>(std::move(attempt)));
    return true;
}

void FloorDraft::record(Edit edit) {
    selected_ = edit.piece;
    say({});
    if (edit.floor == recorded())
        return;
    auto placings = history_.current().placings;
    for (const auto kind : {PieceKind::station, PieceKind::mover}) {
        std::set<std::string_view> before;
        for (std::size_t i = 0; i < pieces_of(recorded(), kind); ++i)
            before.insert(piece_id(recorded(), {kind, i}));
        for (std::size_t i = 0; i < pieces_of(edit.floor, kind); ++i)
            if (const auto &id = piece_id(edit.floor, {kind, i}); !before.contains(id))
                placings[{kind, id}] = ++placed_;
    }
    history_.record({std::move(edit.floor), std::move(placings)});
    ++changes_;
    judge();
}

void FloorDraft::turn() {
    cancel();
    if (selected_)
        take(attempt(recorded(), [this](const Blueprint &floor) { return turn_station(floor, *selected_); }));
}

void FloorDraft::copy() {
    cancel();
    if (!selected_)
        return;
    std::size_t tries = 0;
    const auto now = standing(recorded());
    for (const int cell : free_cells_around(now, center_of(now, *selected_))) {
        auto result =
            attempt(recorded(), [&](const Blueprint &floor) { return copy_piece(floor, *selected_, cell); });
        const auto *refusal = std::get_if<Refusal>(&result);
        if (!refusal || *refusal == Refusal{EditRefusal::too_many_units} ||
            *refusal == Refusal{EditRefusal::too_large_for_cell}) {
            take(std::move(result));
            return;
        }
        if (++tries == copy_tries)
            break;
    }
    say("There is no room nearby for a copy.");
}

void FloorDraft::remove() {
    cancel();
    if (selected_)
        take(attempt(recorded(), [this](const Blueprint &floor) { return delete_piece(floor, *selected_); }));
}

void FloorDraft::resize(FloorSize size) {
    cancel();
    std::optional<std::pair<PieceKind, std::string>> kept;
    if (selected_)
        kept.emplace(selected_->kind, piece_id(recorded(), *selected_));
    auto result = attempt(
        recorded(), [size](const Blueprint &floor) { return resize_floor(floor, size.columns, size.rows); });
    const auto *edit = std::get_if<Edit>(&result);
    const std::size_t removed = edit ? edit->removed.size() : 0;
    if (!take(std::move(result)))
        return;
    if (kept)
        selected_ = piece_named(recorded(), kept->first, kept->second);
    if (removed > 0)
        say(std::to_string(removed) + (removed == 1 ? " piece" : " pieces") + " did not fit. UNDO brings " +
            (removed == 1 ? "it" : "them") + " back.");
}

void FloorDraft::step(bool (kinetra::UndoHistory<Step>::*there)(),
                      bool (kinetra::UndoHistory<Step>::*back)()) {
    cancel();
    const auto from = recorded();
    if (!(history_.*there)())
        return;
    if (run_)
        if (const auto refusal = step_refusal(*run_, from, recorded())) {
            (history_.*back)();
            say(refusal_message(*refusal));
            return;
        }
    selected_ =
        selected_ ? piece_named(recorded(), selected_->kind, piece_id(from, *selected_)) : std::nullopt;
    say({});
    ++changes_;
    judge();
}

void FloorDraft::undo() {
    step(&kinetra::UndoHistory<Step>::undo, &kinetra::UndoHistory<Step>::redo);
}

void FloorDraft::redo() {
    step(&kinetra::UndoHistory<Step>::redo, &kinetra::UndoHistory<Step>::undo);
}
}
