int TestXamlLocalePreview() {
    using namespace aero_studio;
    const ScopedTempDir workspace("xaml_locale_preview");
    std::error_code ec;
    std::filesystem::copy(std::filesystem::path(AEROSTUDIO_ROOT_DIR) /
        "tests/unified_workbench_e2e/fixtures/ui_motion_composition", workspace.path,
        std::filesystem::copy_options::recursive, ec);
    CHECK_TRUE(!ec);
    const auto pagePath = workspace.path / "ui/LocalePage.xaml";
    const auto otherPath = workspace.path / "ui/OtherLocalePage.xaml";
    const auto langPath = workspace.path / "ui/Language-ar-SA.xaml";
    const auto badPath = workspace.path / "ui/Language-bad.xaml";
    const std::string xaml = R"X(<Grid xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" xmlns:sys="clr-namespace:System;assembly=mscorlib" Width="320" Height="180">
  <!-- Preserve markup, including authored direction and bindings. -->
  <Grid.Resources><sys:String x:Key="LocaleLocal">Local stays</sys:String></Grid.Resources>
  <Grid.ColumnDefinitions><ColumnDefinition Width="*"/><ColumnDefinition Width="*"/></Grid.ColumnDefinitions>
  <Grid.RowDefinitions><RowDefinition Height="48"/><RowDefinition Height="48"/><RowDefinition Height="*"/></Grid.RowDefinitions>
  <TextBlock x:Name="Translated" Grid.Column="0" Text="{Loc LocaleTitle}"/>
  <TextBlock x:Name="Marker" Grid.Column="1" Text="Position marker"/>
  <Grid Grid.Row="1" Grid.ColumnSpan="2" FlowDirection="LeftToRight">
    <Grid.ColumnDefinitions><ColumnDefinition Width="*"/><ColumnDefinition Width="*"/></Grid.ColumnDefinitions>
    <TextBlock Grid.Column="0" Text="{Loc LocaleLocal}"/>
    <TextBlock Grid.Column="1" Text="Explicit LTR"/>
  </Grid>
  <TextBlock Grid.Row="2" Text="{Binding ImportantText, FallbackValue=AuthoredBinding}"/>
</Grid>)X";
    constexpr std::string_view translated = u8"مرحبا & أهلا";
    constexpr std::string_view refreshed = u8"أهلا من جديد";
    const auto language = [](std::string_view value) {
        return std::string("\xef\xbb\xbf") + R"(<?xml version="1.0" encoding="UTF-8"?>
<!-- @aero-asset guid=a1000001-0001-4000-8000-000000000051 -->
<p:ResourceDictionary xmlns:p="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" xmlns:sys="clr-namespace:System;assembly=mscorlib"><sys:String x:Key="LocaleTitle">)" +
            std::string(value) + "</sys:String><sys:String x:Key=\"LocaleLocal\">Do not replace local</sys:String></p:ResourceDictionary>";
    };
    CHECK_TRUE(detail::WriteFileUtf8(pagePath, xaml) && detail::WriteFileUtf8(otherPath, xaml));
    CHECK_TRUE(detail::WriteFileUtf8(langPath, language(u8"مرحبا &amp; أهلا")));
    CHECK_TRUE(detail::WriteFileUtf8(badPath, "<ResourceDictionary><Broken"));
    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.autoSpawnEngineDaemon = false;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    StudioWorkbenchSession session(cfg);
    std::string err;
    CHECK_TRUE(session.InitializeUI(&err) && session.OpenProject(workspace.path, &err));
    const auto open = [&](const char* name) {
        EditorCommandPayload p{};
        p.assetPath = name;
        return session.ExecuteCommand("open_asset", p);
    };
    const auto settle = [&] { for (int i = 0; i != 3; ++i) session.StepFrame(1.0f / 60); };
    CHECK_TRUE(open("ui/LocalePage.xaml"));
    settle();
    auto& host = session.AppHost();
    const auto shell = host.RootScriptObject();
    auto str = [&](std::string_view name) {
        aero::UnifiedValue v{};
        if (host.ReadScriptMember(shell, name, v)) {
            if (const auto* text = std::get_if<aero::StringValue>(&v)) return text->str();
        }
        return std::string{};
    };
    auto locateText = [](const aero::AeroAppHost& h, aero::VisualNodeId root, std::string_view text) -> const aero::VisualNode* {
        std::vector<aero::VisualNodeId> work{root};
        while (!work.empty()) {
            const auto id = work.back();
            work.pop_back();
            const auto* node = h.World().GetNode(id);
            if (!node) continue;
            if (node->HasTextData() && node->Text().text == text) return node;
            work.insert(work.end(), node->children.begin(), node->children.end());
        }
        return nullptr;
    };
    const auto board = [&] {
        aero::UnifiedValue b{}, v{};
        aero::NativeHandle handle{};
        if (!host.ReadScriptMember(shell, "XamlLiveCanvasHost", b)) return aero::VisualNodeId{};
        const auto* ref = std::get_if<aero::ObjectRef>(&b);
        if (!ref || !host.ReadScriptMember(*ref, "__nativeHandle", v) || !v.tryGetNativeHandle(handle)) return aero::VisualNodeId{};
        return host.World().ResolveHandle(handle);
    };
    auto view = [&](std::string_view text) { return locateText(host, board(), text); };
    const auto choose = [&](const std::string& doc, std::string_view rel) {
        if (!host.InvokeScriptMethod(shell, "ChooseXamlLocalePreview",
            {aero::UnifiedValue{aero::StringValue{std::string_view{doc}}}, aero::UnifiedValue{aero::StringValue{rel}}})) return false;
        settle();
        return true;
    };
    const auto toggle = [&] {
        if (!host.InvokeScriptMethod(shell, "ToggleXamlLocaleRtl", {})) return false;
        settle();
        return true;
    };
    const auto source = session.XamlController().SourceText();
    const auto disk = detail::ReadFileUtf8(pagePath);
    const auto initialLocale = session.ActiveLanguageCode();
    const auto undo = session.TransactionBus().UndoCount();
    const auto doc = str("_xamlLocaleDocument");
    CHECK_TRUE(!doc.empty() && str("_xamlLocaleChoices").find("ui/Language-ar-SA.xaml") != std::string::npos);
    CHECK_TRUE(view("LocaleTitle") && view("Position marker") &&
               view("LocaleTitle")->layout.layoutRect.x < view("Position marker")->layout.layoutRect.x);

    CHECK_TRUE(choose(doc, "ui/Language-ar-SA.xaml"));
    CHECK_TRUE(view(translated) && view("Local stays") && !view("Do not replace local"));
    CHECK_TRUE(choose(doc, "ui/Language-bad.xaml") && view(translated));
    CHECK_TRUE(toggle());
    CHECK_TRUE(view(translated) && view("Position marker") && view(translated)->layout.effectiveRtl);
    CHECK_TRUE(view(translated)->layout.layoutRect.x > view("Position marker")->layout.layoutRect.x);
    CHECK_TRUE(view("Local stays") && view("Explicit LTR") && !view("Local stays")->layout.effectiveRtl);
    CHECK_TRUE(view("Local stays")->layout.layoutRect.x < view("Explicit LTR")->layout.layoutRect.x);

    // A real pointer gesture in mirrored view selects without writing geometry.
    const auto* title = view(translated);
    const auto rect = title->layout.layoutRect;
    const auto at = title->layout.worldTransform.TransformPoint({rect.x + 20, rect.y + 8});
    auto& input = host.InputRouter();
    (void)input.DispatchPointerDown(at, aero::PointerButton::Left);
    (void)input.DispatchPointerMove({at.x - 25, at.y + 12});
    (void)input.DispatchPointerUp({at.x - 25, at.y + 12}, aero::PointerButton::Left);
    settle();
    CHECK_TRUE(session.XamlController().SourceText() == source && session.TransactionBus().UndoCount() == undo);
    CHECK_TRUE(session.ExecuteCommand("save_active_document") && detail::ReadFileUtf8(pagePath) == disk);

    // The standalone Interactive/Play tree receives original XAML only.
    const auto preview = [&](bool on) {
        if (!host.InvokeScriptMethod(shell, "RequestXamlInlinePreviewMode", {aero::UnifiedValue{on}, aero::UnifiedValue{false}})) return false;
        settle();
        return session.UiPreviewRunner().IsRunning() == on;
    };
    CHECK_TRUE(preview(true));
    CHECK_TRUE(session.UiPreviewRunner().MountedXamlText() == source);
    const auto* played = session.UiPreviewRunner().SandboxUiHost();
    CHECK_TRUE(played && locateText(*played, played->RootVisualNode(), "LocaleTitle") &&
               !locateText(*played, played->RootVisualNode(), translated));
    CHECK_TRUE(!locateText(*played, played->RootVisualNode(), "LocaleTitle")->layout.effectiveRtl);
    CHECK_TRUE(preview(false) && view(translated) && view(translated)->layout.effectiveRtl);

    CHECK_TRUE(open("ui/OtherLocalePage.xaml"));
    settle();
    CHECK_TRUE(view("LocaleTitle") && !view(translated) && !view("LocaleTitle")->layout.effectiveRtl);
    CHECK_TRUE(choose(doc, "ui/Language-ar-SA.xaml") && !view(translated)); // stale selector
    CHECK_TRUE(open("ui/LocalePage.xaml"));
    settle();
    CHECK_TRUE(view(translated) && view(translated)->layout.effectiveRtl);
    CHECK_TRUE(detail::WriteFileUtf8(langPath, language(refreshed)));
    CHECK_TRUE(choose(doc, "ui/Language-ar-SA.xaml"));
    CHECK_TRUE(view(refreshed) && !view(translated));
    CHECK_TRUE(toggle() && choose(doc, "") && view("LocaleTitle") && !view("LocaleTitle")->layout.effectiveRtl);

    // Opening a declared/prefixed dictionary belongs to the gallery, not the global resource scope.
    const auto dictionaryDisk = detail::ReadFileUtf8(langPath);
    CHECK_TRUE(open("ui/Language-ar-SA.xaml"));
    settle();
    CHECK_TRUE(session.XamlController().IsResourceDictionaryRoot());
    CHECK_TRUE(open("ui/LocalePage.xaml"));
    settle();
    CHECK_TRUE(view("LocaleTitle") && !view(refreshed) && detail::ReadFileUtf8(langPath) == dictionaryDisk);
    CHECK_TRUE(session.ActiveLanguageCode() == initialLocale &&
               session.XamlController().SourceText() == source && detail::ReadFileUtf8(pagePath) == disk);
    return 0;
}
