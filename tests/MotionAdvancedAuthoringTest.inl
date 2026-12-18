int TestMotionArtboardAndPaintStack() {
    using namespace aero::motion;
    using namespace aero_studio;
    MotionDocumentBuilder doc;
    for (std::uint32_t board=0;board<2u;++board) {
        MotionArtboardDef ab{};
        ab.name=doc.InternString(board==0u?"First board":"Second board");
        ab.width=board==0u?220.0f:160.0f; ab.height=70.0f;
        ab.nodesRange={board*2u,2u};
        ab.renderOrderRange={board*2u+1u,1u};
        ab.clipsRange={board,1u}; ab.defaultClipIdx=board;
        ab.stateMachinesRange={board,1u}; ab.defaultStateMachineIdx=board;
        doc.artboards.push_back(ab);
        MotionNodeDef root{};
        root.name=doc.InternString("Root");
        root.childrenRange={board*2u,1u};
        doc.nodes.push_back(root);
        MotionNodeDef shape{};
        shape.name=doc.InternString(board==0u?"First shape":"Second shape");
        shape.kind=MotionNodeKind::Shape; shape.parentNodeIdx=board*2u;
        shape.x=25.0f; shape.y=22.0f;
        shape.pathsRange={board,1u}; shape.paintsRange={board,1u};
        doc.nodes.push_back(shape);
        doc.u32Indices.push_back(board*2u+1u); doc.u32Indices.push_back(board*2u+1u);
        MotionPathDef path{};
        path.kind=MotionPathKind::Rectangle; path.width=42.0f; path.height=32.0f;
        doc.paths.push_back(path);
        MotionPaintDef paint{};
        paint.style=MotionPaintStyle::Solid; paint.solidArgb=board==0u?0xff0022ccu:0xff228800u;
        doc.paints.push_back(paint);
        MotionClipDef clip{};
        clip.name=doc.InternString(board==0u?"First clip":"Second clip");
        clip.fps=board==0u?60.0f:24.0f;
        clip.tracksRange={board*2u,2u};
        doc.clips.push_back(clip);
        for (std::uint32_t axis=0u;axis<2u;++axis) {
            const auto offset=static_cast<std::uint32_t>(doc.keyFrames.size());
            MotionTrackDef track{};
            track.targetNodeIdx=board*2u+1u;
            track.propTarget=axis?MotionPropTarget::Y:MotionPropTarget::X;
            track.keyFramesRange={offset,2u};
            doc.tracks.push_back(track);
            MotionKeyFrameDef frame{};
            frame.scalarValue=axis?22.0f:25.0f;
            doc.keyFrames.push_back(frame);
            frame.timeSec=1.0f; frame.scalarValue+=6.0f;
            doc.keyFrames.push_back(frame);
        }
        MotionSmInputDef input{};
        input.name=doc.InternString(board==0u?"Input A":"Input B");
        input.kind=MotionSmInputKind::Bool;
        doc.smInputs.push_back(input);
        MotionSmStateDef state{};
        state.name=doc.InternString("Idle"); state.clipIdx=board;
        doc.smStates.push_back(state);
        MotionSmLayerDef layer{};
        layer.name=doc.InternString("Base"); layer.statesRange={board,1u};
        doc.smLayers.push_back(layer);
        MotionStateMachineDef machine{};
        machine.name=doc.InternString(board==0u?"Machine A":"Machine B");
        machine.inputsRange={board,1u}; machine.layersRange={board,1u};
        doc.stateMachines.push_back(machine);
    }
    std::vector<std::uint8_t> bytes;
    std::string error;
    CHECK_TRUE(doc.BuildAmobBytes(bytes,&error));
    EditorTransactionBus bus;
    MotionAuthoringController editor(bus);
    CHECK_TRUE(editor.LoadAmobBytes(bytes.data(),bytes.size(),0u,0u,&error));
    CHECK_TRUE(editor.GetArtboards().size()==2u);
    CHECK_TRUE(editor.SelectArtboard(1u));
    CHECK_TRUE(editor.ActiveArtboardIndex()==1u && editor.ActiveStateMachineIndex()==1u);
    CHECK_TRUE(!editor.SelectStateMachine(0u));
    CHECK_TRUE(editor.GetNodes().size()==2u && editor.GetNodes()[1].name=="Second shape");
    CHECK_TRUE(editor.GetInputs().size()==1u && editor.GetInputs().front().name=="Input B");
    CHECK_TRUE(editor.GetClips().size()==1u && editor.GetClips().front().name=="Second clip");
    CHECK_TRUE(editor.PickVectorNodeAtArtboardPoint(25.0f,22.0f,0.0f)==1u);
    MotionAuthoringController::MotionVectorPaintInfo p{};
    p.style=2u; p.x0=-20.0f; p.x1=20.0f;
    p.stops={{1.0f,0xff0000ffu},{0.0f,0xffff0000u}};
    CHECK_TRUE(editor.UpsertMotionVectorPaint(1u,p));
    auto layers=editor.GetMotionVectorPaints(1u);
    CHECK_TRUE(layers.size()==2u && layers[1].style==2u && layers[1].stops.size()==2u);
    CHECK_TRUE(layers[1].stops[0].first==0.0f && layers[1].stops[0].second==0xffff0000u);
    CHECK_TRUE(editor.MoveMotionVectorPaint(1u,1u,-1));
    CHECK_TRUE(editor.GetMotionVectorPaints(1u).front().style==2u);
    CHECK_TRUE(bus.Undo() && editor.ActiveArtboardIndex()==1u);
    CHECK_TRUE(editor.GetMotionVectorPaints(1u).front().style==1u);
    CHECK_TRUE(bus.Redo() && editor.GetMotionVectorPaints(1u).front().style==2u);
    CHECK_TRUE(editor.SelectArtboard(0u));
    CHECK_TRUE(editor.GetMotionVectorPaints(1u).size()==1u &&
        editor.GetMotionVectorPaints(1u).front().argb==0xff0022ccu);
    CHECK_TRUE(editor.ExportAmobBytes(bytes,&error));
    MotionDocumentOwner output;
    CHECK_TRUE(DecodeAmobOwned(bytes.data(),bytes.size(),output,&error));
    const auto svg=ExportMotionSvg(output.View(),0u,0u);
    const auto lottie=ExportMotionLottie(output.View(),0u,0u);
    CHECK_TRUE(svg.ok && svg.text.find("<svg")!=std::string::npos && svg.text.find("@keyframes")!=std::string::npos);
    CHECK_TRUE(lottie.ok && lottie.text.find("\"layers\"")!=std::string::npos &&
        lottie.text.find("\"fr\"")!=std::string::npos);
    CHECK_TRUE(editor.LoadAmobBytes(bytes.data(),bytes.size(),1u,1u,&error));
    CHECK_TRUE(editor.SetHostBinding("PanelHovered",0u));
    CHECK_TRUE(editor.GetHostBindings().size()==1u);
    CHECK_TRUE(editor.UpsertShapeListener(1u,1u,0u,1u,0u,1.0f));
    CHECK_TRUE(editor.UpsertShapeListener(1u,1u,1u,1u,0u,0.0f));
    std::uint32_t clicked=kMotionInvalidIndex;
    CHECK_TRUE(editor.AddInput("Clicked",static_cast<std::uint8_t>(MotionSmInputKind::Bool),0.0f,&clicked));
    CHECK_TRUE(clicked==1u && editor.UpsertShapeListener(1u,1u,5u,1u,clicked,1.0f));
    CHECK_TRUE(editor.SelectArtboard(0u));
    std::uint32_t first=kMotionInvalidIndex,second=kMotionInvalidIndex;
    CHECK_TRUE(editor.AddNestedArtboard(1u,"Instance A",0u,&first));
    CHECK_TRUE(editor.AddNestedArtboard(1u,"Instance B",0u,&second));
    CHECK_TRUE(first!=second);
    CHECK_TRUE(editor.PatchNodeRestTransform(second,82.0f,0.0f,0.0f,1.0f,1.0f,1.0f,false));
    MotionAuthoringController::MotionNestedArtboardView nested{};
    CHECK_TRUE(editor.GetNestedArtboard(first,nested) && nested.artboardIndex==1u);
    nested.driverKind=1u; nested.driverIndex=0u;
    CHECK_TRUE(editor.SetNestedArtboard(first,nested));
    CHECK_TRUE(editor.SelectArtboard(1u));
    CHECK_TRUE(!editor.AddNestedArtboard(0u,"Would make a cycle",0u));
    CHECK_TRUE(editor.ExportAmobBytes(bytes,&error));
    auto finalDoc=std::make_shared<MotionDocumentOwner>();
    CHECK_TRUE(DecodeAmobOwned(bytes.data(),bytes.size(),*finalDoc,&error));
    aero::VisualWorld world;
    const auto view=aero::motion::CreateMotionSceneNode(world);
    world.SetRoot(view);
    CHECK_TRUE(world.SetSize(view,220.0f,70.0f));
    CHECK_TRUE(aero::motion::SetMotionDocumentByIndex(world, view,finalDoc,0u,0u));
    world.UpdateLayout(220.0f,70.0f);
    auto* runtime=aero::motion::MotionRuntimeIfCreated(world);
    const auto owner = aero::motion::ResolveMotionEditorInstance(world, view);
    CHECK_TRUE(runtime && owner.IsValid());
    (void)runtime->StepDeterministic(0.0f);
    const auto ca=runtime->GetNestedArtboardInstance(owner,first);
    const auto cb=runtime->GetNestedArtboardInstance(owner,second);
    CHECK_TRUE(ca.runtime && cb.runtime && ca.handle.IsValid() && cb.handle.IsValid());
    CHECK_TRUE(ca.runtime!=cb.runtime || ca.handle.index!=cb.handle.index);
    aero::VisualInputRouter mouse(&world);
    (void)mouse.DispatchPointerMove({25.0f,22.0f});
    CHECK_TRUE(ca.runtime->GetInputFloat(ca.handle,0u)==1.0f);
    CHECK_TRUE(cb.runtime->GetInputFloat(cb.handle,0u)==0.0f);
    (void)mouse.DispatchPointerMove({107.0f,22.0f});
    CHECK_TRUE(ca.runtime->GetInputFloat(ca.handle,0u)==0.0f);
    if (cb.runtime->GetInputFloat(cb.handle,0u)!=1.0f) {
        const auto matrices=runtime->GetEvaluatedWorldMatrices(owner);
        const auto& dd=finalDoc->View();
        const auto order=dd.u32Indices.subspan(dd.artboards[0].renderOrderRange.offset,dd.artboards[0].renderOrderRange.count);
        std::cerr<<"[nested] placements "<<first<<","<<second
                 <<" machines "<<ca.runtime->GetStateMachineIndex(ca.handle)<<","<<cb.runtime->GetStateMachineIndex(cb.handle)
                 <<" active "<<ca.runtime->CanDispatchPointerListeners(ca.handle)<<","<<cb.runtime->CanDispatchPointerListeners(cb.handle)
                 <<" native target="<<aero::motion::PickMotionListenerTarget(world, view,{107.0f,22.0f});
        if (first<matrices.size()&&second<matrices.size())
            std::cerr<<" owner tx/ty="<<matrices[first].tx<<","<<matrices[first].ty<<" / "<<matrices[second].tx<<","<<matrices[second].ty;
        std::cerr<<" render order:";
        for (const auto n:order) std::cerr<<" "<<n;
        std::cerr<<"\n";
    }
    CHECK_TRUE(cb.runtime->GetInputFloat(cb.handle,0u)==1.0f);
    (void)mouse.DispatchPointerDown({25.0f,22.0f});
    (void)mouse.DispatchPointerUp({107.0f,22.0f});
    CHECK_TRUE(ca.runtime->GetInputFloat(ca.handle,clicked)==0.0f && cb.runtime->GetInputFloat(cb.handle,clicked)==0.0f);
    (void)mouse.DispatchPointerDown({107.0f,22.0f});
    (void)mouse.DispatchPointerUp({107.0f,22.0f});
    CHECK_TRUE(ca.runtime->GetInputFloat(ca.handle,clicked)==0.0f && cb.runtime->GetInputFloat(cb.handle,clicked)==1.0f);
    (void)mouse.DispatchPointerMove({5.0f,65.0f});
    CHECK_TRUE(cb.runtime->GetInputFloat(cb.handle,0u)==0.0f);
    const auto boundView=aero::motion::CreateMotionSceneNode(world);
    CHECK_TRUE(aero::motion::SetMotionDocumentByIndex(world, boundView,finalDoc,1u,1u));
    CHECK_TRUE(!aero::motion::SetMotionNumber(world, boundView,"PanelHovered",1.0f));
    CHECK_TRUE(aero::motion::SetMotionBool(world, boundView,"PanelHovered",true));
    const auto bound = aero::motion::ResolveMotionEditorInstance(world, boundView);
    CHECK_TRUE(bound.IsValid() && runtime->GetInputFloat(bound,0u)==1.0f);
    CHECK_TRUE(editor.GetMotionVectorPaints(1u).front().style==2u);

    // Export the live unsaved editor bytes as a runnable AMOB without
    // retargeting the current document or touching an existing destination.
    const ScopedTempDir copyProject("motion_interactive_copy");
    const auto originalPath=copyProject.path/"Source.amob";
    const auto copyPath=copyProject.path/"Source.interactive.amob";
    CHECK_TRUE(aero_studio::detail::WriteFileUtf8(originalPath,
        std::string_view(reinterpret_cast<const char*>(bytes.data()),bytes.size())));
    WorkbenchConfig copyCfg{};
    copyCfg.studioRootDir=AEROSTUDIO_ROOT_DIR; copyCfg.stdlibDllPath=AEROGUI_STDLIB_DLL_PATH;
    copyCfg.headless=true; copyCfg.autoSpawnEngineDaemon=false; copyCfg.preferSoftwareRasterizer=true;
    copyCfg.uiBackend=aero::RequestedBackend::Software;
    copyCfg.preferencesPathOverride=copyProject.path/"prefs";
    StudioWorkbenchSession copySession(copyCfg);
    CHECK_TRUE(copySession.InitializeUI(&error) && copySession.OpenProject(copyProject.path,&error));
    EditorCommandPayload toOpen{};
    toOpen.assetPath="Source.amob";
    CHECK_TRUE(copySession.ExecuteCommand("motion_open",toOpen));
    auto& copyEditor=copySession.MotionEditor();
    CHECK_TRUE(copyEditor.SelectArtboard(1u) && copyEditor.SetHostBinding("UnsavedAlias",0u));
    std::vector<std::uint8_t> unsaved;
    CHECK_TRUE(copyEditor.ExportAmobBytes(unsaved,&error) && unsaved!=bytes);
    const auto currentPath=copyEditor.ActiveFilePath();
    CHECK_TRUE(copySession.ExecuteCommand("motion_export_interactive_copy"));
    CHECK_TRUE(copyEditor.ActiveFilePath()==currentPath);
    auto copied=std::make_shared<MotionDocumentOwner>();
    CHECK_TRUE(DecodeAmobFromFile(copyPath,*copied,&error));
    CHECK_TRUE(copied->View().artboards.size()==2u && copied->View().stateMachines.size()==2u &&
        copied->View().listeners.size()==3u);
    const auto copiedView=aero::motion::CreateMotionSceneNode(world);
    CHECK_TRUE(aero::motion::SetMotionDocumentByIndex(world, copiedView,copied,1u,1u));
    CHECK_TRUE(aero::motion::SetMotionBool(world, copiedView,"UnsavedAlias",true));
    EditorCommandPayload priorCopy{};
    priorCopy.assetPath="Source.interactive.amob";
    CHECK_TRUE(!copySession.ExecuteCommand("motion_export_interactive_copy",priorCopy));
    priorCopy.assetPath="Source.amob";
    CHECK_TRUE(!copySession.ExecuteCommand("motion_export_interactive_copy",priorCopy));
    CHECK_TRUE(copySession.ExecuteCommand("motion_export_interactive_copy"));
    CHECK_TRUE(std::filesystem::exists(copyProject.path/"Source.interactive-2.amob"));
    MotionDocumentOwner untouched;
    CHECK_TRUE(DecodeAmobFromFile(originalPath,untouched,&error));
    CHECK_TRUE(untouched.View().vmFields.size()+1u==copied->View().vmFields.size());
    return 0;
}

