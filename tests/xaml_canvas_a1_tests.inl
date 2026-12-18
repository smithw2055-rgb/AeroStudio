int TestXamlCanvasA1() {
    using namespace aero_studio;
    const ScopedTempDir project("xaml_canvas_a1");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition", project.path,
        std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    const auto page = project.path / "ui/A1Canvas.xaml";
    CHECK_TRUE(detail::WriteFileUtf8(page, R"X(<Canvas Width="520" Height="310"
      xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
      xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
      <Grid x:Name="Card" Width="80" Height="48" Canvas.Left="24" Canvas.Top="37" Background="#FF203045">
        <TextBlock x:Name="Title" Text="Original"/>
        <TextBlock Text="{Binding ElementName=Title, Path=Text}"/>
      </Grid>
      <Button x:Name="Bound" Canvas.Left="{Binding Position}" Canvas.Top="180" Width="60" Height="30"/>
      <Grid x:Name="Cells" Width="156" Height="68" Canvas.Left="222" Canvas.Top="32">
        <Grid.ColumnDefinitions><ColumnDefinition Width="60"/><ColumnDefinition Width="96"/></Grid.ColumnDefinitions>
        <Button x:Name="CellItem" Width="36" Height="22" HorizontalAlignment="Left" VerticalAlignment="Top" Margin="4"/>
      </Grid>
    </Canvas>)X"));
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error));
    CHECK_TRUE(session.OpenProject(project.path, &error));
    CHECK_TRUE(session.ApplyLayoutPreset("ui"));
    EditorCommandPayload open{};
    open.assetPath = "ui/A1Canvas.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    const auto step = [&] { session.StepFrame(0.016f); };
    step(); step();
    auto& ctrl = session.XamlController();
    auto& host = session.AppHost();
    const auto root = host.RootScriptObject();
    const auto id = [&](const char* name) { return ctrl.Dom().FindElementByName(name); };
    const auto prop = [&](const char* name, const char* key) { return ctrl.Dom().GetAttributeValue(id(name), key); };
    const auto select = [&](const char* name) {
        EditorCommandPayload p{};
        const auto elem = id(name);
        p.SetExtraInt("elementId", elem);
        return elem >= 0 && (ctrl.SelectedElementId() == elem || session.ExecuteCommand("xaml_select_element", p));
    };
    const auto num = [&](const char* member) {
        aero::UnifiedValue v{};
        float f = -99999.0f;
        if (host.ReadScriptMember(root, member, v)) (void)v.tryGetFloat(f);
        return f;
    };
    const auto flag = [&](const char* member) {
        aero::UnifiedValue v{};
        return host.ReadScriptMember(root, member, v) && std::holds_alternative<bool>(v) && std::get<bool>(v);
    };
    aero::UnifiedValue cv{}, nv{};
    CHECK_TRUE(root.valid() && host.ReadScriptMember(root, "XamlAdornerCanvas", cv));
    const auto* canvas = std::get_if<aero::rs_rt::ObjectRef>(&cv);
    aero::NativeHandle nh{};
    CHECK_TRUE(canvas && host.ReadScriptMember(*canvas, "__nativeHandle", nv) && nv.tryGetNativeHandle(nh));
    const auto visual = host.World().ResolveHandle(nh);
    CHECK_TRUE(visual.IsValid());
    const auto rect = [&](aero::VisualLayoutRectQuery q) { return host.World().GetLayoutRectScalar(visual, q); };
    const auto sx = [&](float x) { return rect(aero::VisualLayoutRectQuery::ViewportX) +
        num("_xamlPanX") + x * num("_xamlArtboardZoom"); };
    const auto sy = [&](float y) { return rect(aero::VisualLayoutRectQuery::ViewportY) +
        num("_xamlPanY") + y * num("_xamlArtboardZoom"); };
    const auto key = [&](aero::KeyCode code, std::uint8_t mods = 0) {
        host.InjectKey(code, true, mods); step(); host.InjectKey(code, false, mods); step();
    };
    const auto drag = [&](float x, float y, float dx, float dy, std::uint8_t mods) {
        host.InjectPointerButton(x, y, aero::PointerButton::Left, true, mods);
        step();
        host.InjectPointerMove(x + dx, y + dy, mods);
        step();
        // Modifier intent is latched on press, not inferred from release.
        host.InjectPointerButton(x + dx, y + dy, aero::PointerButton::Left, false, aero::KeyMod_None);
        step(); step();
    };
    CHECK_TRUE(select("Card")); step();
    const auto source = ctrl.SourceText();
    const auto disk = detail::ReadFileUtf8(page);
    const auto undo = session.TransactionBus().UndoCount();
    const auto zoom = num("_xamlArtboardZoom");
    CHECK_TRUE(zoom > 0.0f);
    const auto cardX = sx(num("_xamlAdornerX") + 18.0f);
    const auto cardY = sy(num("_xamlAdornerY") + 13.0f);
    host.InjectClick(cardX, cardY, aero::PointerButton::Left, aero::KeyMod_Alt); step();
    CHECK_TRUE(ctrl.SourceText() == source && session.TransactionBus().UndoCount() == undo);
    drag(cardX, cardY, 40.0f * zoom, 0.0f, aero::KeyMod_Alt);
    CHECK_TRUE(id("Card_Copy") >= 0 && id("Title_Copy") >= 0);
    CHECK_TRUE(prop("Card", "Canvas.Left") == "24" && prop("Card_Copy", "Canvas.Top") == "37");
    CHECK_TRUE(prop("Card_Copy", "Canvas.Left") != "24");
    CHECK_TRUE(ctrl.SourceText().find("ElementName=Title_Copy") != std::string::npos);
    CHECK_TRUE(ctrl.SelectedElementId() == id("Card_Copy") && session.TransactionBus().UndoCount() == undo + 1u);
    const auto clone = ctrl.SourceText();
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == source);
    CHECK_TRUE(session.ExecuteCommand("redo") && ctrl.SourceText() == clone);
    CHECK_TRUE(detail::ReadFileUtf8(page) == disk);

    CHECK_TRUE(select("Bound")); step();
    EditorCommandPayload place{};
    place.SetExtraInt("elementId", id("Bound"));
    place.SetExtraInt("canvasDrag", 1);
    place.xamlResizeDx = 20.0f;
    CHECK_TRUE(!session.ExecuteCommand("xaml_duplicate_selected", place));
    CHECK_TRUE(id("Bound_Copy") < 0 && ctrl.SourceText() == clone);
    place.xamlResizeDx = 0.0f;
    place.xamlResizeDy = 11.0f;
    CHECK_TRUE(session.ExecuteCommand("xaml_duplicate_selected", place));
    CHECK_TRUE(prop("Bound_Copy", "Canvas.Left") == "{Binding Position}" && prop("Bound_Copy", "Canvas.Top") == "191");
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == clone);

    CHECK_TRUE(select("CellItem")); step();
    const auto gx = sx(num("_xamlAdornerX") + 14.0f);
    const auto gy = sy(num("_xamlAdornerY") + 7.0f);
    drag(gx, gy, 74.0f * num("_xamlArtboardZoom"), 0.0f, aero::KeyMod_Alt);
    CHECK_TRUE(id("CellItem_Copy") < 0 && prop("CellItem", "Grid.Column") == "1");
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == clone);

    const auto viewUndo = session.TransactionBus().UndoCount();
    key(aero::KeyCode::Z);
    float beforeZoom = num("_xamlArtboardZoom");
    host.InjectClick(gx, gy, aero::PointerButton::Left); step();
    CHECK_TRUE(num("_xamlArtboardZoom") > beforeZoom);
    host.InjectClick(gx, gy, aero::PointerButton::Left, aero::KeyMod_Alt); step();
    CHECK_TRUE(std::fabs(num("_xamlArtboardZoom") - beforeZoom) < 0.01f);
    key(aero::KeyCode::F);
    CHECK_TRUE(num("_xamlArtboardZoom") > beforeZoom);
    const bool spacing = flag("_xamlShowSpacingAdorners");
    key(aero::KeyCode::M, aero::KeyMod_Ctrl | aero::KeyMod_Shift);
    CHECK_TRUE(flag("_xamlShowSpacingAdorners") != spacing);
    CHECK_TRUE(host.InvokeScriptMethod(root, "ToggleXamlPreviewOrientation", {}, nullptr));
    CHECK_TRUE(flag("_xamlPreviewOrientationSwapped"));
    CHECK_TRUE(host.InvokeScriptMethod(root, "ToggleXamlPreviewOrientation", {}, nullptr));
    CHECK_TRUE(!flag("_xamlPreviewOrientationSwapped"));
    CHECK_TRUE(ctrl.SourceText() == clone && session.TransactionBus().UndoCount() == viewUndo);

    const auto draw = [&](const char* type, float x, float w, float h, bool rising) {
        EditorCommandPayload p{};
        p.textPayload = type;
        p.xamlClickX = x; p.xamlClickY = 110.0f;
        p.xamlResizeDx = w; p.xamlResizeDy = h;
        p.SetExtraInt("lineRising", rising ? 1 : 0);
        return session.ExecuteCommand("xaml_draw_insert", p);
    };
    CHECK_TRUE(draw("Rectangle", 60, 62, 40, false));
    CHECK_TRUE(draw("Ellipse", 137, 65, 55, false));
    CHECK_TRUE(draw("Line", 330, 70, 35, true));
    std::string body;
    for (const auto& elem : ctrl.Dom().Elements()) {
        if (elem.localName == "Rectangle" || elem.localName == "Ellipse" || elem.localName == "Line") {
            auto snippet = xaml_ops::ExtractElementNormalizedSnippet(ctrl.Dom(), elem.id);
            snippet.insert(1 + elem.rawName.size(), " x:Name=\"" + elem.localName + "Probe\"");
            body += snippet;
            if (elem.localName == "Line") {
                CHECK_TRUE(ctrl.Dom().GetAttributeValue(elem.id, "X2") == "69");
                CHECK_TRUE(ctrl.Dom().GetAttributeValue(elem.id, "Y1") == "34");
            }
        }
    }
    CHECK_TRUE(!body.empty());
    aero::AeroV3CompileInput input{};
    input.xamlPath = "Shapes.xaml";
    input.xamlContent = R"X(<UserControl x:Class="A1.Shapes" xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"><Canvas>)X" +
        body + "</Canvas></UserControl>";
    input.scriptSources.push_back({"Shapes.rs", R"RS(module A1;
import Aero.UI;
public partial class Shapes : UserControl {
    public Shapes() { this.InitializeComponent(); }
})RS"});
    input.stdlibRootDir = AEROGUI_STDLIB_DIR;
    input.allowDiskCache = false;
    const auto compiled = aero::AeroCompilerV3{}.Compile(input);
    for (const auto& d : compiled.diagnostics) std::cerr << d << '\n';
    CHECK_TRUE(compiled.succeeded && compiled.programImage && !compiled.programImageBytes.empty());
    CHECK_TRUE(compiled.rootClassName == "A1.Shapes");
    aero::AeroAppHostConfig rt{};
    rt.headless = true;
    rt.requestedBackend = aero::RequestedBackend::Software;
    rt.preferSoftwareRasterizer = true;
    rt.viewportWidth = 520; rt.viewportHeight = 310;
    aero::AeroAppHost runtime(rt);
    CHECK_TRUE(runtime.InitializeRuntime());
    // Live Preview mounts the compiler's linked image. Reloading ARBC here would also
    // append the already-running Studio's globally registered extension modules.
    if (!runtime.LoadProgramImage(compiled.programImage, compiled.rootClassName)) {
        std::cerr << "Shape fixture live load: " << runtime.LastError() << '\n';
        return 1;
    }
    runtime.StepFrame(0.016f, true);
    for (const auto& shape : {std::make_pair("RectangleProbe", aero::VectorShapeKind::Rectangle),
                             std::make_pair("EllipseProbe", aero::VectorShapeKind::Ellipse),
                             std::make_pair("LineProbe", aero::VectorShapeKind::Line)}) {
        const auto* node = runtime.World().GetNode(runtime.FindVisualByOwnerName(shape.first));
        CHECK_TRUE(node && node->kind == aero::VisualKind::Vector && node->Vector().shapeKind == shape.second);
    }
    std::cout << "[PASS] Canvas Alt gestures, view-only tools, and compiled shape types.\n";
    return 0;
}
