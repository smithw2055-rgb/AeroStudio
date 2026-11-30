#include "aero_studio/core/EditorTransactionBus.hpp"
#include "aero_studio/editors/SequencerEditorController.hpp"
#include "aero_studio/editors/SpriteSheetSlicer.hpp"
#include "aero_studio/editors/VisualGraphEditorController.hpp"
#include "aero_studio/editors/XamlDesignerController.hpp"
#include "aero_studio/lang/LanguageWorkbenchBridge.hpp"
#include "aero_studio/lang/XamlDomEditorOps.hpp"

#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#define CHECK_TRUE(cond)                                                                      \
    do {                                                                                      \
        if (!(cond)) {                                                                        \
            std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " -> " << #cond << "\n"; \
            return 1;                                                                         \
        }                                                                                     \
    } while (0)

namespace {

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
    const std::string impText = SpriteSheetSlicer::SerializeTextureImportToText(imp);
    TextureImportSettings parsedImp{};
    CHECK_TRUE(SpriteSheetSlicer::ParseTextureImportFromText(impText, parsedImp));
    CHECK_TRUE(parsedImp.slices.size() == 8u && parsedImp.texW == 128);
    return 0;
}

} // namespace

int main() {
    if (int rc = TestXamlDomEditorOpsAndDesignerController(); rc != 0) return rc;
    if (int rc = TestLanguageGraphSequencerAndSlicer(); rc != 0) return rc;
    std::cout << "[PASS] authoring_controllers_tests passed all checks.\n";
    return 0;
}
