#pragma once
#include "i4sim/blueprint/blueprint.h"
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
    void forget_matching() { matching_ = {}; }
    void carry_over(const Production &before);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in, std::size_t movers);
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
    std::vector<std::pair<int, std::size_t>> movers_by_area_;
    std::uint64_t availability_{1};
    std::array<std::vector<std::uint64_t>, product_kind_count> unavailable_at_;
    std::uint64_t *unavailable_at(const Product &product) {
        const auto kind = std::size_t(product.kind);
        return kind < unavailable_at_.size() && product.step < unavailable_at_[kind].size()
                   ? &unavailable_at_[kind][product.step]
                   : nullptr;
    }

    void enqueue(Producer &producer, std::uint64_t product);
    std::size_t rush_position(const Producer &producer) const;
    Product *find(std::uint64_t product);
    const Product *find(std::uint64_t product) const;
    void dequeue(Producer &producer, std::uint64_t product);

    void schedule(Product &product, Goals &goals);
    void group_movers(const Goals &goals);
    std::vector<Vec2> allocate_mover(Product &product, Vec2 goal, Goals &goals);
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
};
}
