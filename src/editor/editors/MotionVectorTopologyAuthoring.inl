// Included by MotionAuthoringController.cpp.
bool MotionAuthoringController::IsVectorPointPathClosed(std::uint32_t nodeLocalIdx, std::uint32_t pathIndex) const {
    std::uint8_t closed = 0u;
    return loaded_ && !IsAnim2d() && session_ &&
        MotionEditor_IsVectorPointPathClosed(session_, nodeLocalIdx, pathIndex, &closed) == MOTION_EDITOR_OK && closed != 0u;
}

bool MotionAuthoringController::SplitVectorSegment(std::uint32_t nodeLocalIdx, std::uint32_t pathIndex,
                                                  std::uint32_t startVertexIndex, float t, std::string* outError) {
    return EditVectorPointTopology(nodeLocalIdx, pathIndex, startVertexIndex, &t, outError);
}

bool MotionAuthoringController::RemoveVectorPoint(std::uint32_t nodeLocalIdx, std::uint32_t pathIndex,
                                                 std::uint32_t vertexIndex, std::string* outError) {
    return EditVectorPointTopology(nodeLocalIdx, pathIndex, vertexIndex, nullptr, outError);
}

bool MotionAuthoringController::EditVectorPointTopology(std::uint32_t nodeLocalIdx, std::uint32_t pathIndex,
                                                       std::uint32_t vertexIndex, const float* splitT,
                                                       std::string* outError) {
    if (outError) outError->clear();
    if (!loaded_ || !session_ || IsAnim2d() || liveDragActive_) {
        if (outError) *outError = "Finish the current gesture and open a native motion document first.";
        return false;
    }
    std::vector<std::uint8_t> beforeBytes;
    if (!CaptureAmobSnapshot(beforeBytes)) {
        if (outError) *outError = "Could not capture the original vector path.";
        return false;
    }
    const auto rc = splitT ? MotionEditor_SplitVectorSegment(session_, nodeLocalIdx, pathIndex, vertexIndex, *splitT)
                           : MotionEditor_RemoveVectorPoint(session_, nodeLocalIdx, pathIndex, vertexIndex);
    if (rc != MOTION_EDITOR_OK) {
        if (outError) *outError = MotionEditor_GetLastError();
        return false; // The native edit validates or rolls back before returning any error.
    }
    InvalidateCachedDocView();
    std::vector<std::uint8_t> afterBytes;
    if (CaptureAmobSnapshot(afterBytes) &&
        CommitAmobSnapshotChange(splitT ? "Add Vector Point" : "Delete Vector Point", beforeBytes, std::move(afterBytes)))
        return true;
    (void)RestoreAmobSnapshot(beforeBytes);
    if (outError) *outError = "Could not add this vector edit to the undo history.";
    return false;
}
