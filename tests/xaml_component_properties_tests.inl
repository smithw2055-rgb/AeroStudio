int TestXamlComponentProperties() {
    using namespace aero_studio;
    const ScopedTempDir temp("xaml_component_properties");
    std::error_code ec;
    const auto root = std::filesystem::weakly_canonical(temp.path, ec);
    CHECK_TRUE(!ec);
    std::filesystem::create_directories(root / "ui/components", ec);
    CHECK_TRUE(!ec);
    CHECK_TRUE(detail::WriteFileUtf8(root / "project.aeroproj",
        R"({"format":"aeroproj-v2","projectName":"ComponentProperties","capabilities":["ui","script"],"startupXamlPath":"ui/Main.xaml","defaultRenderMode":"UI","targetWidth":800,"targetHeight":450})"));
    const std::string mainXaml = R"RS(<Window xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" xmlns:part="clr-namespace:WaveC" x:Class="WaveC.Host" Width="400" Height="300"><StackPanel>
  <part:Badge x:Name="First" Caption="First override"/>
  <part:Badge x:Name="Second" Caption="Second override"/>
  <part:Badge x:Name="Bound" Caption="{Binding LiveCaption}"/>
  <part:Badge x:Name="DefaultBadge"/>
  <TextBlock Text="{Binding LiveCaption}"/>
</StackPanel></Window>)RS";
    const std::string mainCode = R"RS(module WaveC;
import Aero.UI;
[Observable]
public class HostViewModel : ViewModelBase {
    public string LiveCaption { get; set; } = "VM caption";
}
public partial class Host : Window {
    public Host() : base() {
        this.InitializeComponent();
        this.DataContext = new HostViewModel();
        BindingEngine.Flush();
    }
})RS";
    const std::string badgeXaml = R"RS(<UserControl xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation" xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml" x:Class="WaveC.Badge" x:Name="BadgeRoot"><StackPanel>
  <TextBlock Text="{Binding Caption, ElementName=BadgeRoot}"/>
  <TextBlock Text="{Binding LiveCaption, FallbackValue=No VM}"/>
</StackPanel></UserControl>)RS";
    const std::string badgeCode = R"RS(module WaveC;
