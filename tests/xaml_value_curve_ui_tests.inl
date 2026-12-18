int TestXamlValueCurvesThroughShell() {
    using namespace aero_studio;
    using namespace aero_studio::detail;
    using Q = aero::VisualLayoutRectQuery;
    const ScopedTempDir fixture("xaml_value_curves_shell");
    const auto file = fixture.path / "ui/MainHud.xaml";
    std::filesystem::create_directories(file.parent_path());
    const std::string authored = R"x(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
     xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="420" Height="280">
    <Grid.Resources>
      <Storyboard x:Key="Intro">
        <DoubleAnimationUsingKeyFrames Storyboard.TargetName="Alpha" Storyboard.TargetProperty="(UIElement.Opacity)">
          <LinearDoubleKeyFrame KeyTime="0" Value="0.2"/>
          <EasingDoubleKeyFrame KeyTime="1" Value="0.8">
             <EasingDoubleKeyFrame.EasingFunction><QuadraticEase EasingMode="EaseIn"/></EasingDoubleKeyFrame.EasingFunction>
          </EasingDoubleKeyFrame>
        </DoubleAnimationUsingKeyFrames>
        <DoubleAnimationUsingKeyFrames Storyboard.TargetName="Alpha" Storyboard.TargetProperty="Width">
          <LinearDoubleKeyFrame KeyTime="0" Value="80"/><LinearDoubleKeyFrame KeyTime="1" Value="120"/>
        </DoubleAnimationUsingKeyFrames>
      </Storyboard>
    </Grid.Resources>
    <Border x:Name="Alpha" Width="80" Height="60" Opacity="0.55" Background="Cyan"/>
</Grid>)x";
    CHECK_TRUE(WriteFileUtf8(fixture.path / "ValueCurve.aeroproj",
        R"x({"format":"aeroproj-v2","projectName":"Value Curves","defaultRenderMode":"ui","startupXamlPath":"ui/MainHud.xaml"})x"));
    CHECK_TRUE(WriteFileUtf8(file, authored));
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.dpiScale = 2.0f;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(cfg);
    std::string error;
    if (!session.InitializeUI(&error) || !session.OpenProject(fixture.path, &error)) {
        std::cerr << error << '\n';
        return 1;
    }
    CHECK_TRUE(session.ApplyLayoutPreset("ui"));
    auto& host = session.AppHost();
    const auto shell = host.RootScriptObject();
    const auto step = [&] { for (int i = 0; i < 5; ++i) session.StepFrame(0.016f); };
    host.InjectResize(1429, 757);
    EditorCommandPayload open;
    open.assetPath = "ui/MainHud.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    step();
    const auto disk = ReadFileUtf8(file);
    const auto history = session.TransactionBus().UndoCount();
    auto& ctrl = session.XamlController();
    const auto xamlBefore = ctrl.SourceText();
    CHECK_TRUE(xamlBefore.find(authored) != std::string::npos);
    const float dpi = host.WindowHost().DpiScale();
    const auto bounds = [&](aero::VisualNodeId id) {
        return aero::Rect{host.World().GetLayoutRectScalar(id,Q::ViewportX),host.World().GetLayoutRectScalar(id,Q::ViewportY),
            host.World().GetLayoutRectScalar(id,Q::ViewportWidth),host.World().GetLayoutRectScalar(id,Q::ViewportHeight)};
    };
    const auto click = [&](aero::VisualNodeId id) {
        const auto r = bounds(id);
        if (!id.IsValid() || r.width < 1.f || r.height < 1.f) return false;
        host.InjectClick((r.x + r.width * .5f) * dpi, (r.y + r.height * .5f) * dpi);
        step();
        return true;
    };
    const auto clickNamed = [&](const char* n) { return click(host.FindVisualByOwnerName(n)); };
    const auto member = [&](const char* key) {
        aero::UnifiedValue u{};
        (void)host.ReadScriptMember(shell, key, u);
        return u;
    };
    const auto is = [&](const char* key) { bool val = false; return member(key).tryGetBool(val) && val; };
    const auto num = [&](const char* key) { float val = -999.f; (void)member(key).tryGetFloat(val); return val; };
    const auto integer = [&](const char* key) { std::int64_t val=-999; (void)member(key).tryGetInt64(val); return val; };
    const auto invokeFloat = [&](const char* n, std::vector<aero::UnifiedValue> args) {
        aero::UnifiedValue u{};
        float val = -999.f;
        if (host.InvokeScriptMethod(shell, n, args, &u)) (void)u.tryGetFloat(val);
        return val;
    };
    const auto markers = [&] {
        aero::UnifiedValue u{};
        std::int64_t val = -999;
        if (host.InvokeScriptMethod(shell, "XamlValueCurveMarkerCount", {}, &u)) (void)u.tryGetInt64(val);
        return val;
    };
    CHECK_TRUE(click(ResolveScriptElementVisualNode(host, shell, "_btnXamlModeAnimate")) &&
               clickNamed("XamlStoryboardChoice0") && clickNamed("XamlTimelineFit"));
    const auto board = integer("_sbTimelineBoardId");
    CHECK_TRUE(board >= 0 && integer("_sbTimelineStateId") == -1);
    const auto surf = host.FindVisualByOwnerName("XamlKeyframeSurface");
    CHECK_TRUE(surf.IsValid());
    const auto surface = bounds(surf);
    CHECK_TRUE(surface.width > 300.f && surface.height > 70.f);
    const auto x = [&](float t) {
        return (surface.x + invokeFloat("SecToDopeX", {aero::FloatValue{t},aero::FloatValue{surface.width}})) * dpi;
    };
    const auto left = [&](int track) {
        const float y = invokeFloat("StoryboardRowTop", {aero::UnifiedValue{static_cast<std::int64_t>(track)}});
        host.InjectClick((surface.x + 44.f) * dpi, (surface.y + y + 10.f) * dpi);
        step();
    };
    left(0);
    const auto track = integer("_sbSelectedTrackIdx");
    const auto key = integer("_sbSelectedKeyIdx");
    const auto time = num("_xamlSbPlayheadSec");
    const auto zoom = num("_sbViewZoom");
    CHECK_TRUE(track == 0 && clickNamed("XamlValueCurvesTab") && is("_xamlValueCurvesOn") && markers() == 2);
    CHECK_TRUE(integer("_sbTimelineBoardId") == board && integer("_sbSelectedTrackIdx") == track &&
        integer("_sbSelectedKeyIdx") == key && num("_xamlSbPlayheadSec") == time && num("_sbViewZoom") == zoom);

    // Press and drag in the true-value plot. At t=0.5 the authored quadratic
    // must give 0.35, not the linear midpoint 0.50 or the old audition value.
    const float y = (surface.y + 45.f) * dpi;
    host.InjectPointerButton(x(0.35f), y, aero::PointerButton::Left, true);
    step();
    host.InjectPointerMove(x(0.5f), y);
    step();
    host.InjectPointerButton(x(0.5f), y, aero::PointerButton::Left, false);
    step();
    CHECK_TRUE(std::abs(num("_xamlSbPlayheadSec") - 0.5f) < 0.008f &&
        is("_xamlValueCurveHasValue") && std::abs(num("_xamlValueCurveLastValue") - 0.35f) < 0.008f);
    const auto alpha = host.FindVisualByOwnerName("Alpha");
    CHECK_TRUE(alpha.IsValid() && std::abs(aero::VisualAnimationEngine::ReadCurrentScalarProp(
        host.World(), alpha, aero::VisualAnimProp::Opacity) - 0.35f) < 0.008f);

    // Marker hit uses the painted time/value coordinates, not nearest lane.
    const float markerY = (surface.y + invokeFloat("XamlValueCurveY", {aero::FloatValue{.8f}})) * dpi;
    host.InjectClick(x(1.f), markerY);
    step();
    CHECK_TRUE(integer("_sbSelectedKeyIdx") == 1 && std::abs(num("_xamlSbPlayheadSec") - 1.f) < 0.002f);
    // Delete in the graph is deliberately not a retime/delete gesture.
    host.InjectKey(aero::KeyCode::Delete, true);
    host.InjectKey(aero::KeyCode::Delete, false);
    step();
    CHECK_TRUE(!is("_timingTrackDraftDirty"));
    CHECK_TRUE(clickNamed("XamlTracksTab") && !is("_xamlValueCurvesOn") &&
        integer("_sbSelectedTrackIdx") == 0 && integer("_sbSelectedKeyIdx") == 1 &&
        std::abs(num("_xamlSbPlayheadSec") - 1.f) < 0.002f);
    CHECK_TRUE(clickNamed("XamlValueCurvesTab") && markers() == 2);
    left(1);
    CHECK_TRUE(integer("_sbSelectedTrackIdx") == 1 && markers() == 0);
    left(0);
    CHECK_TRUE(markers() == 2 && clickNamed("XamlTimelineFit"));

    CHECK_TRUE(!is("_timingTrackDraftDirty") && session.TransactionBus().UndoCount() == history &&
               ctrl.SourceText() == xamlBefore && ReadFileUtf8(file) == disk);
    const auto interpolationIsOpen = [&] {
        auto popup = member("_timingEditPopup");
        const auto* obj = std::get_if<aero::ObjectRef>(&popup);
        aero::UnifiedValue result{};
        bool on = false;
        return obj && host.InvokeScriptMethod(*obj, "get_IsOpen", {}, &result) && result.tryGetBool(on) && on;
    };
    CHECK_TRUE(clickNamed("XamlTimelineInterpolation") && interpolationIsOpen());
    std::string token;
    CHECK_TRUE(ReadHostStringMember(host, shell, "_timingEditToken", token) && !token.empty());
    CHECK_TRUE(clickNamed("XamlTimelineInterpolation") && !interpolationIsOpen());
    CHECK_TRUE(clickNamed("XamlTimelineInterpolation") && interpolationIsOpen());
    CHECK_TRUE(ctrl.SourceText() == xamlBefore && session.TransactionBus().UndoCount() == history);
    std::cout << "[PASS] mounted opacity graph, native 0.35 scrub and actual Stage, cross-mode key/track/time, unsupported Width, no authoring\n";
    return 0;
}
