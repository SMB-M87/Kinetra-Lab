#include "dotio/replay.h"
#include "dotio/record.h"
#include "dotio/snapshot.h"

#include <kinetra/simulation/exact_text.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <exception>
#include <limits>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>

namespace dotio {

namespace {

std::string word_text(float value) {
    return kinetra::hex_text(std::bit_cast<std::uint32_t>(value)).substr(8);
}

float word_value(std::string_view word) {
    if (word.size() != 8)
        throw std::invalid_argument("not a number: " + std::string(word));
    return std::bit_cast<float>(kinetra::number_of<std::uint32_t>(word, "number", 16));
}

kinetra::Vec2 widest_view(const kinetra::RunRecord &record) {
    FrameInput scratch;
    kinetra::Vec2 widest;
    const auto commands = replay_commands(scratch);
    for (const auto &command : record.commands) {
        std::vector<std::string_view> words;
        std::string_view rest = command.line;
        while (!rest.empty()) {
            const auto space = rest.find_first_of(" \t");
            if (space != 0)
                words.push_back(rest.substr(0, space));
            rest = space == std::string_view::npos ? std::string_view{} : rest.substr(space + 1);
        }
        if (words.empty())
            continue;
        const auto found = std::ranges::find(commands, words.front(), &kinetra::ControlCommand::name);
        if (found == commands.end())
            throw std::invalid_argument("it holds an unknown command: " + std::string(words.front()));
        found->run(std::span<const std::string_view>(words).subspan(1));
        widest = {std::max(widest.x, scratch.viewport.x), std::max(widest.y, scratch.viewport.y)};
    }
    return widest;
}

std::string pair_text(kinetra::Vec2 value) {
    return word_text(value.x) + ' ' + word_text(value.y);
}

kinetra::Vec2 pair_value(std::span<const std::string_view> words, std::string_view usage) {
    if (words.size() != 2)
        throw std::invalid_argument(std::string(usage));
    return {word_value(words[0]), word_value(words[1])};
}

bool same(kinetra::Vec2 a, kinetra::Vec2 b) {
    return std::bit_cast<std::uint32_t>(a.x) == std::bit_cast<std::uint32_t>(b.x) &&
           std::bit_cast<std::uint32_t>(a.y) == std::bit_cast<std::uint32_t>(b.y);
}

std::string ticks_text(const std::vector<std::uint64_t> &ticks) {
    std::string text;
    for (const auto tick : ticks)
        text += (text.empty() ? "" : " ") + std::to_string(tick);
    return text;
}

std::vector<std::uint64_t> ticks_of(const std::optional<std::string> &text) {
    std::vector<std::uint64_t> ticks;
    if (!text)
        return ticks;
    std::istringstream in(*text);
    std::string word;
    while (in >> word)
        ticks.push_back(kinetra::number_of<std::uint64_t>(word, "replay mark"));
    return ticks;
}

}

FrameInput replay_input(const FrameInput &frame) {
    FrameInput kept;
    kept.steps = frame.steps;
    kept.viewport = frame.viewport;
    kept.commands.direction = frame.commands.direction;
    kept.commands.shoot = frame.commands.shoot;
    if (frame.commands.shoot)
        kept.commands.aim = frame.commands.aim;
    kept.ghost = frame.ghost;
    kept.invulnerable = frame.invulnerable;
    return kept;
}

std::vector<kinetra::ControlCommand> replay_commands(FrameInput &input) {
    return {
        {"steps",
         [&input](std::span<const std::string_view> words) {
             if (words.size() != 1)
                 throw std::invalid_argument("usage: steps <ticks>");
             const auto steps = kinetra::number_of<std::uint64_t>(words[0], "steps");
             if (steps > replay_most_steps)
                 throw std::invalid_argument("a frame runs more than " + std::to_string(replay_most_steps) +
                                             " ticks");
             input.steps = steps;
         }},
        {"view",
         [&input](std::span<const std::string_view> words) {
             const auto view = pair_value(words, "usage: view <width> <height>");
             if (!(view.x >= 0 && view.x <= replay_widest_view && view.y >= 0 &&
                   view.y <= replay_widest_view))
                 throw std::invalid_argument("a view is wider than a screen");
             input.viewport = view;
         }},
        {"go",
         [&input](std::span<const std::string_view> words) {
             const auto go = pair_value(words, "usage: go <x> <y>");
             if (!(std::abs(go.x) <= replay_longest_go && std::abs(go.y) <= replay_longest_go))
                 throw std::invalid_argument("a step is longer than a player takes");
             input.commands.direction = go;
         }},
        {"shoot",
         [&input](std::span<const std::string_view> words) {
             const auto aim = pair_value(words, "usage: shoot <x> <y>");
             if (!kinetra::finite(aim))
                 throw std::invalid_argument("a shot aims at no place");
             input.commands.aim = aim;
             input.commands.shoot = true;
         }},
        {"cease",
         [&input](std::span<const std::string_view> words) {
             if (!words.empty())
                 throw std::invalid_argument("usage: cease");
             input.commands.shoot = false;
             input.commands.aim = {};
         }},
    };
}

void ReplayRecorder::clear() {
    out_.str({});
    out_.clear();
    recorder_.reset();
    written_.reset();
    held_.reset();
    before_ = {};
    start_tick_ = 0;
    kills_ = 0;
    marks_ = {};
    why_dropped_.clear();
    this_frame_ = false;
    finished_ = false;
}

void ReplayRecorder::drop(std::string why) {
    if (why_dropped_.empty())
        why_dropped_ = std::move(why);
    recorder_.reset();
    out_.str({});
}

void ReplayRecorder::before_frame(Application &live, std::uint32_t seed, Difficulty difficulty) {
    auto &world = live.simulation();
    if (world.reset_count() != resets_ || live.ticks_total() < seen_) {
        clear();
        resets_ = world.reset_count();
    }
    seen_ = live.ticks_total();
    this_frame_ = false;
    if (finished_ || !why_dropped_.empty() || world.round_over())
        return;
    if (live.debug) {
        drop("No replay: the debug menu was on.");
        return;
    }
    if (!recorder_) {
        kinetra::RunRecord header;
        header.kind = std::string(replay_kind);
        header.version = replay_version;
        header.seed = seed;
        header.config = {{"difficulty", std::string(difficulty_word(difficulty))}};
        header.sparse = true;
        header.start = {live.ticks_total(), live.fingerprint()};
        recorder_ = std::make_unique<kinetra::RunRecorder>(out_, header, replay_checkpoint_ticks);
        start_tick_ = live.ticks_total();
        kills_ = world.round_kills();
    }
    if (held_)
        before_ = {live.ticks_total(), live.fingerprint()};
    shots_ = world.bolts_shot();
    this_frame_ = true;
}

void ReplayRecorder::emit(const FrameInput &frame, kinetra::RunFrame after, bool aimed) {
    const bool first = !written_;
    if (first || written_->steps != frame.steps)
        recorder_->command("steps " + std::to_string(frame.steps));
    if (first || !same(written_->viewport, frame.viewport))
        recorder_->command("view " + pair_text(frame.viewport));
    if (first || !same(written_->commands.direction, frame.commands.direction))
        recorder_->command("go " + pair_text(frame.commands.direction));
    const bool aim_now =
        frame.commands.shoot &&
        (first || !written_->commands.shoot || (aimed && !same(written_->commands.aim, frame.commands.aim)));
    if (aim_now)
        recorder_->command("shoot " + pair_text(frame.commands.aim));
    if (!frame.commands.shoot && (first || written_->commands.shoot))
        recorder_->command("cease");
    const auto aim = aim_now || !frame.commands.shoot ? frame.commands.aim : written_->commands.aim;
    written_ = frame;
    written_->commands.aim = aim;
    recorder_->frame(after.tick, after.fingerprint);
}

void ReplayRecorder::after_frame(Application &live) {
    if (!this_frame_ || !recording())
        return;
    this_frame_ = false;
    if (live.debug) {
        drop("No replay: the debug menu was on.");
        return;
    }
    const FrameInput frame = replay_input(live.last_frame());
    if (frame.ghost || frame.invulnerable) {
        drop("No replay: the debug menu was on.");
        return;
    }
    if (held_ && !same(held_->viewport, frame.viewport))
        emit(*held_, before_, false);
    held_.reset();
    if (frame.steps == 0) {
        held_ = frame;
        return;
    }
    auto &world = live.simulation();
    emit(frame, {live.ticks_total(), live.fingerprint()}, world.bolts_shot() != shots_);
    if (world.round_kills() > kills_)
        marks_.kills.push_back(live.ticks_total());
    if (std::ranges::any_of(world.moments(), [](const Moment &moment) {
            return moment.kind == MomentKind::player_hit || moment.kind == MomentKind::death;
        }))
        marks_.hits.push_back(live.ticks_total());
    kills_ = world.round_kills();
    if (live.ticks_total() - start_tick_ > replay_longest_ticks)
        drop("No replay: the run was longer than 20 minutes.");
}

std::optional<std::string> ReplayRecorder::finish(Application &live, std::string_view date) {
    if (!recording())
        return std::nullopt;
    finished_ = true;
    held_.reset();
    recorder_->end();
    try {
        std::istringstream in(out_.str());
        auto record = kinetra::read_run_record(in, replay_kind);
        auto &world = live.simulation();
        record.config.push_back({"kills", std::to_string(world.round_kills())});
        if (!date.empty())
            record.config.push_back({"date", std::string(date)});
        if (!marks_.kills.empty())
            record.config.push_back({"kill-ticks", ticks_text(marks_.kills)});
        if (!marks_.hits.empty())
            record.config.push_back({"hit-ticks", ticks_text(marks_.hits)});
        std::ostringstream out;
        kinetra::write_run_record(out, record);
        return std::move(out).str();
    } catch (const std::exception &) {
        return std::nullopt;
    }
}

std::string replay_refusal_of_version(std::uint32_t version) {
    return "Made by Dotio replay version " + std::to_string(version) + "; this Dotio plays version " +
           std::to_string(replay_version) + ".";
}

ReplayOpening open_replay(std::string_view text) {
    ReplayOpening opening;
    const auto refuse = [&opening](std::string reason) {
        opening.refusal = std::move(reason);
        return opening;
    };
    OpenedReplay replay;
    try {
        std::istringstream in{std::string(text)};
        replay.record = kinetra::read_run_record(in, replay_kind);
    } catch (const std::exception &error) {
        return refuse("Not a Dotio replay: " + std::string(error.what()) + ".");
    }
    auto &record = replay.record;
    if (record.version != replay_version)
        return refuse(replay_refusal_of_version(record.version));
    try {
        if (record.seed > std::numeric_limits<std::uint32_t>::max())
            throw std::invalid_argument("its seed is out of range");
        replay.seed = static_cast<std::uint32_t>(record.seed);
        const auto difficulty = record.setting("difficulty");
        if (!difficulty)
            throw std::invalid_argument("it names no difficulty");
        replay.difficulty = parse_difficulty(*difficulty);
        if (!record.sparse || record.frames.empty() || !record.end)
            throw std::invalid_argument("it holds no played run");
        replay.marks = {ticks_of(record.setting("kill-ticks")), ticks_of(record.setting("hit-ticks"))};
        const auto kills = record.setting("kills");
        replay.kills = kills ? kinetra::number_of<int>(*kills, "kills") : 0;
        if (const auto date = record.setting("date"); date && valid_date(*date))
            replay.date = *date;
        replay.view = widest_view(record);
    } catch (const std::exception &error) {
        return refuse("Not a Dotio replay: " + std::string(error.what()) + ".");
    }
    replay.first_tick = record.start.tick;
    replay.last_tick = record.frames.back().state.tick;
    opening.replay = std::move(replay);
    return opening;
}

ReplayPlayer::ReplayPlayer(OpenedReplay replay, ReplaySnapshots snapshots)
    : replay_(std::move(replay)),
      application_(std::make_unique<Application>(replay_.seed, Balance(replay_.difficulty))) {
    application_->simulation().set_after_death(AfterDeath::wait);
    application_->time().set_paused(true);
    kinetra::ControlTarget target;
    target.tick = [this] { return application_->ticks_total(); };
    target.commands = replay_commands(input_);
    interpreter_ = std::make_unique<kinetra::ControlInterpreter>(std::move(target));
    replayer_ = std::make_unique<kinetra::RunReplayer>(
        replay_.record,
        kinetra::ReplayTarget{.interpreter = interpreter_.get(),
                              .frame = [this](std::uint64_t) { application_->run_frame(input_); },
                              .tick = [this] { return application_->ticks_total(); },
                              .fingerprint = [this] { return application_->fingerprint(); }});
    goal_ = double(tick());
    if (snapshots == ReplaySnapshots::kept && !replayer_->result().divergence)
        take_snapshot();
}

std::uint64_t ReplayPlayer::tick() const {
    return application_->ticks_total();
}

double ReplayPlayer::progress() const {
    const auto first = replay_.first_tick, last = replay_.last_tick;
    if (last <= first)
        return 0;
    return double(std::clamp(tick(), first, last) - first) / double(last - first);
}

bool ReplayPlayer::seeking() const {
    return !finished() && double(tick()) + 0.5 < goal_ && !playing_;
}

void ReplayPlayer::take_snapshot() {
    std::ostringstream out;
    store_snapshot(out, *application_, tick());
    snapshots_.push_back({tick(), replayer_->position(), input_, std::move(out).str()});
}

bool ReplayPlayer::run_one() {
    if (replayer_->finished())
        return false;
    replayer_->next();
    application_->follow_trails();
    if (!replayer_->result().divergence && !snapshots_.empty() &&
        tick() >= snapshots_.back().tick + replay_snapshot_ticks)
        take_snapshot();
    return true;
}

void ReplayPlayer::restore_before(std::uint64_t tick_wanted, std::uint64_t frame_wanted) {
    const Snapshot *chosen = nullptr;
    for (const auto &snapshot : snapshots_)
        if (snapshot.tick <= tick_wanted && snapshot.position.frame <= frame_wanted)
            chosen = &snapshot;
    if (!chosen)
        return;
    std::istringstream in(chosen->state);
    auto restored = restored_snapshot(in);
    if (!restored)
        return;
    restored->debug = application_->debug;
    restored->layers = application_->layers;
    application_ = std::move(restored);
    application_->simulation().set_after_death(AfterDeath::wait);
    application_->time().set_paused(true);
    input_ = chosen->input;
    replayer_->resume(chosen->position);
}

void ReplayPlayer::advance(double elapsed) {
    if (playing_ && elapsed > 0)
        goal_ += elapsed * double(Application::real_time_ups) * speed_;
    std::size_t ran = 0;
    while (double(tick()) < goal_ && ran < replay_frames_per_advance && run_one())
        ++ran;
    if (finished()) {
        playing_ = false;
        goal_ = double(tick());
    }
}

void ReplayPlayer::set_playing(bool playing) {
    playing_ = playing && !finished();
    goal_ = double(tick());
}

void ReplayPlayer::set_speed(double speed) {
    if (!std::isnan(speed))
        speed_ = std::clamp(speed, 0.25, 8.0);
}

void ReplayPlayer::seek(std::uint64_t wanted) {
    wanted = std::clamp(wanted, replay_.first_tick, replay_.last_tick);
    if (wanted < tick())
        restore_before(wanted, replayer_->position().frame);
    goal_ = double(wanted);
}

void ReplayPlayer::step() {
    playing_ = false;
    run_one();
    goal_ = double(tick());
}

void ReplayPlayer::step_back() {
    playing_ = false;
    const auto frame_now = replayer_->position().frame;
    if (frame_now == 0)
        return;
    const auto wanted = frame_now - 1;
    restore_before(tick(), wanted);
    while (replayer_->position().frame < wanted && run_one()) {
    }
    goal_ = double(tick());
}

}
