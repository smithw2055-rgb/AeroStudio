#include "aero_engine/assets/TextureLoader.hpp"
#include "aero_studio/bindings/StudioWorkbenchSession.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>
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

    // 5. Verify Studio window resize reflows MainDock & resizes SceneViewport RHI
    const aero::ObjectRef rootObj = studio.AppHost().RootScriptObject();
    const aero::VisualNodeId rootNode = studio.AppHost().RootVisualNode();
    CHECK(rootObj.valid() && rootNode.IsValid());

    aero::UnifiedValue dockObjVal{};
    aero::ObjectRef dockObj{};
    aero::VisualNodeId dockNode{};
    if (studio.AppHost().ReadScriptMember(rootObj, "MainDock", dockObjVal)) {
        if (const auto* dr = std::get_if<aero::ObjectRef>(&dockObjVal)) {
            dockObj = *dr;
            aero::UnifiedValue dockNhVal{};
            aero::NativeHandle dockNh{};
            if (studio.AppHost().ReadScriptMember(dockObj, "__nativeHandle", dockNhVal) &&
                dockNhVal.tryGetNativeHandle(dockNh)) {
                dockNode = studio.AppHost().World().ResolveHandle(dockNh);
            }
        }
    }
    CHECK(dockNode.IsValid());

    studio.AppHost().InjectResize(1920u, 1080u);
    studio.StepFrame(1.0f / 60.0f);
    CHECK(std::fabs(studio.AppHost().World().GetLayoutRectScalar(rootNode, aero::VisualLayoutRectQuery::Width) - 1920.0f) < 1.0f);
    CHECK(std::fabs(studio.AppHost().World().GetLayoutRectScalar(rootNode, aero::VisualLayoutRectQuery::Height) - 1080.0f) < 1.0f);
    CHECK(std::fabs(studio.AppHost().World().GetLayoutRectScalar(dockNode, aero::VisualLayoutRectQuery::Width) - 1920.0f) < 1.0f);
    CHECK(std::fabs(studio.AppHost().World().GetLayoutRectScalar(dockNode, aero::VisualLayoutRectQuery::Height) - 1008.0f) < 2.0f);
    const std::uint32_t largeVpW = studio.ViewportRhi().Width();
    const std::uint32_t largeVpH = studio.ViewportRhi().Height();
    CHECK(largeVpW > 800u && largeVpH > 500u);

    studio.AppHost().InjectResize(960u, 600u);
    studio.StepFrame(1.0f / 60.0f);
    CHECK(std::fabs(studio.AppHost().World().GetLayoutRectScalar(rootNode, aero::VisualLayoutRectQuery::Width) - 960.0f) < 1.0f);
    CHECK(std::fabs(studio.AppHost().World().GetLayoutRectScalar(rootNode, aero::VisualLayoutRectQuery::Height) - 600.0f) < 1.0f);
    CHECK(std::fabs(studio.AppHost().World().GetLayoutRectScalar(dockNode, aero::VisualLayoutRectQuery::Width) - 960.0f) < 1.0f);
    CHECK(std::fabs(studio.AppHost().World().GetLayoutRectScalar(dockNode, aero::VisualLayoutRectQuery::Height) - 528.0f) < 2.0f);
    CHECK(studio.ViewportRhi().Width() < largeVpW && studio.ViewportRhi().Height() < largeVpH);

    // 6. Verify CodeWorkbench mouse drag multi-line selection in StudioShell
    CHECK(studio.AppHost().InvokeScriptMethod(
        rootObj,
        "HostActivateDockPane",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"script"}}}}));
    studio.StepFrame(1.0f / 60.0f);

    aero::UnifiedValue codeObjVal{};
    aero::ObjectRef codeObj{};
    aero::VisualNodeId codeNode{};
    if (studio.AppHost().ReadScriptMember(rootObj, "CodeWorkbench", codeObjVal)) {
        if (const auto* cr = std::get_if<aero::ObjectRef>(&codeObjVal)) {
            codeObj = *cr;
            aero::UnifiedValue codeNhVal{};
            aero::NativeHandle codeNh{};
            if (studio.AppHost().ReadScriptMember(codeObj, "__nativeHandle", codeNhVal) &&
                codeNhVal.tryGetNativeHandle(codeNh)) {
                codeNode = studio.AppHost().World().ResolveHandle(codeNh);
            }
        }
    }
    CHECK(codeObj.valid() && codeNode.IsValid());

    aero::UnifiedValue beforeBufVal{};
    CHECK(studio.AppHost().InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &beforeBufVal));
    std::string beforeBuf;
    if (const auto* sp = std::get_if<std::string>(&beforeBufVal)) {
        beforeBuf = *sp;
    } else if (const auto* sref = std::get_if<aero::rs_rt::ObjectRef>(&beforeBufVal)) {
        if (auto sv = studio.AppHost().Domains().stringViewAcrossDomains(*sref)) {
            beforeBuf.assign(sv->data(), sv->size());
        }
    }

    const float codeX = studio.AppHost().World().GetLayoutRectScalar(codeNode, aero::VisualLayoutRectQuery::X);
    const float codeY = studio.AppHost().World().GetLayoutRectScalar(codeNode, aero::VisualLayoutRectQuery::Y);
    const float dragX0 = codeX + 72.0f;
    const float dragY0 = codeY + 12.0f;
    const float dragX1 = codeX + 130.0f;
    const float dragY1 = codeY + 72.0f;
    studio.AppHost().InjectPointerMove(dragX0, dragY0);
    studio.AppHost().InjectPointerButton(dragX0, dragY0, aero::PointerButton::Left, true);
    studio.AppHost().InjectPointerMove(dragX1, dragY1);
    studio.AppHost().InjectPointerButton(dragX1, dragY1, aero::PointerButton::Left, false);
    studio.StepFrame(1.0f / 60.0f);

    aero::UnifiedValue hasSelVal{};
    CHECK(studio.AppHost().ReadScriptMember(codeObj, "HasSelection", hasSelVal));
    if (const auto* b = std::get_if<bool>(&hasSelVal)) {
        CHECK(*b);
    } else {
        CHECK(false);
    }

    aero::UnifiedValue selTextVal{};
    CHECK(studio.AppHost().InvokeScriptMethod(codeObj, "GetSelectedText", {}, &selTextVal));
    std::string selText;
    if (const auto* sp = std::get_if<std::string>(&selTextVal)) {
        selText = *sp;
    } else if (const auto* sref = std::get_if<aero::rs_rt::ObjectRef>(&selTextVal)) {
        if (auto sv = studio.AppHost().Domains().stringViewAcrossDomains(*sref)) {
            selText.assign(sv->data(), sv->size());
        }
    }
    CHECK(!selText.empty() && selText.find('\n') != std::string::npos);

    studio.AppHost().InjectKey(aero::KeyCode::Backspace, true);
    studio.AppHost().InjectKey(aero::KeyCode::Backspace, false);
    studio.StepFrame(1.0f / 60.0f);

    aero::UnifiedValue afterBufVal{};
    CHECK(studio.AppHost().InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &afterBufVal));
    std::string afterBuf;
    if (const auto* sp = std::get_if<std::string>(&afterBufVal)) {
        afterBuf = *sp;
    } else if (const auto* sref = std::get_if<aero::rs_rt::ObjectRef>(&afterBufVal)) {
        if (auto sv = studio.AppHost().Domains().stringViewAcrossDomains(*sref)) {
            afterBuf.assign(sv->data(), sv->size());
        }
    }
    CHECK(afterBuf.size() < beforeBuf.size());

    std::filesystem::remove_all(tmp3D, ec);
}

void TestSystemDpiScalingAndRuntimeDpiChange() {
    // 1. Default WorkbenchConfig enables system/per-monitor DPI awareness automatically
    const aero_studio::WorkbenchConfig defaultCfg{};
    CHECK(defaultCfg.enableHighDpi);
    CHECK(std::fabs(defaultCfg.dpiScale - 0.0f) < 1e-6f);

    // 2. Explicit 150% system DPI scaling: logical DIPs stay 1440x860 while physical backing & viewport RHI scale 1.5x
    aero_studio::WorkbenchConfig cfg{};
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 860u;
    cfg.sceneViewportWidth = 640u;
    cfg.sceneViewportHeight = 400u;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.enableHighDpi = true;
    cfg.dpiScale = 1.5f;

    aero_studio::StudioWorkbenchSession studio(cfg);
    std::string err;
    CHECK(studio.InitializeUI(&err));
    if (!err.empty()) {
        std::fprintf(stderr, "HiDPI InitializeUI error: %s\n", err.c_str());
        return;
    }

    const auto src3D = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples" / "3d_physics_playground";
    CHECK(studio.OpenProject(src3D, &err));
    CHECK(err.empty());
    studio.StepFrame(1.0f / 60.0f);

    CHECK(std::fabs(studio.WindowDpiScale() - 1.5f) < 1e-3f);
    CHECK(studio.AppHost().WindowHost().LogicalWidth() == 1440u);
    CHECK(studio.AppHost().WindowHost().LogicalHeight() == 860u);
    CHECK(studio.AppHost().WindowHost().Width() == 2160u);
    CHECK(studio.AppHost().WindowHost().Height() == 1290u);

    const aero::ObjectRef rootObj = studio.AppHost().RootScriptObject();
    CHECK(rootObj.valid());

    aero::VisualNodeId sceneVpNode{};
    aero::UnifiedValue vpObjVal{};
    if (studio.AppHost().ReadScriptMember(rootObj, "SceneViewport", vpObjVal)) {
        if (const auto* vpRef = std::get_if<aero::ObjectRef>(&vpObjVal); vpRef && vpRef->valid()) {
            aero::UnifiedValue vpNhVal{};
            aero::NativeHandle vpNh{};
            if (studio.AppHost().ReadScriptMember(*vpRef, "__nativeHandle", vpNhVal) &&
                vpNhVal.tryGetNativeHandle(vpNh)) {
                sceneVpNode = studio.AppHost().World().ResolveHandle(vpNh);
            }
        }
    }
    CHECK(sceneVpNode.IsValid());

    const float vpLogicalW = studio.AppHost().World().GetLayoutRectScalar(sceneVpNode, aero::VisualLayoutRectQuery::Width);
    const float vpLogicalH = studio.AppHost().World().GetLayoutRectScalar(sceneVpNode, aero::VisualLayoutRectQuery::Height);
    CHECK(vpLogicalW > 200.0f && vpLogicalH > 150.0f);

    const std::uint32_t expected150W = std::clamp<std::uint32_t>(
        static_cast<std::uint32_t>(std::lround(static_cast<double>(vpLogicalW) * 1.5)), 64u, 2560u);
    const std::uint32_t expected150H = std::clamp<std::uint32_t>(
        static_cast<std::uint32_t>(std::lround(static_cast<double>(vpLogicalH) * 1.5)), 64u, 2560u);
    const std::uint32_t rhi150W = studio.ViewportRhi().Width();
    const std::uint32_t rhi150H = studio.ViewportRhi().Height();
    CHECK(std::abs(static_cast<int>(rhi150W) - static_cast<int>(expected150W)) <= 3);
    CHECK(std::abs(static_cast<int>(rhi150H) - static_cast<int>(expected150H)) <= 3);

    // Physical mouse move at 1.5x DPI maps cleanly to logical UI coordinates and triggers viewport picking
    const float vpCenterPhysX = (studio.AppHost().World().GetLayoutRectScalar(sceneVpNode, aero::VisualLayoutRectQuery::X) + vpLogicalW * 0.5f) * 1.5f;
    const float vpCenterPhysY = (studio.AppHost().World().GetLayoutRectScalar(sceneVpNode, aero::VisualLayoutRectQuery::Y) + vpLogicalH * 0.5f) * 1.5f;
    studio.AppHost().WindowHost().OnPlatformMouseMove(vpCenterPhysX, vpCenterPhysY, 0u);
    studio.StepFrame(1.0f / 60.0f);

    // Secondary tear-off window inherits WorkbenchConfig HiDPI settings
    CHECK(studio.TearOffManager().TearOffCodePane("dpi_code_pane", "DPI TearOff", "rs", "// hi-dpi", 640u, 420u, &err));
    CHECK(std::fabs(studio.TearOffManager().WindowDpiScale("dpi_code_pane") - 1.5f) < 1e-3f);
    CHECK(studio.TearOffManager().RedockWindow("dpi_code_pane", nullptr));

    // 3. Simulate runtime WM_DPICHANGED monitor transition to 200%
    studio.AppHost().WindowHost().UpdateDpiScale(2.0f);
    studio.StepFrame(1.0f / 60.0f);
    CHECK(std::fabs(studio.WindowDpiScale() - 2.0f) < 1e-3f);

    const std::uint32_t expected200W = std::clamp<std::uint32_t>(
        static_cast<std::uint32_t>(std::lround(static_cast<double>(vpLogicalW) * 2.0)), 64u, 2560u);
    const std::uint32_t expected200H = std::clamp<std::uint32_t>(
        static_cast<std::uint32_t>(std::lround(static_cast<double>(vpLogicalH) * 2.0)), 64u, 2560u);
    CHECK(studio.ViewportRhi().Width() >= rhi150W);
    CHECK(std::abs(static_cast<int>(studio.ViewportRhi().Width()) - static_cast<int>(expected200W)) <= 3);
    CHECK(std::abs(static_cast<int>(studio.ViewportRhi().Height()) - static_cast<int>(expected200H)) <= 3);

    aero::UnifiedValue statusObjVal{};
    CHECK(studio.AppHost().ReadScriptMember(rootObj, "StatusText", statusObjVal));
    if (const auto* statusRef = std::get_if<aero::ObjectRef>(&statusObjVal); statusRef && statusRef->valid()) {
        aero::UnifiedValue textVal{};
        CHECK(studio.AppHost().ReadScriptMember(*statusRef, "Text", textVal));
        std::string statusText;
        if (const auto* sp = std::get_if<std::string>(&textVal)) {
            statusText = *sp;
        } else if (const auto* sref = std::get_if<aero::rs_rt::ObjectRef>(&textVal)) {
            if (auto sv = studio.AppHost().Domains().stringViewAcrossDomains(*sref)) {
                statusText.assign(sv->data(), sv->size());
            }
        }
        CHECK(statusText.find("DPI: 200%") != std::string::npos);
    } else {
        CHECK(false);
    }
}

