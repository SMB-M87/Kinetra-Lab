#include "launcher/my_data.h"

#include "launcher/notice.h"

#include "demo/presentation/scene_file.h"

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

std::string window() {
    return std::string(kinetra::launcher_window_title);
}

kinetra_lab::ImportResult not_imported(std::string message) {
    kinetra_lab::ImportResult result;
    result.message = std::move(message);
    return result;
}

std::string entries_text(std::size_t count) {
    return std::to_string(count) + (count == 1 ? " entry" : " entries");
}

std::string size_text(std::size_t bytes) {
    if (bytes < 1024)
        return std::to_string(bytes) + (bytes == 1 ? " byte" : " bytes");
    char text[32];
    std::snprintf(text, sizeof text, "%.1f KB", static_cast<double>(bytes) / 1024.0);
    return text;
}

std::string kept_size(std::size_t bytes) {
    constexpr std::size_t kilobyte = 1024, megabyte = kilobyte * kilobyte;
    const auto kilobytes = (bytes + kilobyte - 1) / kilobyte;
    if (kilobytes < kilobyte)
        return std::to_string(kilobytes) + " KB";
    char text[32];
    std::snprintf(text, sizeof text, "%.1f MB", static_cast<double>(bytes) / static_cast<double>(megabyte));
    return text;
}

std::optional<kinetra_lab::Keeping> browser_keeping(const kinetra_lab::Store &store) {
    if (dynamic_cast<const kinetra_lab::MemoryStore *>(&store))
        return std::nullopt;
    const auto *web = dynamic_cast<const kinetra_lab::WebStore *>(&store);
    return web ? web->keeping() : kinetra_lab::Keeping::unknown;
}

kinetra_lab::FileWanted import_wanted() {
    constexpr std::size_t largest = 64 * kinetra_lab::budgets::megabyte;
    return {"Import into Kinetra-Lab", {{"Kinetra-Lab data", {"json"}, "application/json"}}, largest};
}

std::string folder_text(const kinetra_lab::Store &store) {
    if (dynamic_cast<const kinetra_lab::FolderStore *>(&store))
        return "Your settings, Dotio's records and your scene files are files in\n" + data_place(store) +
               "\nTo take them to another computer, copy that folder to the same place there. To forget one, "
               "delete its file: the launcher then starts without it.";
    return "Your settings, Dotio's records and your scene files are kept in " + data_place(store) + ".";
}

}

std::string browser_info(const kinetra_lab::Store &store) {
    const auto keeping = browser_keeping(store);
    if (!keeping)
        return "KEEPS NOTHING. EXPORT KEEPS A COPY.";
    const auto size = " (" + kept_size(kinetra_lab::kept_bytes(store)) + ")";
    if (*keeping == kinetra_lab::Keeping::kept)
        return "KEEPS IT" + size;
    return "MAY CLEAR WHAT IT KEEPS" + size + ". EXPORT KEEPS A COPY.";
}

std::string browser_text(const kinetra_lab::Store &store) {
    const auto keeping = browser_keeping(store);
    if (!keeping)
        return "This page keeps nothing in the browser: your settings, Dotio's records and your scene files "
               "are gone when the page closes.\nEXPORT keeps a copy in a file; IMPORT takes it into a "
               "browser "
               "that keeps them.";
    const auto kept = "Your settings, Dotio's records and your scene files take " +
                      kept_size(kinetra_lab::kept_bytes(store)) + " in this browser. ";
    const std::string copy = "\nEXPORT keeps a copy in a file; IMPORT takes it back, here or elsewhere.";
    switch (*keeping) {
    case kinetra_lab::Keeping::kept:
        return kept + "It has agreed to keep them; they go only when you clear this site's data yourself." +
               copy;
    case kinetra_lab::Keeping::may_clear:
        return kept +
               "It may clear them when it runs short of space or when you stay away for a while. Coming back "
               "often, or adding the page to your home screen, can make it keep them." +
               copy;
    case kinetra_lab::Keeping::unknown:
        break;
    }
    return kept + "It has not said yet whether it keeps them, so it may clear them." + copy;
}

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
    const auto pressed = [self = weak_from_this()](std::size_t row) {
        return [self, row] {
            if (const auto data = self.lock())
                data->pending_ = data->press(row);
        };
    };
    if (files_)
        return {
            {.label = "EXPORT", .on_press = pressed(my_data_export), .info = "TO A FILE"},
            {.label = "IMPORT", .on_press = pressed(my_data_import), .info = "FROM A FILE"},
            {.label = "THIS BROWSER", .on_press = pressed(my_data_browser), .info = browser_info(*store_)}};
    const bool folder = dynamic_cast<const kinetra_lab::FolderStore *>(store_.get()) != nullptr;
    return {
        {.label = "DATA FOLDER", .on_press = pressed(0), .info = folder ? data_place(*store_) : "NOT KEPT"}};
}

