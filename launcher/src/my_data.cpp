#include "launcher/my_data.h"

#include "launcher/notice.h"

#include "demo/presentation/scene_file.h"
#include "dotio/presentation/balance_file.h"

#include <nlohmann/json.hpp>

#include <kinetra/view/input.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <utility>

namespace launcher {
namespace {

/// The window's title while one of MY DATA's notices shows.
std::string window() {
    return std::string(kinetra::launcher_window_title);
}

/// `count` entries, in words: "1 entry", "3 entries".
std::string entries_text(std::size_t count) {
    return std::to_string(count) + (count == 1 ? " entry" : " entries");
}

/// `bytes` in words: bytes below a kilobyte, else kilobytes with one decimal.
std::string size_text(std::size_t bytes) {
    if (bytes < 1024)
        return std::to_string(bytes) + (bytes == 1 ? " byte" : " bytes");
    char text[32];
    std::snprintf(text, sizeof text, "%.1f KB", static_cast<double>(bytes) / 1024.0);
    return text;
}

/// The text of DATA FOLDER's card, and of its notice.
std::string folder_text(const kinetra_lab::Store &store) {
    if (dynamic_cast<const kinetra_lab::FolderStore *>(&store))
        return "Your settings, Dotio's records and your scene files are files in\n" + data_place(store) +
               "\nTo take them to another computer, copy that folder to the same place there. To forget one, "
               "delete its file: the launcher then starts without it.";
    return "Your settings, Dotio's records and your scene files are kept in " + data_place(store) + ".";
}

} // namespace

std::string data_place(const kinetra_lab::Store &store) {
    if (const auto *folder = dynamic_cast<const kinetra_lab::FolderStore *>(&store))
        return kinetra_lab::utf8_text(folder->root().lexically_normal().make_preferred().u8string());
    if (dynamic_cast<const kinetra_lab::MemoryStore *>(&store))
        return "this run's memory only, gone when the program ends (started with --data memory, or no data "
               "folder found)";
    return "this browser's storage";
}

kinetra::ApplicationRegistration my_data(const Options &options) {
    const auto store = options.store;
    const auto files = options.page_files;
    if (!store)
        throw std::invalid_argument("MY DATA needs the run's store");
    kinetra::LaunchChoice choice{std::string(my_data_name), {}, {}, 0, nullptr};
    if (files) {
        choice.description =
            "Your settings and Dotio's records, kept in this browser: export them to a file, "
            "or import one from another browser or computer.";
        choice.configurations = {"EXPORT", "IMPORT"};
        choice.entries = {
            {.configuration = my_data_export,
             .text = "Downloads everything this browser keeps for Kinetra-Lab, your settings and Dotio's "
                     "records, as one file: " +
                     std::string(kinetra_lab::export_entry) +
                     ". Open Kinetra-Lab in another browser or on another computer and choose IMPORT there."},
            {.configuration = my_data_import,
             .text = "Opens a file of EXPORT, " + std::string(kinetra_lab::export_entry) +
                     ", from your computer. What it holds replaces what this browser keeps under the same "
                     "names; the rest stays. The page then starts again with it. A scene file of Demo or "
                     "Dotio, such as a friend's, is kept among that lab's scenes for a later version, which "
                     "lists them."}};
    } else {
        choice.description = "Where the launcher keeps your settings, Dotio's records and your scene files "
                             "between runs.";
        // A row that only informs; its configuration is started by no row.
        choice.configurations = {"DATA FOLDER"};
        choice.entries = {{.name = "DATA FOLDER", .text = folder_text(*store)}};
    }
    return {std::move(choice),
            [store, files](kinetra::Camera2D &, std::size_t index) -> std::unique_ptr<kinetra::Session> {
                if (!files)
                    return std::make_unique<Notice>("DATA FOLDER", folder_text(*store), window());
                if (index == my_data_export)
                    return export_data(*store, *files);
                // In the frame of the click or key that chose IMPORT, as the browser demands.
                files->choose();
                return std::make_unique<ImportWait>(store, files);
            },
            std::nullopt,
            // Its cards act (EXPORT, IMPORT) or inform: none plays in the overlay.
            [](kinetra::Camera2D &, std::size_t) -> std::unique_ptr<kinetra::Session> { return nullptr; }};
}

std::unique_ptr<kinetra::Session> export_data(const kinetra_lab::Store &store,
                                              kinetra_lab::PageFiles &files) {
    kinetra_lab::ExportBundle bundle;
    try {
        bundle = kinetra_lab::export_bundle(store);
    } catch (const std::exception &error) {
        return std::make_unique<Notice>(
            "NOT EXPORTED", std::string("Could not read what this browser keeps: ") + error.what(), window());
    }
    if (bundle.entries.empty())
        return std::make_unique<Notice>(
            "NOTHING TO EXPORT",
            "This browser keeps nothing for Kinetra-Lab yet: a setting is kept once you change it, a record "
            "once you play a round of Dotio.",
            window());
    const auto name = std::string(kinetra_lab::export_entry);
    if (!files.download(name, bundle.text))
        return std::make_unique<Notice>("NOT EXPORTED", "This browser refused the download of " + name + ".",
                                        window());
    std::string text = "Downloaded " + name + ": " + entries_text(bundle.entries.size()) + ", " +
                       size_text(bundle.text.size()) + ".";
    if (!bundle.skipped.empty())
        text += " Left out " + entries_text(bundle.skipped.size()) + " that a file of text cannot hold.";
    text += "\nOn another computer or in another browser, open Kinetra-Lab and choose IMPORT there.";
    return std::make_unique<Notice>("EXPORTED", std::move(text), window());
}

kinetra_lab::ImportResult import_file(kinetra_lab::Store &store, std::string_view text) {
    const auto document = nlohmann::json::parse(text, nullptr, false);
    const auto format = [&document]() -> std::string {
        if (!document.is_object())
            return {};
        const auto found = document.find("format");
        return found != document.end() && found->is_string() ? found->get<std::string>() : std::string();
    }();
    // The labs whose scene files IMPORT takes, by their envelope's format.
    struct SceneLab {
        std::string_view format, lab, title;
    };
    constexpr std::array scene_labs{SceneLab{demo::scene_format, demo::scene_lab, "Demo"},
                                    SceneLab{dotio::balance_format, dotio::scene_lab, "Dotio"}};
    const auto scene = std::ranges::find(scene_labs, format, &SceneLab::format);
    if (scene == scene_labs.end()) {
        if (format == kinetra_lab::export_format)
            return kinetra_lab::import_bundle(store, text);
        kinetra_lab::ImportResult refused;
        refused.message =
            "This is neither a Kinetra-Lab export nor a scene file of Demo or Dotio: nothing was "
            "imported.";
        return refused;
    }
    // A name of only blanks is no name: the scene is then "Scene", as one without a name.
    const auto found = document.find("name");
    const auto label =
        found != document.end() && found->is_string() &&
                found->get_ref<const std::string &>().find_first_not_of(" \t\n\r") != std::string::npos
            ? found->get<std::string>()
            : std::string("Scene");
    const auto [name, entry] = free_scene_entry(store, scene->lab, label);
    kinetra_lab::ImportResult result;
    if (!store.write(entry, text)) {
        result.full.push_back(entry);
        result.message = "This browser has no room for the scene " + name + ": nothing was imported.";
        return result;
    }
    result.status = kinetra_lab::ImportResult::Status::imported;
    result.added.push_back(entry);
    result.message = "Imported " + std::string(scene->title) + "'s scene " + name + " as " + entry +
                     ". It is kept in this browser; the launcher lists your own scenes in a later version.";
    return result;
}

ImportWait::ImportWait(std::shared_ptr<kinetra_lab::Store> store,
                       std::shared_ptr<kinetra_lab::PageFiles> files)
    : store_(std::move(store)), files_(std::move(files)) {
    if (!store_ || !files_)
        throw std::invalid_argument("An ImportWait needs a store and page files");
}

void ImportWait::advance(double, const kinetra::Input &input, kinetra::Camera2D &) {
    using kinetra::Key;
    if (leaving_)
        return;
    if (!result_) {
        std::string text;
        switch (files_->chosen(text)) {
        case kinetra_lab::PageFiles::Choice::waiting:
            leaving_ = input.hit(Key::escape);
            return;
        case kinetra_lab::PageFiles::Choice::cancelled:
            leaving_ = true;
            return;
        case kinetra_lab::PageFiles::Choice::chosen:
            try {
                result_ = import_file(*store_, text);
            } catch (const std::exception &error) {
                kinetra_lab::ImportResult failed;
                failed.message = std::string("Could not keep the file in this browser: ") + error.what();
                result_ = std::move(failed);
            }
            return;
        }
        return;
    }
    if (input.hit(Key::enter) || input.hit(Key::space) || input.hit(Key::escape) || input.clicked) {
        leaving_ = true;
        if (restarts())
            files_->restart();
    }
}

bool ImportWait::restarts() const {
    return result_ && !(result_->replaced.empty() && result_->added.empty());
}

std::string ImportWait::heading() const {
    if (!result_)
        return "IMPORT";
    return restarts() ? "IMPORTED" : "NOT IMPORTED";
}

std::string ImportWait::text() const {
    if (!result_)
        return "Choose " + std::string(kinetra_lab::export_entry) +
               " in the browser's window. What it holds replaces what this browser keeps under the same "
               "names. A scene file of Demo or Dotio is kept among that lab's scenes.";
    return result_->message + (restarts() ? "\nThe page starts again to use it." : "");
}

void ImportWait::render(kinetra::Runtime &runtime) {
    const char *footer = !result_     ? "Escape: back"
                         : restarts() ? "Enter or a click: start again"
                                      : "Enter, Escape or a click: back";
    draw_notice(runtime, heading(), text(), footer);
}

kinetra::SessionRequest ImportWait::request() const {
    return leaving_ ? kinetra::SessionRequest::configurations : kinetra::SessionRequest::none;
}

} // namespace launcher
