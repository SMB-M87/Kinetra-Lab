#pragma once

#include "evo/observatory.h"
#include "evo/world.h"

#include <kinetra_lab/storage.h>

#include <cstdint>
#include <exception>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace evo::saves {

inline constexpr std::string_view worlds_folder = "evo/worlds/";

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

class ObservedRuns final : public WorldWatcher {
  public:
    struct Ended {
        std::filesystem::path folder;
        std::uint64_t observations{};
    };

    ObservedRuns(std::filesystem::path folder, std::span<const std::string_view> tribes,
                 kinetra::Log *log = nullptr);

    void begin(const World &world) override;
    void tick(const World &world) override;
    void restart(const World &ended, const World &begun) override;
    void end(const World &world) noexcept override;

    const std::vector<Ended> &ended() const;

  private:
    struct Run {
        Run(const std::filesystem::path &folder, const World &world, std::span<const std::string_view> tribes,
            kinetra::Log *log);
        ObservationFolder folder;
        Observatory observatory;
    };

    std::filesystem::path next_folder() const;
    std::unique_ptr<Run> opened(const std::filesystem::path &folder, const World &world) const;

    std::filesystem::path folder_;
    std::span<const std::string_view> tribes_;
    kinetra::Log *log_;
    std::unique_ptr<Run> run_;
    std::filesystem::path running_;
    std::vector<Ended> ended_;
    std::exception_ptr failure_;
};

}