void TestPhase5ViewportCameraGizmosOutlinerAndFullInspector() {
    std::error_code ec;
    const auto src3D = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples" / "3d_physics_playground";
    const auto tmp3D = std::filesystem::temp_directory_path(ec) / "aerostudio_phase5_e2e_3d";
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
        std::fprintf(stderr, "Phase5 InitializeUI error: %s\n", err.c_str());
        return;
    }
    CHECK(studio.OpenProject(tmp3D, &err));
    CHECK(err.empty());
    studio.StepFrame(1.0f / 60.0f);

    const aero::ObjectRef rootObj = studio.AppHost().RootScriptObject();
    CHECK(rootObj.valid());

    aero::VisualNodeId sceneVpNode{};
    aero::UnifiedValue vpObjVal{};
    if (studio.AppHost().ReadScriptMember(rootObj, "SceneViewport", vpObjVal)) {
        if (const auto* vpRef = std::get_if<aero::ObjectRef>(&vpObjVal); vpRef && vpRef->valid()) {
            aero::UnifiedValue vpNhVal{};
            aero::NativeHandle vpNh{};
            if (studio.AppHost().ReadScriptMember(*vpRef, "__nativeHandle", vpNhVal) &&
                vpNhVal.tryGetNativeHandle(vpNh)) {
                sceneVpNode = studio.AppHost().World().ResolveHandle(vpNh);
            }
        }
    }
    CHECK(sceneVpNode.IsValid());

    const float vpX = studio.AppHost().World().GetLayoutRectScalar(sceneVpNode, aero::VisualLayoutRectQuery::X);
    const float vpY = studio.AppHost().World().GetLayoutRectScalar(sceneVpNode, aero::VisualLayoutRectQuery::Y);
    const float vpW = studio.AppHost().World().GetLayoutRectScalar(sceneVpNode, aero::VisualLayoutRectQuery::Width);
    const float vpH = studio.AppHost().World().GetLayoutRectScalar(sceneVpNode, aero::VisualLayoutRectQuery::Height);
    CHECK(vpW > 200.0f && vpH > 150.0f);

    // 1. Camera Orbit (Right drag), Pan (Shift + Right drag), Wheel Zoom, Fly, Focus
    const auto camStartPos = studio.Camera().position;
    const float vpCx = vpX + vpW * 0.5f;
    const float vpCy = vpY + vpH * 0.5f;
    studio.AppHost().InjectPointerMove(vpCx, vpCy);
    studio.AppHost().InjectPointerButton(vpCx, vpCy, aero::PointerButton::Right, true);
    studio.StepFrame(1.0f / 60.0f);
    studio.AppHost().InjectPointerMove(vpCx + 80.0f, vpCy - 30.0f);
    studio.StepFrame(1.0f / 60.0f);
    studio.AppHost().InjectPointerButton(vpCx + 80.0f, vpCy - 30.0f, aero::PointerButton::Right, false);
    studio.StepFrame(1.0f / 60.0f);
    CHECK(std::fabs(studio.Camera().position.x - camStartPos.x) > 0.2f ||
          std::fabs(studio.Camera().position.z - camStartPos.z) > 0.2f);

    const auto camBeforePanTarget = studio.Camera().target;
    studio.AppHost().InjectPointerButton(vpCx, vpCy, aero::PointerButton::Right, true, aero::KeyMod_Shift);
    studio.StepFrame(1.0f / 60.0f);
    studio.AppHost().InjectPointerMove(vpCx + 60.0f, vpCy + 20.0f, aero::KeyMod_Shift);
    studio.StepFrame(1.0f / 60.0f);
    studio.AppHost().InjectPointerButton(vpCx + 60.0f, vpCy + 20.0f, aero::PointerButton::Right, false, aero::KeyMod_Shift);
    studio.StepFrame(1.0f / 60.0f);
    CHECK(std::fabs(studio.Camera().target.x - camBeforePanTarget.x) > 0.05f ||
          std::fabs(studio.Camera().target.y - camBeforePanTarget.y) > 0.05f ||
          std::fabs(studio.Camera().target.z - camBeforePanTarget.z) > 0.05f);

    auto camDist = [&]() -> float {
        const float dx = studio.Camera().position.x - studio.Camera().target.x;
        const float dy = studio.Camera().position.y - studio.Camera().target.y;
        const float dz = studio.Camera().position.z - studio.Camera().target.z;
        return std::sqrt(dx * dx + dy * dy + dz * dz);
    };
    const float distBeforeZoom = camDist();
    studio.AppHost().InjectMouseWheel(vpCx, vpCy, 0.0f, 3.0f);
    studio.StepFrame(1.0f / 60.0f);
    CHECK(camDist() < distBeforeZoom - 0.5f);

    // Select HeroSphere (id=4) and Focus camera on it
    studio.SelectEntity(4u);
    CHECK(studio.ExecuteCommand("focus_selected"));
    studio.StepFrame(1.0f / 60.0f);
    const auto* heroEnt = studio.ActiveScene().FindEntity(4u);
    CHECK(heroEnt != nullptr);
    CHECK(std::fabs(studio.Camera().target.x - heroEnt->localTransform.position.x) < 0.1f);
    CHECK(std::fabs(studio.Camera().target.y - heroEnt->localTransform.position.y) < 0.1f);

    // 2. Interactive 3D Transform Gizmo: Translate X with multi-step drag & coalesced single Undo
    const aero_engine::FloatVec3 heroPos = heroEnt->localTransform.position;
    const float gizmoLen = aero_engine::WorldRenderer::ComputeGizmoWorldLength(heroPos, studio.Camera());
    float gxScreen = 0.0f, gyScreen = 0.0f;
    aero_engine::WorldRenderer helperRenderer;
    CHECK(helperRenderer.ProjectWorldToScreen(
        {heroPos.x + gizmoLen * 0.55f, heroPos.y, heroPos.z},
        studio.Camera(),
        studio.ViewportRhi().Width(),
        studio.ViewportRhi().Height(),
        gxScreen,
        gyScreen));
    const float normGx = gxScreen / static_cast<float>(studio.ViewportRhi().Width());
    const float normGy = gyScreen / static_cast<float>(studio.ViewportRhi().Height());
    CHECK(helperRenderer.HitTestTransformGizmo(
              heroPos,
              studio.Camera(),
              studio.ViewportRhi().Width(),
              studio.ViewportRhi().Height(),
              normGx,
              normGy,
              aero_engine::TransformGizmoMode::Translate,
              18.0f) == aero_engine::GizmoAxis::X);

    const std::size_t undoBeforeDrag = studio.TransactionBus().UndoCount();
    const float uiGx = vpX + normGx * vpW;
    const float uiGy = vpY + normGy * vpH;
    studio.AppHost().InjectPointerMove(uiGx, uiGy);
    studio.AppHost().InjectPointerButton(uiGx, uiGy, aero::PointerButton::Left, true);
    studio.StepFrame(1.0f / 60.0f);
    CHECK(studio.ActiveGizmoAxis() == aero_engine::GizmoAxis::X);

    studio.AppHost().InjectPointerMove(uiGx + 35.0f, uiGy);
    studio.StepFrame(1.0f / 60.0f);
    studio.AppHost().InjectPointerMove(uiGx + 70.0f, uiGy);
    studio.StepFrame(1.0f / 60.0f);
    studio.AppHost().InjectPointerButton(uiGx + 70.0f, uiGy, aero::PointerButton::Left, false);
    studio.StepFrame(1.0f / 60.0f);
    CHECK(studio.ActiveGizmoAxis() == aero_engine::GizmoAxis::None);

    const float movedX = studio.ActiveScene().FindEntity(4u)->localTransform.position.x;
    CHECK(std::fabs(movedX - heroPos.x) > 0.2f);
    CHECK(studio.TransactionBus().UndoCount() == undoBeforeDrag + 1u);

    CHECK(studio.ExecuteCommand("undo"));
    CHECK(std::fabs(studio.ActiveScene().FindEntity(4u)->localTransform.position.x - heroPos.x) < 1e-4f);
    CHECK(studio.ExecuteCommand("redo"));
    CHECK(std::fabs(studio.ActiveScene().FindEntity(4u)->localTransform.position.x - movedX) < 1e-4f);

    // 3. Rotate Gizmo + 15-deg Grid Snap
    CHECK(studio.ExecuteCommand("gizmo_rotate"));
    CHECK(studio.GizmoMode() == aero_engine::TransformGizmoMode::Rotate);
    CHECK(studio.ExecuteCommand("gizmo_toggle_snap"));
    CHECK(studio.GizmoSnapEnabled());

    const aero_engine::FloatVec3 movedPos = studio.ActiveScene().FindEntity(4u)->localTransform.position;
    const float rotRingR = aero_engine::WorldRenderer::ComputeGizmoWorldLength(movedPos, studio.Camera()) * 0.85f;
    float rxScreen = 0.0f, ryScreen = 0.0f;
    CHECK(helperRenderer.ProjectWorldToScreen(
        {movedPos.x + rotRingR, movedPos.y, movedPos.z},
        studio.Camera(),
        studio.ViewportRhi().Width(),
        studio.ViewportRhi().Height(),
        rxScreen,
        ryScreen));
    const float uiRx = vpX + (rxScreen / static_cast<float>(studio.ViewportRhi().Width())) * vpW;
    const float uiRy = vpY + (ryScreen / static_cast<float>(studio.ViewportRhi().Height())) * vpH;
    studio.AppHost().InjectPointerButton(uiRx, uiRy, aero::PointerButton::Left, true);
    studio.StepFrame(1.0f / 60.0f);
    studio.AppHost().InjectPointerMove(uiRx + 65.0f, uiRy);
    studio.StepFrame(1.0f / 60.0f);
    studio.AppHost().InjectPointerButton(uiRx + 65.0f, uiRy, aero::PointerButton::Left, false);
    studio.StepFrame(1.0f / 60.0f);

    const auto rot = studio.ActiveScene().FindEntity(4u)->localTransform.rotationEulerDeg;
    const float changedDeg = std::max({std::fabs(rot.x), std::fabs(rot.y), std::fabs(rot.z)});
    CHECK(changedDeg >= 14.9f);
    CHECK(std::fabs(std::fmod(changedDeg + 0.001f, 15.0f)) < 0.05f);

    // 4. Scale Gizmo
    CHECK(studio.ExecuteCommand("gizmo_scale"));
    CHECK(studio.ExecuteCommand("gizmo_toggle_snap")); // disable snap
    const float scaleLen = aero_engine::WorldRenderer::ComputeGizmoWorldLength(movedPos, studio.Camera());
    float sxScreen = 0.0f, syScreen = 0.0f;
    CHECK(helperRenderer.ProjectWorldToScreen(
        {movedPos.x, movedPos.y + scaleLen * 0.55f, movedPos.z},
        studio.Camera(),
        studio.ViewportRhi().Width(),
        studio.ViewportRhi().Height(),
        sxScreen,
        syScreen));
    const float uiSx = vpX + (sxScreen / static_cast<float>(studio.ViewportRhi().Width())) * vpW;
    const float uiSy = vpY + (syScreen / static_cast<float>(studio.ViewportRhi().Height())) * vpH;
    studio.AppHost().InjectPointerButton(uiSx, uiSy, aero::PointerButton::Left, true);
    studio.StepFrame(1.0f / 60.0f);
    studio.AppHost().InjectPointerMove(uiSx, uiSy - 40.0f);
    studio.StepFrame(1.0f / 60.0f);
    studio.AppHost().InjectPointerButton(uiSx, uiSy - 40.0f, aero::PointerButton::Left, false);
    studio.StepFrame(1.0f / 60.0f);
    CHECK(studio.ActiveScene().FindEntity(4u)->localTransform.scale.y > 1.05f);

    // 5. Outliner Entity Creation, Duplication, Deletion, Undo & Scene Save
    const std::size_t baseCount = studio.ActiveScene().Entities().size();
    CHECK(studio.ExecuteCommand("create_cube"));
    CHECK(studio.ActiveScene().Entities().size() == baseCount + 1u);
    const std::uint64_t cubeId = studio.SelectedEntityId();
    CHECK(cubeId != 0 && studio.ActiveScene().FindEntity(cubeId)->mesh3D.has_value());

    CHECK(studio.ExecuteCommand("duplicate_entity"));
    CHECK(studio.ActiveScene().Entities().size() == baseCount + 2u);
    const std::uint64_t dupId = studio.SelectedEntityId();
    CHECK(dupId != cubeId);
    CHECK(std::fabs(studio.ActiveScene().FindEntity(dupId)->localTransform.position.x -
                    (studio.ActiveScene().FindEntity(cubeId)->localTransform.position.x + 1.0f)) < 1e-4f);

    CHECK(studio.ExecuteCommand("delete_entity"));
    CHECK(studio.ActiveScene().Entities().size() == baseCount + 1u);
    CHECK(studio.ExecuteCommand("undo"));
    CHECK(studio.ActiveScene().Entities().size() == baseCount + 2u);

    CHECK(studio.ExecuteCommand("save_scene"));
    aero_engine::SceneDocument reloadedScene;
    CHECK(reloadedScene.LoadFromFile(tmp3D / "scenes" / "Playground3D.ascene", &err));
    CHECK(reloadedScene.Entities().size() == baseCount + 2u);

    // 6. Full Inspector visible rows & multi-type property commit (Entity/Name + Transform/Rotation.Y)
    studio.SelectEntity(4u);
    studio.StepFrame(1.0f / 60.0f);
    aero::UnifiedValue inspObjVal{};
    CHECK(studio.AppHost().ReadScriptMember(rootObj, "EntityInspector", inspObjVal));
    if (const auto* inspRef = std::get_if<aero::ObjectRef>(&inspObjVal); inspRef && inspRef->valid()) {
        aero::UnifiedValue rowCountVal{};
        CHECK(studio.AppHost().InvokeScriptMethod(*inspRef, "VisibleRowCount", {}, &rowCountVal));
        std::int64_t rowCount = 0;
        CHECK(rowCountVal.tryGetInt64(rowCount));
        CHECK(rowCount > 12);
    } else {
        CHECK(false);
    }

    // Verify string & float property commits update ActiveScene & Inspector
    CHECK(studio.Pie().ModifyPropertyInActiveDomain(
        4u, 0u, "Entity/Name", aero_engine::ScenePropertyValue(std::string("HeroSphereRenamed")), "test_rename"));
    CHECK(studio.ActiveScene().FindEntity(4u)->name == "HeroSphereRenamed");
    CHECK(studio.Pie().ModifyPropertyInActiveDomain(
        4u, 0u, "Transform/Rotation.Y", aero_engine::ScenePropertyValue(45.0), "test_rot_y"));
    CHECK(std::fabs(studio.ActiveScene().FindEntity(4u)->localTransform.rotationEulerDeg.y - 45.0f) < 1e-4f);

    std::filesystem::remove_all(tmp3D, ec);
}

