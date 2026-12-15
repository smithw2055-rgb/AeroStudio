// Included by MotionEditorCApi.cpp.
namespace {

bool VectorPathHasVertexTracks(const MotionDocumentBuilder& b, Range32 artboardNodes,
                               std::uint32_t shapeIdx, std::uint32_t pathOwner, Range32 vertices) {
    for (const auto& tr : b.tracks) {
        if (tr.propTarget != MotionPropTarget::VertexX && tr.propTarget != MotionPropTarget::VertexY) continue;
        if (tr.targetNodeIdx < artboardNodes.offset || tr.targetNodeIdx - artboardNodes.offset >= artboardNodes.count)
            continue;
        if (tr.targetNodeIdx == shapeIdx || tr.targetNodeIdx == pathOwner) return true;
        // Rive preserves the original vertex object as a node in the same artboard.
        // Its source id is stable, even when a node insertion rebases global indices.
        const auto targetSource = b.nodes[tr.targetNodeIdx].sourceObjectId;
        for (std::uint32_t i = 0u; i < vertices.count; ++i) {
            const auto source = b.pathVertices[vertices.offset + i].sourceObjectId;
            if (source != 0u && source == targetSource) return true;
        }
    }
    return false;
}

const char* VectorTopologyRestriction(const motion_editor_session_t session, std::uint32_t shapeLocal,
                                      const EditableVectorPath& ref) {
    const auto& b = session->builder;
    const auto& path = b.paths[ref.pathIdx];
    if (session->inLiveDrag) return "Finish the current gesture before changing vector points.";
    aero::Matrix2D inverse{};
    if (!VectorMatrixIsFinite(ref.ownerToShape) || !ref.ownerToShape.TryInvert(inverse) ||
        !VectorMatrixIsFinite(inverse)) return "The imported path transform cannot be inverted.";
    if (path.skinBonesRange.count > 0u) return "Remove the bone binding before adding or deleting vector points.";
    const auto r = path.verticesRange;
    for (std::uint32_t i = 0u; i < r.count; ++i) {
        const auto& v = b.pathVertices[r.offset + i];
        if ((v.vertexFlags & 8u) != 0u || v.boneWeightsPacked != 0u || v.inBoneWeightsPacked != 0u ||
            v.outBoneWeightsPacked != 0u) return "Remove the bone binding before adding or deleting vector points.";
    }
    const auto board = b.artboards[session->artboardIdx].nodesRange;
    if (VectorPathHasVertexTracks(b, board, board.offset + shapeLocal, ref.ownerIdx, r))
        return "This path has vertex animation tracks. Remove those tracks before adding or deleting points.";
    // Disallow topology changes to explicitly aliased storage, rather than edit another shape silently.
    for (std::size_t i = 0u; i < b.paths.size(); ++i) {
        if (i == ref.pathIdx) continue;
        const auto other = b.paths[i].verticesRange;
        if (r.count > 0u && other.count > 0u &&
            std::uint64_t(r.offset) < std::uint64_t(other.offset) + other.count &&
            std::uint64_t(other.offset) < std::uint64_t(r.offset) + r.count)
            return "This path shares its vertex storage with another path.";
    }
    for (std::size_t i = 0u; i < b.nodes.size(); ++i) {
        if (i == ref.ownerIdx) continue;
        const auto other = b.nodes[i].pathsRange;
        if (ref.pathIdx >= other.offset && ref.pathIdx - other.offset < other.count)
            return "This path is shared by more than one shape.";
    }
    return nullptr;
}

aero::Point VectorLerp(const aero::Point a, const aero::Point b, double t) {
    return {static_cast<float>((1.0 - t) * a.x + t * b.x), static_cast<float>((1.0 - t) * a.y + t * b.y)};
}

void MarkVectorHandleSplit(MotionPathVertexDef& v) {
    // Changing only one tangent of a mirrored point preserves a shared direction, not equal lengths.
    if ((v.vertexFlags & 7u) == 1u) v.vertexFlags = (v.vertexFlags & ~7u) | 2u;
}

bool SplitVectorCurveNative(MotionPathVertexDef& a, MotionPathVertexDef& b, float t, MotionPathVertexDef& mid) {
    const auto cubicA = (a.vertexFlags & 7u) != 0u;
    const auto cubicB = (b.vertexFlags & 7u) != 0u;
    const aero::Point p0{a.x, a.y}, p3{b.x, b.y};
    const bool curved = (cubicA && (a.outX != 0.0f || a.outY != 0.0f)) || (cubicB && (b.inX != 0.0f || b.inY != 0.0f));
    if (!curved) {
        const auto p = VectorLerp(p0, p3, t);
        mid.x = p.x; mid.y = p.y;
        return VectorPointIsFinite(p);
    }
    const aero::Point p1 = cubicA ? aero::Point{a.x + a.outX, a.y + a.outY} : p0;
    const aero::Point p2 = cubicB ? aero::Point{b.x + b.inX, b.y + b.inY} : p3;
    const auto q0 = VectorLerp(p0, p1, t), q1 = VectorLerp(p1, p2, t), q2 = VectorLerp(p2, p3, t);
    const auto r0 = VectorLerp(q0, q1, t), r1 = VectorLerp(q1, q2, t);
    const auto p = VectorLerp(r0, r1, t);
    if (cubicA) {
        a.outX = q0.x - a.x; a.outY = q0.y - a.y;
        MarkVectorHandleSplit(a);
    }
    if (cubicB) {
        b.inX = q2.x - b.x; b.inY = q2.y - b.y;
        MarkVectorHandleSplit(b);
    }
    mid.x = p.x; mid.y = p.y;
    mid.inX = r0.x - p.x; mid.inY = r0.y - p.y;
    mid.outX = r1.x - p.x; mid.outY = r1.y - p.y;
    mid.vertexFlags = 2u; // One tangent direction; incoming and outgoing lengths depend on t.
    return VectorPointIsFinite(p) && VectorPointIsFinite({mid.inX, mid.inY}) &&
           VectorPointIsFinite({mid.outX, mid.outY}) && VectorPointIsFinite({a.outX, a.outY}) &&
           VectorPointIsFinite({b.inX, b.inY});
}

motion_editor_result_t EditVectorTopologyNative(motion_editor_session_t session, std::uint32_t nodeIdx,
                                                std::uint32_t pathIdx, std::uint32_t vertexIdx,
                                                const float* splitT) {
    if (!session) return SetErr(MOTION_EDITOR_ERR_NULL_HANDLE, "session is null");
    if (splitT && (!std::isfinite(*splitT) || *splitT <= 0.0f || *splitT >= 1.0f))
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "The split point must lie strictly between the segment endpoints.");
    std::lock_guard<std::mutex> lock(session->mutex);
    EditableVectorPath ref{};
    if (!ResolveVectorPointPath(session, nodeIdx, pathIdx, ref))
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "Editable vector path unavailable.");

    auto& doc = session->builder;
    const auto& path = doc.paths[ref.pathIdx];
    const auto r = path.verticesRange;
    const bool closed = path.closed != 0u;
    if (vertexIdx >= r.count || (splitT && (r.count < 2u || (!closed && vertexIdx + 1u == r.count))))
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "Vector point or segment unavailable.");
    if (!splitT && r.count <= (closed ? 3u : 2u))
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, closed ? "A closed path needs at least three points."
                                                           : "An open path needs at least two points.");
    if (splitT && doc.pathVertices.size() >= std::uint32_t(-1))
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "Vector vertex storage is full.");
    if (const auto* why = VectorTopologyRestriction(session, nodeIdx, ref))
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, why);

    const auto first = r.offset + vertexIdx;
    const auto second = r.offset + (vertexIdx + 1u) % r.count;
    MotionPathVertexDef a{}, b{}, mid{};
    if (splitT) {
        a = doc.pathVertices[first]; b = doc.pathVertices[second];
        const auto rounded = [](const MotionPathVertexDef& v) { return (v.vertexFlags & 7u) == 0u && v.inX > 0.1f; };
        if (rounded(a) || rounded(b))
            return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "Split is unavailable next to a rounded Rive corner. Make that corner sharp first.");
        if (!SplitVectorCurveNative(a, b, *splitT, mid))
            return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "Vector coordinates are not finite.");
    }

    // Work on copied tables so a failed render/runtime swap can restore the exact document.
    auto nextVertices = doc.pathVertices;
    auto nextPaths = doc.paths;
    const auto at = splitT ? first + 1u : first;
    if (splitT) {
        nextVertices[first] = a;
        nextVertices[second] = b;
        nextVertices.insert(nextVertices.begin() + at, mid);
        ++nextPaths[ref.pathIdx].verticesRange.count;
    } else {
        nextVertices.erase(nextVertices.begin() + at);
        --nextPaths[ref.pathIdx].verticesRange.count;
    }
    for (std::size_t i = 0u; i < nextPaths.size(); ++i) {
        if (i == ref.pathIdx) continue;
        auto& range = nextPaths[i].verticesRange;
        if (range.count == 0u) continue;
        if (splitT && range.offset >= at) ++range.offset;
        if (!splitT && range.offset > at) --range.offset;
    }
    doc.pathVertices.swap(nextVertices);
    doc.paths.swap(nextPaths);
    std::string err;
    if (!session->RebuildAndSwapFromBuilder(&err)) {
        doc.pathVertices.swap(nextVertices);
        doc.paths.swap(nextPaths);
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}

} // namespace

motion_editor_result_t MotionEditor_IsVectorPointPathClosed(
    motion_editor_session_t session, uint32_t nodeIdx, uint32_t pathIdx, uint8_t* outClosed) {
    if (!session || !outClosed) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "vector path query needs a session and result");
    std::lock_guard<std::mutex> lock(session->mutex);
    EditableVectorPath ref{};
    *outClosed = 0u;
    if (!ResolveVectorPointPath(session, nodeIdx, pathIdx, ref))
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "Editable vector path unavailable.");
    *outClosed = static_cast<uint8_t>(session->builder.paths[ref.pathIdx].closed != 0u);
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_SplitVectorSegment(
    motion_editor_session_t session, uint32_t nodeIdx, uint32_t pathIdx, uint32_t startVertex, float t) {
    return EditVectorTopologyNative(session, nodeIdx, pathIdx, startVertex, &t);
}

motion_editor_result_t MotionEditor_RemoveVectorPoint(
    motion_editor_session_t session, uint32_t nodeIdx, uint32_t pathIdx, uint32_t vertexIndex) {
    return EditVectorTopologyNative(session, nodeIdx, pathIdx, vertexIndex, nullptr);
}