int TestMotionSvgImportAndTimeline() {
    using namespace aero_studio;
    using namespace aero::motion;
    const ScopedTempDir project("motion_svg_import");
    const auto source=project.path/"Editable.svg";
    const auto texture=project.path/"mesh-test.png";
    const std::uint8_t png[]={
        137, 80, 78, 71, 13, 10, 26, 10, 0, 0, 0, 13, 73, 72, 68, 82,
        0, 0, 0, 8, 0, 0, 0, 8, 8, 6, 0, 0, 0, 196, 15, 190,
        139, 0, 0, 1, 19, 73, 68, 65, 84, 120, 1, 1, 8, 1, 247, 254,
        0, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45, 93,
        255, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45, 93,
        255, 0, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45,
        93, 255, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45,
        93, 255, 0, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45, 93, 255, 213,
        45, 93, 255, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45, 93, 255, 213,
        45, 93, 255, 0, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45, 93, 255,
        213, 45, 93, 255, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45, 93, 255,
        213, 45, 93, 255, 0, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45, 93,
        255, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45, 93,
        255, 213, 45, 93, 255, 0, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45,
        93, 255, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45,
        93, 255, 213, 45, 93, 255, 0, 213, 45, 93, 255, 213, 45, 93, 255, 213,
        45, 93, 255, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45, 93, 255, 213,
        45, 93, 255, 213, 45, 93, 255, 0, 213, 45, 93, 255, 213, 45, 93, 255,
        213, 45, 93, 255, 213, 45, 93, 255, 213, 45, 93, 255, 213, 45, 93, 255,
        213, 45, 93, 255, 213, 45, 93, 255, 13, 218, 151, 129, 47, 139, 158, 219,
        0, 0, 0, 0, 73, 69, 78, 68, 174, 66, 96, 130,
    };
    {
        std::ofstream out(texture,std::ios::binary);
        out.write(reinterpret_cast<const char*>(png),sizeof(png));
        CHECK_TRUE(out.good());
    }
    CHECK_TRUE(aero_studio::detail::WriteFileUtf8(source,R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 80 40">
      <defs><linearGradient id="g"><stop offset="0" stop-color="#123"/><stop offset="1" stop-color="#fed"/></linearGradient></defs>
      <g transform="translate(2 3)"><path id="shape" fill="url(#g)" d="M0 0 C10 0 20 0 20 10 A5 5 0 0 1 10 15 Z"/></g>
      <text><textPath href="#unresolved-text-path">Missing path</textPath></text></svg>)svg"));
    WorkbenchConfig cfg{};
    cfg.studioRootDir=AEROSTUDIO_ROOT_DIR; cfg.stdlibDllPath=AEROGUI_STDLIB_DLL_PATH;
    cfg.headless=true; cfg.autoSpawnEngineDaemon=false; cfg.preferSoftwareRasterizer=true;
    cfg.uiBackend=aero::RequestedBackend::Software;
    cfg.preferencesPathOverride=project.path/"prefs";
    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error));
    CHECK_TRUE(session.OpenProject(project.path,&error));
    EditorCommandPayload p{};
    p.assetPath=source.string();
    p.SetExtraString("targetFolder","Motion");
    p.SetExtraBool("openAfterImport",false);
    CHECK_TRUE(session.ExecuteCommand("motion_import_rive",p));
    MotionDocumentOwner saved;
    CHECK_TRUE(DecodeAmobFromFile(project.path/"Motion/Editable.amob",saved,&error));
    const auto& view=saved.View();
    CHECK_TRUE(view.artboards.size()==1u && view.artboards[0].width==80.0f && view.artboards[0].height==40.0f);
    CHECK_TRUE(!view.paths.empty() && view.pathVertices.size()>=3u);
    CHECK_TRUE(std::any_of(view.paints.begin(),view.paints.end(),[](const auto& paint) {
        return paint.style==MotionPaintStyle::LinearGradient && paint.stopsRange.count==2u;
    }));
    CHECK_TRUE(std::any_of(session.ConsoleEntries().begin(),session.ConsoleEntries().end(),[](const auto& entry) {
        return entry.message.find("text")!=std::string::npos;
    }));
    CHECK_TRUE(SeedBlankAmobInTempWorkspace(project.path));
    EditorCommandPayload open{};
    open.assetPath=(project.path/"animations/NewMotion1.amob").string();
    CHECK_TRUE(session.ExecuteCommand("motion_open",open));
    EditorCommandPayload rate{}, animate{};
    rate.SetExtraDouble("fps",24.0);
    animate.textPayload="animate";
    CHECK_TRUE(session.ExecuteCommand("motion_set_clip_group",rate));
    CHECK_TRUE(session.ExecuteCommand("motion_set_stage_mode",animate));
    auto& host=session.AppHost();
    aero::UnifiedValue result{};
    CHECK_TRUE(host.InvokeScriptMethod(host.RootScriptObject(),"HostAnimTimelineFrameStepSeconds",{aero::UnifiedValue{false}},&result));
    float frame=0.0f;
    CHECK_TRUE(result.tryGetFloat(frame) && std::fabs(frame-(1.0/24.0))<1e-5);
    CHECK_TRUE(host.InvokeScriptMethod(host.RootScriptObject(),"HostSetAnimCurveView",{aero::UnifiedValue{true}}));
    CHECK_TRUE(host.InvokeScriptMethod(host.RootScriptObject(),"HostVisibleNumericCurveCount",{},&result));
    std::int64_t visible=0;
    CHECK_TRUE(result.tryGetInt64(visible) && visible>=2);
    EditorCommandPayload design{}, makeMesh{};
    design.textPayload="design";
    makeMesh.assetPath="mesh-test.png";
    CHECK_TRUE(session.ExecuteCommand("motion_set_stage_mode",design));
    CHECK_TRUE(session.ExecuteCommand("motion_add_image_mesh",makeMesh));
    const auto shape=session.MotionEditor().SelectedNodeIndex();
    const auto points=session.MotionEditor().GetImageMeshPoints(shape,0u);
    CHECK_TRUE(points.size()==4u);
    std::vector<std::uint8_t> meshBytes;
    CHECK_TRUE(session.MotionEditor().ExportAmobBytes(meshBytes,&error));
    MotionDocumentOwner meshDoc;
    CHECK_TRUE(DecodeAmobOwned(meshBytes.data(),meshBytes.size(),meshDoc,&error));
    CHECK_TRUE(meshDoc.View().meshes.size()==1u && meshDoc.View().meshIndices.size()==6u);
    CHECK_TRUE(meshDoc.View().ResolveString(meshDoc.View().meshes[0].imageAssetUri)=="mesh-test.png");
    EditorCommandPayload tool{}, zoom{};
    tool.textPayload="select";
    zoom.floatVal=300.0f;
    CHECK_TRUE(session.ExecuteCommand("motion_set_tool",tool));
    CHECK_TRUE(session.ExecuteCommand("motion_set_zoom",zoom));
    for (int i=0;i<4;++i) session.StepFrame(1.0f/60.0f);
    const auto& framePixels=session.LastMotionTearOffRgba();
    std::size_t colored=0u;
    for (std::size_t i=0u;i+3u<framePixels.size();i+=4u)
        colored+= std::abs(static_cast<int>(framePixels[i])-213)<=2 &&
                  std::abs(static_cast<int>(framePixels[i+1u])-45)<=2 &&
                  std::abs(static_cast<int>(framePixels[i+2u])-93)<=2;
    CHECK_TRUE(colored>3u); // The created quad draws its actual texture, not a solid fallback.
    EditorCommandPayload bitmapExport{};
    bitmapExport.assetPath="EmbeddedMeshExport.svg";
    CHECK_TRUE(session.ExecuteCommand("motion_export_svg",bitmapExport));
    std::ifstream bitmapSvg(project.path/"EmbeddedMeshExport.svg",std::ios::binary);
    CHECK_TRUE(bitmapSvg.good());
    const std::string content((std::istreambuf_iterator<char>(bitmapSvg)),std::istreambuf_iterator<char>{});
    CHECK_TRUE(content.find("<image")!=std::string::npos &&
        content.find("data:image/png;base64,iVBORw0KGgo")!=std::string::npos &&
        content.find("mesh-test.png")==std::string::npos);
    bitmapExport.assetPath="EmbeddedMeshExport.json";
    CHECK_TRUE(session.ExecuteCommand("motion_export_lottie",bitmapExport));
    std::ifstream bitmapLottie(project.path/"EmbeddedMeshExport.json",std::ios::binary);
    CHECK_TRUE(bitmapLottie.good());
    const std::string json((std::istreambuf_iterator<char>(bitmapLottie)),std::istreambuf_iterator<char>{});
    CHECK_TRUE(json.find("data:image/png;base64,iVBORw0KGgo")!=std::string::npos &&
        json.find("\"ty\":2")!=std::string::npos && json.find("mesh-test.png")==std::string::npos);
    EditorCommandPayload uv{};
    uv.SetExtraInt("nodeIndex",shape);
    uv.SetExtraInt("vertexIndex",0);
    uv.SetExtraDouble("u",0.15);
    uv.SetExtraDouble("v",0.10);
    CHECK_TRUE(session.ExecuteCommand("motion_set_image_mesh_uv",uv));
    const auto moved=session.MotionEditor().GetImageMeshPoints(shape,0u);
    CHECK_TRUE(moved.size()==points.size() && moved[0].x==points[0].x && moved[0].y==points[0].y &&
        std::abs(moved[0].u-0.15f)<1e-5f && std::abs(moved[0].v-0.10f)<1e-5f);
    CHECK_TRUE(session.ExecuteCommand("undo"));
    const auto restored=session.MotionEditor().GetImageMeshPoints(shape,0u);
    CHECK_TRUE(restored.size()==points.size() && restored[0].u==points[0].u && restored[0].v==points[0].v);
    const auto indicesBefore=session.MotionEditor().GetImageMeshTriangles(shape,0u);
    EditorCommandPayload unwrap{};
    unwrap.SetExtraInt("nodeIndex",shape);
    CHECK_TRUE(session.ExecuteCommand("motion_unwrap_image_mesh",unwrap));
    const auto packed=session.MotionEditor().GetImageMeshPoints(shape,0u);
    CHECK_TRUE(packed.size()==points.size() && session.MotionEditor().GetImageMeshTriangles(shape,0u)==indicesBefore);
    float minU=1.0f,maxU=0.0f,minV=1.0f,maxV=0.0f;
    for(std::size_t i=0;i<packed.size();++i) {
        CHECK_TRUE(packed[i].x==points[i].x && packed[i].y==points[i].y);
        minU=std::min(minU,packed[i].u); maxU=std::max(maxU,packed[i].u);
        minV=std::min(minV,packed[i].v); maxV=std::max(maxV,packed[i].v);
    }
    CHECK_TRUE(std::abs(minU-0.05f)<1e-5f && std::abs(minV-0.05f)<1e-5f &&
               std::abs(maxU-0.95f)<1e-5f && std::abs(maxV-0.95f)<1e-5f);
    CHECK_TRUE(session.ExecuteCommand("undo"));
    const auto unwrappedUndo=session.MotionEditor().GetImageMeshPoints(shape,0u);
    CHECK_TRUE(unwrappedUndo.size()==points.size() && unwrappedUndo[0].u==points[0].u &&
               unwrappedUndo[0].v==points[0].v);
    EditorCommandPayload seam{};
    seam.SetExtraInt("nodeIndex",shape);
    seam.SetExtraInt("vertexA",0);
    seam.SetExtraInt("vertexB",2);
    CHECK_TRUE(session.ExecuteCommand("motion_cut_image_mesh_uv_seam",seam));
    const auto split=session.MotionEditor().GetImageMeshPoints(shape,0u);
    const auto splitIndices=session.MotionEditor().GetImageMeshTriangles(shape,0u);
    CHECK_TRUE(split.size()==6u && splitIndices.size()==6u);
    for(const auto& point:split)
        CHECK_TRUE(std::any_of(points.begin(),points.end(),[&](const auto& prior){
            return point.x==prior.x && point.y==prior.y;
        }));
    CHECK_TRUE(session.ExecuteCommand("undo") &&
        session.MotionEditor().GetImageMeshPoints(shape,0u).size()==points.size());
    CHECK_TRUE(session.ExecuteCommand("redo") &&
        session.MotionEditor().GetImageMeshTriangles(shape,0u)==splitIndices);
    return 0;
}
