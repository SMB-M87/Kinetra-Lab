#pragma once

#include "launcher/applications.h"

#include "kinetra_lab/file_picker.h"
#include "kinetra_lab/storage.h"

#include <kinetra/runtime/launcher.h>
#include <kinetra/runtime/session.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace launcher {

inline constexpr std::size_t my_data_export = 0, my_data_import = 1, my_data_browser = 2;

class MyData : public std::enable_shared_from_this<MyData> {
  public:
    MyData(std::shared_ptr<kinetra_lab::Store> store, std::shared_ptr<kinetra_lab::PageFiles> files);

    [[nodiscard]] std::vector<kinetra::ActionRow> rows();
    [[nodiscard]] std::unique_ptr<kinetra::Session> take() { return std::move(pending_); }

  private:
    [[nodiscard]] std::unique_ptr<kinetra::Session> press(std::size_t row);

    std::shared_ptr<kinetra_lab::Store> store_;
    std::shared_ptr<kinetra_lab::PageFiles> files_;
    std::unique_ptr<kinetra::Session> pending_;
};

class WithMyData final : public kinetra::Session {
  public:
    WithMyData(std::unique_ptr<kinetra::Session> lab, std::shared_ptr<MyData> data);
    void advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) override;
    void render(kinetra::Runtime &runtime) override;
    std::string title() override { return lab_->title(); }
    kinetra::SessionRequest request() const override;
    bool close_on_escape() const override;
    [[nodiscard]] kinetra::Session *notice() const { return notice_.get(); }
    [[nodiscard]] kinetra::Session &lab() const { return *lab_; }

  private:
    std::unique_ptr<kinetra::Session> lab_;
    std::shared_ptr<MyData> data_;
    std::unique_ptr<kinetra::Session> notice_;
    std::optional<kinetra::FileAnswer> held_file_;
};

std::string kept_size(std::size_t bytes);

std::string browser_info(const kinetra_lab::Store &store);

std::string browser_text(const kinetra_lab::Store &store);

std::string data_place(const kinetra_lab::Store &store);

std::unique_ptr<kinetra::Session> export_data(const kinetra_lab::Store &store, kinetra_lab::PageFiles &files);

kinetra_lab::ImportResult import_file(kinetra_lab::Store &store, std::string_view text);

class ImportWait final : public kinetra::Session {
  public:
    ImportWait(std::shared_ptr<kinetra_lab::Store> store, std::shared_ptr<kinetra_lab::PageFiles> files,
               kinetra_lab::FilePicker picker);

    void advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) override;
    void render(kinetra::Runtime &runtime) override;
    std::string title() override { return std::string(kinetra::launcher_window_title); }
    kinetra::SessionRequest request() const override;
    bool close_on_escape() const override { return false; }

    [[nodiscard]] const std::optional<kinetra_lab::ImportResult> &result() const { return result_; }
    [[nodiscard]] std::string heading() const;
    [[nodiscard]] std::string text() const;

  private:
    [[nodiscard]] bool restarts() const;

    std::shared_ptr<kinetra_lab::Store> store_;
    std::shared_ptr<kinetra_lab::PageFiles> files_;
    kinetra_lab::FilePicker picker_;
    std::optional<kinetra_lab::ImportResult> result_;
    bool leaving_{false};
};

}
