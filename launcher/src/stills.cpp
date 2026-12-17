#include "launcher/stills.h"

#include "launcher/png_reader.h"
#include "still_files.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <mutex>

namespace launcher {
namespace {
bool letter_or_digit(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}
} // namespace

std::string still_name(std::string_view lab, std::string_view label) {
    std::string name;
    const auto add_word = [&name](std::string_view word) {
        if (!name.empty())
            name += '-';
        for (const char c : word)
            name += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    };
    for (const std::string_view part : {lab, label}) {
        std::size_t at = 0;
        while (at < part.size()) {
            if (letter_or_digit(part[at])) {
                std::size_t end = at;
                while (end < part.size() && letter_or_digit(part[end]))
                    ++end;
                add_word(part.substr(at, end - at));
                at = end;
                continue;
            }
            // The first '+' or '-' among the signs that end the label is a word: i4sim's
            // "1680x960+" and "1680x960-" differ.
            const auto rest = part.substr(at);
            if (std::none_of(rest.begin(), rest.end(), letter_or_digit)) {
                const auto sign = rest.find_first_of("+-");
                if (sign != std::string_view::npos)
                    add_word(rest[sign] == '+' ? "plus" : "minus");
                break;
            }
            ++at;
        }
    }
    return name;
}

std::shared_ptr<const kinetra::RgbaImage> still(std::string_view name) {
    const auto &files = detail::still_files;
    const auto file = std::find_if(files.begin(), files.end(), [name](const detail::StillFile &candidate) {
        return candidate.name == name;
    });
    if (file == files.end())
        return nullptr;
    // The web build and a test may ask from more than one thread.
    static std::mutex mutex;
    static std::map<std::string_view, std::shared_ptr<const kinetra::RgbaImage>> decoded;
    const std::lock_guard lock(mutex);
    auto &image = decoded[file->name];
    if (!image) {
        const auto png = read_png(file->bytes);
        image = std::make_shared<const kinetra::RgbaImage>(png.width, png.height, png.rgba);
    }
    return image;
}

std::vector<std::string_view> still_names() {
    std::vector<std::string_view> names;
    for (const auto &file : detail::still_files)
        names.push_back(file.name);
    std::sort(names.begin(), names.end());
    return names;
}
} // namespace launcher
