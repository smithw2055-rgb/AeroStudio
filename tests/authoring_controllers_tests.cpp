#include "aero_studio/core/EditorTransactionBus.hpp"
#include "aero/app/AeroAppHost.hpp"
#include "aero/compiler/AeroCompilerV3.hpp"
#include "aero_studio/bindings/StudioWorkbenchSession.hpp"
#include "aero_studio/core/ProjectValidator.hpp"
#include "aero_studio/assets/AssetDatabase.hpp"
#include "aero_studio/editors/MotionAuthoringController.hpp"
#include "aero_studio/editors/MotionPenDraft.hpp"
#include "aero_studio/editors/SequencerEditorController.hpp"
#include "aero_studio/editors/SpriteSheetSlicer.hpp"
#include "aero_studio/editors/VisualGraphEditorController.hpp"
#include "aero_studio/editors/XamlDesignDataSynthesizer.hpp"
#include "../src/editor/editors/XamlDatasetText.hpp"
#include "aero_studio/editors/XamlDesignerController.hpp"
#include "aero_studio/editors/XamlLanguageService.hpp"
#include "aero_studio/editors/XamlTemplateAndResourceService.hpp"
#include "aero_studio/editors/XamlVsmAndStoryboardCodec.hpp"
#include "aero_studio/lang/LanguageWorkbenchBridge.hpp"
#include "aero_studio/lang/XamlDomEditorOps.hpp"

#include <atomic>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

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

std::filesystem::path MakeUniqueAuthoringTempDir(std::string_view tag) {
    static std::atomic<std::uint64_t> seq{0};
    const std::string dirName = "aerostudio_authoring_" + std::to_string(CurrentProcessIdForTests()) + "_" +
                                std::to_string(++seq) + "_" + std::string(tag);
    const std::filesystem::path p = std::filesystem::temp_directory_path() / dirName;
    std::error_code ec;
    std::filesystem::remove_all(p, ec);
    std::filesystem::create_directories(p, ec);
    return p;
}

struct ScopedTempDir {
    std::filesystem::path path;
    explicit ScopedTempDir(std::string_view tag) : path(MakeUniqueAuthoringTempDir(tag)) {}
    ~ScopedTempDir() {
        if (!path.empty()) {
            std::error_code ec;
            std::filesystem::remove_all(path, ec);
        }
    }
    ScopedTempDir(const ScopedTempDir&) = delete;
    ScopedTempDir& operator=(const ScopedTempDir&) = delete;
};

int TestXamlDomEditorOpsAndDesignerController() {
    using namespace aero_studio;

    const std::string rawXaml =
        "<Grid xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
        "      xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\">\n"
        "    <Grid.RowDefinitions>\n"
        "        <RowDefinition Height=\"Auto\"/>\n"
        "        <RowDefinition Height=\"*\"/>\n"
        "    </Grid.RowDefinitions>\n"
        "    <Grid.ColumnDefinitions>\n"
        "        <ColumnDefinition Width=\"200\"/>\n"
        "        <ColumnDefinition Width=\"*\"/>\n"
        "    </Grid.ColumnDefinitions>\n"
        "    <Button x:Name=\"BtnA\" Width=\"120\" Height=\"36\" Margin=\"20,16,0,0\" Content=\"Alpha\"/>\n"
        "    <TextBlock x:Name=\"LblB\" Text=\"{Binding Title}\" Margin=\"20,68,0,0\"/>\n"
        "</Grid>\n";

    // 1. Direct XamlDomEditorOps (keeping AeroGUI2 clean & frozen)
    aero::XamlDomDocument dom;
    std::string err;
    CHECK_TRUE(aero::XamlDomDocument::Parse(rawXaml, dom, &err));
    CHECK_TRUE(xaml_ops::InsertChildAtIndexInPlace(
        dom, dom.RootElementId(), 1u, "<CheckBox x:Name=\"ChkMid\" Content=\"Inserted\"/>", 4u, &err));
    CHECK_TRUE(dom.SourceText().find("ChkMid") != std::string::npos);

    const auto* rootEl = dom.GetElement(dom.RootElementId());
    CHECK_TRUE(rootEl != nullptr && rootEl->children.size() >= 3u);
    CHECK_TRUE(xaml_ops::WrapElementsInPlace(
        dom, {rootEl->children[rootEl->children.size() - 2u], rootEl->children.back()}, "StackPanel", "Spacing=\"8\"", 4u, &err));
    CHECK_TRUE(dom.SourceText().find("<StackPanel Spacing=\"8\">") != std::string::npos);

    // 2. XamlDesignerController end-to-end (bounds, hit-test, resize, grid rails, wrap/unwrap, provenance, undo)
    EditorTransactionBus bus;
    XamlDesignerController ctrl(bus);
    CHECK_TRUE(ctrl.LoadSource(rawXaml, &err));
    CHECK_TRUE(ctrl.ComputeFallbackVisualBounds(800.0f, 600.0f) >= 3u);

    const std::int32_t gridId = ctrl.Dom().RootElementId();
    const auto tracks = ctrl.InspectGridTracks(gridId, 800.0f, 600.0f);
    CHECK_TRUE(tracks.size() >= 4u);
    CHECK_TRUE(ctrl.SplitGridTrackAt(gridId, true, 100.0f, 800.0f, 600.0f));

    // Property value provenance (LocalValue vs DataBinding)
    const std::int32_t btnId = ctrl.Dom().FindElementByName("BtnA");
    const std::int32_t lblId = ctrl.Dom().FindElementByName("LblB");
    CHECK_TRUE(btnId >= 0 && lblId >= 0);
    CHECK_TRUE(ctrl.ClassifyPropertySource(btnId, "Width") == XamlValueSourceKind::LocalValue);
    CHECK_TRUE(ctrl.ClassifyPropertySource(lblId, "Text") == XamlValueSourceKind::DataBinding);

    ctrl.SelectElement(btnId);
    CHECK_TRUE(ctrl.ResizeOrMoveSelectedElement(24.0f, 12.0f, 7, {}, false, 800.0f, 600.0f));
    CHECK_TRUE(ctrl.WrapSelectedInContainer("Border", 800.0f, 600.0f));
    CHECK_TRUE(ctrl.SourceText().find("<Border") != std::string::npos);
    CHECK_TRUE(bus.Undo());
    CHECK_TRUE(bus.Redo());
    return 0;
}

int TestXamlDesignerProjectedViewbox() {
    using namespace aero_studio;
    aero::AeroAppHostConfig config{};
    config.headless = true;
    config.preferSoftwareRasterizer = true;
    config.viewportWidth = 800;
    config.viewportHeight = 450;
    aero::AeroAppHost host(config);
    CHECK_TRUE(host.InitializeRuntime());
    aero::AeroV3CompileInput in{};
    in.includeStdlib = true;
    in.useStdlibDll = true;
    in.stdlibDllPath = AERO_STDLIB_DLL_PATH;
    in.allowDiskCache = false;
    in.xamlPath = "ViewboxPick.xaml";
    in.xamlContent = R"XAML(<Window xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
    xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
  <Viewbox>
    <Canvas Width="1280" Height="720">
      <Border x:Name="Target" Width="200" Height="100" Canvas.Left="640" Canvas.Top="320" Background="#FF009CDC"/>
    </Canvas>
  </Viewbox>
</Window>)XAML";
    std::string error;
    if (!host.CompileAndLoad(in, &error)) {
        std::cerr << error << "\n";
        return 1;
    }
    host.StepFrame(0.0f, true);
    EditorTransactionBus bus;
    XamlDesignerController ctrl(bus);
    CHECK_TRUE(ctrl.LoadSource(in.xamlContent, &error));
    CHECK_TRUE(ctrl.SyncVisualBoundsFromAppHost(host, host.RootVisualNode()) == 4u);
    const auto id = ctrl.Dom().FindElementByName("Target");
    std::int32_t hit = -1;
    CHECK_TRUE(ctrl.HitTestCanvasPoint(455.0f, 217.0f, hit) && hit == id);
    (void)ctrl.HitTestCanvasPoint(690.0f, 340.0f, hit);
    CHECK_TRUE(hit != id);
    ctrl.SelectElement(id);
    const auto r = ctrl.GetSelectionAdorner();
    CHECK_TRUE(r && std::fabs(r->x - 400.0f) < 1.0f && std::fabs(r->w - 125.0f) < 1.0f);
    CHECK_TRUE(ctrl.ResizeOrMoveSelectedElement(25.0f, 0.0f, -1, {}, false, 800, 450));
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(id, "Canvas.Left").value_or("") == "680");
    std::cout << "[PASS] Canvas picking, adorner and drag use Viewbox projection.\n";
    return 0;
}

int TestXamlDesignerScrollViewportSelection() {
    using namespace aero_studio;
    aero::AeroAppHostConfig config{};
    config.headless = true;
    config.preferSoftwareRasterizer = true;
    config.viewportWidth = 800;
    config.viewportHeight = 450;
    aero::AeroAppHost host(config);
    CHECK_TRUE(host.InitializeRuntime());
    aero::AeroV3CompileInput in{};
    in.includeStdlib = true;
    in.useStdlibDll = true;
    in.stdlibDllPath = AERO_STDLIB_DLL_PATH;
    in.allowDiskCache = false;
    in.xamlPath = "ScrollPick.xaml";
    in.xamlContent = R"X(<Window xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
      xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
      <Viewbox>
        <Canvas Width="1280" Height="720">
          <ScrollViewer Canvas.Left="120" Canvas.Top="60" Width="180" Height="100"
              HorizontalScrollBarVisibility="Disabled" VerticalScrollBarVisibility="Hidden">
            <Border x:Name="Tall" Width="170" Height="340" Background="#FFFF9900"/>
          </ScrollViewer>
          <Border x:Name="Below" Canvas.Left="120" Canvas.Top="175" Width="170" Height="40" Background="#FF009CDC"/>
        </Canvas>
      </Viewbox>
    </Window>)X";
    std::string error;
    CHECK_TRUE(host.CompileAndLoad(in, &error));
    host.StepFrame(0.0f, true);
    EditorTransactionBus bus;
    XamlDesignerController ctrl(bus);
    CHECK_TRUE(ctrl.LoadSource(in.xamlContent, &error));
    CHECK_TRUE(ctrl.SyncVisualBoundsFromAppHost(host, host.RootVisualNode()) >= 6u);
    const auto tall = ctrl.Dom().FindElementByName("Tall");
    const auto below = ctrl.Dom().FindElementByName("Below");
    const auto* bounds = ctrl.FindElementBounds(tall);
    CHECK_TRUE(bounds && bounds->canvas && bounds->canvas->scrollVisibleLayoutRect);
    CHECK_TRUE(std::fabs(bounds->canvas->layoutRect.height - 340.0f) < 1.0f &&
        std::fabs(bounds->canvas->scrollVisibleLayoutRect->height - 100.0f) < 1.0f);
    ctrl.SelectElement(tall);
    const auto frame = ctrl.GetSelectionAdorner();
    CHECK_TRUE(frame && std::fabs(frame->h - 62.5f) < 1.0f);
    std::int32_t hit=-1;
    CHECK_TRUE(ctrl.HitTestCanvasPoint(frame->x+20.0f,frame->y+20.0f,hit) && hit == tall);
    CHECK_TRUE(ctrl.HitTestCanvasPoint(100.0f,120.0f,hit) && hit == below);
    CHECK_TRUE(ctrl.HitTestAdornerHandle(frame->x + frame->w*0.5f, frame->y + frame->h) < 0);
    ctrl.SelectElement(below);
    const auto outside=ctrl.GetSelectionAdorner();
    CHECK_TRUE(outside && outside->handles.front().handleIndex == 0);
    CHECK_TRUE(ctrl.HitTestAdornerHandle(outside->x,outside->y) == 0);
    CHECK_TRUE(ctrl.SourceText() == in.xamlContent && bus.UndoCount() == 0u);
    std::cout << "[PASS] ScrollViewport visible selection and picking; full layout and unclipped grips preserved." << std::endl;
    return 0;
}

int TestXamlCanvasBoundsVisibilityAndLayoutConstraints() {
    using namespace aero_studio;

    // 1. Accurate bounds & hit-testing in UserControl -> StackPanel -> [Path(170x142), TextBlock, Border(320x220)]
    const std::string stackXaml =
        "<UserControl xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
        "             xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
        "             x:Name=\"NewView1Root\">\n"
        "    <StackPanel Padding=\"8\">\n"
        "        <Path x:Name=\"HexPath\" Width=\"170\" Height=\"142\" Data=\"M28,2 L54,17 V47 L28,62 Z\" />\n"
        "        <TextBlock x:Name=\"TitleLbl\" Text=\"NewView1\" Height=\"22\" />\n"
        "        <Border x:Name=\"GreenCard\" Width=\"320\" Height=\"220\" Background=\"#FF64B810\" />\n"
        "    </StackPanel>\n"
        "</UserControl>\n";

    EditorTransactionBus bus;
    XamlDesignerController ctrl(bus);
    std::string err;
    CHECK_TRUE(ctrl.LoadSource(stackXaml, &err));
    CHECK_TRUE(ctrl.ComputeFallbackVisualBounds(800.0f, 450.0f) >= 5u);

    const std::int32_t rootId = ctrl.Dom().FindElementByName("NewView1Root");
    const std::int32_t pathId = ctrl.Dom().FindElementByName("HexPath");
    const std::int32_t lblId = ctrl.Dom().FindElementByName("TitleLbl");
    const std::int32_t borderId = ctrl.Dom().FindElementByName("GreenCard");
    CHECK_TRUE(rootId >= 0 && pathId >= 0 && lblId >= 0 && borderId >= 0);

    const auto* pathBounds = ctrl.FindElementBounds(pathId);
    const auto* borderBounds = ctrl.FindElementBounds(borderId);
    CHECK_TRUE(pathBounds != nullptr && borderBounds != nullptr);
    CHECK_TRUE(std::fabs(pathBounds->width - 170.0f) < 1.0f);
    CHECK_TRUE(std::fabs(pathBounds->height - 142.0f) < 1.0f);
    CHECK_TRUE(std::fabs(borderBounds->width - 320.0f) < 1.0f);
    CHECK_TRUE(std::fabs(borderBounds->height - 220.0f) < 1.0f);
    CHECK_TRUE(borderBounds->y >= pathBounds->y + pathBounds->height);

    // Clicking inside <Path> hits <Path>; clicking inside <Border> hits <Border> (never swallowed by <Path>)
    std::int32_t hitId = -1;
    CHECK_TRUE(ctrl.HitTestCanvasPoint(pathBounds->x + 85.0f, pathBounds->y + 70.0f, hitId));
    CHECK_TRUE(hitId == pathId);
    CHECK_TRUE(ctrl.HitTestCanvasPoint(borderBounds->x + 160.0f, borderBounds->y + 110.0f, hitId));
    CHECK_TRUE(hitId == borderId);

    // 2. Hidden / Collapsed element adorner suppression & hit-test exclusion (self + ancestor)
    ctrl.SelectElement(pathId);
    CHECK_TRUE(ctrl.GetSelectionAdorner().has_value());
    CHECK_TRUE(ctrl.Session().SetAttributeFromDesigner(pathId, "Visibility", "Collapsed"));
    (void)ctrl.ComputeFallbackVisualBounds(800.0f, 450.0f);
    CHECK_TRUE(!ctrl.IsElementEffectivelyVisible(pathId));
    CHECK_TRUE(!ctrl.GetSelectionAdorner().has_value());
    CHECK_TRUE(ctrl.FindElementBounds(pathId) == nullptr);
    // Hitting where <Path> used to be must NOT pick the collapsed <Path>
    hitId = -1;
    (void)ctrl.HitTestCanvasPoint(400.0f, 50.0f, hitId);
    CHECK_TRUE(hitId != pathId);

    // Unhiding <Path> restores exact 170x142 selection adorner
    CHECK_TRUE(ctrl.Session().RemoveAttributeFromDesigner(pathId, "Visibility"));
    (void)ctrl.ComputeFallbackVisualBounds(800.0f, 450.0f);
    const auto restoredAdorner = ctrl.GetSelectionAdorner();
    CHECK_TRUE(restoredAdorner.has_value());
    CHECK_TRUE(std::fabs(restoredAdorner->w - 170.0f) < 1.0f);
    CHECK_TRUE(std::fabs(restoredAdorner->h - 142.0f) < 1.0f);

    // Hiding parent <StackPanel> with Visibility="Hidden" hides descendant <Border> adorner & hit-test too
    const std::int32_t stackId = ctrl.Dom().GetElement(pathId)->parentId;
    CHECK_TRUE(stackId >= 0);
    ctrl.SelectElement(borderId);
    CHECK_TRUE(ctrl.GetSelectionAdorner().has_value());
    CHECK_TRUE(ctrl.Session().SetAttributeFromDesigner(stackId, "Visibility", "Hidden"));
    (void)ctrl.ComputeFallbackVisualBounds(800.0f, 450.0f);
    CHECK_TRUE(!ctrl.IsElementEffectivelyVisible(borderId));
    CHECK_TRUE(!ctrl.GetSelectionAdorner().has_value());
    CHECK_TRUE(ctrl.Session().RemoveAttributeFromDesigner(stackId, "Visibility"));
    (void)ctrl.ComputeFallbackVisualBounds(800.0f, 450.0f);
    CHECK_TRUE(ctrl.GetSelectionAdorner().has_value());

    // 3. Layout-constrained drag prevention in <StackPanel> and root <UserControl>
    CHECK_TRUE(!ctrl.CanFreelyMoveElement(rootId));
    CHECK_TRUE(!ctrl.CanFreelyMoveElement(pathId));
    CHECK_TRUE(!ctrl.CanFreelyMoveElement(borderId));
    ctrl.SelectElement(pathId);
    const std::string beforeMoveAttempt = ctrl.SourceText();
    const auto beforeBounds = *ctrl.FindElementBounds(pathId);
    CHECK_TRUE(!ctrl.ResizeOrMoveSelectedElement(140.0f, 95.0f, -1, {}, false, 800.0f, 450.0f));
    CHECK_TRUE(ctrl.SourceText() == beforeMoveAttempt);
    CHECK_TRUE(std::fabs(ctrl.FindElementBounds(pathId)->x - beforeBounds.x) < 0.01f);
    CHECK_TRUE(std::fabs(ctrl.FindElementBounds(pathId)->y - beforeBounds.y) < 0.01f);
    // Resizing via handle 7 inside <StackPanel> still works cleanly without writing Margin
    CHECK_TRUE(ctrl.ResizeOrMoveSelectedElement(30.0f, 18.0f, 7, {}, false, 800.0f, 450.0f));
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(pathId, "Width").value_or("") == "200");
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(pathId, "Height").value_or("") == "160");
    CHECK_TRUE(!ctrl.Dom().GetAttributeValue(pathId, "Margin").has_value());

    // 4. Free XY drag works smoothly and accurately inside <Canvas> (updates Canvas.Left / Canvas.Top atomically)
    const std::string canvasXaml =
        "<Canvas xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
        "        xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
        "        Width=\"800\" Height=\"450\">\n"
        "    <Border x:Name=\"BoxA\" Canvas.Left=\"60\" Canvas.Top=\"50\" Width=\"160\" Height=\"100\" Background=\"#FF2563EB\" />\n"
        "    <Border x:Name=\"BoxB\" Width=\"120\" Height=\"80\" Background=\"#FF10B981\" />\n"
        "</Canvas>\n";
    CHECK_TRUE(ctrl.LoadSource(canvasXaml, &err));
    CHECK_TRUE(ctrl.ComputeFallbackVisualBounds(800.0f, 450.0f) >= 3u);
    const std::int32_t boxAId = ctrl.Dom().FindElementByName("BoxA");
    const std::int32_t boxBId = ctrl.Dom().FindElementByName("BoxB");
    CHECK_TRUE(boxAId >= 0 && boxBId >= 0);
    CHECK_TRUE(ctrl.CanFreelyMoveElement(boxAId));
    CHECK_TRUE(ctrl.CanFreelyMoveElement(boxBId));

    ctrl.SelectElement(boxAId);
    CHECK_TRUE(ctrl.ResizeOrMoveSelectedElement(100.0f, 65.0f, -1, {}, false, 800.0f, 450.0f));
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(boxAId, "Canvas.Left").value_or("") == "160");
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(boxAId, "Canvas.Top").value_or("") == "115");
    CHECK_TRUE(std::fabs(ctrl.FindElementBounds(boxAId)->x - 160.0f) < 0.5f);
    CHECK_TRUE(std::fabs(ctrl.FindElementBounds(boxAId)->y - 115.0f) < 0.5f);

    // Even a Canvas child without pre-existing Canvas.Left/Canvas.Top uses Canvas.Left/Canvas.Top (never Margin)
    ctrl.SelectElement(boxBId);
    CHECK_TRUE(ctrl.ResizeOrMoveSelectedElement(40.0f, 30.0f, -1, {}, false, 800.0f, 450.0f));
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(boxBId, "Canvas.Left").value_or("") == "40");
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(boxBId, "Canvas.Top").value_or("") == "30");
    CHECK_TRUE(!ctrl.Dom().GetAttributeValue(boxBId, "Margin").has_value());

    return 0;
}

