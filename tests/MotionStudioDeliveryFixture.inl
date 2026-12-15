
// Prototype topology and authored clips enter through the Studio controller's
// loading API; listeners, text, visuals, nested placements and host binding
// are authored as editor transactions, then saved/reopened via Studio.
int BuildMotionStudioDeliveryFixture(const std::filesystem::path& out, std::string_view fontFamily = {},
                                     std::string_view labelText = "OK") {
    using namespace aero::motion;
    using namespace aero_studio;
    std::error_code ec;
    std::filesystem::create_directories(out/"textures",ec);
    CHECK_TRUE(!ec);
    auto b=MotionDocumentBuilder{};
    MotionArtboardDef root{},button{};
    root.name=b.InternString("Delivery"); root.width=240;root.height=120;
    root.nodesRange={0,2};root.renderOrderRange={1,1};root.clipsRange={3,2};root.defaultClipIdx=3;root.stateMachinesRange={0,1};root.defaultStateMachineIdx=0;
    button.name=b.InternString("Button");button.width=80;button.height=64;
    button.nodesRange={2,3};button.clipsRange={0,3};button.defaultClipIdx=0;
    button.stateMachinesRange={1,1};button.defaultStateMachineIdx=1;
    button.renderOrderRange={0,1}; b.u32Indices={2,1};
    b.artboards={root,button};
    MotionNodeDef rootGroup{},indicator{},plate{},guide{}, accessoryRoot{};
    rootGroup.name=b.InternString("DeliveryRoot");
    plate.name=b.InternString("Plate");plate.kind=MotionNodeKind::Shape;
    plate.pathsRange={0,1};plate.paintsRange={0,1};
    guide.name=b.InternString("VisibilityMask");guide.kind=MotionNodeKind::Shape;guide.pathsRange={1,1};
    accessoryRoot.name=b.InternString("ButtonAccessories");indicator.name=b.InternString("ProgressIndicator");indicator.kind=MotionNodeKind::Shape;indicator.x=104;indicator.y=92;indicator.pathsRange={2,1};indicator.paintsRange={1,1};b.nodes={rootGroup,indicator,plate,guide,accessoryRoot};
    MotionPathDef face{},mask{};
    face.kind=MotionPathKind::Rectangle;face.width=72;face.height=56;face.originX=face.originY=0;
    mask=face; mask.width=56; auto marker=face;marker.width=30;marker.height=16;b.paths={face,mask,marker};
    MotionPaintDef paint{};
    paint.style=MotionPaintStyle::Solid;paint.solidArgb=0xff2255aau;auto gray=paint;gray.solidArgb=0xff505050u;b.paints={paint,gray};
    const char* clipNames[]{"Idle","Hover","Pressed","ProgressLow","ProgressHigh"};
    const std::uint32_t colors[]{0xff2255aau,0xff11aa66u,0xffff8844u,0xff505050u,0xff44ccffu};
    for(std::uint32_t i=0;i<5;++i){
        MotionClipDef clip{};clip.name=b.InternString(clipNames[i]);clip.fps=24;
        clip.tracksRange={i,1};clip.loopMode=MotionLoopMode::Loop;b.clips.push_back(clip);
        MotionTrackDef track{};track.targetNodeIdx=i<3?2u:1u;track.propTarget=MotionPropTarget::FillColor;
        track.valueKind=MotionTrackValueKind::ColorRgba;track.keyFramesRange={i,1};b.tracks.push_back(track);
        MotionKeyFrameDef key{};key.rgbaOrU32=colors[i];b.keyFrames.push_back(key);
    }
    MotionSmInputDef progress{},hover{},down{};
    progress.name=b.InternString("ProgressInput");progress.kind=MotionSmInputKind::Number;
    hover.name=b.InternString("Hovered");hover.kind=MotionSmInputKind::Bool;
    down.name=b.InternString("Down");down.kind=MotionSmInputKind::Bool;
    b.smInputs={progress,hover,down};
    auto transition=[&](std::uint32_t dest,int input,int value){
        MotionSmTransitionDef t{};t.toStateIdx=dest;
        if(input>=0){
            MotionSmConditionDef c{};c.inputIdx=static_cast<std::uint32_t>(input);
            c.op=MotionSmCondOp::Equal;c.threshold=static_cast<float>(value);
            t.conditionsRange={static_cast<std::uint32_t>(b.smConditions.size()),1};b.smConditions.push_back(c);
        }
        b.smTransitions.push_back(t);
    };
    transition(1,-1,0); // child Entry → Idle
    transition(3,1,1);transition(2,0,1); // Idle
    transition(3,1,1);transition(1,0,0); // Hover
    transition(2,1,0); // Release returns to Hover, then Idle if already outside.
    transition(1,-1,0);
    transition(2,0,0);b.smConditions.back().op=MotionSmCondOp::Greater;b.smConditions.back().threshold=0.5f;
    transition(1,0,0);b.smConditions.back().op=MotionSmCondOp::LessOrEqual;b.smConditions.back().threshold=0.5f;
    MotionSmStateDef rootState{},rootLow{},rootHigh{},entry{},idle{},hoverState{},pressed{};
    rootState.name=b.InternString("Entry"); rootState.kind=MotionSmStateKind::Entry;
    rootState.transitionsRange={6,1};
    rootLow.name=b.InternString("ProgressLow");rootLow.kind=MotionSmStateKind::Clip;rootLow.clipIdx=3;rootLow.transitionsRange={7,1};
    rootHigh=rootLow;rootHigh.name=b.InternString("ProgressHigh");rootHigh.clipIdx=4;rootHigh.transitionsRange={8,1};
    entry=rootState;entry.transitionsRange={0,1};
    idle.name=b.InternString("Idle");idle.kind=MotionSmStateKind::Clip;idle.clipIdx=0;idle.transitionsRange={1,2};
    hoverState=idle;hoverState.name=b.InternString("Hover");hoverState.clipIdx=1;hoverState.transitionsRange={3,2};
    pressed=idle;pressed.name=b.InternString("Pressed");pressed.clipIdx=2;pressed.transitionsRange={5,1};
    b.smStates={rootState,rootLow,rootHigh,entry,idle,hoverState,pressed};
    MotionSmLayerDef rootLayer{},buttonLayer{};
    rootLayer.name=b.InternString("Base");rootLayer.statesRange={0,3};
    buttonLayer=rootLayer;buttonLayer.statesRange={3,4};
    b.smLayers={rootLayer,buttonLayer};
    MotionStateMachineDef host{},interact{};
    host.name=b.InternString("Host");host.layersRange={0,1};host.inputsRange={0,1};
    interact.name=b.InternString("ButtonSM");interact.layersRange={1,1};interact.inputsRange={1,2};
    b.stateMachines={host,interact};
    // An opaque one-pixel image, stretched to the authored 8x8 chip.
    const auto texture=out/"textures/DeliveryChip.png";
    const std::uint8_t png[]={0x89,0x50,0x4e,0x47,0x0d,0x0a,0x1a,0x0a,0x00,0x00,0x00,0x0d,0x49,0x48,0x44,0x52,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x01,0x08,0x04,0x00,0x00,0x00,0xb5,0x1c,0x0c,0x02,0x00,0x00,0x00,0x0b,0x49,0x44,0x41,0x54,0x78,0xda,0x63,0xfc,0xff,0x1f,0x00,0x03,0x03,0x02,0x00,0xef,0xa2,0xa7,0x5b,0x00,0x00,0x00,0x00,0x49,0x45,0x4e,0x44,0xae,0x42,0x60,0x82};
    std::ofstream textureOut(texture,std::ios::binary|std::ios::trunc);
    textureOut.write(reinterpret_cast<const char*>(png),sizeof(png)); textureOut.close();
    CHECK_TRUE(textureOut.good());
    std::vector<std::uint8_t> seed;
    std::string error;
    CHECK_TRUE(b.BuildAmobBytes(seed,&error));
    EditorTransactionBus transactions;
    MotionAuthoringController editor(transactions);
    CHECK_TRUE(editor.LoadAmobBytes(seed.data(),seed.size(),1,1,&error));
    CHECK_TRUE(editor.SetVectorMask(0,1));
    CHECK_TRUE(editor.UpsertShapeListener(0,1,0,1,0,1));
    CHECK_TRUE(editor.UpsertShapeListener(0,1,1,1,0,0));
    CHECK_TRUE(editor.UpsertShapeListener(0,1,2,1,1,1));
    CHECK_TRUE(editor.UpsertShapeListener(0,1,3,1,1,0));
    MotionAuthoringController::TextView title{};
    title.text.assign(labelText); title.fontSize=fontFamily.empty()?9.0f:13.0f;
    title.fontFamily.assign(fontFamily);
    std::uint32_t label=0;
    CHECK_TRUE(editor.AddText(2,"Label",title,0,0,&label));
    CHECK_TRUE(editor.PatchNodeRestTransform(label,10,45,0,1,1,1,false));
    CHECK_TRUE(editor.AddImageMesh(2,"Chip","textures/DeliveryChip.png",62,6,8,8));
    CHECK_TRUE(editor.SelectArtboard(0));
    CHECK_TRUE(editor.SelectStateMachine(0));
    CHECK_TRUE(editor.SetHostBinding("Progress",0));
    for(std::uint32_t i=0;i<2;++i){
        std::uint32_t instance=0;
        CHECK_TRUE(editor.AddNestedArtboard(1,i?"RightButton":"LeftButton",0,&instance));
        CHECK_TRUE(editor.PatchNodeRestTransform(instance,i?128.0f:24.0f,24,0,1,1,1,false));
    }
    const auto result=out/"StudioDelivery.amob";
    CHECK_TRUE(editor.SaveAmobFile(result,&error));
    CHECK_TRUE(editor.LoadAmobFile(result,0,0,&error));
    const auto bindings=editor.GetHostBindings();
    CHECK_TRUE(bindings.size()==1u && bindings.front().name=="Progress");
    CHECK_TRUE(editor.SelectArtboard(1));
    CHECK_TRUE(editor.GetShapeListeners(0).size()==4u);
    MotionDocumentOwner persisted;
    CHECK_TRUE(DecodeAmobFromFile(result,persisted,&error));
    const auto& view=persisted.View();
    CHECK_TRUE(view.artboards.size()==2u && view.clipRefs.size()==1u &&
        view.texts.size()==1u && view.meshes.size()==1u);
    CHECK_TRUE(view.ResolveString(view.texts[0].text)==labelText &&
               view.ResolveString(view.texts[0].fontFamily)==fontFamily);
    return 0;
}


