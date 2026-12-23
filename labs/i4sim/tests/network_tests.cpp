#include "i4sim/network/mqtt_link.h"
#include "i4sim/network/state_publisher.h"

#include <kinetra/control/socket.h>
#include <kinetra/network/mqtt_memory.h>
#include <kinetra/network/mqtt_topic.h>
#include <kinetra/simulation/log.h>

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace std::chrono_literals;
using i4sim::Simulation;
using i4sim::network::StatePublisher;
using kinetra::mqtt::MemoryBus;
using kinetra::mqtt::MemoryMessenger;
using kinetra::mqtt::Message;
using kinetra::mqtt::Messenger;
using Json = nlohmann::json;
using Time = Messenger::Time;

constexpr auto tick_time = 5ms;
constexpr std::uint64_t ticks_to_first_products = 9000;
const std::string root = "kinetra/i4sim/hall/";

Simulation floor_of(std::string_view name, std::uint32_t seed = 42) {
    Simulation simulation(
        i4sim::load_blueprint(std::filesystem::path(KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR) / name), seed);
    simulation.run();
    return simulation;
}

Simulation small_floor() {
    return floor_of("1680x960+.json");
}

std::set<std::string> fields_of(const Json &message) {
    std::set<std::string> result;
    for (const auto &[name, value] : message.items())
        result.insert(name);
    return result;
}

std::string kind_of(std::string_view topic) {
    REQUIRE(topic.starts_with(root));
    const auto path = topic.substr(root.size());
    return std::string(path.substr(0, path.find('/')));
}

struct Hall {
    MemoryBus bus;
    MemoryMessenger viewer{bus};
    MemoryMessenger plant{bus, i4sim::network::gone_message("hall")};
    StatePublisher publisher{plant, "hall"};
    Time now{};

    Hall() { viewer.subscribe("#"); }

    std::vector<Message> show(const Simulation *simulation, std::chrono::milliseconds later = 0ms) {
        now += later;
        publisher.update(simulation, now);
        return viewer.poll(now);
    }
    std::vector<Message> run(Simulation &simulation, std::uint64_t ticks) {
        std::vector<Message> seen;
        for (std::uint64_t i = 0; i < ticks; ++i) {
            simulation.tick();
            for (auto &message : show(&simulation, tick_time))
                seen.push_back(std::move(message));
        }
        return seen;
    }
    std::vector<std::string> retained() {
        MemoryMessenger late(bus);
        late.subscribe("#");
        std::vector<std::string> topics;
        for (const auto &message : late.poll(now))
            topics.push_back(message.topic);
        return topics;
    }
};

std::size_t units_of(const Simulation &simulation) {
    return simulation.fleet().movers.size() + simulation.production().producers().size();
}

class NarrowMessenger final : public Messenger {
  public:
    std::vector<Message> poll(Time) override { return {}; }
    bool connected() const override { return true; }
    std::size_t connections() const override { return 1; }
    bool publish(const Message &message) override {
        if (room == 0)
            return false;
        --room;
        taken.push_back(message);
        return true;
    }
    void subscribe(std::string_view) override {}
    void unsubscribe(std::string_view) override {}

    std::size_t room{};
    std::vector<Message> taken{};
};
}