int TestLanguageGraphSequencerAndSlicer() {
    using namespace aero_studio;

    // 1. LanguageWorkbenchBridge with decoupled ambient stub injection
    LanguageWorkbenchBridge lang;
    lang.InjectAmbientStubText(
        "module Aero.Engine;\n"
        "public void Log(string message) {}\n"
        "public double GetDeltaTime() { return 0.016; }\n");
    const auto diags = lang.OpenOrUpdateDocument(
        "scripts/TestUiLogic.rs",
        "module Sample;\nimport Aero.Engine;\npublic class Logic {\n    public void Tick() { Log(\"ok\"); }\n}\n");
    bool hasError = false;
    for (const auto& d : diags) {
        if (d.severity == realscript::diagnostics::DiagnosticSeverity::Error) hasError = true;
    }
    CHECK_TRUE(!hasError);
    CHECK_TRUE(!lang.FormatDocumentText("scripts/TestUiLogic.rs").empty());

    // 1b. LanguageWorkbenchBridge with Aero.UI stdlib + XAML code-behind partial class
    {
        const std::string xamlText =
            "<Window xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
            "        xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
            "        x:Class=\"AeroSample.HudWorkbench\" Title=\"Test\" Width=\"800\" Height=\"450\">\n"
            "    <StackPanel>\n"
            "        <TextBlock x:Name=\"ScoreLabel\" Text=\"0\"/>\n"
            "        <ProgressBar x:Name=\"EnergyBar\" Value=\"40\"/>\n"
            "        <Button x:Name=\"BoostButton\" Content=\"Boost\"/>\n"
            "    </StackPanel>\n"
            "</Window>\n";
        const std::string rsText =
            "module AeroSample;\n"
            "import Aero.UI;\n"
            "import Aero.Native;\n"
            "public partial class HudWorkbench : Window {\n"
            "    public HudWorkbench() {\n"
            "        this.InitializeComponent();\n"
            "        if (this.BoostButton != null) {\n"
            "            this.BoostButton.Click += (object s, RoutedEventArgs e) => {\n"
            "                if (this.ScoreLabel != null) { this.ScoreLabel.Text = \"1\"; }\n"
            "                if (this.EnergyBar != null) { this.EnergyBar.Value = 55.0f; }\n"
            "            };\n"
            "        }\n"
            "    }\n"
            "    public void OnGridGotFocus(object sender, RoutedEventArgs e) {}\n"
            "}\n";
        lang.SetXamlCodeBehindSources({{"ui/HudWorkbench.xaml", xamlText}});
        const auto uiDiags = lang.OpenOrUpdateDocument("scripts/HudWorkbench.rs", rsText);
        bool uiHasErr = false;
        for (const auto& d : uiDiags) {
            if (d.severity == realscript::diagnostics::DiagnosticSeverity::Error) {
                std::fprintf(stderr, "[HudWorkbench diag] L%zu:%zu %s\n",
                    d.location.range.start.line + 1u, d.location.range.start.column + 1u, d.message.c_str());
                uiHasErr = true;
            }
        }
        CHECK_TRUE(!uiHasErr);
    }

    // 2. VisualGraphEditorController (FSM, BT, ShaderGraph + analytical RGBA sphere preview)
    EditorTransactionBus bus;
    VisualGraphEditorController graph(bus);
    graph.NewGraph(VisualGraphDomain::StateMachine, "MenuFlow");
    const std::string nA = graph.AddNode("State", 60.0f, 80.0f, "Boot");
    const std::string nB = graph.AddNode("State", 280.0f, 80.0f, "Ready");
    CHECK_TRUE(!nA.empty() && !nB.empty());
    CHECK_TRUE(graph.ConnectPins(nA, "Out", nB, "In", "OnBootDone"));

    std::string code;
    bool isGlsl = false;
    CHECK_TRUE(graph.CompileOutput(code, isGlsl));
    CHECK_TRUE(!isGlsl && code.find("OnBootDone") != std::string::npos);

    graph.NewGraph(VisualGraphDomain::ShaderGraph, "HologramCard");
    CHECK_TRUE(graph.CompileOutput(code, isGlsl));
    CHECK_TRUE(isGlsl && code.find("#version 330") != std::string::npos);

    std::vector<std::uint8_t> previewRgba;
    CHECK_TRUE(graph.RenderShaderPreviewRgba(64u, 64u, previewRgba, 0.5f, 30.0f));
    CHECK_TRUE(previewRgba.size() == 64u * 64u * 4u);

    // 3. SequencerEditorController & TimelineClip
    SequencerEditorController seq(bus);
    seq.NewClip("HudIntro", 2.0, false);
    CHECK_TRUE(seq.AddOrUpdateFloatKey(1u, "UIViewModel/Opacity", 0.0, 0.0f, KeyframeInterpMode::CubicBezier));
    CHECK_TRUE(seq.AddOrUpdateFloatKey(1u, "UIViewModel/Opacity", 1.0, 1.0f, KeyframeInterpMode::CubicBezier));

    float sampledVal = -1.0f;
    seq.Seek(0.5, [&](std::uint64_t eid, std::string_view path, float v) {
        if (eid == 1u && path == "UIViewModel/Opacity") sampledVal = v;
    });
    CHECK_TRUE(sampledVal >= 0.0f && sampledVal <= 1.0f);

    const std::string aseqText = seq.SerializeToText();
    SequencerEditorController seq2(bus);
    CHECK_TRUE(seq2.LoadFromText(aseqText));
    CHECK_TRUE(seq2.Clip().floatTracks.size() == 1u);

    std::size_t addedTrackIdx = 999u;
    CHECK_TRUE(seq.AddFloatTrack(42u, "Transform/Scale.Y", &addedTrackIdx));
    CHECK_TRUE(addedTrackIdx == 1u && seq.Clip().floatTracks.size() == 2u);
    CHECK_TRUE(seq.Clip().floatTracks[1].targetEntityId == 42u);
    CHECK_TRUE(seq.Clip().floatTracks[1].componentPropPath == "Transform/Scale.Y");
    std::size_t dupTrackIdx = 999u;
    CHECK_TRUE(seq.AddFloatTrack(42u, "Transform/Scale.Y", &dupTrackIdx));
    CHECK_TRUE(dupTrackIdx == 1u && seq.Clip().floatTracks.size() == 2u);
    CHECK_TRUE(bus.Undo());
    CHECK_TRUE(seq.Clip().floatTracks.size() == 1u);
    CHECK_TRUE(bus.Redo());
    CHECK_TRUE(seq.Clip().floatTracks.size() == 2u);

    // 4. SpriteSheetSlicer (grid + 9-patch + .import round-trip)
    const auto gridSlices = SpriteSheetSlicer::SliceGrid(128, 64, 4, 2, 0, 0, "icon_");
    CHECK_TRUE(gridSlices.size() == 8u);
    const auto nineSlices = SpriteSheetSlicer::SliceNinePatch(64, 64, 8, 8, 8, 8, "panel_");
    CHECK_TRUE(nineSlices.size() == 9u);

    TextureImportSettings imp{};
    imp.guid = "11111111-2222-4000-8000-000000000099";
    imp.texW = 128;
    imp.texH = 64;
    imp.slices = gridSlices;
    imp.slices[0].pivotX = 0.25f;
    imp.slices[0].pivotY = 0.75f;
    const std::string impText = SpriteSheetSlicer::SerializeTextureImportToText(imp);
    TextureImportSettings parsedImp{};
    CHECK_TRUE(SpriteSheetSlicer::ParseTextureImportFromText(impText, parsedImp));
    CHECK_TRUE(parsedImp.slices.size() == 8u && parsedImp.texW == 128);
    CHECK_TRUE(std::fabs(parsedImp.slices[0].pivotX - 0.25f) < 1e-3f);
    CHECK_TRUE(std::fabs(parsedImp.slices[0].pivotY - 0.75f) < 1e-3f);

    // 5. SliceByCellSize (skipping empty cells) + AutoSliceByAlpha + RecomputeSliceUvs
    std::vector<std::uint8_t> rgba(64u * 32u * 4u, 0u);
    auto paintRect = [&](int x0, int y0, int w, int h) {
        for (int y = y0; y < y0 + h; ++y) {
            for (int x = x0; x < x0 + w; ++x) {
                const std::size_t off = (static_cast<std::size_t>(y) * 64u + static_cast<std::size_t>(x)) * 4u;
                rgba[off + 0u] = 255u;
                rgba[off + 1u] = 200u;
                rgba[off + 2u] = 100u;
                rgba[off + 3u] = 255u;
            }
        }
    };
    paintRect(4, 4, 12, 16);
    paintRect(40, 6, 14, 18);
    const auto cellSlices = SpriteSheetSlicer::SliceByCellSize(
        64, 32, 32, 32, 0, 0, 0, 0, true, rgba.data(), 10u, "c_");
    CHECK_TRUE(cellSlices.size() == 2u);
    const auto autoSlices = SpriteSheetSlicer::AutoSliceByAlpha(rgba.data(), 64, 32, 10u, 4, 0, "auto_");
    CHECK_TRUE(autoSlices.size() == 2u);
    CHECK_TRUE(autoSlices[0].pxX == 4 && autoSlices[0].pxY == 4 && autoSlices[0].pxW == 12 && autoSlices[0].pxH == 16);
    CHECK_TRUE(autoSlices[1].pxX == 40 && autoSlices[1].pxY == 6 && autoSlices[1].pxW == 14 && autoSlices[1].pxH == 18);
    SpriteSliceRect edited = autoSlices[0];
    edited.pxX = 2;
    edited.pxW = 16;
    SpriteSheetSlicer::RecomputeSliceUvs(edited, 64, 32);
    CHECK_TRUE(std::fabs(edited.u0 - (2.0f / 64.0f)) < 1e-5f);
    CHECK_TRUE(std::fabs(edited.u1 - (18.0f / 64.0f)) < 1e-5f);
    return 0;
}

int TestXamlVsmStoryboardRecordingAndAnimatedSourceKind() {
    using namespace aero_studio;

    const std::string baseXaml =
        "<UserControl xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
        "             xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
        "             Width=\"800\" Height=\"450\">\n"
        "    <Grid x:Name=\"RootGrid\">\n"
        "        <Border x:Name=\"HeroCard\" Width=\"240\" MaxWidth=\"400\" Height=\"120\" Opacity=\"0.85\" Background=\"#FF1E293B\" />\n"
        "        <Path Width=\"100\" Height=\"100\" Opacity=\"1.0\" Fill=\"#FF38BDF8\" Data=\"M0,0 L10,10 Z\" />\n"
        "    </Grid>\n"
        "</UserControl>\n";

    // (a) VSM state recording writes into VisualState Storyboard WITHOUT mutating base Local attributes
    {
        aero::XamlDomDocument dom;
        std::string err;
        CHECK_TRUE(aero::XamlDomDocument::Parse(baseXaml, dom, &err));

        const std::int32_t heroId = dom.FindElementByName("HeroCard");
        CHECK_TRUE(heroId >= 0);
        CHECK_TRUE(XamlVsmAndStoryboardCodec::RecordVisualStateProperty(
            dom, dom.RootElementId(), "CommonStates", "MouseOver", 0.25f,
            heroId, "Opacity", "0.45", &err));
        const std::int32_t heroId2 = dom.FindElementByName("HeroCard");
        CHECK_TRUE(heroId2 >= 0);
        CHECK_TRUE(XamlVsmAndStoryboardCodec::RecordVisualStateProperty(
            dom, dom.RootElementId(), "CommonStates", "MouseOver", 0.25f,
            heroId2, "Background", "#FF3B82F6", &err));

        // Base Local attributes on HeroCard MUST remain untouched!
        const std::int32_t heroAfter = dom.FindElementByName("HeroCard");
        CHECK_TRUE(heroAfter >= 0);
        CHECK_TRUE(dom.GetAttributeValue(heroAfter, "Opacity").value_or("") == "0.85");
        CHECK_TRUE(dom.GetAttributeValue(heroAfter, "Background").value_or("") == "#FF1E293B");

        // VisualState MouseOver must exist with recorded animations
        const auto states = XamlVsmAndStoryboardCodec::ListVisualStates(dom);
        bool foundMouseOver = false;
        for (const auto& vs : states) {
            if (vs.groupName == "CommonStates" && vs.stateName == "MouseOver") {
                foundMouseOver = true;
                CHECK_TRUE(vs.setterCount >= 2u);
            }
        }
        CHECK_TRUE(foundMouseOver);

        // Animated detection (`sourceKind == 5`) must report Opacity & Background animated, NOT Height or MaxWidth
        CHECK_TRUE(XamlVsmAndStoryboardCodec::IsElementPropertyAnimated(dom, heroAfter, "Opacity"));
        CHECK_TRUE(XamlVsmAndStoryboardCodec::IsElementPropertyAnimated(dom, heroAfter, "Background"));
        CHECK_TRUE(!XamlVsmAndStoryboardCodec::IsElementPropertyAnimated(dom, heroAfter, "Height"));
        CHECK_TRUE(!XamlVsmAndStoryboardCodec::IsElementPropertyAnimated(dom, heroAfter, "MaxWidth"));
    }

    // (b) Storyboard keyframe recording: insert, in-place update within <= 0.015s, second keyframe insert,
    //     auto-x:Name assignment for unnamed elements, keyframe removal, and zero base Local mutation.
    {
        aero::XamlDomDocument dom;
        std::string err;
        CHECK_TRUE(aero::XamlDomDocument::Parse(baseXaml, dom, &err));

        // Locate unnamed <Path>
        std::int32_t pathId = -1;
        for (const auto& el : dom.Elements()) {
            if ((el.localName.empty() ? el.rawName : el.localName) == "Path") {
                pathId = el.id;
                break;
            }
        }
        CHECK_TRUE(pathId >= 0);
        CHECK_TRUE(!dom.GetAttributeValue(pathId, "x:Name").has_value());

        // Insert keyframe at t = 0.25s on unnamed Path's Opacity -> auto-assigns x:Name, leaves base Opacity="1.0"
        CHECK_TRUE(XamlVsmAndStoryboardCodec::RecordStoryboardKeyframe(
            dom, "Normal_Transition", pathId, "Opacity", 0.25f, "0.40", 0.015f, &err));

        std::string assignedPathName;
        for (const auto& el : dom.Elements()) {
            if ((el.localName.empty() ? el.rawName : el.localName) == "Path") {
                pathId = el.id;
                assignedPathName = std::string(dom.GetAttributeValue(el.id, "x:Name").value_or(""));
                break;
            }
        }
        CHECK_TRUE(!assignedPathName.empty());
        CHECK_TRUE(dom.GetAttributeValue(pathId, "Opacity").value_or("") == "1.0");

        // Update in-place within <= 0.015s (t = 0.26s) -> still 1 keyframe, updated value "0.35"
        CHECK_TRUE(XamlVsmAndStoryboardCodec::RecordStoryboardKeyframe(
            dom, "Normal_Transition", pathId, "Opacity", 0.26f, "0.35", 0.015f, &err));
        {
            const auto tracks = XamlVsmAndStoryboardCodec::ParseAllTracksFromDom(dom);
            CHECK_TRUE(tracks.size() == 1u);
            CHECK_TRUE(tracks[0].targetName == assignedPathName);
            CHECK_TRUE(tracks[0].keyFrames.size() == 1u);
            CHECK_TRUE(tracks[0].keyFrames[0].value == "0.35");
        }

        // Insert second keyframe at t = 0.60s -> now 2 sorted keyframes
        CHECK_TRUE(XamlVsmAndStoryboardCodec::RecordStoryboardKeyframe(
            dom, "Normal_Transition", pathId, "Opacity", 0.60f, "0.95", 0.015f, &err));
        {
            const auto tracks = XamlVsmAndStoryboardCodec::ParseAllTracksFromDom(dom);
            CHECK_TRUE(tracks.size() == 1u);
            CHECK_TRUE(tracks[0].keyFrames.size() == 2u);
            CHECK_TRUE(std::fabs(tracks[0].keyFrames[0].timeSec - 0.25f) < 0.02f);
            CHECK_TRUE(std::fabs(tracks[0].keyFrames[1].timeSec - 0.60f) < 0.02f);
            CHECK_TRUE(tracks[0].keyFrames[1].value == "0.95");
        }

        // Also record Width on HeroCard and verify Width is animated while MaxWidth is NOT falsely animated
        const std::int32_t heroId = dom.FindElementByName("HeroCard");
        CHECK_TRUE(heroId >= 0);
        CHECK_TRUE(XamlVsmAndStoryboardCodec::RecordStoryboardKeyframe(
            dom, "Normal_Transition", heroId, "Width", 0.50f, "320", 0.015f, &err));
        const std::int32_t heroIdForScale = dom.FindElementByName("HeroCard");
        CHECK_TRUE(heroIdForScale >= 0);
        CHECK_TRUE(XamlVsmAndStoryboardCodec::RecordStoryboardKeyframe(
            dom, "Normal_Transition", heroIdForScale, "RenderTransform.ScaleX", 0.50f, "1.15", 0.015f, &err));

        const std::int32_t heroAfter = dom.FindElementByName("HeroCard");
        CHECK_TRUE(dom.GetAttributeValue(heroAfter, "Width").value_or("") == "240");
        CHECK_TRUE(XamlVsmAndStoryboardCodec::IsElementPropertyAnimated(dom, heroAfter, "Width"));
        CHECK_TRUE(!XamlVsmAndStoryboardCodec::IsElementPropertyAnimated(dom, heroAfter, "MaxWidth"));
        CHECK_TRUE(XamlVsmAndStoryboardCodec::IsElementPropertyAnimated(dom, heroAfter, "RenderTransform"));
        CHECK_TRUE(XamlVsmAndStoryboardCodec::IsElementPropertyAnimated(dom, heroAfter, "ScaleX"));

        // Verify XamlValueSourceKind::AnimatedOrVsm == 5 contract & controller classification
        CHECK_TRUE(static_cast<int>(XamlValueSourceKind::AnimatedOrVsm) == 5);
        EditorTransactionBus bus;
        XamlDesignerController ctrl(bus);
        CHECK_TRUE(ctrl.LoadSource(dom.SourceText(), &err));
        const std::int32_t ctrlPathId = ctrl.Dom().FindElementByName(assignedPathName);
        CHECK_TRUE(ctrlPathId >= 0);
        CHECK_TRUE(XamlVsmAndStoryboardCodec::IsElementPropertyAnimated(ctrl.Dom(), ctrlPathId, "Opacity"));
        CHECK_TRUE(ctrl.ClassifyPropertySource(ctrlPathId, "Opacity") == XamlValueSourceKind::AnimatedOrVsm);
        CHECK_TRUE(ctrl.ClassifyPropertySource(ctrlPathId, "Fill") == XamlValueSourceKind::LocalValue);

        // Remove keyframe at t = 0.60s on Path Opacity -> 1 keyframe remains
        CHECK_TRUE(XamlVsmAndStoryboardCodec::RemoveStoryboardKeyframe(
            dom, "Normal_Transition", dom.FindElementByName(assignedPathName), "Opacity", 0.60f, 0.015f, &err));
        {
            const auto tracks = XamlVsmAndStoryboardCodec::ParseAllTracksFromDom(dom);
            bool checkedPathTrack = false;
            for (const auto& tr : tracks) {
                if (tr.targetName == assignedPathName && tr.targetProperty == "Opacity") {
                    checkedPathTrack = true;
                    CHECK_TRUE(tr.keyFrames.size() == 1u);
                }
            }
            CHECK_TRUE(checkedPathTrack);
        }
    }

    // (c) DoesTargetPropertyMatchAttr precision checks (WPF parens, Brush.Color, Transform, no substring false positives)
    CHECK_TRUE(XamlVsmAndStoryboardCodec::DoesTargetPropertyMatchAttr("(UIElement.Opacity)", "Opacity"));
    CHECK_TRUE(XamlVsmAndStoryboardCodec::DoesTargetPropertyMatchAttr("(Border.Background).(SolidColorBrush.Color)", "Background"));
    CHECK_TRUE(XamlVsmAndStoryboardCodec::DoesTargetPropertyMatchAttr("(UIElement.RenderTransform).(ScaleTransform.ScaleX)", "RenderTransform"));
    CHECK_TRUE(XamlVsmAndStoryboardCodec::DoesTargetPropertyMatchAttr("(UIElement.RenderTransform).(ScaleTransform.ScaleX)", "ScaleX"));
    CHECK_TRUE(XamlVsmAndStoryboardCodec::DoesTargetPropertyMatchAttr("(Canvas.Left)", "Canvas.Left"));
    CHECK_TRUE(!XamlVsmAndStoryboardCodec::DoesTargetPropertyMatchAttr("Width", "MaxWidth"));
    CHECK_TRUE(!XamlVsmAndStoryboardCodec::DoesTargetPropertyMatchAttr("MaxWidth", "Width"));

    // (d) Selection preservation across DOM-ID shift when Storyboard/VSM inserts <Resources>/<VisualStateGroups>
    {
        EditorTransactionBus bus;
        XamlDesignerController ctrl(bus);
        std::string err;
        CHECK_TRUE(ctrl.LoadSource(baseXaml, &err));
        const std::int32_t oldHeroId = ctrl.Dom().FindElementByName("HeroCard");
        CHECK_TRUE(oldHeroId >= 0);
        ctrl.SelectElement(oldHeroId);

        aero::XamlDomDocument working = ctrl.Dom();
        CHECK_TRUE(XamlVsmAndStoryboardCodec::RecordStoryboardKeyframe(
            working, "Normal_Transition", oldHeroId, "Opacity", 0.14f, "0.42", 0.015f, &err));
        CHECK_TRUE(ctrl.Session().ApplySourcePatchFromDesigner(working.SourceText(), "Record Storyboard Keyframe"));
        const std::int32_t shiftedHeroId = ctrl.Dom().FindElementByName("HeroCard");
        CHECK_TRUE(shiftedHeroId > oldHeroId); // Structural insertion shifted element IDs
        ctrl.SelectElement(shiftedHeroId);
        CHECK_TRUE(ctrl.SelectedElementId() == shiftedHeroId);
        const auto* selEl = ctrl.Dom().GetElement(ctrl.SelectedElementId());
        CHECK_TRUE(selEl != nullptr && (selEl->localName.empty() ? selEl->rawName : selEl->localName) == "Border");
    }

    return 0;
}

