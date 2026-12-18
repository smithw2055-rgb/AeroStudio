    reg("xaml_commit_3d_move", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ ||
            xamlStoryboardRecEnabled_ || xamlStoryboardPlaying_ || !activePreviewVsmGroup_.empty() ||
            ActiveRuntimeBridge().IsRunning() ||
            (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay())) return false;
        if (const auto root = appHost_.RootScriptObject(); root.valid()) {
            aero::UnifiedValue scrub;
            bool isScrubbing = false;
            if (appHost_.ReadScriptMember(root, "_xamlSbScrubPreviewActive", scrub) &&
                scrub.tryGetBool(isScrubbing) && isScrubbing) return false;
        }
        const auto sel = xaml_transform_3d::Inspect(xamlController_, ToUtf8GenericStr(activeXamlPath_));
        const auto current = xaml_move_3d::Build(xamlController_, appHost_.World(), xamlCanvasHostNodeId_, sel);
        if (!current || xaml_move_3d::GestureToken(sel.token, *current) != payload.GetExtraString("gizmo3DToken"))
            return false;
        const auto field = std::find(xaml_move_3d::kTranslate.begin(), xaml_move_3d::kTranslate.end(), payload.propPath);
        if (field == xaml_move_3d::kTranslate.end()) return false;
        const auto i = static_cast<std::size_t>(field - xaml_move_3d::kTranslate.begin());
        const auto offset = current->axes[i].Solve(static_cast<float>(payload.GetExtraDouble("projectedDistance", 0.0)));
        if (!offset) return false;
        const float delta = payload.GetExtraInt("snap3D", 0) != 0 ? std::round(*offset / 10.0f) * 10.0f : *offset;
        if (std::abs(delta) < 0.01f || !current->CanPreview(i, delta)) return false;
        auto working = xamlController_.Dom();
        const auto value = xaml_drawing::NumberText(current->axes[i].value + delta);
        if (!xaml_transform_3d::Edit(working, sel, *field, value) || working.SourceText() == xamlController_.SourceText())
            return false;
        transactionBus_.BreakCoalesceChain();
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(),
                "Move 3D " + std::string(1, "XYZ"[i]))) return false;
        transactionBus_.BreakCoalesceChain();
        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });
