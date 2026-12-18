// Sample the actual mounted stage. Static markup or command success alone
// cannot tell whether a state change played, jumped, or hit another template.
int TestXamlStateTransitions() {
    using namespace aero_studio;
    using Prop = aero::VisualAnimProp;
    const ScopedTempDir project("xaml_state_transitions");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition", project.path,
        std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    const auto path = project.path / "ui/States.xaml";
    CHECK_TRUE(detail::WriteFileUtf8(path, R"X(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
 xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
 <Grid.Resources>
  <ControlTemplate x:Key="First" TargetType="Button">
   <Border x:Name="PART_Panel" Width="60" Height="24" Opacity="0.1">
    <VisualStateManager.VisualStateGroups>
     <VisualStateGroup x:Name="CommonStates">
      <VisualState x:Name="MouseOver"><Storyboard>
       <DoubleAnimation Storyboard.TargetName="PART_Panel" Storyboard.TargetProperty="Opacity" To="0.3" Duration="0"/>
      </Storyboard></VisualState>
     </VisualStateGroup>
    </VisualStateManager.VisualStateGroups>
   </Border>
  </ControlTemplate>
  <ControlTemplate x:Key="Second" TargetType="Button">
   <Border x:Name="PART_Panel" Width="{TemplateBinding Width}" Height="24" Opacity="0.2">
    <VisualStateManager.VisualStateGroups>
     <VisualStateGroup x:Name="CommonStates">
      <VisualStateGroup.Transitions>
       <VisualTransition To="MouseOver" GeneratedDuration="0:0:0.1"/>
       <VisualTransition From="Normal" To="MouseOver" GeneratedDuration="0:0:1"/>
       <VisualTransition From="MouseOver" To="Pressed"><Storyboard>
        <DoubleAnimation Storyboard.TargetName="PART_Panel" Storyboard.TargetProperty="Opacity" From="0.8" To="0.4" Duration="0:0:1"/>
        <DoubleAnimation Storyboard.TargetName="PART_Panel" Storyboard.TargetProperty="TranslateX" From="0" To="32" Duration="0:0:1">
         <DoubleAnimation.EasingFunction>
          <CubicEase EasingMode="EaseOut"/>
         </DoubleAnimation.EasingFunction>
        </DoubleAnimation>
       </Storyboard></VisualTransition>
      </VisualStateGroup.Transitions>
      <VisualState x:Name="Normal"/>
      <VisualState x:Name="MouseOver"><Storyboard>
       <DoubleAnimationUsingKeyFrames Storyboard.TargetName="PART_Panel" Storyboard.TargetProperty="Opacity">
        <LinearDoubleKeyFrame KeyTime="0" Value="0.8"/>
       </DoubleAnimationUsingKeyFrames>
      </Storyboard></VisualState>
      <VisualState x:Name="Pressed"><Storyboard>
       <DoubleAnimation Storyboard.TargetName="PART_Panel" Storyboard.TargetProperty="Opacity" To="0.4" Duration="0"/>
       <DoubleAnimation Storyboard.TargetName="PART_Panel" Storyboard.TargetProperty="TranslateX" To="32" Duration="0"/>
      </Storyboard></VisualState>
      <VisualState x:Name="Slide"><Storyboard>
       <DoubleAnimationUsingKeyFrames Storyboard.TargetName="PART_Panel" Storyboard.TargetProperty="TranslateX">
        <LinearDoubleKeyFrame KeyTime="0" Value="0"/>
        <LinearDoubleKeyFrame KeyTime="0:0:0.5" Value="12"/>
        <LinearDoubleKeyFrame KeyTime="0:0:1" Value="40"/>
       </DoubleAnimationUsingKeyFrames>
      </Storyboard></VisualState>
     </VisualStateGroup>
    </VisualStateManager.VisualStateGroups>
   </Border>
  </ControlTemplate>
 </Grid.Resources>
 <Button x:Name="One" Template="{StaticResource First}"/>
 <Button x:Name="Two" Width="90" Template="{StaticResource Second}"/>
</Grid>)X"));

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.autoSpawnEngineDaemon = false;
    StudioWorkbenchSession session(cfg);
    std::string err;
    CHECK_TRUE(session.InitializeUI(&err));
    CHECK_TRUE(session.OpenProject(project.path, &err));
    EditorCommandPayload tab{};
    tab.assetPath = "ui/States.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", tab));
    const auto& dom = session.XamlController().Dom();
    const auto authored = dom.SourceText();
    const auto history = session.TransactionBus().UndoCount();
    const auto enter = [&](const char* button) {
        const auto id = XamlTemplateAndResourceService::ResolveAuthoredTemplate(dom, dom.FindElementByName(button), false);
        EditorCommandPayload p{};
        p.SetExtraInt("elementId", id);
        return id >= 0 && session.ExecuteCommand("xaml_enter_template_scope", p);
    };
    const auto select = [&](std::string state, bool snap = false, bool rec = false) {
        EditorCommandPayload p{};
        p.textPayload = std::move(state);
        p.SetExtraString("groupName", "CommonStates");
        p.SetExtraString("composeGroups", "1");
        p.SetExtraString("snapInstant", snap ? "1" : "0");
        p.SetExtraString("recording", rec ? "1" : "0");
        return session.ExecuteCommand("xaml_vsm_preview_state", p);
    };
    const auto sample = [&](float expected, Prop prop = Prop::Opacity) {
        auto& app = session.AppHost();
        const auto canvas = detail::ResolveScriptElementVisualNode(app, app.RootScriptObject(), "XamlLiveCanvasHost");
        const auto* host = app.World().GetNode(canvas);
        if (!host || host->children.empty()) return false;
        const auto value = aero::VisualAnimationEngine::ReadCurrentScalarProp(app.World(), host->children.front(), prop);
        if (std::abs(value - expected) < 0.015f) return true;
        std::cerr << "stage property " << static_cast<int>(prop) << ": got " << value << ", expected " << expected << '\n';
        return false;
    };
    const auto step = [&](int count) {
        for (int i = 0; i < count; ++i) session.StepFrame(0.05f);
    };
    const auto halfSecond = [&]() { step(10); };
    CHECK_TRUE(enter("Two") && sample(0.2f) && sample(90.f, Prop::Width));
    CHECK_TRUE(select("MouseOver") && sample(0.2f));
    halfSecond();
    CHECK_TRUE(sample(0.5f));
    halfSecond();
    CHECK_TRUE(sample(0.8f));
    CHECK_TRUE(select("Pressed"));
    // Same transition and duration. Omitted easing is linear; the authored
    // cubic stays curved. Verify two interior times, not only the endpoints.
    step(5);
    CHECK_TRUE(sample(0.7f) && sample(18.5f, Prop::TranslateX));
    step(5);
    CHECK_TRUE(sample(0.6f) && sample(28.f, Prop::TranslateX));
    halfSecond();
    CHECK_TRUE(sample(0.4f) && sample(32.f, Prop::TranslateX));
    CHECK_TRUE(select("Slide"));
    halfSecond();
    CHECK_TRUE(sample(12.f, Prop::TranslateX));
    CHECK_TRUE(select("Base") && sample(0.2f) && sample(0.f, Prop::TranslateX));
    halfSecond();
    CHECK_TRUE(sample(0.f, Prop::TranslateX));
    CHECK_TRUE(select("MouseOver", true) && sample(0.8f));
    CHECK_TRUE(select("Base") && select("MouseOver", false, true) && sample(0.8f));
    CHECK_TRUE(select("Base") && select("MouseOver") && sample(0.2f));
    CHECK_TRUE(enter("One") && sample(0.1f));
    CHECK_TRUE(select("MouseOver") && sample(0.3f));
    halfSecond();
    CHECK_TRUE(sample(0.3f));
    CHECK_TRUE(authored == dom.SourceText() && authored == detail::ReadFileUtf8(path));
    CHECK_TRUE(session.TransactionBus().UndoCount() == history);
    return 0;
}
