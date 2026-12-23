#pragma once
#include "i4sim/simulation/simulation.h"

#include <kinetra/network/mqtt_messenger.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace i4sim::network {
inline constexpr int message_version = 1;

bool every_broker_takes(std::string_view text);
std::string topic_part(std::string_view name);
std::string topic_root(std::string_view name);
kinetra::mqtt::Message gone_message(std::string_view name);

class StatePublisher {
  public:
    using Time = kinetra::mqtt::Messenger::Time;
    static constexpr std::chrono::milliseconds states_every{500}, totals_every{1000};
    static constexpr std::chrono::seconds endings_kept{60};

    StatePublisher(kinetra::mqtt::Messenger &messenger, std::string_view name);

    void update(const Simulation *simulation, Time now);
    bool leave();
    std::size_t refused() const { return refused_; }

  private:
    enum class Group : std::uint8_t { status, totals, unit, order };
    struct Topic {
        Group group{};
        std::string payload{};
        std::uint64_t round{};
        bool sent{}, held{}, ended{};
    };
    using Topics = std::map<std::string, Topic, std::less<>>;

    void follow_connection(Time now);
    void show(Group group, const std::string &path, std::string payload);
    void show_units(const Simulation &simulation);
    void show_orders(const Simulation &simulation);
    void end_missing(Group group, const Simulation *simulation);
    void send_all(Time now);
    bool send(Topics::iterator at, Time now);
    bool publish(const std::string &topic, std::string_view payload, bool retain);

    kinetra::mqtt::Messenger &messenger_;
    std::string root_;
    kinetra::mqtt::Message gone_;
    Topics topics_;
    std::deque<std::pair<Time, std::string>> cleared_;
    std::string next_;
    std::optional<Time> units_at_, totals_at_;
    std::uint64_t round_{};
    std::size_t connections_{}, refused_{};
    bool gone_sent_{};
};
}
