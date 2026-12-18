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

/// The text of DATA FOLDER's notice.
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

MyData::MyData(std::shared_ptr<kinetra_lab::Store> store, std::shared_ptr<kinetra_lab::PageFiles> files)
    : store_(std::move(store)), files_(std::move(files)) {
    if (!store_)
        throw std::invalid_argument("MY DATA needs the run's store");
}

std::vector<kinetra::ActionRow> MyData::rows() {
    // A press leaves its notice for take(); a row that outlives its MyData does nothing.
    const auto pressed = [self = weak_from_this()](std::size_t row) {
        return [self, row] {
            if (const auto data = self.lock())
                data->pending_ = data->press(row);
        };
    };
    if (files_)
        return {{.label = "EXPORT", .on_press = pressed(my_data_export), .info = "TO A FILE"},
                {.label = "IMPORT", .on_press = pressed(my_data_import), .info = "FROM A FILE"}};
    // The folder's path; a memory store keeps nothing, which the press explains.
    const bool folder = dynamic_cast<const kinetra_lab::FolderStore *>(store_.get()) != nullptr;
    return {
        {.label = "DATA FOLDER", .on_press = pressed(0), .info = folder ? data_place(*store_) : "NOT KEPT"}};
}

std::unique_ptr<kinetra::Session> MyData::press(std::size_t row) {
    if (!files_)
        return std::make_unique<Notice>("DATA FOLDER", folder_text(*store_), window());
    if (row == my_data_export)
        return export_data(*store_, *files_);
    // In the frame of the click or key that pressed IMPORT, as the browser demands.
    files_->choose();
    return std::make_unique<ImportWait>(store_, files_);
}

WithMyData::WithMyData(std::unique_ptr<kinetra::Session> lab, std::shared_ptr<MyData> data)
    : lab_(std::move(lab)), data_(std::move(data)) {
    if (!lab_ || !data_)
        throw std::invalid_argument("WithMyData needs a lab session and MY DATA");
}

void WithMyData::advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) {
    if (notice_) {
        notice_->advance(elapsed, input, camera);
        // A notice asks only to leave: back to the lab, whose panel is still open.
        if (notice_->request() != kinetra::SessionRequest::none)
            notice_.reset();
        return;
    }
    lab_->advance(elapsed, input, camera);
    notice_ = data_->take();
}

void WithMyData::render(kinetra::Runtime &runtime) {
    if (notice_)
        notice_->render(runtime);
    else
        lab_->render(runtime);
}

kinetra::SessionRequest WithMyData::request() const {
    return notice_ ? kinetra::SessionRequest::none : lab_->request();
}

bool WithMyData::close_on_escape() const {
    return notice_ ? notice_->close_on_escape() : lab_->close_on_escape();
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
            leaving_ = input.hit(Key::escape) || input.hit(Key::pad_b);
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
    if (input.hit(Key::enter) || input.hit(Key::space) || input.hit(Key::escape) || input.hit(Key::pad_a) ||
        input.hit(Key::pad_b) || input.clicked) {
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
