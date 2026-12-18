// The application's fingerprint, its journal and its snapshot (SMB-M87/Kinetra#426).
#include "demo/snapshot.h"
#include "journal_text.h"

#include <kinetra/simulation/exact_text.h>
#include <kinetra/simulation/fingerprint.h>
#include <kinetra/simulation/snapshot.h>

#include <cstddef>
#include <istream>
#include <memory>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace demo {

namespace {

/// The first line of a journal, with its version.
constexpr std::string_view journal_heading = "demo-journal 1";

using kinetra::double_of;
using kinetra::double_text;
using kinetra::flag_of;
using kinetra::flag_text;
using kinetra::float_of;
using kinetra::float_text;
using kinetra::number_of;
using kinetra::point_text;

/// `line` split into words at spaces.
std::vector<std::string_view> words_of(std::string_view line) {
    std::vector<std::string_view> words;
    while (!line.empty()) {
        const auto start = line.find_first_not_of(' ');
        if (start == std::string_view::npos)
            break;
        line.remove_prefix(start);
        const auto end = std::min(line.find(' '), line.size());
        words.push_back(line.substr(0, end));
        line.remove_prefix(end);
    }
    return words;
}

/// Reads a journal line by line.
class Reader {
  public:
    explicit Reader(std::istream &in) : in_(in) {}
    /// The next line's words, `count` of them, the first `key` unless it is empty.
    const std::vector<std::string_view> &line(std::string_view key = {}, std::size_t count = 0) {
        if (!std::getline(in_, line_))
            throw std::runtime_error("Demo journal: ends early");
        words_ = words_of(line_);
        if (words_.empty())
            throw std::runtime_error("Demo journal: an empty line");
        if (!key.empty() && words_[0] != key)
            throw std::runtime_error("Demo journal: expected '" + std::string(key) + "', not '" + line_ +
                                     "'");
        if (count != 0)
            expect(count);
        return words_;
    }
    void expect(std::size_t count) const {
        if (words_.size() != count)
            throw std::runtime_error("Demo journal: malformed line '" + line_ + "'");
    }
    /// A count after `key`, at most `most`.
    std::size_t count(std::string_view key, std::size_t most = 100000) {
        const auto value = number_of<std::size_t>(line(key, 2)[1], key);
        if (value > most)
            throw std::runtime_error("Demo journal: too many " + std::string(key));
        return value;
    }
    /// A text written as its length, a space and its bytes after `key`, which may hold line breaks.
    std::string text(std::string_view key) {
        if (!std::getline(in_, line_))
            throw std::runtime_error("Demo journal: ends early");
        const std::string prefix = std::string(key) + ' ';
        if (!line_.starts_with(prefix))
            throw std::runtime_error("Demo journal: expected '" + std::string(key) + "', not '" + line_ +
                                     "'");
        const std::string_view rest = std::string_view(line_).substr(prefix.size());
        const auto space = rest.find(' ');
        if (space == std::string_view::npos)
            throw std::runtime_error("Demo journal: malformed text '" + line_ + "'");
        const auto size = number_of<std::size_t>(rest.substr(0, space), "text length");
        std::string text(rest.substr(space + 1));
        while (text.size() < size) {
            std::string more;
            if (!std::getline(in_, more))
                throw std::runtime_error("Demo journal: a text ends early");
            text += '\n';
            text += more;
        }
        if (text.size() != size)
            throw std::runtime_error("Demo journal: a text is longer than its length");
        return text;
    }
    const std::string &raw() const { return line_; }

  private:
    std::istream &in_;
    std::string line_;
    std::vector<std::string_view> words_;
};

kinetra::Vec2 point_of(const std::vector<std::string_view> &words, std::size_t first) {
    return {float_of(words[first], "point"), float_of(words[first + 1], "point")};
}

template <class Enum> Enum enum_of(std::string_view word, Enum last, std::string_view what) {
    const auto value = number_of<int>(word, what);
    if (value < 0 || value > int(last))
        throw std::runtime_error("Demo journal: unknown " + std::string(what) + " " + std::string(word));
    return Enum(value);
}

/// Every field of Tuning on one line, in declaration order. A new field joins it and
/// tuning_of(), and the journal's version goes up.
std::string tuning_text(const Tuning &tuning) {
    const auto &motion = tuning.motion;
    const auto &geometry = motion.geometry;
    const auto &wander = tuning.wander;
    const auto &paths = tuning.paths;
    return "tuning " + float_text(motion.max_speed) + ' ' + float_text(motion.max_acceleration) + ' ' +
           float_text(motion.response_time) + ' ' + float_text(motion.lookahead) + ' ' +
           float_text(motion.clearance) + ' ' + float_text(motion.separation_radius) + ' ' +
           float_text(motion.separation_weight) + ' ' + float_text(motion.horizon) + ' ' +
           float_text(motion.passing_bias) + flag_text(geometry.exact_predicates) +
           flag_text(geometry.rotational_sweep) + flag_text(geometry.guaranteed_avoidance) + ' ' +
           std::to_string(int(geometry.guarantee_mutation)) + ' ' + std::to_string(int(wander.mode)) + ' ' +
           float_text(wander.range) + ' ' + float_text(wander.reach) + ' ' + float_text(wander.jitter) + ' ' +
           std::to_string(int(paths.smoothing)) + flag_text(paths.pursuit) + flag_text(paths.flow_fields) +
           ' ' + std::to_string(paths.flow_field_agents) + ' ' + float_text(paths.flow_field_radius) +
           flag_text(paths.slot_assignment);
}
constexpr std::size_t tuning_words = 24;

Tuning tuning_of(const std::vector<std::string_view> &words) {
    Tuning tuning;
    auto &motion = tuning.motion;
    motion.max_speed = float_of(words[1], "max speed");
    motion.max_acceleration = float_of(words[2], "max acceleration");
    motion.response_time = float_of(words[3], "response time");
    motion.lookahead = float_of(words[4], "lookahead");
    motion.clearance = float_of(words[5], "clearance");
    motion.separation_radius = float_of(words[6], "separation radius");
    motion.separation_weight = float_of(words[7], "separation weight");
    motion.horizon = float_of(words[8], "horizon");
    motion.passing_bias = float_of(words[9], "passing bias");
    motion.geometry.exact_predicates = flag_of(words[10]);
    motion.geometry.rotational_sweep = flag_of(words[11]);
    motion.geometry.guaranteed_avoidance = flag_of(words[12]);
    motion.geometry.guarantee_mutation =
        enum_of(words[13], kinetra::GuaranteeMutation::minimax_relaxation, "guarantee mutation");
    tuning.wander.mode = enum_of(words[14], WanderMode::route, "wander mode");
    tuning.wander.range = float_of(words[15], "wander range");
    tuning.wander.reach = float_of(words[16], "wander reach");
    tuning.wander.jitter = float_of(words[17], "wander jitter");
    tuning.paths.smoothing = enum_of(words[18], kinetra::PathSmoothing::funnel_catmull_rom, "path smoothing");
    tuning.paths.pursuit = flag_of(words[19]);
    tuning.paths.flow_fields = flag_of(words[20]);
    tuning.paths.flow_field_agents = number_of<int>(words[21], "flow field agents");
    tuning.paths.flow_field_radius = float_of(words[22], "flow field radius");
    tuning.paths.slot_assignment = flag_of(words[23]);
    return tuning;
}

std::string text_of(std::string_view text) {
    return std::to_string(text.size()) + ' ' + std::string(text);
}

void write_points(std::ostream &out, std::string_view key, const std::vector<kinetra::Vec2> &points) {
    out << key << ' ' << points.size();
    for (const auto point : points)
        out << ' ' << point_text(point);
    out << '\n';
}

std::vector<kinetra::Vec2> read_points(Reader &reader, std::string_view key) {
    const auto &words = reader.line(key);
    if (words.size() < 2)
        reader.expect(2);
    const auto count = number_of<std::size_t>(words[1], key);
    if (count > 100000)
        throw std::runtime_error("Demo journal: too many points");
    reader.expect(2 + 2 * count);
    std::vector<kinetra::Vec2> points;
    for (std::size_t i = 0; i < count; ++i)
        points.push_back(point_of(words, 2 + 2 * i));
    return points;
}

SceneLayout read_layout(Reader &reader) {
    SceneLayout layout;
    layout.walls.resize(reader.count("walls"));
    for (auto &wall : layout.walls) {
        const auto &words = reader.line("wall", 7);
        wall.shape = enum_of(words[1], Wall::Shape::circle, "wall shape");
        wall.center = point_of(words, 2);
        wall.half_size = point_of(words, 4);
        wall.radius = float_of(words[6], "radius");
    }
    {
        const auto &words = reader.line("player", 5);
        layout.player = point_of(words, 1);
        layout.radius = float_of(words[3], "radius");
        layout.props = flag_of(words[4]);
    }
    layout.homes = read_points(reader, "homes");
    const auto &script = reader.line("script");
    if (script.size() == 2 && script[1] == "none")
        return layout;
    if (script.size() == 4 && script[1] == "shuttle") {
        ShuttlePlan plan;
        plan.turn = enum_of(script[2], Turn::alone, "turn");
        plan.pause = float_of(script[3], "pause");
        plan.stops.resize(reader.count("stops"));
        for (auto &stops : plan.stops)
            stops = read_points(reader, "stop");
        layout.script = plan;
    } else if (script.size() == 7 && script[1] == "roam") {
        RoamPlan plan;
        plan.area = {point_of(script, 2), point_of(script, 4)};
        plan.pause = float_of(script[6], "pause");
        layout.script = plan;
    } else if (script.size() == 3 && script[1] == "follow") {
        FollowPlan plan;
        plan.rotate = flag_of(script[2]);
        plan.lures.resize(reader.count("lures"));
        for (auto &lure : plan.lures) {
            const auto &words = reader.line("lure", 3);
            lure.speed = float_of(words[1], "speed");
            lure.start = float_of(words[2], "start");
            lure.loop = read_points(reader, "loop");
        }
        plan.slots.resize(reader.count("slots"));
        for (auto &slot : plan.slots) {
            const auto &words = reader.line("slot", 4);
            slot.lure = number_of<std::size_t>(words[1], "lure");
            slot.offset = point_of(words, 2);
        }
        layout.script = plan;
    } else
        throw std::runtime_error("Demo journal: malformed script '" + reader.raw() + "'");
    return layout;
}

} // namespace

std::string layout_recipe(std::uint32_t seed, const std::string &name, const SceneLayout &layout) {
    std::ostringstream out;
    out << "layout " << seed << '\n'
        << "name " << text_of(name) << '\n'
        << "walls " << layout.walls.size() << '\n';
    for (const auto &wall : layout.walls)
        out << "wall " << int(wall.shape) << ' ' << point_text(wall.center) << ' '
            << point_text(wall.half_size) << ' ' << float_text(wall.radius) << '\n';
    out << "player " << point_text(layout.player) << ' ' << float_text(layout.radius)
        << flag_text(layout.props) << '\n';
    write_points(out, "homes", layout.homes);
    if (!layout.script)
        out << "script none\n";
    else if (const auto *shuttle = std::get_if<ShuttlePlan>(&*layout.script)) {
        out << "script shuttle " << int(shuttle->turn) << ' ' << float_text(shuttle->pause) << '\n'
            << "stops " << shuttle->stops.size() << '\n';
        for (const auto &stops : shuttle->stops)
            write_points(out, "stop", stops);
    } else if (const auto *roam = std::get_if<RoamPlan>(&*layout.script))
        out << "script roam " << point_text(roam->area.min) << ' ' << point_text(roam->area.max) << ' '
            << float_text(roam->pause) << '\n';
    else {
        const auto &follow = std::get<FollowPlan>(*layout.script);
        out << "script follow" << flag_text(follow.rotate) << '\n' << "lures " << follow.lures.size() << '\n';
        for (const auto &lure : follow.lures) {
            out << "lure " << float_text(lure.speed) << ' ' << float_text(lure.start) << '\n';
            write_points(out, "loop", lure.loop);
        }
        out << "slots " << follow.slots.size() << '\n';
        for (const auto &slot : follow.slots)
            out << "slot " << slot.lure << ' ' << point_text(slot.offset) << '\n';
    }
    std::string recipe = out.str();
    recipe.pop_back();
    return recipe;
}

