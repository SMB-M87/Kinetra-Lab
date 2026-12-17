#pragma once

#include <kinetra/runtime/renderer.h>

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace launcher {
/// The name of the still of the card that starts configuration `label` of the lab `lab`
/// ("demo", "dotio", "i4sim" or "evo"): the file `launcher/previews/<name>.png`. Both in lower
/// case: the words of each, its runs of ASCII letters and digits, joined by '-'. The first '+'
/// or '-' among the signs that end a label is the word "plus" or "minus", so i4sim's two small
/// floors differ: ("evo", "MEADOW WITH HUNTERS") gives "evo-meadow-with-hunters", ("i4sim",
/// "corridor-passing") "i4sim-corridor-passing" and ("i4sim", "1680x960+") "i4sim-1680x960-plus".
std::string still_name(std::string_view lab, std::string_view label);

/// The still `name` that the build embeds from `launcher/previews` (EmbedPreviews.cmake),
/// decoded (read_png()) on its first call and kept for the run, so every card that shows it
/// shares one image; null when the build embeds no still of that name. Throws
/// std::invalid_argument when the embedded file is no PNG that read_png() reads.
std::shared_ptr<const kinetra::RgbaImage> still(std::string_view name);

/// The names of the stills the build embeds, sorted.
std::vector<std::string_view> still_names();
} // namespace launcher
