int TestMotionEditableTextPersistence() {
    using namespace aero;
    using namespace aero::motion;
    MotionDocumentBuilder builder;
    MotionArtboardDef artboard{};
    artboard.name=builder.InternString("Text Board");
    artboard.width=128.0f;
    artboard.height=64.0f;
    artboard.nodesRange={0u,1u};
    artboard.renderOrderRange={0u,1u};
    builder.artboards.push_back(artboard);
    builder.u32Indices={0u};
    MotionNodeDef node{};
    node.kind=MotionNodeKind::Shape;
    node.name=builder.InternString("Editable Caption");
    node.x=6.0f;
    node.y=32.0f;
    builder.nodes.push_back(node);
    MotionTextDef text{};
    text.ownerNodeIdx=0u;
    text.text=builder.InternString("A");
    text.fontSize=20.0f;
    text.argb=0xFFEEAA44u;
    builder.texts.push_back(text);
    const auto render=[&](const char* expected,std::uint32_t& glyphVertices)->bool {
        std::vector<std::uint8_t> bytes;
        if (!builder.BuildAmobBytes(bytes,nullptr)) return false;
        auto owner=std::make_shared<MotionDocumentOwner>();
        if (!DecodeAmobOwned(bytes.data(),bytes.size(),*owner,nullptr)) return false;
        const auto& view=owner->View();
        if (view.texts.size()!=builder.texts.size() || view.texts.empty() || !view.paths.empty() ||
            view.ResolveString(view.texts[0].text)!=expected || view.texts[0].fontSize!=20.0f ||
            view.texts[0].argb!=0xFFEEAA44u) return false;
        VisualWorld world;
        const auto root=aero::motion::CreateMotionSceneNode(world);
        world.SetRoot(root);
        world.SetSize(root,128.0f,64.0f);
        if (!aero::motion::SetMotionDocument(world, root,owner)) return false;
        world.UpdateLayout(128.0f,64.0f);
        PagedRenderTree tree;
        VisualRenderAdapter renderer;
        (void)renderer.BuildPagedRenderTree(world,nullptr,tree,&UIResourceStore::Default());
        for (std::uint32_t i=0;i<tree.NodeCount();++i) {
            const auto* glyph=tree.GetNode(i);
            if (glyph && glyph->primType==AeroPrimType::SdfTextGlyph) glyphVertices+=glyph->vertexCount;
        }
        std::vector<std::uint8_t> rgba;
        SoftwareRasterizer::RasterizeTreeToRgba8(tree,128u,64u,rgba,Color{0,0,0,0});
        if (rgba.size()!=128u*64u*4u) return false;
        bool colored=false,blue=false;
        for (std::size_t i=0u;i+3u<rgba.size();i+=4u) {
            if (rgba[i+3u]<=16u) continue;
            colored=true;
            blue=blue || rgba[i+2u]>rgba[i]+10u;
        }
        return colored && glyphVertices>0u && (builder.texts.size()==1u || blue);
    };
    std::uint32_t single=0u,multiple=0u;
    CHECK_TRUE(render("A",single));
    builder.texts[0].text=builder.InternString("AMOB");
    CHECK_TRUE(render("AMOB",multiple) && multiple>single);
    aero_studio::EditorTransactionBus bus;
    aero_studio::MotionAuthoringController editor(bus);
    const auto load=[&]() {
        std::vector<std::uint8_t> bytes;
        return builder.BuildAmobBytes(bytes,nullptr) && editor.LoadAmobBytes(bytes.data(),bytes.size(),0u,0u,nullptr);
    };
    CHECK_TRUE(load());
    aero_studio::MotionAuthoringController::MotionVectorCanvasBounds oneLine{},multiLine{};
    CHECK_TRUE(editor.GetVectorCanvasBounds(0u,oneLine));
    builder.texts[0].text=builder.InternString("A\nAMOB");
    builder.texts[0].anchor=2u;
    builder.nodes[0].x=110.0f;
    std::uint32_t multilineGlyphs=0u;
    CHECK_TRUE(render("A\nAMOB",multilineGlyphs) && multilineGlyphs>multiple);
    CHECK_TRUE(load() && editor.GetVectorCanvasBounds(0u,multiLine));
    CHECK_TRUE(multiLine.bottom>oneLine.bottom+10.0f && multiLine.left<0.0f);
    // The short first line is right-aligned independently. The same X hits
    // the longer second line but not the blank opening in the first line.
    const float hitX=110.0f+multiLine.left+5.0f;
    CHECK_TRUE(editor.PickVectorNodeAtArtboardPoint(hitX,32.0f-8.0f,0.0f)==MOTION_EDITOR_INVALID_INDEX);
    CHECK_TRUE(editor.PickVectorNodeAtArtboardPoint(hitX,32.0f+multiLine.bottom-8.0f,0.0f)==0u);
    builder.nodes[0].x=8.0f;
    builder.texts[0].anchor=0u;
    builder.texts[0].text=builder.InternString("A");
    CHECK_TRUE(load() && editor.GetVectorCanvasBounds(0u,oneLine));
    MotionTextDef inlineSpan=builder.texts[0];
    inlineSpan.text=builder.InternString("MMMM");
    inlineSpan.argb=0xFF3377FFu;
    inlineSpan.fontSize=13.0f;
    builder.texts.push_back(inlineSpan);
    std::uint32_t mixedGlyphs=0u;
    CHECK_TRUE(render("A",mixedGlyphs) && mixedGlyphs>multiple);
    CHECK_TRUE(load() && editor.GetVectorCanvasBounds(0u,multiLine));
    CHECK_TRUE(multiLine.right>oneLine.right+12.0f);
    CHECK_TRUE(editor.PickVectorNodeAtArtboardPoint(8.0f+multiLine.right-6.0f,24.0f,0.0f)==0u);
    builder.texts.resize(1u);
    builder.texts[0].text=builder.InternString("AM");
    builder.nodes[0].x=builder.nodes[0].y=0.0f;
    builder.artboards[0].nodesRange.count=2u;
    MotionNodeDef guide{};
    guide.kind=MotionNodeKind::Shape;
    guide.pathsRange={0u,1u};
    guide.hidden=1u;
    builder.nodes.push_back(guide);
    MotionPathDef guidePath{};
    guidePath.verticesRange={0u,2u};
    guidePath.closed=0u;
    builder.paths.push_back(guidePath);
    MotionPathVertexDef start{},end{};
    start.x=end.x=40.0f; start.y=4.0f; end.y=60.0f;
    builder.pathVertices={start,end};
    MotionTextPathDef bound{};
    bound.ownerNodeIdx=0u; bound.pathNodeIdx=1u; bound.startOffset=4.0f;
    builder.textPaths.push_back(bound);
    aero_studio::MotionAuthoringController::MotionVectorCanvasBounds forwardBounds{};
    for (std::uint8_t side : {std::uint8_t{0u},std::uint8_t{1u}}) {
        builder.textPaths[0].side=side;
        std::vector<std::uint8_t> pathBytes;
        CHECK_TRUE(builder.BuildAmobBytes(pathBytes,nullptr));
        MotionDocumentOwner pathOwner;
        CHECK_TRUE(DecodeAmobOwned(pathBytes.data(),pathBytes.size(),pathOwner,nullptr) &&
            pathOwner.View().textPaths.size()==1u && pathOwner.View().textPaths[0].startOffset==4.0f && pathOwner.View().textPaths[0].side==side);
        CHECK_TRUE(load() && editor.GetVectorCanvasBounds(0u,multiLine));
        CHECK_TRUE(multiLine.left>20.0f && multiLine.bottom>20.0f);
        if (side==0u) {
            forwardBounds=multiLine;
        } else {
            // An open vertical guide reverses both tangent axes. Every glyph's
            // AABB must rotate 180 degrees around the guide's midpoint (40,32).
            CHECK_TRUE(std::fabs(multiLine.left+forwardBounds.right-80.0f)<0.05f &&
                std::fabs(multiLine.right+forwardBounds.left-80.0f)<0.05f &&
                std::fabs(multiLine.top+forwardBounds.bottom-64.0f)<0.05f &&
                std::fabs(multiLine.bottom+forwardBounds.top-64.0f)<0.05f);
        }
        CHECK_TRUE(editor.PickVectorNodeAtArtboardPoint(5.0f,5.0f,0.0f)==MOTION_EDITOR_INVALID_INDEX);
        const float hitX=(forwardBounds.left+forwardBounds.right)*0.5f;
        const float hitY=forwardBounds.top+5.0f;
        CHECK_TRUE(editor.PickVectorNodeAtArtboardPoint(side==0u ? hitX : 80.0f-hitX,
            side==0u ? hitY : 64.0f-hitY,0.0f)==0u);
        auto pathDoc=std::make_shared<MotionDocumentOwner>();
        CHECK_TRUE(DecodeAmobOwned(pathBytes.data(),pathBytes.size(),*pathDoc,nullptr));
        VisualWorld pathWorld;
        const auto pathRoot=aero::motion::CreateMotionSceneNode(pathWorld);
        pathWorld.SetRoot(pathRoot);
        pathWorld.SetSize(pathRoot,128.0f,64.0f);
        CHECK_TRUE(aero::motion::SetMotionDocument(pathWorld, pathRoot,pathDoc));
        pathWorld.UpdateLayout(128.0f,64.0f);
        PagedRenderTree pathTree;
        VisualRenderAdapter pathRenderer;
        (void)pathRenderer.BuildPagedRenderTree(pathWorld,nullptr,pathTree,&UIResourceStore::Default());
        unsigned rotated=0u;
        for (std::uint32_t i=0u;i<pathTree.NodeCount();++i) {
            const auto* glyph=pathTree.GetNode(i);
            if (glyph && glyph->primType==AeroPrimType::SdfTextGlyph && std::fabs(glyph->m00)<0.01f &&
                (side==0u ? glyph->m10>0.9f : glyph->m10<-0.9f)) ++rotated;
        }
        CHECK_TRUE(rotated==2u);
    }
    return 0;
}
