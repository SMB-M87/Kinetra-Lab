#include "kinetra_lab/testing/touch_session.h"
#include "ride_helpers.h"

#include "skatepark/presentation/ride_screen.h"
#include "skatepark/presentation/ride_sound.h"
#include "skatepark/presentation/session.h"
#include "skatepark/presentation/trick_line.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

using namespace skatepark;
using namespace skatepark::testing;
using kinetra::Key;

namespace {

struct Listener {
    explicit Listener(const Park &park, const Spot &start = {})
        : ride(park, start), sound(park, ride.place, false) {}

    void tick(const RideControls &controls = {}) {
        const auto events = ride.rider.step(ride.place.scene, controls);
        sound.ticked(ride.rider, events, cues);
        line.ticked(ride.rider, events);
    }
    void go(float seconds, const RideControls &controls = {}) {
        const long frames = std::lround(seconds * 60);
        for (long frame = 0; frame < frames; ++frame) {
            tick(controls);
            tick(controls);
            sound.framed(true);
        }
    }
    bool heard(const RideCue &cue) const { return times(cue) > 0; }
    long times(const RideCue &cue) const {
        return std::ranges::count_if(cues.pending(), [&](const auto &each) {
            return each.effect.count == cue.effect.count &&
                   each.effect.tones[0].cutoff_hz == cue.effect.tones[0].cutoff_hz &&
                   each.effect.tones[0].start_hz == cue.effect.tones[0].start_hz;
        });
    }

    Ride ride;
    kinetra_lab::SoundCues cues{std::make_shared<kinetra::SoundSettings>()};
    RideSound sound;
    TrickLine line;
};

Park floor_of(Surface surface) {
    auto part = ground();
    part.surface = surface;
    return {part};
}

struct Player {
    explicit Player(const Park &park = {ground()}) : session(create_session(park)), touch{*session, {}} {
        touch.camera.viewport = {1280, 800};
        touch.frames();
    }
    void hold(Key key, double seconds) {
        touch.input.press(key);
        touch.frames(static_cast<int>(seconds * 60));
    }
    void tap(Key key) {
        touch.input.tap(key);
        touch.frames();
    }
    void click(kinetra::Vec2 at) {
        touch.input.move_to(at).click();
        touch.frames();
    }
    float rolling() const { return session->ride_sound().rolling().volume; }

    std::unique_ptr<RideSession> session;
    kinetra_lab::testing::TouchSession touch;
};

float loudest(const kinetra::SoundEffect &effect) {
    kinetra::SoundMixer mixer;
    mixer.set_volume(0.5f);
    mixer.play(effect);
    std::vector<float> samples(48000);
    mixer.mix(samples);
    return 2 * std::abs(*std::ranges::max_element(samples, {}, [](float each) { return std::abs(each); }));
}

}

TEST_CASE("Rolling gets louder and brighter with speed, and each surface sounds its own") {
    std::vector<kinetra::HeldControls> sounds;
    for (int each = 0; each < static_cast<int>(Surface::count); ++each) {
        const auto surface = static_cast<Surface>(each);
        CAPTURE(std::string(name(surface)));
        CHECK(rolling_tone(surface, 0, 1).controls.volume == 0);
        CHECK(rolling_tone(surface, 5, 0).controls.volume == 0);
        const auto slow = rolling_tone(surface, 2, 1).controls, fast = rolling_tone(surface, 6, 1).controls;
        CHECK(slow.volume > 0);
        CHECK(fast.volume > 2 * slow.volume);
        CHECK(fast.cutoff_hz > slow.cutoff_hz);
        CHECK(rolling_tone(surface, 100, 1).controls.volume <= 1);
        for (const auto &other : sounds)
            CHECK(std::abs(other.cutoff_hz - fast.cutoff_hz) > 20);
        sounds.push_back(fast);
    }
}

TEST_CASE("The wheels sound as the surface they roll on, and only as many as touch it") {
    for (const auto surface : {Surface::asphalt, Surface::wood, Surface::metal, Surface::grass}) {
        CAPTURE(std::string(name(surface)));
        Listener listener(floor_of(surface));
        listener.go(0.2f);
        listener.ride.roll(4);
        listener.go(0.2f);
        const auto expected = rolling_tone(surface, listener.ride.rider.speed(), 1).controls;
        CHECK(listener.sound.rolling().cutoff_hz == expected.cutoff_hz);
        CHECK(listener.sound.rolling().volume == expected.volume);
        CHECK(listener.sound.grinding().volume == 0);
    }
}

