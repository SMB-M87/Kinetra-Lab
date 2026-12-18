#pragma once
// MY DATA, what the launcher keeps between runs (SMB-M87/Kinetra-Lab#475, step 5), as rows of every
// lab's settings panel (#937, step 3b). On the desktop it is one row, DATA FOLDER, that names the
// folder the run's store keeps its files in: a person copies that folder to move to another
// computer. In the web build, whose storage is no folder, it is EXPORT, a download of every entry
// as one bundle (kinetra_lab::export_bundle, kinetra-lab-data.json), and IMPORT, which takes such a
// file back through the browser's file picker and starts the page again with it. IMPORT also takes
// one scene file of Demo or Dotio, a friend's download, into that lab's `scenes/` (#502, step 6).
// A press leaves a notice (Notice, ImportWait) that WithMyData shows over the lab's session.

#include "launcher/applications.h"

#include "kinetra_lab/storage.h"

#include <kinetra/runtime/launcher.h>
#include <kinetra/runtime/session.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace launcher {

/// MY DATA's rows in the web build, in the order of the settings panel.
inline constexpr std::size_t my_data_export = 0, my_data_import = 1;

/// MY DATA of one run: its rows for the settings panel of every lab (GuideMemory::data_rows), and
/// the notice a press of one leaves, which WithMyData takes and shows. One notice waits at a time,
/// for every lab of the run: the launcher runs one session at a time, and that session's wrapper
/// takes it in the frame of the press. Made with std::make_shared:
/// its rows reach it through a weak pointer, and do nothing once it is gone.
class MyData : public std::enable_shared_from_this<MyData> {
  public:
    /// MY DATA over `store`: with `files` (the web build, Options::page_files) EXPORT and IMPORT,
    /// without (the desktop) DATA FOLDER. Throws std::invalid_argument without a store.
    MyData(std::shared_ptr<kinetra_lab::Store> store, std::shared_ptr<kinetra_lab::PageFiles> files);

    /// The settings panel's action rows: EXPORT and IMPORT (my_data_export, my_data_import), or one
    /// DATA FOLDER row whose text names the data folder (data_place()). A press acts in the frame of
    /// the press, as the browser's file picker demands, and leaves its notice for take().
    [[nodiscard]] std::vector<kinetra::ActionRow> rows();
    /// The notice the latest press left, once: what EXPORT did (export_data()), IMPORT waiting for
    /// its file (ImportWait), or the DATA FOLDER notice; null when no press is waiting.
    [[nodiscard]] std::unique_ptr<kinetra::Session> take() { return std::move(pending_); }

  private:
    /// What a press of row `row` does, and the notice it leaves.
    [[nodiscard]] std::unique_ptr<kinetra::Session> press(std::size_t row);

    std::shared_ptr<kinetra_lab::Store> store_;
    std::shared_ptr<kinetra_lab::PageFiles> files_;
    std::unique_ptr<kinetra::Session> pending_;
};

/// A lab's session with MY DATA's notices over it: after each frame of the lab, it takes the notice
/// a press in the settings panel left (MyData::take) and runs it in the lab's place until the notice
/// asks to leave; the lab, its settings panel still open, then runs on. Its title stays the lab's.
class WithMyData final : public kinetra::Session {
  public:
    /// `lab` with the notices of `data`. Neither may be null.
    WithMyData(std::unique_ptr<kinetra::Session> lab, std::shared_ptr<MyData> data);
    void advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) override;
    void render(kinetra::Runtime &runtime) override;
    std::string title() override { return lab_->title(); }
    /// The lab's request; none while a notice shows.
    kinetra::SessionRequest request() const override;
    /// The notice's while one shows, so Escape leaves it; the lab's otherwise.
    bool close_on_escape() const override;
    /// The notice showing, or null.
    [[nodiscard]] kinetra::Session *notice() const { return notice_.get(); }
    /// The lab's session.
    [[nodiscard]] kinetra::Session &lab() const { return *lab_; }

  private:
    std::unique_ptr<kinetra::Session> lab_;
    std::shared_ptr<MyData> data_;
    std::unique_ptr<kinetra::Session> notice_;
};

/// Where `store` keeps a person's data, in words for a person: the data folder's path, or that a
/// memory store keeps nothing past the run, or the browser's storage.
std::string data_place(const kinetra_lab::Store &store);

/// What EXPORT shows once the browser has the download, or why it has none: the bundle of every
/// entry of `store`, handed to `files` as kinetra_lab::export_entry.
std::unique_ptr<kinetra::Session> export_data(const kinetra_lab::Store &store, kinetra_lab::PageFiles &files);

/// What IMPORT does with the text of the chosen file: an export bundle goes through
/// kinetra_lab::import_bundle(); a scene file of Demo (`demo.scene`) or Dotio (`dotio.balance`) is
/// written as it is under that lab's `scenes/`, at free_scene_entry() of its envelope's name, so it
/// never replaces a person's file and its problems, if any, show where the lab lists it. Any other
/// text is refused, and a store without room keeps nothing (`full`). Throws what the store throws
/// when it cannot read or write for another reason than room.
kinetra_lab::ImportResult import_file(kinetra_lab::Store &store, std::string_view text);

/// IMPORT, after it opened the browser's file picker: waits for the file, imports it into the
/// store, and says what it did. When something was imported, leaving starts the page again, so
/// every lab reads its settings and records anew; otherwise it goes back to the lab (WithMyData).
/// Escape or the gamepad's B goes back while it waits, and so does a picker closed without a file.
class ImportWait final : public kinetra::Session {
  public:
    /// Waits for the file of `files`' last choose(), to import into `store`. Neither may be null.
    ImportWait(std::shared_ptr<kinetra_lab::Store> store, std::shared_ptr<kinetra_lab::PageFiles> files);

    /// While waiting: asks `files` for the file and imports it; Escape or B goes back. With the
    /// result: Enter, Space, Escape, A, B or a click leaves, starting the page again after an import.
    void advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) override;
    /// A notice that says to choose the file, then what the import did.
    void render(kinetra::Runtime &runtime) override;
    std::string title() override { return std::string(kinetra::launcher_window_title); }
    kinetra::SessionRequest request() const override;
    /// Escape goes back to the page instead of closing the window.
    bool close_on_escape() const override { return false; }

    /// What the import did, once the file came.
    [[nodiscard]] const std::optional<kinetra_lab::ImportResult> &result() const { return result_; }
    /// The notice's heading and text as render() draws them.
    [[nodiscard]] std::string heading() const;
    [[nodiscard]] std::string text() const;

  private:
    /// Whether the import wrote an entry, so leaving starts the page again.
    [[nodiscard]] bool restarts() const;

    std::shared_ptr<kinetra_lab::Store> store_;
    std::shared_ptr<kinetra_lab::PageFiles> files_;
    std::optional<kinetra_lab::ImportResult> result_;
    bool leaving_{false};
};

} // namespace launcher
