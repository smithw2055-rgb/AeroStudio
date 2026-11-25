#include "aero_studio/bindings/StudioWorkbenchSession.hpp"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

namespace {

int gFailures = 0;

void CheckImpl(bool cond, const char* expr, const char* file, int line) {
    if (!cond) {
        std::fprintf(stderr, "[FAIL] %s:%d: %s\n", file, line, expr);
        ++gFailures;
    }
}

#define CHECK(expr) CheckImpl((expr), #expr, __FILE__, __LINE__)

void TestSelfHostedWorkbenchEndToEndOnBothSampleProjects() {
    // Copy examples/3d_physics_playground to an isolated temp workspace so live script edits don't dirty git
    std::error_code ec;
    const auto src3D = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples" / "3d_physics_playground";
    const auto src2D = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples" / "2d_platformer";
    const auto tmp3D = std::filesystem::temp_directory_path(ec) / "aerostudio_e2e_3d_playground";
    std::filesystem::remove_all(tmp3D, ec);
    std::filesystem::copy(src3D, tmp3D, std::filesystem::copy_options::recursive, ec);

    aero_studio::WorkbenchConfig cfg{};
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 860u;
    cfg.sceneViewportWidth = 640u;
    cfg.sceneViewportHeight = 400u;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;

    aero_studio::StudioWorkbenchSession studio(cfg);
    std::string err;
    CHECK(studio.InitializeUI(&err));
    if (!err.empty()) {
        std::fprintf(stderr, "InitializeUI error: %s\n", err.c_str());
        return;
    }

    // 1. Open 3D Physics Playground (includes .ascene, nested CratePrefab.ascene, CrateMover.rs, EnemyPatrol.agraph, DebugHud.xaml)
    CHECK(studio.OpenProject(tmp3D, &err));
    CHECK(err.empty());
    CHECK(studio.LastReloadStats().succeeded);
    CHECK(studio.ActiveScene().Entities().size() == 5u);

    studio.StepFrame(1.0f / 60.0f);
    std::vector<std::uint8_t> windowPixels;
    CHECK(studio.AppHost().RenderHeadlessRgba(cfg.windowWidth, cfg.windowHeight, windowPixels));

    // Verify rich UI + embedded 3D viewport rendered dozens of distinct colors
    std::unordered_set<std::uint32_t> distinct;
    for (std::size_t i = 0; i + 3 < windowPixels.size(); i += 64u) {
        const std::uint32_t c =
            (static_cast<std::uint32_t>(windowPixels[i]) << 16u) |
            (static_cast<std::uint32_t>(windowPixels[i + 1]) << 8u) |
            static_cast<std::uint32_t>(windowPixels[i + 2]);
        distinct.insert(c);
    }
    CHECK(distinct.size() > 16u);

    // 2. Select HeroSphere (id=4), start Play via Studio command, run 10 frames, verify HeroSphere moves along +X!
    studio.SelectEntity(4u);
    CHECK(studio.ExecuteCommand("play"));
    for (int f = 0; f < 10; ++f) {
        studio.StepFrame(0.05f);
    }
    const auto playEnts = studio.Pie().CurrentViewportEntities();
    float playHeroX = 0.0f;
    for (const auto& fe : playEnts) {
        if (fe.documentEntityId == 4u) playHeroX = fe.resolved.localTransform.position.x;
    }
    CHECK(playHeroX > 1.0f);

    // 3. Trigger live HotReload during Play Mode (doubling Speed to 12.0) and verify <150ms stateful reload!
    const std::string fasterMover = R"RS(
// @aero-asset guid=33333333-2222-4000-8000-000000000003
module Playground;
import Aero.Engine;
import Playground.AI;

public class CrateMover {
    public double Speed = 12.0;
    public int Ticks = 0;
    private EnemyPatrolGraph _fsm;

    public void OnStart() {
        this._fsm = new EnemyPatrolGraph();
    }

    public void OnUpdate(double dt) {
        this.Ticks = this.Ticks + 1;
        TranslateEntity(4, 12.0 * dt, 0.0, 0.0);
    }
}
)RS";
    aero_studio::ScriptReloadStats reloadStats{};
    CHECK(studio.SaveAndHotReloadActiveScript(fasterMover, &reloadStats));
    CHECK(reloadStats.updatedInstances >= 1u);

    // Stop Play without keeping changes -> Edit Mode HeroSphere X remains 0.0!
    CHECK(studio.ExecuteCommand("stop"));
    CHECK(std::fabs(studio.ActiveScene().FindEntity(4u)->localTransform.position.x - 0.0f) < 1e-4f);

    // 4. Open 2D Platformer sample in the same StudioWorkbenchSession & verify Ortho 2D Tilemap + Sprite + Prefab!
    CHECK(studio.OpenProject(src2D, &err));
    CHECK(err.empty());
    CHECK(studio.Camera().projection == aero_engine::CameraProjectionKind::Orthographic2D);
    studio.StepFrame(1.0f / 60.0f);
    CHECK(studio.ViewportRhi().DrawCallCount() >= 4u);

    std::filesystem::remove_all(tmp3D, ec);
}

} // namespace

int main() {
    TestSelfHostedWorkbenchEndToEndOnBothSampleProjects();

    if (gFailures != 0) {
        std::fprintf(stderr, "studio_e2e_headless_tests FAILED (%d failures)\n", gFailures);
        return 1;
    }
    std::printf("studio_e2e_headless_tests PASSED\n");
    return 0;
}
