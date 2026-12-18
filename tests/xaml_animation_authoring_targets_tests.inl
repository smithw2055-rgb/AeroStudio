int TestXamlAnimationAuthoringTargets() {
    using namespace aero_studio;
    using namespace aero_studio::detail;
    const ScopedTempDir fixture("xaml_animation_authoring_targets");
    const auto file = fixture.path / "ui/MainHud.xaml";
    const auto data = fixture.path / "sampledata/Legendary.json";
    std::filesystem::create_directories(file.parent_path());
    std::filesystem::create_directories(data.parent_path());
    const std::string authored = R"x(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
        xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="440" Height="280">
    <Grid.Resources>
        <Storyboard x:Key="Intro"><DoubleAnimationUsingKeyFrames Storyboard.TargetName="Hero" Storyboard.TargetProperty="Opacity">
            <LinearDoubleKeyFrame KeyTime="0:0:0" Value="0.10"/><LinearDoubleKeyFrame KeyTime="0:0:1" Value="0.70"/>
        </DoubleAnimationUsingKeyFrames></Storyboard>
        <Storyboard x:Key="Outro"><DoubleAnimation Storyboard.TargetName="Hero" Storyboard.TargetProperty="Opacity" To="0.22" Duration="0:0:1"/></Storyboard>
    </Grid.Resources>
    <VisualStateManager.VisualStateGroups>
        <VisualStateGroup x:Name="CommonStates">
            <VisualState x:Name="Hover"><Storyboard><DoubleAnimation Storyboard.TargetName="Hero" Storyboard.TargetProperty="Opacity" To="0.35" Duration="0:0:0.2"/></Storyboard></VisualState>
        </VisualStateGroup>
    </VisualStateManager.VisualStateGroups>
    <Border x:Name="Hero" Opacity="0.8" Width="120" Height="80" Background="#99ffcc">
        <Border.Transform3D><CompositeTransform3D RotationY="9"/></Border.Transform3D>
    </Border>
    <TextBlock x:Name="CaptionLabel" Text="{Binding Caption}"/>
</Grid>)x";
    CHECK_TRUE(WriteFileUtf8(fixture.path / "Test.aeroproj",
        R"x({"format":"aeroproj-v2","projectName":"UX","defaultRenderMode":"ui","startupXamlPath":"ui/MainHud.xaml"})x"));
    CHECK_TRUE(WriteFileUtf8(file, authored) &&
        WriteFileUtf8(data, R"x({"Caption":"Design data stays mounted"})x"));

    WorkbenchConfig config{};
    config.studioRootDir = AEROSTUDIO_ROOT_DIR;
    config.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    config.headless = true;
    config.dpiScale = 2.0f;
    config.autoSpawnEngineDaemon = false;
    config.preferSoftwareRasterizer = true;
    config.uiBackend = aero::RequestedBackend::Software;
    StudioWorkbenchSession session(config);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error) && session.OpenProject(fixture.path, &error));
    CHECK_TRUE(session.ApplyLayoutPreset("ui"));
    auto& host = session.AppHost();
    const auto root = host.RootScriptObject();
    CHECK_TRUE(root.valid());
    host.InjectResize(1720, 1100);
    auto step = [&] { for (int i = 0; i < 4; ++i) session.StepFrame(0.016f); };
    EditorCommandPayload open;
    open.assetPath = "ui/MainHud.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    step();
    // Opening a new fixture registers it in the asset database and may prefix
    // an asset GUID comment. Record the real disk baseline before authoring.
    const auto diskBaseline = detail::ReadFileUtf8(file);
    CHECK_TRUE(diskBaseline.find(authored) != std::string::npos);
    auto& ctrl = session.XamlController();
    auto stringVal = [](std::string_view v) { return aero::UnifiedValue{aero::StringValue{v}}; };
    auto shellText = [&](std::string_view key) {
        aero::UnifiedValue out{};
        std::string text;
        if (host.ReadScriptMember(root, key, out)) (void)ReadUnifiedValueString(host, out, text);
        return text;
    };
    auto click = [&](aero::VisualNodeId id) {
        using Q = aero::VisualLayoutRectQuery;
        if (!id.IsValid()) return false;
        const float x = host.World().GetLayoutRectScalar(id, Q::ViewportX);
        const float y = host.World().GetLayoutRectScalar(id, Q::ViewportY);
        const float w = host.World().GetLayoutRectScalar(id, Q::ViewportWidth);
        const float h = host.World().GetLayoutRectScalar(id, Q::ViewportHeight);
        if (w < 1.0f || h < 1.0f) return false;
        const float dpi = host.WindowHost().DpiScale();
        host.InjectClick((x + w * 0.5f) * dpi, (y + h * 0.5f) * dpi, aero::PointerButton::Left);
        step();
        return true;
    };
    auto clickNamed = [&](const char* name) { return click(host.FindVisualByOwnerName(name)); };
    auto clickMember = [&](const char* name) { return click(ResolveScriptElementVisualNode(host, root, name)); };
    auto selectHero = [&] {
        EditorCommandPayload p;
        p.SetExtraInt("elementId", ctrl.Dom().FindElementByName("Hero"));
        const bool result = session.ExecuteCommand("xaml_select_element", p);
        step();
        return result;
    };
    auto commit = [&](std::string_view prop, std::string_view value) {
        const auto result = host.InvokeScriptMethod(root, "CommitXamlAttrEdit",
            {aero::UnifiedValue{static_cast<std::int64_t>(ctrl.Dom().FindElementByName("Hero"))},
             stringVal(prop), stringVal(value)});
        step();
        return result;
    };
    auto boardValue = [&](const char* name) {
        for (const auto& board : XamlVsmAndStoryboardCodec::ParseStoryboardsFromDom(ctrl.Dom())) {
            if (board.name == name && !board.tracks.empty() && !board.tracks.front().keyFrames.empty())
                return board.tracks.front().keyFrames.back().value;
        }
        return std::string{};
    };
    auto pose = [&] {
        const auto id = host.FindVisualByOwnerName("Hero");
        return id.IsValid() ? aero::VisualAnimationEngine::ReadCurrentScalarProp(host.World(), id,
            aero::VisualAnimProp::Opacity) : -1.0f;
    };
    const auto hasCaption = [&] {
        const auto* node = host.World().GetNode(host.FindVisualByOwnerName("CaptionLabel"));
        return node && node->HasTextData() && node->Text().text == "Design data stays mounted";
    };
    EditorCommandPayload preset;
    preset.textPayload = "Legendary";
    CHECK_TRUE(session.ExecuteCommand("set_design_data_preset", preset) && selectHero());
    CHECK_TRUE(hasCaption() && std::abs(pose() - 0.8f) < 0.02f);
    CHECK_TRUE(clickMember("_btnXamlModeAnimate") && shellText("_xamlWorkspaceMode") == "Animate");
    const auto number = [&](aero::VisualNodeId id, aero::VisualLayoutRectQuery q) {
        return host.World().GetLayoutRectScalar(id, q);
    };
    const auto flag = [&](const char* name) {
        aero::UnifiedValue out{};
        bool v = false;
        return host.ReadScriptMember(root, name, out) && out.tryGetBool(v) && v;
    };
    using Q = aero::VisualLayoutRectQuery;
    const auto outline = ResolveScriptElementVisualNode(host, root, "XamlDomTree");
    const auto states = ResolveScriptElementVisualNode(host, root, "_xamlStatesScroll");
    CHECK_TRUE(outline.IsValid() && states.IsValid() && flag("_xamlNavigatorUsesSplit"));
    const auto layoutMeasure = [&] {
        aero::UnifiedValue result{}, value{};
        aero::NativeHandle handle{};
        if (!host.InvokeScriptMethod(root, "XamlAnimationDockGroup", {}, &result)) return false;
        const auto* groupObj = std::get_if<aero::ObjectRef>(&result);
        if (!groupObj || !host.ReadScriptMember(*groupObj, "__nativeHandle", value) ||
            !value.tryGetNativeHandle(handle)) return false;
        const auto groupNode = host.World().ResolveHandle(handle);
        const auto nav = host.FindVisualByOwnerName("XamlStatesAndStoryboardsPanel");
        if (!groupNode.IsValid() || !nav.IsValid()) return false;
        const auto y = number(nav, Q::ViewportY);
        const auto h = number(nav, Q::ViewportHeight);
        const auto ay = number(groupNode, Q::ViewportY);
        const auto ah = number(groupNode, Q::ViewportHeight);
        std::cout << "[ANIMATE BAND] states y=" << y << " h=" << h << " animation y=" << ay << " h=" << ah << '\n';
        return h >= 104.f && std::abs(y - ay) <= 1.0f && std::abs(y + h - ay - ah) <= 1.0f;
    };
    const auto toolbarWidth = [&](const char* name) {
        const auto item = host.FindVisualByOwnerName(name);
        return item.IsValid() ? number(item, Q::ViewportWidth) : 0.f;
    };
    CHECK_TRUE(layoutMeasure());
    const auto outlineHeight = number(outline, Q::ViewportHeight);
    CHECK_TRUE(outlineHeight > 40.f && number(states, Q::ViewportHeight) > 50.f &&
        number(states, Q::ViewportY) >= number(outline, Q::ViewportY) + outlineHeight);
    const auto sourceBeforeLayout = ctrl.SourceText();
    const auto undoBeforeLayout = session.TransactionBus().UndoCount();
    const auto divider = host.FindVisualByOwnerName("XamlAnimationNavigatorSplitter");
    CHECK_TRUE(divider.IsValid());
    const auto dpi = host.WindowHost().DpiScale();
    const auto dividerX = (number(divider, Q::ViewportX) + number(divider, Q::ViewportWidth) * .4f) * dpi;
    const auto dividerY = (number(divider, Q::ViewportY) + number(divider, Q::ViewportHeight) * .5f) * dpi;
    host.InjectPointerButton(dividerX, dividerY, aero::PointerButton::Left, true);
    host.InjectPointerMove(dividerX, dividerY + 24.f * dpi);
    host.InjectPointerButton(dividerX, dividerY + 24.f * dpi, aero::PointerButton::Left, false);
    step();
    CHECK_TRUE(number(outline, Q::ViewportHeight) > outlineHeight + 12.f && layoutMeasure());
    host.InjectResize(1429, 757);
    step(); step();
    CHECK_TRUE(flag("_xamlNavigatorUsesSplit") && layoutMeasure());
    CHECK_TRUE(toolbarWidth("XamlTimelineTarget") > 26.f && toolbarWidth("XamlTimelineTarget") < 112.f &&
        toolbarWidth("XamlTimelineQuickRewind") >= 20.f && toolbarWidth("XamlTimelineQuickLoop") >= 20.f &&
        toolbarWidth("XamlTimelineQuickKey") >= 20.f && toolbarWidth("XamlTimelineQuickTrack") >= 20.f);
    host.InjectResize(697, 757);
    step(); step();
    CHECK_TRUE(toolbarWidth("XamlTimelineTarget") > 26.f && toolbarWidth("XamlTimelineTarget") < 112.f &&
        toolbarWidth("XamlTimelinePlay") >= 20.f && toolbarWidth("XamlTimelineStop") >= 20.f &&
        toolbarWidth("XamlTimelineMore") >= 20.f &&
        (!host.FindVisualByOwnerName("XamlTimelineQuickTrack").IsValid() ||
         host.World().GetNode(host.FindVisualByOwnerName("XamlTimelineQuickTrack"))->layout.visibility == aero::Visibility::Collapsed));
    CHECK_TRUE(!flag("_xamlNavigatorUsesSplit") && clickNamed("XamlAnimationOutlineTab") &&
        !flag("_xamlNavigatorShowsStates"));
    host.InjectResize(1720, 1100);
    step(); step();
    CHECK_TRUE(flag("_xamlNavigatorUsesSplit") &&
        outline == ResolveScriptElementVisualNode(host, root, "XamlDomTree") &&
        states == ResolveScriptElementVisualNode(host, root, "_xamlStatesScroll"));
    host.InjectResize(697, 757);
    step(); step();
    CHECK_TRUE(!flag("_xamlNavigatorUsesSplit") && !flag("_xamlNavigatorShowsStates") &&
        clickNamed("XamlAnimationStatesTab") && flag("_xamlNavigatorShowsStates"));
    host.InjectResize(1720, 1100);
    step(); step();
    CHECK_TRUE(flag("_xamlNavigatorUsesSplit") && ctrl.SourceText() == sourceBeforeLayout &&
        session.TransactionBus().UndoCount() == undoBeforeLayout);
    CHECK_TRUE(clickNamed("XamlStateChoice0") && shellText("_xamlAnimationTarget") == "VisualState");
    const auto originalIntro = boardValue("Intro");
    const auto originalOutro = boardValue("Outro");
    CHECK_TRUE(commit("Opacity", "0.42"));
    CHECK_TRUE(!boardValue("Hover").empty() && std::abs(std::stof(boardValue("Hover")) - 0.42f) < 0.01f);
    CHECK_TRUE(boardValue("Intro") == originalIntro && boardValue("Outro") == originalOutro);
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(ctrl.Dom().FindElementByName("Hero"), "Opacity") == "0.8");
    CHECK_TRUE(clickNamed("XamlStoryboardChoice0") && shellText("_xamlAnimationTarget") == "Storyboard");
    CHECK_TRUE(shellText("_xamlSbName") == "Intro");
    CHECK_TRUE(commit("Opacity", "0.51"));
    const auto recorded = ctrl.SourceText();
    CHECK_TRUE(recorded.find("Value=\"0.51\"") != std::string::npos);
    CHECK_TRUE(std::abs(std::stof(boardValue("Hover")) - 0.42f) < 0.01f && boardValue("Outro") == originalOutro);
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(ctrl.Dom().FindElementByName("Hero"), "Opacity") == "0.8");

    CHECK_TRUE(clickNamed("XamlAnimationDone") && shellText("_xamlAnimationTarget") == "Base");
    CHECK_TRUE(std::abs(pose() - 0.8f) < 0.02f && hasCaption() && ctrl.SourceText() == recorded);
    const auto curveMode = [&] {
        aero::UnifiedValue out{};
        bool enabled = false;
        return host.ReadScriptMember(root, "_xamlSbCurveExpanded", out) && out.tryGetBool(enabled) && enabled;
    };
    CHECK_TRUE(clickNamed("XamlTimelineMore") && clickNamed("XamlCurvesTab") && curveMode());
    CHECK_TRUE(clickNamed("XamlTracksTab") && !curveMode());
    CHECK_TRUE(clickNamed("XamlStateChoice0") && shellText("_xamlAnimationTarget") == "VisualState");
    CHECK_TRUE(clickNamed("XamlAnimationBase") && shellText("_xamlAnimationTarget") == "Base");
    CHECK_TRUE(std::abs(pose() - 0.8f) < 0.02f && hasCaption());
    CHECK_TRUE(clickNamed("XamlStateChoice0") && shellText("_xamlAnimationTarget") == "VisualState");
    CHECK_TRUE(clickMember("_btnXamlModeDesign") && shellText("_xamlAnimationTarget") == "Base");
    CHECK_TRUE(std::abs(pose() - 0.8f) < 0.02f && hasCaption() && ctrl.SourceText() == recorded);
    CHECK_TRUE(commit("Opacity", "0.64") && std::abs(pose() - 0.64f) < 0.02f);
    CHECK_TRUE(boardValue("Outro") == originalOutro && std::abs(std::stof(boardValue("Hover")) - 0.42f) < 0.01f);
    const auto preAlign = ctrl.SourceText();
    const auto alignmentUndo = session.TransactionBus().UndoCount();
    CHECK_TRUE(clickNamed("XamlAlignment0_0"));
    auto hero = ctrl.Dom().FindElementByName("Hero");
    CHECK_TRUE(ctrl.Dom().GetAttributeValue(hero, "HorizontalAlignment") == "Left" &&
               ctrl.Dom().GetAttributeValue(hero, "VerticalAlignment") == "Top");
    CHECK_TRUE(session.TransactionBus().UndoCount() == alignmentUndo + 1u);
    CHECK_TRUE(session.ExecuteCommand("undo") && ctrl.SourceText() == preAlign);
    step();
    CHECK_TRUE(!host.FindVisualByOwnerName("XamlInspectorTransform3D").IsValid());
    aero::UnifiedValue inspectorScroll{};
    CHECK_TRUE(host.ReadScriptMember(root, "ContextInspectorHost", inspectorScroll));
    const auto* scroll = std::get_if<aero::ObjectRef>(&inspectorScroll);
    CHECK_TRUE(scroll && scroll->valid());
    const auto expander = host.FindVisualByOwnerName("XamlInspectorTransformSection");
    CHECK_TRUE(expander.IsValid());
    const auto ey = host.World().GetLayoutRectScalar(expander, aero::VisualLayoutRectQuery::ViewportY);
    const auto sy = host.World().GetLayoutRectScalar(ResolveScriptElementVisualNode(host, root, "ContextInspectorHost"),
        aero::VisualLayoutRectQuery::ViewportY);
    CHECK_TRUE(host.InvokeScriptMethod(*scroll, "ScrollToVerticalOffset",
        {aero::FloatValue{std::max(0.0f, ey - sy - 100.0f)}}));
    step();
    CHECK_TRUE(clickNamed("XamlInspectorTransformSection") && host.FindVisualByOwnerName("XamlInspectorTransform3D").IsValid());
    CHECK_TRUE(host.InvokeScriptMethod(*scroll, "ScrollToVerticalOffset", {aero::FloatValue{0.0f}}));
    step();
    CHECK_TRUE(clickNamed("XamlInspectorInteractionsTab"));
    CHECK_TRUE(!host.FindVisualByOwnerName("XamlInspectorTransform3D").IsValid());
    CHECK_TRUE(detail::ReadFileUtf8(file) == diskBaseline);
    return 0;
}
