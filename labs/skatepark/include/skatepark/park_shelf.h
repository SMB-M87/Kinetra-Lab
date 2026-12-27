#pragma once

#include "skatepark/park_file.h"

#include "kinetra_lab/storage.h"

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace skatepark {

struct ShelfPark {
    std::string entry{}, name{};
    std::size_t parts{};
    bool read{};
    std::string message{};

    [[nodiscard]] bool opens() const { return read && message.empty(); }
};

struct Shelved {
    std::string entry{}, name{};
    std::string message{};

    [[nodiscard]] bool done() const { return message.empty(); }
};

class ParkShelf {
  public:
    explicit ParkShelf(std::shared_ptr<kinetra_lab::Store> store);

    void look();
    bool read_next();
    [[nodiscard]] const std::vector<ShelfPark> &parks() const { return parks_; }
    [[nodiscard]] const std::string &message() const { return message_; }

    [[nodiscard]] static bool keeps(std::string_view entry);
    [[nodiscard]] const ShelfPark *at(std::string_view entry) const;
    [[nodiscard]] const ShelfPark *named(std::string_view name);
    [[nodiscard]] bool has(std::string_view name);
    [[nodiscard]] std::string new_name();
    [[nodiscard]] std::string free_name(std::string_view name);

    Shelved keep(const KeptPark &kept);
    Shelved replace(std::string_view entry, const KeptPark &kept);
    Shelved rename(std::string_view entry, std::string_view name);
    Shelved copy(std::string_view entry);
    Shelved copy(KeptPark kept);
    Shelved bring(KeptPark kept);
    Shelved remove(std::string_view entry);
    [[nodiscard]] ParkFile open(std::string_view entry);

  private:
    static void tell(ShelfPark &park, const ParkFile &file);
    void read_all();
    ShelfPark &row(std::string_view entry);

    std::shared_ptr<kinetra_lab::Store> store_;
    std::vector<ShelfPark> parks_;
    std::string message_;
};

[[nodiscard]] std::string trimmed(std::string_view name);
[[nodiscard]] std::string copied_name(std::string_view name);

}
