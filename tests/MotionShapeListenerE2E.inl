// Save through the authoring controller, then exercise the exact native input path used by MotionView.
int TestMotionShapeListeners() {
    using namespace aero;
    using namespace aero::motion;
    using namespace aero_studio;
    const ScopedTempDir project("motion_shape_listeners");
    CHECK_TRUE(SeedBlankAmobInTempWorkspace(project.path));
    const auto asset = project.path / "animations/NewMotion1.amob";
    std::string error;
    EditorTransactionBus transactions;
    MotionAuthoringController editor(transactions);
    CHECK_TRUE(editor.LoadAmobFile(asset, 0u, 0u, &error));
    const auto before = transactions.CurrentHistoryCount();
    CHECK_TRUE(!editor.UpsertShapeListener(0u, 0u, 0u, 1u, 1u, 1.0f)); // Root is not a vector shape.
    CHECK_TRUE(!editor.UpsertShapeListener(1u, 0u, 5u, 1u, 0u, 1.0f)); // Bool action with a trigger input.
    CHECK_TRUE(!editor.UpsertShapeListener(1u, 0u, 0u, 1u, 99u, 1.0f)); // Missing input.
    CHECK_TRUE(transactions.CurrentHistoryCount() == before);
    CHECK_TRUE(editor.UpsertShapeListener(1u, 0u, 0u, 1u, 1u, 1.0f)); // Enter -> IsActive=true.
    CHECK_TRUE(editor.UpsertShapeListener(1u, 0u, 1u, 1u, 1u, 0.0f)); // Exit -> IsActive=false.
    CHECK_TRUE(editor.UpsertShapeListener(1u, 0u, 5u, 2u, 0u, 0.0f)); // Click -> Trigger_Action.
    CHECK_TRUE(transactions.CurrentHistoryCount() == before + 3u);
    CHECK_TRUE(editor.GetShapeListeners(1u).size() == 3u);
    CHECK_TRUE(transactions.Undo() && editor.GetShapeListeners(1u).size() == 2u);
    CHECK_TRUE(transactions.Redo() && editor.GetShapeListeners(1u).size() == 3u);
    const auto authored = editor.GetShapeListeners(1u);
    const auto click = std::find_if(authored.begin(), authored.end(),
        [](const auto& listener) { return listener.eventType == 5u; });
    CHECK_TRUE(click != authored.end());
    CHECK_TRUE(editor.RemoveShapeListener(1u, click->index));
    CHECK_TRUE(editor.GetShapeListeners(1u).size() == 2u);
    CHECK_TRUE(transactions.Undo() && editor.GetShapeListeners(1u).size() == 3u);
    CHECK_TRUE(editor.SaveAmobFile(asset, &error));
    CHECK_TRUE(editor.LoadAmobFile(asset, 0u, 0u, &error));
    CHECK_TRUE(editor.GetShapeListeners(1u).size() == 3u);

    auto owner = std::make_shared<MotionDocumentOwner>();
    CHECK_TRUE(DecodeAmobFromFile(asset, *owner, &error));
    VisualWorld world;
    const auto view = world.CreateNode(VisualKind::MotionScene);
    world.SetRoot(view);
    CHECK_TRUE(world.SetSize(view, 512.0f, 512.0f));
    CHECK_TRUE(world.SetMotionDocument(view, owner));
    world.UpdateLayout(512.0f, 512.0f);
    auto* runtime = world.MotionRuntimeIfCreated();
    const auto* node = world.GetNode(view);
    CHECK_TRUE(runtime && node);
    const MotionInstanceHandle handle{node->motionInstanceIndex, node->motionInstanceGen};
    CHECK_TRUE(runtime->IsAlive(handle));
    const auto advance = [&]() {
        for (int i = 0; i < 16; ++i) (void)runtime->StepDeterministic(1.0f/60.0f);
    };
    const auto state = [&]() -> std::string_view {
        MotionLayerRuntimeState layer{};
        if (runtime->QueryLayerStates(handle, &layer, 1u) != 1u ||
            layer.currentStateIdx >= owner->View().smStates.size()) return {};
        return owner->View().ResolveString(owner->View().smStates[layer.currentStateIdx].name);
    };
    advance();
    CHECK_TRUE(state() == "Idle");
    VisualInputRouter router(&world);
    const Point inside{256.0f, 256.0f};
    const Point background{28.0f, 28.0f};
    (void)router.DispatchPointerMove(background);
    CHECK_TRUE(runtime->GetInputFloat(handle, 1u) == 0.0f);
    (void)router.DispatchPointerMove(inside);
    CHECK_TRUE(runtime->GetInputFloat(handle, 1u) == 1.0f);
    (void)router.DispatchPointerMove(background);
    CHECK_TRUE(runtime->GetInputFloat(handle, 1u) == 0.0f);
    (void)router.DispatchPointerDown(inside);
    (void)router.DispatchPointerUp(background);
    advance();
    CHECK_TRUE(state() == "Idle");
    (void)router.DispatchPointerDown(background);
    (void)router.DispatchPointerUp(inside);
    advance();
    CHECK_TRUE(state() == "Idle");
    (void)router.DispatchPointerDown(inside, PointerButton::Right);
    (void)router.DispatchPointerUp(inside, PointerButton::Right);
    advance();
    CHECK_TRUE(state() == "Idle");
    (void)router.DispatchPointerDown(inside);
    (void)router.DispatchPointerUp(inside);
    advance();
    CHECK_TRUE(state() == "Action");
    // Removing the earlier trigger must drop its click listener and remap later Bool input references.
    CHECK_TRUE(editor.RemoveInput(0u));
    const auto remapped = editor.GetShapeListeners(1u);
    CHECK_TRUE(remapped.size() == 2u);
    CHECK_TRUE(std::all_of(remapped.begin(), remapped.end(), [](const auto& listener) {
        return listener.inputIndex == 0u && listener.actionType == 1u;
    }));
    CHECK_TRUE(editor.RemoveInput(0u));
    CHECK_TRUE(editor.GetShapeListeners(1u).empty());
    return 0;
}

