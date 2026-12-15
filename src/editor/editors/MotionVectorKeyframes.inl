namespace {

const aero::motion::MotionPathVertexDef* FindKeyablePoint(const aero::motion::MotionDocumentView& doc,
        std::uint32_t artboard,std::uint32_t node, std::uint32_t path, std::uint32_t point) {
    using namespace aero::motion;
    if (artboard>=doc.artboards.size() || path > kVertexAnimationMaxIndex || point > kVertexAnimationMaxIndex) return nullptr;
    const auto nodes = doc.nodes.subspan(doc.artboards[artboard].nodesRange.offset, doc.artboards[artboard].nodesRange.count);
    if (node >= nodes.size() || nodes[node].kind != MotionNodeKind::Shape) return nullptr;
    const auto paths = doc.paths.subspan(nodes[node].pathsRange.offset, nodes[node].pathsRange.count);
    if (path >= paths.size() || paths[path].kind != MotionPathKind::Points || paths[path].skinBonesRange.count > 1u)
        return nullptr;
    const auto vertices = doc.pathVertices.subspan(paths[path].verticesRange.offset, paths[path].verticesRange.count);
    if (point >= vertices.size() || (vertices[point].vertexFlags & 8u)) return nullptr;
    return &vertices[point];
}

} // namespace

bool MotionAuthoringController::CanAnimateVectorPoint(std::uint32_t node, std::uint32_t path, std::uint32_t point) const {
    if (!loaded_ || IsAnim2d() || !EnsureCachedDocView()) return false;
    const auto& doc = cachedDocOwner_.View();
    return ActiveArtboardIndex()<doc.artboards.size() && activeClipIdx_ < doc.artboards[ActiveArtboardIndex()].clipsRange.count && FindKeyablePoint(doc, ActiveArtboardIndex(), node, path, point) != nullptr;
}

std::vector<motion_editor_vector_point_t> MotionAuthoringController::SampleVectorPoints(
    std::uint32_t node, std::vector<aero::motion::MotionMat2D>* mats) const {
    using namespace aero::motion;
    auto points = GetVectorPoints(node);
    if (!EnsureCachedDocView() || points.empty()) return points;
    const auto& doc = cachedDocOwner_.View();
    if (ActiveArtboardIndex()>=doc.artboards.size() || activeClipIdx_ >= doc.artboards[ActiveArtboardIndex()].clipsRange.count) return points;
    std::vector<MotionEvaluatedNodePose> poses;
    std::vector<MotionMat2D> transforms;
    UnifiedMotionRuntime::EvaluateNestedArtboardPose(doc, ActiveArtboardIndex(), 2u, activeClipIdx_,
        currentTimeSec_, 1.0f, true, poses, transforms);
    if (mats) *mats = std::move(transforms);
    if (node >= poses.size()) return points;

    for (auto& point : points) {
        const auto* rest = FindKeyablePoint(doc, ActiveArtboardIndex(), node, point.path_index, point.vertex_index);
        if (!rest) continue;
        auto value = *rest;
        for (const auto& delta : poses[node].vertexDeltas) {
            if (VertexAnimationPath(delta.address) == point.path_index &&
                VertexAnimationPoint(delta.address) == point.vertex_index) ApplyVertexAnimationDelta(value, delta);
        }
        point.x = value.x; point.y = value.y;
        point.in_x = value.inX; point.in_y = value.inY;
        point.out_x = value.outX; point.out_y = value.outY;
        point.flags = value.vertexFlags;
    }
    return points;
}

