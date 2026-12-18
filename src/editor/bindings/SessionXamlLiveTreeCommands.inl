    // The open picker posts the actual surface, not an implicit "active host".
    // This also prevents stale Play messages from inspecting an inline sandbox.
    auto liveRunner = [this](std::string_view surface) -> bridge::StandaloneUiPreviewRunner* {
        if (!uiPreviewRunner_ || !uiPreviewRunner_->IsRunning()) return nullptr;
        if (surface == "inline") return xamlInlinePreviewActive_ ? uiPreviewRunner_.get() : nullptr;
        if (surface == "game" && !xamlInlinePreviewActive_ && ActiveRuntimeBridge().IsRunning() &&
            &ActiveRuntimeBridge() == uiPreviewRunner_.get()) return uiPreviewRunner_.get();
        return nullptr;
    };
    auto liveWorld = [](const EditorCommandPayload& payload) {
        const auto token = payload.GetExtraString("world");
        std::uint64_t world = 0;
        const auto parsed = std::from_chars(token.data(), token.data() + token.size(), world);
        return parsed.ec == std::errc{} && parsed.ptr == token.data() + token.size() ? world : 0u;
    };
    reg("xaml_set_focus_graph", [this](const EditorCommandPayload& payload) {
        xamlFocusGraphOn_ = payload.GetExtraBool("enabled", false);
        SyncXamlFocusGraphToUi(true, true);
        SyncXamlFocusGraphToUi(false, true);
        return true;
    });
    reg("xaml_focus_graph_gamepad", [this, liveRunner, liveWorld](const EditorCommandPayload& payload) {
        auto* runner = liveRunner(payload.GetExtraString("surface"));
        const auto token = liveWorld(payload);
        if (!xamlFocusGraphOn_ || !runner || runner->State() != bridge::RuntimeSessionState::Running ||
            !token || runner->LiveXamlWorldId() != token) return false;
        const auto dir = payload.GetExtraString("direction");
        using Button = aero::GamepadButton;
        Button button;
        if      (dir == "left")  button = Button::DPadLeft;
        else if (dir == "right") button = Button::DPadRight;
        else if (dir == "up")    button = Button::DPadUp;
        else if (dir == "down")  button = Button::DPadDown;
        else return false;
        runner->SendGamepadButton(0u, button, true);
        runner->SendGamepadButton(0u, button, false);
        SyncXamlFocusGraphToUi(payload.GetExtraString("surface") == "inline", true);
        return true;
    });
    auto liveNode = [](const EditorCommandPayload& payload) {
        aero::VisualNodeId id{};
        const auto ix = payload.GetExtraInt("node", -1);
        const auto gen = payload.GetExtraInt("nodeGen", -1);
        if (ix >= 0 && ix <= UINT32_MAX && gen >= 0 && gen <= UINT32_MAX) {
            id.index = static_cast<std::uint32_t>(ix);
            id.generation = static_cast<std::uint32_t>(gen);
        }
        return id;
    };
    auto liveSourceCurrent = [this](const bridge::StandaloneUiPreviewRunner& runner) {
        if (activeXamlPath_.empty() || runner.MountedXamlText().empty()) return false;
        std::error_code ec;
        if (!std::filesystem::equivalent(activeXamlPath_, U8Path(runner.MountedXamlPath()), ec) || ec ||
            xamlController_.SourceText() != runner.MountedXamlText()) return false;
        const auto key = ToUtf8GenericStr(activeXamlPath_);
        const auto buffered = xamlBuffersByPath_.find(key);
        if (buffered != xamlBuffersByPath_.end() && buffered->second != runner.MountedXamlText()) return false;
        const auto saved = xamlSavedBuffersByPath_.find(key);
        if (saved != xamlSavedBuffersByPath_.end() && saved->second != runner.MountedXamlText()) {
            aero::XamlDomDocument savedDom;
            if (!aero::XamlDomDocument::Parse(saved->second, savedDom)) return false;
        }
        return true;
    };
    auto publishLiveXaml = [this, liveRunner, liveSourceCurrent](std::string_view surface,
                               const std::optional<bridge::LiveXamlVisualNode>& selection,
                               bool open, std::string_view notice) {
        auto* runner = liveRunner(surface);
        const auto world = runner ? runner->LiveXamlWorldId() : 0u;
        const auto root = appHost_.RootScriptObject();
        if (!root.valid()) return;
        auto sv = [](std::string_view s) -> aero::UnifiedValue { return aero::StringValue{s}; };
        const std::string worldStr = world ? std::to_string(world) : std::string{};
        const bool sourceCurrent = world && liveSourceCurrent(*runner);
        if (notice.empty() && !world) {
            notice = runner ? "Visual inspection is unavailable while blocked at a debugger breakpoint."
                            : "Start Interactive or Standalone Play. External UI tree is unavailable.";
        }
        (void)appHost_.InvokeScriptMethod(root, "HostBeginLiveXamlTree",
            {sv(surface), sv(worldStr), sv(notice), aero::UnifiedValue{open}});
        if (world) {
            auto rows = runner->SnapshotLiveXaml(180);
            for (const auto& row : rows) {
                (void)appHost_.InvokeScriptMethod(root, "HostAddLiveXamlNode",
                    {static_cast<std::int64_t>(row.id.index), static_cast<std::int64_t>(row.id.generation),
                     static_cast<std::int64_t>(row.depth), sv(row.kind), sv(row.name),
                     static_cast<std::int64_t>(sourceCurrent ? row.sourceLine : 0)});
            }
            if (selection) {
                (void)appHost_.InvokeScriptMethod(root, "HostSetLiveXamlSelection",
                    {static_cast<std::int64_t>(selection->id.index), static_cast<std::int64_t>(selection->id.generation),
                     sv(selection->kind), sv(selection->name),
                     aero::FloatValue{selection->width}, aero::FloatValue{selection->height},
                     aero::UnifiedValue{selection->hitTestVisible},
                     static_cast<std::int64_t>(sourceCurrent ? selection->sourceLine : 0),
                     sv(selection->runtimeSummary)});
            }
            if (rows.size() == 180u) (void)appHost_.InvokeScriptMethod(root, "HostLiveXamlTreeLimited");
        }
        (void)appHost_.InvokeScriptMethod(root, "HostCommitLiveXamlTree");
    };
    reg("xaml_live_tree_refresh", [publishLiveXaml, liveRunner](const EditorCommandPayload& payload) {
        const auto surface = payload.GetExtraString("surface");
        if (surface != "inline" && surface != "game") return false;
        publishLiveXaml(surface, std::nullopt, true, {});
        const auto* runner = liveRunner(surface);
        return runner && runner->LiveXamlWorldId();
    });
    reg("xaml_live_tree_select", [liveRunner, liveWorld, liveNode, publishLiveXaml](const EditorCommandPayload& payload) {
        const auto surface = payload.GetExtraString("surface");
        if (surface != "inline" && surface != "game") return false;
        auto* runner = liveRunner(surface);
        auto selection = runner ? runner->InspectLiveXaml(liveWorld(payload), liveNode(payload)) : std::nullopt;
        publishLiveXaml(surface, selection, true, selection ? "" : "That visual is no longer live. Choose a current row.");
        return selection.has_value();
    });
    reg("xaml_live_tree_pick", [liveRunner, liveWorld, publishLiveXaml](const EditorCommandPayload& payload) {
        const auto surface = payload.GetExtraString("surface");
        if (surface != "inline" && surface != "game") return false;
        auto* runner = liveRunner(surface);
        auto selection = runner ? runner->PickLiveXaml(liveWorld(payload), payload.pointerX, payload.pointerY) : std::nullopt;
        publishLiveXaml(surface, selection, true, selection ? "" : "No live visual here, or the preview changed. Pick again.");
        return selection.has_value();
    });
    reg("xaml_live_tree_reveal", [this, liveRunner, liveWorld, liveNode, liveSourceCurrent](const EditorCommandPayload& payload) {
        const auto surface = payload.GetExtraString("surface");
        auto* runner = liveRunner(surface);
        const auto row = runner ? runner->InspectLiveXaml(liveWorld(payload), liveNode(payload)) : std::nullopt;
        if (!row || row->sourceLine <= 0 || !liveSourceCurrent(*runner)) return false;
        const auto root = appHost_.RootScriptObject();
        if (!root.valid()) return false;
        if (surface == "game" && !splitGameViewEnabled_) {
            splitGameViewEnabled_ = true;
            (void)appHost_.InvokeScriptMethod(root, "HostSetSplitGameView", {aero::UnifiedValue{true}});
        }
        return appHost_.InvokeScriptMethod(root, "HostRevealLiveXamlSource",
            {static_cast<std::int64_t>(row->sourceLine), static_cast<std::int64_t>(row->sourceColumn)});
    });