int TestStudioShapeListenerPreview() {
    using namespace aero_studio;
    const ScopedTempDir workspace("studio_shape_listener_preview");
    CHECK_TRUE(SeedBlankAmobInTempWorkspace(workspace.path));
    const auto file = workspace.path / "animations/NewMotion1.amob";
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.autoSpawnEngineDaemon = false;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    cfg.windowWidth = 1440u;
    cfg.windowHeight = 900u;
    cfg.preferencesPathOverride = workspace.path / "prefs";
    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error));
    EditorCommandPayload open{}, select{};
    open.assetPath = file.string();
    select.SetExtraInt("nodeIndex", 1);
    CHECK_TRUE(session.ExecuteCommand("motion_open", open));
    CHECK_TRUE(session.ExecuteCommand("motion_select_node", select));
    const auto bind = [&](int event, int input, double value) {
        EditorCommandPayload p{};
        p.SetExtraInt("nodeIndex", 1);
        p.SetExtraInt("eventType", event);
        p.SetExtraInt("inputIndex", input);
        p.SetExtraDouble("value", value);
        return session.ExecuteCommand("motion_listener_upsert", p);
    };
    CHECK_TRUE(bind(0, 1, 1.0) && bind(1, 1, 0.0) && bind(3, 0, 0.0) && bind(5, 0, 0.0));
    CHECK_TRUE(session.ExecuteCommand("motion_save"));
    aero::motion::MotionDocumentOwner saved;
    CHECK_TRUE(aero::motion::DecodeAmobFromFile(file, saved, &error));
    CHECK_TRUE(saved.View().listeners.size() == 4u);
    std::vector<std::uint8_t> assetBeforePreview, assetAfterPreview;
    CHECK_TRUE(session.MotionEditor().ExportAmobBytes(assetBeforePreview, nullptr));
    const float timelineBeforePreview = session.MotionEditor().CurrentTime();
    CHECK_TRUE(session.ExecuteCommand("motion_preview_start"));
    const auto advance = [&]() {
        for (int i = 0; i < 16; ++i) session.StepFrame(1.0f/60.0f);
    };
    const auto pointer = [&](const char* cmd, float x, float y) {
        EditorCommandPayload p{};
        if (!session.MotionViewportArtboardToNorm(x,y,p.pointerX,p.pointerY)) return false;
        p.button = 0;
        p.SetExtraBool("hasPointer", true);
        return session.ExecuteCommand(cmd,p);
    };
    constexpr auto down = "motion_vp_down";
    constexpr auto up = "motion_vp_up";
    constexpr auto move = "motion_vp_move";
    advance();
    CHECK_TRUE(session.MotionInteractivePreviewStatus().find("Idle") != std::string_view::npos);
    CHECK_TRUE(pointer(down,28.0f,28.0f) && pointer(up,256.0f,256.0f));
    advance();
    CHECK_TRUE(session.MotionInteractivePreviewStatus().find("Idle") != std::string_view::npos);
    CHECK_TRUE(pointer(down,256.0f,256.0f) && pointer(up,28.0f,28.0f));
    advance();
    CHECK_TRUE(session.MotionInteractivePreviewStatus().find("Action") != std::string_view::npos);
    CHECK_TRUE(session.ExecuteCommand("motion_preview_reset"));
    advance();
    CHECK_TRUE(session.MotionInteractivePreviewStatus().find("Idle") != std::string_view::npos);
    CHECK_TRUE(pointer(move,256.0f,256.0f));
    CHECK_TRUE(pointer(down,256.0f,256.0f) && pointer(up,256.0f,256.0f));
    advance();
    CHECK_TRUE(session.MotionInteractivePreviewStatus().find("Action") != std::string_view::npos);
    CHECK_TRUE(session.ExecuteCommand("motion_preview_reset"));
    advance();
    CHECK_TRUE(session.MotionInteractivePreviewStatus().find("Idle") != std::string_view::npos);
    CHECK_TRUE(session.ExecuteCommand("motion_preview_stop"));
    CHECK_TRUE(session.MotionEditor().ExportAmobBytes(assetAfterPreview, nullptr));
    CHECK_TRUE(assetBeforePreview == assetAfterPreview);
    CHECK_TRUE(session.MotionEditor().CurrentTime() == timelineBeforePreview);
    return 0;
}
