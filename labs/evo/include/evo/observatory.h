#pragma once

#include "evo/world.h"

#include <kinetra/simulation/log.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace evo {

inline constexpr double observation_seconds = 60;
inline constexpr float territory_cell = 8;
inline constexpr int observatory_format = 1;

class Observatory {
  public:
    Observatory(const std::filesystem::path &directory, const World &world,
                std::span<const std::string_view> tribes, kinetra::Log *log = nullptr);

    void observe(const World &world);
    void close(const World &world);

    std::uint64_t observations() const { return observations_; }

  private:
    struct Changes {
        std::uint64_t births{}, founded{}, starved{}, aged{}, caught{};
    };

    void lineage(const World &world);
    void chronicle(const World &world);
    void trips(const World &world);
    void observation(const World &world);
    std::string_view tribe_name(std::uint8_t tribe) const;

    std::filesystem::path directory_;
    std::span<const std::string_view> tribes_;
    std::ofstream run_, tribe_lines_, camps_, events_, lineage_, ledger_lines_, trip_lines_;
    std::optional<Ledger> ledger_at_;
    std::uint32_t last_id_{};
    std::size_t events_written_{}, trips_written_{};
    double observed_at_{};
    std::uint64_t observations_{};
    std::map<std::pair<std::uint8_t, Role>, Changes> changes_;
    std::map<std::pair<std::uint8_t, Role>, std::uint64_t> eaten_by_dead_;
    kinetra::Log *log_{};
};

}
