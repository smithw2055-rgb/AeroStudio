motion_editor_result_t MotionEditor_AddVectorPath(
    motion_editor_session_t session,
    const motion_editor_path_anchor_t* anchors,
    uint32_t count,
    uint8_t closed,
    uint32_t* out_node_local_idx) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (count < (closed ? 3u : 2u) || count > 4096u || !anchors) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "A vector path requires 2 open or 3 closed anchors");
    }
    float minX = anchors[0].x, minY = anchors[0].y;
    float maxX = minX, maxY = minY;
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto& a = anchors[i];
        if (!std::isfinite(a.x) || !std::isfinite(a.y) || !std::isfinite(a.handle_x) || !std::isfinite(a.handle_y) ||
            std::max({std::fabs(a.x), std::fabs(a.y), std::fabs(a.handle_x), std::fabs(a.handle_y)}) > 1.0e7f) {
            return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "Invalid vector anchor or Bezier handle");
        }
        minX = std::min(minX, a.x);
        minY = std::min(minY, a.y);
        maxX = std::max(maxX, a.x);
        maxY = std::max(maxY, a.y);
    }
    if (maxX - minX <= 0.001f && maxY - minY <= 0.001f) {
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "Vector path anchors cannot all coincide");
    }

    std::lock_guard<std::mutex> lock(session->mutex);
    auto& b = session->builder;
    if (!session->loaded || session->artboardIdx >= b.artboards.size()) {
        return SetErr(MOTION_EDITOR_ERR_NOT_LOADED, "no document loaded");
    }
    auto& ab = b.artboards[session->artboardIdx];
    const auto localIdx = ab.nodesRange.count;

    MotionNodeDef node{};
    std::string name = "Vector Path";
    const auto* view = session->ActiveRuntime()->GetDocumentView(session->ActiveHandle());
    for (std::uint32_t suffix = 2u; view; ++suffix) {
        bool nameExists = false;
        const auto nodes = view->nodes.subspan(ab.nodesRange.offset, localIdx);
        for (const auto& existing : nodes) {
            if (view->ResolveString(existing.name) == name) {
                nameExists = true;
                break;
            }
        }
        if (!nameExists) break;
        name = "Vector Path " + std::to_string(suffix);
    }
    node.name = b.InternString(name);
    node.kind = MotionNodeKind::Shape;
    node.x = (minX + maxX) * 0.5f;
    node.y = (minY + maxY) * 0.5f;

    MotionPathDef contour{};
    contour.closed = closed ? 1u : 0u;
    contour.verticesRange = {static_cast<std::uint32_t>(b.pathVertices.size()), count};
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto& a = anchors[i];
        MotionPathVertexDef v{};
        v.x = a.x - node.x;
        v.y = a.y - node.y;
        if (a.handle_x != 0.0f || a.handle_y != 0.0f) {
            v.inX = -a.handle_x;
            v.inY = -a.handle_y;
            v.outX = a.handle_x;
            v.outY = a.handle_y;
            v.vertexFlags = 1u; // Mirrored cubic tangent, relative to the anchor.
        }
        b.pathVertices.push_back(v);
    }
    node.pathsRange = {static_cast<std::uint32_t>(b.paths.size()), 1u};
    b.paths.push_back(contour);

    node.paintsRange = {static_cast<std::uint32_t>(b.paints.size()), closed ? 2u : 1u};
    if (closed) {
        MotionPaintDef fill{};
        fill.style = MotionPaintStyle::Solid;
        fill.solidArgb = 0xFF4079D4u;
        b.paints.push_back(fill);
    }
    MotionPaintDef stroke{};
    stroke.style = MotionPaintStyle::Solid;
    stroke.isStroke = 1u;
    stroke.solidArgb = 0xFFBBDFFFu;
    stroke.strokeThickness = 2.5f;
    stroke.strokeCap = 1u;
    stroke.strokeJoin = 1u;
    b.paints.push_back(stroke);

    const auto globalIdx = InsertArtboardNode(b, session->artboardIdx, node);
    if (ab.renderOrderRange.count == 0u && localIdx > 0u) {
        // An empty order means "draw all" in the renderer. Preserve that
        // behavior when creating the first explicit draw-order entry.
        ab.renderOrderRange = {static_cast<std::uint32_t>(b.u32Indices.size()), localIdx};
        for (std::uint32_t i = 0; i < localIdx; ++i) {
            b.u32Indices.push_back(ab.nodesRange.offset + i);
        }
    }
    AppendU32IndexToRange(b, ab.renderOrderRange, globalIdx);

    std::string err;
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    if (out_node_local_idx) *out_node_local_idx = localIdx;
    ClearErr();
    return MOTION_EDITOR_OK;
}

