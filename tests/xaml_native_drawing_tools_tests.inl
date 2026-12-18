int TestXamlNativeDrawingTools() {
    using namespace aero_studio;
    using Q = aero::VisualLayoutRectQuery;
    const ScopedTempDir workspace("xaml_native_drawing");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition", workspace.path,
        std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    const auto file = workspace.path / "ui/NativeDrawing.xaml";
    CHECK_TRUE(detail::WriteFileUtf8(file, R"X(<Canvas xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="480" Height="340">
  <!-- Drawings do not rewrite existing source. -->
  <Border x:Name="Ramp" Canvas.Left="30" Canvas.Top="20" Width="192" Height="96">
    <Border.Background><LinearGradientBrush Opacity="0.75" StartPoint="0,0.5" EndPoint="1,0.5">
      <GradientStop Offset='0.000' Color="#403366CC"/>
      <GradientStop Offset="1" Color="#C099AA22"/>
    </LinearGradientBrush></Border.Background>
  </Border>
  <Border x:Name="Shared" Canvas.Left="248" Canvas.Top="20" Width="120" Height="96" Background="{DynamicResource BrushKey}"/>
  <Path x:Name="OriginalPath" Canvas.Left="248" Canvas.Top="145" Width="120" Height="70" Data='M 3.5,6 C 11,35 26,45 65,25' Stroke="#FFAA5533"/>
</Canvas>)X"));
    const auto nestedCanvasFile = workspace.path / "ui/NestedCanvasPen.xaml";
    CHECK_TRUE(detail::WriteFileUtf8(nestedCanvasFile, R"X(<Window xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="480" Height="320">
  <Grid x:Name="HostGrid">
    <Canvas x:Name="InnerCanvas" Width="360" Height="220" HorizontalAlignment="Left" VerticalAlignment="Top" Margin="20,20,0,0"/>
  </Grid>
</Window>)X"));
    const auto gridOnlyFile = workspace.path / "ui/GridOnlyPen.xaml";
    CHECK_TRUE(detail::WriteFileUtf8(gridOnlyFile, R"X(<Window xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="480" Height="320">
  <Grid x:Name="OnlyGrid">
    <Border x:Name="SolidCard" HorizontalAlignment="Left" VerticalAlignment="Top" Margin="20,180,0,0" Width="160" Height="70" Background="#FF2563EB"/>
  </Grid>
</Window>)X"));
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(cfg);
    std::string error;
    const bool ready = session.InitializeUI(&error);
    if (!ready) std::cerr << error << '\n';
    CHECK_TRUE(ready && session.OpenProject(workspace.path, &error) && session.ApplyLayoutPreset("ui"));
    EditorCommandPayload p{};
    p.assetPath = "ui/NativeDrawing.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", p));
    auto& host = session.AppHost();
    auto& designer = session.XamlController();
    const auto shell = host.RootScriptObject();
    const auto step = [&] { for (int i = 0; i < 3; ++i) session.StepFrame(0.016f); };
    step();
    const auto before = designer.SourceText();
    const auto disk = detail::ReadFileUtf8(file);
    const auto undo = session.TransactionBus().UndoCount();
    const auto readText = [&](const char* field) {
        aero::UnifiedValue v{};
        if (host.ReadScriptMember(shell, field, v)) {
            if (const auto* s = std::get_if<aero::StringValue>(&v)) return s->str();
            if (const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&v);
                ref && ref->valid() && ref->kind == aero::rs_rt::ObjectKind::String) {
                if (const auto sv = host.Domains().stringViewAcrossDomains(*ref)) {
                    return std::string(sv->data(), sv->size());
                }
            }
        }
        return std::string{};
    };
    const auto num = [&](const char* field) {
        aero::UnifiedValue v{};
        float answer = 0;
        if (host.ReadScriptMember(shell, field, v)) (void)v.tryGetFloat(answer);
        return answer;
    };
    const auto select = [&](const char* name) {
        const auto id = designer.Dom().FindElementByName(name);
        if (id < 0) return false;
        if (id == designer.SelectedElementId()) return true;
        EditorCommandPayload s{};
        s.SetExtraInt("elementId", id);
        return session.ExecuteCommand("xaml_select_element", s);
    };
    const auto tool = [&](const char* key) {
        return host.InvokeScriptMethod(shell, "SelectXamlModalTool", {
            aero::UnifiedValue{aero::StringValue{std::string_view{key}}}});
    };
    CHECK_TRUE(host.InvokeScriptMethod(shell, "SetXamlArtboardZoom", {aero::UnifiedValue{aero::FloatValue{1.0f}}}));
    step();
    aero::UnifiedValue cv{}, nv{};
    CHECK_TRUE(host.ReadScriptMember(shell, "XamlAdornerCanvas", cv));
    const auto* surface = std::get_if<aero::ObjectRef>(&cv);
    aero::NativeHandle h{};
    CHECK_TRUE(surface && host.ReadScriptMember(*surface, "__nativeHandle", nv) && nv.tryGetNativeHandle(h));
    const auto canvas = host.World().ResolveHandle(h);
    CHECK_TRUE(canvas.IsValid());
    const auto sx = [&](float x) { return host.World().GetLayoutRectScalar(canvas, Q::ViewportX) + num("_xamlPanX") + x * num("_xamlArtboardZoom"); };
    const auto sy = [&](float y) { return host.World().GetLayoutRectScalar(canvas, Q::ViewportY) + num("_xamlPanY") + y * num("_xamlArtboardZoom"); };
    const auto click = [&](float x, float y) {
        host.InjectClick(sx(x), sy(y), aero::PointerButton::Left);
        step();
    };
    const auto key = [&](aero::KeyCode code) {
        host.InjectKey(code, true); step(); host.InjectKey(code, false); step();
    };
    const auto gradientNode = [&]() -> const aero::VisualNode* {
        const auto* bounds = designer.FindElementBounds(designer.Dom().FindElementByName("Ramp"));
        return bounds ? host.World().GetNode(bounds->visualNodeId) : nullptr;
    };
    const auto gradientStops = [&]() -> std::size_t {
        const auto* node = gradientNode();
        const auto resource = host.ResourceStore();
        const auto* desc = node && node->box.bgGradId > 0 && resource
            ? resource->GradientBrushes().Find(static_cast<std::uint32_t>(node->box.bgGradId)) : nullptr;
        return desc ? desc->stops.size() : 0;
    };
    CHECK_TRUE(select("Ramp") && tool("gradient"));
    step();
    CHECK_TRUE(!readText("_xamlGradEditToken").empty() && gradientStops() == 2u);
    CHECK_TRUE(gradientNode() && std::abs(gradientNode()->box.bgOpacity - 0.75f) < 0.00001f);
    const float x0 = num("_xamlGradEditX0");
    const float y0 = num("_xamlGradEditY0");
    const float dx = num("_xamlGradEditX1") - x0;
    CHECK_TRUE(dx > 180.0f && std::fabs(num("_xamlGradEditY1") - y0) < 0.01f);
    click(x0, y0);
    CHECK_TRUE(designer.SourceText() == before && session.TransactionBus().UndoCount() == undo);
    click(x0 + dx * 0.5f, y0);
    const auto added = designer.SourceText();
    constexpr std::string_view middle = "<GradientStop Offset=\"0.5\" Color=\"#80668877\"/>";
    const auto inserted = added.find(middle);
    CHECK_TRUE(inserted != std::string::npos);
    auto withoutMiddle = added;
    withoutMiddle.erase(inserted, middle.size());
    CHECK_TRUE(withoutMiddle == before);
    CHECK_TRUE(added.find("Offset='0.000' Color=\"#403366CC\"") != std::string::npos);
    CHECK_TRUE(added.find("Opacity=\"0.75\" StartPoint=\"0,0.5\" EndPoint=\"1,0.5\"") != std::string::npos);
    CHECK_TRUE(gradientStops() == 3u && session.TransactionBus().UndoCount() == undo + 1u);
    host.InjectPointerButton(sx(x0 + dx * 0.5f), sy(y0), aero::PointerButton::Left, true); step();
    host.InjectPointerMove(sx(x0 + dx * 0.75f), sy(y0)); step();
    host.InjectPointerButton(sx(x0 + dx * 0.75f), sy(y0), aero::PointerButton::Left, false); step();
    const auto moved = designer.SourceText();
    // Native floating-point pointer coordinates can round at the last authored digit.
    constexpr std::string_view offsetToken = "<GradientStop Offset=\"";
    const auto offsetAt = inserted + offsetToken.size();
    CHECK_TRUE(moved.compare(inserted, offsetToken.size(), offsetToken) == 0);
    const auto offsetEnd = moved.find('"', offsetAt);
    CHECK_TRUE(offsetEnd != std::string::npos);
    const auto rawOffset = moved.substr(offsetAt, offsetEnd - offsetAt);
    CHECK_TRUE(std::abs(std::stod(rawOffset) - 0.75) < 0.00001);
    auto expectedMoved = added;
    expectedMoved.replace(offsetAt, 3u, rawOffset);
    CHECK_TRUE(moved == expectedMoved);
    CHECK_TRUE(session.TransactionBus().UndoCount() == undo + 2u && gradientStops() == 3u);
    click(x0 + dx * 0.75f, y0);
    key(aero::KeyCode::Delete);
    CHECK_TRUE(designer.SourceText() == before && gradientStops() == 2u && session.TransactionBus().UndoCount() == undo + 3u);
    CHECK_TRUE(session.ExecuteCommand("undo") && designer.SourceText() == moved);
    CHECK_TRUE(session.ExecuteCommand("undo") && designer.SourceText() == added);
    CHECK_TRUE(session.ExecuteCommand("undo") && designer.SourceText() == before);
    CHECK_TRUE(select("Shared"));
    step();
    CHECK_TRUE(readText("_xamlGradEditToken").empty());
    EditorCommandPayload rejected{};
    rejected.extras["drawingToken"] = "stale";
    rejected.extras["action"] = "add";
    CHECK_TRUE(!session.ExecuteCommand("xaml_edit_gradient_stop", rejected) && designer.SourceText() == before);

    CHECK_TRUE(tool("pen_draw"));
    step();
    CHECK_TRUE(!readText("_xamlPenTargetToken").empty());
    click(80.0f, 155.0f);
    click(130.0f, 193.0f);
    key(aero::KeyCode::Escape);
    CHECK_TRUE(designer.SourceText() == before && session.TransactionBus().UndoCount() == undo);
    click(80.0f, 155.0f);
    click(130.0f, 155.0f);
    key(aero::KeyCode::Enter); // Degenerate SVG axis has no verified Path mapping.
    CHECK_TRUE(designer.SourceText() == before && session.TransactionBus().UndoCount() == undo);
    click(80.0f, 155.0f);
    {
        const float px = sx(130.0f), py = sy(193.0f);
        const auto hit = host.InputRouter().HitTest(aero::Point{px, py});
        std::cerr << "[DIAG Pen] c1 target=(" << px << "," << py << ") canvas=" << canvas.index
                  << " hit=" << hit.index << " canvasRect=("
                  << host.World().GetLayoutRectScalar(canvas, Q::ViewportX) << ","
                  << host.World().GetLayoutRectScalar(canvas, Q::ViewportY) << ","
                  << host.World().GetLayoutRectScalar(canvas, Q::ViewportWidth) << ","
                  << host.World().GetLayoutRectScalar(canvas, Q::ViewportHeight) << ")\n";
        for (auto cur = hit; cur.IsValid(); ) {
            const auto* n = host.World().GetNode(cur);
            if (!n) break;
            std::cerr << "  anc id=" << cur.index << " kind=" << static_cast<int>(n->kind)
                      << " rect=(" << host.World().GetLayoutRectScalar(cur, Q::ViewportX) << ","
                      << host.World().GetLayoutRectScalar(cur, Q::ViewportY) << ","
                      << host.World().GetLayoutRectScalar(cur, Q::ViewportWidth) << ","
                      << host.World().GetLayoutRectScalar(cur, Q::ViewportHeight) << ")"
                      << (n->HasTextData() ? (" txt=" + n->Text().text) : std::string{}) << "\n";
            cur = n->parent;
        }
    }
    click(130.0f, 193.0f);
    std::cerr << "[DIAG Pen] c2 hover=(" << num("_xamlPenHoverX") << "," << num("_xamlPenHoverY") << ")\n";
    click(181.0f, 161.0f);
    key(aero::KeyCode::Enter);
    const auto open = designer.SourceText();
    if (open.find("Data=\"M 2,2 L 52,40 L 103,8\"") == std::string::npos) {
        std::cerr << "[DIAG Pen] open=" << open << "\n";
    }
    CHECK_TRUE(open.find("Data=\"M 2,2 L 52,40 L 103,8\"") != std::string::npos);
    CHECK_TRUE(open.find("Data='M 3.5,6 C 11,35 26,45 65,25'") != std::string::npos);
    CHECK_TRUE(session.TransactionBus().UndoCount() == undo + 1u);
    const auto* nativeBounds = designer.FindElementBounds(designer.SelectedElementId());
    const auto* native = nativeBounds ? host.World().GetNode(nativeBounds->visualNodeId) : nullptr;
    CHECK_TRUE(native && native->kind == aero::VisualKind::Vector &&
        native->Vector().shapeKind == aero::VectorShapeKind::SvgPath && native->Vector().pathOrParams == "M 2,2 L 52,40 L 103,8");
    CHECK_TRUE(session.ExecuteCommand("undo") && designer.SourceText() == before);
    CHECK_TRUE(session.ExecuteCommand("redo") && designer.SourceText() == open);

    click(95.0f, 228.0f);
    click(144.0f, 255.0f);
    click(192.0f, 233.0f);
    click(95.0f, 228.0f);
    CHECK_TRUE(designer.SourceText().find("Data=\"M 2,2 L 51,29 L 99,7 Z\"") != std::string::npos);
    CHECK_TRUE(session.TransactionBus().UndoCount() == undo + 2u);
    CHECK_TRUE(session.ExecuteCommand("undo") && designer.SourceText() == open);
    CHECK_TRUE(session.ExecuteCommand("undo") && designer.SourceText() == before);
    // Zooming the artboard while in Pen mode must refresh the drawing token AND preserve an in-progress draft.
    const auto preZoomPenToken = readText("_xamlPenTargetToken");
    CHECK_TRUE(!preZoomPenToken.empty());
    // Draw a cubic Bézier curve (drag out tangent handle on 2nd anchor), zoom mid-draft, undo extra point with Backspace, then commit!
    click(60.0f, 200.0f);
    host.InjectPointerButton(sx(140.0f), sy(260.0f), aero::PointerButton::Left, true); step();
    host.InjectPointerMove(sx(180.0f), sy(260.0f)); step();
    host.InjectPointerButton(sx(180.0f), sy(260.0f), aero::PointerButton::Left, false); step();
    CHECK_TRUE(host.InvokeScriptMethod(shell, "SetXamlArtboardZoom", {aero::UnifiedValue{aero::FloatValue{1.5f}}}));
    step();
    const auto postZoomPenToken = readText("_xamlPenTargetToken");
    CHECK_TRUE(!postZoomPenToken.empty() && postZoomPenToken != preZoomPenToken);
    // Add a 3rd point then remove it with Backspace to verify draft survived zoom and Backspace undoes one anchor.
    click(220.0f, 210.0f);
    key(aero::KeyCode::Backspace);
    key(aero::KeyCode::Enter);
    const auto curved = designer.SourceText();
    CHECK_TRUE(curved.find(" C ") != std::string::npos);
    CHECK_TRUE(session.ExecuteCommand("undo") && designer.SourceText() == before);
    CHECK_TRUE(host.InvokeScriptMethod(shell, "SetXamlArtboardZoom", {aero::UnifiedValue{aero::FloatValue{1.0f}}}));
    step();

    // Verify Shapes tool defaults to true <Rectangle> (not <Border>!) and R/O/L shortcuts select true Shapes.
    CHECK_TRUE(readText("_xamlDrawControlKind") == "Rectangle");
    key(aero::KeyCode::M);
    CHECK_TRUE(readText("_xamlDrawControlKind") == "Rectangle");
    key(aero::KeyCode::O);
    CHECK_TRUE(readText("_xamlDrawControlKind") == "Ellipse");
    key(aero::KeyCode::L);
    CHECK_TRUE(readText("_xamlDrawControlKind") == "Line");
    key(aero::KeyCode::R);
    CHECK_TRUE(readText("_xamlDrawControlKind") == "Rectangle");

    // Verify Pen works inside nested <Window><Grid><Canvas> even when <Grid> is selected,
    // AND inside <Window><Grid> with no Canvas at all (Blend / Noesis Studio workflow).
    EditorCommandPayload openNested{};
    openNested.assetPath = "ui/NestedCanvasPen.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", openNested));
    step();
    CHECK_TRUE(host.InvokeScriptMethod(shell, "SetXamlArtboardZoom", {aero::UnifiedValue{aero::FloatValue{1.0f}}}));
    step();
    CHECK_TRUE(select("HostGrid") && tool("pen_draw"));
    step();
    CHECK_TRUE(!readText("_xamlPenTargetToken").empty() && readText("_xamlPenTargetTag") == "Canvas");
    click(60.0f, 60.0f);
    click(140.0f, 110.0f);
    click(210.0f, 70.0f);
    key(aero::KeyCode::Enter);
    CHECK_TRUE(designer.SourceText().find("<Path Canvas.Left=") != std::string::npos);

    EditorCommandPayload openGridOnly{};
    openGridOnly.assetPath = "ui/GridOnlyPen.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", openGridOnly));
    step();
    CHECK_TRUE(host.InvokeScriptMethod(shell, "SetXamlArtboardZoom", {aero::UnifiedValue{aero::FloatValue{1.0f}}}));
    step();
    CHECK_TRUE(select("OnlyGrid") && tool("pen_draw"));
    step();
    CHECK_TRUE(!readText("_xamlPenTargetToken").empty() && readText("_xamlPenTargetTag") == "Grid");
    click(50.0f, 50.0f);
    click(130.0f, 120.0f);
    click(200.0f, 60.0f);
    key(aero::KeyCode::Enter);
    CHECK_TRUE(designer.SourceText().find("<Path HorizontalAlignment=\"Left\" VerticalAlignment=\"Top\" Margin=") != std::string::npos);

    // Blend / Noesis workflow: Gradient (D) drag across a solid-filled Border creates an inline LinearGradientBrush.
    CHECK_TRUE(select("SolidCard") && tool("gradient"));
    step();
    CHECK_TRUE(!readText("_xamlGradCreateToken").empty());
    const auto beforeGradCreate = designer.SourceText();
    host.InjectPointerButton(sx(40.0f), sy(215.0f), aero::PointerButton::Left, true); step();
    host.InjectPointerMove(sx(150.0f), sy(215.0f)); step();
    host.InjectPointerButton(sx(150.0f), sy(215.0f), aero::PointerButton::Left, false); step();
    CHECK_TRUE(designer.SourceText().find("<LinearGradientBrush") != std::string::npos);
    CHECK_TRUE(designer.SourceText().find("<Border.Background>") != std::string::npos);
    CHECK_TRUE(!readText("_xamlGradEditToken").empty());
    CHECK_TRUE(session.ExecuteCommand("undo") && designer.SourceText() == beforeGradCreate);

    // 1-click preset gradient on <Grid> and <Path> (no drag required) + live handles + Undo.
    CHECK_TRUE(select("OnlyGrid") && tool("gradient"));
    step();
    CHECK_TRUE(!readText("_xamlGradCreateToken").empty());
    CHECK_TRUE(host.InvokeScriptMethod(shell, "ApplyPresetXamlCanvasGradient", {aero::UnifiedValue{static_cast<std::int64_t>(0)}}));
    step();
    CHECK_TRUE(designer.SourceText().find("<Grid.Background>") != std::string::npos);
    CHECK_TRUE(!readText("_xamlGradEditToken").empty());
    CHECK_TRUE(session.ExecuteCommand("undo") && designer.SourceText() == beforeGradCreate);

    int pathId = -1;
    for (const auto& el : designer.Dom().Elements()) {
        if (el.localName == "Path") { pathId = el.id; break; }
    }
    CHECK_TRUE(pathId >= 0);
    {
        EditorCommandPayload selPath{};
        selPath.entityId = static_cast<std::uint64_t>(pathId);
        CHECK_TRUE(session.ExecuteCommand("xaml_select_element", selPath) && tool("gradient"));
        step();
        CHECK_TRUE(!readText("_xamlGradCreateToken").empty());
        CHECK_TRUE(host.InvokeScriptMethod(shell, "ApplyPresetXamlCanvasGradient", {aero::UnifiedValue{static_cast<std::int64_t>(2)}}));
        step();
        CHECK_TRUE(designer.SourceText().find("<Path.Fill>") != std::string::npos);
        CHECK_TRUE(!readText("_xamlGradEditToken").empty());
        CHECK_TRUE(session.ExecuteCommand("undo") && designer.SourceText() == beforeGradCreate);
    }

    CHECK_TRUE(detail::ReadFileUtf8(file) == disk);
    std::cout << "[PASS] Native drawing pointer gestures, Bézier Pen (Canvas/Grid), true Shape defaults, and exact Undo.\n";
    return 0;
}