void Application::start_journal(std::string recipe) {
    recipe_ = std::move(recipe);
    journal_.clear();
    journaled_tuning_ = tuning_text(simulation_.tuning());
    journaled_systems_.assign(Simulation::TickPipeline::size, true);
    journaled_gravity_ = gravity_;
}

void Application::journal_changes() {
    auto tuning = tuning_text(simulation_.tuning());
    if (tuning != journaled_tuning_) {
        journal_.push_back(tuning);
        journaled_tuning_ = std::move(tuning);
    }
    for (std::size_t system = 0; system < Simulation::TickPipeline::size; ++system)
        if (simulation_.tick_pipeline().enabled(system) != journaled_systems_[system]) {
            journaled_systems_[system] = simulation_.tick_pipeline().enabled(system);
            journal_.push_back("system " + std::to_string(system) + flag_text(journaled_systems_[system]));
        }
    if (gravity_ != journaled_gravity_) {
        journaled_gravity_ = gravity_;
        journal_.push_back(std::string("gravity") + flag_text(gravity_));
    }
}

void Application::journal_frame(double elapsed, std::uint64_t steps, const FrameCommands &commands,
                                const kinetra::Camera2D &camera) {
    const auto &pointer = commands.pointer;
    journal_.push_back(
        "frame " + double_text(elapsed) + ' ' + std::to_string(steps) + ' ' + point_text(camera.position) +
        ' ' + float_text(camera.pixels_per_unit) + ' ' + point_text(camera.viewport) + ' ' +
        point_text(commands.player.direction) + flag_text(commands.player.turn_left) +
        flag_text(commands.player.turn_right) + ' ' + point_text(commands.camera_pan) + ' ' +
        float_text(commands.zoom_steps) + flag_text(commands.debug) + flag_text(commands.ghost) +
        flag_text(commands.forces) + ' ' + std::to_string(int(commands.aids)) + flag_text(commands.trails) +
        flag_text(commands.toggle_lock) + flag_text(commands.reciprocal_avoidance) +
        flag_text(commands.passing) + ' ' + std::to_string(commands.ups) + ' ' +
        std::to_string(commands.tick_limit) +
        (pointer ? " " + std::to_string(int(pointer->action)) + ' ' + point_text(pointer->screen_position)
                 : std::string(" -")));
}

std::uint64_t Application::fingerprint() const {
    kinetra::Fingerprint hash;
    hash.add(ticks_total_);
    hash.add(simulation_.origin());
    hash.add(gravity_);
    const auto selected = simulation_.selected_body();
    hash.add(selected.has_value());
    if (selected) {
        hash.add(selected->slot);
        hash.add(selected->generation);
    }
    for (const auto mover : simulation_.bodies().movers()) {
        const auto &body = simulation_.bodies().body(mover);
        hash.add(body.position);
        hash.add(body.velocity);
        hash.add(body.angle);
        hash.add(body.angular_velocity);
    }
    return hash.value();
}

void Application::store(std::ostream &out) const {
    out << journal_heading << '\n' << recipe_ << '\n' << "journal\n";
    for (const auto &line : journal_)
        out << line << '\n';
    out << "end\n";
}