TEST_CASE("every i4sim message is JSON with version 1 and the fields of its topic") {
    Hall hall;
    auto simulation = small_floor();
    const auto seen = hall.run(simulation, ticks_to_first_products);
    REQUIRE(simulation.production().completed() > 0);

    const std::map<std::string, std::set<std::string>> fields{
        {"status", {"v", "state", "floor", "seed", "steps_per_second"}},
        {"mover", {"v", "position", "status", "order"}},
        {"station", {"v", "queue", "stopped"}},
        {"order", {"v", "state", "step", "mover"}},
        {"totals", {"v", "made", "per_hour", "waiting"}}};
    std::map<std::string, std::size_t> count;
    for (const auto &message : seen) {
        const auto kind = kind_of(message.topic);
        ++count[kind];
        if (message.payload.empty()) {
            CHECK(kind == "order");
            continue;
        }
        const auto json = Json::parse(message.payload);
        CHECK(fields_of(json) == fields.at(kind));
        CHECK(json["v"] == 1);
    }
    CHECK(count.size() == fields.size());
    CHECK(count["status"] == 1);

    const auto json_at = [&](const std::string &path) {
        return Json::parse(*hall.bus.retained(root + path));
    };
    hall.show(&simulation, 1000ms);
    const auto status = json_at("status");
    CHECK(status["state"] == "online");
    CHECK(status["floor"] == simulation.blueprint().name);
    CHECK(status["seed"] == 42);
    CHECK(status["steps_per_second"] == 200);
    for (const auto &mover : simulation.fleet().movers) {
        const auto json = json_at("mover/" + mover.definition.id + "/state");
        CHECK(json["position"][0].get<float>() == mover.body.position.x);
        CHECK(json["position"][1].get<float>() == mover.body.position.y);
        CHECK(json["order"] == (mover.product ? Json(*mover.product) : Json(nullptr)));
    }
    for (const auto &station : simulation.production().producers()) {
        const auto json = json_at("station/" + station.definition.id + "/state");
        CHECK(json["queue"].get<std::vector<std::uint64_t>>() == station.queue);
        CHECK(json["stopped"] == station.blocked);
    }
    for (const auto &order : simulation.production().products()) {
        const auto json = json_at("order/" + std::to_string(order.id) + "/state");
        CHECK(json["step"] == order.step);
        CHECK(json["mover"] ==
              (order.mover ? Json(simulation.fleet().movers.at(*order.mover).definition.id) : Json(nullptr)));
    }
    const auto totals = json_at("totals");
    CHECK(totals["made"] == simulation.production().completed());
    CHECK(totals["per_hour"].get<double>() * simulation.time() / 3600 <=
          double(simulation.production().completed()));
}

TEST_CASE("a run that is published keeps its fingerprint at every tick") {
    Hall hall;
    auto shown = small_floor();
    auto alone = small_floor();
    for (int tick = 0; tick < 2000; ++tick) {
        shown.tick();
        alone.tick();
        hall.show(&shown, tick_time);
        REQUIRE(shown.fingerprint() == alone.fingerprint());
    }
}

TEST_CASE("i4sim publishes changes only, a mover at most twice and the totals once per second") {
    Hall hall;
    auto simulation = small_floor();
    CHECK(hall.show(&simulation).size() ==
          units_of(simulation) + simulation.production().products().size() + 2);
    CHECK(hall.show(&simulation).empty());
    CHECK(hall.show(&simulation, 5000ms).empty());

    std::map<std::string, Time> last;
    std::map<std::string, std::size_t> again;
    const std::map<std::string, std::chrono::milliseconds> pause{
        {"mover", 500ms}, {"station", 500ms}, {"totals", 1000ms}};
    for (int tick = 0; tick < 3000; ++tick) {
        simulation.tick();
        for (const auto &message : hall.show(&simulation, tick_time)) {
            const auto kind = kind_of(message.topic);
            const auto before = last.find(message.topic);
            if (before != last.end() && pause.contains(kind)) {
                CHECK(hall.now - before->second >= pause.at(kind));
                ++again[kind];
            }
            last[message.topic] = hall.now;
        }
    }
    CHECK(again["mover"] > 0);
    CHECK(again["station"] > 0);
    CHECK(again["totals"] > 0);
}

TEST_CASE("a completed order is told once and then leaves the broker") {
    Hall hall;
    auto simulation = small_floor();
    const auto seen = hall.run(simulation, ticks_to_first_products);
    const auto &completed = simulation.production().completed_products();
    REQUIRE_FALSE(completed.empty());
    for (const auto &order : completed) {
        const auto topic = root + "order/" + std::to_string(order.id) + "/state";
        std::vector<std::string> payloads;
        for (const auto &message : seen)
            if (message.topic == topic)
                payloads.push_back(message.payload);
        REQUIRE(payloads.size() >= 2);
        CHECK(payloads.back().empty());
        const auto last = Json::parse(payloads[payloads.size() - 2]);
        CHECK(last["state"] == "completed");
        CHECK(last["step"] == order.step);
        CHECK(std::ranges::count_if(payloads, [](const std::string &payload) {
                  return payload.find("completed") != std::string::npos;
              }) == 1);
        CHECK_FALSE(hall.bus.retained(topic));
    }
}

