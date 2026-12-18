#pragma once

#include <bitset>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <utility>

namespace dotio {

class ExploredMap {
  public:
    static constexpr int district_size = 32;
    struct CellRange {
        int first_row{}, first_column{}, last_row{-1}, last_column{-1};
        bool empty() const { return last_row < first_row || last_column < first_column; }
        bool operator==(const CellRange &) const = default;
    };
    using WallOf = std::function<bool(int row, int column)>;
    struct Run {
        int row{}, first_column{}, count{};
        bool wall{};
        bool operator==(const Run &) const = default;
    };

    void mark(CellRange range, const WallOf &wall);
    bool explored(int row, int column) const;
    bool wall(int row, int column) const;
    std::optional<CellRange> bounds() const { return bounds_; }
    std::size_t districts() const { return districts_.size(); }
    std::size_t cells() const;
    void clear();
    void for_each_run(CellRange range, const std::function<void(const Run &)> &visit) const;

  private:
    struct District {
        std::bitset<std::size_t{district_size} * district_size> seen, walls;
    };
    std::map<std::pair<int, int>, District> districts_;
    std::optional<CellRange> bounds_;

    const District *find(int row, int column) const;
};

}
