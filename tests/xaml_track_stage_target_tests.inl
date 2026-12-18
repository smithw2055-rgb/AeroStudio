
int TestXamlTimelineTrackStageTarget() {
    using namespace aero_studio;
    using namespace aero_studio::detail;
    const ScopedTempDir fixture("xaml_track_stage_target");
    const auto file = fixture.path / "ui/MainHud.xaml";
    const auto external = fixture.path / "ui/Theme/Cards.xaml";
    std::filesystem::create_directories(external.parent_path());
    const std::string page = R"X(<!-- @aero-asset guid=5d07dd07-7ccb-436a-bf17-00f352ff8ece -->
<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
 xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" Width="440" Height="260">
 <Grid.Resources><ResourceDictionary><ResourceDictionary.MergedDictionaries>
  <ResourceDictionary Source="Theme/Cards.xaml"/>
 </ResourceDictionary.MergedDictionaries>
  <Storyboard x:Key="Anim.Intro">
   <DoubleAnimationUsingKeyFrames Storyboard.TargetName="Stats" Storyboard.TargetProperty="(UIElement.Opacity)">
    <LinearDoubleKeyFrame KeyTime="0" Value="0"/>
    <LinearDoubleKeyFrame KeyTime="0:0:1.6" Value="0"/>
    <EasingDoubleKeyFrame KeyTime="0:0:1.9" Value="1">
      <EasingDoubleKeyFrame.EasingFunction><CircleEase EasingMode="EaseInOut"/></EasingDoubleKeyFrame.EasingFunction>
    </EasingDoubleKeyFrame>
   </DoubleAnimationUsingKeyFrames>
   <DoubleAnimationUsingKeyFrames Storyboard.TargetName="Absent" Storyboard.TargetProperty="Opacity">
    <LinearDoubleKeyFrame KeyTime="0" Value=".2"/>
    <LinearDoubleKeyFrame KeyTime="0:0:1.9" Value=".5"/>
   </DoubleAnimationUsingKeyFrames>
   <DoubleAnimationUsingKeyFrames Storyboard.TargetProperty="Opacity">
    <LinearDoubleKeyFrame KeyTime="0" Value=".2"/>
    <LinearDoubleKeyFrame KeyTime="0:0:1.9" Value=".5"/>
   </DoubleAnimationUsingKeyFrames>
  </Storyboard>
 </ResourceDictionary></Grid.Resources>
 <Grid x:Name="Stats" Width="96" Height="32" Background="RoyalBlue"/>
 <Border x:Name="Other" Width="60" Height="29" HorizontalAlignment="Left" Background="Cyan"/>
 <ListBox x:Name="Pack" Width="118" Height="110" HorizontalAlignment="Right" ItemTemplate="{StaticResource Card}"/>
</Grid>)X";
    const std::string resources = R"X(<!-- @aero-asset guid=2d5735ae-1590-4e87-902a-2cb0babd3342 -->
<ResourceDictionary xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
 xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
 <DataTemplate x:Key="Decoy">
  <Grid Width="100" Height="90">
   <Rectangle x:Name="PART_Local" Width="9" Height="13" Fill="Red"/>
   <VisualStateManager.VisualStateGroups><VisualStateGroup x:Name="HoverStates">
    <VisualState x:Name="Hover"><Storyboard>
      <DoubleAnimation Storyboard.TargetName="PART_Local" Storyboard.TargetProperty="Opacity" From=".1" To=".9" Duration="0:0:0.3"/>
    </Storyboard></VisualState>
   </VisualStateGroup></VisualStateManager.VisualStateGroups>
  </Grid>
 </DataTemplate>
 <DataTemplate x:Key="Card">
  <Grid Width="110" Height="90">
   <Border x:Name="PART_Local" Width="54" Height="28" Background="SlateBlue"/>
   <Border x:Name="AnotherPart" Width="22" Height="15"/>
   <VisualStateManager.VisualStateGroups><VisualStateGroup x:Name="HoverStates">
    <VisualState x:Name="Hover"><Storyboard>
      <DoubleAnimationUsingKeyFrames Storyboard.TargetName="PART_Local" Storyboard.TargetProperty="Opacity">
       <LinearDoubleKeyFrame KeyTime="0" Value=".3"/>
       <LinearDoubleKeyFrame KeyTime="0:0:0.3" Value=".8"/>
      </DoubleAnimationUsingKeyFrames>
    </Storyboard></VisualState>
   </VisualStateGroup></VisualStateManager.VisualStateGroups>
  </Grid>
 </DataTemplate>