TEST_CASE("A jump is a pop, silence and a landing") {
    Listener listener({ground()});
    listener.go(0.2f);
    listener.ride.roll(4);
    listener.go(0.3f, {.pop = true});
    CHECK_FALSE(listener.heard(pop_cue()));
    CHECK(listener.sound.rolling().volume > 0);
    for (int i = 0; i < 60 && !listener.ride.rider.airborne(); ++i)
        listener.go(1.f / 60);
    REQUIRE(listener.ride.rider.airborne());
    listener.go(2.f / 60);
    CHECK(listener.times(pop_cue()) == 1);
    CHECK(listener.sound.rolling().volume == 0);
    CHECK_FALSE(listener.heard(landing_cue(1)));
    listener.go(1);
    CHECK(listener.times(landing_cue(1)) == 1);
    CHECK(listener.times(pop_cue()) == 1);
    CHECK(listener.sound.rolling().volume > 0);
}

TEST_CASE("A harder landing is louder, up to a limit") {
    CHECK(landing_cue(0).gain > 0);
    CHECK(landing_cue(3).gain > landing_cue(1.5f).gain);
    CHECK(landing_cue(50).gain == 1);
}

TEST_CASE("Grinding sounds as long as the grind, as the edge it is on") {
    struct Case {
        Part part;
        kinetra::Vec3 place;
        Surface surface;
    };
    auto steel = rail(PartKind::square_rail);
    steel.surface = Surface::metal;
    for (const bool restarts : {false, true})
        for (const auto &[part, place, surface] :
             {Case{steel, {-1.5f, 0, rail_top + 0.15f}, Surface::metal},
              Case{low_ledge(), {-1.5f, 0.5f, rail_top + 0.15f}, Surface::concrete}}) {
            CAPTURE(std::string(name(surface)));
            Listener listener({ground(), part});
            fly_at(listener.ride, place, {1, 0}, 5);
            for (int i = 0; i < 30 && !listener.ride.rider.grinding(); ++i)
                listener.go(1.f / 60);
            REQUIRE(listener.ride.rider.grinding());
            CHECK(listener.times(grind_cue(surface)) == 1);
            listener.go(0.1f);
            REQUIRE(listener.ride.rider.grinding());
            const auto expected = grinding_tone(surface, listener.ride.rider.speed()).controls;
            CHECK(listener.sound.grinding().volume == expected.volume);
            CHECK(listener.sound.grinding().cutoff_hz == expected.cutoff_hz);
            CHECK(listener.sound.rolling().volume == 0);
            if (restarts) {
                listener.go(1.f / 60, {.restart = true});
            } else {
                listener.go(1.5f);
                REQUIRE_FALSE(listener.ride.rider.grinding());
                CHECK(listener.sound.rolling().volume > 0);
                CHECK(listener.line.text() == "50-50 grind");
            }
            CHECK(listener.sound.grinding().volume == 0);
        }
}

TEST_CASE("A grind that lets go for a moment starts with one sound, a later one with its own") {
    Listener listener({ground(), rail(PartKind::square_rail)});
    fly_at(listener.ride, {-1.5f, 0, rail_top + 0.15f}, {1, 0}, 3);
    const auto in_the_air = listener.ride.rider.state();
    for (int i = 0; i < 60 && !listener.ride.rider.grinding(); ++i)
        listener.tick();
    REQUIRE(listener.ride.rider.grinding());
    const auto on_the_rail = listener.ride.rider.state();
    const auto cue = grind_cue(Surface::concrete);
    REQUIRE(listener.times(cue) + listener.times(grind_cue(Surface::metal)) == 1);
    const auto again_after = [&](float seconds) {
        const auto before = listener.cues.pending().size();
        listener.ride.rider.state(in_the_air);
        for (long i = 0; i < std::lround(seconds * feel::ticks_per_second); ++i)
            listener.sound.ticked(listener.ride.rider, {}, listener.cues);
        listener.ride.rider.state(on_the_rail);
        listener.sound.ticked(listener.ride.rider, {.grind_started = true}, listener.cues);
        return listener.cues.pending().size() - before;
    };
    CHECK(again_after(0.1f) == 0);
    CHECK(again_after(0.14f) == 0);
    CHECK(again_after(0.2f) == 1);
}

TEST_CASE("A fall is heard once, in place of the landing") {
    Listener listener({ground()});
    listener.sound.ticked(listener.ride.rider, {.landing_speed = 4.f, .fell = true}, listener.cues);
    CHECK(listener.heard(fall_cue()));
    CHECK(listener.cues.pending().size() == 1);
}

TEST_CASE("Rolling stops with the ride: paused, in the settings and in explain mode") {
    Player player;
    CHECK(player.rolling() == 0);
    player.hold(Key::w, 1);
    REQUIRE(player.rolling() > 0);
    player.tap(Key::p);
    CHECK(player.session->paused());
    CHECK(player.rolling() == 0);
    player.touch.frames(5);
    CHECK(player.rolling() == 0);
    player.tap(Key::p);
    player.touch.frames(2);
    CHECK(player.rolling() > 0);
    const auto help = kinetra_lab::Guide::help_rect().center();
    for (const bool settings : {true, false}) {
        CAPTURE(settings);
        const auto toggle = [&] { settings ? player.tap(Key::control) : player.click(help); };
        toggle();
        player.touch.frames(2);
        CHECK(player.rolling() == 0);
        toggle();
        player.touch.frames(2);
        CHECK(player.rolling() > 0);
    }
}