TEST_CASE("after a reconnect i4sim sends all its state again and clears what ended meanwhile") {
    Hall hall;
    auto simulation = small_floor();
    hall.run(simulation, 100);
    hall.plant.drop();
    CHECK(Json::parse(*hall.bus.retained(root + "status")) == Json{{"state", "gone"}, {"v", 1}});
    CHECK(hall.viewer.poll(hall.now).size() == 1);
    CHECK(hall.run(simulation, ticks_to_first_products).empty());
    REQUIRE(simulation.production().completed() > 0);

    hall.plant.restore();
    hall.show(&simulation);
    std::vector<std::string> expected{root + "status", root + "totals"};
    for (const auto &mover : simulation.fleet().movers)
        expected.push_back(root + "mover/" + mover.definition.id + "/state");
    for (const auto &station : simulation.production().producers())
        expected.push_back(root + "station/" + station.definition.id + "/state");
    for (const auto &order : simulation.production().products())
        expected.push_back(root + "order/" + std::to_string(order.id) + "/state");
    std::ranges::sort(expected);
    CHECK(hall.retained() == expected);
    CHECK(Json::parse(*hall.bus.retained(root + "status"))["state"] == "online");
}

TEST_CASE("a clearing that was lost with its connection is sent again, for a minute") {
    Hall hall;
    const auto simulation = small_floor();
    const auto topic = root + "mover/" + simulation.fleet().movers.front().definition.id + "/state";
    const auto lose_the_clearing = [&](std::chrono::milliseconds later) {
        hall.show(&simulation, 1000ms);
        hall.show(nullptr, 1000ms);
        REQUIRE_FALSE(hall.bus.retained(topic));
        hall.viewer.publish({topic, "stale", true});
        hall.show(nullptr, later);
        hall.plant.drop();
        hall.show(nullptr, 1000ms);
        hall.plant.restore();
        hall.show(nullptr, 1000ms);
    };
    lose_the_clearing(20s);
    CHECK_FALSE(hall.bus.retained(topic));
    lose_the_clearing(61s);
    CHECK(hall.bus.retained(topic) == std::optional<std::string>("stale"));
}

TEST_CASE("without a floor i4sim shows only its status, and another floor replaces the first at once") {
    Hall hall;
    const auto first = small_floor();
    const auto second = floor_of("showcase/corridor-passing.json");
    hall.show(&first);
    hall.show(nullptr, tick_time);
    CHECK(hall.retained() == std::vector{root + "status"});
    CHECK(Json::parse(*hall.bus.retained(root + "status")) == Json{{"v", 1},
                                                                   {"state", "online"},
                                                                   {"floor", nullptr},
                                                                   {"seed", nullptr},
                                                                   {"steps_per_second", nullptr}});

    hall.show(&first, tick_time);
    hall.show(&second, tick_time);
    CHECK(hall.retained().size() == units_of(second) + second.production().products().size() + 2);
    CHECK(Json::parse(*hall.bus.retained(root + "status"))["floor"] == second.blueprint().name);
}

TEST_CASE("a broker that takes little gets the status first and then the newest state of each topic") {
    NarrowMessenger narrow;
    StatePublisher publisher(narrow, "hall");
    auto simulation = small_floor();
    Time now{};
    publisher.update(&simulation, now);
    CHECK(narrow.taken.empty());
    CHECK(publisher.refused() == 1);

    std::set<std::string> topics;
    std::size_t updates = 0;
    const auto everything = units_of(simulation) + 2;
    for (; topics.size() < everything && updates < 200; ++updates) {
        narrow.room = 2;
        now += 500ms;
        for (int tick = 0; tick < 100; ++tick)
            simulation.tick();
        const auto first = narrow.taken.size();
        publisher.update(&simulation, now);
        CHECK(narrow.taken.size() - first <= 2);
        for (auto at = first; at < narrow.taken.size(); ++at)
            if (kind_of(narrow.taken[at].topic) != "order")
                topics.insert(narrow.taken[at].topic);
    }
    CHECK(narrow.taken.front().topic == root + "status");
    CHECK(topics.size() == everything);

    narrow.room = 1000;
    publisher.update(&simulation, now);
    std::map<std::string, std::string> last;
    for (const auto &message : narrow.taken)
        last[message.topic] = message.payload;
    for (const auto &mover : simulation.fleet().movers) {
        const auto json = Json::parse(last.at(root + "mover/" + mover.definition.id + "/state"));
        CHECK(json["position"][0].get<float>() == mover.body.position.x);
    }
    const auto taken = narrow.taken.size();
    publisher.update(&simulation, now);
    CHECK(narrow.taken.size() == taken);
}

