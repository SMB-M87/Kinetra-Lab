#pragma once
#include "i4sim/network/state_publisher.h"

#include <kinetra/network/mqtt_client.h>
#include <kinetra/simulation/log.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace i4sim::network {
inline constexpr std::string_view default_mqtt_name = "main";
inline constexpr std::uint16_t default_mqtt_port = 1883;
inline constexpr std::size_t longest_mqtt_name = 64;

struct MqttSettings {
    std::string host;
    std::uint16_t port{default_mqtt_port};
    std::string name{default_mqtt_name};
};

MqttSettings mqtt_settings(std::string_view address, std::string_view name = default_mqtt_name);

class MqttLink {
  public:
    using Time = StatePublisher::Time;
    static constexpr std::chrono::milliseconds poll_every{10}, longest_goodbye{1000};

    explicit MqttLink(const MqttSettings &settings, kinetra::Log *log = nullptr);
    MqttLink(const MqttLink &) = delete;
    MqttLink &operator=(const MqttLink &) = delete;

    void update(const Simulation *simulation);
    void update_until(Time due, const Simulation *simulation);
    bool leave(const Simulation *simulation = nullptr);

    const kinetra::mqtt::Client &client() const { return client_; }

  private:
    void report();

    std::string address_;
    kinetra::mqtt::Client client_;
    StatePublisher publisher_;
    kinetra::Log *log_;
    std::optional<Time> polled_;
    std::string problem_;
    std::size_t connections_{}, refused_{};
    bool left_{};
};
}
