#include "evo/graduates.h"
#include "stored_school_texts.h"

#include <algorithm>
#include <sstream>
#include <stdexcept>
#include <string>

namespace evo {

const std::vector<SchoolRecord> &stored_schools() {
    static const std::vector<SchoolRecord> schools = [] {
        std::vector<SchoolRecord> read;
        for (std::size_t index = 0; index < habitats.size(); ++index) {
            std::istringstream text{std::string(detail::stored_school_texts[index])};
            auto record = read_school(text);
            if (record.course.habitat != habitats[index])
                throw std::runtime_error("Invalid school: the stored school of the " +
                                         std::string(habitat_name(habitats[index])) + " was held in the " +
                                         std::string(habitat_name(record.course.habitat)));
            read.push_back(std::move(record));
        }
        return read;
    }();
    return schools;
}

const SchoolRecord &stored_school(Habitat habitat) {
    const auto &schools = stored_schools();
    const auto school =
        std::ranges::find(schools, habitat, [](const SchoolRecord &record) { return record.course.habitat; });
    if (school == schools.end())
        throw std::invalid_argument("No school is stored for that habitat");
    return *school;
}

} // namespace evo