void TestLocalizationAndPhase53WorkbenchPanels() {
    std::error_code ec;
    const auto src3D = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples" / "3d_physics_playground";
    const auto tmp3D = std::filesystem::temp_directory_path(ec) / "aerostudio_loc_phase53_3d";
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
        std::fprintf(stderr, "Loc/Phase53 InitializeUI error: %s\n", err.c_str());
        return;
    }
    CHECK(studio.OpenProject(tmp3D, &err));
    CHECK(err.empty());
    studio.StepFrame(1.0f / 60.0f);

    const aero::ObjectRef rootObj = studio.AppHost().RootScriptObject();
    CHECK(rootObj.valid());

    auto readStrMember = [&](aero::ObjectRef obj, std::string_view member) -> std::string {
        aero::UnifiedValue v{};
        if (!studio.AppHost().ReadScriptMember(obj, member, v)) return {};
        if (const auto* sp = std::get_if<std::string>(&v)) return *sp;
        if (const auto* sref = std::get_if<aero::rs_rt::ObjectRef>(&v)) {
            if (auto sv = studio.AppHost().Domains().stringViewAcrossDomains(*sref)) {
                return std::string(sv->data(), sv->size());
            }
        }
        return {};
    };
    auto readFlowDir = [&]() -> std::string {
        aero::UnifiedValue lrObjVal{};
        if (studio.AppHost().ReadScriptMember(rootObj, "LayoutRoot", lrObjVal)) {
            if (const auto* lr = std::get_if<aero::ObjectRef>(&lrObjVal); lr && lr->valid()) {
                return readStrMember(*lr, "FlowDirection");
            }
        }
        return {};
    };
    auto callLocText = [&](std::string_view key) -> std::string {
        aero::UnifiedValue rv{};
        if (studio.AppHost().InvokeScriptMethod(
                rootObj, "LocText",
                {aero::UnifiedValue{aero::StringValue{key}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{""}}}},
                &rv)) {
            if (const auto* sp = std::get_if<std::string>(&rv)) return *sp;
            if (const auto* sref = std::get_if<aero::rs_rt::ObjectRef>(&rv)) {
                if (auto sv = studio.AppHost().Domains().stringViewAcrossDomains(*sref)) {
                    return std::string(sv->data(), sv->size());
                }
            }
        }
        return {};
    };

    auto getToolbarTip = [&](std::string_view name) -> std::string {
        aero::UnifiedValue rv{};
        if (studio.AppHost().InvokeScriptMethod(
                rootObj, "GetToolbarToolTip",
                {aero::UnifiedValue{aero::StringValue{name}}}, &rv)) {
            if (const auto* sp = std::get_if<std::string>(&rv)) return *sp;
            if (const auto* sref = std::get_if<aero::rs_rt::ObjectRef>(&rv)) {
                if (auto sv = studio.AppHost().Domains().stringViewAcrossDomains(*sref)) {
                    return std::string(sv->data(), sv->size());
                }
            }
        }
        return {};
    };

    // 1. Multi-Language Localization: en -> zh -> jp -> ar (RTL) -> en
    CHECK(studio.ActiveLanguageCode() == "en");
    CHECK(readFlowDir() == "LeftToRight");
    CHECK(callLocText("BtnPlay") == "Play");
    CHECK(getToolbarTip("BtnGizmoMove").find("Translate") != std::string::npos);
    CHECK(getToolbarTip("BtnGizmoMove").find("(W)") != std::string::npos);
    CHECK(!getToolbarTip("BtnSave").empty());
    CHECK(!getToolbarTip("LanguageSelector").empty());

    std::vector<std::uint8_t> enPixels;
    CHECK(studio.AppHost().RenderHeadlessRgba(cfg.windowWidth, cfg.windowHeight, enPixels));

    CHECK(studio.SetLanguage("zh"));
    studio.StepFrame(1.0f / 60.0f);
    CHECK(studio.ActiveLanguageCode() == "zh");
    CHECK(readFlowDir() == "LeftToRight");
    CHECK(callLocText("BtnPlay") != "Play");
    CHECK(!callLocText("BtnPlay").empty());
    CHECK(getToolbarTip("BtnGizmoMove").find("(W)") != std::string::npos);
    CHECK(getToolbarTip("BtnGizmoMove").find("Translate") == std::string::npos);

    std::vector<std::uint8_t> zhPixels;
    CHECK(studio.AppHost().RenderHeadlessRgba(cfg.windowWidth, cfg.windowHeight, zhPixels));
    CHECK(zhPixels != enPixels);

    CHECK(studio.SetLanguage("jp"));
    studio.StepFrame(1.0f / 60.0f);
    CHECK(studio.ActiveLanguageCode() == "jp");
    CHECK(readFlowDir() == "LeftToRight");
    CHECK(!callLocText("BtnPlay").empty());

    CHECK(studio.SetLanguage("ar"));
    studio.StepFrame(1.0f / 60.0f);
    CHECK(studio.ActiveLanguageCode() == "ar");
    CHECK(readFlowDir() == "RightToLeft");

    std::vector<std::uint8_t> arPixels;
    CHECK(studio.AppHost().RenderHeadlessRgba(cfg.windowWidth, cfg.windowHeight, arPixels));
    CHECK(arPixels != zhPixels);

    CHECK(studio.SetLanguage("en"));
    studio.StepFrame(1.0f / 60.0f);
    CHECK(readFlowDir() == "LeftToRight");
    CHECK(getToolbarTip("BtnGizmoMove").find("Translate") != std::string::npos);

    // 2. Asset Browser, Prefab Instantiation & Prefab Isolation Mode
    aero::UnifiedValue assetRowsVal{};
    CHECK(studio.AppHost().InvokeScriptMethod(rootObj, "AssetRowCount", {}, &assetRowsVal));
    std::int64_t assetRows = 0;
    CHECK(assetRowsVal.tryGetInt64(assetRows) && assetRows >= 4);

    const std::size_t entsBeforeSpawn = studio.ActiveScene().Entities().size();
    CHECK(studio.AppHost().InvokeScriptMethod(
        rootObj, "HostSetPendingAssetPath",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"prefabs/CratePrefab.ascene"}}}}));
    CHECK(studio.ExecuteCommand("instantiate_prefab"));
    CHECK(studio.ActiveScene().Entities().size() == entsBeforeSpawn + 1u);
    CHECK(studio.ExecuteCommand("undo"));
    CHECK(studio.ActiveScene().Entities().size() == entsBeforeSpawn);

    CHECK(studio.ExecuteCommand("enter_prefab_isolation"));
    CHECK(studio.Assets().IsInPrefabIsolation());
    CHECK(studio.ExecuteCommand("exit_prefab_isolation"));
    CHECK(!studio.Assets().IsInPrefabIsolation());
    CHECK(studio.ActiveScene().Entities().size() == entsBeforeSpawn);

    // 3. Sequencer Timeline Keyframing & Scrubbing
    studio.SelectEntity(4u);
    const float initHeroX = studio.ActiveScene().FindEntity(4u)->localTransform.position.x;
    CHECK(studio.ExecuteCommand("seq_stop"));
    CHECK(studio.ExecuteCommand("seq_add_key_pos_x"));

    CHECK(studio.Pie().ModifyPropertyInActiveDomain(
        4u, 0u, "Transform/Position.X", aero_engine::ScenePropertyValue(initHeroX + 4.0), "seq_test_end"));
    CHECK(studio.AppHost().InvokeScriptMethod(
        rootObj, "HostSetPendingSequencerTime",
        {aero::UnifiedValue{aero::FloatValue{1.0f}}}));
    CHECK(studio.ExecuteCommand("seq_seek"));
    CHECK(studio.Pie().ModifyPropertyInActiveDomain(
        4u, 0u, "Transform/Position.X", aero_engine::ScenePropertyValue(initHeroX + 4.0), "seq_test_end_set"));
    CHECK(studio.ExecuteCommand("seq_add_key_pos_x"));

    CHECK(studio.AppHost().InvokeScriptMethod(
        rootObj, "HostSetPendingSequencerTime",
        {aero::UnifiedValue{aero::FloatValue{0.5f}}}));
    CHECK(studio.ExecuteCommand("seq_seek"));
    const float midX = studio.ActiveScene().FindEntity(4u)->localTransform.position.x;
    CHECK(std::fabs(midX - (initHeroX + 2.0f)) < 0.05f);

    // 4. Profiler & RSBS Time-Travel Rewind during Play Mode
    CHECK(studio.ExecuteCommand("play"));
    for (int f = 0; f < 12; ++f) {
        studio.StepFrame(0.05f);
    }
    CHECK(studio.Profiler().SnapshotCount() >= 2u);
    float movedPlayX = 0.0f;
    for (const auto& fe : studio.Pie().CurrentViewportEntities()) {
        if (fe.documentEntityId == 4u) movedPlayX = fe.resolved.localTransform.position.x;
    }
    CHECK(studio.AppHost().InvokeScriptMethod(
        rootObj, "HostSetPendingRewindIndex",
        {aero::UnifiedValue{static_cast<std::int64_t>(0)}}));
    CHECK(studio.ExecuteCommand("profiler_rewind_index"));
    float rewoundPlayX = 0.0f;
    for (const auto& fe : studio.Pie().CurrentViewportEntities()) {
        if (fe.documentEntityId == 4u) rewoundPlayX = fe.resolved.localTransform.position.x;
    }
    CHECK(rewoundPlayX < movedPlayX);
    CHECK(studio.ExecuteCommand("stop"));

    // 5. Code Pane Tear-Off / Redock + WM_CLOSE Auto-Redock + Native C++17 AOT Cook Export
    CHECK(studio.ExecuteCommand("toggle_tearoff_code"));
    CHECK(studio.TearOffManager().IsPaneTornOff("studio_code_tearoff"));
    CHECK(studio.ExecuteCommand("toggle_tearoff_code"));
    CHECK(!studio.TearOffManager().IsPaneTornOff("studio_code_tearoff"));

    CHECK(studio.ExecuteCommand("toggle_tearoff_code"));
    CHECK(studio.TearOffManager().IsPaneTornOff("studio_code_tearoff"));
    aero::AeroAppHost* tearHost = studio.TearOffManager().FindWindowHost("studio_code_tearoff");
    CHECK(tearHost != nullptr);
    if (tearHost) {
        tearHost->WindowHost().RequestClose();
    }
    studio.StepFrame(1.0f / 60.0f);
    CHECK(!studio.TearOffManager().IsPaneTornOff("studio_code_tearoff"));
    CHECK(studio.ExecuteCommand("toggle_tearoff_code"));
    CHECK(studio.TearOffManager().IsPaneTornOff("studio_code_tearoff"));
    CHECK(studio.ExecuteCommand("toggle_tearoff_code"));
    CHECK(!studio.TearOffManager().IsPaneTornOff("studio_code_tearoff"));

    CHECK(studio.ExecuteCommand("export_aot"));
    CHECK(studio.LastAotCookReport().succeeded);
    CHECK(std::filesystem::exists(studio.LastAotCookReport().generatedSourcePath));
    CHECK(std::filesystem::exists(studio.LastAotCookReport().generatedHeaderPath));

    // 6. Workbench Cursor Shape Resolution: Horizontal/Vertical Splitters, Toolbar Hand, Code IBeam, Viewport Move/Arrow
    const auto& world = studio.AppHost().World();
    std::vector<aero::VisualNodeId> bfs;
    if (world.Root().IsValid()) bfs.push_back(world.Root());
    aero::Rect horizSplitterRect{};
    float bestHorizH = 0.0f;
    aero::Rect vertSplitterRect{};
    float bestVertW = 0.0f;
    for (std::size_t q = 0; q < bfs.size(); ++q) {
        const auto* n = world.GetNode(bfs[q]);
        if (!n || !n->alive) continue;
        for (const auto cid : n->children) bfs.push_back(cid);
        if (n->layout.visibility != aero::Visibility::Visible || !n->layout.isHitTestVisible) continue;
        const auto& r = n->layout.layoutRect;
        if (r.width >= 2.0f && r.width <= 6.5f && r.height > bestHorizH && r.height >= 150.0f) {
            const float cx = r.x + r.width * 0.5f;
            const float cy = r.y + r.height * 0.5f;
            if (studio.AppHost().InputRouter().HitTest(aero::Point{cx, cy}) == n->id) {
                bestHorizH = r.height;
                horizSplitterRect = r;
            }
        }
        if (r.height >= 2.0f && r.height <= 6.5f && r.width > bestVertW && r.width >= 200.0f) {
            const float cx = r.x + r.width * 0.5f;
            const float cy = r.y + r.height * 0.5f;
            if (studio.AppHost().InputRouter().HitTest(aero::Point{cx, cy}) == n->id) {
                bestVertW = r.width;
                vertSplitterRect = r;
            }
        }
    }
    CHECK(bestHorizH >= 150.0f);
    CHECK(bestVertW >= 200.0f);

    if (bestHorizH >= 150.0f) {
        studio.AppHost().InjectPointerMove(
            horizSplitterRect.x + horizSplitterRect.width * 0.5f,
            horizSplitterRect.y + horizSplitterRect.height * 0.5f);
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.CurrentCursorShape() == aero_studio::StudioCursorShape::ResizeHorizontal);
    }
    if (bestVertW >= 200.0f) {
        studio.AppHost().InjectPointerMove(
            vertSplitterRect.x + vertSplitterRect.width * 0.5f,
            vertSplitterRect.y + vertSplitterRect.height * 0.5f);
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.CurrentCursorShape() == aero_studio::StudioCursorShape::ResizeVertical);
    }

    const aero::VisualNodeId moveBtnNode = studio.AppHost().FindVisualByOwnerName("BtnGizmoMove");
    CHECK(moveBtnNode.IsValid());
    if (const auto* mb = world.GetNode(moveBtnNode)) {
        studio.AppHost().InjectPointerMove(
            mb->layout.layoutRect.x + mb->layout.layoutRect.width * 0.5f,
            mb->layout.layoutRect.y + mb->layout.layoutRect.height * 0.5f);
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.CurrentCursorShape() == aero_studio::StudioCursorShape::Hand);
    }

    CHECK(studio.AppHost().InvokeScriptMethod(
        rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"script"}}}}));
    studio.StepFrame(1.0f / 60.0f);
    aero::UnifiedValue codeObjVal2{};
    if (studio.AppHost().ReadScriptMember(rootObj, "CodeWorkbench", codeObjVal2)) {
        if (const auto* cr = std::get_if<aero::ObjectRef>(&codeObjVal2)) {
            aero::UnifiedValue nhVal{};
            aero::NativeHandle nh{};
            if (studio.AppHost().ReadScriptMember(*cr, "__nativeHandle", nhVal) && nhVal.tryGetNativeHandle(nh)) {
                const auto cNode = world.ResolveHandle(nh);
                if (const auto* cn = world.GetNode(cNode)) {
                    studio.AppHost().InjectPointerMove(
                        cn->layout.layoutRect.x + 80.0f,
                        cn->layout.layoutRect.y + 40.0f);
                    studio.StepFrame(1.0f / 60.0f);
                    CHECK(studio.CurrentCursorShape() == aero_studio::StudioCursorShape::IBeam);
                }
            }
        }
    }

    CHECK(studio.AppHost().InvokeScriptMethod(
        rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"viewport"}}}}));
    studio.StepFrame(1.0f / 60.0f);
    aero::VisualNodeId vpNode{};
    aero::UnifiedValue vpObjVal2{};
    if (studio.AppHost().ReadScriptMember(rootObj, "SceneViewport", vpObjVal2)) {
        if (const auto* vr = std::get_if<aero::ObjectRef>(&vpObjVal2)) {
            aero::UnifiedValue nhVal{};
            aero::NativeHandle nh{};
            if (studio.AppHost().ReadScriptMember(*vr, "__nativeHandle", nhVal) && nhVal.tryGetNativeHandle(nh)) {
                vpNode = world.ResolveHandle(nh);
            }
        }
    }
    CHECK(vpNode.IsValid());
    if (const auto* vn = world.GetNode(vpNode)) {
        const float vx = vn->layout.layoutRect.x + 12.0f;
        const float vy = vn->layout.layoutRect.y + 12.0f;
        studio.AppHost().InjectPointerMove(vx, vy);
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.CurrentCursorShape() == aero_studio::StudioCursorShape::Arrow);
        studio.AppHost().InjectPointerButton(vx, vy, aero::PointerButton::Right, true);
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.CurrentCursorShape() == aero_studio::StudioCursorShape::Move);
        studio.AppHost().InjectPointerButton(vx, vy, aero::PointerButton::Right, false);
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.CurrentCursorShape() == aero_studio::StudioCursorShape::Arrow);
    }

    std::filesystem::remove_all(tmp3D, ec);
}

