int TestXamlInspectorGradientSafety() {
    using namespace aero_studio;
    using Q = aero::VisualLayoutRectQuery;
    const ScopedTempDir workspace("xaml_inspector_gradient");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition", workspace.path,
        std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    const auto file = workspace.path / "ui/InspectorGradient.xaml";
    CHECK_TRUE(detail::WriteFileUtf8(file, R"X(<Canvas xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="640" Height="400">
  <Border x:Name="Ramp" Width="192" Height="96" BorderThickness="3">
    <Border.Background>
      <LinearGradientBrush StartPoint='0.2,0.1' EndPoint="0.31,0.1" Opacity='0.65' SpreadMethod="Reflect">
        <LinearGradientBrush.GradientStops>
          <!-- preserve this comment and the explicitly named stop -->
          <GradientStop Color='#403366CC' x:Name="NamedStop" Offset='0.123456789'/>
          <GradientStop Offset='0.5000002' Color="#C099AA22"/>
          <GradientStop Color="#EE224466" Offset="0.9"/>
        </LinearGradientBrush.GradientStops>
      </LinearGradientBrush>
    </Border.Background>
    <Border.BorderBrush><RadialGradientBrush><GradientStop Color="#FFFFFFFF" Offset="0"/><GradientStop Color="#FF999999" Offset="1"/></RadialGradientBrush></Border.BorderBrush>
  </Border>
  <Border x:Name="Bound" Canvas.Left="200" Width="90" Height="90" Background="{Binding SampleBrush}"/>
  <Border x:Name="Shared" Canvas.Left="310" Width="90" Height="90" Background="{DynamicResource PaletteBrush}"/>
  <Border x:Name="Solid" Canvas.Left="420" Width="90" Height="90" Background="#40223344"/>
  <Border x:Name="Empty" Canvas.Left="530" Width="90" Height="90"/>
  <Border x:Name="Named" Canvas.Left="10" Canvas.Top="120" Width="60" Height="40" Background="Orange"/>
  <Rectangle x:Name="ShapeBox" Canvas.Left="90" Canvas.Top="120" Width="60" Height="40" Fill="#FF224466"/>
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
    CHECK_TRUE(session.InitializeUI(&error) && session.OpenProject(workspace.path, &error) && session.ApplyLayoutPreset("ui"));
    EditorCommandPayload p{};
    p.assetPath = "ui/InspectorGradient.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", p));
    auto& host = session.AppHost();
    auto& controller = session.XamlController();
    const auto shell = host.RootScriptObject();
    const auto step = [&] { for (int i = 0; i < 3; ++i) session.StepFrame(0.016f); };
    const auto object = [&](const char* key) -> aero::ObjectRef {
        aero::UnifiedValue v{};
        if (host.ReadScriptMember(shell, key, v)) if (const auto* r = std::get_if<aero::ObjectRef>(&v)) return *r;
        return {};
    };
    const auto string = [&](const char* key) -> std::string {
        aero::UnifiedValue v{};
        if (host.ReadScriptMember(shell, key, v)) if (const auto* r = std::get_if<aero::StringValue>(&v)) return r->str();
        return {};
    };
    const auto visual = [&](const aero::ObjectRef& obj) {
        aero::UnifiedValue v{};
        aero::NativeHandle h{};
        return obj.valid() && host.ReadScriptMember(obj, "__nativeHandle", v) && v.tryGetNativeHandle(h)
            ? host.World().ResolveHandle(h) : aero::VisualNodeId{};
    };
    const auto rect = [&](auto n, auto q) { return host.World().GetLayoutRectScalar(n, q); };
    const auto show = [&](auto n) {
        const auto scroll = object("ContextInspectorHost");
        const auto view = visual(scroll);
        if (!view.IsValid() || !n.IsValid()) return false;
        const auto gotoY = [&](float at) {
            return host.InvokeScriptMethod(scroll, "ScrollToVerticalOffset", {aero::UnifiedValue{aero::FloatValue{at}}});
        };
        if (!gotoY(0.0f)) return false;
        step();
        const float h = rect(view, Q::ViewportHeight);
        const float off = rect(n, Q::ViewportY) - rect(view, Q::ViewportY);
        if (h <= 40 || rect(n, Q::ViewportWidth) <= 20 || !gotoY(std::max(0.0f, off - h * 0.55f))) return false;
        step();
        const float y = rect(n, Q::ViewportY) + rect(n, Q::ViewportHeight) * 0.5f;
        return y > rect(view, Q::ViewportY) && y < rect(view, Q::ViewportY) + h;
    };
    const auto clickNode = [&](auto n) {
        if (!show(n)) return false;
        host.InjectClick(rect(n, Q::ViewportX) + rect(n, Q::ViewportWidth) * 0.5f,
            rect(n, Q::ViewportY) + rect(n, Q::ViewportHeight) * 0.5f, aero::PointerButton::Left);
        step();
        return true;
    };
    const auto select = [&](const char* name) {
        const auto id = controller.Dom().FindElementByName(name);
        if (id < 0) return false;
        EditorCommandPayload payload{};
        payload.SetExtraInt("elementId", id);
        if (controller.SelectedElementId() != id && !session.ExecuteCommand("xaml_select_element", payload)) return false;
        step();
        return controller.SelectedElementId() == id;
    };
    const auto apply = [&](std::string_view token, std::string_view prop, std::string_view action, std::string_view spec,
                           std::string_view angle = {}) {
        EditorCommandPayload q{};
        q.propPath = std::string(prop);
        q.extras["gradientToken"] = std::string(token);
        q.extras["gradientAction"] = std::string(action);
        q.extras["stopsSpec"] = std::string(spec);
        q.extras["angleDeg"] = std::string(angle);
        q.SetExtraInt("elementId", controller.SelectedElementId());
        return session.ExecuteCommand("xaml_set_gradient_brush", q);
    };
    const auto findText = [&](std::string_view name) -> aero::VisualNodeId {
        std::vector<aero::VisualNodeId> nodes{visual(object("_xamlPropsPanel"))};
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            if (const auto* n = host.World().GetNode(nodes[i])) {
                // Slot labels such as "Bg" can be narrower than the text hit test guard.
                if (n->HasTextData() && n->Text().text == name) return n->parent;
                for (auto c : n->children) nodes.push_back(c);
            }
        }
        return {};
    };

    CHECK_TRUE(select("Ramp") && string("_xamlInspectorGradientState") == "edit");
    const auto disk = detail::ReadFileUtf8(file);
    const auto before = controller.SourceText();
    const auto undo = session.TransactionBus().UndoCount();
    const auto token = string("_xamlInspectorGradientToken");
    CHECK_TRUE(!token.empty());
    CHECK_TRUE(clickNode(visual(object("_xamlInspectorGradientApply"))));
    CHECK_TRUE(controller.SourceText() == before && session.TransactionBus().UndoCount() == undo);

    // Exercise the live Inspector preview control, not an edit command standing in for a drag.
    const auto preview = visual(object("_xamlGradPreviewBar"));
    CHECK_TRUE(show(preview));
    const float x = rect(preview, Q::ViewportX) + 8.0f;
    const float y = rect(preview, Q::ViewportY) + 24.0f;
    const float w = rect(preview, Q::ViewportWidth) - 16.0f;
    host.InjectClick(x + w * 0.33f, y, aero::PointerButton::Left); step(); // Empty space must not add a stop.
    host.InjectPointerButton(x + w * 0.5000002f, y, aero::PointerButton::Left, true); step();
    host.InjectPointerMove(x + w * 0.65f, y); step();
    host.InjectPointerButton(x + w * 0.65f, y, aero::PointerButton::Left, false); step();
    CHECK_TRUE(controller.SourceText() == before && session.TransactionBus().UndoCount() == undo);
    CHECK_TRUE(clickNode(visual(object("_xamlInspectorGradientApply"))));
    const auto after = controller.SourceText();
    auto expected = before;
    const auto changedOffset = expected.find("Offset='0.5000002'");
    CHECK_TRUE(changedOffset != std::string::npos);
    const auto valueStart = changedOffset + 8;
    CHECK_TRUE(after.size() > valueStart && after.compare(0, valueStart, before, 0, valueStart) == 0);
    const auto valueEnd = after.find(39, valueStart);
    CHECK_TRUE(valueEnd != std::string::npos);
    const auto rawOffset = after.substr(valueStart, valueEnd - valueStart);
    CHECK_TRUE(std::abs(std::stod(rawOffset) - 0.65) < 0.00001);
    expected.replace(valueStart, 9, rawOffset);
    CHECK_TRUE(after == expected && session.TransactionBus().UndoCount() == undo + 1);
    const auto* ramp = controller.FindElementBounds(controller.SelectedElementId());
    const auto* node = ramp ? host.World().GetNode(ramp->visualNodeId) : nullptr;
    CHECK_TRUE(node && node->box.bgGradId > 0 && std::abs(node->box.bgOpacity - 0.65f) < 0.00001f);
    CHECK_TRUE(!apply(token, "Background", "edit", "*:*;0.7:*;*:*")); // Stale source snapshot.
    CHECK_TRUE(session.ExecuteCommand("undo") && controller.SourceText() == before);
    CHECK_TRUE(session.ExecuteCommand("redo") && controller.SourceText() == after);
    CHECK_TRUE(session.ExecuteCommand("undo") && controller.SourceText() == before);

    const auto current = string("_xamlInspectorGradientToken");
    CHECK_TRUE(!apply(current, "Background", "edit", "*:*;*:*;0.500000205:*")); // Would collapse two SDK float stops.
    CHECK_TRUE(!apply(current, "BorderBrush", "create", "0:#FFFFFFFF;1:#FF000000", "90")); // Wrong slot.
    CHECK_TRUE(apply(current, "Background", "edit", "*:*;*:#808899AA;*:*", "90"));
    expected = before;
    expected.replace(expected.find("0.2,0.1"), 7, "0.255,0.045");
    expected.replace(expected.find("0.31,0.1"), 8, "0.255,0.155");
    expected.replace(expected.find("#C099AA22"), 9, "#808899AA");
    CHECK_TRUE(controller.SourceText() == expected && session.TransactionBus().UndoCount() == undo + 1);
    CHECK_TRUE(session.ExecuteCommand("undo") && controller.SourceText() == before);
    CHECK_TRUE(clickNode(findText("Border")) && string("_xamlInspectorGradientState") == "readonly");
    CHECK_TRUE(!object("_xamlInspectorGradientApply").valid());
    CHECK_TRUE(!apply(string("_xamlInspectorGradientToken"), "BorderBrush", "create", "0:#FFFFFFFF;1:#FF000000", "90"));

    for (const char* name : {"Bound", "Shared"}) {
        CHECK_TRUE(select(name));
        const auto bg = findText("Bg");
        CHECK_TRUE(bg.IsValid() && clickNode(bg) && string("_xamlInspectorGradientState") == "readonly");
        CHECK_TRUE(!apply(string("_xamlInspectorGradientToken"), "Background", "create", "0:#FFFFFFFF;1:#FF000000", "90"));
        CHECK_TRUE(controller.SourceText() == before && session.TransactionBus().UndoCount() == undo);
    }
    for (const char* name : {"Solid", "Empty"}) {
        CHECK_TRUE(select(name) && string("_xamlInspectorGradientState") == "create");
        CHECK_TRUE(apply(string("_xamlInspectorGradientToken"), "Background", "create", "0:#FFFFFFFF;1:#FF000000", "90"));
        CHECK_TRUE(controller.SourceText() != before && session.TransactionBus().UndoCount() == undo + 1);
        CHECK_TRUE(session.ExecuteCommand("undo") && controller.SourceText() == before);
    }
    // Named colors and unset Shape brush slots must NOT be locked out as Read-only for Solid/None/Resource editing.
    CHECK_TRUE(select("Named") && string("_xamlInspectorGradientState") == "unavailable" && string("_xamlInspBrushMode") != "Read-only");
    CHECK_TRUE(!apply(string("_xamlInspectorGradientToken"), "Background", "create", "0:#FFFFFFFF;1:#FF000000", "90"));
    CHECK_TRUE(select("ShapeBox"));
    const auto strokeSlot = findText("Stroke");
    CHECK_TRUE(strokeSlot.IsValid() && clickNode(strokeSlot));
    CHECK_TRUE(string("_xamlInspectorGradientState") == "unavailable" && string("_xamlInspBrushMode") != "Read-only");
    CHECK_TRUE(!apply(string("_xamlInspectorGradientToken"), "Stroke", "create", "0:#FFFFFFFF;1:#FF000000", "90"));
    CHECK_TRUE(controller.SourceText() == before && session.TransactionBus().UndoCount() == undo);
    CHECK_TRUE(detail::ReadFileUtf8(file) == disk);
    std::cout << "[PASS] Gradient Inspector headless pointer, authored spans, stale slots and exact Undo.\n";
    return 0;
}
