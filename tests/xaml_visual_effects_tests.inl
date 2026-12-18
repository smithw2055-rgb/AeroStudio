#include "../src/editor/bindings/XamlVfxAuthoring.hpp"

int TestXamlVisualEffects() {
    using namespace aero_studio;
    // Binding/opaque objects remain byte-for-byte as authored. Comments inside
    // a supported object survive individual edits and prevent whole-slot clear.
    {
        EditorTransactionBus tx;
        XamlDesignerController probe(tx);
        const auto check = [&](std::string_view props, std::string_view children, const char* group, bool opaque) {
            const std::string text = "<Canvas xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><Border "
                + std::string(props) + ">" + std::string(children) + "</Border></Canvas>";
            if (!probe.LoadSource(text)) return false;
            probe.SelectElement(1);
            auto view = xaml_vfx::Inspect(probe, "EffectProbe.xaml");
            if (view.token.empty()) return false;
            auto working = probe.Dom();
            if (xaml_vfx::Edit(working, view, group, "Remove", "") ||
                xaml_vfx::Edit(working, view, group, "Add", "BlurEffect")) return false;
            const bool edited = xaml_vfx::Edit(working, view, group, "Radius", "4");
            if (opaque) return !edited && working.SourceText() == text;
            auto golden = text;
            const auto at = golden.find("Radius='8'");
            golden.replace(at, 10u, "Radius='4'");
            return edited && working.SourceText() == golden;
        };
        CHECK_TRUE(check("Effect='{Binding CurrentEffect}'", "", "Effect", true));
        CHECK_TRUE(check("", "<UIElement.Effect><BlurEffect Radius='{Binding Radius}'/></UIElement.Effect>", "Effect", true));
        CHECK_TRUE(check("", "<Border.Effect><BlurEffect x:Name='Custom' Radius='12'/></Border.Effect>", "Effect", true));
        CHECK_TRUE(check("", "<Border.Effect><!-- keep --><BlurEffect Radius='8'/></Border.Effect>", "Effect", false));
        CHECK_TRUE(check("", "<Border.Projection><PlaneProjection RotationY='25'/></Border.Projection>", "Projection3D", true));
    }
    const ScopedTempDir project("xaml_visual_effects");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition", project.path,
        std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    const auto file = project.path / "ui/Effects.xaml";
    CHECK_TRUE(detail::WriteFileUtf8(file, R"X(<Window x:Class="Vfx.Probe" Width="420" Height="240"
 xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
 <Canvas Background="DarkSlateGray">
  <!-- Authored trivia must survive every VFX operation. -->
  <Border x:Name='Tile' Width="120" Height="90" Canvas.Left="40" Canvas.Top="40" Background="Orange"/>
  <Border x:Name='Blur' Width="100" Height="80" Canvas.Left="180" Canvas.Top="70" Background="Teal"/>
 </Canvas>
</Window>)X"));
    CHECK_TRUE(detail::WriteFileUtf8(project.path / "ui/Effects.rs", R"RS(module Vfx;
import Aero.UI;
public partial class Probe : Window {
    public Probe() { this.InitializeComponent(); }
})RS"));
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(cfg);
    std::string error;
    if (!session.InitializeUI(&error) || !session.OpenProject(project.path, &error)) {
        std::cerr << error << '\n';
        return 1;
    }
    CHECK_TRUE(session.ApplyLayoutPreset("ui"));
    EditorCommandPayload open{};
    open.assetPath = "ui/Effects.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    session.StepFrame(0.016f);
    auto& ctrl = session.XamlController();
    auto& shell = session.AppHost();
    const auto select = [&](const char* name) {
        const int id = ctrl.Dom().FindElementByName(name);
        if (id < 0) return false;
        if (id == ctrl.SelectedElementId()) return true;
        EditorCommandPayload sel{};
        sel.entityId = static_cast<std::uint64_t>(id);
        return session.ExecuteCommand("xaml_select_element", sel);
    };
    const auto token = [&]() -> std::string {
        aero::UnifiedValue v{};
        if (!shell.ReadScriptMember(shell.RootScriptObject(), "_xamlVfxToken", v)) return {};
        if (const auto* sv = std::get_if<aero::StringValue>(&v)) return sv->str();
        if (const auto* sp = std::get_if<std::string>(&v)) return *sp;
        if (const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&v); ref && ref->valid())
            if (const auto str = shell.Domains().stringViewAcrossDomains(*ref)) return std::string(*str);
        return {};
    };
    const auto edit = [&](const char* group, const char* key, const char* val, std::string expected = {}) {
        EditorCommandPayload req;
        req.SetExtraString("vfxToken", expected.empty() ? token() : expected);
        req.SetExtraString("vfxGroup", group);
        req.propPath = key;
        req.textPayload = val;
        return session.ExecuteCommand("xaml_edit_visual_effect", req);
    };

    CHECK_TRUE(select("Tile") && !token().empty());
    const auto source = ctrl.SourceText();
    const auto before = session.TransactionBus().UndoCount();
    const auto stale = token();
    CHECK_TRUE(!edit("Clip", "Add", "PathGeometry"));
    CHECK_TRUE(!edit("Effect", "Add", "ShaderEffect"));
    CHECK_TRUE(ctrl.SourceText() == source && session.TransactionBus().UndoCount() == before);

    CHECK_TRUE(edit("Effect", "Add", "DropShadowEffect"));
    const auto shadow = ctrl.SourceText();
    CHECK_TRUE(session.TransactionBus().UndoCount() == before + 1u);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == source);
    CHECK_TRUE(session.ExecuteCommand("redo") && ctrl.SourceText() == shadow);
    CHECK_TRUE(select("Tile") && !edit("Effect", "Radius", "4", stale));
    CHECK_TRUE(!edit("Effect", "BlurRadius", "{Binding BlurRadius}"));
    CHECK_TRUE(!edit("Effect", "Opacity", "nan"));
    CHECK_TRUE(edit("Effect", "BlurRadius", "12"));
    CHECK_TRUE(ctrl.SourceText().find("BlurRadius=\"12\"") != std::string::npos);
    CHECK_TRUE(edit("OpacityMask", "Add", "LinearGradientBrush"));
    CHECK_TRUE(!edit("OpacityMask", "StartOffset", "1"));
    CHECK_TRUE(edit("OpacityMask", "EndColor", "#22FFFFFF"));
    CHECK_TRUE(edit("Projection3D", "Add", "PlaneProjection"));
    CHECK_TRUE(!edit("Projection3D", "CenterOfRotationY", "0.2"));
    CHECK_TRUE(edit("Projection3D", "RotationY", "35"));
    CHECK_TRUE(edit("Projection3D", "GlobalOffsetX", "8"));
    CHECK_TRUE(edit("Projection3D", "GlobalOffsetZ", "12"));
    CHECK_TRUE(edit("Projection3D", "LocalOffsetX", "4"));
    CHECK_TRUE(ctrl.SourceText().find("GlobalOffsetX=\"8\"") != std::string::npos &&
               ctrl.SourceText().find("LocalOffsetX=\"4\"") != std::string::npos);
    const auto beforeClip = ctrl.SourceText();
    CHECK_TRUE(edit("Clip", "Add", "RectangleGeometry"));
    CHECK_TRUE(ctrl.SourceText().find("<UIElement.Clip>") != std::string::npos &&
               ctrl.SourceText().find("<RectangleGeometry") != std::string::npos);
    CHECK_TRUE(!edit("Clip", "Add", "EllipseGeometry"));
    CHECK_TRUE(edit("Clip", "RadiusX", "12"));
    CHECK_TRUE(ctrl.SourceText().find("RadiusX=\"12\"") != std::string::npos);
    CHECK_TRUE(edit("Clip", "Remove", ""));
    CHECK_TRUE(ctrl.SourceText().find("<UIElement.Clip>") == std::string::npos);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText().find("RadiusX=\"12\"") != std::string::npos);
    CHECK_TRUE(session.ExecuteCommand("undo") && session.ExecuteCommand("undo") && ctrl.SourceText() == beforeClip);
    CHECK_TRUE(select("Blur") && edit("Effect", "Add", "BlurEffect"));
    CHECK_TRUE(edit("Effect", "Radius", "6"));
    const auto authored = ctrl.SourceText();
    CHECK_TRUE(authored.find("x:Name='Tile'") != std::string::npos &&
        authored.find("Authored trivia") != std::string::npos);
    CHECK_TRUE(edit("Effect", "Remove", ""));
    CHECK_TRUE(ctrl.SourceText().find("<BlurEffect") == std::string::npos);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == authored);

    EditorCommandPayload save{};
    save.xamlPayload = authored;
    CHECK_TRUE(session.ExecuteCommand("save_xaml", save) && detail::ReadFileUtf8(file) == authored);
    EditorCommandPayload mode{};
    mode.SetExtraString("enabled", "1");
    const auto beforePreviewToken = token();
    const bool started = session.ExecuteCommand("xaml_set_preview_mode", mode);
    session.StepFrame(0.016f);
    auto& runner = session.UiPreviewRunner();
    auto* host = runner.SandboxUiHost();
    if (!started || !host)
        for (const auto& log : session.ConsoleEntries()) std::cerr << log.source << ": " << log.message << '\n';
    CHECK_TRUE(started && host && runner.MountedXamlText() == authored);
    CHECK_TRUE(!edit("Effect", "Radius", "9", beforePreviewToken));
    const auto* tile = host->World().GetNode(host->FindVisualByOwnerName("Tile"));
    const auto* blur = host->World().GetNode(host->FindVisualByOwnerName("Blur"));
    CHECK_TRUE(tile && blur);
    CHECK_TRUE(tile->Effect().kind == aero::UIEffectKind::DropShadow && std::fabs(tile->Effect().radius - 12) < 0.01f);
    CHECK_TRUE(blur->Effect().kind == aero::UIEffectKind::Blur && std::fabs(blur->Effect().radius - 6) < 0.01f);
    CHECK_TRUE(tile->OpacityMask().enabled && tile->OpacityMask().gradId >= 0);
    CHECK_TRUE(tile->Transform3D().enabled && std::fabs(tile->Transform3D().ry - 35) < 0.01f &&
        std::fabs(tile->Transform3D().tz - 12) < 0.01f && tile->layout.hasPerspective3D);
    CHECK_TRUE(ctrl.SourceText() == authored && detail::ReadFileUtf8(file) == authored);
    mode.SetExtraString("enabled", "0");
    CHECK_TRUE(session.ExecuteCommand("xaml_set_preview_mode", mode));
    std::cout << "[PASS] Visual effects, opacity gradient, 3D projection and guarded XAML round trip.\n";
    return 0;
}
