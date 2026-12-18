// A successful editor command is not the invariant: assert the owning
// document, other open buffers, and the actual on-disk assets independently.
int TestXamlDocumentSafety() {
    using namespace aero_studio;
    using detail::ReadFileUtf8;
    using detail::WriteFileUtf8;
    const ScopedTempDir project("xaml_document_safety");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition", project.path,
        std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    const auto a = project.path / "ui/A.xaml";
    const auto b = project.path / "ui/B.xaml";
    const auto card = project.path / "ui/components/BorderCard.xaml";
    const auto fresh = project.path / "ui/components/BorderCard2.xaml";
    CHECK_TRUE(WriteFileUtf8(a, R"(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"><Border><TextBlock Text="UNIQUE-A"/></Border></Grid>)"));
    CHECK_TRUE(WriteFileUtf8(b, R"(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"><Border><TextBlock Text="UNIQUE-B"/></Border></Grid>)"));
    CHECK_TRUE(WriteFileUtf8(card, R"(<UserControl><TextBlock Text="SENTINEL"/></UserControl>)"));

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.autoSpawnEngineDaemon = false;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error));
    CHECK_TRUE(session.OpenProject(project.path, &error));
    const auto pageA = ReadFileUtf8(a), pageB = ReadFileUtf8(b), sentinel = ReadFileUtf8(card);
    CHECK_TRUE(pageA.find("@aero-asset guid=") != std::string::npos);
    CHECK_TRUE(pageA.substr(0, pageA.find('\n')) != pageB.substr(0, pageB.find('\n')));
    const auto open = [&](std::string path) {
        EditorCommandPayload p{};
        p.assetPath = std::move(path);
        return session.ExecuteCommand("open_asset", p);
    };
    const auto key = [&](aero::KeyCode code) {
        session.AppHost().InjectKey(code, true, aero::KeyMod_Ctrl);
        session.AppHost().InjectKey(code, false, aero::KeyMod_Ctrl);
        session.StepFrame(0.016f);
    };
    const auto& designer = session.XamlController();
    auto& history = session.TransactionBus();
    CHECK_TRUE(open("ui/A.xaml"));
    EditorCommandPayload edit{};
    edit.entityId = 2u;
    edit.propPath = "Text";
    edit.textPayload = "EDIT-A";
    CHECK_TRUE(session.ExecuteCommand("xaml_set_attr", edit));
    const auto editedA = designer.SourceText();
    CHECK_TRUE(editedA.find("EDIT-A") != std::string::npos);
    CHECK_TRUE(open("ui/B.xaml"));
    key(aero::KeyCode::Z);
    CHECK_TRUE(designer.SourceText() == pageB && history.CanRedo());
    key(aero::KeyCode::S);
    CHECK_TRUE(ReadFileUtf8(b) == pageB);
    CHECK_TRUE(!session.SaveActiveXaml(pageA, &error) && ReadFileUtf8(b) == pageB);
    CHECK_TRUE(open("ui/A.xaml") && designer.SourceText() == pageA);
    CHECK_TRUE(open("ui/B.xaml") && session.ExecuteCommand("redo"));
    CHECK_TRUE(designer.SourceText() == pageB);
    CHECK_TRUE(open("ui/A.xaml") && designer.SourceText() == editedA);
    CHECK_TRUE(session.ExecuteCommand("undo") && designer.SourceText() == pageA);
    CHECK_TRUE(ReadFileUtf8(a) == pageA && ReadFileUtf8(b) == pageB);

    // Both tabs use the same source-edit merge key; they must never coalesce.
    edit = {};
    edit.xamlPayload = editedA;
    CHECK_TRUE(session.ExecuteCommand("xaml_live_edit_source", edit));
    CHECK_TRUE(open("ui/B.xaml"));
    edit.xamlPayload = pageB;
    edit.xamlPayload.replace(edit.xamlPayload.find("UNIQUE-B"), 8, "EDIT-B");
    CHECK_TRUE(session.ExecuteCommand("xaml_live_edit_source", edit));
    CHECK_TRUE(session.ExecuteCommand("undo") && designer.SourceText() == pageB);
    CHECK_TRUE(session.ExecuteCommand("undo") && designer.SourceText() == pageB);
    CHECK_TRUE(open("ui/A.xaml") && designer.SourceText() == pageA);

    // An explicit collision and an invalid target must never change the page.
    EditorCommandPayload extract{};
    extract.entityId = 1u;
    extract.textPayload = "BorderCard";
    const auto count = history.UndoCount();
    CHECK_TRUE(!session.ExecuteCommand("xaml_make_user_control", extract));
    CHECK_TRUE(ReadFileUtf8(card) == sentinel && designer.SourceText() == pageA);
    extract.textPayload = "../Escaped";
    CHECK_TRUE(!session.ExecuteCommand("xaml_make_user_control", extract));
    CHECK_TRUE(!std::filesystem::exists(project.path / "ui/Escaped.xaml"));
    CHECK_TRUE(history.UndoCount() == count);
    extract.textPayload = "BorderCard";
    extract.extras["uniqueName"] = "1";
    CHECK_TRUE(session.ExecuteCommand("xaml_make_user_control", extract));
    const auto host = designer.SourceText();
    const auto created = ReadFileUtf8(fresh);
    CHECK_TRUE(host.find("local:BorderCard2") != std::string::npos);
    CHECK_TRUE(created.find("UNIQUE-A") != std::string::npos && ReadFileUtf8(card) == sentinel);
    CHECK_TRUE(history.UndoCount() == count + 1u);
    CHECK_TRUE(open("ui/B.xaml") && session.ExecuteCommand("undo"));
    CHECK_TRUE(!std::filesystem::exists(fresh) && designer.SourceText() == pageB);
    CHECK_TRUE(open("ui/A.xaml") && designer.SourceText() == pageA);
    CHECK_TRUE(WriteFileUtf8(fresh, sentinel));
    CHECK_TRUE(!session.ExecuteCommand("redo") && history.CanRedo());
    CHECK_TRUE(ReadFileUtf8(fresh) == sentinel && designer.SourceText() == pageA);
    CHECK_TRUE(std::filesystem::remove(fresh));
    CHECK_TRUE(session.ExecuteCommand("redo") && designer.SourceText() == host);
    CHECK_TRUE(ReadFileUtf8(fresh) == created);
    CHECK_TRUE(WriteFileUtf8(fresh, created + "<!-- externally changed -->"));
    CHECK_TRUE(!session.ExecuteCommand("undo"));
    CHECK_TRUE(designer.SourceText() == host && ReadFileUtf8(fresh) != created);
    CHECK_TRUE(WriteFileUtf8(fresh, created));
    CHECK_TRUE(session.ExecuteCommand("undo") && designer.SourceText() == pageA);
    CHECK_TRUE(!std::filesystem::exists(fresh));

    // An external save must not silently replace the dirty DOM, nor can a
    // normal Ctrl+S overwrite that external version before or after the poll.
    edit = {};
    edit.entityId = 2u;
    edit.propPath = "Text";
    edit.textPayload = "EDIT-A";
    CHECK_TRUE(session.ExecuteCommand("xaml_set_attr", edit));
    const auto external = pageA + "\n<!-- external version -->\n";
    session.ClearConsoleLogs();
    CHECK_TRUE(WriteFileUtf8(a, external));
    const auto warned = [&]() {
        const auto& log = session.ConsoleEntries();
        return std::any_of(log.begin(), log.end(), [](const auto& item) {
            return item.source == "Watcher" && item.message.find("kept your unsaved XAML") != std::string::npos;
        });
    };
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!warned() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
        session.StepFrame(0.016f);
    }
    CHECK_TRUE(warned() && designer.SourceText() == editedA);
    CHECK_TRUE(!session.ExecuteCommand("save_xaml"));
    CHECK_TRUE(ReadFileUtf8(a) == external && designer.SourceText() == editedA);
    EditorCommandPayload reload{};
    reload.assetPath = "ui/A.xaml";
    reload.xamlPayload = "not-yet-applied";
    CHECK_TRUE(!session.ExecuteCommand("xaml_reload_from_disk", reload));
    reload.xamlPayload = editedA;
    CHECK_TRUE(session.ExecuteCommand("xaml_reload_from_disk", reload));
    CHECK_TRUE(designer.SourceText() == external);
    CHECK_TRUE(session.ExecuteCommand("undo"));
    CHECK_TRUE(designer.SourceText() == editedA && ReadFileUtf8(a) == external);
    EditorCommandPayload close{};
    close.assetPath = "ui/A.xaml";
    close.extras["force"] = "1";
    CHECK_TRUE(session.ExecuteCommand("close_document_tab", close));
    CHECK_TRUE(!session.ExecuteCommand("undo"));  // closed owner
    CHECK_TRUE(open("ui/A.xaml") && designer.SourceText() == external);
    CHECK_TRUE(!session.ExecuteCommand("undo"));  // divergent owner
    CHECK_TRUE(designer.SourceText() == external && ReadFileUtf8(b) == pageB);
    return 0;
}
