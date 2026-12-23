#include "kinetra_lab/gif_button.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/storage.h"
#include "launcher/alone.h"
#include "launcher/applications.h"
#include "launcher/gif.h"

#include <kinetra/film/gif.h>
#include <kinetra/runtime/session.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/ui/theme.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using launcher::GifNote;
using launcher::GifSaver;

namespace {
constexpr int width = 16, height = 9;
constexpr double rate = 12.5;

struct TemporaryFolder {
    fs::path path;
    TemporaryFolder()
        : path(fs::temp_directory_path() /
               ("kinetra-lab-gif-" +
                std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))) {
        fs::create_directories(path);
    }
    ~TemporaryFolder() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
    TemporaryFolder(const TemporaryFolder &) = delete;
    TemporaryFolder &operator=(const TemporaryFolder &) = delete;

    [[nodiscard]] std::shared_ptr<kinetra_lab::Store> store() const {
        return std::make_shared<kinetra_lab::FolderStore>(path);
    }
    [[nodiscard]] std::vector<fs::path> gifs() const {
        std::vector<fs::path> found;
        if (fs::is_directory(path / "gifs"))
            for (const auto &entry : fs::directory_iterator(path / "gifs"))
                found.push_back(entry.path());
        std::ranges::sort(found);
        return found;
    }
};

struct FakePage final : kinetra_lab::PageFiles {
    bool allows{true};
    std::string name{}, bytes{}, type{};
    int downloads{};

    bool download(std::string_view file_name, std::string_view content,
                  std::string_view media_type) override {
        ++downloads;
        name = file_name;
        bytes = content;
        type = media_type;
        return allows;
    }
    void choose(const kinetra_lab::FileWanted &) override {}
    kinetra_lab::TakenIn chosen() override { return {}; }
    void restart() override {}
};

struct SilentLab final : kinetra::Session {
    int steps{};
    void advance(double, const kinetra::Input &, kinetra::Camera2D &) override { ++steps; }
    void render(kinetra::Runtime &) override {}
    std::string title() override { return "Silent"; }
};

kinetra::KeptFrames frames(std::size_t count, int seed = 1) {
    kinetra::KeptFrames kept;
    for (std::size_t frame = 0; frame < count; ++frame) {
        std::vector<std::uint8_t> rgba;
        for (int at = 0; at < width * height; ++at)
            for (const int channel : {3, 5, 7, 0})
                rgba.push_back(channel == 0
                                   ? 255
                                   : static_cast<std::uint8_t>(
                                         (at * channel * seed + static_cast<int>(frame) * 11) % 256));
        kept.push_back(std::make_shared<const kinetra::KeptFrame>(width, height, rgba));
    }
    return kept;
}

std::string content(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

struct ReadGif {
    int width{}, height{};
    std::vector<int> delays{};
    std::size_t images{};
    bool whole{};
};

ReadGif read_gif(const std::string &bytes) {
    const auto byte = [&](std::size_t at) {
        return static_cast<int>(static_cast<unsigned char>(bytes.at(at)));
    };
    const auto word = [&](std::size_t at) { return byte(at) + 256 * byte(at + 1); };
    const auto table = [](int flags) {
        return (flags & 0x80) != 0 ? std::size_t{3} << static_cast<unsigned>((flags & 7) + 1)
                                   : std::size_t{0};
    };
    constexpr std::size_t header = 13, image_head = 10;
    REQUIRE(bytes.substr(0, 6) == "GIF89a");
    ReadGif gif{.width = word(6), .height = word(8)};
    std::size_t at = header + table(byte(10));
    const auto skip_blocks = [&] {
        while (byte(at) != 0)
            at += static_cast<std::size_t>(byte(at)) + 1;
        ++at;
    };
    while (byte(at) != 0x3B) {
        if (byte(at) == 0x21) {
            if (byte(at + 1) == 0xF9)
                gif.delays.push_back(word(at + 4));
            at += 2;
        } else {
            REQUIRE(byte(at) == 0x2C);
            ++gif.images;
            at += image_head + table(byte(at + 9)) + 1;
        }
        skip_blocks();
    }
    gif.whole = at + 1 == bytes.size();
    return gif;
}

std::chrono::system_clock::time_point moment(int second = 0) {
    using namespace std::chrono;
    return sys_days{year{2026} / December / 22} + hours{16} + minutes{15} + seconds{second};
}

GifNote finish(GifSaver &saver) {
    constexpr int most = 1000;
    for (int turn = 0; turn < most; ++turn)
        if (auto note = saver.write_frame())
            return *note;
    throw std::runtime_error("The GIF never finished");
}
}

