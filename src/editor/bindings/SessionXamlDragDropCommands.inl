    reg("xaml_edit_drag_drop", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ ||
            xamlStoryboardRecEnabled_ || !activePreviewVsmGroup_.empty() || ActiveRuntimeBridge().IsRunning() ||
            (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay())) return false;
        const auto state = xaml_drag_drop::Inspect(xamlController_, ToUtf8GenericStr(activeXamlPath_));
        if (state.token.empty() || payload.GetExtraString("dragDropToken") != state.token) return false;
        const auto selectedPath = xaml_drag_drop::ChildPath(xamlController_.Dom(), xamlController_.SelectedElementId());
        auto working = xamlController_.Dom();
        if (!xaml_drag_drop::Apply(working, state, payload.propPath, payload.textPayload)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Drag & Drop",
                "Choose a supported role or value. Use a literal or simple {Binding Path=Kind}; complex markup stays in XAML.");
            return false;
        }
        if (working.SourceText() == xamlController_.SourceText()) return true;
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), "Edit XAML Drag & Drop"))
            return false;
        const auto selected = xaml_drag_drop::ResolveChildPath(xamlController_.Dom(), selectedPath);
        if (selected >= 0) xamlController_.SelectElement(selected);
        transactionBus_.BreakCoalesceChain();
        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });
