#pragma once

#include "kinetra_lab/storage.h"

#include <filesystem>
#include <fstream>
#include <ios>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace evo {

class FilmFile {
  public:
    explicit FilmFile(std::string name) : name_(std::move(name)), file_(kinetra_lab::utf8_path(name_)) {
        std::error_code unknown;
        const bool there = std::filesystem::exists(file_, unknown);
        out_.open(file_, std::ios::binary | std::ios::app);
        if (!out_)
            throw std::runtime_error("Cannot write " + name_);
        if (!there)
            made_ = std::filesystem::canonical(file_);
    }
    FilmFile(const FilmFile &) = delete;
    FilmFile &operator=(const FilmFile &) = delete;
    ~FilmFile() {
        out_.close();
        std::error_code ignored;
        if (!made_.empty())
            std::filesystem::remove(made_, ignored);
    }

    void write(std::string_view film) {
        std::error_code not_emptied, unknown;
        std::filesystem::resize_file(file_, 0, not_emptied);
        if (not_emptied && std::filesystem::is_regular_file(file_, unknown))
            throw std::runtime_error("Cannot write " + name_);
        out_ << film;
        out_.close();
        if (!out_)
            throw std::runtime_error("Cannot write " + name_);
        made_.clear();
    }

  private:
    std::string name_;
    std::filesystem::path file_, made_;
    std::ofstream out_;
};

}