int TestXamlInspectorPropertyAuditAndFiltering() {
    using namespace aero_studio;

    XamlLanguageService lang;
    const auto borderSchema = lang.InspectTypeSchema("Border");
    const auto buttonSchema = lang.InspectTypeSchema("Button");
    const auto textSchema = lang.InspectTypeSchema("TextBlock");

    auto findProp = [](const XamlReflectedTypeSchema& s, std::string_view name) -> const XamlReflectedProperty* {
        for (const auto& p : s.properties) {
            if (p.name == name) return &p;
        }
        return nullptr;
    };

    // 1. Read-only, internal, and runtime-only properties must NEVER leak into the schema
    for (const char* forbidden : {
             "ActualWidth", "ActualHeight", "DesiredWidth", "DesiredHeight",
             "LayoutX", "LayoutY", "ViewportWidth", "ViewportHeight",
             "PropEpoch", "AncestorChainEpoch", "__nativeHandle", "_internalRootName",
             "Parent", "TemplatedParent", "IsDisposed", "IsMouseOver", "IsFocused",
             "IsPressed", "HasContent", "HasToolTip", "ToolTipBox", "DataContextBox",
             "ContentBox", "AmbientResources", "Resources"}) {
        CHECK_TRUE(findProp(borderSchema, forbidden) == nullptr);
        CHECK_TRUE(findProp(buttonSchema, forbidden) == nullptr);
    }

    // 2. Non-editable complex Object properties must be marked inspectorVisible = false
    for (const char* hiddenObj : {
             "Template", "Effect", "Projection3D", "Transform3D",
             "XYFocusLeft", "XYFocusRight", "FocusVisualStyle", "Child", "ContentTemplate"}) {
        if (const auto* p = findProp(buttonSchema, hiddenObj)) {
            CHECK_TRUE(!p->inspectorVisible);
        }
        if (const auto* p = findProp(borderSchema, hiddenObj)) {
            CHECK_TRUE(!p->inspectorVisible);
        }
    }

    // 3. Structured & enum properties must carry accurate kinds for dedicated editors
    const auto* rto = findProp(borderSchema, "RenderTransformOrigin");
    CHECK_TRUE(rto != nullptr && rto->kindStr == "Point" && rto->inspectorVisible);

    const auto* fd = findProp(borderSchema, "FlowDirection");
    CHECK_TRUE(fd != nullptr && fd->kindStr == "Enum" && fd->inspectorVisible);
    CHECK_TRUE(fd->enumOptionsCsv.find("LeftToRight") != std::string::npos);
    CHECK_TRUE(fd->enumOptionsCsv.find("RightToLeft") != std::string::npos);

    const auto* minW = findProp(borderSchema, "MinWidth");
    CHECK_TRUE(minW != nullptr && minW->kindStr == "Float" && minW->inspectorVisible);

    const auto* cursor = findProp(buttonSchema, "Cursor");
    CHECK_TRUE(cursor != nullptr && cursor->kindStr == "Enum" && cursor->inspectorVisible);

    const auto* txtWrap = findProp(textSchema, "TextWrapping");
    CHECK_TRUE(txtWrap != nullptr && txtWrap->kindStr == "Enum" && txtWrap->inspectorVisible);

    // 4. Total inspector-visible properties on Border must stay lean & curated (not 60+ noisy rows)
    int borderVisibleCount = 0;
    for (const auto& p : borderSchema.properties) {
        if (p.inspectorVisible) ++borderVisibleCount;
    }
    CHECK_TRUE(borderVisibleCount >= 10 && borderVisibleCount <= 38);

    // 5. Verify expanded XAML Designer schema completeness across containers, controls & vector shapes
    const auto gridSchema = lang.InspectTypeSchema("Grid");
    CHECK_TRUE(findProp(gridSchema, "RowSpacing") != nullptr && findProp(gridSchema, "RowSpacing")->kindStr == "Float");
    CHECK_TRUE(findProp(gridSchema, "ColumnSpacing") != nullptr && findProp(gridSchema, "ColumnSpacing")->kindStr == "Float");
    CHECK_TRUE(findProp(gridSchema, "ShowGridLines") != nullptr && findProp(gridSchema, "ShowGridLines")->kindStr == "Bool");

    const auto wrapSchema = lang.InspectTypeSchema("WrapPanel");
    CHECK_TRUE(findProp(wrapSchema, "ItemWidth") != nullptr && findProp(wrapSchema, "ItemWidth")->inspectorVisible);
    CHECK_TRUE(findProp(wrapSchema, "ItemHeight") != nullptr && findProp(wrapSchema, "ItemHeight")->inspectorVisible);

    const auto dockSchema = lang.InspectTypeSchema("DockPanel");
    CHECK_TRUE(findProp(dockSchema, "LastChildFill") != nullptr && findProp(dockSchema, "LastChildFill")->kindStr == "Bool");

    const auto uniSchema = lang.InspectTypeSchema("UniformGrid");
    CHECK_TRUE(findProp(uniSchema, "Rows") != nullptr && findProp(uniSchema, "Rows")->kindStr == "Int");
    CHECK_TRUE(findProp(uniSchema, "Columns") != nullptr && findProp(uniSchema, "Columns")->kindStr == "Int");

    const auto scrollSchema = lang.InspectTypeSchema("ScrollViewer");
    CHECK_TRUE(findProp(scrollSchema, "VerticalScrollBarVisibility") != nullptr &&
               findProp(scrollSchema, "VerticalScrollBarVisibility")->kindStr == "Enum");
    CHECK_TRUE(findProp(scrollSchema, "HorizontalScrollBarVisibility") != nullptr &&
               findProp(scrollSchema, "HorizontalScrollBarVisibility")->kindStr == "Enum");

    const auto tbSchema = lang.InspectTypeSchema("TextBox");
    CHECK_TRUE(findProp(tbSchema, "PlaceholderText") != nullptr && findProp(tbSchema, "PlaceholderText")->inspectorVisible);
    CHECK_TRUE(findProp(tbSchema, "AcceptsReturn") != nullptr && findProp(tbSchema, "AcceptsReturn")->kindStr == "Bool");
    CHECK_TRUE(findProp(tbSchema, "MaxLength") != nullptr && findProp(tbSchema, "MaxLength")->kindStr == "Int");

    const auto listSchema = lang.InspectTypeSchema("ListBox");
    CHECK_TRUE(findProp(listSchema, "ItemsSource") != nullptr && findProp(listSchema, "ItemsSource")->inspectorVisible);
    CHECK_TRUE(findProp(listSchema, "DisplayMemberPath") != nullptr && findProp(listSchema, "DisplayMemberPath")->inspectorVisible);
    CHECK_TRUE(findProp(listSchema, "SelectedValuePath") != nullptr && findProp(listSchema, "SelectedValuePath")->inspectorVisible);

    const auto pathSchema = lang.InspectTypeSchema("Path");
    CHECK_TRUE(findProp(pathSchema, "TrimStart") != nullptr && findProp(pathSchema, "TrimStart")->kindStr == "Float");
    CHECK_TRUE(findProp(pathSchema, "TrimEnd") != nullptr && findProp(pathSchema, "TrimEnd")->kindStr == "Float");
    CHECK_TRUE(findProp(pathSchema, "StrokeDashArray") != nullptr && findProp(pathSchema, "StrokeDashArray")->inspectorVisible);
    CHECK_TRUE(findProp(pathSchema, "StrokeStartLineCap") != nullptr && findProp(pathSchema, "StrokeStartLineCap")->kindStr == "Enum");

    const auto rectSchema = lang.InspectTypeSchema("Rectangle");
    CHECK_TRUE(findProp(rectSchema, "RadiusX") != nullptr && findProp(rectSchema, "RadiusY") != nullptr);

    const auto lineSchema = lang.InspectTypeSchema("Line");
    CHECK_TRUE(findProp(lineSchema, "X1") != nullptr && findProp(lineSchema, "Y2") != nullptr);

    CHECK_TRUE(findProp(textSchema, "FontFamily") != nullptr && findProp(textSchema, "FontFamily")->inspectorVisible);
    CHECK_TRUE(findProp(textSchema, "LineHeight") != nullptr && findProp(textSchema, "CharacterSpacing") != nullptr);
    CHECK_TRUE(findProp(buttonSchema, "CommandParameter") != nullptr && findProp(buttonSchema, "CommandParameter")->inspectorVisible);
    CHECK_TRUE(findProp(borderSchema, "BlendMode") != nullptr && findProp(borderSchema, "BlendMode")->kindStr == "Enum");
    const auto imageSchema = lang.InspectTypeSchema("Image");
    CHECK_TRUE(findProp(borderSchema, "BorderThickness") != nullptr &&
               findProp(borderSchema, "BorderThickness")->kindStr == "Thickness");
    CHECK_TRUE(findProp(imageSchema, "Source") != nullptr && findProp(imageSchema, "Source")->inspectorVisible);
    // Sprite atlas slicing is independent; Image/Border XAML has no runtime NineSlice property.
    CHECK_TRUE(findProp(borderSchema, "NineSlice") == nullptr);
    CHECK_TRUE(findProp(imageSchema, "NineSlice") == nullptr);

    // 6. Verify inline Grid track append helper (implicit 1-track -> 2-track + subsequent append)
    {
        EditorTransactionBus gBus;
        XamlDesignerController gCtrl(gBus);
        CHECK_TRUE(gCtrl.LoadSource("<Grid xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\" x:Name=\"RootG\" xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"></Grid>"));
        const std::int32_t gId = gCtrl.Dom().RootElementId();
        CHECK_TRUE(gCtrl.AppendGridTrack(gId, false, "Auto"));
        CHECK_TRUE(gCtrl.SourceText().find("Grid.RowDefinitions") != std::string::npos);
        CHECK_TRUE(gCtrl.SourceText().find("Height=\"Auto\"") != std::string::npos);
        CHECK_TRUE(gCtrl.AppendGridTrack(gId, true, "240"));
        CHECK_TRUE(gCtrl.SourceText().find("Grid.ColumnDefinitions") != std::string::npos);
        CHECK_TRUE(gCtrl.SourceText().find("Width=\"240\"") != std::string::npos);
    }

    return 0;
}

int TestMotionAuthoringControllerLivePatchUndoAndRiveImport() {
    using namespace aero_studio;

    const std::filesystem::path aeroGuiRoot = std::filesystem::path(AEROGUI2_BUILD_DIR).parent_path();
    const std::filesystem::path heroAmob = aeroGuiRoot / "Samples/MotionGameDemo/Data/hero_knight.amob";
    const std::filesystem::path logoRiv = aeroGuiRoot / "Samples/Rive/Data/logo.riv";
    CHECK_TRUE(std::filesystem::exists(heroAmob));
    CHECK_TRUE(std::filesystem::exists(logoRiv));

    EditorTransactionBus bus;
    MotionAuthoringController ctrl(bus);
    std::string err;
    CHECK_TRUE(ctrl.LoadAmobFile(heroAmob, 0u, 0u, &err));
    CHECK_TRUE(ctrl.IsLoaded());

    const auto sum = ctrl.GetSummary();
    CHECK_TRUE(sum.nodeCount >= 4u);
    CHECK_TRUE(sum.clipCount >= 2u);
    CHECK_TRUE(sum.trackCount >= 2u);
    CHECK_TRUE(sum.keyframeCount >= 4u);
    CHECK_TRUE(sum.colliderCount >= 1u);
    CHECK_TRUE(sum.layerCount >= 1u);

    // 1. Track & Bezier F-Curve sampling via MotionEditor_SampleCubicBezier
    const auto tracks = ctrl.GetClipTracks(0u);
    CHECK_TRUE(!tracks.empty());
    std::vector<double> curveT;
    std::vector<float> curveV;
    CHECK_TRUE(ctrl.SampleTrackCurvePoints(tracks[0].globalIndex, 32u, curveT, curveV));
    CHECK_TRUE(curveT.size() == 32u && curveV.size() == 32u);

    // 2. 60fps CoW LivePatch Drag -> single Undo transaction, preserving SM state
    const auto origKeys = ctrl.GetTrackKeyframes(tracks[0].globalIndex);
    CHECK_TRUE(!origKeys.empty());
    const std::uint32_t targetKfIdx = origKeys[0].globalIndex;
    const float origVal = origKeys[0].scalarValue;

    const std::size_t undoBefore = bus.UndoCount();
    CHECK_TRUE(ctrl.BeginLiveDrag());
    for (int step = 1; step <= 6; ++step) {
        motion_editor_keyframe_t kf{};
        CHECK_TRUE(MotionEditor_GetKeyframeInfo(ctrl.SessionHandle(), targetKfIdx, &kf) == MOTION_EDITOR_OK);
        kf.scalar_value = origVal + static_cast<float>(step) * 2.5f;
        CHECK_TRUE(ctrl.PatchKeyframeLive(targetKfIdx, kf));
    }
    CHECK_TRUE(ctrl.EndLiveDrag("Drag Hero Keyframe"));
    CHECK_TRUE(bus.UndoCount() == undoBefore + 1u);

    motion_editor_keyframe_t patchedKf{};
    CHECK_TRUE(MotionEditor_GetKeyframeInfo(ctrl.SessionHandle(), targetKfIdx, &patchedKf) == MOTION_EDITOR_OK);
    CHECK_TRUE(std::fabs(patchedKf.scalar_value - (origVal + 15.0f)) < 1e-3f);

    CHECK_TRUE(bus.Undo());
    CHECK_TRUE(MotionEditor_GetKeyframeInfo(ctrl.SessionHandle(), targetKfIdx, &patchedKf) == MOTION_EDITOR_OK);
    CHECK_TRUE(std::fabs(patchedKf.scalar_value - origVal) < 1e-3f);

    CHECK_TRUE(bus.Redo());
    CHECK_TRUE(MotionEditor_GetKeyframeInfo(ctrl.SessionHandle(), targetKfIdx, &patchedKf) == MOTION_EDITOR_OK);
    CHECK_TRUE(std::fabs(patchedKf.scalar_value - (origVal + 15.0f)) < 1e-3f);

    // 3. Non-destructive Scrub + StateMachine Graph Projection + Live Trigger Highlight
    std::vector<motion_editor_node_pose_t> scrubbedPoses;
    const auto scrubClips = ctrl.GetClips();
    CHECK_TRUE(!scrubClips.empty() && std::isfinite(scrubClips[0].durationSec) && scrubClips[0].durationSec > 0.0f);
    CHECK_TRUE(ctrl.ScrubClip(0u, -2.0f, &scrubbedPoses));
    CHECK_TRUE(ctrl.CurrentTime() == 0.0f);
    CHECK_TRUE(ctrl.ScrubActiveClip(scrubClips[0].durationSec + 999.0f));
    CHECK_TRUE(ctrl.CurrentTime() == scrubClips[0].durationSec);
    CHECK_TRUE(!ctrl.ScrubActiveClip(std::numeric_limits<float>::quiet_NaN()));
    CHECK_TRUE(!ctrl.ScrubActiveClip(std::numeric_limits<float>::infinity()));
    CHECK_TRUE(ctrl.CurrentTime() == scrubClips[0].durationSec);
    CHECK_TRUE(ctrl.ScrubClip(0u, 0.25f, &scrubbedPoses));
    CHECK_TRUE(scrubbedPoses.size() == sum.nodeCount);

    const auto graphBefore = ctrl.BuildStateMachineGraphView(0u);
    CHECK_TRUE(graphBefore.nodes.size() >= 2u);
    CHECK_TRUE(!graphBefore.links.empty());
    bool hadActiveNode = false;
    for (const auto& n : graphBefore.nodes) {
        if (n.isActiveRuntime) hadActiveNode = true;
    }
    CHECK_TRUE(hadActiveNode);

    CHECK_TRUE(ctrl.FireTriggerByName("Trig_Slash"));
    CHECK_TRUE(ctrl.Step(0.05f, nullptr));
    const auto liveLayers = ctrl.QueryLayerStates();
    CHECK_TRUE(!liveLayers.empty());
    CHECK_TRUE(liveLayers[0].currentStateName == "Slash");

    // 4. Hitbox/Collider authoring + World gizmo readback + Undo/Redo
    const std::uint32_t colBefore = ctrl.GetSummary().colliderCount;
    motion_editor_collider_t newCol{};
    newCol.bone_node_index = 0u;
    newCol.shape = 1u; // OBB
    newCol.role = 0u;  // Hitbox
    newCol.layer_mask = 1u;
    newCol.offset_x = 18.0f;
    newCol.offset_y = -4.0f;
    newCol.half_w = 22.0f;
    newCol.half_h = 12.0f;
    std::snprintf(newCol.name, sizeof(newCol.name), "%s", "StudioAddedHitbox");
    std::uint32_t newColIdx = MOTION_EDITOR_INVALID_INDEX;
    CHECK_TRUE(ctrl.AddCollider(newCol, &newColIdx));
    CHECK_TRUE(ctrl.GetSummary().colliderCount == colBefore + 1u);
    const auto worldCols = ctrl.QueryWorldColliders();
    CHECK_TRUE(worldCols.size() == colBefore + 1u);
    CHECK_TRUE(bus.Undo());
    CHECK_TRUE(ctrl.GetSummary().colliderCount == colBefore);
    CHECK_TRUE(bus.Redo());
    CHECK_TRUE(ctrl.GetSummary().colliderCount == colBefore + 1u);

    // 5. Phase 2: Node selection, 2D world matrices, picking, Gizmo hit-testing, live drag + Undo
    {
        const auto allNodes = ctrl.GetNodes();
        CHECK_TRUE(allNodes.size() >= 2u);
        const std::uint32_t selIdx = ctrl.SelectedNodeIndex();
        CHECK_TRUE(selIdx != MOTION_EDITOR_INVALID_INDEX && selIdx < allNodes.size());
        CHECK_TRUE(ctrl.SelectNode(1u));
        CHECK_TRUE(ctrl.SelectedNodeIndex() == 1u);

        float abW = 0.0f, abH = 0.0f;
        CHECK_TRUE(ctrl.GetArtboardSize(abW, abH));
        CHECK_TRUE(abW > 0.0f && abH > 0.0f);

        std::vector<aero::motion::MotionMat2D> worldMats;
        CHECK_TRUE(ctrl.ComputeNodeWorldMatrices(worldMats));
        CHECK_TRUE(worldMats.size() == allNodes.size());

        const float px = worldMats[1u].tx;
        const float py = worldMats[1u].ty;
        // Drawn vector shapes (kind == 2) are picked via PickVectorNodeAtArtboardPoint, not
        // by their unrelated node origin; verify PickNodeAtArtboardPoint on a non-Shape rig node.
        std::uint32_t rigPickIdx = MOTION_EDITOR_INVALID_INDEX;
        for (std::size_t i = 1u; i < allNodes.size(); ++i) {
            if (!allNodes[i].hidden && allNodes[i].kind != 2u) {
                rigPickIdx = static_cast<std::uint32_t>(i);
                break;
            }
        }
        if (rigPickIdx != MOTION_EDITOR_INVALID_INDEX) {
            const float rpx = worldMats[rigPickIdx].tx;
            const float rpy = worldMats[rigPickIdx].ty;
            const std::uint32_t picked = ctrl.PickNodeAtArtboardPoint(rpx + 2.0f, rpy - 2.0f, 20.0f);
            CHECK_TRUE(picked != MOTION_EDITOR_INVALID_INDEX);
        }

        // Gizmo hit-testing across Translate (XY/X/Y), Rotate (Z), Scale (Center/X/Y)
        CHECK_TRUE(ctrl.HitTestGizmoAtArtboardPoint(px, py, StudioGizmoMode::Translate, 60.0f) == StudioGizmoAxis::XY);
        CHECK_TRUE(ctrl.HitTestGizmoAtArtboardPoint(px + 42.0f, py, StudioGizmoMode::Translate, 60.0f) == StudioGizmoAxis::X);
        CHECK_TRUE(ctrl.HitTestGizmoAtArtboardPoint(px, py + 42.0f, StudioGizmoMode::Translate, 60.0f) == StudioGizmoAxis::Y);
        CHECK_TRUE(ctrl.HitTestGizmoAtArtboardPoint(px + 51.0f, py, StudioGizmoMode::Rotate, 60.0f) == StudioGizmoAxis::Z);
        CHECK_TRUE(ctrl.HitTestGizmoAtArtboardPoint(px, py, StudioGizmoMode::Scale, 60.0f) == StudioGizmoAxis::Center);
        CHECK_TRUE(ctrl.HitTestGizmoAtArtboardPoint(px + 45.0f, py, StudioGizmoMode::Scale, 60.0f) == StudioGizmoAxis::X);

        // BuildViewportGizmos emits Line2D skeleton + gizmo + collider wireframes
        StudioGizmoDrawList gizmos;
        ctrl.BuildViewportGizmos(StudioGizmoMode::Translate, StudioGizmoAxis::X, StudioGizmoAxis::None, true, gizmos, 60.0f);
        CHECK_TRUE(!gizmos.commands.empty());
        bool sawGizmoHandle = false;
        bool sawColliderWire = false;
        for (const auto& cmd : gizmos.commands) {
            if (cmd.pickId >= 0x1000u && cmd.pickId < 0x2000u) sawGizmoHandle = true;
            if (cmd.pickId >= 0x2000u) sawColliderWire = true;
        }
        CHECK_TRUE(sawGizmoHandle);
        CHECK_TRUE(sawColliderWire);

        // Live node drag session -> single atomic Undo/Redo
        const auto ndBefore = ctrl.GetNodes()[1u];
        CHECK_TRUE(ctrl.BeginLiveDrag());
        CHECK_TRUE(ctrl.PatchNodeRestTransformLive(1u, ndBefore.x + 15.0f, ndBefore.y + 8.0f, ndBefore.rotationRad, ndBefore.scaleX, ndBefore.scaleY, ndBefore.opacity, ndBefore.hidden));
        CHECK_TRUE(ctrl.PatchNodeRestTransformLive(1u, ndBefore.x + 32.0f, ndBefore.y + 12.0f, ndBefore.rotationRad, ndBefore.scaleX, ndBefore.scaleY, ndBefore.opacity, ndBefore.hidden));
        CHECK_TRUE(ctrl.EndLiveDrag("Gizmo Move Node"));
        CHECK_TRUE(std::fabs(ctrl.GetNodes()[1u].x - (ndBefore.x + 32.0f)) < 1e-3f);
        CHECK_TRUE(bus.Undo());
        CHECK_TRUE(std::fabs(ctrl.GetNodes()[1u].x - ndBefore.x) < 1e-3f);
        CHECK_TRUE(bus.Redo());
        CHECK_TRUE(std::fabs(ctrl.GetNodes()[1u].x - (ndBefore.x + 32.0f)) < 1e-3f);
    }

    // 5b. Phase 3: StateMachine transition Add/Remove + Undo/Redo, node layout override, and IK override
    {
        const auto states = ctrl.GetLayerStates(0u);
        CHECK_TRUE(states.size() >= 2u);
        CHECK_TRUE(ctrl.SelectState(1u));
        CHECK_TRUE(ctrl.SelectedStateIndex() == 1u);

        const auto trBefore = ctrl.GetLayerTransitions(0u);
        std::uint32_t addedTrIdx = MOTION_EDITOR_INVALID_INDEX;
        CHECK_TRUE(ctrl.AddStateTransition(0u, 1u, 0u, 0.22f, &addedTrIdx));
        CHECK_TRUE(addedTrIdx != MOTION_EDITOR_INVALID_INDEX);
        CHECK_TRUE(ctrl.GetLayerTransitions(0u).size() == trBefore.size() + 1u);
        CHECK_TRUE(bus.Undo());
        CHECK_TRUE(ctrl.GetLayerTransitions(0u).size() == trBefore.size());
        CHECK_TRUE(bus.Redo());
        CHECK_TRUE(ctrl.GetLayerTransitions(0u).size() == trBefore.size() + 1u);

        CHECK_TRUE(ctrl.RemoveStateTransition(addedTrIdx));
        CHECK_TRUE(ctrl.GetLayerTransitions(0u).size() == trBefore.size());
        CHECK_TRUE(bus.Undo());
        CHECK_TRUE(ctrl.GetLayerTransitions(0u).size() == trBefore.size() + 1u);

        ctrl.SetStateGraphNodePosition(0u, 1u, 410.0f, 225.0f);
        const auto proj = ctrl.BuildStateMachineGraphView(0u);
        CHECK_TRUE(proj.nodes.size() >= 2u);
        CHECK_TRUE(std::fabs(proj.nodes[1u].x - 410.0f) < 1e-3f);
        CHECK_TRUE(std::fabs(proj.nodes[1u].y - 225.0f) < 1e-3f);

        CHECK_TRUE(ctrl.SetIkTargetOverride(1u, 180.0f, 95.0f));
        const auto evalPoses = ctrl.GetEvaluatedNodes();
        CHECK_TRUE(evalPoses.size() > 1u);
        CHECK_TRUE(std::fabs(evalPoses[1u].x - 180.0f) < 1e-2f);
        CHECK_TRUE(std::fabs(evalPoses[1u].y - 95.0f) < 1e-2f);
        CHECK_TRUE(ctrl.ClearIkTargetOverride(1u));
    }

    // 5c. Phase 4: CreateBlankDocument + Input & TransitionCondition authoring + Undo/Redo
    {
        EditorTransactionBus blankBus;
        MotionAuthoringController blankCtrl(blankBus);
        std::string blankErr;
        CHECK_TRUE(blankCtrl.CreateBlankDocument("StarterHero", 600.0f, 400.0f, &blankErr));
        CHECK_TRUE(blankCtrl.IsLoaded());
        const auto bSum = blankCtrl.GetSummary();
        CHECK_TRUE(bSum.artboardCount == 1u && bSum.nodeCount == 3u && bSum.clipCount == 1u && bSum.inputCount == 2u);

        std::uint32_t speedIdx = MOTION_EDITOR_INVALID_INDEX;
        CHECK_TRUE(blankCtrl.AddInput("MoveSpeed", 0u, 0.0f, &speedIdx));
        CHECK_TRUE(blankCtrl.GetSummary().inputCount == 3u);
        CHECK_TRUE(blankBus.Undo());
        CHECK_TRUE(blankCtrl.GetSummary().inputCount == 2u);
        CHECK_TRUE(blankBus.Redo());
        CHECK_TRUE(blankCtrl.GetSummary().inputCount == 3u);

        const auto trs = blankCtrl.GetLayerTransitions(0u);
        CHECK_TRUE(trs.size() >= 2u);
        const std::uint32_t idleToActTr = trs[1u].globalIndex;
        const std::size_t condBefore = blankCtrl.GetTransitionConditions(idleToActTr).size();
        std::uint32_t newCondGlobal = MOTION_EDITOR_INVALID_INDEX;
        CHECK_TRUE(blankCtrl.AddTransitionCondition(idleToActTr, speedIdx, 5u /* > */, 1.25f, &newCondGlobal));
        CHECK_TRUE(blankCtrl.GetTransitionConditions(idleToActTr).size() == condBefore + 1u);
        CHECK_TRUE(blankCtrl.PatchTransitionCondition(newCondGlobal, speedIdx, 3u /* >= */, 3.5f));
        const auto condAfterPatch = blankCtrl.GetTransitionConditions(idleToActTr);
        CHECK_TRUE(condAfterPatch.back().op == 3u && std::fabs(condAfterPatch.back().threshold - 3.5f) < 1e-3f);
        CHECK_TRUE(blankBus.Undo());
        CHECK_TRUE(std::fabs(blankCtrl.GetTransitionConditions(idleToActTr).back().threshold - 1.25f) < 1e-3f);
        CHECK_TRUE(blankCtrl.RemoveTransitionCondition(idleToActTr, static_cast<std::uint32_t>(condBefore)));
        CHECK_TRUE(blankCtrl.GetTransitionConditions(idleToActTr).size() == condBefore);
        CHECK_TRUE(blankCtrl.RemoveInput(speedIdx));
        CHECK_TRUE(blankCtrl.GetSummary().inputCount == 2u);
    }

    // 6. .amob Save & Reload round-trip
    const ScopedTempDir tmpDirGuard("motion_authoring");
    const auto& tmpDir = tmpDirGuard.path;
    const auto outAmob = tmpDir / "hero_edited.amob";
    CHECK_TRUE(ctrl.SaveAmobFile(outAmob, &err));
    CHECK_TRUE(std::filesystem::exists(outAmob));

    EditorTransactionBus bus2;
    MotionAuthoringController reloadCtrl(bus2);
    CHECK_TRUE(reloadCtrl.LoadAmobFile(outAmob, 0u, 0u, &err));
    CHECK_TRUE(reloadCtrl.GetSummary().colliderCount == colBefore + 1u);

    // 6. Real .riv import -> MotionAuthoringController + AssetDatabase classification
    std::vector<MotionDiagnosticView> riveDiags;
    CHECK_TRUE(reloadCtrl.ImportRiveFile(logoRiv, 0u, 0u, &riveDiags, &err));
    CHECK_TRUE(reloadCtrl.GetSummary().nodeCount >= 1u);
    const auto riveOutAmob = tmpDir / "logo_imported.amob";
    CHECK_TRUE(reloadCtrl.SaveAmobFile(riveOutAmob, &err));
    CHECK_TRUE(std::filesystem::exists(riveOutAmob));

    AssetDatabase db;
    CHECK_TRUE(db.OpenProjectRoot(tmpDir, &err));
    const auto motionAssets = db.AssetsOfKind(AssetKind::Motion);
    CHECK_TRUE(motionAssets.size() >= 2u);

    // 7. M2 Controller APIs: IsIkConstrainedOrTarget & PatchTrackSpring + Undo/Redo
    MotionAuthoringController ikCtrl(bus2);
    CHECK_TRUE(ikCtrl.LoadAmobFile(outAmob, 0u, 0u, &err));
    CHECK_TRUE(!ikCtrl.IsIkConstrainedOrTarget(99999u));
    for (const auto targetIdx : ikCtrl.GetIkTargetNodeIndices()) {
        CHECK_TRUE(ikCtrl.IsIkConstrainedOrTarget(targetIdx));
    }
    const auto ikTracks = ikCtrl.GetClipTracks(ikCtrl.ActiveClipIndex());
    if (!ikTracks.empty()) {
        const std::uint32_t trG = ikTracks[0].globalIndex;
        const float origStiff = ikTracks[0].springStiffness;
        CHECK_TRUE(ikCtrl.PatchTrackSpring(trG, 240.0f, 22.0f, 1.4f, "TestSpring"));
        const auto afterPatch = ikCtrl.GetClipTracks(ikCtrl.ActiveClipIndex());
        CHECK_TRUE(std::fabs(afterPatch[0].springStiffness - 240.0f) < 1e-3f);
        CHECK_TRUE(std::fabs(afterPatch[0].springDamping - 22.0f) < 1e-3f);
        CHECK_TRUE(std::fabs(afterPatch[0].springMass - 1.4f) < 1e-3f);
        CHECK_TRUE(bus2.Undo());
        const auto afterUndo = ikCtrl.GetClipTracks(ikCtrl.ActiveClipIndex());
        CHECK_TRUE(std::fabs(afterUndo[0].springStiffness - origStiff) < 1e-3f);
        CHECK_TRUE(bus2.Redo());
        const auto afterRedo = ikCtrl.GetClipTracks(ikCtrl.ActiveClipIndex());
        CHECK_TRUE(std::fabs(afterRedo[0].springStiffness - 240.0f) < 1e-3f);
    }

    // 8. M2 Structural Motion APIs: AddNode, CreateAndBindIkRig, AddTrack, AutoKeyNodeTransform, RemoveNode + Undo/Redo
    CHECK_TRUE(MotionAuthoringController::NodeKindDisplayName(1u) == "Bone");
    CHECK_TRUE(MotionAuthoringController::NodeKindDisplayName(2u) == "Shape");
    {
        EditorTransactionBus mBus;
        MotionAuthoringController mCtrl(mBus);
        CHECK_TRUE(mCtrl.CreateBlankDocument("RigArtboard", 400.0f, 300.0f, &err));
        const std::uint32_t nodesBefore = mCtrl.GetSummary().nodeCount;
        std::uint32_t boneIdx = MOTION_EDITOR_INVALID_INDEX;
        CHECK_TRUE(mCtrl.AddNode(1u, 1u, "ForeArm", 24.0f, 0.0f, 32.0f, &boneIdx));
        CHECK_TRUE(mCtrl.GetSummary().nodeCount == nodesBefore + 1u);
        const auto nodesAfterAdd = mCtrl.GetNodes();
        CHECK_TRUE(boneIdx < nodesAfterAdd.size() && nodesAfterAdd[boneIdx].kind == 1u);
        CHECK_TRUE(mCtrl.SelectedNodeIndex() == boneIdx);
        {
            std::vector<aero::motion::MotionMat2D> mWorld;
            CHECK_TRUE(mCtrl.ComputeNodeWorldMatrices(mWorld) && boneIdx < mWorld.size());
            CHECK_TRUE(mCtrl.PickNodeAtArtboardPoint(mWorld[boneIdx].tx + 2.0f, mWorld[boneIdx].ty - 2.0f, 20.0f) == boneIdx);
        }
        CHECK_TRUE(mBus.Undo());
        CHECK_TRUE(mCtrl.GetSummary().nodeCount == nodesBefore);
        CHECK_TRUE(mCtrl.SelectedNodeIndex() != MOTION_EDITOR_INVALID_INDEX);
        CHECK_TRUE(mCtrl.SelectedNodeIndex() < mCtrl.GetNodes().size());
        CHECK_TRUE(mBus.Redo());
        CHECK_TRUE(mCtrl.GetSummary().nodeCount == nodesBefore + 1u);

        std::uint32_t ikTargetIdx = MOTION_EDITOR_INVALID_INDEX;
        CHECK_TRUE(mCtrl.CreateAndBindIkRig(boneIdx, &ikTargetIdx));
        CHECK_TRUE(ikTargetIdx != MOTION_EDITOR_INVALID_INDEX);
        CHECK_TRUE(!mCtrl.GetIkTargetNodeIndices().empty());
        CHECK_TRUE(mCtrl.IsIkConstrainedOrTarget(ikTargetIdx));
        CHECK_TRUE(mCtrl.SetIkTargetOverride(ikTargetIdx, 50.0f, 60.0f));
        CHECK_TRUE(!mCtrl.ActiveIkOverrideNodes().empty());
        CHECK_TRUE(mBus.Undo());
        CHECK_TRUE(mCtrl.GetIkTargetNodeIndices().empty());
        CHECK_TRUE(mCtrl.ActiveIkOverrideNodes().empty());
        CHECK_TRUE(mCtrl.SelectedNodeIndex() < mCtrl.GetNodes().size());
        CHECK_TRUE(mBus.Redo());
        CHECK_TRUE(mCtrl.IsIkConstrainedOrTarget(ikTargetIdx));

        const std::uint32_t tracksBefore = mCtrl.GetSummary().trackCount;
        std::uint32_t addedTrackGlobal = MOTION_EDITOR_INVALID_INDEX;
        CHECK_TRUE(mCtrl.AddTrack(0u, boneIdx, 8u /* Opacity */, &addedTrackGlobal));
        CHECK_TRUE(mCtrl.GetSummary().trackCount == tracksBefore + 1u);
        const auto tracksAfterAdd = mCtrl.GetClipTracks(0u);
        CHECK_TRUE(!tracksAfterAdd.empty());
        CHECK_TRUE(mCtrl.SelectLocalTrack(static_cast<std::uint32_t>(tracksAfterAdd.size() - 1u)));
        CHECK_TRUE(mBus.Undo());
        CHECK_TRUE(mCtrl.GetSummary().trackCount == tracksBefore);
        {
            const auto tracksAfterUndo = mCtrl.GetClipTracks(mCtrl.ActiveClipIndex());
            CHECK_TRUE(tracksAfterUndo.empty() ? (mCtrl.ActiveLocalTrackIndex() == 0u)
                                               : (mCtrl.ActiveLocalTrackIndex() < tracksAfterUndo.size()));
        }
        CHECK_TRUE(mBus.Redo());
        CHECK_TRUE(mCtrl.GetSummary().trackCount == tracksBefore + 1u);

        mCtrl.SetAutoKeyEnabled(true);
        CHECK_TRUE(mCtrl.IsAutoKeyEnabled());
        CHECK_TRUE(mCtrl.PatchNodeRestTransform(boneIdx, 42.0f, 18.0f, 0.25f, 1.0f, 1.0f, 1.0f, false));
        const std::uint32_t keysBeforeAuto = mCtrl.GetSummary().keyframeCount;
        CHECK_TRUE(mCtrl.AutoKeyNodeTransform(boneIdx, 0.35f));
        CHECK_TRUE(mCtrl.GetSummary().keyframeCount >= keysBeforeAuto + 3u);
        CHECK_TRUE(mBus.Undo());
        CHECK_TRUE(mCtrl.GetSummary().keyframeCount == keysBeforeAuto);

        CHECK_TRUE(!mCtrl.RemoveNode(0u)); // Root cannot be deleted
        const std::uint32_t countBeforeDel = mCtrl.GetSummary().nodeCount;
        CHECK_TRUE(mCtrl.RemoveNode(ikTargetIdx));
        CHECK_TRUE(mCtrl.GetSummary().nodeCount == countBeforeDel - 1u);
        CHECK_TRUE(mBus.Undo());
        CHECK_TRUE(mCtrl.GetSummary().nodeCount == countBeforeDel);

        // Post-Undo selection clamp + immediate PatchNodeRestTransform coherence
        std::uint32_t tempBoneIdx = MOTION_EDITOR_INVALID_INDEX;
        CHECK_TRUE(mCtrl.AddNode(0u, 1u, "TempUndoBone", 10.0f, 20.0f, 28.0f, &tempBoneIdx));
        CHECK_TRUE(mCtrl.SelectedNodeIndex() == tempBoneIdx);
        CHECK_TRUE(mBus.Undo());
        CHECK_TRUE(mCtrl.SelectedNodeIndex() != MOTION_EDITOR_INVALID_INDEX);
        CHECK_TRUE(mCtrl.SelectedNodeIndex() < mCtrl.GetNodes().size());
        CHECK_TRUE(mCtrl.PatchNodeRestTransform(mCtrl.SelectedNodeIndex(), 12.0f, 34.0f, 0.0f, 1.0f, 1.0f, 1.0f, false));
    }

    return 0;
}

int TestM3DesignDataPresetsAssetDepsAndMotionUndo() {
    using namespace aero_studio;

    // 1. Design Data Presets (Default / Empty / Legendary / LocalizationLong) non-destructive preview
    {
        const std::string rawXaml =
            "<Window xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
            "        xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\">\n"
            "    <StackPanel>\n"
            "        <TextBlock x:Name=\"TitleText\" Text=\"Energy: 40 / 100\"/>\n"
            "        <TextBlock x:Name=\"ScoreLabel\" Text=\"{Binding TitleText}\"/>\n"
            "        <ProgressBar x:Name=\"EnergyBar\" Value=\"{Binding EnergyBar}\"/>\n"
            "        <MotionView x:Name=\"BoostOrb\" Source=\"animations/BoostOrb.amob\" StateMachine=\"SkillOrbSM\"/>\n"
            "    </StackPanel>\n"
            "</Window>\n";
        aero::XamlDomDocument dom;
        std::string perr;
        CHECK_TRUE(aero::XamlDomDocument::Parse(rawXaml, dom, &perr));

        const std::string jDef = XamlDesignDataSynthesizer::BuildPresetSampleJson(dom, {}, "Default");
        const std::string jEmp = XamlDesignDataSynthesizer::BuildPresetSampleJson(dom, {}, "Empty");
        const std::string jLeg = XamlDesignDataSynthesizer::BuildPresetSampleJson(dom, {}, "Legendary");
        const std::string jLoc = XamlDesignDataSynthesizer::BuildPresetSampleJson(dom, {}, "LocalizationLong");

        const std::string pDef = XamlDesignDataSynthesizer::BuildDesignTimePreviewXaml(rawXaml, jDef, true);
        const std::string pEmp = XamlDesignDataSynthesizer::BuildDesignTimePreviewXaml(rawXaml, jEmp, true);
        const std::string pLeg = XamlDesignDataSynthesizer::BuildDesignTimePreviewXaml(rawXaml, jLeg, true);
        const std::string pLoc = XamlDesignDataSynthesizer::BuildDesignTimePreviewXaml(rawXaml, jLoc, true);

        CHECK_TRUE(pLeg.find("OVERDRIVE: LEGENDARY BEACON") != std::string::npos);
        CHECK_TRUE(pEmp.find("Value=\"0.0\"") != std::string::npos || pEmp.find("Value=\"0\"") != std::string::npos);
        CHECK_TRUE(pLoc.find("EXTENDED LOCALIZATION DIAGNOSTIC") != std::string::npos);
        CHECK_TRUE(pLeg != pDef && pEmp != pLeg && pLoc != pLeg);
        // Raw source stays untouched
        CHECK_TRUE(rawXaml.find("Energy: 40 / 100") != std::string::npos);
        CHECK_TRUE(rawXaml.find("OVERDRIVE: LEGENDARY BEACON") == std::string::npos);
    }

    // 2. XamlLanguageService MotionView schema & MotionEvent
    {
        XamlLanguageService langSvc;
        const auto mvSchema = langSvc.InspectTypeSchema("MotionView");
        bool hasSource = false, hasSm = false, hasSpeed = false, hasEvent = false;
        for (const auto& p : mvSchema.properties) {
            if (p.name == "Source") hasSource = true;
            if (p.name == "StateMachine") hasSm = true;
            if (p.name == "Speed") hasSpeed = true;
        }
        for (const auto& ev : mvSchema.events) {
            if (ev == "MotionEvent") hasEvent = true;
        }
        CHECK_TRUE(hasSource && hasSm && hasSpeed && hasEvent);
        const auto stage = langSvc.InspectTypeSchema("fx:MotionStage");
        CHECK_TRUE(std::any_of(stage.properties.begin(), stage.properties.end(),
            [](const auto& prop) { return prop.name == "CameraZoom"; }));
    }

    // 3. AssetDatabase two-pass .ascene/.xaml -> .amob dependency resolution, path rewrite & ProjectValidator <MotionView>
    {
        const ScopedTempDir tmpProjGuard("m3_asset_deps");
        const auto& tmpProj = tmpProjGuard.path;
        std::error_code ec;
        std::filesystem::create_directories(tmpProj / "scenes", ec);
        std::filesystem::create_directories(tmpProj / "ui", ec);
        std::filesystem::create_directories(tmpProj / "animations", ec);

        // Create a valid .amob file via MotionAuthoringController
        {
            EditorTransactionBus mBus;
            MotionAuthoringController mCtrl(mBus);
            std::string err;
            CHECK_TRUE(mCtrl.CreateBlankDocument("OrbArt", 256.0f, 256.0f, &err));
            CHECK_TRUE(mCtrl.SaveAmobFile(tmpProj / "animations/Orb.amob", &err));
        }
        {
            std::ofstream out(tmpProj / "scenes/Main.ascene", std::ios::binary);
            out << "@aero-scene guid=11111111-1111-4111-8111-111111111111 version=1 name=\"Main\"\n"
                << "[entity id=1]\nname=\"Hud\"\nparent=0\nactive=true\n"
                << "card.add=\"UiDocumentMount\"\nprop.UiDocumentMount.XamlPath=\"ui/Hud.xaml\"\n"
                << "[entity id=2]\nname=\"OrbEnt\"\nparent=0\nactive=true\n"
                << "card.add=\"MotionScene\"\nprop.MotionScene.Source=\"animations/Orb.amob\"\n";
        }
        {
            std::ofstream out(tmpProj / "ui/Hud.xaml", std::ios::binary);
            out << "<!-- @aero-asset guid=22222222-2222-4222-8222-222222222222 -->\n"
                << "<Window xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
                << "        xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\">\n"
                << "    <StackPanel xmlns:fx=\"clr-namespace:Aero.UI.Motion;assembly=Aero.UI.Motion\">\n"
                << "        <fx:MotionView x:Name=\"GoodOrb\" Source='animations/Orb.amob'/>\n"
                << "        <fx:MotionView x:Name=\"BrokenOrb\" Source=\"animations/MissingOrb.amob\"/>\n"
                << "        <fx:MotionView xmlns:fx=\"using:Other\" Source=\"animations/Orb.amob\"/>\n"
                << "        <!-- <MotionView Source=\"animations/Orb.amob\"/> -->\n"
                << "    </StackPanel>\n"
                << "</Window>\n";
        }

        AssetDatabase db;
        std::string err;
        CHECK_TRUE(db.OpenProjectRoot(tmpProj, &err));
        const AssetRecord* orbRec = db.FindByRelativePath("animations/Orb.amob");
        CHECK_TRUE(orbRec != nullptr);
        const auto refs = db.GetReferencers(orbRec->guid);
        CHECK_TRUE(refs.size() >= 2u);

        ProjectValidator validator;
        ProjectSettings ps;
        ps.startupScenePath = "scenes/Main.ascene";
        ps.startupXamlPath = "ui/Hud.xaml";
        const auto report = validator.Validate(db, ps, nullptr, {});
        bool sawBrokenMotionView = false;
        for (const auto& iss : report.issues) {
            if (iss.category == ValidationCategory::BrokenAssetRef &&
                iss.propertyPath == "MotionView/Source" &&
                iss.brokenTarget == "animations/MissingOrb.amob") {
                sawBrokenMotionView = true;
            }
        }
        CHECK_TRUE(sawBrokenMotionView);

        std::vector<std::string> updatedFiles;
        CHECK_TRUE(db.UpdateAssetPathReferences("animations/Orb.amob", "animations/OrbRenamed.amob", &updatedFiles));
        CHECK_TRUE(updatedFiles.size() >= 2u);
        std::ifstream renamed(tmpProj / "ui/Hud.xaml", std::ios::binary);
        const std::string updated((std::istreambuf_iterator<char>(renamed)), std::istreambuf_iterator<char>());
        CHECK_TRUE(updated.find("GoodOrb\" Source='animations/OrbRenamed.amob'") != std::string::npos);
        CHECK_TRUE(updated.find("using:Other\" Source=\"animations/Orb.amob\"") != std::string::npos);
        CHECK_TRUE(updated.find("<!-- <MotionView Source=\"animations/Orb.amob\"/> -->") != std::string::npos);
    }

    // 4. MotionAuthoringController ClampSelectionAndIndices synchronous eval refresh on Undo
    {
        EditorTransactionBus mBus;
        MotionAuthoringController mCtrl(mBus);
        std::string err;
        CHECK_TRUE(mCtrl.CreateBlankDocument("SyncUndoArt", 256.0f, 256.0f, &err));
        std::uint32_t boneIdx = MOTION_EDITOR_INVALID_INDEX;
        CHECK_TRUE(mCtrl.AddNode(0u, 1u, "ArmBone", 0.0f, 0.0f, 40.0f, &boneIdx));
        std::uint32_t ikIdx = MOTION_EDITOR_INVALID_INDEX;
        CHECK_TRUE(mCtrl.CreateAndBindIkRig(boneIdx, &ikIdx));
        CHECK_TRUE(mCtrl.SetIkTargetOverride(ikIdx, 95.0f, 45.0f));
        CHECK_TRUE(mBus.Undo());
        CHECK_TRUE(mCtrl.ActiveIkOverrideNodes().empty());
        const auto evals = mCtrl.GetEvaluatedNodes();
        CHECK_TRUE(boneIdx < evals.size());

        // 5. Bug 2: MotionEditor_PatchTrackSpring rejects +Inf / -Inf / NaN
        const auto mTracks = mCtrl.GetClipTracks(mCtrl.ActiveClipIndex());
        if (!mTracks.empty()) {
            const std::uint32_t trG = mTracks[0].globalIndex;
            const float infVal = std::numeric_limits<float>::infinity();
            const float nanVal = std::numeric_limits<float>::quiet_NaN();
            CHECK_TRUE(MotionEditor_PatchTrackSpring(mCtrl.SessionHandle(), trG, infVal, 10.0f, 1.0f) != MOTION_EDITOR_OK);
            CHECK_TRUE(MotionEditor_PatchTrackSpring(mCtrl.SessionHandle(), trG, 100.0f, -infVal, 1.0f) != MOTION_EDITOR_OK);
            CHECK_TRUE(MotionEditor_PatchTrackSpring(mCtrl.SessionHandle(), trG, 100.0f, 10.0f, nanVal) != MOTION_EDITOR_OK);
            const auto afterReject = mCtrl.GetClipTracks(mCtrl.ActiveClipIndex());
            CHECK_TRUE(std::isfinite(afterReject[0].springStiffness));
            CHECK_TRUE(std::isfinite(afterReject[0].springDamping));
            CHECK_TRUE(std::isfinite(afterReject[0].springMass));
        }

        // 5b. Iteration 3 Bug 4: MotionEditor_AddTransitionCondition & PatchTransitionCondition reject +Inf/-Inf/NaN
        {
            const float infVal = std::numeric_limits<float>::infinity();
            const float nanVal = std::numeric_limits<float>::quiet_NaN();
            uint32_t inpIdx = 0u;
            CHECK_TRUE(MotionEditor_AddInput(mCtrl.SessionHandle(), "Charge", 0u, 0.0f, &inpIdx) == MOTION_EDITOR_OK);
            CHECK_TRUE(MotionEditor_AddInput(mCtrl.SessionHandle(), "BadInf", 0u, infVal, nullptr) != MOTION_EDITOR_OK);
            uint32_t trIdx = 0u;
            CHECK_TRUE(MotionEditor_AddTransition(mCtrl.SessionHandle(), 0u, 0u, 0u, 0.15f, &trIdx) == MOTION_EDITOR_OK);
            CHECK_TRUE(MotionEditor_AddTransitionCondition(mCtrl.SessionHandle(), trIdx, inpIdx, 2u, infVal, nullptr) != MOTION_EDITOR_OK);
            uint32_t condIdx = 0u;
            CHECK_TRUE(MotionEditor_AddTransitionCondition(mCtrl.SessionHandle(), trIdx, inpIdx, 2u, 0.5f, &condIdx) == MOTION_EDITOR_OK);
            CHECK_TRUE(MotionEditor_PatchTransitionCondition(mCtrl.SessionHandle(), condIdx, inpIdx, 2u, infVal) != MOTION_EDITOR_OK);
            CHECK_TRUE(MotionEditor_PatchTransitionCondition(mCtrl.SessionHandle(), condIdx, inpIdx, 2u, -infVal) != MOTION_EDITOR_OK);
            CHECK_TRUE(MotionEditor_PatchTransitionCondition(mCtrl.SessionHandle(), condIdx, inpIdx, 2u, nanVal) != MOTION_EDITOR_OK);
            CHECK_TRUE(MotionEditor_PatchTransitionCondition(mCtrl.SessionHandle(), condIdx, inpIdx, 2u, 0.75f) == MOTION_EDITOR_OK);
        }
    }

    // 6. Bug 1 & Finding 4: UTF-8 non-ASCII asset deps/move/rewrite/validation + corrupt sampledata fallback
    {
        const std::string kOrbU8 = "animations/\xE6\xB5\x8B\xE8\xAF\x95_BoostOrb_\xC3\xA9.amob";
        const std::string kOrbNonAcpU8 = "animations/\xED\x85\x8C\xEC\x8A\xA4\xED\x8A\xB8_Star_\xC3\xA9.amob";
        const std::string kOrbRenamedU8 = "animations/\xE6\xB5\x8B\xE8\xAF\x95_TurboOrb_\xC3\xA9.amob";
        const std::string kXamlU8 = "ui/\xE7\x95\x8C\xE9\x9D\xA2_Hud.xaml";
        const std::string kSceneU8 = "scenes/\xE4\xB8\xBB\xE5\x9C\xBA\xE6\x99\xAF.ascene";

        const ScopedTempDir tmpU8Guard("m3_u8");
        const auto& tmpU8 = tmpU8Guard.path;
        std::error_code ec;
        std::filesystem::create_directories(tmpU8 / "animations", ec);
        std::filesystem::create_directories(tmpU8 / "ui", ec);
        std::filesystem::create_directories(tmpU8 / "scenes", ec);
        std::filesystem::create_directories(tmpU8 / "sampledata", ec);

        {
            EditorTransactionBus mBus;
            MotionAuthoringController mCtrl(mBus);
            std::string err;
            CHECK_TRUE(mCtrl.CreateBlankDocument("U8Orb", 128.0f, 128.0f, &err));
            CHECK_TRUE(mCtrl.SaveAmobFile(tmpU8 / std::filesystem::u8path(kOrbU8), &err));
            CHECK_TRUE(mCtrl.SaveAmobFile(tmpU8 / std::filesystem::u8path(kOrbNonAcpU8), &err));
            CHECK_TRUE(mCtrl.LoadAmobFile(tmpU8 / std::filesystem::u8path(kOrbNonAcpU8), 0u, 0u, &err));
        }
        {
            std::ofstream out(tmpU8 / std::filesystem::u8path(kSceneU8), std::ios::binary);
            out << "@aero-scene guid=33333333-3333-4333-8333-333333333333 version=1 name=\"U8Main\"\n"
                << "[entity id=1]\nname=\"OrbEnt\"\nparent=0\nactive=true\n"
                << "card.add=\"MotionScene\"\nprop.MotionScene.Source=\"" << kOrbU8 << "\"\n";
        }
        {
            std::ofstream out(tmpU8 / std::filesystem::u8path(kXamlU8), std::ios::binary);
            out << "<!-- @aero-asset guid=44444444-4444-4444-8444-444444444444 -->\n"
                << "<Window xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
                << "        xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\">\n"
                << "    <StackPanel>\n"
                << "        <TextBlock x:Name=\"TitleText\" Text=\"HUD\"/>\n"
                << "        <MotionView x:Name=\"OrbU8\" Source=\"../" << kOrbU8 << "\"/>\n"
                << "    </StackPanel>\n"
                << "</Window>\n";
        }
        {
            std::ofstream out(tmpU8 / "sampledata/Legendary.json", std::ios::binary);
            out << "{ invalid json ::: truncated";
        }

        AssetDatabase db;
        std::string err;
        CHECK_TRUE(db.OpenProjectRoot(tmpU8, &err));
        const AssetRecord* orbRec = db.FindByRelativePath(kOrbU8);
        const AssetRecord* xamlRec = db.FindByRelativePath(kXamlU8);
        const AssetRecord* sceneRec = db.FindByRelativePath(kSceneU8);
        CHECK_TRUE(orbRec != nullptr && xamlRec != nullptr && sceneRec != nullptr);
        CHECK_TRUE(xamlRec->outgoingDeps.count(orbRec->guid) == 1u);
        CHECK_TRUE(sceneRec->outgoingDeps.count(orbRec->guid) == 1u);
        CHECK_TRUE(db.GetReferencers(orbRec->guid).size() >= 2u);

        CHECK_TRUE(db.MoveAsset(kOrbU8, kOrbRenamedU8, &err));
        std::vector<std::string> updatedFiles;
        CHECK_TRUE(db.UpdateAssetPathReferences(kOrbU8, kOrbRenamedU8, &updatedFiles));
        CHECK_TRUE(updatedFiles.size() >= 2u);

        ProjectValidator validator;
        ProjectSettings ps;
        ps.startupScenePath = kSceneU8;
        ps.startupXamlPath = kXamlU8;
        const auto report = validator.Validate(db, ps, nullptr, {});
        CHECK_TRUE(report.errorCount == 0u);

        aero::XamlDomDocument dom;
        std::string xerr;
        CHECK_TRUE(aero::XamlDomDocument::Parse(
            "<Window xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"><TextBlock x:Name=\"TitleText\" Text=\"A\"/></Window>",
            dom, &xerr));
        bool invalidDiskJson = false;
        const std::string fallbackJson = XamlDesignDataSynthesizer::BuildPresetSampleJson(
            dom, {}, "Legendary", {}, tmpU8, &invalidDiskJson);
        CHECK_TRUE(invalidDiskJson);
        CHECK_TRUE(fallbackJson.find("OVERDRIVE: LEGENDARY BEACON") != std::string::npos);
    }

    return 0;
}

int TestXamlResourceIndexWithParsedDocument() {
    using namespace aero_studio;
    constexpr std::string_view oldMarkup =
        "<ResourceDictionary xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\">"
        "<SolidColorBrush x:Key=\"Hud.Primary\" Color=\"#FF10B981\"/>"
        "</ResourceDictionary>";
    constexpr std::string_view newMarkup =
        "<ResourceDictionary xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\">"
        "<SolidColorBrush x:Key=\"NewBrush\" Color=\"Red\"/>"
        "</ResourceDictionary>";
    aero::XamlDomDocument dom;
    CHECK_TRUE(aero::XamlDomDocument::Parse(oldMarkup, dom));
    XamlResourceGraphIndex resources;
    resources.RebuildFromProject({}, {}, oldMarkup, {}, &dom);
    const auto* oldBrush = resources.FindByKey("Hud.Primary");
    CHECK_TRUE(oldBrush != nullptr && oldBrush->previewValue == "#FF10B981");
    resources.RebuildFromProject({}, {}, newMarkup, {}, &dom);
    CHECK_TRUE(resources.FindByKey("Hud.Primary") == nullptr);
    CHECK_TRUE(resources.FindByKey("NewBrush") != nullptr);

    // The browser inventories the entire project; validation, hover and
    // navigation must resolve only the active page's actual dependencies.
    ScopedTempDir fixture("xaml_resource_scopes");
    const auto& root = fixture.path;
    const auto ui = root / "ui";
    std::filesystem::create_directories(ui / "Themes");
    std::filesystem::create_directories(root / "Themes");
    const auto write = [](const std::filesystem::path& path, std::string_view text) {
        std::ofstream out(path, std::ios::binary);
        out << text;
        return out.good();
    };
    constexpr std::string_view page = R"xml(<Grid xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
      <Grid.Resources><ResourceDictionary>
        <ResourceDictionary.MergedDictionaries>
          <ResourceDictionary Source="Themes/First.xaml"/>
          <ResourceDictionary Source="Themes/Last.xaml"/>
          <ResourceDictionary Source="Themes/Missing.xaml"/>
          <ResourceDictionary Source="pack://application:,,,/ui/Packed.xaml"/>
        </ResourceDictionary.MergedDictionaries>
        <SolidColorBrush x:Key="Primary" Color="Blue"/>
      </ResourceDictionary></Grid.Resources>
      <Button Background="{StaticResource Missing}" Foreground="{StaticResource Accent}"/>
    </Grid>)xml";
    CHECK_TRUE(write(ui / "Page.xaml", page));
    CHECK_TRUE(write(ui / "Themes/First.xaml", R"xml(<ResourceDictionary xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
      <SolidColorBrush x:Key="Primary" Color="Red"/><SolidColorBrush x:Key="Accent" Color="Red"/>
    </ResourceDictionary>)xml"));
    CHECK_TRUE(write(ui / "Themes/Last.xaml", R"xml(<ResourceDictionary xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
      <ResourceDictionary.MergedDictionaries><ResourceDictionary Source="../Base.xaml"/></ResourceDictionary.MergedDictionaries>
      <SolidColorBrush x:Key="Accent" Color="Green"/>
    </ResourceDictionary>)xml"));
    CHECK_TRUE(write(ui / "Base.xaml", R"xml(<ResourceDictionary xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"><SolidColorBrush x:Key="Stale" Color="White"/></ResourceDictionary>)xml"));
    CHECK_TRUE(write(ui / "Packed.xaml", R"xml(<ResourceDictionary xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"><SolidColorBrush x:Key="Pack" Color="Gold"/></ResourceDictionary>)xml"));
    CHECK_TRUE(write(root / "App.xaml", R"xml(<Application xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"><Application.Resources><ResourceDictionary>
      <ResourceDictionary.MergedDictionaries><ResourceDictionary Source="AppBase.xaml"/></ResourceDictionary.MergedDictionaries>
      <SolidColorBrush x:Key="Accent" Color="Purple"/><SolidColorBrush x:Key="Surface" Color="Purple"/>
    </ResourceDictionary></Application.Resources></Application>)xml"));
    CHECK_TRUE(write(root / "AppBase.xaml", R"xml(<ResourceDictionary xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
      <SolidColorBrush x:Key="Surface" Color="Black"/><SolidColorBrush x:Key="Global" Color="Silver"/>
    </ResourceDictionary>)xml"));
    // Same relative filename under the *wrong* directory. Neither this file
    // nor its transitive imports should satisfy an unresolved page reference.
    CHECK_TRUE(write(root / "Themes/Missing.xaml", R"xml(<ResourceDictionary xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
      <ResourceDictionary.MergedDictionaries><ResourceDictionary Source="../Hidden.xaml"/></ResourceDictionary.MergedDictionaries>
      <SolidColorBrush x:Key="Missing" Color="Orange"/>
    </ResourceDictionary>)xml"));
    CHECK_TRUE(write(root / "Hidden.xaml", R"xml(<ResourceDictionary xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"><SolidColorBrush x:Key="Hidden" Color="Red"/></ResourceDictionary>)xml"));
    const auto base = (ui / "Base.xaml").generic_u8string();
    const std::string baseKey(reinterpret_cast<const char*>(base.data()), base.size());
    const std::string buffer = R"xml(<ResourceDictionary xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
      <ResourceDictionary.MergedDictionaries><ResourceDictionary Source="Themes/Last.xaml"/></ResourceDictionary.MergedDictionaries>
      <SolidColorBrush x:Key="Accent" Color="Teal"/><SolidColorBrush x:Key="Pending" Color="Violet"/>
    </ResourceDictionary>)xml";
    resources.RebuildFromProject(root, ui / "Page.xaml", page, {{baseKey, buffer}});
    const auto resolves = [&](std::string_view key, std::string_view color) {
        const auto* entry = resources.FindByKey(key);
        return entry && entry->previewValue == color;
    };
    CHECK_TRUE(resolves("Primary", "Blue") && resolves("Accent", "Green"));
    CHECK_TRUE(resolves("Surface", "Purple") && resolves("Global", "Silver") && resolves("Pack", "Gold"));
    CHECK_TRUE(resolves("Pending", "Violet") && !resources.FindByKey("Stale"));
    CHECK_TRUE(!resources.FindByKey("Missing") && !resources.FindByKey("Hidden"));
    int discoverable = 0;
    for (const auto& entry : resources.Entries()) {
        if ((entry.key == "Missing" || entry.key == "Hidden") && entry.scopeLabel == "Project") ++discoverable;
    }
    CHECK_TRUE(discoverable == 2);
    const XamlLanguageService language;
    int unresolved = 0;
    for (const auto& diagnostic : language.ValidateXaml(page, resources.AllKeys())) {
        if (diagnostic.code != "XAML006") continue;
        CHECK_TRUE(diagnostic.message.find("Missing") != std::string::npos);
        ++unresolved;
    }
    CHECK_TRUE(unresolved == 1);
    resources.RebuildFromProject(root);
    CHECK_TRUE(resolves("Missing", "Orange") && resolves("Hidden", "Red"));
    return 0;
}

int TestXamlDesigner5ProfessionalAuthoring() {
    using namespace aero_studio;

    const std::string src =
        "<UserControl xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
        "             xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\">\n"
        "    <UserControl.Resources>\n"
        "        <SolidColorBrush x:Key=\"Hud.Primary\" Color=\"#FF2563EB\"/>\n"
        "    </UserControl.Resources>\n"
        "    <Grid x:Name=\"RootGrid\">\n"
        "        <Border x:Name=\"BoundDialog\" Width=\"240\" Height=\"120\"\n"
        "                Background=\"{DynamicResource Hud.Primary}\"\n"
        "                Visibility=\"{Binding IsDialogOpen}\">\n"
        "            <TextBlock x:Name=\"DialogTitle\" Text=\"Quest Ready\"/>\n"
        "        </Border>\n"
        "        <ListBox x:Name=\"InventoryList\" Width=\"300\" Height=\"180\"/>\n"
        "    </Grid>\n"
        "</UserControl>\n";

    EditorTransactionBus bus;
    XamlDesignerController ctrl(bus);
    std::string err;
    CHECK_TRUE(ctrl.LoadSource(src, &err));

    const std::int32_t dlgId = ctrl.Dom().FindElementByName("BoundDialog");
    const std::int32_t listId = ctrl.Dom().FindElementByName("InventoryList");
    CHECK_TRUE(dlgId >= 0 && listId >= 0);

    // 1. d:IsHidden / d:IsLocked isolation: preserves runtime Visibility="{Binding ...}" untouched!
    CHECK_TRUE(ctrl.ToggleElementDesignHidden(dlgId));
    CHECK_TRUE(ctrl.IsElementDesignHidden(dlgId));
    CHECK_TRUE(!ctrl.IsElementEffectivelyVisible(dlgId));
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(dlgId, "Visibility").value_or("") == "{Binding IsDialogOpen}");
    CHECK_TRUE(ctrl.SourceText().find("xmlns:d=") != std::string::npos);
    CHECK_TRUE(ctrl.SourceText().find("mc:Ignorable=\"d\"") != std::string::npos);

    const std::string previewHidden = XamlDesignDataSynthesizer::BuildDesignTimePreviewXaml(ctrl.SourceText(), "", false);
    CHECK_TRUE(previewHidden.find("d:IsHidden") == std::string::npos);
    CHECK_TRUE(previewHidden.find("mc:Ignorable") == std::string::npos);
    CHECK_TRUE(previewHidden.find("Visibility=\"Hidden\"") != std::string::npos);

    CHECK_TRUE(ctrl.ToggleElementDesignHidden(dlgId));
    CHECK_TRUE(!ctrl.IsElementDesignHidden(dlgId));
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(dlgId, "Visibility").value_or("") == "{Binding IsDialogOpen}");

    // d:IsLocked persists in DOM and rehydrates on LoadSource
    CHECK_TRUE(ctrl.ToggleElementDesignLocked(dlgId));
    CHECK_TRUE(ctrl.IsElementLocked(dlgId));
    CHECK_TRUE(ctrl.SourceText().find("d:IsLocked=\"True\"") != std::string::npos);
    const std::string savedWithLock = ctrl.SourceText();
    EditorTransactionBus bus2;
    XamlDesignerController ctrlReloaded(bus2);
    CHECK_TRUE(ctrlReloaded.LoadSource(savedWithLock, &err));
    const std::int32_t reloadedDlgId = ctrlReloaded.Dom().FindElementByName("BoundDialog");
    CHECK_TRUE(reloadedDlgId >= 0 && ctrlReloaded.IsElementLocked(reloadedDlgId));
    // Unlock BoundDialog before subsequent transform edits (ToggleElementDesignLocked returns new locked state == false)
    CHECK_TRUE(!ctrl.ToggleElementDesignLocked(ctrl.Dom().FindElementByName("BoundDialog")));
    CHECK_TRUE(!ctrl.IsElementLocked(ctrl.Dom().FindElementByName("BoundDialog")));

    // 2. Artboard d:DesignWidth / d:DesignHeight responsive sizing
    CHECK_TRUE(ctrl.SetArtboardDesignSize(1280.0f, 720.0f));
    const XamlArtboardDesignSize artSz = ctrl.ResolveArtboardDesignSize();
    CHECK_TRUE(std::fabs(artSz.width - 1280.0f) < 0.5f && std::fabs(artSz.height - 720.0f) < 0.5f);

    // 3. Full 2D Transform Matrix + 9-Point Origin round-trip
    const std::int32_t curDlgId = ctrl.Dom().FindElementByName("BoundDialog");
    CHECK_TRUE(curDlgId >= 0);
    XamlElementTransform2D xf;
    xf.translateX = 24.0f;
    xf.translateY = -12.0f;
    xf.scaleX = 1.25f;
    xf.scaleY = 0.90f;
    xf.angleDeg = 15.0f;
    xf.skewX = 5.0f;
    xf.pivotX = 0.0f;
    xf.pivotY = 1.0f;
    CHECK_TRUE(ctrl.SetElementTransform2D(curDlgId, xf));
    const std::int32_t afterXfDlgId = ctrl.Dom().FindElementByName("BoundDialog");
    XamlElementTransform2D readXf;
    CHECK_TRUE(ctrl.GetElementTransform2D(afterXfDlgId, readXf));
    CHECK_TRUE(std::fabs(readXf.translateX - 24.0f) < 0.1f);
    CHECK_TRUE(std::fabs(readXf.translateY - (-12.0f)) < 0.1f);
    CHECK_TRUE(std::fabs(readXf.scaleX - 1.25f) < 0.05f);
    CHECK_TRUE(std::fabs(readXf.angleDeg - 15.0f) < 0.1f);
    CHECK_TRUE(std::fabs(readXf.pivotX - 0.0f) < 0.05f && std::fabs(readXf.pivotY - 1.0f) < 0.05f);

    // 4. Extended Binding Builder 2.0 markup formatting
    const std::string relBind = XamlDesignDataSynthesizer::FormatBindingMarkupEx(
        "DataContext.CloseCmd", "OneWay", "", "", "", "AncestorType=UserControl", "NullToBoolConv", "Invert", "PropertyChanged");
    CHECK_TRUE(relBind.find("RelativeSource={RelativeSource AncestorType=UserControl}") != std::string::npos);
    CHECK_TRUE(relBind.find("Converter={StaticResource NullToBoolConv}") != std::string::npos);
    CHECK_TRUE(relBind.find("ConverterParameter=Invert") != std::string::npos);

    // 5. DataTemplate, ItemsPanel, Design Token in-place update & usage count, ExtractElementToUserControl
    aero::XamlDomDocument tplDom = ctrl.Dom();
    std::int32_t curListId = tplDom.FindElementByName("InventoryList");
    CHECK_TRUE(curListId >= 0);
    std::int32_t dtElemId = -1;
    CHECK_TRUE(XamlTemplateAndResourceService::InjectDataTemplateCopy(
        tplDom, curListId, "ItemCardTpl", &dtElemId, &err, XamlTemplateAndResourceService::TemplateEdit::Create));
    CHECK_TRUE(dtElemId >= 0);
    curListId = tplDom.FindElementByName("InventoryList");
    CHECK_TRUE(XamlTemplateAndResourceService::SetItemsPanelKind(tplDom, curListId, "WrapPanel", &err));
    CHECK_TRUE(tplDom.SourceText().find("<WrapPanel") != std::string::npos);
    CHECK_TRUE(XamlTemplateAndResourceService::CountResourceUsagesInDom(tplDom, "Hud.Primary") >= 1);
    CHECK_TRUE(XamlTemplateAndResourceService::UpdateResourceValueInDom(tplDom, "Hud.Primary", "#FF10B981", &err));
    CHECK_TRUE(tplDom.SourceText().find("#FF10B981") != std::string::npos);

    std::string ucMarkup;
    const std::int32_t tplDlgId = tplDom.FindElementByName("BoundDialog");
    CHECK_TRUE(tplDlgId >= 0);
    CHECK_TRUE(XamlTemplateAndResourceService::ExtractElementToUserControl(tplDom, tplDlgId, "QuestBannerCard", ucMarkup, &err));
    CHECK_TRUE(ucMarkup.find("<UserControl") != std::string::npos);
    CHECK_TRUE(tplDom.SourceText().find("<local:QuestBannerCard") != std::string::npos);

    // 6. Orthogonal Multi-Group VSM Preview + Trigger EnterActions
    std::int32_t tplListId = tplDom.FindElementByName("InventoryList");
    CHECK_TRUE(tplListId >= 0);
    CHECK_TRUE(XamlVsmAndStoryboardCodec::RecordVisualStateProperty(
        tplDom, tplDom.RootElementId(), "CommonStates", "MouseOver", 0.15f, tplListId, "Opacity", "0.75", &err));
    tplListId = tplDom.FindElementByName("InventoryList");
    CHECK_TRUE(tplListId >= 0);
    CHECK_TRUE(XamlVsmAndStoryboardCodec::RecordVisualStateProperty(
        tplDom, tplDom.RootElementId(), "GameplayStates", "CombatAlert", 0.25f, tplListId, "Width", "360", &err));
    const std::vector<std::pair<std::string, std::string>> orthoStates = {
        {"CommonStates", "MouseOver"},
        {"GameplayStates", "CombatAlert"},
    };
    const std::string orthoPreview = XamlVsmAndStoryboardCodec::BuildPreviewXamlForVisualStates(tplDom, orthoStates);
    CHECK_TRUE(orthoPreview.find("Opacity=\"0.75\"") != std::string::npos);
    CHECK_TRUE(orthoPreview.find("Width=\"360\"") != std::string::npos);

    tplListId = tplDom.FindElementByName("InventoryList");
    CHECK_TRUE(tplListId >= 0);
    CHECK_TRUE(XamlVsmAndStoryboardCodec::UpsertTriggerAction(
        tplDom, tplListId, false, "IsMouseOver", "True", "PlayStoryboard", "HoverPulse_Sb", &err));
    const auto trigs = XamlVsmAndStoryboardCodec::ListTriggers(tplDom, tplListId);
    CHECK_TRUE(!trigs.empty());
    CHECK_TRUE(trigs[0].settersSummary.find("HoverPulse_Sb") != std::string::npos);

    return 0;
}

int TestHudWaveP0GridDragMarqueeAndDesignDataPreview() {
    using namespace aero_studio;
    EditorTransactionBus bus;
    XamlDesignerController ctrl(bus);
    const std::string hudXaml =
        "<Window xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
        "        xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
        "        Width=\"800\" Height=\"450\">\n"
        "    <Grid x:Name=\"RootHudGrid\">\n"
        "        <Border x:Name=\"LeftTopCard\" HorizontalAlignment=\"Left\" VerticalAlignment=\"Top\" Margin=\"20,30,0,0\" Width=\"160\" Height=\"60\" Background=\"#FF1E293B\" />\n"
        "        <Border x:Name=\"RightBtmCard\" HorizontalAlignment=\"Right\" VerticalAlignment=\"Bottom\" Margin=\"0,0,24,18\" Width=\"140\" Height=\"50\" Background=\"#FF0F172A\" />\n"
        "        <Border x:Name=\"CenterBossBar\" HorizontalAlignment=\"Center\" VerticalAlignment=\"Top\" Margin=\"0,16,0,0\" Width=\"300\" Height=\"24\" Background=\"#FF7F1D1D\" />\n"
        "    </Grid>\n"
        "</Window>\n";
    std::string err;
    CHECK_TRUE(ctrl.LoadSource(hudXaml, &err));
    CHECK_TRUE(ctrl.ComputeFallbackVisualBounds(800.0f, 450.0f) >= 5u);

    const std::int32_t winId = ctrl.Dom().RootElementId();
    const std::int32_t rootGridId = ctrl.Dom().FindElementByName("RootHudGrid");
    const std::int32_t ltId = ctrl.Dom().FindElementByName("LeftTopCard");
    const std::int32_t rbId = ctrl.Dom().FindElementByName("RightBtmCard");
    const std::int32_t cbId = ctrl.Dom().FindElementByName("CenterBossBar");
    CHECK_TRUE(winId >= 0 && rootGridId >= 0 && ltId >= 0 && rbId >= 0 && cbId >= 0);

    // Full-window root <Grid> stays anchored while HUD cards inside <Grid> are freely movable
    CHECK_TRUE(!ctrl.CanFreelyMoveElement(winId));
    CHECK_TRUE(!ctrl.CanFreelyMoveElement(rootGridId));
    CHECK_TRUE(ctrl.CanFreelyMoveElement(ltId));
    CHECK_TRUE(ctrl.CanFreelyMoveElement(rbId));
    CHECK_TRUE(ctrl.CanFreelyMoveElement(cbId));

    // 1. Anchor-aware Left/Top drag updates Margin.Left / Margin.Top
    ctrl.SelectElement(ltId);
    CHECK_TRUE(ctrl.ResizeOrMoveSelectedElement(15.0f, 10.0f, -1, {}, false, 800.0f, 450.0f));
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(ltId, "HorizontalAlignment").value_or("") == "Left");
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(ltId, "Margin").value_or("") == "35,40,0,0");

    // 2. Anchor-aware Right/Bottom drag preserves Right/Bottom alignment and adjusts Right/Bottom margins inversely
    ctrl.SelectElement(rbId);
    CHECK_TRUE(ctrl.ResizeOrMoveSelectedElement(-16.0f, -12.0f, -1, {}, false, 800.0f, 450.0f));
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(rbId, "HorizontalAlignment").value_or("") == "Right");
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(rbId, "VerticalAlignment").value_or("") == "Bottom");
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(rbId, "Margin").value_or("") == "0,0,40,30");

    // 3. Anchor-aware Center drag preserves HorizontalAlignment="Center" with 2x net margin offset
    ctrl.SelectElement(cbId);
    CHECK_TRUE(ctrl.ResizeOrMoveSelectedElement(20.0f, 5.0f, -1, {}, false, 800.0f, 450.0f));
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(cbId, "HorizontalAlignment").value_or("") == "Center");
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(cbId, "Margin").value_or("") == "40,21,0,0");

    // 4. Marquee box selection + synchronized multi-selection move
    (void)ctrl.ComputeFallbackVisualBounds(800.0f, 450.0f);
    const std::size_t marqCount = ctrl.SelectElementsInRect(10.0f, 10.0f, 620.0f, 140.0f, false);
    CHECK_TRUE(marqCount == 2u);
    CHECK_TRUE(ctrl.IsElementSelected(ltId));
    CHECK_TRUE(ctrl.IsElementSelected(cbId));
    CHECK_TRUE(!ctrl.IsElementSelected(rbId));
    CHECK_TRUE(!ctrl.IsElementSelected(rootGridId));

    CHECK_TRUE(ctrl.ResizeOrMoveSelectedElement(10.0f, 8.0f, -1, {}, false, 800.0f, 450.0f));
    const std::int32_t ltAfter = ctrl.Dom().FindElementByName("LeftTopCard");
    const std::int32_t cbAfter = ctrl.Dom().FindElementByName("CenterBossBar");
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(ltAfter, "Margin").value_or("") == "45,48,0,0");
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(cbAfter, "Margin").value_or("") == "60,29,0,0");

    // 5. Design-time preview synthesizer: bool->Visibility, numeric StringFormat, ElementName & live overrides
    const std::string bindPreviewSrc =
        "<Grid xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
        "      xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\">\n"
        "    <Slider x:Name=\"MasterSlider\" Value=\"64\" Width=\"220\" />\n"
        "    <TextBlock x:Name=\"PctLabel\" Text=\"{Binding ShieldPct, StringFormat='{0:F0}%'}\" />\n"
        "    <TextBlock x:Name=\"AmmoLabel\" Text=\"{Binding AmmoCount, StringFormat='{0:D3}'}\" />\n"
        "    <TextBlock x:Name=\"MirrorLabel\" Text=\"{Binding Value, ElementName=MasterSlider}\" />\n"
        "    <Border x:Name=\"AlertBanner\" Visibility=\"{Binding IsAlertActive}\" />\n"
        "    <Border x:Name=\"QuietBanner\" Visibility=\"{Binding IsAlertActive, Converter={StaticResource InverseBoolToVis}}\" />\n"
        "</Grid>\n";
    const std::string baseJson = "{\n  \"ShieldPct\": 87.6,\n  \"AmmoCount\": 7,\n  \"IsAlertActive\": false\n}\n";
    const std::string preview1 = XamlDesignDataSynthesizer::BuildDesignTimePreviewXaml(bindPreviewSrc, baseJson, true);
    CHECK_TRUE(preview1.find("Text=\"88%\"") != std::string::npos);
    CHECK_TRUE(preview1.find("Text=\"007\"") != std::string::npos);
    CHECK_TRUE(preview1.find("Text=\"64\"") != std::string::npos);
    CHECK_TRUE(preview1.find("x:Name=\"AlertBanner\" Visibility=\"Collapsed\"") != std::string::npos);
    CHECK_TRUE(preview1.find("x:Name=\"QuietBanner\" Visibility=\"Visible\"") != std::string::npos);

    const std::unordered_map<std::string, std::string> liveOverrides = {
        {"ShieldPct", "99.2"},
        {"IsAlertActive", "True"},
    };
    const std::string mergedJson = XamlDesignDataSynthesizer::MergeOverridesIntoSampleJson(baseJson, liveOverrides);
    const std::string preview2 = XamlDesignDataSynthesizer::BuildDesignTimePreviewXaml(bindPreviewSrc, mergedJson, true);
    CHECK_TRUE(preview2.find("Text=\"99%\"") != std::string::npos);
    CHECK_TRUE(preview2.find("x:Name=\"AlertBanner\" Visibility=\"Visible\"") != std::string::npos);
    CHECK_TRUE(preview2.find("x:Name=\"QuietBanner\" Visibility=\"Collapsed\"") != std::string::npos);

    return 0;
}

