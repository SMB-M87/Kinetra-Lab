#pragma once

#include "evo/world.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace evo {

inline constexpr std::size_t newcomer_text_limit = 4096;
inline constexpr float newcomer_weight_limit = 1e6f;
inline constexpr std::uint64_t newcomer_line_seconds = 1800;

struct Newcomer {
    std::string name;
    std::string code;
    Founder founder;
};

std::string newcomer_name(std::string_view text);
std::string newcomer_word(std::string_view name);
std::string newcomer_of_word(std::string_view word);

Newcomer read_newcomer(std::string_view text);
std::string newcomer_text(std::string_view name, const Creature &creature);
std::string send_command(const Newcomer &newcomer);

const Creature *most_children(std::span<const Creature> creatures, std::optional<Role> role = {});

class Leaver {
  public:
    void observe(const World &world);
    const Creature *of(const World &world) const;
    void clear() { most_ever_.reset(); }

  private:
    std::optional<Creature> most_ever_;
};

const Arrival *newest_arrival(const World &world);
std::string refusal(std::string_view name, std::string_view reason);

const Creature *name_bearer(const World &world, std::uint8_t tribe);
std::string_view carried_name(const World &world, std::uint32_t id);
std::string_view newcomer_line_name(const World &world, std::uint8_t tribe);

struct NewcomerLine {
    std::uint8_t tribe{};
    Arrival arrival;
    std::size_t living{}, most{};
    std::uint32_t generation{};
    bool lasted{};
    std::optional<std::uint64_t> ended{};
    std::uint64_t watched{};
};

struct NewcomerEnd {
    NewcomerLine line;
    std::uint64_t tick{};
    bool lasted() const { return line.lasted; }
};
NewcomerEnd as_it_is_now(NewcomerEnd end, std::span<const NewcomerLine> lines, std::uint64_t tick);

class NewcomerWatch {
  public:
    void observe(const World &world);
    std::span<const NewcomerLine> lines() const { return lines_; }
    const NewcomerEnd *untold() const { return untold_.empty() ? nullptr : &untold_.front(); }
    void tell();

  private:
    std::vector<NewcomerLine> lines_;
    std::vector<NewcomerEnd> untold_;
};

std::string line_report(const NewcomerLine &line, const World &world);

}
