int TestXamlPathVertexEditing() {
    using namespace aero_studio;
    const ScopedTempDir workspace("xaml_path_vertex");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition", workspace.path,
        std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    CHECK_TRUE(detail::WriteFileUtf8(workspace.path / "ui/Paths.xaml",
        R"(<Canvas xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="480" Height="280">
  <!-- Open path with decimals; preserve this comment, quotes, and controls. -->
  <Path x:Name="Editable" Canvas.Left="40" Canvas.Top="35" Width="130" Height="110" Stretch="None" Stroke="#FFFFFFFF" Data='M 11.250,12.5  C 32.0,14 64,44 83.125,54.375 Q 75,80 58,91 L 22,90'/>
  <Path x:Name="Arc" Canvas.Left="175" Canvas.Top="35" Width="130" Height="110" Stretch="None" Stroke="#FFFFFFFF" Data="M 11,12 A 20,20 0 0 1 80,50 L 20,70"/>
  <Path x:Name="Fitted" Canvas.Left="40" Canvas.Top="155" Width="130" Height="110" Stretch="Fill" Stroke="#FFFFFFFF" Data="M 11,12 L 83,54 L 22,90"/>
  <Image x:Name="PlainImage" Canvas.Left="310" Canvas.Top="35" Width="40" Height="40"/>
  <Path x:Name="Rotated" Canvas.Left="175" Canvas.Top="155" Width="130" Height="110" Stretch="None" Stroke="#FFFFFFFF" Data="M 11,12 L 83,54 L 22,90"><Path.RenderTransform><RotateTransform Angle="15"/></Path.RenderTransform></Path>
</Canvas>)"));
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.autoSpawnEngineDaemon = false;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    StudioWorkbenchSession session(cfg);
    std::string err;
    CHECK_TRUE(session.InitializeUI(&err) && session.OpenProject(workspace.path, &err));
    EditorCommandPayload p{};
    p.assetPath = "ui/Paths.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", p));
    session.StepFrame(0.016f);
    auto& host = session.AppHost();
    const auto shell = host.RootScriptObject();
    CHECK_TRUE(host.InvokeScriptMethod(shell, "SelectXamlModalTool",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"direct"}}}}));
    auto zoom = [&](float z) {
        return host.InvokeScriptMethod(shell, "SetXamlArtboardZoom", {aero::UnifiedValue{aero::FloatValue{z}}});
    };
    auto flag = [&](std::string_view method, bool expected) {
        aero::UnifiedValue result{};
        bool value = false;
        return host.InvokeScriptMethod(shell, method, {}, &result) && result.tryGetBool(value) && value == expected;
    };
    auto select = [&](std::string_view name) {
        const auto id = session.XamlController().Dom().FindElementByName(name);
        if (id < 0) return false;
        if (id == session.XamlController().SelectedElementId()) return true;
        EditorCommandPayload sel{};
        sel.entityId = static_cast<std::uint64_t>(id);
        return session.ExecuteCommand("xaml_select_element", sel);
    };
    auto point = [&](float x, float y) -> std::optional<aero::Point> {
        const auto id = session.XamlController().Dom().FindElementByName("Editable");
        const auto* b = session.XamlController().FindElementBounds(id);
        const auto* live = b ? host.World().GetNode(b->visualNodeId) : nullptr;
        if (!live) return std::nullopt;
        const auto& r = live->layout.layoutRect;
        return live->layout.worldTransform.TransformPoint({r.x + x, r.y + y});
    };
    auto& router = host.InputRouter();
    auto drag = [&](aero::Point start, aero::Point end) {
        (void)router.DispatchPointerMove(start);
        (void)router.DispatchPointerDown(start, aero::PointerButton::Left);
        (void)router.DispatchPointerMove(end);
        (void)router.DispatchPointerUp(end, aero::PointerButton::Left);
        session.StepFrame(0.016f);
    };
    for (auto name : {"Arc", "Fitted", "Rotated"}) {
        CHECK_TRUE(select(name) && flag("HasXamlPathVertexHandles", false));
        CHECK_TRUE(flag("IsXamlPathSourceEditOnly", true));
    }
    CHECK_TRUE(select("Editable"));
    CHECK_TRUE(flag("HasXamlPathVertexHandles", true));
    CHECK_TRUE(zoom(2.0f)); // refresh the map of the already-selected Path
    session.StepFrame(0.016f);
    CHECK_TRUE(flag("HasXamlPathVertexHandles", true));
    const auto start = point(83.125f, 54.375f);
    const auto finish = point(88.625f, 54.375f);
    CHECK_TRUE(start && finish && std::fabs(finish->x - start->x - 11.0f) < 0.05f);
    const auto original = session.XamlController().SourceText();
    const auto count = session.TransactionBus().UndoCount();
    drag(*start, *start);
    CHECK_TRUE(session.XamlController().SourceText() == original && session.TransactionBus().UndoCount() == count);

    auto expected = original;
    const auto at = expected.find("83.125,54.375");
    CHECK_TRUE(at != std::string::npos);
    expected.replace(at, 6, "88.625");
    drag(*start, *finish);
    CHECK_TRUE(session.XamlController().SourceText() == expected && session.TransactionBus().UndoCount() == count + 1u);
    CHECK_TRUE(session.ExecuteCommand("undo") && session.XamlController().SourceText() == original);
    CHECK_TRUE(session.ExecuteCommand("redo") && session.XamlController().SourceText() == expected);

    // Drag cubic Bézier control handle (32.0, 14) -> (36, 18) and verify lossless in-place patch & Undo.
    const auto ctrlStart = point(32.0f, 14.0f);
    const auto ctrlEnd = point(36.0f, 18.0f);
    CHECK_TRUE(ctrlStart && ctrlEnd);
    drag(*ctrlStart, *ctrlEnd);
    auto expectedCtrl = expected;
    const auto ctrlAt = expectedCtrl.find("32.0,14");
    CHECK_TRUE(ctrlAt != std::string::npos);
    expectedCtrl.replace(ctrlAt, 7, "36,18");
    if (session.XamlController().SourceText() != expectedCtrl) {
        std::cerr << "[DIAG PathCtrl] actual=" << session.XamlController().SourceText()
                  << "\n[DIAG PathCtrl] expected=" << expectedCtrl << "\n";
    }
    CHECK_TRUE(session.XamlController().SourceText() == expectedCtrl);
    CHECK_TRUE(session.ExecuteCommand("undo") && session.XamlController().SourceText() == expected);

    const auto movedStart = point(88.625f, 54.375f);
    CHECK_TRUE(movedStart && flag("HasXamlPathVertexHandles", true));
    (void)router.DispatchPointerMove(*movedStart);
    (void)router.DispatchPointerDown(*movedStart, aero::PointerButton::Left);
    CHECK_TRUE(zoom(1.5f)); // invalidates the active coordinate map
    (void)router.DispatchPointerUp({movedStart->x + 12.0f, movedStart->y}, aero::PointerButton::Left);
    session.StepFrame(0.016f);
    CHECK_TRUE(session.XamlController().SourceText() == expected);
    CHECK_TRUE(select("PlainImage"));
    EditorCommandPayload obsolete{};
    obsolete.propPath = "NineSlice";
    obsolete.textPayload = "8,8,8,8";
    CHECK_TRUE(!session.ExecuteCommand("xaml_set_attr", obsolete));
    CHECK_TRUE(session.XamlController().SourceText() == expected);

    // Secondary Path re-editing: insert_vertex, toggle_smooth, delete_vertex, toggle_close, and make_editable + Undo.
    CHECK_TRUE(select("Editable") && flag("HasXamlPathVertexHandles", true));
    auto readToken = [&]() -> std::string {
        aero::UnifiedValue tv{};
        if (!host.ReadScriptMember(shell, "_xamlPathEditToken", tv)) { return {}; }
        if (const auto* s = std::get_if<aero::StringValue>(&tv)) { return s->str(); }
        if (const auto* obj = std::get_if<aero::ObjectRef>(&tv)) {
            return std::string(host.Domains().stringViewAcrossDomains(*obj).value_or(""));
        }
        return {};
    };
    const int editableId = session.XamlController().Dom().FindElementByName("Editable");
    CHECK_TRUE(editableId >= 0);

    // 1) Insert vertex on segment 3 (L from 58,91 to 22,90 at t=0.5 -> midpoint 40,90.5)
    {
        EditorCommandPayload ins{};
        ins.SetExtraInt("elementId", editableId);
        ins.extras["pathToken"] = readToken();
        ins.extras["operation"] = "insert_vertex";
        ins.SetExtraInt("segmentIndex", 3);
        ins.extras["t"] = "0.5";
        CHECK_TRUE(session.ExecuteCommand("xaml_edit_path_geometry", ins));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.XamlController().SourceText().find("40,90.5") != std::string::npos);
        CHECK_TRUE(session.ExecuteCommand("undo") && session.XamlController().SourceText() == expected);
        session.StepFrame(0.016f);
    }

    // 2) Toggle smooth on vertex 2 (Q->L corner becomes smooth cubic)
    {
        EditorCommandPayload sm{};
        sm.SetExtraInt("elementId", editableId);
        sm.extras["pathToken"] = readToken();
        sm.extras["operation"] = "toggle_smooth";
        sm.SetExtraInt("vertexIndex", 2);
        CHECK_TRUE(session.ExecuteCommand("xaml_edit_path_geometry", sm));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.XamlController().SourceText() != expected);
        CHECK_TRUE(session.ExecuteCommand("undo") && session.XamlController().SourceText() == expected);
        session.StepFrame(0.016f);
    }

    // 3) Delete vertex 2
    {
        EditorCommandPayload del{};
        del.SetExtraInt("elementId", editableId);
        del.extras["pathToken"] = readToken();
        del.extras["operation"] = "delete_vertex";
        del.SetExtraInt("vertexIndex", 2);
        CHECK_TRUE(session.ExecuteCommand("xaml_edit_path_geometry", del));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.XamlController().SourceText().find("58,91") == std::string::npos);
        CHECK_TRUE(session.ExecuteCommand("undo") && session.XamlController().SourceText() == expected);
        session.StepFrame(0.016f);
    }

    // 4) Toggle close -> adds Z, toggle again -> removes Z
    {
        EditorCommandPayload cl{};
        cl.SetExtraInt("elementId", editableId);
        cl.extras["pathToken"] = readToken();
        cl.extras["operation"] = "toggle_close";
        CHECK_TRUE(session.ExecuteCommand("xaml_edit_path_geometry", cl));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.XamlController().SourceText().find(" Z'") != std::string::npos ||
                   session.XamlController().SourceText().find(" Z\"") != std::string::npos);
        cl.extras["pathToken"] = readToken();
        CHECK_TRUE(session.ExecuteCommand("xaml_edit_path_geometry", cl));
        session.StepFrame(0.016f);
        CHECK_TRUE(session.XamlController().SourceText().find(" Z'") == std::string::npos);
        CHECK_TRUE(session.ExecuteCommand("undo") && session.ExecuteCommand("undo"));
        CHECK_TRUE(session.XamlController().SourceText() == expected);
        session.StepFrame(0.016f);
    }

    // 5) Make Editable on Fitted (Stretch="Fill" -> Stretch="None") unlocks vertex handles
    {
        CHECK_TRUE(select("Fitted") && flag("HasXamlPathVertexHandles", false));
        const int fittedId = session.XamlController().Dom().FindElementByName("Fitted");
        EditorCommandPayload mk{};
        mk.SetExtraInt("elementId", fittedId);
        mk.extras["operation"] = "make_editable";
        CHECK_TRUE(session.ExecuteCommand("xaml_edit_path_geometry", mk));
        session.StepFrame(0.016f);
        CHECK_TRUE(flag("HasXamlPathVertexHandles", true));
        CHECK_TRUE(session.ExecuteCommand("undo"));
        session.StepFrame(0.016f);
        CHECK_TRUE(flag("HasXamlPathVertexHandles", false));
    }
    return 0;
}
