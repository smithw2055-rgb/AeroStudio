#include "../src/editor/bindings/XamlTransform3DAnimation.hpp"

int TestXamlTransform3DAnimation() {
    using namespace aero_studio;

    {
        EditorTransactionBus history;
        XamlDesignerController designer(history);
        const auto namescopeFixture = R"X(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
 xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" xmlns:r="clr-namespace:AeroGUIExtensions">
 <Grid.Resources>
  <Storyboard x:Key="Normal_Transition"><DoubleAnimation Storyboard.TargetName="Card" Storyboard.TargetProperty="Opacity" To="0.5" Duration="1"/></Storyboard>
  <ControlTemplate x:Key="CardTemplate" TargetType="ContentControl">
   <ControlTemplate.Resources><Storyboard x:Key="Normal_Transition"><DoubleAnimation Storyboard.TargetName="Card" Storyboard.TargetProperty="Width" To="180" Duration="1"/></Storyboard></ControlTemplate.Resources>
   <Border x:Name="Card"><Border.Transform3D><r:CompositeTransform3D CenterZ="4"/></Border.Transform3D></Border>
  </ControlTemplate>
 </Grid.Resources>
 <Border x:Name="Card"/>
</Grid>)X";
        CHECK_TRUE(designer.LoadSource(namescopeFixture));
        const auto& originalDom = designer.Dom();
        std::int32_t part = -1, scope = -1;
        for (const auto& n : originalDom.Elements()) {
            const auto ns = xaml_ops::NameScopeOf(originalDom, n.id);
            if (xaml_3d_animation::Name(originalDom, n) == "Card" && ns != originalDom.RootElementId()) {
                part = n.id;
                scope = ns;
            }
        }
        CHECK_TRUE(part >= 0 && scope >= 0);
        designer.SelectElement(part);
        CHECK_TRUE(xaml_3d_animation::Inspect(designer, "Scoped.xaml").token.empty());
        CHECK_TRUE(designer.EnterIsolationScope(scope));
        designer.SelectElement(part);
        const auto ctx = xaml_3d_animation::Inspect(designer, "Scoped.xaml");
        CHECK_TRUE(ctx.scope == scope && !ctx.token.empty());
        auto working = originalDom;
        std::string err;
        CHECK_TRUE(xaml_3d_animation::Edit(working, ctx, "Normal_Transition", "CenterZ", "19", "0.250", "", err));
        for (const auto& board : XamlVsmAndStoryboardCodec::ParseStoryboardsFromDom(working)) {
            CHECK_TRUE(board.tracks.size() == (board.scopeElementId == scope ? 2u : 1u));
            if (board.scopeElementId == scope)
                CHECK_TRUE(board.tracks.back().targetProperty.find("CompositeTransform3D.CenterZ") != std::string::npos);
            else CHECK_TRUE(board.tracks.front().targetProperty == "Opacity");
        }
    }
    const ScopedTempDir project("xaml_3d_keyframes");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition", project.path,
        std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    const auto file = project.path / "ui/Timeline3D.xaml";
    const std::string opacity = R"X(<DoubleAnimationUsingKeyFrames Storyboard.TargetName="Panel3D" Storyboard.TargetProperty="Opacity"><!-- untouched --><LinearDoubleKeyFrame KeyTime="0" Value="1"/><LinearDoubleKeyFrame KeyTime="1" Value="0.8"/></DoubleAnimationUsingKeyFrames>)X";
    const std::string original = R"X(<Window x:Class="Timeline3D.Main" Width="800" Height="450"
 xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
 xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" xmlns:r="clr-namespace:AeroGUIExtensions">
 <Window.Resources>
 <Storyboard x:Key="Normal_Transition">
 )X" + opacity + R"X(
 <DoubleAnimationUsingKeyFrames BeginTime="0:0:0.5" Storyboard.TargetName="Panel3D" Storyboard.TargetProperty="(r:Element.Transform3D).(r:CompositeTransform3D.RotationY)">
   <LinearDoubleKeyFrame KeyTime="0" Value="14"/><SplineDoubleKeyFrame KeyTime="0:0:0.5" Value="26" KeySpline="0.25,0,0.75,1"/>
 </DoubleAnimationUsingKeyFrames>
 </Storyboard>
 </Window.Resources>
 <Border x:Name="Panel3D" Background="Orange" Width="200" Height="150">
   <Border.Transform3D><r:CompositeTransform3D RotationY="7" CenterX="17" TranslateZ="5"/></Border.Transform3D>
 </Border>
 </Window>)X";
    CHECK_TRUE(detail::WriteFileUtf8(file, original));
    CHECK_TRUE(detail::WriteFileUtf8(project.path / "ui/Timeline3D.rs", R"RS(module Timeline3D;
import Aero.UI;
public partial class Main : Window {
    public Main() { this.InitializeComponent(); }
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
    open.assetPath = "ui/Timeline3D.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    session.StepFrame(0.016f);
    auto& host = session.AppHost();
    auto& ctrl = session.XamlController();
    const auto root = host.RootScriptObject();
    EditorCommandPayload sel{};
    const auto id = ctrl.Dom().FindElementByName("Panel3D");
    CHECK_TRUE(id >= 0);
    sel.entityId = static_cast<std::uint64_t>(id);
    CHECK_TRUE(session.ExecuteCommand("xaml_select_element", sel));
    auto token = [&] {
        aero::UnifiedValue value{};
        std::string text;
        if (host.ReadScriptMember(root, "_xaml3DKeyToken", value))
            (void)detail::ReadUnifiedValueString(host, value, text);
        return text;
    };
    auto edit = [&](std::string_view field, std::string_view value, std::string_view time, std::string_view from = {}) {
        const auto t = token();
        if (t.empty()) return false;
        const auto ok = host.InvokeScriptMethod(root, "SendXaml3DKeyEdit",
            {aero::StringValue{t}, aero::StringValue{field}, aero::StringValue{std::string_view{"Normal_Transition"}},
             aero::StringValue{time}, aero::StringValue{value}, aero::StringValue{from}});
        session.StepFrame(0.0f);
        return ok;
    };
    const auto pose = [&]() {
        const auto visual = host.FindVisualByOwnerName("Panel3D");
        const auto* node = host.World().GetNode(visual);
        return node ? node->Transform3D() : aero::VisualTransform3D{};
    };
    const auto scrub = [&](float t) {
        const bool ok = host.InvokeScriptMethod(root, "ApplyXamlStoryboardPreviewAtTime", {aero::FloatValue{t}});
        session.StepFrame(0.0f);
        return ok;
    };
    const auto nearValue = [](float x, float y) { return std::fabs(x - y) < 0.02f; };
    CHECK_TRUE(!token().empty());
    const auto base = ctrl.SourceText();
    const auto history = session.TransactionBus().UndoCount();
    // Exercise the real popup lifecycle, not just the command. Before the
    // fix, clicking a MenuItem closed the value editor in the same event.
    using Q = aero::VisualLayoutRectQuery;
    const auto nativeClick = [&](aero::VisualNodeId v) {
        if (!v.IsValid()) return false;
        const auto x = host.World().GetLayoutRectScalar(v, Q::ViewportX);
        const auto y = host.World().GetLayoutRectScalar(v, Q::ViewportY);
        const auto w = host.World().GetLayoutRectScalar(v, Q::ViewportWidth);
        const auto h = host.World().GetLayoutRectScalar(v, Q::ViewportHeight);
        if (w < 1.0f || h < 1.0f) return false;
        const auto dpi = host.WindowHost().DpiScale();
        host.InjectClick((x + w * 0.5f) * dpi, (y + h * 0.5f) * dpi, aero::PointerButton::Left);
        for (int i = 0; i < 3; ++i) session.StepFrame(0.016f);
        return true;
    };
    const auto isOpen = [&](const char* member) {
        aero::UnifiedValue popup{}, state{};
        bool openNow = false;
        if (!host.ReadScriptMember(root, member, popup)) return false;
        const auto* obj = std::get_if<aero::ObjectRef>(&popup);
        return obj && obj->valid() && host.InvokeScriptMethod(*obj, "get_IsOpen", {}, &state) &&
            state.tryGetBool(openNow) && openNow;
    };
    CHECK_TRUE(host.InvokeScriptMethod(root, "SetXamlWorkspaceMode",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"Animate"}}}}));
    for (int i = 0; i < 3; ++i) session.StepFrame(0.016f);
    const auto keyButton = detail::ResolveScriptElementVisualNode(host, root, "_btnXaml3DKey");
    CHECK_TRUE(nativeClick(keyButton) && isOpen("_xaml3DKeyMenu"));
    CHECK_TRUE(nativeClick(host.FindVisualByOwnerName("Xaml3DKeyChoice5")));
    CHECK_TRUE(!isOpen("_xaml3DKeyMenu") && isOpen("_xaml3DKeyPopup"));
    CHECK_TRUE(host.InvokeScriptMethod(root, "CloseXaml3DKeyPopup", {}));
    CHECK_TRUE(ctrl.SourceText() == base && session.TransactionBus().UndoCount() == history);

    CHECK_TRUE(edit("CenterX", "NaN", "0.750") && ctrl.SourceText() == base);
    CHECK_TRUE(edit("CenterX", "44", "-1") && ctrl.SourceText() == base);
    CHECK_TRUE(edit("CenterX", "47", "0.750"));
    CHECK_TRUE(session.TransactionBus().UndoCount() == history + 1u);
    const auto withPivot = ctrl.SourceText();
    CHECK_TRUE(withPivot.find(opacity) != std::string::npos);
    CHECK_TRUE(withPivot.find("(r:Element.Transform3D).(r:CompositeTransform3D.CenterX)") != std::string::npos);
    CHECK_TRUE(withPivot.find("RotationY=\"7\" CenterX=\"17\" TranslateZ=\"5\"") != std::string::npos);
    CHECK_TRUE(scrub(0.75f) && nearValue(pose().cx, 47.f) && scrub(0.375f) && nearValue(pose().cx, 32.f));
    CHECK_TRUE(scrub(0.0f) && nearValue(pose().cx, 17.f) && nearValue(pose().ry, 7.f));
    CHECK_TRUE(scrub(0.5f) && nearValue(pose().ry, 14.f));
    CHECK_TRUE(scrub(0.0f) && nearValue(pose().ry, 7.f) && nearValue(pose().tz, 5.f));
    CHECK_TRUE(edit("TranslateZ", "33", "0.500") && scrub(0.5f) && nearValue(pose().tz, 33.f));
    CHECK_TRUE(edit("RotationY", "30", "1.100", "1.000"));
    const auto modified = ctrl.SourceText();
    CHECK_TRUE(modified.find(opacity) != std::string::npos);
    CHECK_TRUE(modified.find(R"X(Value="30" KeySpline="0.25,0,0.75,1")X") != std::string::npos);
    CHECK_TRUE(scrub(1.1f) && nearValue(pose().ry, 30.f) && scrub(0.1f) && nearValue(pose().ry, 7.f));
    CHECK_TRUE(edit("RotationY", "31", "0.450", "1.100") && ctrl.SourceText() == modified);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() != modified);
    CHECK_TRUE(session.ExecuteCommand("redo") && ctrl.SourceText() == modified);

    EditorCommandPayload save{};
    save.xamlPayload = modified;
    CHECK_TRUE(session.ExecuteCommand("save_xaml", save) && detail::ReadFileUtf8(file) == modified);
    const bool started = session.ExecuteCommand("play");
    auto* sandbox = session.UiPreviewRunner().SandboxUiHost();
    if (!started || !sandbox)
        for (const auto& log : session.ConsoleEntries()) std::cerr << log.source << ": " << log.message << '\n';
    CHECK_TRUE(started && sandbox && session.UiPreviewRunner().MountedXamlText() == modified);
    const auto* panel = sandbox->World().GetNode(sandbox->FindVisualByOwnerName("Panel3D"));
    CHECK_TRUE(panel && nearValue(panel->Transform3D().cx, 17.f));
    return 0;
}
