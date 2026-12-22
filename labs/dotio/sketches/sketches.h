#pragma once
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace sketches {
struct Scene;
struct Sketch {
    std::string name;
    std::function<void(Scene &)> stage;
    std::function<void(Scene &)> over;
};
std::vector<Sketch> all();
void draw(const Sketch &sketch, const std::filesystem::path &path);
}