std::unique_ptr<kinetra::Session> MyData::press(std::size_t row) {
    if (!files_)
        return std::make_unique<Notice>("DATA FOLDER", folder_text(*store_), window());
    if (row == my_data_export)
        return export_data(*store_, *files_);
    if (row == my_data_browser)
        return std::make_unique<Notice>("THIS BROWSER", browser_text(*store_), window());
    kinetra_lab::FilePicker picker(import_wanted(), files_);
    picker.ask();
    return std::make_unique<ImportWait>(store_, files_, std::move(picker));
}

WithMyData::WithMyData(std::unique_ptr<kinetra::Session> lab, std::shared_ptr<MyData> data)
    : lab_(std::move(lab)), data_(std::move(data)) {
    if (!lab_ || !data_)
        throw std::invalid_argument("WithMyData needs a lab session and MY DATA");
}

void WithMyData::advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) {
    if (notice_) {
        if (input.file)
            held_file_ = input.file;
        notice_->advance(elapsed, input, camera);
        if (notice_->request() != kinetra::SessionRequest::none)
            notice_.reset();
        return;
    }
    if (const auto held = std::exchange(held_file_, std::nullopt); held && !input.file) {
        auto with_file = input;
        with_file.file = held;
        lab_->advance(elapsed, with_file, camera);
    } else {
        lab_->advance(elapsed, input, camera);
    }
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
    if (kinetra_lab::hand_out({name, bundle.text, "application/json"}, {&files}).refused)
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
    struct SceneLab {
        std::string_view format, lab, title;
    };
    constexpr std::array scene_labs{SceneLab{demo::scene_format, demo::scene_lab, "Demo"}};
    const auto scene = std::ranges::find(scene_labs, format, &SceneLab::format);
    if (scene == scene_labs.end()) {
        if (format == kinetra_lab::export_format)
            return kinetra_lab::import_bundle(store, text);
        return not_imported(
            "This is neither a Kinetra-Lab export nor a scene file of Demo: nothing was imported.");
    }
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
                       std::shared_ptr<kinetra_lab::PageFiles> files, kinetra_lab::FilePicker picker)
    : store_(std::move(store)), files_(std::move(files)), picker_(std::move(picker)) {
    if (!store_ || !files_)
        throw std::invalid_argument("An ImportWait needs a store and page files");
}

void ImportWait::advance(double, const kinetra::Input &input, kinetra::Camera2D &) {
    using kinetra::Key;
    if (leaving_)
        return;
    if (!result_) {
        using State = kinetra_lab::TakenIn::State;
        const auto taken = picker_.take(input);
        switch (taken.state) {
        case State::waiting:
            leaving_ = input.hit(Key::escape) || input.hit(Key::pad_b);
            return;
        case State::cancelled:
            leaving_ = true;
            return;
        case State::chosen:
            try {
                result_ = import_file(*store_, taken.bytes);
            } catch (const std::exception &error) {
                result_ =
                    not_imported(std::string("Could not keep the file in this browser: ") + error.what());
            }
            return;
        case State::too_large:
        case State::failed:
            result_ = not_imported(taken.refusal + " Nothing was imported.");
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
               "names. A scene file of Demo is kept among Demo's scenes.";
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

}