int TestUnifiedMotionSpriteFramesAndClipGroups() {
    using namespace aero_studio;
    EditorTransactionBus bus;
    MotionAuthoringController ctrl(bus);
    std::string err;
    CHECK_TRUE(ctrl.CreateBlankDocument("SpriteHero", 256.0f, 256.0f, &err));

    std::uint32_t atkClipIdx = MOTION_EDITOR_INVALID_INDEX;
    const std::vector<std::string> slices = {"Knight_Atk_0", "Knight_Atk_1", "Knight_Atk_2"};
    CHECK_TRUE(ctrl.AppendSpriteFramesToClip(
        "BodySprite",
        "Slash_01",
        "Combat/Sword",
        "textures/CyberAtlas.png",
        slices,
        12.0f,
        2u,
        false,
        &atkClipIdx));

    const auto clips = ctrl.GetClips();
    bool foundSlash = false;
    for (const auto& c : clips) {
        if (c.name == "Slash_01") {
            foundSlash = true;
            CHECK_TRUE(c.groupName == "Combat/Sword");
            CHECK_TRUE(std::fabs(c.fps - 12.0f) < 1e-3f);
            CHECK_TRUE(std::fabs(c.durationSec - 0.5f) < 1e-3f);
        }
    }
    CHECK_TRUE(foundSlash);
    const auto sframes = ctrl.GetSpriteFrames();
    CHECK_TRUE(sframes.size() == 3u);
    CHECK_TRUE(sframes[1].sliceName == "Knight_Atk_1");

    // Undo / Redo preserves SPRT + CLPG cleanly
    CHECK_TRUE(bus.Undo());
    CHECK_TRUE(ctrl.GetSpriteFrames().empty());
    CHECK_TRUE(bus.Redo());
    CHECK_TRUE(ctrl.GetSpriteFrames().size() == 3u);
    CHECK_TRUE(ctrl.SetClipGroupAndFps(atkClipIdx, "Combat/Heavy", 24.0f));
    const auto updatedClips = ctrl.GetClips();
    CHECK_TRUE(atkClipIdx < updatedClips.size());
    CHECK_TRUE(updatedClips[atkClipIdx].groupName == "Combat/Heavy");
    CHECK_TRUE(std::fabs(updatedClips[atkClipIdx].fps - 24.0f) < 1e-3f);
    return 0;
}

