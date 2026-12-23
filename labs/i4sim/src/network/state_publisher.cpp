#include "i4sim/network/state_publisher.h"

#include <kinetra/network/mqtt_topic.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <iterator>
#include <ranges>

namespace i4sim::network {
namespace {
using Json = nlohmann::json;

constexpr std::string_view order_folder = "order/";
constexpr double seconds_per_hour = 3600;

const char *status_name(MoverStatus status) {
    switch (status) {
    case MoverStatus::held:
        return "held";
    case MoverStatus::corridor_retreat:
        return "corridor_retreat";
    case MoverStatus::passing_detour:
        return "passing_detour";
    case MoverStatus::unreachable:
        return "unreachable";
    case MoverStatus::allocated:
        return "allocated";
    case MoverStatus::available:
        return "available";
    }
    return "unknown";
}

const char *state_name(ProductState state) {
    switch (state) {
    case ProductState::waiting:
        return "waiting";
    case ProductState::transporting:
        return "transporting";
    case ProductState::queued:
        return "queued";
    case ProductState::processing:
        return "processing";
    case ProductState::completed:
        return "completed";
    }
    return "unknown";
}

double shortest(float value) {
    std::array<char, 32> text{};
    const auto written = std::to_chars(text.data(), text.data() + text.size(), value);
    double result{};
    std::from_chars(text.data(), written.ptr, result);
    return result;
}

std::string message(Json fields) {
    fields["v"] = message_version;
    return fields.dump(-1, ' ', false, Json::error_handler_t::replace);
}

std::string status_message(const Simulation *simulation) {
    Json fields{{"state", "online"}, {"floor", nullptr}, {"seed", nullptr}, {"steps_per_second", nullptr}};
    if (simulation) {
        fields["floor"] = simulation->blueprint().name;
        fields["seed"] = simulation->seed();
        fields["steps_per_second"] = simulation->motion_settings().steps_per_second;
    }
    return message(std::move(fields));
}

std::string mover_message(const Mover &mover) {
    return message({{"position", {shortest(mover.body.position.x), shortest(mover.body.position.y)}},
                    {"status", status_name(mover_status(mover))},
                    {"order", mover.product ? Json(*mover.product) : Json(nullptr)}});
}

std::string station_message(const Producer &station) {
    return message({{"queue", station.queue}, {"stopped", station.blocked}});
}

std::string order_message(const Product &order, const Simulation &simulation) {
    const auto &movers = simulation.fleet().movers;
    return message({{"state", state_name(order.state)},
                    {"step", order.step},
                    {"mover", order.mover ? Json(movers.at(*order.mover).definition.id) : Json(nullptr)}});
}

std::string totals_message(const Simulation &simulation) {
    const auto made = simulation.production().completed();
    const auto seconds = simulation.time();
    const auto per_hour =
        seconds > 0 ? static_cast<std::uint64_t>(double(made) * seconds_per_hour / seconds) : 0;
    return message({{"made", made},
                    {"per_hour", per_hour},
                    {"waiting", std::ranges::count(simulation.production().products(), ProductState::waiting,
                                                   &Product::state)}});
}

std::string order_topic(std::uint64_t id) {
    return std::string(order_folder) + std::to_string(id) + "/state";
}
}

std::size_t refused_character(std::string_view text) {
    const auto byte = [&](std::size_t at) {
        return at < text.size() ? static_cast<unsigned char>(text[at]) : 0U;
    };
    const auto first = byte(0), second = byte(1), third = byte(2), fourth = byte(3);
    if (first < 0x20 || first == 0x7f)
        return text.empty() ? 0 : 1;
    if (first == 0xc2 && second >= 0x80 && second <= 0x9f)
        return 2;
    if (first == 0xef && ((second == 0xb7 && third >= 0x90 && third <= 0xaf) ||
                          (second == 0xbf && (third == 0xbe || third == 0xbf))))
        return 3;
    if (first >= 0xf0 && (second & 0xfU) == 0xf && third == 0xbf && (fourth == 0xbe || fourth == 0xbf))
        return 4;
    return 0;
}

bool every_broker_takes(std::string_view text) {
    if (!kinetra::mqtt::text_valid(text))
        return false;
    for (std::size_t at = 0; at < text.size(); ++at)
        if (refused_character(text.substr(at)) > 0)
            return false;
    return true;
}

std::string topic_part(std::string_view name) {
    constexpr std::string_view digits = "0123456789ABCDEF", separators = "/+#%";
    std::string result;
    std::size_t escaped = 0;
    for (std::size_t at = 0; at < name.size(); ++at) {
        if (escaped == 0)
            escaped =
                separators.find(name[at]) != std::string_view::npos ? 1 : refused_character(name.substr(at));
        if (escaped == 0) {
            result += name[at];
            continue;
        }
        const auto byte = static_cast<unsigned char>(name[at]);
        result += '%';
        result += digits[byte >> 4U];
        result += digits[byte & 0xfU];
        --escaped;
    }
    return result;
}

std::string topic_root(std::string_view name) {
    return "kinetra/i4sim/" + topic_part(name) + '/';
}

kinetra::mqtt::Message gone_message(std::string_view name) {
    return {.topic = topic_root(name) + "status", .payload = message({{"state", "gone"}}), .retain = true};
}

StatePublisher::StatePublisher(kinetra::mqtt::Messenger &messenger, std::string_view name)
    : messenger_(messenger), root_(topic_root(name)), gone_(gone_message(name)) {
}

void StatePublisher::update(const Simulation *simulation, Time now) {
    follow_connection(now);
    ++round_;
    auto status = status_message(simulation);
    const auto shown = topics_.find(gone_.topic);
    const bool other_floor = shown == topics_.end() || shown->second.payload != status;
    show(Group::status, "status", std::move(status));
    if (simulation)
        show_orders(*simulation);
    end_missing(Group::order, simulation);
    if (other_floor || !units_at_ || now - *units_at_ >= states_every) {
        units_at_ = now;
        if (simulation)
            show_units(*simulation);
        end_missing(Group::unit, simulation);
    }
    if (other_floor || !totals_at_ || now - *totals_at_ >= totals_every) {
        totals_at_ = now;
        if (simulation)
            show(Group::totals, "totals", totals_message(*simulation));
        end_missing(Group::totals, simulation);
    }
    send_all(now);
}

void StatePublisher::follow_connection(Time now) {
    if (messenger_.connections() != connections_) {
        connections_ = messenger_.connections();
        for (auto &[name, topic] : topics_)
            topic.sent = false;
        for (auto &[at, name] : cleared_)
            topics_.try_emplace(std::move(name), Topic{.group = Group::order, .held = true, .ended = true});
        cleared_.clear();
    }
    while (messenger_.connected() && !cleared_.empty() && now - cleared_.front().first > endings_kept)
        cleared_.pop_front();
}

void StatePublisher::show(Group group, const std::string &path, std::string payload) {
    auto name = root_ + path;
    if (!kinetra::mqtt::topic_name_valid(name))
        return;
    auto &topic = topics_[std::move(name)];
    if (topic.ended || topic.payload != payload)
        topic.sent = false;
    topic.group = group;
    topic.payload = std::move(payload);
    topic.round = round_;
    topic.ended = false;
}

void StatePublisher::show_units(const Simulation &simulation) {
    for (const auto &mover : simulation.fleet().movers)
        show(Group::unit, "mover/" + topic_part(mover.definition.id) + "/state", mover_message(mover));
    for (const auto &station : simulation.production().producers())
        show(Group::unit, "station/" + topic_part(station.definition.id) + "/state",
             station_message(station));
}

void StatePublisher::show_orders(const Simulation &simulation) {
    for (const auto &order : simulation.production().products())
        show(Group::order, order_topic(order.id), order_message(order, simulation));
}

void StatePublisher::end_missing(Group group, const Simulation *simulation) {
    std::map<std::string, const Product *, std::less<>> missing;
    for (auto &[name, topic] : topics_)
        if (topic.group == group && !topic.ended && topic.round != round_) {
            topic.ended = true;
            topic.payload.clear();
            if (group == Group::order)
                missing.emplace(name, nullptr);
        }
    if (!simulation || missing.empty())
        return;
    for (const auto &order : simulation->production().completed_products() | std::views::reverse) {
        if (const auto found = missing.find(root_ + order_topic(order.id)); found != missing.end()) {
            topics_.at(found->first).payload = order_message(order, *simulation);
            missing.erase(found);
        }
        if (missing.empty())
            break;
    }
}

void StatePublisher::send_all(Time now) {
    if (!messenger_.connected()) {
        std::erase_if(topics_, [](const auto &entry) { return entry.second.ended && !entry.second.held; });
        return;
    }
    if (!send(topics_.find(gone_.topic), now))
        return;
    auto at = topics_.lower_bound(next_);
    for (auto left = topics_.size(); left > 0; --left) {
        if (at == topics_.end())
            at = topics_.begin();
        const auto following = std::next(at);
        if (!send(at, now)) {
            next_ = at->first;
            return;
        }
        at = following;
    }
}

bool StatePublisher::send(Topics::iterator at, Time now) {
    auto &[name, topic] = *at;
    if (!topic.ended) {
        if (!topic.sent)
            topic.sent = publish(name, topic.payload, true);
        topic.held = topic.held || topic.sent;
        return topic.sent;
    }
    if (!topic.payload.empty()) {
        if (!publish(name, topic.payload, false))
            return false;
        topic.payload.clear();
    }
    if (topic.held) {
        if (!publish(name, {}, true))
            return false;
        cleared_.emplace_back(now, name);
    }
    topics_.erase(at);
    return true;
}

bool StatePublisher::publish(const std::string &topic, std::string_view payload, bool retain) {
    const bool taken =
        messenger_.publish({.topic = topic, .payload = std::string(payload), .retain = retain});
    if (!taken && messenger_.connected())
        ++refused_;
    return taken;
}

bool StatePublisher::leave() {
    if (!messenger_.connected() || (!gone_sent_ && !publish(gone_.topic, gone_.payload, true)))
        return false;
    gone_sent_ = true;
    while (!topics_.empty()) {
        const auto at = topics_.begin();
        if (at->second.held && at->second.group != Group::status && !publish(at->first, {}, true))
            return false;
        topics_.erase(at);
    }
    cleared_.clear();
    return true;
}
}