int TestMotionStudioDeliveryFixture() {
    const ScopedTempDir temp("motion_studio_delivery");
    const auto* configured = std::getenv("AEROSTUDIO_DELIVERY_FIXTURE_DIR");
    return BuildMotionStudioDeliveryFixture(configured && *configured ? std::filesystem::u8path(configured) : temp.path);
}

int TestMotionPublishedBundle() {
    using namespace aero_studio;
    namespace fs = std::filesystem;
    const ScopedTempDir project("motion_published_bundle");
    fs::path projectFile;
    std::string error;
    CHECK_TRUE(ProjectHubService{}.CreateProjectFromTemplate(
        project.path, "Motion Publication", TemplateKind::Blank, &projectFile, &error));
    const auto* requested = std::getenv("AEROSTUDIO_PUBLISHED_BUNDLE_DIR");
    const fs::path output = requested && *requested ? fs::u8path(requested) : project.path / "Output.motionbundle";
    CHECK_TRUE(BuildMotionStudioDeliveryFixture(project.path, "Motion Delivery CJK Fixture", u8"\u4E2D\u6587") == 0);
    const fs::path fixtureFonts = fs::path(AEROSTUDIO_ROOT_DIR) / "tests/motion_delivery";
    std::error_code ec;
    fs::create_directories(project.path / "fonts", ec);
    CHECK_TRUE(!ec);
    CHECK_TRUE(fs::copy_file(fixtureFonts / "MotionDeliveryCjk.ttf", project.path / "fonts/MotionDeliveryCjk.ttf", ec));
    CHECK_TRUE(fs::copy_file(fixtureFonts / "CC0-MotionDeliveryCjk.txt", project.path / "fonts/CC0-MotionDeliveryCjk.txt", ec));
    {
        std::ofstream fontMap(project.path / "motion-fonts.json", std::ios::binary);
        fontMap << R"({"Motion Delivery CJK Fixture":{"file":"fonts/MotionDeliveryCjk.ttf","license":"fonts/CC0-MotionDeliveryCjk.txt"}})";
        fontMap.close();
        CHECK_TRUE(fontMap.good());
    }

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.autoSpawnEngineDaemon = false;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.preferencesPathOverride = project.path / "prefs";
    StudioWorkbenchSession session(cfg);
    CHECK_TRUE(session.InitializeUI(&error) && session.OpenProject(project.path, &error));
    EditorCommandPayload open{};
    open.assetPath = "StudioDelivery.amob";
    CHECK_TRUE(session.ExecuteCommand("open_asset", open));
    std::vector<std::uint8_t> expected;
    CHECK_TRUE(session.MotionEditor().ExportAmobBytes(expected, &error));

    EditorCommandPayload bundle{};
    bundle.assetPath = output.u8string();
    CHECK_TRUE(session.ExecuteCommand("motion_publish_runtime_bundle", bundle));
    CHECK_TRUE(fs::is_regular_file(output / "motion-bundle.json"));
    CHECK_TRUE(fs::is_regular_file(output / "textures/DeliveryChip.png"));
    CHECK_TRUE(fs::is_regular_file(output / "fonts/MotionDeliveryCjk.ttf"));
    CHECK_TRUE(fs::is_regular_file(output / "fonts/CC0-MotionDeliveryCjk.txt"));
    const auto published = [&] {
        std::ifstream amob(output / "Animation.amob", std::ios::binary);
        return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(amob), {});
    };
    CHECK_TRUE(published() == expected);
    CHECK_TRUE(!session.ExecuteCommand("motion_publish_runtime_bundle", bundle));
    CHECK_TRUE(published() == expected);

    const fs::path texture = project.path / "textures/DeliveryChip.png";
    fs::rename(texture, project.path / "textures/FixtureUnshipped.png", ec);
    CHECK_TRUE(!ec);
    bundle.assetPath = (project.path / "MissingTexture.motionbundle").u8string();
    CHECK_TRUE(!session.ExecuteCommand("motion_publish_runtime_bundle", bundle));
    CHECK_TRUE(!fs::exists(fs::u8path(bundle.assetPath)));
    const auto& console = session.ConsoleEntries();
    CHECK_TRUE(std::any_of(console.begin(), console.end(), [](const auto& entry) {
        return entry.message.find("textures/DeliveryChip.png") != std::string::npos;
    }));
    return 0;
}