int TestAnim2dAuthoringAutoGroupingAndUndo() {
    using namespace aero_studio;
    EditorTransactionBus bus;
    MotionAuthoringController ctrl(bus);
    std::string err;
    CHECK_TRUE(ctrl.CreateBlankAnim2dDocument("TerranTankChassis", 100.0f, 12.0f, &err));
    CHECK_TRUE(ctrl.IsAnim2d());

    const std::vector<std::string> slices = {
        "Move_f0_d0", "Move_f0_d8", "Move_f0_d16",
        "Move_f1_d0", "Move_f1_d8", "Move_f1_d16",
        "Idle_f0_d0", "Idle_f0_d8"
    };
    std::uint32_t firstIdx = 0u;
    CHECK_TRUE(ctrl.AutoGroupSlicesToClipsAnim2D(
        "chassis",
        "textures/units/terran_tank/T_TerranTank_BaseColor_A.png",
        "",
        "",
        slices,
        -1,
        10.0f,
        &firstIdx));

    const auto* a2 = ctrl.GetAnim2DAsset();
    CHECK_TRUE(a2 != nullptr);
    CHECK_TRUE(a2 && a2->clips.size() >= 2u);

    // Add Mount (AnchorPoint) with byDir, verify pose & Undo/Redo
    aero_engine::anim2d::Anim2DMountDef turretMount{};
    turretMount.name = "turret";
    turretMount.kind = aero_engine::anim2d::Anim2DMountKind::AnchorPoint;
    turretMount.x = 0.05f;
    turretMount.y = 0.14f;
    turretMount.byDir = true;
    std::uint32_t mIdx = 0u;
    CHECK_TRUE(ctrl.AddMountAnim2D(firstIdx, turretMount, &mIdx));
    aero_engine::anim2d::Anim2DMountDirKey dk8{};
    dk8.dirIndex = 8;
    dk8.x = 0.25f;
    dk8.y = 0.10f;
    dk8.rotationDeg = 90.0f;
    CHECK_TRUE(ctrl.UpsertMountDirKeyAnim2D(firstIdx, mIdx, dk8));
    CHECK_TRUE(ctrl.GetAnim2DAsset()->clips[firstIdx].mounts.size() == 1u);
    CHECK_TRUE(ctrl.SetAnim2DDirectionIndex(8));
    const auto* pose8 = ctrl.GetAnim2DEvaluatedPose();
    CHECK_TRUE(pose8 != nullptr && pose8->dir32 == 8);

    CHECK_TRUE(bus.Undo()); // undo UpsertMountDirKey
    CHECK_TRUE(bus.Undo()); // undo AddMount
    CHECK_TRUE(ctrl.GetAnim2DAsset()->clips[firstIdx].mounts.empty());
    CHECK_TRUE(bus.Redo());
    CHECK_TRUE(ctrl.GetAnim2DAsset()->clips[firstIdx].mounts.size() == 1u);

    // Verify AssetDatabase classifies .anim2d -> AssetKind::Motion & tracks texture deps
    namespace fs = std::filesystem;
    const fs::path tmpRoot = fs::temp_directory_path() / "aero_studio_anim2d_db_test";
    std::error_code ec;
    fs::remove_all(tmpRoot, ec);
    fs::create_directories(tmpRoot / "anims", ec);
    fs::create_directories(tmpRoot / "textures", ec);
    {
        std::ofstream tf(tmpRoot / "textures" / "tank.png", std::ios::binary);
        tf << "PNG";
    }
    const fs::path animPath = tmpRoot / "anims" / "Tank.anim2d";
    CHECK_TRUE(ctrl.AddOrPatchSlotAnim2D("chassis", "textures/tank.png", "", "", "", true, true, true, 0u));
    CHECK_TRUE(ctrl.SaveAmobFile(animPath, &err));

    AssetDatabase db;
    CHECK_TRUE(db.OpenProjectRoot(tmpRoot, &err));
    const auto* animRec = db.FindByRelativePath("anims/Tank.anim2d");
    const auto* texRec = db.FindByRelativePath("textures/tank.png");
    CHECK_TRUE(animRec != nullptr && animRec->kind == AssetKind::Motion);
    CHECK_TRUE(texRec != nullptr);
    if (animRec && texRec) {
        CHECK_TRUE(animRec->outgoingDeps.find(texRec->guid) != animRec->outgoingDeps.end());
    }
    fs::remove_all(tmpRoot, ec);
    return 0;
}