std::unique_ptr<Application> Application::restored(std::istream &in) {
    std::string heading;
    if (!std::getline(in, heading) || heading != journal_heading)
        throw std::runtime_error("Not a Demo journal of version 1: '" + heading + "'");
    Reader reader(in);
    std::unique_ptr<Application> application;
    {
        const auto &words = reader.line();
        if (words[0] == "scenario") {
            reader.expect(4);
            application = std::make_unique<Application>(number_of<int>(words[1], "agent count"),
                                                        number_of<std::uint32_t>(words[2], "seed"),
                                                        enum_of(words[3], Scenario::rally, "scenario"));
        } else if (words[0] == "layout") {
            reader.expect(2);
            const auto seed = number_of<std::uint32_t>(words[1], "seed");
            auto name = reader.text("name");
            const auto layout = read_layout(reader);
            application = std::make_unique<Application>(seed, layout, std::move(name));
        } else
            throw std::runtime_error("Demo journal: unknown recipe '" + reader.raw() + "'");
    }
    reader.line("journal", 1);
    for (;;) {
        const auto &words = reader.line();
        const auto command = words[0];
        if (command == "end") {
            reader.expect(1);
            break;
        }
        if (command == "frame") {
            reader.expect(words.size() == 26 ? 26 : 28);
            const auto elapsed = double_of(words[1], "elapsed");
            const auto steps = number_of<std::uint64_t>(words[2], "steps");
            kinetra::Camera2D camera;
            camera.position = point_of(words, 3);
            camera.pixels_per_unit = float_of(words[5], "zoom");
            camera.viewport = point_of(words, 6);
            camera.validate();
            FrameCommands commands;
            commands.player.direction = point_of(words, 8);
            commands.player.turn_left = flag_of(words[10]);
            commands.player.turn_right = flag_of(words[11]);
            commands.camera_pan = point_of(words, 12);
            commands.zoom_steps = float_of(words[14], "zoom steps");
            commands.debug = flag_of(words[15]);
            commands.ghost = flag_of(words[16]);
            commands.forces = flag_of(words[17]);
            commands.aids = enum_of(words[18], kinetra::AidedBodies::all, "aided bodies");
            commands.trails = flag_of(words[19]);
            commands.toggle_lock = flag_of(words[20]);
            commands.reciprocal_avoidance = flag_of(words[21]);
            commands.passing = flag_of(words[22]);
            commands.ups = number_of<std::uint64_t>(words[23], "ups");
            commands.tick_limit = number_of<std::uint64_t>(words[24], "tick limit");
            if (words.size() == 28)
                commands.pointer = PointerCommand{
                    enum_of(words[25], PointerAction::clear_selection, "pointer"), point_of(words, 26)};
            else if (words[25] != "-")
                throw std::runtime_error("Demo journal: malformed frame '" + reader.raw() + "'");
            application->play(elapsed, steps, commands, camera, true);
            application->journal_.push_back(reader.raw());
            continue;
        }
        if (command == "tuning") {
            reader.expect(tuning_words);
            application->simulation_.tuning() = tuning_of(words);
        } else if (command == "system") {
            reader.expect(3);
            const auto system = number_of<std::size_t>(words[1], "system");
            if (system >= Simulation::TickPipeline::size)
                throw std::runtime_error("Demo journal: unknown system " + std::string(words[1]));
            if (flag_of(words[2]))
                application->simulation_.tick_pipeline().enable(system);
            else
                application->simulation_.tick_pipeline().disable(system);
        } else if (command == "gravity") {
            reader.expect(2);
            application->gravity_ = flag_of(words[1]);
        } else
            throw std::runtime_error("Demo journal: unknown command '" + std::string(command) + "'");
        // The restored journal names the change as the stored one did.
        application->journal_changes();
    }
    return application;
}

void store_snapshot(std::ostream &out, const Application &application) {
    kinetra::write_snapshot_header(out, {std::string(snapshot_kind), snapshot_version,
                                         application.ticks_total(), application.fingerprint()});
    application.store(out);
}

std::unique_ptr<Application> restored_snapshot(std::istream &in) {
    const auto header = kinetra::read_snapshot_header(in, snapshot_kind);
    if (header.version != snapshot_version)
        throw std::runtime_error("Demo snapshot version " + std::to_string(header.version) +
                                 " is not supported, only " + std::to_string(snapshot_version));
    auto application = Application::restored(in);
    kinetra::check_restored(header, *application);
    return application;
}

static_assert(kinetra::Snapshot<Application>);

} // namespace demo
