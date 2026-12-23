#pragma once

#include "dotio/application.h"
#include "dotio/difficulty.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/control/record.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace dotio {

inline constexpr std::string_view replay_kind = "dotio-replay";
inline constexpr std::uint32_t replay_version = 2;
inline constexpr std::uint64_t replay_checkpoint_ticks = Application::real_time_ups;
inline constexpr std::uint64_t replay_longest_ticks = std::uint64_t{20} * 60 * Application::real_time_ups;
inline constexpr std::uint64_t replay_snapshot_ticks = 15 * Application::real_time_ups;
inline constexpr std::size_t replay_frames_per_advance = 900;
inline constexpr std::uint64_t replay_most_steps = 10 * Application::real_time_ups;
inline constexpr float replay_widest_view = 65536;
inline constexpr float replay_longest_go = 1.001f;

struct ReplayMarks {
    std::vector<std::uint64_t> kills;
    std::vector<std::uint64_t> hits;
    friend bool operator==(const ReplayMarks &, const ReplayMarks &) = default;
};

FrameInput replay_input(const FrameInput &frame);
std::vector<kinetra::ControlCommand> replay_commands(FrameInput &input);

class ReplayRecorder {
  public:
    void clear();
    void before_frame(Application &live, std::uint32_t seed, Difficulty difficulty);
    void after_frame(Application &live);
    void drop(std::string why);
    std::optional<std::string> finish(Application &live, std::string_view date);

    bool recording() const { return recorder_ != nullptr && why_dropped_.empty() && !finished_; }
    const std::string &why_dropped() const { return why_dropped_; }
    const ReplayMarks &marks() const { return marks_; }

  private:
    void emit(const FrameInput &frame, kinetra::RunFrame after, bool aimed);

    std::ostringstream out_;
    std::unique_ptr<kinetra::RunRecorder> recorder_;
    std::optional<FrameInput> written_;
    std::optional<FrameInput> held_;
    kinetra::RunFrame before_{};
    std::uint64_t start_tick_{};
    std::uint64_t resets_{};
    std::uint64_t seen_{};
    std::uint64_t shots_{};
    int kills_{};
    float health_{};
    ReplayMarks marks_;
    std::string why_dropped_;
    bool this_frame_{};
    bool finished_{};
};

struct OpenedReplay {
    kinetra::RunRecord record;
    std::uint32_t seed{};
    Difficulty difficulty{Difficulty::medium};
    ReplayMarks marks;
    kinetra::Vec2 view{};
    std::uint64_t first_tick{};
    std::uint64_t last_tick{};
    int kills{};
    std::string date;
};

struct ReplayOpening {
    std::optional<OpenedReplay> replay;
    std::string refusal;
};

ReplayOpening open_replay(std::string_view text);
std::string replay_refusal_of_version(std::uint32_t version);

enum class ReplaySnapshots { kept, none };

class ReplayPlayer {
  public:
    explicit ReplayPlayer(OpenedReplay replay, ReplaySnapshots snapshots = ReplaySnapshots::kept);
    ReplayPlayer(const ReplayPlayer &) = delete;
    ReplayPlayer &operator=(const ReplayPlayer &) = delete;

    void advance(double elapsed);
    void set_playing(bool playing);
    void set_speed(double speed);
    void seek(std::uint64_t tick);
    void step();
    void step_back();

    bool playing() const { return playing_; }
    double speed() const { return speed_; }
    bool seeking() const;
    bool finished() const { return replayer_->finished(); }
    std::uint64_t tick() const;
    std::uint64_t frame() const { return replayer_->position().frame; }
    double progress() const;
    std::optional<kinetra::RunDivergence> divergence() const { return replayer_->result().divergence; }
    Application &shown() { return *application_; }
    const Application &shown() const { return *application_; }
    const OpenedReplay &replay() const { return replay_; }
    kinetra::Vec2 recorded_view() const { return replay_.view; }

  private:
    struct Snapshot {
        std::uint64_t tick{};
        kinetra::ReplayPosition position;
        FrameInput input;
        std::string state;
    };

    bool run_one();
    void restore_before(std::uint64_t tick, std::uint64_t frame);
    void take_snapshot();

    OpenedReplay replay_;
    std::unique_ptr<Application> application_;
    FrameInput input_{};
    std::unique_ptr<kinetra::ControlInterpreter> interpreter_;
    std::unique_ptr<kinetra::RunReplayer> replayer_;
    std::vector<Snapshot> snapshots_;
    double goal_{};
    double speed_{1};
    bool playing_{};
};

}
