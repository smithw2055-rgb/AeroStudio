    reg("motion_add_text", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_!=EditorContextMode::Motion || motionStageMode_!=MotionStageMode::Design ||
            motionInteractivePreview_ || motionEditor_.IsPlaying()) return false;
        const auto idx=payload.GetExtraInt("parentNodeIndex",0);
        if(idx<0||idx>UINT32_MAX||IsMotionNodeLocked(static_cast<std::uint32_t>(idx)))return false;
        MotionAuthoringController::TextView text;
        text.text=payload.GetExtraString("text","Text");
        text.fontFamily=payload.GetExtraString("fontFamily");
        text.fontSize=static_cast<float>(payload.GetExtraDouble("fontSize",24.0));
        float width=0.0f,height=0.0f;
        if(!motionEditor_.GetArtboardSize(width,height))return false;
        const float x=static_cast<float>(payload.GetExtraDouble("x",width*0.5));
        const float y=static_cast<float>(payload.GetExtraDouble("y",height*0.5));
        const bool ok=motionEditor_.AddText(static_cast<std::uint32_t>(idx),payload.GetExtraString("name","Text"),text,x,y);
        if(ok){
            transactionBus_.BreakCoalesceChain();
            SyncMotionToUi();
            SyncUndoHistoryToUi();
            SyncDocumentTabsToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
