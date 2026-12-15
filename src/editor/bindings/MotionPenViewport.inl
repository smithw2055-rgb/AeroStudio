bool StudioWorkbenchSession::IsMotionPenMode() const noexcept {
    return activeEditorMode_ == EditorContextMode::Motion && motionStageMode_ == MotionStageMode::Design &&
        motionToolId_ == "pen" && !motionPenEditing_ && motionEditor_.IsLoaded() && !motionEditor_.IsAnim2d();
}

float StudioWorkbenchSession::MotionPenUnitsPerPixel() const {
    float abW = 500.0f, abH = 500.0f;
    (void)motionEditor_.GetArtboardSize(abW, abH);
    const auto fit = ComputeMotionViewportFit(
        std::clamp<std::uint32_t>(motionViewportW_, 128u, 2048u),
        std::clamp<std::uint32_t>(motionViewportH_, 128u, 2048u),
        abW, abH, motionStageZoom_, motionStagePanX_, motionStagePanY_);
    return 1.0f / fit.scale;
}

bool StudioWorkbenchSession::CommitMotionPenDraft(bool closed) {
    if (!IsMotionPenMode() || motionPenDraft_.IsDragging() ||
        motionPenDraft_.Anchors().size() < (closed ? 3u : 2u)) return false;
    std::string error;
    if (!motionEditor_.AddVectorPath(motionPenDraft_.Anchors(), closed, nullptr, &error)) {
        AppendConsoleLog(ConsoleSeverity::Warn, "Motion Pen", error.empty() ? "Could not create vector path" : error);
        return false;
    }
    motionPenDraft_.Clear();
    motionPenEditing_ = false;
    motionToolId_ = "points";
    motionPointPointer_ = {};
    SetSelectToolOnly(true);
    inspectorShowingAsset_ = false;
    inspectorShowingMotionState_ = false;
    SyncMotionToUi();
    SyncDocumentTabsToUi();
    SyncUndoHistoryToUi();
    SyncStatusBarToUi();
    motionPointCursor_ = StudioCursorShape::Arrow;
    float ax = 0.0f, ay = 0.0f;
    if (MotionViewportNormToArtboard(lastPointerNormX_, lastPointerNormY_, ax, ay))
        RefreshMotionPointCursor(ax, ay);
    UpdateMouseCursor();
    return true;
}