int TestAnim2dBlendSpaceOverlayAndCompanionScript() {
    using namespace aero_studio;
    EditorTransactionBus bus;
    MotionAuthoringController ctrl(bus);
    std::string err;
    CHECK_TRUE(ctrl.CreateBlankAnim2dDocument("Hero2D", 100.0f, 12.0f, &err));
    CHECK_TRUE(ctrl.IsAnim2d());

    const auto* a2 = ctrl.GetAnim2DAsset();
    CHECK_TRUE(a2 != nullptr);
    CHECK_TRUE(a2->layers.size() == 2u);
    CHECK_TRUE(a2->layers[0].name == "Base");
    CHECK_TRUE(a2->layers[1].name == "Overlay");
    CHECK_TRUE(a2->layers[1].states.size() == 2u);
    CHECK_TRUE(a2->layers[1].states[0].kind == aero_engine::anim2d::Anim2DSmStateKind::AnyState);
    CHECK_TRUE(a2->layers[1].states[1].kind == aero_engine::anim2d::Anim2DSmStateKind::Empty);

    std::uint32_t bsStateIdx = 0u;
    CHECK_TRUE(ctrl.AddBlendSpace2DStateAnim2D(0u, "MoveBS", "MoveX", "MoveY", 320.0f, 140.0f, &bsStateIdx));
    CHECK_TRUE(ctrl.ApplyBlendSpace2DPresetAnim2D(0u, bsStateIdx, 0));
    a2 = ctrl.GetAnim2DAsset();
    CHECK_TRUE(a2 != nullptr && a2->layers[0].states[bsStateIdx].blendPoints.size() == 4u);

    CHECK_TRUE(ctrl.AddOrPatchBlendPoint2DAnim2D(0u, bsStateIdx, 0, "Idle", -1.0f, 0.0f, true));
    a2 = ctrl.GetAnim2DAsset();
    CHECK_TRUE(a2 != nullptr && a2->layers[0].states[bsStateIdx].blendPoints[0].flipX == true);

    CHECK_TRUE(ctrl.SetLayerConfigAnim2D(1u, true, 0.75f, 1u)); // Overlay enabled=true, weight=0.75, Additive
    a2 = ctrl.GetAnim2DAsset();
    CHECK_TRUE(a2 != nullptr && std::fabs(a2->layers[1].defaultWeight - 0.75f) < 1e-4f);
    CHECK_TRUE(a2->layers[1].blendMode == aero_engine::anim2d::Anim2DLayerBlendMode::Additive);

    CHECK_TRUE(bus.Undo());
    a2 = ctrl.GetAnim2DAsset();
    CHECK_TRUE(a2 != nullptr && std::fabs(a2->layers[1].defaultWeight - 1.0f) < 1e-4f);
    CHECK_TRUE(bus.Redo());
    a2 = ctrl.GetAnim2DAsset();
    CHECK_TRUE(a2 != nullptr && std::fabs(a2->layers[1].defaultWeight - 0.75f) < 1e-4f);
    return 0;
}

int TestAnim2dAtlasBatch() {
    using namespace aero_studio;
    EditorTransactionBus bus;
    MotionAuthoringController ctrl(bus);
    CHECK_TRUE(ctrl.CreateBlankAnim2dDocument("AtlasBinding", 100.0f, 10.0f));
    CHECK_TRUE(ctrl.AddOrPatchSlotAnim2D("body", "atlas.png", {}, {}, {}, false, true, false, 0u, true));
    CHECK_TRUE(ctrl.GetAnim2DAsset()->clips[0].visualTracks[0].frames.empty());
    CHECK_TRUE(bus.Undo());
    CHECK_TRUE(ctrl.GetAnim2DAsset()->clips[0].visualTracks[0].frames.size() == 1u);
    CHECK_TRUE(ctrl.GetAnim2DAsset()->slots[0].baseColorPath.empty());
    CHECK_TRUE(bus.Redo());
    CHECK_TRUE(ctrl.GetAnim2DAsset()->clips[0].visualTracks[0].frames.empty());
    CHECK_TRUE(ctrl.AppendSliceToVisualTrackAnim2D(0u, 0u, "First"));
    CHECK_TRUE(ctrl.GetAnim2DAsset()->clips[0].visualTracks[0].frames.size() == 1u);
    CHECK_TRUE(ctrl.GetAnim2DAsset()->clips[0].visualTracks[0].frames.front().sliceName == "First");
    std::uint32_t atlasClip = MOTION_EDITOR_INVALID_INDEX;
    CHECK_TRUE(ctrl.AddClip("AtlasNewClip", 1.0f, 1u, &atlasClip, true));
    CHECK_TRUE(ctrl.GetAnim2DAsset()->clips[atlasClip].visualTracks[0].frames.empty());

    CHECK_TRUE(ctrl.CreateBlankAnim2dDocument("FullFrame", 100.0f, 10.0f));
    aero_engine::anim2d::Anim2DVisualFrameDef fullTexture{};
    fullTexture.texturePath = "explicit-full.png";
    CHECK_TRUE(ctrl.PatchVisualFrameAnim2D(0u, 0u, 0u, fullTexture));
    CHECK_TRUE(ctrl.AddOrPatchSlotAnim2D("body", "atlas.png", {}, {}, {}, false, true, false, 0u, true));
    CHECK_TRUE(ctrl.GetAnim2DAsset()->clips[0].visualTracks[0].frames.size() == 1u);
    CHECK_TRUE(ctrl.GetAnim2DAsset()->clips[0].visualTracks[0].frames.front().texturePath == "explicit-full.png");

    CHECK_TRUE(ctrl.CreateBlankAnim2dDocument("AtlasBatch", 100.0f, 10.0f));
    aero_engine::anim2d::Anim2DVisualFrameDef f0{};
    f0.sliceName = "OldFirst";
    f0.durationSec = 0.25f;
    f0.flipX = true;
    f0.worldWidth = 2.0f;
    f0.worldHeight = 3.0f;
    CHECK_TRUE(ctrl.PatchVisualFrameAnim2D(0u, 0u, 0u, f0));
    CHECK_TRUE(ctrl.AppendSliceToVisualTrackAnim2D(0u, 0u, "OldSecond", 0.5f));

    const auto before = ctrl.GetAnim2DAsset()->SerializeToText();
    const auto undoCount = bus.UndoCount();
    std::uint32_t lastFrame = MOTION_EDITOR_INVALID_INDEX;
    CHECK_TRUE(ctrl.ApplyAtlasSlicesAnim2D(0u, 0u, {"A", "B", "C"}, 0u, {}, 0.0f, false, &lastFrame));
    CHECK_TRUE(lastFrame == 2u);
    CHECK_TRUE(bus.UndoCount() == undoCount + 1u);
    const auto& frames = ctrl.GetAnim2DAsset()->clips[0].visualTracks[0].frames;
    CHECK_TRUE(frames.size() == 3u);
    CHECK_TRUE(frames[0].sliceName == "A" && frames[0].flipX && frames[0].worldWidth == 2.0f);
    CHECK_TRUE(frames[1].sliceName == "B" && frames[1].durationSec == 0.5f);
    CHECK_TRUE(frames[2].sliceName == "C" && frames[2].durationSec == 0.5f);
    CHECK_TRUE(bus.Undo() && ctrl.GetAnim2DAsset()->SerializeToText() == before);
    CHECK_TRUE(bus.Redo() && ctrl.GetAnim2DAsset()->clips[0].visualTracks[0].frames.size() == 3u);

    CHECK_TRUE(ctrl.ApplyAtlasSlicesAnim2D(0u, 0u, {"D", "E"}, MOTION_EDITOR_INVALID_INDEX, {}, 0.25f, false, &lastFrame));
    CHECK_TRUE(lastFrame == 4u);
    CHECK_TRUE(ctrl.GetAnim2DAsset()->clips[0].visualTracks[0].frames[3].sliceName == "D");
    CHECK_TRUE(ctrl.GetAnim2DAsset()->clips[0].visualTracks[0].frames[4].sliceName == "E");
    CHECK_TRUE(!ctrl.ApplyAtlasSlicesAnim2D(0u, 0u, {"Valid", ""}, 0u, {}, 0.0f, false));
    CHECK_TRUE(bus.Undo() && ctrl.GetAnim2DAsset()->clips[0].visualTracks[0].frames.size() == 3u);

    // Auto-pattern inference for multi-dir slices
    CHECK_TRUE(ctrl.ApplyAtlasSlicesAnim2D(0u, 0u, {"scv_d00_f00", "scv_d00_f01"}, 0u, {}, 0.1f, true, &lastFrame));
    CHECK_TRUE(!ctrl.GetAnim2DAsset()->clips[0].visualTracks[0].slicePattern.empty());
    return 0;
}

int TestAnim2dPartTreeDirAnchorsAndDynamicLayerMasks() {
    using namespace aero_studio;
    EditorTransactionBus bus;
    MotionAuthoringController ctrl(bus);
    std::string err;
    CHECK_TRUE(ctrl.CreateBlankAnim2dDocument("SCV_Modular", 100.0f, 12.0f, &err));
    CHECK_TRUE(ctrl.IsAnim2d());
    CHECK_TRUE(ctrl.AddOrPatchSlotAnim2D("scv_slot", "textures/scv.png", "", "", "", true, true, true, 0u));

    // Skins & Default Equips (All-in-One Actor2D)
    CHECK_TRUE(ctrl.AddOrPatchSkinAnim2D("Gold", "scv_slot", "textures/scv_gold.png", "", ""));
    aero_engine::anim2d::Anim2DEquipDef eq{};
    eq.mountName = "weld_tip";
    eq.assetPath = "anims/WeldSpark.anim2d";
    eq.sortingOrderOffset = 2;
    CHECK_TRUE(ctrl.AddOrPatchEquipAnim2D(MOTION_EDITOR_INVALID_INDEX, eq));
    CHECK_TRUE(ctrl.GetAnim2DAsset()->skins.size() == 1u);
    CHECK_TRUE(ctrl.GetAnim2DAsset()->equips.size() == 1u);

    // Multi-dir 17-Way-FlipX clip with slicePattern + sparse dirOverride + byDir mount
    std::uint32_t clipIdx = 0u;
    CHECK_TRUE(ctrl.AddClip("SCV_Weld", 0.5f, 1u, &clipIdx));
    CHECK_TRUE(ctrl.PatchClipAnim2D(clipIdx, "SCV_Weld", "", "scv_slot", 4u, 1u, 12.0f));
    auto vt0 = ctrl.GetAnim2DAsset()->clips[clipIdx].visualTracks[0];
    vt0.slicePattern = "scv_d{dir:02d}_f{frame:02d}";
    CHECK_TRUE(ctrl.PatchVisualTrackAnim2D(clipIdx, 0u, vt0));
    aero_engine::anim2d::Anim2DVisualDirOverride dirOv{};
    dirOv.dirIndex = 8;
    dirOv.frameIndex = 0;
    dirOv.sliceName = "scv_custom_e0";
    dirOv.hasOffset = true;
    dirOv.x = 0.05f;
    CHECK_TRUE(ctrl.UpsertVisualDirOverrideAnim2D(clipIdx, 0u, dirOv));

    aero_engine::anim2d::Anim2DMountDef weldMount{};
    weldMount.name = "weld_tip";
    weldMount.kind = aero_engine::anim2d::Anim2DMountKind::AnchorPoint;
    weldMount.byDir = true;
    std::uint32_t mountIdx = 0u;
    CHECK_TRUE(ctrl.AddMountAnim2D(clipIdx, weldMount, &mountIdx));
    aero_engine::anim2d::Anim2DMountDirKey dk0{}, dk8{};
    dk0.dirIndex = 0; dk0.x = 0.0f; dk0.y = 0.20f; dk0.rotationDeg = 0.0f;
    dk8.dirIndex = 8; dk8.x = 0.40f; dk8.y = 0.00f; dk8.rotationDeg = 90.0f;
    CHECK_TRUE(ctrl.UpsertMountDirKeyAnim2D(clipIdx, mountIdx, dk0));
    CHECK_TRUE(ctrl.UpsertMountDirKeyAnim2D(clipIdx, mountIdx, dk8));

    // Evaluate interpolated direction dir=4 -> weld_tip interpolates halfway to (0.20, 0.10)
    CHECK_TRUE(ctrl.SelectClip(clipIdx));
    CHECK_TRUE(ctrl.SetAnim2DDirectionIndex(4));
    const auto* pose4 = ctrl.GetAnim2DEvaluatedPose();
    CHECK_TRUE(pose4 != nullptr && pose4->sockets.size() == 1u);
    CHECK_TRUE(std::fabs(pose4->sockets[0].localX - 0.20f) < 1e-3f);
    CHECK_TRUE(std::fabs(pose4->sockets[0].localY - 0.10f) < 1e-3f);

    // Dynamic N-Layer + Track Mask (replaces legacy partMask)
    std::uint32_t cargoLayerIdx = 0u;
    CHECK_TRUE(ctrl.AddLayerAnim2D("Cargo", 0u, 1.0f, true, {"WeldSpark", "weld_tip"}, &cargoLayerIdx));
    CHECK_TRUE(ctrl.GetAnim2DAsset()->layers.size() == cargoLayerIdx + 1u);
    CHECK_TRUE(ctrl.GetAnim2DAsset()->layers[cargoLayerIdx].trackMask.size() == 2u);
    CHECK_TRUE(ctrl.SetLayerTrackMaskAnim2D(cargoLayerIdx, {"WeldSpark"}));
    CHECK_TRUE(ctrl.GetAnim2DAsset()->layers[cargoLayerIdx].trackMask.size() == 1u);
    CHECK_TRUE(ctrl.GetAnim2DAsset()->LayerAffectsTrack(cargoLayerIdx, "WeldSpark"));
    CHECK_TRUE(!ctrl.GetAnim2DAsset()->LayerAffectsTrack(cargoLayerIdx, "Body"));

    const auto layerViews = ctrl.QueryLayerStates();
    CHECK_TRUE(layerViews.size() == ctrl.GetAnim2DAsset()->layers.size());

    // Undo / Redo check on Track Mask & Layer removal
    CHECK_TRUE(bus.Undo());
    CHECK_TRUE(ctrl.GetAnim2DAsset()->layers[cargoLayerIdx].trackMask.size() == 2u);
    CHECK_TRUE(bus.Redo());
    CHECK_TRUE(ctrl.GetAnim2DAsset()->layers[cargoLayerIdx].trackMask.size() == 1u);
    CHECK_TRUE(ctrl.RemoveLayerAnim2D(cargoLayerIdx));
    CHECK_TRUE(ctrl.GetAnim2DAsset()->layers.size() == cargoLayerIdx);
    CHECK_TRUE(bus.Undo());
    CHECK_TRUE(ctrl.GetAnim2DAsset()->layers.size() == cargoLayerIdx + 1u);

    // PatchTransitionCondition on Anim2D State Machine
    std::uint32_t stIdx = 0u, inIdx = 0u, trIdx = 0u, condIdx = 0u;
    CHECK_TRUE(ctrl.AddState(0u, "Weld", clipIdx, 3u, &stIdx));
    CHECK_TRUE(ctrl.AddInput("IsWelding", 1u, 0.0f, &inIdx));
    CHECK_TRUE(ctrl.AddStateTransition(0u, 1u, stIdx, 0.0f, &trIdx));
    CHECK_TRUE(ctrl.AddTransitionCondition(trIdx, inIdx, 0u, 1.0f, &condIdx));
    CHECK_TRUE(ctrl.PatchTransitionCondition(condIdx, inIdx, 1u, 0.5f));
    CHECK_TRUE(!ctrl.GetAnim2DAsset()->layers[0].transitions.empty());
    CHECK_TRUE(!ctrl.GetAnim2DAsset()->layers[0].transitions.back().conditions.empty());
    CHECK_TRUE(std::fabs(ctrl.GetAnim2DAsset()->layers[0].transitions.back().conditions[0].threshold - 0.5f) < 1e-4f);
    CHECK_TRUE(bus.Undo());
    CHECK_TRUE(std::fabs(ctrl.GetAnim2DAsset()->layers[0].transitions.back().conditions[0].threshold - 1.0f) < 1e-4f);
    return 0;
}

int TestAnim2dV4ProAuthoringCurvesRootMotionAndValidator() {
    using namespace aero_studio;
    EditorTransactionBus bus;
    MotionAuthoringController ctrl(bus);

    // 1. Load upgraded CyberKnight.anim2d (version=4) and verify v4 fields round-trip cleanly
    const std::filesystem::path cyberPath =
        std::filesystem::path(__FILE__).parent_path().parent_path() / "tests/fixtures/actor_binding/anims/CyberKnight.anim2d";
    if (std::filesystem::is_regular_file(cyberPath)) {
        std::string loadErr;
        CHECK_TRUE(ctrl.LoadAnim2dFile(cyberPath, &loadErr));
        CHECK_TRUE(ctrl.IsAnim2d());
        const auto* ck = ctrl.GetAnim2DAsset();
        CHECK_TRUE(ck != nullptr);
        CHECK_TRUE(ck->formatVersion == aero_engine::anim2d::kAnim2DFormatVersion);
        CHECK_TRUE(!ck->skins.empty() && ck->skins[0].name == "GoldKnight");
        CHECK_TRUE(!ck->skins[0].overrides.empty() && ck->skins[0].overrides[0].hasTint);
        const std::uint32_t slashIdx = ck->FindClipIndex("Slash");
        CHECK_TRUE(slashIdx < ck->clips.size());
        CHECK_TRUE(ck->clips[slashIdx].hasRootMotion);
        CHECK_TRUE(!ck->clips[slashIdx].rootMotionCurves.empty());
        CHECK_TRUE(ck->clips[slashIdx].visualTracks.size() >= 2u);
        CHECK_TRUE(ck->clips[slashIdx].visualTracks[1].curves.size() >= 2u);
    }

    // 2. Test Anim2DV4AuthoringService operations, live-drag single-step Undo, A/B work area & {dir}+{frame} Auto Pattern
    std::string createErr;
    CHECK_TRUE(ctrl.CreateBlankAnim2dDocument("V4Hero", 32.0f, 12.0f, &createErr));
    CHECK_TRUE(ctrl.IsAnim2d());
    const std::uint32_t ci = ctrl.ActiveClipIndex();

    // Per-channel Bezier curves (Opacity + Emissive)
    aero_engine::anim2d::Anim2DCurveKey ck0{};
    ck0.timeSec = 0.0f; ck0.value = 0.4f; ck0.interp = aero_engine::anim2d::Anim2DKeyframeInterp::Bezier;
    aero_engine::anim2d::Anim2DCurveKey ck1{};
    ck1.timeSec = 0.2f; ck1.value = 1.0f; ck1.interp = aero_engine::anim2d::Anim2DKeyframeInterp::Bezier;
    CHECK_TRUE(ctrl.UpsertVisualCurveKeyAnim2D(ci, 0u, aero_engine::anim2d::Anim2DCurveChannel::Opacity, ck0));
    CHECK_TRUE(ctrl.UpsertVisualCurveKeyAnim2D(ci, 0u, aero_engine::anim2d::Anim2DCurveChannel::Opacity, ck1));
    CHECK_TRUE(!ctrl.GetAnim2DAsset()->clips[ci].visualTracks[0].curves.empty());
    CHECK_TRUE(ctrl.GetAnim2DAsset()->clips[ci].visualTracks[0].curves[0].keys.size() == 2u);

    // Root Motion curve + v4 clip props
    CHECK_TRUE(ctrl.SetClipV4PropsAnim2D(ci, 0.50f, true));
    CHECK_TRUE(ctrl.UpsertRootMotionKeyAnim2D(ci, aero_engine::anim2d::Anim2DCurveChannel::RootX, ck1));
    CHECK_TRUE(ctrl.GetAnim2DAsset()->clips[ci].hasRootMotion);
    CHECK_TRUE(std::fabs(ctrl.GetAnim2DAsset()->clips[ci].explicitDurationSec - 0.50f) < 1e-4f);
    CHECK_TRUE(!ctrl.GetAnim2DAsset()->clips[ci].rootMotionCurves.empty());

    // Bulk pivot align, bulk offset, bulk retime
    CHECK_TRUE(ctrl.BulkAlignTrackPivotsAnim2D(ci, 0u, 0.5f, 0.0f));
    CHECK_TRUE(std::fabs(ctrl.GetAnim2DAsset()->clips[ci].visualTracks[0].frames[0].pivotY) < 1e-4f);
    const float prevDur = ctrl.GetAnim2DAsset()->clips[ci].visualTracks[0].frames[0].durationSec;
    CHECK_TRUE(ctrl.BulkRetimeClipAnim2D(ci, 2.0f));
    CHECK_TRUE(std::fabs(ctrl.GetAnim2DAsset()->clips[ci].visualTracks[0].frames[0].durationSec - prevDur * 2.0f) < 1e-3f);

    // Spine-style Skin Tint override CRUD
    aero_engine::anim2d::Anim2DSkinOverride skOv{};
    skOv.slotName = ctrl.GetAnim2DAsset()->defaultSlot;
    skOv.hasTint = true;
    skOv.tintR = 1.0f; skOv.tintG = 0.8f; skOv.tintB = 0.2f; skOv.tintA = 1.0f;
    CHECK_TRUE(ctrl.UpsertSkinSlotOverrideAnim2D("Golden", skOv));
    CHECK_TRUE(!ctrl.GetAnim2DAsset()->skins.empty());
    CHECK_TRUE(ctrl.RemoveSkinSlotOverrideAnim2D("Golden", skOv.slotName));

    // State Machine v4: BlendSpace1D + SubStateMachine + TransitionV4 + WindowCondition + LayerWeight
    std::uint32_t bs1dIdx = 0u, subSmIdx = 0u, trIdx = 0u;
    CHECK_TRUE(ctrl.AddBlendSpace1DAnim2D(0u, "Speed1D", "Speed", 240.0f, 120.0f, &bs1dIdx));
    CHECK_TRUE(ctrl.GetAnim2DAsset()->layers[0].states[bs1dIdx].kind == aero_engine::anim2d::Anim2DSmStateKind::BlendSpace1D);
    CHECK_TRUE(ctrl.AddSubStateMachineAnim2D(0u, "CombatSM", "Combo1", ctrl.GetAnim2DAsset()->clips[ci].name, 420.0f, 120.0f, &subSmIdx));
    CHECK_TRUE(ctrl.GetAnim2DAsset()->layers[0].states[subSmIdx].kind == aero_engine::anim2d::Anim2DSmStateKind::SubStateMachine);
    CHECK_TRUE(ctrl.AddStateTransition(0u, 0u, bs1dIdx, 0.0f, &trIdx));
    CHECK_TRUE(ctrl.PatchTransitionV4Anim2D(0u, trIdx, 0.08f, 12, aero_engine::anim2d::Anim2DInterruptSource::Destination, false, 0.9f));
    CHECK_TRUE(ctrl.AddWindowConditionAnim2D(0u, trIdx, aero_engine::anim2d::Anim2DWindowKind::Cancel, "Dash"));
    const auto& trRef = ctrl.GetAnim2DAsset()->layers[0].transitions[trIdx];
    CHECK_TRUE(trRef.priority == 12);
    CHECK_TRUE(std::fabs(trRef.durationSec - 0.08f) < 1e-4f);
    CHECK_TRUE(trRef.interruptSource == aero_engine::anim2d::Anim2DInterruptSource::Destination);
    CHECK_TRUE(!trRef.conditions.empty() && trRef.conditions.back().op == aero_engine::anim2d::Anim2DCondOp::WindowActive);
    CHECK_TRUE(ctrl.SetRuntimeLayerWeightAnim2D(0u, 0.75f));

    // A/B work-area loop stepping
    ctrl.SetAnim2dWorkArea(true, 0.05f, 0.15f);
    CHECK_TRUE(ctrl.ScrubActiveClip(0.06f));
    ctrl.Play();
    CHECK_TRUE(ctrl.Step(0.12f)); // wraps back inside [0.05, 0.15]
    CHECK_TRUE(ctrl.CurrentTime() >= 0.05f - 1e-3f && ctrl.CurrentTime() <= 0.15f + 1e-3f);
    ctrl.Pause();
    ctrl.SetAnim2dWorkArea(false, 0.0f, 0.0f);

    // Coalesced live-drag Undo (multiple frame drags -> 1 Undo restores original X)
    const float origX = ctrl.GetAnim2DAsset()->clips[ci].visualTracks[0].frames[0].x;
    ctrl.BeginAnim2dLiveDrag();
    for (int step = 1; step <= 4; ++step) {
        auto vf = ctrl.GetAnim2DAsset()->clips[ci].visualTracks[0].frames[0];
        vf.x = origX + 0.1f * static_cast<float>(step);
        CHECK_TRUE(ctrl.PatchVisualFrameAnim2D(ci, 0u, 0u, vf, "LiveDrag"));
    }
    ctrl.EndAnim2dLiveDrag("Drag Frame");
    CHECK_TRUE(std::fabs(ctrl.GetAnim2DAsset()->clips[ci].visualTracks[0].frames[0].x - (origX + 0.4f)) < 1e-3f);
    CHECK_TRUE(bus.Undo());
    CHECK_TRUE(std::fabs(ctrl.GetAnim2DAsset()->clips[ci].visualTracks[0].frames[0].x - origX) < 1e-3f);

    // {dir}+{frame} Auto Pattern detection
    const std::vector<std::string> dirFrameSlices = {"walk_d00_f00", "walk_d00_f01", "walk_d00_f02"};
    CHECK_TRUE(ctrl.ApplyAtlasSlicesAnim2D(ci, 0u, dirFrameSlices, 0u, {}, 0.1f, true));
    const std::string& pat = ctrl.GetAnim2DAsset()->clips[ci].visualTracks[0].slicePattern;
    CHECK_TRUE(pat.find("{dir") != std::string::npos && pat.find("{frame") != std::string::npos);

    // Phase 2 Regressions: BlendSpace1D/SubSM kind labels, SubSM scope filtering + @Exit link, Onion/StageGuides, SaveAnim2dFile
    CHECK_TRUE(ctrl.AddBlendSpace1DAnim2D(0u, "Move1D", "Speed", 240.0f, 120.0f, nullptr));
    CHECK_TRUE(ctrl.AddSubStateMachineAnim2D(0u, "CombatSub", "Strike1", "", 420.0f, 180.0f, nullptr));
    const auto stViews = ctrl.GetLayerStates(0u);
    bool sawBs1d = false, sawSubSm = false;
    for (const auto& sv : stViews) {
        if (sv.name == "Move1D" && sv.kindLabel == "BlendSpace1D") sawBs1d = true;
        if (sv.name == "CombatSub" && sv.kindLabel == "SubStateMachine") sawSubSm = true;
    }
    CHECK_TRUE(sawBs1d && sawSubSm);

    // Root graph hides CombatSub child "Strike1"; drilling into "CombatSub" shows "Strike1" + virtual "@Exit" + exit link!
    const auto rootGraph = ctrl.BuildStateMachineGraphView(0u);
    bool rootHasChild = false;
    for (const auto& nd : rootGraph.nodes) {
        if (nd.title == "Strike1") rootHasChild = true;
    }
    CHECK_TRUE(!rootHasChild);

    ctrl.SetAnim2dActiveSubSm("CombatSub");
    const auto subGraph = ctrl.BuildStateMachineGraphView(0u);
    bool subHasStrike1 = false, subHasExit = false, subHasExitLink = false;
    for (const auto& nd : subGraph.nodes) {
        if (nd.title == "Strike1") subHasStrike1 = true;
        if (nd.title == "@Exit") subHasExit = true;
    }
    for (const auto& lk : subGraph.links) {
        if (lk.toNodeId.find("_exit") != std::string::npos) subHasExitLink = true;
    }
    CHECK_TRUE(subHasStrike1 && subHasExit && subHasExitLink);
    ctrl.SetAnim2dActiveSubSm({});

    // OnionSkinConfig & StageGuideConfig persistence
    Anim2DV4AuthoringService::OnionSkinConfig ocfg{};
    ocfg.enabled = true; ocfg.prevFrames = 3; ocfg.nextFrames = 2; ocfg.drawInFront = true;
    ctrl.SetAnim2dOnionSkinConfig(ocfg);
    CHECK_TRUE(ctrl.GetAnim2dOnionSkinConfig().prevFrames == 3 && ctrl.GetAnim2dOnionSkinConfig().drawInFront);

    Anim2DV4AuthoringService::StageGuideConfig gcfg{};
    gcfg.showCheckerboard = false; gcfg.showRootMotionTrail = false;
    ctrl.SetAnim2dStageGuides(gcfg);
    CHECK_TRUE(!ctrl.GetAnim2dStageGuides().showCheckerboard && !ctrl.GetAnim2dStageGuides().showRootMotionTrail);

    // Phase 3 Regressions: in-place curve key move (no duplicate keys), BulkRetimeRange, live audio queue
    aero_engine::anim2d::Anim2DCurveKey movedK{};
    movedK.timeSec = 0.05f;
    movedK.value = 0.72f;
    movedK.interp = aero_engine::anim2d::Anim2DKeyframeInterp::Bezier;
    movedK.outTangentX = 0.4f; movedK.outTangentY = 0.8f;
    CHECK_TRUE(ctrl.UpsertVisualCurveKeyAnim2D(ci, 0u, aero_engine::anim2d::Anim2DCurveChannel::Opacity, movedK, {}, 0));
    const auto& vtCurves = ctrl.GetAnim2DAsset()->clips[ci].visualTracks[0].curves;
    std::size_t opKeyCount = 0u;
    float opFirstT = -1.0f;
    for (const auto& ct : vtCurves) {
        if (ct.channel == aero_engine::anim2d::Anim2DCurveChannel::Opacity) {
            opKeyCount = ct.keys.size();
            if (!ct.keys.empty()) opFirstT = ct.keys[0].timeSec;
        }
    }
    CHECK_TRUE(opKeyCount == 2u && std::fabs(opFirstT - 0.05f) < 1e-3f);

    const float durBeforeRetime = ctrl.GetAnim2DAsset()->clips[ci].cachedDurationSec;
    CHECK_TRUE(ctrl.BulkRetimeRangeAnim2D(ci, 0.0f, durBeforeRetime * 0.5f, 2.0f));
    CHECK_TRUE(ctrl.GetAnim2DAsset()->clips[ci].cachedDurationSec > durBeforeRetime * 1.25f);

    // Phase 4 Regressions: StageGuideConfig GPU/Lit toggles + Visual scale curve & pivot direct manipulation
    Anim2DV4AuthoringService::StageGuideConfig gcfg4 = ctrl.GetAnim2dStageGuides();
    gcfg4.useGpuPreviewHost = false;
    gcfg4.previewLighting = false;
    ctrl.SetAnim2dStageGuides(gcfg4);
    CHECK_TRUE(!ctrl.GetAnim2dStageGuides().useGpuPreviewHost && !ctrl.GetAnim2dStageGuides().previewLighting);
    gcfg4.useGpuPreviewHost = true;
    gcfg4.previewLighting = true;
    ctrl.SetAnim2dStageGuides(gcfg4);
    CHECK_TRUE(ctrl.GetAnim2dStageGuides().useGpuPreviewHost && ctrl.GetAnim2dStageGuides().previewLighting);

    // Verify ScaleX/ScaleY curve upsert (stage corner scale gizmo backend) + pivot patch live drag coalescing
    const float origPivY = ctrl.GetAnim2DAsset()->clips[ci].visualTracks[0].frames[0].pivotY;
    const float targetPivY = (std::fabs(origPivY) < 0.1f) ? 0.85f : 0.0f;
    ctrl.BeginAnim2dLiveDrag();
    aero_engine::anim2d::Anim2DCurveKey skx{};
    skx.timeSec = 0.0f; skx.value = 1.45f; skx.interp = aero_engine::anim2d::Anim2DKeyframeInterp::Bezier;
    CHECK_TRUE(ctrl.UpsertVisualCurveKeyAnim2D(ci, 0u, aero_engine::anim2d::Anim2DCurveChannel::ScaleX, skx, "Phase4.ScaleX"));
    auto vfPiv = ctrl.GetAnim2DAsset()->clips[ci].visualTracks[0].frames[0];
    vfPiv.pivotX = 0.5f; vfPiv.pivotY = targetPivY;
    CHECK_TRUE(ctrl.PatchVisualFrameAnim2D(ci, 0u, 0u, vfPiv, "Phase4.Pivot"));
    ctrl.EndAnim2dLiveDrag("Phase4 Visual Gizmo Edit");
    CHECK_TRUE(std::fabs(ctrl.GetAnim2DAsset()->clips[ci].visualTracks[0].frames[0].pivotY - targetPivY) < 1e-4f);
    CHECK_TRUE(bus.Undo());
    CHECK_TRUE(std::fabs(ctrl.GetAnim2DAsset()->clips[ci].visualTracks[0].frames[0].pivotY - origPivY) < 1e-4f);

    return 0;
}

