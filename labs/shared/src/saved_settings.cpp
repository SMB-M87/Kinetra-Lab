#include "kinetra_lab/saved_settings.h"

#include <cmath>
#include <exception>
#include <stdexcept>
#include <string>

namespace kinetra_lab {
namespace {

bool boolean(const nlohmann::json &value, const char *field) {
    if (!value.is_boolean())
        throw std::invalid_argument(std::string("The settings' ") + field + " is true or false");
    return value.get<bool>();
}

} // namespace

const Document &settings_format() {
    static const Document format("kinetra-lab.settings");
    return format;
}

nlohmann::json settings_data(const Settings &settings, SavedSet which) {
    auto data = nlohmann::json::object();
    if (which.has(SavedSetting::calm_mode))
        data["calm_mode"] = settings.calm;
    if (which.has(SavedSetting::sound))
        data["sound"] = {{"on", settings.sound_on}, {"volume", settings.volume}};
    return data;
}

Settings settings_from(const nlohmann::json &data, Settings fallback, SavedSet which) {
    if (!data.is_object())
        throw std::invalid_argument("The settings are an object");
    if (which.has(SavedSetting::calm_mode))
        if (const auto found = data.find("calm_mode"); found != data.end())
            fallback.calm = boolean(*found, "calm_mode");
    if (which.has(SavedSetting::sound))
        if (const auto found = data.find("sound"); found != data.end()) {
            if (!found->is_object())
                throw std::invalid_argument("The settings' sound is an object");
            if (const auto on = found->find("on"); on != found->end())
                fallback.sound_on = boolean(*on, "sound's on");
            if (const auto volume = found->find("volume"); volume != found->end()) {
                if (!volume->is_number())
                    throw std::invalid_argument("The settings' volume is a number");
                const auto value = volume->get<float>();
                if (!std::isfinite(value) || value < 0 || value > 1)
                    throw std::invalid_argument("The settings' volume is from 0 to 1");
                fallback.volume = value;
            }
        }
    return fallback;
}

LoadedSettings load_settings(Store &store, const Settings &fallback, SavedSet which) {
    auto result = settings_format().read(store, settings_entry, nlohmann::json::object());
    try {
        return {settings_from(result.data, fallback, which), result.status};
    } catch (const std::exception &) {
        // Without room for the copy the entry stays where it is; save_settings then keeps it.
        (void)Document::set_aside(store, settings_entry);
        return {fallback, Document::Read::unreadable};
    }
}

bool save_settings(Store &store, const Settings &settings, SavedSet which) {
    // A file that does not decode is set aside first; one the store had no room to set aside
    // is still there, and is never written over.
    if (load_settings(store, settings, which).status == Document::Read::unreadable &&
        store.read(settings_entry))
        return false;
    return settings_format().write(store, settings_entry, settings_data(settings, which));
}

} // namespace kinetra_lab