import Aero.UI;
public partial class Badge : UserControl {
    private string _caption = "Badge default";
    public string Caption {
        get { return this._caption; }
        set {
            if (this._caption == value) { return; }
            this._caption = value;
            BindingEngine.NotifyTargetPropertyChanged(this, "Caption", DependencyObject.BoxString(value));
        }
    }
    public Badge() : base() {
        this.InitializeComponent();
        BindingEngine.Flush();
    }
    public override DependencyObject GetPropertyValue(string propName) {
        if (propName == "Caption") { return DependencyObject.BoxString(this._caption); }
        return base.GetPropertyValue(propName);
    }
    public override bool SetPropertyValue(string propName, DependencyObject value) {
        if (propName == "Caption") { this.Caption = DependencyObject.UnboxString(value); return true; }
        return base.SetPropertyValue(propName, value);
    }
})RS";
    CHECK_TRUE(detail::WriteFileUtf8(root / "ui/Main.xaml", mainXaml));
    CHECK_TRUE(detail::WriteFileUtf8(root / "ui/Main.rs", mainCode));
    CHECK_TRUE(detail::WriteFileUtf8(root / "ui/components/Badge.xaml", badgeXaml));
    CHECK_TRUE(detail::WriteFileUtf8(root / "ui/components/Badge.rs", badgeCode));

    WorkbenchConfig cfg{};
    cfg.studioRootDir = AEROSTUDIO_ROOT_DIR;
    cfg.stdlibDllPath = AEROGUI_STDLIB_DLL_PATH;
    cfg.headless = true;
    cfg.autoSpawnEngineDaemon = false;
    cfg.preferSoftwareRasterizer = true;
    cfg.uiBackend = aero::RequestedBackend::Software;
    StudioWorkbenchSession session(cfg);
    std::string err;
    CHECK_TRUE(session.InitializeUI(&err) && session.OpenProject(root, &err));
    EditorCommandPayload page{};
    page.assetPath = "ui/Main.xaml";
    CHECK_TRUE(session.ExecuteCommand("open_asset", page));
    const auto settle = [&] { for (int i = 0; i < 3; ++i) session.StepFrame(1.0f / 60); };
    settle();
    auto& controller = session.XamlController();
    auto& host = session.AppHost();
    const auto shell = host.RootScriptObject();
    const auto first = controller.Dom().FindElementByName("First");
    CHECK_TRUE(first >= 0);
    EditorCommandPayload pick{};
    pick.entityId = static_cast<std::uint64_t>(first);
    CHECK_TRUE(session.ExecuteCommand("xaml_select_element", pick));
    auto stringField = [&](std::string_view field) {
        aero::UnifiedValue val{};
        if (host.ReadScriptMember(shell, field, val)) {
            if (const auto* s = std::get_if<aero::StringValue>(&val)) return s->str();
        }
        return std::string{};
    };
    CHECK_TRUE(stringField("_xamlComponentProperties") == "Caption");
    CHECK_TRUE(stringField("_xamlComponentScript") == "ui/components/Badge.rs");
    const auto text = [](std::string_view s) { return aero::UnifiedValue{aero::StringValue{s}}; };
    aero::UnifiedValue canBind{};
    bool binds = false;
    CHECK_TRUE(host.InvokeScriptMethod(shell, "IsBindableXamlProp", {text("Caption")}, &canBind) &&
               canBind.tryGetBool(binds) && binds);
    const auto original = controller.SourceText();
    const auto componentBytes = detail::ReadFileUtf8(root / "ui/components/Badge.xaml");
    const auto count = session.TransactionBus().UndoCount();
    CHECK_TRUE(host.InvokeScriptMethod(shell, "CommitXamlAttrEdit",
        {aero::UnifiedValue{static_cast<std::int64_t>(first)}, text("Caption"), text("Edited & independent")}));
    settle();
    auto expected = original;
    const auto value = expected.find("First override");
    CHECK_TRUE(value != std::string::npos);
    expected.replace(value, std::string_view("First override").size(), "Edited &amp; independent");
    CHECK_TRUE(controller.SourceText() == expected && session.TransactionBus().UndoCount() == count + 1);
    CHECK_TRUE(session.ExecuteCommand("undo") && controller.SourceText() == original);
    CHECK_TRUE(session.ExecuteCommand("redo") && controller.SourceText() == expected);
    CHECK_TRUE(session.ExecuteCommand("save_active_document") && detail::ReadFileUtf8(root / "ui/Main.xaml") == expected);

    auto play = [&](bool on) {
        if (!host.InvokeScriptMethod(shell, "RequestXamlInlinePreviewMode",
            {aero::UnifiedValue{on}, aero::UnifiedValue{false}})) return false;
        settle();
        if (session.UiPreviewRunner().IsRunning() == on) return true;
        for (const auto& item : session.ConsoleEntries()) std::cerr << item.message << '\n';
        return false;
    };
    auto visibleText = [&](std::string_view label) {
        const auto* runtime = session.UiPreviewRunner().SandboxUiHost();
        if (!runtime) return 0;
        int seen = 0;
        std::vector<aero::VisualNodeId> stack{runtime->RootVisualNode()};
        while (!stack.empty()) {
            const auto id = stack.back();
            stack.pop_back();
            const auto* n = runtime->World().GetNode(id);
            if (!n) continue;
            if (n->HasTextData() && n->Text().text == label) ++seen;
            stack.insert(stack.end(), n->children.begin(), n->children.end());
        }
        return seen;
    };
    CHECK_TRUE(play(true) && session.UiPreviewRunner().MountedXamlText() == expected);
    CHECK_TRUE(visibleText("Edited & independent") == 1 && visibleText("Second override") == 1);
    const int defaultTexts = visibleText("Badge default");
    const int inheritedTexts = visibleText("VM caption");
    const int fallbackTexts = visibleText("No VM");
    if (defaultTexts != 1 || inheritedTexts != 6 || fallbackTexts != 0) {
        std::cerr << "Component text counts: default=" << defaultTexts << " inherited=" << inheritedTexts
                  << " fallback=" << fallbackTexts << '\n';
    }
    CHECK_TRUE(defaultTexts == 1);
    CHECK_TRUE(inheritedTexts == 6);
    CHECK_TRUE(fallbackTexts == 0);
    CHECK_TRUE(play(false));

    // Edit the default in its one authoritative RealScript file through the normal editor.
    CHECK_TRUE(host.InvokeScriptMethod(shell, "OpenXamlComponentDefaults",
        {aero::UnifiedValue{static_cast<std::int64_t>(first)}, text(stringField("_xamlComponentDocument"))}));
    settle();
    CHECK_TRUE(session.ActiveDocumentRelPath() == "ui/components/Badge.rs");
    auto newCode = detail::ReadFileUtf8(root / "ui/components/Badge.rs");
    const auto defaultAt = newCode.find("Badge default");
    CHECK_TRUE(defaultAt != std::string::npos);
    newCode.replace(defaultAt, 13, "New authored default");
    EditorCommandPayload save{};
    save.textPayload = newCode;
    // This command reports the generic script hot reload status separately from its disk write.
    (void)session.ExecuteCommand("save_active_document", save);
    CHECK_TRUE(detail::ReadFileUtf8(root / "ui/components/Badge.rs") == newCode);
    CHECK_TRUE(session.ExecuteCommand("open_asset", page));
    settle();
    CHECK_TRUE(controller.SourceText() == expected && play(true));
    CHECK_TRUE(visibleText("New authored default") == 1 && visibleText("VM caption") == 6 &&
               visibleText("Edited & independent") == 1 && visibleText("Second override") == 1);
    CHECK_TRUE(play(false) && detail::ReadFileUtf8(root / "ui/Main.xaml") == expected &&
               detail::ReadFileUtf8(root / "ui/components/Badge.xaml") == componentBytes);
    return 0;
}
