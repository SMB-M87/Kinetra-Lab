#pragma once
#include "dotio/difficulty.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include <cstddef>
#include <cstdint>
#include <kinetra/runtime/ui/end_screen.h>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace dotio {
std::vector<std::string> difficulty_names();
std::vector<std::string> difficulty_summaries();
std::size_t difficulty_index(std::string_view name);
inline constexpr std::size_t settings_action_rows = 2;
class Application;
class Ghost;

class Session : public kinetra_lab::Session {
  public:
    virtual Application &application() = 0;
    virtual const kinetra::ui::EndScreen *end_screen() const = 0;
    virtual std::uint32_t seed() const = 0;
    virtual std::string_view seed_text() const = 0;
    virtual const Ghost &best_run_ghost() const = 0;
};

std::unique_ptr<Session> create_session(std::uint32_t seed, std::size_t difficulty,
                                        std::shared_ptr<kinetra_lab::GuideMemory> guide = {});
}