TEST_CASE("one press writes one whole GIF of every kept frame, a frame at a time (#498)") {
    const TemporaryFolder folder;
    GifSaver saver({folder.store(), nullptr, "evo", {}}, rate);
    REQUIRE(saver.keeps());
    const auto begun = saver.start(frames(25), moment());
    CHECK(begun.kind == GifNote::Kind::saving);
    CHECK(begun.title == "Saving the last 2 seconds");
    for (int written = 1; written < 25; ++written) {
        CHECK_FALSE(saver.write_frame());
        CHECK(folder.gifs().empty());
    }
    const auto note = saver.write_frame();
    REQUIRE(note);
    CHECK(note->kind == GifNote::Kind::saved);
    CHECK(note->title == "Last 2 seconds saved as a GIF");
    CHECK_FALSE(saver.busy());
    CHECK_FALSE(saver.write_frame());
    const auto files = folder.gifs();
    REQUIRE(files.size() == 1);
    const auto name = files.front().filename().string();
    CHECK(name == kinetra_lab::time_stamp(moment()) + "-evo.gif");
    CHECK(note->text.find(name) != std::string::npos);
    const auto gif = read_gif(content(files.front()));
    CHECK(gif.width == width);
    CHECK(gif.height == height);
    CHECK(gif.images == 25);
    CHECK(gif.delays == std::vector<int>(25, 8));
    CHECK(gif.whole);
}

TEST_CASE("a press while a GIF is being written says so and starts no second one (#498)") {
    const TemporaryFolder folder;
    GifSaver saver({folder.store(), nullptr, "demo", {}}, rate);
    static_cast<void>(saver.start(frames(5), moment()));
    CHECK_FALSE(saver.write_frame());
    const auto again = saver.start(frames(9), moment(1));
    CHECK(again.kind == GifNote::Kind::saving);
    CHECK(again.title == "Still saving");
    CHECK(finish(saver).kind == GifNote::Kind::saved);
    REQUIRE(folder.gifs().size() == 1);
    CHECK(read_gif(content(folder.gifs().front())).images == 5);
}

TEST_CASE("two GIFs of the same second both stay (#498)") {
    const TemporaryFolder folder;
    GifSaver saver({folder.store(), nullptr, "demo", {}}, rate);
    for (const std::size_t count : {3U, 4U}) {
        static_cast<void>(saver.start(frames(count), moment()));
        CHECK(finish(saver).kind == GifNote::Kind::saved);
    }
    CHECK(folder.gifs().size() == 2);
}

TEST_CASE("the note shortens the home folder to ~, and only that folder (#498)") {
    const TemporaryFolder folder;
    const auto said = [&](const fs::path &home) {
        GifSaver saver({folder.store(), nullptr, "demo", home}, rate);
        static_cast<void>(saver.start(frames(2), moment()));
        return finish(saver).text;
    };
    const auto rest = (fs::path("~") / folder.path.filename() / "gifs").make_preferred().string();
    CHECK(said(folder.path.parent_path()).starts_with(rest));
    const auto whole = (folder.path / "gifs").make_preferred().string();
    CHECK(said({}).starts_with(whole));
    CHECK(said(folder.path / "elsewhere").starts_with(whole));
    CHECK(said(folder.path.string().substr(0, folder.path.string().size() - 1)).starts_with(whole));
}

