#pragma once

#include "evo/observatory.h"
#include "evo/world.h"

#include <kinetra_lab/storage.h>

#include <cstdint>
#include <filesystem>
#include <string>

namespace evo::saves {

[[nodiscard]] std::string generation_name(const std::string &stamp, std::uint32_t seed,
                                          std::uint64_t seconds);
[[nodiscard]] std::string world_name(const std::string &stamp, std::uint64_t ticks);

std::string save_generation(kinetra_lab::Store &store, const World &world, const std::string &stamp,
                            std::uint64_t seconds);
std::string save_world(kinetra_lab::Store &store, const World &world, const std::string &stamp);

class ObservationFolder final : public ObservationSink {
  public:
    explicit ObservationFolder(std::filesystem::path folder);

    void open(std::string_view file) override;
    void line(std::string_view file, std::string_view text) override;
    void flush() override;
    void close() override;

  private:
    kinetra_lab::LineFiles files_;
};

}