TEST_CASE("leaving says gone first and clears the rest, and without room for gone it leaves that to the last "
          "will") {
    Hall hall;
    const auto simulation = small_floor();
    hall.show(&simulation);
    CHECK(hall.publisher.leave());
    const auto seen = hall.viewer.poll(hall.now);
    REQUIRE_FALSE(seen.empty());
    CHECK(seen.front() == Message{root + "status", R"({"state":"gone","v":1})", false});
    CHECK(hall.retained() == std::vector{root + "status"});

    hall.plant.drop();
    CHECK_FALSE(hall.publisher.leave());

    NarrowMessenger full;
    StatePublisher blocked(full, "hall");
    CHECK_FALSE(blocked.leave());
}

TEST_CASE("names keep their own topic level, whatever characters they hold") {
    using i4sim::network::topic_part;
    CHECK(topic_part("Kuka_1") == "Kuka_1");
    CHECK(topic_part("a/b+c#d%e") == "a%2Fb%2Bc%23d%25e");
    CHECK(topic_part("a%2Fb") != topic_part("a/b"));
    CHECK(topic_part(std::string_view("\0\n\x7f", 3)) == "%00%0A%7F");
    CHECK(topic_part("Étage") == "Étage");
    CHECK(i4sim::network::topic_root("hall/1") == "kinetra/i4sim/hall%2F1/");

    auto blueprint = i4sim::load_blueprint(std::filesystem::path(KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR) /
                                           "showcase/corridor-passing.json");
    blueprint.name = "broken \xff name";
    blueprint.movers[0].id = "left/#1";
    blueprint.movers[1].id = std::string(kinetra::mqtt::max_string_bytes, 'x');
    const Simulation simulation(blueprint);
    Hall hall;
    for (const auto &message : hall.show(&simulation))
        CHECK(Json::accept(message.payload));
    CHECK(hall.bus.retained(root + "mover/left%2F%231/state"));
    CHECK(hall.retained().size() == units_of(simulation) + 1);
}

TEST_CASE("the address of a broker is an IPv4 address or localhost, with an optional port") {
    using i4sim::network::mqtt_settings;
    CHECK(mqtt_settings("localhost").host == "localhost");
    CHECK(mqtt_settings("localhost").port == 1883);
    CHECK(mqtt_settings("localhost").name == "main");
    const auto settings = mqtt_settings("192.168.0.10:1884", "hall/1");
    CHECK(settings.host == "192.168.0.10");
    CHECK(settings.port == 1884);
    CHECK(settings.name == "hall/1");
    for (const auto *address :
         {"", ":1883", "localhost:", "localhost:0", "localhost:65536", "localhost:12x", "::1"})
        CHECK_THROWS_AS(mqtt_settings(address), std::invalid_argument);
    CHECK_THROWS_AS(i4sim::network::MqttLink{mqtt_settings("factory.example")}, std::invalid_argument);
    for (const auto &name : {std::string{}, std::string(65, 'a'), std::string("a\nb"), std::string("\xff")})
        CHECK_THROWS_AS(mqtt_settings("localhost", name), std::invalid_argument);
    CHECK_NOTHROW(i4sim::network::MqttLink{mqtt_settings("127.0.0.1", std::string(64, 'a'))});
}

TEST_CASE("a broker that takes the connection and stays silent holds up neither the run nor the exit") {
    const kinetra::ControlSocket silent(0);
    kinetra::Log log(kinetra::LogLevel::info);
    const auto &records = log.add_sink<kinetra::RingLogSink>(16);
    i4sim::network::MqttLink link(i4sim::network::mqtt_settings("127.0.0.1:" + std::to_string(silent.port())),
                                  &log);
    auto shown = small_floor();
    auto alone = small_floor();
    const auto started = std::chrono::steady_clock::now();
    for (int tick = 0; tick < 1000; ++tick) {
        shown.tick();
        alone.tick();
        link.update(&shown);
    }
    link.update_until(std::chrono::steady_clock::now() + 50ms, &shown);
    CHECK_FALSE(link.leave(&shown));
    CHECK(std::chrono::steady_clock::now() - started < 4s);
    CHECK(shown.fingerprint() == alone.fingerprint());
    CHECK_FALSE(link.client().connected());
    CHECK(records.records().empty());
}
