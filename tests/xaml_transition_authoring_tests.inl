// Author from the real timing dialog, then sample both the mounted design
// preview and the compiled standalone runtime. Preserve exact nearby source.
int TestXamlTransitionAuthoring() {
    using namespace aero_studio;
    using Prop = aero::VisualAnimProp;
    const ScopedTempDir project("xaml_timing_authoring");
    std::error_code ec;
    const auto sourceProject = std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition";
    std::filesystem::copy(sourceProject, project.path, std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    const auto file = project.path / "ui/TimingProbe.xaml";
    CHECK_TRUE(detail::WriteFileUtf8(file, R"X(<Window x:Class="CWave.TimingProbe" Width="420" Height="250"
 xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
 <Grid>
  <Grid.Resources>
   <ControlTemplate x:Key="First" TargetType="Button">
    <Border x:Name="OtherPart" Opacity="0.1">
     <VisualStateManager.VisualStateGroups><VisualStateGroup x:Name="CommonStates">
      <VisualStateGroup.Transitions><VisualTransition From="Normal" To="MouseOver" GeneratedDuration="0:0:0.123"/></VisualStateGroup.Transitions>
      <VisualState x:Name="Normal"/><VisualState x:Name="MouseOver"/>
     </VisualStateGroup></VisualStateManager.VisualStateGroups>
    </Border>
   </ControlTemplate>
   <ControlTemplate x:Key="Second" TargetType="Button">
    <Border x:Name="PART_Probe" Width="70" Height="24" Opacity="0.2" Background="Cyan">
     <VisualStateManager.VisualStateGroups>
      <VisualStateGroup x:Name="CommonStates">
       <VisualStateGroup.Transitions>
        <VisualTransition To="MouseOver" GeneratedDuration="0:0:0.1"/>
        <VisualTransition From="Normal" To="MouseOver" GeneratedDuration="0:0:1.000"><!-- Keep exact-pair comment --></VisualTransition>
        <VisualTransition From="MouseOver" To="Pressed"><Storyboard><DoubleAnimation Storyboard.TargetName="PART_Probe" Storyboard.TargetProperty="Opacity" From="0.8" To="0.4" Duration="0:0:1"/></Storyboard></VisualTransition>
       </VisualStateGroup.Transitions>
       <VisualState x:Name="Normal"/>
       <VisualState x:Name="MouseOver"><Storyboard>
        <DoubleAnimation Storyboard.TargetName="PART_Probe" Storyboard.TargetProperty="Opacity" To="0.8" Duration="0"/>
       </Storyboard></VisualState>
       <VisualState x:Name="Pressed"><Storyboard>
        <DoubleAnimation Storyboard.TargetName="PART_Probe" Storyboard.TargetProperty="Opacity" To="0.4" Duration="0"/>
       </Storyboard></VisualState>
       <VisualState x:Name="Slide"><Storyboard>
        <DoubleAnimationUsingKeyFrames Storyboard.TargetName="PART_Probe" Storyboard.TargetProperty="TranslateX">
         <LinearDoubleKeyFrame KeyTime="0" Value="0"/>
         <LinearDoubleKeyFrame KeyTime="0:0:1.000" Value="40"/>
         <SplineDoubleKeyFrame KeyTime="0:0:1.487" Value="50" KeySpline="0.13,0.77,0.31,0.92"/>
        </DoubleAnimationUsingKeyFrames>
       </Storyboard></VisualState>
      </VisualStateGroup>
     </VisualStateManager.VisualStateGroups>
    </Border>
   </ControlTemplate>
  </Grid.Resources>
  <StackPanel Orientation="Horizontal">
   <Button x:Name="One" Width="80" Template="{StaticResource First}"/>
   <Button x:Name="Two" Width="90" Template="{StaticResource Second}"/>
  </StackPanel>
 </Grid>
</Window>)X"));
    CHECK_TRUE(detail::WriteFileUtf8(project.path / "ui/TimingProbe.rs", R"RS(module CWave;
import Aero.UI;
public partial class TimingProbe : Window {
    public TimingProbe() { this.InitializeComponent(); }
    public void TimingPlayMouseOver() {
        VisualStateManager.GoToState(this.Two, "Normal", false);
        VisualStateManager.GoToState(this.Two, "MouseOver", true);
    }
    public void TimingPlaySlide() {
        VisualStateManager.GoToState(this.Two, "Normal", false);
        VisualStateManager.GoToState(this.Two, "Slide", false);
    }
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
    open.assetPath = "ui/TimingProbe.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    auto& controller = session.XamlController();
    const auto original = controller.SourceText();
    const auto originalDisk = detail::ReadFileUtf8(file);
    const auto history = session.TransactionBus().UndoCount();
    const auto scoped = XamlTemplateAndResourceService::ResolveAuthoredTemplate(
        controller.Dom(), controller.Dom().FindElementByName("Two"), false);
    CHECK_TRUE(scoped >= 0);
    EditorCommandPayload scope{};
    scope.SetExtraInt("elementId", scoped);
    CHECK_TRUE(session.ExecuteCommand("xaml_enter_template_scope", scope));
    auto& host = session.AppHost();
    const auto shell = host.RootScriptObject();
    const auto frame = [&] { session.StepFrame(0.016f); };
    const auto click = [&](const char* name) {
        aero::UnifiedValue result{};
        if (!host.ReadScriptMember(shell, name, result)) return false;
        const auto* object = std::get_if<aero::ObjectRef>(&result);
        return object && host.InvokeScriptMethod(*object, "PerformClick", {}, nullptr);
    };
    const auto text = [&](const char* name, std::string_view value) {
        aero::UnifiedValue result{};
        if (!host.ReadScriptMember(shell, name, result)) return false;
        const auto* object = std::get_if<aero::ObjectRef>(&result);
        return object && host.InvokeScriptMethod(*object, "set_Text", {aero::StringValue{value}}, nullptr);
    };
    const auto token = [&] {
        std::string value;
        (void)detail::ReadHostStringMember(host, shell, "_timingEditToken", value);
        return value;
    };
    const auto setCurve = [&](std::string_view curve) {
        return host.InvokeScriptMethod(shell, "SetXamlTimingCurve", {aero::StringValue{curve}}, nullptr);
    };
    // Exercise actual mounted navigator buttons, not the timing mailbox only.
    // First/Same name template must not leak its CommonStates into this list.
    host.InjectResize(1720, 1320);
    CHECK_TRUE(host.InvokeScriptMethod(shell, "SetXamlWorkspaceMode", {aero::StringValue{std::string_view{"Animate"}}}, nullptr));
    CHECK_TRUE(host.InvokeScriptMethod(shell, "ShowXamlAnimationNavigator", {aero::UnifiedValue{true}}, nullptr));
    frame();
    frame();
    aero::UnifiedValue rowCount{};
    std::int64_t rows = 0;
    CHECK_TRUE(host.ReadScriptMember(shell, "_xamlExactTransitionCount", rowCount) &&
               rowCount.tryGetInt64(rows) && rows == 3);
    const auto clickRow = [&](std::string_view name) {
        aero::UnifiedValue body{}, found{}, handleValue{};
        aero::NativeHandle handle{};
        if (!host.ReadScriptMember(shell, "_xamlStatesBody", body)) return false;
        const auto* bodyObj = std::get_if<aero::ObjectRef>(&body);
        if (!bodyObj || !host.InvokeScriptMethod(*bodyObj, "FindName", {aero::StringValue{name}}, &found)) {
            std::cerr << "[transition button FindName failed] " << name << '\n';
            return false;
        }
        const auto* foundObj = std::get_if<aero::ObjectRef>(&found);
        if (!foundObj || !foundObj->valid() || !host.ReadScriptMember(*foundObj, "__nativeHandle", handleValue) ||
            !handleValue.tryGetNativeHandle(handle)) {
            std::cerr << "[transition button handle unavailable] " << name << '\n';
            return false;
        }
        const auto button = host.World().ResolveHandle(handle);
        if (!button.IsValid()) return false;
        const auto scrollId = detail::ResolveScriptElementVisualNode(host, shell, "_xamlStatesScroll");
        using Q = aero::VisualLayoutRectQuery;
        const auto rect = [&](Q q) { return host.World().GetLayoutRectScalar(button,q); };
        const auto scroll = [&](Q q) { return host.World().GetLayoutRectScalar(scrollId,q); };
        if (rect(Q::ViewportWidth) <= 0.f || rect(Q::ViewportHeight) <= 0.f) {
            std::cerr << "[transition button has no viewport rect] " << name << '\n';
            return false;
        }
        if (scrollId.IsValid() && (rect(Q::ViewportY) < scroll(Q::ViewportY) ||
            rect(Q::ViewportY) + rect(Q::ViewportHeight) > scroll(Q::ViewportY) + scroll(Q::ViewportHeight))) {
            aero::UnifiedValue scrollObjVal{}, vertical{};
            if (!host.ReadScriptMember(shell, "_xamlStatesScroll", scrollObjVal)) return false;
            const auto* scrollObj = std::get_if<aero::ObjectRef>(&scrollObjVal);
            float offset = 0.f;
            if (!scrollObj || !host.InvokeScriptMethod(*scrollObj, "get_VerticalOffset", {}, &vertical) ||
                !vertical.tryGetFloat(offset)) return false;
            if (!host.InvokeScriptMethod(*scrollObj, "ScrollToVerticalOffset",
                {aero::FloatValue{offset + rect(Q::ViewportY) - scroll(Q::ViewportY) - 30.f}}, nullptr)) return false;
            frame();
        }
        host.InjectClick(rect(Q::ViewportX) + rect(Q::ViewportWidth) * 0.5f,
                         rect(Q::ViewportY) + rect(Q::ViewportHeight) * 0.5f, aero::PointerButton::Left);
        frame();
        return true;
    };
    std::string targetBefore;
    (void)detail::ReadHostStringMember(host, shell, "_xamlAnimationTarget", targetBefore);
    CHECK_TRUE(clickRow("XamlExactTransitionSource2"));
    aero::UnifiedValue splitMode{}, recording{};
    std::int64_t mode = -1;
    bool rec = true;
    CHECK_TRUE(host.InvokeScriptMethod(shell, "GetXamlSplitViewMode", {}, &splitMode) &&
               splitMode.tryGetInt64(mode) && mode == 2);
    const auto sourceOffset = original.find(R"(<VisualTransition From="MouseOver" To="Pressed"><Storyboard>)");
    CHECK_TRUE(sourceOffset != std::string::npos);
    aero::UnifiedValue caret{};
    std::int64_t line = 0;
    CHECK_TRUE(host.InvokeScriptMethod(shell, "GetXamlCaretLine1Based", {}, &caret) &&
               caret.tryGetInt64(line) &&
               line == 1 + std::count(original.begin(), original.begin() + sourceOffset, '\n'));
    std::string targetAfter;
    CHECK_TRUE(detail::ReadHostStringMember(host, shell, "_xamlAnimationTarget", targetAfter) &&
               targetAfter == targetBefore && host.ReadScriptMember(shell, "_xamlVsmRecording", recording) &&
               recording.tryGetBool(rec) && !rec);
    CHECK_TRUE(controller.SourceText() == original && session.TransactionBus().UndoCount() == history);
    CHECK_TRUE(host.InvokeScriptMethod(shell, "SetXamlSplitViewMode", {aero::UnifiedValue{std::int64_t{0}}}, nullptr));
    frame();
    // Row 0 is wild-card, 1 is exact Normal -> MouseOver, 2 owns a custom Storyboard.
    CHECK_TRUE(clickRow("XamlExactTransition0"));
    const auto wildcardToken = token();
    CHECK_TRUE(!wildcardToken.empty());
    aero::UnifiedValue dialog{};
    CHECK_TRUE(host.ReadScriptMember(shell, "_timingEditPopup", dialog));
    const auto* pop = std::get_if<aero::ObjectRef>(&dialog);
    CHECK_TRUE(pop && host.InvokeScriptMethod(*pop, "set_IsOpen", {aero::UnifiedValue{false}}, nullptr));
    frame();
    CHECK_TRUE(clickRow("XamlExactTransition1"));
    CHECK_TRUE(!token().empty() && token() != wildcardToken);
    frame();
    const auto stale = token();
    CHECK_TRUE(!stale.empty() && setCurve("QuadraticEase") && click("_timingModeButton"));
    CHECK_TRUE(click("_timingApplyButton"));
    frame();
    const auto transitionEdited = controller.SourceText();
    CHECK_TRUE(transitionEdited != original && session.TransactionBus().UndoCount() == history + 1u);
    CHECK_TRUE(transitionEdited.find(R"(GeneratedDuration="0:0:1.000")") != std::string::npos);
    CHECK_TRUE(transitionEdited.find("<!-- Keep exact-pair comment -->") != std::string::npos);
    CHECK_TRUE(transitionEdited.find(R"(<QuadraticEase EasingMode="EaseIn"/>)") != std::string::npos);
    CHECK_TRUE(transitionEdited.find(R"(<VisualTransition To="MouseOver" GeneratedDuration="0:0:0.1"/>)") != std::string::npos);
    CHECK_TRUE(transitionEdited.find(R"(<VisualTransition From="Normal" To="MouseOver" GeneratedDuration="0:0:0.123"/>)") != std::string::npos);
    const std::string custom = R"(<VisualTransition From="MouseOver" To="Pressed"><Storyboard><DoubleAnimation Storyboard.TargetName="PART_Probe" Storyboard.TargetProperty="Opacity" From="0.8" To="0.4" Duration="0:0:1"/></Storyboard></VisualTransition>)";
    CHECK_TRUE(transitionEdited.find(custom) != std::string::npos);
    EditorCommandPayload staleEdit{};
    staleEdit.SetExtraString("timingKind", "transition");
    staleEdit.SetExtraString("groupName", "CommonStates");
    staleEdit.SetExtraString("from", "Normal");
    staleEdit.SetExtraString("to", "MouseOver");
    // The request is for the real row identity, not an accidental mismatch
    // with the legacy name-only dialog payload.
    aero::UnifiedValue exactRow{};
    std::int64_t exactId = -1;
    CHECK_TRUE(host.ReadScriptMember(shell, "_timingExactRowId", exactRow) &&
               exactRow.tryGetInt64(exactId) && exactId >= 0);
    const auto* staleRow = controller.Dom().GetElement(static_cast<std::int32_t>(exactId));
    CHECK_TRUE(staleRow && staleRow->localName == "VisualTransition");
    const auto* staleParent = controller.Dom().GetElement(staleRow->parentId);
    CHECK_TRUE(staleParent && staleParent->localName == "VisualStateGroup.Transitions");
    staleEdit.SetExtraString("groupId", std::to_string(staleParent->parentId));
    staleEdit.SetExtraString("transitionId", std::to_string(exactId));
    staleEdit.SetExtraString("timingToken", stale);
    staleEdit.SetExtraString("curve", "Linear");
    staleEdit.SetExtraString("easeMode", "EaseOut");
    staleEdit.SetExtraString("duration", "3");
    CHECK_TRUE(!session.ExecuteCommand("xaml_timing_apply", staleEdit));
    // Adding an already-authored state cannot overwrite its pair. Removing
    // the state cannot silently erase a custom transition Storyboard.
    EditorCommandPayload duplicateState{};
    duplicateState.SetExtraString("groupName", "CommonStates");
    duplicateState.SetExtraString("transitionSec", "0.02");
    duplicateState.textPayload = "MouseOver";
    (void)session.ExecuteCommand("xaml_vsm_add_state", duplicateState);
    CHECK_TRUE(!session.ExecuteCommand("xaml_vsm_remove_state", duplicateState));
    CHECK_TRUE(controller.SourceText() == transitionEdited && session.TransactionBus().UndoCount() == history + 1u);


    const auto selectState = [&](const char* state) {
        EditorCommandPayload p{};
        p.textPayload = state;
        p.SetExtraString("groupName", "CommonStates");
        p.SetExtraString("snapInstant", "0");
        return session.ExecuteCommand("xaml_vsm_preview_state", p);
    };
    const auto stageValue = [&](Prop property, float expected) {
        const auto id = detail::ResolveScriptElementVisualNode(host, shell, "XamlLiveCanvasHost");
        const auto* holder = host.World().GetNode(id);
        if (!holder || holder->children.empty()) return false;
        const auto actual = aero::VisualAnimationEngine::ReadCurrentScalarProp(host.World(), holder->children.front(), property);
        if (std::abs(actual - expected) < 0.04f) return true;
        std::cerr << "timing preview: expected " << expected << ", got " << actual << '\n';
        return false;
    };
    const auto half = [&] { for (int i = 0; i < 10; ++i) session.StepFrame(0.05f); };
    CHECK_TRUE(selectState("Base") && selectState("MouseOver"));
    half();
    CHECK_TRUE(stageValue(Prop::Opacity, 0.35f));
    half();
    CHECK_TRUE(stageValue(Prop::Opacity, 0.8f));

    EditorCommandPayload key{};
    key.SetExtraString("timingKind", "key");
    key.SetExtraString("storyboard", "Slide");
    key.SetExtraString("target", "PART_Probe");
    key.SetExtraString("property", "TranslateX");
    key.SetExtraString("keySeconds", "1.000");
    key.SetExtraString("curve", "CubicEase");
    key.SetExtraString("easeMode", "EaseIn");
    CHECK_TRUE(click("_btnTimingPair"));
    CHECK_TRUE(session.ExecuteCommand("xaml_timing_read", key));
    key.SetExtraString("timingToken", token());
    CHECK_TRUE(!token().empty() && session.ExecuteCommand("xaml_timing_apply", key));
    const auto edited = controller.SourceText();
    const std::string untouchedSpline = R"(<SplineDoubleKeyFrame KeyTime="0:0:1.487" Value="50" KeySpline="0.13,0.77,0.31,0.92"/>)";
    CHECK_TRUE(edited.find(untouchedSpline) != std::string::npos && edited.find(custom) != std::string::npos);
    CHECK_TRUE(edited.find(R"(<EasingDoubleKeyFrame KeyTime="0:0:1.000" Value="40">)") != std::string::npos);
    CHECK_TRUE(edited.find(R"(<CubicEase EasingMode="EaseIn"/>)") != std::string::npos);
    CHECK_TRUE(detail::ReadFileUtf8(file) == originalDisk);
    CHECK_TRUE(session.TransactionBus().UndoCount() == history + 2u);

    CHECK_TRUE(selectState("Base") && selectState("Slide"));
    half();
    CHECK_TRUE(stageValue(Prop::TranslateX, 5.0f));
    CHECK_TRUE(session.ExecuteCommand("undo") && controller.SourceText() == transitionEdited);
    CHECK_TRUE(session.ExecuteCommand("undo") && controller.SourceText() == original);
    CHECK_TRUE(session.ExecuteCommand("redo") && session.ExecuteCommand("redo") && controller.SourceText() == edited);

    // Default (blank-to-blank) is independent of the wildcard-To and exact
    // pairs. Source-only interpolation is inspectable but never overwritten.
    CHECK_TRUE(click("_btnTimingPair"));
    EditorCommandPayload fallback{};
    fallback.SetExtraString("timingKind", "transition");
    fallback.SetExtraString("groupName", "CommonStates");
    fallback.SetExtraString("curve", "Linear");
    fallback.SetExtraString("easeMode", "EaseOut");
    fallback.SetExtraString("duration", "0.187");
    CHECK_TRUE(session.ExecuteCommand("xaml_timing_read", fallback));
    fallback.SetExtraString("timingToken", token());
    CHECK_TRUE(!token().empty() && session.ExecuteCommand("xaml_timing_apply", fallback));
    CHECK_TRUE(controller.SourceText().find(R"(<VisualTransition GeneratedDuration="0:0:0.187"/>)") != std::string::npos);
    CHECK_TRUE(session.ExecuteCommand("undo") && controller.SourceText() == edited);
    CHECK_TRUE(click("_btnTimingPair"));
    key.SetExtraString("keySeconds", "1.487");
    CHECK_TRUE(session.ExecuteCommand("xaml_timing_read", key));
    key.SetExtraString("timingToken", token());
    CHECK_TRUE(!token().empty() && !session.ExecuteCommand("xaml_timing_apply", key));
    CHECK_TRUE(controller.SourceText() == edited);

    // Compile the actual edited document through Standalone Play; test the
    // same function/mode in the SDK emitter rather than only RuntimeXaml.
    EditorCommandPayload save{};
    save.xamlPayload = edited;
    CHECK_TRUE(session.ExecuteCommand("save_xaml", save));
    CHECK_TRUE(session.ExecuteCommand("play"));
    auto* runtime = session.UiPreviewRunner().SandboxUiHost();
    CHECK_TRUE(runtime);
    const auto root = runtime->RootScriptObject();
    const auto compiledValue = [&](Prop prop, float expected) {
        const auto node = runtime->FindVisualByOwnerName("PART_Probe");
        if (!node.IsValid()) return false;
        const auto actual = aero::VisualAnimationEngine::ReadCurrentScalarProp(runtime->World(), node, prop);
        if (std::abs(actual - expected) < 0.045f) return true;
        std::cerr << "compiled timing: expected " << expected << ", got " << actual << '\n';
        return false;
    };
    CHECK_TRUE(runtime->InvokeScriptMethod(root, "TimingPlayMouseOver", {}, nullptr));
    for (int i = 0; i < 10; ++i) session.UiPreviewRunner().StepSingleFrame(0.05f);
    CHECK_TRUE(compiledValue(Prop::Opacity, 0.35f));
    CHECK_TRUE(runtime->InvokeScriptMethod(root, "TimingPlaySlide", {}, nullptr));
    for (int i = 0; i < 10; ++i) session.UiPreviewRunner().StepSingleFrame(0.05f);
    CHECK_TRUE(compiledValue(Prop::TranslateX, 5.0f));
    CHECK_TRUE(session.ExecuteCommand("stop"));
    std::cout << "[PASS] Exact transition authoring and one-key easing in designer and compiled playback.\n";
    return 0;
}