TEST_CASE("the newest GIFs stay within the budget, the one just saved always (#498)") {
    const TemporaryFolder folder;
    fs::create_directories(folder.path / "gifs");
    for (std::size_t old = 0; old < kinetra_lab::budgets::gifs_kept; ++old) {
        const auto file = folder.path / "gifs" / ("20990101-0000" + std::to_string(10 + old) + "-evo.gif");
        std::ofstream(file, std::ios::binary) << "old";
        fs::last_write_time(file, fs::file_time_type::clock::now() + std::chrono::hours(1));
    }
    GifSaver saver({folder.store(), nullptr, "demo", {}}, rate);
    static_cast<void>(saver.start(frames(3), moment()));
    const auto note = finish(saver);
    CHECK(note.kind == GifNote::Kind::saved);
    const auto files = folder.gifs();
    CHECK(files.size() == kinetra_lab::budgets::gifs_kept);
    CHECK(std::ranges::count_if(files, [](const fs::path &file) {
              return file.filename().string().ends_with("-demo.gif");
          }) == 1);
}

TEST_CASE("a GIF that cannot be saved says why and leaves no file (#498)") {
    const TemporaryFolder folder;
    SUBCASE("no frame was kept yet") {
        GifSaver saver({folder.store(), nullptr, "demo", {}}, rate);
        const auto note = saver.start({}, moment());
        CHECK(note.kind == GifNote::Kind::refused);
        CHECK(note.text == "There is nothing to save yet. Try again in a moment.");
        CHECK_FALSE(saver.busy());
    }
    SUBCASE("it grows larger than the budget") {
        GifSaver saver({folder.store(), nullptr, "demo", {}}, rate, 200);
        static_cast<void>(saver.start(frames(20), moment()));
        const auto note = finish(saver);
        CHECK(note.kind == GifNote::Kind::refused);
        CHECK(note.text.find("grew larger") != std::string::npos);
        CHECK_FALSE(saver.busy());
    }
    SUBCASE("a file stands where the folder should be") {
        std::ofstream(folder.path / "gifs") << "in the way";
        GifSaver saver({folder.store(), nullptr, "demo", {}}, rate);
        static_cast<void>(saver.start(frames(3), moment()));
        const auto note = finish(saver);
        CHECK(note.kind == GifNote::Kind::refused);
        CHECK(note.title == "GIF not saved");
        CHECK_FALSE(note.text.empty());
        CHECK(content(folder.path / "gifs") == "in the way");
    }
    SUBCASE("the run keeps nothing") {
        GifSaver saver({std::make_shared<kinetra_lab::MemoryStore>(), nullptr, "demo", {}}, rate);
        CHECK_FALSE(saver.keeps());
        const auto note = saver.start(frames(3), moment());
        CHECK(note.kind == GifNote::Kind::refused);
        CHECK(note.text.find("--data memory") != std::string::npos);
        CHECK_FALSE(saver.busy());
    }
    CHECK(folder.gifs().empty());
}

TEST_CASE("in a browser the GIF goes to the downloads, and a refusal is said (#498)") {
    const auto page = std::make_shared<FakePage>();
    GifSaver saver({std::make_shared<kinetra_lab::MemoryStore>(), page, "reversi", {}}, rate);
    CHECK(saver.keeps());
    static_cast<void>(saver.start(frames(13), moment()));
    const auto note = finish(saver);
    CHECK(note.kind == GifNote::Kind::saved);
    CHECK(note.title == "Last second downloaded");
    CHECK(note.text.find("Look in your downloads.") != std::string::npos);
    CHECK(page->type == "image/gif");
    CHECK(page->name == kinetra_lab::time_stamp(moment()) + "-reversi.gif");
    CHECK(read_gif(page->bytes).images == 13);

    page->allows = false;
    static_cast<void>(saver.start(frames(13), moment()));
    CHECK(finish(saver).kind == GifNote::Kind::refused);
    CHECK(page->downloads == 2);
}