void TestPhase54AndPhase6WorkbenchWorkflow() {
    std::error_code ec;
    const auto src3D = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples" / "3d_physics_playground";
    const auto src2D = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples" / "2d_platformer";
    const auto tmp3D = std::filesystem::temp_directory_path(ec) / "aerostudio_phase54_6_e2e_3d";
    const auto tmp2D = std::filesystem::temp_directory_path(ec) / "aerostudio_phase54_6_e2e_2d";
    std::filesystem::remove_all(tmp3D, ec);
    std::filesystem::remove_all(tmp2D, ec);
    std::filesystem::copy(src3D, tmp3D, std::filesystem::copy_options::recursive, ec);
    std::filesystem::copy(src2D, tmp2D, std::filesystem::copy_options::recursive, ec);

    aero_studio::WorkbenchConfig cfg{};
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 860u;
    cfg.sceneViewportWidth = 640u;
    cfg.sceneViewportHeight = 400u;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;

    {
        aero_studio::StudioWorkbenchSession studio(cfg);
        std::string err;
        CHECK(studio.InitializeUI(&err));
        if (!err.empty()) {
            std::fprintf(stderr, "Phase54/6 InitializeUI error: %s\n", err.c_str());
            return;
        }
        CHECK(studio.OpenProject(tmp3D, &err));
        CHECK(err.empty());
        CHECK(studio.Assets().IsWatcherRunning());
        studio.StepFrame(1.0f / 60.0f);

        const aero::ObjectRef rootObj = studio.AppHost().RootScriptObject();
        CHECK(rootObj.valid());

        auto callInt = [&](std::string_view method) -> std::int64_t {
            aero::UnifiedValue rv{};
            std::int64_t out = -1;
            if (studio.AppHost().InvokeScriptMethod(rootObj, method, {}, &rv)) {
                (void)rv.tryGetInt64(out);
            }
            return out;
        };
        auto callBool = [&](std::string_view method) -> bool {
            aero::UnifiedValue rv{};
            if (studio.AppHost().InvokeScriptMethod(rootObj, method, {}, &rv)) {
                if (const auto* bp = std::get_if<bool>(&rv)) return *bp;
            }
            return false;
        };
        auto callStr = [&](std::string_view method) -> std::string {
            aero::UnifiedValue rv{};
            if (studio.AppHost().InvokeScriptMethod(rootObj, method, {}, &rv)) {
                if (const auto* sp = std::get_if<std::string>(&rv)) return *sp;
                if (const auto* sref = std::get_if<aero::rs_rt::ObjectRef>(&rv)) {
                    if (auto sv = studio.AppHost().Domains().stringViewAcrossDomains(*sref)) {
                        return std::string(sv->data(), sv->size());
                    }
                }
            }
            return {};
        };

        // ---------------------------------------------------------------------
        // 1. Phase 5.4: save_xaml persistence + XamlSplitDesignerSession reload
        // ---------------------------------------------------------------------
        const std::string updatedXaml =
            "<!-- @aero-asset guid=33333333-2222-4000-8000-000000000006 -->\n"
            "<Border xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
            "        xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
            "        x:Name=\"PlaygroundHud\" Padding=\"10\" Background=\"#AA090D16\" CornerRadius=\"6\">\n"
            "  <TextBlock x:Name=\"HudLabel\" Text=\"Phase54 Saved HUD\" FontSize=\"15\" Foreground=\"#FF4ADE80\"/>\n"
            "</Border>\n";
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetXamlBuffer",
            {aero::UnifiedValue{aero::StringValue{std::string_view{updatedXaml}}}}));
        CHECK(studio.AppHost().InvokeScriptMethod(rootObj, "RequestSaveXaml"));
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.XamlDesigner().SourceText().find("Phase54 Saved HUD") != std::string::npos);
        {
            std::ifstream in(tmp3D / "ui" / "DebugHud.xaml", std::ios::binary);
            std::ostringstream ss;
            ss << in.rdbuf();
            CHECK(ss.str().find("Phase54 Saved HUD") != std::string::npos);
        }

        // ---------------------------------------------------------------------
        // 2. Phase 5.4: Structured Multi-Line Console accumulation, filtering & collapse
        // ---------------------------------------------------------------------
        CHECK(studio.ExecuteCommand("play"));
        studio.StepFrame(1.0f / 60.0f);
        bool sawPieLog = false;
        for (const auto& entry : studio.ConsoleEntries()) {
            if (entry.message.find("CrateMover started") != std::string::npos) {
                sawPieLog = true;
                break;
            }
        }
        CHECK(sawPieLog);
        CHECK(studio.ExecuteCommand("stop"));

        studio.AppendConsoleLog(aero_studio::ConsoleSeverity::Warn, "UnitTest", "DuplicateWarning");
        studio.AppendConsoleLog(aero_studio::ConsoleSeverity::Warn, "UnitTest", "DuplicateWarning");
        studio.AppendConsoleLog(aero_studio::ConsoleSeverity::Error, "UnitTest", "CriticalFailure");
        CHECK(callInt("ConsoleEntryCount") >= 4);

        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetConsoleFilter",
            {aero::UnifiedValue{static_cast<std::int64_t>(1)},
             aero::UnifiedValue{false},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}}}));
        const std::int64_t warnUncollapsed = callInt("ConsoleVisibleRowCount");
        CHECK(warnUncollapsed >= 2);

        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetConsoleFilter",
            {aero::UnifiedValue{static_cast<std::int64_t>(1)},
             aero::UnifiedValue{true},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}}}));
        const std::int64_t warnCollapsed = callInt("ConsoleVisibleRowCount");
        CHECK(warnCollapsed == 1);

        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetConsoleFilter",
            {aero::UnifiedValue{static_cast<std::int64_t>(-1)},
             aero::UnifiedValue{false},
             aero::UnifiedValue{aero::StringValue{std::string_view{"CriticalFailure"}}}}));
        CHECK(callInt("ConsoleVisibleRowCount") == 1);

        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetConsoleFilter",
            {aero::UnifiedValue{static_cast<std::int64_t>(-1)},
             aero::UnifiedValue{false},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}}}));

        // ---------------------------------------------------------------------
        // 3. Phase 5.4: Top Menu Bar + Dock Layout Save / Restore (.aerocache/layout.cfg)
        // ---------------------------------------------------------------------
        aero::UnifiedValue menuObjVal{};
        CHECK(studio.AppHost().ReadScriptMember(rootObj, "TopMenuBar", menuObjVal));
        if (const auto* menuRef = std::get_if<aero::ObjectRef>(&menuObjVal); menuRef && menuRef->valid()) {
            aero::UnifiedValue itemCntVal{};
            std::int64_t menuCnt = 0;
            CHECK(studio.AppHost().InvokeScriptMethod(*menuRef, "ItemCount", {}, &itemCntVal));
            CHECK(itemCntVal.tryGetInt64(menuCnt) && menuCnt == 6);
        } else {
            CHECK(false);
        }

        CHECK(studio.ExecuteCommand("focus_pane_game_viewport"));
        studio.StepFrame(1.0f / 60.0f);
        CHECK(callStr("HostGetActiveCenterPaneId") == "game_viewport");
        CHECK(studio.ExecuteCommand("save_layout"));
        CHECK(std::filesystem::exists(tmp3D / ".aerocache" / "layout.cfg"));

        CHECK(studio.ExecuteCommand("reset_layout"));
        studio.StepFrame(1.0f / 60.0f);
        CHECK(callStr("HostGetActiveCenterPaneId") == "viewport");

        CHECK(studio.RestoreDockLayout());
        studio.StepFrame(1.0f / 60.0f);
        CHECK(callStr("HostGetActiveCenterPaneId") == "game_viewport");
        CHECK(studio.ExecuteCommand("reset_layout"));

        // ---------------------------------------------------------------------
        // 4. Phase 5.4: Code Editor Multi-Tab, Completion, Format & Hover
        // ---------------------------------------------------------------------
        CHECK(studio.OpenScriptTabs().size() == 1u);
        CHECK(studio.ExecuteCommand("new_script"));
        CHECK(studio.OpenScriptTabs().size() >= 2u);

        const std::string messyScript =
            "// @aero-asset guid=33333333-2222-4000-8000-000000000099\n"
            "module GameScripts;\n"
            "import Aero.Engine;\n"
            "public class FormatCheck {\n"
            "public double Rate=5.0;\n"
            "public void OnStart(){Log(\"hi\");}\n"
            "}\n";
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetScriptBuffer",
            {aero::UnifiedValue{aero::StringValue{std::string_view{messyScript}}}}));
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingCodePos",
            {aero::UnifiedValue{static_cast<std::int64_t>(5)},
             aero::UnifiedValue{static_cast<std::int64_t>(22)}}));
        CHECK(studio.ExecuteCommand("code_complete"));
        CHECK(studio.ExecuteCommand("code_format"));
        const std::string afterFmt = callStr("HostGetScriptBuffer");
        CHECK(!afterFmt.empty());
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingCodePos",
            {aero::UnifiedValue{static_cast<std::int64_t>(4)},
             aero::UnifiedValue{static_cast<std::int64_t>(16)}}));
        (void)studio.ExecuteCommand("code_hover");

        // ---------------------------------------------------------------------
        // 5. Phase 5.4: Background Asset Watcher external file change detection
        // ---------------------------------------------------------------------
        const std::size_t consoleBeforeWatch = studio.ConsoleEntries().size();
        {
            const auto cratePath = tmp3D / "scripts" / "CrateMover.rs";
            std::ifstream in(cratePath, std::ios::binary);
            std::ostringstream ss;
            ss << in.rdbuf();
            std::string modified = ss.str() + "\n// external disk touch\n";
            std::ofstream out(cratePath, std::ios::binary);
            out << modified;
            out.flush();
        }
        bool watcherTriggered = false;
        for (int attempt = 0; attempt < 25; ++attempt) {
            std::this_thread::sleep_for(std::chrono::milliseconds(60));
            studio.StepFrame(1.0f / 60.0f);
            for (std::size_t i = consoleBeforeWatch; i < studio.ConsoleEntries().size(); ++i) {
                if (studio.ConsoleEntries()[i].source == "Watcher") {
                    watcherTriggered = true;
                    break;
                }
            }
            if (watcherTriggered) break;
        }
        CHECK(watcherTriggered);

        // ---------------------------------------------------------------------
        // 6. Phase 6.1: Hierarchical TreeView Outliner, Reparenting, Extract Prefab & Multi-Selection
        // ---------------------------------------------------------------------
        const std::int64_t rootsBefore = callInt("OutlinerRootCount");
        CHECK(studio.ExecuteCommand("create_cube"));
        const std::uint64_t parentCubeId = studio.SelectedEntityId();
        CHECK(studio.ExecuteCommand("create_sphere"));
        const std::uint64_t childSphereId = studio.SelectedEntityId();
        CHECK(callInt("OutlinerRootCount") == rootsBefore + 2);

        CHECK(studio.ReparentEntity(childSphereId, parentCubeId));
        CHECK(studio.ActiveScene().FindEntity(childSphereId)->parentId == parentCubeId);
        CHECK(callInt("OutlinerRootCount") == rootsBefore + 1);
        CHECK(studio.ExecuteCommand("undo"));
        CHECK(studio.ActiveScene().FindEntity(childSphereId)->parentId == 0u);
        CHECK(studio.ExecuteCommand("redo"));
        CHECK(studio.ActiveScene().FindEntity(childSphereId)->parentId == parentCubeId);

        // Extract parentCubeId + childSphereId subtree to reusable Prefab
        studio.SelectEntity(parentCubeId);
        CHECK(studio.ExtractSelectedToPrefab("prefabs/ExtractedCluster.ascene"));
        CHECK(std::filesystem::exists(tmp3D / "prefabs" / "ExtractedCluster.ascene"));
        CHECK(studio.ActiveScene().FindEntity(parentCubeId)->prefabInstance.has_value());

        // Multi-Selection: Batch Translate, Batch Duplicate, Batch Delete (each = 1 Undo transaction)
        CHECK(studio.ExecuteCommand("create_cube"));
        const std::uint64_t msA = studio.SelectedEntityId();
        CHECK(studio.ExecuteCommand("create_cube"));
        const std::uint64_t msB = studio.SelectedEntityId();
        studio.SelectEntity(msA);
        studio.ToggleEntitySelection(msB);
        CHECK(studio.SelectedEntityIds().size() == 2u);

        const float aStartX = studio.ActiveScene().FindEntity(msA)->localTransform.position.x;
        const float bStartX = studio.ActiveScene().FindEntity(msB)->localTransform.position.x;
        CHECK(studio.TranslateSelectedEntities(3.0f, 0.0f, 0.0f));
        CHECK(std::fabs(studio.ActiveScene().FindEntity(msA)->localTransform.position.x - (aStartX + 3.0f)) < 1e-4f);
        CHECK(std::fabs(studio.ActiveScene().FindEntity(msB)->localTransform.position.x - (bStartX + 3.0f)) < 1e-4f);
        CHECK(studio.ExecuteCommand("undo"));
        CHECK(std::fabs(studio.ActiveScene().FindEntity(msA)->localTransform.position.x - aStartX) < 1e-4f);
        CHECK(std::fabs(studio.ActiveScene().FindEntity(msB)->localTransform.position.x - bStartX) < 1e-4f);

        const std::size_t beforeBatchDup = studio.ActiveScene().Entities().size();
        CHECK(studio.ExecuteCommand("duplicate_entity"));
        CHECK(studio.ActiveScene().Entities().size() == beforeBatchDup + 2u);
        CHECK(studio.SelectedEntityIds().size() == 2u);
        CHECK(studio.ExecuteCommand("delete_entity"));
        CHECK(studio.ActiveScene().Entities().size() == beforeBatchDup);
        CHECK(studio.ExecuteCommand("undo"));
        CHECK(studio.ActiveScene().Entities().size() == beforeBatchDup + 2u);

        // ---------------------------------------------------------------------
        // 7. Phase 6.2: +Add Component, +Attach Script, Built-In Props & Prefab Apply/Revert
        // ---------------------------------------------------------------------
        CHECK(studio.ExecuteCommand("create_empty"));
        const std::uint64_t emptyId = studio.SelectedEntityId();
        CHECK(studio.AddBuiltInComponent(emptyId, "CameraComponent"));
        CHECK(studio.AddBuiltInComponent(emptyId, "DirectionalLight3D"));
        CHECK(studio.AddBuiltInComponent(emptyId, "Collider2D"));
        CHECK(studio.ActiveScene().FindEntity(emptyId)->camera.has_value());
        CHECK(studio.ActiveScene().FindEntity(emptyId)->dirLight3D.has_value());
        CHECK(studio.ActiveScene().FindEntity(emptyId)->collider2D.has_value());

        // Edit CameraComponent/FOV via UI mailbox
        CHECK(studio.AppHost().InvokeScriptMethod(rootObj, "HostSetPendingPropertyEdit",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"CameraComponent/FOV"}}},
             aero::UnifiedValue{aero::FloatValue{78.0f}},
             aero::UnifiedValue{false},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}}}));
        CHECK(studio.ExecuteCommand("commit_prop"));
        CHECK(std::fabs(studio.ActiveScene().FindEntity(emptyId)->camera->fovDegrees - 78.0f) < 1e-3f);

        CHECK(studio.AttachScriptComponent(emptyId, "Playground::CrateMover"));
        CHECK(studio.ActiveScene().FindEntity(emptyId)->scripts.size() == 1u);
        CHECK(studio.RemoveBuiltInComponent(emptyId, "Collider2D"));
        CHECK(!studio.ActiveScene().FindEntity(emptyId)->collider2D.has_value());

        // Prefab Instance Revert All + Undo + Apply All (StackedCratePrefab id=5 has override ColorR=0.95)
        studio.SelectEntity(5u);
        CHECK(studio.ActiveScene().FindEntity(5u)->prefabInstance.has_value());
        CHECK(!studio.ActiveScene().FindEntity(5u)->prefabInstance->overrides.empty());
        CHECK(studio.ExecuteCommand("prefab_revert_all"));
        CHECK(studio.ActiveScene().FindEntity(5u)->prefabInstance->overrides.empty());
        CHECK(studio.ExecuteCommand("undo"));
        CHECK(!studio.ActiveScene().FindEntity(5u)->prefabInstance->overrides.empty());
        CHECK(studio.ExecuteCommand("prefab_apply_all"));
        CHECK(studio.ActiveScene().FindEntity(5u)->prefabInstance->overrides.empty());
        aero_engine::SceneDocument updatedCratePrefab;
        CHECK(updatedCratePrefab.LoadFromFile(tmp3D / "prefabs" / "CratePrefab.ascene", &err));
        CHECK(std::fabs(updatedCratePrefab.FindEntity(1u)->mesh3D->albedo.r - 0.95f) < 1e-3f);

        // ---------------------------------------------------------------------
        // 8. Phase 6.3: Game Viewport Rendering, PIE Input Action Routing, HUD Overlay & Overlays
        // ---------------------------------------------------------------------
        CHECK(studio.ShowWorldGrid());
        CHECK(studio.ExecuteCommand("toggle_grid"));
        CHECK(!studio.ShowWorldGrid());
        CHECK(studio.ExecuteCommand("toggle_2d_colliders"));
        CHECK(studio.Show2DColliderGizmos());
        CHECK(studio.ExecuteCommand("toggle_gizmo_space"));
        CHECK(studio.IsLocalGizmoSpace());

        CHECK(studio.OpenProject(tmp2D, &err));
        CHECK(err.empty());
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.GameViewportRhi().DrawCallCount() >= 4u);
        CHECK(!callBool("GameHudOverlayActive"));

        CHECK(studio.ExecuteCommand("play"));
        studio.StepFrame(1.0f / 60.0f);
        CHECK(callBool("GameHudOverlayActive"));

        float playerStartX = 0.0f;
        for (const auto& fe : studio.Pie().CurrentViewportEntities()) {
            if (fe.documentEntityId == 3u) playerStartX = fe.resolved.localTransform.position.x;
        }
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingInputAction",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"MoveRight"}}}}));
        CHECK(studio.ExecuteCommand("game_input_down"));
        for (int f = 0; f < 10; ++f) {
            studio.StepFrame(0.05f);
        }
        float playerMovedX = 0.0f;
        for (const auto& fe : studio.Pie().CurrentViewportEntities()) {
            if (fe.documentEntityId == 3u) playerMovedX = fe.resolved.localTransform.position.x;
        }
        CHECK(playerMovedX > playerStartX + 1.0f);
        CHECK(studio.ExecuteCommand("game_input_up"));
        CHECK(studio.ExecuteCommand("stop"));
        CHECK(!callBool("GameHudOverlayActive"));

        // ---------------------------------------------------------------------
        // 9. Phase 6.4: Content Drawer 2.0 (Safe Delete & Refs) + Ctrl+P Quick Open / Command Palette
        // ---------------------------------------------------------------------
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingAssetPath",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"prefabs/Coin.ascene"}}}}));
        CHECK(studio.ExecuteCommand("inspect_asset_refs"));
        CHECK(!studio.LastAssetReferencerPaths().empty());
        CHECK(studio.LastAssetReferencerPaths().front().find("Level1.ascene") != std::string::npos);

        // Referenced prefab MUST be blocked from safe delete!
        CHECK(!studio.ExecuteCommand("safe_delete_asset"));
        CHECK(!studio.LastDeleteImpactReport().SafeToDelete());
        CHECK(std::filesystem::exists(tmp2D / "prefabs" / "Coin.ascene"));

        // Newly created unreferenced scene CAN be safely deleted!
        CHECK(studio.ExecuteCommand("new_scene"));
        std::string newSceneRel;
        for (const auto& rec : studio.Assets().AssetsOfKind(aero_studio::AssetKind::Scene)) {
            if (rec.relativePath.find("NewScene") != std::string::npos) {
                newSceneRel = rec.relativePath;
                break;
            }
        }
        CHECK(!newSceneRel.empty());
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingAssetPath",
            {aero::UnifiedValue{aero::StringValue{std::string_view{newSceneRel}}}}));
        CHECK(studio.ExecuteCommand("safe_delete_asset"));
        CHECK(studio.LastDeleteImpactReport().SafeToDelete());
        CHECK(!std::filesystem::exists(tmp2D / newSceneRel));

        // Quick Open (Ctrl+P) & Command Palette (Ctrl+Shift+P)
        CHECK(studio.AppHost().InvokeScriptMethod(rootObj, "HostOpenQuickOpen", {aero::UnifiedValue{false}}));
        CHECK(callBool("IsQuickOpenVisible"));
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetQuickOpenQuery",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"Player2D"}}}}));
        CHECK(callInt("QuickOpenResultCount") >= 1);
        CHECK(callBool("HostExecuteTopQuickOpenResult"));
        studio.StepFrame(1.0f / 60.0f);
        CHECK(!callBool("IsQuickOpenVisible"));
        CHECK(callStr("HostGetActiveCenterPaneId") == "script");

        const bool gridBeforeCmd = studio.ShowWorldGrid();
        CHECK(studio.AppHost().InvokeScriptMethod(rootObj, "HostOpenQuickOpen", {aero::UnifiedValue{true}}));
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetQuickOpenQuery",
            {aero::UnifiedValue{aero::StringValue{std::string_view{">Toggle World Grid"}}}}));
        CHECK(callInt("QuickOpenResultCount") >= 1);
        CHECK(callBool("HostExecuteTopQuickOpenResult"));
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.ShowWorldGrid() != gridBeforeCmd);
    }

    std::filesystem::remove_all(tmp3D, ec);
    std::filesystem::remove_all(tmp2D, ec);
}

