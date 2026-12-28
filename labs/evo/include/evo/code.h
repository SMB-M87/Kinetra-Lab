#pragma once

#include "evo/world.h"

#include <string>
#include <string_view>

namespace evo {

std::string encode(const Brain &brain, Role role, const Body &body = {}, const Temperament &temperament = {},
                   const Mutation &mutation = {}, const Preferences &preferences = {});

struct Decoded {
    Brain brain;
    Role role{Role::grazer};
    Body body{};
    Temperament temperament{};
    Mutation mutation{};
    Preferences preferences{};
};

Decoded decode(std::string_view code);

}
