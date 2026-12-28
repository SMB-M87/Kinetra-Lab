#include "capture/scenes/style.h"
#include "capture/stage.h"
#include "demo/application.h"
#include "demo/scenario.h"
#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/scene_run.h"
#include "launcher/applications.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/explain_mode.h>

#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace capture {
constexpr int explain_rest_frames = 30;

void demo_explain(Stage &stage) {
    stage.start(launcher::Variant::demo, static_cast<std::size_t>(demo::Scenario::doorway));
    stage.wait(1.0);
    stage.toggle_debug_menu();
    const kinetra::Vec2 help{kinetra::SettingsOverlay::settings_button_right + 12, 12};
    stage.click(help);
    const auto &scene = stage.demo().simulation();
    const auto &camera = stage.runtime().camera;
    std::optional<kinetra::BodyHandle> nearest;
    for (const auto &agent : scene.population().agents())
        if (agent.active() &&
            (!nearest || length(scene.bodies().world().body(agent.body()).position - camera.position) <
                             length(scene.bodies().world().body(*nearest).position - camera.position)))
            nearest = agent.body();
    if (!nearest)
        throw std::runtime_error("Scene demo-explain-clip found no awake agent");
    const kinetra::BodyHandle agent = *nearest;
    stage.record(4 * explain_rest_frames, [&](int frame) {
        switch (frame / explain_rest_frames) {
        case 0:
            stage.aim(camera.world_to_screen(scene.bodies().world().body(agent).position));
            break;
        case 1:
            stage.aim({36, 12});
            break;
        case 2:
            stage.aim({40, stage.viewport().y - 15});
            break;
        default:
            stage.aim(help);
        }
    });
}

kinetra::Vec2 explained_at(Stage &stage, std::string_view card) {
    const auto &registry = stage.explained();
    const auto covered = [&registry](kinetra::Vec2 point, const kinetra::ui::ExplainEntry &self) {
        for (const auto &entry : registry.entries())
            if (&entry != &self && !entry.world && entry.rect.contains(point))
                return true;
        return false;
    };
    for (const auto &entry : registry.entries()) {
        if (!entry.card.starts_with(card))
            continue;
        kinetra::Vec2 point = entry.rect.center();
        if (entry.world) {
            kinetra::Vec2 sum{};
            const auto core = registry.core(entry);
            for (const auto each : core)
                sum = sum + each;
            point = stage.runtime().camera.world_to_screen(sum / static_cast<float>(core.size()));
        }
        const auto viewport = stage.viewport();
        if (!covered(point, entry) && point.x >= 0 && point.y >= 0 && point.x < viewport.x &&
            point.y < viewport.y)
            return point;
    }
    throw std::runtime_error("The scene shows no uncovered " + std::string(card));
}

void i4sim_explain(Stage &stage) {
    stage.start_i4sim("3840x2400.json");
    stage.press(kinetra::Key::space);
    stage.wait(2.0);
    const kinetra::Vec2 help{kinetra::SettingsOverlay::settings_button_right + 12, 12};
    stage.click(help);
    stage.record(3 * explain_rest_frames, [&](int frame) {
        switch (frame / explain_rest_frames) {
        case 0:
            stage.aim(explained_at(stage, "i4sim.object.mover"));
            break;
        case 1:
            stage.aim(explained_at(stage, "i4sim.object.producer"));
            break;
        default:
            stage.aim(help);
        }
    });
}

void dotio_explain(Stage &stage) {
    stage.start_dotio();
    stage.wait(2.0);
    const auto enemy_in_view = [&stage] {
        const auto viewport = stage.viewport();
        for (const auto &entry : stage.explained().entries())
            if (entry.world && entry.card.starts_with("dotio.state.")) {
                const auto core = stage.explained().core(entry);
                const auto point = stage.runtime().camera.world_to_screen(core.front());
                if (point.x > viewport.x * 0.4f && point.y > 40 && point.x < viewport.x - 40 &&
                    point.y < viewport.y - 120)
                    return true;
            }
        return false;
    };
    for (int second = 0; second < 120 && !enemy_in_view(); ++second)
        stage.wait(1.0);
    stage.toggle_debug_menu();
    const kinetra::Vec2 help{kinetra::SettingsOverlay::settings_button_right + 12, 12};
    stage.click(help);
    stage.press(kinetra::Key::space);
    stage.wait(0.1);
    const auto enemy = explained_at(stage, "dotio.state.");
    const auto health = explained_at(stage, "dotio.hud.health");
    stage.record(3 * explain_rest_frames, [&](int frame) {
        switch (frame / explain_rest_frames) {
        case 0:
            stage.aim(enemy);
            break;
        case 1:
            stage.aim(health);
            break;
        default:
            stage.aim(help);
        }
    });
}

void evo_explain_brain(Stage &stage) {
    stage.start(launcher::Variant::evo, static_cast<std::size_t>(launcher::EvoHabitat::one_line));
    stage.wait(5.0);
    stage.toggle_setting("DEBUG MODE");
    const kinetra::Vec2 help{kinetra::SettingsOverlay::settings_button_right + 12, 12};
    stage.click(help);
    stage.wait(0.2);
    stage.click(explained_at(stage, "evo.object.grazer"));
    stage.wait(1.0);
    std::optional<kinetra::Vec2> rows;
    for (const auto &entry : stage.explained().entries())
        if (!entry.world && entry.card == "evo.brain.neighbors")
            rows = entry.rect.center();
    if (!rows)
        throw std::runtime_error("Scene evo-explain-brain shows no brain panel");
    stage.aim(*rows);
    stage.wait(kinetra::ui::explain_delay + 0.6);
    stage.shot();
}

constexpr double evo_camp_seconds = 90;

void evo_explain_camp(Stage &stage) {
    stage.start(launcher::Variant::evo, static_cast<std::size_t>(launcher::EvoHabitat::one_line));
    stage.wait(evo_camp_seconds);
    const kinetra::Vec2 help{kinetra::SettingsOverlay::settings_button_right + 12, 12};
    stage.click(help);
    stage.wait(0.2);
    const auto &camps = stage.evo().world().camps();
    if (camps.empty())
        throw std::runtime_error("Scene evo-explain-camp found no camp");
    stage.evo().clear_selection();
    stage.runtime().camera.position = camps.front().center;
    stage.wait(0.2);
    stage.point_at(stage.viewport() * 0.5f);
    for (int notch = 0; notch < 6; ++notch)
        stage.scroll(1);
    stage.wait(0.2);
    stage.evo().time().set_paused(true);
    const auto middle = stage.viewport() * 0.5f;
    std::optional<kinetra::Vec2> camp;
    for (const auto &entry : stage.explained().entries())
        if (entry.world && entry.card == "evo.camp.ground") {
            const auto at = stage.runtime().camera.world_to_screen(stage.explained().core(entry).front());
            if (!camp || kinetra::distance(at, middle) < kinetra::distance(*camp, middle))
                camp = at;
        }
    if (!camp)
        throw std::runtime_error("Scene evo-explain-camp shows no camp");
    stage.aim(*camp);
    stage.wait(kinetra::ui::explain_delay + 0.6);
    stage.shot();
}

evo::World catch_world() {
    return {evo::regions_settings(evo::Region::meadow), 3, evo::graduate_founders(evo::stored_schools())};
}

bool is_catch(const evo::ListedScene &listed) {
    return listed.scene.story.kind == evo::StoryKind::caught;
}

void evo_catch(Stage &stage) {
    stage.film();
    stage.record_scene(catch_world(), catch_seconds, is_catch);
}

std::vector<Scene> style_scenes() {
    return {{"demo-explain-clip", SceneKind::clip, 960, 540, demo_explain, Gallery::style},
            {"i4sim-explain-clip", SceneKind::clip, 960, 540, i4sim_explain, Gallery::style},
            {"dotio-explain-clip", SceneKind::clip, 960, 540, dotio_explain, Gallery::style},
            {"evo-explain-brain", SceneKind::screenshot, 1280, 800, evo_explain_brain, Gallery::style},
            {"evo-explain-camp", SceneKind::screenshot, 1280, 800, evo_explain_camp, Gallery::style},
            {"evo-catch-clip", SceneKind::clip, 1920, 1080, evo_catch, Gallery::style}};
}
}
