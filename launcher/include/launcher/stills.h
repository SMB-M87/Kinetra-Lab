#pragma once

#include <kinetra/runtime/renderer.h>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace launcher {
std::string still_name(std::string_view lab, std::string_view label);

std::shared_ptr<const kinetra::RgbaImage> still(std::string_view name);

std::vector<std::string_view> still_names();
}
