// Drive the mounted timeline's native wheel, scrub and drag handlers, then use
// its normal XAML commit action. View navigation never edits source or history.
int TestXamlStoryboardViewport() {
    using namespace aero_studio;
    const ScopedTempDir project("xaml_storyboard_viewport");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition", project.path,
        std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    const auto path = project.path / "ui/ViewportTimeline.xaml";
    const std::string source = R"X(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
 xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
 <Grid.Resources>
  <Storyboard x:Key="Normal_Transition">
   <DoubleAnimationUsingKeyFrames Storyboard.TargetName="Panel" Storyboard.TargetProperty="Opacity">
    <LinearDoubleKeyFrame KeyTime="0" Value="0"/>
    <LinearDoubleKeyFrame KeyTime="0:0:0.487" Value="0.2"/>
    <LinearDoubleKeyFrame KeyTime="0:0:0.488" Value="0.25"/>
    <LinearDoubleKeyFrame KeyTime="0:0:0.723" Value="0.4"/>
    <LinearDoubleKeyFrame KeyTime="0:0:4" Value="1"/>
   </DoubleAnimationUsingKeyFrames>
  </Storyboard>
 </Grid.Resources>
 <Border x:Name="Panel" Background="Red"/>
</Grid>)X";
    CHECK_TRUE(detail::WriteFileUtf8(path, source));
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error) && session.OpenProject(project.path, &error));
    CHECK_TRUE(session.ApplyLayoutPreset("ui"));
    EditorCommandPayload open{};
    open.assetPath = "ui/ViewportTimeline.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    auto& host = session.AppHost();
    host.InjectResize(1600u, 1024u);
    const auto step = [&] { session.StepFrame(0.0f); };
    step(); step();
    const auto root = host.RootScriptObject();
    CHECK_TRUE(root.valid());
    // Default XAML workspace mode is static "Design" (bottom animation dock collapsed).
    // Switch explicitly into "Animate" mode to verify timeline expansion and viewport interaction.
    CHECK_TRUE(host.InvokeScriptMethod(root, "SetXamlWorkspaceMode",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"Animate"}}}}, nullptr));
    step(); step();
    const auto canvas = detail::ResolveScriptElementVisualNode(host, root, "_xamlSbDopeCanvas");
    CHECK_TRUE(canvas.IsValid());
    const auto measure = [&](aero::VisualLayoutRectQuery prop) {
        return host.World().GetLayoutRectScalar(canvas, prop);
    };
    const auto left = measure(aero::VisualLayoutRectQuery::ViewportX);
    const auto top = measure(aero::VisualLayoutRectQuery::ViewportY);
    const auto width = measure(aero::VisualLayoutRectQuery::ViewportWidth);
    const auto height = measure(aero::VisualLayoutRectQuery::ViewportHeight);
    CHECK_TRUE(width > 350.0f && height > 50.0f);
    const auto readFloat = [&](const char* member) {
        aero::UnifiedValue out{};
        float value = -100.0f;
        if (host.ReadScriptMember(root, member, out)) (void)out.tryGetFloat(value);
        return value;
    };
    const auto readInt = [&](const char* member) {
        aero::UnifiedValue out{};
        std::int64_t value = -1;
        if (host.ReadScriptMember(root, member, out)) (void)out.tryGetInt64(value);
        return value;
    };
    const auto readsBool = [&](const char* member, bool expected) {
        aero::UnifiedValue out{};
        bool value = !expected;
        return host.ReadScriptMember(root, member, out) && out.tryGetBool(value) && value == expected;
    };
    const auto approxTime = [](float a, float b) { return std::abs(a - b) <= 0.004f; };
    // Independent test oracle for the documented ruler inset and affine view.
    const auto pxAt = [&](float seconds) {
        return left + 154.0f + (seconds - readFloat("_sbViewStartSec")) *
            (width - 166.0f) * readFloat("_sbViewZoom") / 4.0f;
    };
    const auto ruler = top + 8.0f;
    const auto row = top + 33.0f;
    CHECK_TRUE(approxTime(readFloat("_xamlSbDurationSec"), 4.0f) && approxTime(readFloat("_sbViewZoom"), 1.0f));
    host.InjectClick(pxAt(0.723f), row);
    step();
    CHECK_TRUE(readInt("_sbSelectedTrackIdx") == 0 && readInt("_sbSelectedKeyIdx") == 3);
    host.InjectClick(pxAt(2.955f), ruler);
    step();
    CHECK_TRUE(approxTime(readFloat("_xamlSbPlayheadSec"), 2.955f) && readsBool("_xamlSbScrubPreviewActive", true));
    const auto history = session.TransactionBus().UndoCount();
    const auto redo = session.TransactionBus().RedoCount();
    const auto& controller = session.XamlController();
    const auto authored = controller.SourceText();
    const auto disk = detail::ReadFileUtf8(path);
    if (disk.empty()) {
        std::cerr << "Timeline fixture has no on-disk data after open: " << path
                  << " authored bytes=" << authored.size() << " fixture bytes=" << source.size() << '\n';
    }
    CHECK_TRUE(!disk.empty());
    const auto trackBefore = readInt("_sbSelectedTrackIdx");
    const auto keyBefore = readInt("_sbSelectedKeyIdx");
    CHECK_TRUE(trackBefore == 0 && keyBefore >= 0);
    const auto unchanged = [&] {
        const auto duration = readFloat("_xamlSbDurationSec");
        const auto playhead = readFloat("_xamlSbPlayheadSec");
        const auto selectedTrack = readInt("_sbSelectedTrackIdx");
        const auto selectedKey = readInt("_sbSelectedKeyIdx");
        const bool scrub = readsBool("_xamlSbScrubPreviewActive", true);
        const bool sameHistory = session.TransactionBus().UndoCount() == history && session.TransactionBus().RedoCount() == redo;
        const bool sameSource = controller.SourceText() == authored;
        const bool sameDisk = detail::ReadFileUtf8(path) == disk;
        const bool same = approxTime(duration, 4.0f) && approxTime(playhead, 2.955f) &&
            selectedTrack == trackBefore && selectedKey == keyBefore && scrub && sameHistory && sameSource && sameDisk;
        if (!same) {
            std::cerr << "Timeline model: duration=" << duration << " playhead=" << playhead
                      << " selection=" << selectedTrack << "," << selectedKey << " baseline="
                      << trackBefore << "," << keyBefore << " scrub=" << scrub << " history=" << sameHistory
                      << " source=" << sameSource << " disk=" << sameDisk << '\n';
        }
        return same;
    };

    const float anchorSec = 1.0f;
    const float anchorX = pxAt(anchorSec);
    host.InjectMouseWheel(anchorX, ruler, 0.0f, 120.0f);
    step();
    host.InjectMouseWheel(anchorX, row, 0.0f, -120.0f);
    step();
    CHECK_TRUE(unchanged() && approxTime(readFloat("_sbViewZoom"), 1.0f) && approxTime(readFloat("_sbViewStartSec"), 0.0f));
    CHECK_TRUE(host.InvokeScriptMethod(root, "SetXamlStoryboardPlayingState", {aero::UnifiedValue{true}}, nullptr));
    host.InjectMouseWheel(anchorX, ruler, 0.0f, 120.0f, aero::KeyMod_Ctrl);
    step();
    CHECK_TRUE(unchanged() && readsBool("_xamlSbPlaying", true));
    CHECK_TRUE(readFloat("_sbViewZoom") > 1.1f && readFloat("_sbViewStartSec") > 0.05f);
    CHECK_TRUE(std::abs(pxAt(anchorSec) - anchorX) < 0.1f);
    CHECK_TRUE(host.InvokeScriptMethod(root, "SetXamlStoryboardPlayingState", {aero::UnifiedValue{false}}, nullptr));

    const auto zoomStart = readFloat("_sbViewStartSec");
    host.InjectMouseWheel(anchorX, row, 0.0f, -120.0f, aero::KeyMod_Shift);
    step();
    CHECK_TRUE(unchanged() && readFloat("_sbViewStartSec") > zoomStart + 0.1f);
    const auto shiftStart = readFloat("_sbViewStartSec");
    host.InjectPointerButton(anchorX, row, aero::PointerButton::Middle, true);
    step();
    host.InjectPointerMove(anchorX + 29.0f, row);
    step();
    host.InjectPointerButton(anchorX + 29.0f, row, aero::PointerButton::Middle, false);
    step();
    CHECK_TRUE(unchanged() && readFloat("_sbViewStartSec") < shiftStart - 0.03f);
    CHECK_TRUE(host.InvokeScriptMethod(root, "FitStoryboardTimeView", {}, nullptr));
    CHECK_TRUE(unchanged() && approxTime(readFloat("_sbViewZoom"), 1.0f) && approxTime(readFloat("_sbViewStartSec"), 0.0f));

    const auto keysInSource = [&] {
        std::vector<float> times;
        const auto boards = XamlVsmAndStoryboardCodec::ParseStoryboardsFromDom(controller.Dom());
        for (const auto& board : boards) {
            if (board.name != "Normal_Transition" || board.tracks.size() != 1u) continue;
            const auto& track = board.tracks.front();
            for (const auto& key : track.keyFrames) times.push_back(track.beginTimeSec + key.timeSec);
        }
        return times;
    };
    const auto sameMillisecond = [](float a, float b) { return std::abs(a - b) < 0.0005f; };

    // Separate explicit commits: an ID-free bulk combine of inserting and
    // retiming is intentionally blocked to preserve authored easing nodes.
    host.InjectMouseWheel(anchorX, ruler, 0.0f, 120.0f, aero::KeyMod_Ctrl);
    step();
    host.InjectPointerButton(pxAt(0.723f) + 3.0f, row, aero::PointerButton::Left, true);
    step();
    host.InjectPointerMove(pxAt(1.173f) + 3.0f, row);
    step();
    host.InjectPointerButton(pxAt(1.173f) + 3.0f, row, aero::PointerButton::Left, false);
    step();
    CHECK_TRUE(controller.SourceText() == authored && session.TransactionBus().UndoCount() == history);
    CHECK_TRUE(host.InvokeScriptMethod(root, "CommitStoryboardToXamlDom", {}, nullptr));
    step();
    auto keys = keysInSource();
    CHECK_TRUE(keys.size() == 5u && sameMillisecond(keys[1], 0.487f) && sameMillisecond(keys[2], 0.488f) &&
        approxTime(keys[3], 1.173f) && sameMillisecond(keys[4], 4.0f));
    CHECK_TRUE(session.TransactionBus().UndoCount() == history + 1u);
    const auto retimed = controller.SourceText();
    CHECK_TRUE(readFloat("_sbViewZoom") > 1.1f);

    host.InjectClick(pxAt(1.347f), ruler);
    step();
    CHECK_TRUE(approxTime(readFloat("_xamlSbPlayheadSec"), 1.347f));
    CHECK_TRUE(host.InvokeScriptMethod(root, "InsertStoryboardKeyAtPlayhead", {}, nullptr));
    step();
    CHECK_TRUE(controller.SourceText() == retimed && session.TransactionBus().UndoCount() == history + 1u);
    CHECK_TRUE(host.InvokeScriptMethod(root, "CommitStoryboardToXamlDom", {}, nullptr));
    step();
    keys = keysInSource();
    CHECK_TRUE(keys.size() == 6u && sameMillisecond(keys[1], 0.487f) && sameMillisecond(keys[2], 0.488f) &&
        approxTime(keys[3], 1.173f) && approxTime(keys[4], 1.347f) && sameMillisecond(keys[5], 4.0f));
    CHECK_TRUE(controller.SourceText().find(R"(KeyTime="0:0:0.487" Value="0.2")") != std::string::npos);
    CHECK_TRUE(controller.SourceText().find(R"(KeyTime="0:0:0.488" Value="0.25")") != std::string::npos);
    CHECK_TRUE(session.TransactionBus().UndoCount() == history + 2u);
    CHECK_TRUE(session.ExecuteCommand("undo") && controller.SourceText() == retimed);
    CHECK_TRUE(session.ExecuteCommand("undo") && controller.SourceText() == authored);
    CHECK_TRUE(detail::ReadFileUtf8(path) == disk);
    std::cout << "[PASS] Worksheet zoom, pan, scrub and millisecond storyboard key edits.\n";
    return 0;
}
