    reg("xaml_edit_3d_keyframe", [this](const EditorCommandPayload& payload) {
        auto report = [this](std::string_view message, bool ok) {
            if (const auto root = appHost_.RootScriptObject(); root.valid())
                (void)appHost_.InvokeScriptMethod(root, "HostReportXaml3DKeyframe",
                    {aero::UnifiedValue{aero::StringValue{message}}, aero::UnifiedValue{ok}});
            if (!ok) AppendConsoleLog(ConsoleSeverity::Warn, "3D Keyframes", std::string(message));
            return ok;
        };
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ || xamlStoryboardPlaying_ ||
            !activePreviewVsmGroup_.empty() || ActiveRuntimeBridge().IsRunning() ||
            (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay()))
            return report("Pause the timeline and exit Live or Visual State preview to edit storyboard keys.", false);
        const auto ctx = xaml_3d_animation::Inspect(xamlController_, ToUtf8GenericStr(activeXamlPath_));
        if (ctx.token.empty() || ctx.token != payload.GetExtraString("3dKeyToken"))
            return report("The selected 3D target or document changed. Open the key editor again.", false);
        auto working = xamlController_.Dom();
        std::string err;
        const auto board = payload.GetExtraString("sbName");
        const auto time = payload.GetExtraString("sbTime");
        const auto from = payload.GetExtraString("fromTime");
        if (!xaml_3d_animation::Edit(working, ctx, board, payload.propPath, payload.textPayload, time, from, err))
            return report(err.empty() ? "Cannot edit this 3D key without changing authored markup." : err, false);
        if (working.SourceText() != xamlController_.SourceText()) {
            const auto selected = xaml_3d_animation::FindTarget(working, ctx);
            if (!xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(),
                    from.empty() ? "Set 3D Storyboard Key" : "Move 3D Storyboard Key"))
                return report("The 3D key could not be saved to the XAML buffer.", false);
            if (selected >= 0) xamlController_.SelectElement(selected);
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        if (const auto root = appHost_.RootScriptObject(); root.valid())
            (void)appHost_.InvokeScriptMethod(root, "HostRevealXaml3DKeyframe",
                {aero::UnifiedValue{aero::StringValue{ctx.target}}, aero::UnifiedValue{aero::StringValue{payload.propPath}},
                 aero::UnifiedValue{aero::StringValue{time}}});
        return report("3D key written; base Transform3D unchanged.", true);
    });