TEST_CASE("The tones are held from the first sound on, stop with the ride's sound, and a preview has none") {
    kinetra::Audio audio;
    audio.apply({.on = false});
    const Park park{ground()};
    for (const bool silent : {false, true}) {
        CAPTURE(silent);
        Ride ride(park);
        kinetra_lab::SoundCues cues(std::make_shared<kinetra::SoundSettings>());
        {
            RideSound sound(park, ride.place, silent);
            const auto roll = [&](float speed) {
                ride.roll(speed);
                sound.ticked(ride.rider, ride.rider.step(ride.place.scene, {}), cues);
                sound.framed(true);
                sound.flush(audio);
            };
            ride.go(0.2f);
            sound.flush(audio);
            CHECK(audio.holding() == 0);
            roll(4);
            roll(5);
            CHECK(audio.holding() == (silent ? 0 : 1));
        }
        CHECK(audio.holding() == 0);
    }
}

TEST_CASE("No sound of the ride is cut off at full volume, and none is too soft to hear") {
    for (const auto &cue :
         {pop_cue(), landing_cue(50), grind_cue(Surface::metal), grind_cue(Surface::concrete), fall_cue()}) {
        CHECK(loudest(cue.effect) * cue.gain <= 1);
        CHECK(loudest(cue.effect) * cue.gain > 0.2f);
    }
}

TEST_CASE("The trick line names what landed, both when a grind and a flip land together") {
    Ride ride({ground()});
    TrickLine line;
    line.ticked(ride.rider, {});
    CHECK(line.text().empty());
    CHECK_FALSE(line.is_new());
    auto state = ride.rider.state();
    state.tricks.last = {Trick::kickflip, true};
    ride.rider.state(state);
    line.ticked(ride.rider, {.trick_landed = true});
    CHECK(line.text() == "Fakie kickflip");
    CHECK(line.is_new());
    for (int i = 0; i < feel::ticks_per_second * 2 + 2; ++i)
        line.ticked(ride.rider, {});
    CHECK_FALSE(line.is_new());
    CHECK(line.text() == "Fakie kickflip");
    line.ticked(ride.rider, {.trick_landed = true, .grind_landed = LandedTrick{Trick::grind, false}});
    CHECK(line.text() == "50-50 grind + fakie kickflip");
    CHECK(line.is_new());
    state.tricks.last = {Trick::grind, false};
    ride.rider.state(state);
    line.ticked(ride.rider, {.trick_landed = true, .grind_landed = LandedTrick{Trick::grind, false}});
    CHECK(line.text() == "50-50 grind");
}

TEST_CASE("A kickflip by key ends up in the strip, and a grind is told while it lasts") {
    Player player;
    const auto shown = [&](std::string_view name, std::string_view value) {
        for (const auto &row : player.session->strip())
            for (const auto &item : row)
                if (item.name == name && item.value == value)
                    return true;
        return false;
    };
    player.hold(Key::w, 1);
    player.touch.input.release(Key::w);
    player.hold(Key::space, 0.3);
    player.touch.input.release(Key::space);
    for (int i = 0; i < 60 && !player.session->rider().airborne(); ++i)
        player.touch.frames();
    player.touch.input.press(Key::a);
    player.touch.input.press(Key::f);
    player.touch.frames(6);
    player.touch.input.release(Key::a);
    player.touch.input.release(Key::f);
    CHECK_FALSE(shown("Trick", "Kickflip"));
    player.touch.frames(60);
    CHECK(shown("Trick", "Kickflip"));

    Ride ride({ground(), rail(PartKind::square_rail)});
    fly_at(ride, {-1.5f, 0, rail_top + 0.15f}, {1, 0}, 4);
    for (int i = 0; i < 60 && !ride.rider.grinding(); ++i)
        ride.go(feel::tick_seconds);
    CHECK(doing(ride.rider) == "Grinding");
}

TEST_CASE("A grind is louder than rolling at the same speed, on every surface") {
    for (int each = 0; each < static_cast<int>(Surface::count); ++each)
        for (const float speed : {1.f, 3.f, 6.f}) {
            const auto surface = static_cast<Surface>(each);
            CHECK(grinding_tone(surface, speed).controls.volume >
                  rolling_tone(surface, speed, 1).controls.volume);
            CHECK(grinding_tone(surface, speed).controls.volume <= 1);
        }
}
