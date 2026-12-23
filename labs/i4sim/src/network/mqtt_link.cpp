#include "i4sim/network/mqtt_link.h"

#include "kinetra_lab/arguments.h"

#include <algorithm>
#include <stdexcept>
#include <thread>

namespace i4sim::network {
namespace {
using Clock = std::chrono::steady_clock;

constexpr std::string_view category = "i4sim.mqtt";
constexpr std::chrono::milliseconds goodbye_step{2};

kinetra::mqtt::ClientOptions client_options(const MqttSettings &settings) {
    const auto gone = gone_message(settings.name);
    kinetra::mqtt::ClientOptions options;
    options.host = settings.host;
    options.port = settings.port;
    options.client_id = "kinetra-i4sim-" + topic_part(settings.name);
    options.will = kinetra::mqtt::Will{.topic = gone.topic, .payload = gone.payload, .retain = gone.retain};
    return options;
}
}

MqttSettings mqtt_settings(std::string_view address, std::string_view name) {
    if (name.empty() || name.size() > longest_mqtt_name || !every_broker_takes(name))
        throw std::invalid_argument("--mqtt-name takes 1 to " + std::to_string(longest_mqtt_name) +
                                    " bytes of text without control characters");
    MqttSettings settings;
    settings.name = name;
    const auto colon = address.find(':');
    settings.host = address.substr(0, colon);
    const auto refused = "--mqtt takes an IPv4 address or localhost, with a port when it is not " +
                         std::to_string(default_mqtt_port) + ", such as 192.168.0.10:1884, not '" +
                         std::string(address) + "'";
    if (settings.host.empty())
        throw std::invalid_argument(refused);
    if (colon != std::string_view::npos)
        settings.port =
            kinetra_lab::number_argument<std::uint16_t>(address.substr(colon + 1), refused, std::uint16_t{1});
    return settings;
}

MqttLink::MqttLink(const MqttSettings &settings, kinetra::Log *log)
    : address_(settings.host + ':' + std::to_string(settings.port)), client_(client_options(settings)),
      publisher_(client_, settings.name), log_(log) {
}

void MqttLink::update(const Simulation *simulation) {
    const auto now = Clock::now();
    if (left_ || (polled_ && now - *polled_ < poll_every))
        return;
    polled_ = now;
    client_.poll(now);
    publisher_.update(simulation, now);
    report();
}

void MqttLink::update_until(Time due, const Simulation *simulation) {
    update(simulation);
    for (auto now = Clock::now(); now < due; now = Clock::now()) {
        std::this_thread::sleep_for(std::min<Clock::duration>(due - now, poll_every));
        update(simulation);
    }
}

bool MqttLink::leave(const Simulation *simulation) {
    if (left_)
        return client_.left_cleanly();
    left_ = true;
    const auto last = Clock::now() + longest_goodbye;
    client_.poll(Clock::now());
    if (simulation)
        publisher_.update(simulation, Clock::now());
    while (!publisher_.leave()) {
        if (!client_.connected() || Clock::now() >= last) {
            if (log_ && client_.connected())
                log_->warn(category, "left while the broker still holds parts of the floor",
                           {{"address", address_}});
            return false;
        }
        std::this_thread::sleep_for(goodbye_step);
        client_.poll(Clock::now());
    }
    client_.disconnect();
    while (client_.state() != kinetra::mqtt::ClientState::closed && Clock::now() < last) {
        client_.poll(Clock::now());
        std::this_thread::sleep_for(goodbye_step);
    }
    if (log_)
        log_->info(category, client_.left_cleanly() ? "left" : "left without an answer",
                   {{"address", address_}});
    return client_.left_cleanly();
}

void MqttLink::report() {
    if (!log_)
        return;
    if (client_.connections() != connections_) {
        connections_ = client_.connections();
        problem_.clear();
        refused_ = publisher_.refused();
        log_->info(category, "connected", {{"address", address_}});
    }
    if (publisher_.refused() != refused_ && problem_.empty()) {
        problem_ = "the broker reads too slowly: only the newest state is sent, later";
        log_->warn(category, problem_, {{"address", address_}});
    }
    refused_ = publisher_.refused();
    if (!client_.problem().empty() && client_.problem() != problem_) {
        problem_ = client_.problem();
        log_->warn(category, problem_, {{"address", address_}});
    }
}
}
