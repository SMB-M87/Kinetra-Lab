#include "film_file.h"

#include "kinetra_lab/testing/temporary_path.h"

#include <doctest/doctest.h>

#ifdef __linux__
#include <sys/mman.h>
#endif
#ifndef _WIN32
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <array>
#include <csignal>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <ios>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

namespace fs = std::filesystem;

struct Folder {
    Folder() { fs::create_directories(path); }
    Folder(const Folder &) = delete;
    Folder &operator=(const Folder &) = delete;
    ~Folder() { fs::remove_all(path); }
    std::string name(std::string_view file) const { return (path / file).string(); }
    std::size_t files() const {
        return static_cast<std::size_t>(std::distance(fs::directory_iterator(path), {}));
    }

    fs::path path{kinetra_lab::testing::unique_temporary_path("evo-film")};
};

std::string text_of(const std::string &name) {
    std::ifstream in(name, std::ios::binary);
    REQUIRE(in);
    return {std::istreambuf_iterator<char>(in), {}};
}

void put(const std::string &name, std::string_view text) {
    std::ofstream(name, std::ios::binary) << text;
}

}

TEST_CASE("a film replaces the whole file of its name, a longer one too, and a new file stays (#647)") {
    const Folder folder;
    put(folder.name("old.gif"), "a film that is longer");
    for (const auto *name : {"old.gif", "new.gif"}) {
        evo::FilmFile(folder.name(name)).write("a film");
        CHECK(text_of(folder.name(name)) == "a film");
    }
    CHECK(folder.files() == 2);
}

TEST_CASE("without a film an old file keeps its bytes and a new file is gone (#647)") {
    const Folder folder;
    put(folder.name("old.gif"), "an old film");
    {
        const evo::FilmFile old(folder.name("old.gif")), fresh(folder.name("new.gif"));
        CHECK(text_of(folder.name("old.gif")) == "an old film");
    }
    CHECK(text_of(folder.name("old.gif")) == "an old film");
    CHECK(folder.files() == 1);
}

TEST_CASE("a film without a name, in a folder that is not there or in place of a folder is refused at once "
          "(#647)") {
    const Folder folder;
    for (const auto &name : {std::string{}, folder.name("absent/film.gif"), folder.path.string()}) {
        CAPTURE(name);
        CHECK_THROWS_WITH_AS(evo::FilmFile{name}, ("Cannot write " + name).c_str(), std::runtime_error);
    }
    CHECK(folder.files() == 0);
}

#ifndef _WIN32
TEST_CASE("a film goes through a link to its file, which keeps its other names and its mode (#647)") {
    const Folder folder;
    put(folder.name("film.gif"), "an old film");
    fs::permissions(folder.name("film.gif"), fs::perms::owner_read | fs::perms::owner_write);
    fs::create_hard_link(folder.name("film.gif"), folder.name("same.gif"));
    fs::create_symlink("film.gif", folder.name("link.gif"));
    evo::FilmFile(folder.name("link.gif")).write("a film");
    CHECK(fs::is_symlink(folder.name("link.gif")));
    CHECK(text_of(folder.name("same.gif")) == "a film");
    CHECK(fs::hard_link_count(folder.name("film.gif")) == 2);
    CHECK(fs::status(folder.name("film.gif")).permissions() ==
          (fs::perms::owner_read | fs::perms::owner_write));
    CHECK(folder.files() == 3);
}

TEST_CASE("a link to a file that is not there yet stays, with the film or without one (#647)") {
    const Folder folder;
    fs::create_symlink("film.gif", folder.name("link.gif"));
    {
        const evo::FilmFile unused(folder.name("link.gif"));
    }
    CHECK(fs::is_symlink(folder.name("link.gif")));
    CHECK(folder.files() == 1);
    evo::FilmFile(folder.name("link.gif")).write("a film");
    CHECK(fs::is_symlink(folder.name("link.gif")));
    CHECK(text_of(folder.name("film.gif")) == "a film");
}

TEST_CASE("a film goes into a pipe in one piece, and the pipe stays (#647)") {
    const Folder folder;
    const auto name = folder.name("pipe.gif");
    REQUIRE(mkfifo(name.c_str(), 0600) == 0);
    const int reader = open(name.c_str(), O_RDONLY | O_NONBLOCK);
    REQUIRE(reader >= 0);
    evo::FilmFile(name).write("a film");
    std::array<char, 16> bytes{};
    const auto count = read(reader, bytes.data(), bytes.size());
    close(reader);
    REQUIRE(count == 6);
    CHECK(std::string_view(bytes.data(), 6) == "a film");
    CHECK(fs::is_fifo(name));
}

TEST_CASE("a new file that can't hold its film is gone again (#647)") {
    const Folder folder;
    rlimit before{};
    REQUIRE(getrlimit(RLIMIT_FSIZE, &before) == 0);
    auto small = before;
    small.rlim_cur = 3;
    auto *const handler = std::signal(SIGXFSZ, SIG_IGN);
    REQUIRE(setrlimit(RLIMIT_FSIZE, &small) == 0);
    bool refused = false;
    try {
        evo::FilmFile(folder.name("new.gif")).write("a film");
    } catch (const std::runtime_error &) {
        refused = true;
    }
    const bool restored = setrlimit(RLIMIT_FSIZE, &before) == 0;
    std::signal(SIGXFSZ, handler);
    REQUIRE(restored);
    CHECK(refused);
    CHECK(folder.files() == 0);
}
#endif

#ifdef __linux__
TEST_CASE("an old film that can't be emptied keeps its bytes, and the new one is refused (#647)") {
    const int file = memfd_create("evo-film", MFD_ALLOW_SEALING);
    REQUIRE(file >= 0);
    REQUIRE(write(file, "an old film", 11) == 11);
    REQUIRE(fcntl(file, F_ADD_SEALS, F_SEAL_SHRINK) == 0);
    const auto name = "/proc/self/fd/" + std::to_string(file);
    CHECK_THROWS_WITH_AS(evo::FilmFile(name).write("a film"), ("Cannot write " + name).c_str(),
                         std::runtime_error);
    CHECK(text_of(name) == "an old film");
    close(file);
}
#endif
