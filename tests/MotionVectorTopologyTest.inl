// Included by authoring_controllers_tests.cpp after the other Motion cases.
int TestMotionVectorTopology() {
    using namespace aero::motion;
    MotionDocumentBuilder b;
    MotionArtboardDef main{}, other{};
    main.name = b.InternString("Main"); main.nodesRange = {0u, 7u}; main.clipsRange = {0u, 1u};
    other.name = b.InternString("Second"); other.nodesRange = {7u, 2u};
    b.artboards = {main, other};
    b.nodes.resize(9u);
    for (auto& n : b.nodes) n.name = b.InternString("Node");
    const auto addShape = [&](std::uint32_t idx, std::uint32_t parent, Range32 paths) {
        b.nodes[idx].kind = MotionNodeKind::Shape;
        b.nodes[idx].parentNodeIdx = parent;
        b.nodes[idx].pathsRange = paths;
    };
    addShape(1u, 0u, {0u, 2u});
    addShape(2u, 0u, {0u, 0u});
    addShape(4u, 0u, {3u, 1u});
    addShape(5u, 0u, {4u, 1u});
    addShape(8u, 7u, {5u, 1u});
    b.nodes[2].childrenRange = {0u, 1u}; b.u32Indices.push_back(3u);
    auto& child = b.nodes[3];
    child.parentNodeIdx = 2u; child.pathsRange = {2u, 1u};
    child.x = 10.0f; child.y = 20.0f; child.rotationRad = 1.57079632679f;
    child.scaleX = 2.0f; child.scaleY = 3.0f;
    b.nodes[6].sourceObjectId = 60u; b.nodes[6].parentNodeIdx = 5u;

    const auto path = [&](bool closed, std::initializer_list<MotionPathVertexDef> pts) {
        MotionPathDef p{};
        p.closed = closed ? 1u : 0u;
        p.verticesRange = {static_cast<std::uint32_t>(b.pathVertices.size()), static_cast<std::uint32_t>(pts.size())};
        b.paths.push_back(p);
        b.pathVertices.insert(b.pathVertices.end(), pts);
    };
    const auto v = [](float x, float y) {
        MotionPathVertexDef p{}; p.x = x; p.y = y; return p;
    };
    auto first = v(0.0f, 0.0f);
    first.inX = -12.0f; first.inY = -32.0f; first.outX = 12.0f; first.outY = 32.0f; first.vertexFlags = 1u;
    auto last = v(100.0f, 40.0f);
    last.inX = -40.0f; last.inY = 14.0f; last.vertexFlags = 4u;
    path(false, {first, last});
    path(true, {v(20.0f, 20.0f), v(70.0f, 20.0f), v(45.0f, 80.0f)});
    auto imported = v(2.0f, 4.0f);
    imported.outX = 4.0f; imported.outY = 5.0f; imported.vertexFlags = 4u;
    auto rounded = v(6.0f, 8.0f);
    rounded.inX = 3.0f;
    path(false, {imported, rounded, v(20.0f, 30.0f)});
    auto weighted = v(1.0f, 2.0f);
    weighted.vertexFlags = 8u; weighted.boneWeightsPacked = 255u;
    path(false, {weighted, v(20.0f, 31.0f), v(30.0f, 53.0f)});
    auto animated = v(12.0f, 9.0f);
    animated.sourceObjectId = 60u;
    path(false, {animated, v(90.0f, 105.0f), v(130.0f, 75.0f)});
    path(false, {v(22.0f, 33.0f), v(77.0f, 99.0f)});

    MotionTrackDef track{};
    track.targetNodeIdx = 6u; track.propTarget = MotionPropTarget::VertexX; track.keyFramesRange = {0u, 1u};
    b.tracks.push_back(track); b.keyFrames.emplace_back();
    MotionClipDef clip{}; clip.name = b.InternString("Vertex animation"); clip.tracksRange = {0u, 1u};
    b.clips.push_back(clip);

    std::vector<std::uint8_t> src;
    CHECK_TRUE(b.BuildAmobBytes(src));
    aero_studio::EditorTransactionBus bus;
    aero_studio::MotionAuthoringController motion(bus);
    std::string why;
    CHECK_TRUE(motion.LoadAmobBytes(src.data(), src.size()));
    CHECK_TRUE(!motion.IsVectorPointPathClosed(1u, 0u) && motion.IsVectorPointPathClosed(1u, 1u));
    const auto closeEnough = [](float a, float d) { return std::fabs(a - d) < 0.001f; };

    const auto eval = [](const auto& a, const auto& d, float t) {
        const float s = 1.0f - t;
        return std::array<float, 2>{s*s*s*a.x + 3.0f*s*s*t*(a.x+a.out_x) + 3.0f*s*t*t*(d.x+d.in_x) + t*t*t*d.x,
                                    s*s*s*a.y + 3.0f*s*s*t*(a.y+a.out_y) + 3.0f*s*t*t*(d.y+d.in_y) + t*t*t*d.y};
    };
    const auto before = motion.GetVectorPoints(1u);
    CHECK_TRUE(before.size() == 5u);
    constexpr float splitAt = 0.37f;
    const auto undoBefore = bus.Revision();
    CHECK_TRUE(motion.SplitVectorSegment(1u, 0u, 0u, splitAt, &why));
    CHECK_TRUE(bus.Revision() == undoBefore + 1u && why.empty());
    const auto after = motion.GetVectorPoints(1u);
    CHECK_TRUE(after.size() == 6u && after[0].flags == 2u && after[1].vertex_index == 1u);
    for (int i = 0; i <= 40; ++i) {
        const float u = static_cast<float>(i) / 40.0f;
        const auto orig = eval(before[0], before[1], u);
        const auto divided = u <= splitAt ? eval(after[0], after[1], u / splitAt)
                                          : eval(after[1], after[2], (u - splitAt) / (1.0f - splitAt));
        CHECK_TRUE(closeEnough(orig[0], divided[0]) && closeEnough(orig[1], divided[1]));
    }
    CHECK_TRUE(bus.Undo() && motion.GetVectorPoints(1u).size() == 5u);
    CHECK_TRUE(bus.Redo() && motion.GetVectorPoints(1u).size() == 6u);
    CHECK_TRUE(motion.SplitVectorSegment(1u, 1u, 2u, 0.25f));
    auto joined = motion.GetVectorPoints(1u);
    CHECK_TRUE(joined.size() == 7u && joined.back().path_index == 1u && joined.back().vertex_index == 3u);
    CHECK_TRUE(closeEnough(joined.back().x, 38.75f) && closeEnough(joined.back().y, 65.0f));
    CHECK_TRUE(motion.RemoveVectorPoint(1u, 1u, 3u));
    CHECK_TRUE(!motion.RemoveVectorPoint(1u, 1u, 2u, &why) && why.find("three points") != std::string::npos);
    CHECK_TRUE(motion.RemoveVectorPoint(1u, 0u, 1u));
    CHECK_TRUE(!motion.RemoveVectorPoint(1u, 0u, 1u, &why) && why.find("two points") != std::string::npos);
    CHECK_TRUE(!motion.SplitVectorSegment(1u, 0u, 1u, 0.4f, &why)); // No closing edge in an open path.
    CHECK_TRUE(!motion.SplitVectorSegment(1u, 0u, 0u, 0.0f, &why));

    auto childPoints = motion.GetVectorPoints(2u);
    CHECK_TRUE(childPoints.size() == 3u && closeEnough(childPoints[0].x, -2.0f) && closeEnough(childPoints[0].y, 24.0f));
    CHECK_TRUE(closeEnough(childPoints[0].out_x, -15.0f) && closeEnough(childPoints[0].out_y, 8.0f));
    CHECK_TRUE(closeEnough(childPoints[1].in_x, 3.0f)); // Scalar corner radius, not a transformed handle.
    childPoints[0].x += 3.0f; childPoints[0].y += 4.0f;
    CHECK_TRUE(motion.BeginLiveDrag() && motion.PatchVectorPointLive(2u, childPoints[0]) && motion.EndLiveDrag());
    CHECK_TRUE(!motion.SplitVectorSegment(2u, 0u, 0u, 0.5f, &why) && why.find("rounded") != std::string::npos);
    auto deniedRevision = bus.Revision();
    CHECK_TRUE(!motion.RemoveVectorPoint(4u, 0u, 1u, &why) && why.find("bone binding") != std::string::npos);
    CHECK_TRUE(!motion.SplitVectorSegment(5u, 0u, 0u, 0.5f, &why) && why.find("vertex animation") != std::string::npos);
    CHECK_TRUE(bus.Revision() == deniedRevision);

    std::vector<std::uint8_t> output;
    MotionDocumentOwner decoded;
    CHECK_TRUE(motion.ExportAmobBytes(output) && DecodeAmobOwned(output.data(), output.size(), decoded));
    const auto& doc = decoded.View();
    const auto& localChild = doc.pathVertices[doc.paths[2].verticesRange.offset];
    CHECK_TRUE(closeEnough(localChild.x, 4.0f) && closeEnough(localChild.y, 3.0f));
    CHECK_TRUE(closeEnough(localChild.outX, 4.0f) && closeEnough(localChild.outY, 5.0f));
    CHECK_TRUE(doc.artboards[1].nodesRange.offset == 7u && doc.nodes[8].pathsRange.offset == 5u);
    const auto preserved = doc.pathVertices.subspan(doc.paths[5].verticesRange.offset, doc.paths[5].verticesRange.count);
    CHECK_TRUE(preserved.size() == 2u && preserved[0].x == 22.0f && preserved[1].y == 99.0f);
    CHECK_TRUE(motion.LoadAmobBytes(output.data(), output.size(), 1u));
    CHECK_TRUE(motion.GetVectorPoints(1u).size() == 2u && motion.GetVectorPoints(1u).back().y == 99.0f);
    return 0;
}