</ResourceDictionary>)X";
    CHECK_TRUE(WriteFileUtf8(file,page) && WriteFileUtf8(external,resources));
    CHECK_TRUE(WriteFileUtf8(fixture.path / "Targets.aeroproj",
        R"X({"format":"aeroproj-v2","projectName":"Targets","defaultRenderMode":"ui","startupXamlPath":"ui/MainHud.xaml"})X"));
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.autoSpawnEngineDaemon = false;
    cfg.dpiScale = 2.0f;
    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error) && session.OpenProject(fixture.path,&error) && session.ApplyLayoutPreset("ui"));
    auto& host = session.AppHost();
    const auto root = host.RootScriptObject();
    auto& ctrl = session.XamlController();
    const auto step = [&] { for (int n=0;n<4;++n) session.StepFrame(.012f); };
    host.InjectResize(2540,1440);
    EditorCommandPayload open{};
    open.assetPath = "ui/MainHud.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset",open));
    step();
    const auto undo = session.TransactionBus().UndoCount();
    const auto docSource = ctrl.SourceText();
    const auto docDisk = ReadFileUtf8(file);
    const auto mode = [&](std::string_view name) {
        return host.InvokeScriptMethod(root,"SetXamlWorkspaceMode",{aero::StringValue{name}},nullptr);
    };
    const auto str = [&](std::string_view name) {
        std::string out;
        (void)ReadHostStringMember(host,root,name,out);
        return out;
    };
    const auto fp = [&](std::string_view name) {
        aero::UnifiedValue val{};
        float out = -99.f;
        if (host.ReadScriptMember(root,name,val)) (void)val.tryGetFloat(out);
        return out;
    };
    const auto integer = [&](std::string_view name) {
        aero::UnifiedValue val{};
        std::int64_t out = -99;
        if (host.ReadScriptMember(root,name,val)) (void)val.tryGetInt64(out);
        return out;
    };
    const auto boolean = [&](std::string_view name) {
        aero::UnifiedValue val{};
        bool out = false;
        if (host.ReadScriptMember(root,name,val)) (void)val.tryGetBool(out);
        return out;
    };
    const auto method = [&](std::string_view name,std::vector<aero::UnifiedValue> args = {}) {
        aero::UnifiedValue val{};
        float out = -999.f;
        if (host.InvokeScriptMethod(root,name,args,&val)) (void)val.tryGetFloat(out);
        return out;
    };
    const auto select = [&](std::int32_t id) {
        EditorCommandPayload p{};
        p.SetExtraInt("elementId",id);
        return session.ExecuteCommand("xaml_select_element",p) || ctrl.SelectedElementId()==id;
    };
    const auto rect = [&](aero::VisualNodeId id) {
        using Q = aero::VisualLayoutRectQuery;
        return aero::Rect{host.World().GetLayoutRectScalar(id,Q::ViewportX),
                          host.World().GetLayoutRectScalar(id,Q::ViewportY),
                          host.World().GetLayoutRectScalar(id,Q::ViewportWidth),
                          host.World().GetLayoutRectScalar(id,Q::ViewportHeight)};
    };
    const auto canvasRect = [&] { return rect(host.FindVisualByOwnerName("XamlKeyframeSurface")); };
    const auto xy = [&](float sec,float y) {
        const auto r = canvasRect();
        return aero::Point{(r.x+method("SecToDopeX",{aero::FloatValue{sec},aero::FloatValue{r.width}}))*2.f,
                           (r.y+y)*2.f};
    };
    const auto rowTop = [&](std::int64_t row) {
        return method("StoryboardRowTop",{aero::UnifiedValue{row}});
    };
    const auto clickLabel = [&](std::int64_t row) {
        const auto r = canvasRect();
        const auto y = rowTop(row)+13.f;
        if (r.width<220.f || r.height<=y || y<20.f) return false;
        host.InjectClick((r.x+18.f)*2.f,(r.y+y)*2.f,aero::PointerButton::Left);
        step();
        return integer("_sbSelectedTrackIdx")==row;
    };
    const auto scrub = [&](float seconds) {
        const auto pt = xy(seconds,8.f);
        host.InjectClick(pt.x,pt.y,aero::PointerButton::Left);
        step();
        return std::fabs(fp("_xamlSbPlayheadSec")-seconds)<.0015f;
    };
    const auto framed = [&](std::int32_t id) {
        const auto adorner=ctrl.GetSelectionAdorner();
        return ctrl.SelectedElementId()==id && adorner && adorner->w>1.f && adorner->h>1.f &&
               fp("_xamlAdornerW")>1.f && fp("_xamlAdornerH")>1.f &&
               std::fabs(fp("_xamlAdornerW")-adorner->w)<.01f;
    };
    CHECK_TRUE(host.WindowHost().DpiScale()==2.f && mode("Animate"));
    EditorCommandPayload intro{};
    intro.textPayload = "Anim.Intro";
    CHECK_TRUE(session.ExecuteCommand("xaml_select_resource_storyboard",intro));
    step();
    const auto stats = ctrl.Dom().FindElementByName("Stats");
    CHECK_TRUE(stats>=0 && select(ctrl.Dom().FindElementByName("Other")));
    CHECK_TRUE(scrub(1.75f));
    const auto resourceToken = str("_sbTimelineDraftToken");
    const auto resourceBoard = integer("_sbTimelineBoardId");
    const auto resourceRecording = boolean("_xamlVsmRecording");
    CHECK_TRUE(!resourceToken.empty() && resourceBoard>=0 && resourceRecording);
    CHECK_TRUE(clickLabel(0) && framed(stats));
    CHECK_TRUE(str("_xamlAnimationTarget")=="Storyboard" && str("_xamlSbName")=="Anim.Intro" &&
               str("_sbTimelineDraftToken")==resourceToken && boolean("_xamlVsmRecording")==resourceRecording &&
               std::fabs(fp("_xamlSbPlayheadSec")-1.75f)<.0015f);
    CHECK_TRUE(clickLabel(1) && framed(stats)); // Missing target must not guess.
    CHECK_TRUE(clickLabel(2) && framed(stats)); // No explicit target stays timeline-only.

    // Retime an existing authored key with real pointer drag, then reveal its
    // target from the dirty timeline without applying or discarding the draft.
    const auto from = xy(1.6f,rowTop(0)+13.f);
    const auto to = xy(1.55f,rowTop(0)+13.f);
    host.InjectPointerButton(from.x,from.y,aero::PointerButton::Left,true);
    step();
    host.InjectPointerMove(to.x,to.y);
    step();
    host.InjectPointerButton(to.x,to.y,aero::PointerButton::Left,false);
    step();
    const auto priorDraftTime = fp("_xamlSbPlayheadSec");
    CHECK_TRUE(boolean("_timingTrackDraftDirty"));
    CHECK_TRUE(select(ctrl.Dom().FindElementByName("Other")) && clickLabel(0) && framed(stats));
    CHECK_TRUE(boolean("_timingTrackDraftDirty"));
    CHECK_TRUE(str("_sbTimelineDraftToken")==resourceToken);
    CHECK_TRUE(std::fabs(fp("_xamlSbPlayheadSec")-priorDraftTime)<.0001f);
    CHECK_TRUE(ctrl.SourceText()==docSource && ReadFileUtf8(file)==docDisk);
    CHECK_TRUE(session.TransactionBus().UndoCount()==undo);
    CHECK_TRUE(host.InvokeScriptMethod(root,"DiscardStoryboardDraft",{},nullptr));
    step();
    CHECK_TRUE(!boolean("_timingTrackDraftDirty"));
    // Template navigation itself is intentionally blocked during recording.
    EditorCommandPayload reset{};
    reset.textPayload="Base";
    CHECK_TRUE(session.ExecuteCommand("xaml_vsm_preview_state",reset));
    step();

    EditorCommandPayload enter{};
    enter.SetExtraInt("elementId",ctrl.Dom().FindElementByName("Pack"));
    enter.SetExtraBool("itemTemplate",true);
    CHECK_TRUE(session.ExecuteCommand("xaml_open_template_original",enter));
    step();
    CHECK_TRUE(session.ActiveXamlPath().filename()=="Cards.xaml" && ctrl.IsolatedScopeElementId()>=0);
    const auto scope=ctrl.IsolatedScopeElementId();
    const auto resourceSource=ctrl.SourceText();
    const auto resourceDisk=ReadFileUtf8(external);
    std::int32_t local=-1, other=-1;
    for (const auto& element : ctrl.Dom().Elements()) {
        if (aero_studio::xaml_ops::NameScopeOf(ctrl.Dom(),element.id)!=scope) continue;
        const auto name=ctrl.Dom().GetAttributeValue(element.id,"x:Name").value_or("");
        if (name=="PART_Local" && element.localName=="Border") local=element.id;
        if (name=="AnotherPart") other=element.id;
    }
    CHECK_TRUE(local>=0 && other>=0 && select(other));
    CHECK_TRUE(mode("Animate"));
    EditorCommandPayload hover{};
    hover.textPayload="Hover";
    hover.SetExtraString("groupName","HoverStates");
    hover.SetExtraBool("authoringAction",true);
    hover.SetExtraString("recording","1");
    CHECK_TRUE(session.ExecuteCommand("xaml_vsm_preview_state",hover));
    step();
    CHECK_TRUE(scrub(.15f));
    const auto hoverToken=str("_sbTimelineDraftToken");
    const auto hoverRecording=boolean("_xamlVsmRecording");
    CHECK_TRUE(!hoverToken.empty() && hoverToken!=resourceToken && hoverRecording);
    CHECK_TRUE(clickLabel(0) && framed(local));
    CHECK_TRUE(ctrl.IsolatedScopeElementId()==scope && str("_xamlAnimationTarget")=="VisualState" &&
               str("_xamlActiveVsmGroup")=="HoverStates" && str("_xamlActiveVsmState")=="Hover" &&
               str("_sbTimelineDraftToken")==hoverToken && boolean("_xamlVsmRecording")==hoverRecording &&
               std::fabs(fp("_xamlSbPlayheadSec")-.15f)<.0015f);
    const auto* b=ctrl.FindElementBounds(local);
    CHECK_TRUE(b && b->visualNodeId.IsValid() && std::fabs(b->width-54.f)<1.f);
    EditorCommandPayload stale{};
    stale.SetExtraString("targetToken",resourceToken);
    stale.SetExtraInt("boardId",resourceBoard);
    stale.SetExtraInt("trackId",0);
    CHECK_TRUE(!session.ExecuteCommand("xaml_timeline_select_stage_target",stale) && framed(local));
    CHECK_TRUE(ctrl.SourceText()==resourceSource && ReadFileUtf8(external)==resourceDisk &&
               session.TransactionBus().UndoCount()==undo);
    std::cout << "[PASS] 200% DPI timeline header clicks select exact mounted Stage targets for Intro and external template Hover, preserve playhead/recording/dirty draft and refuse unresolved names.\n";
    return 0;
}
