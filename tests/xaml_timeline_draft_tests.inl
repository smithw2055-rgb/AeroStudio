int TestXamlTimelineDraftAndTracks() {
    using namespace aero_studio;
    using namespace aero_studio::detail;
    const ScopedTempDir fixture("xaml_timeline_draft");
    const auto file = fixture.path / "ui/MainHud.xaml";
    std::filesystem::create_directories(file.parent_path());
    const auto track = [](const std::string& target, const char* mid, const char* end) {
        return "<DoubleAnimationUsingKeyFrames Storyboard.TargetName=\"" + target +
            "\" Storyboard.TargetProperty=\"Opacity\">"
            "<LinearDoubleKeyFrame KeyTime=\"0:0:0\" Value=\"0.1\"/>"
            "<EasingDoubleKeyFrame KeyTime=\"" + std::string(mid) +
            "\" Value=\"0.28\"><EasingDoubleKeyFrame.EasingFunction>"
            "<SineEase EasingMode=\"EaseIn\"/>"
            "</EasingDoubleKeyFrame.EasingFunction></EasingDoubleKeyFrame>"
            "<LinearDoubleKeyFrame KeyTime=\"" + std::string(end) +
            "\" Value=\"0.75\"/></DoubleAnimationUsingKeyFrames>";
    };
    const std::string sourceOnly = R"x(<DoubleAnimation Storyboard.TargetName="Item0" Storyboard.TargetProperty="Width" By="18" Duration="0:0:0.18"/>)x";
    std::string markup = R"x(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="420" Height="280">
<Grid.Resources><Storyboard x:Key="Hover">)x" + track("Item0", "0:0:0.11", "0:0:0.5") + R"x(</Storyboard></Grid.Resources>
<VisualStateManager.VisualStateGroups><VisualStateGroup x:Name="A">
<VisualState x:Name="Hover"><Storyboard>)x" + sourceOnly;
    constexpr int kTrackCount = 21; // 20 editable + one source-only By animation.
    for (int i = 0; i < kTrackCount - 1; ++i) {
        markup += track("Item" + std::to_string(i), "0:0:0.08", "0:0:0.18");
    }
    markup += R"x(</Storyboard></VisualState></VisualStateGroup>
