#pragma once

#include "evo/world.h"

#include <kinetra/simulation/log.h>

#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace evo {

inline constexpr double observation_seconds = 60;
inline constexpr float territory_cell = 8;
inline constexpr int observatory_format = 1;

class ObservationSink {
  public:
    ObservationSink() = default;
    ObservationSink(const ObservationSink &) = delete;
    ObservationSink &operator=(const ObservationSink &) = delete;
    virtual ~ObservationSink() = default;

    virtual void open(std::string_view file) = 0;
    virtual void line(std::string_view file, std::string_view text) = 0;
    virtual void flush() = 0;
    virtual void close() = 0;
};

class WorldWatcher {
  public:
    WorldWatcher() = default;
    WorldWatcher(const WorldWatcher &) = delete;
    WorldWatcher &operator=(const WorldWatcher &) = delete;
    virtual ~WorldWatcher() = default;

    virtual void begin(const World &world) = 0;
    virtual void tick(const World &world) = 0;
    virtual void restart(const World &ended, const World &begun) = 0;
    virtual void end(const World &world) noexcept = 0;
};

class Observatory {
  public:
    Observatory(ObservationSink &sink, const World &world, std::span<const std::string_view> tribes,
                kinetra::Log *log = nullptr);
    Observatory(const Observatory &) = delete;
    Observatory &operator=(const Observatory &) = delete;

    void observe(const World &world);
    void close(const World &world);

    std::uint64_t observations() const { return observations_; }

  private:
    struct Changes {
        std::uint64_t births{}, founded{}, starved{}, aged{}, caught{};
    };

    void rules(const World &world);
    void lineage(const World &world);
    void chronicle(const World &world);
    void trips(const World &world);
    void observation(const World &world);
    void ground(const World &world);
    void carcasses(const World &world);
    void gifts(const World &world);
    void roads(const World &world);
    void stores(const World &world);
    std::string_view tribe_name(std::uint8_t tribe) const;

    ObservationSink *sink_;
    std::span<const std::string_view> tribes_;
    std::optional<Ledger> ledger_at_;
    CarcassAccount carcasses_at_{};
    double walked_at_{}, walked_on_road_at_{};
    std::uint64_t hauls_at_{}, hauled_at_{};
    Gifts to_kin_at_{}, to_friends_at_{};
    WorldRules rules_at_;
    std::uint32_t last_id_{};
    std::size_t events_written_{}, trips_written_{};
    double observed_at_{};
    std::uint64_t observations_{};
    std::map<std::pair<std::uint8_t, Role>, Changes> changes_;
    std::map<std::pair<std::uint8_t, Role>, std::uint64_t> eaten_by_dead_;
    kinetra::Log *log_{};
};

}
