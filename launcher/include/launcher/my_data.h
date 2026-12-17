#pragma once
// MY DATA, the launcher's row for what it keeps between runs (SMB-M87/Kinetra-Lab#475, step 5;
// the user's pick for its look, O5, option C). On the desktop its page has one row, DATA FOLDER,
// that names the folder the run's store keeps its files in: a person copies that folder to move
// to another computer. In the web build, whose storage is no folder, it has EXPORT, a download of
// every entry as one bundle (kinetra_lab::export_bundle, kinetra-lab-data.json), and IMPORT, which
// takes such a file back through the browser's file picker and starts the page again with it.
// IMPORT also takes one scene file of Demo or Dotio, a friend's download, into that lab's
// `scenes/` (#502, step 6).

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

/// The name of MY DATA's row in the launcher's list, after the labs.
inline constexpr std::string_view my_data_name = "MY DATA";
/// MY DATA's configurations in the web build, in the order of its page's rows.
inline constexpr std::size_t my_data_export = 0, my_data_import = 1;

/// MY DATA's registration: with `options.page_files` (the web build) EXPORT and IMPORT over
/// `options.store`; without (the desktop) one DATA FOLDER row that only informs, by data_place().
kinetra::ApplicationRegistration my_data(const Options &options);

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
/// every lab reads its settings and records anew; otherwise it goes back to MY DATA's page.
/// Escape goes back while it waits, and so does a picker closed without a file.
class ImportWait final : public kinetra::Session {
  public:
    /// Waits for the file of `files`' last choose(), to import into `store`. Neither may be null.
    ImportWait(std::shared_ptr<kinetra_lab::Store> store, std::shared_ptr<kinetra_lab::PageFiles> files);

    /// While waiting: asks `files` for the file and imports it; Escape goes back. With the
    /// result: Enter, Space, Escape or a click leaves, starting the page again after an import.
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
