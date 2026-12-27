#include "i4sim/blueprint/floor_problems.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/cut_off_floor.h"
#include "i4sim/testing/motion_run.h"
#include "i4sim/testing/showcase.h"
#include "i4sim/testing/walled_floor.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {
constexpr std::uint64_t default_ticks = 1000000;
constexpr std::uint64_t default_walled_ticks = 200;
constexpr std::uint64_t most_ticks = 100000000;

struct FloorSize {
    int movers{}, stations{};
};
FloorSize parse_floor_size(const std::string &option, const std::string &value) {
    FloorSize size;
    const auto *end = value.data() + value.size();
    const auto movers = std::from_chars(value.data(), end, size.movers);
    if (movers.ec == std::errc{} && movers.ptr != end && *movers.ptr == 'x') {
        const auto stations = std::from_chars(movers.ptr + 1, end, size.stations);
        const int most = int(i4sim::most_units);
        if (stations.ec == std::errc{} && stations.ptr == end && size.movers >= 1 && size.movers <= most &&
            size.stations >= 1 && size.stations <= most)
            return size;
    }
    throw std::invalid_argument(option + " takes <movers>x<stations>, each in 1.." +
                                std::to_string(i4sim::most_units) + ", not " + value);
}

template <class Work> double milliseconds(Work work) {
    const auto started = std::chrono::steady_clock::now();
    work();
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
}

void print_part(std::string_view part, double ms) {
    std::cout << part << ',' << ms << '\n' << std::flush;
}

void time_walled(FloorSize size, std::uint32_t seed, const i4sim::MotionSettings &settings,
                 std::uint64_t ticks) {
    const auto floor = i4sim::test::walled_floor(size.movers, size.stations);
    std::cout << "part,elapsed_ms\n";
    print_part("floor_problems", milliseconds([&] { i4sim::floor_problems(floor); }));
    std::optional<i4sim::Simulation> simulation;
    print_part("constructor", milliseconds([&] { simulation.emplace(floor, seed); }));
    simulation->configure_motion(settings);
    simulation->run();
    double total = 0, slowest = 0;
    for (std::uint64_t tick = 0; tick < ticks && simulation->running(); ++tick) {
        const double elapsed = milliseconds([&] { simulation->tick(); });
        if (tick == 0)
            print_part("first_tick", elapsed);
        total += elapsed;
        slowest = std::max(slowest, elapsed);
    }
    print_part("all_" + std::to_string(simulation->ticks()) + "_ticks", total);
    print_part("slowest_tick", slowest);
}

void time_cut_off(FloorSize size, std::uint32_t seed, const i4sim::MotionSettings &settings) {
    constexpr int ticks_after = 3;
    i4sim::Simulation run(i4sim::test::cut_off_floor(size.movers, size.stations, false), seed);
    run.set_workload(false);
    run.run();
    for (int order = 0; order < size.movers; ++order)
        run.add_product(order % 2 ? i4sim::ProductKind::trimmer : i4sim::ProductKind::personalized);
    run.tick();
    run.configure_motion(settings);
    const auto wanted = i4sim::test::cut_off_floor(size.movers, size.stations, true);
    std::cout << std::ranges::count_if(run.fleet().movers,
                                       [](const i4sim::Mover &mover) { return mover.product.has_value(); })
              << " of " << size.movers << " movers carry an order\npart,elapsed_ms\n";
    std::optional<i4sim::Simulation> changed;
    print_part("change", milliseconds([&] { changed.emplace(i4sim::changed_floor(run, wanted)); }));
    for (int tick = 1; tick <= ticks_after; ++tick)
        print_part("tick_" + std::to_string(tick), milliseconds([&] { changed->tick(); }));
}
}

int main(int argc, char **argv) {
    try {
        using namespace i4sim;
        bool recovery = false, parking_traffic = false, junction_traffic = false, corridor_traffic = false;
        bool predictive_passing = false, make_way = false, departure_check = false, right_of_way = false;
        bool safety_stop = true;
        auto profile = SteeringProfile::improved;
        bool path_planning = true, heatmap = true;
        std::optional<std::uint64_t> chosen_ticks;
        std::optional<FloorSize> walled, cut_off;
        std::optional<std::filesystem::path> event_directory;
        std::vector<std::uint32_t> seeds;
        std::vector<std::filesystem::path> blueprints;
        for (int i = 1; i < argc; ++i) {
            const std::string option = argv[i];
            if (option == "--predictive-passing") {
                predictive_passing = true;
                continue;
            }
            if (option == "--no-predictive-passing") {
                predictive_passing = false;
                continue;
            }
            if (option == "--corridor-traffic") {
                corridor_traffic = true;
                continue;
            }
            if (option == "--junction-traffic") {
                junction_traffic = true;
                continue;
            }
            if (option == "--parking-traffic") {
                parking_traffic = true;
                continue;
            }
            if (option == "--make-way") {
                make_way = true;
                continue;
            }
            if (option == "--departure-check") {
                departure_check = true;
                continue;
            }
            if (option == "--right-of-way") {
                right_of_way = true;
                continue;
            }
            if (option == "--no-safety-stop") {
                safety_stop = false;
                continue;
            }
            if (option == "--recovery") {
                recovery = true;
                continue;
            }
            if (i + 1 >= argc)
                throw std::invalid_argument("Missing benchmark argument for " + option);
            const std::string value = argv[++i];
            if (option == "--profile") {
                if (value == "improved")
                    profile = SteeringProfile::improved;
                else if (value == "original")
                    profile = SteeringProfile::original;
                else if (value == "rvo")
                    profile = SteeringProfile::experimental_rvo;
                else if (value == "reciprocal")
                    profile = SteeringProfile::reciprocal;
                else
                    throw std::invalid_argument("Unknown steering profile: " + value);
            } else if (option == "--planner") {
                if (value == "heat")
                    path_planning = heatmap = true;
                else if (value == "astar")
                    path_planning = true, heatmap = false;
                else if (value == "off")
                    path_planning = false, heatmap = true;
                else
                    throw std::invalid_argument("Unknown planner: " + value);
            } else if (option == "--events") {
                event_directory = value;
            } else if (option == "--blueprint") {
                blueprints.emplace_back(value);
            } else if (option == "--seed") {
                std::uint32_t seed{};
                const auto *end = value.data() + value.size();
                const auto parsed = std::from_chars(value.data(), end, seed);
                if (parsed.ec != std::errc{} || parsed.ptr != end)
                    throw std::invalid_argument("Invalid unsigned 32-bit seed: " + value);
                seeds.push_back(seed);
            } else if (option == "--walled") {
                walled = parse_floor_size(option, value);
            } else if (option == "--cut-off") {
                cut_off = parse_floor_size(option, value);
            } else if (option == "--ticks") {
                std::uint64_t ticks{};
                const auto *end = value.data() + value.size();
                const auto parsed = std::from_chars(value.data(), end, ticks);
                if (parsed.ec != std::errc{} || parsed.ptr != end || ticks == 0 || ticks > most_ticks)
                    throw std::invalid_argument("Ticks must be in 1.." + std::to_string(most_ticks));
                chosen_ticks = ticks;
            } else {
                throw std::invalid_argument("Usage: kinetra_i4sim_motion_benchmark [--recovery] "
                                            "[--parking-traffic] [--junction-traffic] [--corridor-traffic] "
                                            "[--predictive-passing|--no-predictive-passing] [--make-way] "
                                            "[--departure-check] [--right-of-way] [--no-safety-stop] "
                                            "[--profile improved|original|rvo|reciprocal] "
                                            "[--planner heat|astar|off] [--ticks N] "
                                            "[--events DIRECTORY] [--blueprint FILE ...] [--seed N ...] "
                                            "[--walled MOVERSxSTATIONS] [--cut-off MOVERSxSTATIONS]");
            }
        }
        MotionSettings settings;
        settings.predictive_passing = predictive_passing;
        settings.make_way = make_way;
        settings.departure_check = departure_check;
        settings.right_of_way = right_of_way;
        settings.route_recovery = recovery;
        settings.parking_traffic = parking_traffic;
        settings.junction_traffic = junction_traffic;
        settings.corridor_traffic = corridor_traffic;
        settings.profile = profile;
        settings.safety_stop = safety_stop;
        settings.path_planning = path_planning;
        settings.heatmap = heatmap;
        if (cut_off) {
            if (walled || !blueprints.empty() || event_directory || seeds.size() > 1 || chosen_ticks)
                throw std::invalid_argument("--cut-off times one change of one floor: no --walled, no "
                                            "--blueprint, no --events, no --ticks and one --seed at most");
            time_cut_off(*cut_off, seeds.empty() ? 42u : seeds.front(), settings);
            return 0;
        }
        if (walled) {
            if (!blueprints.empty() || event_directory || seeds.size() > 1)
                throw std::invalid_argument(
                    "--walled times one floor: no --blueprint, no --events and one --seed at most");
            time_walled(*walled, seeds.empty() ? 42u : seeds.front(), settings,
                        chosen_ticks.value_or(default_walled_ticks));
            return 0;
        }
        const std::uint64_t ticks = chosen_ticks.value_or(default_ticks);
        const bool numbered_logs = blueprints.size() > 1;
        if (blueprints.empty())
            blueprints = {test::fixture_blueprint("test-environment"),
                          default_blueprint_directory() / "3840x2400.json",
                          default_blueprint_directory() / "8640x4800.json"};
        if (seeds.empty())
            seeds = {42u, 915839214u};
        if (event_directory) {
            if (std::set<std::uint32_t>(seeds.begin(), seeds.end()).size() != seeds.size())
                throw std::invalid_argument("Duplicate seed for event logs");
            std::filesystem::create_directories(*event_directory);
        }
        std::cout
            << "blueprint,seed,completed,contacts,contact_ticks,acceleration_change,waiting_mover_s,"
               "stuck_movers,stuck_at_end,passing_plans,passing_cancelled,passing_contacts,contact_episodes,"
               "safety_stops,safety_stop_ticks,ticks,elapsed_ms,ticks_per_second\n";
        for (std::size_t index = 0; index < blueprints.size(); ++index) {
            const auto &file = blueprints[index];
            const auto name = file.stem().string();
            const auto log_stem = numbered_logs ? std::to_string(index + 1) + '-' + name : name;
            for (auto seed : seeds) {
                const auto run =
                    test::run_motion(load_blueprint(file), seed, settings,
                                     {.ticks = ticks, .keep_events = event_directory.has_value()});
                const std::chrono::duration<double> seconds(run.seconds);
                const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(seconds).count();
                if (event_directory)
                    test::write_events(*event_directory / (log_stem + '-' + std::to_string(seed) + ".csv"),
                                       run.events);
                test::write_csv_field(std::cout, name);
                std::cout << ',' << seed << ',' << run.completed << ',' << run.contacts << ','
                          << run.contact_ticks << ',' << run.acceleration_change << ',' << run.waiting_seconds
                          << ',' << run.stuck_movers << ',' << run.stuck_at_end << ',' << run.passing_plans
                          << ',' << run.passing_cancelled << ',' << run.passing_contacts << ','
                          << run.contact_episodes << ',' << run.safety_stops << ',' << run.safety_stop_ticks
                          << ',' << run.ticks << ',' << elapsed << ',' << test::ticks_per_second(run) << '\n'
                          << std::flush;
            }
        }
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
