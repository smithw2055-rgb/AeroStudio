int TestMotionVectorPickingParity() {
    using namespace aero;
    using namespace aero::motion;
    using namespace aero_studio;
    MotionDocumentBuilder b;
    MotionArtboardDef board{};
    board.name = b.InternString("Vector picking parity");
    board.width = 192.0f;
    board.height = 128.0f;
    board.nodesRange = {0u, 9u};
    board.renderOrderRange = {8u, 6u};
    board.clipsRange = {0u, 1u};
    board.stateMachinesRange = {0u, 2u};
    board.defaultStateMachineIdx = 0u;
    board.defaultClipIdx = 0u;
    b.artboards.push_back(board);
    b.nodes.resize(9u);
    const char* names[] = {"Root","Clipped group","Invisible mask","Masked fill","Open stroke","Bone","Weighted fill","Other machine overlay","Decoration"};
    for (std::uint32_t i=0u;i<9u;++i) {
        b.nodes[i].name = b.InternString(names[i]);
        b.nodes[i].sourceObjectId = i;
        if (i) b.nodes[i].parentNodeIdx = i==3u ? 1u : 0u;
    }
    b.nodes[0].childrenRange = {0u,7u};
    b.nodes[1].childrenRange = {7u,1u};
    b.u32Indices = {1u,2u,4u,5u,6u,7u,8u,3u, 2u,3u,4u,6u,7u,8u};
    b.nodes[1].clipsRange = {0u,1u};
    MotionClipRefDef clipRef{};
    clipRef.sourceNodeIdx = 2u; // Inherited clipping; the mask paints nothing on its own.
    b.clipRefs.push_back(clipRef);
    const auto rect = [&](std::uint32_t node,float x,float y,float w,float h) {
        auto& n=b.nodes[node];
        n.kind=MotionNodeKind::Shape;
        n.x=x; n.y=y;
        n.pathsRange={static_cast<std::uint32_t>(b.paths.size()),1u};
        MotionPathDef p{};
        p.kind=MotionPathKind::Rectangle;
        p.width=w; p.height=h;
        b.paths.push_back(p);
    };
    const auto points = [&](std::uint32_t node, bool closed, std::initializer_list<std::pair<float,float>> xy, bool skinned) {
        auto& n=b.nodes[node];
        n.kind=MotionNodeKind::Shape;
        n.pathsRange={static_cast<std::uint32_t>(b.paths.size()),1u};
        MotionPathDef p{};
        p.kind=MotionPathKind::Points;
        p.closed=closed?1u:0u;
        p.verticesRange={static_cast<std::uint32_t>(b.pathVertices.size()),static_cast<std::uint32_t>(xy.size())};
        if (skinned) p.skinBonesRange={0u,2u};
        for (const auto& q:xy) {
            MotionPathVertexDef v{};
            v.x=q.first; v.y=q.second;
            if (skinned) { v.vertexFlags=8u; v.boneIndicesPacked=1u; v.boneWeightsPacked=255u; }
            b.pathVertices.push_back(v);
        }
        b.paths.push_back(p);
    };
    const auto paint = [&](std::uint32_t node,bool stroke) {
        b.nodes[node].paintsRange={static_cast<std::uint32_t>(b.paints.size()),1u};
        MotionPaintDef p{};
        p.style=MotionPaintStyle::Solid;
        p.solidArgb=0xff4488ccu;
        p.isStroke=stroke?1u:0u;
        p.strokeThickness=10.0f;
        p.strokeCap=0u;
        b.paints.push_back(p);
    };
    rect(2u,35.0f,40.0f,20.0f,42.0f);
    b.nodes[2].opacity=0.0f;
    rect(3u,35.0f,40.0f,60.0f,48.0f); paint(3u,false);
    points(4u,false,{{75.0f,26.0f},{111.0f,26.0f}},false); paint(4u,true);
    MotionPaintTrimDef trim{};
    trim.start=0.25f; trim.end=0.75f; trim.offset=0.10f; trim.sourceObjectId=5u;
    b.paintTrims.push_back(trim);
    b.paints.back().trimsRange={0u,1u};
    b.nodes[5].kind=MotionNodeKind::Bone;
    MotionSkinBoneDef bone{}; bone.boneNodeIdx=5u;
    b.skinBones={MotionSkinBoneDef{},bone};
    points(6u,true,{{134.0f,68.0f},{153.0f,68.0f},{153.0f,88.0f},{134.0f,88.0f}},true); paint(6u,false);
    rect(7u,35.0f,40.0f,8.0f,8.0f); paint(7u,false);
    rect(8u,35.0f,40.0f,8.0f,8.0f); paint(8u,false);

    MotionTrackDef track{};
    track.targetNodeIdx=5u; track.propTarget=MotionPropTarget::X;
    track.keyFramesRange={0u,2u};
    b.tracks.push_back(track);
    MotionKeyFrameDef from{}, to{};
    to.timeSec=1.0f; to.scalarValue=24.0f;
    b.keyFrames={from,to};
    MotionTrackDef trimTrack{};
    trimTrack.targetNodeIdx=5u; trimTrack.propTarget=MotionPropTarget::TrimOffset;
    trimTrack.keyFramesRange={2u,2u};
    b.tracks.push_back(trimTrack);
    from.scalarValue=0.10f; to.scalarValue=0.65f;
    b.keyFrames.push_back(from); b.keyFrames.push_back(to);
    MotionClipDef clip{};
    clip.name=b.InternString("Move bone");
    clip.tracksRange={0u,2u};
    b.clips.push_back(clip);
    MotionSmInputDef input{};
    input.name=b.InternString("Hover");
    input.kind=MotionSmInputKind::Bool;
    b.smInputs.push_back(input);
    MotionSmStateDef state{};
    state.name=b.InternString("Idle"); state.clipIdx=0u;
    b.smStates.push_back(state);
    MotionSmLayerDef layer{};
    layer.name=b.InternString("Base"); layer.statesRange={0u,1u};
    b.smLayers.push_back(layer);
    MotionStateMachineDef machine{};
    machine.name=b.InternString("Main"); machine.inputsRange={0u,1u}; machine.layersRange={0u,1u};
    b.stateMachines.push_back(machine);
    input.name=b.InternString("Other hover");
    b.smInputs.push_back(input);
    state.name=b.InternString("Other idle");
    b.smStates.push_back(state);
    layer.statesRange={1u,1u};
    b.smLayers.push_back(layer);
    machine.name=b.InternString("Other");
    machine.inputsRange={1u,1u};
    machine.layersRange={1u,1u};
    b.stateMachines.push_back(machine);
    MotionListenerDef inactive{};
    inactive.name=b.InternString("Inactive machine listener");
    inactive.targetNodeIdx=7u; inactive.stateMachineIdx=1u; inactive.inputIdx=0u;
    inactive.eventType=0u; inactive.actionType=1u; inactive.value=1.0f;
    b.listeners.push_back(inactive);
    for (const auto idx:{3u,4u,6u}) {
        MotionListenerDef listener{};
        listener.name=b.InternString("Hover Enter");
        listener.targetNodeIdx=idx; listener.inputIdx=0u;
        listener.eventType=0u; listener.actionType=1u; listener.value=1.0f;
        b.listeners.push_back(listener);
    }

    std::vector<std::uint8_t> bytes;
    std::string error;
    CHECK_TRUE(b.BuildAmobBytes(bytes,&error));
    auto owner=std::make_shared<MotionDocumentOwner>();
    CHECK_TRUE(DecodeAmobOwned(bytes.data(),bytes.size(),*owner,&error));
    VisualWorld world;
    const auto view=aero::motion::CreateMotionSceneNode(world);
    world.SetRoot(view);
    CHECK_TRUE(world.SetSize(view,192.0f,128.0f));
    CHECK_TRUE(aero::motion::SetMotionDocument(world, view,owner));
    world.UpdateLayout(192.0f,128.0f);
    auto* runtime=aero::motion::MotionRuntimeIfCreated(world);
    const auto h = aero::motion::ResolveMotionEditorInstance(world, view);
    CHECK_TRUE(runtime && h.IsValid());
    // Keep the state machine active: PlayMotionClip switches to standalone playback.
    const auto pose = [&](float dt) {
        (void)runtime->StepDeterministic(dt);
        return runtime->GetStateMachineIndex(h)==0u;
    };
    const auto hit = [&](Point p,std::uint32_t expected) {
        std::vector<MotionMat2D> transforms;
        runtime->ComputeArtboardNodeWorldMatrices(h,transforms);
        const auto studio=MotionAuthoringController::PickEvaluatedVectorNodeAtArtboardPoint(
            p.x,p.y,0.0f,owner->View(),0u,runtime->GetEvaluatedNodes(h),transforms,0u);
        const auto native=aero::motion::PickMotionListenerTarget(world, view,p);
        if (studio!=expected||native!=expected) {
            std::cerr<<"[parity] point=("<<p.x<<","<<p.y<<") expected="<<expected
                     <<" studio="<<studio<<" motionView="<<native<<"\n";
        }
        return studio==expected&&native==expected;
    };
    // Interior samples should also agree with what the native renderer actually paints.
    VisualRenderAdapter adapter;
    PagedRenderTree tree;
    std::vector<std::uint8_t> pixels;
    const auto raster = [&]() {
        tree.SetUseGpuVectorStencil(true);
        (void)adapter.BuildPagedRenderTree(world, nullptr, tree);
        SoftwareRasterizer::RasterizeTreeToRgba8(tree,192u,128u,pixels,Color{0,0,0,0});
        return pixels.size()==192u*128u*4u;
    };
    const auto painted = [&](std::uint32_t x,std::uint32_t y) {return pixels[(y*192u+x)*4u+3u]>127u;};
    CHECK_TRUE(pose(0.0f) && raster());
    CHECK_TRUE(painted(37u,47u) && !painted(55u,40u)); // Within and outside the inherited mask.
    CHECK_TRUE(painted(95u,29u) && !painted(95u,34u) && !painted(72u,26u));
    CHECK_TRUE(painted(145u,78u) && !painted(168u,78u));
    CHECK_TRUE(hit({35.0f,40.0f},3u)); // Through unbound decoration and inactive listener, inside an invisible mask.
    CHECK_TRUE(hit({55.0f,40.0f},kMotionInvalidIndex)); // Inside fill but clipped out.
    CHECK_TRUE(hit({95.0f,29.0f},4u)); // Open stroke; no fill to hit.
    CHECK_TRUE(hit({95.0f,34.0f},kMotionInvalidIndex));
    CHECK_TRUE(hit({72.0f,26.0f},kMotionInvalidIndex)); // Butt cap does not extend past the start.
    CHECK_TRUE(!painted(80u,26u) && !painted(108u,26u)); // Both trimmed ends are visibly absent.
    CHECK_TRUE(hit({80.0f,26.0f},kMotionInvalidIndex) && hit({108.0f,26.0f},kMotionInvalidIndex));
    CHECK_TRUE(hit({145.0f,78.0f},6u));
    CHECK_TRUE(hit({168.0f,78.0f},kMotionInvalidIndex));
    CHECK_TRUE(pose(1.0f));
    CHECK_TRUE(hit({145.0f,78.0f},kMotionInvalidIndex));
    CHECK_TRUE(hit({168.0f,78.0f},6u));
    CHECK_TRUE(raster());
    CHECK_TRUE(!painted(145u,78u) && painted(168u,78u));
    CHECK_TRUE(painted(78u,26u) && painted(110u,26u) && !painted(95u,26u));
    CHECK_TRUE(hit({78.0f,26.0f},4u) && hit({110.0f,26.0f},4u) && hit({95.0f,26.0f},kMotionInvalidIndex)); // Animated offset wraps.
    CHECK_TRUE(world.SetSize(view,384.0f,256.0f));
    world.UpdateLayout(384.0f,256.0f);
    CHECK_TRUE(aero::motion::PickMotionListenerTarget(world, view,{336.0f,156.0f})==6u);
    CHECK_TRUE(aero::motion::PickMotionListenerTarget(world, view,{290.0f,156.0f})==kMotionInvalidIndex);
    CHECK_TRUE(aero::motion::SetMotionStretch(world, view,Stretch::Uniform,StretchDirection::DownOnly));
    world.UpdateLayout(384.0f,256.0f);
    CHECK_TRUE(aero::motion::PickMotionListenerTarget(world, view,{264.0f,142.0f})==6u);
    CHECK_TRUE(aero::motion::PickMotionListenerTarget(world, view,{336.0f,156.0f})==kMotionInvalidIndex);
    CHECK_TRUE(world.SetSize(view,160.0f,112.0f));
    CHECK_TRUE(aero::motion::SetMotionStretch(world, view,Stretch::Uniform,StretchDirection::UpOnly));
    world.UpdateLayout(160.0f,112.0f);
    CHECK_TRUE(aero::motion::PickMotionListenerTarget(world, view,{152.0f,70.0f})==6u);
    CHECK_TRUE(aero::motion::PickMotionListenerTarget(world, view,{165.0f,70.0f})==kMotionInvalidIndex);

    EditorTransactionBus bus;
    MotionAuthoringController editor(bus);
    CHECK_TRUE(editor.LoadAmobBytes(bytes.data(),bytes.size(),0u,0u,&error));
    CHECK_TRUE(editor.PickVectorNodeAtArtboardPoint(35.0f,40.0f,0.0f)==8u); // Design can still select decoration.
    return 0;
}
