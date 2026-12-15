// Included in MotionAuthoringController.cpp, inside aero_studio.

bool MotionAuthoringController::HasVectorMasks() const {
    return !IsAnim2d() && EnsureCachedDocView() && !cachedDocOwner_.View().clipRefs.empty();
}

bool MotionAuthoringController::CanUseAsVectorMask(std::uint32_t sourceLocalIdx) const {
    using namespace aero::motion;
    if (IsAnim2d() || !loaded_ || !EnsureCachedDocView()) return false;
    const auto& view = cachedDocOwner_.View();
    if (ActiveArtboardIndex()>=view.artboards.size()) return false;
    const auto range = view.artboards[ActiveArtboardIndex()].nodesRange;
    if (sourceLocalIdx >= range.count ||
        static_cast<std::size_t>(range.offset) + range.count > view.nodes.size()) return false;
    const auto source = range.offset + sourceLocalIdx;
    if (view.nodes[source].kind != MotionNodeKind::Shape) return false;
    const auto localIndex = [&](std::uint32_t idx) {
        if (idx >= range.offset && idx - range.offset < range.count) return idx - range.offset;
        return view.artboards.size() == 1u && idx < range.count ? idx : kMotionInvalidIndex;
    };
    for (std::uint32_t i = 0; i < range.count; ++i) {
        auto cur = i;
        for (std::uint32_t guard = 0; cur < range.count && guard < range.count; ++guard) {
            if (cur == sourceLocalIdx) {
                const auto& node = view.nodes[range.offset + i];
                for (const auto& path : view.paths.subspan(node.pathsRange.offset, node.pathsRange.count)) {
                    if (path.closed != 0u && (path.kind != MotionPathKind::Points || path.verticesRange.count >= 3u)) {
                        return true;
                    }
                }
                break;
            }
            const auto parent = localIndex(view.nodes[range.offset + cur].parentNodeIdx);
            if (parent == cur) break;
            cur = parent;
        }
    }
    return false;
}

bool MotionAuthoringController::SetVectorMask(std::uint32_t targetLocalIdx, std::uint32_t sourceLocalIdx) {
    using namespace aero::motion;
    if (IsAnim2d() || !loaded_ || !session_ || !EnsureCachedDocView()) return false;
    const bool clear = sourceLocalIdx == kMotionInvalidIndex;
    if (!clear && (sourceLocalIdx == targetLocalIdx || !CanUseAsVectorMask(sourceLocalIdx))) return false;
    const auto& view = cachedDocOwner_.View();
    if (ActiveArtboardIndex()>=view.artboards.size()) return false;
    const auto range = view.artboards[ActiveArtboardIndex()].nodesRange;
    if (targetLocalIdx >= range.count || static_cast<std::size_t>(range.offset) + range.count > view.nodes.size()) return false;
    const auto target = range.offset + targetLocalIdx;
    if (view.nodes[target].kind != MotionNodeKind::Shape) return false;

    // A mask source must not depend on the target in the scene hierarchy.
    if (!clear) {
        auto walk = sourceLocalIdx;
        for (std::uint32_t guard = 0; walk < range.count && guard < range.count; ++guard) {
            if (walk == targetLocalIdx) return false;
            const auto raw = view.nodes[range.offset + walk].parentNodeIdx;
            const auto parent = raw >= range.offset && raw - range.offset < range.count ? raw - range.offset :
                (view.artboards.size() == 1u && raw < range.count ? raw : kMotionInvalidIndex);
            if (parent == walk) break;
            walk = parent;
        }
    } else if (view.nodes[target].clipsRange.count == 0u) {
        return false;
    }

    MotionDocumentBuilder builder;
    CloneMotionViewToBuilder(view, builder);
    std::vector<MotionClipRefDef> refs;
    refs.reserve(builder.clipRefs.size() + 1u);
    for (std::size_t i = 0; i < builder.nodes.size(); ++i) {
        auto& node = builder.nodes[i];
        const auto old = node.clipsRange;
        node.clipsRange = {static_cast<std::uint32_t>(refs.size()), 0u};
        if (i == target) {
            if (!clear) {
                MotionClipRefDef clip{};
                clip.sourceNodeIdx = range.offset + sourceLocalIdx;
                refs.push_back(clip);
            }
        } else if (old.count > 0u) {
            if (static_cast<std::size_t>(old.offset) + old.count > builder.clipRefs.size()) return false;
            refs.insert(refs.end(), builder.clipRefs.begin() + old.offset,
                builder.clipRefs.begin() + old.offset + old.count);
        }
        node.clipsRange.count = static_cast<std::uint32_t>(refs.size()) - node.clipsRange.offset;
    }
    builder.clipRefs = std::move(refs);
    std::vector<std::uint8_t> before, after;
    if (!CaptureAmobSnapshot(before) || !builder.BuildAmobBytes(after, nullptr)) return false;
    if (!RestoreAmobSnapshot(after)) {
        (void)RestoreAmobSnapshot(before);
        return false;
    }
    (void)SelectNode(targetLocalIdx);
    return CommitAmobSnapshotChange(clear ? "Clear Vector Mask" : "Set Vector Mask",
        std::move(before), std::move(after));
}
