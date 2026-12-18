// The simulation's fingerprint, its journal and its snapshot (SMB-M87/Kinetra#426).
#include "i4sim/simulation/snapshot.h"
#include "i4sim/simulation/simulation.h"
#include "journal_text.h"

#include <kinetra/simulation/fingerprint.h>
#include <kinetra/simulation/snapshot.h>

#include <cstddef>
#include <istream>
#include <limits>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace i4sim {
using namespace detail;

namespace {

/// The first line of a journal, with its version.
constexpr std::string_view journal_heading = "i4sim-journal 1";

/// Text as its length in bytes, a space and the bytes, so it may hold anything.
std::string text_of(std::string_view text) {
    return std::to_string(text.size()) + ' ' + std::string(text);
}

/// Reads the words and texts of a journal, line by line.
class Reader {
  public:
    explicit Reader(std::istream &in) : in_(in) {}

    /// The next line, split into words; throws at the end of the stream.
    const std::vector<std::string_view> &line(std::string_view expected_first = {}) {
        if (!std::getline(in_, line_))
            throw std::runtime_error("i4sim journal: ends early");
        words_.clear();
        std::string_view rest = line_;
        while (!rest.empty()) {
            const auto start = rest.find_first_not_of(' ');
            if (start == std::string_view::npos)
                break;
            rest.remove_prefix(start);
            const auto end = std::min(rest.find(' '), rest.size());
            words_.push_back(rest.substr(0, end));
            rest.remove_prefix(end);
        }
        if (words_.empty())
            throw std::runtime_error("i4sim journal: an empty line");
        if (!expected_first.empty() && words_[0] != expected_first)
            throw std::runtime_error("i4sim journal: expected '" + std::string(expected_first) + "', not '" +
                                     line_ + "'");
        return words_;
    }
    /// The words of the last line, checked to be `count`.
    const std::vector<std::string_view> &words(std::size_t count) const {
        if (words_.size() != count)
            throw std::runtime_error("i4sim journal: malformed line '" + line_ + "'");
        return words_;
    }
    /// A text written by text_of() after `key`, on its own line.
    std::string text(std::string_view key) {
        if (!std::getline(in_, line_))
            throw std::runtime_error("i4sim journal: ends early");
        const std::string prefix = std::string(key) + ' ';
        if (!line_.starts_with(prefix))
            throw std::runtime_error("i4sim journal: expected '" + std::string(key) + "', not '" + line_ + "'");
        std::string_view rest = std::string_view(line_).substr(prefix.size());
        const auto space = rest.find(' ');
        if (space == std::string_view::npos)
            throw std::runtime_error("i4sim journal: malformed text in '" + line_ + "'");
        const auto size = number_of<std::size_t>(rest.substr(0, space), "text length");
        std::string text(rest.substr(space + 1));
        // A text may hold line breaks: read on until it has its length.
        while (text.size() < size) {
            std::string more;
            if (!std::getline(in_, more))
                throw std::runtime_error("i4sim journal: a text ends early");
            text += '\n';
            text += more;
        }
        if (text.size() != size)
            throw std::runtime_error("i4sim journal: a text is longer than its length");
        return text;
    }

  private:
    std::istream &in_;
    std::string line_;
    std::vector<std::string_view> words_;
};

void write_blueprint(std::ostream &out, const Blueprint &blueprint) {
    out << "name " << text_of(blueprint.name) << '\n';
    out << "time_cap " << double_text(blueprint.time_cap) << '\n';
    out << "floor " << point_text(blueprint.dimension) << ' ' << point_text(blueprint.cell_size) << ' '
        << point_text(blueprint.origin) << ' ' << float_text(blueprint.mover_max_extent) << ' '
        << float_text(blueprint.length_scale) << ' ' << blueprint.producer_max_queue << '\n';
    out << "movers " << blueprint.movers.size() << '\n';
    for (const auto &mover : blueprint.movers)
        out << "mover " << int(mover.model) << ' ' << point_text(mover.position) << '\n'
            << "id " << text_of(mover.id) << '\n';
    out << "producers " << blueprint.producers.size() << '\n';
    for (const auto &producer : blueprint.producers)
        out << "producer " << int(producer.model) << ' ' << point_text(producer.position) << ' '
            << point_text(producer.processing_position) << ' ' << (producer.rectangular ? 1 : 0) << '\n'
            << "id " << text_of(producer.id) << '\n';
    out << "zones " << blueprint.zones.size() << '\n';
    for (const auto &zone : blueprint.zones)
        out << "zone " << point_text(zone.position) << ' ' << point_text(zone.dimension) << '\n'
            << "id " << text_of(zone.id) << '\n';
}

Model model_of(std::string_view word) {
    const auto value = number_of<int>(word, "model");
    if (value < 0 || value > int(Model::manuel))
        throw std::runtime_error("i4sim journal: unknown model " + std::string(word));
    return Model(value);
}

/// Each list is at most this long: the blueprint files' own limit.
constexpr std::size_t most_units = 10000;

std::size_t count_of(Reader &reader, std::string_view key) {
    reader.line(key);
    const auto count = number_of<std::size_t>(reader.words(2)[1], "count");
    if (count > most_units)
        throw std::runtime_error("i4sim journal: too many " + std::string(key));
    return count;
}

Blueprint read_blueprint(Reader &reader) {
    Blueprint blueprint;
    blueprint.name = reader.text("name");
    reader.line("time_cap");
    blueprint.time_cap = double_of(reader.words(2)[1], "time cap");
    const auto &floor = reader.line("floor");
    reader.words(10);
    blueprint.dimension = {float_of(floor[1], "dimension"), float_of(floor[2], "dimension")};
    blueprint.cell_size = {float_of(floor[3], "cell size"), float_of(floor[4], "cell size")};
    blueprint.origin = {float_of(floor[5], "origin"), float_of(floor[6], "origin")};
    blueprint.mover_max_extent = float_of(floor[7], "mover extent");
    blueprint.length_scale = float_of(floor[8], "length scale");
    blueprint.producer_max_queue = number_of<unsigned>(floor[9], "producer queue");
    blueprint.movers.resize(count_of(reader, "movers"));
    for (auto &mover : blueprint.movers) {
        const auto &words = reader.line("mover");
        reader.words(4);
        mover.model = model_of(words[1]);
        mover.position = {float_of(words[2], "position"), float_of(words[3], "position")};
        mover.id = reader.text("id");
    }
    blueprint.producers.resize(count_of(reader, "producers"));
    for (auto &producer : blueprint.producers) {
        const auto &words = reader.line("producer");
        reader.words(7);
        producer.model = model_of(words[1]);
        producer.position = {float_of(words[2], "position"), float_of(words[3], "position")};
        producer.processing_position = {float_of(words[4], "position"), float_of(words[5], "position")};
        producer.rectangular = number_of<int>(words[6], "rectangular") != 0;
        producer.id = reader.text("id");
    }
    blueprint.zones.resize(count_of(reader, "zones"));
    for (auto &zone : blueprint.zones) {
        const auto &words = reader.line("zone");
        reader.words(5);
        zone.position = {float_of(words[1], "position"), float_of(words[2], "position")};
        zone.dimension = {float_of(words[3], "dimension"), float_of(words[4], "dimension")};
        zone.id = reader.text("id");
    }
    return blueprint;
}

bool flag_of(std::string_view word) {
    if (word != "0" && word != "1")
        throw std::runtime_error("i4sim journal: invalid flag '" + std::string(word) + "'");
    return word == "1";
}

MotionSettings motion_of(const std::vector<std::string_view> &words) {
    if (words.size() != 20)
        throw std::runtime_error("i4sim journal: malformed motion line");
    MotionSettings motion;
    motion.profile = SteeringProfile(number_of<int>(words[1], "profile"));
    motion.path_planning = flag_of(words[2]);
    motion.heatmap = flag_of(words[3]);
    motion.route_recovery = flag_of(words[4]);
    motion.parking_traffic = flag_of(words[5]);
    motion.junction_traffic = flag_of(words[6]);
    motion.corridor_traffic = flag_of(words[7]);
    motion.predictive_passing = flag_of(words[8]);
    motion.speed = double_of(words[9], "speed");
    motion.acceleration_limit = double_of(words[10], "acceleration limit");
    motion.horizon = double_of(words[11], "horizon");
    motion.steps_per_second = number_of<unsigned>(words[12], "steps per second");
    motion.make_way = flag_of(words[13]);
    motion.departure_check = flag_of(words[14]);
    motion.right_of_way = flag_of(words[15]);
    motion.safety_stop = flag_of(words[16]);
    motion.geometry.exact_predicates = flag_of(words[17]);
    motion.geometry.guaranteed_avoidance = flag_of(words[18]);
    const auto mutation = number_of<int>(words[19], "guarantee mutation");
    if (mutation < 0 || mutation > int(kinetra::GuaranteeMutation::minimax_relaxation))
        throw std::runtime_error("i4sim journal: invalid guarantee mutation");
    motion.geometry.guarantee_mutation = kinetra::GuaranteeMutation(mutation);
    return motion;
}

Vec2 point_of(const std::vector<std::string_view> &words) {
    return {float_of(words[2], "point"), float_of(words[3], "point")};
}

} // namespace

void Simulation::journal(std::string line) {
    if (journal_ticks_ > 0) {
        journal_.push_back("ticks " + std::to_string(journal_ticks_));
        journal_ticks_ = 0;
    }
    journal_.push_back(std::move(line));
}

std::uint64_t Simulation::fingerprint() const {
    kinetra::Fingerprint hash;
    hash.add(int(state_));
    hash.add(ticks_);
    hash.add(workload_);
    hash.add(seed_);
    hash.add(time());
    for (const auto &mover : fleet_.movers) {
        hash.add(mover.body.position);
        hash.add(mover.body.velocity);
        hash.add(mover.destination);
        hash.add(int(mover.lifecycle));
        hash.add(int(mover.goal_source));
        hash.add(mover.operator_held);
        hash.add(mover.product.value_or(std::numeric_limits<std::uint64_t>::max()));
        hash.add(mover.distance);
    }
    for (const auto &product : production_.products()) {
        hash.add(product.id);
        hash.add(int(product.state));
        hash.add(product.step);
    }
    hash.add(production_.completed());
    return hash.value();
}

void Simulation::store(std::ostream &out) const {
    out << journal_heading << '\n' << "seed " << seed_ << '\n';
    write_blueprint(out, blueprint_);
    out << "journal\n";
    for (const auto &line : journal_)
        out << line << '\n';
    if (journal_ticks_ > 0)
        out << "ticks " << journal_ticks_ << '\n';
    out << "end\n";
}

Simulation Simulation::restored(std::istream &in) {
    Reader reader(in);
    {
        std::string heading;
        if (!std::getline(in, heading) || heading != journal_heading)
            throw std::runtime_error("Not an i4sim journal of version 1: '" + heading + "'");
    }
    reader.line("seed");
    const auto seed = number_of<std::uint32_t>(reader.words(2)[1], "seed");
    Simulation simulation(read_blueprint(reader), seed);
    reader.line("journal");
    reader.words(1);
    for (;;) {
        const auto &words = reader.line();
        const auto command = words[0];
        if (command == "end") {
            reader.words(1);
            break;
        }
        if (command == "ticks") {
            reader.words(2);
            const auto ticks = number_of<std::uint64_t>(words[1], "ticks");
            if (!simulation.running())
                throw std::runtime_error("i4sim journal: ticks while not running");
            for (std::uint64_t i = 0; i < ticks; ++i)
                simulation.tick();
        } else if (command == "motion")
            simulation.configure_motion(motion_of(words));
        else if (command == "system") {
            reader.words(3);
            simulation.switch_system(number_of<std::size_t>(words[1], "system"), flag_of(words[2]));
        } else if (command == "run" || command == "pause" || command == "step") {
            reader.words(1);
            if (command == "run")
                simulation.run();
            else if (command == "pause")
                simulation.pause();
            else
                simulation.single_step();
        } else if (command == "workload") {
            reader.words(2);
            simulation.set_workload(flag_of(words[1]));
        } else if (command == "ups") {
            reader.words(2);
            simulation.updates_per_second(number_of<unsigned>(words[1], "ups"));
        } else if (command == "product") {
            reader.words(2);
            const auto kind = number_of<int>(words[1], "product kind");
            if (kind < 0 || kind > int(ProductKind::personalized))
                throw std::runtime_error("i4sim journal: unknown product kind");
            simulation.add_product(ProductKind(kind));
        } else if (command == "toggle_mover" || command == "toggle_producer") {
            reader.words(2);
            const auto index = number_of<std::size_t>(words[1], "index");
            if (command == "toggle_mover")
                simulation.toggle_mover(index);
            else
                simulation.toggle_producer(index);
        } else if (command == "move_to" || command == "shuttle") {
            reader.words(4);
            const auto index = number_of<std::size_t>(words[1], "index");
            if (command == "move_to")
                simulation.move_to(index, point_of(words));
            else
                simulation.shuttle(index, point_of(words));
        } else
            throw std::runtime_error("i4sim journal: unknown command '" + std::string(command) + "'");
    }
    return simulation;
}

void store_snapshot(std::ostream &out, const Simulation &simulation) {
    kinetra::write_snapshot_header(
        out, {std::string(snapshot_kind), snapshot_version, simulation.ticks(), simulation.fingerprint()});
    simulation.store(out);
}

Simulation restored_snapshot(std::istream &in) {
    const auto header = kinetra::read_snapshot_header(in, snapshot_kind);
    if (header.version != snapshot_version)
        throw std::runtime_error("i4sim snapshot version " + std::to_string(header.version) +
                                 " is not supported, only " + std::to_string(snapshot_version));
    auto simulation = Simulation::restored(in);
    kinetra::check_restored(header, simulation);
    return simulation;
}

static_assert(kinetra::Snapshot<Simulation>);

} // namespace i4sim