TEST_CASE("the note fits beside its margins and below the top bar, from a phone to a desktop (#498)") {
    const auto &theme = kinetra::ui::default_theme();
    const GifNote note{GifNote::Kind::saved, "Last 10 seconds saved as a GIF",
                       "/home/somebody/.local/share/kinetra-lab/gifs/20261222-161502-evo.gif, 480 KB"};
    for (const auto viewport : {kinetra::Vec2{320, 568}, kinetra::Vec2{360, 640}, kinetra::Vec2{844, 390},
                                kinetra::Vec2{1280, 720}, kinetra::Vec2{2560, 1440}}) {
        CAPTURE(viewport.x);
        const auto layout = launcher::gif_note_layout(theme, viewport, note);
        CHECK(layout.panel.corner.x >= 8);
        CHECK(layout.panel.right() <= viewport.x - 8);
        CHECK(layout.panel.corner.y >= kinetra::SettingsOverlay::toolbar_height);
        CHECK(layout.panel.bottom() <= viewport.y / 2);
        CHECK(layout.mark.right() < layout.title.x);
        REQUIRE_FALSE(layout.lines.empty());
        for (const auto &line : layout.lines)
            CHECK(layout.title.x +
                      kinetra::ui::text_width(theme, kinetra::ui::TextRole::small, line) * layout.scale <=
                  layout.panel.right());
    }
}

TEST_CASE("the wrapper takes the button's press once and hands every step to the lab (#498)") {
    const TemporaryFolder folder;
    const auto press = std::make_shared<kinetra_lab::GifPress>();
    auto silent = std::make_unique<SilentLab>();
    const auto &lab = *silent;
    launcher::WithGif session(std::move(silent), {folder.store(), nullptr, "demo", {}}, press);
    kinetra::Camera2D camera;
    press->ask();
    session.advance(0.1, {}, camera);
    CHECK_FALSE(press->take());
    CHECK(lab.steps == 1);
    CHECK(session.title() == "Silent");
    CHECK_FALSE(session.note());
    CHECK(&session.lab() == &lab);
    CHECK_THROWS_AS(launcher::WithGif(nullptr, {folder.store(), nullptr, "demo", {}}, press),
                    std::invalid_argument);
    CHECK_THROWS_AS(
        launcher::WithGif(std::make_unique<SilentLab>(), {folder.store(), nullptr, "demo", {}}, nullptr),
        std::invalid_argument);
}

TEST_CASE("a lab gets the wrapper only in a run that has the button (#498)") {
    launcher::Options options{.seed = 42};
    CHECK(dynamic_cast<SilentLab *>(
        launcher::with_gif(std::make_unique<SilentLab>(), launcher::Variant::demo, options).get()));
    options.gif = std::make_shared<kinetra_lab::GifPress>();
    CHECK(dynamic_cast<launcher::WithGif *>(
        launcher::with_gif(std::make_unique<SilentLab>(), launcher::Variant::demo, options).get()));
    options.guide = std::make_shared<kinetra_lab::GuideMemory>();
    CHECK_FALSE(dynamic_cast<launcher::WithGif *>(
        launcher::with_gif(std::make_unique<SilentLab>(), launcher::Variant::demo, options).get()));
}

