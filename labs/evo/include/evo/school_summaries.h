#pragma once

#include <string>
#include <vector>

namespace evo {

struct SchoolSummary {
    std::string name;
    std::string text;
};

std::vector<SchoolSummary> school_summaries();

}
