#include "aero_studio/bindings/StudioWorkbenchSession.hpp"
#include "../src/editor/bindings/SessionInternal.hpp"
#include "../src/editor/editors/XamlNameScope.hpp"
#include "../src/editor/bindings/XamlTransform3DGizmo.hpp"
#include "aero_studio/bridge/IAssetPreviewProvider.hpp"
#include "aero_studio/bridge/IViewportSurfaceBridge.hpp"
#include "aero/render/ImageAtlas.hpp"
#include "aero/render/UIResourceStore.hpp"
#include "aero/render/FontAtlas.hpp"
#include "aero/motion/MotionBinaryCodec.hpp"
#include "aero_studio/motion/MotionVectorExport.hpp"
#include "aero/render/SoftwareRasterizer.hpp"
#include "aero/motion/MotionVisualExtension.hpp"
#include "aero_studio/motion/MotionLiveEditSession.hpp"
#include "aero/visual/VisualRenderAdapter.hpp"
#include "aero/compiler/AeroCompilerV3.hpp"
#include "aero_studio/lang/XamlDomEditorOps.hpp"
#include <realscript/semantic/Semantic.h>
#include "aero_engine/anim2d/Anim2DRuntime.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <string>
#include <string_view>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

#define CHECK_TRUE(cond)                                                                      \
    do {                                                                                      \
        if (!(cond)) {                                                                        \
            std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " -> " << #cond << "\n"; \
            return 1;                                                                         \
        }                                                                                     \
    } while (0)

namespace {

std::uint64_t CurrentProcessIdForTests() {
#ifdef _WIN32
    return static_cast<std::uint64_t>(GetCurrentProcessId());
#else
    return static_cast<std::uint64_t>(getpid());
#endif
}

bool SeedBlankAmobInTempWorkspace(const std::filesystem::path& projRoot) {
    std::error_code ec;
    std::filesystem::create_directories(projRoot / "animations", ec);
    const std::filesystem::path destAmob = projRoot / "animations/NewMotion1.amob";
    if (std::filesystem::exists(destAmob, ec)) return true;
    aero_studio::EditorTransactionBus tmpBus;
    aero_studio::MotionAuthoringController creator(tmpBus);
    std::string err;
    return creator.CreateBlankDocument("NewMotion1", 512.0f, 512.0f, &err) &&
           creator.SaveAmobFile(destAmob, &err);
}

std::filesystem::path MakeUniqueTestTempDir(std::string_view tag) {
    static std::atomic<std::uint64_t> seq{0};
    const std::uint64_t id = ++seq;
    const std::string dirName = "aerostudio_e2e_test_" + std::to_string(CurrentProcessIdForTests()) + "_" +
                                std::to_string(id) + "_" + std::string(tag);
    const std::filesystem::path p = std::filesystem::temp_directory_path() / dirName;
    std::error_code ec;
    std::filesystem::remove_all(p, ec);
    std::filesystem::create_directories(p, ec);
    return p;
}

struct ScopedTempDir {
    std::filesystem::path path;
    explicit ScopedTempDir(std::string_view tag) : path(MakeUniqueTestTempDir(tag)) {}
    ~ScopedTempDir() {
        if (!path.empty()) {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    }
    ScopedTempDir(const ScopedTempDir&) = delete;
    ScopedTempDir& operator=(const ScopedTempDir&) = delete;
};

int RunProcessExitCode(const std::wstring& cmdLine) {
#ifdef _WIN32
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::wstring mutableCmd = cmdLine;
    if (!CreateProcessW(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        return -1;
    }
    WaitForSingleObject(pi.hProcess, 60000);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return static_cast<int>(exitCode);
#else
    (void)cmdLine;
    return -1;
#endif
}

int BenchmarkUiLatency(aero::RequestedBackend backend, int warmSamples, bool tilemapOnly = false) {
    using namespace aero_studio;
    using Clock = std::chrono::steady_clock;
    const ScopedTempDir workspace("ui_latency");
    if (tilemapOnly) {
        std::filesystem::path projectPath;
        std::string error;
        CHECK_TRUE(ProjectHubService{}.CreateProjectFromTemplate(
            workspace.path, "TilemapLatency", TemplateKind::Platformer2D, &projectPath, &error));
    } else {
        std::error_code ec;
        std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/inspector_session",
                              workspace.path, std::filesystem::copy_options::recursive |
                                                  std::filesystem::copy_options::overwrite_existing, ec);
        CHECK_TRUE(!ec);
    }
    constexpr std::string_view diagnosticA = "ui/LatencyDiagnosticA.xaml";
    constexpr std::string_view diagnosticB = "ui/LatencyDiagnosticB.xaml";
    const auto writeDiagnosticFixture = [&](std::string_view path, std::string_view attribute) {
        std::ofstream file(workspace.path / path, std::ios::binary);
        file << "<TextBlock xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\" "
             << attribute << "=\"1\" Text=\"Latency fixture\"/>";
        file.close();
        return file.good();
    };
    if (!tilemapOnly) {
        CHECK_TRUE(writeDiagnosticFixture(diagnosticA, "LatencyMarkerA"));
        CHECK_TRUE(writeDiagnosticFixture(diagnosticB, "LatencyMarkerB"));
    }

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.windowWidth = 1280u;
    cfg.windowHeight = 800u;
    cfg.enableHighDpi = false;
    cfg.dpiScale = 1.0f;
    cfg.uiBackend = backend;
    cfg.preferSoftwareRasterizer = backend == aero::RequestedBackend::Software;
    cfg.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(cfg);
    std::string error;
    if (!session.InitializeUI(&error) || !session.OpenProject(workspace.path, &error)) {
        std::cerr << "[FAIL] UI latency fixture: " << error << '\n';
        return 1;
    }

    auto& host = session.AppHost();
    auto& window = host.WindowHost();
    CHECK_TRUE(window.IsInitialized() && !window.IsHeadless());
    // Match RunDesktopLoop, which presents without retaining readback buffers.
    if (auto* renderer = window.RenderContext()) {
        renderer->SetRetainPresentedBackbuffer(false);
    }
    const auto root = host.RootScriptObject();
    const auto str = [](std::string_view s) { return aero::UnifiedValue{aero::StringValue{s}}; };
    const auto object = [](const aero::UnifiedValue& value) {
        const auto* ref = std::get_if<aero::ObjectRef>(&value);
        return ref ? *ref : aero::ObjectRef{};
    };
    const auto member = [&](std::string_view name) {
        aero::UnifiedValue value{};
        (void)host.ReadScriptMember(root, name, value);
        return object(value);
    };
    const auto namedBool = [&](aero::ObjectRef owner, std::string_view method) {
        aero::UnifiedValue value{};
        return owner.valid() && host.InvokeScriptMethod(owner, method, {}, &value) &&
               std::get_if<bool>(&value) && *std::get_if<bool>(&value);
    };
    const auto step = [&] {
        return window.PumpPlatformEvents(0) && (session.StepFrame(0.016f), !window.ShouldClose());
    };
    const auto settle = [&] { return step() && step() && step(); };
    const auto escape = [&] {
        host.InjectKey(aero::KeyCode::Escape, true);
        host.InjectKey(aero::KeyCode::Escape, false);
        return settle();
    };
    const auto click = [&](aero::ObjectRef element, aero::PointerButton button) {
        aero::UnifiedValue handleValue{};
        aero::NativeHandle handle{};
        if (!element.valid() || !host.ReadScriptMember(element, "__nativeHandle", handleValue) ||
            !handleValue.tryGetNativeHandle(handle)) return false;
        const auto id = host.World().ResolveHandle(handle);
        if (!id.IsValid() || !host.World().IsAlive(id)) return false;
        const auto rect = [&](aero::VisualLayoutRectQuery query) {
            return host.World().GetLayoutRectScalar(id, query);
        };
        const float w = rect(aero::VisualLayoutRectQuery::ViewportWidth);
        const float h = rect(aero::VisualLayoutRectQuery::ViewportHeight);
        if (w < 2.0f || h < 2.0f) return false;
        host.InjectClick(rect(aero::VisualLayoutRectQuery::ViewportX) + w * 0.5f,
                         rect(aero::VisualLayoutRectQuery::ViewportY) + h * 0.5f, button);
        return true;
    };

    struct Sample {
        double wallMs = 0.0;
        double simMs = 0.0;
        double worldMs = 0.0;
        double uiMs = 0.0;
        double presents = 0.0;
    };
    const auto run = [&](std::string_view name, auto prepare, auto inject, auto ready) {
        std::vector<Sample> samples;
        samples.reserve(static_cast<std::size_t>(warmSamples + 1));
        for (int i = 0; i <= warmSamples; ++i) {
            if (!prepare() || ready()) {
                std::cerr << "[FAIL] " << name << " preparation, sample " << i << '\n';
                return false;
            }
            const auto start = Clock::now();
            if (!inject()) {
                std::cerr << "[FAIL] " << name << " input target, sample " << i << '\n';
                return false;
            }
            Sample sample;
            bool presented = false;
            for (int frame = 0; frame < 16; ++frame) {
                const auto originalFrame = window.Telemetry().framesRendered;
                if (!step()) break;
                const auto now = Clock::now();
                const auto profile = session.Profiler().LatestProfile();
                sample.simMs += profile.cpuSimMs;
                sample.worldMs += profile.cpuWorldRenderMs;
                sample.uiMs += profile.cpuUiRenderMs;
                sample.presents += static_cast<double>(window.Telemetry().framesRendered - originalFrame);
                if (window.Telemetry().framesRendered > originalFrame && ready()) {
                    sample.wallMs = std::chrono::duration<double, std::milli>(now - start).count();
                    samples.push_back(sample);
                    presented = true;
                    break;
                }
            }
            if (!presented) {
                std::cerr << "[FAIL] " << name << " presented state, sample " << i << '\n';
                return false;
            }
        }
        const auto percentile = [&](double Sample::* field, double rank) {
            std::vector<double> values;
            for (std::size_t i = 1; i < samples.size(); ++i) values.push_back(samples[i].*field);
            std::sort(values.begin(), values.end());
            return values[static_cast<std::size_t>(std::ceil(rank * values.size())) - 1u];
        };
        std::cout << std::fixed << std::setprecision(2)
                  << name << " first_ms=" << samples.front().wallMs
                  << " warm_n=" << warmSamples
                  << " warm_p50_ms=" << percentile(&Sample::wallMs, 0.50)
                  << " warm_p95_ms=" << percentile(&Sample::wallMs, 0.95)
                  << " sim_p95_ms=" << percentile(&Sample::simMs, 0.95)
                  << " world_p95_ms=" << percentile(&Sample::worldMs, 0.95)
                  << " ui_p95_ms=" << percentile(&Sample::uiMs, 0.95)
                  << " presents_p95=" << percentile(&Sample::presents, 0.95) << std::endl;
        return true;
    };

    std::cout << "window=" << window.ModeName() << " ui=" << session.ActiveUiBackendName()
              << " width=" << window.Width() << " height=" << window.Height()
              << " sample_end=first_step_with_target_state_and_native_frame" << std::endl;
    CHECK_TRUE(settle());
    if (tilemapOnly) {
        const auto menu = [&] { return member("_outlinerQuickAddMenu"); };
        aero::ObjectRef firstMenu{};
        CHECK_TRUE(run("tilemap_quick_add_menu", escape, [&] {
            return click(member("_btnOutlinerAddMenu"), aero::PointerButton::Left);
        }, [&] {
            const auto current = menu();
            if (!namedBool(current, "get_IsOpen")) return false;
            if (!firstMenu.valid()) firstMenu = current;
            return current == firstMenu;
        }));
        const auto layerId = session.SchemaDoc().FindNodeByName("GroundTerrain");
        const auto otherId = session.SchemaDoc().FindNodeByName("PlayerHero");
        CHECK_TRUE(layerId != 0u && otherId != 0u);
        const auto layerHeader = [&] {
            aero::UnifiedValue value{};
            (void)host.InvokeScriptMethod(root, "OutlinerRowHeaderForEntity",
                {aero::UnifiedValue{static_cast<std::int64_t>(layerId)}}, &value);
            return object(value);
        };
        const auto outlinerMenuOpen = [&] {
            return namedBool(member("OutlinerContextMenu"), "get_IsOpen");
        };
        CHECK_TRUE(run("outliner_tilemap_right_click", [&] {
            if (!escape()) return false;
            session.SelectEntity(otherId);
            return settle();
        }, [&] {
            return click(layerHeader(), aero::PointerButton::Right);
        }, [&] {
            return outlinerMenuOpen() && session.SelectedEntityId() == layerId;
        }));
        CHECK_TRUE(run("outliner_selected_tilemap_right_click", escape, [&] {
            return click(layerHeader(), aero::PointerButton::Right);
        }, [&] {
            return outlinerMenuOpen() && session.SelectedEntityId() == layerId;
        }));
        const auto selectedRow = layerHeader();
        CHECK_TRUE(escape() && selectedRow == layerHeader());
        return 0;
    }
    CHECK_TRUE(session.ExecuteCommand("create_cube"));
    CHECK_TRUE(session.ExecuteCommand("focus_selected"));
    CHECK_TRUE(session.ExecuteCommand("toggle_2d_3d"));
    CHECK_TRUE(run("viewport_right_click", [&] {
        session.SelectEntity(0u);
        return escape();
    }, [&] {
        return click(member("SceneViewport"), aero::PointerButton::Right);
    }, [&] {
        return session.SelectedEntityId() != 0u && namedBool(root, "IsViewportContextMenuOpen");
    }));
    CHECK_TRUE(escape());
    CHECK_TRUE(session.ExecuteCommand("toggle_2d_3d"));

    const auto drawerOpen = [&] {
        aero::UnifiedValue value{};
        return host.ReadScriptMember(root, "_overlayContentDrawerOpen", value) &&
               std::get_if<bool>(&value) && *std::get_if<bool>(&value);
    };
    CHECK_TRUE(run("open_asset_drawer", [&] {
        return host.InvokeScriptMethod(root, "CloseOverlayContentDrawer") && settle();
    }, [&] {
        return click(member("BtnStatusContentDrawer"), aero::PointerButton::Left);
    }, drawerOpen));

    constexpr std::string_view xaml = "ui/DebugHud.xaml";
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostSetProjectViewMode", {str("grid")}));
    CHECK_TRUE(host.InvokeScriptMethod(root, "SelectAssetFolder", {str("ui")}));
    const auto assetRow = [&] {
        aero::UnifiedValue value{};
        (void)host.InvokeScriptMethod(root, "AssetRowHeaderForPath", {str(xaml)}, &value);
        return object(value);
    };
    CHECK_TRUE(run("asset_right_click", [&] {
        return escape() && host.InvokeScriptMethod(root, "OpenOverlayContentDrawer") &&
               host.InvokeScriptMethod(root, "HostSelectAssetPath", {str("")}) && settle();
    }, [&] {
        return click(assetRow(), aero::PointerButton::Right);
    }, [&] {
        return namedBool(member("_activeAssetDynamicMenu"), "get_IsOpen");
    }));
    CHECK_TRUE(escape());
    CHECK_TRUE(run("open_xaml_editor", [&] {
        EditorCommandPayload payload{};
        payload.assetPath = "scenes/Playground3D.ascene";
        return session.ExecuteCommand("open_asset", payload) &&
               host.InvokeScriptMethod(root, "OpenOverlayContentDrawer") && settle();
    }, [&] {
        return click(assetRow(), aero::PointerButton::Middle);
    }, [&] {
        return session.ActiveDocumentRelPath() == xaml && session.ActiveEditorContextMode() == EditorContextMode::Xaml;
    }));

    // Let A start validation, then switch before the main loop can publish A's result.
    EditorCommandPayload openXaml{};
    openXaml.assetPath = diagnosticA;
    CHECK_TRUE(session.ExecuteCommand("open_asset", openXaml));
    CHECK_TRUE(step());
    openXaml.assetPath = diagnosticB;
    CHECK_TRUE(session.ExecuteCommand("open_asset", openXaml));
    const auto hasDiagnostic = [&](std::string_view marker) {
        aero::UnifiedValue result{};
        return host.InvokeScriptMethod(root, "HostHasXamlDiagnostic", {str(marker)}, &result) &&
               std::get_if<bool>(&result) && *std::get_if<bool>(&result);
    };
    bool latestDiagnosticSeen = false;
    const auto deadline = Clock::now() + std::chrono::seconds(5);
    while (!latestDiagnosticSeen && Clock::now() < deadline) {
        CHECK_TRUE(step());
        CHECK_TRUE(!hasDiagnostic("LatencyMarkerA"));
        latestDiagnosticSeen = hasDiagnostic("LatencyMarkerB");
    }
    CHECK_TRUE(latestDiagnosticSeen);
    std::cout << "[PASS] Desktop XAML diagnostics discarded the superseded result.\n";
    return 0;
}

int BenchmarkFullScenePlay(int sampleCount, aero::RequestedBackend backend, bool splitView,
                           const std::filesystem::path& projectPath) {
    using namespace aero_studio;
    using Clock = std::chrono::steady_clock;
    const ScopedTempDir workspace("studio_play_latency");
    std::error_code ec;
    std::filesystem::copy(projectPath, workspace.path,
        std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
    CHECK_TRUE(!ec);
    WorkbenchConfig config{};
    config.studioRootDir = AEROSTUDIO_ROOT_DIR;
    config.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    config.autoSpawnEngineDaemon = true;
    config.windowWidth = 1280u;
    config.windowHeight = 800u;
    config.enableHighDpi = false;
    config.dpiScale = 1.0f;
    config.uiBackend = backend;
    config.preferSoftwareRasterizer = backend == aero::RequestedBackend::Software;
    StudioWorkbenchSession session(config);
    std::string error;
    if (!session.InitializeUI(&error) || !session.OpenProject(workspace.path, &error)) {
        std::cerr << "[FAIL] Full-scene fixture: " << error << '\n';
        return 1;
    }
    CHECK_TRUE(session.HasExternalRuntimeConnected());
    auto& window = session.AppHost().WindowHost();
    CHECK_TRUE(window.IsInitialized() && !window.IsHeadless());
    if (auto* renderer = window.RenderContext()) renderer->SetRetainPresentedBackbuffer(false);
    const auto step = [&] {
        if (!window.PumpPlatformEvents(0)) return false;
        session.StepFrame(1.0f / 60.0f);
        return !window.ShouldClose();
    };
    for (int i = 0; i < 5; ++i) CHECK_TRUE(step());
    CHECK_TRUE(session.ExecuteCommand("play"));
    const auto deadline = Clock::now() + std::chrono::seconds(20);
    while (!session.ActiveRuntimeBridge().IsRunning() && Clock::now() < deadline) CHECK_TRUE(step());
    CHECK_TRUE(session.ActiveRuntimeBridge().IsRunning());
    CHECK_TRUE(session.ExecuteCommand("focus_pane_profiler"));
    if (splitView) CHECK_TRUE(session.ExecuteCommand("toggle_split_game_view"));
    for (int i = 0; i < 30; ++i) CHECK_TRUE(step());
    const auto resources = session.AppHost().ResourceStore();
    CHECK_TRUE(resources && resources->Images().FindLoaded("viewport://game_main"));
    bridge::ViewportFrameOutput frame{};
    CHECK_TRUE(session.ActiveViewportBridge().PollFrameOutput(frame));
    std::cout << "window=" << window.ModeName() << " ui=" << session.ActiveUiBackendName()
              << " view=" << (splitView ? "split" : "game_only")
              << " transport=" << frame.overlayBadgeText << " frame=" << frame.gpuTexture.width
              << "x" << frame.gpuTexture.height << std::endl;

    const auto percentile = [](std::vector<double> values, double rank) {
        if (values.empty()) return 0.0;
        std::sort(values.begin(), values.end());
        return values[static_cast<std::size_t>(std::ceil(rank * values.size())) - 1u];
    };
    for (const std::string mode : {"remote", "local"}) {
        EditorCommandPayload outlinerMode{};
        outlinerMode.textPayload = mode;
        CHECK_TRUE(session.ExecuteCommand("set_outliner_pie_mode", outlinerMode));
        for (int i = 0; i < 5; ++i) CHECK_TRUE(step());
        std::vector<double> wall, sim, render, ui, tail, treeSample, otherSample;
        std::size_t hierarchyPolls = 0u, hierarchyFull = 0u, hierarchyUnchanged = 0u, hierarchyBytes = 0u;
        CHECK_TRUE(session.ActiveViewportBridge().PollFrameOutput(frame));
        const auto firstRevision = frame.frameRevision;
        const auto firstPresent = window.Telemetry().framesRendered;
        const auto start = Clock::now();
        for (int i = 0; i < sampleCount; ++i) {
            const auto begin = Clock::now();
            CHECK_TRUE(step());
            const double ms = std::chrono::duration<double, std::milli>(Clock::now() - begin).count();
            const auto profile = session.Profiler().LatestProfile();
            wall.push_back(ms);
            sim.push_back(profile.cpuSimMs);
            render.push_back(profile.cpuWorldRenderMs);
            ui.push_back(profile.cpuUiRenderMs);
            tail.push_back(ms - profile.cpuSimMs - profile.cpuWorldRenderMs - profile.cpuUiRenderMs);
            (profile.frameNumber % 15u == 0u ? treeSample : otherSample).push_back(ms);
            if (profile.remoteHierarchyPolled) {
                ++hierarchyPolls;
                hierarchyFull += profile.remoteHierarchyFull ? 1u : 0u;
                hierarchyUnchanged += profile.remoteHierarchyUnchanged ? 1u : 0u;
                hierarchyBytes += profile.remoteHierarchyResponseBytes;
            }
        }
        const double elapsed = std::chrono::duration<double>(Clock::now() - start).count();
        CHECK_TRUE(session.ActiveViewportBridge().PollFrameOutput(frame));
        const auto revisions = frame.frameRevision >= firstRevision ? frame.frameRevision - firstRevision : 0u;
        const auto presents = window.Telemetry().framesRendered - firstPresent;
        CHECK_TRUE(revisions > 0u && presents > 0u);
        std::cout << std::fixed << std::setprecision(2) << "outliner=" << mode << " n=" << sampleCount
                  << " p50_ms=" << percentile(wall, 0.50) << " p95_ms=" << percentile(wall, 0.95)
                  << " worst_ms=" << percentile(wall, 1.0) << " sim_p95_ms=" << percentile(sim, 0.95)
                  << " viewport_p95_ms=" << percentile(render, 0.95) << " ui_p95_ms=" << percentile(ui, 0.95)
                  << " after_profile_p95_ms=" << percentile(tail, 0.95)
                  << " interval_15_p50_ms=" << percentile(treeSample, 0.50)
                  << " other_p50_ms=" << percentile(otherSample, 0.50)
                  << " hierarchy_polls=" << hierarchyPolls << " hierarchy_full=" << hierarchyFull
                  << " hierarchy_unchanged=" << hierarchyUnchanged << " hierarchy_response_bytes=" << hierarchyBytes
                  << " producer_fps=" << revisions / elapsed << " presents_per_sec=" << presents / elapsed << std::endl;
        if (mode == "local") CHECK_TRUE(hierarchyPolls == 0u);
    }
    auto& host = session.AppHost();
    const auto root = host.RootScriptObject();
    const auto isInPlacePlay = [&] {
        aero::UnifiedValue state{};
        bool active = false;
        return host.InvokeScriptMethod(root, "IsInPlacePlayActive", {}, &state) && state.tryGetBool(active) && active;
    };
    CHECK_TRUE(isInPlacePlay());
    const auto stopAt = Clock::now();
    CHECK_TRUE(session.ExecuteCommand("stop"));
    for (int i = 0; i < 120 && isInPlacePlay(); ++i) CHECK_TRUE(step());
    CHECK_TRUE(!isInPlacePlay() && !session.ActiveRuntimeBridge().IsRunning());
    CHECK_TRUE(step());
    const double stoppedMs = std::chrono::duration<double, std::milli>(Clock::now() - stopAt).count();

    aero::UnifiedValue menu{}, handleValue{};
    aero::NativeHandle handle{};
    CHECK_TRUE(host.ReadScriptMember(root, "_miFile", menu));
    const auto* fileMenu = std::get_if<aero::ObjectRef>(&menu);
    CHECK_TRUE(fileMenu && host.ReadScriptMember(*fileMenu, "__nativeHandle", handleValue));
    CHECK_TRUE(handleValue.tryGetNativeHandle(handle));
    const auto menuNode = host.World().ResolveHandle(handle);
    CHECK_TRUE(menuNode.IsValid() && host.World().IsAlive(menuNode));
    const auto rect = [&](aero::VisualLayoutRectQuery query) {
        return host.World().GetLayoutRectScalar(menuNode, query);
    };
    const auto clickAt = Clock::now();
    host.InjectClick(rect(aero::VisualLayoutRectQuery::ViewportX) + rect(aero::VisualLayoutRectQuery::ViewportWidth) * 0.5f,
                     rect(aero::VisualLayoutRectQuery::ViewportY) + rect(aero::VisualLayoutRectQuery::ViewportHeight) * 0.5f,
                     aero::PointerButton::Left);
    bool menuOpened = false;
    for (int i = 0; i < 16 && !menuOpened; ++i) {
        CHECK_TRUE(step());
        aero::UnifiedValue state{};
        CHECK_TRUE(host.InvokeScriptMethod(*fileMenu, "get_IsSubmenuOpen", {}, &state) && state.tryGetBool(menuOpened));
    }
    CHECK_TRUE(menuOpened);
    std::cout << "stop_ms=" << stoppedMs << " file_menu_after_stop_ms="
              << std::chrono::duration<double, std::milli>(Clock::now() - clickAt).count() << std::endl;
    return 0;
}

int TestXamlPreviewPointerThroughShell() {
    using namespace aero_studio;

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 900u;
    cfg.dpiScale = 2.0f;

    const ScopedTempDir project("preview_pointer_through_shell");
    std::error_code copyError;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/xaml_binding",
        project.path, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
        copyError);
    CHECK_TRUE(!copyError);
    const auto altPage = project.path / "ui" / "InventoryAlternate.xaml";
    { std::ofstream out(altPage, std::ios::binary);
      out << R"XML(<UserControl xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"><Grid /></UserControl>)XML";
      CHECK_TRUE(out.good()); }
    ProjectSettings manifest;
    const auto manifestPath = project.path / "project.aeroproj";
    CHECK_TRUE(manifest.LoadFromFile(manifestPath));
    manifest.startupScenePath = "scenes/Main.ascene"; // older UI-only project scaffold also recorded a scene
    std::filesystem::create_directories(project.path / "scenes");
    std::filesystem::copy_file(
        std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
            "tests/unified_workbench_e2e/fixtures/game_3d_composition/scenes/MainWorld.ascene",
        project.path / "scenes" / "Main.ascene", std::filesystem::copy_options::none, copyError);
    CHECK_TRUE(!copyError && manifest.SaveToFile(manifestPath));
    const auto manifestAfterSetup = detail::ReadFileUtf8(manifestPath);
    const auto scriptPath = project.path / "scripts" / "HudWorkbench.rs";
    std::string script = detail::ReadFileUtf8(scriptPath);
    const auto boostCtor = script.find("this.RefreshHud();");
    CHECK_TRUE(boostCtor != std::string::npos);
    script.insert(boostCtor, R"RS(this.BoostButton.Focusable = true;
        this.BoostButton.KeyDown += (object s, KeyEventArgs e) => { self.OnPreviewProbeKey(e); };
        )RS");
    const auto ctor = script.find("    public HudWorkbench()");
    CHECK_TRUE(ctor != std::string::npos);
    script.insert(ctor, R"RS(    private int _previewEscapeCount = 0;
    public void OnPreviewProbeKey(KeyEventArgs e) {
        if (e.Key == KeyCode.Escape) { this._previewEscapeCount += 1; }
    }
)RS");
    { std::ofstream out(scriptPath, std::ios::binary); out << script; CHECK_TRUE(out.good()); }

    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error));
    CHECK_TRUE(session.OpenProject(project.path, &error));
    CHECK_TRUE(!session.HasExternalRuntimeConnected());
    CHECK_TRUE(session.ActiveXamlPath().filename() == "HudWorkbench.xaml");
    CHECK_TRUE(session.ActiveDocumentRelPath() == "ui/HudWorkbench.xaml");
    auto& shell = session.AppHost();
    auto& runner = static_cast<bridge::StandaloneUiPreviewRunner&>(session.ActiveRuntimeBridge());
    CHECK_TRUE(std::fabs(shell.WindowHost().DpiScale() - 2.0f) < 1e-3f);

    const auto step = [&] {
        for (int i = 0; i < 3; ++i) session.StepFrame(0.016f);
    };
    const auto clickBoost = [&](std::string_view viewport, std::int64_t before) {
        auto* runtime = runner.SandboxUiHost();
        CHECK_TRUE(runtime != nullptr);
        const auto button = detail::ResolveScriptElementVisualNode(*runtime, runtime->RootScriptObject(), "BoostButton");
        const auto surface = detail::ResolveScriptElementVisualNode(shell, shell.RootScriptObject(), viewport);
        CHECK_TRUE(button.IsValid());
        CHECK_TRUE(surface.IsValid());
        const auto box = [](const aero::AeroAppHost& host, aero::VisualNodeId id) {
            using Q = aero::VisualLayoutRectQuery;
            return aero::Rect{host.World().GetLayoutRectScalar(id, Q::ViewportX),
                host.World().GetLayoutRectScalar(id, Q::ViewportY),
                host.World().GetLayoutRectScalar(id, Q::ViewportWidth),
                host.World().GetLayoutRectScalar(id, Q::ViewportHeight)};
        };
        const auto buttonBox = box(*runtime, button);
        const auto surfaceBox = box(shell, surface);
        CHECK_TRUE(buttonBox.width > 20.0f && buttonBox.height > 10.0f);
        CHECK_TRUE(surfaceBox.width > 100.0f && surfaceBox.height > 100.0f);
        const float u = (buttonBox.x + 0.5f * buttonBox.width) / static_cast<float>(runtime->Config().viewportWidth);
        const float v = (buttonBox.y + 0.5f * buttonBox.height) / static_cast<float>(runtime->Config().viewportHeight);
        CHECK_TRUE(u > 0.0f && u < 1.0f && v > 0.0f && v < 1.0f);
        // Inject at the displayed texture (not against the runner or command bus).
        // This crosses NativeWindowHost DPI, viewport pointer events, RS serialization,
        // deferred command mailbox, the active sandbox and the real Button.Click.
        const float dpi = shell.WindowHost().DpiScale();
        const float clientX = (surfaceBox.x + u * surfaceBox.width) * dpi;
        const float clientY = (surfaceBox.y + v * surfaceBox.height) * dpi;
        const auto interactionsBefore = runner.InteractionCount();
        shell.InjectClick(clientX, clientY, aero::PointerButton::Left);
        step();
        CHECK_TRUE(runner.InteractionCount() == interactionsBefore + 2u);
        aero::UnifiedValue value{};
        std::int64_t clicks = -1;
        CHECK_TRUE(runtime->ReadScriptMember(runtime->RootScriptObject(), "_boostCount", value) && value.tryGetInt64(clicks));
        CHECK_TRUE(clicks == before + 1);
        return 0;
    };

    const auto press = [&](aero::KeyCode key, std::uint8_t mods = 0) {
        shell.InjectKey(key, true, mods);
        shell.InjectKey(key, false, mods);
        step();
    };
    const auto verifyRuntimeKeys = [&] {
        const auto beforeSource = session.XamlController().SourceText();
        const auto beforeRevision = session.TransactionBus().Revision();
        const auto beforeSelected = session.XamlController().SelectedElementId();
        auto* sandbox = runner.SandboxUiHost();
        CHECK_TRUE(sandbox != nullptr);
        const auto captureKey = detail::ResolveScriptElementVisualNode(
            *sandbox, sandbox->RootScriptObject(), "BoostButton");
        CHECK_TRUE(captureKey.IsValid() && sandbox->InputRouter().SetFocus(captureKey));
        aero::UnifiedValue value{};
        std::int64_t escape = -1;
        press(aero::KeyCode::Escape);
        CHECK_TRUE(runner.IsRunning());
        const bool gotProbe = sandbox->ReadScriptMember(sandbox->RootScriptObject(), "_previewEscapeCount", value)
                           && value.tryGetInt64(escape);
        if (!gotProbe || escape != 1) {
            std::cerr << "runtime Escape probe=" << escape << ", runner focus=" <<
                (sandbox->InputRouter().FocusedNode() == captureKey) << '\n';
        }
        CHECK_TRUE(gotProbe && escape == 1);
        press(aero::KeyCode::Delete);
        press(aero::KeyCode::D, aero::KeyMod_Ctrl);
        press(aero::KeyCode::Right);
        CHECK_TRUE(session.XamlController().SourceText() == beforeSource);
        CHECK_TRUE(session.TransactionBus().Revision() == beforeRevision);
        CHECK_TRUE(session.XamlController().SelectedElementId() == beforeSelected);
        return 0;
    };
    EditorCommandPayload selected{};
    for (const auto& element : session.XamlController().Dom().Elements()) {
        const auto name = session.XamlController().Dom().GetAttributeValue(element.id, "x:Name");
        if (name && *name == "BoostButton") { selected.entityId = element.id; break; }
    }
    CHECK_TRUE(selected.entityId > 0 && session.ExecuteCommand("xaml_select_element", selected));
    step();
    const auto editSurface = detail::ResolveScriptElementVisualNode(shell, shell.RootScriptObject(), "XamlAdornerCanvas");
    CHECK_TRUE(editSurface.IsValid() && shell.InputRouter().SetFocus(editSurface));
    press(aero::KeyCode::F5);
    if (!runner.IsRunning()) {
        for (const auto& log : session.ConsoleEntries()) std::cerr << log.source << ": " << log.message << '\n';
    }
    CHECK_TRUE(runner.IsRunning());
    CHECK_TRUE(clickBoost("GameViewport", 0) == 0);
    CHECK_TRUE(verifyRuntimeKeys() == 0);
    CHECK_TRUE(session.ExecuteCommand("game_preset_720p"));
    step();
    CHECK_TRUE(runner.SandboxUiHost() && runner.SandboxUiHost()->Config().viewportWidth == 1280u);
    CHECK_TRUE(runner.SandboxUiHost()->Config().viewportHeight == 720u);
    CHECK_TRUE(clickBoost("GameViewport", 1) == 0);
    press(aero::KeyCode::F5);
    CHECK_TRUE(!runner.IsRunning());
    aero::UnifiedValue inlineActive{};
    CHECK_TRUE(shell.ReadScriptMember(shell.RootScriptObject(), "_xamlInlinePreviewOn", inlineActive));
    CHECK_TRUE(std::get_if<bool>(&inlineActive) && !std::get<bool>(inlineActive));

    EditorCommandPayload live{};
    live.boolVal = true;
    CHECK_TRUE(session.ExecuteCommand("xaml_set_preview_mode", live));
    step();
    CHECK_TRUE(clickBoost("XamlInlinePreviewSurface", 0) == 0);
    CHECK_TRUE(verifyRuntimeKeys() == 0);
    press(aero::KeyCode::Escape, aero::KeyMod_Shift);
    CHECK_TRUE(!runner.IsRunning());
    CHECK_TRUE(shell.ReadScriptMember(shell.RootScriptObject(), "_xamlInlinePreviewOn", inlineActive));
    CHECK_TRUE(std::get_if<bool>(&inlineActive) && !std::get<bool>(inlineActive));
    EditorCommandPayload open{};
    open.assetPath = "ui/InventoryAlternate.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    CHECK_TRUE(detail::ReadFileUtf8(project.path / ".aerocache" / "last-xaml-designer-document") == open.assetPath);
    CHECK_TRUE(session.OpenProject(project.path, &error));
    CHECK_TRUE(session.ActiveDocumentRelPath() == open.assetPath);
    CHECK_TRUE(detail::ReadFileUtf8(manifestPath) == manifestAfterSetup);
    std::cout << "[PASS] Actual F5, game Escape ownership, no XAML mutation, Shift+Esc stop and project XAML resume.\n";
    return 0;
}

int TestSelfHostedWorkbenchHeadlessSession() {
    using namespace aero_studio;

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 900u;

    const ScopedTempDir hudProjGuard("hud_ui_headless");
    const ScopedTempDir decoupledGuard("decoupled");
    const std::filesystem::path srcHudProj = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/xaml_binding";
    std::error_code hudCopyEc;
    std::filesystem::copy(
        srcHudProj,
        hudProjGuard.path,
        std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
        hudCopyEc);
    CHECK_TRUE(!hudCopyEc);

    StudioWorkbenchSession session(cfg);
    std::string initErr;
    if (!session.InitializeUI(&initErr)) {
        std::cerr << "[FAIL] InitializeUI failed: " << initErr << "\n";
        return 1;
    }

    const std::filesystem::path& hudProj = hudProjGuard.path;
    std::string openErr;
    if (!session.OpenProject(hudProj, &openErr)) {
        std::cerr << "[FAIL] OpenProject(xaml_binding) failed: " << openErr << "\n";
        return 1;
    }
    session.StepFrame(0.016f);

    // Pure UI project defaults to StandaloneUiPreviewRunner (no external engine host required)
    CHECK_TRUE(!session.HasExternalRuntimeConnected());
    CHECK_TRUE(!session.ActiveXamlPath().empty());

    // Schema DOM Outliner & Inspector mutations + Undo/Redo
    CHECK_TRUE(session.ExecuteCommand("create_empty"));
    const std::uint64_t createdId = session.SelectedEntityId();
    CHECK_TRUE(createdId != 0u && session.SchemaDoc().NodeExists(createdId));
    CHECK_TRUE(session.TranslateSelectedEntities(2.0f, 1.0f, -0.5f));
    CHECK_TRUE(session.ExecuteCommand("undo"));
    CHECK_TRUE(session.ExecuteCommand("redo"));

    // Interactive Pure UI Play Mode via StandaloneUiPreviewRunner + GameViewport pointer forwarding
    CHECK_TRUE(session.ExecuteCommand("play"));
    CHECK_TRUE(session.ActiveRuntimeBridge().IsRunning());
    CHECK_TRUE(session.ExecuteCommand("play")); // Duplicate Play is an acknowledged no-op.
    CHECK_TRUE(session.ActiveRuntimeBridge().IsRunning());
    session.StepFrame(0.016f);

    EditorCommandPayload ptrDown{};
    ptrDown.pointerX = 0.2f;
    ptrDown.pointerY = 0.5f;
    ptrDown.button = 0;
    ptrDown.extras["hasPointer"] = "1";
    CHECK_TRUE(session.ExecuteCommand("game_viewport_pointer_down", ptrDown));
    CHECK_TRUE(session.ExecuteCommand("game_viewport_pointer_up", ptrDown));

    CHECK_TRUE(session.ExecuteCommand("pause"));
    CHECK_TRUE(session.ActiveRuntimeBridge().IsPaused());
    CHECK_TRUE(session.ExecuteCommand("play"));
    CHECK_TRUE(session.ActiveRuntimeBridge().IsPaused());
    CHECK_TRUE(session.ExecuteCommand("step"));
    CHECK_TRUE(session.ExecuteCommand("stop"));
    CHECK_TRUE(!session.ActiveRuntimeBridge().IsRunning());

    // Themes & 4-Language Localization (LTR + RTL Arabic)
    CHECK_TRUE(session.SetTheme("Midnight", false));
    CHECK_TRUE(session.SetTheme("Light", false));
    CHECK_TRUE(session.SetTheme("DarkSlate", false));

    CHECK_TRUE(session.SetLanguage("zh"));
    CHECK_TRUE(session.SetLanguage("jp"));
    CHECK_TRUE(session.SetLanguage("ar"));
    CHECK_TRUE(session.SetLanguage("en"));

    // Dock Layout Presets & Persistence
    CHECK_TRUE(session.ApplyLayoutPreset("ui"));
    session.StepFrame(0.016f);

    // XAML Artboard Touchpad Two-Finger Panning (Vertical & Horizontal) + Ctrl+Wheel Zoom
    {
        auto& host = session.AppHost();
        const aero::ObjectRef rootObj = host.RootScriptObject();
        CHECK_TRUE(rootObj.valid());

        auto readObj = [](const aero::UnifiedValue& v) -> aero::ObjectRef {
            if (const auto* r = std::get_if<aero::rs_rt::ObjectRef>(&v)) return *r;
            return {};
        };
        auto readStr = [&](const aero::UnifiedValue& v) -> std::string {
            if (const auto* sp = std::get_if<std::string>(&v)) return *sp;
            if (const auto* r = std::get_if<aero::rs_rt::ObjectRef>(&v)) {
                if (auto sv = host.Domains().stringViewAcrossDomains(*r)) {
                    return std::string(sv->data(), sv->size());
                }
            }
            return {};
        };
        auto readFloat = [&](const char* name) -> float {
            aero::UnifiedValue v{};
            if (!host.ReadScriptMember(rootObj, name, v)) return -99999.0f;
            float fv = 0.0f;
            if (v.tryGetFloat(fv)) return fv;
            double dv = 0.0;
            if (v.tryGetDouble(dv)) return static_cast<float>(dv);
            if (const auto* iv = std::get_if<std::int64_t>(&v)) return static_cast<float>(*iv);
            return -99999.0f;
        };

        aero::UnifiedValue canvasVal{};
        CHECK_TRUE(host.ReadScriptMember(rootObj, "XamlAdornerCanvas", canvasVal));
        const aero::ObjectRef canvasObj = readObj(canvasVal);
        CHECK_TRUE(canvasObj.valid());
        aero::UnifiedValue nhVal{};
        CHECK_TRUE(host.ReadScriptMember(canvasObj, "__nativeHandle", nhVal));
        aero::NativeHandle canvasNh{};
        CHECK_TRUE(nhVal.tryGetNativeHandle(canvasNh));
        const aero::VisualNodeId canvasNode = host.World().ResolveHandle(canvasNh);
        CHECK_TRUE(canvasNode.IsValid());
        const float cx = host.World().GetLayoutRectScalar(canvasNode, aero::VisualLayoutRectQuery::ViewportX) +
                         host.World().GetLayoutRectScalar(canvasNode, aero::VisualLayoutRectQuery::Width) * 0.5f;
        const float cy = host.World().GetLayoutRectScalar(canvasNode, aero::VisualLayoutRectQuery::ViewportY) +
                         host.World().GetLayoutRectScalar(canvasNode, aero::VisualLayoutRectQuery::Height) * 0.5f;

        const float panX0 = readFloat("_xamlPanX");
        const float panY0 = readFloat("_xamlPanY");
        const float zoom0 = readFloat("_xamlArtboardZoom");
        CHECK_TRUE(zoom0 > 0.1f);

        // 1. Plain vertical two-finger scroll pans Y without zooming
        host.InjectMouseWheel(cx, cy, 0.0f, -1.0f, 0u);
        session.StepFrame(0.016f);
        const float panX1 = readFloat("_xamlPanX");
        const float panY1 = readFloat("_xamlPanY");
        const float zoom1 = readFloat("_xamlArtboardZoom");
        CHECK_TRUE(std::fabs(panX1 - panX0) < 0.01f);
        CHECK_TRUE(std::fabs((panY1 - panY0) - (-48.0f)) < 1.0f);
        CHECK_TRUE(std::fabs(zoom1 - zoom0) < 0.001f);

        // 2. Horizontal two-finger scroll (WM_MOUSEHWHEEL -> deltaX) pans X without zooming
        host.InjectMouseWheel(cx, cy, -1.0f, 0.0f, 0u);
        session.StepFrame(0.016f);
        const float panX2 = readFloat("_xamlPanX");
        const float panY2 = readFloat("_xamlPanY");
        const float zoom2 = readFloat("_xamlArtboardZoom");
        CHECK_TRUE(std::fabs((panX2 - panX1) - (-48.0f)) < 1.0f);
        CHECK_TRUE(std::fabs(panY2 - panY1) < 0.01f);
        CHECK_TRUE(std::fabs(zoom2 - zoom1) < 0.001f);

        // 3. Ctrl+Wheel / Touchpad Pinch-to-Zoom zooms around cursor
        host.InjectMouseWheel(cx, cy, 0.0f, 1.0f, aero::KeyMod_Ctrl);
        session.StepFrame(0.016f);
        const float zoom3 = readFloat("_xamlArtboardZoom");
        CHECK_TRUE(zoom3 > zoom2 * 1.05f);

        // 4. Verify live XAML Inspector builds cleanly across all element types (incl. expanded schema & Point/Brush/Style/Command rows)
        const std::int32_t selId = session.XamlController().SelectedElementId() >= 0
            ? session.XamlController().SelectedElementId()
            : session.XamlController().Dom().RootElementId();
        CHECK_TRUE(selId >= 0);
        const bool hadMinWidthBefore = session.XamlController().Dom().GetAttributeValue(selId, "MinWidth").has_value();

        // Test rebuilding Inspector across representative element categories (including expanded schema rows)
        for (const char* testTag : {"Border", "Button", "TextBlock", "Image", "Path", "Slider", "Grid"}) {
            aero::UnifiedValue commitRes{};
            CHECK_TRUE(host.InvokeScriptMethod(
                rootObj, "HostCommitXamlElementProps",
                {aero::UnifiedValue{aero::StringValue{std::string_view{testTag}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(selId)},
                 aero::UnifiedValue{std::int64_t{1}}},
                &commitRes));
        }
        session.StepFrame(0.016f);

        aero::UnifiedValue propsPanelVal{};
        CHECK_TRUE(host.ReadScriptMember(rootObj, "_xamlPropsPanel", propsPanelVal));
        const aero::ObjectRef propsPanelObj = readObj(propsPanelVal);
        CHECK_TRUE(propsPanelObj.valid());

        // Verify _xamlPropsPanel is mounted inside _xamlCtxPanel and has non-zero layout bounds!
        aero::UnifiedValue propsParentVal{};
        CHECK_TRUE(host.InvokeScriptMethod(propsPanelObj, "get_Parent", {}, &propsParentVal));
        const aero::ObjectRef propsParentObj = readObj(propsParentVal);
        CHECK_TRUE(propsParentObj.valid());

        aero::UnifiedValue propsCntVal{};
        CHECK_TRUE(host.InvokeScriptMethod(propsPanelObj, "ChildCount", {}, &propsCntVal));
        const std::int64_t propsCnt = std::get_if<std::int64_t>(&propsCntVal) ? *std::get_if<std::int64_t>(&propsCntVal) : -1;
        CHECK_TRUE(propsCnt >= 8);

        aero::UnifiedValue ppNhVal{};
        CHECK_TRUE(host.ReadScriptMember(propsPanelObj, "__nativeHandle", ppNhVal));
        aero::NativeHandle ppNh{};
        CHECK_TRUE(ppNhVal.tryGetNativeHandle(ppNh));
        const aero::VisualNodeId ppNode = host.World().ResolveHandle(ppNh);
        const float ppW = ppNode.IsValid() ? host.World().GetLayoutRectScalar(ppNode, aero::VisualLayoutRectQuery::Width) : -1.0f;
        const float ppH = ppNode.IsValid() ? host.World().GetLayoutRectScalar(ppNode, aero::VisualLayoutRectQuery::Height) : -1.0f;
        CHECK_TRUE(ppW > 50.0f && ppH > 50.0f);

        // BFS through _xamlPropsPanel to locate the live NumericScrubber bound to PropertyPath == "MinWidth"
        aero::ObjectRef minWScrubber{};
        std::vector<aero::ObjectRef> queue{propsPanelObj};
        for (std::size_t qi = 0u; qi < queue.size() && !minWScrubber.valid(); ++qi) {
            const aero::ObjectRef cur = queue[qi];
            aero::UnifiedValue tnVal{};
            if (host.InvokeScriptMethod(cur, "GetTypeName", {}, &tnVal) && readStr(tnVal) == "NumericScrubber") {
                aero::UnifiedValue ppVal{};
                if (host.InvokeScriptMethod(cur, "get_PropertyPath", {}, &ppVal) && readStr(ppVal) == "MinWidth") {
                    minWScrubber = cur;
                    break;
                }
            }
            aero::UnifiedValue cntVal{};
            if (host.InvokeScriptMethod(cur, "ChildCount", {}, &cntVal)) {
                const auto* cntPtr = std::get_if<std::int64_t>(&cntVal);
                const std::int64_t cnt = cntPtr ? *cntPtr : 0;
                for (std::int64_t ci = 0; ci < cnt; ++ci) {
                    aero::UnifiedValue chVal{};
                    if (host.InvokeScriptMethod(cur, "ChildAt", {aero::UnifiedValue{ci}}, &chVal)) {
                        const aero::ObjectRef chObj = readObj(chVal);
                        if (chObj.valid()) queue.push_back(chObj);
                    }
                }
            }
        }
        CHECK_TRUE(minWScrubber.valid());

        if (!hadMinWidthBefore) {
            aero::UnifiedValue autoFlag{};
            CHECK_TRUE(host.InvokeScriptMethod(minWScrubber, "get_IsAutoPlaceholder", {}, &autoFlag));
            bool isAuto0 = false;
            CHECK_TRUE(autoFlag.tryGetBool(isAuto0) && isAuto0);

            aero::UnifiedValue dispBefore{};
            CHECK_TRUE(host.InvokeScriptMethod(minWScrubber, "DisplayedValueText", {}, &dispBefore));
            CHECK_TRUE(readStr(dispBefore) == "Auto");

            // Inject real click on MinWidth scrubber to enter inline editing, then click canvas to lose focus
            aero::UnifiedValue scNhVal{};
            CHECK_TRUE(host.ReadScriptMember(minWScrubber, "__nativeHandle", scNhVal));
            aero::NativeHandle scNh{};
            CHECK_TRUE(scNhVal.tryGetNativeHandle(scNh));
            const aero::VisualNodeId scNode = host.World().ResolveHandle(scNh);
            CHECK_TRUE(scNode.IsValid());
            const float scW = host.World().GetLayoutRectScalar(scNode, aero::VisualLayoutRectQuery::Width);
            const float scH = host.World().GetLayoutRectScalar(scNode, aero::VisualLayoutRectQuery::Height);
            CHECK_TRUE(scW > 20.0f && scH > 10.0f);
            const float scX = host.World().GetLayoutRectScalar(scNode, aero::VisualLayoutRectQuery::ViewportX) + scW * 0.5f;
            const float scY = host.World().GetLayoutRectScalar(scNode, aero::VisualLayoutRectQuery::ViewportY) + scH * 0.5f;

            host.InjectClick(scX, scY, aero::PointerButton::Left);
            session.StepFrame(0.016f);
            // Switch focus away without typing anything (click empty margin of XamlAdornerCanvas below artboard)
            const float blurClickY = host.World().GetLayoutRectScalar(canvasNode, aero::VisualLayoutRectQuery::ViewportY) +
                                     host.World().GetLayoutRectScalar(canvasNode, aero::VisualLayoutRectQuery::Height) - 6.0f;
            host.InjectClick(cx, blurClickY, aero::PointerButton::Left);
            session.StepFrame(0.016f);

            // MinWidth must still be Auto and NOT written as "0" to XAML DOM!
            CHECK_TRUE(!session.XamlController().Dom().GetAttributeValue(selId, "MinWidth").has_value());
            CHECK_TRUE(host.InvokeScriptMethod(minWScrubber, "get_IsAutoPlaceholder", {}, &autoFlag));
            bool isAutoAfter = false;
            CHECK_TRUE(autoFlag.tryGetBool(isAutoAfter) && isAutoAfter);
            aero::UnifiedValue dispAfter{};
            CHECK_TRUE(host.InvokeScriptMethod(minWScrubber, "DisplayedValueText", {}, &dispAfter));
            CHECK_TRUE(readStr(dispAfter) == "Auto");
        }

        // 5. Verify Events tab & Type-Aware Trigger composer build cleanly with zero runtime errors
        {
            aero::UnifiedValue evRes{};
            CHECK_TRUE(host.InvokeScriptMethod(
                rootObj, "SetXamlInspTopMode",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"Events"}}}},
                &evRes));
            CHECK_TRUE(host.InvokeScriptMethod(
                rootObj, "HostCommitXamlElementProps",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"Window"}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(selId)},
                 aero::UnifiedValue{std::int64_t{1}}},
                &evRes));
            CHECK_TRUE(host.InvokeScriptMethod(
                rootObj, "SetXamlInspTopMode",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"Properties"}}}},
                &evRes));
            CHECK_TRUE(host.InvokeScriptMethod(
                rootObj, "HostCommitXamlElementProps",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"Grid"}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(selId)},
                 aero::UnifiedValue{std::int64_t{1}}},
                &evRes));

            for (const char* setProp : {"Opacity", "Background", "FontWeight", "RenderTransform", "Margin"}) {
                CHECK_TRUE(host.InvokeScriptMethod(
                    rootObj, "SetXamlTriggerDraft",
                    {aero::UnifiedValue{false}, aero::UnifiedValue{aero::StringValue{std::string_view{setProp}}}},
                    &evRes));
            }
            CHECK_TRUE(host.InvokeScriptMethod(
                rootObj, "SetXamlTriggerDraft",
                {aero::UnifiedValue{true}, aero::UnifiedValue{aero::StringValue{std::string_view{"Opacity"}}}},
                &evRes));
            CHECK_TRUE(host.InvokeScriptMethod(
                rootObj, "SetXamlTriggerDraft",
                {aero::UnifiedValue{false}, aero::UnifiedValue{aero::StringValue{std::string_view{"Opacity"}}}},
                &evRes));
        }

        // 6. Verify Inline Canvas Designer <-> Interactive Preview toggle, Split Menu & Existing Event Link
        {
            for (int sm = 0; sm <= 3; ++sm) {
                aero::UnifiedValue smRes{};
                CHECK_TRUE(host.InvokeScriptMethod(
                    rootObj, "SetXamlSplitViewMode",
                    {aero::UnifiedValue{static_cast<std::int64_t>(sm)}},
                    &smRes));
            }
            {
                aero::UnifiedValue smRes{};
                CHECK_TRUE(host.InvokeScriptMethod(rootObj, "SetXamlSplitViewMode", {aero::UnifiedValue{std::int64_t{1}}}, &smRes));
                CHECK_TRUE(host.InvokeScriptMethod(rootObj, "ToggleXamlSplitSwap", {}, &smRes));
                CHECK_TRUE(host.InvokeScriptMethod(rootObj, "ToggleXamlSplitSwap", {}, &smRes));
            }

            // Link existing handler from HudWorkbench.rs with linkOnly=1 (must update DOM without switching away or duplicating code, and compile cleanly in Live Preview)
            EditorCommandPayload linkEv{};
            linkEv.entityId = static_cast<std::uint64_t>(selId);
            linkEv.propPath = "GotFocus";
            linkEv.textPayload = "OnGridGotFocus";
            linkEv.extras["elementId"] = std::to_string(selId);
            linkEv.extras["linkOnly"] = "1";
            CHECK_TRUE(session.ExecuteCommand("xaml_bind_event_handler", linkEv));
            const auto linkedAttr = session.XamlController().Dom().GetAttributeValue(selId, "GotFocus");
            CHECK_TRUE(linkedAttr.has_value() && *linkedAttr == "OnGridGotFocus");

            EditorCommandPayload enterPrev{};
            enterPrev.boolVal = true;
            enterPrev.extras["enabled"] = "1";
            CHECK_TRUE(session.ExecuteCommand("xaml_set_preview_mode", enterPrev));
            session.StepFrame(0.016f);
            CHECK_TRUE(session.ActiveRuntimeBridge().IsRunning());
            aero::UnifiedValue prevFlag{};
            CHECK_TRUE(host.ReadScriptMember(rootObj, "_xamlInlinePreviewOn", prevFlag));
            bool isPrevOn = false;
            CHECK_TRUE(prevFlag.tryGetBool(isPrevOn) && isPrevOn);

            // Switching to a second <UserControl> XAML tab without x:Class must sync toolbar/runtime back to Design,
            // and entering Live preview on that <UserControl> must succeed cleanly without foreign code-behind errors.
            const auto extraViewPath = hudProj / "ui" / "ExtraUserControl.xaml";
            {
                std::ofstream extraOut(extraViewPath, std::ios::binary);
                extraOut << "<UserControl xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
                            "             xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
                            "             x:Name=\"ExtraViewRoot\">\n"
                            "    <StackPanel Padding=\"8\"><TextBlock Text=\"ExtraView\" /></StackPanel>\n"
                            "</UserControl>\n";
            }
            CHECK_TRUE(session.ExecuteCommand("refresh_assets", {}));
            EditorCommandPayload openExtra{};
            openExtra.assetPath = "ui/ExtraUserControl.xaml";
            CHECK_TRUE(session.ExecuteCommand("open_asset", openExtra));
            session.StepFrame(0.016f);
            CHECK_TRUE(!session.ActiveRuntimeBridge().IsRunning());
            CHECK_TRUE(host.ReadScriptMember(rootObj, "_xamlInlinePreviewOn", prevFlag));
            CHECK_TRUE(prevFlag.tryGetBool(isPrevOn) && !isPrevOn);

            CHECK_TRUE(session.ExecuteCommand("xaml_set_preview_mode", enterPrev));
            session.StepFrame(0.016f);
            CHECK_TRUE(session.ActiveRuntimeBridge().IsRunning());
            CHECK_TRUE(host.ReadScriptMember(rootObj, "_xamlInlinePreviewOn", prevFlag));
            CHECK_TRUE(prevFlag.tryGetBool(isPrevOn) && isPrevOn);

            EditorCommandPayload exitPrev{};
            exitPrev.boolVal = false;
            exitPrev.extras["enabled"] = "0";
            CHECK_TRUE(session.ExecuteCommand("xaml_set_preview_mode", exitPrev));
            session.StepFrame(0.016f);
            CHECK_TRUE(!session.ActiveRuntimeBridge().IsRunning());
            CHECK_TRUE(host.ReadScriptMember(rootObj, "_xamlInlinePreviewOn", prevFlag));
            CHECK_TRUE(prevFlag.tryGetBool(isPrevOn) && !isPrevOn);

            std::error_code rmEc;
            std::filesystem::remove(extraViewPath, rmEc);
        }
    }

    CHECK_TRUE(session.ApplyLayoutPreset("scripting"));
    const auto layoutTmp = decoupledGuard.path / "layout_test.cfg";
    CHECK_TRUE(session.SaveDockLayout(layoutTmp));
    CHECK_TRUE(session.RestoreDockLayout(layoutTmp));

    // AeroMotion Phase 1 Workbench Integration (Unified Timeline + NodeGraphCanvas + Commands)
    {
        const std::filesystem::path heroAmob =
            std::filesystem::path(AEROGUI2_BUILD_DIR).parent_path() / "Samples/MotionGameDemo/Data/hero_knight.amob";
        CHECK_TRUE(std::filesystem::exists(heroAmob));

        EditorCommandPayload openMotion{};
        openMotion.assetPath = heroAmob.string();
        CHECK_TRUE(session.ExecuteCommand("motion_open", openMotion));
        CHECK_TRUE(session.ActiveEditorContextMode() == EditorContextMode::Motion);
        CHECK_TRUE(session.MotionEditor().IsLoaded());

        EditorCommandPayload scrubPayload{};
        scrubPayload.sequencerTime = 0.2f;
        CHECK_TRUE(session.ExecuteCommand("motion_scrub", scrubPayload));
        CHECK_TRUE(std::fabs(session.MotionEditor().CurrentTime() - 0.2f) < 1e-3f);

        EditorCommandPayload trigPayload{};
        trigPayload.signalName = "Trig_Slash";
        CHECK_TRUE(session.ExecuteCommand("motion_fire_trigger", trigPayload));
        const auto layers = session.MotionEditor().QueryLayerStates();
        CHECK_TRUE(!layers.empty() && layers[0].currentStateName == "Slash");

        const std::uint32_t colBefore = session.MotionEditor().GetSummary().colliderCount;
        EditorCommandPayload colPayload{};
        colPayload.textPayload = "E2EBladeBox";
        colPayload.SetExtraInt("boneNodeIndex", 0);
        colPayload.SetExtraDouble("halfW", 28.0);
        colPayload.SetExtraDouble("halfH", 14.0);
        CHECK_TRUE(session.ExecuteCommand("motion_add_collider", colPayload));
        CHECK_TRUE(session.MotionEditor().GetSummary().colliderCount == colBefore + 1u);
        CHECK_TRUE(session.ExecuteCommand("undo"));
        CHECK_TRUE(session.MotionEditor().GetSummary().colliderCount == colBefore);
        CHECK_TRUE(session.ExecuteCommand("redo"));
        CHECK_TRUE(session.MotionEditor().GetSummary().colliderCount == colBefore + 1u);

        CHECK_TRUE(session.ExecuteCommand("seq_play"));
        CHECK_TRUE(session.MotionEditor().IsPlaying());
        session.StepFrame(0.016f);
        CHECK_TRUE(session.ExecuteCommand("seq_pause"));
        CHECK_TRUE(!session.MotionEditor().IsPlaying());

        const auto exportedPath = decoupledGuard.path / "hero_e2e_out.amob";
        EditorCommandPayload exportPayload{};
        exportPayload.assetPath = exportedPath.string();
        CHECK_TRUE(session.ExecuteCommand("motion_export_amob", exportPayload));
        CHECK_TRUE(std::filesystem::exists(exportedPath));

        // AeroMotion Phase 2: Live Viewport Gizmo Drag + Outliner Tree + Inspector Node Edit + .riv Drag-Drop Import
        CHECK_TRUE(session.MotionEditor().GetSummary().isAttachedLive);
        CHECK_TRUE(!session.LastMotionGizmos().commands.empty());

        // Outliner selection via kMotionOutlinerIdMask & visibility toggle + Undo/Redo
        const auto motionNodes = session.MotionEditor().GetNodes();
        CHECK_TRUE(motionNodes.size() >= 2u);
        const std::uint32_t targetNodeIdx = 1u;
        EditorCommandPayload selOutliner{};
        selOutliner.entityId = StudioWorkbenchSession::kMotionOutlinerIdMask | static_cast<std::uint64_t>(targetNodeIdx);
        CHECK_TRUE(session.ExecuteCommand("select_entity", selOutliner));
        CHECK_TRUE(session.ActiveEditorContextMode() == EditorContextMode::Motion);
        CHECK_TRUE(session.MotionEditor().SelectedNodeIndex() == targetNodeIdx);

        const bool wasHidden = session.MotionEditor().GetNodes()[targetNodeIdx].hidden;
        CHECK_TRUE(session.ExecuteCommand("toggle_entity_active", selOutliner));
        CHECK_TRUE(session.MotionEditor().GetNodes()[targetNodeIdx].hidden == !wasHidden);
        CHECK_TRUE(session.ExecuteCommand("undo"));
        CHECK_TRUE(session.MotionEditor().GetNodes()[targetNodeIdx].hidden == wasHidden);

        // Inspector MotionNode/X & MotionNode/RotationDeg commit_prop + Undo/Redo
        const float origX = session.MotionEditor().GetNodes()[targetNodeIdx].x;
        EditorCommandPayload propX{};
        propX.propPath = "MotionNode/X";
        propX.valueKind = "float";
        propX.floatVal = origX + 24.0f;
        CHECK_TRUE(session.ExecuteCommand("commit_prop", propX));
        CHECK_TRUE(std::fabs(session.MotionEditor().GetNodes()[targetNodeIdx].x - (origX + 24.0f)) < 1e-2f);
        CHECK_TRUE(session.ExecuteCommand("undo"));
        CHECK_TRUE(std::fabs(session.MotionEditor().GetNodes()[targetNodeIdx].x - origX) < 1e-2f);

        // Viewport 2D Gizmo drag on selected node's XY center handle -> live move + single Undo
        session.SetGizmoMode(StudioGizmoMode::Translate);
        session.SetGizmoSnapEnabled(false);
        std::vector<aero::motion::MotionMat2D> worldMats;
        CHECK_TRUE(session.MotionEditor().ComputeNodeWorldMatrices(worldMats));
        CHECK_TRUE(targetNodeIdx < worldMats.size());
        const float pivX = worldMats[targetNodeIdx].tx;
        const float pivY = worldMats[targetNodeIdx].ty;
        float n0x = 0.5f, n0y = 0.5f, n1x = 0.5f, n1y = 0.5f;
        CHECK_TRUE(session.MotionViewportArtboardToNorm(pivX, pivY, n0x, n0y));
        CHECK_TRUE(session.MotionViewportArtboardToNorm(pivX + 30.0f, pivY + 15.0f, n1x, n1y));

        EditorCommandPayload vpDown{};
        vpDown.pointerX = n0x; vpDown.pointerY = n0y; vpDown.button = 0; vpDown.extras["hasPointer"] = "1";
        EditorCommandPayload vpMove{};
        vpMove.pointerX = n1x; vpMove.pointerY = n1y; vpMove.button = 0; vpMove.extras["hasPointer"] = "1";
        EditorCommandPayload vpUp{};
        vpUp.pointerX = n1x; vpUp.pointerY = n1y; vpUp.button = 0; vpUp.extras["hasPointer"] = "1";
        CHECK_TRUE(session.ExecuteCommand("viewport_pointer_down", vpDown));
        CHECK_TRUE(session.ActiveGizmoAxis() == StudioGizmoAxis::XY);
        CHECK_TRUE(session.ExecuteCommand("viewport_pointer_move", vpMove));
        CHECK_TRUE(session.ExecuteCommand("viewport_pointer_up", vpUp));
        CHECK_TRUE(session.ActiveGizmoAxis() == StudioGizmoAxis::None);
        const float afterDragX = session.MotionEditor().GetNodes()[targetNodeIdx].x;
        const float afterDragY = session.MotionEditor().GetNodes()[targetNodeIdx].y;
        CHECK_TRUE(std::hypot(afterDragX - origX, afterDragY - motionNodes[targetNodeIdx].y) > 10.0f);
        CHECK_TRUE(session.ExecuteCommand("undo"));
        CHECK_TRUE(std::fabs(session.MotionEditor().GetNodes()[targetNodeIdx].x - origX) < 1e-2f);

        // AeroMotion Phase 3: Sequencer Key/Event/Move/Bezier + StateMachine Graph Connect/Inspect + IK Mode
        {
            const auto tracks = session.MotionEditor().GetClipTracks(session.MotionEditor().ActiveClipIndex());
            CHECK_TRUE(!tracks.empty());
            const std::size_t keysBefore = session.MotionEditor().GetTrackKeyframes(tracks[0].globalIndex).size();

            // seq_add_key -> Motion AddKeyframe + Undo
            EditorCommandPayload addKeyP{};
            addKeyP.SetExtraDouble("timeSec", 0.35);
            addKeyP.SetExtraDouble("value", 42.0);
            addKeyP.floatVal = 42.0f;
            CHECK_TRUE(session.ExecuteCommand("seq_add_key", addKeyP));
            CHECK_TRUE(session.MotionEditor().GetTrackKeyframes(tracks[0].globalIndex).size() == keysBefore + 1u);
            CHECK_TRUE(session.ExecuteCommand("undo"));
            CHECK_TRUE(session.MotionEditor().GetTrackKeyframes(tracks[0].globalIndex).size() == keysBefore);

            // seq_add_event -> Motion AddEventKey + Undo
            const std::size_t evBefore = session.MotionEditor().GetClipEventKeys(session.MotionEditor().ActiveClipIndex()).size();
            EditorCommandPayload addEvP{};
            addEvP.textPayload = "OnPhase3Footstep";
            addEvP.SetExtraDouble("timeSec", 0.25);
            CHECK_TRUE(session.ExecuteCommand("seq_add_event", addEvP));
            CHECK_TRUE(session.MotionEditor().GetClipEventKeys(session.MotionEditor().ActiveClipIndex()).size() == evBefore + 1u);
            CHECK_TRUE(session.ExecuteCommand("undo"));
            CHECK_TRUE(session.MotionEditor().GetClipEventKeys(session.MotionEditor().ActiveClipIndex()).size() == evBefore);

            // seq_move_keys (live drag phases 0 -> 1 -> 2) + single Undo
            if (keysBefore > 0u) {
                const float k0OrigV = session.MotionEditor().GetTrackKeyframes(tracks[0].globalIndex)[0].scalarValue;
                EditorCommandPayload mv0{};
                mv0.SetExtraString("keys", "0:0");
                mv0.SetExtraInt("editPhase", 0);
                CHECK_TRUE(session.ExecuteCommand("seq_move_keys", mv0));
                EditorCommandPayload mv1{};
                mv1.SetExtraString("keys", "0:0");
                mv1.SetExtraInt("editPhase", 1);
                mv1.SetExtraDouble("dt", 0.0);
                mv1.SetExtraDouble("dv", 18.0);
                CHECK_TRUE(session.ExecuteCommand("seq_move_keys", mv1));
                EditorCommandPayload mv2{};
                mv2.SetExtraString("keys", "0:0");
                mv2.SetExtraInt("editPhase", 2);
                mv2.SetExtraDouble("dt", 0.0);
                mv2.SetExtraDouble("dv", 18.0);
                CHECK_TRUE(session.ExecuteCommand("seq_move_keys", mv2));
                CHECK_TRUE(std::fabs(session.MotionEditor().GetTrackKeyframes(tracks[0].globalIndex)[0].scalarValue - (k0OrigV + 18.0f)) < 1e-2f);
                CHECK_TRUE(session.ExecuteCommand("undo"));
                CHECK_TRUE(std::fabs(session.MotionEditor().GetTrackKeyframes(tracks[0].globalIndex)[0].scalarValue - k0OrigV) < 1e-2f);
            }

            // StateMachine Graph: select state, pin-drag connect, edit transition duration, disconnect + Undo
            const auto smStates = session.MotionEditor().GetLayerStates(0u);
            CHECK_TRUE(smStates.size() >= 2u);
            EditorCommandPayload selSt{};
            selSt.graphNodeId = "sm_l0_s1";
            CHECK_TRUE(session.ExecuteCommand("motion_sm_select_state", selSt));
            CHECK_TRUE(session.MotionEditor().SelectedStateIndex() == 1u);

            const std::size_t trCntBefore = session.MotionEditor().GetLayerTransitions(0u).size();
            EditorCommandPayload pinConn{};
            pinConn.graphFromNode = "sm_l0_s1";
            pinConn.graphToNode = "sm_l0_s0";
            CHECK_TRUE(session.ExecuteCommand("motion_sm_connect", pinConn));
            const auto trAfterConn = session.MotionEditor().GetLayerTransitions(0u);
            CHECK_TRUE(trAfterConn.size() == trCntBefore + 1u);

            // Edit new transition duration via unified Inspector commit_prop
            std::uint32_t newTrGlobal = MOTION_EDITOR_INVALID_INDEX;
            for (const auto& t : trAfterConn) {
                if (t.fromStateIndex == 1u && t.toStateIndex == 0u) newTrGlobal = t.globalIndex;
            }
            CHECK_TRUE(newTrGlobal != MOTION_EDITOR_INVALID_INDEX);
            EditorCommandPayload trDur{};
            trDur.propPath = "MotionTransition/" + std::to_string(newTrGlobal) + "/Duration";
            trDur.valueKind = "float";
            trDur.floatVal = 0.42f;
            CHECK_TRUE(session.ExecuteCommand("commit_prop", trDur));
            bool sawUpdatedDur = false;
            for (const auto& t : session.MotionEditor().GetLayerTransitions(0u)) {
                if (t.globalIndex == newTrGlobal && std::fabs(t.durationSec - 0.42f) < 1e-3f) sawUpdatedDur = true;
            }
            CHECK_TRUE(sawUpdatedDur);

            // Disconnect transition + Undo
            CHECK_TRUE(session.ExecuteCommand("motion_sm_disconnect", pinConn));
            CHECK_TRUE(session.MotionEditor().GetLayerTransitions(0u).size() == trCntBefore);
            CHECK_TRUE(session.ExecuteCommand("undo"));
            CHECK_TRUE(session.MotionEditor().GetLayerTransitions(0u).size() == trCntBefore + 1u);

            // Clip cycle & Live IK Target mode toggle/override
            CHECK_TRUE(session.ExecuteCommand("motion_cycle_clip"));
            CHECK_TRUE(session.ExecuteCommand("motion_toggle_ik_mode"));
            EditorCommandPayload ikP{};
            ikP.SetExtraInt("nodeIndex", static_cast<std::int64_t>(targetNodeIdx));
            ikP.SetExtraDouble("x", 150.0);
            ikP.SetExtraDouble("y", 110.0);
            CHECK_TRUE(session.ExecuteCommand("motion_set_ik_target", ikP));
            CHECK_TRUE(session.ExecuteCommand("motion_clear_ik_overrides"));
            CHECK_TRUE(session.ExecuteCommand("motion_toggle_ik_mode"));
        }

        // External .riv drag-and-drop onto Viewport -> auto-compile .amob in project + AssetDatabase + open Motion
        const std::filesystem::path logoRiv =
            std::filesystem::path(AEROGUI2_BUILD_DIR).parent_path() / "Samples/Rive/Data/logo.riv";
        CHECK_TRUE(std::filesystem::exists(logoRiv));
        EditorCommandPayload dndBegin{};
        dndBegin.extras["kind"] = "asset";
        dndBegin.assetPath = logoRiv.string();
        CHECK_TRUE(session.ExecuteCommand("dnd_begin", dndBegin));

        EditorCommandPayload dndUpdate{};
        dndUpdate.extras["targetKind"] = "viewport";
        dndUpdate.extras["targetPane"] = "viewport";
        CHECK_TRUE(session.ExecuteCommand("dnd_update", dndUpdate));

        EditorCommandPayload dndCommit{};
        dndCommit.extras["targetKind"] = "viewport";
        dndCommit.extras["targetPane"] = "viewport";
        CHECK_TRUE(session.ExecuteCommand("dnd_commit", dndCommit));
        CHECK_TRUE(session.ActiveEditorContextMode() == EditorContextMode::Motion);
        CHECK_TRUE(session.MotionEditor().IsLoaded());
        const std::filesystem::path bakedLogoAmob = hudProj / "Motion/logo.amob";
        CHECK_TRUE(std::filesystem::exists(bakedLogoAmob));
        CHECK_TRUE(session.Assets().FindByRelativePath("Motion/logo.amob") != nullptr);

        // AeroMotion Phase 4: Create New Blank .amob Wizard + Input & TransitionCondition Inspector Editing + Undo
        {
            EditorCommandPayload newMot{};
            newMot.SetExtraString("targetFolder", "Motion");
            newMot.textPayload = "StarterWidget";
            newMot.SetExtraDouble("width", 480.0);
            newMot.SetExtraDouble("height", 320.0);
            CHECK_TRUE(session.ExecuteCommand("motion_create_new", newMot));
            CHECK_TRUE(session.ActiveEditorContextMode() == EditorContextMode::Motion);
            CHECK_TRUE(session.MotionEditor().IsLoaded());
            CHECK_TRUE(std::filesystem::exists(hudProj / "Motion/StarterWidget.amob"));
            CHECK_TRUE(session.Assets().FindByRelativePath("Motion/StarterWidget.amob") != nullptr);

            const std::uint32_t inBefore = session.MotionEditor().GetSummary().inputCount;
            EditorCommandPayload addIn{};
            addIn.textPayload = "Charge";
            addIn.SetExtraInt("kind", 0);
            addIn.SetExtraDouble("defaultValue", 0.0);
            CHECK_TRUE(session.ExecuteCommand("motion_add_input", addIn));
            CHECK_TRUE(session.MotionEditor().GetSummary().inputCount == inBefore + 1u);

            // Select Idle state (sm_l0_s1), add condition on Idle->Action transition, edit Threshold via commit_prop + Undo
            EditorCommandPayload selIdle{};
            selIdle.graphNodeId = "sm_l0_s1";
            CHECK_TRUE(session.ExecuteCommand("motion_sm_select_state", selIdle));
            const auto trs = session.MotionEditor().GetLayerTransitions(0u);
            std::uint32_t idleTr = MOTION_EDITOR_INVALID_INDEX;
            for (const auto& t : trs) {
                if (t.fromStateIndex == 1u) { idleTr = t.globalIndex; break; }
            }
            CHECK_TRUE(idleTr != MOTION_EDITOR_INVALID_INDEX);
            const std::size_t cBefore = session.MotionEditor().GetTransitionConditions(idleTr).size();

            EditorCommandPayload addCond{};
            addCond.SetExtraInt("transitionGlobalIndex", static_cast<std::int64_t>(idleTr));
            addCond.SetExtraInt("inputIndex", static_cast<std::int64_t>(inBefore));
            addCond.SetExtraInt("op", 5); // >
            addCond.SetExtraDouble("threshold", 0.75);
            CHECK_TRUE(session.ExecuteCommand("motion_add_condition", addCond));
            const auto condsAfterAdd = session.MotionEditor().GetTransitionConditions(idleTr);
            CHECK_TRUE(condsAfterAdd.size() == cBefore + 1u);

            const std::uint32_t addedCondGlobal = condsAfterAdd.back().globalIndex;
            EditorCommandPayload patchCond{};
            patchCond.propPath = "MotionCondition/" + std::to_string(addedCondGlobal) + "/Threshold";
            patchCond.valueKind = "float";
            patchCond.floatVal = 2.5f;
            CHECK_TRUE(session.ExecuteCommand("commit_prop", patchCond));
            CHECK_TRUE(std::fabs(session.MotionEditor().GetTransitionConditions(idleTr).back().threshold - 2.5f) < 1e-3f);
            CHECK_TRUE(session.ExecuteCommand("undo"));
            CHECK_TRUE(std::fabs(session.MotionEditor().GetTransitionConditions(idleTr).back().threshold - 0.75f) < 1e-3f);

            EditorCommandPayload rmCond{};
            rmCond.SetExtraInt("transitionGlobalIndex", static_cast<std::int64_t>(idleTr));
            rmCond.SetExtraInt("condLocalIndex", static_cast<std::int64_t>(cBefore));
            CHECK_TRUE(session.ExecuteCommand("motion_remove_condition", rmCond));
            CHECK_TRUE(session.MotionEditor().GetTransitionConditions(idleTr).size() == cBefore);
        }

        // Clean up temporary baked test output inside test fixture
        std::error_code cleanEc;
        std::filesystem::remove_all(hudProj / "Motion", cleanEc);
    }
    return 0;
}

int TestAeroStudioCliModes() {
#ifdef _WIN32
    const std::filesystem::path cliExe(AEROSTUDIO_CLI_EXE);
    if (!std::filesystem::exists(cliExe)) {
        std::cerr << "[FAIL] CLI executable missing: " << cliExe.string() << "\n";
        return 1;
    }
    const ScopedTempDir cliGuard("cli_modes");
    const std::filesystem::path srcHudProj = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/xaml_binding";
    const std::filesystem::path hudProj = cliGuard.path / "hud_proj";
    std::error_code ec;
    std::filesystem::create_directories(hudProj, ec);
    std::filesystem::copy(
        srcHudProj,
        hudProj,
        std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
        ec);
    CHECK_TRUE(!ec);
    const std::filesystem::path cliOut = cliGuard.path / "cli_out";

    // 1. --headless-smoke on pure UI project
    const std::wstring smokeCmd =
        L"\"" + cliExe.wstring() + L"\" --headless-smoke --project \"" + hudProj.wstring() + L"\"";
    CHECK_TRUE(RunProcessExitCode(smokeCmd) == 0);

    // 2. --export-aot
    const std::wstring aotCmd =
        L"\"" + cliExe.wstring() + L"\" --export-aot \"" + (cliOut / "aot").wstring() +
        L"\" --preset release --project \"" + hudProj.wstring() + L"\"";
    CHECK_TRUE(RunProcessExitCode(aotCmd) == 0);
    CHECK_TRUE(std::filesystem::exists(cliOut / "aot/cooked_assets/game.aeropak"));

    const auto invalidPlayer = L"\"" + cliExe.wstring() + L"\" --export-player \"" +
        (cliOut / "invalid_player").wstring() + L"\" --project \"" + hudProj.wstring() + L"\" --d3d11-bc1";
    CHECK_TRUE(RunProcessExitCode(invalidPlayer) == 2);
    CHECK_TRUE(RunProcessExitCode(aotCmd + L" --export-player duplicate") == 2);
    CHECK_TRUE(!std::filesystem::exists(cliOut / "invalid_player/cooked_assets/game.aeropak"));

    // 3. --open-asset + --screenshot (M4 F18) and invalid --open-asset failure
    const std::filesystem::path xamlShot = cliOut / "hud_open_asset.bmp";
    const std::wstring openAssetShotCmd =
        L"\"" + cliExe.wstring() + L"\" --headless-smoke --project \"" + hudProj.wstring() +
        L"\" --open-asset ui/HudWorkbench.xaml --screenshot \"" + xamlShot.wstring() + L"\"";
    CHECK_TRUE(RunProcessExitCode(openAssetShotCmd) == 0);
    CHECK_TRUE(std::filesystem::exists(xamlShot) && std::filesystem::file_size(xamlShot) > 100000u);

    const std::wstring missingAssetCmd =
        L"\"" + cliExe.wstring() + L"\" --headless-smoke --project \"" + hudProj.wstring() +
        L"\" --open-asset scenes/DoesNotExist.ascene";
    CHECK_TRUE(RunProcessExitCode(missingAssetCmd) != 0);

    // 4. --open-asset + --drill-down + --select-xaml preserves drill-down (M4 R2 Reviewer Finding 2)
    const std::filesystem::path ddProj = cliGuard.path / "dd_proj";
    std::filesystem::copy(
        std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/inspector_session",
        ddProj,
        std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
        ec);
    CHECK_TRUE(!ec);
    std::filesystem::create_directories(ddProj / "ui", ec);
    std::filesystem::copy_file(
        srcHudProj / "ui/HudWorkbench.xaml",
        ddProj / "ui/HudWorkbench.xaml",
        std::filesystem::copy_options::overwrite_existing,
        ec);
    CHECK_TRUE(!ec);
    const std::filesystem::path ddShot = cliOut / "cli_drilldown_select_xaml.bmp";
    const std::wstring ddCmd =
        L"\"" + cliExe.wstring() + L"\" --headless-smoke --project \"" + ddProj.wstring() +
        L"\" --open-asset scenes/Playground3D.ascene --drill-down ui/HudWorkbench.xaml --live-backdrop --select-xaml EnergyBar --screenshot \"" +
        ddShot.wstring() + L"\"";
    CHECK_TRUE(RunProcessExitCode(ddCmd) == 0);
    CHECK_TRUE(std::filesystem::exists(ddShot) && std::filesystem::file_size(ddShot) > 100000u);
#endif
    return 0;
}

int TestM1UnifiedWorkbenchPhase1() {
    using namespace aero_studio;

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 900u;

    const ScopedTempDir platProjGuard("m1_plat");
    const ScopedTempDir legacyCfgGuard("m1_legacy_cfg");
    const std::filesystem::path srcPlatProj = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/tilemap_session";
    std::error_code platCopyEc;
    std::filesystem::copy(
        srcPlatProj,
        platProjGuard.path,
        std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
        platCopyEc);
    CHECK_TRUE(!platCopyEc);

    const auto crlfScript = platProjGuard.path / "scripts/LineEndingsRegression.rs";
    const std::string crlfSource = "// @aero-asset guid=39c60875-b536-4e39-9af2-1c076d9c8734\r\n// Original Windows source\r\n// Keep blank line below\r\n\r\n";
    {
        std::ofstream script(crlfScript, std::ios::binary);
        script << crlfSource;
        CHECK_TRUE(script.good());
    }

    StudioWorkbenchSession session(cfg);
    std::string initErr;
    if (!session.InitializeUI(&initErr)) {
        std::cerr << "[FAIL] M1 InitializeUI failed: " << initErr << "\n";
        return 1;
    }

    const std::filesystem::path& platProj = platProjGuard.path;
    std::string openErr;
    if (!session.OpenProject(platProj, &openErr)) {
        std::cerr << "[FAIL] M1 OpenProject(tilemap_session) failed: " << openErr << "\n";
        return 1;
    }
    session.StepFrame(0.016f);

    auto& host = session.AppHost();
    const aero::ObjectRef rootObj = host.RootScriptObject();
    CHECK_TRUE(rootObj.valid());

    auto readBoolMember = [&](const aero::ObjectRef& obj, const char* name) -> bool {
        aero::UnifiedValue v{};
        if (!host.ReadScriptMember(obj, name, v)) return false;
        if (const auto* bp = std::get_if<bool>(&v)) return *bp;
        return false;
    };
    auto readObjMember = [&](const aero::ObjectRef& obj, const char* name) -> aero::ObjectRef {
        aero::UnifiedValue v{};
        if (!host.ReadScriptMember(obj, name, v)) return {};
        if (const auto* r = std::get_if<aero::rs_rt::ObjectRef>(&v)) return *r;
        return {};
    };
    auto readStrValue = [&](const aero::UnifiedValue& v) -> std::string {
        if (const auto* sv = std::get_if<aero::StringValue>(&v)) return sv->str();
        if (const auto* sp = std::get_if<std::string>(&v)) return *sp;
        if (const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&v);
            ref && ref->valid() && ref->kind == aero::rs_rt::ObjectKind::String) {
            if (const auto sv = host.Domains().stringViewAcrossDomains(*ref)) {
                return std::string(*sv);
            }
        }
        return {};
    };
    auto readStrMember = [&](const aero::ObjectRef& obj, const char* name) -> std::string {
        aero::UnifiedValue v{};
        if (!host.ReadScriptMember(obj, name, v)) return {};
        return readStrValue(v);
    };
    auto invokeStr = [&](const aero::ObjectRef& obj, const char* method, std::initializer_list<aero::UnifiedValue> args = {}) -> std::string {
        aero::UnifiedValue out{};
        std::vector<aero::UnifiedValue> argv(args);
        if (!host.InvokeScriptMethod(obj, method, argv, &out)) return {};
        return readStrValue(out);
    };
    auto invokeBool = [&](const aero::ObjectRef& obj, const char* method, std::initializer_list<aero::UnifiedValue> args = {}) -> bool {
        aero::UnifiedValue out{};
        std::vector<aero::UnifiedValue> argv(args);
        if (!host.InvokeScriptMethod(obj, method, argv, &out)) return false;
        if (const auto* bp = std::get_if<bool>(&out)) return *bp;
        return false;
    };
    auto invokeInt = [&](const aero::ObjectRef& obj, const char* method) -> std::int64_t {
        aero::UnifiedValue out{};
        if (!host.InvokeScriptMethod(obj, method, {}, &out)) return -1;
        if (const auto* iv = std::get_if<std::int64_t>(&out)) return *iv;
        if (const auto* dv = std::get_if<double>(&out)) return static_cast<std::int64_t>(*dv);
        return -1;
    };
    auto invokeVoid = [&](const aero::ObjectRef& obj, const char* method, std::initializer_list<aero::UnifiedValue> args = {}) -> bool {
        std::vector<aero::UnifiedValue> argv(args);
        return host.InvokeScriptMethod(obj, method, argv, nullptr);
    };

    auto strVal = [](std::string_view sv) {
        return aero::UnifiedValue{aero::StringValue{sv}};
    };

    // D3D11 publishing is an explicit per-dialog choice, not a remembered
    // project setting. Exercise real script dispatch with an invalid key.
    {
        CHECK_TRUE(invokeVoid(rootObj, "HostOpenBuildPublishModal"));
        session.StepFrame(0.016f);
        const auto keyBox = readObjMember(rootObj, "BuildBc1TerrainBox");
        CHECK_TRUE(keyBox.valid() && invokeStr(keyBox, "get_Text").empty());
        CHECK_TRUE(invokeVoid(keyBox, "set_Text", {strVal("textures/terrain/not-present.png")}));
        if (std::filesystem::is_regular_file(std::filesystem::path(AEROENGINE_BUILD_DIR) / "Release/aero_player.exe")) {
            CHECK_TRUE(invokeVoid(readObjMember(rootObj, "BuildOutputDirBox"), "set_Text", {strVal("build_test_bc1")}));
            CHECK_TRUE(invokeVoid(rootObj, "TriggerExecuteBuildPublish"));
            session.StepFrame(0.016f);
            CHECK_TRUE(readBoolMember(rootObj, "_bpHasResult") && !readBoolMember(rootObj, "_bpResultOk"));
            CHECK_TRUE(readStrMember(rootObj, "_bpResultSummary").find("not-present.png") != std::string::npos);
        }
        CHECK_TRUE(invokeVoid(rootObj, "HostCloseBuildPublishModal"));
        CHECK_TRUE(invokeVoid(rootObj, "HostOpenBuildPublishModal"));
        CHECK_TRUE(invokeStr(keyBox, "get_Text").empty());
        CHECK_TRUE(invokeVoid(rootObj, "HostCloseBuildPublishModal"));
        session.StepFrame(0.016f);
    }

    // 1. 5-slot dock topology: 6 persistent panes registered, debugger & profiler hidden by default
    const aero::ObjectRef mainDock = readObjMember(rootObj, "MainDock");
    CHECK_TRUE(mainDock.valid());
    CHECK_TRUE(invokeBool(mainDock, "HasPane", {strVal("hierarchy")}));
    CHECK_TRUE(invokeBool(mainDock, "HasPane", {strVal("project")}));
    CHECK_TRUE(invokeBool(mainDock, "HasPane", {strVal("document_stage")}));
    CHECK_TRUE(invokeBool(mainDock, "HasPane", {strVal("inspector")}));
    CHECK_TRUE(invokeBool(mainDock, "HasPane", {strVal("animation")}));
    CHECK_TRUE(invokeBool(mainDock, "HasPane", {strVal("diagnostics")}));
    CHECK_TRUE(!invokeBool(mainDock, "HasPane", {strVal("debugger")}));
    CHECK_TRUE(!invokeBool(mainDock, "HasPane", {strVal("profiler")}));

    // Legacy dock specs & layout migration + malformed spec rejection
    CHECK_TRUE(invokeBool(mainDock, "IsValidLayoutSpec", {strVal("aero-dock-v1:250,700,680")}));
    CHECK_TRUE(!invokeBool(mainDock, "IsValidLayoutSpec", {strVal("invalid-spec-garbage")}));
    CHECK_TRUE(!invokeBool(mainDock, "IsValidLayoutSpec", {strVal("aero-dock-v2:")}));
    {
        const std::filesystem::path legacyCfg = legacyCfgGuard.path / "m1_legacy_layout_test.cfg";
        {
            std::ofstream ofs(legacyCfg, std::ios::binary | std::ios::trunc);
            ofs << "aero-dock-v2:S(H,200,G(L,outliner,outliner,xaml_objects),S(H,750,S(V,700,G(C,viewport,viewport,xaml,script,agraph),G(B,console,console,validator,sequencer,debugger,profiler)),G(R,inspector,inspector)))";
        }
        CHECK_TRUE(session.RestoreDockLayout(legacyCfg));
        std::error_code ec;
        std::filesystem::remove(legacyCfg, ec);
        session.StepFrame(0.016f);
        CHECK_TRUE(invokeBool(mainDock, "HasPane", {strVal("hierarchy")}));
        CHECK_TRUE(invokeBool(mainDock, "HasPane", {strVal("document_stage")}));
    }

    // 2. Unified OpenDocumentTabs + Dirty Close Confirmation
    CHECK_TRUE(!session.OpenDocumentTabs().empty());
    CHECK_TRUE(!session.ActiveDocumentRelPath().empty());
    CHECK_TRUE(invokeInt(rootObj, "DocumentTabCount") >= 1);

    // 15 legacy focus_pane_* compatibility aliases + multi-kind document tabs
    CHECK_TRUE(session.ExecuteCommand("focus_pane_outliner"));
    CHECK_TRUE(session.ExecuteCommand("focus_pane_assets"));
    CHECK_TRUE(session.ExecuteCommand("focus_pane_console"));
    CHECK_TRUE(session.ExecuteCommand("focus_pane_validator"));
    CHECK_TRUE(session.ExecuteCommand("focus_pane_sequencer"));
    CHECK_TRUE(session.ExecuteCommand("focus_pane_inspector"));
    CHECK_TRUE(session.ExecuteCommand("focus_pane_history"));
    session.StepFrame(0.016f);
    CHECK_TRUE(invokeBool(rootObj, "IsUndoHistoryDialogOpen"));
    CHECK_TRUE(invokeVoid(rootObj, "HostCloseUndoHistoryDialog"));
    session.StepFrame(0.016f);

    // Dirty scene mutation -> close_document_tab prompts DirtyCloseConfirmPopup -> Don't Save closes
    CHECK_TRUE(session.ExecuteCommand("create_empty"));
    session.StepFrame(0.016f);
    std::string sceneTabPath;
    for (const auto& tab : session.OpenDocumentTabs()) {
        if (tab.assetKind == DocumentAssetKind::Scene) {
            sceneTabPath = tab.relPath;
            break;
        }
    }
    CHECK_TRUE(!sceneTabPath.empty());
    if (session.OpenDocumentTabs().size() < 2u) {
        CHECK_TRUE(session.ExecuteCommand("focus_pane_script"));
        CHECK_TRUE(session.ExecuteCommand("focus_pane_viewport"));
    }
    const std::size_t tabsBeforeClose = session.OpenDocumentTabs().size();
    {
        EditorCommandPayload closePl{};
        closePl.assetPath = sceneTabPath;
        closePl.textPayload = sceneTabPath;
        CHECK_TRUE(session.ExecuteCommand("close_document_tab", closePl));
        session.StepFrame(0.016f);
        CHECK_TRUE(invokeBool(readObjMember(rootObj, "DirtyCloseConfirmPopup"), "get_IsOpen"));

        EditorCommandPayload confirmPl{};
        confirmPl.assetPath = sceneTabPath;
        confirmPl.textPayload = "discard";
        CHECK_TRUE(session.ExecuteCommand("confirm_close_dirty_document", confirmPl));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.OpenDocumentTabs().size() + 1u == tabsBeforeClose);
    }

    // Reopen scene via focus_pane_viewport / open_asset
    CHECK_TRUE(session.ExecuteCommand("focus_pane_viewport"));
    session.StepFrame(0.016f);

    // 3. Tilemap Brushes contextual Inspector card on tests/fixtures/tilemap_session (GroundTilemap id=2 vs PlayerHero id=3)
    auto hasCustomHost = [&](const char* cid) -> bool {
        aero::UnifiedValue out{};
        std::vector<aero::UnifiedValue> argv{aero::UnifiedValue{aero::StringValue{std::string_view{cid}}}};
        bool bv = false;
        return host.InvokeScriptMethod(rootObj, "HasCustomHostContent", argv, &out) && out.tryGetBool(bv) && bv;
    };
    session.SelectEntity(2u); // GroundTilemap
    session.StepFrame(0.016f);
    CHECK_TRUE(hasCustomHost("tilemap_brushes_card"));
    CHECK_TRUE(!invokeBool(mainDock, "HasPane", {strVal("tilemap_palette")}));
    session.SelectEntity(3u); // PlayerHero
    session.StepFrame(0.016f);
    CHECK_TRUE(!hasCustomHost("tilemap_brushes_card"));
    CHECK_TRUE(!session.IsTilemapDrawerOpen());
    CHECK_TRUE(!invokeBool(rootObj, "IsTilemapDrawerVisible"));

    // 4. In-Place Play + Split Game View + On-Demand Debugger/Profiler
    CHECK_TRUE(session.ExecuteCommand("play"));
    session.StepFrame(0.016f);
    CHECK_TRUE(invokeBool(rootObj, "IsInPlacePlayActive"));
    CHECK_TRUE(session.ExecuteCommand("toggle_split_game_view"));
    session.StepFrame(0.016f);
    CHECK_TRUE(session.IsSplitGameViewEnabled());
    CHECK_TRUE(invokeBool(rootObj, "IsSplitGameViewActive"));

    const auto outlinerHeader = [&] {
        aero::UnifiedValue header{};
        if (!host.InvokeScriptMethod(
                rootObj, "OutlinerRowHeaderForEntity", {aero::UnifiedValue{std::int64_t{3}}}, &header)) {
            return aero::ObjectRef{};
        }
        const auto* ref = std::get_if<aero::ObjectRef>(&header);
        return ref ? *ref : aero::ObjectRef{};
    };
    const auto playHeader = outlinerHeader();
    CHECK_TRUE(playHeader.valid());
    const auto retainedPlayHeader = host.Domains().uiHeap().retain(playHeader);
    CHECK_TRUE(session.ExecuteCommand("stop"));
    session.StepFrame(0.016f);
    CHECK_TRUE(!invokeBool(rootObj, "IsInPlacePlayActive"));
    CHECK_TRUE(invokeBool(playHeader, "get_IsDisposed"));
    const auto editHeader = outlinerHeader();
    CHECK_TRUE(editHeader.valid() && editHeader != playHeader);
    CHECK_TRUE(!invokeBool(editHeader, "get_IsDisposed"));

    // Play auto-revealed profiler in bottom deck; toggle_profiler_tab toggles it off then back on
    CHECK_TRUE(invokeBool(mainDock, "HasPane", {strVal("profiler")}));
    CHECK_TRUE(session.ExecuteCommand("toggle_profiler_tab"));
    session.StepFrame(0.016f);
    CHECK_TRUE(!invokeBool(mainDock, "HasPane", {strVal("profiler")}));
    CHECK_TRUE(session.ExecuteCommand("toggle_profiler_tab"));
    session.StepFrame(0.016f);
    CHECK_TRUE(invokeBool(mainDock, "HasPane", {strVal("profiler")}));

    CHECK_TRUE(session.ExecuteCommand("toggle_debugger_tab"));
    session.StepFrame(0.016f);
    CHECK_TRUE(invokeBool(mainDock, "HasPane", {strVal("debugger")}));

    // 5. Regression checks for M1 Iteration 2 (Bugs 1-5 + UI '+' popup + Breakpoint StepFrame auto-reveal)
    // 5A. Bug 2 & Bug 1 (.rs): Clearing active .rs to "" is detected as dirty, and discarding never resurrects edits on reopen
    {
        EditorCommandPayload openScr{};
        openScr.assetPath = "scripts/Player2D.rs";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openScr));
        session.StepFrame(0.016f);
        const std::string origCode = invokeStr(rootObj, "HostGetScriptBuffer");
        CHECK_TRUE(!origCode.empty());

        // Clear to empty ("") -> must be detected as dirty by close_document_tab
        CHECK_TRUE(invokeVoid(rootObj, "HostSetScriptBuffer", {strVal("")}));
        session.StepFrame(0.016f);
        EditorCommandPayload closeScr{};
        closeScr.assetPath = "scripts/Player2D.rs";
        closeScr.textPayload = "scripts/Player2D.rs";
        CHECK_TRUE(session.ExecuteCommand("close_document_tab", closeScr));
        session.StepFrame(0.016f);
        CHECK_TRUE(invokeBool(readObjMember(rootObj, "DirtyCloseConfirmPopup"), "get_IsOpen"));

        EditorCommandPayload discardScr{};
        discardScr.assetPath = "scripts/Player2D.rs";
        discardScr.extras["action"] = "discard";
        CHECK_TRUE(session.ExecuteCommand("confirm_close_dirty_document", discardScr));
        session.StepFrame(0.016f);
        CHECK_TRUE(!invokeBool(readObjMember(rootObj, "DirtyCloseConfirmPopup"), "get_IsOpen"));

        // Reopen -> must restore saved baseline, NOT ""
        CHECK_TRUE(session.ExecuteCommand("open_asset", openScr));
        session.StepFrame(0.016f);
        CHECK_TRUE(invokeStr(rootObj, "HostGetScriptBuffer") == origCode);

        // Edit to sentinel, close with discard while switching to non-script tab, reopen -> must NOT resurrect sentinel
        const std::string sentinel = origCode + "\n// DIRTY_SCRIPT_SENTINEL_R2\n";
        CHECK_TRUE(invokeVoid(rootObj, "HostSetScriptBuffer", {strVal(sentinel)}));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.ExecuteCommand("close_document_tab", closeScr));
        session.StepFrame(0.016f);
        CHECK_TRUE(invokeBool(readObjMember(rootObj, "DirtyCloseConfirmPopup"), "get_IsOpen"));
        CHECK_TRUE(session.ExecuteCommand("confirm_close_dirty_document", discardScr));
        session.StepFrame(0.016f);
        CHECK_TRUE(!invokeBool(readObjMember(rootObj, "DirtyCloseConfirmPopup"), "get_IsOpen"));

        CHECK_TRUE(session.ExecuteCommand("open_asset", openScr));
        session.StepFrame(0.016f);
        const std::string reopenedCode = invokeStr(rootObj, "HostGetScriptBuffer");
        CHECK_TRUE(reopenedCode.find("DIRTY_SCRIPT_SENTINEL_R2") == std::string::npos);
        CHECK_TRUE(reopenedCode == origCode);
    }

    // 5B. Bug 1 (.xaml): Discarding dirty .xaml ("Don't Save") never resurrects edits on reopen
    {
        EditorCommandPayload openXaml{};
        openXaml.assetPath = "ui/HudOverlay.xaml";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openXaml));
        session.StepFrame(0.016f);
        const std::string origXaml = session.XamlController().SourceText();
        CHECK_TRUE(!origXaml.empty());

        const std::string dirtyXaml =
            "<Grid xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
            "      xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\">\n"
            "    <TextBlock Text=\"DIRTY_XAML_SENTINEL_R2\" />\n"
            "</Grid>\n";
        EditorCommandPayload editXaml{};
        editXaml.xamlPayload = dirtyXaml;
        editXaml.textPayload = dirtyXaml;
        CHECK_TRUE(session.ExecuteCommand("xaml_live_edit_source", editXaml));
        session.StepFrame(0.016f);

        EditorCommandPayload closeXaml{};
        closeXaml.assetPath = "ui/HudOverlay.xaml";
        closeXaml.textPayload = "ui/HudOverlay.xaml";
        CHECK_TRUE(session.ExecuteCommand("close_document_tab", closeXaml));
        session.StepFrame(0.016f);
        CHECK_TRUE(invokeBool(readObjMember(rootObj, "DirtyCloseConfirmPopup"), "get_IsOpen"));

        EditorCommandPayload discardXaml{};
        discardXaml.assetPath = "ui/HudOverlay.xaml";
        discardXaml.extras["action"] = "discard";
        CHECK_TRUE(session.ExecuteCommand("confirm_close_dirty_document", discardXaml));
        session.StepFrame(0.016f);
        CHECK_TRUE(!invokeBool(readObjMember(rootObj, "DirtyCloseConfirmPopup"), "get_IsOpen"));

        // Reopen -> must NOT contain DIRTY_XAML_SENTINEL_R2
        CHECK_TRUE(session.ExecuteCommand("open_asset", openXaml));
        session.StepFrame(0.016f);
        const std::string reopenedXaml = session.XamlController().SourceText();
        CHECK_TRUE(reopenedXaml.find("DIRTY_XAML_SENTINEL_R2") == std::string::npos);
        CHECK_TRUE(reopenedXaml == origXaml);
    }

    // 5C. Bug 4: play -> popout_game_view -> stop closes/redocks game_viewport tear-off window
    {
        CHECK_TRUE(session.ExecuteCommand("play"));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.ExecuteCommand("popout_game_view"));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.TearOffManager().IsPaneTornOff("game_viewport"));
        CHECK_TRUE(session.ExecuteCommand("stop"));
        session.StepFrame(0.016f);
        CHECK_TRUE(!session.TearOffManager().IsPaneTornOff("game_viewport"));
        CHECK_TRUE(!invokeBool(rootObj, "IsInPlacePlayActive"));
    }

    // 5D. Bug 5: focus_pane_tilemap_palette focuses Inspector for Tilemap entities and never leaves stale bottom drawer open
    {
        CHECK_TRUE(session.ExecuteCommand("focus_pane_viewport"));
        session.StepFrame(0.016f);
        session.SelectEntity(3u); // PlayerHero (non-Tilemap)
        session.StepFrame(0.016f);
        CHECK_TRUE(session.ExecuteCommand("focus_pane_tilemap_palette"));
        session.StepFrame(0.016f);
        CHECK_TRUE(!session.IsTilemapDrawerOpen());
        CHECK_TRUE(!invokeBool(rootObj, "IsTilemapDrawerVisible"));
        CHECK_TRUE(!hasCustomHost("tilemap_brushes_card"));

        session.SelectEntity(2u); // GroundTilemap (has Tilemap2D)
        session.StepFrame(0.016f);
        CHECK_TRUE(hasCustomHost("tilemap_brushes_card"));
        CHECK_TRUE(session.ExecuteCommand("focus_pane_tilemap_palette"));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.IsTilemapDrawerOpen() == invokeBool(rootObj, "IsTilemapDrawerVisible"));
        CHECK_TRUE(!invokeBool(mainDock, "HasPane", {strVal("tilemap_palette")}));
    }

    // 5E. Clicking '+' (_btnNewDocTab) opens the new-asset ContextMenu (_newDocTabMenu)
    {
        const aero::ObjectRef plusBtn = readObjMember(rootObj, "_btnNewDocTab");
        CHECK_TRUE(plusBtn.valid());
        aero::UnifiedValue btnNhVal{};
        CHECK_TRUE(host.ReadScriptMember(plusBtn, "__nativeHandle", btnNhVal));
        aero::NativeHandle btnNh{};
        CHECK_TRUE(btnNhVal.tryGetNativeHandle(btnNh));
        const aero::VisualNodeId btnNode = host.World().ResolveHandle(btnNh);
        CHECK_TRUE(btnNode.IsValid());
        const float bx = host.World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::ViewportX) +
                         host.World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::Width) * 0.5f;
        const float by = host.World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::ViewportY) +
                         host.World().GetLayoutRectScalar(btnNode, aero::VisualLayoutRectQuery::Height) * 0.5f;
        host.InjectClick(bx, by, aero::PointerButton::Left);
        session.StepFrame(0.016f);
        const aero::ObjectRef newMenu = readObjMember(rootObj, "_newDocTabMenu");
        CHECK_TRUE(newMenu.valid());
        CHECK_TRUE(invokeBool(newMenu, "get_IsOpen"));
        host.InjectClick(bx, by, aero::PointerButton::Left);
        session.StepFrame(0.016f);
        CHECK_TRUE(!invokeBool(newMenu, "get_IsOpen"));
    }

    // 5F. Breakpoint hit during Play auto-reveals 'debugger' bottom-deck tab on StepFrame()
    {
        EditorCommandPayload openScr{};
        openScr.assetPath = "scripts/Player2D.rs";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openScr));
        session.StepFrame(0.016f);

        EditorCommandPayload bpPl{};
        bpPl.breakpointLine = 11;
        CHECK_TRUE(session.ExecuteCommand("dbg_toggle_breakpoint", bpPl));
        session.StepFrame(0.016f);
        if (invokeBool(mainDock, "HasPane", {strVal("debugger")})) {
            CHECK_TRUE(session.ExecuteCommand("toggle_debugger_tab"));
            session.StepFrame(0.016f);
        }
        CHECK_TRUE(!invokeBool(mainDock, "HasPane", {strVal("debugger")}));

        CHECK_TRUE(session.ExecuteCommand("play"));
        auto* vm = session.UiPreviewRunner().SandboxScriptVm();
        CHECK_TRUE(vm != nullptr);
        std::string playerTypeName = "Platformer::Player2D";
        for (const auto& tn : session.UiPreviewRunner().AvailableScriptTypes()) {
            if (tn.find("Player2D") != std::string::npos) {
                playerTypeName = tn;
                break;
            }
        }
        const auto pType = vm->findType(playerTypeName);
        CHECK_TRUE(pType.has_value());
        const auto pMethod = vm->findMethod(*pType, "OnStart", 0u);
        CHECK_TRUE(pMethod.has_value());
        realscript::runtime::RuntimeError ctorErr{};
        auto pInst = vm->createObject(*pType, {}, ctorErr);
        CHECK_TRUE(pInst.has_value());
        const std::uint64_t stopsBefore = session.DebuggerStopCount();
        (void)vm->invoke(*pInst, *pMethod, {});
        CHECK_TRUE(session.DebuggerStopCount() > stopsBefore);

        session.StepFrame(0.016f);
        CHECK_TRUE(invokeBool(mainDock, "HasPane", {strVal("debugger")}));
        CHECK_TRUE(session.ExecuteCommand("stop"));
        CHECK_TRUE(session.ExecuteCommand("dbg_toggle_breakpoint", bpPl));
        session.StepFrame(0.016f);
    }

    // 5G. Bug 3: Closing the last document tab resets stage to 'empty', hierarchy to 'empty', and !IsActiveSceneDirty()
    {
        EditorCommandPayload openScene{};
        openScene.assetPath = "scenes/Level1.ascene";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openScene));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.ExecuteCommand("create_empty"));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.IsActiveSceneDirty());

        for (int guard = 0; guard < 16 && !session.OpenDocumentTabs().empty(); ++guard) {
            const std::string rel = session.OpenDocumentTabs().front().relPath;
            EditorCommandPayload closePl{};
            closePl.assetPath = rel;
            closePl.textPayload = rel;
            CHECK_TRUE(session.ExecuteCommand("close_document_tab", closePl));
            session.StepFrame(0.016f);
            if (invokeBool(readObjMember(rootObj, "DirtyCloseConfirmPopup"), "get_IsOpen")) {
                EditorCommandPayload discardPl{};
                discardPl.assetPath = rel;
                discardPl.extras["action"] = "discard";
                CHECK_TRUE(session.ExecuteCommand("confirm_close_dirty_document", discardPl));
                session.StepFrame(0.016f);
            }
        }
        CHECK_TRUE(session.OpenDocumentTabs().empty());
        CHECK_TRUE(!session.IsActiveSceneDirty());
        CHECK_TRUE(session.SchemaDoc().NodeCount() == 0u);
        CHECK_TRUE(readStrMember(rootObj, "_activeStageDocKind") == "empty");
        CHECK_TRUE(readStrMember(rootObj, "_hierarchyMode") == "empty");
    }

    // 5H. Bug 6: Discarding a dirty .ascene tab while another tab remains open resets scene state & never resurrects edits
    {
        EditorCommandPayload openScr{};
        openScr.assetPath = "scripts/Player2D.rs";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openScr));
        EditorCommandPayload openScene{};
        openScene.assetPath = "scenes/Level1.ascene";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openScene));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.OpenDocumentTabs().size() >= 2u);
        CHECK_TRUE(session.SchemaDoc().NodeCount() == 4u);
        CHECK_TRUE(!session.IsActiveSceneDirty());

        CHECK_TRUE(session.ExecuteCommand("create_empty"));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.SchemaDoc().NodeCount() == 5u);
        CHECK_TRUE(session.IsActiveSceneDirty());

        EditorCommandPayload closeScene{};
        closeScene.assetPath = "scenes/Level1.ascene";
        closeScene.textPayload = "scenes/Level1.ascene";
        CHECK_TRUE(session.ExecuteCommand("close_document_tab", closeScene));
        session.StepFrame(0.016f);
        CHECK_TRUE(invokeBool(readObjMember(rootObj, "DirtyCloseConfirmPopup"), "get_IsOpen"));

        EditorCommandPayload discardScene{};
        discardScene.assetPath = "scenes/Level1.ascene";
        discardScene.extras["action"] = "discard";
        CHECK_TRUE(session.ExecuteCommand("confirm_close_dirty_document", discardScene));
        session.StepFrame(0.016f);
        CHECK_TRUE(!invokeBool(readObjMember(rootObj, "DirtyCloseConfirmPopup"), "get_IsOpen"));
        CHECK_TRUE(!session.IsActiveSceneDirty());
        CHECK_TRUE(session.SchemaDoc().NodeCount() == 0u);
        CHECK_TRUE(session.ActiveScenePath().empty());
        CHECK_TRUE(readStrMember(rootObj, "_activeStageDocPath") == "scripts/Player2D.rs");

        // Reopen via focus_pane_viewport -> must load clean 4-node scene from disk, NOT discarded 5-node scene
        CHECK_TRUE(session.ExecuteCommand("focus_pane_viewport"));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.SchemaDoc().NodeCount() == 4u);
        CHECK_TRUE(!session.IsActiveSceneDirty());
    }

    // 5I. Bug 7: confirm_close_dirty_document with action="cancel" closes modal and keeps dirty tab & edits open
    {
        EditorCommandPayload openScr{};
        openScr.assetPath = "scripts/Player2D.rs";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openScr));
        session.StepFrame(0.016f);
        const std::string origCode = invokeStr(rootObj, "HostGetScriptBuffer");
        const std::string editedCode = origCode + "\n// CANCEL_KEEP_OPEN_SENTINEL\n";
        CHECK_TRUE(invokeVoid(rootObj, "HostSetScriptBuffer", {strVal(editedCode)}));
        session.StepFrame(0.016f);

        EditorCommandPayload closeScr{};
        closeScr.assetPath = "scripts/Player2D.rs";
        closeScr.textPayload = "scripts/Player2D.rs";
        CHECK_TRUE(session.ExecuteCommand("close_document_tab", closeScr));
        session.StepFrame(0.016f);
        CHECK_TRUE(invokeBool(readObjMember(rootObj, "DirtyCloseConfirmPopup"), "get_IsOpen"));

        EditorCommandPayload cancelPl{};
        cancelPl.assetPath = "scripts/Player2D.rs";
        cancelPl.extras["action"] = "cancel";
        CHECK_TRUE(session.ExecuteCommand("confirm_close_dirty_document", cancelPl));
        session.StepFrame(0.016f);
        CHECK_TRUE(!invokeBool(readObjMember(rootObj, "DirtyCloseConfirmPopup"), "get_IsOpen"));
        bool stillOpenAndDirty = false;
        for (const auto& tab : session.OpenDocumentTabs()) {
            if (tab.relPath == "scripts/Player2D.rs") {
                stillOpenAndDirty = tab.isDirty;
                break;
            }
        }
        CHECK_TRUE(stillOpenAndDirty);
        CHECK_TRUE(invokeStr(rootObj, "HostGetScriptBuffer").find("CANCEL_KEEP_OPEN_SENTINEL") != std::string::npos);

        // Clean up by discarding the temporary edit
        EditorCommandPayload discardScr{};
        discardScr.assetPath = "scripts/Player2D.rs";
        discardScr.extras["action"] = "discard";
        CHECK_TRUE(session.ExecuteCommand("confirm_close_dirty_document", discardScr));
        session.StepFrame(0.016f);
    }

    // 5J. LF returned by the editor is not a change to CRLF source.
    {
        EditorCommandPayload openScript{};
        openScript.assetPath = "scripts/LineEndingsRegression.rs";
        auto isClean = [&] {
            for (const auto& tab : session.OpenDocumentTabs()) {
                if (tab.relPath == openScript.assetPath) return !tab.isDirty;
            }
            return false;
        };
        CHECK_TRUE(session.ExecuteCommand("open_asset", openScript));
        session.StepFrame(0.016f);
        CHECK_TRUE(isClean());

        const std::string editorSource = "// @aero-asset guid=39c60875-b536-4e39-9af2-1c076d9c8734\n// Original Windows source\n// Keep blank line below\n\n";
        // Exercise the representation mismatch even on backends which
        // preserve CRLF when HostSetScriptBuffer loads the document.
        CHECK_TRUE(invokeVoid(rootObj, "HostSetScriptBuffer", {strVal(editorSource + "\n")}));
        CHECK_TRUE(session.ExecuteCommand("close_document_tab", openScript));
        session.StepFrame(0.016f);
        CHECK_TRUE(invokeBool(readObjMember(rootObj, "DirtyCloseConfirmPopup"), "get_IsOpen"));
        EditorCommandPayload cancelClose = openScript;
        cancelClose.extras["action"] = "cancel";
        CHECK_TRUE(session.ExecuteCommand("confirm_close_dirty_document", cancelClose));
        session.StepFrame(0.016f);
        CHECK_TRUE(invokeStr(rootObj, "HostGetScriptBuffer") == editorSource + "\n");

        CHECK_TRUE(invokeVoid(rootObj, "HostSetScriptBuffer", {strVal(editorSource)}));
        CHECK_TRUE(session.ExecuteCommand("close_document_tab", openScript));
        session.StepFrame(0.016f);
        CHECK_TRUE(!invokeBool(readObjMember(rootObj, "DirtyCloseConfirmPopup"), "get_IsOpen"));
        for (const auto& tab : session.OpenDocumentTabs()) {
            CHECK_TRUE(tab.relPath != openScript.assetPath);
        }
        std::ifstream saved(crlfScript, std::ios::binary);
        const std::string savedBytes((std::istreambuf_iterator<char>(saved)), std::istreambuf_iterator<char>());
        CHECK_TRUE(savedBytes == crlfSource);
    }

    std::cout << "[PASS] TestM1UnifiedWorkbenchPhase1 passed.\n";
    return 0;
}

int TestM2UnifiedAnimationAndAmobDecoupling() {
    using namespace aero_studio;

    std::error_code ec;
    const ScopedTempDir m2ProjGuard("m2_e2e");
    const ScopedTempDir m2Proj2Guard("m2_e2e_proj2");
    const auto& m2Proj = m2ProjGuard.path;
    const auto srcProj = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/xaml_binding";
    std::filesystem::copy(srcProj, m2Proj, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
    CHECK_TRUE(!ec);
    CHECK_TRUE(SeedBlankAmobInTempWorkspace(m2Proj));
    {
        std::ofstream appXaml(m2Proj / "ui/App.xaml", std::ios::trunc);
        appXaml << "<Application xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
                   "             xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\">\n"
                   "    <Application.Resources>\n"
                   "        <SolidColorBrush x:Key=\"M2PrimaryAccentBrush\" Color=\"#FF38BDF8\"/>\n"
                   "        <SolidColorBrush x:Key=\"M2SurfaceCardBrush\" Color=\"#FF1E293B\"/>\n"
                   "    </Application.Resources>\n"
                   "</Application>\n";
    }

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 900u;

    StudioWorkbenchSession session(cfg);
    std::string initErr;
    if (!session.InitializeUI(&initErr)) {
        std::cerr << "[FAIL] M2 InitializeUI failed: " << initErr << "\n";
        return 1;
    }

    std::string openErr;
    if (!session.OpenProject(m2Proj, &openErr)) {
        std::cerr << "[FAIL] M2 OpenProject failed: " << openErr << "\n";
        return 1;
    }
    session.StepFrame(0.016f);

    auto& host = session.AppHost();
    const aero::ObjectRef rootObj = host.RootScriptObject();
    CHECK_TRUE(rootObj.valid());

    auto readObjMember = [&](const aero::ObjectRef& obj, const char* name) -> aero::ObjectRef {
        aero::UnifiedValue v{};
        if (!host.ReadScriptMember(obj, name, v)) return {};
        if (const auto* r = std::get_if<aero::rs_rt::ObjectRef>(&v)) return *r;
        return {};
    };
    auto readStrValue = [&](const aero::UnifiedValue& v) -> std::string {
        auto extractDirect = [&](const aero::UnifiedValue& u) -> std::string {
            if (const auto* sv = std::get_if<aero::StringValue>(&u)) return sv->str();
            if (const auto* sp = std::get_if<std::string>(&u)) return *sp;
            if (const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&u);
                ref && ref->valid() && ref->kind == aero::rs_rt::ObjectKind::String) {
                if (const auto sv = host.Domains().stringViewAcrossDomains(*ref)) {
                    return std::string(*sv);
                }
            }
            return {};
        };
        std::string direct = extractDirect(v);
        if (!direct.empty()) return direct;
        if (const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&v);
            ref && ref->valid() && ref->kind != aero::rs_rt::ObjectKind::String) {
            aero::UnifiedValue inner{};
            if (host.InvokeScriptMethod(*ref, "get_Value", {}, &inner)) {
                std::string s = extractDirect(inner);
                if (!s.empty()) return s;
            }
            if (host.ReadScriptMember(*ref, "_value", inner)) {
                return extractDirect(inner);
            }
        }
        return {};
    };
    auto readStrMember = [&](const aero::ObjectRef& obj, const char* name) -> std::string {
        aero::UnifiedValue v{};
        if (!host.ReadScriptMember(obj, name, v)) return {};
        return readStrValue(v);
    };
    auto invokeStr = [&](const aero::ObjectRef& obj, const char* method, std::initializer_list<aero::UnifiedValue> args = {}) -> std::string {
        aero::UnifiedValue out{};
        std::vector<aero::UnifiedValue> argv(args);
        if (!host.InvokeScriptMethod(obj, method, argv, &out)) return {};
        return readStrValue(out);
    };
    auto invokeInt = [&](const aero::ObjectRef& obj, const char* method, std::initializer_list<aero::UnifiedValue> args = {}) -> std::int64_t {
        aero::UnifiedValue out{};
        std::vector<aero::UnifiedValue> argv(args);
        if (!host.InvokeScriptMethod(obj, method, argv, &out)) return -1;
        if (const auto* iv = std::get_if<std::int64_t>(&out)) return *iv;
        if (const auto* dv = std::get_if<double>(&out)) return static_cast<std::int64_t>(*dv);
        return -1;
    };
    auto readPanelChildCount = [&](const char* member) -> std::int64_t {
        const auto obj = readObjMember(rootObj, member);
        if (!obj.valid()) return -1;
        return invokeInt(obj, "ChildCount");
    };
    auto getVis = [&](const char* memberName) -> std::int64_t {
        const auto obj = readObjMember(rootObj, memberName);
        if (!obj.valid()) return -1;
        aero::UnifiedValue nhVal{};
        aero::NativeHandle nh{};
        if (!host.ReadScriptMember(obj, "__nativeHandle", nhVal) || !nhVal.tryGetNativeHandle(nh)) {
            return -1;
        }
        const auto nid = host.World().ResolveHandle(nh);
        if (!nid.IsValid() || !host.World().IsAlive(nid)) return -1;
        const auto* vn = host.World().GetNode(nid);
        if (!vn) return -1;
        return static_cast<std::int64_t>(vn->layout.visibility);
    };
    auto strVal = [](std::string_view sv) {
        return aero::UnifiedValue{aero::StringValue{sv}};
    };
    auto intVal = [](std::int64_t iv) {
        return aero::UnifiedValue{iv};
    };
    auto clickUiMember = [&](const char* memberName) -> bool {
        const auto obj = readObjMember(rootObj, memberName);
        if (!obj.valid()) return false;
        aero::UnifiedValue nhVal{};
        if (!host.ReadScriptMember(obj, "__nativeHandle", nhVal)) return false;
        aero::NativeHandle nh{};
        if (!nhVal.tryGetNativeHandle(nh)) return false;
        const auto vn = host.World().ResolveHandle(nh);
        if (!vn.IsValid()) return false;
        const float w = host.World().GetLayoutRectScalar(vn, aero::VisualLayoutRectQuery::Width);
        const float h = host.World().GetLayoutRectScalar(vn, aero::VisualLayoutRectQuery::Height);
        if (w <= 1.0f || h <= 1.0f) return false;
        const float cx = host.World().GetLayoutRectScalar(vn, aero::VisualLayoutRectQuery::ViewportX) + w * 0.5f;
        const float cy = host.World().GetLayoutRectScalar(vn, aero::VisualLayoutRectQuery::ViewportY) + h * 0.5f;
        host.InjectClick(cx, cy, aero::PointerButton::Left);
        session.StepFrame(0.016f);
        return true;
    };
    auto activeTabIsDirty = [&]() -> bool {
        for (const auto& t : session.OpenDocumentTabs()) {
            if (t.relPath == session.ActiveDocumentRelPath()) {
                return t.isDirty;
            }
        }
        return false;
    };

    const std::int64_t kVisVisible = static_cast<std::int64_t>(aero::Visibility::Visible);
    const std::int64_t kVisCollapsed = static_cast<std::int64_t>(aero::Visibility::Collapsed);

    // F5: XAML Resources populated immediately on OpenProject before opening any .xaml tab
    CHECK_TRUE(session.XamlTemplatesAndResources().ResourceIndex().Entries().size() >= 2u);
    CHECK_TRUE(readPanelChildCount("_projectResourcesList") >= 2);
    CHECK_TRUE(host.InvokeScriptMethod(rootObj, "SetProjectBrowserMode", {strVal("resources")}, nullptr));
    CHECK_TRUE(readStrMember(rootObj, "_projectBrowserMode") == "resources");
    CHECK_TRUE(getVis("_projectResourcesScroll") == kVisVisible);

    // M2-A & M2-B: Open .amob -> dedicated PaneRootMotionStage ("viewport://motion_main") + isolated Motion Hierarchy
    {
        EditorCommandPayload openMob{};
        openMob.assetPath = "animations/NewMotion1.amob";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openMob));
        session.StepFrame(0.016f);

        CHECK_TRUE(getVis("PaneRootMotionStage") == kVisVisible);
        CHECK_TRUE(getVis("PaneRootViewport") == kVisCollapsed);
        CHECK_TRUE(getVis("PaneRootGraph") == kVisCollapsed);
        CHECK_TRUE(getVis("PaneRootSequencerStage") == kVisCollapsed);

        const auto motionVp = readObjMember(rootObj, "MotionViewport");
        const auto sceneVp = readObjMember(rootObj, "SceneViewport");
        CHECK_TRUE(motionVp.valid() && sceneVp.valid());
        CHECK_TRUE(invokeStr(motionVp, "get_TextureUri") == "viewport://motion_main");
        CHECK_TRUE(invokeStr(sceneVp, "get_TextureUri") == "viewport://scene_main");

        // Motion Viewport pointer path populates LastMotionGizmos without hijacking Scene/Plugin gizmos
        EditorCommandPayload mDown{};
        mDown.pointerX = 0.5f;
        mDown.pointerY = 0.5f;
        mDown.button = 0;
        mDown.SetExtraBool("hasPointer", true);
        CHECK_TRUE(session.ExecuteCommand("motion_viewport_pointer_down", mDown));
        CHECK_TRUE(session.ExecuteCommand("motion_viewport_pointer_up", mDown));
        session.StepFrame(0.016f);
        CHECK_TRUE(!session.LastMotionGizmos().commands.empty());

        // M2-B: .amob Hierarchy is isolated from ECS Outliner
        CHECK_TRUE(getVis("_hierarchyMotionView") == kVisVisible);
        CHECK_TRUE(getVis("PaneRootOutliner") == kVisCollapsed);
        CHECK_TRUE(readPanelChildCount("_motionHierList") > 0);

        // M2-C (.amob Animation Deck): SM Graph left + Timeline + Easing + Spring
        CHECK_TRUE(invokeStr(rootObj, "HostGetBottomActivePaneId") == "animation");
        CHECK_TRUE(getVis("_animTimelineActiveGrid") == kVisVisible);
        CHECK_TRUE(getVis("_animLeftHost") == kVisVisible);
        CHECK_TRUE(getVis("_btnAnimClipSwitch") == kVisVisible);
        CHECK_TRUE(getVis("_animSpringPanel") == kVisVisible);

        const auto tracks = session.MotionEditor().GetClipTracks(session.MotionEditor().ActiveClipIndex());
        CHECK_TRUE(!tracks.empty());
        const auto keys = session.MotionEditor().GetTrackKeyframes(tracks[0].globalIndex);
        CHECK_TRUE(!keys.empty());
        {
            EditorCommandPayload easeP{};
            easeP.SetExtraInt("keyframeGlobalIndex", keys[0].globalIndex);
            easeP.SetExtraInt("interpKind", 2);
            easeP.SetExtraDouble("p0", 0.34);
            easeP.SetExtraDouble("p1", 1.32);
            easeP.SetExtraDouble("p2", 0.64);
            easeP.SetExtraDouble("p3", 1.00);
            CHECK_TRUE(session.ExecuteCommand("motion_set_keyframe_easing", easeP));
            const auto keysAfter = session.MotionEditor().GetTrackKeyframes(tracks[0].globalIndex);
            CHECK_TRUE(std::fabs(keysAfter[0].p1 - 1.32f) < 1e-3f);
            // Active tab isDirty must update immediately without needing a tab switch
            CHECK_TRUE(activeTabIsDirty());
        }
        {
            EditorCommandPayload sprP{};
            sprP.SetExtraInt("trackGlobalIndex", tracks[0].globalIndex);
            sprP.SetExtraDouble("stiffness", 190.0);
            sprP.SetExtraDouble("damping", 17.5);
            sprP.SetExtraDouble("mass", 1.3);
            CHECK_TRUE(session.ExecuteCommand("motion_patch_track_spring", sprP));
            const auto tracksAfter = session.MotionEditor().GetClipTracks(session.MotionEditor().ActiveClipIndex());
            CHECK_TRUE(std::fabs(tracksAfter[0].springStiffness - 190.0f) < 1e-3f);
            CHECK_TRUE(std::fabs(tracksAfter[0].springDamping - 17.5f) < 1e-3f);
        }

        // M2-R2 RealScript UI click wiring for Motion Hierarchy (+Bone, +IK, Del), Timeline (+Key, Del Key, REC, Scrub, Linear), Validation & Zoom
        {
            const std::size_t nodesBefore = session.MotionEditor().GetNodes().size();
            CHECK_TRUE(clickUiMember("_btnMHierAddBone"));
            const auto nodesAfterBone = session.MotionEditor().GetNodes();
            CHECK_TRUE(nodesAfterBone.size() == nodesBefore + 1u);
            CHECK_TRUE(nodesAfterBone.back().kind == 1u); // Bone = 1
            CHECK_TRUE(session.MotionEditor().SelectedNodeIndex() == nodesAfterBone.back().index);

            CHECK_TRUE(clickUiMember("_btnMHierAddIk"));
            const auto ikTargets = session.MotionEditor().GetIkTargetNodeIndices();
            CHECK_TRUE(!ikTargets.empty());
            CHECK_TRUE(session.MotionEditor().IsIkConstrainedOrTarget(ikTargets.back()));

            const std::size_t nodesBeforeDel = session.MotionEditor().GetNodes().size();
            CHECK_TRUE(clickUiMember("_btnMHierDelete"));
            CHECK_TRUE(session.MotionEditor().GetNodes().size() == nodesBeforeDel - 1u);
            CHECK_TRUE(session.ExecuteCommand("undo"));
            CHECK_TRUE(session.MotionEditor().GetNodes().size() == nodesBeforeDel);

            EditorCommandPayload delRootP{};
            delRootP.SetExtraInt("nodeIndex", 0);
            CHECK_TRUE(!session.ExecuteCommand("motion_delete_node", delRootP));

            // Motion Auto-Key REC toggle + node patch auto-key
            CHECK_TRUE(!session.MotionEditor().IsAutoKeyEnabled());
            CHECK_TRUE(clickUiMember("_btnAnimRec"));
            CHECK_TRUE(session.MotionEditor().IsAutoKeyEnabled());
            const std::uint32_t keysBeforeAutoKey = session.MotionEditor().GetSummary().keyframeCount;
            CHECK_TRUE(host.InvokeScriptMethod(rootObj, "DispatchAnimScrub", {aero::UnifiedValue{aero::FloatValue{300.0f}}}));
            session.StepFrame(0.016f);
            CHECK_TRUE(session.MotionEditor().CurrentTime() > 0.05f);
            EditorCommandPayload patchNodeP{};
            patchNodeP.SetExtraInt("nodeIndex", 1);
            patchNodeP.SetExtraDouble("x", 188.0);
            CHECK_TRUE(session.ExecuteCommand("motion_patch_node", patchNodeP));
            CHECK_TRUE(session.MotionEditor().GetSummary().keyframeCount > keysBeforeAutoKey);
            CHECK_TRUE(clickUiMember("_btnAnimRec"));
            CHECK_TRUE(!session.MotionEditor().IsAutoKeyEnabled());

            // Motion +Key, Linear preset (interpKind == 0), and Del Key
            const std::uint32_t keysBeforeAdd = session.MotionEditor().GetSummary().keyframeCount;
            CHECK_TRUE(clickUiMember("_btnAnimAddKey"));
            CHECK_TRUE(session.MotionEditor().GetSummary().keyframeCount == keysBeforeAdd + 1u);
            CHECK_TRUE(clickUiMember("_btnEaseLinear"));
            const auto linearKeys = session.MotionEditor().GetTrackKeyframes(tracks[0].globalIndex);
            CHECK_TRUE(!linearKeys.empty() && linearKeys[0].interpKind == 0u);
            CHECK_TRUE(clickUiMember("_btnAnimDelKey"));
            CHECK_TRUE(session.MotionEditor().GetSummary().keyframeCount == keysBeforeAdd);

            // Easing NaN/Inf rejection + extreme clamping + zoom clamping
            EditorCommandPayload nanEase{};
            nanEase.SetExtraInt("keyframeGlobalIndex", keys[0].globalIndex);
            nanEase.SetExtraInt("interpKind", 2);
            nanEase.SetExtraDouble("p0", std::numeric_limits<double>::quiet_NaN());
            nanEase.SetExtraDouble("p1", 0.5);
            nanEase.SetExtraDouble("p2", 0.5);
            nanEase.SetExtraDouble("p3", 1.0);
            CHECK_TRUE(!session.ExecuteCommand("motion_set_keyframe_easing", nanEase));

            EditorCommandPayload infEase = nanEase;
            infEase.SetExtraDouble("p0", 0.5);
            infEase.SetExtraDouble("p3", std::numeric_limits<double>::infinity());
            CHECK_TRUE(!session.ExecuteCommand("motion_set_keyframe_easing", infEase));

            EditorCommandPayload extEase = nanEase;
            extEase.SetExtraDouble("p0", -5.0);
            extEase.SetExtraDouble("p1", 1e9);
            extEase.SetExtraDouble("p2", 5.0);
            extEase.SetExtraDouble("p3", -1e9);
            CHECK_TRUE(session.ExecuteCommand("motion_set_keyframe_easing", extEase));
            const auto clampedKeys = session.MotionEditor().GetTrackKeyframes(tracks[0].globalIndex);
            CHECK_TRUE(clampedKeys[0].p0 >= 0.0f && clampedKeys[0].p0 <= 1.0f);
            CHECK_TRUE(clampedKeys[0].p1 >= -2.0f && clampedKeys[0].p1 <= 3.0f);
            CHECK_TRUE(clampedKeys[0].p2 >= 0.0f && clampedKeys[0].p2 <= 1.0f);
            CHECK_TRUE(clampedKeys[0].p3 >= -2.0f && clampedKeys[0].p3 <= 3.0f);

            EditorCommandPayload zoomLow{};
            zoomLow.floatVal = 0.01f;
            CHECK_TRUE(session.ExecuteCommand("motion_set_zoom", zoomLow));
            {
                const std::string zoomBtnTxt = invokeStr(readObjMember(rootObj, "_btnMotionZoom"), "get_Content");
                const std::string zoomResolved = !zoomBtnTxt.empty() ? zoomBtnTxt : invokeStr(rootObj, "HostGetMotionZoomLabel");
                CHECK_TRUE(zoomResolved.find("25%") != std::string::npos);
            }

            // Verify zero lingering StagePayloadField keys in MotionAndAnimationDeckPane
            CHECK_TRUE(invokeStr(rootObj, "HostConsumeStagedPayload").empty());

            // Post-Undo selection clamp + commit_prop MotionNode/X coherence
            const std::size_t countBeforeAdd = session.MotionEditor().GetNodes().size();
            EditorCommandPayload addNodeP{};
            addNodeP.textPayload = "UndoClampBone";
            addNodeP.SetExtraInt("kind", 1);
            CHECK_TRUE(session.ExecuteCommand("motion_add_node", addNodeP));
            CHECK_TRUE(session.MotionEditor().GetNodes().size() == countBeforeAdd + 1u);
            CHECK_TRUE(session.MotionEditor().SelectedNodeIndex() == countBeforeAdd);
            CHECK_TRUE(session.ExecuteCommand("undo"));
            CHECK_TRUE(session.MotionEditor().GetNodes().size() == countBeforeAdd);
            const std::uint32_t clampedSel = session.MotionEditor().SelectedNodeIndex();
            CHECK_TRUE(clampedSel != MOTION_EDITOR_INVALID_INDEX && clampedSel < countBeforeAdd);
            EditorCommandPayload propX{};
            propX.propPath = "MotionNode/X";
            propX.floatVal = 77.5f;
            CHECK_TRUE(session.ExecuteCommand("commit_prop", propX));
            const auto nodesAfterUndoCommit = session.MotionEditor().GetNodes();
            CHECK_TRUE(std::fabs(nodesAfterUndoCommit[clampedSel].x - 77.5f) < 1e-3f);

            // Post-Undo selectedSequencerKeys_ pruning + easing coherence
            CHECK_TRUE(session.MotionEditor().SelectLocalTrack(0u));
            const auto keysBeforeSelUndo = session.MotionEditor().GetTrackKeyframes(tracks[0].globalIndex);
            EditorCommandPayload addTmpKey{};
            addTmpKey.SetExtraDouble("timeSec", 1.25);
            addTmpKey.floatVal = 42.0f;
            CHECK_TRUE(session.ExecuteCommand("motion_add_key", addTmpKey));
            const auto keysAfterSelAdd = session.MotionEditor().GetTrackKeyframes(tracks[0].globalIndex);
            CHECK_TRUE(keysAfterSelAdd.size() == keysBeforeSelUndo.size() + 1u);
            EditorCommandPayload selNewKey{};
            selNewKey.SetExtraInt("trackIdx", 0);
            selNewKey.SetExtraInt("keyIdx", static_cast<std::int64_t>(keysAfterSelAdd.size() - 1u));
            CHECK_TRUE(session.ExecuteCommand("seq_select_keys", selNewKey));
            CHECK_TRUE(session.ExecuteCommand("undo"));
            CHECK_TRUE(session.MotionEditor().GetTrackKeyframes(tracks[0].globalIndex).size() == keysBeforeSelUndo.size());
            EditorCommandPayload tangP{};
            tangP.SetExtraInt("mode", 2);
            CHECK_TRUE(session.ExecuteCommand("seq_set_tangent_mode", tangP));
            EditorCommandPayload postUndoEase{};
            postUndoEase.SetExtraInt("trackIdx", 0);
            postUndoEase.SetExtraInt("keyIdx", 0);
            postUndoEase.SetExtraInt("interpKind", 2);
            postUndoEase.SetExtraDouble("p0", 0.25);
            postUndoEase.SetExtraDouble("p1", 0.90);
            postUndoEase.SetExtraDouble("p2", 0.50);
            postUndoEase.SetExtraDouble("p3", 1.00);
            CHECK_TRUE(session.ExecuteCommand("motion_set_keyframe_easing", postUndoEase));
            const auto keysAfterPostUndoEase = session.MotionEditor().GetTrackKeyframes(tracks[0].globalIndex);
            CHECK_TRUE(!keysAfterPostUndoEase.empty() && std::fabs(keysAfterPostUndoEase[0].p1 - 0.90f) < 1e-3f);
        }
    }

    // M2-A2: Open .agraph alongside .amob -> verify clean Graph canvas, idle Animation Deck -> Diagnostics, & Concurrent Tab Buffer Preservation
    {
        EditorCommandPayload openGraph{};
        openGraph.assetPath = "graphs/UiFlow.agraph";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openGraph));
        session.StepFrame(0.016f);

        CHECK_TRUE(getVis("PaneRootGraph") == kVisVisible);
        CHECK_TRUE(getVis("PaneRootMotionStage") == kVisCollapsed);
        CHECK_TRUE(getVis("_animIdleOverlay") == kVisVisible);
        CHECK_TRUE(invokeStr(rootObj, "HostGetBottomActivePaneId") == "diagnostics");

        // Ensure Graph nodes are NOT hijacked by sm_l0_s*
        const auto gNodesBefore = session.GraphEditor().BuildViewNodes();
        CHECK_TRUE(gNodesBefore.size() >= 2u);
        for (const auto& gn : gNodesBefore) {
            CHECK_TRUE(gn.id.rfind("sm_l", 0) != 0);
        }

        // Click Slot 1 Hierarchy graph node button (_hierarchyGraphList ChildAt(1)) and verify selection + 0 unregistered UI commands
        CHECK_TRUE(getVis("_hierarchyGraphView") == kVisVisible);
        CHECK_TRUE(readPanelChildCount("_hierarchyGraphList") >= 2);
        {
            const aero::ObjectRef hierGraphList = readObjMember(rootObj, "_hierarchyGraphList");
            CHECK_TRUE(hierGraphList.valid());
            aero::UnifiedValue btn1Val{};
            CHECK_TRUE(host.InvokeScriptMethod(hierGraphList, "ChildAt", {intVal(1)}, &btn1Val));
            const auto* btn1Ptr = std::get_if<aero::rs_rt::ObjectRef>(&btn1Val);
            CHECK_TRUE(btn1Ptr != nullptr && btn1Ptr->valid());
            aero::UnifiedValue btn1NhVal{};
            CHECK_TRUE(host.ReadScriptMember(*btn1Ptr, "__nativeHandle", btn1NhVal));
            aero::NativeHandle btn1Nh{};
            CHECK_TRUE(btn1NhVal.tryGetNativeHandle(btn1Nh));
            const aero::VisualNodeId btn1Node = host.World().ResolveHandle(btn1Nh);
            CHECK_TRUE(btn1Node.IsValid());
            const float bw = host.World().GetLayoutRectScalar(btn1Node, aero::VisualLayoutRectQuery::Width);
            const float bh = host.World().GetLayoutRectScalar(btn1Node, aero::VisualLayoutRectQuery::Height);
            CHECK_TRUE(bw > 1.0f && bh > 1.0f);
            const float bx = host.World().GetLayoutRectScalar(btn1Node, aero::VisualLayoutRectQuery::ViewportX) + bw * 0.5f;
            const float by = host.World().GetLayoutRectScalar(btn1Node, aero::VisualLayoutRectQuery::ViewportY) + bh * 0.5f;
            const std::size_t logsBeforeClick = session.ConsoleEntries().size();
            host.InjectClick(bx, by, aero::PointerButton::Left);
            session.StepFrame(0.016f);
            CHECK_TRUE(invokeStr(readObjMember(rootObj, "_lblInspectorSelectionInfo"), "get_Text") == "Graph Node");
            CHECK_TRUE(getVis("EntityInspector") == kVisVisible);
            {
                EditorCommandPayload moveSelNode{};
                moveSelNode.propPath = "GraphNode/X";
                moveSelNode.floatVal = gNodesBefore[1].x + 15.0f;
                CHECK_TRUE(session.ExecuteCommand("commit_prop", moveSelNode));
                const auto movedNode = session.GraphEditor().FindViewNodeById(gNodesBefore[1].id);
                CHECK_TRUE(movedNode.has_value() && std::fabs(movedNode->x - (gNodesBefore[1].x + 15.0f)) < 1e-2f);
                CHECK_TRUE(session.ExecuteCommand("undo"));
            }
            for (std::size_t li = logsBeforeClick; li < session.ConsoleEntries().size(); ++li) {
                CHECK_TRUE(session.ConsoleEntries()[li].message.find("Unregistered UI command") == std::string::npos);
            }
        }

        // Dirty the .agraph in memory by adding a node
        EditorCommandPayload addG{};
        addG.graphNodeKind = "State";
        addG.pointerX = 220.0f;
        addG.pointerY = 140.0f;
        CHECK_TRUE(session.ExecuteCommand("graph_add_node", addG));
        const std::size_t gCountDirty = session.GraphEditor().BuildViewNodes().size();
        CHECK_TRUE(gCountDirty == gNodesBefore.size() + 1u);

        // Switch back to .amob via select_document_tab AND open_asset -> verify .amob spring edit is preserved (NOT overwritten from disk!)
        EditorCommandPayload selMobTab{};
        selMobTab.assetPath = "animations/NewMotion1.amob";
        selMobTab.textPayload = "animations/NewMotion1.amob";
        CHECK_TRUE(session.ExecuteCommand("select_document_tab", selMobTab));
        session.StepFrame(0.016f);
        const auto tracksMobRestored = session.MotionEditor().GetClipTracks(session.MotionEditor().ActiveClipIndex());
        CHECK_TRUE(!tracksMobRestored.empty());
        CHECK_TRUE(std::fabs(tracksMobRestored[0].springStiffness - 190.0f) < 1e-3f);

        // MotionInput/ and MotionTransition/ commit_prop must update MotionSmGraph WITHOUT clobbering StateMachineGraph
        CHECK_TRUE(host.InvokeScriptMethod(rootObj, "HostClearStateGraph", {}));
        EditorCommandPayload mInEdit{};
        mInEdit.propPath = "MotionInput/1";
        mInEdit.valueKind = "bool";
        mInEdit.boolVal = true;
        mInEdit.SetExtraBool("hasBoolVal", true);
        CHECK_TRUE(session.ExecuteCommand("commit_prop", mInEdit));
        EditorCommandPayload mTrEdit{};
        mTrEdit.propPath = "MotionTransition/0/Duration";
        mTrEdit.floatVal = 0.28f;
        CHECK_TRUE(session.ExecuteCommand("commit_prop", mTrEdit));
        session.StepFrame(0.016f);
        aero::UnifiedValue gCountV{};
        CHECK_TRUE(host.ReadScriptMember(rootObj, "GraphNodeCount", gCountV));
        if (const auto* iv = std::get_if<std::int64_t>(&gCountV)) {
            CHECK_TRUE(*iv == 0);
        } else if (const auto* dv = std::get_if<double>(&gCountV)) {
            CHECK_TRUE(static_cast<std::int64_t>(*dv) == 0);
        } else {
            CHECK_TRUE(false);
        }

        // open_asset on already-open dirty .amob preserves in-memory edits
        EditorCommandPayload reopenMob{};
        reopenMob.assetPath = "animations/NewMotion1.amob";
        CHECK_TRUE(session.ExecuteCommand("open_asset", reopenMob));
        session.StepFrame(0.016f);
        const auto tracksMobReopened = session.MotionEditor().GetClipTracks(session.MotionEditor().ActiveClipIndex());
        CHECK_TRUE(!tracksMobReopened.empty());
        CHECK_TRUE(std::fabs(tracksMobReopened[0].springStiffness - 190.0f) < 1e-3f);

        // Switch back to .agraph tab -> verify unsaved graph node edit is STILL intact!
        EditorCommandPayload selGraphTab{};
        selGraphTab.assetPath = "graphs/UiFlow.agraph";
        selGraphTab.textPayload = "graphs/UiFlow.agraph";
        CHECK_TRUE(session.ExecuteCommand("select_document_tab", selGraphTab));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.GraphEditor().BuildViewNodes().size() == gCountDirty);
    }

    // M2-C (.aseq & .xaml): Sequencer stage + full-width timeline + non-zero CubicBezier tangents, and XAML States+Storyboard
    {
        CHECK_TRUE(session.ExecuteCommand("create_empty"));
        const auto bindTarget = session.SelectedEntityId();
        CHECK_TRUE(bindTarget != 0u && session.SchemaDoc().NodeExists(bindTarget));
        EditorCommandPayload openSeq{};
        openSeq.assetPath = "animations/IntroFade.aseq";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openSeq));
        session.StepFrame(0.016f);

        CHECK_TRUE(getVis("PaneRootSequencerStage") == kVisVisible);
        CHECK_TRUE(getVis("PaneRootViewport") == kVisCollapsed);
        CHECK_TRUE(getVis("_animTimelineActiveGrid") == kVisVisible);
        CHECK_TRUE(getVis("_animLeftHost") == kVisCollapsed);
        CHECK_TRUE(getVis("_btnAnimClipSwitch") == kVisCollapsed);
        CHECK_TRUE(getVis("_animSpringPanel") == kVisCollapsed);

        CHECK_TRUE(!session.SequencerEditor().Clip().floatTracks.empty());
        CHECK_TRUE(!session.SequencerEditor().Clip().floatTracks[0].keys.empty());
        {
            // RealScript UI click checks in .aseq mode: +Track, +Key, Scrub, Linear (0), CubicOut (2), Del Key, Split .rs
            const std::size_t seqTracksBefore = session.SequencerEditor().Clip().floatTracks.size();
            // +Track opens a channel picker. It must not mutate the clip until the choice is committed.
            const auto revBeforePicker = session.TransactionBus().Revision();
            CHECK_TRUE(clickUiMember("_btnAnimAddTrack"));
            CHECK_TRUE(readObjMember(rootObj, "_seqTrackPickerCard").valid());
            CHECK_TRUE(session.SequencerEditor().Clip().floatTracks.size() == seqTracksBefore);
            CHECK_TRUE(session.TransactionBus().Revision() == revBeforePicker);
            CHECK_TRUE(host.InvokeScriptMethod(rootObj, "CloseStudioModal",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"seq_track_picker"}}}}, nullptr));
            EditorCommandPayload bind{};
            bind.entityId = bindTarget;
            bind.assetPath = openSeq.assetPath;
            bind.propPath = "Transform/Position.X";
            CHECK_TRUE(session.ExecuteCommand("seq_bind_track", bind));
            CHECK_TRUE(session.SequencerEditor().Clip().floatTracks.size() == seqTracksBefore + 1u);
            CHECK_TRUE(session.SequencerEditor().FindFloatTrackIndex(bindTarget, bind.propPath) >= 0);

            CHECK_TRUE(host.InvokeScriptMethod(rootObj, "DispatchAnimScrub", {aero::UnifiedValue{aero::FloatValue{260.0f}}}));
            session.StepFrame(0.016f);
            CHECK_TRUE(session.SequencerEditor().CurrentTime() > 0.05);

            const std::size_t keysBeforeSeqAdd = session.SequencerEditor().Clip().floatTracks[0].keys.size();
            EditorCommandPayload selSeqTr0{};
            selSeqTr0.SetExtraInt("trackIdx", 0);
            CHECK_TRUE(session.ExecuteCommand("seq_select_track", selSeqTr0));
            session.StepFrame(0.016f);
            CHECK_TRUE(clickUiMember("_btnAnimAddKey"));
            CHECK_TRUE(session.SequencerEditor().Clip().floatTracks[0].keys.size() == keysBeforeSeqAdd + 1u);

            EditorCommandPayload selSeqKey0{};
            selSeqKey0.SetExtraString("keys", "0:0");
            CHECK_TRUE(session.ExecuteCommand("seq_select_keys", selSeqKey0));
            session.StepFrame(0.016f);

            CHECK_TRUE(clickUiMember("_btnEaseLinear"));
            CHECK_TRUE(session.SequencerEditor().Clip().floatTracks[0].keys[0].mode == KeyframeInterpMode::Linear);
            CHECK_TRUE(activeTabIsDirty());

            CHECK_TRUE(clickUiMember("_btnEaseCubicOut"));
            CHECK_TRUE(session.SequencerEditor().Clip().floatTracks[0].keys[0].mode == KeyframeInterpMode::CubicBezier);

            const std::size_t keysBeforeSeqDel = session.SequencerEditor().Clip().floatTracks[0].keys.size();
            CHECK_TRUE(clickUiMember("_btnAnimDelKey"));
            CHECK_TRUE(session.SequencerEditor().Clip().floatTracks[0].keys.size() == keysBeforeSeqDel - 1u);

            // Split .rs button opens companion script cleanly
            CHECK_TRUE(clickUiMember("_btnSeqSplitScript"));
            CHECK_TRUE(getVis("PaneRootScript") == kVisVisible);
        }

        EditorCommandPayload openXaml{};
        openXaml.assetPath = "ui/HudWorkbench.xaml";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openXaml));
        session.StepFrame(0.016f);
        CHECK_TRUE(getVis("_animXamlHost") == kVisVisible);
        CHECK_TRUE(getVis("_animIdleOverlay") == kVisCollapsed);
        CHECK_TRUE(getVis("_animTimelineActiveGrid") == kVisCollapsed);
    }

    // M2-D (M1 Caveats): @aero-asset header readback on non-empty save + confirm_close_dirty_document save failure keeps tab open
    {
        EditorCommandPayload openScr{};
        openScr.assetPath = "scripts/HudViewModel.rs";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openScr));
        session.StepFrame(0.016f);
        CHECK_TRUE(getVis("_animIdleOverlay") == kVisVisible);

        const std::string curCode = invokeStr(rootObj, "HostGetScriptBuffer");
        CHECK_TRUE(!curCode.empty());
        const std::string editedCode = curCode + "\n// M2_NONEMPTY_SAVE_TEST\n";
        EditorCommandPayload saveScr{};
        saveScr.textPayload = editedCode;
        CHECK_TRUE(session.ExecuteCommand("save_hotreload", saveScr));

        // Now make scripts/HudViewModel.rs read-only on disk, dirty it, and confirm_close_dirty_document("save") -> must FAIL save & keep tab open!
        const auto scrDiskPath = m2Proj / "scripts/HudViewModel.rs";
        std::filesystem::permissions(scrDiskPath, std::filesystem::perms::owner_read | std::filesystem::perms::group_read | std::filesystem::perms::others_read, std::filesystem::perm_options::replace, ec);
        const std::string dirtyUnwritable = editedCode + "\n// UNWRITABLE_DIRTY_SENTINEL\n";
        CHECK_TRUE(session.AppHost().InvokeScriptMethod(rootObj, "HostSetScriptBuffer", {strVal(dirtyUnwritable)}));
        session.StepFrame(0.016f);

        const std::size_t tabsBefore = session.OpenDocumentTabs().size();
        EditorCommandPayload closeAttempt{};
        closeAttempt.assetPath = "scripts/HudViewModel.rs";
        closeAttempt.textPayload = "scripts/HudViewModel.rs";
        CHECK_TRUE(session.ExecuteCommand("close_document_tab", closeAttempt));

        EditorCommandPayload confirmSaveFail{};
        confirmSaveFail.assetPath = "scripts/HudViewModel.rs";
        confirmSaveFail.extras["action"] = "save";
        CHECK_TRUE(!session.ExecuteCommand("confirm_close_dirty_document", confirmSaveFail));
        CHECK_TRUE(session.OpenDocumentTabs().size() == tabsBefore);

        std::filesystem::permissions(scrDiskPath, std::filesystem::perms::owner_all, std::filesystem::perm_options::replace, ec);
    }

    // M2-E: .riv -> .amob tab remapping on save + i18n parity ("zh") + OpenProject() M2 cache reset
    {
        // 1. .riv -> .amob tab remapping on save
        const std::filesystem::path logoRiv = std::filesystem::path(AEROGUI2_BUILD_DIR).parent_path() / "Samples/Rive/Data/logo.riv";
        if (std::filesystem::exists(logoRiv)) {
            std::filesystem::create_directories(m2Proj / "Motion", ec);
            std::filesystem::copy_file(logoRiv, m2Proj / "Motion/logo.riv", std::filesystem::copy_options::overwrite_existing, ec);
            CHECK_TRUE(!ec);
            CHECK_TRUE(session.Assets().ScanWorkspace(nullptr));

            EditorCommandPayload openRiv{};
            openRiv.assetPath = "Motion/logo.riv";
            CHECK_TRUE(session.ExecuteCommand("open_asset", openRiv));
            session.StepFrame(0.016f);
            CHECK_TRUE(session.ExecuteCommand("motion_save"));
            session.StepFrame(0.016f);

            CHECK_TRUE(session.MotionEditor().ActiveFilePath().extension() == ".amob");
            CHECK_TRUE(session.ActiveDocumentRelPath() == "Motion/logo.amob");
            CHECK_TRUE(!activeTabIsDirty());
        }

        // 2. SelectLanguageByCode("zh") localization parity & resource (N) count preservation
        if (!host.InvokeScriptMethod(rootObj, "SelectLanguageByCode", {strVal("zh")}, nullptr)) {
            std::cerr << "[DIAG] SelectLanguageByCode(zh) failed, LastError=" << host.LastError() << "\n";
            CHECK_TRUE(false);
        }
        session.StepFrame(0.016f);
        const std::string zhDesign = invokeStr(readObjMember(rootObj, "_btnMotionModeDesign"), "get_Content");
        std::string zhHitbox = invokeStr(readObjMember(rootObj, "_btnMotionHitbox"), "get_Content");
        if (zhHitbox.empty()) {
            zhHitbox = invokeStr(rootObj, "HostGetMotionHitboxLabel");
        }
        const std::string zhEasing = invokeStr(readObjMember(rootObj, "_animEasingHeaderText"), "get_Text");
        const std::string zhFilter = invokeStr(readObjMember(rootObj, "_motionHierSearchBox"), "get_PlaceholderText");
        const std::string zhAssets = invokeStr(readObjMember(rootObj, "_btnProjModeAssets"), "get_Content");
        const std::string zhRes = invokeStr(readObjMember(rootObj, "_btnProjModeResources"), "get_Content");
        CHECK_TRUE(!zhDesign.empty() && zhDesign != "Design");
        CHECK_TRUE(!zhHitbox.empty() && zhHitbox != "Hitbox");
        CHECK_TRUE(!zhEasing.empty() && zhEasing != "Easing Curve");
        CHECK_TRUE(!zhFilter.empty() && zhFilter != "Filter bones, vectors, hitboxes...");
        CHECK_TRUE(!zhAssets.empty() && zhAssets != "Assets");
        CHECK_TRUE(!zhRes.empty() && zhRes != "Resources" && zhRes.find(" (") != std::string::npos);
        CHECK_TRUE(host.InvokeScriptMethod(rootObj, "SelectLanguageByCode", {strVal("en")}, nullptr));
        session.StepFrame(0.016f);

        // 3. OpenProject() clears all M2 buffers/controllers cleanly
        const auto& m2Proj2 = m2Proj2Guard.path;
        std::filesystem::copy(srcProj, m2Proj2, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
        CHECK_TRUE(!ec);
        CHECK_TRUE(SeedBlankAmobInTempWorkspace(m2Proj2));
        std::string openErr2;
        CHECK_TRUE(session.OpenProject(m2Proj2, &openErr2));
        session.StepFrame(0.016f);
        CHECK_TRUE(!session.MotionEditor().IsLoaded());
        for (const auto& tab : session.OpenDocumentTabs()) {
            CHECK_TRUE(!tab.isDirty);
            CHECK_TRUE(tab.relPath != "animations/NewMotion1.amob" && tab.relPath != "Motion/logo.amob");
        }
        CHECK_TRUE(session.SequencerEditor().Clip().floatTracks.size() <= 1u);
        EditorCommandPayload openCleanMob{};
        openCleanMob.assetPath = "animations/NewMotion1.amob";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openCleanMob));
        const auto cleanTracks = session.MotionEditor().GetClipTracks(session.MotionEditor().ActiveClipIndex());
        CHECK_TRUE(!cleanTracks.empty());
        CHECK_TRUE(std::fabs(cleanTracks[0].springStiffness - 190.0f) > 1.0f);
    }

    std::cout << "[PASS] TestM2UnifiedAnimationAndAmobDecoupling passed.\n";
    return 0;
}

int TestM3CompositionLiveBackdropAndBindingLoop() {
    using namespace aero_studio;

    const std::filesystem::path studioRoot(AEROSTUDIO_ROOT_DIR);
    const std::filesystem::path srcProj = studioRoot / "tests/fixtures/xaml_binding";
    const ScopedTempDir m3ProjGuard("m3_e2e");
    const std::filesystem::path& m3Proj = m3ProjGuard.path;
    std::error_code ec;
    std::filesystem::copy(srcProj, m3Proj, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
    CHECK_TRUE(!ec);
    CHECK_TRUE(SeedBlankAmobInTempWorkspace(m3Proj));

    // Seed composition assets in temp copy: MainWorld.ascene -> HudWorkbench.xaml -> <MotionView Source="animations/NewMotion1.amob"/>
    std::filesystem::create_directories(m3Proj / "scenes", ec);
    {
        std::ofstream out(m3Proj / "scenes/MainWorld.ascene", std::ios::binary);
        out << "@aero-scene guid=c3000001-0001-4000-8000-000000000001 version=1 name=\"MainWorld\"\n"
            << "[entity id=1]\nname=\"MainCam\"\nparent=0\nactive=true\ncamera.projection=0\ncamera.primary=true\n"
            << "[entity id=2]\nname=\"HudMount\"\nparent=0\nactive=true\n"
            << "card.add=\"UiDocumentMount\"\nprop.UiDocumentMount.XamlPath=\"ui/HudWorkbench.xaml\"\nprop.UiDocumentMount.Mode=\"WorldSpace3DQuad\"\n"
            << "[entity id=3]\nname=\"OrbHost\"\nparent=0\nactive=true\n"
            << "card.add=\"MotionScene\"\nprop.MotionScene.Source=\"animations/NewMotion1.amob\"\n"
            << "script.begin=\"AeroSample::HudWorkbench\",true\n";
    }
    {
        std::string hudXaml;
        {
            std::ifstream in(m3Proj / "ui/HudWorkbench.xaml", std::ios::binary);
            hudXaml.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
        const std::size_t insertPos = hudXaml.rfind("</");
        if (insertPos != std::string::npos) {
            hudXaml.insert(insertPos, "    <motion:MotionView xmlns:motion=\"clr-namespace:Aero.UI.Motion;assembly=Aero.UI.Motion\" x:Name=\"BoostOrb\" Source=\"animations/NewMotion1.amob\" Width=\"120\" Height=\"120\"/>\n");
            std::ofstream out(m3Proj / "ui/HudWorkbench.xaml", std::ios::binary);
            out.write(hudXaml.data(), static_cast<std::streamsize>(hudXaml.size()));
        }
    }

    WorkbenchConfig cfg{};
    cfg.studioRootDir = studioRoot;
    cfg.stdlibDllPath = std::filesystem::path(AEROGUI_STDLIB_DLL_PATH);
    cfg.headless = true;
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 860u;

    StudioWorkbenchSession session(cfg);
    std::string err;
    CHECK_TRUE(session.InitializeUI(&err));
    CHECK_TRUE(session.OpenProject(m3Proj, &err));
    session.StepFrame(0.016f);

    auto& host = session.AppHost();
    const aero::ObjectRef rootObj = host.RootScriptObject();
    CHECK_TRUE(rootObj.valid());

    auto invokeStr = [&](const aero::ObjectRef& obj, const char* method) -> std::string {
        aero::UnifiedValue rv{};
        if (!host.InvokeScriptMethod(obj, method, {}, &rv)) return {};
        std::string out;
        if (const auto* sv = std::get_if<aero::StringValue>(&rv)) out = sv->str();
        else if (const auto* sp = std::get_if<std::string>(&rv)) out = *sp;
        else if (const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&rv);
                 ref && ref->valid() && ref->kind == aero::rs_rt::ObjectKind::String) {
            if (const auto sview = host.Domains().stringViewAcrossDomains(*ref)) {
                out.assign(sview->data(), sview->size());
            }
        }
        return out;
    };
    auto readBool = [&](const char* member, bool& outVal) -> bool {
        aero::UnifiedValue v{};
        if (!host.ReadScriptMember(rootObj, member, v)) return false;
        return v.tryGetBool(outVal);
    };
    auto readObjVis = [&](const char* member) -> int {
        aero::UnifiedValue v{};
        if (!host.ReadScriptMember(rootObj, member, v)) return -1;
        const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&v);
        if (!ref || !ref->valid()) return -1;
        aero::UnifiedValue nhVal{};
        aero::NativeHandle nh{};
        if (!host.ReadScriptMember(*ref, "__nativeHandle", nhVal) || !nhVal.tryGetNativeHandle(nh)) {
            return -1;
        }
        const auto nid = host.World().ResolveHandle(nh);
        if (!nid.IsValid() || !host.World().IsAlive(nid)) return -1;
        const auto* vn = host.World().GetNode(nid);
        return vn ? static_cast<int>(vn->layout.visibility) : -1;
    };
    constexpr int kVisVisible = 0;
    constexpr int kVisCollapsed = 2;

    // 1. E2E Introspection Hooks (#7) & toggle_2d_3d (#3)
    {
        CHECK_TRUE(!invokeStr(rootObj, "HostGetActiveDocumentTabPath").empty());
        aero::UnifiedValue cntV{};
        CHECK_TRUE(host.InvokeScriptMethod(rootObj, "HostGetOpenDocumentTabCount", {}, &cntV));
        std::int64_t cnt = 0;
        CHECK_TRUE(cntV.tryGetInt64(cnt) && cnt >= 1);

        EditorCommandPayload openSc{};
        openSc.assetPath = "scenes/MainWorld.ascene";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openSc));
        session.StepFrame(0.016f);

        CHECK_TRUE(session.ExecuteCommand("toggle_2d_3d"));
        session.StepFrame(0.016f);
        const aero::ObjectRef sceneVp = [&]() {
            aero::UnifiedValue v{};
            (void)host.ReadScriptMember(rootObj, "SceneViewport", v);
            const auto* p = std::get_if<aero::rs_rt::ObjectRef>(&v);
            return p ? *p : aero::ObjectRef{};
        }();
        CHECK_TRUE(sceneVp.valid());
        const std::string badge = invokeStr(sceneVp, "get_OverlayBadgeText");
        CHECK_TRUE(badge.find("2D Orthographic |") != std::string::npos);
    }

    // 2. Composition Breadcrumb Drill-Down + Live Backdrop (F10)
    {
        session.SelectEntity(2u);
        EditorCommandPayload drill1{};
        drill1.entityId = 2u;
        CHECK_TRUE(session.ExecuteCommand("drill_down", drill1));
        session.StepFrame(0.016f);

        CHECK_TRUE(session.ActiveEditorContextMode() == EditorContextMode::Xaml);
        CHECK_TRUE(session.BreadcrumbStack().size() == 2u);
        CHECK_TRUE(invokeStr(rootObj, "HostGetBreadcrumbStack") == "MainWorld.ascene > HudWorkbench.xaml");
        bool lb1 = false;
        CHECK_TRUE(readBool("_liveBackdropEnabled", lb1) && lb1);

        // Select <MotionView> BoostOrb and drill down to .amob
        int mvElemId = -1;
        for (const auto& el : session.XamlController().Dom().Elements()) {
            const std::string tag = el.localName.empty() ? el.rawName : el.localName;
            if (tag == "MotionView") {
                mvElemId = el.id;
                break;
            }
        }
        CHECK_TRUE(mvElemId >= 0);
        EditorCommandPayload drill2{};
        drill2.SetExtraInt("elementId", mvElemId);
        CHECK_TRUE(session.ExecuteCommand("drill_down", drill2));
        session.StepFrame(0.016f);

        CHECK_TRUE(session.ActiveEditorContextMode() == EditorContextMode::Motion);
        CHECK_TRUE(session.BreadcrumbStack().size() == 3u);
        CHECK_TRUE(invokeStr(rootObj, "HostGetBreadcrumbStack") == "MainWorld.ascene > HudWorkbench.xaml > NewMotion1.amob");
        bool lb2 = false;
        CHECK_TRUE(readBool("_liveBackdropEnabled", lb2) && lb2);
        const auto pixelsLbOn = session.LastMotionTearOffRgba();
        CHECK_TRUE(!pixelsLbOn.empty());

        // Toggle Live Backdrop OFF -> pixels must change visibly
        EditorCommandPayload lbOff{};
        lbOff.SetExtraBool("enabled", false);
        CHECK_TRUE(session.ExecuteCommand("toggle_live_backdrop", lbOff));
        session.StepFrame(0.016f);
        bool lbAfterOff = true;
        CHECK_TRUE(readBool("_liveBackdropEnabled", lbAfterOff) && !lbAfterOff);
        CHECK_TRUE(session.LastMotionTearOffRgba() != pixelsLbOn);

        // Stepwise pop 3 -> 2 -> 1
        CHECK_TRUE(session.ExecuteCommand("breadcrumb_pop"));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.ActiveEditorContextMode() == EditorContextMode::Xaml);
        CHECK_TRUE(session.BreadcrumbStack().size() == 2u);

        EditorCommandPayload popRoot{};
        popRoot.SetExtraInt("index", 0);
        CHECK_TRUE(session.ExecuteCommand("breadcrumb_pop_to", popRoot));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.ActiveEditorContextMode() == EditorContextMode::Scene);
        CHECK_TRUE(session.BreadcrumbStack().size() == 1u);
    }

    // 3. Unified Inspector, Binding Pill, Events (#2) & Design Data Presets (F11, F15)
    {
        EditorCommandPayload bindUiProp{};
        bindUiProp.entityId = 2u;
        bindUiProp.propPath = "DataContext";
        bindUiProp.textPayload = "ShieldCapacity";
        CHECK_TRUE(session.ExecuteCommand("entity_bind_ui_prop", bindUiProp));

        EditorCommandPayload openXaml{};
        openXaml.assetPath = "ui/HudWorkbench.xaml";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openXaml));
        session.StepFrame(0.016f);

        // Find BoostButton and run xaml_bind_event_handler -> HostGetXamlBuffer must sync immediately (#2)
        int btnId = -1;
        for (const auto& el : session.XamlController().Dom().Elements()) {
            if (auto xn = session.XamlController().Dom().GetAttributeValue(el.id, "x:Name"); xn && *xn == "BoostButton") {
                btnId = el.id;
                break;
            }
        }
        CHECK_TRUE(btnId >= 0);
        EditorCommandPayload evBind{};
        evBind.entityId = static_cast<std::uint64_t>(btnId);
        evBind.SetExtraInt("elementId", btnId);
        evBind.propPath = "Click";
        evBind.textPayload = "OnM3BoostVerified";
        CHECK_TRUE(session.ExecuteCommand("xaml_bind_event_handler", evBind));
        session.StepFrame(0.016f);
        CHECK_TRUE(invokeStr(rootObj, "HostGetXamlBuffer").find("Click=\"OnM3BoostVerified\"") != std::string::npos);

        // Return to XAML and verify Design Data preset switching is non-destructive
        CHECK_TRUE(session.ExecuteCommand("open_asset", openXaml));
        session.StepFrame(0.016f);
        const std::string rawBeforePreset = session.XamlController().SourceText();
        for (const char* preset : {"Default", "Empty", "Legendary", "LocalizationLong"}) {
            EditorCommandPayload dp{};
            dp.textPayload = preset;
            dp.SetExtraString("preset", preset);
            CHECK_TRUE(session.ExecuteCommand("set_design_data_preset", dp));
            session.StepFrame(0.016f);
            CHECK_TRUE(session.ActiveDesignDataPreset() == preset);
            CHECK_TRUE(session.XamlController().SourceText() == rawBeforePreset);
        }
        CHECK_TRUE(session.ActivePreviewXamlMarkupForTest().find("EXTENDED LOCALIZATION DIAGNOSTIC") != std::string::npos);
    }

    // 4. One-Click Split .rs across Visual Stages (F16)
    {
        for (const char* docPath : {"scenes/MainWorld.ascene", "ui/HudWorkbench.xaml", "animations/NewMotion1.amob", "animations/IntroFade.aseq", "graphs/UiFlow.agraph"}) {
            EditorCommandPayload op{};
            op.assetPath = docPath;
            CHECK_TRUE(session.ExecuteCommand("open_asset", op));
            session.StepFrame(0.016f);
            const auto expectedMode = session.ActiveEditorContextMode();

            CHECK_TRUE(session.ExecuteCommand("toggle_split_rs"));
            session.StepFrame(0.016f);
            CHECK_TRUE(session.IsCompanionSplitActive());
            CHECK_TRUE(session.ActiveEditorContextMode() == expectedMode);
            CHECK_TRUE(readObjVis("PaneRootScript") == kVisVisible);

            CHECK_TRUE(session.ExecuteCommand("toggle_split_rs"));
            session.StepFrame(0.016f);
            CHECK_TRUE(!session.IsCompanionSplitActive());
            CHECK_TRUE(readObjVis("PaneRootScript") == kVisCollapsed);
        }
    }

    // 5. Iteration 2 M3 Regression Checks (Bugs 2-3 & Findings 1-6)
    {
        auto readIntMember = [&](const char* member, std::int64_t& outVal) -> bool {
            aero::UnifiedValue v{};
            if (!host.ReadScriptMember(rootObj, member, v)) return false;
            return v.tryGetInt64(outVal);
        };
        auto countConsoleSeverity = [&](ConsoleSeverity sev) -> std::size_t {
            std::size_t n = 0u;
            for (const auto& e : session.ConsoleEntries()) {
                if (e.severity == sev) ++n;
            }
            return n;
        };

        // Finding 6: _xamlSplitMode defaults to 0 (Design)
        EditorCommandPayload opXaml{};
        opXaml.assetPath = "ui/HudWorkbench.xaml";
        CHECK_TRUE(session.ExecuteCommand("open_asset", opXaml));
        session.StepFrame(0.016f);
        std::int64_t splitMode = -1;
        CHECK_TRUE(readIntMember("_xamlSplitMode", splitMode) && splitMode == 0);

        // Finding 5: xaml_bind_event_handler (switches to Script when split off) -> toggle_split_rs restores XAML + opens split
        if (session.IsCompanionSplitActive()) {
            CHECK_TRUE(session.ExecuteCommand("toggle_split_rs"));
        }
        int btnId2 = -1;
        for (const auto& el : session.XamlController().Dom().Elements()) {
            if (auto xn = session.XamlController().Dom().GetAttributeValue(el.id, "x:Name"); xn && *xn == "BoostButton") {
                btnId2 = el.id;
                break;
            }
        }
        CHECK_TRUE(btnId2 >= 0);
        EditorCommandPayload evBind2{};
        evBind2.entityId = static_cast<std::uint64_t>(btnId2);
        evBind2.SetExtraInt("elementId", btnId2);
        evBind2.propPath = "GotFocus";
        evBind2.textPayload = "OnM3RegressionFocus";
        CHECK_TRUE(session.ExecuteCommand("xaml_bind_event_handler", evBind2));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.ActiveEditorContextMode() == EditorContextMode::Script);
        CHECK_TRUE(session.ExecuteCommand("toggle_split_rs"));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.ActiveEditorContextMode() == EditorContextMode::Xaml);
        CHECK_TRUE(session.IsCompanionSplitActive());
        CHECK_TRUE(session.CompanionScriptPath().filename() == "HudWorkbench.rs");
        CHECK_TRUE(session.ExecuteCommand("save_xaml"));

        // Finding 4: Corrupt sampledata/Legendary.json logs ConsoleSeverity::Warn and falls back cleanly
        std::filesystem::create_directories(m3Proj / "sampledata", ec);
        {
            std::ofstream out(m3Proj / "sampledata/Legendary.json", std::ios::binary);
            out << "{ invalid json ::: truncated";
        }
        const std::size_t warnBefore = countConsoleSeverity(ConsoleSeverity::Warn);
        EditorCommandPayload legPl{};
        legPl.textPayload = "Legendary";
        legPl.SetExtraString("preset", "Legendary");
        CHECK_TRUE(session.ExecuteCommand("set_design_data_preset", legPl));
        session.StepFrame(0.016f);
        CHECK_TRUE(countConsoleSeverity(ConsoleSeverity::Warn) >= warnBefore + 1u);
        CHECK_TRUE(session.ActivePreviewXamlMarkupForTest().find("OVERDRIVE: LEGENDARY BEACON") != std::string::npos);

        // Finding 2: Drill-down self-cycle & missing target fail + log ConsoleSeverity::Error
        const std::size_t errBeforeCycle = countConsoleSeverity(ConsoleSeverity::Error);
        EditorCommandPayload selfDrill{};
        selfDrill.assetPath = "ui/HudWorkbench.xaml";
        CHECK_TRUE(!session.ExecuteCommand("drill_down", selfDrill));
        CHECK_TRUE(countConsoleSeverity(ConsoleSeverity::Error) >= errBeforeCycle + 1u);

        const std::size_t errBeforeMissing = countConsoleSeverity(ConsoleSeverity::Error);
        EditorCommandPayload missDrill{};
        missDrill.assetPath = "animations/DoesNotExist.amob";
        CHECK_TRUE(!session.ExecuteCommand("drill_down", missDrill));
        CHECK_TRUE(countConsoleSeverity(ConsoleSeverity::Error) >= errBeforeMissing + 1u);

        // Bug 3: Split .rs is closed when drilling down from XAML to .amob
        EditorCommandPayload openSc{};
        openSc.assetPath = "scenes/MainWorld.ascene";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openSc));
        session.StepFrame(0.016f);
        EditorCommandPayload drillXaml{};
        drillXaml.assetPath = "ui/HudWorkbench.xaml";
        drillXaml.entityId = 2u;
        CHECK_TRUE(session.ExecuteCommand("drill_down", drillXaml));
        session.StepFrame(0.016f);
        if (!session.IsCompanionSplitActive()) {
            CHECK_TRUE(session.ExecuteCommand("toggle_split_rs"));
            session.StepFrame(0.016f);
        }
        CHECK_TRUE(session.IsCompanionSplitActive());

        // Finding 3: Closing parent MainWorld.ascene while drilled into XAML reconciles breadcrumbStack_
        EditorCommandPayload closeParent{};
        closeParent.assetPath = "scenes/MainWorld.ascene";
        closeParent.SetExtraBool("force", true);
        CHECK_TRUE(session.ExecuteCommand("close_document_tab", closeParent));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.BreadcrumbStack().size() <= 1u);
        CHECK_TRUE(invokeStr(rootObj, "HostGetBreadcrumbStack").find("MainWorld.ascene") == std::string::npos);

        // Re-open Split .rs on XAML then drill into .amob -> Split .rs must be closed
        if (!session.IsCompanionSplitActive()) {
            CHECK_TRUE(session.ExecuteCommand("toggle_split_rs"));
            session.StepFrame(0.016f);
        }
        CHECK_TRUE(session.IsCompanionSplitActive());
        EditorCommandPayload drillAmob{};
        drillAmob.assetPath = "animations/NewMotion1.amob";
        CHECK_TRUE(session.ExecuteCommand("drill_down", drillAmob));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.ActiveEditorContextMode() == EditorContextMode::Motion);
        CHECK_TRUE(!session.IsCompanionSplitActive());
        CHECK_TRUE(session.CompanionScriptPath().empty());

        // Finding 1 & Bug 2: animation_toggle_rec + Spring +Inf rejection
        EditorCommandPayload recOn{};
        recOn.boolVal = true;
        CHECK_TRUE(session.ExecuteCommand("animation_toggle_rec", recOn));
        CHECK_TRUE(session.MotionEditor().IsAutoKeyEnabled());
        EditorCommandPayload recOff{};
        recOff.boolVal = false;
        recOff.SetExtraBool("hasBoolVal", true);
        CHECK_TRUE(session.ExecuteCommand("animation_toggle_rec", recOff));
        CHECK_TRUE(!session.MotionEditor().IsAutoKeyEnabled());

        const auto trBefore = session.MotionEditor().GetClipTracks(session.MotionEditor().ActiveClipIndex());
        if (!trBefore.empty()) {
            EditorCommandPayload infSpring{};
            infSpring.propPath = "MotionSpring/" + std::to_string(trBefore[0].globalIndex) + "/Stiffness";
            infSpring.valueKind = "float";
            infSpring.floatVal = std::numeric_limits<float>::infinity();
            CHECK_TRUE(!session.ExecuteCommand("commit_prop", infSpring));
            const auto trAfter = session.MotionEditor().GetClipTracks(session.MotionEditor().ActiveClipIndex());
            CHECK_TRUE(std::isfinite(trAfter[0].springStiffness));
        }
    }

    // 6. Iteration 3 M3 Regression Checks (Challenger r2 Bugs 1-4)
    {
        // Bug 1: animation_toggle_rec ON in XAML mode routes xaml_set_attr, xaml_resize_selected, xaml_set_rotate_transform to Storyboard/VSM
        EditorCommandPayload opXamlRec{};
        opXamlRec.assetPath = "ui/HudWorkbench.xaml";
        CHECK_TRUE(session.ExecuteCommand("open_asset", opXamlRec));
        session.StepFrame(0.016f);

        int targetBtnId = -1;
        for (const auto& el : session.XamlController().Dom().Elements()) {
            if (auto xn = session.XamlController().Dom().GetAttributeValue(el.id, "x:Name"); xn && *xn == "BoostButton") {
                targetBtnId = el.id;
                break;
            }
        }
        CHECK_TRUE(targetBtnId >= 0);
        session.XamlController().SelectElement(targetBtnId);
        const std::string baseOpacityBefore = std::string(
            session.XamlController().Dom().GetAttributeValue(targetBtnId, "Opacity").value_or(""));
        const std::string baseWidthBefore = std::string(
            session.XamlController().Dom().GetAttributeValue(targetBtnId, "Width").value_or(""));

        EditorCommandPayload xRecOn{};
        xRecOn.boolVal = true;
        xRecOn.SetExtraBool("hasBoolVal", true);
        CHECK_TRUE(session.ExecuteCommand("animation_toggle_rec", xRecOn));
        CHECK_TRUE(session.IsXamlStoryboardRecEnabled());

        EditorCommandPayload recAttr{};
        recAttr.entityId = static_cast<std::uint64_t>(targetBtnId);
        recAttr.SetExtraInt("elementId", targetBtnId);
        recAttr.propPath = "Opacity";
        recAttr.textPayload = "0.42";
        recAttr.SetExtraString("sbTime", "0.50");
        CHECK_TRUE(session.ExecuteCommand("xaml_set_attr", recAttr));
        CHECK_TRUE(session.XamlController().SourceText().find("<Storyboard") != std::string::npos);

        const int selAfterAttr = session.XamlController().Dom().FindElementByName("BoostButton");
        CHECK_TRUE(selAfterAttr >= 0);
        CHECK_TRUE(std::string(session.XamlController().Dom().GetAttributeValue(selAfterAttr, "Opacity").value_or("")) == baseOpacityBefore);

        EditorCommandPayload recResize{};
        recResize.xamlHandleIndex = 2;
        recResize.xamlResizeDx = 20.0f;
        recResize.xamlResizeDy = 10.0f;
        recResize.SetExtraString("sbTime", "0.75");
        CHECK_TRUE(session.ExecuteCommand("xaml_resize_selected", recResize));
        const int selAfterResize = session.XamlController().Dom().FindElementByName("BoostButton");
        CHECK_TRUE(selAfterResize >= 0);
        CHECK_TRUE(std::string(session.XamlController().Dom().GetAttributeValue(selAfterResize, "Width").value_or("")) == baseWidthBefore);

        EditorCommandPayload recRot{};
        recRot.entityId = static_cast<std::uint64_t>(selAfterResize);
        recRot.SetExtraInt("elementId", selAfterResize);
        recRot.SetExtraDouble("angleDeg", 25.0);
        recRot.SetExtraString("sbTime", "0.40");
        CHECK_TRUE(session.ExecuteCommand("xaml_set_rotate_transform", recRot));
        CHECK_TRUE(session.XamlController().SourceText().find("Rotation") != std::string::npos);

        EditorCommandPayload xRecOff{};
        xRecOff.boolVal = false;
        xRecOff.SetExtraBool("hasBoolVal", true);
        CHECK_TRUE(session.ExecuteCommand("animation_toggle_rec", xRecOff));
        CHECK_TRUE(!session.IsXamlStoryboardRecEnabled());

        // M3 Iteration 5 Regression (Bug 2): Live SetLanguage("zh") updates Design Data preset button label while HudWorkbench.xaml is open
        {
            auto readDropdownBtnLabel = [&](const char* fieldName) -> std::string {
                aero::UnifiedValue btnVal{};
                if (!host.ReadScriptMember(rootObj, fieldName, btnVal)) return {};
                const auto* btnRef = std::get_if<aero::rs_rt::ObjectRef>(&btnVal);
                if (!btnRef || !btnRef->valid()) return {};
                std::vector<aero::ObjectRef> queue{*btnRef};
                for (std::size_t qi = 0u; qi < queue.size(); ++qi) {
                    const aero::ObjectRef cur = queue[qi];
                    aero::UnifiedValue tnVal{};
                    if (host.InvokeScriptMethod(cur, "GetTypeName", {}, &tnVal)) {
                        std::string tn;
                        if (const auto* sv = std::get_if<aero::StringValue>(&tnVal)) tn = sv->str();
                        else if (const auto* sp = std::get_if<std::string>(&tnVal)) tn = *sp;
                        else if (const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&tnVal);
                                 ref && ref->valid() && ref->kind == aero::rs_rt::ObjectKind::String) {
                            if (const auto sview = host.Domains().stringViewAcrossDomains(*ref)) {
                                tn.assign(sview->data(), sview->size());
                            }
                        }
                        if (tn == "TextBlock") {
                            return invokeStr(cur, "get_Text");
                        }
                    }
                    aero::UnifiedValue cntVal{};
                    if (host.InvokeScriptMethod(cur, "ChildCount", {}, &cntVal)) {
                        const auto* cntPtr = std::get_if<std::int64_t>(&cntVal);
                        const std::int64_t cnt = cntPtr ? *cntPtr : 0;
                        for (std::int64_t ci = 0; ci < cnt; ++ci) {
                            aero::UnifiedValue chVal{};
                            if (host.InvokeScriptMethod(cur, "ChildAt", {aero::UnifiedValue{ci}}, &chVal)) {
                                if (const auto* chRef = std::get_if<aero::rs_rt::ObjectRef>(&chVal);
                                    chRef && chRef->valid()) {
                                    queue.push_back(*chRef);
                                }
                            }
                        }
                    }
                }
                return {};
            };
            CHECK_TRUE(readDropdownBtnLabel("_btnXamlDesignDataPreset") == "Design Data: Legendary");
            CHECK_TRUE(session.SetLanguage("zh"));
            session.StepFrame(0.016f);
            CHECK_TRUE(readDropdownBtnLabel("_btnXamlDesignDataPreset") == "\xE8\xAE\xBE\xE8\xAE\xA1\xE6\x95\xB0\xE6\x8D\xAE: \xE4\xBC\xA0\xE8\xAF\xB4\xE6\xBB\xA1\xE5\x80\xBC");
            EditorCommandPayload defPreset{};
            defPreset.textPayload = "Default";
            defPreset.SetExtraString("preset", "Default");
            CHECK_TRUE(session.ExecuteCommand("set_design_data_preset", defPreset));
            session.StepFrame(0.016f);
            CHECK_TRUE(readDropdownBtnLabel("_btnXamlDesignDataPreset") == "\xE8\xAE\xBE\xE8\xAE\xA1\xE6\x95\xB0\xE6\x8D\xAE: \xE9\xBB\x98\xE8\xAE\xA4");
            CHECK_TRUE(session.SetLanguage("en"));
            session.StepFrame(0.016f);
            CHECK_TRUE(readDropdownBtnLabel("_btnXamlDesignDataPreset") == "Design Data: Default");
            CHECK_TRUE(session.SetLanguage("zh"));
            session.StepFrame(0.016f);
            CHECK_TRUE(readDropdownBtnLabel("_btnXamlDesignDataPreset") == "\xE8\xAE\xBE\xE8\xAE\xA1\xE6\x95\xB0\xE6\x8D\xAE: \xE9\xBB\x98\xE8\xAE\xA4");
            CHECK_TRUE(session.SetLanguage("en"));
            session.StepFrame(0.016f);
            CHECK_TRUE(readDropdownBtnLabel("_btnXamlDesignDataPreset") == "Design Data: Default");
        }

        // Bug 3: CloseDocumentTab on active leaf at depth 3 preserves ancestor breadcrumb & consistent Live Backdrop
        std::vector<std::string> tabsToClose;
        for (const auto& t : session.OpenDocumentTabs()) {
            tabsToClose.push_back(t.relPath);
        }
        for (const auto& rel : tabsToClose) {
            EditorCommandPayload cl{};
            cl.assetPath = rel;
            cl.SetExtraBool("force", true);
            (void)session.ExecuteCommand("close_document_tab", cl);
        }
        CHECK_TRUE(session.OpenDocumentTabs().empty());

        EditorCommandPayload opScene3{};
        opScene3.assetPath = "scenes/MainWorld.ascene";
        CHECK_TRUE(session.ExecuteCommand("open_asset", opScene3));
        session.StepFrame(0.016f);

        EditorCommandPayload drillXaml3{};
        drillXaml3.assetPath = "ui/HudWorkbench.xaml";
        drillXaml3.entityId = 2u;
        CHECK_TRUE(session.ExecuteCommand("drill_down", drillXaml3));
        session.StepFrame(0.016f);

        EditorCommandPayload drillAmob3{};
        drillAmob3.assetPath = "animations/NewMotion1.amob";
        CHECK_TRUE(session.ExecuteCommand("drill_down", drillAmob3));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.BreadcrumbStack().size() == 3u);

        EditorCommandPayload closeLeaf3{};
        closeLeaf3.assetPath = "animations/NewMotion1.amob";
        closeLeaf3.SetExtraBool("force", true);
        CHECK_TRUE(session.ExecuteCommand("close_document_tab", closeLeaf3));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.ActiveDocumentRelPath() == "ui/HudWorkbench.xaml");
        CHECK_TRUE(session.BreadcrumbStack().size() == 2u);
        bool lbAfterCloseLeaf3 = false;
        CHECK_TRUE(readBool("_liveBackdropEnabled", lbAfterCloseLeaf3) && lbAfterCloseLeaf3);

        // Close parent MainWorld.ascene -> depth 1, then re-drill into NewMotion1.amob and close active leaf at depth 2 -> depth 1, lb == false
        EditorCommandPayload closeRoot2{};
        closeRoot2.assetPath = "scenes/MainWorld.ascene";
        closeRoot2.SetExtraBool("force", true);
        CHECK_TRUE(session.ExecuteCommand("close_document_tab", closeRoot2));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.BreadcrumbStack().size() == 1u);

        CHECK_TRUE(session.ExecuteCommand("drill_down", drillAmob3));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.BreadcrumbStack().size() == 2u);
        CHECK_TRUE(session.ExecuteCommand("close_document_tab", closeLeaf3));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.ActiveDocumentRelPath() == "ui/HudWorkbench.xaml");
        CHECK_TRUE(session.BreadcrumbStack().size() == 1u);
        bool lbAfterCloseLeaf2 = true;
        CHECK_TRUE(readBool("_liveBackdropEnabled", lbAfterCloseLeaf2) && !lbAfterCloseLeaf2);

        // Bug 2: OpenProject + drill_down with non-ACP UTF-8 filenames (테스트_Star_é.amob & ../animations/测试_BoostOrb_é.amob)
        const ScopedTempDir u8ProjGuard("m3_u8");
        const std::filesystem::path& u8Proj = u8ProjGuard.path;
        std::filesystem::create_directories(u8Proj / "animations", ec);
        std::filesystem::create_directories(u8Proj / "ui", ec);
        std::filesystem::create_directories(u8Proj / "scripts", ec);
        {
            std::ofstream ap(u8Proj / "project.aeroproj", std::ios::binary);
            ap << "{\n"
               << "  \"schemaVersion\": 2,\n"
               << "  \"projectName\": \"U8Regression\",\n"
               << "  \"defaultRenderMode\": \"UI\",\n"
               << "  \"startupXamlPath\": \"ui/\xE7\x95\x8C\xE9\x9D\xA2_Hud.xaml\"\n"
               << "}\n";
        }
        {
            EditorTransactionBus mBus;
            MotionAuthoringController mCtrl(mBus);
            std::string mErr;
            CHECK_TRUE(mCtrl.CreateBlankDocument("U8Orb", 128.0f, 128.0f, &mErr));
            CHECK_TRUE(mCtrl.SaveAmobFile(u8Proj / std::filesystem::u8path("animations/\xE6\xB5\x8B\xE8\xAF\x95_BoostOrb_\xC3\xA9.amob"), &mErr));
            CHECK_TRUE(mCtrl.SaveAmobFile(u8Proj / std::filesystem::u8path("animations/\xED\x85\x8C\xEC\x8A\xA4\xED\x8A\xB8_Star_\xC3\xA9.amob"), &mErr));
        }
        {
            std::ofstream xo(u8Proj / std::filesystem::u8path("ui/\xE7\x95\x8C\xE9\x9D\xA2_Hud.xaml"), std::ios::binary);
            xo << "<!-- @aero-asset guid=55555555-5555-4555-8555-555555555555 -->\n"
               << "<Window xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
               << "        xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\">\n"
               << "    <StackPanel>\n"
               << "        <MotionView x:Name=\"OrbU8\" Source=\"../animations/\xE6\xB5\x8B\xE8\xAF\x95_BoostOrb_\xC3\xA9.amob\"/>\n"
               << "        <MotionView x:Name=\"OrbNonAcp\" Source=\"../animations/\xED\x85\x8C\xEC\x8A\xA4\xED\x8A\xB8_Star_\xC3\xA9.amob\"/>\n"
               << "    </StackPanel>\n"
               << "</Window>\n";
        }
        {
            StudioWorkbenchSession u8Session(cfg);
            std::string u8Err;
            CHECK_TRUE(u8Session.InitializeUI(&u8Err));
            CHECK_TRUE(u8Session.OpenProject(u8Proj, &u8Err));
            u8Session.StepFrame(0.016f);
            CHECK_TRUE(u8Session.ActiveEditorContextMode() == EditorContextMode::Xaml);

            const int orb1Id = u8Session.XamlController().Dom().FindElementByName("OrbU8");
            const int orb2Id = u8Session.XamlController().Dom().FindElementByName("OrbNonAcp");
            CHECK_TRUE(orb1Id >= 0 && orb2Id >= 0);

            EditorCommandPayload drillU8{};
            drillU8.SetExtraInt("elementId", orb1Id);
            CHECK_TRUE(u8Session.ExecuteCommand("drill_down", drillU8));
            u8Session.StepFrame(0.016f);
            CHECK_TRUE(u8Session.ActiveEditorContextMode() == EditorContextMode::Motion);
            CHECK_TRUE(u8Session.ExecuteCommand("breadcrumb_pop"));
            u8Session.StepFrame(0.016f);

            EditorCommandPayload drillNonAcp{};
            drillNonAcp.SetExtraInt("elementId", orb2Id);
            CHECK_TRUE(u8Session.ExecuteCommand("drill_down", drillNonAcp));
            u8Session.StepFrame(0.016f);
            CHECK_TRUE(u8Session.ActiveEditorContextMode() == EditorContextMode::Motion);
        }

        // M3 Iteration 5 Regression (Bug 1): StageBackdropSurface::LoadReferenceImage & AssetPreviewRegistry on non-ACP UTF-8 path (u8_테스트_é.bmp)
        {
            const std::filesystem::path bmpPath =
                u8Proj / std::filesystem::u8path("u8_\xED\x85\x8C\xEC\x8A\xA4\xED\x8A\xB8_\xC3\xA9.bmp");
            const std::uint8_t bmpBytes[70] = {
                // BITMAPFILEHEADER (14 bytes)
                'B', 'M',
                70, 0, 0, 0,   // file size = 70
                0, 0, 0, 0,    // reserved
                54, 0, 0, 0,   // pixel data offset = 54
                // BITMAPINFOHEADER (40 bytes)
                40, 0, 0, 0,   // header size = 40
                2, 0, 0, 0,    // width = 2
                2, 0, 0, 0,    // height = 2
                1, 0,          // planes = 1
                24, 0,         // bpp = 24
                0, 0, 0, 0,    // compression = BI_RGB
                16, 0, 0, 0,   // image size = 16
                0, 0, 0, 0,    // x ppm
                0, 0, 0, 0,    // y ppm
                0, 0, 0, 0,    // colors used
                0, 0, 0, 0,    // colors important
                // 2x2 BGR rows padded to 4-byte boundary (8 bytes/row)
                0x20, 0x40, 0xFF, 0x20, 0x80, 0x40, 0, 0,
                0xFF, 0x40, 0x20, 0x80, 0xFF, 0x80, 0, 0
            };
            {
                std::ofstream bf(bmpPath, std::ios::binary);
                CHECK_TRUE(bf.is_open());
                bf.write(reinterpret_cast<const char*>(bmpBytes), sizeof(bmpBytes));
                CHECK_TRUE(bf.good());
            }

            aero_studio::bridge::StageBackdropSurface backdrop("viewport://backdrop_u8_test");
            backdrop.OnViewportVisibilityChanged(true);
            backdrop.OnViewportResized({64u, 64u, 64u, 64u, 1.0f});
            std::string bmpErr;
            CHECK_TRUE(backdrop.LoadReferenceImage(bmpPath, &bmpErr));
            aero_studio::bridge::ViewportFrameOutput frame{};
            CHECK_TRUE(backdrop.PollFrameOutput(frame));
            CHECK_TRUE(frame.overlayBadgeText ==
                       "Stage Backdrop: u8_\xED\x85\x8C\xEC\x8A\xA4\xED\x8A\xB8_\xC3\xA9.bmp");

            aero_studio::bridge::AssetPreviewRegistry previewReg;
            aero_studio::bridge::AssetPreviewOutput previewOut{};
            std::string prevErr;
            CHECK_TRUE(previewReg.InspectAsset(
                bmpPath, "u8_\xED\x85\x8C\xEC\x8A\xA4\xED\x8A\xB8_\xC3\xA9.bmp", previewOut, &prevErr));
            CHECK_TRUE(previewOut.pixelWidth == 2u && previewOut.pixelHeight == 2u);
        }

        // M3 Iteration 6 Regression (Challenger r5 Findings 1-2):
        // When Split .rs is active on .amob during live SetLanguage("zh") / SetLanguage("en"),
        // _btnMotionSplitScript preserves its Theme.Accent bgRgba highlight and _splitRsHeaderTitle updates live.
        {
            auto readObjMember = [&](const aero::ObjectRef& obj, const char* member) -> aero::ObjectRef {
                aero::UnifiedValue v{};
                if (!host.ReadScriptMember(obj, member, v)) return {};
                const auto* p = std::get_if<aero::rs_rt::ObjectRef>(&v);
                return p ? *p : aero::ObjectRef{};
            };
            auto readNodeBgRgba = [&](const char* member, std::uint32_t& outRgba) -> bool {
                const aero::ObjectRef ref = readObjMember(rootObj, member);
                if (!ref.valid()) return false;
                aero::UnifiedValue nhVal{};
                aero::NativeHandle nh{};
                if (!host.ReadScriptMember(ref, "__nativeHandle", nhVal) || !nhVal.tryGetNativeHandle(nh)) {
                    return false;
                }
                const auto nid = host.World().ResolveHandle(nh);
                if (!nid.IsValid() || !host.World().IsAlive(nid)) return false;
                const auto* vn = host.World().GetNode(nid);
                if (!vn) return false;
                outRgba = vn->box.bgRgba;
                return true;
            };

            if (session.IsCompanionSplitActive()) {
                CHECK_TRUE(session.ExecuteCommand("toggle_split_rs"));
                session.StepFrame(0.016f);
            }
            CHECK_TRUE(session.SetLanguage("en"));
            session.StepFrame(0.016f);

            EditorCommandPayload opSceneR6{};
            opSceneR6.assetPath = "scenes/MainWorld.ascene";
            CHECK_TRUE(session.ExecuteCommand("open_asset", opSceneR6));
            session.StepFrame(0.016f);

            EditorCommandPayload drillXamlR6{};
            drillXamlR6.assetPath = "ui/HudWorkbench.xaml";
            drillXamlR6.entityId = 2u;
            CHECK_TRUE(session.ExecuteCommand("drill_down", drillXamlR6));
            session.StepFrame(0.016f);

            EditorCommandPayload drillAmobR6{};
            drillAmobR6.assetPath = "animations/NewMotion1.amob";
            CHECK_TRUE(session.ExecuteCommand("drill_down", drillAmobR6));
            session.StepFrame(0.016f);
            CHECK_TRUE(session.ActiveEditorContextMode() == EditorContextMode::Motion);

            std::uint32_t splitBgInactive = 0u;
            CHECK_TRUE(readNodeBgRgba("_btnMotionSplitScript", splitBgInactive));
            std::uint32_t accentRefBg = 0u;
            CHECK_TRUE(readNodeBgRgba("_btnMotionLiveBackdrop", accentRefBg));
            CHECK_TRUE(accentRefBg != splitBgInactive);

            CHECK_TRUE(session.ExecuteCommand("toggle_split_rs"));
            session.StepFrame(0.016f);
            CHECK_TRUE(session.IsCompanionSplitActive());

            std::uint32_t splitBgActive = 0u;
            CHECK_TRUE(readNodeBgRgba("_btnMotionSplitScript", splitBgActive));
            CHECK_TRUE(splitBgActive == accentRefBg);

            const aero::ObjectRef splitHeaderTitle = readObjMember(rootObj, "_splitRsHeaderTitle");
            CHECK_TRUE(splitHeaderTitle.valid());
            const std::string enHeader = invokeStr(splitHeaderTitle, "get_Text");
            CHECK_TRUE(enHeader.rfind("Split .rs: ", 0) == 0);

            CHECK_TRUE(session.SetLanguage("zh"));
            session.StepFrame(0.016f);
            std::uint32_t splitBgAfterZh = 0u;
            CHECK_TRUE(readNodeBgRgba("_btnMotionSplitScript", splitBgAfterZh));
            CHECK_TRUE(splitBgAfterZh == accentRefBg);
            const std::string zhHeader = invokeStr(splitHeaderTitle, "get_Text");
            CHECK_TRUE(zhHeader.rfind("\xE5\x88\x86\xE5\xB1\x8F .rs: ", 0) == 0);

            CHECK_TRUE(session.SetLanguage("en"));
            session.StepFrame(0.016f);
            std::uint32_t splitBgAfterEn = 0u;
            CHECK_TRUE(readNodeBgRgba("_btnMotionSplitScript", splitBgAfterEn));
            CHECK_TRUE(splitBgAfterEn == accentRefBg);
            const std::string enHeaderBack = invokeStr(splitHeaderTitle, "get_Text");
            CHECK_TRUE(enHeaderBack.rfind("Split .rs: ", 0) == 0);
        }
    }

    std::cout << "[PASS] TestM3CompositionLiveBackdropAndBindingLoop passed.\n";
    return 0;
}

int TestM4CapabilityPruningAndPlayDebug() {
    using namespace aero_studio;

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 860u;

    auto readBoolMember = [&](aero::AeroAppHost& host, const aero::ObjectRef& obj, const char* name) -> bool {
        aero::UnifiedValue v{};
        if (!host.ReadScriptMember(obj, name, v)) return false;
        if (const auto* bp = std::get_if<bool>(&v)) return *bp;
        return false;
    };
    auto readObjMember = [&](aero::AeroAppHost& host, const aero::ObjectRef& obj, const char* name) -> aero::ObjectRef {
        aero::UnifiedValue v{};
        if (!host.ReadScriptMember(obj, name, v)) return {};
        if (const auto* r = std::get_if<aero::rs_rt::ObjectRef>(&v)) return *r;
        return {};
    };
    auto readStrValue = [&](aero::AeroAppHost& host, const aero::UnifiedValue& v) -> std::string {
        if (const auto* sv = std::get_if<aero::StringValue>(&v)) return sv->str();
        if (const auto* sp = std::get_if<std::string>(&v)) return *sp;
        if (const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&v);
            ref && ref->valid() && ref->kind == aero::rs_rt::ObjectKind::String) {
            if (const auto sv = host.Domains().stringViewAcrossDomains(*ref)) {
                return std::string(*sv);
            }
        }
        return {};
    };
    auto readStrMember = [&](aero::AeroAppHost& host, const aero::ObjectRef& obj, const char* name) -> std::string {
        aero::UnifiedValue v{};
        if (!host.ReadScriptMember(obj, name, v)) return {};
        return readStrValue(host, v);
    };
    auto invokeStr = [&](aero::AeroAppHost& host, const aero::ObjectRef& obj, const char* method) -> std::string {
        aero::UnifiedValue out{};
        if (!host.InvokeScriptMethod(obj, method, {}, &out)) return {};
        return readStrValue(host, out);
    };

    // 1. UI-only morphology (cloned tests/fixtures/xaml_binding)
    {
        const ScopedTempDir hudGuard("m4_hud");
        std::error_code ec;
        std::filesystem::copy(
            std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/xaml_binding",
            hudGuard.path,
            std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
            ec);
        CHECK_TRUE(!ec);

        StudioWorkbenchSession session(cfg);
        CHECK_TRUE(session.InitializeUI());
        CHECK_TRUE(session.OpenProject(hudGuard.path));
        session.StepFrame(0.016f);

        auto& host = session.AppHost();
        const aero::ObjectRef rootObj = host.RootScriptObject();
        CHECK_TRUE(rootObj.valid());
        CHECK_TRUE(session.Settings().CapabilitiesSummary() == "ui,motion,script");
        CHECK_TRUE(invokeStr(host, rootObj, "HostGetCapabilitiesSummary") == "ui,motion,script");
        CHECK_TRUE(!readObjMember(host, rootObj, "_miEntity").valid());
        CHECK_TRUE(!session.ExecuteCommand("create_cube"));
        CHECK_TRUE(session.SchemaDoc().NodeCount() == 0u);
        CHECK_TRUE(session.RunProjectValidation().errorCount == 0u);
        CHECK_TRUE(session.ExecuteCommand("play"));
        CHECK_TRUE(session.ActiveRuntimeBridge().RunMode() == bridge::RuntimeRunMode::StandaloneUiRunner);
        CHECK_TRUE(session.ActiveRuntimeBridge().IsRunning());
        CHECK_TRUE(session.ExecuteCommand("stop"));
    }

    // 2. 2D morphology (cloned tests/fixtures/tilemap_session)
    {
        const ScopedTempDir platGuard("m4_plat2d");
        std::error_code ec;
        std::filesystem::copy(
            std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/tilemap_session",
            platGuard.path,
            std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
            ec);
        CHECK_TRUE(!ec);

        StudioWorkbenchSession session(cfg);
        CHECK_TRUE(session.InitializeUI());
        CHECK_TRUE(session.OpenProject(platGuard.path));
        session.StepFrame(0.016f);

        auto& host = session.AppHost();
        const aero::ObjectRef rootObj = host.RootScriptObject();
        CHECK_TRUE(rootObj.valid());
        CHECK_TRUE(session.Settings().startupXamlPath.empty());
        CHECK_TRUE(session.RunProjectValidation().errorCount == 0u);
        const std::string hostCaps = invokeStr(host, rootObj, "HostGetCapabilitiesSummary");
        CHECK_TRUE(hostCaps.find("scene2d") != std::string::npos);
        CHECK_TRUE(readBoolMember(host, rootObj, "_vpIs2DMode"));
        CHECK_TRUE(readBoolMember(host, rootObj, "_vpGridOn"));

        // 2b. 2D -> UI project switch in same session resets _vpIs2DMode to false (M4 R2 Challenger Finding 1)
        const ScopedTempDir hudSwitchGuard("m4_2d_to_ui");
        std::filesystem::copy(
            std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/xaml_binding",
            hudSwitchGuard.path,
            std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
            ec);
        CHECK_TRUE(!ec);
        CHECK_TRUE(session.OpenProject(hudSwitchGuard.path));
        session.StepFrame(0.016f);
        CHECK_TRUE(!readBoolMember(host, rootObj, "_vpIs2DMode"));
        CHECK_TRUE(session.ShowWorldGrid());
    }

    // 3. 3D headless script tick & debugger breakpoint (cloned tests/fixtures/inspector_session)
    {
        const ScopedTempDir p3dGuard("m4_3d_dbg");
        std::error_code ec;
        std::filesystem::copy(
            std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/inspector_session",
            p3dGuard.path,
            std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
            ec);
        CHECK_TRUE(!ec);

        StudioWorkbenchSession session(cfg);
        CHECK_TRUE(session.InitializeUI());
        CHECK_TRUE(session.OpenProject(p3dGuard.path));
        session.StepFrame(0.016f);

        EditorCommandPayload openScr{};
        openScr.assetPath = "scripts/CrateMover.rs";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openScr));
        EditorCommandPayload bp{};
        bp.breakpointLine = 19;
        CHECK_TRUE(session.ExecuteCommand("dbg_toggle_breakpoint", bp));

        CHECK_TRUE(session.ExecuteCommand("play"));
        for (int i = 0; i < 3; ++i) {
            session.StepFrame(0.016f);
        }
        CHECK_TRUE(session.ActiveRuntimeBridge().IsPaused());

        EditorCommandPayload watchPay{};
        watchPay.watchExpr = "Ticks";
        CHECK_TRUE(session.ExecuteCommand("dbg_eval_watch", watchPay));

        auto& host = session.AppHost();
        const aero::ObjectRef rootObj = host.RootScriptObject();
        const aero::ObjectRef dbgStatusTb = readObjMember(host, rootObj, "DebugStatusText");
        const aero::ObjectRef dbgWatchTb = readObjMember(host, rootObj, "DebugWatchResultText");
        CHECK_TRUE(dbgStatusTb.valid() && dbgWatchTb.valid());
        const std::string dbgSt = invokeStr(host, dbgStatusTb, "get_Text");
        const std::string watchRes = invokeStr(host, dbgWatchTb, "get_Text");
        if (dbgSt.find("Stops: 1") == std::string::npos || watchRes.find("Ticks =") == std::string::npos) {
            std::cerr << "[DIAG] dbgSt='" << dbgSt << "' watchRes='" << watchRes << "'\n";
        }
        CHECK_TRUE(dbgSt.find("PAUSED") != std::string::npos);
        CHECK_TRUE(dbgSt.find("BPs: 1") != std::string::npos);
        CHECK_TRUE(dbgSt.find("Stops: 1") != std::string::npos);
        CHECK_TRUE(watchRes.find("Ticks =") != std::string::npos);

        const std::string dockLayout = invokeStr(host, rootObj, "HostSerializeFullLayout");
        CHECK_TRUE(dockLayout.find("debugger") != std::string::npos);
        CHECK_TRUE(session.ExecuteCommand("stop"));
    }

    // 4. Corrupt .aeroproj rejection
    {
        const ScopedTempDir corruptGuard("m4_corrupt");
        std::filesystem::create_directories(corruptGuard.path / "ui");
        std::ofstream badOut(corruptGuard.path / "project.aeroproj", std::ios::binary);
        badOut << "{ \"format\": \"aeroproj-v2\", \"capabilities\": [ BROKEN JSON :::";
        badOut.close();

        StudioWorkbenchSession session(cfg);
        CHECK_TRUE(session.InitializeUI());
        std::string err;
        CHECK_TRUE(!session.OpenProject(corruptGuard.path, &err));
        CHECK_TRUE(!err.empty());
    }

    // 5. UI-only project with stray .ascene opens startupXamlPath instead of stray .ascene (M4 R2 Challenger Finding 2)
    //    and explicit --theme overrides .aerocache/preferences.json (M4 R2 Challenger Finding 3)
    {
        const ScopedTempDir strayGuard("m4_ui_stray_scene");
        std::error_code ec;
        std::filesystem::copy(
            std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/xaml_binding",
            strayGuard.path,
            std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
            ec);
        CHECK_TRUE(!ec);
        {
            std::ofstream projOut(strayGuard.path / "project.aeroproj", std::ios::binary);
            projOut << R"({"format":"aeroproj-v2","projectName":"UiStray","defaultRenderMode":"ui","startupXamlPath":"ui/HudWorkbench.xaml"})";
        }
        std::filesystem::create_directories(strayGuard.path / "scenes", ec);
        std::filesystem::copy_file(
            std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/tilemap_session/scenes/Level1.ascene",
            strayGuard.path / "scenes/Stray.ascene",
            std::filesystem::copy_options::overwrite_existing,
            ec);
        CHECK_TRUE(!ec);
        std::filesystem::create_directories(strayGuard.path / ".aerocache", ec);
        {
            std::ofstream prefOut(strayGuard.path / ".aerocache/preferences.json", std::ios::binary);
            prefOut << R"({"theme":"Midnight"})";
        }

        WorkbenchConfig themeCfg = cfg;
        themeCfg.initialTheme = "Light";
        themeCfg.themeExplicitlySet = true;
        StudioWorkbenchSession session(themeCfg);
        CHECK_TRUE(session.InitializeUI());
        CHECK_TRUE(session.OpenProject(strayGuard.path));
        session.StepFrame(0.016f);

        CHECK_TRUE(session.ActiveThemeId() == "Light");
        CHECK_TRUE(session.ActiveDocumentRelPath() == "ui/HudWorkbench.xaml");
        CHECK_TRUE(session.ActiveEditorContextMode() == EditorContextMode::Xaml);
        CHECK_TRUE(session.SchemaDoc().NodeCount() == 0u);
    }

    // 6. Scene Transform (3 rows) -> Motion Transform (9 rows) PropertyGrid reconciliation removes all old rows (M4 R2 Reviewer Finding 1)
    {
        const ScopedTempDir recGuard("m4_reconcile_rows");
        std::error_code ec;
        std::filesystem::copy(
            std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/inspector_session",
            recGuard.path,
            std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
            ec);
        CHECK_TRUE(!ec);
        CHECK_TRUE(SeedBlankAmobInTempWorkspace(recGuard.path));
        std::filesystem::create_directories(recGuard.path / "ui", ec);
        std::filesystem::copy_file(
            std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/xaml_binding/ui/HudWorkbench.xaml",
            recGuard.path / "ui/HudWorkbench.xaml",
            std::filesystem::copy_options::overwrite_existing,
            ec);
        CHECK_TRUE(!ec);

        StudioWorkbenchSession session(cfg);
        CHECK_TRUE(session.InitializeUI());
        CHECK_TRUE(session.OpenProject(recGuard.path));
        session.StepFrame(0.016f);

        auto& host = session.AppHost();
        const aero::ObjectRef rootObj = host.RootScriptObject();
        const aero::ObjectRef insp = readObjMember(host, rootObj, "EntityInspector");
        CHECK_TRUE(insp.valid());

        auto getCardChildren = [&](const char* cardKey) -> std::int64_t {
            aero::UnifiedValue out{};
            if (!host.InvokeScriptMethod(insp, "GetCardBodyChildCount", {aero::UnifiedValue{aero::StringValue{std::string_view{cardKey}}}}, &out)) {
                return -1;
            }
            if (const auto* iv = std::get_if<std::int64_t>(&out)) return *iv;
            if (const auto* dv = std::get_if<double>(&out)) return static_cast<std::int64_t>(*dv);
            return -1;
        };

        // Scene entity selected on startup has Transform card with 3 rows (Position, Rotation, Scale)
        CHECK_TRUE(getCardChildren("Transform") == 3);

        // Open .amob and select a Motion bone node -> Transform card must have 5 merged MotionNode rows (Position vec2, Rotation, Scale vec2, Opacity, Hidden; 0 stale Scene rows!)
        EditorCommandPayload openAmob{};
        openAmob.assetPath = "animations/NewMotion1.amob";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openAmob));
        session.StepFrame(0.016f);
        CHECK_TRUE(getCardChildren("Transform") == 5);

        // Drill-down from scene -> XAML + xaml_select_element preserves breadcrumb stack (M4 R2 Reviewer Finding 2)
        EditorCommandPayload openScene{};
        openScene.assetPath = "scenes/Playground3D.ascene";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openScene));
        EditorCommandPayload ddPay{};
        ddPay.assetPath = "ui/HudWorkbench.xaml";
        CHECK_TRUE(session.ExecuteCommand("drill_down", ddPay));
        CHECK_TRUE(session.BreadcrumbStack().size() == 2u);
        const auto& dom = session.XamlController().Dom();
        for (const auto& el : dom.Elements()) {
            const auto xn = dom.GetAttributeValue(el.id, "x:Name");
            if (xn && *xn == "EnergyBar") {
                EditorCommandPayload selPay{};
                selPay.entityId = static_cast<std::uint64_t>(el.id);
                selPay.SetExtraString("elementId", std::to_string(el.id));
                CHECK_TRUE(session.ExecuteCommand("xaml_select_element", selPay));
                break;
            }
        }
        CHECK_TRUE(session.BreadcrumbStack().size() == 2u);
        CHECK_TRUE(session.ActiveEditorContextMode() == EditorContextMode::Xaml);
    }

    std::cout << "[PASS] TestM4CapabilityPruningAndPlayDebug passed.\n";
    return 0;
}

int TestAnim2DAssetMove() {
    using namespace aero_studio;
    ScopedTempDir ws("anim2d_asset_move");
    CHECK_TRUE(ProjectSettings{}.SaveToFile(ws.path / "project.aeroproj"));
    std::filesystem::create_directories(ws.path / "actors");
    std::filesystem::create_directories(ws.path / "archive");
    const auto atlas = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/actor_binding/textures/CyberAtlas.png";
    for (const char* target : {"actors/A.png", "Shadow.png", "actors/Shadow.png"})
        CHECK_TRUE(std::filesystem::copy_file(atlas, ws.path / target));
    const auto content = [](std::string rootPath, std::string localPath, std::string shadowLocal) {
        return "@aero-anim2d version=5\r\nactor name=\"Unit\"\r\n"
               "slot name=\"body\" tex=\"" + rootPath + "\" normal=\"" + localPath +
               "\" mask=\"{12345678-9abc-def0-1234-56789abcdef0}\" # tex=\"actors/A.png\"\r\n"
               "slot name=\"shadow\" tex=\"Shadow.png\" emissive=\"" + shadowLocal + "\"\r\n"
               "audio name=\"Alias\" path=\"" + localPath + "\"\r\n"
               "skin name=\"Blue\" body=\"" + localPath + "\"\r\n"
               "state name=\"Idle\" clip=\"actors/A.png\"\r\n"
               "mount name=\"Test\" mask=\"actors/A.png\"\r\n"
               "event payload=\"not a path: tex=\\\"actors/A.png\\\"\"";
    };
    const std::string original = content("actors/A.png", "./A.png", "./Shadow.png");
    std::ofstream(ws.path / "actors/U.anim2d", std::ios::binary) << original;
    auto read = [&](const char* name) {
        std::ifstream file(ws.path / name, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(file), {});
    };
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error) && session.OpenProject(ws.path, &error));
    auto guid = [&](const char* p) {
        const auto* rec = session.Assets().FindByRelativePath(p);
        return rec ? rec->guid : realscript::text::AssetGuid{};
    };
    const auto texGuid = guid("actors/A.png");
    CHECK_TRUE(texGuid.valid());
    auto depends = [&](const char* owner) {
        const auto* rec = session.Assets().FindByRelativePath(owner);
        return rec && rec->outgoingDeps.count(texGuid) != 0;
    };
    CHECK_TRUE(depends("actors/U.anim2d"));
    EditorCommandPayload rename{};
    rename.assetPath = "actors/A.png"; rename.textPayload = "New Atlas.png";
    CHECK_TRUE(session.ExecuteCommand("rename_asset", rename));
    CHECK_TRUE(guid("actors/New Atlas.png") == texGuid && depends("actors/U.anim2d"));
    CHECK_TRUE(read("actors/U.anim2d") == content("actors/New Atlas.png", "./New Atlas.png", "./Shadow.png"));
    CHECK_TRUE(session.ExecuteCommand("undo") && read("actors/U.anim2d") == original);
    CHECK_TRUE(session.ExecuteCommand("redo"));
    CHECK_TRUE(session.ExecuteCommand("move_asset:actors/New Atlas.png->archive"));
    CHECK_TRUE(read("actors/U.anim2d") == content("archive/New Atlas.png", "../archive/New Atlas.png", "./Shadow.png"));
    CHECK_TRUE(guid("archive/New Atlas.png") == texGuid && depends("actors/U.anim2d"));
    // Moving the file that *owns* relative references must also preserve its targets.
    CHECK_TRUE(session.ExecuteCommand("move_asset:actors/U.anim2d->archive"));
    CHECK_TRUE(read("archive/U.anim2d") == content("archive/New Atlas.png", "New Atlas.png", "./Shadow.png"));
    CHECK_TRUE(depends("archive/U.anim2d"));
    CHECK_TRUE(read("archive/U.anim2d").find("# tex=\"actors/A.png\"") != std::string::npos);
    return 0;
}

int TestOutlinerSelectionRetainsControlsAndInlineEditor() {
    using namespace aero_studio;
    const ScopedTempDir workspace("outliner_selection");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/tilemap_session",
        workspace.path, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
    CHECK_TRUE(!ec);

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(cfg);
    CHECK_TRUE(session.InitializeUI(nullptr));
    CHECK_TRUE(session.OpenProject(workspace.path, nullptr));
    session.StepFrame(0.016f);

    auto& host = session.AppHost();
    const auto root = host.RootScriptObject();
    const auto idArg = [](std::int64_t id) { return aero::UnifiedValue{id}; };
    const auto stringArg = [](std::string_view text) { return aero::UnifiedValue{aero::StringValue{text}}; };
    const auto object = [](const aero::UnifiedValue& value) {
        const auto* ref = std::get_if<aero::ObjectRef>(&value);
        return ref ? *ref : aero::ObjectRef{};
    };
    const auto rowHeader = [&](std::int64_t id) {
        aero::UnifiedValue out{};
        return host.InvokeScriptMethod(root, "OutlinerRowHeaderForEntity", {idArg(id)}, &out)
            ? object(out) : aero::ObjectRef{};
    };
    const auto renameBox = [&] {
        aero::UnifiedValue out{};
        return host.ReadScriptMember(root, "_outlinerRenameBox", out) ? object(out) : aero::ObjectRef{};
    };

    auto row2 = rowHeader(2);
    auto row3 = rowHeader(3);
    CHECK_TRUE(row2.valid() && row3.valid());
    const auto readText = [&](const aero::ObjectRef& control) -> std::string {
        aero::UnifiedValue value{};
        if (!host.InvokeScriptMethod(control, "get_Text", {}, &value)) return {};
        const auto* text = std::get_if<aero::StringValue>(&value);
        return text ? std::string(text->str()) : std::string{};
    };
    aero::UnifiedValue labelValue{};
    CHECK_TRUE(host.InvokeScriptMethod(row3, "ChildAt", {idArg(1)}, &labelValue));
    const auto nameLabel = object(labelValue);
    CHECK_TRUE(nameLabel.valid() && readText(nameLabel) == "PlayerHero");
    aero::UnifiedValue toolTip{};
    CHECK_TRUE(host.InvokeScriptMethod(nameLabel, "get_ToolTipBox", {}, &toolTip) && object(toolTip).valid());
    CHECK_TRUE(session.SchemaDoc().FindTreeNode(3u)->uniqueName == "Player");
    session.SelectEntity(3u);
    session.StepFrame(0.016f);
    aero::UnifiedValue uniqueNameLabel{};
    CHECK_TRUE(host.ReadScriptMember(root, "_txtInspectorUniqueName", uniqueNameLabel));
    const auto aliasLabel = object(uniqueNameLabel);
    CHECK_TRUE(aliasLabel.valid() && readText(aliasLabel) == "%Player");
    session.SelectEntity(2u);
    CHECK_TRUE(readText(aliasLabel).empty());
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostSetOutlinerFilter", {stringArg("MainCam2D")}));
    CHECK_TRUE(rowHeader(1).valid() && !rowHeader(3).valid());
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostSetOutlinerFilter", {stringArg("")}));
    // Filtering rebuilds the rows; capture the new controls for the identity checks below.
    row2 = rowHeader(2);
    row3 = rowHeader(3);
    CHECK_TRUE(row2.valid() && row3.valid());
    const auto keep2 = host.Domains().uiHeap().retain(row2);
    const auto keep3 = host.Domains().uiHeap().retain(row3);
    session.SelectEntity(2u);
    session.ToggleEntitySelection(3u);
    CHECK_TRUE(session.IsEntitySelected(2u) && session.IsEntitySelected(3u));
    CHECK_TRUE(rowHeader(2) == row2 && rowHeader(3) == row3);
    session.SetSelectedEntities({3u});
    CHECK_TRUE(!session.IsEntitySelected(2u) && session.IsEntitySelected(3u));
    CHECK_TRUE(rowHeader(2) == row2 && rowHeader(3) == row3);

    CHECK_TRUE(host.InvokeScriptMethod(root, "BeginOutlinerRename", {idArg(2)}));
    const auto editingHeader = rowHeader(2);
    const auto edit = renameBox();
    CHECK_TRUE(editingHeader.valid() && edit.valid());
    const auto keepEdit = host.Domains().uiHeap().retain(edit);
    CHECK_TRUE(host.InvokeScriptMethod(edit, "set_Text", {stringArg("unsaved draft")}));
    session.SelectEntity(3u);
    CHECK_TRUE(rowHeader(2) == editingHeader && renameBox() == edit);
    aero::UnifiedValue draft{};
    CHECK_TRUE(host.InvokeScriptMethod(edit, "get_Text", {}, &draft));
    const auto* text = std::get_if<aero::StringValue>(&draft);
    CHECK_TRUE(text && text->str() == "unsaved draft");
    CHECK_TRUE(host.InvokeScriptMethod(root, "CancelOutlinerRename"));

    // The hidden selection still updates the logical model without rebuilding a filter result.
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostSetOutlinerFilter", {stringArg("GroundTilemap")}));
    const auto filtered = rowHeader(2);
    CHECK_TRUE(filtered.valid() && !rowHeader(3).valid());
    session.SelectEntity(3u);
    CHECK_TRUE(rowHeader(2) == filtered && !rowHeader(3).valid());
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostSetOutlinerFilter", {stringArg("")}));
    CHECK_TRUE(rowHeader(3).valid());

    // Reparenting is structural and must take the full synchronization path.
    CHECK_TRUE(session.ReparentEntity(3u, 2u));
    const auto* moved = session.SchemaDoc().FindTreeNode(3u);
    CHECK_TRUE(moved && moved->parentId == 2u && rowHeader(3).valid());
    return 0;
}

int TestVisibleAssetThumbnailBudgetAndLifetime() {
    using namespace aero_studio;
    const ScopedTempDir project("visible_thumbnail_budget");
    std::error_code ec;
    std::filesystem::create_directory(project.path / "nested", ec);
    CHECK_TRUE(!ec);
    for (int i = 1000; i < 1128; ++i) {
        std::ofstream file(project.path / ("Fixture" + std::to_string(i) + ".adata"), std::ios::binary);
        file << "fixture_value=" << i << '\n';
        CHECK_TRUE(file.good());
    }
    {
        std::ofstream file(project.path / "nested/NestedCard.adata", std::ios::binary);
        file << "fixture_value=1\n";
        CHECK_TRUE(file.good());
    }

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.windowWidth = 1000u;
    cfg.windowHeight = 740u;
    cfg.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(cfg);
    CHECK_TRUE(session.InitializeUI(nullptr) && session.OpenProject(project.path, nullptr));
    session.StepFrame(0.016f);
    const auto cache = project.path / ".aerocache/thumbs";
    CHECK_TRUE(!std::filesystem::exists(cache) && session.ResidentAssetThumbnailCount() == 0u);

    auto& host = session.AppHost();
    const auto root = host.RootScriptObject();
    const auto arg = [](std::string_view text) { return aero::UnifiedValue{aero::StringValue{text}}; };
    const auto demand = [&]() -> std::string {
        aero::UnifiedValue value{};
        if (!host.InvokeScriptMethod(root, "HostAssetThumbnailDemand",
            {aero::UnifiedValue{std::int64_t{48}}}, &value)) return {};
        if (const auto* text = std::get_if<aero::StringValue>(&value)) return std::string(text->str());
        if (const auto* ref = std::get_if<aero::ObjectRef>(&value); ref && ref->valid()) {
            if (const auto s = host.Domains().uiHeap().stringView(*ref)) return std::string(*s);
        }
        return {};
    };
    const auto catalogCount = [&] {
        aero::UnifiedValue value{};
        std::int64_t count = -1;
        if (host.ReadScriptMember(root, "AssetCatalogPublishCount", value)) (void)value.tryGetInt64(count);
        return count;
    };
    CHECK_TRUE(catalogCount() > 0);
    const auto revision = catalogCount();
    CHECK_TRUE(host.InvokeScriptMethod(root, "OpenOverlayContentDrawer"));
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostSetProjectViewMode", {arg("grid")}));
    session.StepFrame(0.016f);
    CHECK_TRUE(session.ResidentAssetThumbnailCount() <= 4u);
    for (int i = 0; i < 14; ++i) session.StepFrame(0.016f);
    const auto first = demand();
    CHECK_TRUE(!first.empty() && session.ResidentAssetThumbnailCount() > 0u &&
        session.ResidentAssetThumbnailCount() <= 48u);

    aero::UnifiedValue scrollValue{};
    CHECK_TRUE(host.ReadScriptMember(root, "_projectGridScroll", scrollValue));
    const auto* scroll = std::get_if<aero::ObjectRef>(&scrollValue);
    CHECK_TRUE(scroll && scroll->valid());
    CHECK_TRUE(host.InvokeScriptMethod(*scroll, "ScrollToVerticalOffset", {aero::UnifiedValue{aero::FloatValue{900.0f}}}));
    for (int i = 0; i < 14; ++i) session.StepFrame(0.016f);
    CHECK_TRUE(!demand().empty() && demand() != first && session.ResidentAssetThumbnailCount() > 0u &&
        session.ResidentAssetThumbnailCount() <= 48u);
    CHECK_TRUE(catalogCount() == revision && !std::filesystem::exists(cache));

    CHECK_TRUE(host.InvokeScriptMethod(root, "SelectAssetFolder", {arg("nested")}));
    for (int i = 0; i < 4; ++i) session.StepFrame(0.016f);
    CHECK_TRUE(session.ResidentAssetThumbnailCount() <= 1u && catalogCount() == revision);
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostSetProjectViewMode", {arg("list")}));
    session.StepFrame(0.016f);
    CHECK_TRUE(demand().empty() && session.ResidentAssetThumbnailCount() == 0u);
    CHECK_TRUE(session.ExecuteCommand("refresh_assets"));
    CHECK_TRUE(catalogCount() == revision && !std::filesystem::exists(cache));

    const auto* record = session.Assets().FindByRelativePath("nested/NestedCard.adata");
    CHECK_TRUE(record != nullptr);
    std::filesystem::path baked;
    CHECK_TRUE(session.Assets().BakeAssetThumbnailToCache(record->guid, &baked));
    CHECK_TRUE(std::filesystem::file_size(baked) == 16u + 64u * 64u * 4u);
    return 0;
}

int TestAssetBrowserRetainsControlsAcrossSelectionAndDrawerToggle() {
    using namespace aero_studio;

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;

    StudioWorkbenchSession session(cfg);
    std::string initError;
    if (!session.InitializeUI(&initError)) {
        std::cerr << initError << '\n';
        return 1;
    }
    session.StepFrame(0.016f);
    auto& host = session.AppHost();
    const auto root = host.RootScriptObject();
    const auto str = [](std::string_view value) { return aero::UnifiedValue{aero::StringValue{value}}; };
    const auto object = [](const aero::UnifiedValue& value) {
        const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&value);
        return ref ? *ref : aero::ObjectRef{};
    };
    const auto row = [&](std::string_view path) {
        aero::UnifiedValue value{};
        (void)host.InvokeScriptMethod(root, "AssetRowHeaderForPath", {str(path)}, &value);
        return object(value);
    };

    constexpr std::string_view firstPath = "First.rs";
    constexpr std::string_view secondPath = "Second.import.rs";
    constexpr std::string_view firstSidecar = "First.rs.import";
    constexpr std::string_view secondSidecar = "Second.import.rs.IMPORT";
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostClearAssets"));
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostAddAsset", {str(firstPath), str("Script"), aero::UnifiedValue{false}}));
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostAddAsset", {str(secondPath), str("Script"), aero::UnifiedValue{false}}));
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostAddAsset", {str(firstSidecar), str("Asset"), aero::UnifiedValue{false}}));
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostAddAssetWithVcs",
        {str(secondSidecar), str("Asset"), aero::UnifiedValue{false}, str("M")}));
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostCommitAssets"));

    for (const std::string_view mode : {"tree", "grid", "list"}) {
        CHECK_TRUE(host.InvokeScriptMethod(root, "HostSetProjectViewMode", {str(mode)}));
        const auto firstRow = row(firstPath);
        const auto secondRow = row(secondPath);
        CHECK_TRUE(firstRow.valid() && secondRow.valid());
        CHECK_TRUE(!row(firstSidecar).valid() && !row(secondSidecar).valid());
        CHECK_TRUE(host.InvokeScriptMethod(root, "HostSelectAssetPath", {str(firstPath)}));
        CHECK_TRUE(host.InvokeScriptMethod(root, "HostSelectAssetPath", {str(secondPath)}));
        CHECK_TRUE(row(firstPath) == firstRow && row(secondPath) == secondRow);
    }

    const auto openMenu = [&](std::string_view path) {
        const aero::UnifiedValue coord{aero::FloatValue{24.0f}};
        if (!host.InvokeScriptMethod(root, "OpenAssetContextMenu",
                                     {str(path), aero::UnifiedValue{false}, aero::UnifiedValue{false}, coord, coord})) {
            return aero::ObjectRef{};
        }
        aero::UnifiedValue value{};
        (void)host.ReadScriptMember(root, "_activeAssetDynamicMenu", value);
        return object(value);
    };
    const auto menu = openMenu(firstPath);
    CHECK_TRUE(menu.valid() && openMenu(secondPath) == menu);
    aero::UnifiedValue menuTarget{};
    CHECK_TRUE(host.ReadScriptMember(root, "_assetContextPath", menuTarget));
    const auto* target = std::get_if<aero::StringValue>(&menuTarget);
    CHECK_TRUE(target != nullptr && target->str() == secondPath);
    CHECK_TRUE(host.InvokeScriptMethod(root, "InvalidateAssetContextMenu"));

    const auto listRow = row(secondPath);
    CHECK_TRUE(listRow.valid());
    CHECK_TRUE(host.InvokeScriptMethod(root, "OpenOverlayContentDrawer"));
    CHECK_TRUE(row(secondPath) == listRow);
    session.StepFrame(0.016f);
    CHECK_TRUE(row(secondPath) == listRow);
    CHECK_TRUE(host.InvokeScriptMethod(root, "CloseOverlayContentDrawer"));
    session.StepFrame(0.016f);
    CHECK_TRUE(row(secondPath) == listRow);

    // Exercise the actual catalog publisher (above tests the legacy script-side batch).
    const ScopedTempDir project("asset_catalog_revision");
    {
        std::ofstream seed(project.path / "Seed.rs", std::ios::binary);
        seed << "// catalog fixture\n";
        CHECK_TRUE(seed.good());
    }
    CHECK_TRUE(session.OpenProject(project.path, nullptr));
    const auto publishCount = [&] {
        aero::UnifiedValue value{};
        std::int64_t count = -1;
        if (host.ReadScriptMember(root, "AssetCatalogPublishCount", value)) {
            (void)value.tryGetInt64(count);
        }
        return count;
    };
    CHECK_TRUE(session.ExecuteCommand("refresh_assets"));
    const auto baselineCount = publishCount();
    CHECK_TRUE(baselineCount > 0 && session.Assets().FindByRelativePath("Seed.rs") != nullptr);
    CHECK_TRUE(session.ExecuteCommand("refresh_assets"));
    CHECK_TRUE(publishCount() == baselineCount);
    {
        std::ofstream added(project.path / "Added.rs", std::ios::binary);
        added << "// catalog changed\n";
        CHECK_TRUE(added.good());
    }
    CHECK_TRUE(session.ExecuteCommand("refresh_assets"));
    CHECK_TRUE(publishCount() > baselineCount && session.Assets().FindByRelativePath("Added.rs") != nullptr);
    return 0;
}

int TestM5WorkbenchErgonomicsAndGizmoRayParity() {
    using namespace aero_studio;

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 860u;

    const ScopedTempDir projGuard("m5_ergonomics");
    std::error_code ec;
    std::filesystem::copy(
        std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/inspector_session",
        projGuard.path,
        std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
        ec);
    CHECK_TRUE(!ec);

    StudioWorkbenchSession session(cfg);
    CHECK_TRUE(session.InitializeUI());
    CHECK_TRUE(session.OpenProject(projGuard.path));
    session.StepFrame(0.016f);

    auto& host = session.AppHost();
    const aero::ObjectRef rootObj = host.RootScriptObject();
    CHECK_TRUE(rootObj.valid());

    auto parsePosX = [](const std::string& csv) -> float {
        if (csv.empty()) return 0.0f;
        return std::strtof(csv.c_str(), nullptr);
    };
    auto readObjMember = [&](const aero::ObjectRef& obj, const char* name) -> aero::ObjectRef {
        aero::UnifiedValue v{};
        if (!host.ReadScriptMember(obj, name, v)) return {};
        if (const auto* r = std::get_if<aero::rs_rt::ObjectRef>(&v)) return *r;
        return {};
    };
    auto readBoolMember = [&](const aero::ObjectRef& obj, const char* name) -> bool {
        aero::UnifiedValue v{};
        if (!host.ReadScriptMember(obj, name, v)) return false;
        if (const auto* bp = std::get_if<bool>(&v)) return *bp;
        return false;
    };

    // 1. 3D Ray-Projected Gizmo: Mid-Drag Esc Cancel (0 Undo pollution), Shift+Drag Clone (1 Undo), & Back-Camera Sign Parity
    CHECK_TRUE(session.ExecuteCommand("create_cube"));
    const auto selAfterCreate = session.SelectedEntityIds();
    CHECK_TRUE(!selAfterCreate.empty());
    const std::uint64_t cubeId = selAfterCreate.front();
    CHECK_TRUE(session.SchemaDoc().ApplyPropertyMutation(cubeId, "Transform", "Position", "0,0,0", "m5_init_pos"));
    session.TransactionBus().BreakCoalesceChain();
    CHECK_TRUE(session.ExecuteCommand("gizmo_translate"));
    CHECK_TRUE(session.ExecuteCommand("snap_camera_front"));
    CHECK_TRUE(session.ExecuteCommand("focus_selected"));
    session.StepFrame(0.016f);

    auto makePtrPayload = [](float nx, float ny, int btn, std::uint32_t mods = 0u) {
        EditorCommandPayload p{};
        p.pointerX = nx;
        p.pointerY = ny;
        p.button = btn;
        p.modifiers = mods;
        p.SetExtraBool("hasPointer", true);
        return p;
    };

    // The standalone viewport provides software picking in 2D.
    CHECK_TRUE(session.ExecuteCommand("toggle_2d_3d"));
    session.SelectEntity(0u);
    const auto rightClick = makePtrPayload(0.5f, 0.5f, 1);
    CHECK_TRUE(session.ExecuteCommand("viewport_pointer_down", rightClick));
    CHECK_TRUE(session.ExecuteCommand("viewport_pointer_up", rightClick));
    const auto menuTarget = session.SelectedEntityId();
    CHECK_TRUE(menuTarget != 0u);
    aero::UnifiedValue menuOpen{};
    CHECK_TRUE(host.InvokeScriptMethod(rootObj, "IsViewportContextMenuOpen", {}, &menuOpen));
    CHECK_TRUE(std::get_if<bool>(&menuOpen) && *std::get_if<bool>(&menuOpen));
    const auto outlinerShowsMenuTarget = [&]() {
        aero::UnifiedValue selected{};
        return host.InvokeScriptMethod(rootObj, "IsEntitySelectedInOutliner",
                                       {aero::UnifiedValue{static_cast<std::int64_t>(menuTarget)}}, &selected) &&
               std::get_if<bool>(&selected) && *std::get_if<bool>(&selected);
    };
    CHECK_TRUE(!outlinerShowsMenuTarget());
    session.StepFrame(0.016f);
    CHECK_TRUE(outlinerShowsMenuTarget());
    host.InjectKey(aero::KeyCode::Escape, true);
    host.InjectKey(aero::KeyCode::Escape, false);
    session.StepFrame(0.016f);
    CHECK_TRUE(session.ExecuteCommand("toggle_2d_3d"));
    session.SelectEntity(cubeId);

    // Probe along +X right of screen center (0.5, 0.5) to grab the +X gizmo shaft
    const std::size_t undoBeforeCancel = session.TransactionBus().UndoCount();
    bool grabbedFrontX = false;
    float grabXFront = 0.56f;
    for (float gx = 0.52f; gx <= 0.68f; gx += 0.02f) {
        session.ExecuteCommand("viewport_pointer_move", makePtrPayload(gx, 0.50f, 0));
        session.ExecuteCommand("viewport_pointer_down", makePtrPayload(gx, 0.50f, 0));
        if (session.ActiveGizmoAxis() == StudioGizmoAxis::X) {
            grabbedFrontX = true;
            grabXFront = gx;
            break;
        }
        session.ExecuteCommand("viewport_pointer_up", makePtrPayload(gx, 0.50f, 0));
    }
    CHECK_TRUE(grabbedFrontX);
    session.ExecuteCommand("viewport_pointer_move", makePtrPayload(grabXFront + 0.14f, 0.50f, 0));
    const float movedXLive = parsePosX(session.SchemaDoc().GetPropertyValue(cubeId, "Transform", "Position"));
    CHECK_TRUE(movedXLive > 0.05f);

    // Cancel mid-drag via cancel_gizmo_drag -> original 0,0,0 restored & 0 extra undo entries!
    CHECK_TRUE(session.ExecuteCommand("cancel_gizmo_drag"));
    const float restoredX = parsePosX(session.SchemaDoc().GetPropertyValue(cubeId, "Transform", "Position"));
    CHECK_TRUE(std::fabs(restoredX) < 1e-3f);
    CHECK_TRUE(session.TransactionBus().UndoCount() == undoBeforeCancel);

    // Shift+Drag (modifiers=1) -> clones entity once moved past 3.5px deadzone and commits in ONE atomic Undo step!
    const std::size_t nodesBeforeClone = session.SchemaDoc().NodeCount();
    const std::size_t undoBeforeClone = session.TransactionBus().UndoCount();
    session.ExecuteCommand("viewport_pointer_move", makePtrPayload(grabXFront, 0.50f, 0, 1u));
    session.ExecuteCommand("viewport_pointer_down", makePtrPayload(grabXFront, 0.50f, 0, 1u));
    CHECK_TRUE(session.ActiveGizmoAxis() == StudioGizmoAxis::X);
    session.ExecuteCommand("viewport_pointer_move", makePtrPayload(grabXFront + 0.14f, 0.50f, 0, 1u));
    CHECK_TRUE(session.SchemaDoc().NodeCount() == nodesBeforeClone + 1u);
    session.ExecuteCommand("viewport_pointer_up", makePtrPayload(grabXFront + 0.14f, 0.50f, 0, 1u));
    CHECK_TRUE(session.TransactionBus().UndoCount() == undoBeforeClone + 1u);
    CHECK_TRUE(session.ExecuteCommand("undo"));
    CHECK_TRUE(session.SchemaDoc().NodeCount() == nodesBeforeClone);
    session.SelectEntity(cubeId);

    // Orbit camera 180 deg behind object (snap_camera_back): +X shaft now points LEFT of center (nx < 0.5)
    // Dragging further LEFT must move +X (> 0), NOT inverted -X!
    CHECK_TRUE(session.ExecuteCommand("snap_camera_back"));
    CHECK_TRUE(session.ExecuteCommand("focus_selected"));
    session.StepFrame(0.016f);
    bool grabbedBackX = false;
    float grabXBack = 0.44f;
    for (float gx = 0.48f; gx >= 0.32f; gx -= 0.02f) {
        session.ExecuteCommand("viewport_pointer_move", makePtrPayload(gx, 0.50f, 0));
        session.ExecuteCommand("viewport_pointer_down", makePtrPayload(gx, 0.50f, 0));
        if (session.ActiveGizmoAxis() == StudioGizmoAxis::X) {
            grabbedBackX = true;
            grabXBack = gx;
            break;
        }
        session.ExecuteCommand("viewport_pointer_up", makePtrPayload(gx, 0.50f, 0));
    }
    CHECK_TRUE(grabbedBackX);
    session.ExecuteCommand("viewport_pointer_move", makePtrPayload(grabXBack - 0.14f, 0.50f, 0));
    session.ExecuteCommand("viewport_pointer_up", makePtrPayload(grabXBack - 0.14f, 0.50f, 0));
    const float backMovedX = parsePosX(session.SchemaDoc().GetPropertyValue(cubeId, "Transform", "Position"));
    CHECK_TRUE(backMovedX > 0.05f);

    // 2. First-class EntityRef slot assignment + reset_prop_default
    CHECK_TRUE(session.ExecuteCommand("create_camera"));
    const std::uint64_t camId = session.SelectedEntityIds().front();
    const aero::ObjectRef inspObj = readObjMember(rootObj, "EntityInspector");
    CHECK_TRUE(inspObj.valid());
    CHECK_TRUE(host.InvokeScriptMethod(
        inspObj,
        "AssignEntityRef",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"CameraComponent/FollowTargetId"}}},
         aero::UnifiedValue{static_cast<std::int64_t>(cubeId)},
         aero::UnifiedValue{aero::StringValue{std::string_view{"Cube"}}}}));
    session.StepFrame(0.016f);
    CHECK_TRUE(session.SchemaDoc().GetPropertyValue(camId, "CameraComponent", "FollowTargetId") == std::to_string(cubeId));

    CHECK_TRUE(session.SchemaDoc().ApplyPropertyMutation(camId, "Transform", "Scale", "3,3,3", "m5_scale"));
    session.TransactionBus().BreakCoalesceChain();
    EditorCommandPayload resetPl{};
    resetPl.propPath = "Transform/Scale";
    CHECK_TRUE(session.ExecuteCommand("reset_prop_default", resetPl));
    CHECK_TRUE(session.SchemaDoc().GetPropertyValue(camId, "Transform", "Scale") == "1,1,1");

    // 3. CodeEditorView Local Undo/Redo Stack Isolation from Scene TransactionBus
    std::string firstScriptRel;
    for (const auto& rec : session.Assets().AllAssets()) {
        if (rec.relativePath.size() > 3u && rec.relativePath.substr(rec.relativePath.size() - 3u) == ".rs") {
            firstScriptRel = rec.relativePath;
            break;
        }
    }
    if (!firstScriptRel.empty()) {
        EditorCommandPayload openScr{};
        openScr.assetPath = firstScriptRel;
        CHECK_TRUE(session.ExecuteCommand("open_asset", openScr));
        session.StepFrame(0.016f);
        const std::size_t sceneUndoBeforeCode = session.TransactionBus().UndoCount();
        const aero::ObjectRef codeEd = readObjMember(rootObj, "CodeWorkbench");
        CHECK_TRUE(codeEd.valid());
        CHECK_TRUE(host.InvokeScriptMethod(
            codeEd,
            "InsertTextAtCaret",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"// local_undo_probe\n"}}}}));
        aero::UnifiedValue undoOk{};
        CHECK_TRUE(host.InvokeScriptMethod(codeEd, "Undo", {}, &undoOk));
        CHECK_TRUE(std::get_if<bool>(&undoOk) && *std::get_if<bool>(&undoOk));
        aero::UnifiedValue redoOk{};
        CHECK_TRUE(host.InvokeScriptMethod(codeEd, "Redo", {}, &redoOk));
        CHECK_TRUE(std::get_if<bool>(&redoOk) && *std::get_if<bool>(&redoOk));
        CHECK_TRUE(session.TransactionBus().UndoCount() == sceneUndoBeforeCode);
    }

    // 4. Editor Preferences Modal, Ctrl+Space Overlay Content Drawer, & Custom Named Layouts
    CHECK_TRUE(session.ExecuteCommand("open_editor_preferences"));
    aero::UnifiedValue prefVis{};
    CHECK_TRUE(host.InvokeScriptMethod(rootObj, "IsEditorPreferencesVisible", {}, &prefVis));
    CHECK_TRUE(std::get_if<bool>(&prefVis) && *std::get_if<bool>(&prefVis));
    CHECK_TRUE(host.InvokeScriptMethod(rootObj, "HostCloseEditorPreferences"));

    CHECK_TRUE(host.InvokeScriptMethod(rootObj, "ToggleOverlayContentDrawer"));
    CHECK_TRUE(readBoolMember(rootObj, "_overlayContentDrawerOpen"));
    CHECK_TRUE(host.InvokeScriptMethod(rootObj, "ToggleOverlayContentDrawer"));
    CHECK_TRUE(!readBoolMember(rootObj, "_overlayContentDrawerOpen"));

    EditorCommandPayload saveLay{};
    saveLay.textPayload = "M5_Custom_Layout";
    CHECK_TRUE(session.ExecuteCommand("save_custom_layout", saveLay));
    CHECK_TRUE(std::filesystem::exists(projGuard.path / ".aerocache/layouts/M5_Custom_Layout.layout", ec));
    CHECK_TRUE(session.ExecuteCommand("load_custom_layout", saveLay));
    CHECK_TRUE(session.ExecuteCommand("delete_custom_layout", saveLay));

    std::cout << "[PASS] TestM5WorkbenchErgonomicsAndGizmoRayParity passed.\n";
    return 0;
}

int TestTilemapPolygonDrag() {
    using namespace aero_studio;
    const ScopedTempDir workspace("tilemap_polygon_drag");
    std::filesystem::path projectPath;
    std::string error;
    CHECK_TRUE(ProjectHubService{}.CreateProjectFromTemplate(
        workspace.path, "TilemapPolygonDrag", TemplateKind::Platformer2D, &projectPath, &error));

    WorkbenchConfig config{};
    config.studioRootDir = AEROSTUDIO_ROOT_DIR;
    config.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    config.headless = true;
    config.autoSpawnEngineDaemon = false;
    config.preferSoftwareRasterizer = true;
    config.uiBackend = aero::RequestedBackend::Software;
    config.windowWidth = 1280u;
    config.windowHeight = 1080u;
    StudioWorkbenchSession session(config);
    CHECK_TRUE(session.InitializeUI(&error) && session.OpenProject(workspace.path, &error));
    auto& host = session.AppHost();
    const auto root = host.RootScriptObject();
    const auto gridId = session.SchemaDoc().FindNodeByName("LevelTilemapGrid");
    CHECK_TRUE(gridId != 0u);
    const auto step = [&] { session.StepFrame(0.016f); };
    const auto canvas = [&] {
        aero::UnifiedValue value{};
        (void)host.ReadScriptMember(root, "_tmNavPolyCanvas", value);
        const auto* ref = std::get_if<aero::ObjectRef>(&value);
        return ref ? *ref : aero::ObjectRef{};
    };

    for (const std::string kind : {"Collision", "Navigation"}) {
        session.SelectEntity(gridId);
        EditorCommandPayload add{};
        add.textPayload = kind + "DragLayer";
        add.extras["layerKind"] = kind;
        CHECK_TRUE(session.ExecuteCommand("tilemap_add_layer", add));
        const auto layerId = session.SchemaDoc().FindNodeByName(add.textPayload);
        CHECK_TRUE(layerId != 0u);
        session.SelectEntity(layerId);
        CHECK_TRUE(session.ExecuteCommand("focus_pane_tilemap_palette"));
        CHECK_TRUE(session.ExecuteCommand("tilemap_mode_pick"));
        EditorCommandPayload cell{};
        cell.extras["tx"] = "2";
        cell.extras["ty"] = "1";
        CHECK_TRUE(session.ExecuteCommand("tilemap_select_cell", cell));
        cell.extras["polyCsv"] = "0.25,0.25,0.75,0.25,0.5,0.75";
        CHECK_TRUE(session.ExecuteCommand("tilemap_set_cell_polygon", cell));
        step();
        step();

        const auto originalCanvas = canvas();
        aero::UnifiedValue handleValue{};
        aero::NativeHandle handle{};
        CHECK_TRUE(originalCanvas.valid() && host.ReadScriptMember(originalCanvas, "__nativeHandle", handleValue) &&
                   handleValue.tryGetNativeHandle(handle));
        const auto id = host.World().ResolveHandle(handle);
        CHECK_TRUE(id.IsValid() && host.World().IsAlive(id));
        const auto rect = [&](aero::VisualLayoutRectQuery query) {
            return host.World().GetLayoutRectScalar(id, query);
        };
        const float x = rect(aero::VisualLayoutRectQuery::ViewportX);
        const float y = rect(aero::VisualLayoutRectQuery::ViewportY);
        CHECK_TRUE(rect(aero::VisualLayoutRectQuery::ViewportWidth) >= 159.0f);
        CHECK_TRUE(rect(aero::VisualLayoutRectQuery::ViewportHeight) >= 159.0f);
        const auto polygon = [&] {
            return session.SchemaDoc().GetPropertyValue(layerId, "TilemapLayer", "NavPoly.2.1");
        };
        const auto undoCount = session.TransactionBus().UndoCount();
        const auto before = polygon();
        CHECK_TRUE(!before.empty());

        host.InjectClick(x + 40.0f, y + 120.0f, aero::PointerButton::Left);
        step();
        CHECK_TRUE(polygon() == before && session.TransactionBus().UndoCount() == undoCount);
        host.InjectPointerButton(x + 40.0f, y + 120.0f, aero::PointerButton::Left, true);
        step();
        host.InjectPointerMove(x + 80.0f, y + 100.0f);
        step();
        CHECK_TRUE(polygon() == before && session.TransactionBus().UndoCount() == undoCount);
        host.InjectPointerButton(x - 4.0f, y + 100.0f, aero::PointerButton::Left, false);
        step();
        step();
        CHECK_TRUE(polygon() != before && session.TransactionBus().UndoCount() == undoCount + 1u);
        const auto after = polygon();
        CHECK_TRUE(canvas() == originalCanvas);
        CHECK_TRUE(session.ExecuteCommand("undo") && polygon() == before);
        CHECK_TRUE(session.ExecuteCommand("redo") && polygon() == after);

        // Drive the viewport through its normal command entry point using visible edit handles.
        const auto handleCoord = [&](int index, bool horizontal) {
            aero::UnifiedValue out{};
            float value = -1.0f;
            if (host.InvokeScriptMethod(root, "TestTilemapPolygonHandleCoord",
                    {aero::UnifiedValue{static_cast<std::int64_t>(index)}, aero::UnifiedValue{horizontal}}, &out)) {
                (void)out.tryGetFloat(value);
            }
            return value;
        };
        EditorCommandPayload pointer{};
        pointer.pointerX = handleCoord(0, true);
        pointer.pointerY = handleCoord(0, false);
        const float nextX = handleCoord(1, true);
        CHECK_TRUE(pointer.pointerX > 0.0f && pointer.pointerX < 1.0f &&
                   pointer.pointerY > 0.0f && pointer.pointerY < 1.0f && nextX > pointer.pointerX);
        pointer.SetExtraBool("hasPointer", true);
        const auto viewportUndoCount = session.TransactionBus().UndoCount();
        CHECK_TRUE(session.ExecuteCommand("viewport_pointer_down", pointer));
        pointer.pointerX += (nextX - pointer.pointerX) * 0.5f;
        CHECK_TRUE(session.ExecuteCommand("viewport_pointer_move", pointer));
        CHECK_TRUE(polygon() != after && session.TransactionBus().UndoCount() == viewportUndoCount);
        const auto viewportAfter = polygon();
        CHECK_TRUE(session.ExecuteCommand("viewport_pointer_move", pointer) && polygon() == viewportAfter);
        CHECK_TRUE(session.ExecuteCommand("viewport_pointer_up", pointer));
        CHECK_TRUE(session.TransactionBus().UndoCount() == viewportUndoCount + 1u);
        CHECK_TRUE(session.ExecuteCommand("undo") && polygon() == after);
        CHECK_TRUE(session.ExecuteCommand("redo") && polygon() == viewportAfter);

        CHECK_TRUE(session.ExecuteCommand("tilemap_mode_off"));
        std::cout << "[PASS] " << kind << " polygon drags commit once in the Inspector and viewport.\n";
    }
    return 0;
}

int TestTilemapGridAndLayersArchitecture() {
    using namespace aero_studio;

    const ScopedTempDir projGuard("tilemap_grid_layer_test");
    std::filesystem::path aeroProjPath;
    std::string createErr;
    ProjectHubService hub;
    CHECK_TRUE(hub.CreateProjectFromTemplate(
        projGuard.path, "TilemapGridTest", TemplateKind::Platformer2D, &aeroProjPath, &createErr));

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 900u;

    StudioWorkbenchSession session(cfg);
    std::string initErr;
    CHECK_TRUE(session.InitializeUI(&initErr));
    std::string openErr;
    CHECK_TRUE(session.OpenProject(projGuard.path, &openErr));
    session.StepFrame(0.016f);

    // 1) Platformer2D template spawns TilemapGrid parent + TilemapLayer child
    const std::uint64_t gridId = session.SchemaDoc().FindNodeByName("LevelTilemapGrid");
    const std::uint64_t terrainId = session.SchemaDoc().FindNodeByName("GroundTerrain");
    CHECK_TRUE(gridId != 0u && terrainId != 0u);
    const auto* terrainNode = session.SchemaDoc().FindTreeNode(terrainId);
    CHECK_TRUE(terrainNode != nullptr && terrainNode->parentId == gridId);

    // 2) Add differentiated TilemapLayer children (FogOfWar + OneWayPlatform)
    session.SelectEntity(gridId);
    session.StepFrame(0.016f);
    {
        auto& host = session.AppHost();
        const aero::ObjectRef rootObj = host.RootScriptObject();
        aero::UnifiedValue out{};
        std::vector<aero::UnifiedValue> argv{aero::UnifiedValue{aero::StringValue{std::string_view{"tilemap_brushes_card"}}}};
        bool hasBrushes = false;
        CHECK_TRUE(host.InvokeScriptMethod(rootObj, "HasCustomHostContent", argv, &out) && out.tryGetBool(hasBrushes) && hasBrushes);
    }
    {
        EditorCommandPayload addFog{};
        addFog.textPayload = "FogOfWar";
        addFog.extras["layerKind"] = "FogOfWar";
        CHECK_TRUE(session.ExecuteCommand("tilemap_add_layer", addFog));
    }
    const std::uint64_t fogId = session.SchemaDoc().FindNodeByName("FogOfWar");
    CHECK_TRUE(fogId != 0u);
    CHECK_TRUE(session.SchemaDoc().FindTreeNode(fogId)->parentId == gridId);
    CHECK_TRUE(session.SchemaDoc().GetPropertyValue(fogId, "TilemapLayer", "LayerKind") == "FogOfWar");
    CHECK_TRUE(session.SchemaDoc().GetPropertyValue(fogId, "TilemapLayer", "CollisionEnabled") == "false");

    // Preview is off by default, works on nonvisual grids without mutating the scene,
    // and restores the original editor overlay when switched back to Terrain.
    session.SelectEntity(terrainId);
    session.StepFrame(0.016f);
    const std::string beforeLayerPreview = session.SchemaDoc().SerializeToText();
    const auto previewRevision = session.TransactionBus().Revision();
    const auto terrainGizmos = session.LastHardwareGizmoLineCount();
    EditorCommandPayload fogPreview{};
    fogPreview.extras["mode"] = "8";
    CHECK_TRUE(session.ExecuteCommand("tilemap_cycle_debug_overlay", fogPreview));
    CHECK_TRUE(session.LastHardwareGizmoLineCount() > terrainGizmos);
    CHECK_TRUE(session.SchemaDoc().SerializeToText() == beforeLayerPreview);
    CHECK_TRUE(session.SchemaDoc().FindTreeNode(fogId)->active);
    EditorCommandPayload terrainPreview{};
    terrainPreview.extras["mode"] = "0";
    CHECK_TRUE(session.ExecuteCommand("tilemap_cycle_debug_overlay", terrainPreview));
    CHECK_TRUE(session.LastHardwareGizmoLineCount() == terrainGizmos);
    CHECK_TRUE(session.SchemaDoc().SerializeToText() == beforeLayerPreview);
    CHECK_TRUE(session.TransactionBus().Revision() == previewRevision);

    // 3) Hierarchy visibility, lock, and drag-reorder (MoveNode) on TilemapLayer entities
    {
        EditorCommandPayload visP{};
        visP.entityId = fogId;
        CHECK_TRUE(session.ExecuteCommand("toggle_entity_active", visP));
        CHECK_TRUE(!session.SchemaDoc().FindTreeNode(fogId)->active);
        CHECK_TRUE(session.ExecuteCommand("toggle_entity_active", visP));
        CHECK_TRUE(session.SchemaDoc().FindTreeNode(fogId)->active);

        EditorCommandPayload lckP{};
        lckP.entityId = fogId;
        CHECK_TRUE(session.ExecuteCommand("toggle_entity_locked", lckP));
        CHECK_TRUE(session.SchemaDoc().FindTreeNode(fogId)->locked);
        CHECK_TRUE(session.ExecuteCommand("toggle_entity_locked", lckP));
        CHECK_TRUE(!session.SchemaDoc().FindTreeNode(fogId)->locked);

        CHECK_TRUE(session.SchemaDoc().MoveNode(fogId, gridId, terrainId, 0u));
        std::vector<bridge::SchemaTreeNode> treeAfterMove;
        session.SchemaDoc().EnumerateTreeNodes(treeAfterMove);
        std::size_t fogPos = 999u, terrainPos = 999u;
        for (std::size_t i = 0u; i < treeAfterMove.size(); ++i) {
            if (treeAfterMove[i].nodeId == fogId) fogPos = i;
            if (treeAfterMove[i].nodeId == terrainId) terrainPos = i;
        }
        CHECK_TRUE(fogPos < terrainPos);
    }

    // 4) Paint on TilemapLayer entity + Undo/Redo
    session.SelectEntity(terrainId);
    {
        EditorCommandPayload paintP{};
        paintP.extras["tx"] = "1";
        paintP.extras["ty"] = "1";
        paintP.extras["tileId"] = "3";
        const std::string cellsBefore = session.SchemaDoc().GetPropertyValue(terrainId, "TilemapLayer", "Cells");
        CHECK_TRUE(session.ExecuteCommand("tilemap_paint_cell", paintP));
        const std::string cellsAfter = session.SchemaDoc().GetPropertyValue(terrainId, "TilemapLayer", "Cells");
        CHECK_TRUE(cellsAfter != cellsBefore);
        CHECK_TRUE(session.ExecuteCommand("undo"));
        CHECK_TRUE(session.SchemaDoc().GetPropertyValue(terrainId, "TilemapLayer", "Cells") == cellsBefore);

        CHECK_TRUE(session.ExecuteCommand("redo"));
        const std::string beforePlay = session.SchemaDoc().SerializeToText();
        const auto revisionBeforePlay = session.TransactionBus().Revision();
        paintP.extras["tileId"] = "4";
        EditorCommandPayload editLayer{};
        editLayer.propPath = "TilemapLayer/SortingOrder";
        editLayer.valueKind = "int";
        editLayer.extras["intVal"] = "42";
        CHECK_TRUE(session.ExecuteCommand("play"));
        CHECK_TRUE(session.ExecuteCommand("pause"));
        CHECK_TRUE(!session.ExecuteCommand("tilemap_paint_cell", paintP));
        CHECK_TRUE(!session.ExecuteCommand("tilemap_paint_cell:1,1,4", paintP));
        CHECK_TRUE(!session.ExecuteCommand("commit_prop", editLayer));
        CHECK_TRUE(!session.ExecuteCommand("undo"));
        CHECK_TRUE(!session.ExecuteCommand("redo"));
        CHECK_TRUE(session.SchemaDoc().SerializeToText() == beforePlay);
        CHECK_TRUE(session.TransactionBus().Revision() == revisionBeforePlay);
        CHECK_TRUE(session.ExecuteCommand("stop"));
        CHECK_TRUE(session.ExecuteCommand("tilemap_paint_cell", paintP));
        CHECK_TRUE(session.SchemaDoc().GetPropertyValue(terrainId, "TilemapLayer", "Cells") != cellsAfter);
    }

    // 5) Large tileset palette (>32x32): 39x38 preserved without clamping, IDs off by default, explicit ScrollViewer canvas bounds
    session.SelectEntity(gridId);
    {
        EditorCommandPayload colP{};
        colP.propPath = "TilemapGrid/TilesetCols";
        colP.valueKind = "int";
        colP.extras["intVal"] = "39";
        CHECK_TRUE(session.ExecuteCommand("commit_prop", colP));
        EditorCommandPayload rowP{};
        rowP.propPath = "TilemapGrid/TilesetRows";
        rowP.valueKind = "int";
        rowP.extras["intVal"] = "38";
        CHECK_TRUE(session.ExecuteCommand("commit_prop", rowP));
    }
    session.SelectEntity(terrainId);
    session.StepFrame(0.016f);
    {
        auto& host = session.AppHost();
        const aero::ObjectRef rootObj = host.RootScriptObject();
        CHECK_TRUE(rootObj.valid());
        auto readIntMember = [&](const aero::ObjectRef& obj, const char* nm) -> int {
            aero::UnifiedValue v{};
            if (!host.ReadScriptMember(obj, nm, v)) return -1;
            std::int64_t iv = -1;
            if (v.tryGetInt64(iv)) return static_cast<int>(iv);
            return -1;
        };
        auto readBoolMember = [&](const aero::ObjectRef& obj, const char* nm) -> bool {
            aero::UnifiedValue v{};
            bool bv = false;
            return host.ReadScriptMember(obj, nm, v) && v.tryGetBool(bv) && bv;
        };
        auto readObjMember = [&](const aero::ObjectRef& obj, const char* nm) -> aero::ObjectRef {
            aero::UnifiedValue v{};
            if (!host.ReadScriptMember(obj, nm, v)) return {};
            if (const auto* orf = std::get_if<aero::rs_rt::ObjectRef>(&v)) return *orf;
            return {};
        };
        auto invokeFloatProp = [&](const aero::ObjectRef& obj, const char* getter) -> float {
            aero::UnifiedValue v{};
            if (!host.InvokeScriptMethod(obj, getter, {}, &v)) return -1.0f;
            float fv = -1.0f;
            if (v.tryGetFloat(fv)) return fv;
            double dv = -1.0;
            if (v.tryGetDouble(dv)) return static_cast<float>(dv);
            return -1.0f;
        };
        CHECK_TRUE(readIntMember(rootObj, "_tmCols") == 39);
        CHECK_TRUE(readIntMember(rootObj, "_tmRows") == 38);
        CHECK_TRUE(!readBoolMember(rootObj, "_tmShowTileIds"));
        const aero::ObjectRef tmCanvas = readObjMember(rootObj, "TilemapPaletteCanvas");
        CHECK_TRUE(tmCanvas.valid());
        CHECK_TRUE(invokeFloatProp(tmCanvas, "get_Width") >= 39.0f * 32.0f);
        CHECK_TRUE(invokeFloatProp(tmCanvas, "get_Height") >= 38.0f * 32.0f);
        // Exercise the real TextBox.TextChanged path on a 1,482-cell atlas.
        const auto queryBox = readObjMember(rootObj, "_tmSearchBox");
        CHECK_TRUE(queryBox.valid());
        const auto readTextMember = [&](const char* name) -> std::string {
            aero::UnifiedValue value{};
            if (host.ReadScriptMember(rootObj, name, value)) {
                if (const auto* text = std::get_if<aero::StringValue>(&value)) return text->str();
            }
            return {};
        };
        const auto activeBefore = readIntMember(rootObj, "_tmActiveTileId");
        const auto drawCountBefore = readIntMember(rootObj, "TilemapPaletteDrawCount");
        CHECK_TRUE(activeBefore > 0 && drawCountBefore >= 0);
        const auto filterBefore = readTextMember("_tmSearchFilter");
        const auto metadataBefore = readTextMember("_tmAtlasMetadataRevision");
        for (const std::string_view text : {"#", "#1", "#13", "#133", "#1332"}) {
            CHECK_TRUE(host.InvokeScriptMethod(queryBox, "set_Text", {aero::UnifiedValue{aero::StringValue{text}}}));
            CHECK_TRUE(readTextMember("_tmPaletteQuery") == text);
            CHECK_TRUE(readTextMember("_tmSearchFilter") == filterBefore);
            CHECK_TRUE(readTextMember("_tmAtlasMetadataRevision") == metadataBefore);
            CHECK_TRUE(readIntMember(rootObj, "_tmActiveTileId") == activeBefore);
            CHECK_TRUE(readIntMember(rootObj, "TilemapPaletteDrawCount") == drawCountBefore);
        }
        // Invoke the same submit handler as the Enter routed event. Selection
        // and scrolling may repaint; rebuilding atlas metadata is unnecessary.
        CHECK_TRUE(host.InvokeScriptMethod(rootObj, "SubmitTilemapPaletteQuery", {}));
        CHECK_TRUE(readIntMember(rootObj, "_tmActiveTileId") == 1332);
        CHECK_TRUE(readTextMember("_tmSearchFilter") == filterBefore);
        CHECK_TRUE(readTextMember("_tmAtlasMetadataRevision") == metadataBefore);

    }

    // 5b) Per-Tile Inspector: inspect tile -> edit collision box & RTS flags -> save .import & undo/redo -> back
    {
        {
            std::filesystem::create_directories(projGuard.path / "textures");
            {
                std::ofstream f(projGuard.path / "textures/TileAtlas.png", std::ios::binary | std::ios::trunc);
                f << "stub";
            }
            EditorCommandPayload tsP{};
            tsP.propPath = "TilemapLayer/TilesetPath";
            tsP.valueKind = "asset";
            tsP.textPayload = "textures/TileAtlas.png";
            CHECK_TRUE(session.ExecuteCommand("commit_prop", tsP));
        }
        EditorCommandPayload inspP{};
        inspP.extras["activeTileId"] = "5";
        inspP.extras["tileIds"] = "5,6";
        inspP.extras["stampCols"] = "2";
        inspP.extras["stampRows"] = "1";
        CHECK_TRUE(session.ExecuteCommand("tilemap_inspect_tile", inspP));
        session.StepFrame(0.016f);

        EditorCommandPayload boxP{};
        boxP.propPath = "Tile/Box";
        boxP.extras["colBoxX"] = "0.125";
        boxP.extras["colBoxY"] = "0.25";
        boxP.extras["colBoxW"] = "0.75";
        boxP.extras["colBoxH"] = "0.50";
        CHECK_TRUE(session.ExecuteCommand("tilemap_tile_set_prop", boxP));

        EditorCommandPayload walkP{};
        walkP.propPath = "Tile/Walkable";
        walkP.extras["hasBoolVal"] = "1";
        walkP.boolVal = false;
        CHECK_TRUE(session.ExecuteCommand("tilemap_tile_set_prop", walkP));

        EditorCommandPayload tagP{};
        tagP.propPath = "Tile/TerrainTag";
        tagP.textPayload = "HighCliff";
        CHECK_TRUE(session.ExecuteCommand("commit_prop", tagP));

        TextureImportSettings verifiedImp{};
        CHECK_TRUE(SpriteSheetSlicer::LoadTextureImportSidecar(
            projGuard.path / "textures/TileAtlas.png.import", verifiedImp, nullptr));
        const TileMetadataEntry* t5 = verifiedImp.FindTile(5);
        const TileMetadataEntry* t6 = verifiedImp.FindTile(6);
        CHECK_TRUE(t5 != nullptr && t6 != nullptr);
        CHECK_TRUE(t5->collisionShape == TileCollisionShapeKind::CustomRect);
        CHECK_TRUE(!t5->walkable && t5->terrainTag == "HighCliff");
        CHECK_TRUE(t6->collisionShape == TileCollisionShapeKind::CustomRect);
        CHECK_TRUE(session.ExecuteCommand("undo", {}));
        CHECK_TRUE(session.ExecuteCommand("redo", {}));
        CHECK_TRUE(session.ExecuteCommand("tilemap_inspect_back", {}));
    }

    // 5c) UX polish checks: Polygon collision, stamp auto-exits eraser, local brush grid, dock stability, and tileset QuickOpen
    {
        auto& host = session.AppHost();
        const aero::ObjectRef rootObj = host.RootScriptObject();
        CHECK_TRUE(rootObj.valid());
        auto invokeIntNoArg = [&](const char* method) -> std::int64_t {
            aero::UnifiedValue out{};
            if (!host.InvokeScriptMethod(rootObj, method, {}, &out)) return -1;
            std::int64_t iv = -1;
            if (out.tryGetInt64(iv)) return iv;
            double dv = -1.0;
            if (out.tryGetDouble(dv)) return static_cast<std::int64_t>(dv);
            return -1;
        };
        auto invokeBoolStr = [&](const char* method, std::string_view arg) -> bool {
            aero::UnifiedValue out{};
            std::vector<aero::UnifiedValue> argv{aero::UnifiedValue{aero::StringValue{arg}}};
            bool bv = false;
            return host.InvokeScriptMethod(rootObj, method, argv, &out) && out.tryGetBool(bv) && bv;
        };

        // Polygon collision shape persistence
        session.SelectEntity(terrainId);
        EditorCommandPayload inspPoly{};
        inspPoly.extras["activeTileId"] = "7";
        inspPoly.extras["tileIds"] = "7";
        inspPoly.extras["stampCols"] = "1";
        inspPoly.extras["stampRows"] = "1";
        CHECK_TRUE(session.ExecuteCommand("tilemap_inspect_tile", inspPoly));

        EditorCommandPayload shapePoly{};
        shapePoly.propPath = "Tile/CollisionShape";
        shapePoly.extras["hasIntVal"] = "1";
        shapePoly.extras["intVal"] = "6";
        CHECK_TRUE(session.ExecuteCommand("tilemap_tile_set_prop", shapePoly));

        EditorCommandPayload polyPts{};
        polyPts.propPath = "Tile/Polygon";
        polyPts.textPayload = "0.10,0.10,0.90,0.10,0.50,0.90";
        CHECK_TRUE(session.ExecuteCommand("tilemap_tile_set_prop", polyPts));

        TextureImportSettings polyImp{};
        CHECK_TRUE(SpriteSheetSlicer::LoadTextureImportSidecar(
            projGuard.path / "textures/TileAtlas.png.import", polyImp, nullptr));
        const TileMetadataEntry* t7 = polyImp.FindTile(7);
        CHECK_TRUE(t7 != nullptr);
        CHECK_TRUE(t7->collisionShape == TileCollisionShapeKind::Polygon);
        CHECK_TRUE(t7->colPolygon.size() == 6u);
        session.StepFrame(0.016f);
        CHECK_TRUE(invokeBoolStr("HasCustomHostContent", "tile_preview_card"));
        {
            aero::UnifiedValue hwOut{}, hhOut{};
            std::vector<aero::UnifiedValue> cidArg{aero::UnifiedValue{aero::StringValue{std::string_view{"tile_preview_card"}}}};
            float cw = 0.0f, ch = 0.0f;
            CHECK_TRUE(host.InvokeScriptMethod(rootObj, "GetCustomHostActualWidth", cidArg, &hwOut) && hwOut.tryGetFloat(cw));
            CHECK_TRUE(host.InvokeScriptMethod(rootObj, "GetCustomHostActualHeight", cidArg, &hhOut) && hhOut.tryGetFloat(ch));
            CHECK_TRUE(cw > 120.0f && ch > 120.0f);
        }
        // Inspecting a Col=None tile (empty polyCsv) must also build full card height (catches script array init crash)
        {
            EditorCommandPayload inspNone{};
            inspNone.extras["activeTileId"] = "3";
            inspNone.extras["tileIds"] = "3";
            inspNone.extras["stampCols"] = "1";
            inspNone.extras["stampRows"] = "1";
            CHECK_TRUE(session.ExecuteCommand("tilemap_inspect_tile", inspNone));
            session.StepFrame(0.016f);
            CHECK_TRUE(invokeBoolStr("HasCustomHostContent", "tile_preview_card"));
            aero::UnifiedValue nhOut{};
            float nh = 0.0f;
            std::vector<aero::UnifiedValue> cidArg{aero::UnifiedValue{aero::StringValue{std::string_view{"tile_preview_card"}}}};
            CHECK_TRUE(host.InvokeScriptMethod(rootObj, "GetCustomHostActualHeight", cidArg, &nhOut) && nhOut.tryGetFloat(nh));
            CHECK_TRUE(nh > 200.0f);
        }
        // Inspecting tile must also succeed even if selection was cleared (selectedEntityId_ == 0)
        session.SelectEntity(0u);
        CHECK_TRUE(session.ExecuteCommand("tilemap_inspect_tile", inspPoly));
        session.StepFrame(0.016f);
        CHECK_TRUE(invokeBoolStr("HasCustomHostContent", "tile_preview_card"));
        CHECK_TRUE(session.ExecuteCommand("tilemap_inspect_back", {}));

        // Floating Tilemap Brushes must be hosted on LayoutRoot (not clipped to SceneViewport) and roam across window
        {
            aero::UnifiedValue hostedOut{};
            bool hosted = false;
            CHECK_TRUE(host.InvokeScriptMethod(rootObj, "IsTilemapDrawerHostedAtWindowRoot", {}, &hostedOut) &&
                       hostedOut.tryGetBool(hosted) && hosted);
            aero::UnifiedValue posOut{};
            float placedX = 0.0f;
            std::vector<aero::UnifiedValue> posArgs{
                aero::UnifiedValue{aero::FloatValue{860.0f}},
                aero::UnifiedValue{aero::FloatValue{12.0f}}};
            CHECK_TRUE(host.InvokeScriptMethod(rootObj, "TestSetTilemapDrawerFloatingPos", posArgs, &posOut) &&
                       posOut.tryGetFloat(placedX));
            CHECK_TRUE(placedX > 700.0f);
            std::vector<aero::UnifiedValue> dockArgs{aero::UnifiedValue{false}};
            CHECK_TRUE(host.InvokeScriptMethod(rootObj, "HostSetTilemapDrawerFloating", dockArgs, nullptr));
        }
        session.SelectEntity(terrainId);

        // Reference grid only renders during active brush mode around cursor
        CHECK_TRUE(session.ExecuteCommand("tilemap_mode_off", {}));
        session.StepFrame(0.016f);
        const std::int64_t gizmoCountOff = invokeIntNoArg("HardwareGizmoPrimCount");

        CHECK_TRUE(session.ExecuteCommand("tilemap_mode_eraser", {}));
        EditorCommandPayload stampP{};
        stampP.extras["activeTileId"] = "4";
        stampP.extras["tileIds"] = "4";
        stampP.extras["stampCols"] = "1";
        stampP.extras["stampRows"] = "1";
        CHECK_TRUE(session.ExecuteCommand("tilemap_set_stamp", stampP));

        EditorCommandPayload ptrP{};
        ptrP.pointerX = 0.50f;
        ptrP.pointerY = 0.77f;
        ptrP.button = 0;
        ptrP.SetExtraBool("hasPointer", true);
        CHECK_TRUE(session.ExecuteCommand("viewport_pointer_move", ptrP));
        session.StepFrame(0.016f);
        const std::int64_t gizmoCountBrush = invokeIntNoArg("HardwareGizmoPrimCount");
        CHECK_TRUE(gizmoCountOff >= 0 && gizmoCountBrush > gizmoCountOff);

        const std::string cellsBeforePtr = session.SchemaDoc().GetPropertyValue(terrainId, "TilemapLayer", "Cells");
        CHECK_TRUE(session.ExecuteCommand("viewport_pointer_down", ptrP));
        CHECK_TRUE(session.ExecuteCommand("viewport_pointer_up", ptrP));
        const std::string cellsAfterPtr = session.SchemaDoc().GetPropertyValue(terrainId, "TilemapLayer", "Cells");
        CHECK_TRUE(cellsAfterPtr != cellsBeforePtr);
        CHECK_TRUE(!invokeBoolStr("IsPaneRegisteredInDock", "tilemap_palette"));
        CHECK_TRUE(invokeBoolStr("HasCustomHostContent", "tilemap_brushes_card"));
        CHECK_TRUE(session.ExecuteCommand("tilemap_mode_off", {}));

        // Pick-in-Scene + Edit-in-Inspector workflow on Navigation / Collision layers
        {
            EditorCommandPayload addColLayer{};
            addColLayer.textPayload = "ManualColLayer";
            addColLayer.extras["layerKind"] = "Collision";
            CHECK_TRUE(session.ExecuteCommand("tilemap_add_layer", addColLayer));
            const std::uint64_t colLayerId = session.SchemaDoc().FindNodeByName("ManualColLayer");
            CHECK_TRUE(colLayerId != 0u);
            session.SelectEntity(colLayerId);
            session.StepFrame(0.016f);
            CHECK_TRUE(invokeBoolStr("HasCustomHostContent", "tilemap_brushes_card"));
            {
                aero::UnifiedValue shpOut{};
                bool shpVis = false;
                CHECK_TRUE(host.InvokeScriptMethod(rootObj, "IsTilemapShapeEditorVisible", {}, &shpOut) &&
                           shpOut.tryGetBool(shpVis) && shpVis);
            }

            // Selecting different shapes and rotating in Brush mode updates graphic preview immediately
            EditorCommandPayload brushTri{};
            brushTri.extras["navShape"] = "1";
            CHECK_TRUE(session.ExecuteCommand("tilemap_set_nav_shape", brushTri));
            {
                aero::UnifiedValue cntOut{};
                std::int64_t cnt = 0;
                CHECK_TRUE(host.InvokeScriptMethod(rootObj, "GetTilemapShapePreviewVertexCount", {}, &cntOut) &&
                           cntOut.tryGetInt64(cnt) && cnt == 3);
            }
            auto readStrOut = [&](const aero::UnifiedValue& u) -> std::string {
                if (const auto* sv = std::get_if<aero::StringValue>(&u)) return sv->str();
                if (const auto* sp = std::get_if<std::string>(&u)) return *sp;
                if (const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&u);
                    ref && ref->valid() && ref->kind == aero::rs_rt::ObjectKind::String) {
                    if (const auto sv = host.Domains().stringViewAcrossDomains(*ref)) {
                        return std::string(*sv);
                    }
                }
                return {};
            };
            std::string preRotSig;
            {
                aero::UnifiedValue sigOut{};
                CHECK_TRUE(host.InvokeScriptMethod(rootObj, "GetTilemapShapePreviewSignature", {}, &sigOut));
                preRotSig = readStrOut(sigOut);
                CHECK_TRUE(!preRotSig.empty());
            }
            CHECK_TRUE(session.ExecuteCommand("tilemap_rotate_90", {}));
            {
                aero::UnifiedValue sigOut2{};
                CHECK_TRUE(host.InvokeScriptMethod(rootObj, "GetTilemapShapePreviewSignature", {}, &sigOut2));
                const std::string postRotSig = readStrOut(sigOut2);
                CHECK_TRUE(!postRotSig.empty() && postRotSig != preRotSig);
            }

            CHECK_TRUE(session.ExecuteCommand("tilemap_mode_pick", {}));
            EditorCommandPayload selCell{};
            selCell.extras["tx"] = "2";
            selCell.extras["ty"] = "1";
            CHECK_TRUE(session.ExecuteCommand("tilemap_select_cell", selCell));
            {
                aero::UnifiedValue v{};
                bool bv = false;
                CHECK_TRUE(host.ReadScriptMember(rootObj, "_tmSelHasCell", v) && v.tryGetBool(bv) && bv);
            }

            EditorCommandPayload setVal{};
            setVal.extras["op"] = "set_value";
            setVal.extras["value"] = "1";
            CHECK_TRUE(session.ExecuteCommand("tilemap_edit_selected_cell", setVal));

            EditorCommandPayload setShp{};
            setShp.extras["op"] = "set_shape";
            setShp.extras["navShape"] = "1"; // Tri
            CHECK_TRUE(session.ExecuteCommand("tilemap_edit_selected_cell", setShp));

            EditorCommandPayload rotCell{};
            rotCell.extras["op"] = "rotate_90";
            CHECK_TRUE(session.ExecuteCommand("tilemap_edit_selected_cell", rotCell));

            CHECK_TRUE(!session.SchemaDoc().GetPropertyValue(colLayerId, "TilemapLayer", "Chunk.0.0").empty());
            CHECK_TRUE(session.ExecuteCommand("undo", {}));
            CHECK_TRUE(session.ExecuteCommand("redo", {}));
            CHECK_TRUE(session.ExecuteCommand("tilemap_mode_off", {}));
        }

        // Inspector AssetRef QuickOpen filters project assets cleanly
        std::vector<aero::UnifiedValue> openArgs{aero::UnifiedValue{aero::StringValue{std::string_view{"TilemapLayer/TilesetPath"}}}};
        CHECK_TRUE(host.InvokeScriptMethod(rootObj, "HostOpenQuickOpenForAssetSlot", openArgs, nullptr));
        CHECK_TRUE(invokeIntNoArg("QuickOpenResultCount") >= 1);
        CHECK_TRUE(host.InvokeScriptMethod(rootObj, "HostCloseQuickOpen", {}, nullptr));

        // Toggling entity/grid visibility updates SchemaDoc active state and restores cleanly
        {
            EditorCommandPayload visP{};
            visP.entityId = terrainId;
            CHECK_TRUE(session.ExecuteCommand("toggle_entity_active", visP));
            CHECK_TRUE(session.SchemaDoc().FindTreeNode(terrainId) != nullptr &&
                       !session.SchemaDoc().FindTreeNode(terrainId)->active);
            CHECK_TRUE(session.ExecuteCommand("toggle_entity_active", visP));
            CHECK_TRUE(session.SchemaDoc().FindTreeNode(terrainId) != nullptr &&
                       session.SchemaDoc().FindTreeNode(terrainId)->active);
        }
    }

    // 6) Sparse negative chunks, cell transforms/elevation, Derived Collision/Nav sync & .atileset Inspector workflow
    {
        // Add a Derived Collision layer referencing GroundTerrain
        session.SelectEntity(gridId);
        EditorCommandPayload addCol{};
        addCol.textPayload = "DerivedCliffCol";
        addCol.extras["layerKind"] = "Collision";
        CHECK_TRUE(session.ExecuteCommand("tilemap_add_layer", addCol));
        const std::uint64_t colLayerId = session.SchemaDoc().FindNodeByName("DerivedCliffCol");
        CHECK_TRUE(colLayerId != 0u);

        // Save/assign a dedicated .atileset with cliff tile 5 (walkable=false) and verify Inspector metadata edits
        const std::filesystem::path tsAbs = projGuard.path / "tilesets/LevelSet.atileset";
        std::filesystem::create_directories(tsAbs.parent_path());
        {
            std::ofstream ofs(tsAbs, std::ios::binary);
            ofs << "@aero-tileset-asset guid=a1b2c3d4-0001-4000-8000-000000000002 version=1 name=\"LevelSet\"\n"
                << "tile_px=16,16\n\n"
                << "[source id=0]\npath=\"textures/HeroSheet.png\"\ncols=4\nrows=4\ntile_w=16\ntile_h=16\n\n"
                << "[terrain_set id=1 name=\"Ground\" mode=\"Blob47\"]\n"
                << "terrain id=0 name=\"Dirt\" color=\"#806040FF\" base_tile=1 elevation=0\n"
                << "terrain id=1 name=\"Plateau\" color=\"#C0A060FF\" base_tile=5 elevation=1 cliff_tile=5\n\n"
                << "[tile id=1 source=0 col=0 row=0]\ncol=\"None\"\nwalk=true\nbuild=true\n\n"
                << "[tile id=5 source=0 col=0 row=1]\ncol=\"FullRect\"\nwalk=false\nbuild=false\nvis=true\nelevation=1\n";
        }
        CHECK_TRUE(session.ExecuteCommand("refresh_assets", {}));
        CHECK_TRUE(session.SchemaDoc().SetPropertyDirectWithoutUndo(gridId, "TilemapGrid", "TileSetPath", "tilesets/LevelSet.atileset"));
        CHECK_TRUE(session.SchemaDoc().SetPropertyDirectWithoutUndo(terrainId, "TilemapLayer", "LayerKind", "Visual"));
        CHECK_TRUE(session.SchemaDoc().SetPropertyDirectWithoutUndo(colLayerId, "TilemapLayer", "LayerMode", "Derived"));
        CHECK_TRUE(session.SchemaDoc().SetPropertyDirectWithoutUndo(colLayerId, "TilemapLayer", "SourceVisualLayerId", std::to_string(terrainId)));

        // Inspect .atileset & mutate Tile 5 MoveCost + TerrainTag via right-side Inspector command
        EditorCommandPayload inspTs{};
        inspTs.assetPath = "tilesets/LevelSet.atileset";
        CHECK_TRUE(session.ExecuteCommand("inspect_asset", inspTs));
        session.SelectEntity(terrainId);
        EditorCommandPayload stampCliff{};
        stampCliff.extras["activeTileId"] = "5";
        stampCliff.extras["tileIds"] = "5";
        stampCliff.extras["stampCols"] = "1";
        stampCliff.extras["stampRows"] = "1";
        CHECK_TRUE(session.ExecuteCommand("tilemap_set_stamp", stampCliff));

        EditorCommandPayload editCost{};
        editCost.propPath = "Tile/MoveCost";
        editCost.floatVal = 3.5f;
        CHECK_TRUE(session.ExecuteCommand("tilemap_tile_set_prop", editCost));
        EditorCommandPayload editTag{};
        editTag.propPath = "Tile/TerrainTag";
        editTag.textPayload = "CliffWall";
        CHECK_TRUE(session.ExecuteCommand("tilemap_tile_set_prop", editTag));

        // Verify mutated .atileset roundtrips via TileSetDocument
        {
            TileSetDocument checkTs;
            CHECK_TRUE(checkTs.LoadFromFile(tsAbs));
            const TileSetTileDef* t5 = checkTs.FindTile(5);
            CHECK_TRUE(t5 != nullptr && t5->moveCost > 3.4f && t5->terrainTag == "CliffWall");
        }

        // Paint cell at negative coords (-2, -3) with Rotate90 + FlipH + Elev+1
        session.SelectEntity(terrainId);
        CHECK_TRUE(session.ExecuteCommand("tilemap_rotate_90", {}));
        CHECK_TRUE(session.ExecuteCommand("tilemap_flip_h", {}));
        CHECK_TRUE(session.ExecuteCommand("tilemap_elev_up", {}));
        CHECK_TRUE(session.ExecuteCommand("tilemap_toggle_dim_layers", {}));
        CHECK_TRUE(session.ExecuteCommand("tilemap_cycle_debug_overlay", {}));

        EditorCommandPayload negPaint{};
        negPaint.extras["tx"] = "-2";
        negPaint.extras["ty"] = "-3";
        CHECK_TRUE(session.ExecuteCommand("tilemap_paint_cell", negPaint));

        const std::string negChunk = session.SchemaDoc().GetPropertyValue(terrainId, "TilemapLayer", "Chunk.-1.-1");
        CHECK_TRUE(!negChunk.empty());
        // Derived Collision layer should also have produced Chunk.-1.-1 with collider tile 1
        const std::string derivedColChunk = session.SchemaDoc().GetPropertyValue(colLayerId, "TilemapLayer", "Chunk.-1.-1");
        CHECK_TRUE(!derivedColChunk.empty());

        // Single Undo removes the painted chunk entry cleanly
        CHECK_TRUE(session.ExecuteCommand("undo", {}));
        CHECK_TRUE(session.SchemaDoc().GetPropertyValue(terrainId, "TilemapLayer", "Chunk.-1.-1") != negChunk);
        CHECK_TRUE(session.ExecuteCommand("redo", {}));
        CHECK_TRUE(session.SchemaDoc().GetPropertyValue(terrainId, "TilemapLayer", "Chunk.-1.-1") == negChunk);

        // Reset modes back cleanly before prefab extraction
        CHECK_TRUE(session.ExecuteCommand("tilemap_mode_off", {}));

        // 6b) Derived Navigation -> Edit Nav Override + Single-Cell Tri / Custom Polygon
        EditorCommandPayload addNavDerived{};
        addNavDerived.extras["layerKind"] = "3";
        addNavDerived.textPayload = "NavWalkabilityLayer";
        CHECK_TRUE(session.ExecuteCommand("tilemap_add_layer", addNavDerived));
        const std::uint64_t derivedNavId = session.SchemaDoc().FindNodeByName("NavWalkabilityLayer");
        CHECK_TRUE(derivedNavId != 0u);
        CHECK_TRUE(session.SchemaDoc().SetPropertyDirectWithoutUndo(derivedNavId, "TilemapLayer", "LayerMode", "Derived"));
        CHECK_TRUE(session.SchemaDoc().SetPropertyDirectWithoutUndo(derivedNavId, "TilemapLayer", "SourceVisualLayerId", std::to_string(terrainId)));
        session.SelectEntity(derivedNavId);

        CHECK_TRUE(session.ExecuteCommand("tilemap_edit_nav_override", {}));
        const std::uint64_t ovNavId = session.SchemaDoc().FindNodeByName("NavWalkabilityOverride");
        CHECK_TRUE(ovNavId != 0u);
        CHECK_TRUE(session.SchemaDoc().GetPropertyValue(ovNavId, "TilemapLayer", "LayerKind") == "Navigation");
        CHECK_TRUE(session.SchemaDoc().GetPropertyValue(ovNavId, "TilemapLayer", "LayerMode") == "Override");

        EditorCommandPayload navShapeTri{};
        navShapeTri.extras["navShape"] = "1";
        CHECK_TRUE(session.ExecuteCommand("tilemap_set_nav_shape", navShapeTri));
        EditorCommandPayload navPaint{};
        navPaint.extras["tx"] = "2";
        navPaint.extras["ty"] = "3";
        CHECK_TRUE(session.ExecuteCommand("tilemap_paint_cell", navPaint));
        CHECK_TRUE(!session.SchemaDoc().GetPropertyValue(ovNavId, "TilemapLayer", "Chunk.0.0").empty());
        CHECK_TRUE(!session.SchemaDoc().GetPropertyValue(derivedNavId, "TilemapLayer", "Chunk.0.0").empty());

        EditorCommandPayload navPolySet{};
        navPolySet.extras["tx"] = "4";
        navPolySet.extras["ty"] = "5";
        navPolySet.extras["polyCsv"] = "0.0,0.0,1.0,0.0,0.5,1.0";
        CHECK_TRUE(session.ExecuteCommand("tilemap_set_cell_polygon", navPolySet));
        CHECK_TRUE(!session.SchemaDoc().GetPropertyValue(ovNavId, "TilemapLayer", "NavPoly.4.5").empty());
        CHECK_TRUE(!session.SchemaDoc().GetPropertyValue(derivedNavId, "TilemapLayer", "NavPoly.4.5").empty());

        EditorCommandPayload navPolyClr{};
        navPolyClr.extras["tx"] = "4";
        navPolyClr.extras["ty"] = "5";
        CHECK_TRUE(session.ExecuteCommand("tilemap_clear_cell_polygon", navPolyClr));
        CHECK_TRUE(session.SchemaDoc().GetPropertyValue(ovNavId, "TilemapLayer", "NavPoly.4.5").empty());
        CHECK_TRUE(session.ExecuteCommand("tilemap_mode_off", {}));

        // 6c) Direct edit on a Derived layer auto-converts to Manual (no Override layer) + respects Outliner visibility
        {
            EditorCommandPayload addAutoNav{};
            addAutoNav.extras["layerKind"] = "3";
            addAutoNav.textPayload = "AutoManualNavLayer";
            CHECK_TRUE(session.ExecuteCommand("tilemap_add_layer", addAutoNav));
            const std::uint64_t autoNavId = session.SchemaDoc().FindNodeByName("AutoManualNavLayer");
            CHECK_TRUE(autoNavId != 0u);
            CHECK_TRUE(session.SchemaDoc().SetPropertyDirectWithoutUndo(autoNavId, "TilemapLayer", "LayerMode", "Derived"));
            CHECK_TRUE(session.SchemaDoc().SetPropertyDirectWithoutUndo(autoNavId, "TilemapLayer", "SourceVisualLayerId", std::to_string(terrainId)));
            session.SelectEntity(autoNavId);
            session.StepFrame(0.016f);

            CHECK_TRUE(session.ExecuteCommand("tilemap_mode_pick", {}));
            EditorCommandPayload selC{};
            selC.extras["tx"] = "1";
            selC.extras["ty"] = "1";
            CHECK_TRUE(session.ExecuteCommand("tilemap_select_cell", selC));
            EditorCommandPayload edC{};
            edC.extras["op"] = "set_value";
            edC.extras["value"] = "1";
            CHECK_TRUE(session.ExecuteCommand("tilemap_edit_selected_cell", edC));
            CHECK_TRUE(session.SchemaDoc().GetPropertyValue(autoNavId, "TilemapLayer", "LayerMode") == "Manual");
            CHECK_TRUE(session.SchemaDoc().FindNodeByName("AutoManualNavLayerOverride") == 0u);

            // Hiding layer in Outliner suppresses tilemap brush/selection gizmos and blocks viewport painting
            const auto gizmoCount = [&] {
                auto& host = session.AppHost();
                aero::UnifiedValue value{};
                std::int64_t count = -1;
                if (host.InvokeScriptMethod(host.RootScriptObject(), "HardwareGizmoPrimCount", {}, &value)) {
                    (void)value.tryGetInt64(count);
                }
                return count;
            };
            session.StepFrame(0.016f);
            const std::int64_t gizmoBeforeHide = gizmoCount();
            EditorCommandPayload hideAutoNav{};
            hideAutoNav.entityId = autoNavId;
            CHECK_TRUE(session.ExecuteCommand("toggle_entity_active", hideAutoNav));
            session.StepFrame(0.016f);
            CHECK_TRUE(!session.SchemaDoc().FindTreeNode(autoNavId)->active);
            const std::int64_t gizmoWhileHidden = gizmoCount();
            CHECK_TRUE(gizmoWhileHidden >= 0 && gizmoWhileHidden < gizmoBeforeHide);

            const std::string chunkWhileHiddenBefore = session.SchemaDoc().GetPropertyValue(autoNavId, "TilemapLayer", "Chunk.0.0");
            CHECK_TRUE(session.ExecuteCommand("tilemap_mode_brush", {}));
            EditorCommandPayload ptrHidden{};
            ptrHidden.pointerX = 0.50f;
            ptrHidden.pointerY = 0.50f;
            ptrHidden.button = 0;
            ptrHidden.SetExtraBool("hasPointer", true);
            CHECK_TRUE(session.ExecuteCommand("viewport_pointer_down", ptrHidden));
            CHECK_TRUE(session.ExecuteCommand("viewport_pointer_up", ptrHidden));
            CHECK_TRUE(session.SchemaDoc().GetPropertyValue(autoNavId, "TilemapLayer", "Chunk.0.0") == chunkWhileHiddenBefore);

            // Undo active toggle restores visibility cleanly
            CHECK_TRUE(session.ExecuteCommand("undo", {}));
            CHECK_TRUE(session.SchemaDoc().FindTreeNode(autoNavId)->active);
            CHECK_TRUE(session.ExecuteCommand("tilemap_mode_off", {}));
        }
    }

    // 7) Extract TilemapGrid subtree to Prefab
    session.SelectEntity(gridId);
    CHECK_TRUE(session.ExecuteCommand("extract_prefab", {}));
    std::error_code ec;
    CHECK_TRUE(std::filesystem::exists(projGuard.path / "prefabs/LevelTilemapGridPrefab.ascene", ec));

    // Drop a texture with an authored grid but no named slices (the Byways-style
    // sidecar) onto Default Tileset. The path and dimensions are one undo item.
    {
        constexpr auto atlasPath = "textures/TileAtlas.png";
        auto authoredSidecar = projGuard.path / "textures/TileAtlas.png.import";
        TextureImportSettings authored{};
        CHECK_TRUE(SpriteSheetSlicer::LoadTextureImportSidecar(authoredSidecar, authored, nullptr));
        authored.gridCols = 39;
        authored.gridRows = 38;
        authored.slices.clear();
        {
            std::ofstream stream(authoredSidecar, std::ios::binary | std::ios::trunc);
            stream << SpriteSheetSlicer::SerializeTextureImportToText(authored);
            CHECK_TRUE(stream.good());
        }

        const std::string emptyGridName = "TilemapGrid_" + std::to_string(session.SchemaDoc().NodeCount() + 1u);
        CHECK_TRUE(session.ExecuteCommand("create_tilemap_grid"));
        const auto emptyGrid = session.SchemaDoc().FindNodeByName(emptyGridName);
        CHECK_TRUE(emptyGrid != 0u);
        session.SelectEntity(emptyGrid);
        const auto prop = [&](std::string_view key) { return session.SchemaDoc().GetPropertyValue(emptyGrid, "TilemapGrid", key); };
        const auto checkedDrop = [&] {
            EditorCommandPayload from{};
            from.assetPath = atlasPath;
            from.SetExtraString("kind", "Asset");
            from.SetExtraString("assetKind", "Texture");
            if (!session.ExecuteCommand("dnd_begin", from)) return false;
            EditorCommandPayload to{};
            to.entityId = emptyGrid;
            to.SetExtraString("targetKind", "Inspector");
            to.SetExtraString("targetPane", "inspector");
            to.propPath = "TilemapGrid/TilesetPath";
            return session.ExecuteCommand("dnd_commit", to);
        };
        const std::string beforeBinding = session.SchemaDoc().SerializeToText();
        CHECK_TRUE(checkedDrop());
        CHECK_TRUE(prop("TilesetPath") == atlasPath && prop("TilesetCols") == "39" && prop("TilesetRows") == "38");
        CHECK_TRUE(session.ExecuteCommand("undo"));
        CHECK_TRUE(session.SchemaDoc().SerializeToText() == beforeBinding);
        CHECK_TRUE(session.ExecuteCommand("redo"));
        CHECK_TRUE(prop("TilesetPath") == atlasPath && prop("TilesetCols") == "39" && prop("TilesetRows") == "38");
        CHECK_TRUE(session.ExecuteCommand("undo"));

        EditorCommandPayload picker{};
        picker.propPath = "TilemapGrid/TilesetPath";
        picker.valueKind = "asset";
        picker.textPayload = atlasPath;
        CHECK_TRUE(session.ExecuteCommand("commit_prop", picker));
        CHECK_TRUE(prop("TilesetPath") == atlasPath && prop("TilesetCols") == "39" && prop("TilesetRows") == "38");
        CHECK_TRUE(session.ExecuteCommand("undo"));
        CHECK_TRUE(session.SchemaDoc().SerializeToText() == beforeBinding);

        // A painted inheriting visual layer blocks atlas dimension inference.
        std::uint64_t visualLayer = 0u;
        for (const auto& node : session.SchemaDoc().Nodes()) {
            if (const auto* info = session.SchemaDoc().FindTreeNode(node.meta.nodeId); info && info->parentId == emptyGrid) {
                visualLayer = node.meta.nodeId;
                break;
            }
        }
        CHECK_TRUE(visualLayer != 0u);
        session.SelectEntity(visualLayer);
        EditorCommandPayload paint{};
        paint.extras["tx"] = "0";
        paint.extras["ty"] = "0";
        paint.extras["tileId"] = "2";
        const std::string cellsBeforePaint = session.SchemaDoc().GetPropertyValue(visualLayer, "TilemapLayer", "Cells");
        CHECK_TRUE(session.ExecuteCommand("tilemap_paint_cell", paint));
        const std::string painted = session.SchemaDoc().GetPropertyValue(visualLayer, "TilemapLayer", "Cells");
        CHECK_TRUE(painted != cellsBeforePaint);
        session.SelectEntity(emptyGrid);
        const std::string colsBefore = prop("TilesetCols"), rowsBefore = prop("TilesetRows");
        CHECK_TRUE(checkedDrop());
        CHECK_TRUE(prop("TilesetPath") == atlasPath && prop("TilesetCols") == colsBefore && prop("TilesetRows") == rowsBefore);
        CHECK_TRUE(session.SchemaDoc().GetPropertyValue(visualLayer, "TilemapLayer", "Cells") == painted);

        // Exercise a finite map under the real Scene viewport down/move/up
        // command sequence. Cast the fresh grid onto the platformer fixture's
        // known visible two-row strip, away from the project data on disk.
        CHECK_TRUE(session.SchemaDoc().SetPropertyDirectWithoutUndo(emptyGrid, "Transform", "Position", "-8,-2,0"));
        CHECK_TRUE(session.SchemaDoc().SetPropertyDirectWithoutUndo(emptyGrid, "TilemapGrid", "Width", "16"));
        CHECK_TRUE(session.SchemaDoc().SetPropertyDirectWithoutUndo(emptyGrid, "TilemapGrid", "Height", "2"));
        session.SelectEntity(visualLayer);
        CHECK_TRUE(session.ExecuteCommand("tilemap_mode_brush"));
        EditorCommandPayload stamp{};
        stamp.extras["activeTileId"] = "7";
        stamp.extras["tileIds"] = "7";
        stamp.extras["stampCols"] = "1";
        stamp.extras["stampRows"] = "1";
        CHECK_TRUE(session.ExecuteCommand("tilemap_set_stamp", stamp));
        session.StepFrame(0.016f);
        const auto brushPointer = [](float x, float y, bool leftHeld) {
            EditorCommandPayload pointer{};
            pointer.pointerX = x;
            pointer.pointerY = y;
            pointer.button = 0;
            pointer.SetExtraBool("hasPointer", true);
            pointer.SetExtraBool("leftHeld", leftHeld);
            return pointer;
        };
        const auto preStroke = session.SchemaDoc().SerializeToText();
        const auto undoBefore = session.TransactionBus().UndoCount();
        CHECK_TRUE(session.ExecuteCommand("viewport_pointer_down", brushPointer(0.43f, 0.77f, true)));
        const auto afterFirstCell = session.SchemaDoc().SerializeToText();
        CHECK_TRUE(afterFirstCell != preStroke);
        CHECK_TRUE(session.ExecuteCommand("viewport_pointer_move", brushPointer(0.55f, 0.77f, true)));
        const auto afterStroke = session.SchemaDoc().SerializeToText();
        CHECK_TRUE(afterStroke != afterFirstCell && session.TransactionBus().UndoCount() == undoBefore);

        // Mouse capture can deliver an out-of-client move, then another move
        // back inside with no new click. Neither may extend or restart paint.
        CHECK_TRUE(session.ExecuteCommand("viewport_pointer_move", brushPointer(-1.0f, -1.0f, true)));
        CHECK_TRUE(session.SchemaDoc().SerializeToText() == afterStroke);
        CHECK_TRUE(session.TransactionBus().UndoCount() == undoBefore + 1u);
        CHECK_TRUE(session.ExecuteCommand("viewport_pointer_move", brushPointer(0.66f, 0.77f, true)));
        CHECK_TRUE(session.ExecuteCommand("viewport_pointer_up", brushPointer(0.66f, 0.77f, false)));
        CHECK_TRUE(session.SchemaDoc().SerializeToText() == afterStroke);
        CHECK_TRUE(session.TransactionBus().UndoCount() == undoBefore + 1u);

        CHECK_TRUE(session.ExecuteCommand("undo") && session.SchemaDoc().SerializeToText() == preStroke);
        CHECK_TRUE(session.ExecuteCommand("redo") && session.SchemaDoc().SerializeToText() == afterStroke);

        // A stroke started wholly outside the viewport is also a no-op.
        const auto postRedoUndo = session.TransactionBus().UndoCount();
        CHECK_TRUE(session.ExecuteCommand("viewport_pointer_down", brushPointer(-1.0f, -1.0f, true)));
        CHECK_TRUE(session.ExecuteCommand("viewport_pointer_up", brushPointer(-1.0f, -1.0f, false)));
        CHECK_TRUE(session.SchemaDoc().SerializeToText() == afterStroke);
        CHECK_TRUE(session.TransactionBus().UndoCount() == postRedoUndo);

        // A due terrain checkpoint must contain the entire committed stroke,
        // not the partial drag, and must not overwrite the project scene.
        if (std::getenv("AERO_TEST_TERRAIN_RECOVERY")) {
            auto& autosave = session.AutoSave();
            autosave.SetEnabled(true);
            autosave.SetIntervalSeconds(120.0);
            const auto baselineSnapshot = autosave.LastWrittenSnapshotPath();
            const auto sceneFile = session.ActiveScenePath();
            const auto readFile = [](const std::filesystem::path& p) {
                std::ifstream in(p, std::ios::binary);
                return std::string(std::istreambuf_iterator<char>(in), {});
            };
            const auto originalOnDisk = readFile(sceneFile);
            CHECK_TRUE(!originalOnDisk.empty());
            auto nextStamp = stamp;
            nextStamp.extras["activeTileId"] = "8";
            nextStamp.extras["tileIds"] = "8";
            CHECK_TRUE(session.ExecuteCommand("tilemap_set_stamp", nextStamp));
            CHECK_TRUE(session.ExecuteCommand("viewport_pointer_down", brushPointer(0.43f, 0.77f, true)));
            for (int i = 0; i < 21; ++i) session.StepFrame(1.0f);
            CHECK_TRUE(autosave.LastWrittenSnapshotPath() == baselineSnapshot);
            CHECK_TRUE(session.ExecuteCommand("viewport_pointer_up", brushPointer(0.43f, 0.77f, false)));
            session.StepFrame(0.016f);
            const auto snapshot = autosave.LastWrittenSnapshotPath();
            if (snapshot.empty() || snapshot == baselineSnapshot) {
                std::cerr << "[terrain recovery] dirty=" << session.IsActiveSceneDirty()
                          << " pending=" << autosave.HasPendingAutoSave(session.TransactionBus().Revision(),
                                 session.TransactionBus().CurrentTopCommandId())
                          << " mode=" << static_cast<int>(session.ActiveEditorContextMode())
                          << " xamlOpen=" << !session.ActiveXamlPath().empty()
                          << " revision=" << session.TransactionBus().Revision()
                          << " changed=" << (session.SchemaDoc().SerializeToText() != afterStroke)
                          << " dir=" << autosave.AutoSaveDir() << '\n';
            }
            CHECK_TRUE(!snapshot.empty() && snapshot != baselineSnapshot);
            CHECK_TRUE(session.SchemaDoc().SerializeToText() != afterStroke);
            CHECK_TRUE(readFile(snapshot) == session.SchemaDoc().SerializeToText());
            CHECK_TRUE(readFile(sceneFile) == originalOnDisk);
            session.StepFrame(1.0f);
            CHECK_TRUE(autosave.LastWrittenSnapshotPath() == snapshot);
            std::cout << "[PASS] Terrain recovery writes a complete stroke without replacing the scene.\n";
        }

        // Extended stress on a disposable authoring fixture (never the user's map).
        if (std::getenv("AERO_TEST_DESERT_BRUSH_STRESS")) {
            CHECK_TRUE(session.SchemaDoc().SetPropertyDirectWithoutUndo(emptyGrid, "TilemapGrid", "TilesetCols", "46"));
            CHECK_TRUE(session.SchemaDoc().SetPropertyDirectWithoutUndo(emptyGrid, "TilemapGrid", "TilesetRows", "45"));
            session.SelectEntity(emptyGrid);
            session.SelectEntity(visualLayer);
            session.StepFrame(0.016f);
            auto& host = session.AppHost();
            const auto rootObj = host.RootScriptObject();
            aero::UnifiedValue boxValue{};
            CHECK_TRUE(host.ReadScriptMember(rootObj, "_tmSearchBox", boxValue));
            const auto* box = std::get_if<aero::rs_rt::ObjectRef>(&boxValue);
            CHECK_TRUE(box && box->valid());
            const auto stableScene = session.SchemaDoc().SerializeToText();
            double maxMs = 0.0;
            const auto allStart = std::chrono::steady_clock::now();
            std::size_t peakUiBytes = 0;
            std::array<std::uint64_t, 5> phaseAlloc{};
            const auto allocation = [&] { return host.Domains().uiHeap().statistics().bytesAllocated; };
            // Diagnostic A/B only: stop mutation and drain to distinguish
            // transient GC debt from objects retained by roots. Never turn
            // this on for the acceptance benchmark or the live editor.
            const bool retentionProbe = std::getenv("AERO_TEST_UI_GC_RETENTION_PROBE") != nullptr;
            const bool continuousBrush = std::getenv("AERO_TEST_DESERT_CONTINUOUS_BRUSH") != nullptr;
            CHECK_TRUE(!(continuousBrush && retentionProbe));
            const bool checkpointDuringStress = std::getenv("AERO_TEST_DESERT_BRUSH_RECOVERY") != nullptr;
            CHECK_TRUE(!checkpointDuringStress || continuousBrush);
            std::size_t recoverySnapshots = 0u;
            std::filesystem::path lastObservedSnapshot = session.AutoSave().LastWrittenSnapshotPath();
            const auto readStressFile = [](const std::filesystem::path& path) {
                std::ifstream in(path, std::ios::binary);
                return std::string(std::istreambuf_iterator<char>(in), {});
            };
            const auto originalStressFile = checkpointDuringStress ? readStressFile(session.ActiveScenePath()) : std::string{};
            const auto verifyRecoverySnapshot = [&] {
                const auto& path = session.AutoSave().LastWrittenSnapshotPath();
                if (path == lastObservedSnapshot) return true;
                lastObservedSnapshot = path;
                ++recoverySnapshots;
                return readStressFile(path) == session.SchemaDoc().SerializeToText();
            };
            if (checkpointDuringStress) {
                CHECK_TRUE(!originalStressFile.empty());
                session.AutoSave().SetEnabled(true);
                // Exercise several writes in one run; live editor uses its regular terrain cadence.
                session.AutoSave().SetIntervalSeconds(5.0);
            } else if (continuousBrush) {
                EditorCommandPayload noAutoSave{};
                noAutoSave.SetExtraBool("enabled", false);
                CHECK_TRUE(session.ExecuteCommand("autosave_set_config", noAutoSave));
            }
            const auto continuousUndoBaseline = session.TransactionBus().UndoCount();
            const int iterations = retentionProbe ? 120 : 1000;
            auto drainAndMeasure = [&](int step) {
                auto& heap = host.Domains().uiHeap();
                aero::rs_rt::RootSet roots;
                const auto before = heap.statistics().liveBytes;
                heap.collectFull(roots);
                const auto afterOne = heap.statistics().liveBytes;
                const auto boxes = host.World().SweepDeadObjectBoxes();
                heap.collectFull(roots);
                const auto afterTwo = heap.statistics().liveBytes;
                const auto image = heap.snapshot(&roots);
                using TypeKey = std::pair<int, std::uint64_t>;
                std::map<TypeKey, std::pair<std::size_t, std::size_t>> histogram;
                for (const auto& obj : image.objects) {
                    auto& v = histogram[{static_cast<int>(obj.kind), obj.typeId}];
                    v.first += obj.sizeBytes;
                    ++v.second;
                }
                std::vector<std::pair<TypeKey, std::pair<std::size_t, std::size_t>>> ranks(
                    histogram.begin(), histogram.end());
                std::sort(ranks.begin(), ranks.end(), [](const auto& x, const auto& y) {
                    return x.second.first > y.second.first;
                });
                std::cout << "[UI retention probe] step=" << step << " before=" << before
                          << " after1=" << afterOne << " after2=" << afterTwo
                          << " deadBoxes=" << boxes << " roots=" << image.roots.size()
                          << " objects=" << image.objects.size()
                          << " visualNodes=" << host.World().LiveNodeCount()
                          << " objectBoxes=" << host.World().LiveObjectBoxCount() << std::endl;
                const auto program = host.Program();
                const auto describeType = [&](std::uint64_t id) {
                    const auto* type = program ? program->resolveType(id) : nullptr;
                    return type ? type->moduleName + "::" + type->name : std::string{};
                };
                std::map<std::uint32_t, std::uint64_t> typesBySlot;
                for (const auto& obj : image.objects) typesBySlot.emplace(obj.reference.slot, obj.typeId);
                std::map<std::pair<std::string, std::uint64_t>, std::size_t> rootTypes;
                for (const auto& root : image.roots) {
                    const auto it = typesBySlot.find(root.reference.slot);
                    if (it != typesBySlot.end()) ++rootTypes[{root.kind, it->second}];
                }
                std::vector<std::pair<std::pair<std::string, std::uint64_t>, std::size_t>> rootsByCount(
                    rootTypes.begin(), rootTypes.end());
                std::sort(rootsByCount.begin(), rootsByCount.end(), [](const auto& x, const auto& y) {
                    return x.second > y.second;
                });
                for (std::size_t j = 0; j < std::min<std::size_t>(12, rootsByCount.size()); ++j) {
                    const auto& [key, n] = rootsByCount[j];
                    std::cout << "[UI retention roots] kind=" << key.first
                              << " type=" << key.second << " name=" << describeType(key.second)
                              << " count=" << n << std::endl;
                }
                for (std::size_t j = 0; j < std::min<std::size_t>(8, ranks.size()); ++j) {
                    std::cout << "[UI retention type] kind=" << ranks[j].first.first
                              << " type=" << ranks[j].first.second << " name=" << describeType(ranks[j].first.second)
                              << " bytes=" << ranks[j].second.first
                              << " objects=" << ranks[j].second.second << std::endl;
                }
            };
            if (retentionProbe) drainAndMeasure(0);
            for (int i = 0; i < iterations; ++i) {
                const auto begin = std::chrono::steady_clock::now();
                auto allocBefore = allocation();
                const auto sampleAllocation = [&](std::size_t phase) {
                    const auto now = allocation();
                    if (now >= allocBefore) phaseAlloc[phase] += now - allocBefore;
                    allocBefore = now;
                };
                int id = 10 + ((i * 647) % 2036);
                const auto query = "#" + std::to_string(id);
                CHECK_TRUE(host.InvokeScriptMethod(*box, "set_Text", {aero::UnifiedValue{aero::StringValue{query}}}));
                if (!host.InvokeScriptMethod(rootObj, "SubmitTilemapPaletteQuery", {})) {
                    const auto mem = host.Domains().uiHeap().statistics();
                    std::cerr << "[UI GC stress] submit error at iteration=" << i + 1
                              << " tile=" << id << " live=" << mem.liveBytes
                              << " objects=" << mem.liveObjects << "\n";
                    CHECK_TRUE(false);
                }
                aero::UnifiedValue selected{};
                std::int64_t selectedId = 0;
                CHECK_TRUE(host.ReadScriptMember(rootObj, "_tmActiveTileId", selected) &&
                    selected.tryGetInt64(selectedId) && selectedId == id);
                sampleAllocation(0);
                // The UI submits via the host mailbox. In the real window input
                // goes through that mailbox too; this fixture calls native pointer
                // commands directly, so first drain the preceding stamp event.
                session.StepFrame(0.016f);
                sampleAllocation(1);
                if (checkpointDuringStress) CHECK_TRUE(verifyRecoverySnapshot());
                CHECK_TRUE(session.ExecuteCommand("viewport_pointer_down", brushPointer(0.43f, 0.77f, true)));
                CHECK_TRUE(session.ExecuteCommand("viewport_pointer_up", brushPointer(0.43f, 0.77f, false)));
                CHECK_TRUE(session.SchemaDoc().SerializeToText() != stableScene);
                aero_studio::detail::TileChunk16Data paintedChunk{};
                CHECK_TRUE(aero_studio::detail::ParseTilemapChunkValue(
                    session.SchemaDoc().GetPropertyValue(visualLayer, "TilemapLayer", "Chunk.0.0"), paintedChunk));
                CHECK_TRUE(std::count(paintedChunk.tileIds.begin(), paintedChunk.tileIds.end(), id) == 1);
                sampleAllocation(2);
                if (!continuousBrush) {
                    CHECK_TRUE(session.ExecuteCommand("undo") && session.SchemaDoc().SerializeToText() == stableScene);
                } else {
                    CHECK_TRUE(session.TransactionBus().UndoCount() >
                               std::min(continuousUndoBaseline, std::size_t{1}));
                }
                sampleAllocation(3);
                session.StepFrame(0.016f);
                sampleAllocation(4);
                if (checkpointDuringStress) CHECK_TRUE(verifyRecoverySnapshot());
                if ((i % 50) == 49) {
                    if (!continuousBrush) {
                        host.ServiceIdleUiGc();
                        CHECK_TRUE(session.ExecuteCommand("save_scene"));
                    }
                    std::cout << "[UI GC stress] " << i + 1 << "/" << iterations << "; average alloc bytes:"
                              << " select=" << phaseAlloc[0] / 50 << " mailbox/frame=" << phaseAlloc[1] / 50
                              << " paint=" << phaseAlloc[2] / 50 << " undo=" << phaseAlloc[3] / 50
                              << " render/frame=" << phaseAlloc[4] / 50
                              << "; live=" << host.Domains().uiHeap().statistics().liveBytes << std::endl;
                    phaseAlloc.fill(0);
                }
                if (retentionProbe && (i + 1) % 60 == 0) drainAndMeasure(i + 1);
                peakUiBytes = std::max(peakUiBytes, host.Domains().uiHeap().statistics().liveBytes);
                maxMs = std::max(maxMs, std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - begin).count());
            }
            if (checkpointDuringStress) {
                CHECK_TRUE(recoverySnapshots >= 5u);
                CHECK_TRUE(readStressFile(session.ActiveScenePath()) == originalStressFile);
                std::cout << "[continuous brush] verified recovery checkpoints=" << recoverySnapshots
                          << "; project scene remains unchanged\n";
            }
            if (continuousBrush) {
                const auto afterContinuous = session.SchemaDoc().SerializeToText();
                CHECK_TRUE(session.ExecuteCommand("undo") && session.SchemaDoc().SerializeToText() != afterContinuous);
                CHECK_TRUE(session.ExecuteCommand("redo") && session.SchemaDoc().SerializeToText() == afterContinuous);
                std::cout << "[continuous brush] no manual saves, explicit idle GC or per-stroke undos; final undo/redo passed\n";
            }
            std::cout << "[UI GC stress] max iteration=" << maxMs << " ms, peak UI heap="
                      << peakUiBytes << " bytes, elapsed=" << std::chrono::duration<double>(
                          std::chrono::steady_clock::now() - allStart).count() << " s" << std::endl;
        }

        CHECK_TRUE(session.ExecuteCommand("tilemap_mode_off"));

        auto& historyHost = session.AppHost();
        const auto historyRoot = historyHost.RootScriptObject();
        CHECK_TRUE(session.ExecuteCommand("open_undo_history"));
        aero::UnifiedValue visible{};
        bool historyOpen = false;
        CHECK_TRUE(historyHost.InvokeScriptMethod(historyRoot, "HostIsUndoHistoryOpen", {}, &visible) &&
                   visible.tryGetBool(historyOpen) && historyOpen);
        aero::UnifiedValue currentUndoCount{};
        std::int64_t uiUndoCount = -1;
        CHECK_TRUE(historyHost.ReadScriptMember(historyRoot, "_histCurrentUndoCount", currentUndoCount) &&
                   currentUndoCount.tryGetInt64(uiUndoCount) &&
                   uiUndoCount == static_cast<std::int64_t>(session.TransactionBus().UndoCount()));
        CHECK_TRUE(historyHost.InvokeScriptMethod(historyRoot, "HostCloseUndoHistoryDialog", {}));
    }

    std::cout << "[PASS] TestTilemapGridAndLayersArchitecture passed.\n";
    return 0;
}

int TestMotionPreviewPlaybackEvents() {
    using namespace aero_studio;
    const ScopedTempDir workspace("motion_playback");
    CHECK_TRUE(SeedBlankAmobInTempWorkspace(workspace.path));

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 900u;
    StudioWorkbenchSession session(cfg);
    CHECK_TRUE(session.InitializeUI(nullptr));

    EditorCommandPayload openMotion{};
    openMotion.assetPath = (workspace.path / "animations/NewMotion1.amob").string();
    CHECK_TRUE(session.ExecuteCommand("motion_open", openMotion));
    CHECK_TRUE(session.MotionEditor().GetSummary().isAttachedLive);

    EditorCommandPayload playbackEvent{};
    playbackEvent.textPayload = "PreviewPlaybackEvent";
    playbackEvent.SetExtraDouble("timeSec", 0.04);
    CHECK_TRUE(session.ExecuteCommand("seq_add_event", playbackEvent));
    CHECK_TRUE(session.ExecuteCommand("motion_play"));
    for (int i = 0; i < 8; ++i) {
        session.StepFrame(0.016f);
    }
    CHECK_TRUE(session.ExecuteCommand("motion_pause"));
    CHECK_TRUE(!session.MotionEditor().IsPlaying());
    const float pausedTime = session.MotionEditor().CurrentTime();
    session.StepFrame(0.016f);
    CHECK_TRUE(session.MotionEditor().CurrentTime() == pausedTime);
    const auto& logs = session.ConsoleEntries();
    CHECK_TRUE(std::count_if(logs.begin(), logs.end(), [](const auto& entry) {
        return entry.source == "Motion" && entry.message.find("Event 'PreviewPlaybackEvent'") == 0;
    }) == 1);

    auto& host = session.AppHost();
    const auto root = host.RootScriptObject();
    const auto visibleConsoleRows = [&]() {
        aero::UnifiedValue result{};
        std::int64_t count = -1;
        if (host.InvokeScriptMethod(root, "ConsoleVisibleRowCount", {}, &result)) {
            (void)result.tryGetInt64(count);
        }
        return count;
    };
    CHECK_TRUE(host.InvokeScriptMethod(
        root, "HostSetConsoleFilter",
        {aero::UnifiedValue{std::int64_t{0}}, aero::UnifiedValue{true},
         aero::UnifiedValue{aero::StringValue{std::string_view{"Event 'PreviewPlaybackEvent'"}}}}));
    CHECK_TRUE(visibleConsoleRows() == 1);
    session.AppendConsoleLog(ConsoleSeverity::Info, "Motion", "Event 'PreviewPlaybackEvent' repeated");
    CHECK_TRUE(visibleConsoleRows() == 2);
    session.AppendConsoleLog(ConsoleSeverity::Info, "Motion", "Event 'PreviewPlaybackEvent' repeated");
    CHECK_TRUE(visibleConsoleRows() == 2);
    session.ClearConsoleLogs();
    CHECK_TRUE(visibleConsoleRows() == 0);
    session.AppendConsoleLog(ConsoleSeverity::Info, "Motion", "Event 'PreviewPlaybackEvent' repeated");
    CHECK_TRUE(visibleConsoleRows() == 1);
    return 0;
}

int TestMotionDesignerStateTimelineAndSpriteFrames() {
    using namespace aero_studio;
    const ScopedTempDir workspace("motion_designer_workflow");
    std::error_code ec;
    const std::filesystem::path srcProj = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/actor_binding";
    std::filesystem::copy(
        srcProj, workspace.path,
        std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
    CHECK_TRUE(!ec);
    CHECK_TRUE(SeedBlankAmobInTempWorkspace(workspace.path));

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 900u;
    StudioWorkbenchSession session(cfg);
    CHECK_TRUE(session.InitializeUI(nullptr));
    std::string openErr;
    CHECK_TRUE(session.OpenProject(workspace.path, &openErr));

    EditorCommandPayload openMotion{};
    openMotion.assetPath = (workspace.path / "animations/NewMotion1.amob").string();
    CHECK_TRUE(session.ExecuteCommand("motion_open", openMotion));
    CHECK_TRUE(session.MotionEditor().IsLoaded());

    // 1. Create Walk state with dedicated clip + rename & configure via MotionState/* and MotionClip/*
    EditorCommandPayload addWalk{};
    addWalk.textPayload = "Walk";
    addWalk.SetExtraBool("createClip", true);
    addWalk.SetExtraDouble("duration", 0.6);
    CHECK_TRUE(session.ExecuteCommand("motion_add_sm_state", addWalk));
    const std::uint32_t walkStateIdx = session.MotionEditor().SelectedStateIndex();
    const std::uint32_t walkClipIdx = session.MotionEditor().ActiveClipIndex();
    CHECK_TRUE(walkStateIdx != MOTION_EDITOR_INVALID_INDEX);
    CHECK_TRUE(walkClipIdx >= 1u);

    // Rename state via Inspector MotionState/Name -> Run, change Clip to Walk/0.4s/OneShot
    EditorCommandPayload renameSt{};
    renameSt.propPath = "MotionState/Name";
    renameSt.valueKind = "string";
    renameSt.textPayload = "Run";
    CHECK_TRUE(session.ExecuteCommand("commit_prop", renameSt));
    CHECK_TRUE(session.MotionEditor().GetLayerStates(0u)[walkStateIdx].name == "Run");

    EditorCommandPayload editClipDur{};
    editClipDur.propPath = "MotionClip/" + std::to_string(walkClipIdx) + "/Duration";
    editClipDur.valueKind = "float";
    editClipDur.floatVal = 0.25f;
    CHECK_TRUE(session.ExecuteCommand("commit_prop", editClipDur));

    EditorCommandPayload editClipLoop{};
    editClipLoop.propPath = "MotionClip/" + std::to_string(walkClipIdx) + "/LoopMode";
    editClipLoop.valueKind = "enum";
    editClipLoop.SetExtraInt("intVal", 0); // OneShot
    CHECK_TRUE(session.ExecuteCommand("commit_prop", editClipLoop));

    // Add an event at t=0.05s on Run clip and select Idle then Run to verify State -> Timeline switch!
    EditorCommandPayload addEv{};
    addEv.SetExtraInt("clipIndex", static_cast<std::int64_t>(walkClipIdx));
    addEv.SetExtraDouble("timeSec", 0.05);
    addEv.textPayload = "RunFootstep";
    CHECK_TRUE(session.ExecuteCommand("motion_add_event", addEv));

    EditorCommandPayload selIdle{};
    selIdle.graphNodeId = "sm_l0_s1";
    CHECK_TRUE(session.ExecuteCommand("motion_sm_select_state", selIdle));
    CHECK_TRUE(session.MotionEditor().ActiveClipIndex() == 0u);

    EditorCommandPayload selRun{};
    selRun.graphNodeId = "sm_l0_s" + std::to_string(walkStateIdx);
    CHECK_TRUE(session.ExecuteCommand("motion_sm_select_state", selRun));
    CHECK_TRUE(session.MotionEditor().ActiveClipIndex() == walkClipIdx);

    // Play Run (OneShot 0.25s): must fire RunFootstep and auto-stop at end!
    CHECK_TRUE(session.ExecuteCommand("motion_play"));
    for (int i = 0; i < 20; ++i) {
        session.StepFrame(0.02f);
    }
    CHECK_TRUE(!session.MotionEditor().IsPlaying());
    CHECK_TRUE(std::fabs(session.MotionEditor().CurrentTime() - 0.25f) < 1e-3f);
    const auto& logs = session.ConsoleEntries();
    CHECK_TRUE(std::any_of(logs.begin(), logs.end(), [](const auto& entry) {
        return entry.source == "Motion" && entry.message.find("Event 'RunFootstep'") == 0;
    }));

    // 2. Import 2 distinct sprite slices into a frame-sequence clip + state and verify frame-by-frame rendering differs!
    // Both slices are centered under the stock opaque demo Body. Keep authored
    // bitmap-under-vector ordering, but expose the flipbook for this pixel test.
    const auto starterNodes = session.MotionEditor().GetNodes();
    CHECK_TRUE(starterNodes.size() > 1u && starterNodes[1].name == "Body");
    EditorCommandPayload bodyVisibility{};
    bodyVisibility.SetExtraInt("nodeIndex", 1);
    bodyVisibility.SetExtraBool("hidden", true);
    CHECK_TRUE(session.ExecuteCommand("motion_patch_node", bodyVisibility));
    EditorCommandPayload impSprites{};
    impSprites.textPayload = "textures/CyberAtlas.png";
    impSprites.SetExtraString("slicesCsv", "KnightHero,PortalGate");
    impSprites.SetExtraString("clipName", "SpriteCycle");
    impSprites.SetExtraDouble("fps", 10.0); // frame 0 @ 0.0s, frame 1 @ 0.1s
    impSprites.SetExtraBool("addState", true);
    CHECK_TRUE(session.ExecuteCommand("motion_import_atlas_slices", impSprites));
    const std::uint32_t spriteClipIdx = session.MotionEditor().ActiveClipIndex();
    session.StepFrame(0.016f);
    const auto frame0Rgba = session.LastMotionTearOffRgba();
    CHECK_TRUE(!frame0Rgba.empty());

    // Play 0.12s -> advances to frame 1 (PortalGate); pixels MUST differ from frame 0 (not stacked!)
    CHECK_TRUE(session.ExecuteCommand("motion_play"));
    for (int i = 0; i < 8; ++i) {
        session.StepFrame(0.016f);
    }
    CHECK_TRUE(session.MotionEditor().ActiveClipIndex() == spriteClipIdx);
    CHECK_TRUE(session.MotionEditor().CurrentTime() >= 0.10f);
    const auto frame1Rgba = session.LastMotionTearOffRgba();
    CHECK_TRUE(frame1Rgba.size() == frame0Rgba.size());
    std::size_t diffPixels = 0u;
    for (std::size_t pi = 0u; pi + 3u < frame0Rgba.size(); pi += 4u) {
        if (std::abs(int(frame0Rgba[pi]) - int(frame1Rgba[pi])) > 10 ||
            std::abs(int(frame0Rgba[pi + 1u]) - int(frame1Rgba[pi + 1u])) > 10 ||
            std::abs(int(frame0Rgba[pi + 2u]) - int(frame1Rgba[pi + 2u])) > 10) {
            ++diffPixels;
        }
    }
    CHECK_TRUE(diffPixels > 100u);
    bodyVisibility.SetExtraBool("hidden", starterNodes[1].hidden);
    CHECK_TRUE(session.ExecuteCommand("motion_patch_node", bodyVisibility));

    // 2a. Rig/Setup exposes transform and path tools; Animate keeps only its seven pose tools.
    {
        auto& amobHost = session.AppHost();
        const aero::ObjectRef amobRoot = amobHost.RootScriptObject();
        auto countAmobVisibleTools = [&]() -> int {
            aero::UnifiedValue rsV{};
            if (!amobHost.ReadScriptMember(amobRoot, "_motionRailStack", rsV)) return -1;
            const auto* rsf = std::get_if<aero::rs_rt::ObjectRef>(&rsV);
            if (!rsf || !rsf->valid()) return -1;
            aero::UnifiedValue nhV{};
            aero::NativeHandle nh{};
            if (!amobHost.ReadScriptMember(*rsf, "__nativeHandle", nhV) || !nhV.tryGetNativeHandle(nh)) return -1;
            const auto* rsn = amobHost.World().GetNode(amobHost.World().ResolveHandle(nh));
            if (!rsn) return -1;
            int cnt = 0;
            for (const auto cid : rsn->children) {
                const auto* cv = amobHost.World().GetNode(cid);
                if (cv && cv->layout.visibility == aero::Visibility::Visible) ++cnt;
            }
            return cnt;
        };
        auto amobRightVis = [&]() -> aero::Visibility {
            aero::UnifiedValue rv{};
            if (!amobHost.ReadScriptMember(amobRoot, "_animRightHost", rv)) return aero::Visibility::Collapsed;
            const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&rv);
            if (!ref || !ref->valid()) return aero::Visibility::Collapsed;
            aero::UnifiedValue nhV{};
            aero::NativeHandle nh{};
            if (!amobHost.ReadScriptMember(*ref, "__nativeHandle", nhV) || !nhV.tryGetNativeHandle(nh)) return aero::Visibility::Collapsed;
            const auto* vn = amobHost.World().GetNode(amobHost.World().ResolveHandle(nh));
            return vn ? vn->layout.visibility : aero::Visibility::Collapsed;
        };
        EditorCommandPayload amobDes{};
        amobDes.textPayload = "design";
        CHECK_TRUE(session.ExecuteCommand("motion_set_edit_mode", amobDes));
        session.StepFrame(0.016f);
        CHECK_TRUE(countAmobVisibleTools() == 12); // Includes the directly usable G/R/E/A tools.
        CHECK_TRUE(amobRightVis() == aero::Visibility::Collapsed);

        EditorCommandPayload amobAnim{};
        amobAnim.textPayload = "animate";
        CHECK_TRUE(session.ExecuteCommand("motion_set_edit_mode", amobAnim));
        session.StepFrame(0.016f);
        CHECK_TRUE(countAmobVisibleTools() == 8); // animate includes path points
        CHECK_TRUE(amobRightVis() == aero::Visibility::Visible);
    }

    // 2b. Phase 1 2D Animation Redesign verification on CyberKnight.anim2d
    {
        EditorCommandPayload openAnim2d{};
        openAnim2d.assetPath = "anims/CyberKnight.anim2d";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openAnim2d));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.MotionEditor().IsLoaded() && session.MotionEditor().IsAnim2d());

        auto& a2Host = session.AppHost();
        const aero::ObjectRef a2Root = a2Host.RootScriptObject();
        CHECK_TRUE(a2Root.valid());
        auto readVis = [&](const char* member) -> aero::Visibility {
            aero::UnifiedValue refV{};
            if (!a2Host.ReadScriptMember(a2Root, member, refV)) return aero::Visibility::Collapsed;
            const auto* r = std::get_if<aero::rs_rt::ObjectRef>(&refV);
            if (!r || !r->valid()) return aero::Visibility::Collapsed;
            aero::UnifiedValue nhV{};
            aero::NativeHandle nh{};
            if (!a2Host.ReadScriptMember(*r, "__nativeHandle", nhV) || !nhV.tryGetNativeHandle(nh)) {
                return aero::Visibility::Collapsed;
            }
            const auto nid = a2Host.World().ResolveHandle(nh);
            const auto* vn = nid.IsValid() ? a2Host.World().GetNode(nid) : nullptr;
            return vn ? vn->layout.visibility : aero::Visibility::Collapsed;
        };
        auto extractStrValue = [&](const aero::UnifiedValue& v) -> std::string {
            if (const auto* sv = std::get_if<aero::StringValue>(&v)) return sv->str();
            if (const auto* sp = std::get_if<std::string>(&v)) return *sp;
            if (const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&v);
                ref && ref->valid() && ref->kind == aero::rs_rt::ObjectKind::String) {
                if (const auto sv = a2Host.Domains().stringViewAcrossDomains(*ref)) {
                    return std::string(*sv);
                }
            }
            return {};
        };
        auto readStrMember = [&](const char* member) -> std::string {
            aero::UnifiedValue v{};
            if (!a2Host.ReadScriptMember(a2Root, member, v)) return {};
            return extractStrValue(v);
        };

        // .anim2d defaults to clip editing with 3-section Animation Outliner + 2-mode Stage|SM toggle + FlipX preview
        CHECK_TRUE(readStrMember("_motionStageMode") == "animate");
        CHECK_TRUE(readVis("_motionViewportLayer") == aero::Visibility::Visible);
        CHECK_TRUE(readVis("_motionSmStageHost") == aero::Visibility::Collapsed);
        CHECK_TRUE(readVis("_anim2dNavHost") == aero::Visibility::Visible);
        CHECK_TRUE(readVis("_anim2dNavTree") == aero::Visibility::Visible);
        CHECK_TRUE(readVis("_a2BtnAddPart") == aero::Visibility::Visible);
        CHECK_TRUE(readVis("_a2BtnInstantiateChild") == aero::Visibility::Visible);
        const auto headerGlyph = [&](const char* member) -> std::string {
            aero::UnifiedValue button{}, content{}, kind{}, data{};
            if (!a2Host.ReadScriptMember(a2Root, member, button)) return {};
            const auto* br = std::get_if<aero::ObjectRef>(&button);
            if (!br || !a2Host.InvokeScriptMethod(*br, "get_Content", {}, &content)) return {};
            const auto* icon = std::get_if<aero::ObjectRef>(&content);
            if (!icon || !a2Host.InvokeScriptMethod(*icon, "GetTypeName", {}, &kind) ||
                extractStrValue(kind) != "Path" ||
                !a2Host.InvokeScriptMethod(*icon, "get_Data", {}, &data)) return {};
            return extractStrValue(data);
        };
        const auto stateMachineGlyph = headerGlyph("_a2BtnHeaderSm");
        const auto controllerScriptGlyph = headerGlyph("_a2BtnHeaderScript");
        CHECK_TRUE(!stateMachineGlyph.empty() && !controllerScriptGlyph.empty() &&
                   stateMachineGlyph != controllerScriptGlyph);
        CHECK_TRUE(readVis("_anim2dHierSearchBox") == aero::Visibility::Collapsed);
        CHECK_TRUE(readVis("_a2BtnHeaderSettings") == aero::Visibility::Collapsed); // No settings controls in left panel; Root Node inspects global props in Right Inspector
        CHECK_TRUE(readVis("_anim2dBreadcrumbWrap") == aero::Visibility::Visible);
        CHECK_TRUE(readVis("_motionModeSegWrap") == aero::Visibility::Collapsed);
        CHECK_TRUE(readVis("_anim2dModeSegWrap") == aero::Visibility::Visible);
        CHECK_TRUE(readVis("_btnAnim2dPreviewFlipX") == aero::Visibility::Visible);
        CHECK_TRUE(readVis("_btnAnim2dCompass") == aero::Visibility::Collapsed);
        CHECK_TRUE(readVis("_btnA2TabSpriteFrames") == aero::Visibility::Collapsed);
        CHECK_TRUE(readVis("_btnA2TabAnimPlayer") == aero::Visibility::Collapsed);
        CHECK_TRUE(readVis("_btnA2TabAnimTree") == aero::Visibility::Collapsed);
        CHECK_TRUE(readVis("_animTimelineFramePanel") == aero::Visibility::Visible);
        CHECK_TRUE(readVis("_anim2dTreeBottomStrip") == aero::Visibility::Collapsed);
        CHECK_TRUE(readVis("_animLeftHost") == aero::Visibility::Collapsed);
        CHECK_TRUE(readVis("_animRightHost") == aero::Visibility::Collapsed);
        CHECK_TRUE(readVis("_btnMotionIkPose") == aero::Visibility::Collapsed);
        CHECK_TRUE(readVis("_anim2dDirStepperBar") == aero::Visibility::Collapsed); // 32-dir stepper eliminated for .anim2d

        // Verify FlipX preview toggle round-trip
        CHECK_TRUE(session.ExecuteCommand("anim2d_toggle_preview_flipx"));
        session.StepFrame(0.016f);
        {
            aero::UnifiedValue fv{};
            CHECK_TRUE(a2Host.ReadScriptMember(a2Root, "_anim2dPreviewFlipX", fv));
            const auto* fb = std::get_if<bool>(&fv);
            CHECK_TRUE(fb != nullptr && *fb);
        }
        CHECK_TRUE(session.ExecuteCommand("anim2d_toggle_preview_flipx"));
        session.StepFrame(0.016f);
        {
            aero::UnifiedValue fv{};
            CHECK_TRUE(a2Host.ReadScriptMember(a2Root, "_anim2dPreviewFlipX", fv));
            const auto* fb = std::get_if<bool>(&fv);
            CHECK_TRUE(fb != nullptr && !(*fb));
        }

        // 5 tools visible on MotionLeftToolRail for .anim2d (select, move, rotate, scale, hitbox); .amob-only tools remain hidden.
        int visibleTools = 0;
        aero::UnifiedValue railStackV{};
        CHECK_TRUE(a2Host.ReadScriptMember(a2Root, "_motionRailStack", railStackV));
        const auto* railStackRef = std::get_if<aero::rs_rt::ObjectRef>(&railStackV);
        CHECK_TRUE(railStackRef != nullptr && railStackRef->valid());
        aero::UnifiedValue railStackNhV{};
        aero::NativeHandle railStackNh{};
        CHECK_TRUE(a2Host.ReadScriptMember(*railStackRef, "__nativeHandle", railStackNhV) && railStackNhV.tryGetNativeHandle(railStackNh));
        const auto* railStackNode = a2Host.World().GetNode(a2Host.World().ResolveHandle(railStackNh));
        CHECK_TRUE(railStackNode != nullptr);
        for (const auto childId : railStackNode->children) {
            const auto* childVn = a2Host.World().GetNode(childId);
            if (childVn && childVn->layout.visibility == aero::Visibility::Visible) {
                ++visibleTools;
            }
        }
        CHECK_TRUE(visibleTools == 5);

        // Switch to State Machine (AnimationTree) full-stage mode -> bottom Tree Strip + SM canvas
        EditorCommandPayload toSm{};
        toSm.textPayload = "statemachine";
        CHECK_TRUE(session.ExecuteCommand("motion_set_edit_mode", toSm));
        session.StepFrame(0.016f);
        CHECK_TRUE(readStrMember("_motionStageMode") == "statemachine");
        CHECK_TRUE(readVis("_motionSmStageHost") == aero::Visibility::Visible);
        CHECK_TRUE(readVis("_anim2dBlendSpaceHost") == aero::Visibility::Collapsed);
        CHECK_TRUE(readVis("_motionViewportLayer") == aero::Visibility::Collapsed);
        CHECK_TRUE(readVis("_anim2dTreeBottomStrip") == aero::Visibility::Visible);
        CHECK_TRUE(readVis("_animTimelineFramePanel") == aero::Visibility::Collapsed);
        CHECK_TRUE(readVis("_animLeftHost") == aero::Visibility::Collapsed);

        aero::UnifiedValue paramsRefV{};
        CHECK_TRUE(a2Host.ReadScriptMember(a2Root, "_smStageParamsList", paramsRefV));
        const auto* paramsRef = std::get_if<aero::rs_rt::ObjectRef>(&paramsRefV);
        CHECK_TRUE(paramsRef != nullptr && paramsRef->valid());
        aero::UnifiedValue paramsNhV{};
        aero::NativeHandle paramsNh{};
        CHECK_TRUE(a2Host.ReadScriptMember(*paramsRef, "__nativeHandle", paramsNhV) && paramsNhV.tryGetNativeHandle(paramsNh));
        const auto* paramsNode = a2Host.World().GetNode(a2Host.World().ResolveHandle(paramsNh));
        CHECK_TRUE(paramsNode != nullptr && paramsNode->children.size() == 4u); // MoveX, MoveY, SpeedX, Attack

        // State Machine Live Preview PiP & Trigger Param Add/Undo
        CHECK_TRUE(readVis("_smLivePreviewPip") == aero::Visibility::Visible);
        CHECK_TRUE(readVis("_smMiniViewport") == aero::Visibility::Visible);

        EditorCommandPayload addTrig{};
        addTrig.textPayload = "JumpTrig";
        addTrig.SetExtraInt("kind", 3);
        CHECK_TRUE(session.ExecuteCommand("motion_add_input", addTrig));
        session.StepFrame(0.016f);
        CHECK_TRUE(paramsNode->children.size() == 5u);
        CHECK_TRUE(session.ExecuteCommand("undo"));
        session.StepFrame(0.016f);
        CHECK_TRUE(paramsNode->children.size() == 4u);

        EditorCommandPayload selSmIdle{};
        selSmIdle.graphNodeId = "sm_l0_s0";
        CHECK_TRUE(session.ExecuteCommand("motion_sm_select_state", selSmIdle));
        session.StepFrame(0.016f);
        aero::UnifiedValue smTransCntV{};
        CHECK_TRUE(a2Host.InvokeScriptMethod(a2Root, "AnimSmSelectedTransCount", {}, &smTransCntV));
        const auto* smTransCnt = std::get_if<std::int64_t>(&smTransCntV);
        CHECK_TRUE(smTransCnt != nullptr && *smTransCnt == 1); // Idle -> Locomotion
        CHECK_TRUE(readVis("_smInspectorHost") == aero::Visibility::Visible);
        CHECK_TRUE(readVis("_smInspectorParamsHost") == aero::Visibility::Collapsed); // Params live in bottom Tree Strip
        CHECK_TRUE(readVis("_smStageInspectorBody") == aero::Visibility::Visible);
        CHECK_TRUE(readVis("EntityInspector") == aero::Visibility::Collapsed);
        CHECK_TRUE(readVis("_anim2dInspectorSlicesHost") == aero::Visibility::Collapsed);

        // Drill into Base -> Locomotion BlendSpace2D + inspect Overlay layer
        EditorCommandPayload navBs2d{};
        navBs2d.SetExtraString("kind", "blendspace2d");
        navBs2d.SetExtraInt("layerIndex", 0);
        navBs2d.SetExtraInt("stateIndex", 1);
        CHECK_TRUE(session.ExecuteCommand("anim2d_select_nav_item", navBs2d));
        session.StepFrame(0.016f);
        CHECK_TRUE(readVis("_anim2dBlendSpaceHost") == aero::Visibility::Visible);
        CHECK_TRUE(readVis("_anim2dTreeBottomStrip") == aero::Visibility::Visible);

        EditorCommandPayload navOverlay{};
        navOverlay.SetExtraString("kind", "tree");
        navOverlay.SetExtraInt("layerIndex", 1);
        CHECK_TRUE(session.ExecuteCommand("anim2d_select_nav_item", navOverlay));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.MotionEditor().ActiveLayerIndex() == 1u);
        CHECK_TRUE(session.MotionEditor().GetLayerStates(1u).size() == 2u); // Empty + Slash

        // Switch back to Clip editing -> restores viewport, Frame Strip & bottom Atlas Slices
        EditorCommandPayload navClip{};
        navClip.SetExtraString("kind", "clip");
        navClip.SetExtraInt("clipIndex", 0);
        CHECK_TRUE(session.ExecuteCommand("anim2d_select_nav_item", navClip));
        session.StepFrame(0.016f);
        CHECK_TRUE(readVis("_motionViewportLayer") == aero::Visibility::Visible);
        CHECK_TRUE(readVis("_motionSmStageHost") == aero::Visibility::Collapsed);
        CHECK_TRUE(readVis("_smInspectorHost") == aero::Visibility::Collapsed);
        CHECK_TRUE(readVis("EntityInspector") == aero::Visibility::Visible);
        CHECK_TRUE(readVis("_anim2dInspectorSlicesHost") == aero::Visibility::Visible);
        CHECK_TRUE(readVis("_anim2dBottomTabBar") == aero::Visibility::Visible);
        CHECK_TRUE(readVis("_animTimelineFramePanel") == aero::Visibility::Visible);
        CHECK_TRUE(readVis("_anim2dTreeBottomStrip") == aero::Visibility::Collapsed);

        // Flat Animation Assets + Inspector (Actor/Clip/Frame helpers)
        auto hasInspPrefix = [&](const char* pref) -> bool {
            aero::UnifiedValue rv{};
            if (!a2Host.InvokeScriptMethod(a2Root, "HasInspectorPathPrefix",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{pref}}}}, &rv)) {
                return false;
            }
            const auto* b = std::get_if<bool>(&rv);
            return b && *b;
        };
        auto readIntCall = [&](const char* methodName) -> std::int64_t {
            aero::UnifiedValue rv{};
            if (!a2Host.InvokeScriptMethod(a2Root, methodName, {}, &rv)) return -1;
            const auto* iv = std::get_if<std::int64_t>(&rv);
            return iv ? *iv : -1;
        };

        // Clip mode focuses Inspector on Clip + VisualFrame + EventScripts
        CHECK_TRUE(hasInspPrefix("Anim2D/Clip/"));
        CHECK_TRUE(hasInspPrefix("Anim2D/VisualFrame/"));
        CHECK_TRUE(!hasInspPrefix("Anim2D/Actor/"));
        CHECK_TRUE(!hasInspPrefix("Anim2D/Slot/"));
        CHECK_TRUE(!hasInspPrefix("MotionInput/"));
        CHECK_TRUE(session.MotionEditor().GetClips().size() == 3u);

        // Select Slash clip -> test anim2d_append_slice_frame + anim2d_move_frame + Undo
        EditorCommandPayload selCyberSlash{};
        selCyberSlash.SetExtraInt("clipIndex", 2);
        CHECK_TRUE(session.ExecuteCommand("motion_select_clip", selCyberSlash));
        session.StepFrame(0.016f);
        const auto baseFrames = session.MotionEditor().GetSpriteFrames();
        CHECK_TRUE(baseFrames.size() >= 2u);
        CHECK_TRUE(readIntCall("Anim2dFrameCardCount") == static_cast<std::int64_t>(baseFrames.size()));

        EditorCommandPayload appendSlice{};
        appendSlice.textPayload = "run_test_extra";
        CHECK_TRUE(session.ExecuteCommand("anim2d_append_slice_frame", appendSlice));
        const auto afterAppend = session.MotionEditor().GetSpriteFrames();
        CHECK_TRUE(afterAppend.size() == baseFrames.size() + 1u);
        CHECK_TRUE(afterAppend.back().sliceName == "run_test_extra");

        EditorCommandPayload moveFr{};
        moveFr.SetExtraInt("fromIndex", static_cast<std::int64_t>(afterAppend.size() - 1u));
        moveFr.SetExtraInt("toIndex", 0);
        CHECK_TRUE(session.ExecuteCommand("anim2d_move_frame", moveFr));
        CHECK_TRUE(session.MotionEditor().GetSpriteFrames().front().sliceName == "run_test_extra");

        // Undo reorder and append cleanly
        CHECK_TRUE(session.ExecuteCommand("undo"));
        CHECK_TRUE(session.MotionEditor().GetSpriteFrames().back().sliceName == "run_test_extra");
        CHECK_TRUE(session.ExecuteCommand("undo"));
        CHECK_TRUE(session.MotionEditor().GetSpriteFrames().size() == baseFrames.size());

        // Phase 2 verification: .rs method introspection + unified +Track menu + span resize + semantic Inspector
        CHECK_TRUE(readVis("_btnA2AddTrack") == aero::Visibility::Visible);
        CHECK_TRUE(readIntCall("Anim2dScriptMethodCount") >= 1); // Discovered methods from CyberKnight.rs

        const std::size_t slashMountsBefore = session.MotionEditor().GetAnim2DAsset()->clips[2].mounts.size();
        EditorCommandPayload addHitbox{};
        addHitbox.SetExtraString("name", "SlashTip");
        addHitbox.SetExtraInt("kind", 0);
        addHitbox.SetExtraDouble("start", 0.04);
        addHitbox.SetExtraDouble("end", 0.14);
        CHECK_TRUE(session.ExecuteCommand("anim2d_add_clip_hitbox", addHitbox));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[2].mounts.size() == slashMountsBefore + 1u);
        CHECK_TRUE(hasInspPrefix("Anim2D/Mount/"));

        EditorCommandPayload resizeSpan{};
        resizeSpan.SetExtraInt("colliderIndex", static_cast<std::int64_t>(slashMountsBefore));
        resizeSpan.SetExtraDouble("start", 0.08);
        resizeSpan.SetExtraDouble("end", 0.16);
        CHECK_TRUE(session.ExecuteCommand("anim2d_set_collider_span", resizeSpan));
        const auto& resizedMount = session.MotionEditor().GetAnim2DAsset()->clips[2].mounts[slashMountsBefore];
        CHECK_TRUE(std::fabs(resizedMount.startTimeSec - 0.08f) < 1e-3f);
        CHECK_TRUE(std::fabs(resizedMount.endTimeSec - 0.16f) < 1e-3f);
        CHECK_TRUE(session.ExecuteCommand("undo")); // undo span resize
        CHECK_TRUE(session.ExecuteCommand("undo")); // undo add mount
        CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[2].mounts.size() == slashMountsBefore);

        // Phase 3 verification: Drag-drop .anim2d -> Sub-Anim Visual Track / Event Spawn + .wav -> Audio Track
        {
            const std::size_t vtBefore = session.MotionEditor().GetAnim2DAsset()->clips[2].visualTracks.size();
            const std::size_t evBefore = session.MotionEditor().GetAnim2DAsset()->clips[2].events.size();
            const std::size_t auBefore = session.MotionEditor().GetAnim2DAsset()->clips[2].audios.size();

            EditorCommandPayload dropSub{};
            dropSub.assetPath = "anims/CyberKnight.anim2d";
            dropSub.SetExtraString("zone", "timeline");
            dropSub.SetExtraDouble("timeSec", 0.02);
            CHECK_TRUE(session.ExecuteCommand("anim2d_drop_asset", dropSub));
            session.StepFrame(0.016f);
            CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[2].visualTracks.size() == vtBefore + 1u);
            CHECK_TRUE(!session.MotionEditor().GetAnim2DAsset()->clips[2].visualTracks.back().frames.empty() &&
                       session.MotionEditor().GetAnim2DAsset()->clips[2].visualTracks.back().frames.front().texturePath == "anims/CyberKnight.anim2d");
            CHECK_TRUE(hasInspPrefix("Anim2D/VisualTrack/"));

            EditorCommandPayload dropSpawn{};
            dropSpawn.assetPath = "anims/CyberKnight.anim2d";
            dropSpawn.SetExtraString("zone", "events");
            dropSpawn.SetExtraDouble("timeSec", 0.04);
            CHECK_TRUE(session.ExecuteCommand("anim2d_drop_asset", dropSpawn));
            session.StepFrame(0.016f);
            CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[2].events.size() == evBefore + 1u);
            CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[2].events.back().spawnAsset == "anims/CyberKnight.anim2d");

            EditorCommandPayload dropSfx{};
            dropSfx.assetPath = "audio/Slash.wav";
            dropSfx.SetExtraString("zone", "timeline");
            dropSfx.SetExtraDouble("timeSec", 0.04);
            CHECK_TRUE(session.ExecuteCommand("anim2d_drop_asset", dropSfx));
            CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[2].audios.size() == auBefore + 1u);
            CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[2].audios.back().audioPath == "audio/Slash.wav");

            // Undo all 3 drops cleanly
            CHECK_TRUE(session.ExecuteCommand("undo"));
            CHECK_TRUE(session.ExecuteCommand("undo"));
            CHECK_TRUE(session.ExecuteCommand("undo"));
            CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[2].visualTracks.size() == vtBefore);
            CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[2].events.size() == evBefore);
            CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[2].audios.size() == auBefore);
        }

        // Select Actor2D Root Node -> Right Inspector shows global Actor2D, BodyBox & Slot properties
        EditorCommandPayload navActor{};
        navActor.SetExtraString("kind", "actor");
        CHECK_TRUE(session.ExecuteCommand("anim2d_select_nav_item", navActor));
        session.StepFrame(0.016f);
        CHECK_TRUE(hasInspPrefix("Anim2D/Actor/"));
        CHECK_TRUE(hasInspPrefix("Anim2D/Actor/ControllerScript"));
        CHECK_TRUE(hasInspPrefix("Anim2D/Slot/"));
        CHECK_TRUE(!hasInspPrefix("Anim2D/Clip/"));
        CHECK_TRUE(!hasInspPrefix("Anim2D/VisualFrame/"));

        CHECK_TRUE(session.ExecuteCommand("anim2d_select_nav_item", navClip));
        session.StepFrame(0.016f);

        // Timeline zoom-out then zoom-in must keep start time 0.0 pinned (never hidden when no horizontal scroll content)
        {
            auto readFloatMember = [&](const char* member) -> float {
                aero::UnifiedValue v{};
                if (!a2Host.ReadScriptMember(a2Root, member, v)) return -1.0f;
                float fv = -1.0f;
                if (v.tryGetFloat(fv)) return fv;
                return -1.0f;
            };
            // Zoom out several steps, attempt pan while zoomed out, then zoom back in
            for (int zi = 0; zi < 6; ++zi) {
                CHECK_TRUE(a2Host.InvokeScriptMethod(a2Root, "ApplyAnimTimelineWheelDelta",
                    {aero::UnifiedValue{aero::FloatValue{-1.0f}}, aero::UnifiedValue{aero::FloatValue{0.0f}},
                     aero::UnifiedValue{false}, aero::UnifiedValue{false}}));
            }
            CHECK_TRUE(std::fabs(readFloatMember("_animViewStart")) < 1e-4f);
            CHECK_TRUE(a2Host.InvokeScriptMethod(a2Root, "ApplyAnimTimelineWheelDelta",
                {aero::UnifiedValue{aero::FloatValue{-1.0f}}, aero::UnifiedValue{aero::FloatValue{0.0f}},
                 aero::UnifiedValue{false}, aero::UnifiedValue{true}}));
            CHECK_TRUE(std::fabs(readFloatMember("_animViewStart")) < 1e-4f);
            for (int zi = 0; zi < 10; ++zi) {
                CHECK_TRUE(a2Host.InvokeScriptMethod(a2Root, "ApplyAnimTimelineWheelDelta",
                    {aero::UnifiedValue{aero::FloatValue{1.0f}}, aero::UnifiedValue{aero::FloatValue{0.0f}},
                     aero::UnifiedValue{false}, aero::UnifiedValue{false}}));
                CHECK_TRUE(std::fabs(readFloatMember("_animViewStart")) < 1e-4f);
            }
            // Zoom controls + cursor-anchored wheel (ruler pan + track header vertical scroll)
            CHECK_TRUE(a2Host.InvokeScriptMethod(a2Root, "ResetAnimTimelineZoom"));
            const float fullSpan = readFloatMember("_animViewEnd") - readFloatMember("_animViewStart");
            CHECK_TRUE(fullSpan > 0.05f);
            CHECK_TRUE(a2Host.InvokeScriptMethod(a2Root, "ZoomAnimTimelineByFactor",
                {aero::UnifiedValue{aero::FloatValue{0.5f}}}));
            const float zoomedSpan = readFloatMember("_animViewEnd") - readFloatMember("_animViewStart");
            CHECK_TRUE(zoomedSpan > 0.02f && zoomedSpan < fullSpan * 0.75f);
            // Wheel on ruler area (lx=260, ly=10) horizontally pans _animViewStart when zoomed in
            CHECK_TRUE(a2Host.InvokeScriptMethod(a2Root, "ApplyAnimTimelineWheelDeltaAt",
                {aero::UnifiedValue{aero::FloatValue{-1.0f}}, aero::UnifiedValue{aero::FloatValue{0.0f}},
                 aero::UnifiedValue{false}, aero::UnifiedValue{false},
                 aero::UnifiedValue{aero::FloatValue{260.0f}}, aero::UnifiedValue{aero::FloatValue{10.0f}}}));
            CHECK_TRUE(readFloatMember("_animViewStart") > 0.0f);
            // Wheel on track header area (lx=40, ly=60) scrolls tracks vertically (clamped safely to >= 0)
            CHECK_TRUE(a2Host.InvokeScriptMethod(a2Root, "ApplyAnimTimelineWheelDeltaAt",
                {aero::UnifiedValue{aero::FloatValue{-1.0f}}, aero::UnifiedValue{aero::FloatValue{0.0f}},
                 aero::UnifiedValue{false}, aero::UnifiedValue{false},
                 aero::UnifiedValue{aero::FloatValue{40.0f}}, aero::UnifiedValue{aero::FloatValue{60.0f}}}));
            CHECK_TRUE(readFloatMember("_a2TrackScrollY") >= 0.0f);
            CHECK_TRUE(a2Host.InvokeScriptMethod(a2Root, "ResetAnimTimelineZoom"));
            const float resetSpan = readFloatMember("_animViewEnd") - readFloatMember("_animViewStart");
            CHECK_TRUE(std::fabs(resetSpan - fullSpan) < 1e-3f && std::fabs(readFloatMember("_animViewStart")) < 1e-4f);
            // Also verify Sequencer timeline zoom keeps _seqViewStart == 0.0 when zooming out/in
            CHECK_TRUE(a2Host.InvokeScriptMethod(a2Root, "HostSetSequencerState",
                {aero::UnifiedValue{aero::FloatValue{1.0f}}, aero::UnifiedValue{aero::FloatValue{2.0f}},
                 aero::UnifiedValue{false}, aero::UnifiedValue{aero::StringValue{std::string_view{""}}}}));
            CHECK_TRUE(a2Host.InvokeScriptMethod(a2Root, "HostSetSequencerZoom",
                {aero::UnifiedValue{aero::FloatValue{0.5f}}}));
            CHECK_TRUE(std::fabs(readFloatMember("_seqViewStart")) < 1e-4f);
            CHECK_TRUE(a2Host.InvokeScriptMethod(a2Root, "HostSetSequencerZoom",
                {aero::UnifiedValue{aero::FloatValue{2.0f}}}));
            CHECK_TRUE(std::fabs(readFloatMember("_seqViewStart")) < 1e-4f);
            for (int zi = 0; zi < 4; ++zi) {
                CHECK_TRUE(a2Host.InvokeScriptMethod(a2Root, "ApplySequencerWheelDelta",
                    {aero::UnifiedValue{aero::FloatValue{-1.0f}}, aero::UnifiedValue{aero::FloatValue{0.0f}},
                     aero::UnifiedValue{false}, aero::UnifiedValue{false}}));
            }
            for (int zi = 0; zi < 6; ++zi) {
                CHECK_TRUE(a2Host.InvokeScriptMethod(a2Root, "ApplySequencerWheelDelta",
                    {aero::UnifiedValue{aero::FloatValue{1.0f}}, aero::UnifiedValue{aero::FloatValue{0.0f}},
                     aero::UnifiedValue{false}, aero::UnifiedValue{false}}));
                CHECK_TRUE(std::fabs(readFloatMember("_seqViewStart")) < 1e-4f);
            }
        }

        // The texture controls are lazy. Open the fixture's actual atlas through
        // the normal Inspector path while retaining the edited Motion document.
        const std::string motionDoc(session.ActiveDocumentRelPath());
        const auto motionMode = session.ActiveEditorContextMode();
        CHECK_TRUE(motionDoc == "anims/CyberKnight.anim2d");
        EditorCommandPayload inspectAtlas{};
        inspectAtlas.assetPath = "textures/CyberAtlas.png";
        CHECK_TRUE(session.ExecuteCommand("inspect_asset", inspectAtlas));
        session.StepFrame(0.016f);
        aero::UnifiedValue kindV{}, pathV{};
        CHECK_TRUE(a2Host.InvokeScriptMethod(a2Root, "HostGetInspectedAssetKind", {}, &kindV));
        CHECK_TRUE(a2Host.InvokeScriptMethod(a2Root, "HostGetInspectedAssetPath", {}, &pathV));
        CHECK_TRUE(extractStrValue(kindV) == "Texture" && extractStrValue(pathV) == inspectAtlas.assetPath);

        // Slicer "To .anim2d" localized button label check (via LocText + visual child TextBlock)
        aero::UnifiedValue locBtnRes{};
        CHECK_TRUE(a2Host.InvokeScriptMethod(a2Root, "LocText", {aero::UnifiedValue{aero::StringValue{std::string_view{"BtnTexToMotion"}}}, aero::UnifiedValue{aero::StringValue{std::string_view{""}}}}, &locBtnRes));
        CHECK_TRUE(extractStrValue(locBtnRes) == "To .anim2d");

        aero::UnifiedValue btnTexV{};
        CHECK_TRUE(a2Host.ReadScriptMember(a2Root, "_btnTexToMotion", btnTexV));
        const auto* btnTexRef = std::get_if<aero::rs_rt::ObjectRef>(&btnTexV);
        CHECK_TRUE(btnTexRef != nullptr && btnTexRef->valid());
        aero::UnifiedValue btnTexNhV{};
        aero::NativeHandle btnTexNh{};
        CHECK_TRUE(a2Host.ReadScriptMember(*btnTexRef, "__nativeHandle", btnTexNhV) && btnTexNhV.tryGetNativeHandle(btnTexNh));
        const auto* btnTexNode = a2Host.World().GetNode(a2Host.World().ResolveHandle(btnTexNh));
        CHECK_TRUE(btnTexNode != nullptr && btnTexNode->layout.visibility == aero::Visibility::Visible &&
            !btnTexNode->children.empty());

        aero::UnifiedValue labelRowV{}, labelTextBlockV{}, renderedLabelV{};
        CHECK_TRUE(a2Host.InvokeScriptMethod(*btnTexRef, "get_Content", {}, &labelRowV));
        const auto* labelRow = std::get_if<aero::ObjectRef>(&labelRowV);
        CHECK_TRUE(labelRow && labelRow->valid() && a2Host.InvokeScriptMethod(
            *labelRow, "ChildAt", {aero::UnifiedValue{std::int64_t{1}}}, &labelTextBlockV));
        const auto* label = std::get_if<aero::ObjectRef>(&labelTextBlockV);
        CHECK_TRUE(label && label->valid() && a2Host.InvokeScriptMethod(*label, "get_Text", {}, &renderedLabelV));
        CHECK_TRUE(extractStrValue(renderedLabelV) == "To .anim2d");

        CHECK_TRUE(session.ExecuteCommand("show_entity_inspector"));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.ActiveDocumentRelPath() == motionDoc && session.ActiveEditorContextMode() == motionMode);
    }

    // 3. Self-contained v3 Multi-Direction (17-Way-FlipX) + 4-Group Track Operations + Window Track E2E
    {
        const std::uint32_t slashCi = 2u;
        EditorCommandPayload navSlash{};
        navSlash.SetExtraString("kind", "clip");
        navSlash.SetExtraInt("clipIndex", static_cast<std::int64_t>(slashCi));
        CHECK_TRUE(session.ExecuteCommand("anim2d_select_nav_item", navSlash));
        session.StepFrame(0.016f);

        // Switch direction mode to 17-Way-FlipX -> Dir stepper & compass become visible; mirror semicircle sets mirror banner
        EditorCommandPayload setDirMode{};
        setDirMode.propPath = "Anim2D/Clip/" + std::to_string(slashCi) + "/DirMode";
        setDirMode.valueKind = "enum";
        setDirMode.textPayload = "Way17FlipX";
        CHECK_TRUE(session.ExecuteCommand("commit_prop", setDirMode));
        EditorCommandPayload setDir24{};
        setDir24.SetExtraInt("dir", 24);
        CHECK_TRUE(session.ExecuteCommand("motion_set_dir32", setDir24));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.MotionEditor().Anim2DDirectionIndex() == 24);

        // Add Visual Track, Copy/Paste Track, Duplicate/Rename/Move Mount, Add Audio & Combat Window, and Undo cleanly
        const std::size_t vtOrig = session.MotionEditor().GetAnim2DAsset()->clips[slashCi].visualTracks.size();
        CHECK_TRUE(session.ExecuteCommand("anim2d_add_visual_track", {}));
        CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[slashCi].visualTracks.size() == vtOrig + 1u);

        EditorCommandPayload cpTr{};
        cpTr.SetExtraString("kind", "visual");
        cpTr.SetExtraInt("index", static_cast<std::int64_t>(vtOrig));
        CHECK_TRUE(session.ExecuteCommand("anim2d_copy_track", cpTr));
        CHECK_TRUE(session.ExecuteCommand("anim2d_paste_track", {}));
        CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[slashCi].visualTracks.size() == vtOrig + 2u);
        CHECK_TRUE(session.ExecuteCommand("undo"));
        CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[slashCi].visualTracks.size() == vtOrig + 1u);

        // Mount rename & reorder
        EditorCommandPayload addM2{};
        addM2.SetExtraInt("kind", 3); // AnchorPoint
        addM2.textPayload = "tip_anchor";
        CHECK_TRUE(session.ExecuteCommand("anim2d_add_mount", addM2));
        const std::size_t mtCnt = session.MotionEditor().GetAnim2DAsset()->clips[slashCi].mounts.size();
        CHECK_TRUE(mtCnt >= 2u);
        const std::string origM0 = session.MotionEditor().GetAnim2DAsset()->clips[slashCi].mounts[0].name;
        const std::string origM1 = session.MotionEditor().GetAnim2DAsset()->clips[slashCi].mounts[1].name;
        EditorCommandPayload mvMt{};
        mvMt.SetExtraString("kind", "mount");
        mvMt.SetExtraInt("index", 1);
        mvMt.SetExtraInt("delta", -1);
        CHECK_TRUE(session.ExecuteCommand("anim2d_move_track", mvMt));
        CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[slashCi].mounts[0].name == origM1);
        CHECK_TRUE(session.ExecuteCommand("undo"));
        CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[slashCi].mounts[0].name == origM0);

        // Combat Window track add + span edit + remove
        const std::size_t winBefore = session.MotionEditor().GetAnim2DAsset()->clips[slashCi].windows.size();
        EditorCommandPayload addWin{};
        addWin.SetExtraInt("kind", 0); // Cancel
        addWin.textPayload = "Cancel";
        addWin.SetExtraDouble("start", 0.10);
        addWin.SetExtraDouble("end", 0.28);
        CHECK_TRUE(session.ExecuteCommand("anim2d_add_window", addWin));
        CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[slashCi].windows.size() == winBefore + 1u);
        EditorCommandPayload spanWin{};
        spanWin.SetExtraInt("kind", 1);
        spanWin.SetExtraInt("actionIndex", static_cast<std::int64_t>(winBefore));
        spanWin.SetExtraDouble("start", 0.12);
        spanWin.SetExtraDouble("end", 0.34);
        CHECK_TRUE(session.ExecuteCommand("anim2d_set_script_span", spanWin));
        CHECK_TRUE(std::fabs(session.MotionEditor().GetAnim2DAsset()->clips[slashCi].windows[winBefore].endTimeSec - 0.34f) < 1e-3f);
        EditorCommandPayload rmWin{};
        rmWin.SetExtraString("kind", "window");
        rmWin.SetExtraInt("index", static_cast<std::int64_t>(winBefore));
        CHECK_TRUE(session.ExecuteCommand("anim2d_remove_track", rmWin));
        CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[slashCi].windows.size() == winBefore);
    }

    // 7. Phase 4: Unified CyberKnightHero (Sprite2D + Animator2D on same entity),
    //    Socket2D auto-discovery on KnightSlashArcFX, Godot multi-node tree, and Atlas Slicer.
    {
        CHECK_TRUE(session.OpenProject(workspace.path, &openErr));
        EditorCommandPayload openNeon{};
        openNeon.assetPath = "scenes/ActorBinding.ascene";
        CHECK_TRUE(session.ExecuteCommand("open_asset", openNeon));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.ActiveEditorContextMode() == EditorContextMode::Scene);

        std::uint64_t heroId = 0u;
        std::uint64_t rigId = 0u;
        std::uint64_t slashFxId = 0u;
        for (const auto& nr : session.SchemaDoc().Nodes()) {
            if (nr.meta.name == "CyberKnightHero") heroId = nr.meta.nodeId;
            else if (nr.meta.name == "KnightBladeRig") rigId = nr.meta.nodeId;
            else if (nr.meta.name == "KnightSlashArcFX") slashFxId = nr.meta.nodeId;
        }
        CHECK_TRUE(heroId != 0u);
        CHECK_TRUE(rigId == 0u); // Puppet child eliminated
        CHECK_TRUE(slashFxId != 0u);

        CHECK_TRUE(!session.SchemaDoc().GetPropertyValue(heroId, "Sprite2D", "TexturePath").empty());
        CHECK_TRUE(session.SchemaDoc().GetPropertyValue(heroId, "Animator2D", "ControllerPath") == "anims/CyberKnight.anim2d");
        CHECK_TRUE(session.SchemaDoc().GetPropertyValue(slashFxId, "Socket2D", "SocketName") == "slash_fx");

        auto& sHost = session.AppHost();
        const aero::ObjectRef sRoot = sHost.RootScriptObject();
        auto extractStr = [&](const aero::UnifiedValue& v) -> std::string {
            if (const auto* sv = std::get_if<aero::StringValue>(&v)) return sv->str();
            if (const auto* sp = std::get_if<std::string>(&v)) return *sp;
            if (const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&v);
                ref && ref->valid() && ref->kind == aero::rs_rt::ObjectKind::String) {
                if (const auto rsv = sHost.Domains().stringViewAcrossDomains(*ref)) return std::string(*rsv);
            }
            return {};
        };

        session.SelectEntity(heroId);
        session.StepFrame(0.016f);
        aero::UnifiedValue kindStateV{};
        CHECK_TRUE(sHost.InvokeScriptMethod(sRoot, "LookupCachedKindForPath", {aero::UnifiedValue{aero::StringValue{std::string_view{"Animator2D/InitialState"}}}}, &kindStateV));
        CHECK_TRUE(extractStr(kindStateV) == "enum");

        EditorCommandPayload setInitSt{};
        setInitSt.propPath = "Animator2D/InitialState";
        setInitSt.valueKind = "enum";
        setInitSt.textPayload = "Slash";
        CHECK_TRUE(session.ExecuteCommand("commit_prop", setInitSt));
        CHECK_TRUE(session.SchemaDoc().GetPropertyValue(heroId, "Animator2D", "InitialState") == "Slash");

        session.SelectEntity(slashFxId);
        session.StepFrame(0.016f);
        aero::UnifiedValue kindSockV{};
        CHECK_TRUE(sHost.InvokeScriptMethod(sRoot, "LookupCachedKindForPath", {aero::UnifiedValue{aero::StringValue{std::string_view{"Socket2D/SocketName"}}}}, &kindSockV));
        CHECK_TRUE(extractStr(kindSockV) == "enum");

        // Verify dropping an explicitly bound legacy .anim2d still loads its controller.
        const std::size_t nodeCountBeforeDrop = session.SchemaDoc().NodeCount();
        EditorCommandPayload dndBeg{};
        dndBeg.assetPath = "anims/CyberKnight.anim2d";
        dndBeg.SetExtraString("kind", "Asset");
        dndBeg.SetExtraString("assetKind", "Motion");
        CHECK_TRUE(session.ExecuteCommand("dnd_begin", dndBeg));
        EditorCommandPayload dndUpd{};
        dndUpd.SetExtraBool("hasPointer", true);
        dndUpd.pointerX = 0.5f;
        dndUpd.pointerY = 0.5f;
        dndUpd.SetExtraString("targetKind", "Viewport");
        dndUpd.SetExtraString("targetPane", "document_stage");
        CHECK_TRUE(session.ExecuteCommand("dnd_update", dndUpd));
        EditorCommandPayload dndDrop{};
        dndDrop.SetExtraBool("hasPointer", true);
        dndDrop.pointerX = 0.5f;
        dndDrop.pointerY = 0.5f;
        dndDrop.SetExtraString("targetKind", "Viewport");
        dndDrop.SetExtraString("targetPane", "document_stage");
        CHECK_TRUE(session.ExecuteCommand("dnd_commit", dndDrop));
        CHECK_TRUE(session.SchemaDoc().NodeCount() == nodeCountBeforeDrop + 1u);
        const auto& droppedNode = session.SchemaDoc().Nodes().back();
        CHECK_TRUE(session.SchemaDoc().GetPropertyValue(droppedNode.meta.nodeId, "Animator2D", "ControllerPath") == "anims/CyberKnight.anim2d");
        CHECK_TRUE(session.SchemaDoc().GetPropertyValue(droppedNode.meta.nodeId, "Sprite2D", "SliceName") == "KnightHero");
        CHECK_TRUE(std::find(droppedNode.meta.attachedCardIds.begin(), droppedNode.meta.attachedCardIds.end(), "CharacterBody2D") != droppedNode.meta.attachedCardIds.end());
        CHECK_TRUE(std::find(droppedNode.meta.attachedCardIds.begin(), droppedNode.meta.attachedCardIds.end(), "Collision2D") != droppedNode.meta.attachedCardIds.end());
        CHECK_TRUE(std::find(droppedNode.meta.attachedCardIds.begin(), droppedNode.meta.attachedCardIds.end(), "CyberKnight::CyberKnight") != droppedNode.meta.attachedCardIds.end());
        CHECK_TRUE(session.ExecuteCommand("undo"));

        session.SelectEntity(heroId);
        session.StepFrame(0.016f);
        CHECK_TRUE(session.ExecuteCommand("drill_down", {}));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.ActiveEditorContextMode() == EditorContextMode::Motion);
        CHECK_TRUE(session.MotionEditor().IsAnim2d());

        // Verify new animation assets use the built-in playback without a script.
        std::filesystem::path createdCompanionAnim;
        CHECK_TRUE(session.CreateNewAnim2dAsset("anims", "CompanionHero", 100.0f, 12.0f, true, &createdCompanionAnim));
        CHECK_TRUE(!std::filesystem::exists(workspace.path / "anims" / "CompanionHero.rs"));
        const auto* compA2 = session.MotionEditor().GetAnim2DAsset();
        CHECK_TRUE(compA2 != nullptr && compA2->controllerScript.empty());
        CHECK_TRUE(compA2->SerializeToText().find("@aero-anim2d version=5") != std::string::npos && !compA2->slots.empty() && !compA2->clips.empty());
    }
    return 0;
}

int TestAnim2DPhase4ScenePreviewAndProgressiveDrop() {
    using namespace aero_studio;
    const std::filesystem::path srcProj = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/actor_binding";
    ScopedTempDir workspace("aerostudio_anim2d_phase4_");
    std::error_code copyEc;
    std::filesystem::copy(srcProj, workspace.path, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, copyEc);
    CHECK_TRUE(!copyEc);
    {
        aero_engine::anim2d::Anim2DControllerAsset passive{};
        CHECK_TRUE(aero_engine::anim2d::Anim2DControllerAsset::LoadFromFile(
            workspace.path / "anims/CyberKnight.anim2d", passive, nullptr));
        passive.hasBodyBox = false;
        CHECK_TRUE(passive.SaveToFile(workspace.path / "anims/PassiveResource.anim2d", nullptr));
    }

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 900u;
    StudioWorkbenchSession session(cfg);
    CHECK_TRUE(session.InitializeUI(nullptr));
    std::string err;
    CHECK_TRUE(session.OpenProject(workspace.path, &err));
    EditorCommandPayload openScene{};
    openScene.assetPath = "scenes/ActorBinding.ascene";
    CHECK_TRUE(session.ExecuteCommand("open_asset", openScene));
    session.StepFrame(0.016f);

    // 1. Verify CyberKnight.anim2d is clean v3 with slots, mounts, and windows
    {
        aero_engine::anim2d::Anim2DControllerAsset ckAsset{};
        CHECK_TRUE(aero_engine::anim2d::Anim2DControllerAsset::LoadFromFile(workspace.path / "anims/CyberKnight.anim2d", ckAsset, &err));
        CHECK_TRUE(ckAsset.SerializeToText().find("@aero-anim2d version=5") != std::string::npos);
        CHECK_TRUE(!ckAsset.slots.empty());
        CHECK_TRUE(ckAsset.clips.size() >= 3u);
    }

    // 2. Drop L3 Actor Blueprint (CyberKnight.anim2d) -> single clean entity with Sprite2D frame0 + CharacterBody2D + Collision2D + .rs
    const std::size_t beforeCount = session.SchemaDoc().NodeCount();
    EditorCommandPayload dndBeg{};
    dndBeg.assetPath = "anims/CyberKnight.anim2d";
    dndBeg.SetExtraString("kind", "Asset");
    dndBeg.SetExtraString("assetKind", "Motion");
    CHECK_TRUE(session.ExecuteCommand("dnd_begin", dndBeg));
    EditorCommandPayload dndUpd{};
    dndUpd.SetExtraBool("hasPointer", true);
    dndUpd.pointerX = 0.5f;
    dndUpd.pointerY = 0.5f;
    dndUpd.SetExtraString("targetKind", "Viewport");
    dndUpd.SetExtraString("targetPane", "document_stage");
    CHECK_TRUE(session.ExecuteCommand("dnd_update", dndUpd));
    EditorCommandPayload dndDrop = dndUpd;
    CHECK_TRUE(session.ExecuteCommand("dnd_commit", dndDrop));
    CHECK_TRUE(session.SchemaDoc().NodeCount() == beforeCount + 1u);

    const auto droppedId = session.SchemaDoc().Nodes().back().meta.nodeId;
    const auto droppedCards = session.SchemaDoc().Nodes().back().meta.attachedCardIds;
    CHECK_TRUE(session.SchemaDoc().GetPropertyValue(droppedId, "Animator2D", "ControllerPath") == "anims/CyberKnight.anim2d");
    CHECK_TRUE(session.SchemaDoc().GetPropertyValue(droppedId, "Sprite2D", "TexturePath") == "textures/CyberAtlas.png");
    CHECK_TRUE(session.SchemaDoc().GetPropertyValue(droppedId, "Sprite2D", "SliceName") == "KnightHero");
    CHECK_TRUE(std::find(droppedCards.begin(), droppedCards.end(), "CharacterBody2D") != droppedCards.end());
    CHECK_TRUE(std::find(droppedCards.begin(), droppedCards.end(), "Collision2D") != droppedCards.end());
    CHECK_TRUE(std::find(droppedCards.begin(), droppedCards.end(), "CyberKnight::CyberKnight") != droppedCards.end());

    // 3. In-place Scene Viewport PreviewClip & PreviewTime -> updates Sprite2D slice directly in scene
    session.SelectEntity(droppedId);
    session.StepFrame(0.016f);
    auto& host = session.AppHost();
    const aero::ObjectRef root = host.RootScriptObject();
    CHECK_TRUE(root.valid());
    aero::UnifiedValue pvKindV{};
    CHECK_TRUE(host.InvokeScriptMethod(root, "LookupCachedKindForPath",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"Animator2D/PreviewClip"}}}}, &pvKindV));
    std::string pvKindStr;
    if (const auto* sv = std::get_if<aero::StringValue>(&pvKindV)) {
        pvKindStr = sv->str();
    } else if (const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&pvKindV);
               ref && ref->valid() && ref->kind == aero::rs_rt::ObjectKind::String) {
        if (const auto rsv = host.Domains().stringViewAcrossDomains(*ref)) pvKindStr = std::string(*rsv);
    }
    CHECK_TRUE(pvKindStr == "enum");

    EditorCommandPayload setClip{};
    setClip.entityId = droppedId;
    setClip.propPath = "Animator2D/PreviewClip";
    setClip.valueKind = "enum";
    setClip.textPayload = "Slash";
    CHECK_TRUE(session.ExecuteCommand("commit_prop", setClip));

    EditorCommandPayload setTime{};
    setTime.entityId = droppedId;
    setTime.propPath = "Animator2D/PreviewTime";
    setTime.valueKind = "float";
    setTime.floatVal = 0.10f;
    CHECK_TRUE(session.ExecuteCommand("commit_prop", setTime));
    CHECK_TRUE(session.SchemaDoc().GetPropertyValue(droppedId, "Sprite2D", "SliceName") == "KnightSlashFX");

    // A passive placed resource is also WYSIWYG and script-bound, without a character or collision body.
    dndBeg.assetPath = "anims/PassiveResource.anim2d";
    CHECK_TRUE(session.ExecuteCommand("dnd_begin", dndBeg));
    CHECK_TRUE(session.ExecuteCommand("dnd_update", dndUpd));
    CHECK_TRUE(session.ExecuteCommand("dnd_commit", dndDrop));
    CHECK_TRUE(session.SchemaDoc().NodeCount() == beforeCount + 2u);
    const auto& passive = session.SchemaDoc().Nodes().back();
    CHECK_TRUE(session.SchemaDoc().GetPropertyValue(passive.meta.nodeId, "Animator2D", "ControllerPath") ==
        "anims/PassiveResource.anim2d");
    CHECK_TRUE(session.SchemaDoc().GetPropertyValue(passive.meta.nodeId, "Sprite2D", "SliceName") == "KnightHero");
    CHECK_TRUE(passive.scriptCardEnabled.count("CyberKnight::CyberKnight") == 1u);
    CHECK_TRUE(std::find(passive.cardOrder.begin(), passive.cardOrder.end(), "CharacterBody2D") == passive.cardOrder.end());
    CHECK_TRUE(std::find(passive.cardOrder.begin(), passive.cardOrder.end(), "Collision2D") == passive.cardOrder.end());

    std::cout << "[PASS] TestAnim2DPhase4ScenePreviewAndProgressiveDrop passed.\n";
    return 0;
}

int TestAnim2DKeyframesMarkersAndTrackManagement() {
    using namespace aero_studio;
    const std::filesystem::path cyberSrc = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/actor_binding";
    const std::filesystem::path tempRoot =
        std::filesystem::temp_directory_path() / ("aerostudio_anim2d_kf_test_" + std::to_string(CurrentProcessIdForTests()));
    std::error_code ec;
    std::filesystem::remove_all(tempRoot, ec);
    std::filesystem::create_directories(tempRoot, ec);
    struct TempDirCleanup {
        std::filesystem::path p;
        ~TempDirCleanup() {
            std::error_code e;
            std::filesystem::remove_all(p, e);
        }
    } cleanup{tempRoot};
    std::filesystem::copy(cyberSrc, tempRoot,
        std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
    CHECK_TRUE(!ec);

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 900u;
    StudioWorkbenchSession session(cfg);
    CHECK_TRUE(session.InitializeUI(nullptr));
    std::string openErr;
    CHECK_TRUE(session.OpenProject(tempRoot, &openErr));

    // 1. Open blank anim2d document -> default Sprite ("Body") track created
    const std::filesystem::path blankAnim = tempRoot / "anims/FreshTrackTest.anim2d";
    CHECK_TRUE(session.MotionEditor().CreateBlankAnim2dDocument(blankAnim.string()));
    CHECK_TRUE(session.MotionEditor().IsLoaded() && session.MotionEditor().IsAnim2d());
    {
        const auto* a2 = session.MotionEditor().GetAnim2DAsset();
        CHECK_TRUE(a2 != nullptr && a2->clips.size() == 1u);
        CHECK_TRUE(a2->clips[0].visualTracks.size() == 1u);
        CHECK_TRUE(a2->clips[0].visualTracks[0].name == "Body");
    }

    // Add a new clip -> also gets default "Body" Sprite visual track, and renames/deletes cleanly
    std::uint32_t newClipIdx = 0u;
    CHECK_TRUE(session.MotionEditor().AddClip("AttackSwing", 1.0f, 1u, &newClipIdx));
    CHECK_TRUE(newClipIdx == 1u);
    CHECK_TRUE(session.MotionEditor().SelectClip(newClipIdx));
    {
        const auto* a2 = session.MotionEditor().GetAnim2DAsset();
        CHECK_TRUE(a2 != nullptr && a2->clips.size() == 2u);
        CHECK_TRUE(a2->clips[newClipIdx].visualTracks.size() == 1u);
        CHECK_TRUE(a2->clips[newClipIdx].visualTracks[0].name == "Body");
    }

    // Load CyberKnight via command so full UI shell bindings sync
    EditorCommandPayload openCyber{};
    openCyber.assetPath = "anims/CyberKnight.anim2d";
    CHECK_TRUE(session.ExecuteCommand("open_asset", openCyber));
    session.StepFrame(0.016f);
    CHECK_TRUE(session.MotionEditor().IsLoaded() && session.MotionEditor().IsAnim2d());

    // Add a brand new clip through UI command and verify default visual track
    EditorCommandPayload addClipCmd{};
    addClipCmd.textPayload = "UIAddedClip";
    CHECK_TRUE(session.ExecuteCommand("motion_add_clip", addClipCmd));
    const std::uint32_t activeCi = session.MotionEditor().ActiveClipIndex();
    {
        const auto* a2 = session.MotionEditor().GetAnim2DAsset();
        CHECK_TRUE(a2 && activeCi < a2->clips.size());
        CHECK_TRUE(a2->clips[activeCi].visualTracks.size() == 1u);
        CHECK_TRUE(a2->clips[activeCi].visualTracks[0].name == "Body");
    }

    // Rename default Sprite track "Body" -> "MainSprite" and toggle visible/locked
    EditorCommandPayload renBody{};
    renBody.SetExtraString("kind", "body");
    renBody.textPayload = "MainSprite";
    CHECK_TRUE(session.ExecuteCommand("anim2d_rename_track", renBody));
    CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[activeCi].visualTracks[0].name == "MainSprite");

    EditorCommandPayload hideBody{};
    hideBody.SetExtraString("kind", "body");
    hideBody.SetExtraBool("visible", false);
    CHECK_TRUE(session.ExecuteCommand("anim2d_set_track_visible", hideBody));
    CHECK_TRUE(!session.MotionEditor().GetAnim2DAsset()->clips[activeCi].visualTracks[0].visible);

    // Delete the default Sprite track completely -> allowed (0 visualTracks), then Undo restores it!
    EditorCommandPayload delBody{};
    delBody.SetExtraString("kind", "body");
    CHECK_TRUE(session.ExecuteCommand("anim2d_remove_track", delBody));
    CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[activeCi].visualTracks.empty());
    CHECK_TRUE(session.ExecuteCommand("undo", {}));
    CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[activeCi].visualTracks.size() == 1u);

    // Ensure MainSprite is visible again before pose eval
    EditorCommandPayload showBody{};
    showBody.SetExtraString("kind", "body");
    showBody.SetExtraBool("visible", true);
    CHECK_TRUE(session.ExecuteCommand("anim2d_set_track_visible", showBody));

    // 2. Per-Track Keyframes on Body / Visual Track: Linear -> Step
    EditorCommandPayload addKf0{};
    addKf0.SetExtraString("kind", "body");
    addKf0.SetExtraDouble("timeSec", 0.0);
    addKf0.SetExtraDouble("x", 0.0);
    addKf0.SetExtraDouble("y", 0.0);
    addKf0.SetExtraDouble("rot", 0.0);
    addKf0.SetExtraInt("interp", 0); // Linear
    CHECK_TRUE(session.ExecuteCommand("anim2d_add_track_keyframe", addKf0));

    EditorCommandPayload addKf1{};
    addKf1.SetExtraString("kind", "body");
    addKf1.SetExtraDouble("timeSec", 0.5);
    addKf1.SetExtraDouble("x", 2.0);
    addKf1.SetExtraDouble("y", 4.0);
    addKf1.SetExtraDouble("rot", 90.0);
    addKf1.SetExtraInt("interp", 0);
    CHECK_TRUE(session.ExecuteCommand("anim2d_add_track_keyframe", addKf1));

    {
        const auto* a2 = session.MotionEditor().GetAnim2DAsset();
        const auto& c = a2->clips[activeCi];
        const auto evMid = aero_engine::anim2d::EvaluateTrackKeyframes(c.visualTracks[0].keyframes, 0.25f, aero_engine::anim2d::Anim2DTrackKeyframe{});
        CHECK_TRUE(std::fabs(evMid.x - 1.0f) < 1e-3f);
        CHECK_TRUE(std::fabs(evMid.y - 2.0f) < 1e-3f);
        CHECK_TRUE(std::fabs(evMid.rotationDeg - 45.0f) < 1e-2f);
    }

    // Switch kf 0 to Step (mutation): midpoint holds kf 0 value!
    EditorCommandPayload patchStep{};
    patchStep.SetExtraString("kind", "body");
    patchStep.SetExtraInt("index", 0);
    patchStep.SetExtraInt("kfIndex", 0);
    patchStep.SetExtraInt("interp", 1); // Step
    CHECK_TRUE(session.ExecuteCommand("anim2d_patch_track_keyframe", patchStep));
    {
        const auto* a2 = session.MotionEditor().GetAnim2DAsset();
        const auto& c = a2->clips[activeCi];
        const auto evMid = aero_engine::anim2d::EvaluateTrackKeyframes(c.visualTracks[0].keyframes, 0.25f, aero_engine::anim2d::Anim2DTrackKeyframe{});
        CHECK_TRUE(std::fabs(evMid.x) < 1e-4f);
        CHECK_TRUE(std::fabs(evMid.rotationDeg) < 1e-4f);
        const auto evEnd = aero_engine::anim2d::EvaluateTrackKeyframes(c.visualTracks[0].keyframes, 0.5f, aero_engine::anim2d::Anim2DTrackKeyframe{});
        CHECK_TRUE(std::fabs(evEnd.x - 2.0f) < 1e-3f);
        CHECK_TRUE(std::fabs(evEnd.rotationDeg - 90.0f) < 1e-2f);
    }

    // 3. Collision / Hitbox & Audio Strength/Volume Keyframes + Inspector commit_prop
    EditorCommandPayload addHit{};
    addHit.SetExtraInt("kind", 0); // Hitbox
    addHit.SetExtraDouble("start", 0.0);
    addHit.SetExtraDouble("end", 1.0);
    CHECK_TRUE(session.ExecuteCommand("anim2d_add_mount", addHit));

    EditorCommandPayload addHitKf0{};
    addHitKf0.SetExtraString("kind", "mount");
    addHitKf0.SetExtraInt("index", 0);
    addHitKf0.SetExtraDouble("timeSec", 0.0);
    addHitKf0.SetExtraDouble("x", 0.5);
    addHitKf0.SetExtraDouble("y", 0.0);
    addHitKf0.SetExtraDouble("rot", 0.0);
    CHECK_TRUE(session.ExecuteCommand("anim2d_add_track_keyframe", addHitKf0));

    EditorCommandPayload addHitKf1{};
    addHitKf1.SetExtraString("kind", "mount");
    addHitKf1.SetExtraInt("index", 0);
    addHitKf1.SetExtraDouble("timeSec", 0.4);
    addHitKf1.SetExtraDouble("x", 1.5);
    addHitKf1.SetExtraDouble("y", 1.0);
    addHitKf1.SetExtraDouble("rot", 45.0);
    CHECK_TRUE(session.ExecuteCommand("anim2d_add_track_keyframe", addHitKf1));

    // Edit Keyframe rotation via Inspector TrackKf/Rotation
    EditorCommandPayload selMountKf{};
    selMountKf.SetExtraString("kind", "mount");
    selMountKf.SetExtraInt("index", 0);
    selMountKf.SetExtraInt("kfIndex", 1);
    CHECK_TRUE(session.ExecuteCommand("anim2d_select_track_keyframe", selMountKf));

    EditorCommandPayload inspRot{};
    inspRot.propPath = "Anim2D/TrackKf/" + std::to_string(activeCi) + "/mount/0/1/Rotation";
    inspRot.valueKind = "float";
    inspRot.floatVal = 60.0f;
    CHECK_TRUE(session.ExecuteCommand("commit_prop", inspRot));
    CHECK_TRUE(std::fabs(session.MotionEditor().GetAnim2DAsset()->clips[activeCi].mounts[0].keyframes[1].rotationDeg - 60.0f) < 1e-2f);

    // Add Audio track & keyframes for Volume curve
    EditorCommandPayload addAudio{};
    addAudio.SetExtraInt("kind", 0); // PlaySound
    addAudio.textPayload = "SwingSfx";
    addAudio.SetExtraString("target", "audio/swing.wav");
    addAudio.SetExtraDouble("timeSec", 0.0);
    addAudio.SetExtraDouble("argY", 0.8);
    CHECK_TRUE(session.ExecuteCommand("anim2d_add_script_action", addAudio));

    EditorCommandPayload addAudKf0{};
    addAudKf0.SetExtraString("kind", "audio");
    addAudKf0.SetExtraInt("index", 0);
    addAudKf0.SetExtraDouble("timeSec", 0.0);
    addAudKf0.SetExtraDouble("volume", 0.25);
    CHECK_TRUE(session.ExecuteCommand("anim2d_add_track_keyframe", addAudKf0));

    EditorCommandPayload addAudKf1{};
    addAudKf1.SetExtraString("kind", "audio");
    addAudKf1.SetExtraInt("index", 0);
    addAudKf1.SetExtraDouble("timeSec", 0.8);
    addAudKf1.SetExtraDouble("volume", 1.25);
    CHECK_TRUE(session.ExecuteCommand("anim2d_add_track_keyframe", addAudKf1));

    {
        const auto* a2 = session.MotionEditor().GetAnim2DAsset();
        aero_engine::anim2d::Anim2DEvaluatedPose pose{};
        CHECK_TRUE(aero_engine::anim2d::Anim2DRuntime::EvaluateClipPose(*a2, activeCi, 0.4f, 0, "", pose));
        CHECK_TRUE(pose.activeAudios.size() == 1u);
        CHECK_TRUE(std::fabs(pose.activeAudios[0].volume - 0.75f) < 0.05f);
    }

    // 4. Combat Window track (Cancel) evaluation at mid-window vs outside window
    EditorCommandPayload addWin{};
    addWin.SetExtraInt("kind", 0); // Cancel
    addWin.textPayload = "CancelWin";
    addWin.SetExtraDouble("start", 0.2);
    addWin.SetExtraDouble("end", 0.6);
    CHECK_TRUE(session.ExecuteCommand("anim2d_add_window", addWin));
    CHECK_TRUE(session.MotionEditor().GetAnim2DAsset()->clips[activeCi].windows.size() == 1u);
    {
        const auto* a2 = session.MotionEditor().GetAnim2DAsset();
        aero_engine::anim2d::Anim2DEvaluatedPose poseIn{}, poseOut{};
        CHECK_TRUE(aero_engine::anim2d::Anim2DRuntime::EvaluateClipPose(*a2, activeCi, 0.4f, 0, "", poseIn));
        CHECK_TRUE(poseIn.activeWindows.size() == 1u && poseIn.activeWindows[0].name == "CancelWin");
        CHECK_TRUE(aero_engine::anim2d::Anim2DRuntime::EvaluateClipPose(*a2, activeCi, 0.7f, 0, "", poseOut));
        CHECK_TRUE(poseOut.activeWindows.empty());
    }

    // 5. UI host verification: click Sec pill -> toggles _animShowFrames to false cleanly
    session.StepFrame(0.016f);
    auto& host = session.AppHost();
    const aero::ObjectRef root = host.RootScriptObject();
    CHECK_TRUE(root.valid());
    aero::UnifiedValue showFramesV{};
    CHECK_TRUE(host.ReadScriptMember(root, "_animShowFrames", showFramesV));
    bool showFramesB = false;
    CHECK_TRUE(showFramesV.tryGetBool(showFramesB) && showFramesB);
    {
        aero::UnifiedValue btnSecV{};
        CHECK_TRUE(host.ReadScriptMember(root, "_btnAnimUnitSec", btnSecV));
        const auto* btnSecRef = std::get_if<aero::rs_rt::ObjectRef>(&btnSecV);
        CHECK_TRUE(btnSecRef && btnSecRef->valid());
        aero::UnifiedValue nhV{};
        aero::NativeHandle nh{};
        CHECK_TRUE(host.ReadScriptMember(*btnSecRef, "__nativeHandle", nhV) && nhV.tryGetNativeHandle(nh));
        const auto nid = host.World().ResolveHandle(nh);
        CHECK_TRUE(nid.IsValid());
        const float bx = host.World().GetLayoutRectScalar(nid, aero::VisualLayoutRectQuery::ViewportX)
                       + host.World().GetLayoutRectScalar(nid, aero::VisualLayoutRectQuery::ViewportWidth) * 0.5f;
        const float by = host.World().GetLayoutRectScalar(nid, aero::VisualLayoutRectQuery::ViewportY)
                       + host.World().GetLayoutRectScalar(nid, aero::VisualLayoutRectQuery::ViewportHeight) * 0.5f;
        host.InjectClick(bx, by, aero::PointerButton::Left);
        session.StepFrame(0.016f);
    }
    CHECK_TRUE(host.ReadScriptMember(root, "_animShowFrames", showFramesV));
    CHECK_TRUE(showFramesV.tryGetBool(showFramesB) && !showFramesB);

    std::cout << "[PASS] TestAnim2DKeyframesMarkersAndTrackManagement passed.\n";
    return 0;
}

} // namespace

int TestInspectorIncremental(const std::filesystem::path& bywaysSource) {
    using namespace aero_studio;
    using Clock = std::chrono::steady_clock;
    const bool byways = !bywaysSource.empty();
    const ScopedTempDir project("incremental_inspector");
    const std::filesystem::path studioRoot(AEROSTUDIO_ROOT_DIR);
    const auto source = byways ? bywaysSource : studioRoot / "tests/fixtures/tilemap_session";
    std::error_code ec;
    std::filesystem::copy(source, project.path, std::filesystem::copy_options::recursive |
        std::filesystem::copy_options::overwrite_existing, ec);
    CHECK_TRUE(!ec);
    const auto copyFixture = [&](const std::filesystem::path& src, std::string_view file) {
        ec.clear();
        return std::filesystem::copy_file(src, project.path / file,
            std::filesystem::copy_options::overwrite_existing, ec) && !ec;
    };
    if (!byways) {
        const auto cyber = studioRoot / "tests/fixtures/actor_binding";
        const auto mesh = studioRoot / "tests/fixtures/asset_preview/meshes";
        CHECK_TRUE(copyFixture(cyber / "textures/CyberAtlas.png", "InspectorFixture.png"));
        CHECK_TRUE(copyFixture(cyber / "audio/Jump.wav", "InspectorFixture.wav"));
        CHECK_TRUE(copyFixture(studioRoot / "tests/fixtures/inspector_session/materials/HeroMetal.amat", "InspectorFixture.amat"));
        CHECK_TRUE(copyFixture(mesh / "Box.gltf", "Box.gltf") && copyFixture(mesh / "Box.bin", "Box.bin"));
    }
    WorkbenchConfig cfg{};
    cfg.studioRootDir = studioRoot;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.preferSoftwareRasterizer = true;
    cfg.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(cfg);
    const auto openAt = Clock::now();
    CHECK_TRUE(session.InitializeUI() && session.OpenProject(project.path));
    session.StepFrame(0.016f);
    const double firstFrameMs = std::chrono::duration<double, std::milli>(Clock::now() - openAt).count();
    auto& host = session.AppHost();
    const auto root = host.RootScriptObject();
    const auto asObject = [](const aero::UnifiedValue& v) {
        const auto* r = std::get_if<aero::ObjectRef>(&v);
        return r ? *r : aero::ObjectRef{};
    };
    const auto readObject = [&](const char* member) {
        aero::UnifiedValue value{};
        return host.ReadScriptMember(root, member, value) ? asObject(value) : aero::ObjectRef{};
    };
    const auto grid = readObject("EntityInspector");
    CHECK_TRUE(grid.valid());
    const auto count = [&](const char* method) {
        aero::UnifiedValue value{};
        std::int64_t n = -1;
        if (host.InvokeScriptMethod(grid, method, {}, &value)) (void)value.tryGetInt64(n);
        return n;
    };
    const auto row = [&](std::string_view path) {
        aero::UnifiedValue value{};
        (void)host.InvokeScriptMethod(grid, "GetRowEditor", {aero::UnifiedValue{aero::StringValue{path}}}, &value);
        return asObject(value);
    };
    const auto rowFloat = [&](const aero::ObjectRef& editor, const char* getter) {
        aero::UnifiedValue value{};
        float result = std::numeric_limits<float>::quiet_NaN();
        if (host.InvokeScriptMethod(editor, getter, {}, &value)) (void)value.tryGetFloat(result);
        return result;
    };
    const auto summarize = [](std::string_view name, std::vector<double> ms, std::int64_t structures, std::int64_t updates) {
        std::sort(ms.begin(), ms.end());
        std::cout << std::fixed << std::setprecision(2) << "[Inspector] " << name
                  << " n=" << ms.size() << " p50_ms=" << ms[(ms.size() - 1u) / 2u]
                  << " p95_ms=" << ms[(95u * ms.size() + 99u) / 100u - 1u]
                  << " structural_reconciles=" << structures << " row_updates=" << updates << '\n';
    };
    CHECK_TRUE(session.SchemaDoc().NodeExists(1u) && session.SchemaDoc().NodeExists(2u));
    if (byways) {
        const auto* cam = session.SchemaDoc().FindTreeNode(1u);
        CHECK_TRUE(cam && cam->name == "MainCam2D");
    }
    CHECK_TRUE(!readObject("_matInspPanel").valid() && !readObject("_texInspPanel").valid() &&
        !readObject("_audioInspPanel").valid() && !readObject("_gltfInspPanel").valid());
    session.SelectEntity(1u);
    constexpr std::string_view kPosition = "Transform/Position";
    const auto originalEditor = row(kPosition);
    CHECK_TRUE(originalEditor.valid());
    const float origX = rowFloat(originalEditor, "get_X");
    const float origY = rowFloat(originalEditor, "get_Y");
    const float origZ = rowFloat(originalEditor, "get_Z");
    CHECK_TRUE(std::isfinite(origX) && std::isfinite(origY) && std::isfinite(origZ));
    const auto base = count("GetStructureReconcileCount");
    const auto stable = count("GetStableSnapshotCount");
    const auto baseRows = count("GetRowUpdateCount");
    CHECK_TRUE(base > 0 && stable >= 0 && baseRows > 0);

    std::vector<double> warm, edits, shapes;
    for (int i = 0; i < 6; ++i) {
        const auto start = Clock::now();
        session.SelectEntity(1u);
        warm.push_back(std::chrono::duration<double, std::milli>(Clock::now() - start).count());
    }
    CHECK_TRUE(count("GetStructureReconcileCount") == base && count("GetStableSnapshotCount") >= stable + 6 &&
        count("GetRowUpdateCount") == baseRows && row(kPosition) == originalEditor);
    summarize("same_selection", warm, 0, 0);

    for (int i = 0; i < 6; ++i) {
        EditorCommandPayload edit{};
        edit.propPath = kPosition;
        edit.valueKind = "vec3";
        edit.floatVal = origX + ((i % 2 == 0) ? 0.5f : 0.0f);
        edit.extras["valY"] = std::to_string(origY);
        edit.extras["valZ"] = std::to_string(origZ);
        const auto start = Clock::now();
        CHECK_TRUE(session.ExecuteCommand("commit_prop", edit));
        edits.push_back(std::chrono::duration<double, std::milli>(Clock::now() - start).count());
        CHECK_TRUE(row(kPosition) == originalEditor && std::fabs(rowFloat(originalEditor, "get_X") - edit.floatVal) < 0.001f);
    }
    const auto editedRows = count("GetRowUpdateCount");
    CHECK_TRUE(count("GetStructureReconcileCount") == base && editedRows >= baseRows + 6 && editedRows <= baseRows + 18);
    summarize("value_changes", edits, 0, editedRows - baseRows);

    for (int i = 0; i < 6; ++i) {
        const auto start = Clock::now();
        session.SelectEntity((i % 2 == 0) ? 2u : 1u);
        shapes.push_back(std::chrono::duration<double, std::milli>(Clock::now() - start).count());
    }
    const auto shaped = count("GetStructureReconcileCount");
    CHECK_TRUE(shaped >= base + 6 && row(kPosition).valid());
    summarize("different_cards", shapes, shaped - base, count("GetRowUpdateCount") - editedRows);

    const auto inspect = [&](std::string_view path) {
        EditorCommandPayload asset{};
        asset.assetPath = path;
        return session.ExecuteCommand("inspect_asset", asset);
    };
    const auto texture = byways ? "textures/terrain/Byways_Minimap_HD.png" : "InspectorFixture.png";
    CHECK_TRUE(inspect(texture));
    const auto texturePanel = readObject("_texInspPanel");
    CHECK_TRUE(texturePanel.valid() && !readObject("_matInspPanel").valid() &&
        !readObject("_audioInspPanel").valid() && !readObject("_gltfInspPanel").valid());
    CHECK_TRUE(session.ExecuteCommand("show_entity_inspector"));
    CHECK_TRUE(inspect(texture) && readObject("_texInspPanel") == texturePanel);
    if (!byways) {
        CHECK_TRUE(inspect("InspectorFixture.wav") && readObject("_audioInspPanel").valid());
        CHECK_TRUE(!readObject("_matInspPanel").valid() && !readObject("_gltfInspPanel").valid());
        CHECK_TRUE(inspect("InspectorFixture.amat") && readObject("_matInspPanel").valid() && !readObject("_gltfInspPanel").valid());
        CHECK_TRUE(inspect("Box.gltf") && readObject("_gltfInspPanel").valid());
    }
    std::cout << "[Inspector] fixture=" << (byways ? "Byways" : "tilemap_session")
              << " first_frame_ms=" << firstFrameMs << " lazy_texture_retained=1\n";
    return 0;
}

int TestScriptInspectorVisibility() {
    using namespace aero_studio;
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    const ScopedTempDir project("script_inspector_visibility");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/tilemap_session",
        project.path, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
    CHECK_TRUE(!ec);
    {
        std::ofstream script(project.path / "scripts/InspectorVisibility.rs", std::ios::binary | std::ios::trunc);
        CHECK_TRUE(script.good());
        script << R"RS(module Fixture;
public class InspectorVisibilityBase {
    public int InheritedTuning = 13;
    protected int ProtectedState = 8;
}
public class InspectorVisibility : InspectorVisibilityBase {
    public int Capacity = 19;
    public string Label = "public default";
    public bool InitiallyActive = true;
    public double Precision = 0.123456789;
    private int InternalCounter = 6;
    [Export] private int SerializedButPrivate = 12;
    [HideInInspector] public int DeliberatelyHidden = 33;
    public readonly int ConstantAtRun = 17;
    private int[] InternalArray;
    internal int PackageInternal = 9;
    public int EditableProperty { get; set; } = 7;
    public int ObservedProperty { get { return 11; } }
    private int PrivateProperty { get; set; } = 2;
    public int OutlinePublic(
        int value
    )
    {
        // A declaration in a comment must not become a sibling class.
        // class OutlineFake {}
        string braces = "}";
        return value;
    }
    private int OutlinePrivate() { return 3; }
    int OutlineImplicit() { return 5; }
}
)RS";
    }

    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error));
    CHECK_TRUE(session.OpenProject(project.path, &error));
    const auto* schema = session.SchemaRegistry().FindSchema("Fixture::InspectorVisibility");
    CHECK_TRUE(schema != nullptr);
    const auto find = [&](std::string_view name) -> const bridge::PropertyFieldSchema* {
        const auto it = std::find_if(schema->fields.begin(), schema->fields.end(),
            [&](const auto& field) { return field.path == name; });
        return it != schema->fields.end() ? &*it : nullptr;
    };
    CHECK_TRUE(find("Capacity") && find("Capacity")->defaultValue == "19");
    CHECK_TRUE(find("Label") && find("Label")->defaultValue == "public default");
    CHECK_TRUE(find("InitiallyActive") && find("InitiallyActive")->defaultValue == "true");
    CHECK_TRUE(find("Precision") && find("Precision")->defaultValue == "0.123456789");
    CHECK_TRUE(find("InheritedTuning") && find("InheritedTuning")->defaultValue == "13");
    CHECK_TRUE(!find("ProtectedState") && !find("InternalCounter") && !find("InternalArray"));
    CHECK_TRUE(!find("PackageInternal") && !find("PrivateProperty"));
    CHECK_TRUE(!find("SerializedButPrivate") && !find("DeliberatelyHidden"));
    CHECK_TRUE(find("ConstantAtRun") && find("ConstantAtRun")->kind == bridge::FieldKind::ReadOnlyText);
    CHECK_TRUE(find("EditableProperty") && find("EditableProperty")->kind == bridge::FieldKind::Int);
    CHECK_TRUE(find("EditableProperty")->defaultValue == "7");
    CHECK_TRUE(find("ObservedProperty") && find("ObservedProperty")->kind == bridge::FieldKind::ReadOnlyText);
    auto& doc = session.SchemaDoc();
    const auto node = doc.Nodes().front().meta.nodeId;
    const std::string cardId = "Fixture::InspectorVisibility";
    CHECK_TRUE(doc.AddScriptCard(node, cardId));
    CHECK_TRUE(doc.SetPropertyDirectWithoutUndo(node, cardId, "Capacity", "int(150)"));
    CHECK_TRUE(doc.SetPropertyDirectWithoutUndo(node, cardId, "InitiallyActive", "bool(false)"));
    CHECK_TRUE(doc.SetPropertyDirectWithoutUndo(node, cardId, "Label", "\"asset label\""));
    const auto authored = doc.SerializeToText();
    std::vector<bridge::PropertyCardSchema> live;
    CHECK_TRUE(doc.GetNodePropertySchema(node, live));
    const auto c = std::find_if(live.begin(), live.end(), [&](const auto& card) { return card.cardId == cardId; });
    CHECK_TRUE(c != live.end());
    for (const auto& [path, expected] : std::vector<std::pair<std::string, std::string>>{
            {"Capacity", "150"}, {"InitiallyActive", "false"}, {"Label", "asset label"}}) {
        const auto f = std::find_if(c->fields.begin(), c->fields.end(), [&](const auto& field) { return field.path == path; });
        CHECK_TRUE(f != c->fields.end() && f->currentValue == expected);
    }
    CHECK_TRUE(doc.SerializeToText() == authored && authored.find("script.prop.Capacity=int(150)") != std::string::npos);

    // The bound class is the second class in the file; use compiler source data,
    // not the first declaration or an assumed match on the file stem.
    session.SelectEntity(node);
    const auto verifyButton = [&] {
        aero::UnifiedValue result{};
        bool present = false;
        const std::string id = "inspector_script_source:inspector_card_action:" + cardId;
        return session.AppHost().InvokeScriptMethod(session.AppHost().RootScriptObject(),
            "HasCustomHostContent", {aero::UnifiedValue{aero::StringValue{std::string_view{id}}}}, &result) &&
            result.tryGetBool(present) && present;
    };
    CHECK_TRUE(verifyButton());
    EditorCommandPayload edit{};
    edit.componentName = cardId;
    edit.textPayload = "EditScript";
    const auto activeSceneTab = session.ActiveDocumentRelPath();
    const auto beforeJump = doc.SerializeToText();
    EditorCommandPayload hierarchyJump{};
    hierarchyJump.entityId = node;
    CHECK_TRUE(session.ExecuteCommand("open_outliner_entity_script", hierarchyJump));
    CHECK_TRUE(doc.SerializeToText() == beforeJump);
    CHECK_TRUE(session.ActiveScriptPath().filename() == "InspectorVisibility.rs");
    EditorCommandPayload returnToScene{};
    returnToScene.assetPath = activeSceneTab;
    CHECK_TRUE(session.ExecuteCommand("select_document_tab", returnToScene));
    CHECK_TRUE(session.ExecuteCommand("inspector_card_action", edit));
    CHECK_TRUE(session.ActiveEditorContextMode() == EditorContextMode::Script);
    CHECK_TRUE(session.ActiveScriptPath().filename() == "InspectorVisibility.rs");

    EditorCommandPayload scene{};
    scene.assetPath = "scenes/Level1.ascene";
    CHECK_TRUE(session.ExecuteCommand("open_asset", scene));
    CHECK_TRUE(session.ExecuteCommand("open_scene_settings"));
    // Regress blank Inspector actions using the real mounted buttons: both
    // a vector glyph and a nonempty text label must survive localization.
    auto& uiHost = session.AppHost();
    const auto uiRoot = uiHost.RootScriptObject();
    const auto getText = [&](const aero::UnifiedValue& v) -> std::string {
        if (const auto* s = std::get_if<aero::StringValue>(&v)) return s->str();
        if (const auto* s = std::get_if<std::string>(&v)) return *s;
        if (const auto* ref = std::get_if<aero::ObjectRef>(&v); ref && ref->valid() &&
            ref->kind == aero::rs_rt::ObjectKind::String) {
            if (const auto s = uiHost.Domains().stringViewAcrossDomains(*ref)) return std::string(*s);
        }
        return {};
    };
    const auto hasIconLabel = [&](std::string_view member) {
        aero::UnifiedValue value{};
        if (!uiHost.ReadScriptMember(uiRoot, member, value)) return false;
        const auto* button = std::get_if<aero::ObjectRef>(&value);
        if (!button || !button->valid()) return false;
        std::vector<aero::ObjectRef> queue{*button};
        bool glyph = false, label = false;
        for (std::size_t i = 0u; i < queue.size(); ++i) {
            const auto item = queue[i];
            aero::UnifiedValue type{};
            if (uiHost.InvokeScriptMethod(item, "GetTypeName", {}, &type)) {
                const auto kind = getText(type);
                aero::UnifiedValue result{};
                if (kind == "Path" && uiHost.InvokeScriptMethod(item, "get_Data", {}, &result))
                    glyph = !getText(result).empty();
                if (kind == "TextBlock" && uiHost.InvokeScriptMethod(item, "get_Text", {}, &result))
                    label = !getText(result).empty();
            }
            std::int64_t count = 0;
            aero::UnifiedValue n{};
            if (uiHost.InvokeScriptMethod(item, "ChildCount", {}, &n) && n.tryGetInt64(count)) {
                for (std::int64_t j = 0; j < count; ++j) {
                    aero::UnifiedValue child{};
                    if (uiHost.InvokeScriptMethod(item, "ChildAt", {aero::UnifiedValue{j}}, &child)) {
                        if (const auto* obj = std::get_if<aero::ObjectRef>(&child); obj && obj->valid())
                            queue.push_back(*obj);
                    }
                }
            }
        }
        return glyph && label;
    };
    CHECK_TRUE(hasIconLabel("_btnAddComponent"));
    CHECK_TRUE(hasIconLabel("_btnNewSceneScript"));
    CHECK_TRUE(hasIconLabel("_btnAssetInspBack"));
    CHECK_TRUE(session.SetLanguage("zh"));
    CHECK_TRUE(hasIconLabel("_btnAddComponent") && hasIconLabel("_btnNewSceneScript") &&
        hasIconLabel("_btnAssetInspBack"));
    EditorCommandPayload attach{};
    attach.componentName = cardId;
    CHECK_TRUE(session.ExecuteCommand("attach_script", attach));
    CHECK_TRUE(verifyButton());
    CHECK_TRUE(session.ExecuteCommand("inspector_card_action", edit));
    CHECK_TRUE(session.ActiveEditorContextMode() == EditorContextMode::Script);
    CHECK_TRUE(session.ActiveScriptPath().filename() == "InspectorVisibility.rs");
    // Inspect the mounted outline rows rather than the parser's backing data.
    // No member widget should exist on initial open or before its group expands.
    CHECK_TRUE(session.SetLanguage("en"));
    const auto children = [&](aero::ObjectRef item) {
        std::vector<aero::ObjectRef> out;
        std::int64_t count = 0;
        aero::UnifiedValue n{};
        if (uiHost.InvokeScriptMethod(item, "ChildCount", {}, &n) && n.tryGetInt64(count)) {
            for (std::int64_t i = 0; i < count; ++i) {
                aero::UnifiedValue child{};
                if (uiHost.InvokeScriptMethod(item, "ChildAt", {aero::UnifiedValue{i}}, &child)) {
                    if (const auto* obj = std::get_if<aero::ObjectRef>(&child); obj && obj->valid()) out.push_back(*obj);
                }
            }
        }
        return out;
    };
    bool foundVisibleLineNumber = false;
    const auto rows = [&] {
        std::unordered_map<std::string, std::vector<std::string>> map;
        aero::UnifiedValue list{};
        if (!uiHost.ReadScriptMember(uiRoot, "_hierarchyScriptList", list)) return map;
        const auto* panel = std::get_if<aero::ObjectRef>(&list);
        if (!panel || !panel->valid()) return map;
        for (const auto row : children(*panel)) {
            std::vector<aero::ObjectRef> queue{row};
            std::string label;
            std::vector<std::string> glyphs;
            for (std::size_t i = 0; i < queue.size(); ++i) {
                auto item = queue[i];
                aero::UnifiedValue value{};
                if (uiHost.InvokeScriptMethod(item, "get_Text", {}, &value)) {
                    auto text = getText(value);
                    if (!text.empty() && text[0] == ':') foundVisibleLineNumber = true;
                    else if (!text.empty()) label = std::move(text);
                }
                if (uiHost.InvokeScriptMethod(item, "get_Data", {}, &value)) {
                    auto geometry = getText(value);
                    if (!geometry.empty()) glyphs.push_back(std::move(geometry));
                }
                const auto next = children(item);
                queue.insert(queue.end(), next.begin(), next.end());
            }
            if (!label.empty()) map.emplace(std::move(label), std::move(glyphs));
        }
        return map;
    };
    const auto toggle = [&](std::string_view key) {
        return uiHost.InvokeScriptMethod(uiRoot, "ToggleScriptOutlineBranch",
            {aero::UnifiedValue{aero::StringValue{key}}});
    };
    CHECK_TRUE(rows().size() == 3 && rows().count("InspectorVisibilityBase") && rows().count("InspectorVisibility"));
    CHECK_TRUE(toggle("class:InspectorVisibility:0"));
    CHECK_TRUE(rows().size() == 5 && rows().count("Methods (3)") &&
        rows().count("Fields & Properties (13)") && !rows().count("OutlinePublic(int)"));
    CHECK_TRUE(toggle("class:InspectorVisibility:0/1"));
    const auto methods = rows();
    CHECK_TRUE(methods.count("OutlinePublic(int)") && methods.count("OutlinePrivate()") &&
        methods.count("OutlineImplicit()") && !methods.count("OutlineFake"));
    const auto& openIcon = methods.at("OutlinePublic(int)");
    const auto& privateIcon = methods.at("OutlinePrivate()");
    CHECK_TRUE(!openIcon.empty() && openIcon == privateIcon && privateIcon == methods.at("OutlineImplicit()"));
    CHECK_TRUE(toggle("class:InspectorVisibility:0/0"));
    const auto members = rows();
    CHECK_TRUE(members.count("EditableProperty") && members.count("PrivateProperty") && !members.count("InheritedTuning"));
    CHECK_TRUE(!members.at("EditableProperty").empty() &&
        members.at("EditableProperty") == members.at("PrivateProperty") &&
        members.at("EditableProperty") != openIcon && members.at("Capacity") != openIcon);
    CHECK_TRUE(!foundVisibleLineNumber);
    CHECK_TRUE(toggle("class:InspectorVisibilityBase:0"));
    CHECK_TRUE(toggle("class:InspectorVisibilityBase:0/0"));
    CHECK_TRUE(rows().count("InheritedTuning") && rows().count("OutlinePublic(int)"));
    CHECK_TRUE(toggle("class:InspectorVisibility:0"));
    CHECK_TRUE(rows().count("InheritedTuning") && !rows().count("OutlinePublic(int)") && !rows().count("PrivateProperty"));
    return 0;
}

int TestDesignerDocumentCommands() {
    using namespace aero_studio;
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    const ScopedTempDir project("designer_document_commands");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/tilemap_session",
        project.path, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
    CHECK_TRUE(!ec);
    const auto read = [](const std::filesystem::path& path) {
        std::ifstream input(path, std::ios::binary);
        return std::string{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    };

    // Simulate an existing default scene from a previous launch.
    const auto oldPath = project.path / "scenes/NewScene1.ascene";
    std::filesystem::copy_file(project.path / "scenes/Level1.ascene", oldPath, ec);
    CHECK_TRUE(!ec);
    const auto oldBytes = read(oldPath);
    CHECK_TRUE(!oldBytes.empty());
    StudioWorkbenchSession session(cfg);
    std::string error;
    if (!session.InitializeUI(&error)) {
        std::cerr << error << '\n';
        return 1;
    }
    CHECK_TRUE(session.OpenProject(project.path, &error));
    const auto root = session.AppHost().RootScriptObject();
    auto& host = session.AppHost();
    const auto str = [](std::string_view text) { return aero::UnifiedValue{aero::StringValue{text}}; };
    CHECK_TRUE(session.SchemaDoc().SceneRootId() == 0u);
    const auto legacyBefore = session.SchemaDoc().SerializeToText();
    CHECK_TRUE(session.ExecuteCommand("open_scene_settings"));
    CHECK_TRUE(session.SchemaDoc().SceneRootId() == 0u && session.SelectedEntityId() == 0u);
    CHECK_TRUE(!session.ExecuteCommand("duplicate_entity"));
    CHECK_TRUE(!session.ExecuteCommand("delete_entity"));
    CHECK_TRUE(session.SchemaDoc().SerializeToText() == legacyBefore);
    CHECK_TRUE(!session.IsActiveSceneDirty());
    CHECK_TRUE(host.InvokeScriptMethod(root, "OpenNewSceneModal", {str("")}, nullptr));

    EditorCommandPayload named{};
    named.extras["sceneName"] = "NewScene1.ascene";
    CHECK_TRUE(!session.ExecuteCommand("new_scene", named));
    CHECK_TRUE(read(oldPath) == oldBytes);
    named.extras["sceneName"] = "../Invalid";
    CHECK_TRUE(!session.ExecuteCommand("new_scene", named));
    CHECK_TRUE(!std::filesystem::exists(project.path / "Invalid.ascene"));
    CHECK_TRUE(session.ExecuteCommand("new_scene"));
    CHECK_TRUE(std::filesystem::exists(project.path / "scenes/NewScene2.ascene"));
    named.extras["sceneName"] = "Relay Playtest";
    CHECK_TRUE(session.ExecuteCommand("new_scene", named));
    const auto newScene = project.path / "scenes/Relay Playtest.ascene";
    CHECK_TRUE(std::filesystem::exists(newScene));
    CHECK_TRUE(read(oldPath) == oldBytes);
    const auto newSceneBeforeEdit = read(newScene);
    CHECK_TRUE(session.SchemaDoc().SceneRootId() == 0u);
    CHECK_TRUE(newSceneBeforeEdit.find("script.begin") == std::string::npos);
    CHECK_TRUE(session.ExecuteCommand("create_camera"));
    const auto camera = session.SelectedEntityId();
    CHECK_TRUE(session.SchemaDoc().FindTreeNode(camera)->parentId == 0u);
    CHECK_TRUE(session.SchemaDoc().GetPropertyValue(camera, "CameraComponent", "Projection") == "Orthographic2D");
    std::string playerType;
    for (const auto& type : session.UiPreviewRunner().AvailableScriptTypes()) {
        if (type.find("Player2D") != std::string::npos) { playerType = type; break; }
    }
    CHECK_TRUE(!playerType.empty());
    EditorCommandPayload attach{};
    attach.componentName = playerType;
    CHECK_TRUE(session.ExecuteCommand("attach_script", attach));
    CHECK_TRUE(session.ExecuteCommand("open_scene_settings"));
    CHECK_TRUE(session.SchemaDoc().SceneRootId() == 0u);
    EditorCommandPayload sceneName{};
    sceneName.propPath = "SceneSettings/Name";
    sceneName.valueKind = "string";
    sceneName.textPayload = "Relay Designer Setup";
    CHECK_TRUE(session.ExecuteCommand("commit_prop", sceneName));
    CHECK_TRUE(session.SchemaDoc().GetDocumentName() == sceneName.textPayload);
    CHECK_TRUE(session.ExecuteCommand("attach_script", attach));
    const auto sceneRootId = session.SchemaDoc().SceneRootId();
    CHECK_TRUE(sceneRootId != 0u && session.SelectedEntityId() == 0u);
    CHECK_TRUE(session.SchemaDoc().FindTreeNode(camera)->parentId == 0u);
    aero::UnifiedValue roots{};
    CHECK_TRUE(host.InvokeScriptMethod(root, "OutlinerRootCount", {}, &roots));
    std::int64_t rootCount = -1;
    CHECK_TRUE(roots.tryGetInt64(rootCount) && rootCount == 1);
    EditorCommandPayload toggle{};
    toggle.propPath = playerType + "/__SceneBindingEnabled";
    toggle.boolVal = false;
    CHECK_TRUE(session.ExecuteCommand("commit_prop", toggle));
    CHECK_TRUE(session.SchemaDoc().SerializeToText().find("script.begin=\"" + playerType + "\",false") != std::string::npos);
    CHECK_TRUE(session.ExecuteCommand("undo"));
    CHECK_TRUE(session.ExecuteCommand("detach_script", attach));
    CHECK_TRUE(session.ExecuteCommand("undo"));
    EditorCommandPayload createScript{};
    createScript.SetExtraBool("attachToScene", true);
    CHECK_TRUE(session.ExecuteCommand("new_script", createScript));
    const auto expectedScene = session.SchemaDoc().SerializeToText();
    CHECK_TRUE(expectedScene.find("script.begin=\"App::NewSceneBehaviour") != std::string::npos);
    const auto attachment = "script.begin=\"" + playerType + "\",true";
    const auto firstAttach = expectedScene.find(attachment);
    CHECK_TRUE(firstAttach != std::string::npos && expectedScene.find(attachment, firstAttach + 1u) != std::string::npos);
    CHECK_TRUE(host.InvokeScriptMethod(root, "RequestSaveActiveDocument", {}, nullptr));
    session.StepFrame(0.016f); // Process the same queued command used by the UI.
    const auto savedScene = read(newScene);
    if (savedScene != expectedScene) {
        std::cerr << "Scene did not match the edited document. Actual:\n" << savedScene
                  << "\nExpected:\n" << expectedScene << '\n';
    }
    CHECK_TRUE(savedScene == expectedScene && savedScene != newSceneBeforeEdit);

    EditorCommandPayload anim{};
    anim.textPayload = "NativeOnlyActor";
    anim.extras["openAfterCreate"] = "false";
    CHECK_TRUE(session.ExecuteCommand("motion_create_anim2d", anim));
    CHECK_TRUE(std::filesystem::exists(project.path / "anims/NativeOnlyActor.anim2d"));
    CHECK_TRUE(!std::filesystem::exists(project.path / "anims/NativeOnlyActor.rs"));
    CHECK_TRUE(read(project.path / "anims/NativeOnlyActor.anim2d").find("script=") == std::string::npos);

    EditorCommandPayload open{};
    open.assetPath = "ui/HudOverlay.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    const auto xamlPath = project.path / open.assetPath;
    const auto namedElement = [&](std::string_view name) {
        const auto& dom = session.XamlController().Dom();
        for (const auto& element : dom.Elements()) {
            const auto value = dom.GetAttributeValue(element.id, "x:Name");
            if (value && *value == name) return element.id;
        }
        return std::int32_t{-1};
    };
    const auto coins = namedElement("CoinsText");
    const auto health = namedElement("HealthText");
    CHECK_TRUE(coins >= 0 && health >= 0);
    session.XamlController().SelectElement(coins);
    session.XamlController().ToggleSelectElement(health);
    session.XamlController().PromoteKeyObject(coins);
    CHECK_TRUE(session.XamlController().Session().SetAttributeFromDesigner(health, "Text", "HP: verified"));
    CHECK_TRUE(!session.IsActiveSceneDirty());
    CHECK_TRUE(session.SaveActiveXaml(session.XamlController().SourceText()));
    CHECK_TRUE(session.XamlController().SelectedElementIds().size() == 2u);
    CHECK_TRUE(session.XamlController().SelectedElementId() == health);
    CHECK_TRUE(session.XamlController().KeyObjectElementId() == coins);
    std::string text = read(xamlPath);
    CHECK_TRUE(text.find("HP: verified") != std::string::npos);
    // Move the named nodes to different DOM IDs on a save directly from a newer code buffer.
    const auto beforeNamed = text.find("<TextBlock x:Name=\"CoinsText\"");
    CHECK_TRUE(beforeNamed != std::string::npos);
    text.insert(beforeNamed, "<TextBlock Text=\"New element\"/>\n    ");
    text += "\n<!-- Designer save regression -->\n";
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostSetXamlBuffer", {str(text)}, nullptr));
    // Visual workflow mode can differ from the actual active document.
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostSyncWorkflowDockContext", {str("scene")}, nullptr));
    CHECK_TRUE(host.InvokeScriptMethod(root, "RequestSaveActiveDocument", {}, nullptr));
    session.StepFrame(0.016f); // Process the same queued command used by the UI.
    CHECK_TRUE(read(xamlPath) == text);
    CHECK_TRUE(read(newScene) == savedScene);
    CHECK_TRUE(session.XamlController().SelectedElementIds().size() == 2u);
    CHECK_TRUE(session.XamlController().SelectedElementId() == namedElement("HealthText"));
    CHECK_TRUE(session.XamlController().KeyObjectElementId() == namedElement("CoinsText"));
    CHECK_TRUE(!session.IsActiveSceneDirty());
    const auto intValue = [](int x) { return aero::UnifiedValue{static_cast<std::int64_t>(x)}; };
    const auto activeVisible = [&]() {
        for (int frame = 0; frame < 4; ++frame) session.StepFrame(0.016f);
        aero::UnifiedValue result{};
        bool visible = false;
        return host.InvokeScriptMethod(root, "HostIsActiveDocumentTabVisible", {}, &result) &&
            result.tryGetBool(visible) && visible;
    };
    const auto simulateTabs = [&](int activeIndex) {
        if (!host.InvokeScriptMethod(root, "HostClearDocumentTabs", {}, nullptr)) return false;
        for (int i = 0; i < 14; ++i) {
            const std::string path = "scenes/tab" + std::to_string(i) + ".ascene";
            const std::string name = i % 2 ? "A much longer document title that is truncated" : "S";
            if (!host.InvokeScriptMethod(root, "HostAddDocumentTab",
                    {str(path), str("scene"), str(name), aero::UnifiedValue{i == activeIndex},
                     aero::UnifiedValue{false}}, nullptr)) return false;
        }
        return host.InvokeScriptMethod(root, "HostCommitDocumentTabs", {}, nullptr);
    };
    CHECK_TRUE(simulateTabs(13) && activeVisible());
    CHECK_TRUE(simulateTabs(0) && activeVisible());

    const auto countResults = [&]() {
        aero::UnifiedValue value{};
        std::int64_t count = -1;
        if (host.InvokeScriptMethod(root, "QuickOpenResultCount", {}, &value)) (void)value.tryGetInt64(count);
        return count;
    };
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostOpenProjectSettings", {}, nullptr));
    CHECK_TRUE(host.InvokeScriptMethod(root, "OpenProjectAssetPicker", {str("xaml")}, nullptr));
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostSetQuickOpenQuery", {str("Level1.ascene")}, nullptr));
    CHECK_TRUE(countResults() == 0);
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostSetQuickOpenQuery", {str("HudOverlay")}, nullptr));
    CHECK_TRUE(countResults() == 1);
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostExecuteTopQuickOpenResult", {}, nullptr));
    CHECK_TRUE(host.InvokeScriptMethod(root, "OpenProjectAssetPicker", {str("scene")}, nullptr));
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostSetQuickOpenQuery", {str("HudOverlay")}, nullptr));
    CHECK_TRUE(countResults() == 0);
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostSetQuickOpenQuery", {str("Relay Playtest")}, nullptr));
    CHECK_TRUE(countResults() == 1);
    CHECK_TRUE(host.InvokeScriptMethod(root, "HostExecuteTopQuickOpenResult", {}, nullptr));
    return 0;
}

int TestDesignerDragBinding() {
    using namespace aero_studio;
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;

    const ScopedTempDir project("designer_drag_binding");
    std::error_code ec;
    const auto fixtures = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures";
    std::filesystem::copy(fixtures / "tilemap_session", project.path, std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    std::filesystem::create_directories(project.path / "textures", ec);
    CHECK_TRUE(!ec);
    std::filesystem::copy_file(fixtures / "actor_binding/textures/HudPanel9Slice.png",
                               project.path / "textures/RelayA.png", ec);
    CHECK_TRUE(!ec);
    std::filesystem::copy_file(fixtures / "actor_binding/textures/CyberAtlas.png",
                               project.path / "textures/RelayB.png", ec);
    CHECK_TRUE(!ec);

    StudioWorkbenchSession session(cfg);
    std::string error;
    if (!session.InitializeUI(&error)) {
        std::cerr << error << '\n';
        return 1;
    }
    CHECK_TRUE(session.OpenProject(project.path, &error));
    session.StepFrame(0.016f);
    const auto dropAsset = [&](const char* assetPath) {
        EditorCommandPayload from{};
        from.assetPath = assetPath;
        from.extras["kind"] = "asset";
        from.extras["assetKind"] = "Tex";
        from.extras["sourcePane"] = "assets";
        EditorCommandPayload to{};
        to.extras["targetKind"] = "Viewport";
        to.extras["hasPointer"] = "1";
        to.pointerX = 0.62f;
        to.pointerY = 0.28f;
        return session.ExecuteCommand("dnd_begin", from) && session.ExecuteCommand("dnd_update", to) &&
            session.ExecuteCommand("dnd_commit", to);
    };
    const auto originalCount = session.SchemaDoc().NodeCount();
    CHECK_TRUE(dropAsset("textures/RelayA.png"));
    const auto a = session.SelectedEntityId();
    const auto aPos = session.SchemaDoc().GetPropertyValue(a, "Transform", "Position");
    CHECK_TRUE(session.SchemaDoc().GetPropertyValue(a, "Sprite2D", "TexturePath") == "textures/RelayA.png");
    CHECK_TRUE(dropAsset("textures/RelayB.png"));
    const auto b = session.SelectedEntityId();
    CHECK_TRUE(a != b && session.SchemaDoc().NodeCount() == originalCount + 2u);
    CHECK_TRUE(session.SchemaDoc().GetPropertyValue(a, "Sprite2D", "TexturePath") == "textures/RelayA.png");
    CHECK_TRUE(session.SchemaDoc().GetPropertyValue(b, "Sprite2D", "TexturePath") == "textures/RelayB.png");
    CHECK_TRUE(!aPos.empty() && aPos == session.SchemaDoc().GetPropertyValue(b, "Transform", "Position"));
    CHECK_TRUE(session.ExecuteCommand("undo"));
    CHECK_TRUE(!session.SchemaDoc().NodeExists(b) && session.SchemaDoc().NodeExists(a));
    CHECK_TRUE(session.ExecuteCommand("redo"));
    CHECK_TRUE(session.SchemaDoc().NodeExists(b));
    CHECK_TRUE(session.ExecuteCommand("save_scene"));
    const auto authoredBefore = session.SchemaDoc().SerializeToText();
    const std::string authoredY = session.SchemaDoc().GetPropertyValue(a, "Transform", "Position.Y");

    EditorCommandPayload from{};
    from.entityId = a;
    from.extras["kind"] = "entity";
    from.extras["sourcePane"] = "hierarchy";
    EditorCommandPayload to{};
    to.extras["targetKind"] = "SequencerTimeline";
    CHECK_TRUE(session.ExecuteCommand("dnd_begin", from));
    CHECK_TRUE(!session.ExecuteCommand("dnd_update", to)); // No active clip.
    CHECK_TRUE(session.ExecuteCommand("dnd_cancel"));
    CHECK_TRUE(session.ExecuteCommand("new_sequencer"));
    std::string clip;
    for (const auto& tab : session.OpenDocumentTabs()) {
        if (tab.assetKind == DocumentAssetKind::Sequencer) clip = tab.relPath;
    }
    CHECK_TRUE(!clip.empty());
    CHECK_TRUE(session.ExecuteCommand("dnd_begin", from));
    CHECK_TRUE(session.ExecuteCommand("dnd_update", to));
    const auto revision = session.TransactionBus().Revision();
    CHECK_TRUE(session.ExecuteCommand("dnd_commit", to));
    CHECK_TRUE(session.SequencerEditor().Clip().floatTracks.empty()); // Opening the picker is not editing.
    CHECK_TRUE(session.TransactionBus().Revision() == revision);
    CHECK_TRUE(session.AppHost().InvokeScriptMethod(session.AppHost().RootScriptObject(), "CloseStudioModal",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"seq_track_picker"}}}}, nullptr));

    EditorCommandPayload bind{};
    bind.entityId = a;
    bind.assetPath = "anims/Other.aseq";
    bind.propPath = "Transform/Position.Y";
    CHECK_TRUE(!session.ExecuteCommand("seq_bind_track", bind));
    bind.assetPath = clip;
    bind.propPath = "Transform/Custom.42";
    CHECK_TRUE(!session.ExecuteCommand("seq_bind_track", bind));
    bind.propPath = "Transform/Position.Y";
    CHECK_TRUE(session.ExecuteCommand("seq_bind_track", bind));
    CHECK_TRUE(session.SequencerEditor().FindFloatTrackIndex(a, bind.propPath) == 0);
    const auto boundRevision = session.TransactionBus().Revision();
    CHECK_TRUE(session.ExecuteCommand("seq_bind_track", bind));
    CHECK_TRUE(session.SequencerEditor().Clip().floatTracks.size() == 1u);
    CHECK_TRUE(session.TransactionBus().Revision() == boundRevision);
    CHECK_TRUE(session.ExecuteCommand("undo"));
    CHECK_TRUE(session.SequencerEditor().Clip().floatTracks.empty());
    CHECK_TRUE(session.ExecuteCommand("redo"));
    CHECK_TRUE(session.SequencerEditor().FindFloatTrackIndex(a, bind.propPath) == 0);
    session.SelectEntity(b); // The toolbar must use the bound track, not the scene selection.
    CHECK_TRUE(!authoredY.empty());
    CHECK_TRUE(session.ExecuteCommand("seq_add_key"));
    CHECK_TRUE(session.SequencerEditor().Clip().floatTracks.size() == 1u);
    const auto& track = session.SequencerEditor().Clip().floatTracks.front();
    CHECK_TRUE(track.targetEntityId == a && track.componentPropPath == bind.propPath);
    CHECK_TRUE(track.keys.size() == 1u && std::fabs(track.Evaluate(0.0) - std::stof(authoredY)) < 0.001);
    CHECK_TRUE(session.ExecuteCommand("save_active_document"));
    CHECK_TRUE(session.SchemaDoc().SerializeToText() == authoredBefore);
    CHECK_TRUE(std::filesystem::file_size(project.path / clip) > 0u);
    return 0;
}

int TestDesignerSequencerPreviewAndSaveAll() {
    using namespace aero_studio;
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;

    const ScopedTempDir project("designer_sequencer");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/tilemap_session",
                          project.path,
                          std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
                          ec);
    CHECK_TRUE(!ec);

    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error));
    CHECK_TRUE(session.OpenProject(project.path, &error));
    CHECK_TRUE(session.ExecuteCommand("create_tilemap_grid"));
    const auto layerId = session.SelectedEntityId();
    CHECK_TRUE(session.SchemaDoc().GetPropertyValue(layerId, "TilemapLayer", "LayerKind") == "Visual");
    CHECK_TRUE(session.ExecuteCommand("create_camera"));
    const auto cameraId = session.SelectedEntityId();
    CHECK_TRUE(session.SchemaDoc().GetPropertyValue(cameraId, "CameraComponent", "Projection") == "Orthographic2D");
    CHECK_TRUE(session.ExecuteCommand("save_scene"));
    const auto authoredScene = session.SchemaDoc().SerializeToText();
    const auto authoredX = session.SchemaDoc().GetPropertyValue(cameraId, "Transform", "Position.X");

    CHECK_TRUE(session.ExecuteCommand("new_sequencer"));
    std::filesystem::path clipPath;
    for (const auto& tab : session.OpenDocumentTabs()) {
        if (tab.absPath.filename().wstring().rfind(L"NewSequence", 0u) == 0u) clipPath = tab.absPath;
    }
    CHECK_TRUE(!clipPath.empty());
    CHECK_TRUE(session.SequencerEditor().AddOrUpdateFloatKey(cameraId, "Transform/Position.X",
                                                           0.0, 1.0f, KeyframeInterpMode::Linear));
    CHECK_TRUE(session.SequencerEditor().AddOrUpdateFloatKey(cameraId, "Transform/Position.X",
                                                           1.0, 19.0f, KeyframeInterpMode::Linear));
    const auto keyData = session.SequencerEditor().SerializeToText();
    CHECK_TRUE(!session.IsActiveSceneDirty());
    CHECK_TRUE(session.SchemaDoc().ApplyPropertyMutation(cameraId, "Transform", "Position.X", "3.75"));
    CHECK_TRUE(session.IsActiveSceneDirty());
    CHECK_TRUE(session.ExecuteCommand("undo"));
    CHECK_TRUE(!session.IsActiveSceneDirty());
    CHECK_TRUE(session.ExecuteCommand("redo"));
    CHECK_TRUE(session.IsActiveSceneDirty());
    CHECK_TRUE(session.ExecuteCommand("undo"));
    CHECK_TRUE(!session.IsActiveSceneDirty());
    const auto revision = session.TransactionBus().Revision();
    EditorCommandPayload seek{};
    seek.extras["timeSec"] = "1";
    CHECK_TRUE(session.ExecuteCommand("seq_seek", seek));
    CHECK_TRUE(session.SchemaDoc().GetPropertyValue(cameraId, "Transform", "Position.X") == authoredX);
    CHECK_TRUE(session.SchemaDoc().SerializeToText() == authoredScene);
    CHECK_TRUE(session.SequencerEditor().SerializeToText() == keyData);
    CHECK_TRUE(session.TransactionBus().Revision() == revision);
    CHECK_TRUE(session.ExecuteCommand("save_all"));

    std::ifstream in(clipPath, std::ios::binary);
    const std::string savedClip{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    CHECK_TRUE(savedClip == keyData);
    CHECK_TRUE(session.SchemaDoc().SerializeToText() == authoredScene);
    return 0;
}

int TestMotionVectorSkinning() {
    using namespace aero_studio;
    using namespace aero::motion;
    const ScopedTempDir project("motion_vector_skinning");
    const auto filename = project.path / "SkinnedVector.amob";
    MotionDocumentBuilder fixture;
    MotionArtboardDef artboard{};
    artboard.name = fixture.InternString("Weighted Vector");
    artboard.width = 256.0f;
    artboard.height = 200.0f;
    artboard.nodesRange = {0u, 5u};
    artboard.renderOrderRange = {4u, 1u};
    artboard.clipsRange = {0u, 1u};
    artboard.defaultClipIdx = 0u;
    fixture.artboards.push_back(artboard);
    fixture.nodes.resize(5);
    fixture.nodes[0].name = fixture.InternString("Root");
    fixture.nodes[0].childrenRange = {0u, 4u};
    fixture.u32Indices = {1u, 2u, 3u, 4u, 3u};
    for (std::uint32_t i = 1u; i < 3u; ++i) {
        auto& bone = fixture.nodes[i];
        bone.name = fixture.InternString(i == 1u ? "Left Bone" : "Animated Right Bone");
        bone.parentNodeIdx = 0u;
        bone.kind = MotionNodeKind::Bone;
        bone.x = i == 1u ? 32.0f : 120.0f;
        bone.y = 28.0f;
        bone.boneLength = 70.0f;
    }
    auto& shape = fixture.nodes[3];
    shape.name = fixture.InternString("Sleeve");
    shape.kind = MotionNodeKind::Shape;
    shape.parentNodeIdx = 0u;
    shape.x = 30.0f;
    shape.y = 44.0f;
    shape.pathsRange = {0u, 1u};
    shape.paintsRange = {0u, 1u};
    fixture.nodes[4].name = fixture.InternString("Unrelated");
    fixture.nodes[4].parentNodeIdx = 0u;
    MotionPathDef path{};
    path.kind = MotionPathKind::Points;
    path.closed = 1u;
    path.verticesRange = {0u, 6u};
    fixture.paths.push_back(path);
    for (const auto& xy : std::array<std::pair<float,float>,6>{{{10.0f,10.0f},{80.0f,10.0f},{158.0f,10.0f},{158.0f,60.0f},{80.0f,60.0f},{10.0f,60.0f}}}) {
        MotionPathVertexDef point{};
        point.x = xy.first;
        point.y = xy.second;
        fixture.pathVertices.push_back(point);
    }
    MotionPaintDef paint{};
    paint.style = MotionPaintStyle::Solid;
    paint.solidArgb = 0xFFE03038u;
    fixture.paints.push_back(paint);
    MotionClipDef clip{};
    clip.name = fixture.InternString("Deform");
    clip.tracksRange = {0u, 1u};
    fixture.clips.push_back(clip);
    MotionTrackDef track{};
    track.targetNodeIdx = 2u;
    track.propTarget = MotionPropTarget::Y;
    track.keyFramesRange = {0u, 2u};
    fixture.tracks.push_back(track);
    MotionKeyFrameDef start{}, end{};
    start.scalarValue = 28.0f;
    end.timeSec = 1.0f;
    end.scalarValue = -32.0f;
    fixture.keyFrames = {start, end};
    std::vector<std::uint8_t> initial;
    std::string error;
    CHECK_TRUE(fixture.BuildAmobBytes(initial, &error));
    {
        std::ofstream out(filename, std::ios::binary);
        out.write(reinterpret_cast<const char*>(initial.data()), static_cast<std::streamsize>(initial.size()));
        CHECK_TRUE(out.good());
    }

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    StudioWorkbenchSession session(cfg);
    CHECK_TRUE(session.InitializeUI(&error));
    CHECK_TRUE(session.OpenProject(project.path, &error));
    EditorCommandPayload open{}, animate{}, design{};
    open.assetPath = "SkinnedVector.amob";
    animate.textPayload = "animate";
    design.textPayload = "design";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    CHECK_TRUE(session.ExecuteCommand("motion_set_edit_mode", design));
    const auto readDocument = [&](MotionDocumentOwner& owner) {
        std::vector<std::uint8_t> bytes;
        return session.MotionEditor().ExportAmobBytes(bytes, nullptr) &&
            DecodeAmobOwned(bytes.data(), bytes.size(), owner, nullptr);
    };
    const auto redPixels = [&] {
        const auto& image = session.LastMotionTearOffRgba();
        std::vector<std::uint8_t> red;
        for (std::size_t i = 0u; i+3u < image.size(); i += 4u)
            // Count the fill, not the unrelated red transform gizmo drawn on top.
            red.push_back(std::abs(int(image[i]) - 224) <= 2 &&
                          std::abs(int(image[i+1u]) - 48) <= 2 &&
                          std::abs(int(image[i+2u]) - 56) <= 2);
        return red;
    };
    const auto diff = [](const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b) {
        if (a.size() != b.size()) return (std::max)(a.size(), b.size());
        std::size_t count = 0u;
        for (std::size_t i = 0u; i < a.size(); ++i) count += a[i] != b[i];
        return count;
    };
    const auto scrub = [&](float time) {
        EditorCommandPayload p{};
        p.floatVal = time;
        if (!session.ExecuteCommand("motion_scrub", p)) return false;
        // Let the stage settle any fitted viewport resize after a mode switch.
        for (int i = 0; i < 4; ++i) session.StepFrame(1.0f/60.0f);
        return true;
    };
    CHECK_TRUE(session.ExecuteCommand("motion_set_edit_mode", animate));
    CHECK_TRUE(scrub(0.0f));
    const auto initialImage = redPixels();
    const auto restPixels = static_cast<std::size_t>(std::count(initialImage.begin(), initialImage.end(), 1u));
    CHECK_TRUE(restPixels > 200u);
    const auto tolerance = (std::max)(std::size_t{32}, restPixels / 100u);
    CHECK_TRUE(scrub(0.8f));
    const auto unboundDiff = diff(initialImage, redPixels());
    std::cout << "[Skinning] fill=" << restPixels << " unbound diff=" << unboundDiff << '\n';
    CHECK_TRUE(unboundDiff < tolerance); // No deformation before binding.

    CHECK_TRUE(session.ExecuteCommand("motion_set_edit_mode", design));
    // Exercise the real hierarchy and popup, not just the commands: flattening Shape
    // to a presentation kind ("Vector") hid both actions even though the commands worked.
    auto& host = session.AppHost();
    const auto settle = [&] { for (int i = 0; i < 3; ++i) session.StepFrame(1.0f/60.0f); };
    const auto findVisual = [&](const char* field, auto matches) {
        aero::UnifiedValue value{}, native{};
        aero::NativeHandle handle{};
        if (!host.ReadScriptMember(host.RootScriptObject(), field, value)) return aero::VisualNodeId{};
        const auto* obj = std::get_if<aero::ObjectRef>(&value);
        if (!obj || !obj->valid() || !host.ReadScriptMember(*obj, "__nativeHandle", native) ||
            !native.tryGetNativeHandle(handle)) return aero::VisualNodeId{};
        std::vector<aero::VisualNodeId> pending{host.World().ResolveHandle(handle)};
        while (!pending.empty()) {
            const auto id = pending.back();
            pending.pop_back();
            const auto* node = host.World().GetNode(id);
            if (!node || node->layout.visibility != aero::Visibility::Visible) continue;
            if (matches(*node)) return id;
            pending.insert(pending.end(), node->children.begin(), node->children.end());
        }
        return aero::VisualNodeId{};
    };
    const auto findLabel = [&](const char* field, std::string_view label) {
        return findVisual(field, [&](const auto& n) { return n.HasTextData() && n.Text().text == label; });
    };
    const auto click = [&](aero::VisualNodeId id, aero::PointerButton button) {
        if (!id.IsValid()) return false;
        using Q = aero::VisualLayoutRectQuery;
        const auto rect = [&](Q q) { return host.World().GetLayoutRectScalar(id, q); };
        if (rect(Q::ViewportWidth) <= 0 || rect(Q::ViewportHeight) <= 0) return false;
        host.InjectClick(rect(Q::ViewportX) + rect(Q::ViewportWidth) * 0.5f,
                         rect(Q::ViewportY) + rect(Q::ViewportHeight) * 0.5f, button);
        settle();
        return true;
    };
    const bool zh = session.ActiveLanguageCode() == "zh";
    const auto bindLabel = zh ? "自动绑定骨骼" : "Auto Bind to Bones";
    const auto unbindLabel = zh ? "移除骨骼绑定" : "Remove Bone Binding";
    constexpr auto menu = "_motionRigNodeContextMenu";
    // Search still accepts the old "vector" category even when it is not in the node name.
    aero::UnifiedValue search{};
    CHECK_TRUE(host.ReadScriptMember(host.RootScriptObject(), "_motionHierSearchBox", search));
    const auto* searchBox = std::get_if<aero::ObjectRef>(&search);
    CHECK_TRUE(searchBox && host.InvokeScriptMethod(*searchBox, "set_Text",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"vector"}}}}));
    settle();
    CHECK_TRUE(!findLabel("MotionRigTree", "Left Bone").IsValid());
    CHECK_TRUE(click(findLabel("MotionRigTree", "Sleeve"), aero::PointerButton::Right));
    const auto bindItem = findLabel(menu, bindLabel);
    CHECK_TRUE(bindItem.IsValid() && findLabel(menu, unbindLabel).IsValid());
    // Toggle rows must not allocate a separate checkmark column.
    const auto labelX = [&](aero::VisualNodeId id) {
        return host.World().GetLayoutRectScalar(id, aero::VisualLayoutRectQuery::ViewportX);
    };
    for (const auto* label : {zh ? "切换可见性" : "Toggle Visibility", zh ? "切换锁定" : "Toggle Lock"}) {
        const auto item = findLabel(menu, label);
        CHECK_TRUE(item.IsValid() && std::fabs(labelX(item) - labelX(bindItem)) < 1.0f);
    }
    CHECK_TRUE(click(bindItem, aero::PointerButton::Left));
    MotionDocumentOwner bound;
    CHECK_TRUE(readDocument(bound));
    const auto& doc = bound.View();
    CHECK_TRUE(doc.paths.size() == 1u && doc.pathVertices.size() == 6u && doc.skinBones.size() == 3u);
    CHECK_TRUE(doc.skinBones[0].boneNodeIdx == kMotionInvalidIndex && doc.paths[0].skinBonesRange.count == 3u);
    std::size_t mixed = 0u;
    for (const auto& point : doc.pathVertices) {
        const auto w = point.boneWeightsPacked;
        CHECK_TRUE((point.vertexFlags & 8u) != 0u && ((w & 255u) + ((w >> 8u) & 255u)) == 255u && (w >> 16u) == 0u);
        mixed += (w >> 8u) != 0u;
    }
    CHECK_TRUE(mixed > 0u);
    CHECK_TRUE(session.ExecuteCommand("motion_set_edit_mode", animate));
    CHECK_TRUE(scrub(0.0f));
    const auto restDiff = diff(initialImage, redPixels());
    CHECK_TRUE(scrub(0.8f));
    const auto posedDiff = diff(initialImage, redPixels());
    std::cout << "[Skinning] bind rest diff=" << restDiff << " animated diff=" << posedDiff << '\n';
    CHECK_TRUE(restDiff < tolerance); // Binding does not jump the rest pose.
    CHECK_TRUE(posedDiff > restPixels / 10u); // Same real canvas now bends as the right bone animates.

    CHECK_TRUE(session.ExecuteCommand("motion_set_edit_mode", design));
    EditorCommandPayload deleteNode{};
    deleteNode.SetExtraInt("nodeIndex", 2);
    CHECK_TRUE(!session.ExecuteCommand("motion_delete_node", deleteNode));
    deleteNode.SetExtraInt("nodeIndex", 4);
    CHECK_TRUE(session.ExecuteCommand("motion_delete_node", deleteNode));
    MotionDocumentOwner survived;
    CHECK_TRUE(readDocument(survived) && survived.View().skinBones.size() == 3u);
    CHECK_TRUE(session.ExecuteCommand("motion_save"));
    MotionDocumentOwner persisted;
    CHECK_TRUE(DecodeAmobFromFile(filename, persisted, nullptr) && persisted.View().skinBones.size() == 3u);
    settle();
    CHECK_TRUE(click(findLabel("MotionRigTree", "Sleeve"), aero::PointerButton::Right));
    CHECK_TRUE(click(findLabel(menu, unbindLabel), aero::PointerButton::Left));
    MotionDocumentOwner unbound;
    CHECK_TRUE(readDocument(unbound) && unbound.View().skinBones.empty());
    CHECK_TRUE(session.ExecuteCommand("undo"));
    MotionDocumentOwner undone;
    CHECK_TRUE(readDocument(undone) && undone.View().skinBones.size() == 3u);
    CHECK_TRUE(session.ExecuteCommand("redo"));
    MotionDocumentOwner redone;
    CHECK_TRUE(readDocument(redone) && redone.View().skinBones.empty());

    // Compact timeline actions remain discoverable in the real motion workspace.
    CHECK_TRUE(session.ExecuteCommand("motion_set_edit_mode", animate));
    settle();
    const auto icon = [&](const char* field) {
        return findVisual(field, [](const auto& n) { return n.HasVectorData(); });
    };
    for (const auto* field : {"_btnAnimAddTrack", "_btnAnimAddKey", "_btnAnimDelKey", "_btnAnimAddEvent", "_btnAnimAddClip"}) {
        aero::UnifiedValue button{}, tip{};
        CHECK_TRUE(icon(field).IsValid() && host.ReadScriptMember(host.RootScriptObject(), field, button));
        const auto* ref = std::get_if<aero::ObjectRef>(&button);
        CHECK_TRUE(ref && host.InvokeScriptMethod(*ref, "get_ToolTipBox", {}, &tip));
        const auto* box = std::get_if<aero::ObjectRef>(&tip);
        CHECK_TRUE(box && box->valid());
    }
    // The timeline dot reflects real auto-key state, not just the last click.
    const auto dotColor = [&] {
        const auto* node = host.World().GetNode(icon("_btnAnimRec"));
        return node ? node->Vector().fillRgba : 0u;
    };
    const auto idleColor = dotColor();
    CHECK_TRUE(idleColor != 0u && !session.MotionEditor().IsAutoKeyEnabled());
    CHECK_TRUE(click(icon("_btnAnimRec"), aero::PointerButton::Left));
    const auto color = dotColor();
    CHECK_TRUE(session.MotionEditor().IsAutoKeyEnabled() && color != idleColor);
    CHECK_TRUE((color & 255u) > ((color >> 8u) & 255u) + 50u && (color & 255u) > ((color >> 16u) & 255u) + 50u);
    CHECK_TRUE(click(icon("_btnAnimRec"), aero::PointerButton::Left));
    CHECK_TRUE(!session.MotionEditor().IsAutoKeyEnabled() && dotColor() == idleColor);
    return 0;
}

int TestMotionVectorTransforms() {
    using namespace aero_studio;
    using namespace aero::motion;
    const ScopedTempDir project("motion_vector_transforms");
    const auto filename=project.path/"Vectors.amob";
    MotionDocumentBuilder doc;
    MotionArtboardDef ab{};
    ab.name=doc.InternString("Canvas");
    ab.width=300.0f; ab.height=210.0f;
    ab.nodesRange={0u,4u};
    ab.renderOrderRange={3u,3u};
    doc.artboards.push_back(ab);
    doc.nodes.resize(4u);
    doc.nodes[0].name=doc.InternString("Root");
    doc.nodes[0].childrenRange={0u,3u};
    doc.u32Indices={1u,2u,3u,1u,2u,3u};
    for (std::uint32_t i=1u;i<4u;++i) {
        auto& n=doc.nodes[i];
        n.name=doc.InternString(i==1u?"Back fill":(i==2u?"Front fill":"Open stroke"));
        n.kind=MotionNodeKind::Shape;
        n.parentNodeIdx=0u;
        n.pathsRange={i-1u,1u};
        n.paintsRange={i-1u,1u};
        MotionPathDef path{};
        path.kind=MotionPathKind::Points;
        path.closed=i<3u?1u:0u;
        path.verticesRange={static_cast<std::uint32_t>(doc.pathVertices.size()),i<3u?4u:2u};
        const auto vertex=[&](float x,float y) {
            MotionPathVertexDef v{}; v.x=x; v.y=y; doc.pathVertices.push_back(v);
        };
        if (i==1u) { vertex(20,40); vertex(116,40); vertex(116,96); vertex(20,96); }
        if (i==2u) { vertex(76,68); vertex(150,68); vertex(150,130); vertex(76,130); }
        if (i==3u) { vertex(200,50); vertex(246,50); }
        doc.paths.push_back(path);
        MotionPaintDef paint{};
        paint.style=MotionPaintStyle::Solid;
        paint.solidArgb=i==1u?0xFFE8465Eu:0xFF28A9FFu;
        if (i==3u) { paint.isStroke=1u; paint.strokeThickness=5.0f; }
        doc.paints.push_back(paint);
    }
    std::vector<std::uint8_t> bytes;
    std::string error;
    CHECK_TRUE(doc.BuildAmobBytes(bytes,&error));
    {
        std::ofstream f(filename,std::ios::binary);
        f.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
        CHECK_TRUE(f.good());
    }
    WorkbenchConfig cfg{};
    cfg.studioRootDir=AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath=AEROGUI_STDLIB_DLL_PATH;
    cfg.headless=true;
    cfg.preferSoftwareRasterizer=true;
    cfg.uiBackend=aero::RequestedBackend::Software;
    StudioWorkbenchSession session(cfg);
    CHECK_TRUE(session.InitializeUI(&error)&&session.OpenProject(project.path,&error));
    EditorCommandPayload open{};
    open.assetPath="Vectors.amob";
    CHECK_TRUE(session.ExecuteCommand("open_asset",open));
    for (int i=0;i<4;++i) session.StepFrame(1.0f/60.0f);
    const auto tool=[&](std::string name) {
        EditorCommandPayload p{}; p.textPayload=std::move(name);
        return session.ExecuteCommand("motion_set_tool",p);
    };
    const auto pointer=[&](std::string_view event,float x,float y,int mods=0) {
        EditorCommandPayload p{};
        if (!session.MotionViewportArtboardToNorm(x,y,p.pointerX,p.pointerY)) return false;
        p.SetExtraBool("hasPointer",true);
        p.button=0;
        p.modifiers=mods;
        return session.ExecuteCommand(event,p);
    };
    const auto click=[&](float x,float y) {
        return pointer("motion_vp_down",x,y)&&pointer("motion_vp_up",x,y);
    };
    const auto drag=[&](float x,float y,float toX,float toY,int mods=0) {
        return pointer("motion_vp_down",x,y)&&pointer("motion_vp_move",toX,toY,mods)&&pointer("motion_vp_up",toX,toY);
    };
    const auto closeEnough=[](float a,float b){ return std::fabs(a-b)<0.12f; };
    auto& motion=session.MotionEditor();
    CHECK_TRUE(tool("select"));
    CHECK_TRUE(click(90,75)&&motion.SelectedNodeIndex()==2u); // Topmost fill, not the shared origin.
    CHECK_TRUE(click(224,50)&&motion.SelectedNodeIndex()==3u); // Visible open stroke.
    CHECK_TRUE(click(224,76)&&motion.SelectedNodeIndex()==MOTION_EDITOR_INVALID_INDEX);
    CHECK_TRUE(click(45,55)&&motion.SelectedNodeIndex()==1u);
    auto before=session.TransactionBus().Revision();
    CHECK_TRUE(drag(45,55,63,67)&&motion.SelectedNodeIndex()==1u);
    auto n=motion.GetNodes()[1];
    CHECK_TRUE(closeEnough(n.x,18)&&closeEnough(n.y,12)&&session.TransactionBus().Revision()==before+1u);
    CHECK_TRUE(session.ExecuteCommand("undo"));
    CHECK_TRUE(closeEnough(motion.GetNodes()[1].x,0)&&closeEnough(motion.GetNodes()[1].y,0));
    CHECK_TRUE(session.ExecuteCommand("redo"));
    CHECK_TRUE(closeEnough(motion.GetNodes()[1].x,18)&&closeEnough(motion.GetNodes()[1].y,12));

    CHECK_TRUE(tool("scale"));
    CHECK_TRUE(drag(134,108,182,122));
    n=motion.GetNodes()[1];
    CHECK_TRUE(closeEnough(n.scaleX,1.5f)&&closeEnough(n.scaleY,1.25f));
    CHECK_TRUE(closeEnough(n.x+n.scaleX*20,38)&&closeEnough(n.y+n.scaleY*40,52)); // Top-left stayed pinned.
    CHECK_TRUE(session.ExecuteCommand("undo"));
    CHECK_TRUE(closeEnough(motion.GetNodes()[1].scaleX,1)&&closeEnough(motion.GetNodes()[1].scaleY,1));
    CHECK_TRUE(drag(134,108,182,108,1));
    n=motion.GetNodes()[1];
    CHECK_TRUE(n.scaleX>1.2f&&closeEnough(n.scaleX,n.scaleY)); // Shift locks the ratio.
    CHECK_TRUE(closeEnough(n.x+n.scaleX*20,38)&&closeEnough(n.y+n.scaleY*40,52));
    CHECK_TRUE(session.ExecuteCommand("undo"));

    // A cancelled pointer gesture never adds a history entry.
    CHECK_TRUE(tool("move"));
    before=session.TransactionBus().Revision();
    CHECK_TRUE(pointer("motion_vp_down",63,67)&&pointer("motion_vp_move",86,82));
    CHECK_TRUE(session.ExecuteCommand("motion_vector_cancel_transform"));
    CHECK_TRUE(closeEnough(motion.GetNodes()[1].x,18)&&closeEnough(motion.GetNodes()[1].y,12));
    CHECK_TRUE(session.TransactionBus().Revision()==before);
    return 0;
}

int TestSceneOpenFrames2DViewport() {
    using namespace aero_studio;
    const ScopedTempDir project("scene_open_camera");
    std::filesystem::create_directories(project.path / "scenes");
    {
        std::ofstream manifest(project.path / "project.aeroproj", std::ios::binary);
        manifest << R"({"projectName":"Scene framing","defaultRenderMode":"2D","capabilities":["scene2d"],"startupScenePath":"scenes/BywaysLike.ascene"})";
        CHECK_TRUE(manifest.good());
    }
    const auto writeCamera = [&](const char* name, const char* position) {
        std::ofstream scene(project.path / "scenes" / (std::string(name) + ".ascene"), std::ios::binary);
        scene << "@aero-scene version=2 name=\"" << name << "\"\n"
              << "[entity id=1]\nname=\"MainCam2D\"\nactive=true\n"
              << "card.add=\"Transform\"\nprop.Transform.Position=\"" << position << "\"\n"
              << "card.add=\"CameraComponent\"\nprop.CameraComponent.Projection=\"Orthographic2D\"\n"
              << "prop.CameraComponent.IsPrimary=\"true\"\nprop.CameraComponent.OrthoHalfHeight=\"11.5\"\n";
        return scene.good();
    };
    CHECK_TRUE(writeCamera("BywaysLike", "14,82,10"));
    CHECK_TRUE(writeCamera("DesertLike", "1,-59.7,10"));
    {
        std::ofstream scene(project.path / "scenes/Cameraless.ascene", std::ios::binary);
        scene << "@aero-scene version=2 name=\"Cameraless\"\n"
              << "[entity id=1]\nname=\"Terrain Grid\"\nactive=true\n"
              << "card.add=\"Transform\"\nprop.Transform.Position=\"-12,-120,0\"\n"
              << "card.add=\"TilemapGrid\"\nprop.TilemapGrid.Width=\"128\"\n"
              << "prop.TilemapGrid.Height=\"128\"\nprop.TilemapGrid.TileSize=\"1\"\n";
        CHECK_TRUE(scene.good());
    }

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error));
    CHECK_TRUE(session.OpenProject(project.path, &error));
    const auto at = [&](float x, float y) {
        const auto target = session.EditorCameraTarget();
        return std::fabs(target.x - x) < 0.01f && std::fabs(target.y - y) < 0.01f;
    };
    CHECK_TRUE(at(14.0f, 82.0f));
    EditorCommandPayload open{};
    open.assetPath = "scenes/DesertLike.ascene";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    CHECK_TRUE(at(1.0f, -59.7f));
    open.assetPath = "scenes/Cameraless.ascene";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    CHECK_TRUE(at(52.0f, -56.0f));
    open.assetPath = "scenes/BywaysLike.ascene";
    CHECK_TRUE(session.ExecuteCommand("select_document_tab", open));
    CHECK_TRUE(at(14.0f, 82.0f));

    EditorCommandPayload pan{};
    pan.SetExtraString("worldX", "30");
    pan.SetExtraString("worldY", "40");
    CHECK_TRUE(session.ExecuteCommand("tilemap_minimap_pan", pan));
    CHECK_TRUE(session.ExecuteCommand("select_document_tab", open));
    CHECK_TRUE(at(30.0f, 40.0f));
    CHECK_TRUE(!session.IsActiveSceneDirty());
    return 0;
}

int TestMotionVectorPointEdit() {
    using namespace aero_studio;
    using namespace aero::motion;
    const ScopedTempDir project("motion_vector_point_edit");
    const auto f = project.path / "ExistingPath.amob";
    MotionDocumentBuilder doc;
    MotionArtboardDef ab{};
    ab.name = doc.InternString("Existing Vector");
    ab.width = 260.0f;
    ab.height = 240.0f;
    ab.nodesRange = {0u, 2u};
    doc.artboards.push_back(ab);
    doc.nodes.resize(2u);
    doc.nodes[0].name = doc.InternString("Root");
    doc.nodes[0].childrenRange = {0u, 1u};
    doc.u32Indices = {1u};
    auto& shape = doc.nodes[1];
    shape.name = doc.InternString("Editable contour");
    shape.kind = MotionNodeKind::Shape;
    shape.parentNodeIdx = 0u;
    shape.x = 45.0f;
    shape.y = 50.0f;
    shape.rotationRad = 0.23f;
    shape.scaleX = 1.4f;
    shape.scaleY = 0.9f;
    shape.pathsRange = {0u, 1u};
    shape.paintsRange = {0u, 1u};
    MotionPaintDef paint{};
    paint.style = MotionPaintStyle::Solid;
    paint.solidArgb = 0xff2788dfu;
    doc.paints.push_back(paint);
    MotionPathDef path{};
    path.kind = MotionPathKind::Points;
    path.closed = 1u;
    path.verticesRange = {0u, 4u};
    doc.paths.push_back(path);
    MotionPathVertexDef a{}, b{}, c{}, d{};
    a.x = 10.0f; a.y = 20.0f;
    a.inX = -12.0f; a.inY = 7.0f;
    a.outX = 12.0f; a.outY = -7.0f; a.vertexFlags = 1u;
    b.x = 77.0f; b.y = 20.0f;
    c.x = 77.0f; c.y = 89.0f;
    d.x = 10.0f; d.y = 89.0f;
    doc.pathVertices = {a,b,c,d};
    std::vector<std::uint8_t> bytes;
    std::string error;
    CHECK_TRUE(doc.BuildAmobBytes(bytes, &error));
    {
        std::ofstream out(f, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        CHECK_TRUE(out.good());
    }

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.autoSpawnEngineDaemon = false;
#if defined(_WIN32)
    cfg.uiBackend = aero::RequestedBackend::D3D11;
#else
    cfg.uiBackend = aero::RequestedBackend::Software;
#endif
    cfg.preferencesPathOverride = project.path / "TestPrefs";
    StudioWorkbenchSession session(cfg);
    CHECK_TRUE(session.InitializeUI(&error));
    CHECK_TRUE(session.OpenProject(project.path, &error));
    EditorCommandPayload open{}, points{}, root{};
    open.assetPath = "ExistingPath.amob";
    points.textPayload = "points";
    root.SetExtraInt("nodeIndex",0);
    CHECK_TRUE(session.ExecuteCommand("motion_open", open));
    CHECK_TRUE(session.ExecuteCommand("motion_select_node", root));
    CHECK_TRUE(session.ExecuteCommand("motion_set_tool", points));
    for (int i = 0; i < 4; ++i) session.StepFrame(1.0f/60.0f);
    std::vector<MotionMat2D> mats;
    CHECK_TRUE(session.MotionEditor().ComputeNodeWorldMatrices(mats) && mats.size() == 2u);
    const auto m = mats[1];
    const auto pointer = [&](const char* cmd, float x, float y) {
        EditorCommandPayload p{};
        const float ax = m.m00*x + m.m01*y + m.tx;
        const float ay = m.m10*x + m.m11*y + m.ty;
        if (!session.MotionViewportArtboardToNorm(ax, ay, p.pointerX, p.pointerY)) return false;
        p.button = 0;
        p.SetExtraBool("hasPointer", true);
        return session.ExecuteCommand(cmd, p);
    };
    const auto down = "motion_viewport_pointer_down";
    const auto move = "motion_viewport_pointer_move";
    const auto up = "motion_viewport_pointer_up";
    CHECK_TRUE(pointer(down, 45.0f, 48.0f) && pointer(up, 45.0f, 48.0f));
    CHECK_TRUE(session.MotionEditor().SelectedNodeIndex() == 1u);
    const auto pointCloseEnough = [](float x,float v) { return std::abs(x-v) < 0.25f; };
    const auto readPoint = [&] {
        const auto pts = session.MotionEditor().GetVectorPoints(1u);
        return pts.size() == 4u ? pts.front() : motion_editor_vector_point_t{};
    };
    const auto fillPixels = [&] {
        const auto& rgba = session.LastMotionTearOffRgba();
        std::size_t count = 0u;
        for (std::size_t i=0u; i+3u<rgba.size(); i+=4u)
            count += rgba[i]==0x27u && rgba[i+1u]==0x88u && rgba[i+2u]==0xdfu;
        return count;
    };
    CHECK_TRUE(pointer(down,10.0f,20.0f));
    const auto beforePixels = fillPixels();
    CHECK_TRUE(beforePixels > 100u);
    CHECK_TRUE(pointer(move,21.0f,32.0f));
    CHECK_TRUE(pointCloseEnough(readPoint().x,21.0f) && pointCloseEnough(readPoint().y,32.0f)); // Live, before mouse-up.
    CHECK_TRUE(fillPixels() != beforePixels); // The art itself must change, not just the edit overlay.
    CHECK_TRUE(pointer(up,21.0f,32.0f));
    CHECK_TRUE(pointCloseEnough(readPoint().out_x,12.0f) && pointCloseEnough(readPoint().out_y,-7.0f));
    CHECK_TRUE(pointer(down,33.0f,25.0f) && pointer(move,44.0f,19.0f) && pointer(up,44.0f,19.0f));
    CHECK_TRUE(pointCloseEnough(readPoint().out_x,23.0f) && pointCloseEnough(readPoint().in_x,-23.0f));
    CHECK_TRUE(pointCloseEnough(readPoint().out_y,-13.0f) && pointCloseEnough(readPoint().in_y,13.0f));
    CHECK_TRUE(session.ExecuteCommand("undo"));
    CHECK_TRUE(pointCloseEnough(readPoint().out_x,12.0f) && pointCloseEnough(readPoint().x,21.0f));
    CHECK_TRUE(session.ExecuteCommand("redo"));
    CHECK_TRUE(pointCloseEnough(readPoint().out_x,23.0f));
    CHECK_TRUE(pointer(down,21.0f,32.0f) && pointer(move,34.0f,54.0f));
    CHECK_TRUE(session.ExecuteCommand("motion_point_cancel"));
    CHECK_TRUE(pointer(up,34.0f,54.0f) && pointCloseEnough(readPoint().x,21.0f));
    CHECK_TRUE(session.ExecuteCommand("motion_save"));
    MotionDocumentOwner saved;
    CHECK_TRUE(DecodeAmobFromFile(f,saved,&error));
    CHECK_TRUE(saved.View().pathVertices.size() == 4u);
    const auto& v = saved.View().pathVertices[0];
    CHECK_TRUE(pointCloseEnough(v.x,21.0f) && pointCloseEnough(v.outX,23.0f) && pointCloseEnough(v.inY,13.0f));
    CHECK_TRUE(saved.View().nodes[1].scaleX == 1.4f);
    return 0;
}

int TestMotionVectorPenEdit() {
    using namespace aero_studio;
    using namespace aero::motion;
    const ScopedTempDir project("motion_vector_pen_edit");
    const auto scene = project.path / "PenContour.amob";

    // An existing cubic path under a non-uniform transform. The top segment
    // P0=(18,38), P1=(46,14), P2=(74,14), P3=(102,38) has midpoint (60,20).
    MotionDocumentBuilder doc;
    MotionArtboardDef ab{};
    ab.name = doc.InternString("Pen Workflow");
    ab.width = 540.0f;
    ab.height = 380.0f;
    ab.nodesRange = {0u, 2u};
    ab.clipsRange = {0u, 1u};
    doc.artboards.push_back(ab);
    MotionClipDef pointClip{};
    pointClip.name = doc.InternString("Point Motion");
    doc.clips.push_back(pointClip);
    doc.nodes.resize(2u);
    doc.nodes[0].name = doc.InternString("Root");
    doc.nodes[0].childrenRange = {0u, 1u};
    doc.u32Indices = {1u};
    auto& shape = doc.nodes[1];
    shape.name = doc.InternString("Original Vector");
    shape.kind = MotionNodeKind::Shape;
    shape.parentNodeIdx = 0u;
    shape.x = 50.0f; shape.y = 54.0f;
    shape.rotationRad = 0.26f;
    shape.scaleX = 1.25f; shape.scaleY = 0.85f;
    shape.pathsRange = {0u, 1u};
    shape.paintsRange = {0u, 1u};
    MotionPaintDef paint{};
    paint.style = MotionPaintStyle::Solid;
    paint.solidArgb = 0xff4b89cdu;
    doc.paints.push_back(paint);
    MotionPathDef path{};
    path.closed = 1u;
    path.verticesRange = {0u, 4u};
    doc.paths.push_back(path);
    MotionPathVertexDef a{}, b{}, c{}, d{};
    a.x = 18.0f; a.y = 38.0f; a.outX = 28.0f; a.outY = -24.0f; a.vertexFlags = 4u;
    b.x = 102.0f; b.y = 38.0f; b.inX = -28.0f; b.inY = -24.0f; b.vertexFlags = 4u;
    c.x = 102.0f; c.y = 108.0f;
    d.x = 18.0f; d.y = 108.0f;
    doc.pathVertices = {a,b,c,d};

    std::vector<std::uint8_t> bytes;
    std::string error;
    CHECK_TRUE(doc.BuildAmobBytes(bytes, &error));
    {
        std::ofstream out(scene, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        CHECK_TRUE(out.good());
    }

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.autoSpawnEngineDaemon = false;
#if defined(_WIN32)
    cfg.uiBackend = aero::RequestedBackend::D3D11;
#else
    cfg.uiBackend = aero::RequestedBackend::Software;
#endif
    cfg.preferencesPathOverride = project.path / "PenTestPrefs";
    StudioWorkbenchSession session(cfg);
    CHECK_TRUE(session.InitializeUI(&error));
    CHECK_TRUE(session.OpenProject(project.path, &error));
    EditorCommandPayload open{}, select{};
    open.assetPath = "PenContour.amob";
    select.SetExtraInt("nodeIndex", 1);
    CHECK_TRUE(session.ExecuteCommand("motion_open", open));
    CHECK_TRUE(session.ExecuteCommand("motion_select_node", select));
    for (int i = 0; i < 4; ++i) session.StepFrame(1.0f/60.0f);
    const auto setTool = [&](std::string_view name) {
        EditorCommandPayload tool{};
        tool.textPayload = name;
        return session.ExecuteCommand("motion_set_tool", tool);
    };

    std::vector<MotionMat2D> mats;
    CHECK_TRUE(session.MotionEditor().ComputeNodeWorldMatrices(mats) && mats.size() == 2u);
    const auto m = mats[1];
    const auto pointer = [&](const char* cmd, float x, float y, int modifiers, bool local) {
        EditorCommandPayload p{};
        const float ax = local ? m.m00*x + m.m01*y + m.tx : x;
        const float ay = local ? m.m10*x + m.m11*y + m.ty : y;
        if (!session.MotionViewportArtboardToNorm(ax, ay, p.pointerX, p.pointerY)) return false;
        p.button = 0;
        p.modifiers = modifiers;
        p.SetExtraBool("hasPointer", true);
        return session.ExecuteCommand(cmd, p);
    };
    constexpr auto down = "motion_viewport_pointer_down";
    constexpr auto move = "motion_viewport_pointer_move";
    constexpr auto up = "motion_viewport_pointer_up";
    const auto tap = [&](float x, float y, int modifiers = 0, bool local = true) {
        return pointer(down, x, y, modifiers, local) && pointer(up, x, y, modifiers, local);
    };
    const auto drag = [&](float x0, float y0, float x1, float y1, int modifiers = 0) {
        return pointer(down, x0, y0, modifiers, true) &&
            pointer(move, x1, y1, modifiers, true) && pointer(up, x1, y1, modifiers, true);
    };
    const auto points = [&] { return session.MotionEditor().GetVectorPoints(1u); };
    const auto close = [](float x, float y, float tol = 0.3f) { return std::abs(x-y) < tol; };
    const auto hasTangents = [](const motion_editor_vector_point_t& p) {
        return (p.flags & 7u) != 0u &&
            (std::abs(p.in_x) + std::abs(p.in_y) + std::abs(p.out_x) + std::abs(p.out_y)) > 1.0f;
    };

    // Use actual pointer routing through the Motion viewport for hover. The
    // native cursor must distinguish three targets without modifying the path.
    CHECK_TRUE(setTool("pen"));
    auto& host = session.AppHost();
    aero::UnifiedValue viewportValue{}, handleValue{};
    CHECK_TRUE(host.ReadScriptMember(host.RootScriptObject(), "MotionViewport", viewportValue));
    const auto* viewportObj = std::get_if<aero::ObjectRef>(&viewportValue);
    CHECK_TRUE(viewportObj && viewportObj->valid());
    aero::NativeHandle viewportHandle{};
    CHECK_TRUE(host.ReadScriptMember(*viewportObj, "__nativeHandle", handleValue) &&
               handleValue.tryGetNativeHandle(viewportHandle));
    const auto viewportId = host.World().ResolveHandle(viewportHandle);
    CHECK_TRUE(viewportId.IsValid());
    const auto rect = [&](aero::VisualLayoutRectQuery q) { return host.World().GetLayoutRectScalar(viewportId,q); };
    const auto hover = [&](float x, float y, bool local) {
        const float ax = local ? m.m00*x + m.m01*y + m.tx : x;
        const float ay = local ? m.m10*x + m.m11*y + m.ty : y;
        float nx = 0.0f, ny = 0.0f;
        if (!session.MotionViewportArtboardToNorm(ax,ay,nx,ny)) return false;
        (void)host.InputRouter().DispatchPointerMove({
            rect(aero::VisualLayoutRectQuery::ViewportX) + rect(aero::VisualLayoutRectQuery::ViewportWidth)*nx,
            rect(aero::VisualLayoutRectQuery::ViewportY) + rect(aero::VisualLayoutRectQuery::ViewportHeight)*ny});
        session.StepFrame(1.0f/60.0f);
        return true;
    };
    CHECK_TRUE(hover(a.x,a.y,true) && session.CurrentCursorShape() == StudioCursorShape::PathAnchor);
    CHECK_TRUE(tap(a.x,a.y)); // Reveal this anchor's tangent handles.
    CHECK_TRUE(hover(a.x+a.outX,a.y+a.outY,true) && session.CurrentCursorShape() == StudioCursorShape::Hand);
    CHECK_TRUE(hover(60.0f,20.0f,true) && session.CurrentCursorShape() == StudioCursorShape::PathSegment);
    CHECK_TRUE(hover(365.0f,245.0f,false) && session.CurrentCursorShape() == StudioCursorShape::Arrow);
    CHECK_TRUE(setTool("points") && hover(a.x,a.y,true) && session.CurrentCursorShape() == StudioCursorShape::PathAnchor);
    CHECK_TRUE(hover(60.0f,20.0f,true) && session.CurrentCursorShape() == StudioCursorShape::PathSegment);
    (void)host.InputRouter().DispatchPointerMove({1.0f,1.0f});
    session.StepFrame(1.0f/60.0f);
    CHECK_TRUE(session.CurrentCursorShape() != StudioCursorShape::PathSegment);
    CHECK_TRUE(setTool("pen"));
    CHECK_TRUE(points().size() == 4u && session.MotionEditor().SelectedNodeIndex() == 1u);

    // Ctrl-click just outside the curve still inserts on the curve.
    CHECK_TRUE(tap(60.0f, 19.35f, aero::KeyMod_Ctrl));
    const auto split = points();
    CHECK_TRUE(split.size() == 5u && session.MotionEditor().GetSummary().nodeCount == 2u);
    CHECK_TRUE(split[1].path_index == 0u && split[1].vertex_index == 1u);
    CHECK_TRUE(close(split[1].x, 60.0f, 1.0f) && close(split[1].y, 20.0f, 0.5f));
    CHECK_TRUE(close(split[0].out_x, 14.0f, 1.0f) && close(split[0].out_y, -12.0f, 1.0f));
    CHECK_TRUE(close(split[1].in_x, -14.0f, 1.0f) && close(split[1].out_x, 14.0f, 1.0f));
    CHECK_TRUE(close(split[2].in_x, -14.0f, 1.0f) && close(split[2].in_y, -12.0f, 1.0f));

    // A normal drag changes the live anchor without creating another point.
    CHECK_TRUE(pointer(down, split[1].x, split[1].y, 0, true));
    CHECK_TRUE(pointer(move, 69.0f, 33.0f, 0, true));
    const auto live = points();
    CHECK_TRUE(live.size() == 5u && close(live[1].x, 69.0f) && close(live[1].y, 33.0f));
    CHECK_TRUE(pointer(up, 69.0f, 33.0f, 0, true));
    CHECK_TRUE(tap(live[1].x, live[1].y, aero::KeyMod_Ctrl));
    CHECK_TRUE(points().size() == 4u);
    CHECK_TRUE(session.ExecuteCommand("undo"));
    CHECK_TRUE(points().size() == 5u && close(points()[1].x, 69.0f));
    CHECK_TRUE(tap(points()[1].x, points()[1].y)); // Explicitly select the restored point.
    CHECK_TRUE(session.ExecuteCommand("motion_point_delete"));
    CHECK_TRUE(points().size() == 4u);
    CHECK_TRUE(session.ExecuteCommand("undo") && points().size() == 5u);
    CHECK_TRUE(session.ExecuteCommand("redo") && points().size() == 4u);

    // Plain Pen clicks on an existing segment also insert in place.
    CHECK_TRUE(tap(60.0f, 108.0f));
    const auto edgeSplit = points();
    CHECK_TRUE(edgeSplit.size() == 5u && close(edgeSplit[3].x, 60.0f) && close(edgeSplit[3].y, 108.0f));
    CHECK_TRUE(session.ExecuteCommand("undo") && points().size() == 4u);

    // Pen Alt-click toggles a corner/smooth anchor. S and C point actions
    // explicitly set the same states. Alt-drag pulls handles without moving it.
    CHECK_TRUE(tap(d.x, d.y, aero::KeyMod_Alt));
    CHECK_TRUE(hasTangents(points().back()));
    CHECK_TRUE(tap(d.x, d.y, aero::KeyMod_Alt));
    CHECK_TRUE((points().back().flags & 7u) == 0u);
    CHECK_TRUE(tap(d.x, d.y));
    CHECK_TRUE(session.ExecuteCommand("motion_point_smooth") && hasTangents(points().back()));
    CHECK_TRUE(session.ExecuteCommand("motion_point_corner") && (points().back().flags & 7u) == 0u);
    CHECK_TRUE(drag(d.x, d.y, 43.0f, 94.0f, aero::KeyMod_Alt));
    const auto curved = points().back();
    CHECK_TRUE(close(curved.x, d.x) && close(curved.y, d.y) && hasTangents(curved));
    CHECK_TRUE(close(curved.in_x, -curved.out_x) && close(curved.in_y, -curved.out_y));

    const float handleX = curved.x + curved.out_x;
    const float handleY = curved.y + curved.out_y;
    CHECK_TRUE(drag(handleX, handleY, handleX + 10.0f, handleY + 12.0f, aero::KeyMod_Alt));
    const auto detached = points().back();
    CHECK_TRUE(close(detached.x, d.x) && close(detached.y, d.y) &&
               close(detached.in_x, curved.in_x) && close(detached.in_y, curved.in_y));
    CHECK_TRUE((detached.flags & 7u) == 4u &&
               (!close(detached.out_x, curved.out_x) || !close(detached.out_y, curved.out_y)));

    // A still enters direct point edit and can move an existing anchor.
    CHECK_TRUE(setTool("points"));
    CHECK_TRUE(drag(c.x, c.y, 115.0f, 112.0f));
    CHECK_TRUE(points().size() == 4u && close(points()[2].x, 115.0f) && close(points()[2].y, 112.0f));

    // With the original path still selected, one blank pointer-down must
    // begin a new draft, including tangent drag on that very first vertex.
    CHECK_TRUE(session.MotionEditor().SelectedNodeIndex() == 1u && setTool("pen"));
    CHECK_TRUE(pointer(down, 365.0f, 245.0f, 0, false));
    CHECK_TRUE(pointer(move, 398.0f, 221.0f, 0, false));
    CHECK_TRUE(pointer(up, 398.0f, 221.0f, 0, false));
    CHECK_TRUE(tap(455.0f, 252.0f, 0, false) && tap(405.0f, 328.0f, 0, false));
    CHECK_TRUE(session.MotionEditor().GetSummary().nodeCount == 2u);
    CHECK_TRUE(tap(365.0f, 245.0f, 0, false));
    CHECK_TRUE(session.MotionEditor().GetSummary().nodeCount == 3u);
    const auto blankDraft = session.MotionEditor().GetVectorPoints(session.MotionEditor().SelectedNodeIndex());
    CHECK_TRUE(blankDraft.size() == 3u && hasTangents(blankDraft.front()));
    CHECK_TRUE(close(blankDraft.front().out_x, 33.0f, 1.0f) && close(blankDraft.front().out_y, -24.0f, 1.0f));
    // Closed-path completion immediately edits the new shape, without A.
    CHECK_TRUE(hover(365.0f,245.0f,false) && session.CurrentCursorShape() == StudioCursorShape::PathAnchor);
    CHECK_TRUE(pointer(down, 455.0f, 252.0f, 0, false));
    CHECK_TRUE(pointer(move, 471.0f, 266.0f, 0, false));
    CHECK_TRUE(pointer(up, 471.0f, 266.0f, 0, false));
    const auto editedClosed = session.MotionEditor().GetVectorPoints(session.MotionEditor().SelectedNodeIndex());
    CHECK_TRUE(editedClosed.size() == 3u &&
        (!close(editedClosed[1].x, blankDraft[1].x) || !close(editedClosed[1].y, blankDraft[1].y)));
    CHECK_TRUE(session.ExecuteCommand("undo") && session.MotionEditor().GetSummary().nodeCount == 3u);
    CHECK_TRUE(points().size() == 4u && close(points()[2].x, 115.0f));
    CHECK_TRUE(session.ExecuteCommand("undo") && session.MotionEditor().GetSummary().nodeCount == 2u);

    // Shift can force a new open contour directly atop an existing anchor.
    CHECK_TRUE(setTool("select") && tap(60.0f, 65.0f));
    CHECK_TRUE(session.MotionEditor().SelectedNodeIndex() == 1u && setTool("pen"));
    const auto oldAnchor = points().front();
    CHECK_TRUE(tap(oldAnchor.x, oldAnchor.y, aero::KeyMod_Shift));
    CHECK_TRUE(tap(391.0f, 271.0f, 0, false));
    CHECK_TRUE(host.InputRouter().SetFocus(viewportId));
    (void)host.InputRouter().DispatchKey(aero::KeyCode::Enter, true);
    (void)host.InputRouter().DispatchKey(aero::KeyCode::Enter, false);
    session.StepFrame(1.0f/60.0f);
    CHECK_TRUE(session.MotionEditor().GetSummary().nodeCount == 3u);
    const auto openIdx = session.MotionEditor().SelectedNodeIndex();
    CHECK_TRUE(openIdx != 1u && session.MotionEditor().GetVectorPoints(openIdx).size() == 2u);
    CHECK_TRUE(hover(391.0f,271.0f,false) && session.CurrentCursorShape() == StudioCursorShape::PathAnchor);
    // Plain click on the open path midpoint must not insert (Points tool, not Smart Pen).
    const float openStartX = m.m00*oldAnchor.x + m.m01*oldAnchor.y + m.tx;
    const float openStartY = m.m10*oldAnchor.x + m.m11*oldAnchor.y + m.ty;
    CHECK_TRUE(tap((openStartX + 391.0f)*0.5f, (openStartY + 271.0f)*0.5f, 0, false));
    CHECK_TRUE(session.MotionEditor().GetVectorPoints(openIdx).size() == 2u);
    CHECK_TRUE(points().size() == 4u && close(points().front().x, oldAnchor.x));
    CHECK_TRUE(session.ExecuteCommand("undo") && session.MotionEditor().GetSummary().nodeCount == 2u);

    // With no selected path P starts a new contour. Closing on the first
    // anchor creates exactly one shape without changing the original asset.
    CHECK_TRUE(setTool("select"));
    CHECK_TRUE(tap(365.0f, 245.0f, 0, false));
    CHECK_TRUE(session.MotionEditor().SelectedNodeIndex() == MOTION_EDITOR_INVALID_INDEX);
    CHECK_TRUE(setTool("pen"));
    CHECK_TRUE(tap(365.0f, 245.0f, 0, false) && tap(455.0f, 252.0f, 0, false) && tap(405.0f, 328.0f, 0, false));
    CHECK_TRUE(session.MotionEditor().GetSummary().nodeCount == 2u);
    CHECK_TRUE(tap(365.0f, 245.0f, 0, false));
    CHECK_TRUE(session.MotionEditor().GetSummary().nodeCount == 3u);
    CHECK_TRUE(session.ExecuteCommand("undo") && session.MotionEditor().GetSummary().nodeCount == 2u);
    CHECK_TRUE(session.ExecuteCommand("redo") && session.MotionEditor().GetSummary().nodeCount == 3u);

    CHECK_TRUE(session.ExecuteCommand("motion_save"));
    MotionDocumentOwner saved;
    CHECK_TRUE(DecodeAmobFromFile(scene, saved, &error));
    const auto& savedDoc = saved.View();
    CHECK_TRUE(savedDoc.nodes.size() == 3u && savedDoc.paths.size() == 2u);
    CHECK_TRUE(savedDoc.nodes[1].kind == MotionNodeKind::Shape &&
               savedDoc.ResolveString(savedDoc.nodes[1].name) == "Original Vector");
    CHECK_TRUE(close(savedDoc.nodes[1].x, shape.x) && close(savedDoc.nodes[1].y, shape.y) &&
               close(savedDoc.nodes[1].rotationRad, shape.rotationRad) &&
               close(savedDoc.nodes[1].scaleX, shape.scaleX) && close(savedDoc.nodes[1].scaleY, shape.scaleY));
    CHECK_TRUE(savedDoc.paints[savedDoc.nodes[1].paintsRange.offset].solidArgb == paint.solidArgb);
    CHECK_TRUE(savedDoc.paths[0].closed == 1u && savedDoc.paths[0].verticesRange.count == 4u &&
               savedDoc.paths[1].closed == 1u && savedDoc.paths[1].verticesRange.count == 3u);

    EditorCommandPayload animate{}, scrub{};
    animate.textPayload = "animate";
    CHECK_TRUE(session.ExecuteCommand("motion_set_stage_mode",animate));
    CHECK_TRUE(session.ExecuteCommand("motion_select_node",select));
    scrub.SetExtraDouble("timeSec",1.0);
    CHECK_TRUE(session.ExecuteCommand("motion_scrub",scrub) && setTool("points"));
    const auto& editor = session.MotionEditor();
    const auto base = points();
    CHECK_TRUE(base.size() == 4u && hasTangents(base[0]));
    const auto fillPixels = [&] {
        const auto& rgba = session.LastMotionTearOffRgba();
        std::size_t count = 0u;
        for (std::size_t i=0u; i+3u<rgba.size(); i+=4u)
            count += rgba[i]==0x4bu && rgba[i+1u]==0x89u && rgba[i+2u]==0xcdu;
        return count;
    };
    const float nextX = base[0].x+18.0f, nextY = base[0].y+12.0f;
    CHECK_TRUE(pointer(down,base[0].x,base[0].y,0,true));
    const auto restFill = fillPixels();
    CHECK_TRUE(restFill > 200u);
    std::vector<std::uint8_t> beforeDrag, duringDrag, afterCancel;
    CHECK_TRUE(editor.ExportAmobBytes(beforeDrag, nullptr));
    CHECK_TRUE(pointer(move,nextX,nextY,0,true));
    const auto movedFill = fillPixels();
    const auto difference = [](std::size_t a, std::size_t b) { return a > b ? a-b : b-a; };
    CHECK_TRUE(difference(restFill,movedFill) > 40u); // Artwork changes before mouse-up, not only the handles.
    CHECK_TRUE(editor.ExportAmobBytes(duringDrag, nullptr) && duringDrag == beforeDrag);
    CHECK_TRUE(session.ExecuteCommand("motion_point_cancel") && pointer(up,nextX,nextY,0,true));
    CHECK_TRUE(editor.ExportAmobBytes(afterCancel, nullptr) && afterCancel == beforeDrag);
    CHECK_TRUE(difference(restFill,fillPixels()) < difference(restFill,movedFill)/2u);
    CHECK_TRUE(drag(base[0].x,base[0].y,nextX,nextY));
    CHECK_TRUE(difference(fillPixels(),movedFill) < difference(restFill,movedFill)/2u);
    const auto first = editor.SampleVectorPoints(1u);
    CHECK_TRUE(first.size() == 4u && close(first[0].x,base[0].x+18.0f) && close(points()[0].x,base[0].x));
    CHECK_TRUE(session.ExecuteCommand("undo") && close(editor.SampleVectorPoints(1u)[0].x,base[0].x));
    CHECK_TRUE(session.ExecuteCommand("redo") && close(editor.SampleVectorPoints(1u)[0].x,base[0].x+18.0f));
    CHECK_TRUE(tap(first[0].x,first[0].y)); // Undo/redo clears the point selection; reveal its handles again.
    CHECK_TRUE(drag(first[0].x+first[0].out_x,first[0].y+first[0].out_y,
        first[0].x+first[0].out_x+14.0f,first[0].y+first[0].out_y+10.0f));
    CHECK_TRUE(drag(base[1].x,base[1].y,base[1].x+12.0f,base[1].y-10.0f));
    const auto endpoint = editor.SampleVectorPoints(1u);
    CHECK_TRUE(close(endpoint[0].out_x,base[0].out_x+14.0f) &&
        close(endpoint[0].x,base[0].x+18.0f) && close(endpoint[1].x,base[1].x+12.0f));
    CHECK_TRUE(!session.ExecuteCommand("motion_point_delete"));
    CHECK_TRUE(close(points()[0].out_x,base[0].out_x) && close(points()[1].x,base[1].x));
    scrub.SetExtraDouble("timeSec",0.5);
    CHECK_TRUE(session.ExecuteCommand("motion_scrub",scrub));
    const auto half = editor.SampleVectorPoints(1u);
    CHECK_TRUE(close(half[0].x,base[0].x+9.0f) && close(half[1].x,base[1].x+6.0f) &&
        close(half[0].out_x,base[0].out_x+7.0f));
    CHECK_TRUE(session.ExecuteCommand("motion_save"));
    auto keyed = std::make_shared<MotionDocumentOwner>();
    CHECK_TRUE(DecodeAmobFromFile(scene,*keyed,&error));
    CHECK_TRUE(keyed->View().tracks.size() == 6u && keyed->View().keyFrames.size() == 12u);
    CHECK_TRUE(close(keyed->View().pathVertices[0].x,base[0].x));
    CHECK_TRUE(close(keyed->View().pathVertices[1].x,base[1].x));

    // Standalone runtime MotionScene must display the deformed saved asset, not a viewport overlay.
    aero::VisualWorld world;
    const auto sceneNode = aero::motion::CreateMotionSceneNode(world);
    world.SetRoot(sceneNode);
    world.SetSize(sceneNode,540.0f,380.0f);
    CHECK_TRUE(aero::motion::SetMotionDocument(world, sceneNode,keyed));
    world.UpdateLayout(540.0f,380.0f);
    aero::VisualRenderAdapter adapter;
    aero::PagedRenderTree tree;
    const auto render = [&](float time, std::vector<std::uint8_t>& rgba) {
        if (!aero::motion::PlayMotionClip(world, sceneNode,0u,time)) return false;
        auto* rt = aero::motion::MotionRuntimeIfCreated(world);
        if (!rt) return false;
        (void)rt->StepDeterministic(0.0f);
        tree.SetUseGpuVectorStencil(true);
        (void)adapter.BuildPagedRenderTree(world,nullptr,tree);
        aero::SoftwareRasterizer::RasterizeTreeToRgba8(tree,540u,380u,rgba,aero::Color{0,0,0,0});
        return rgba.size() == 540u*380u*4u;
    };
    std::vector<std::uint8_t> startPixels, midPixels, endPixels;
    CHECK_TRUE(render(0.0f,startPixels) && render(0.5f,midPixels) && render(1.0f,endPixels));
    CHECK_TRUE(startPixels != midPixels && midPixels != endPixels);
    return 0;
}

int TestMotionVectorAppearanceKeys() {
    using namespace aero;
    using namespace aero::motion;
    using namespace aero_studio;
    const ScopedTempDir project("motion_vector_appearance");
    const auto path = project.path / "ColorSample.amob";
    MotionDocumentBuilder b;
    MotionArtboardDef ab{};
    ab.name = b.InternString("Board");
    ab.width = ab.height = 64;
    ab.nodesRange = {0u, 2u};
    ab.clipsRange = {0u, 1u};
    b.artboards.push_back(ab);
    b.nodes.resize(2u);
    b.nodes[0].name = b.InternString("Root");
    b.nodes[0].childrenRange = {0u,1u};
    b.u32Indices = {1u};
    auto& shape = b.nodes[1];
    shape.name = b.InternString("Shape");
    shape.kind = MotionNodeKind::Shape;
    shape.parentNodeIdx = 0u;
    shape.x = shape.y = 32.0f;
    shape.pathsRange = {0u,1u};
    shape.paintsRange = {0u,2u};
    MotionPathDef rectangle{};
    rectangle.kind = MotionPathKind::Rectangle;
    rectangle.width = rectangle.height = 24.0f;
    b.paths.push_back(rectangle);
    MotionPaintDef p{};
    p.style = MotionPaintStyle::Solid;
    p.solidArgb = 0xff00ff00u;
    b.paints.push_back(p);
    p.isStroke = 1u;
    p.solidArgb = 0xffffffffu;
    p.strokeThickness = 2.0f;
    b.paints.push_back(p);
    MotionClipDef clip{};
    clip.name = b.InternString("Appearance");
    b.clips.push_back(clip);
    std::vector<std::uint8_t> bytes;
    std::string error;
    CHECK_TRUE(b.BuildAmobBytes(bytes, &error));
    {
        std::ofstream out(path,std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        CHECK_TRUE(out.good());
    }
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.autoSpawnEngineDaemon = false;
#if defined(_WIN32)
    cfg.uiBackend = RequestedBackend::D3D11;
#else
    cfg.uiBackend = RequestedBackend::Software;
#endif
    cfg.preferencesPathOverride = project.path / "PaintPrefs";
    StudioWorkbenchSession session(cfg);
    CHECK_TRUE(session.InitializeUI(&error) && session.OpenProject(project.path,&error));
    EditorCommandPayload open{}, select{}, mode{};
    open.assetPath = "ColorSample.amob";
    select.SetExtraInt("nodeIndex",1);
    CHECK_TRUE(session.ExecuteCommand("motion_open",open) && session.ExecuteCommand("motion_select_node",select));
    mode.textPayload = "design";
    CHECK_TRUE(session.ExecuteCommand("motion_set_stage_mode",mode));
    const auto color = [&](const char* prop, double r, double g, double blue) {
        EditorCommandPayload q{};
        q.propPath = prop;
        q.SetExtraDouble("colorR",r); q.SetExtraDouble("colorG",g);
        q.SetExtraDouble("colorB",blue); q.SetExtraDouble("colorA",1.0);
        return session.ExecuteCommand("commit_prop",q);
    };
    const auto seek = [&](double t) {
        EditorCommandPayload q{}; q.SetExtraDouble("timeSec",t);
        return session.ExecuteCommand("motion_scrub",q);
    };
    auto& editor = session.MotionEditor();
    CHECK_TRUE(color("MotionPaint/FillColor",1,0,0));
    CHECK_TRUE(editor.GetVectorAppearance(1u,false).fillArgb == 0xffff0000u && editor.GetClipTracks(0).empty());
    CHECK_TRUE(session.ExecuteCommand("undo") && editor.GetVectorAppearance(1u,false).fillArgb == 0xff00ff00u);
    CHECK_TRUE(session.ExecuteCommand("redo") && editor.GetVectorAppearance(1u,false).fillArgb == 0xffff0000u);
    mode.textPayload = "animate";
    CHECK_TRUE(session.ExecuteCommand("motion_set_stage_mode",mode) && seek(1));
    CHECK_TRUE(color("MotionPaint/FillColor",0,0,1));
    CHECK_TRUE(session.ExecuteCommand("undo") && editor.GetClipTracks(0).empty());
    CHECK_TRUE(session.ExecuteCommand("redo") && editor.GetClipTracks(0).size() == 1u);
    CHECK_TRUE(seek(1) && color("MotionPaint/StrokeColor",1,1,0));
    EditorCommandPayload width{};
    width.propPath = "MotionPaint/StrokeWidth";
    width.floatVal = 10.0f;
    CHECK_TRUE(session.ExecuteCommand("commit_prop",width));
    width.floatVal = 14.0f;
    CHECK_TRUE(session.ExecuteCommand("commit_prop",width));
    const auto tracks = editor.GetClipTracks(0u);
    CHECK_TRUE(tracks.size() == 3u);
    for (const auto& track : tracks) CHECK_TRUE(editor.GetTrackKeyframes(track.globalIndex).size() == 2u);
    CHECK_TRUE(seek(0.5));
    const auto midway = editor.GetVectorAppearance(1u,true);
    CHECK_TRUE(midway.fillArgb == UnifiedMotionRuntime::LerpColorRgba(0xffff0000u,0xff0000ffu,0.5f));
    CHECK_TRUE(midway.strokeArgb == UnifiedMotionRuntime::LerpColorRgba(0xffffffffu,0xffffff00u,0.5f));
    CHECK_TRUE(std::fabs(midway.strokeWidth-8.0f) < 1e-3f);
    CHECK_TRUE(session.ExecuteCommand("motion_save"));
    auto saved = std::make_shared<MotionDocumentOwner>();
    CHECK_TRUE(DecodeAmobFromFile(path,*saved,&error) && saved->View().tracks.size() == 3u);
    VisualWorld world;
    const auto id = aero::motion::CreateMotionSceneNode(world);
    world.SetRoot(id);
    world.SetSize(id,64.0f,64.0f);
    CHECK_TRUE(aero::motion::SetMotionDocument(world, id,saved));
    world.UpdateLayout(64.0f,64.0f);
    PagedRenderTree tree;
    VisualRenderAdapter adapter;
    std::vector<std::uint8_t> rgba;
    const auto render = [&](float seconds) {
        if (!aero::motion::PlayMotionClip(world, id,0u,seconds)) return false;
        if (auto* rt = aero::motion::MotionRuntimeIfCreated(world)) (void)rt->StepDeterministic(0.0f);
        tree.SetUseGpuVectorStencil(true);
        (void)adapter.BuildPagedRenderTree(world,nullptr,tree);
        SoftwareRasterizer::RasterizeTreeToRgba8(tree,64u,64u,rgba,Color{0,0,0,0});
        return rgba.size() == 64u*64u*4u;
    };
    const auto px = [&](std::size_t x, std::size_t channel) { return rgba[(32u*64u+x)*4u+channel]; };
    CHECK_TRUE(render(0.0f) && px(32,0) > 240u && px(32,2) < 10u && px(15,3) < 20u);
    CHECK_TRUE(render(1.0f) && px(32,2) > 240u && px(32,0) < 10u);
    CHECK_TRUE(px(15,0) > 200u && px(15,1) > 200u && px(15,2) < 20u);
    // Use the visible Curve button and pointer routing, not a second animation data model.
    auto& host = session.AppHost();
    const auto rootObj = host.RootScriptObject();
    const auto getNode = [&](const char* field) {
        UnifiedValue value{}, native{};
        NativeHandle handle{};
        if (!host.ReadScriptMember(rootObj, field, value)) return VisualNodeId{};
        const auto* object = std::get_if<ObjectRef>(&value);
        if (!object || !object->valid() ||
            !host.ReadScriptMember(*object, "__nativeHandle", native) || !native.tryGetNativeHandle(handle)) return VisualNodeId{};
        return host.World().ResolveHandle(handle);
    };
    const auto box = [&](VisualNodeId node, VisualLayoutRectQuery q) { return host.World().GetLayoutRectScalar(node,q); };
    for (int i = 0; i < 3; ++i) session.StepFrame(1.0f/60.0f);
    const auto button = getNode("_btnAnimDopeCurve");
    CHECK_TRUE(button.IsValid() && box(button,VisualLayoutRectQuery::ViewportWidth) > 4.0f);
    host.InjectClick(box(button,VisualLayoutRectQuery::ViewportX) + box(button,VisualLayoutRectQuery::ViewportWidth)*0.5f,
        box(button,VisualLayoutRectQuery::ViewportY) + box(button,VisualLayoutRectQuery::ViewportHeight)*0.5f, PointerButton::Left);
    session.StepFrame(1.0f/60.0f);
    UnifiedValue graphMode{};
    bool isCurve = false;
    CHECK_TRUE(host.ReadScriptMember(rootObj,"_animCurveView",graphMode) && graphMode.tryGetBool(isCurve) && isCurve);
    const auto graph = getNode("_a2CurveCanvas");
    CHECK_TRUE(graph.IsValid());
    const float plotW = box(graph,VisualLayoutRectQuery::ViewportWidth)-60.0f;
    const float plotH = box(graph,VisualLayoutRectQuery::ViewportHeight)-36.0f;
    CHECK_TRUE(plotW > 30.0f && plotH > 16.0f);
    const auto graphPoint = [&](float x, float y) {
        return Point{box(graph,VisualLayoutRectQuery::ViewportX)+44.0f+x*plotW,
                     box(graph,VisualLayoutRectQuery::ViewportY)+14.0f+y*plotH};
    };
    const auto widthTrack = [&]() {
        for (const auto& t : editor.GetClipTracks(0u)) {
            if (t.propTarget == static_cast<std::uint16_t>(MotionPropTarget::StrokeWidth)) return t;
        }
        return MotionTrackView{};
    };
    const auto curveKeys = [&]() { return editor.GetTrackKeyframes(widthTrack().globalIndex); };
    auto& router = host.InputRouter();
    const Point start = graphPoint(0.5f, 0.5f);
    (void)router.DispatchPointerMove(start, KeyMod_Shift);
    (void)router.DispatchPointerDown(start, PointerButton::Left, KeyMod_Shift);
    (void)router.DispatchPointerUp(start, PointerButton::Left, KeyMod_Shift);
    session.StepFrame(1.0f/60.0f);
    CHECK_TRUE(curveKeys().size() == 3u && std::fabs(curveKeys()[1].timeSec-0.5f) < 0.03f);
    (void)router.DispatchPointerDown(start, PointerButton::Left);
    const Point drag = graphPoint(0.625f, 0.38f);
    (void)router.DispatchPointerMove(drag);
    (void)router.DispatchPointerUp(drag, PointerButton::Left);
    session.StepFrame(1.0f/60.0f);
    CHECK_TRUE(curveKeys().size() == 3u && std::fabs(curveKeys()[1].timeSec-0.625f) < 0.03f && curveKeys()[1].scalarValue > 9.0f);
    CHECK_TRUE(session.ExecuteCommand("undo") && std::fabs(curveKeys()[1].timeSec-0.5f) < 0.03f);
    CHECK_TRUE(session.ExecuteCommand("redo") && std::fabs(curveKeys()[1].timeSec-0.625f) < 0.03f);
    EditorCommandPayload curve{};
    curve.SetExtraInt("clipIndex", 0);
    curve.SetExtraInt("trackIndex", widthTrack().localIndex);
    curve.SetExtraInt("keyIndex", 0);
    curve.SetExtraDouble("time", 0);
    curve.SetExtraDouble("value", 2);
    curve.SetExtraString("interp", "Bezier");
    curve.SetExtraDouble("outTx", 0.22);
    curve.SetExtraDouble("outTy", 0.75);
    CHECK_TRUE(session.ExecuteCommand("motion_edit_value_curve",curve));
    CHECK_TRUE(curveKeys()[0].interpKind == 2u && std::fabs(curveKeys()[0].p1-0.75f) < 1e-3f);
    curve.SetExtraDouble("time", 1.0);
    CHECK_TRUE(!session.ExecuteCommand("motion_edit_value_curve",curve));
    curve.SetExtraBool("remove", true);
    curve.SetExtraInt("keyIndex", 1);
    CHECK_TRUE(session.ExecuteCommand("motion_edit_value_curve",curve) && curveKeys().size() == 2u);
    CHECK_TRUE(session.ExecuteCommand("undo") && curveKeys().size() == 3u);
    CHECK_TRUE(session.ExecuteCommand("motion_save"));
    MotionDocumentOwner savedCurves;
    CHECK_TRUE(DecodeAmobFromFile(path,savedCurves,&error) && savedCurves.View().keyFrames.size() == 7u);

    return 0;
}

int TestMotionVectorEvaluatedPicking() {
    using namespace aero::motion;
    using namespace aero_studio;
    MotionDocumentBuilder doc;
    MotionArtboardDef board{};
    board.name = doc.InternString("Animated vector picking");
    board.width = board.height = 100.0f;
    board.nodesRange = {0u, 2u};
    board.clipsRange = {0u, 1u};
    doc.artboards.push_back(board);

    MotionNodeDef root{};
    root.name = doc.InternString("Root");
    root.childrenRange = {0u, 1u};
    doc.nodes.push_back(root);
    doc.u32Indices.push_back(1u);

    MotionNodeDef shape{};
    shape.name = doc.InternString("Animated shape");
    shape.kind = MotionNodeKind::Shape;
    shape.parentNodeIdx = 0u;
    shape.pathsRange = {0u, 1u};
    shape.paintsRange = {0u, 1u};
    doc.nodes.push_back(shape);
    MotionPathDef path{};
    path.kind = MotionPathKind::Points;
    path.closed = 1u;
    path.verticesRange = {0u, 4u};
    doc.paths.push_back(path);
    MotionPaintDef fill{};
    fill.style = MotionPaintStyle::Solid;
    fill.solidArgb = 0xff4488ccu;
    doc.paints.push_back(fill);
    MotionClipDef clip{};
    clip.name = doc.InternString("Shift all four vertices");
    clip.durationSec = 1.0f;
    clip.tracksRange = {0u, 4u};
    doc.clips.push_back(clip);

    for (std::uint32_t i = 0; i < 4u; ++i) {
        MotionPathVertexDef point{};
        point.x = (i == 0u || i == 3u) ? 10.0f : 30.0f;
        point.y = i < 2u ? 10.0f : 30.0f;
        doc.pathVertices.push_back(point);
        MotionTrackDef track{};
        track.targetNodeIdx = 1u;
        track.propTarget = MotionPropTarget::VertexX;
        track.flags = PackVertexAnimationAddress(0u, i, 0u);
        track.keyFramesRange = {i * 2u, 2u};
        doc.tracks.push_back(track);
        MotionKeyFrameDef frame{};
        doc.keyFrames.push_back(frame);
        frame.timeSec = 1.0f;
        frame.scalarValue = 25.0f;
        doc.keyFrames.push_back(frame);
    }

    std::vector<std::uint8_t> bytes;
    std::string error;
    CHECK_TRUE(doc.BuildAmobBytes(bytes, &error));
    EditorTransactionBus transactions;
    MotionAuthoringController editor(transactions);
    CHECK_TRUE(editor.LoadAmobBytes(bytes.data(), bytes.size(), 0u, 0u, &error));
    MotionAuthoringController::MotionVectorCanvasBounds bounds{};
    const auto close = [](float a, float b) { return std::fabs(a - b) < 0.01f; };
    CHECK_TRUE(editor.ScrubActiveClip(0.0f));
    CHECK_TRUE(editor.GetVectorCanvasBounds(1u, bounds));
    CHECK_TRUE(close(bounds.left, 10.0f) && close(bounds.right, 30.0f));
    CHECK_TRUE(editor.PickVectorNodeAtArtboardPoint(20.0f, 20.0f, 0.0f) == 1u);
    CHECK_TRUE(editor.PickVectorNodeAtArtboardPoint(45.0f, 20.0f, 0.0f) == kMotionInvalidIndex);
    CHECK_TRUE(editor.ScrubActiveClip(1.0f));
    CHECK_TRUE(editor.GetVectorCanvasBounds(1u, bounds));
    CHECK_TRUE(close(bounds.left, 35.0f) && close(bounds.right, 55.0f));
    CHECK_TRUE(editor.PickVectorNodeAtArtboardPoint(20.0f, 20.0f, 0.0f) == kMotionInvalidIndex);
    CHECK_TRUE(editor.PickVectorNodeAtArtboardPoint(45.0f, 20.0f, 0.0f) == 1u);
    return 0;
}

#include "MotionShapeListenerE2E.inl"
#include "MotionVectorPickingParityTest.inl"
#include "MotionAdvancedAuthoringTest.inl"
#include "MotionNestedMasksRemapTest.inl"
#include "MotionStudioDeliveryFixture.inl"
#include "MotionSolidMaskTest.inl"
#include "MotionSvgPaintedMasksTest.inl"
#include "MotionEditableTextTest.inl"
#include "MotionMultiTrackCurveTest.inl"
#include "MotionAdvancedImportTest.inl"

int TestMotionVectorMask() {
    using namespace aero;
    using namespace aero::motion;
    using namespace aero_studio;
    MotionDocumentBuilder b;
    MotionArtboardDef ab{};
    ab.name = b.InternString("Vector mask");
    ab.width = ab.height = 64.0f;
    ab.nodesRange = {0u, 3u};
    ab.clipsRange = {0u, 1u};
    b.artboards.push_back(ab);
    MotionNodeDef root{};
    root.name = b.InternString("Root");
    b.nodes.push_back(root);
    MotionNodeDef source{};
    source.kind = MotionNodeKind::Shape;
    source.name = b.InternString("Window");
    source.parentNodeIdx = 0u;
    source.sourceObjectId = 1u;
    source.x = 20.0f;
    source.y = 32.0f;
    source.opacity = 0.0f; // Do not draw its own artwork; its closed geometry still clips.
    source.pathsRange = {0u, 1u};
    b.nodes.push_back(source);
    MotionNodeDef target{};
    target.kind = MotionNodeKind::Shape;
    target.name = b.InternString("Fill");
    target.parentNodeIdx = 0u;
    target.sourceObjectId = 2u;
    target.x = target.y = 32.0f;
    target.pathsRange = {1u, 1u};
    target.paintsRange = {0u, 1u};
    b.nodes.push_back(target);
    MotionPathDef path{};
    path.kind = MotionPathKind::Rectangle;
    path.width = path.height = 20.0f;
    b.paths.push_back(path);
    path.width = path.height = 60.0f;
    b.paths.push_back(path);
    MotionPaintDef paint{};
    paint.style = MotionPaintStyle::Solid;
    paint.solidArgb = 0xffff2222u;
    b.paints.push_back(paint);
    MotionClipDef clip{};
    clip.name = b.InternString("Slide Mask");
    clip.tracksRange = {0u, 1u};
    b.clips.push_back(clip);
    MotionTrackDef track{};
    track.targetNodeIdx = 1u;
    track.propTarget = MotionPropTarget::X;
    track.keyFramesRange = {0u, 2u};
    b.tracks.push_back(track);
    MotionKeyFrameDef frame{};
    frame.scalarValue = 20.0f;
    b.keyFrames.push_back(frame);
    frame.timeSec = 1.0f;
    frame.scalarValue = 44.0f;
    b.keyFrames.push_back(frame);

    std::vector<std::uint8_t> bytes;
    std::string err;
    CHECK_TRUE(b.BuildAmobBytes(bytes, &err));
    EditorTransactionBus bus;
    MotionAuthoringController editor(bus);
    CHECK_TRUE(editor.LoadAmobBytes(bytes.data(), bytes.size(), 0u, 0u, &err));
    CHECK_TRUE(editor.CanUseAsVectorMask(1));
    CHECK_TRUE(!editor.SetVectorMask(1, 1));
    CHECK_TRUE(editor.SetVectorMask(2, 1));
    CHECK_TRUE(editor.HasVectorMasks());
    CHECK_TRUE(editor.ExportAmobBytes(bytes, &err));
    auto readDoc = std::make_shared<MotionDocumentOwner>();
    CHECK_TRUE(DecodeAmobOwned(bytes.data(), bytes.size(), *readDoc, &err));
    CHECK_TRUE(readDoc->View().nodes[2].clipsRange.count == 1);
    CHECK_TRUE(readDoc->View().clipRefs[0].sourceNodeIdx == 1);

    // Render the same command stream used by editor preview.
    VisualWorld world;
    const auto id = aero::motion::CreateMotionSceneNode(world);
    world.SetRoot(id);
    world.SetSize(id, 64.0f, 64.0f);
    CHECK_TRUE(aero::motion::SetMotionDocument(world, id, readDoc));
    world.UpdateLayout(64.0f, 64.0f);
    PagedRenderTree tree;
    VisualRenderAdapter adapter;
    std::vector<std::uint8_t> rgba;
    const auto sample = [&](float seconds) {
        if (!aero::motion::PlayMotionClip(world, id, 0u, seconds)) return false;
        if (auto* rt = aero::motion::MotionRuntimeIfCreated(world)) (void)rt->StepDeterministic(0.0f);
        tree.SetUseGpuVectorStencil(true);
        (void)adapter.BuildPagedRenderTree(world, nullptr, tree);
        SoftwareRasterizer::RasterizeTreeToRgba8(tree, 64u, 64u, rgba, Color{0, 0, 0, 0});
        return rgba.size() == 64u * 64u * 4u;
    };
    const auto red = [&](std::uint32_t x) { return rgba[(32u * 64u + x) * 4u]; };
    CHECK_TRUE(sample(0.0f));
    CHECK_TRUE(red(20) > 200u && red(44) < 20u);
    CHECK_TRUE(sample(1.0f));
    CHECK_TRUE(red(20) < 20u && red(44) > 200u);
    // The viewport picker must use the same animated clipping geometry as rendering.
    CHECK_TRUE(editor.ScrubActiveClip(0.0f));
    CHECK_TRUE(editor.PickVectorNodeAtArtboardPoint(20.0f, 32.0f, 0.0f) == 2u);
    CHECK_TRUE(editor.PickVectorNodeAtArtboardPoint(44.0f, 32.0f, 0.0f) == kMotionInvalidIndex);
    CHECK_TRUE(editor.ScrubActiveClip(1.0f));
    CHECK_TRUE(editor.PickVectorNodeAtArtboardPoint(20.0f, 32.0f, 0.0f) == kMotionInvalidIndex);
    CHECK_TRUE(editor.PickVectorNodeAtArtboardPoint(44.0f, 32.0f, 0.0f) == 2u);
    CHECK_TRUE(editor.SetVectorMask(2, kMotionInvalidIndex));
    CHECK_TRUE(!editor.HasVectorMasks());
    return 0;
}

int TestProjectSwitchOverlay() {
    using namespace aero_studio;
    const ScopedTempDir first("project_switch_first");
    const ScopedTempDir second("project_switch_second");
    const ScopedTempDir invalid("project_switch_invalid");
    ProjectHubService hub;
    std::filesystem::path manifest;
    std::string error;
    CHECK_TRUE(hub.CreateProjectFromTemplate(first.path, "Before Switch", TemplateKind::Platformer2D, &manifest, &error));
    CHECK_TRUE(hub.CreateProjectFromTemplate(second.path, "After Switch", TemplateKind::Platformer2D, &manifest, &error));

    WorkbenchConfig cfg{};
    cfg.headless = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(cfg);
    CHECK_TRUE(session.InitializeUI(&error));
    CHECK_TRUE(session.OpenProject(first.path, &error));
    auto& app = session.AppHost();
    const auto root = app.RootScriptObject();
    const auto visible = [&] (std::string_view method) {
        aero::UnifiedValue value{};
        bool result = false;
        return app.InvokeScriptMethod(root, method, {}, &value) && value.tryGetBool(result) && result;
    };
    CHECK_TRUE(session.ExecuteCommand("open_project_hub"));
    EditorCommandPayload open{};
    open.projectDir = invalid.path.generic_string();
    CHECK_TRUE(session.ExecuteCommand("hub_open_folder", open));
    CHECK_TRUE(visible("IsProjectSwitchOverlayVisible"));
    CHECK_TRUE(std::filesystem::equivalent(session.ProjectSettingsFilePath().parent_path(), first.path));
    CHECK_TRUE(!session.ExecuteCommand("open_project_hub"));
    session.StepFrame(0.016f);
    CHECK_TRUE(!visible("IsProjectSwitchOverlayVisible"));
    CHECK_TRUE(visible("IsProjectHubVisible"));
    CHECK_TRUE(std::filesystem::equivalent(session.ProjectSettingsFilePath().parent_path(), first.path));

    open.projectDir = manifest.generic_string();
    CHECK_TRUE(session.ExecuteCommand("hub_open_recent", open));
    CHECK_TRUE(visible("IsProjectSwitchOverlayVisible"));
    CHECK_TRUE(std::filesystem::equivalent(session.ProjectSettingsFilePath().parent_path(), first.path));
    session.StepFrame(0.016f);
    CHECK_TRUE(std::filesystem::equivalent(session.ProjectSettingsFilePath(), manifest));
    CHECK_TRUE(!session.ActiveScenePath().empty());
    CHECK_TRUE(!visible("IsProjectSwitchOverlayVisible"));
    CHECK_TRUE(!visible("IsProjectHubVisible"));
    return 0;
}

#include "xaml_document_safety_tests.inl"
#include "xaml_sample_data_safety_tests.inl"
#include "xaml_visual_data_panel_tests.inl"
#include "xaml_locale_preview_tests.inl"
#include "xaml_component_properties_tests.inl"
#include "xaml_path_vertex_editing_tests.inl"
#include "xaml_state_transitions_tests.inl"
#include "xaml_track_stage_target_tests.inl"
#include "xaml_transition_authoring_tests.inl"
#include "xaml_storyboard_viewport_tests.inl"
#include "xaml_timeline_draft_tests.inl"
#include "xaml_value_curve_ui_tests.inl"
#include "xaml_animation_authoring_targets_tests.inl"
#include "xaml_item_template_preview_tests.inl"
#include "xaml_inventory_design_equipment_tests.inl"
#include "xaml_transform3d_animation_tests.inl"
#include "xaml_canvas_integrity_tests.inl"
#include "xaml_canvas_a1_tests.inl"
#include "xaml_native_drawing_tools_tests.inl"
#include "xaml_3d_move_tests.inl"
#include "xaml_inspector_gradient_safety_tests.inl"
#include "xaml_scoped_resource_application_tests.inl"
#include "xaml_render_diagnostics_tests.inl"
#include "xaml_live_tree_tests.inl"
#include "xaml_focus_graph_tests.inl"
#include "xaml_interactivity_tests.inl"
#include "xaml_drag_drop_tests.inl"
#include "xaml_visual_effects_tests.inl"

int main(int argc, char** argv) {
    aero::motion::RegisterMotionExtension();
    const std::string filter = (argc > 1 && argv[1]) ? argv[1] : "";
    if (filter == "InspectorIncremental") {
        return TestInspectorIncremental(argc > 2 ? std::filesystem::path(argv[2]) : std::filesystem::path{});
    }
    if (filter == "PlaySceneLatencyD3D11" || filter == "PlaySceneLatencySoftware") {
        return BenchmarkFullScenePlay(90, filter == "PlaySceneLatencySoftware"
            ? aero::RequestedBackend::Software : aero::RequestedBackend::D3D11,
            argc > 2 && std::string_view{argv[2]} == "split",
            argc > 3 ? std::filesystem::path(argv[3])
                     : std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "tests/fixtures/actor_binding");
    }
    if (filter == "UiLatency" || filter == "UiLatencyD3D11" || filter == "TilemapLatencyD3D11") {
        int warmSamples = 24;
        if (argc > 2) {
            char* end = nullptr;
            const long parsed = std::strtol(argv[2], &end, 10);
            if (end == argv[2] || *end != '\0' || parsed < 1 || parsed > 200) {
                std::cerr << "Warm sample count must be an integer in 1..200.\n";
                return 2;
            }
            warmSamples = static_cast<int>(parsed);
        }
        const auto backend = filter != "UiLatency"
            ? aero::RequestedBackend::D3D11 : aero::RequestedBackend::Software;
        return BenchmarkUiLatency(backend, warmSamples, filter == "TilemapLatencyD3D11");
    }
    struct Check {
        std::string_view name;
        int (*run)();
    };
    const Check checks[] = {
        {"Anim2DAssetMove", TestAnim2DAssetMove},
        {"OutlinerSelection", TestOutlinerSelectionRetainsControlsAndInlineEditor},
        {"VisibleThumbnails", TestVisibleAssetThumbnailBudgetAndLifetime},
        {"AssetBrowser", [] {
            if (const int rc = TestAssetBrowserRetainsControlsAcrossSelectionAndDrawerToggle(); rc != 0) return rc;
            return TestInspectorIncremental({});
        }},
        {"DesignerDragBinding", TestDesignerDragBinding},
        {"DesignerDocuments", TestDesignerDocumentCommands},
        {"XamlDocumentSafety", TestXamlDocumentSafety},
        {"XamlSampleDataSafety", TestXamlSampleDataSafety},
        {"XamlVisualDataPanel", TestXamlVisualDataPanel},
        {"XamlLocalePreview", TestXamlLocalePreview},
        {"XamlComponentProperties", TestXamlComponentProperties},
        {"XamlPathVertexEditing", TestXamlPathVertexEditing},
        {"XamlStateTransitions", TestXamlStateTransitions},
        {"XamlTimelineTrackStageTarget", TestXamlTimelineTrackStageTarget},
        {"XamlTransitionAuthoring", TestXamlTransitionAuthoring},
        {"XamlStoryboardViewport", TestXamlStoryboardViewport},
        {"XamlTimelineDraftAndTracks", TestXamlTimelineDraftAndTracks},
        {"XamlValueCurvesThroughShell", TestXamlValueCurvesThroughShell},
        {"XamlAnimationAuthoringTargets", TestXamlAnimationAuthoringTargets},
        {"XamlItemTemplatePreview", TestXamlItemTemplatePreview},
        {"XamlInventoryDesignEquipment", TestXamlInventoryDesignEquipment},
        {"XamlTransform3DAnimation", TestXamlTransform3DAnimation},
        {"XamlCanvasIntegrity", TestXamlCanvasIntegrity},
        {"XamlCanvasA1", TestXamlCanvasA1},
        {"XamlNativeDrawingTools", TestXamlNativeDrawingTools},
        {"Xaml3DMoveThroughShell", TestXaml3DMoveThroughShell},
        {"XamlInspectorGradientSafety", TestXamlInspectorGradientSafety},
        {"XamlScopedResourceApplication", TestXamlScopedResourceApplication},
        {"XamlRenderDiagnostics", TestXamlRenderDiagnostics},
        {"XamlLiveTree", TestXamlLiveTree},
        {"XamlFocusGraph", TestXamlFocusGraph},
        {"XamlInteractivity", TestXamlInteractivity},
        {"XamlDragDropAuthoring", TestXamlDragDropAuthoring},
        {"XamlVisualEffects", TestXamlVisualEffects},
        {"ScriptInspectorVisibility", TestScriptInspectorVisibility},
        {"DesignerSequencer", TestDesignerSequencerPreviewAndSaveAll},
        {"XamlPreviewPointerThroughShell", TestXamlPreviewPointerThroughShell},
        {"M0", TestSelfHostedWorkbenchHeadlessSession},
        {"M1", TestM1UnifiedWorkbenchPhase1},
        {"M2", TestM2UnifiedAnimationAndAmobDecoupling},
        {"M3", TestM3CompositionLiveBackdropAndBindingLoop},
        {"M4", TestM4CapabilityPruningAndPlayDebug},
        {"M5", TestM5WorkbenchErgonomicsAndGizmoRayParity},
        {"MotionPlayback", TestMotionPreviewPlaybackEvents},
        {"Anim2DPhase4", TestAnim2DPhase4ScenePreviewAndProgressiveDrop},
        {"Anim2DKeyframes", TestAnim2DKeyframesMarkersAndTrackManagement},
        {"MotionDesigner", TestMotionDesignerStateTimelineAndSpriteFrames},
        {"TM", TestTilemapGridAndLayersArchitecture},
        {"SceneOpenCamera", TestSceneOpenFrames2DViewport},
        {"MotionVectorTransforms", TestMotionVectorTransforms},
        {"MotionVectorSkinning", TestMotionVectorSkinning},
        {"ProjectSwitchOverlay", TestProjectSwitchOverlay},
        {"MotionVectorPointEdit", TestMotionVectorPointEdit},
        {"MotionVectorPenEdit", TestMotionVectorPenEdit},
        {"MotionVectorAppearance", TestMotionVectorAppearanceKeys},
        {"MotionVectorMask", TestMotionVectorMask},
        {"MotionShapeListeners", TestMotionShapeListeners},
        {"StudioShapeListenerPreview", TestStudioShapeListenerPreview},
        {"MotionVectorPickingParity", TestMotionVectorPickingParity},
        {"MotionArtboardAndPaintStack", TestMotionArtboardAndPaintStack},
        {"MotionSvgImportAndTimeline", TestMotionSvgImportAndTimeline},
          {"MotionNestedMasksRemap", TestMotionNestedMasksRemap},
          {"MotionStudioDeliveryFixture", TestMotionStudioDeliveryFixture},
          {"MotionPublishedBundle", TestMotionPublishedBundle},
          {"MotionSolidMask", TestMotionSolidMask},
          {"MotionSvgPaintedMasks", TestMotionSvgPaintedMasks},
          {"MotionEditableTextPersistence", TestMotionEditableTextPersistence},
          {"MotionMultiTrackCurveKeys", TestMotionMultiTrackCurveKeys},
          {"MotionAdvancedImport", TestMotionAdvancedImport},
        {"MotionVectorEvaluatedPicking", TestMotionVectorEvaluatedPicking},
        {"TilemapPolygonDrag", TestTilemapPolygonDrag},
        {"CLI", TestAeroStudioCliModes},
    };
    bool matched = false;
    for (const auto& check : checks) {
        if (!filter.empty() && check.name != std::string_view{filter}) continue;
        matched = true;
        std::cout << "[RUN] " << check.name << '\n' << std::flush;
        if (const int rc = check.run(); rc != 0) return rc;
    }
    if (!matched) {
        std::cerr << "Unknown workbench test filter: " << filter << '\n';
        return 2;
    }
    std::cout << "[PASS] studio_workbench_e2e_tests passed all checks.\n";
    return 0;
}
