#include "aero_studio/bindings/StudioWorkbenchSession.hpp"
#include "aero_studio/bridge/IAssetPreviewProvider.hpp"
#include "aero_studio/bridge/IViewportSurfaceBridge.hpp"

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>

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
    return 0;
#endif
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
    const std::filesystem::path srcHudProj = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/hud_ui_workbench";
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
        std::cerr << "[FAIL] OpenProject(hud_ui_workbench) failed: " << openErr << "\n";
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

        // Clean up temporary baked test output inside example project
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
    const std::filesystem::path srcHudProj = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/hud_ui_workbench";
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
        std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/3d_physics_playground",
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
    const std::filesystem::path srcPlatProj = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/2d_platformer";
    std::error_code platCopyEc;
    std::filesystem::copy(
        srcPlatProj,
        platProjGuard.path,
        std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
        platCopyEc);
    CHECK_TRUE(!platCopyEc);

    StudioWorkbenchSession session(cfg);
    std::string initErr;
    if (!session.InitializeUI(&initErr)) {
        std::cerr << "[FAIL] M1 InitializeUI failed: " << initErr << "\n";
        return 1;
    }

    const std::filesystem::path& platProj = platProjGuard.path;
    std::string openErr;
    if (!session.OpenProject(platProj, &openErr)) {
        std::cerr << "[FAIL] M1 OpenProject(2d_platformer) failed: " << openErr << "\n";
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

    // 3. Tilemap Brushes contextual floating drawer on examples/2d_platformer (GroundTilemap id=2 vs PlayerHero id=3)
    const aero::ObjectRef tmDrawer = readObjMember(rootObj, "TilemapBrushesDrawer");
    CHECK_TRUE(tmDrawer.valid());
    session.SelectEntity(2u); // GroundTilemap
    session.StepFrame(0.016f);
    CHECK_TRUE(session.IsTilemapDrawerOpen());
    session.SelectEntity(3u); // PlayerHero
    session.StepFrame(0.016f);
    CHECK_TRUE(!session.IsTilemapDrawerOpen());

    // 4. In-Place Play + Split Game View + On-Demand Debugger/Profiler
    CHECK_TRUE(session.ExecuteCommand("play"));
    session.StepFrame(0.016f);
    CHECK_TRUE(invokeBool(rootObj, "IsInPlacePlayActive"));
    CHECK_TRUE(session.ExecuteCommand("toggle_split_game_view"));
    session.StepFrame(0.016f);
    CHECK_TRUE(session.IsSplitGameViewEnabled());
    CHECK_TRUE(invokeBool(rootObj, "IsSplitGameViewActive"));
    CHECK_TRUE(session.ExecuteCommand("stop"));
    session.StepFrame(0.016f);
    CHECK_TRUE(!invokeBool(rootObj, "IsInPlacePlayActive"));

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

    // 5D. Bug 5: focus_pane_tilemap_palette keeps IsTilemapDrawerOpen() == IsTilemapDrawerVisible()
    {
        CHECK_TRUE(session.ExecuteCommand("focus_pane_viewport"));
        session.StepFrame(0.016f);
        session.SelectEntity(3u); // PlayerHero (non-Tilemap)
        session.StepFrame(0.016f);
        CHECK_TRUE(session.ExecuteCommand("focus_pane_tilemap_palette"));
        session.StepFrame(0.016f);
        CHECK_TRUE(!session.IsTilemapDrawerOpen());
        CHECK_TRUE(!invokeBool(rootObj, "IsTilemapDrawerVisible"));

        session.SelectEntity(2u); // GroundTilemap (has Tilemap2D)
        session.StepFrame(0.016f);
        CHECK_TRUE(session.IsTilemapDrawerOpen());
        CHECK_TRUE(invokeBool(rootObj, "IsTilemapDrawerVisible"));
        CHECK_TRUE(session.ExecuteCommand("close_tilemap_brushes"));
        session.StepFrame(0.016f);
        CHECK_TRUE(!session.IsTilemapDrawerOpen());
        CHECK_TRUE(!invokeBool(rootObj, "IsTilemapDrawerVisible"));
        CHECK_TRUE(session.ExecuteCommand("focus_pane_tilemap_palette"));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.IsTilemapDrawerOpen());
        CHECK_TRUE(invokeBool(rootObj, "IsTilemapDrawerVisible"));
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

    std::cout << "[PASS] TestM1UnifiedWorkbenchPhase1 passed.\n";
    return 0;
}

