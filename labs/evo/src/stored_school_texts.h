#pragma once
#include "evo/world.h"

#include <array>
#include <string_view>

/// The text of the release's stored schools, one per habitat in the order of evo::habitats.
/// Its definition is written by labs/evo/CMakeLists.txt from labs/evo/schools/<habitat>.school.
namespace evo::detail {

extern const std::array<std::string_view, habitats.size()> stored_school_texts;

} // namespace evo::detail
