int TestMotionMultiTrackCurveKeys() {
    using namespace aero;
    using namespace aero::motion;
    using namespace aero_studio;
    const ScopedTempDir project("motion_multi_track_curve");
    const auto path=project.path/"Tracks.amob";
    MotionDocumentBuilder b;
    MotionArtboardDef board{};
    board.name=b.InternString("Board");
    board.nodesRange={0u,2u};
    board.clipsRange={0u,1u};
    b.artboards.push_back(board);
    b.nodes.resize(2u);
    b.nodes[0].name=b.InternString("Root");
    b.nodes[0].childrenRange={0u,1u};
    b.u32Indices={1u};
    b.nodes[1].name=b.InternString("Shape");
    b.nodes[1].parentNodeIdx=0u;
    b.nodes[1].kind=MotionNodeKind::Shape;
    MotionClipDef clip{};
    clip.name=b.InternString("Clip");
    clip.durationSec=1.0f;
    clip.tracksRange={0u,2u};
    b.clips.push_back(clip);
    MotionTrackDef track{};
    track.targetNodeIdx=1u;
    track.propTarget=MotionPropTarget::X;
    track.keyFramesRange={0u,2u};
    b.tracks.push_back(track);
    track.propTarget=MotionPropTarget::Opacity;
    track.keyFramesRange={2u,2u};
    b.tracks.push_back(track);
    const float ts[]={0.2f,0.6f,0.35f,0.8f};
    const float vs[]={20.0f,80.0f,0.2f,0.8f};
    for (unsigned i=0;i<4u;++i) {
        MotionKeyFrameDef item{};
        item.timeSec=ts[i];
        item.scalarValue=vs[i];
        b.keyFrames.push_back(item);
    }
    std::vector<std::uint8_t> bytes;
    std::string error;
    CHECK_TRUE(b.BuildAmobBytes(bytes,&error));
    { std::ofstream out(path,std::ios::binary);
      out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
      CHECK_TRUE(out.good()); }
    WorkbenchConfig cfg{};
    cfg.studioRootDir=AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath=AEROGUI_STDLIB_DLL_PATH;
    cfg.headless=true;
    cfg.autoSpawnEngineDaemon=false;
#if defined(_WIN32)
    cfg.uiBackend=RequestedBackend::D3D11;
#else
    cfg.uiBackend=RequestedBackend::Software;
#endif
    cfg.preferencesPathOverride=project.path/"Prefs";
    StudioWorkbenchSession session(cfg);
    CHECK_TRUE(session.InitializeUI(&error) && session.OpenProject(project.path,&error));
    EditorCommandPayload open{},mode{};
    open.assetPath="Tracks.amob";
    mode.textPayload="animate";
    CHECK_TRUE(session.ExecuteCommand("motion_open",open) && session.ExecuteCommand("motion_set_stage_mode",mode));
    auto& host=session.AppHost();
    const auto root=host.RootScriptObject();
    const auto visual=[&](const char* field) {
        UnifiedValue obj{},native{};
        NativeHandle handle{};
        if (!host.ReadScriptMember(root,field,obj)) return VisualNodeId{};
        const auto* ref=std::get_if<ObjectRef>(&obj);
        if (!ref || !ref->valid() || !host.ReadScriptMember(*ref,"__nativeHandle",native) ||
            !native.tryGetNativeHandle(handle)) return VisualNodeId{};
        return host.World().ResolveHandle(handle);
    };
    const auto box=[&](VisualNodeId node,VisualLayoutRectQuery q) { return host.World().GetLayoutRectScalar(node,q); };
    for (int i=0;i<3;++i) session.StepFrame(1.0f/60.0f);
    const auto button=visual("_btnAnimValueCurves");
    CHECK_TRUE(button.IsValid() && box(button,VisualLayoutRectQuery::ViewportWidth)>4.0f);
    host.InjectClick(box(button,VisualLayoutRectQuery::ViewportX)+box(button,VisualLayoutRectQuery::ViewportWidth)*0.5f,
        box(button,VisualLayoutRectQuery::ViewportY)+box(button,VisualLayoutRectQuery::ViewportHeight)*0.5f,PointerButton::Left);
    session.StepFrame(1.0f/60.0f);
    const auto graph=visual("_a2CurveCanvas");
    CHECK_TRUE(graph.IsValid());
    const float w=box(graph,VisualLayoutRectQuery::ViewportWidth)-60.0f;
    const float h=box(graph,VisualLayoutRectQuery::ViewportHeight)-36.0f;
    CHECK_TRUE(w>30.0f && h>16.0f);
    const float pad=(80.0f-0.2f)*0.18f;
    const float lo=0.2f-pad, span=80.0f+pad-lo;
    const auto point=[&](float t,float v) {
        return Point{box(graph,VisualLayoutRectQuery::ViewportX)+44.0f+t*w,
            box(graph,VisualLayoutRectQuery::ViewportY)+14.0f+(1.0f-(v-lo)/span)*h};
    };
    auto& router=host.InputRouter();
    const auto toggle=[&](Point p) {
        (void)router.DispatchPointerMove(p,KeyMod_Ctrl);
        (void)router.DispatchPointerDown(p,PointerButton::Left,KeyMod_Ctrl);
        (void)router.DispatchPointerUp(p,PointerButton::Left,KeyMod_Ctrl);
        session.StepFrame(1.0f/60.0f);
    };
    toggle(point(ts[0],vs[0]));
    toggle(point(ts[2],vs[2]));
    const auto start=point(ts[0],vs[0]);
    const auto stop=point(ts[0]+0.1f,vs[0]+10.0f);
    (void)router.DispatchPointerDown(start,PointerButton::Left);
    (void)router.DispatchPointerMove(stop);
    (void)router.DispatchPointerUp(stop,PointerButton::Left);
    session.StepFrame(1.0f/60.0f);
    const auto verify=[&](float dt) {
        for (unsigned ti=0;ti<2u;++ti) {
            const auto keys=session.MotionEditor().GetTrackKeyframes(ti);
            if (keys.size()!=2u || std::fabs(keys[0].timeSec-(ts[ti*2u]+dt))>0.025f ||
                std::fabs(keys[1].timeSec-ts[ti*2u+1u])>0.005f ||
                std::fabs(keys[0].scalarValue-vs[ti*2u])>0.005f) return false;
        }
        return true;
    };
    CHECK_TRUE(verify(0.1f));
    CHECK_TRUE(session.ExecuteCommand("undo") && verify(0.0f));
    CHECK_TRUE(session.ExecuteCommand("redo") && verify(0.1f));
    return 0;
}
