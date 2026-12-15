// Included by MotionEditorCApi.cpp. Paths owned by imported transform groups are exposed
// in the selected shape's rest coordinates so canvas tools need only one coordinate space.
namespace {

struct EditableVectorPath {
    std::uint32_t pathIdx = kMotionInvalidIndex;
    std::uint32_t ownerIdx = kMotionInvalidIndex;
    aero::Matrix2D ownerToShape;
};

bool VectorRangeFits(const Range32& range, std::size_t size) noexcept {
    return range.offset <= size && range.count <= size - range.offset;
}

bool VectorMatrixIsFinite(const aero::Matrix2D& m) noexcept {
    return std::isfinite(m.m00) && std::isfinite(m.m01) && std::isfinite(m.m10) &&
           std::isfinite(m.m11) && std::isfinite(m.tx) && std::isfinite(m.ty);
}

bool VectorPointIsFinite(const aero::Point& p) noexcept {
    return std::isfinite(p.x) && std::isfinite(p.y);
}

bool ResolveVectorShape(const motion_editor_session_t session, std::uint32_t nodeIdx, Range32& boardRange) {
    if (!session->loaded || session->artboardIdx >= session->builder.artboards.size()) return false;
    boardRange = session->builder.artboards[session->artboardIdx].nodesRange;
    return VectorRangeFits(boardRange, session->builder.nodes.size()) && nodeIdx < boardRange.count &&
           session->builder.nodes[boardRange.offset + nodeIdx].kind == MotionNodeKind::Shape;
}

void VisitVectorShapePaths(const MotionDocumentBuilder& b, Range32 board, std::uint32_t nodeIdx,
                           const std::function<bool(const EditableVectorPath&)>& visit) {
    struct Owner {
        std::uint32_t globalIdx;
        aero::Matrix2D ownerToShape;
    };
    std::vector<Owner> owners{{board.offset + nodeIdx, {}}};
    std::vector<bool> visited(board.count, false);
    visited[nodeIdx] = true;
    for (std::size_t i = 0u; i < owners.size(); ++i) {
        const auto owner = owners[i];
        const auto& node = b.nodes[owner.globalIdx];
        if (VectorRangeFits(node.pathsRange, b.paths.size())) {
            for (std::uint32_t p = 0u; p < node.pathsRange.count; ++p) {
                if (!visit(EditableVectorPath{node.pathsRange.offset + p, owner.globalIdx, owner.ownerToShape})) return;
            }
        }
        if (!VectorRangeFits(node.childrenRange, b.u32Indices.size())) continue;
        for (std::uint32_t ci = 0u; ci < node.childrenRange.count; ++ci) {
            const auto raw = b.u32Indices[node.childrenRange.offset + ci];
            const auto local = raw >= board.offset && raw - board.offset < board.count ? raw - board.offset : raw;
            if (local >= board.count || visited[local]) continue;
            const auto& child = b.nodes[board.offset + local];
            if (child.kind == MotionNodeKind::Shape || child.kind == MotionNodeKind::ImageMesh ||
                child.kind == MotionNodeKind::NestedArtboard) continue;
            const float c = std::cos(child.rotationRad), s = std::sin(child.rotationRad);
            const aero::Matrix2D childToOwner{c * child.scaleX, -s * child.scaleY,
                                              s * child.scaleX, c * child.scaleY, child.x, child.y};
            const auto m = aero::Matrix2D::Multiply(owner.ownerToShape, childToOwner);
            visited[local] = true;
            // Still reserve descendants' path indices so they don't shift during a transform.
            owners.push_back({board.offset + local, m});
        }
    }
}

bool ResolveVectorPointPath(const motion_editor_session_t session, std::uint32_t nodeIdx,
                            std::uint32_t pathIndex, EditableVectorPath& out) {
    Range32 board;
    if (!ResolveVectorShape(session, nodeIdx, board)) return false;
    const auto& b = session->builder;
    const auto root = board.offset + nodeIdx;
    const auto rootPaths = b.nodes[root].pathsRange;
    if (VectorRangeFits(rootPaths, b.paths.size()) && pathIndex < rootPaths.count) {
        out = {rootPaths.offset + pathIndex, root, {}};
    } else {
        std::uint32_t pi = 0u;
        VisitVectorShapePaths(b, board, nodeIdx, [&](const EditableVectorPath& p) {
            if (pi++ != pathIndex) return true;
            out = p;
            return false;
        });
    }
    return out.pathIdx != kMotionInvalidIndex && b.paths[out.pathIdx].kind == MotionPathKind::Points &&
           VectorRangeFits(b.paths[out.pathIdx].verticesRange, b.pathVertices.size());
}

aero::Point VectorLinearTransform(const aero::Matrix2D& m, const aero::Point p) {
    return {m.m00 * p.x + m.m01 * p.y, m.m10 * p.x + m.m11 * p.y};
}

} // namespace