int TestMotionPenGeometryAndPersistence() {
    using namespace aero::motion;
    using aero_studio::MotionPenDraft;
    MotionPenDraft draft;
    CHECK_TRUE(draft.Down(40.0f, 60.0f, 8.0f, 2.0f) == MotionPenDraft::Press::Place);
    CHECK_TRUE(draft.Move(75.0f, 35.0f, 3.0f));
    CHECK_TRUE(draft.Up(75.0f, 35.0f, 3.0f));
    CHECK_TRUE(draft.Anchors()[0].handle_x == 35.0f && draft.Anchors()[0].handle_y == -25.0f);
    CHECK_TRUE(draft.Down(140.0f, 55.0f, 8.0f, 2.0f) == MotionPenDraft::Press::Place);
    CHECK_TRUE(draft.Up(140.0f, 55.0f, 3.0f));
    CHECK_TRUE(draft.Anchors()[1].handle_x == 0.0f);
    CHECK_TRUE(draft.Down(107.0f, 152.0f, 8.0f, 2.0f) == MotionPenDraft::Press::Place);
    CHECK_TRUE(draft.Up(107.0f, 152.0f, 3.0f));
    CHECK_TRUE(draft.Down(42.0f, 61.0f, 8.0f, 2.0f) == MotionPenDraft::Press::Close);
    CHECK_TRUE(draft.Anchors().size() == 3u && !draft.IsDragging());

    MotionDocumentBuilder builder;
    MotionArtboardDef first{};
    first.name = builder.InternString("Main");
    first.nodesRange = {0u, 2u};
    MotionArtboardDef second{};
    second.name = builder.InternString("Other");
    second.nodesRange = {2u, 2u};
    builder.artboards = {first, second};
    MotionNodeDef group{};
    group.name = builder.InternString("Root");
    MotionNodeDef original{};
    original.name = builder.InternString("Existing Shape");
    original.kind = MotionNodeKind::Shape;
    original.parentNodeIdx = 0u;
    MotionNodeDef child{};
    child.name = builder.InternString("Other Child");
    child.parentNodeIdx = 2u;
    builder.nodes = {group, original, group, child};
    std::vector<std::uint8_t> source;
    CHECK_TRUE(builder.BuildAmobBytes(source));

    aero_studio::EditorTransactionBus bus;
    aero_studio::MotionAuthoringController motion(bus);
    CHECK_TRUE(motion.LoadAmobBytes(source.data(), source.size()));
    std::uint32_t open = MOTION_EDITOR_INVALID_INDEX;
    std::uint32_t closed = MOTION_EDITOR_INVALID_INDEX;
    CHECK_TRUE(motion.AddVectorPath(draft.Anchors(), false, &open));
    CHECK_TRUE(open == 2u);
    CHECK_TRUE(motion.AddVectorPath(draft.Anchors(), true, &closed));
    CHECK_TRUE(closed == 3u);
    CHECK_TRUE(bus.Undo());
    CHECK_TRUE(motion.GetSummary().nodeCount == 3u);
    CHECK_TRUE(bus.Redo());
    CHECK_TRUE(motion.GetSummary().nodeCount == 4u);

    std::vector<std::uint8_t> output;
    CHECK_TRUE(motion.ExportAmobBytes(output));
    MotionDocumentOwner decoded;
    CHECK_TRUE(DecodeAmobOwned(output.data(), output.size(), decoded));
    const auto& doc = decoded.View();
    CHECK_TRUE(doc.nodes.size() == 6u);
    CHECK_TRUE(doc.artboards.size() == 2u && doc.artboards[1].nodesRange.offset == 4u);
    CHECK_TRUE(doc.nodes[5].parentNodeIdx == 4u);
    const auto order = doc.u32Indices.subspan(doc.artboards[0].renderOrderRange.offset, doc.artboards[0].renderOrderRange.count);
    CHECK_TRUE(order.size() == 4u && order[1] == 1u && order[2] == open && order[3] == closed);
    CHECK_TRUE(doc.nodes[open].kind == MotionNodeKind::Shape && doc.nodes[open].paintsRange.count == 1u);
    CHECK_TRUE(doc.nodes[closed].kind == MotionNodeKind::Shape && doc.nodes[closed].paintsRange.count == 2u);
    const auto& openPath = doc.paths[doc.nodes[open].pathsRange.offset];
    const auto& closedPath = doc.paths[doc.nodes[closed].pathsRange.offset];
    CHECK_TRUE(openPath.closed == 0u && closedPath.closed == 1u);
    CHECK_TRUE(openPath.verticesRange.count == 3u && closedPath.verticesRange.count == 3u);
    const auto& curve = doc.pathVertices[closedPath.verticesRange.offset];
    CHECK_TRUE(curve.vertexFlags == 1u && curve.inX == -35.0f && curve.outY == -25.0f);
    CHECK_TRUE(curve.x + doc.nodes[closed].x == 40.0f && curve.y + doc.nodes[closed].y == 60.0f);

    CHECK_TRUE(draft.Pop() && draft.Anchors().size() == 2u);
    CHECK_TRUE(!motion.AddVectorPath(draft.Anchors(), true));
    draft.Clear();
    CHECK_TRUE(!draft.Pop() && !draft.Hover() && !draft.IsDragging());
    return 0;
}

int TestXamlPreviewIndexedGradientStops() {
    constexpr auto source = R"GRAD(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
      <VisualStateManager.VisualStateGroups>
        <VisualStateGroup x:Name="Common">
          <VisualState x:Name="Hover">
            <Storyboard>
              <ColorAnimationUsingKeyFrames Storyboard.TargetName="Bg" Storyboard.TargetProperty="(Panel.Background).(GradientBrush.GradientStops)[1].(GradientStop.Color)">
                <LinearColorKeyFrame KeyTime="0" Value="#78DA9858"/>
              </ColorAnimationUsingKeyFrames>
              <DoubleAnimationUsingKeyFrames Storyboard.TargetName="Bg" Storyboard.TargetProperty="(Panel.Background).(GradientBrush.GradientStops)[0].(GradientStop.Offset)">
                <DiscreteDoubleKeyFrame KeyTime="0" Value="0.125"/>
              </DoubleAnimationUsingKeyFrames>
              <ColorAnimationUsingKeyFrames Storyboard.TargetName="Bg" Storyboard.TargetProperty="(Panel.Background).(GradientBrush.GradientStops)[8].(GradientStop.Color)">
                <LinearColorKeyFrame KeyTime="0" Value="#FFCC0000"/>
              </ColorAnimationUsingKeyFrames>
            </Storyboard>
          </VisualState>
        </VisualStateGroup>
      </VisualStateManager.VisualStateGroups>
      <Border x:Name="Bg">
        <Border.Background>
          <RadialGradientBrush>
            <RadialGradientBrush.GradientStops>
              <GradientStop Offset="0" Color="#3FDA9858"/>
              <GradientStop Offset="1" Color="#3FDA9858"/>
            </RadialGradientBrush.GradientStops>
          </RadialGradientBrush>
        </Border.Background>
      </Border>
      <Border x:Name="Sibling">
        <Border.Background>
          <LinearGradientBrush>
            <GradientStop Offset="0" Color="#3FDA9858"/>
            <GradientStop Offset="1" Color="#3FDA9858"/>
          </LinearGradientBrush>
        </Border.Background>
      </Border>
    </Grid>)GRAD";
    aero::XamlDomDocument authored, preview;
    CHECK_TRUE(aero::XamlDomDocument::Parse(source, authored));
    const std::string shown = aero_studio::XamlVsmAndStoryboardCodec::BuildPreviewXamlForVisualState(
        authored, "Common", "Hover", authored.RootElementId());
    CHECK_TRUE(aero::XamlDomDocument::Parse(shown, preview));
    const auto stopColors = [&](std::string_view name) {
        std::vector<std::pair<std::string, std::string>> values;
        const auto owner = preview.FindElementByName(name);
        for (const auto& el : preview.Elements()) {
            if (el.localName != "GradientStop") continue;
            for (auto parent = preview.GetElement(el.parentId); parent; parent = preview.GetElement(parent->parentId)) {
                if (parent->id != owner) continue;
                values.emplace_back(*preview.GetAttributeValue(el.id, "Color"),
                                    *preview.GetAttributeValue(el.id, "Offset"));
                break;
            }
        }
        return values;
    };
    const auto bg = stopColors("Bg");
    CHECK_TRUE(bg.size() == 2u && bg[0].first == "#3FDA9858" && bg[0].second == "0.125" &&
               bg[1].first == "#78DA9858" && bg[1].second == "1");
    const auto sibling = stopColors("Sibling");
    CHECK_TRUE(sibling.size() == 2u && sibling[0].first == "#3FDA9858" && sibling[1].first == "#3FDA9858");
    CHECK_TRUE(shown.find("Fill.Stop1Color=") == std::string::npos &&
               shown.find("Unsupported.GradientStop=") == std::string::npos);
    CHECK_TRUE(authored.SourceText() == source);
    CHECK_TRUE(aero_studio::XamlVsmAndStoryboardCodec::BuildPreviewXamlForVisualState(
        authored, "Common", "Base", authored.RootElementId()) == source);
    return 0;
}

#include "MotionVectorTopologyTest.inl"
#include "xaml_scoped_rename_tests.inl"
#include "xaml_canvas_safety_tests.inl"
#include "xaml_binding_safety_tests.inl"
#include "xaml_focus_navigation_tests.inl"
#include "xaml_round_trip_tests.inl"
#include "xaml_resource_mutation_tests.inl"
#include "xaml_value_curve_native_tests.inl"

} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string_view(argv[1]) == "--xaml-value-curve")
        return TestXamlValueCurveSampling(argc > 2 ? std::filesystem::path(argv[2]) : std::filesystem::path{});
    if (argc > 1 && std::string_view(argv[1]) == "--xaml-preview-gradient") {
        const int result = TestXamlPreviewIndexedGradientStops();
        if (!result) std::cout << "[PASS] exact indexed VSM gradient preview and source preservation.\n";
        return result;
    }
    if (argc > 1 && std::string_view(argv[1]) == "--xaml-scroll-selection") return TestXamlDesignerScrollViewportSelection();
    if (argc > 1 && std::string_view(argv[1]) == "--xaml-project-viewbox") {
        if (const int rc = TestXamlDesignerScrollViewportSelection(); rc != 0) return rc;
        return TestXamlDesignerProjectedViewbox();
    }
    if (argc > 1 && std::string_view(argv[1]) == "--xaml-canvas-safety") return TestXamlCanvasPropertySafety();
    if (argc > 1 && std::string_view(argv[1]) == "--xaml-binding-safety") return TestXamlBindingSafety();
    if (argc > 1 && std::string_view(argv[1]) == "--xaml-imported-design-data")
        return TestImportedXamlDesignData();
    if (argc > 1 && std::string_view(argv[1]) == "--xaml-static-stats")
        return TestStaticAnimatedStatPreview();
    if (argc > 1 && std::string_view(argv[1]) == "--xaml-round-trip") {
        if (int rc = TestXamlVsmStoryboardRecordingAndAnimatedSourceKind(); rc != 0) return rc;
        return TestXamlTemplateAndStoryboardRoundTrip();
    }
    if (argc > 1 && std::string_view(argv[1]) == "--xaml-scoped-rename") return TestXamlScopedRename();
    if (argc > 1 && std::string_view(argv[1]) == "--xaml-focus") {
        if (int rc = TestXamlFocusNavigation(); rc != 0) return rc;
        return TestXamlFocusRuntime();
    }
    if (argc > 1 && std::string_view(argv[1]) == "--motion-topology") return TestMotionVectorTopology();
    if (int rc = TestMotionVectorTopology(); rc != 0) return rc;
    if (argc > 1 && std::string_view(argv[1]) == "--motion-pen") {
        const int result = TestMotionPenGeometryAndPersistence();
        if (result == 0) std::cout << "[PASS] Motion pen geometry, AMOB roundtrip and Undo/Redo.\n";
        return result;
    }
    if (int rc = TestMotionPenGeometryAndPersistence(); rc != 0) return rc;
    if (argc > 1 && std::string_view(argv[1]) == "--anim2d-atlas-batch") {
        const int result = TestAnim2dAtlasBatch();
        if (result == 0) std::cout << "[PASS] Anim2D atlas batch checks.\n";
        return result;
    }
    if (argc > 1 && std::string_view(argv[1]) == "--anim2d-node-tree") {
        const int result = TestAnim2dPartTreeDirAnchorsAndDynamicLayerMasks();
        if (result == 0) std::cout << "[PASS] Anim2D node tree checks.\n";
        return result;
    }
    if (argc > 1 && std::string_view(argv[1]) == "--xaml-resource-index") {
        if (int rc = TestXamlResourceMutations(); rc != 0) return rc;
        if (int rc = TestXamlResourceIndexWithParsedDocument(); rc != 0) return rc;
        std::cout << "[PASS] XAML resource index checks.\n";
        return 0;
    }
    if (argc > 1 && std::string_view(argv[1]) == "--motion-only") {
        if (int rc = TestAnim2dAtlasBatch(); rc != 0) return rc;
        if (int rc = TestMotionAuthoringControllerLivePatchUndoAndRiveImport(); rc != 0) return rc;
        if (int rc = TestM3DesignDataPresetsAssetDepsAndMotionUndo(); rc != 0) return rc;
        if (int rc = TestUnifiedMotionSpriteFramesAndClipGroups(); rc != 0) return rc;
        if (int rc = TestAnim2dAuthoringAutoGroupingAndUndo(); rc != 0) return rc;
        if (int rc = TestAnim2dBlendSpaceOverlayAndCompanionScript(); rc != 0) return rc;
        if (int rc = TestAnim2dPartTreeDirAnchorsAndDynamicLayerMasks(); rc != 0) return rc;
        if (int rc = TestAnim2dV4ProAuthoringCurvesRootMotionAndValidator(); rc != 0) return rc;
        std::cout << "[PASS] authoring_controllers_tests (--motion-only) passed all checks.\n";
        return 0;
    }
    if (int rc = TestXamlResourceMutations(); rc != 0) return rc;
    if (int rc = TestXamlResourceIndexWithParsedDocument(); rc != 0) return rc;
    if (int rc = TestXamlDomEditorOpsAndDesignerController(); rc != 0) return rc;
    if (int rc = TestXamlScopedRename(); rc != 0) return rc;
    if (int rc = TestXamlFocusNavigation(); rc != 0) return rc;
    if (int rc = TestXamlPreviewIndexedGradientStops(); rc != 0) return rc;
    if (int rc = TestXamlTemplateAndStoryboardRoundTrip(); rc != 0) return rc;
    if (int rc = TestXamlCanvasBoundsVisibilityAndLayoutConstraints(); rc != 0) return rc;
    if (int rc = TestXamlCanvasPropertySafety(); rc != 0) return rc;
    if (int rc = TestXamlBindingSafety(); rc != 0) return rc;
    if (int rc = TestLanguageGraphSequencerAndSlicer(); rc != 0) return rc;
    if (int rc = TestXamlVsmStoryboardRecordingAndAnimatedSourceKind(); rc != 0) return rc;
    if (int rc = TestXamlInspectorPropertyAuditAndFiltering(); rc != 0) return rc;
    if (int rc = TestMotionAuthoringControllerLivePatchUndoAndRiveImport(); rc != 0) return rc;
    if (int rc = TestM3DesignDataPresetsAssetDepsAndMotionUndo(); rc != 0) return rc;
    if (int rc = TestXamlDesigner5ProfessionalAuthoring(); rc != 0) return rc;
    if (int rc = TestHudWaveP0GridDragMarqueeAndDesignDataPreview(); rc != 0) return rc;
    if (int rc = TestUnifiedMotionSpriteFramesAndClipGroups(); rc != 0) return rc;
    if (int rc = TestAnim2dAuthoringAutoGroupingAndUndo(); rc != 0) return rc;
    if (int rc = TestAnim2dBlendSpaceOverlayAndCompanionScript(); rc != 0) return rc;
    if (int rc = TestAnim2dAtlasBatch(); rc != 0) return rc;
    if (int rc = TestAnim2dPartTreeDirAnchorsAndDynamicLayerMasks(); rc != 0) return rc;
    if (int rc = TestAnim2dV4ProAuthoringCurvesRootMotionAndValidator(); rc != 0) return rc;
    std::cout << "[PASS] authoring_controllers_tests passed all checks.\n";
    return 0;
}
