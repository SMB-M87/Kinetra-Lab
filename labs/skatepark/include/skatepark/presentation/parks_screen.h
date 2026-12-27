#pragma once

#include "kinetra_lab/storage.h"
#include "skatepark/park.h"
#include "skatepark/park_shelf.h"
#include "skatepark/presentation/park_files.h"
#include "skatepark/presentation/park_model.h"
#include "skatepark/unsaved_park.h"

#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/input.h>
#include <kinetra/view/ui/layout.h>
#include <kinetra/view/ui/theme.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace skatepark {

inline constexpr std::string_view standard_name = "Standard park";

enum class ParksButton {
    park,
    up,
    down,
    save,
    save_as,
    open,
    rename,
    copy,
    hand_out,
    remove,
    back,
    open_file,
    cancel,
    keep,
    yes,
    other,
    no
};

struct ParksPress {
    ParksButton button{};
    std::size_t which{};
    friend bool operator==(const ParksPress &, const ParksPress &) = default;
};

struct ParksCell {
    kinetra::ui::Rect rect{};
    ParksPress press{};
    std::string label{}, aside{};
    std::string_view card{};
    bool usable{true};
    std::size_t line{};
};

struct ParksWords {
    kinetra::Vec2 at{};
    std::string text{};
    bool heading{}, refused{};
};

struct ParksPicture {
    kinetra::ui::Rect panel{}, list{}, told{};
    std::optional<kinetra::ui::Rect> field{};
    std::vector<ParksCell> cells{};
    std::vector<ParksWords> words{};
    std::size_t first{}, shown{};
};

enum class ParksPage { list, name, question };

struct ParkNow {
    const Park &park;
    const Spot &start;
};

struct OpenedPark {
    Park park;
    Spot start;
    ParkModel model;
};

struct ParksStep {
    std::optional<OpenedPark> opened{};
    bool leave{};
};

class ParksScreen {
  public:
    ParksScreen(std::shared_ptr<kinetra_lab::Store> store, std::shared_ptr<kinetra_lab::PageFiles> page,
                Park standard, const Spot &start, bool silent = false);

    bool visible() const { return visible_; }
    void show(const Park &now, const kinetra::Input &input, kinetra::Device device);
    void ask_to_leave(const Park &now, const kinetra::Input &input, kinetra::Device device);
    bool waiting() const { return copy_.waiting().has_value(); }
    bool offer(const Park &now, const kinetra::Input &input, kinetra::Device device);
    void follow(const ParkNow &now, double elapsed);
    void close(const ParkNow &now);
    bool unsaved(const Park &now) const { return !kept_ || *kept_ != now; }

    void hear(const kinetra::Input &input) { files_.hear(input); }
    bool brought() const { return files_.brought() || !refused_.empty(); }
    void render(kinetra::Runtime &runtime) { files_.render(runtime); }

    bool frame(kinetra::ui::Frame &frame, kinetra::Vec2 viewport);
    ParksStep advance(const kinetra::Input &input, const ParkNow &now);

    ParksPage page() const { return page_; }
    const ParksPicture &picture() const { return picture_; }
    const std::optional<ParksPress> &focus() const { return focus_; }
    const ParkShelf &shelf() const { return shelf_; }
    const std::string &selected() const { return selected_; }
    const std::string &entry() const { return entry_; }
    const std::string &name() const { return name_; }
    const std::string &typed() const { return field_.text; }
    const std::string &offered() const { return offered_; }
    bool can_type() const { return can_type_; }
    std::string told() const;

  private:
    enum class Question { replace, remove, open, leave, resume };
    enum class Then { nothing, open, leave };
    struct Note {
        std::string text{};
        bool refused{};
        std::vector<std::string> others{};
        double shown{};
    };

    struct RefusedFile {
        std::string name{}, reason{};
        bool named{};
    };

    ParksPicture layout(const kinetra::ui::Theme &theme, kinetra::Vec2 viewport) const;
    void list_page(ParksPicture &picture, const kinetra::ui::Theme &theme, float room) const;
    void name_page(ParksPicture &picture, const kinetra::ui::Theme &theme) const;
    void question_page(ParksPicture &picture, const kinetra::ui::Theme &theme) const;
    void draw(kinetra::ui::Frame &frame, const ParksPicture &picture, kinetra::Vec2 viewport,
              std::optional<std::size_t> pointed) const;

    void begin(const Park &now, const kinetra::Input &input, kinetra::Device device);
    std::size_t rows() const { return shelf_.parks().size() + 1; }
    std::string entry_of(std::size_t row) const;
    std::size_t row_of(std::string_view entry) const;
    std::string name_of(std::string_view entry) const;
    bool selected_opens() const;

    void scroll();
    void move(int across, int along);
    void go_to(ParksPage page, ParksPress focus);
    void to_list(ParksPress focus);
    void press(const ParksPress &on, const ParkNow &now, ParksStep &done);
    void go_back();
    void ask(Question question);
    void ask_name(std::string name, bool renaming);
    void notice(const kinetra::Input &input);
    void take_typed();
    void save(const ParkNow &now, ParksStep &done);
    void save_new(const ParkNow &now, ParksStep &done);
    void name_given(const ParkNow &now, ParksStep &done);
    void kept(const Shelved &shelved, const ParkNow &now, ParksStep &done);
    void renamed(const Shelved &shelved);
    void copied(const Shelved &shelved);
    void removed(const Shelved &shelved);
    std::string why_not(ParksButton button) const;
    void hand_out();
    void bring(const kinetra_lab::TakenIn &taken, ParksStep &done);
    void refuse_file(const kinetra_lab::TakenIn &taken);
    void refuse_file(std::string_view name, std::string reason);
    void refuse_opening(std::string_view name, std::string reason);
    void tell_refused_files();
    void ask_to_open(std::string entry, std::string apart, ParksStep &done);
    void go_on(ParksStep &done);
    void open(std::string_view entry, ParksStep &done);
    UnsavedNow unsaved_now(const ParkNow &now) const;
    std::optional<ParkFile> saved_before(const UnsavedFile &found);
    void answer_offer(ParksButton button, ParksStep &done);
    void resume(ParksStep &done);
    void answer(ParksButton button, const ParkNow &now, ParksStep &done);
    void tell(std::string text, bool refused = false) {
        note_ = {.text = std::move(text), .refused = refused};
    }
    void tell_the_next(double elapsed);

    ParkShelf shelf_;
    ParkFiles files_;
    UnsavedPark copy_;
    KeptPark standard_;
    std::string entry_, name_{standard_name};
    std::optional<Park> kept_;
    bool visible_{}, unsaved_{}, reveal_{};
    ParksPage page_{};
    Question question_{};
    Then then_{};
    std::string selected_, wanted_, apart_, replaced_;
    std::string offered_;
    kinetra::ui::TextFieldState field_{}, edited_{};
    kinetra::ui::FrameState field_frame_{};
    bool can_type_{true}, renaming_{};
    Note note_;
    std::vector<RefusedFile> refused_;
    std::size_t first_{};
    float dragged_{};
    std::optional<ParksPress> focus_, pressed_;
    ParksPicture picture_;
    kinetra::Actions<> actions_{};
};

}
