// Exercise the same command handlers used by the Inspector and JSON editor.
int TestXamlSampleDataSafety() {
    using namespace aero_studio;
    using detail::ReadFileUtf8;
    using detail::WriteFileUtf8;
    const ScopedTempDir workspace("xaml_sample_data_safety");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition", workspace.path,
        std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    const auto a = workspace.path / "ui/left/Same.xaml";
    const auto b = workspace.path / "ui/right/Same.xaml";
    const auto c = workspace.path / "ui/EmptyFile.xaml";
    const auto sameAsPreset = workspace.path / "ui/Default.xaml";
    const std::string xaml = R"(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"><TextBlock Text="{Binding Label}"/></Grid>)";
    CHECK_TRUE(WriteFileUtf8(a, xaml) && WriteFileUtf8(b, xaml) && WriteFileUtf8(c, xaml));
    CHECK_TRUE(WriteFileUtf8(sameAsPreset, xaml));
    const auto authored = workspace.path / "ui/SampleData/ui/left/Same.xaml/Default.json";
    const auto blank = workspace.path / "ui/SampleData/EmptyFile.json";
    const std::string original = "{\n  \"Label\": \"A_AUTHORED\", \"Nested\": {\"Safe\": true}\n}\n";
    CHECK_TRUE(WriteFileUtf8(authored, original));
    CHECK_TRUE(WriteFileUtf8(blank, ""));
    const auto sharedPreset = workspace.path / "ui/SampleData/Default.json";
    const std::string sharedValues = R"({"Label":"SHARED_DEFAULT"})";
    CHECK_TRUE(WriteFileUtf8(sharedPreset, sharedValues));

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.autoSpawnEngineDaemon = false;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    StudioWorkbenchSession session(cfg);
    std::string error;
    CHECK_TRUE(session.InitializeUI(&error) && session.OpenProject(workspace.path, &error));
    const auto open = [&](std::string path) {
        EditorCommandPayload p{};
        p.assetPath = std::move(path);
        return session.ExecuteCommand("open_asset", p);
    };
    const auto save = [&](std::string json) {
        EditorCommandPayload p{};
        p.textPayload = std::move(json);
        return session.ExecuteCommand("save_hotreload", p);
    };
    const auto previewHas = [&](std::string_view value) {
        return session.ActivePreviewXamlMarkupForTest().find(value) != std::string::npos;
    };

    CHECK_TRUE(open("ui/left/Same.xaml"));
    CHECK_TRUE(previewHas("A_AUTHORED"));
    CHECK_TRUE(!session.ExecuteCommand("xaml_generate_sample_data"));
    CHECK_TRUE(ReadFileUtf8(authored) == original);

    EditorCommandPayload override{};
    override.propPath = "Label";
    override.textPayload = "A_TEMP";
    override.extras["sampleScope"] = detail::ToUtf8GenericStr(session.ActiveXamlPath()) + "\nDefault";
    const auto undoCount = session.TransactionBus().UndoCount();
    CHECK_TRUE(session.ExecuteCommand("xaml_set_sample_data_field", override));
    CHECK_TRUE(previewHas("A_TEMP") && ReadFileUtf8(authored) == original);
    CHECK_TRUE(session.TransactionBus().UndoCount() == undoCount);
    CHECK_TRUE(session.ExecuteCommand("xaml_reset_sample_data_overrides"));
    CHECK_TRUE(previewHas("A_AUTHORED") && !previewHas("A_TEMP"));
    CHECK_TRUE(ReadFileUtf8(authored) == original);

    CHECK_TRUE(open("ui/right/Same.xaml"));
    // AssetDatabase canonicalizes the root and opened paths; %TEMP% can use
    // a different spelling/casing for the same directory on Windows.
    const auto projectRoot = session.Assets().ProjectRoot();
    CHECK_TRUE(std::filesystem::equivalent(projectRoot, workspace.path));
    const auto bData = XamlDesignDataSynthesizer::ResolveSampleDataJsonPath(projectRoot, session.ActiveXamlPath());
    CHECK_TRUE(!session.ExecuteCommand("xaml_set_sample_data_field", override));
    CHECK_TRUE(!previewHas("A_TEMP") && !previewHas("A_AUTHORED"));
    CHECK_TRUE(session.ExecuteCommand("xaml_generate_sample_data"));
    CHECK_TRUE(std::filesystem::is_regular_file(bData) && !std::filesystem::equivalent(bData, authored));
    const auto bGenerated = ReadFileUtf8(bData);
    CHECK_TRUE(!bGenerated.empty() && bGenerated.find("Label") != std::string::npos);
    CHECK_TRUE(!session.ExecuteCommand("xaml_generate_sample_data") && ReadFileUtf8(bData) == bGenerated);
    CHECK_TRUE(ReadFileUtf8(authored) == original);

    EditorCommandPayload preset{};
    preset.textPayload = "Empty";
    CHECK_TRUE(session.ExecuteCommand("set_design_data_preset", preset));
    const auto emptyData = XamlDesignDataSynthesizer::ResolveSampleDataJsonPath(projectRoot, session.ActiveXamlPath(), "Empty");
    CHECK_TRUE(emptyData != bData && session.ExecuteCommand("xaml_generate_sample_data"));
    CHECK_TRUE(ReadFileUtf8(bData) == bGenerated && !ReadFileUtf8(emptyData).empty());
    preset.textPayload = "Default";
    CHECK_TRUE(session.ExecuteCommand("set_design_data_preset", preset));

    CHECK_TRUE(open("ui/left/Same.xaml"));
    CHECK_TRUE(session.ExecuteCommand("xaml_open_sample_data_json"));
    CHECK_TRUE(std::filesystem::equivalent(session.ActiveScriptPath(), authored));
    CHECK_TRUE(!save("{broken") && !save("[1,2]") && ReadFileUtf8(authored) == original);
    const std::string edited = "{ \"Label\": \"A_EDITED\", \"Nested\": {\"Safe\": true} }\n";
    CHECK_TRUE(save(edited) && ReadFileUtf8(authored) == edited);
    CHECK_TRUE(open("ui/left/Same.xaml") && previewHas("A_EDITED"));
    CHECK_TRUE(session.ExecuteCommand("xaml_open_sample_data_json"));
    const std::string external = "{\"Label\":\"A_EXTERNAL\"}";
    CHECK_TRUE(WriteFileUtf8(authored, external));
    CHECK_TRUE(!save("{\"Label\":\"STALE_TAB\"}") && ReadFileUtf8(authored) == external);

    // A deliberately blank or malformed authored dataset is still an existing
    // file. Open it for explicit repair, never auto-generate over it.
    CHECK_TRUE(open("ui/EmptyFile.xaml"));
    CHECK_TRUE(!session.ExecuteCommand("xaml_generate_sample_data") && ReadFileUtf8(blank).empty());
    CHECK_TRUE(session.ExecuteCommand("xaml_open_sample_data_json"));
    CHECK_TRUE(std::filesystem::equivalent(session.ActiveScriptPath(), blank));
    CHECK_TRUE(ReadFileUtf8(blank).empty());
    CHECK_TRUE(save("{\"Label\":\"REPAIRED\"}") && ReadFileUtf8(blank) == "{\"Label\":\"REPAIRED\"}");
    CHECK_TRUE(ReadFileUtf8(bData) == bGenerated);

    CHECK_TRUE(open("ui/Default.xaml") && previewHas("SHARED_DEFAULT"));
    CHECK_TRUE(session.ExecuteCommand("xaml_open_sample_data_json"));
    CHECK_TRUE(!std::filesystem::equivalent(session.ActiveScriptPath(), sharedPreset) && ReadFileUtf8(sharedPreset) == sharedValues);
    CHECK_TRUE(save("{\"Label\":\"PRIVATE_DEFAULT\"}") && ReadFileUtf8(sharedPreset) == sharedValues);
    CHECK_TRUE(open("ui/Default.xaml") && previewHas("PRIVATE_DEFAULT"));

    // Failed create and save operations leave no staged file behind.
    for (auto it = std::filesystem::recursive_directory_iterator(workspace.path, ec);
         !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        CHECK_TRUE(it->path().filename().generic_u8string().find(".aero-sample-") != 0);
    }
    CHECK_TRUE(!ec);
    return 0;
}