motion_editor_result_t MotionEditor_GetVectorPoints(
    motion_editor_session_t session, uint32_t nodeIdx, motion_editor_vector_point_t* out,
    uint32_t cap, uint32_t* count) {
    if (!session || !count) return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "vector point query requires a session and count");
    std::lock_guard<std::mutex> lock(session->mutex);
    *count = 0u;
    Range32 board;
    if (!ResolveVectorShape(session, nodeIdx, board)) return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "shape unavailable");
    std::uint32_t pi = 0u;
    const auto& b = session->builder;
    VisitVectorShapePaths(b, board, nodeIdx, [&](const EditableVectorPath& ref) {
        const auto pIndex = pi++;
        const auto& p = b.paths[ref.pathIdx];
        const auto r = p.verticesRange;
        aero::Matrix2D inverse{};
        if (p.kind != MotionPathKind::Points || !VectorRangeFits(r, b.pathVertices.size()) ||
            !VectorMatrixIsFinite(ref.ownerToShape) || !ref.ownerToShape.TryInvert(inverse) ||
            !VectorMatrixIsFinite(inverse)) return true;
        for (std::uint32_t vi = 0u; vi < r.count; ++vi) {
            const auto& v = b.pathVertices[r.offset + vi];
            if (out && *count < cap) {
                const auto a = ref.ownerToShape.TransformPoint({v.x, v.y});
                // A straight Rive point stores a scalar corner radius in inX, not a control vector.
                const auto in = (v.vertexFlags & 7u) != 0u ? VectorLinearTransform(ref.ownerToShape, {v.inX, v.inY})
                                                         : aero::Point{v.inX, v.inY};
                const auto next = (v.vertexFlags & 7u) != 0u ? VectorLinearTransform(ref.ownerToShape, {v.outX, v.outY})
                                                           : aero::Point{v.outX, v.outY};
                out[*count] = {pIndex, vi, a.x, a.y, in.x, in.y, next.x, next.y, v.vertexFlags};
            }
            ++*count;
        }
        return true;
    });
    if (out && cap < *count) return SetErr(MOTION_EDITOR_ERR_BUFFER_TOO_SMALL, "vector point output too small");
    ClearErr();
    return MOTION_EDITOR_OK;
}

motion_editor_result_t MotionEditor_PatchVectorPoint(
    motion_editor_session_t session, uint32_t nodeIdx, const motion_editor_vector_point_t* point) {
    if (!session || !point || !std::isfinite(point->x) || !std::isfinite(point->y) ||
        !std::isfinite(point->in_x) || !std::isfinite(point->in_y) ||
        !std::isfinite(point->out_x) || !std::isfinite(point->out_y))
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "invalid vector point coordinates");
    std::lock_guard<std::mutex> lock(session->mutex);
    EditableVectorPath ref{};
    if (!ResolveVectorPointPath(session, nodeIdx, point->path_index, ref))
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "vector path unavailable");
    const auto r = session->builder.paths[ref.pathIdx].verticesRange;
    if (point->vertex_index >= r.count)
        return SetErr(MOTION_EDITOR_ERR_OUT_OF_RANGE, "vector point unavailable");
    aero::Matrix2D inverse{};
    if (!VectorMatrixIsFinite(ref.ownerToShape) || !ref.ownerToShape.TryInvert(inverse) ||
        !VectorMatrixIsFinite(inverse))
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "The imported path transform cannot be inverted.");
    const auto a = inverse.TransformPoint({point->x, point->y});
    const auto in = (point->flags & 7u) != 0u ? VectorLinearTransform(inverse, {point->in_x, point->in_y})
                                             : aero::Point{point->in_x, point->in_y};
    const auto next = (point->flags & 7u) != 0u ? VectorLinearTransform(inverse, {point->out_x, point->out_y})
                                               : aero::Point{point->out_x, point->out_y};
    if (!VectorPointIsFinite(a) || !VectorPointIsFinite(in) || !VectorPointIsFinite(next))
        return SetErr(MOTION_EDITOR_ERR_INVALID_ARG, "Vector coordinates exceed the imported transform range.");
    const auto gi = r.offset + point->vertex_index;
    auto& v = session->builder.pathVertices[gi];
    const MotionPathVertexDef previous = v;
    v.x = a.x; v.y = a.y;
    v.inX = in.x; v.inY = in.y;
    v.outX = next.x; v.outY = next.y;
    v.vertexFlags = (v.vertexFlags & ~7u) | (point->flags & 7u); // Preserve weights and other metadata.
    if (std::memcmp(&v, &previous, sizeof(v)) == 0) {
        ClearErr();
        return MOTION_EDITOR_OK;
    }
    std::string err;
    const bool patched = PatchSectionElementInPlace(session->liveAmobBytes, kSecTagPVTX, gi, v);
    if (patched ? !session->CommitBytesToRuntime(session->liveAmobBytes, true, &err)
                : !session->RebuildAndSwapFromBuilder(&err)) {
        v = previous;
        if (patched) (void)PatchSectionElementInPlace(session->liveAmobBytes, kSecTagPVTX, gi, previous);
        return SetErr(MOTION_EDITOR_ERR_COMPILE_FAILED, err);
    }
    ClearErr();
    return MOTION_EDITOR_OK;
}