bool MotionAuthoringController::KeyVectorPoint(std::uint32_t node, const motion_editor_vector_point_t& point) {
    using namespace aero::motion;
    if (IsPlaying() || !CanAnimateVectorPoint(node, point.path_index, point.vertex_index)) return false;
    const auto& doc = cachedDocOwner_.View();
    const auto* rest = FindKeyablePoint(doc, ActiveArtboardIndex(), node, point.path_index, point.vertex_index);
    if (!rest || !std::isfinite(currentTimeSec_)) return false;
    const auto activeClipGlobal=doc.artboards[ActiveArtboardIndex()].clipsRange.offset+activeClipIdx_;
    const auto& clip = doc.clips[activeClipGlobal];
    const float time = std::clamp(currentTimeSec_, 0.0f, std::max(0.0f, clip.durationSec));
    const float output[6] = {point.x,point.y,point.in_x,point.in_y,point.out_x,point.out_y};
    const bool restCubic = (rest->vertexFlags & 7u) != 0u;
    const bool nextCubic = (point.flags & 7u) != 0u;
    const float base[6] = {rest->x,rest->y,restCubic ? rest->inX : 0.0f,restCubic ? rest->inY : 0.0f,
                           restCubic ? rest->outX : 0.0f,restCubic ? rest->outY : 0.0f};
    for (float value : output) if (!std::isfinite(value) || std::abs(value) > 1e6f) return false;
    if (!restCubic && rest->inX > 0.1f && nextCubic) return false; // Keep imported rounded corners intact.

    MotionDocumentBuilder b;
    CloneMotionViewToBuilder(doc, b);
    std::vector<std::vector<MotionKeyFrameDef>> keys;
    keys.reserve(b.tracks.size() + 6u);
    for (const auto& tr : b.tracks) {
        const auto range = doc.keyFrames.subspan(tr.keyFramesRange.offset, tr.keyFramesRange.count);
        keys.emplace_back(range.begin(), range.end());
    }
    auto& active = b.clips[activeClipGlobal];
    const auto shape = doc.artboards[ActiveArtboardIndex()].nodesRange.offset + node;
    bool changed = false;
    std::uint32_t selectedTrack = kMotionInvalidIndex;
    for (std::uint32_t i = 0; i < 6u; ++i) {
        if (i >= 2u && !restCubic && !nextCubic) continue;
        const auto prop = (i & 1u) ? MotionPropTarget::VertexY : MotionPropTarget::VertexX;
        const auto address = PackVertexAnimationAddress(point.path_index, point.vertex_index, i / 2u);
        const float delta = (i < 2u || nextCubic ? output[i] : 0.0f) - base[i];
        std::uint32_t track = kMotionInvalidIndex;
        for (std::uint32_t ti = 0; ti < active.tracksRange.count; ++ti) {
            const auto index = active.tracksRange.offset + ti;
            const auto& tr = b.tracks[index];
            if (tr.targetNodeIdx == shape && tr.propTarget == prop && tr.flags == address) {
                track = index;
                break;
            }
        }
        if (track == kMotionInvalidIndex) {
            if (std::fabs(delta) <= 1e-5f) continue;
            if (active.tracksRange.count == 0u) active.tracksRange.offset = static_cast<std::uint32_t>(b.tracks.size());
            track = active.tracksRange.offset + active.tracksRange.count++;
            MotionTrackDef tr{};
            tr.targetNodeIdx = shape;
            tr.propTarget = prop;
            tr.flags = address;
            b.tracks.insert(b.tracks.begin() + track, tr);
            keys.insert(keys.begin() + track, std::vector<MotionKeyFrameDef>{});
            for (std::size_t ci = 0; ci < b.clips.size(); ++ci) {
                auto& r = b.clips[ci].tracksRange;
                if (ci != activeClipGlobal && r.count && r.offset >= track) ++r.offset;
            }
            if (time > 1e-4f) keys[track].push_back(MotionKeyFrameDef{});
        }
        auto& list = keys[track];
        auto existing = std::find_if(list.begin(), list.end(), [&](const auto& key) {
            return std::fabs(key.timeSec - time) <= 1e-4f;
        });
        if (existing != list.end()) {
            if (std::fabs(existing->scalarValue - delta) <= 1e-5f) continue;
            existing->scalarValue = delta;
        } else {
            MotionKeyFrameDef key{};
            key.timeSec = time;
            key.scalarValue = delta;
            list.insert(std::lower_bound(list.begin(), list.end(), time,
                [](const auto& frame, float t) { return frame.timeSec < t; }), key);
        }
        if (selectedTrack == kMotionInvalidIndex) selectedTrack = track - active.tracksRange.offset;
        changed = true;
    }
    if (!changed) return true;
    b.keyFrames.clear();
    for (std::size_t ti = 0; ti < b.tracks.size(); ++ti) {
        b.tracks[ti].keyFramesRange = {static_cast<std::uint32_t>(b.keyFrames.size()), static_cast<std::uint32_t>(keys[ti].size())};
        b.keyFrames.insert(b.keyFrames.end(), keys[ti].begin(), keys[ti].end());
    }
    std::vector<std::uint8_t> beforeBytes, afterBytes;
    if (!CaptureAmobSnapshot(beforeBytes) || !b.BuildAmobBytes(afterBytes, nullptr)) return false;
    if (!RestoreAmobSnapshot(afterBytes)) {
        (void)RestoreAmobSnapshot(beforeBytes);
        return false;
    }
    if (!CommitAmobSnapshotChange("Key Vector Point", std::move(beforeBytes), std::move(afterBytes))) return false;
    if (selectedTrack != kMotionInvalidIndex) (void)SelectLocalTrack(selectedTrack);
    (void)ScrubActiveClip(time);
    return true;
}
