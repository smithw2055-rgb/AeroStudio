std::vector<motion_editor_vector_point_t> MotionAuthoringController::GetVectorPoints(std::uint32_t nodeLocalIdx) const {
    if (!loaded_ || IsAnim2d() || !session_) return {};
    std::uint32_t count = 0;
    if (MotionEditor_GetVectorPoints(session_, nodeLocalIdx, nullptr, 0u, &count) != MOTION_EDITOR_OK || count == 0u) return {};
    std::vector<motion_editor_vector_point_t> points(count);
    if (MotionEditor_GetVectorPoints(session_, nodeLocalIdx, points.data(), count, &count) != MOTION_EDITOR_OK) return {};
    return points;
}

bool MotionAuthoringController::PatchVectorPointLive(
    std::uint32_t nodeLocalIdx, const motion_editor_vector_point_t& point) {
    if (!loaded_ || IsAnim2d() || !session_ || !liveDragActive_ ||
        MotionEditor_PatchVectorPoint(session_, nodeLocalIdx, &point) != MOTION_EDITOR_OK) return false;
    InvalidateCachedDocView();
    return true;
}

bool MotionAuthoringController::AddVectorPath(
    const std::vector<motion_editor_path_anchor_t>& anchors,
    bool closed,
    std::uint32_t* outNodeLocalIdx,
    std::string* outError) {
    if (!loaded_ || IsAnim2d() || !session_ || anchors.size() > 4096u) return false;
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) return false;

    std::uint32_t nodeIdx = MOTION_EDITOR_INVALID_INDEX;
    if (MotionEditor_AddVectorPath(session_, anchors.data(), static_cast<std::uint32_t>(anchors.size()),
            closed ? 1u : 0u, &nodeIdx) != MOTION_EDITOR_OK) {
        if (outError) *outError = MotionEditor_GetLastError();
        (void)RestoreAmobSnapshot(beforeBytes);
        return false;
    }

    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (!CaptureAmobSnapshot(afterBytes)) {
        (void)RestoreAmobSnapshot(beforeBytes);
        return false;
    }
    if (!CommitAmobSnapshotChange(closed ? "Draw Closed Vector Path" : "Draw Open Vector Path",
            std::move(beforeBytes), std::move(afterBytes))) return false;
    (void)SelectNode(nodeIdx);
    if (outNodeLocalIdx) *outNodeLocalIdx = nodeIdx;
    return true;
}