<VisualStateGroup x:Name="B"><VisualState x:Name="Hover"><Storyboard>)x" +
        track("Item0", "0:0:0.09", "0:0:0.28") +
        R"x(</Storyboard></VisualState></VisualStateGroup></VisualStateManager.VisualStateGroups>)x";
    for (int i = 0; i < kTrackCount - 1; ++i) {
        markup += "<Border x:Name=\"Item" + std::to_string(i) + "\" Width=\"34\" Height=\"30\"/>";
    }
    markup += "</Grid>";
    CHECK_TRUE(WriteFileUtf8(fixture.path / "Timeline.aeroproj",
        R"x({"format":"aeroproj-v2","projectName":"Timeline","defaultRenderMode":"ui","startupXamlPath":"ui/MainHud.xaml"})x"));
    CHECK_TRUE(WriteFileUtf8(file, markup));

    WorkbenchConfig config{};
    config.studioRootDir = AEROSTUDIO_ROOT_DIR;
    config.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    config.headless = true;
    config.autoSpawnEngineDaemon = false;
    config.preferSoftwareRasterizer = true;
    config.uiBackend = aero::RequestedBackend::Software;
    config.dpiScale = 2.0f;
    StudioWorkbenchSession session(config);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error) && session.OpenProject(fixture.path, &error));
    CHECK_TRUE(session.ApplyLayoutPreset("ui"));
    auto& host = session.AppHost();
    const auto root = host.RootScriptObject();
    CHECK_TRUE(root.valid());
    host.InjectResize(2540, 1440);
    auto step = [&] { for (int i = 0; i < 4; ++i) session.StepFrame(0.012f); };
    EditorCommandPayload open{};
    open.assetPath = "ui/MainHud.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    step();
    auto& ctrl = session.XamlController();
    const auto authored = ctrl.SourceText();
    const auto disk = ReadFileUtf8(file);
    const auto dpi = host.WindowHost().DpiScale();
    CHECK_TRUE(std::abs(dpi - 2.f) < 0.001f);
    const auto rect = [&](aero::VisualNodeId id) {
        using Q = aero::VisualLayoutRectQuery;
        return aero::Rect{host.World().GetLayoutRectScalar(id, Q::ViewportX),
                          host.World().GetLayoutRectScalar(id, Q::ViewportY),
                          host.World().GetLayoutRectScalar(id, Q::ViewportWidth),
                          host.World().GetLayoutRectScalar(id, Q::ViewportHeight)};
    };
    const auto click = [&](aero::VisualNodeId id) {
        if (!id.IsValid()) return false;
        const auto r = rect(id);
        if (r.width < 1.f || r.height < 1.f) return false;
        host.InjectClick((r.x + r.width * 0.5f) * dpi, (r.y + r.height * 0.5f) * dpi);
        step();
        return true;
    };
    const auto clickNamed = [&](const char* name) { return click(host.FindVisualByOwnerName(name)); };
    const auto clickMember = [&](const char* name) { return click(ResolveScriptElementVisualNode(host, root, name)); };
    const auto boolMember = [&](const char* name) {
        aero::UnifiedValue value{};
        bool result = false;
        return host.ReadScriptMember(root, name, value) && value.tryGetBool(result) && result;
    };
    const auto floatMember = [&](const char* name) {
        aero::UnifiedValue value{};
        float result = -1.f;
        if (host.ReadScriptMember(root, name, value)) (void)value.tryGetFloat(result);
        return result;
    };
    const auto shellFloat = [&](const char* method, std::vector<aero::UnifiedValue> args) {
        aero::UnifiedValue value{};
        float result = -1.f;
        if (host.InvokeScriptMethod(root, method, args, &value)) (void)value.tryGetFloat(result);
        return result;
    };
    const auto stringMember = [&](const char* name) {
        aero::UnifiedValue value{};
        std::string result;
        if (host.ReadScriptMember(root, name, value)) (void)ReadUnifiedValueString(host, value, result);
        return result;
    };
    const auto boardText = [&](std::string_view group) -> std::string {
        for (const auto& b : XamlVsmAndStoryboardCodec::ParseStoryboardsFromDom(ctrl.Dom())) {
            if (b.name != "Hover" || (group.empty() ? !b.resourceStoryboard : b.visualStateGroup != group)) continue;
            if (const auto* node = ctrl.Dom().GetElement(b.elementId))
                return ctrl.SourceText().substr(node->fullSpan.startOffset, node->fullSpan.Length());
        }
        return {};
    };
    const auto aBefore = boardText("A");
    const auto bBefore = boardText("B");
    const auto resourceBefore = boardText("");
    CHECK_TRUE(!aBefore.empty() && !bBefore.empty() && !resourceBefore.empty());
    const auto countBefore = session.TransactionBus().UndoCount();
    CHECK_TRUE(clickMember("_btnXamlModeAnimate"));
    CHECK_TRUE(clickNamed("XamlStateChoice0") && stringMember("_xamlActiveVsmGroup") == "A");
    CHECK_TRUE(std::abs(floatMember("_xamlSbDurationSec") - 0.18f) < 0.002f);
    CHECK_TRUE(clickNamed("XamlTimelineFit"));
    CHECK_TRUE(std::abs(floatMember("_sbViewZoom") - 1.f) < 0.001f);

    const auto surface = host.FindVisualByOwnerName("XamlKeyframeSurface");
    CHECK_TRUE(surface.IsValid());
    const auto r = rect(surface);
    CHECK_TRUE(r.height > 60.f && r.height < 495.f && r.width > 220.f);
    const auto px = [&](float sec) {
        return (r.x + shellFloat("SecToDopeX", {aero::FloatValue{sec}, aero::FloatValue{r.width}})) * dpi;
    };
    host.InjectMouseWheel(px(0.09f), (r.y + 38.f) * dpi, 0.f, -120.f);
    step();
    CHECK_TRUE(floatMember("_sbTimelineTrackOffset") > 0.f);
    for (int i = 0; i < 14; ++i) host.InjectMouseWheel(px(0.09f), (r.y + 38.f) * dpi, 0.f, -120.f);
    step();
    const float lastRowTop = shellFloat("StoryboardRowTop", {aero::UnifiedValue{std::int64_t{kTrackCount - 1}}});
    CHECK_TRUE(lastRowTop > 20.f && lastRowTop + 12.f < r.height);
    const float y = (r.y + lastRowTop + 11.f) * dpi;
    const auto startDrag = [&] {
        host.InjectPointerButton(px(0.08f), y, aero::PointerButton::Left, true);
        step();
        host.InjectPointerMove(px(0.12f), y);
        step();
    };
    startDrag();
    CHECK_TRUE(boolMember("_timingTrackDraftDirty"));
    host.InjectKey(aero::KeyCode::Escape, true);
    host.InjectKey(aero::KeyCode::Escape, false);
    host.InjectPointerButton(px(0.12f), y, aero::PointerButton::Left, false);
    step();
    CHECK_TRUE(!boolMember("_timingTrackDraftDirty") && ctrl.SourceText() == authored);
    startDrag();
    host.InjectPointerButton(px(0.12f), y, aero::PointerButton::Left, false);
    step();
    CHECK_TRUE(boolMember("_timingTrackDraftDirty") && session.TransactionBus().UndoCount() == countBefore);
    CHECK_TRUE(clickNamed("XamlStateChoice1") && stringMember("_xamlActiveVsmGroup") == "A");
    CHECK_TRUE(clickNamed("XamlTimelineApply") && !boolMember("_timingTrackDraftDirty"));
    CHECK_TRUE(boardText("A") != aBefore && boardText("A").find(sourceOnly) != std::string::npos);
    CHECK_TRUE(boardText("A").find("SineEase EasingMode=\"EaseIn\"") != std::string::npos);
    CHECK_TRUE(boardText("B") == bBefore && boardText("") == resourceBefore);
    CHECK_TRUE(session.TransactionBus().UndoCount() == countBefore + 1u && ReadFileUtf8(file) == disk);
    const auto changedA = boardText("A");

    CHECK_TRUE(clickNamed("XamlStateChoice1") && stringMember("_xamlActiveVsmGroup") == "B");
    CHECK_TRUE(std::abs(floatMember("_xamlSbDurationSec") - 0.28f) < 0.002f);
    CHECK_TRUE(clickNamed("XamlTimelineMore") && clickNamed("XamlTimelineDeleteTrack") && boolMember("_timingTrackDraftDirty"));
    CHECK_TRUE(clickNamed("XamlTimelineCancelDraft") && !boolMember("_timingTrackDraftDirty") && boardText("B") == bBefore);
    CHECK_TRUE(clickNamed("XamlTimelineMore") && clickNamed("XamlTimelineDeleteTrack") && boolMember("_timingTrackDraftDirty"));
    CHECK_TRUE(clickNamed("XamlTimelineApply") && !boolMember("_timingTrackDraftDirty"));
    const auto empty = boardText("B");
    CHECK_TRUE(!empty.empty() && empty.find("AnimationUsingKeyFrames") == std::string::npos);
    CHECK_TRUE(boardText("A") == changedA && boardText("") == resourceBefore);
    CHECK_TRUE(session.TransactionBus().UndoCount() == countBefore + 2u);
    CHECK_TRUE(session.ExecuteCommand("undo") && boardText("B") == bBefore);
    CHECK_TRUE(session.ExecuteCommand("redo") && boardText("B") == empty);
    CHECK_TRUE(session.ExecuteCommand("save_xaml"));
    const auto saved = ReadFileUtf8(file);
    aero::XamlDomDocument reopened;
    CHECK_TRUE(aero::XamlDomDocument::Parse(saved, reopened, &error));
    bool sawEmpty = false;
    for (const auto& b : XamlVsmAndStoryboardCodec::ParseStoryboardsFromDom(reopened)) {
        if (b.visualStateGroup == "B" && b.visualStateName == "Hover") sawEmpty = b.tracks.empty();
    }
    CHECK_TRUE(sawEmpty);
    std::cout << "[PASS] 200% DPI timeline wheel, last visible track/key retime, exact Hover scope, cancel and last-track delete with undo/reopen.\n";
    return 0;
}
