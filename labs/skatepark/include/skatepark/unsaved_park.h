#pragma once

#include "skatepark/park_file.h"

#include "kinetra_lab/storage.h"

#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace skatepark {

inline constexpr std::string_view unsaved_entry = "skatepark/unsaved.json";
inline constexpr std::string_view unsaved_format = "skatepark.unsaved";
inline constexpr int unsaved_version = 1;
inline constexpr double unsaved_seconds = 3;

struct UnsavedFile {
    ParkFile file;
    std::string entry;
};

struct UnsavedNow {
    const Park &park;
    const Spot &start;
    const std::string &name;
    const std::string &entry;
    bool unsaved{};
};

class UnsavedPark {
  public:
    UnsavedPark(std::shared_ptr<kinetra_lab::Store> store, bool silent);

    [[nodiscard]] const std::optional<UnsavedFile> &waiting() const { return waiting_; }
    [[nodiscard]] const std::string &message() const { return message_; }

    UnsavedFile resume();
    void drop();
    void follow(const UnsavedNow &now, double elapsed);
    void close(const UnsavedNow &now);
    void leave();

  private:
    [[nodiscard]] bool written(const UnsavedNow &now) const;
    [[nodiscard]] bool removed_elsewhere();
    [[nodiscard]] bool hides_another();
    void write(const UnsavedNow &now);

    std::shared_ptr<kinetra_lab::Store> store_;
    std::optional<UnsavedFile> waiting_;
    KeptPark last_;
    std::string last_entry_, message_;
    double since_{unsaved_seconds}, looked_{};
    bool silent_{}, here_{}, stuck_{}, unread_{};
};

}
