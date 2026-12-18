    // Both endpoints/key identity and the currently loaded source are part of
    // the dialog token. Never apply a delayed menu/button to another document.
    auto timingScope = [this, resolveActiveTemplateOrRootId] {
        return resolveActiveTemplateOrRootId(xamlController_.SelectedElementId());
    };
    auto timingKind = [](const EditorCommandPayload& p) { return p.GetExtraString("timingKind"); };
    auto timingToken = [this, timingScope, timingKind](const EditorCommandPayload& p) {
        const auto& source = xamlController_.SourceText();
        const auto refs = timingKind(p) == "transition"
            ? p.GetExtraString("groupName") + "\n" + p.GetExtraString("from") + "\n" + p.GetExtraString("to") +
                "\n" + p.GetExtraString("groupId") + "\n" + p.GetExtraString("transitionId")
            : p.GetExtraString("storyboard") + "\n" + p.GetExtraString("target") + "\n" +
                p.GetExtraString("property") + "\n" + p.GetExtraString("keySeconds") + "\n" +
                p.GetExtraString("timelineBoardId") + "\n" + p.GetExtraString("timelineTrackId");
        const auto identity = ToUtf8GenericStr(activeXamlPath_) + "\n" + std::to_string(timingScope()) +
            "\n" + timingKind(p) + "\n" + refs + "\n" + source;
        return std::to_string(std::hash<std::string>{}(identity)) + ":" + std::to_string(transactionBus_.Revision());
    };
    auto timingFloat = [](std::string s, float& out) {
        if (s.empty()) return false;
        char* last = nullptr;
        out = std::strtof(s.c_str(), &last);
        return last == s.c_str() + s.size() && std::isfinite(out);
    };
    auto transitionRef = [timingScope](const EditorCommandPayload& p) {
        return xaml_timing::TransitionRef{
            timingScope(), p.GetExtraString("groupName"), p.GetExtraString("from"), p.GetExtraString("to"),
            static_cast<std::int32_t>(p.GetExtraInt("groupId", -1)),
            static_cast<std::int32_t>(p.GetExtraInt("transitionId", -1))};
    };
    auto timingKey = [timingScope, timingFloat](const EditorCommandPayload& p) {
        auto ref = xaml_timing::KeyRef{timingScope(), p.GetExtraString("storyboard"), p.GetExtraString("target"),
                                      p.GetExtraString("property"), -1.0f};
        if (!timingFloat(p.GetExtraString("keySeconds"), ref.absoluteSeconds)) ref.absoluteSeconds = -1.0f;
        ref.storyboardId = static_cast<std::int32_t>(p.GetExtraInt("timelineBoardId", -1));
        ref.trackId = static_cast<std::int32_t>(p.GetExtraInt("timelineTrackId", -1));
        return ref;
    };
    auto timingResult = [this](bool ok, std::string_view label) {
        (void)InvokeShellMethod(appHost_, "HostTimingEditResult",
            {aero::UnifiedValue{ok}, aero::StringValue{label}});
        if (!ok && !label.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "XamlTiming", std::string(label));
    };
    auto timingEditAllowed = [this] {
        return activeEditorMode_ == EditorContextMode::Xaml && !xamlInlinePreviewActive_ &&
            !ActiveRuntimeBridge().IsRunning() &&
            !(externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay());
    };
    auto exactTransitionRow = [this, transitionRef](const EditorCommandPayload& p) {
        const auto ref = transitionRef(p);
        const auto& dom = xamlController_.Dom();
        return ref.scope >= 0 && p.GetExtraString("transitionScope") == xaml_timeline_draft::Token(
            ToUtf8GenericStr(activeXamlPath_), dom.SourceText(), ref.scope, -1, -1) &&
            xaml_timing::TransitionSourceNode(dom, ref) >= 0;
    };
    reg("xaml_timing_open_source", [this, transitionRef, exactTransitionRow, timingEditAllowed](const EditorCommandPayload& p) {
        if (!timingEditAllowed() || !exactTransitionRow(p)) return false;
        const auto& dom = xamlController_.Dom();
        const auto* node = dom.GetElement(xaml_timing::TransitionSourceNode(dom, transitionRef(p)));
        if (!node) return false;
        return InvokeShellMethod(appHost_, "HostShowXamlTransitionSource",
            {aero::UnifiedValue{static_cast<std::int64_t>(node->openTagSpan.startLine)},
             aero::UnifiedValue{static_cast<std::int64_t>(node->openTagSpan.startColumn + 1)}});
    });
    reg("xaml_timing_read", [this, timingToken, timingKind, transitionRef, timingKey, timingResult,
                            exactTransitionRow, timingEditAllowed](const EditorCommandPayload& p) {
        if (!timingEditAllowed()) return false;
        if (p.GetExtraInt("transitionId", -1) >= 0 && !exactTransitionRow(p)) {
            timingResult(false, "The source or transition scope changed. Select the transition again.");
            return false;
        }
        xaml_timing::Curve curve;
        float duration = 0.0f;
        std::string err;
        std::string note;
        bool editable = true;
        if (timingKind(p) == "transition") {
            xaml_timing::TransitionInfo info;
            if (!xaml_timing::ReadTransition(xamlController_.Dom(), transitionRef(p), info, &err)) {
                timingResult(false, err);
                return false;
            }
            curve = info.curve;
            duration = info.duration;
            note = info.exists ? "Editing this exact From/To pair." : "No matching pair. Apply creates it.";
            if (info.hasStoryboard) note += " Its authored Storyboard is retained.";
            if (curve.kind == xaml_timing::CurveKind::SourceOnly) note += " Existing easing is source-only.";
        } else if (timingKind(p) == "key") {
            if (!xaml_timing::ReadKey(xamlController_.Dom(), timingKey(p), curve, &err)) {
                timingResult(false, err);
                return false;
            }
            editable = curve.kind != xaml_timing::CurveKind::SourceOnly;
            note = editable ? "Edits only the selected authored keyframe." : "Source-only interpolation; preserved unchanged.";
        } else return false;
        const auto token = timingToken(p);
        (void)InvokeShellMethod(appHost_, "HostTimingEditContext",
            {aero::StringValue{std::string_view{token}}, aero::StringValue{std::string_view{xaml_timing::CurveName(curve.kind)}},
             aero::StringValue{std::string_view{xaml_timing::CurveModeName(curve.mode)}}, aero::FloatValue{duration},
             aero::UnifiedValue{editable}, aero::StringValue{std::string_view{note}},
             aero::UnifiedValue{static_cast<std::int64_t>(p.GetExtraInt("transitionId", -1))}});
        return true;
    });
    reg("xaml_timing_apply", [this, timingToken, timingKind, timingFloat, transitionRef, timingKey, timingScope,
                             timingResult, timingEditAllowed, getElementNameAttr, reselectElementByNameAfterPatch](const EditorCommandPayload& p) {
        if (!timingEditAllowed()) return false;
        if (p.GetExtraString("timingToken") != timingToken(p)) {
            timingResult(false, "XAML, scope, or key selection changed. Load the current timing values again.");
            return false;
        }
        const auto curve = xaml_timing::ParseCurve(p.GetExtraString("curve"), p.GetExtraString("easeMode"));
        if (!curve) {
            timingResult(false, "That easing is not supported by both preview and compiled playback.");
            return false;
        }
        auto work = xamlController_.Dom();
        std::string err;
        std::string label;
        if (timingKind(p) == "transition") {
            float duration = -1.0f;
            if (!timingFloat(p.GetExtraString("duration"), duration) ||
                !xaml_timing::EditTransition(work, transitionRef(p), duration, *curve, &err)) {
                timingResult(false, err.empty() ? "Enter a valid duration in seconds." : err);
                return false;
            }
            label = "Edit VisualState transition";
        } else if (timingKind(p) == "key") {
            if (!xaml_timing::EditKey(work, timingKey(p), *curve, &err)) {
                timingResult(false, err);
                return false;
            }
            label = "Edit selected keyframe easing";
        } else return false;
        if (work.SourceText() == xamlController_.SourceText()) {
            timingResult(true, "Already matches source.");
            return true;
        }
        const auto previous = getElementNameAttr(xamlController_.Dom(), xamlController_.SelectedElementId());
        const auto scope = timingScope();
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(work.SourceText(), label)) {
            timingResult(false, "The source changed; load timing values again.");
            return false;
        }
        reselectElementByNameAfterPatch(previous, scope);
        transactionBus_.BreakCoalesceChain();
        timingResult(true, "Timing updated.");
        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("xaml_timing_delete", [this, timingToken, timingKind, transitionRef, timingScope,
                               timingResult, timingEditAllowed, getElementNameAttr, reselectElementByNameAfterPatch](const EditorCommandPayload& p) {
        if (!timingEditAllowed()) return false;
        if (timingKind(p) != "transition" || p.GetExtraString("timingToken") != timingToken(p)) {
            timingResult(false, "XAML or transition selection changed. Load the current pair again.");
            return false;
        }
        auto work = xamlController_.Dom();
        std::string err;
        const auto ref = transitionRef(p);
        if (ref.transitionId >= 0) {
            xaml_timing::TransitionInfo info;
            if (!xaml_timing::ReadTransition(work, ref, info, &err) || info.hasStoryboard) {
                timingResult(false, info.hasStoryboard ? "Delete this authored Storyboard in XAML source." : err);
                return false;
            }
        }
        if (!xaml_timing::DeleteTransition(work, ref, &err)) {
            timingResult(false, err.empty() ? "Could not delete transition." : err);
            return false;
        }
        const auto previous = getElementNameAttr(xamlController_.Dom(), xamlController_.SelectedElementId());
        const auto scope = timingScope();
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(work.SourceText(), "Delete VisualState transition")) {
            timingResult(false, "The source changed; load timing values again.");
            return false;
        }
        reselectElementByNameAfterPatch(previous, scope);
        transactionBus_.BreakCoalesceChain();
        timingResult(true, "Transition removed.");
        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