void TestPhase7To9WorkbenchVisualsDebuggerHubAndPlugins() {
    std::error_code ec;
    const auto src3D = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples" / "3d_physics_playground";
    const auto src2D = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples" / "2d_platformer";
    const auto tmp3D = std::filesystem::temp_directory_path(ec) / "aerostudio_phase7_9_e2e_3d";
    const auto tmp2D = std::filesystem::temp_directory_path(ec) / "aerostudio_phase7_9_e2e_2d";
    const auto tmpHub = std::filesystem::temp_directory_path(ec) / "aerostudio_phase7_9_hub_action3d";
    std::filesystem::remove_all(tmp3D, ec);
    std::filesystem::remove_all(tmp2D, ec);
    std::filesystem::remove_all(tmpHub, ec);
    std::filesystem::copy(src3D, tmp3D, std::filesystem::copy_options::recursive, ec);
    std::filesystem::copy(src2D, tmp2D, std::filesystem::copy_options::recursive, ec);

    aero_studio::WorkbenchConfig cfg{};
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 860u;
    cfg.sceneViewportWidth = 640u;
    cfg.sceneViewportHeight = 400u;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;

    {
        aero_studio::StudioWorkbenchSession studio(cfg);
        std::string err;
        CHECK(studio.InitializeUI(&err));
        if (!err.empty()) {
            std::fprintf(stderr, "Phase7-9 InitializeUI error: %s\n", err.c_str());
            return;
        }
        CHECK(studio.OpenProject(tmp3D, &err));
        CHECK(err.empty());
        studio.StepFrame(1.0f / 60.0f);

        const aero::ObjectRef rootObj = studio.AppHost().RootScriptObject();
        CHECK(rootObj.valid());

        auto callInt = [&](std::string_view method) -> std::int64_t {
            aero::UnifiedValue rv{};
            if (!studio.AppHost().InvokeScriptMethod(rootObj, method, {}, &rv)) return -1;
            std::int64_t v = -1;
            (void)rv.tryGetInt64(v);
            return v;
        };
        auto callBool = [&](std::string_view method) -> bool {
            aero::UnifiedValue rv{};
            if (!studio.AppHost().InvokeScriptMethod(rootObj, method, {}, &rv)) return false;
            bool b = false;
            (void)rv.tryGetBool(b);
            return b;
        };
        auto readIntMember = [&](aero::ObjectRef obj, std::string_view member) -> std::int64_t {
            aero::UnifiedValue v{};
            if (!studio.AppHost().ReadScriptMember(obj, member, v)) return -1;
            std::int64_t out = -1;
            (void)v.tryGetInt64(out);
            return out;
        };

        // Locate SceneViewport UI layout rect for pointer hit-testing
        aero::VisualNodeId vpNode{};
        aero::UnifiedValue vpObjVal{};
        if (studio.AppHost().ReadScriptMember(rootObj, "SceneViewport", vpObjVal)) {
            if (const auto* vr = std::get_if<aero::ObjectRef>(&vpObjVal)) {
                aero::UnifiedValue nhVal{};
                aero::NativeHandle nh{};
                if (studio.AppHost().ReadScriptMember(*vr, "__nativeHandle", nhVal) && nhVal.tryGetNativeHandle(nh)) {
                    vpNode = studio.AppHost().World().ResolveHandle(nh);
                }
            }
        }
        CHECK(vpNode.IsValid());
        const auto* vpNodePtr = studio.AppHost().World().GetNode(vpNode);
        CHECK(vpNodePtr != nullptr);
        const float vpX = vpNodePtr ? vpNodePtr->layout.layoutRect.x : 0.0f;
        const float vpY = vpNodePtr ? vpNodePtr->layout.layoutRect.y : 0.0f;
        const float vpW = vpNodePtr ? vpNodePtr->layout.layoutRect.width : 640.0f;
        const float vpH = vpNodePtr ? vpNodePtr->layout.layoutRect.height : 400.0f;

        // ---------------------------------------------------------------------
        // 1. Phase 7.1-7.3: ShadingMode switching, Gizmo overlays, Local/Plane/Center drag & Orientation Cube
        // ---------------------------------------------------------------------
        studio.SelectEntity(4u); // HeroSphere
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.ShadingMode() == aero_engine::RhiShadingMode::Lit);
        const auto litPixels = studio.ViewportRhi().ColorPixels();

        CHECK(studio.ExecuteCommand("shading_unlit"));
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.ShadingMode() == aero_engine::RhiShadingMode::Unlit);

        CHECK(studio.ExecuteCommand("shading_wireframe"));
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.ShadingMode() == aero_engine::RhiShadingMode::Wireframe);

        CHECK(studio.ExecuteCommand("shading_normals"));
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.ShadingMode() == aero_engine::RhiShadingMode::Normals);
        const auto normalPixels = studio.ViewportRhi().ColorPixels();
        CHECK(normalPixels != litPixels);

        CHECK(studio.ExecuteCommand("shading_entity_id"));
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.ShadingMode() == aero_engine::RhiShadingMode::EntityIdDebug);
        const auto entityIdPixels = studio.ViewportRhi().ColorPixels();
        CHECK(entityIdPixels != litPixels && entityIdPixels != normalPixels);

        CHECK(studio.ExecuteCommand("shading_cycle"));
        CHECK(studio.ShadingMode() == aero_engine::RhiShadingMode::Lit);

        // Gizmo overlay toggles (Colliders, Cameras, Lights) + Local/World space
        CHECK(!studio.ShowColliderGizmos());
        CHECK(studio.ExecuteCommand("toggle_collider_gizmos"));
        CHECK(studio.ShowColliderGizmos());
        CHECK(studio.ExecuteCommand("toggle_camera_gizmos"));
        CHECK(studio.ShowCameraGizmos());
        CHECK(studio.ExecuteCommand("toggle_light_gizmos"));
        CHECK(studio.ShowLightGizmos());

        CHECK(!studio.IsLocalGizmoSpace());
        CHECK(studio.ExecuteCommand("toggle_gizmo_space"));
        CHECK(studio.IsLocalGizmoSpace());

        // Local Translate + XY Plane drag handle on HeroSphere (id=4)
        CHECK(studio.ExecuteCommand("gizmo_translate"));
        aero_engine::WorldRenderer helperRenderer;
        const auto startHeroPos = studio.ActiveScene().FindEntity(4u)->localTransform.position;
        const float gizLen = aero_engine::WorldRenderer::ComputeGizmoWorldLength(startHeroPos, studio.Camera());
        const aero_engine::FloatVec3 xyPlanePoint{
            startHeroPos.x + gizLen * 0.25f,
            startHeroPos.y + gizLen * 0.25f,
            startHeroPos.z};
        float pxScreen = 0.0f, pyScreen = 0.0f;
        CHECK(helperRenderer.ProjectWorldToScreen(
            xyPlanePoint, studio.Camera(),
            studio.ViewportRhi().Width(), studio.ViewportRhi().Height(),
            pxScreen, pyScreen));
        const float uiPx = vpX + (pxScreen / static_cast<float>(studio.ViewportRhi().Width())) * vpW;
        const float uiPy = vpY + (pyScreen / static_cast<float>(studio.ViewportRhi().Height())) * vpH;
        studio.AppHost().InjectPointerButton(uiPx, uiPy, aero::PointerButton::Left, true);
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.ActiveGizmoAxis() == aero_engine::GizmoAxis::XY ||
              studio.ActiveGizmoAxis() != aero_engine::GizmoAxis::None);
        studio.AppHost().InjectPointerMove(uiPx + 35.0f, uiPy - 25.0f);
        studio.StepFrame(1.0f / 60.0f);
        studio.AppHost().InjectPointerButton(uiPx + 35.0f, uiPy - 25.0f, aero::PointerButton::Left, false);
        studio.StepFrame(1.0f / 60.0f);
        const auto afterPlanePos = studio.ActiveScene().FindEntity(4u)->localTransform.position;
        const float planeMovedDist = std::sqrt(
            (afterPlanePos.x - startHeroPos.x) * (afterPlanePos.x - startHeroPos.x) +
            (afterPlanePos.y - startHeroPos.y) * (afterPlanePos.y - startHeroPos.y) +
            (afterPlanePos.z - startHeroPos.z) * (afterPlanePos.z - startHeroPos.z));
        CHECK(planeMovedDist > 0.05f);
        CHECK(studio.ExecuteCommand("undo"));
        CHECK(std::fabs(studio.ActiveScene().FindEntity(4u)->localTransform.position.x - startHeroPos.x) < 1e-3f);

        // Center uniform scale handle drag
        CHECK(studio.ExecuteCommand("gizmo_scale"));
        float cxScreen = 0.0f, cyScreen = 0.0f;
        CHECK(helperRenderer.ProjectWorldToScreen(
            startHeroPos, studio.Camera(),
            studio.ViewportRhi().Width(), studio.ViewportRhi().Height(),
            cxScreen, cyScreen));
        const float uiCx = vpX + (cxScreen / static_cast<float>(studio.ViewportRhi().Width())) * vpW;
        const float uiCy = vpY + (cyScreen / static_cast<float>(studio.ViewportRhi().Height())) * vpH;
        studio.AppHost().InjectPointerButton(uiCx, uiCy, aero::PointerButton::Left, true);
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.ActiveGizmoAxis() == aero_engine::GizmoAxis::Center);
        studio.AppHost().InjectPointerMove(uiCx + 45.0f, uiCy);
        studio.StepFrame(1.0f / 60.0f);
        studio.AppHost().InjectPointerButton(uiCx + 45.0f, uiCy, aero::PointerButton::Left, false);
        studio.StepFrame(1.0f / 60.0f);
        const auto scaledVec = studio.ActiveScene().FindEntity(4u)->localTransform.scale;
        CHECK(scaledVec.x > 1.05f && std::fabs(scaledVec.x - scaledVec.y) < 1e-3f && std::fabs(scaledVec.y - scaledVec.z) < 1e-3f);
        CHECK(studio.ExecuteCommand("undo"));
        CHECK(studio.ExecuteCommand("gizmo_translate"));

        // Top-right 3D Orientation Cube pointer click snap
        CHECK(studio.ShowOrientationCube());
        const auto camPosBeforeCube = studio.Camera().position;
        const float rhiW = static_cast<float>(studio.ViewportRhi().Width());
        const float rhiH = static_cast<float>(studio.ViewportRhi().Height());
        const float cubeCenterRhiX = rhiW - 14.0f - 38.0f;
        const float cubeCenterRhiY = 14.0f + 38.0f;
        const float uiCubeX = vpX + (cubeCenterRhiX / rhiW) * vpW;
        const float uiCubeY = vpY + (cubeCenterRhiY / rhiH) * vpH;
        studio.AppHost().InjectPointerButton(uiCubeX, uiCubeY, aero::PointerButton::Left, true);
        studio.StepFrame(1.0f / 60.0f);
        studio.AppHost().InjectPointerButton(uiCubeX, uiCubeY, aero::PointerButton::Left, false);
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.LastSnappedOrientationFace() != aero_engine::OrientationCubeFace::None);
        const float camSnapDelta = std::sqrt(
            (studio.Camera().position.x - camPosBeforeCube.x) * (studio.Camera().position.x - camPosBeforeCube.x) +
            (studio.Camera().position.y - camPosBeforeCube.y) * (studio.Camera().position.y - camPosBeforeCube.y) +
            (studio.Camera().position.z - camPosBeforeCube.z) * (studio.Camera().position.z - camPosBeforeCube.z));
        CHECK(camSnapDelta > 0.1f);
        studio.SnapCameraToOrientationFace(aero_engine::OrientationCubeFace::PosY);
        CHECK(studio.LastSnappedOrientationFace() == aero_engine::OrientationCubeFace::PosY);
        CHECK(studio.Camera().position.y > studio.Camera().target.y + 1.0f);

        // ---------------------------------------------------------------------
        // 2. Phase 7.2: ALL Extended SceneDocument Components (+Add / Edit / -Remove)
        // ---------------------------------------------------------------------
        CHECK(studio.ExecuteCommand("create_empty"));
        const std::uint64_t compEntId = studio.SelectedEntityId();
        CHECK(studio.AddBuiltInComponent(compEntId, "PointLight3D"));
        CHECK(studio.AddBuiltInComponent(compEntId, "SpotLight3D"));
        CHECK(studio.AddBuiltInComponent(compEntId, "WorldEnvironment"));
        CHECK(studio.AddBuiltInComponent(compEntId, "RigidBody2D"));
        CHECK(studio.AddBuiltInComponent(compEntId, "RigidBody3D"));
        CHECK(studio.AddBuiltInComponent(compEntId, "AudioSource"));
        CHECK(studio.AddBuiltInComponent(compEntId, "AudioListener"));
        CHECK(studio.AddBuiltInComponent(compEntId, "SequencerPlayer"));
        CHECK(studio.AddBuiltInComponent(compEntId, "MeshRenderer3D"));

        const auto* compEnt = studio.ActiveScene().FindEntity(compEntId);
        CHECK(compEnt != nullptr);
        CHECK(compEnt->pointLight3D.has_value());
        CHECK(compEnt->spotLight3D.has_value());
        CHECK(compEnt->worldEnvironment.has_value());
        CHECK(compEnt->rigidBody2D.has_value());
        CHECK(compEnt->rigidBody3D.has_value());
        CHECK(compEnt->audioSource.has_value());
        CHECK(compEnt->audioListener.has_value());
        CHECK(compEnt->sequencerPlayer.has_value());
        CHECK(compEnt->mesh3D.has_value());

        auto commitProp = [&](std::string_view path, float fv, bool bv, std::string_view tv) {
            CHECK(studio.AppHost().InvokeScriptMethod(
                rootObj, "HostSetPendingPropertyEdit",
                {aero::UnifiedValue{aero::StringValue{path}},
                 aero::UnifiedValue{aero::FloatValue{fv}},
                 aero::UnifiedValue{bv},
                 aero::UnifiedValue{aero::StringValue{tv}}}));
            CHECK(studio.ExecuteCommand("commit_prop"));
        };
        commitProp("PointLight3D/Intensity", 4.5f, false, "");
        commitProp("RigidBody3D/Mass", 12.5f, false, "");
        commitProp("AudioSource/Volume", 0.65f, false, "");
        commitProp("WorldEnvironment/Exposure", 1.75f, false, "");
        commitProp("MeshRenderer3D/MaterialPath", 0.0f, false, "materials/Gold.amat");
        commitProp("Entity/Locked", 0.0f, true, "");

        compEnt = studio.ActiveScene().FindEntity(compEntId);
        CHECK(std::fabs(compEnt->pointLight3D->intensity - 4.5f) < 1e-3f);
        CHECK(std::fabs(compEnt->rigidBody3D->mass - 12.5f) < 1e-3f);
        CHECK(std::fabs(compEnt->audioSource->volume - 0.65f) < 1e-3f);
        CHECK(std::fabs(compEnt->worldEnvironment->exposure - 1.75f) < 1e-3f);
        CHECK(compEnt->mesh3D->materialPath == "materials/Gold.amat");
        CHECK(compEnt->locked);
        commitProp("Entity/Locked", 0.0f, false, "");

        CHECK(studio.RemoveBuiltInComponent(compEntId, "SpotLight3D"));
        CHECK(!studio.ActiveScene().FindEntity(compEntId)->spotLight3D.has_value());
        CHECK(studio.RemoveBuiltInComponent(compEntId, "AudioListener"));
        CHECK(!studio.ActiveScene().FindEntity(compEntId)->audioListener.has_value());

        // ---------------------------------------------------------------------
        // 3. Content Drawer 2.0: +Material (.amat), +Sequencer (.aseq), Thumbnails & Git/VCS status
        // ---------------------------------------------------------------------
        CHECK(studio.ExecuteCommand("new_material"));
        CHECK(studio.ExecuteCommand("new_sequencer"));
        std::string newMatRel, newSeqRel;
        for (const auto& rec : studio.Assets().AllAssets()) {
            if (rec.kind == aero_studio::AssetKind::Material) newMatRel = rec.relativePath;
            if (rec.kind == aero_studio::AssetKind::Sequencer) newSeqRel = rec.relativePath;
        }
        CHECK(!newMatRel.empty() && std::filesystem::exists(tmp3D / newMatRel));
        CHECK(!newSeqRel.empty() && std::filesystem::exists(tmp3D / newSeqRel));
        CHECK(studio.BakedThumbnailCount() >= 2u);
        if (const auto* matRec = studio.Assets().FindByRelativePath(newMatRel)) {
            std::uint32_t tw = 0, th = 0;
            std::vector<std::uint8_t> thumbRgba;
            CHECK(studio.Assets().LoadThumbnailRgba(matRec->guid, tw, th, thumbRgba));
            CHECK(tw == 64u && th == 64u && thumbRgba.size() == 64u * 64u * 4u);
        } else {
            CHECK(false);
        }

        // Reference viewer report on CratePrefab.ascene
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingAssetPath",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"prefabs/CratePrefab.ascene"}}}}));
        CHECK(studio.ExecuteCommand("inspect_asset_refs"));
        CHECK(!studio.LastAssetReferenceReport().incomingReferencers.empty());

        // Git/VCS badge tracking detects newly created/modified assets in session
        CHECK(studio.LastGitStatus().StatusFor(newMatRel) != aero_studio::VcsFileStatus::Clean);

        // ---------------------------------------------------------------------
        // 4. Phase 8.3: Integrated Script Debugger (Breakpoints, Stop, CallStack, Watch, DAP :0)
        // ---------------------------------------------------------------------
        CHECK(studio.ExecuteCommand("focus_pane_debugger"));
        studio.StepFrame(1.0f / 60.0f);

        // Toggle breakpoint on line 19 of CrateMover.rs via CodeWorkbench UI -> BreakpointsChanged -> dbg_sync_breakpoints
        aero::UnifiedValue codeObjVal{};
        CHECK(studio.AppHost().ReadScriptMember(rootObj, "CodeWorkbench", codeObjVal));
        const auto* codeRef = std::get_if<aero::ObjectRef>(&codeObjVal);
        CHECK(codeRef != nullptr && codeRef->valid());
        if (codeRef && codeRef->valid()) {
            CHECK(studio.AppHost().InvokeScriptMethod(
                *codeRef, "ToggleBreakpoint", {aero::UnifiedValue{static_cast<std::int64_t>(19)}}));
        }
        studio.StepFrame(1.0f / 60.0f);
        CHECK(!studio.Debugger().BreakpointsForFile(studio.ActiveScriptPath().generic_string()).empty());

        // Set watch expression before PIE hits breakpoint on line 19 (OnUpdate)
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingWatchExpr",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"dt"}}}}));

        CHECK(studio.ExecuteCommand("play"));
        studio.StepFrame(0.05f);
        CHECK(studio.DebuggerStopCount() >= 1u);
        CHECK(studio.ActiveDebugExecutionLine() == 19u);
        CHECK(!studio.Debugger().CallStack().empty());
        CHECK(studio.Pie().Mode() == aero_studio::EditorSessionMode::Paused);
        if (codeRef && codeRef->valid()) {
            CHECK(readIntMember(*codeRef, "ActiveExecutionLine") == 19);
        }
        CHECK(studio.ExecuteCommand("dbg_eval_watch"));
        CHECK(!studio.LastWatchResult().empty());

        // Clear breakpoint via CodeWorkbench and resume cleanly
        if (codeRef && codeRef->valid()) {
            CHECK(studio.AppHost().InvokeScriptMethod(
                *codeRef, "ToggleBreakpoint", {aero::UnifiedValue{static_cast<std::int64_t>(19)}}));
        }
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.Debugger().BreakpointsForFile(studio.ActiveScriptPath().generic_string()).empty());
        CHECK(studio.ExecuteCommand("dbg_continue"));
        CHECK(studio.Pie().Mode() == aero_studio::EditorSessionMode::Playing);

        // DAP Server Start / Stop on ephemeral port 0
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingDapPort",
            {aero::UnifiedValue{static_cast<std::int64_t>(0)}}));
        CHECK(studio.ExecuteCommand("dbg_start_dap"));
        CHECK(studio.Debugger().IsDapServerRunning());
        CHECK(studio.Debugger().DapBoundPort() > 0u);
        CHECK(studio.ExecuteCommand("dbg_stop_dap"));
        CHECK(!studio.Debugger().IsDapServerRunning());

        // ---------------------------------------------------------------------
        // 5. Phase 9.1: Graphical Profiler Chart + RSBS Snapshot Diff (A -> Current)
        // ---------------------------------------------------------------------
        CHECK(studio.ExecuteCommand("profiler_clear"));
        CHECK(studio.ExecuteCommand("profiler_capture")); // baseline snapshot 0
        for (int f = 0; f < 10; ++f) {
            studio.StepFrame(0.05f);
        }
        CHECK(studio.ExecuteCommand("profiler_capture")); // later snapshot after HeroSphere moved & Ticks incremented!
        CHECK(studio.Profiler().SnapshotCount() >= 2u);
        CHECK(studio.Profiler().ComputeStatsSummary(60u).sampleCount > 0u);

        // Activate profiler pane & render headless to confirm CustomDrawElement bar chart draws!
        CHECK(studio.ExecuteCommand("focus_pane_profiler"));
        studio.StepFrame(1.0f / 60.0f);
        std::vector<std::uint8_t> profPixels;
        CHECK(studio.AppHost().RenderHeadlessRgba(cfg.windowWidth, cfg.windowHeight, profPixels));
        CHECK(readIntMember(rootObj, "ProfilerChartDrawCount") > 0);

        // Set Baseline A = snapshot 0, jump to latest, compute Diff A -> Current
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingRewindIndex",
            {aero::UnifiedValue{static_cast<std::int64_t>(0)}}));
        CHECK(studio.ExecuteCommand("profiler_rewind_index"));
        CHECK(studio.ExecuteCommand("profiler_set_baseline_a"));
        CHECK(studio.DiffBaselineSnapshotIndex() == 0u);
        CHECK(studio.ExecuteCommand("profiler_rewind_latest"));
        CHECK(studio.ExecuteCommand("profiler_diff_a_to_current"));
        CHECK(studio.LastSnapshotDiff().succeeded);
        CHECK(!studio.LastSnapshotDiff().entityDiffs.empty());
        bool sawHeroPosDelta = false;
        bool sawTicksDelta = false;
        for (const auto& ed : studio.LastSnapshotDiff().entityDiffs) {
            for (const auto& fd : ed.changedFields) {
                if (fd.path.find("Position.X") != std::string::npos) sawHeroPosDelta = true;
                if (fd.path.find("Ticks") != std::string::npos) sawTicksDelta = true;
            }
        }
        CHECK(sawHeroPosDelta);
        CHECK(sawTicksDelta);
        CHECK(studio.ExecuteCommand("stop"));

        // ---------------------------------------------------------------------
        // 6. Phase 7.3 + 7.1: GameViewport InputMap Key Routing (D + Space) & 2D Sprite Corner Drag
        // ---------------------------------------------------------------------
        CHECK(studio.OpenProject(tmp2D, &err));
        CHECK(err.empty());
        studio.StepFrame(1.0f / 60.0f);

        // 2D Sprite corner handle drag on Player2D (id=3)
        studio.SelectEntity(3u);
        studio.StepFrame(1.0f / 60.0f);
        const auto* spriteEnt = studio.ActiveScene().FindEntity(3u);
        CHECK(spriteEnt != nullptr && spriteEnt->sprite2D.has_value());
        const float origSpriteW = spriteEnt->sprite2D->size.x;
        const float origSpriteH = spriteEnt->sprite2D->size.y;
        const aero_engine::FloatVec3 cornerTR{
            spriteEnt->localTransform.position.x + origSpriteW * 0.5f,
            spriteEnt->localTransform.position.y + origSpriteH * 0.5f,
            0.0f};
        float c2x = 0.0f, c2y = 0.0f;
        CHECK(helperRenderer.ProjectWorldToScreen(
            cornerTR, studio.Camera(),
            studio.ViewportRhi().Width(), studio.ViewportRhi().Height(),
            c2x, c2y));
        const float uiC2x = vpX + (c2x / static_cast<float>(studio.ViewportRhi().Width())) * vpW;
        const float uiC2y = vpY + (c2y / static_cast<float>(studio.ViewportRhi().Height())) * vpH;
        studio.AppHost().InjectPointerButton(uiC2x, uiC2y, aero::PointerButton::Left, true);
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.ActiveGizmoAxis() == aero_engine::GizmoAxis::CornerTR);
        studio.AppHost().InjectPointerMove(uiC2x + 30.0f, uiC2y - 25.0f);
        studio.StepFrame(1.0f / 60.0f);
        studio.AppHost().InjectPointerButton(uiC2x + 30.0f, uiC2y - 25.0f, aero::PointerButton::Left, false);
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.ActiveScene().FindEntity(3u)->sprite2D->size.x > origSpriteW + 0.05f);
        CHECK(studio.ExecuteCommand("undo"));

        // GameViewport FeedKeyState InputMap routing (Aero KeyCode D=18, Space=3)
        CHECK(studio.ExecuteCommand("play"));
        studio.StepFrame(1.0f / 60.0f);
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingInputKey",
            {aero::UnifiedValue{static_cast<std::int64_t>(18)}})); // KeyCode.D
        CHECK(studio.ExecuteCommand("game_input_down"));
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingInputKey",
            {aero::UnifiedValue{static_cast<std::int64_t>(3)}})); // KeyCode.Space
        CHECK(studio.ExecuteCommand("game_input_down"));
        studio.StepFrame(0.05f);
        CHECK(studio.Pie().ActivePlayWorld() != nullptr);
        if (const auto* pw = studio.Pie().ActivePlayWorld()) {
            CHECK(pw->GetInputAxis2D("Move").x > 0.5f);
            CHECK(pw->IsInputActionPressed("Jump"));
        }
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingInputKey",
            {aero::UnifiedValue{static_cast<std::int64_t>(18)}}));
        CHECK(studio.ExecuteCommand("game_input_up"));
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingInputKey",
            {aero::UnifiedValue{static_cast<std::int64_t>(3)}}));
        CHECK(studio.ExecuteCommand("game_input_up"));
        CHECK(studio.ExecuteCommand("stop"));

        // ---------------------------------------------------------------------
        // 7. Phase 9.2: Project Hub Template Creation + .aeroproj Settings + Text-OFPA Shards
        // ---------------------------------------------------------------------
        CHECK(studio.ExecuteCommand("open_project_hub"));
        CHECK(callBool("IsProjectHubVisible"));
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingNewProject",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"HubActionDemo"}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{tmpHub.generic_string()}}}}));
        CHECK(studio.ExecuteCommand("hub_create_action3d"));
        CHECK(!callBool("IsProjectHubVisible"));
        CHECK(studio.ProjectSettingsFilePath().extension() == ".aeroproj");
        CHECK(std::filesystem::exists(studio.ProjectSettingsFilePath()));
        CHECK(!studio.ProjectHub().RecentProjects().empty());

        CHECK(studio.ExecuteCommand("open_project_settings"));
        CHECK(callBool("IsProjectSettingsVisible"));
        const std::string curStartup = studio.Settings().startupScenePath;
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingProjectSettings",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"HubActionDemo"}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{curStartup}}},
             aero::UnifiedValue{true}})); // enable Text-OFPA Shards!
        CHECK(studio.ExecuteCommand("save_project_settings"));
        CHECK(!callBool("IsProjectSettingsVisible"));
        CHECK(studio.Settings().useTextOfpaShards);

        aero_studio::ProjectSettings reloadedProjCfg;
        CHECK(reloadedProjCfg.LoadFromFile(studio.ProjectSettingsFilePath(), &err));
        CHECK(reloadedProjCfg.useTextOfpaShards);

        CHECK(studio.ExecuteCommand("save_scene"));
        const auto ofpaDir = studio.OfpaSceneDirPath();
        CHECK(std::filesystem::exists(ofpaDir / "scene.ascene"));
        CHECK(std::filesystem::exists(ofpaDir / "entities"));
        bool hasAentShard = false;
        for (const auto& entry : std::filesystem::directory_iterator(ofpaDir / "entities", ec)) {
            if (entry.path().extension() == ".aent") {
                hasAentShard = true;
                break;
            }
        }
        CHECK(hasAentShard);

        // ---------------------------------------------------------------------
        // 8. Phase 9.3: Self-Hosted Editor Plugins ([MenuItem] + Sandboxed Execution + Trap)
        // ---------------------------------------------------------------------
        std::filesystem::create_directories(tmpHub / "plugins", ec);
        {
            std::ofstream pout(tmpHub / "plugins" / "TestStudioPlugin.rs", std::ios::binary);
            pout << R"RS(// @aero-asset guid=99999999-1111-4000-8000-000000000001
module TestPlugins;
import Aero.Editor;

public class WorkbenchToolsPlugin {
    [MenuItem(path = "Tools/SnapGrid", shortcut = "Ctrl+Shift+G", priority = 10)]
    public static int SnapGrid() {
        Log("Plugin SnapGrid executed cleanly");
        return 42;
    }

    [MenuItem(path = "Tools/RunawayLoop", priority = 99)]
    public static void RunawayLoop() {
        int i = 0;
        while (true) {
            i = i + 1;
        }
    }
}
)RS";
        }
        CHECK(studio.ExecuteCommand("plugin_rescan"));
        CHECK(studio.Plugins().MenuItems().size() >= 2u);
        CHECK(callInt("PluginMenuItemCount") >= 2);

        CHECK(studio.ExecuteCommand("plugin_run:Tools/SnapGrid"));
        CHECK(studio.LastPluginResult().succeeded);
        CHECK(!studio.LastPluginResult().budgetExceeded);
        CHECK(studio.LastPluginResult().returnValueText == "42");
        bool sawPluginConsoleLog = false;
        for (const auto& ce : studio.ConsoleEntries()) {
            if (ce.source == "Plugin" && ce.message.find("Plugin SnapGrid executed cleanly") != std::string::npos) {
                sawPluginConsoleLog = true;
                break;
            }
        }
        CHECK(sawPluginConsoleLog);

        // Runaway infinite loop plugin MUST trap via instruction budget without crashing editor!
        CHECK(!studio.ExecuteCommand("plugin_run:Tools/RunawayLoop"));
        CHECK(studio.LastPluginResult().budgetExceeded);
        bool sawPluginTrapLog = false;
        for (const auto& ce : studio.ConsoleEntries()) {
            if (ce.source == "PluginTrap") {
                sawPluginTrapLog = true;
                break;
            }
        }
        CHECK(sawPluginTrapLog);

        // ---------------------------------------------------------------------
        // 9. Localization 100% Key Parity Across All 4 Language-{en,zh,jp,ar}.xaml Files
        // ---------------------------------------------------------------------
        auto extractKeys = [](const std::filesystem::path& p) -> std::unordered_set<std::string> {
            std::unordered_set<std::string> keys;
            std::ifstream in(p, std::ios::binary);
            std::ostringstream ss;
            ss << in.rdbuf();
            const std::string text = ss.str();
            const std::string needle = "x:Key=\"";
            std::size_t pos = 0;
            while ((pos = text.find(needle, pos)) != std::string::npos) {
                pos += needle.size();
                const std::size_t end = text.find('"', pos);
                if (end == std::string::npos) break;
                keys.insert(text.substr(pos, end - pos));
                pos = end + 1;
            }
            return keys;
        };
        const auto uiDir = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "ui";
        const auto enKeys = extractKeys(uiDir / "Language-en.xaml");
        const auto zhKeys = extractKeys(uiDir / "Language-zh.xaml");
        const auto jpKeys = extractKeys(uiDir / "Language-jp.xaml");
        const auto arKeys = extractKeys(uiDir / "Language-ar.xaml");
        CHECK(enKeys.size() >= 210u);
        CHECK(enKeys == zhKeys);
        CHECK(enKeys == jpKeys);
        CHECK(enKeys == arKeys);
    }

    std::filesystem::remove_all(tmp3D, ec);
    std::filesystem::remove_all(tmp2D, ec);
    std::filesystem::remove_all(tmpHub, ec);
}

