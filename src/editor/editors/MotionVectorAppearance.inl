namespace {
using AppearanceProperty = aero::motion::MotionPropTarget;

std::uint32_t FindEditablePaint(const aero::motion::MotionDocumentView& doc,std::uint32_t artboard, std::uint32_t node, bool stroke) {
    using namespace aero::motion;
    if (artboard>=doc.artboards.size()) return kMotionInvalidIndex;
    const auto nodes = doc.nodes.subspan(doc.artboards[artboard].nodesRange.offset, doc.artboards[artboard].nodesRange.count);
    if (node >= nodes.size() || nodes[node].kind != MotionNodeKind::Shape) return kMotionInvalidIndex;
    const auto range = nodes[node].paintsRange;
    const auto paints = doc.paints.subspan(range.offset, range.count);
    std::uint32_t found = kMotionInvalidIndex;
    for (std::uint32_t i = 0u; i < paints.size(); ++i) {
        const auto& paint = paints[i];
        if ((paint.isStroke != 0u) != stroke || !paint.enabled || paint.style == MotionPaintStyle::None) continue;
        // Runtime overrides are shape-wide. Don't recolor unrelated paints of an imported stack.
        if (found != kMotionInvalidIndex || paint.style != MotionPaintStyle::Solid) return kMotionInvalidIndex;
        found = range.offset + i;
    }
    return found;
}
}

MotionAuthoringController::VectorAppearance MotionAuthoringController::GetVectorAppearance(
    std::uint32_t node, bool atPlayhead) const {
    VectorAppearance values{};
    if (!loaded_ || IsAnim2d() || !EnsureCachedDocView()) return values;
    const auto& doc = cachedDocOwner_.View();
    const auto fill = FindEditablePaint(doc, ActiveArtboardIndex(), node, false);
    const auto stroke = FindEditablePaint(doc, ActiveArtboardIndex(), node, true);
    if (fill < doc.paints.size()) {
        values.hasFill = true;
        values.fillArgb = doc.paints[fill].solidArgb;
    }
    if (stroke < doc.paints.size()) {
        values.hasStroke = true;
        values.strokeArgb = doc.paints[stroke].solidArgb;
        values.strokeWidth = doc.paints[stroke].strokeThickness;
    }
    if (atPlayhead && (values.hasFill || values.hasStroke) && node < GetSummary().nodeCount) {
        std::vector<motion_editor_node_pose_t> poses(node + 1u);
        std::uint32_t count = 0;
        if (MotionEditor_ScrubClip(session_, activeClipIdx_, currentTimeSec_, poses.data(),
                                   static_cast<std::uint32_t>(poses.size()), &count) == MOTION_EDITOR_OK && node < count) {
            const auto& p = poses[node];
            if (p.has_fill_override) values.fillArgb = p.fill_color_rgba;
            if (p.has_stroke_override) values.strokeArgb = p.stroke_color_rgba;
            if (p.has_stroke_width_override) values.strokeWidth = p.stroke_width;
        }
    }
    return values;
}

bool MotionAuthoringController::EditVectorAppearance(std::uint32_t node, AppearanceProperty property,
                                                       float scalar, std::uint32_t argb, bool keyframe) {
    using namespace aero::motion;
    using P = AppearanceProperty;
    if (!loaded_ || IsAnim2d() || !EnsureCachedDocView() || liveDragActive_) return false;
    if (property != P::FillColor && property != P::StrokeColor && property != P::StrokeWidth) return false;
    if (property == P::StrokeWidth && (!std::isfinite(scalar) || scalar < 0.0f || scalar > 1024.0f)) return false;
    const auto& doc = cachedDocOwner_.View();
    const auto paintIndex = FindEditablePaint(doc, ActiveArtboardIndex(), node, property != P::FillColor);
    if (paintIndex >= doc.paints.size()) return false;
    const MotionPaintDef paint = doc.paints[paintIndex];

    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;
    const auto rollback = [&]() { (void)RestoreAmobSnapshot(beforeBytes); return false; };
    const bool isWidth = property == P::StrokeWidth;
    if (!keyframe) {
        MotionDocumentBuilder b;
        CloneMotionViewToBuilder(doc, b);
        if (isWidth) b.paints[paintIndex].strokeThickness = scalar;
        else b.paints[paintIndex].solidArgb = argb;
        std::vector<std::uint8_t> afterBytes;
        if (!b.BuildAmobBytes(afterBytes, nullptr)) return false;
        if (afterBytes != beforeBytes && !RestoreAmobSnapshot(afterBytes)) return rollback();
        ClearScrubPose();
        return CommitAmobSnapshotChange("Edit Vector Appearance", std::move(beforeBytes), std::move(afterBytes));
    }

    const auto clipRange=doc.artboards[ActiveArtboardIndex()].clipsRange;
    if (activeClipIdx_ >= clipRange.count || !std::isfinite(currentTimeSec_)) return false;
    const auto prop = static_cast<std::uint16_t>(property);
    const float time = std::clamp(currentTimeSec_, 0.0f, std::max(0.0f, doc.clips[clipRange.offset+activeClipIdx_].durationSec));
    const auto tracks = GetClipTracks(activeClipIdx_);
    std::uint32_t track = MOTION_EDITOR_INVALID_INDEX;
    for (const auto& tr : tracks) {
        if (tr.targetNodeIndex != node || tr.propTarget != prop) continue;
        if (track != MOTION_EDITOR_INVALID_INDEX ||
            tr.valueKind != static_cast<std::uint8_t>(isWidth ? MotionTrackValueKind::Float : MotionTrackValueKind::ColorRgba))
            return false;
        track = tr.globalIndex;
    }
    if (track == MOTION_EDITOR_INVALID_INDEX &&
        MotionEditor_AddTrack(session_, activeClipIdx_, node, prop, &track) != MOTION_EDITOR_OK) return rollback();
    const auto keys = GetTrackKeyframes(track);
    constexpr float kTimeEpsilon = 1e-4f;
    if (keys.empty() && time > kTimeEpsilon) {
        motion_editor_keyframe_t start{};
        start.scalar_value = isWidth ? paint.strokeThickness : 0.0f;
        start.rgba_or_u32 = isWidth ? 0u : paint.solidArgb;
        if (MotionEditor_AddKeyframe(session_, track, &start, nullptr) != MOTION_EDITOR_OK) return rollback();
    }
    const auto existing = std::find_if(keys.begin(), keys.end(), [&](const auto& k) {
        return std::fabs(k.timeSec - time) <= kTimeEpsilon;
    });
    motion_editor_keyframe_t key{};
    key.time_sec = time;
    if (existing != keys.end() &&
        MotionEditor_GetKeyframeInfo(session_, existing->globalIndex, &key) != MOTION_EDITOR_OK) return rollback();
    key.scalar_value = isWidth ? scalar : 0.0f;
    key.rgba_or_u32 = isWidth ? 0u : argb;
    const auto result = existing == keys.end()
        ? MotionEditor_AddKeyframe(session_, track, &key, nullptr)
        : MotionEditor_PatchKeyframe(session_, existing->globalIndex, &key);
    if (result != MOTION_EDITOR_OK) return rollback();

    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) return rollback();
    if (!CommitAmobSnapshotChange("Key Vector Appearance", std::move(beforeBytes), std::move(afterBytes))) return false;
    for (const auto& tr : GetClipTracks(activeClipIdx_)) {
        if (tr.targetNodeIndex == node && tr.propTarget == prop) {
            (void)SelectLocalTrack(tr.localIndex);
            break;
        }
    }
    return true;
}
