int TestMotionSolidMask() {
    using namespace aero;
    using namespace aero::motion;
    MotionDocumentBuilder b;
    MotionArtboardDef board{};
    board.width=board.height=100;
    board.nodesRange={0u,6u}; board.renderOrderRange={0u,1u};
    board.defaultStateMachineIdx=0u; board.stateMachinesRange={0u,1u};
    b.artboards.push_back(board);
    b.u32Indices={5u};
    for (std::uint32_t i=0;i<6u;++i) {
        MotionNodeDef n{};
        n.kind=MotionNodeKind::Shape;
        n.x=50; n.y=50;
        n.pathsRange={i,1u};
        MotionPathDef path{};
        path.kind=MotionPathKind::Rectangle;
        path.width=path.height=80;
        if (i==3u) {path.width=40; n.x=55;}
        if (i==4u) {path.height=40; n.y=55;}
        if (i==0u || i==5u) {
            n.paintsRange={static_cast<std::uint32_t>(b.paints.size()),1u};
            MotionPaintDef paint{};
            paint.style=MotionPaintStyle::Solid;
            paint.solidArgb=i==0u?0x80ff0000u:0xffffffffu;
            b.paints.push_back(paint);
        }
        if (i==5u) n.clipsRange={0u,5u};
        b.paths.push_back(path);
        b.nodes.push_back(n);
    }
    for (std::uint32_t i=0;i<5u;++i) {
        MotionClipRefDef ref{};
        ref.sourceNodeIdx=i;
        ref.maskMode=i==0u?MotionMaskMode::Luminance:MotionMaskMode::Geometric;
        b.clipRefs.push_back(ref);
    }
    MotionStateMachineDef machine{};
    machine.inputsRange={0u,1u};
    b.stateMachines.push_back(machine);
    MotionSmInputDef state{};
    state.kind=MotionSmInputKind::Bool;
    b.smInputs.push_back(state);
    MotionListenerDef listener{};
    listener.targetNodeIdx=5u; listener.stateMachineIdx=0u; listener.inputIdx=0u;
    listener.eventType=5u; listener.actionType=1u; listener.value=1;
    b.listeners.push_back(listener);

    VisualWorld world;
    const auto view=aero::motion::CreateMotionSceneNode(world);
    world.SetRoot(view);
    CHECK_TRUE(world.SetSize(view,100,100));
    const auto attach=[&]() {
        auto doc=std::make_shared<MotionDocumentOwner>();
        if (!b.BuildOwner(*doc) || !aero::motion::SetMotionDocumentByIndex(world, view,doc,0u,0u)) return false;
        world.UpdateLayout(100,100);
        return true;
    };
    UIResourceStore resources;
    auto render=[&](bool withResources=true) {
        PagedRenderTree tree;
        VisualRenderAdapter adapter;
        (void)adapter.BuildPagedRenderTree(world,nullptr,tree,withResources?&resources:nullptr);
        std::vector<std::uint8_t> rgba;
        SoftwareRasterizer::RasterizeTreeToRgba8(tree,100u,100u,rgba,Color{0,0,0,0});
        return rgba;
    };
    const auto isVisible=[&](float x,float y){return aero::motion::PickMotionListenerTarget(world, view,{x,y})!=kMotionInvalidIndex;};
    CHECK_TRUE(attach());
    auto rgba=render();
    const auto alpha=[&](std::size_t x,std::size_t y){return rgba[4u*(y*100u+x)+3u];};
    CHECK_TRUE(rgba.size()==100u*100u*4u);
    CHECK_TRUE(isVisible(50,50) && !isVisible(25,50) && !isVisible(50,25));
    CHECK_TRUE(alpha(50u,50u)>=25u && alpha(50u,50u)<=29u);
    CHECK_TRUE(alpha(25u,50u)==0u && alpha(50u,25u)==0u);

    // Black in an alpha mask remains half opaque, but black in a luminance mask is empty.
    b.paints[0].solidArgb=0x80000000u;
    CHECK_TRUE(attach());
    rgba=render();
    CHECK_TRUE(rgba.size()==100u*100u*4u && alpha(50u,50u)==0u && !isVisible(50,50));
    b.clipRefs[0].maskMode=MotionMaskMode::Alpha;
    CHECK_TRUE(attach());
    rgba=render();
    CHECK_TRUE(rgba.size()==100u*100u*4u && alpha(50u,50u)>=126u && alpha(50u,50u)<=130u && isVisible(50,50));
    MotionPaintDef gradient{};
    gradient.style=MotionPaintStyle::LinearGradient;
    gradient.gradX0=-5; gradient.gradX1=15; gradient.stopsRange={0u,2u};
    b.paints.insert(b.paints.begin()+1,gradient);
    b.paintStops={{0.0f,0x00ffffffu},{1.0f,0xffffffffu}};
    b.nodes[0].paintsRange.count=2u;
    b.nodes[5].paintsRange.offset=2u;
    b.paints[0].solidArgb=0x40ffffffu;
    CHECK_TRUE(attach());
    rgba=render();
    CHECK_TRUE(rgba.size()==100u*100u*4u && alpha(40u,50u)>=60u && alpha(40u,50u)<=68u);
    CHECK_TRUE(alpha(55u,50u)>=153u && alpha(55u,50u)<=171u && isVisible(55,50));
    b.paints[0].solidArgb=0x00ffffffu;
    CHECK_TRUE(attach());
    rgba=render();
    CHECK_TRUE(rgba.size()==100u*100u*4u && alpha(40u,50u)==0u && !isVisible(40,50));
    CHECK_TRUE(alpha(55u,50u)>=120u && alpha(55u,50u)<=138u && isVisible(55,50));
    // Independently translated mask shapes overlap, then apply once to the
    // isolated destination (two opaque fill paints, not two masked draws).
    b.artboards[0].nodesRange.count=9u;
    MotionNodeDef group{};
    group.childrenRange={1u,2u};
    b.nodes.push_back(group);
    MotionNodeDef layer{};
    layer.kind=MotionNodeKind::Shape; layer.parentNodeIdx=6u;
    layer.x=45; layer.y=50; layer.pathsRange={6u,1u}; layer.paintsRange={3u,1u};
    b.nodes.push_back(layer);
    layer.x=55; b.nodes.push_back(layer);
    b.u32Indices={5u,7u,8u};
    b.paths.push_back(b.paths[0]);
    b.paths[6].width=24;
    auto solid=b.paints[2];
    solid.solidArgb=0x80ffffffu;
    b.paints.push_back(solid);
    b.paints.push_back(b.paints[2]);
    b.nodes[5].paintsRange={4u,2u};
    b.paints.push_back(b.paints[2]);
    b.clipRefs[0].sourceNodeIdx=6u;
    CHECK_TRUE(attach());
    rgba=render();
    CHECK_TRUE(rgba.size()==100u*100u*4u && alpha(38u,50u)>=124u && alpha(38u,50u)<=132u);
    CHECK_TRUE(alpha(49u,50u)>=188u && alpha(49u,50u)<=196u && isVisible(49,50));
    CHECK_TRUE(alpha(70u,50u)==0u && !isVisible(70,50));
    // A standard VisualWorld supplies its own resource store when no override is passed.
    rgba=render(false);
    CHECK_TRUE(rgba.size()==100u*100u*4u && alpha(49u,50u)>=188u && alpha(49u,50u)<=196u);
    // Parent soft mask over the existing independently composited group mask.
    // At x49 the group is .75 and the parent's shape is .5: .375 final alpha.
    MotionNodeDef ancestor{};
    ancestor.clipsRange={5u,1u};
    b.nodes.push_back(ancestor);
    layer.parentNodeIdx=kMotionInvalidIndex;
    b.nodes.push_back(layer);
    MotionClipRefDef parentSoft{};
    parentSoft.sourceNodeIdx=10u;
    parentSoft.maskMode=MotionMaskMode::Alpha;
    b.clipRefs.push_back(parentSoft);
    b.nodes[5].parentNodeIdx=9u;
    b.artboards[0].nodesRange.count=11u;
    CHECK_TRUE(attach());
    rgba=render();
    CHECK_TRUE(rgba.size()==100u*100u*4u && alpha(49u,50u)>=92u && alpha(49u,50u)<=101u && isVisible(49,50));
    CHECK_TRUE(alpha(38u,50u)==0u && !isVisible(38,50));
    // A painted mask child has its own independent soft mask. The child
    // contributes .25 at overlap and the other contributes .5 => .625.
    b.nodes[5].parentNodeIdx=kMotionInvalidIndex;
    b.nodes[7].clipsRange={5u,1u};
    CHECK_TRUE(attach());
    rgba=render();
    CHECK_TRUE(rgba.size()==100u*100u*4u && alpha(49u,50u)>=155u && alpha(49u,50u)<=164u && isVisible(49,50));
    CHECK_TRUE(alpha(38u,50u)==0u && !isVisible(38,50));

    // Child 7 -> mask 10 -> outer group 6 -> child 7 must fail closed.
    MotionClipRefDef cycle{};
    cycle.sourceNodeIdx=6u;
    cycle.maskMode=MotionMaskMode::Alpha;
    b.nodes[10].clipsRange={6u,1u};
    b.clipRefs.push_back(cycle);
    CHECK_TRUE(attach());
    rgba=render();
    CHECK_TRUE(rgba.size()==100u*100u*4u && alpha(49u,50u)==0u && !isVisible(49,50));
    return 0;
}