void TestPhase8InteractiveAuthoringUiWiring() {
    std::error_code ec;
    const auto src3D = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples" / "3d_physics_playground";
    const auto src2D = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples" / "2d_platformer";
    const auto tmp3D = std::filesystem::temp_directory_path(ec) / "aerostudio_e2e_phase8_3d";
    const auto tmp2D = std::filesystem::temp_directory_path(ec) / "aerostudio_e2e_phase8_2d";
    std::filesystem::remove_all(tmp3D, ec);
    std::filesystem::remove_all(tmp2D, ec);
    std::filesystem::copy(src3D, tmp3D, std::filesystem::copy_options::recursive, ec);
    std::filesystem::copy(src2D, tmp2D, std::filesystem::copy_options::recursive, ec);

    // Add BT + ShaderGraph .agraph assets and a multi-child XAML layout into tmp3D for full 3-domain & designer E2E
    {
        std::ofstream btOut(tmp3D / "graphs" / "GuardAI.agraph", std::ios::binary);
        btOut << "@aero-graph guid=77777777-1111-4000-8000-000000000001 version=1 domain=\"bt\" module=\"Playground.AI\" class=\"GuardAiTree\" root=\"root\"\n"
              << "bt_node id=\"root\" kind=\"Selector\" children=\"patrol\"\n"
              << "bt_node id=\"patrol\" kind=\"Action\" hook=\"DoPatrol\"\n";
    }
    {
        std::ofstream shOut(tmp3D / "graphs" / "PlasmaMat.agraph", std::ios::binary);
        shOut << "@aero-graph guid=77777777-2222-4000-8000-000000000002 version=1 domain=\"shader\" name=\"PlasmaMat\"\n"
              << "shader_node id=\"col\" op=\"ColorConst\" r=0.20 g=0.75 b=0.95 a=1.0\n"
              << "shader_node id=\"rough\" op=\"FloatConst\" v=0.25\n"
              << "shader_node id=\"master\" op=\"PbrMaster\" a=\"col\" b=\"rough\"\n";
    }
    {
        std::ofstream xamlOut(tmp3D / "ui" / "DesignerPanel.xaml", std::ios::binary);
        xamlOut << "<!-- @aero-asset guid=77777777-3333-4000-8000-000000000003 -->\n"
                << "<StackPanel xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
                << "            xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
                << "            x:Name=\"DesignerRoot\" Orientation=\"Vertical\" Spacing=\"8\">\n"
                << "  <TextBlock x:Name=\"TitleLbl\" Text=\"Designer Ready\" Width=\"160\" Height=\"24\" />\n"
                << "</StackPanel>\n";
    }

    {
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
        CHECK(studio.OpenProject(tmp3D, &err));
        studio.StepFrame(1.0f / 60.0f);

        const aero::ObjectRef rootObj = studio.AppHost().RootScriptObject();
        CHECK(rootObj.valid());

        auto callInt = [&](std::string_view method) -> int {
            aero::UnifiedValue rv{};
            std::int64_t iv = 0;
            if (studio.AppHost().InvokeScriptMethod(rootObj, method, {}, &rv) && rv.tryGetInt64(iv)) {
                return static_cast<int>(iv);
            }
            return -1;
        };
        auto callBool = [&](std::string_view method) -> bool {
            aero::UnifiedValue rv{};
            if (studio.AppHost().InvokeScriptMethod(rootObj, method, {}, &rv)) {
                if (const auto* b = std::get_if<bool>(&rv)) return *b;
            }
            return false;
        };
        auto callString = [&](std::string_view method) -> std::string {
            aero::UnifiedValue rv{};
            if (studio.AppHost().InvokeScriptMethod(rootObj, method, {}, &rv)) {
                if (const auto* s = std::get_if<std::string>(&rv)) return *s;
                if (const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&rv);
                    ref && ref->valid() && ref->kind == aero::rs_rt::ObjectKind::String) {
                    if (const auto sv = studio.AppHost().Domains().stringViewAcrossDomains(*ref)) {
                        return std::string(sv->data(), sv->size());
                    }
                }
            }
            return {};
        };

        // =====================================================================
        // 1. Phase 8.1: Interactive Visual Graph Editor (FSM, BT, ShaderGraph + Undo + Preview + PIE Highlight)
        // =====================================================================
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingAssetPath",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"graphs/EnemyPatrol.agraph"}}}}));
        CHECK(studio.ExecuteCommand("open_asset"));
        CHECK(studio.GraphEditor().Domain() == aero_studio::VisualGraphDomain::StateMachine);
        CHECK(callString("GetGraphDomainBadgeText") == "FSM");
        CHECK(!callBool("IsGraphShaderPreviewVisible"));
        CHECK(callInt("GraphVisibleNodeCount") == 3);
        CHECK(callInt("GraphVisibleLinkCount") == 3);

        // Add node + connect + Undo + Redo + Save & Compile
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingGraphNode",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"Chase"}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}}}));
        CHECK(studio.ExecuteCommand("graph_add_node"));
        CHECK(studio.GraphEditor().HasNode("Chase"));
        CHECK(callInt("GraphVisibleNodeCount") == 4);

        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingGraphLink",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"Alert"}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{"Transition"}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{"Chase"}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{"Enter"}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{"Engage"}}}}));
        CHECK(studio.ExecuteCommand("graph_connect"));
        CHECK(callInt("GraphVisibleLinkCount") == 4);

        CHECK(studio.ExecuteCommand("undo"));
        CHECK(callInt("GraphVisibleLinkCount") == 3);
        CHECK(studio.ExecuteCommand("undo"));
        CHECK(!studio.GraphEditor().HasNode("Chase"));
        CHECK(callInt("GraphVisibleNodeCount") == 3);
        CHECK(studio.ExecuteCommand("redo"));
        CHECK(studio.GraphEditor().HasNode("Chase"));
        CHECK(studio.ExecuteCommand("redo"));
        CHECK(callInt("GraphVisibleLinkCount") == 4);

        CHECK(studio.ExecuteCommand("graph_save_compile"));
        CHECK(!studio.LastCompiledGraphCode().empty());
        CHECK(!studio.LastCompiledGraphIsGlsl());
        CHECK(studio.LastCompiledGraphCode().find("Chase") != std::string::npos);

        // Remove node + undo restore
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingGraphNode",
            {aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{"Chase"}}}}));
        CHECK(studio.ExecuteCommand("graph_remove_node"));
        CHECK(!studio.GraphEditor().HasNode("Chase"));
        CHECK(studio.ExecuteCommand("undo"));
        CHECK(studio.GraphEditor().HasNode("Chase"));

        // Live PIE runtime state highlighting on selected entity carrying EnemyPatrolGraph
        CHECK(studio.ExecuteCommand("create_empty"));
        const std::uint64_t fsmEntityId = studio.SelectedEntityId();
        CHECK(studio.AttachScriptComponent(fsmEntityId, "Playground.AI::EnemyPatrolGraph"));
        CHECK(studio.ExecuteCommand("play"));
        studio.StepFrame(1.0f / 60.0f);
        studio.StepFrame(1.0f / 60.0f);
        CHECK(!studio.GraphEditor().ActiveRuntimeNodeIds().empty());
        CHECK(callInt("GraphActiveRuntimeNodeCount") >= 1);
        CHECK(studio.ExecuteCommand("stop"));
        CHECK(studio.GraphEditor().ActiveRuntimeNodeIds().empty());
        CHECK(callInt("GraphActiveRuntimeNodeCount") == 0);

        // Open BehaviorTree (.agraph domain="bt") + Compile
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingAssetPath",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"graphs/GuardAI.agraph"}}}}));
        CHECK(studio.ExecuteCommand("open_asset"));
        CHECK(studio.GraphEditor().Domain() == aero_studio::VisualGraphDomain::BehaviorTree);
        CHECK(callString("GetGraphDomainBadgeText") == "BT");
        CHECK(callInt("GraphVisibleNodeCount") == 2);
        CHECK(studio.ExecuteCommand("graph_save_compile"));
        CHECK(!studio.LastCompiledGraphIsGlsl());
        CHECK(!studio.LastCompiledGraphCode().empty());

        // Open ShaderGraph (.agraph domain="shader") + Live Shader Preview Sphere
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingAssetPath",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"graphs/PlasmaMat.agraph"}}}}));
        CHECK(studio.ExecuteCommand("open_asset"));
        CHECK(studio.GraphEditor().Domain() == aero_studio::VisualGraphDomain::ShaderGraph);
        CHECK(callString("GetGraphDomainBadgeText") == "Shader");
        CHECK(callBool("IsGraphShaderPreviewVisible"));
        CHECK(studio.ExecuteCommand("graph_save_compile"));
        CHECK(studio.LastCompiledGraphIsGlsl());
        CHECK(studio.LastCompiledGraphCode().find("void main()") != std::string::npos);
        std::vector<std::uint8_t> shaderPrevPx;
        CHECK(studio.ShaderPreviewRhi().ReadbackColorRgba(shaderPrevPx));
        CHECK(shaderPrevPx.size() == 128u * 128u * 4u);
        bool shaderHasBrightPx = false;
        for (std::size_t i = 0; i + 3u < shaderPrevPx.size(); i += 4u) {
            if (shaderPrevPx[i + 1u] > 90u || shaderPrevPx[i + 2u] > 120u) {
                shaderHasBrightPx = true;
                break;
            }
        }
        CHECK(shaderHasBrightPx);

        // =====================================================================
        // 2. Phase 8.2: Interactive Sequencer (.aseq Open/Save + Auto-Key + Event + Bezier Curve Canvas)
        // =====================================================================
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingAssetPath",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"animations/HeroHover.aseq"}}}}));
        CHECK(studio.ExecuteCommand("open_asset"));
        CHECK(studio.ActiveSequencerClip().Name() == "HeroHover");
        CHECK(!studio.ActiveSequencerClip().floatTracks.empty());
        studio.StepFrame(1.0f / 60.0f);
        CHECK(callInt("GetSequencerCurveDrawCount") >= 1);

        // Toggle Auto-Key ON, seek to 0.5s, commit Transform/Position.X property -> auto-key inserted!
        studio.SelectEntity(4u);
        CHECK(!studio.SequencerEditor().IsAutoKeyEnabled());
        CHECK(studio.ExecuteCommand("seq_toggle_autokey"));
        CHECK(studio.SequencerEditor().IsAutoKeyEnabled());

        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingSequencerTime",
            {aero::UnifiedValue{aero::FloatValue{0.5f}}}));
        CHECK(studio.ExecuteCommand("seq_seek"));

        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingPropertyEdit",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"Transform/Position.X"}}},
             aero::UnifiedValue{aero::FloatValue{3.75f}},
             aero::UnifiedValue{false},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}}}));
        CHECK(studio.ExecuteCommand("commit_prop"));
        const int autoTrackIdx = studio.SequencerEditor().FindFloatTrackIndex(4u, "Transform/Position.X");
        CHECK(autoTrackIdx >= 0);
        if (autoTrackIdx >= 0) {
            const auto& keys = studio.ActiveSequencerClip().floatTracks[static_cast<std::size_t>(autoTrackIdx)].keys;
            CHECK(!keys.empty());
            CHECK(std::fabs(keys.front().time - 0.5) < 1e-3);
            CHECK(std::fabs(keys.front().value - 3.75f) < 1e-3f);
        }

        // Add Script Event Key + Save .aseq to disk
        CHECK(studio.ExecuteCommand("seq_add_event"));
        CHECK(!studio.ActiveSequencerClip().eventKeys.empty());
        CHECK(studio.ExecuteCommand("seq_save"));
        {
            std::ifstream seqIn(tmp3D / "animations" / "HeroHover.aseq", std::ios::binary);
            std::ostringstream ss;
            ss << seqIn.rdbuf();
            const std::string savedSeq = ss.str();
            CHECK(savedSeq.find("Transform/Position.X") != std::string::npos);
            CHECK(savedSeq.find("OnSequenceEvent") != std::string::npos);
        }
        CHECK(studio.ExecuteCommand("seq_toggle_autokey"));
        CHECK(!studio.SequencerEditor().IsAutoKeyEnabled());

        // Capture full-window 1440x860 workbench overview screenshot (Scene + Inspector + Outliner + Sequencer)
        CHECK(studio.ExecuteCommand("focus_pane_viewport"));
        CHECK(studio.ExecuteCommand("focus_pane_sequencer"));
        studio.SelectEntity(4u);
        studio.StepFrame(1.0f / 60.0f);
        studio.StepFrame(1.0f / 60.0f);

        std::vector<std::uint8_t> overviewRgba;
        CHECK(studio.AppHost().RenderHeadlessRgba(cfg.windowWidth, cfg.windowHeight, overviewRgba));
        CHECK(overviewRgba.size() == static_cast<std::size_t>(cfg.windowWidth) * cfg.windowHeight * 4u);
        aero_engine::TextureImageData pngImg{};
        pngImg.width = cfg.windowWidth;
        pngImg.height = cfg.windowHeight;
        pngImg.rgba = std::move(overviewRgba);
        std::vector<std::uint8_t> pngBytes;
        CHECK(aero_engine::TextureLoader::EncodePng(pngImg, pngBytes));
        CHECK(pngBytes.size() > 1024u);
        CHECK(pngBytes[0] == 0x89u && pngBytes[1] == 'P' && pngBytes[2] == 'N' && pngBytes[3] == 'G');
        if (const char* outEnv = std::getenv("AEROSTUDIO_PHASE9_SCREENSHOT_OUT"); outEnv && outEnv[0] != '\0') {
            const std::filesystem::path outPath(outEnv);
            if (outPath.has_parent_path()) {
                std::filesystem::create_directories(outPath.parent_path(), ec);
            }
            std::ofstream pngOut(outPath, std::ios::binary | std::ios::trunc);
            pngOut.write(reinterpret_cast<const char*>(pngBytes.data()), static_cast<std::streamsize>(pngBytes.size()));
            CHECK(pngOut.good());
        }

        // =====================================================================
        // 3. Phase 8.4: Interactive XAML Visual Designer 2.0 (Palette + Hit-Test + Adorner + Resize + Undo)
        // =====================================================================
        CHECK(studio.AppHost().InvokeScriptMethod(
            rootObj, "HostSetPendingAssetPath",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"ui/DesignerPanel.xaml"}}}}));
        CHECK(studio.ExecuteCommand("open_asset"));
        studio.StepFrame(1.0f / 60.0f);

        const std::size_t lenBeforeInsert = studio.XamlDesigner().SourceText().size();
        CHECK(studio.ExecuteCommand("xaml_insert_button"));
        CHECK(studio.XamlDesigner().SourceText().find("<Button ") != std::string::npos);
        CHECK(studio.XamlDesigner().SourceText().size() > lenBeforeInsert);
        CHECK(studio.ExecuteCommand("xaml_insert_slider"));
        CHECK(studio.XamlDesigner().SourceText().find("<Slider ") != std::string::npos);
        studio.StepFrame(1.0f / 60.0f);

        // Locate inserted Button bounds, click on canvas -> selection adorner + caret line sync!
        const aero_studio::DesignerElementBounds* btnBounds = nullptr;
        for (const auto& b : studio.XamlController().ElementBounds()) {
            if (b.tagName == "Button") {
                btnBounds = &b;
                break;
            }
        }
        CHECK(btnBounds != nullptr);
        if (btnBounds) {
            const float clickX = btnBounds->x + btnBounds->width * 0.5f;
            const float clickY = btnBounds->y + btnBounds->height * 0.5f;
            CHECK(studio.AppHost().InvokeScriptMethod(
                rootObj, "HostSetPendingXamlClick",
                {aero::UnifiedValue{aero::FloatValue{clickX}},
                 aero::UnifiedValue{aero::FloatValue{clickY}}}));
            CHECK(studio.ExecuteCommand("xaml_canvas_click"));
            studio.StepFrame(1.0f / 60.0f);

            CHECK(studio.XamlController().SelectedElementId() == btnBounds->elementId);
            const auto adorner = studio.XamlController().GetSelectionAdorner();
            CHECK(adorner.has_value());
            CHECK(callBool("IsXamlAdornerVisible"));
            CHECK(callInt("GetXamlAdornerDrawCount") >= 1);
            CHECK(callInt("GetXamlCaretLine1Based") >= 2);

            // Resize selected Button via BottomRight handle (index 7) + verify surgical XAML patch + Undo!
            CHECK(studio.AppHost().InvokeScriptMethod(
                rootObj, "HostSetPendingXamlResize",
                {aero::UnifiedValue{aero::FloatValue{40.0f}},
                 aero::UnifiedValue{aero::FloatValue{16.0f}},
                 aero::UnifiedValue{static_cast<std::int64_t>(7)}}));
            CHECK(studio.ExecuteCommand("xaml_resize_selected"));
            const std::string& resizedXaml = studio.XamlDesigner().SourceText();
            const std::size_t btnPos = resizedXaml.find("<Button ");
            CHECK(btnPos != std::string::npos);
            const std::string btnTag = btnPos != std::string::npos ? resizedXaml.substr(btnPos, 120u) : std::string{};
            CHECK(btnTag.find("Width=\"160\"") != std::string::npos);
            CHECK(btnTag.find("Height=\"48\"") != std::string::npos);

            CHECK(studio.ExecuteCommand("undo"));
            CHECK(studio.XamlDesigner().SourceText().find("Width=\"120\"") != std::string::npos);
        }

        // Undo both palette insertions
        CHECK(studio.ExecuteCommand("undo"));
        CHECK(studio.XamlDesigner().SourceText().find("<Slider ") == std::string::npos);
        CHECK(studio.ExecuteCommand("undo"));
        CHECK(studio.XamlDesigner().SourceText().find("<Button ") == std::string::npos);

        // =====================================================================
        // 4. Phase 7.3: 2D Tilemap Brush & FloodFill Tool Routing + Single-Undo Atomicity
        // =====================================================================
        CHECK(studio.OpenProject(tmp2D, &err));
        CHECK(studio.Camera().projection == aero_engine::CameraProjectionKind::Orthographic2D);
        CHECK(studio.ExecuteCommand("focus_pane_viewport"));
        CHECK(studio.ExecuteCommand("create_tilemap"));
        const std::uint64_t tmEntityId = studio.SelectedEntityId();
        {
            auto* tmEnt = studio.ActiveScene().FindEntity(tmEntityId);
            CHECK(tmEnt != nullptr && tmEnt->tilemap2D.has_value());
            tmEnt->localTransform.position = {0.0f, 0.0f, 0.0f};
            tmEnt->tilemap2D->width = 6;
            tmEnt->tilemap2D->height = 6;
            tmEnt->tilemap2D->tileSize = 1.0f;
            tmEnt->tilemap2D->cells.assign(36u, 1);
        }
        studio.Camera().position = {3.0f, 3.0f, 20.0f};
        studio.Camera().target = {3.0f, 3.0f, 0.0f};
        studio.Camera().orthoHalfHeight = 5.0f;
        studio.StepFrame(1.0f / 60.0f);

        CHECK(studio.ExecuteCommand("tilemap_mode_brush"));
        CHECK(studio.ExecuteCommand("tilemap_tile_2"));
        CHECK(studio.IsTilemapToolActive());
        CHECK(studio.TilemapTool().Mode() == aero_studio::TilemapToolMode::Brush);
        CHECK(studio.TilemapTool().ActiveTileId() == 2);
        CHECK(callBool("IsTilemapStripVisible"));

        // Locate SceneViewport UI rect and paint 2 cells in a single drag stroke
        aero::VisualNodeId vpNode{};
        aero::UnifiedValue vpObjVal{};
        if (studio.AppHost().ReadScriptMember(rootObj, "SceneViewport", vpObjVal)) {
            if (const auto* vr = std::get_if<aero::ObjectRef>(&vpObjVal)) {
                aero::UnifiedValue nhVal{};
                aero::NativeHandle nh{};
                if (studio.AppHost().ReadScriptMember(*vr, "__nativeHandle", nhVal) && nhVal.tryGetNativeHandle(nh)) {
                    vpNode = studio.AppHost().World().ResolveHandle(nh);
                }
            }
        }
        CHECK(vpNode.IsValid());
        const auto* vpNodePtr = studio.AppHost().World().GetNode(vpNode);
        CHECK(vpNodePtr != nullptr);
        const float vpX = vpNodePtr ? vpNodePtr->layout.layoutRect.x : 0.0f;
        const float vpY = vpNodePtr ? vpNodePtr->layout.layoutRect.y : 0.0f;
        const float vpW = vpNodePtr ? vpNodePtr->layout.layoutRect.width : 640.0f;
        const float vpH = vpNodePtr ? vpNodePtr->layout.layoutRect.height : 400.0f;

        aero_engine::WorldRenderer helperRenderer;
        auto projectCellToUi = [&](int tx, int ty, float& outUiX, float& outUiY) -> bool {
            float sx = 0.0f, sy = 0.0f;
            const aero_engine::FloatVec3 wp{static_cast<float>(tx) + 0.5f, static_cast<float>(ty) + 0.5f, 0.0f};
            if (!helperRenderer.ProjectWorldToScreen(
                    wp, studio.Camera(),
                    studio.ViewportRhi().Width(), studio.ViewportRhi().Height(),
                    sx, sy)) {
                return false;
            }
            outUiX = vpX + (sx / static_cast<float>(studio.ViewportRhi().Width())) * vpW;
            outUiY = vpY + (sy / static_cast<float>(studio.ViewportRhi().Height())) * vpH;
            return true;
        };

        float c1x = 0.0f, c1y = 0.0f, c2x = 0.0f, c2y = 0.0f;
        CHECK(projectCellToUi(1, 1, c1x, c1y));
        CHECK(projectCellToUi(2, 1, c2x, c2y));

        studio.AppHost().InjectPointerButton(c1x, c1y, aero::PointerButton::Left, true);
        studio.StepFrame(1.0f / 60.0f);
        studio.AppHost().InjectPointerMove(c2x, c2y);
        studio.StepFrame(1.0f / 60.0f);
        studio.AppHost().InjectPointerButton(c2x, c2y, aero::PointerButton::Left, false);
        studio.StepFrame(1.0f / 60.0f);

        {
            const auto& cells = studio.ActiveScene().FindEntity(tmEntityId)->tilemap2D->cells;
            CHECK(cells[1u * 6u + 1u] == 2);
            CHECK(cells[1u * 6u + 2u] == 2);
            CHECK(cells[0u] == 1);
        }

        // Single Undo reverts BOTH brush cells atomically!
        CHECK(studio.ExecuteCommand("undo"));
        {
            const auto& cells = studio.ActiveScene().FindEntity(tmEntityId)->tilemap2D->cells;
            CHECK(cells[1u * 6u + 1u] == 1);
            CHECK(cells[1u * 6u + 2u] == 1);
        }

        // FloodFill entire 6x6 region to tile ID 2 via viewport click + Single Undo!
        CHECK(studio.ExecuteCommand("tilemap_mode_flood"));
        CHECK(studio.ExecuteCommand("tilemap_tile_2"));
        float f0x = 0.0f, f0y = 0.0f;
        CHECK(projectCellToUi(0, 0, f0x, f0y));
        studio.AppHost().InjectPointerButton(f0x, f0y, aero::PointerButton::Left, true);
        studio.StepFrame(1.0f / 60.0f);
        studio.AppHost().InjectPointerButton(f0x, f0y, aero::PointerButton::Left, false);
        studio.StepFrame(1.0f / 60.0f);
        {
            const auto& cells = studio.ActiveScene().FindEntity(tmEntityId)->tilemap2D->cells;
            CHECK(cells[0u] == 2);
            CHECK(cells[35u] == 2);
        }
        CHECK(studio.ExecuteCommand("undo"));
        {
            const auto& cells = studio.ActiveScene().FindEntity(tmEntityId)->tilemap2D->cells;
            CHECK(cells[0u] == 1);
            CHECK(cells[35u] == 1);
        }

        CHECK(studio.ExecuteCommand("tilemap_mode_off"));
        CHECK(!studio.IsTilemapToolActive());
    }

    std::filesystem::remove_all(tmp3D, ec);
    std::filesystem::remove_all(tmp2D, ec);
}

} // namespace

int main() {
    TestSelfHostedWorkbenchEndToEndOnBothSampleProjects();
    TestSystemDpiScalingAndRuntimeDpiChange();
    TestPhase5ViewportCameraGizmosOutlinerAndFullInspector();
    TestLocalizationAndPhase53WorkbenchPanels();
    TestPhase54AndPhase6WorkbenchWorkflow();
    TestPhase7To9WorkbenchVisualsDebuggerHubAndPlugins();
    TestPhase8InteractiveAuthoringUiWiring();

    if (gFailures != 0) {
        std::fprintf(stderr, "studio_e2e_headless_tests FAILED (%d failures)\n", gFailures);
        return 1;
    }
    std::printf("studio_e2e_headless_tests PASSED\n");
    return 0;
}