int TestM2UnifiedAnimationAndAmobDecoupling() {
    using namespace aero_studio;

    std::error_code ec;
    const ScopedTempDir m2ProjGuard("m2_e2e");
    const ScopedTempDir m2Proj2Guard("m2_e2e_proj2");
    const auto& m2Proj = m2ProjGuard.path;
    const auto srcProj = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/hud_ui_workbench";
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
            CHECK_TRUE(clickUiMember("_btnAnimAddTrack"));
            CHECK_TRUE(session.SequencerEditor().Clip().floatTracks.size() == seqTracksBefore + 1u);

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
    const std::filesystem::path srcProj = studioRoot / "examples/hud_ui_workbench";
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
            hudXaml.insert(insertPos, "    <MotionView x:Name=\"BoostOrb\" Source=\"animations/NewMotion1.amob\" Width=\"120\" Height=\"120\"/>\n");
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

    // 1. UI-only morphology (cloned examples/hud_ui_workbench)
    {
        const ScopedTempDir hudGuard("m4_hud");
        std::error_code ec;
        std::filesystem::copy(
            std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/hud_ui_workbench",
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

    // 2. 2D morphology (cloned examples/2d_platformer)
    {
        const ScopedTempDir platGuard("m4_plat2d");
        std::error_code ec;
        std::filesystem::copy(
            std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/2d_platformer",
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
            std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/hud_ui_workbench",
            hudSwitchGuard.path,
            std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
            ec);
        CHECK_TRUE(!ec);
        CHECK_TRUE(session.OpenProject(hudSwitchGuard.path));
        session.StepFrame(0.016f);
        CHECK_TRUE(!readBoolMember(host, rootObj, "_vpIs2DMode"));
        CHECK_TRUE(session.ShowWorldGrid());
    }

    // 3. 3D headless script tick & debugger breakpoint (cloned examples/3d_physics_playground)
    {
        const ScopedTempDir p3dGuard("m4_3d_dbg");
        std::error_code ec;
        std::filesystem::copy(
            std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/3d_physics_playground",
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
            std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/hud_ui_workbench",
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
            std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/2d_platformer/scenes/Level1.ascene",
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
            std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/3d_physics_playground",
            recGuard.path,
            std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing,
            ec);
        CHECK_TRUE(!ec);
        CHECK_TRUE(SeedBlankAmobInTempWorkspace(recGuard.path));
        std::filesystem::create_directories(recGuard.path / "ui", ec);
        std::filesystem::copy_file(
            std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/hud_ui_workbench/ui/HudWorkbench.xaml",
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
        std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "examples/3d_physics_playground",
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

} // namespace

int main(int argc, char** argv) {
    const std::string filter = (argc > 1 && argv[1]) ? argv[1] : "";
    if (filter.empty() || filter == "M0") { if (int rc = TestSelfHostedWorkbenchHeadlessSession(); rc != 0) return rc; }
    if (filter.empty() || filter == "M1") { if (int rc = TestM1UnifiedWorkbenchPhase1(); rc != 0) return rc; }
    if (filter.empty() || filter == "M2") { if (int rc = TestM2UnifiedAnimationAndAmobDecoupling(); rc != 0) return rc; }
    if (filter.empty() || filter == "M3") { if (int rc = TestM3CompositionLiveBackdropAndBindingLoop(); rc != 0) return rc; }
    if (filter.empty() || filter == "M4") { if (int rc = TestM4CapabilityPruningAndPlayDebug(); rc != 0) return rc; }
    if (filter.empty() || filter == "M5") { if (int rc = TestM5WorkbenchErgonomicsAndGizmoRayParity(); rc != 0) return rc; }
    if (filter.empty() || filter == "CLI") { if (int rc = TestAeroStudioCliModes(); rc != 0) return rc; }
    std::cout << "[PASS] studio_workbench_e2e_tests passed all checks.\n";
    return 0;
}
