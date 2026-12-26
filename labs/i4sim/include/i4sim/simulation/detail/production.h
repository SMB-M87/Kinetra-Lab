#pragma once
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/detail/carried_pieces.h"
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/model.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <kinetra/simulation/state_text.h>
#include <map>
#include <optional>
#include <random>
#include <span>
#include <utility>
#include <vector>

namespace i4sim::detail {
class Production {
  public:
    Production(const Blueprint &blueprint, std::uint32_t seed);

    const std::vector<Producer> &producers() const { return producers_; }
    const std::vector<Product> &products() const { return products_; }
    const std::vector<Product> &completed_products() const { return completed_products_; }
    std::uint64_t completed() const { return completed_; }

    std::uint64_t add_product(ProductKind kind, std::size_t movers, std::uint64_t tick);
    void generate(std::size_t movers, std::uint64_t tick);
    void toggle_producer(std::size_t index);
    void stop_producer(std::size_t index, bool stopped);
    void add_distance(std::uint64_t product, float moved);
    std::optional<std::size_t> rush(std::uint64_t product);
    bool rushed(std::uint64_t product) const;
    void restore_rush(std::uint64_t product);
    void update(Goals &goals);
    struct StationChoice {
        std::optional<std::size_t> station;
        bool any_available{};
        std::size_t looked_at{};
    };
    StationChoice station_for(const Product &product, const FloorPlan &floor, const Fleet &fleet,
                              const std::vector<bool> &skipped = {}) const;
    bool has_room(const Mover &mover, std::size_t station, const Goals &goals) const;
    static bool waits_at_home(const Product &product, const Mover &mover, const PerTickSettings &motion);
    std::vector<std::uint64_t> carry_over(const Production &before, const CarriedPieces &pieces);
    void join_queues_with_a_mover() { joins_with_a_mover_ = true; }
    void look_at_reach_again() { reach_changed_ = true; }
    std::size_t stations_looked_at() const { return stations_looked_at_; }

    std::vector<Vec2> first_stops(const FloorPlan &floor) const;

    void forget_matching() { matching_ = {}; }

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in, std::size_t movers);
    void store_reach(kinetra::StateWriter &out) const;
    void restore_reach(kinetra::StateReader &in);
    void store_matching(kinetra::StateWriter &out) const;
    void restore_matching(kinetra::StateReader &in, std::size_t movers);

  private:
    static constexpr std::size_t interaction_count = std::size_t(Interaction::remove_assy) + 1;
    static constexpr std::size_t product_kind_count = std::size_t(ProductKind::personalized) + 1;
    struct Matching {
        std::uint64_t solved{};
        std::vector<std::uint64_t> products;
        std::vector<std::size_t> movers;
    };
    struct OpenWork {
        std::vector<Product *> products;
        std::vector<std::size_t> movers;
        std::vector<std::optional<std::size_t>> bound;
    };
    struct Handed {
        Product *product;
        std::optional<std::size_t> mover;
        std::vector<Vec2> route;
    };
    std::size_t max_queue_;
    std::vector<Producer> producers_;
    std::array<std::vector<std::size_t>, interaction_count> supporting_;
    std::vector<Product> products_, completed_products_;
    std::mt19937 random_;
    std::uint64_t completed_{}, next_product_{1};
    std::map<std::uint64_t, std::uint64_t> departure_waits_;
    std::vector<std::pair<float, std::size_t>> candidates_;
    Matching matching_;
    std::vector<Product *> turns_;
    std::vector<bool> skipped_;
    std::vector<std::vector<std::size_t>> failed_near_;
    std::size_t failed_searches_{};
    std::vector<std::optional<std::uint64_t>> out_of_reach_since_;
    std::vector<std::size_t> reserved_;
    std::vector<std::pair<int, std::size_t>> movers_by_area_;
    std::uint64_t availability_{1};
    bool joins_with_a_mover_{}, reach_changed_{}, more_orders_than_looks_{};
    using PerStep = std::array<std::vector<std::uint64_t>, product_kind_count>;
    PerStep unavailable_at_, none_in_reach_at_;
    std::size_t stations_looked_at_{};
    static std::uint64_t *at_step(PerStep &steps, const Product &product) {
        const auto kind = std::size_t(product.kind);
        return kind < steps.size() && product.step < steps[kind].size() ? &steps[kind][product.step]
                                                                        : nullptr;
    }
    std::uint64_t *unavailable_at(const Product &product) { return at_step(unavailable_at_, product); }

    void enqueue(Producer &producer, std::uint64_t product);
    std::size_t rush_position(const Producer &producer) const;
    Product *find(std::uint64_t product);
    const Product *find(std::uint64_t product) const;
    void dequeue(Producer &producer, std::uint64_t product);
    void end_step(const Product &product);
    void leave_station(Product &product);

    void schedule(Product &product, Goals &goals);
    void give_up_places(const Goals &goals);
    bool free_for_an_order(std::size_t mover, const Fleet &fleet) const;
    void leave_without_a_mover(std::uint64_t tick);
    bool can_be_brought(const Product &product, const Goals &goals) const;
    void skip_out_of_reach(const Mover &mover, const Goals &goals);
    bool takes_orders(std::size_t station, const FloorPlan &floor) const;
    std::optional<std::size_t> reached_in_turn(Product &product, Goals &goals, std::vector<Vec2> &departure);
    bool join_in_reach(Product &product, Goals &goals, std::vector<Vec2> &departure);
    bool in_reach(Product &product, std::size_t station, Goals &goals, std::vector<Vec2> &departure);
    void look_further(Product &product, Mover &mover, Goals &goals);
    void clear_the_stop(const Product &product, Goals &goals);
    void group_movers(const Goals &goals);
    std::vector<Vec2> allocate_mover(Product &product, Vec2 goal, Goals &goals);
    static std::pair<bool, std::uint64_t> rank(const Product &product) { return {!product.rush, product.id}; }
    const Product *would_give_up(std::size_t mover, const Product &to, const Goals &goals) const;
    bool takes_over(const Product &product, std::size_t station, const Goals &goals);
    static bool waits_on_its_place(const Mover &mover, const Goals &goals);
    bool leave_mover_in_vain(Product &product, Goals &goals);
    bool can_be_matched(const Product &product, const Goals &goals) const;
    OpenWork open_work(const Goals &goals);
    bool work_changed(const OpenWork &work, const Goals &goals);
    std::vector<Handed> assign_together(OpenWork work, const Goals &goals) const;
    void hand_out(std::span<const Handed> handed, Goals &goals);
    void depart(std::span<Handed> handed, Goals &goals);
    Vec2 processing_goal(std::size_t producer, const Goals &goals) const;
    inline void update_product(Product &product, Goals &goals);
    bool approach(Product &product, Mover &mover, Producer &producer, Goals &goals);
    std::optional<std::vector<Vec2>> departure_route(const Product &product, const Mover &mover, Vec2 goal,
                                                     const Goals &goals);
    void process(Product &product, Mover &mover, Producer &producer, Goals &goals);
    void finish_step(Product &product, Mover &mover, Producer &producer, Goals &goals);
};
}