TEST_CASE("every lab started alone has the wrapper, at its first start and at a later one (#498)") {
    using launcher::Variant;
    for (const auto variant : {Variant::demo, Variant::dotio, Variant::i4sim, Variant::evo, Variant::reversi,
                               Variant::skatepark}) {
        CAPTURE(static_cast<int>(variant));
        const auto store = std::make_shared<kinetra_lab::MemoryStore>();
        const launcher::Options options{
            .seed = 42, .guide = kinetra_lab::window_guide_memory(store, "lab"), .store = store};
        auto alone = launcher::alone(variant, options, std::make_unique<SilentLab>());
        REQUIRE(alone.size() == 1);
        kinetra::Camera2D camera;
        const auto first = alone.front().create(camera, 0);
        const auto *wrapped = dynamic_cast<launcher::WithGif *>(first.get());
        REQUIRE(wrapped);
        CHECK(dynamic_cast<SilentLab *>(&wrapped->lab()));
        const auto later = alone.front().create(camera, 0);
        CHECK(dynamic_cast<launcher::WithGif *>(later.get()));
    }
}

namespace {
struct LeavingLab final : kinetra::Session {
    kinetra::SessionRequest wanted{kinetra::SessionRequest::none};
    bool closes{true};
    void advance(double, const kinetra::Input &, kinetra::Camera2D &) override {}
    void render(kinetra::Runtime &) override {}
    std::string title() override { return "Leaving"; }
    kinetra::SessionRequest request() const override { return wanted; }
    bool close_on_escape() const override { return closes; }
};

std::string moment_name(std::string_view ending) {
    return kinetra_lab::time_stamp(moment()) + std::string(ending);
}

void write_file(const fs::path &file, std::string_view text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

void fill_with_gifs(const fs::path &folder, std::size_t count) {
    for (std::size_t old = 0; old < count; ++old)
        write_file(folder / ("20990101-0000" + std::to_string(10 + old) + "-evo.gif"), "old");
}
}

TEST_CASE("the GIF shows the kept frames of the press, from the oldest to the newest (#498)") {
    const auto page = std::make_shared<FakePage>();
    GifSaver saver({std::make_shared<kinetra_lab::MemoryStore>(), page, "demo", {}}, rate);
    const auto kept = frames(6);
    std::ostringstream expected;
    constexpr int hundredths_per_frame = 8;
    kinetra::GifWriter writer(expected, width, height, hundredths_per_frame);
    for (const auto &frame : kept)
        writer.frame(frame->rgba());
    writer.finish();
    static_cast<void>(saver.start(kept, moment()));
    REQUIRE(finish(saver).kind == GifNote::Kind::saved);
    CHECK(page->bytes == expected.str());
}

TEST_CASE("a GIF may take every allowed byte, and one byte more is refused before it is handed out (#498)") {
    const auto page = std::make_shared<FakePage>();
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    GifSaver free({store, page, "demo", {}}, rate);
    static_cast<void>(free.start(frames(4), moment()));
    REQUIRE(finish(free).kind == GifNote::Kind::saved);
    const auto size = page->bytes.size();

    GifSaver exact({store, page, "demo", {}}, rate, size);
    static_cast<void>(exact.start(frames(4), moment()));
    CHECK(finish(exact).kind == GifNote::Kind::saved);
    CHECK(page->downloads == 2);

    GifSaver tight({store, page, "demo", {}}, rate, size - 1);
    static_cast<void>(tight.start(frames(4), moment()));
    CHECK(finish(tight).kind == GifNote::Kind::refused);
    CHECK(page->downloads == 2);
}

TEST_CASE("after a GIF that grew too large the next press saves one again (#498)") {
    const TemporaryFolder folder;
    const auto page = std::make_shared<FakePage>();
    GifSaver measured({folder.store(), page, "demo", {}}, rate);
    static_cast<void>(measured.start(frames(3), moment()));
    REQUIRE(finish(measured).kind == GifNote::Kind::saved);
    const auto room_for_three_frames = page->bytes.size();
    GifSaver saver({folder.store(), nullptr, "demo", {}}, rate, room_for_three_frames);
    static_cast<void>(saver.start(frames(40), moment()));
    REQUIRE(finish(saver).kind == GifNote::Kind::refused);
    CHECK(saver.start(frames(2), moment(1)).kind == GifNote::Kind::saving);
    CHECK(finish(saver).kind == GifNote::Kind::saved);
    REQUIRE(folder.gifs().size() == 1);
    const auto gif = read_gif(content(folder.gifs().front()));
    CHECK(gif.images == 2);
    CHECK(gif.whole);
}

TEST_CASE("a GIF that is refused clears no older one (#498)") {
    const TemporaryFolder folder;
    const auto more_than_kept = kinetra_lab::budgets::gifs_kept + 5;
    fill_with_gifs(folder.path / "gifs", more_than_kept);
    constexpr std::size_t too_few_bytes = 200;
    GifSaver saver({folder.store(), nullptr, "demo", {}}, rate, too_few_bytes);
    static_cast<void>(saver.start(frames(20), moment()));
    REQUIRE(finish(saver).kind == GifNote::Kind::refused);
    CHECK(folder.gifs().size() == more_than_kept);
}

TEST_CASE("a new GIF whose name was taken is the one that stays when older ones go (#498)") {
    const TemporaryFolder folder;
    const auto gifs = folder.path / "gifs";
    fill_with_gifs(gifs, kinetra_lab::budgets::gifs_kept - 1);
    write_file(gifs / moment_name("-demo.gif"), "the first of this second");
    GifSaver saver({folder.store(), nullptr, "demo", {}}, rate);
    static_cast<void>(saver.start(frames(5), moment()));
    const auto note = finish(saver);
    REQUIRE(note.kind == GifNote::Kind::saved);
    CHECK(folder.gifs().size() == kinetra_lab::budgets::gifs_kept);
    const auto whole = std::ranges::count_if(folder.gifs(), [&](const fs::path &file) {
        return content(file).starts_with("GIF89a") && read_gif(content(file)).images == 5 &&
               note.text.find(file.filename().string()) != std::string::npos;
    });
    CHECK(whole == 1);
}

TEST_CASE("GIFs over the byte budget go from the oldest, and the rest of the data folder stays (#498)") {
    const TemporaryFolder folder;
    const auto gifs = folder.path / "gifs";
    const auto oldest = gifs / "20200101-000000-evo.gif", later = gifs / "20210101-000000-evo.gif";
    write_file(oldest, "");
    fs::resize_file(oldest, kinetra_lab::budgets::gif_bytes);
    write_file(later, "later");
    const std::vector<fs::path> others{folder.path / "demo" / "settings.json",
                                       folder.path / "dotio" / "replays" / "20200101-000000.json",
                                       folder.path / "evo" / "20200101-000000.json"};
    for (const auto &other : others)
        write_file(other, "{}");
    GifSaver saver({folder.store(), nullptr, "demo", {}}, rate);
    static_cast<void>(saver.start(frames(3), moment()));
    REQUIRE(finish(saver).kind == GifNote::Kind::saved);
    CHECK_FALSE(fs::exists(oldest));
    CHECK(fs::exists(later));
    CHECK(fs::exists(gifs / moment_name("-demo.gif")));
    for (const auto &other : others) {
        CAPTURE(other.string());
        CHECK(content(other) == "{}");
    }
}

TEST_CASE("a lab with the wrapper still leaves as it asks, and keeps its say over Escape (#498)") {
    const TemporaryFolder folder;
    auto made = std::make_unique<LeavingLab>();
    auto &lab = *made;
    const launcher::WithGif session(std::move(made), {folder.store(), nullptr, "demo", {}},
                                    std::make_shared<kinetra_lab::GifPress>());
    for (const auto wanted : {kinetra::SessionRequest::configurations, kinetra::SessionRequest::menu,
                              kinetra::SessionRequest::exit, kinetra::SessionRequest::none}) {
        lab.wanted = wanted;
        CHECK(session.request() == wanted);
    }
    for (const bool closes : {false, true}) {
        lab.closes = closes;
        CHECK(session.close_on_escape() == closes);
    }
}
