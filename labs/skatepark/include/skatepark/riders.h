#pragma once

#include "skatepark/lines.h"
#include "skatepark/pieces.h"
#include "skatepark/pilot.h"
#include "skatepark/rider.h"

#include <kinetra/simulation/reservations.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <span>
#include <utility>
#include <vector>

namespace skatepark {

class Riders {
  public:
    static constexpr float room = 0.45f, spare_room = 0.1f;

    Riders(const Park &park, std::size_t count, std::uint32_t seed);
    Riders(const Riders &) = delete;
    Riders &operator=(const Riders &) = delete;

    void step();

    std::size_t count() const { return riders_.size(); }
    const Rider &rider(std::size_t index) const { return riders_.at(index).rider; }
    const RideControls &controls(std::size_t index) const { return riders_.at(index).given; }
    std::span<const std::uint32_t> rides(std::size_t index) const { return riders_.at(index).rides; }
    std::span<const kinetra::TrajectorySegment> booked(std::size_t index) const {
        return riders_.at(index).path;
    }
    const kinetra::SolidScene &scene() const { return place_.scene; }
    std::uint64_t ticks() const { return tick_; }
    std::uint64_t fingerprint() const;

  private:
    struct Stay {
        kinetra::Vec2 place{};
        std::uint64_t since{};

        void follow(kinetra::Vec2 at, std::uint64_t tick);
    };
    struct Moment {
        RideControls controls;
        RiderState after;
    };
    struct Handover {
        std::size_t length{}, booked{};
        Rider rider;
        kinetra::Vec2 from{};
        std::uint64_t since{};
        Stay stay{};
    };
    struct Rehearsal {
        Rider rider;
        Pilot pilot;
        std::uint64_t begin;
        std::vector<Moment> script{};
        std::vector<kinetra::TrajectorySegment> path{};
        kinetra::Vec2 from{};
        std::uint64_t since{};
        Stay stay{};
        std::optional<Handover> handed_over{};
        std::optional<Pilot> other_stop{};
        int other_stops{};
        float rest_seconds{};
        float off_seconds{}, tilted_seconds{};
        std::optional<std::uint64_t> used{};
        bool been_open{};
    };
    struct Wish {
        Line line;
        float run_up{}, aside{};
        int tries{};

        kinetra::Vec2 start(float share = 1) const {
            return line.at(-line.half_length - run_up * share, aside);
        }
    };
    struct Crossing {
        std::uint64_t tick{};
        std::size_t part{};
    };
    struct Crowded {
        kinetra::Aabb around;
        int solids;
    };
    struct Tried {
        std::uint32_t rides{}, misses{};
    };
    struct Planned {
        Rider rider;
        std::uint64_t script_begin{}, handover{}, setbacks{}, looks_again{};
        std::vector<Moment> script{};
        std::vector<kinetra::TrajectorySegment> path{};
        std::optional<Rider> next{};
        std::optional<Rehearsal> thought{};
        std::optional<Wish> wish{};
        kinetra::ReservationTable others{};
        std::vector<std::uint32_t> rides{}, chosen{};
        std::vector<Crossing> coming{};
        RideControls given{};
        kinetra::Vec2 start{};
        Stay stay{};
        bool yet_to_ride{}, no_floor_ahead{}, no_floor_behind{};
    };
    enum class Verdict { going, failed, succeeded };

    void warm_up();
    void think();
    int price(const Rider &rider) const;
    std::optional<Wish> wish(const Planned &rider, kinetra::Vec2 place);
    template <typename Fits> const Line *cheapest(const Planned &rider, kinetra::Vec2 place, Fits fits);
    std::optional<Plan> plan_lined_up(const Planned &rider, const Rider &from);
    void draw_crossing(Plan &plan, const Line &line);
    std::optional<Plan> plan_line(Planned &rider, kinetra::Vec2 place);
    bool looks_free(const Planned &rider, kinetra::Vec2 from, kinetra::Vec2 to, float speed,
                    std::uint64_t leaves) const;
    std::optional<Plan> plan_escape(const Planned &rider, kinetra::Vec2 place, std::uint64_t leaves);
    std::optional<Plan> plan_straight_on(const Planned &rider, const Rider &from);
    Plan plan_wriggle(const Planned &rider, std::uint64_t turn);
    bool leads_nowhere(kinetra::Vec2 place) const;
    bool stranded(const Planned &rider, kinetra::Vec2 place) const;
    bool near_a_climb(const Planned &rider, kinetra::Vec2 place) const;
    std::optional<Plan> idea(Planned &rider, const Rider &from);
    std::uint64_t held_up(const Planned &rider) const;
    std::uint64_t waiting() const;
    std::pair<int, double> urgency(const Planned &rider, bool head_start_over) const;
    void choose_way(Plan &plan, const Rider &from);
    int stand_on(Planned &rider, std::uint64_t until, int steps);
    void postpone(Planned &rider);
    std::uint64_t lead(const Planned &rider) const;
    void take_time(Planned &rider);
    void leave_at(Planned &rider, std::uint64_t handover);
    void miss(Planned &rider, const Plan &plan);
    void begin(Planned &rider);
    bool hand_over(const Planned &rider, Rehearsal &thought) const;
    bool stops_elsewhere(const Planned &rider, Rehearsal &thought);
    bool off_the_floor(const Rider &rider) const;
    bool goes_well(Rehearsal &thought) const;
    bool leads_on(const Rider &rests) const;
    bool near_a_start(const Planned &rider, kinetra::Vec2 place) const;
    bool room_for(const Planned &rider, const Rehearsal &thought) const;
    static void book(Rehearsal &thought, std::uint64_t now);
    Verdict rehearse(const Planned &rider, Rehearsal &thought) const;
    void agree(std::size_t index, Rehearsal thought);
    void tell_others(std::size_t index);

    ParkScene place_;
    Lines lines_;
    std::mt19937 random_;
    std::vector<std::uint32_t> chosen_;
    std::vector<Tried> tried_;
    std::vector<Crowded> crowded_;
    int step_price_{};
    std::vector<Planned> riders_;
    std::uint64_t tick_{};
};

}
