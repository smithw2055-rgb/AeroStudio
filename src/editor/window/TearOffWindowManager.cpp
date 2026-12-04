#include "aero_studio/window/TearOffWindowManager.hpp"

#include "aero/runtime/AssemblyRuntimeRegistry.hpp"
#include "aero/compiler/AeroCompilerV3.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include <algorithm>

namespace aero_studio {

namespace {

#ifdef _WIN32
class ScopedWglContextRestore {
public:
    ScopedWglContextRestore() noexcept
        : prevDc_(wglGetCurrentDC()),
          prevRc_(wglGetCurrentContext()) {}

    ~ScopedWglContextRestore() noexcept {
        Restore();
    }

    ScopedWglContextRestore(const ScopedWglContextRestore&) = delete;
    ScopedWglContextRestore& operator=(const ScopedWglContextRestore&) = delete;

    void SwitchTo(void* targetDc, void* targetRc) noexcept {
        HDC dc = static_cast<HDC>(targetDc);
        HGLRC rc = static_cast<HGLRC>(targetRc);
        if (dc && rc && (wglGetCurrentDC() != dc || wglGetCurrentContext() != rc)) {
            (void)wglMakeCurrent(dc, rc);
        }
    }

    void InvalidateSavedIf(void* destroyedRc) noexcept {
        if (destroyedRc && prevRc_ == static_cast<HGLRC>(destroyedRc)) {
            prevDc_ = nullptr;
            prevRc_ = nullptr;
        }
    }

    void Restore() noexcept {
        if (prevDc_ && prevRc_) {
            if (wglGetCurrentDC() != prevDc_ || wglGetCurrentContext() != prevRc_) {
                (void)wglMakeCurrent(prevDc_, prevRc_);
            }
        } else if (wglGetCurrentContext() != nullptr) {
            (void)wglMakeCurrent(nullptr, nullptr);
        }
    }

private:
    HDC prevDc_ = nullptr;
    HGLRC prevRc_ = nullptr;
};
#else
class ScopedWglContextRestore {
public:
    void SwitchTo(void*, void*) noexcept {}
    void InvalidateSavedIf(void*) noexcept {}
    void Restore() noexcept {}
};
#endif

[[nodiscard]] std::string DecodeUnifiedString(
    const aero::AeroAppHost& host,
    const aero::UnifiedValue& val) {
    if (const auto* sv = std::get_if<aero::rs_rt::StringValue>(&val)) {
        return sv->str();
    }
    if (const auto* sp = std::get_if<std::string>(&val)) {
        return *sp;
    }
    if (const auto* ref = std::get_if<aero::rs_rt::ObjectRef>(&val);
        ref && ref->valid() && ref->kind == aero::rs_rt::ObjectKind::String) {
        if (const auto view = host.Domains().stringViewAcrossDomains(*ref)) {
            return std::string(view->data(), view->size());
        }
    }
    return {};
}

[[nodiscard]] const char* KindTagName(TearOffPaneKind k) noexcept {
    switch (k) {
        case TearOffPaneKind::CodeEditor: return "CodeEditor";
        case TearOffPaneKind::ViewportSurface: return "ViewportSurface";
        case TearOffPaneKind::Inspector: return "Inspector";
        case TearOffPaneKind::Outliner: return "Outliner";
        case TearOffPaneKind::Assets: return "Assets";
        case TearOffPaneKind::Console: return "Console";
        case TearOffPaneKind::VisualGraph: return "VisualGraph";
        case TearOffPaneKind::Sequencer: return "Sequencer";
        case TearOffPaneKind::Profiler: return "Profiler";
        case TearOffPaneKind::Debugger: return "Debugger";
        case TearOffPaneKind::XamlDesigner: return "XamlDesigner";
        case TearOffPaneKind::CustomHost: return "CustomHost";
        case TearOffPaneKind::History: return "History";
        case TearOffPaneKind::Validator: return "Validator";
        case TearOffPaneKind::TilemapPalette: return "TilemapPalette";
        case TearOffPaneKind::GenericShellPane:
        default: return "ShellPane";
    }
}

} // namespace

TearOffWindowManager::TearOffWindowManager(
    std::filesystem::path stdlibDllPath,
    std::filesystem::path cacheDir,
    bool headlessMode,
    bool enableHighDpi,
    float dpiScale,
    aero::RequestedBackend uiBackend)
    : stdlibDllPath_(std::move(stdlibDllPath)),
      cacheDir_(std::move(cacheDir)),
      headless_(headlessMode),
      enableHighDpi_(enableHighDpi),
      dpiScale_(dpiScale),
      uiBackend_(uiBackend) {}

TearOffWindowManager::~TearOffWindowManager() {
    ScopedWglContextRestore wglGuard;
    for (auto& [_, w] : windows_) {
        if (w && w->windowHost) {
            w->cursorManager.Detach();
            wglGuard.InvalidateSavedIf(w->win32Hglrc);
            wglGuard.SwitchTo(w->win32Hdc, w->win32Hglrc);
            w->windowHost->Shutdown();
        }
    }
    windows_.clear();
}

bool TearOffWindowManager::TearOffPane(const TearOffPaneSpec& spec, std::string* outError) {
    if (spec.paneId.empty()) {
        if (outError) *outError = "TearOffPane requires a non-empty paneId";
        return false;
    }
    if (IsPaneTornOff(spec.paneId)) {
        (void)RedockWindow(spec.paneId, nullptr);
    }

    ScopedWglContextRestore wglGuard;

    aero::AeroAppHostConfig hc{};
    hc.viewportWidth = std::max(320u, spec.width);
    hc.viewportHeight = std::max(240u, spec.height);
    hc.headless = headless_;
    hc.requestedBackend = headless_ ? aero::RequestedBackend::Software : uiBackend_;
    hc.preferSoftwareRasterizer = headless_ || (uiBackend_ == aero::RequestedBackend::Software);
    hc.enableHighDpi = enableHighDpi_;
    hc.dpiScale = dpiScale_;
    hc.windowTitle = spec.title.empty() ? spec.paneId : spec.title;

    auto entry = std::make_unique<TearOffWindowEntry>();
    entry->paneId = spec.paneId;
    entry->title = hc.windowTitle;
    entry->defaultZone = spec.defaultZone.empty() ? "Center" : spec.defaultZone;
    entry->kind = spec.kind;
    entry->width = hc.viewportWidth;
    entry->height = hc.viewportHeight;
    entry->windowHost = std::make_unique<aero::AeroAppHost>(hc);

    if (!entry->windowHost->InitializeRuntime()) {
        if (outError) *outError = entry->windowHost->LastError();
        return false;
    }

#ifdef _WIN32
    if (entry->windowHost->WindowHost().Mode() == aero::NativeWindowMode::Win32WglOpenGL) {
        entry->win32Hdc = wglGetCurrentDC();
        entry->win32Hglrc = wglGetCurrentContext();
    }
    if (!headless_) {
        (void)entry->cursorManager.AttachToWindowHost(entry->windowHost->WindowHost());
    }
#endif
    entry->windowHost->WindowHost().SetModalFrameCallback(
        [](float dtSeconds, void* ud) noexcept {
            if (auto* e = static_cast<TearOffWindowEntry*>(ud); e && e->windowHost) {
                ScopedWglContextRestore modalWgl;
                modalWgl.SwitchTo(e->win32Hdc, e->win32Hglrc);
                e->windowHost->StepFrame(dtSeconds, true);
            }
        },
        entry.get());

#ifdef _WIN32
    if (!headless_ && entry->windowHost->ResourceStore()) {
        auto& fonts = entry->windowHost->ResourceStore()->Fonts();
        auto tryLoadFont = [&](const char* path, const char* family, bool setDefault) {
            std::error_code ec;
            if (std::filesystem::exists(path, ec)) {
                (void)fonts.LoadTrueTypeFontFromFile(path, family, setDefault, nullptr);
            }
        };
        tryLoadFont("C:/Windows/Fonts/segoeui.ttf", "Segoe UI", true);
        tryLoadFont("C:/Windows/Fonts/seguisb.ttf", "Segoe UI", false);
        tryLoadFont("C:/Windows/Fonts/segoeuib.ttf", "Segoe UI", false);
        tryLoadFont("C:/Windows/Fonts/seguisym.ttf", "Segoe UI Symbol", false);
        tryLoadFont("C:/Windows/Fonts/CascadiaCode.ttf", "Cascadia Code", false);
        tryLoadFont("C:/Windows/Fonts/CascadiaMono.ttf", "Cascadia Mono", false);
        tryLoadFont("C:/Windows/Fonts/consola.ttf", "Consolas", false);
        tryLoadFont("C:/Windows/Fonts/consolab.ttf", "Consolas", false);
        tryLoadFont("C:/Windows/Fonts/msyh.ttc", "Microsoft YaHei UI", false);
        tryLoadFont("C:/Windows/Fonts/msyhbd.ttc", "Microsoft YaHei UI", false);
        tryLoadFont("C:/Windows/Fonts/msyh.ttc", "Microsoft YaHei", false);
        tryLoadFont("C:/Windows/Fonts/simhei.ttf", "SimHei", false);
        tryLoadFont("C:/Windows/Fonts/arial.ttf", "Arial", false);
#ifdef AEROSTUDIO_ROOT_DIR
        const std::filesystem::path fdir = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "resources" / "fonts";
        std::error_code fec;
        if (std::filesystem::exists(fdir / "Inter-Regular.ttf", fec)) {
            (void)fonts.LoadTrueTypeFontFromFile((fdir / "Inter-Regular.ttf").generic_string(), "Inter", true, nullptr);
            (void)fonts.LoadTrueTypeFontFromFile((fdir / "Inter-Medium.ttf").generic_string(), "Inter", false, nullptr);
            (void)fonts.LoadTrueTypeFontFromFile((fdir / "Inter-SemiBold.ttf").generic_string(), "Inter", false, nullptr);
            (void)fonts.LoadTrueTypeFontFromFile((fdir / "JetBrainsMono-Regular.ttf").generic_string(), "JetBrains Mono", false, nullptr);
            (void)fonts.LoadTrueTypeFontFromFile((fdir / "JetBrainsMono-SemiBold.ttf").generic_string(), "JetBrains Mono", false, nullptr);
        }
#endif
    }
#endif

    if (spec.kind == TearOffPaneKind::ViewportSurface &&
        !spec.initialRgba.empty() && spec.texWidth > 0u && spec.texHeight > 0u) {
        const std::string uri = spec.textureUri.empty() ? "viewport://tearoff_preview" : spec.textureUri;
        aero::NativeTextureHandle texHandle{};
        texHandle.backend = aero::BackendKind::Software;
        texHandle.format = aero::TextureFormat::RGBA8_UNORM;
        texHandle.width = spec.texWidth;
        texHandle.height = spec.texHeight;
        texHandle.flipY = false;
        entry->windowHost->RegisterExternalViewportTexture(uri, texHandle, spec.initialRgba);
    }

    aero::AeroV3CompileInput ci{};
    ci.includeStdlib = true;
    ci.useStdlibDll = true;
    ci.stdlibRootDir = AEROGUI_STDLIB_DIR;
    ci.stdlibDllPath = stdlibDllPath_.string();
    {
        auto registerPkgDir = [&](const std::filesystem::path& dir) {
            std::error_code pkgEc;
            if (!dir.empty() && std::filesystem::is_directory(dir, pkgEc)) {
                const std::string dirStr = dir.generic_string();
                aero::AssemblyRuntimeRegistry::Global().AddAssemblySearchDirectory(dirStr);
                ci.packageSearchDirs.push_back(dirStr);
            }
        };
#ifdef AEROSTUDIO_PACKAGES_DIR
        registerPkgDir(std::filesystem::path(AEROSTUDIO_PACKAGES_DIR));
#endif
#ifdef AEROGUI_PACKAGES_DIR
        registerPkgDir(std::filesystem::path(AEROGUI_PACKAGES_DIR));
#endif
        if (!stdlibDllPath_.empty()) {
            registerPkgDir(stdlibDllPath_.parent_path() / "packages");
        }
    }
    ci.allowDiskCache = false;
    ci.xamlPath = "TearOffPaneWindow.xaml";

    const std::string rtlFlow = (spec.flowDirection == "RightToLeft") ? "RightToLeft" : "LeftToRight";
    ci.xamlContent =
        "<Window xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
        "        xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
        "        xmlns:wb=\"clr-namespace:Aero.UI.Workbench;assembly=Aero.UI.Workbench\"\n"
        "        x:Class=\"AeroStudio.TearOff.TearOffPaneWin\"\n"
        "        FontSize=\"12\"\n"
        "        FontFamily=\"Inter, Microsoft YaHei UI, Microsoft YaHei, Segoe UI, SimHei, Arial\"\n"
        "        Background=\"#FF0B1120\">\n"
        "  <Grid x:Name=\"RootGrid\" RowDefinitions=\"32,*\" FlowDirection=\"" + rtlFlow + "\">\n"
        "    <Border x:Name=\"HeaderBar\" Grid.Row=\"0\" Background=\"#FF111827\" BorderBrush=\"#FF1E293B\" BorderThickness=\"0,0,0,1\" Padding=\"8,4\">\n"
        "      <Grid ColumnDefinitions=\"*,auto\">\n"
        "        <TextBlock x:Name=\"TitleLabel\" Grid.Column=\"0\" Text=\"TearOff\" FontSize=\"12\" FontWeight=\"Bold\" Foreground=\"#FFE2E8F0\" VerticalAlignment=\"Center\" />\n"
        "        <Button x:Name=\"BtnRedock\" Grid.Column=\"1\" Content=\"Redock\" Height=\"22\" Padding=\"8,2\" Background=\"#FF1D4ED8\" Foreground=\"#FFFFFFFF\" />\n"
        "      </Grid>\n"
        "    </Border>\n"
        "    <Border x:Name=\"BodyHost\" Grid.Row=\"1\" Background=\"#FF0B1120\" Padding=\"6\">\n";

    if (spec.kind == TearOffPaneKind::CodeEditor) {
        ci.xamlContent += "      <wb:CodeEditorView x:Name=\"Editor\" FlowDirection=\"LeftToRight\" />\n";
    } else if (spec.kind == TearOffPaneKind::ViewportSurface) {
        const std::string uri = spec.textureUri.empty() ? "viewport://tearoff_preview" : spec.textureUri;
        ci.xamlContent +=
            "      <wb:ViewportSurface x:Name=\"PreviewSurface\" FlowDirection=\"LeftToRight\" TextureUri=\"" + uri +
            "\" OverlayBadgeText=\"Secondary Tear-Off Viewport\" />\n";
    } else {
        ci.xamlContent +=
            "      <ScrollViewer VerticalScrollBarVisibility=\"Auto\">\n"
            "        <StackPanel Orientation=\"Vertical\" Spacing=\"6\" Margin=\"4\">\n"
            "          <Border x:Name=\"SummaryCard\" Background=\"#FF131C2E\" BorderBrush=\"#FF334155\" BorderThickness=\"1\" CornerRadius=\"4\" Padding=\"10,8\">\n"
            "            <StackPanel Orientation=\"Vertical\" Spacing=\"4\">\n"
            "              <TextBlock x:Name=\"KindBadge\" Text=\"Pane\" FontSize=\"11\" FontWeight=\"Bold\" Foreground=\"#FF38BDF8\" />\n"
            "              <TextBlock x:Name=\"SummaryLabel\" Text=\"Detached floating pane\" FontSize=\"12\" Foreground=\"#FFE2E8F0\" TextWrapping=\"Wrap\" />\n"
            "            </StackPanel>\n"
            "          </Border>\n"
            "          <wb:PropertyGrid x:Name=\"MirrorInspector\" Visibility=\"Collapsed\" />\n"
            "        </StackPanel>\n"
            "      </ScrollViewer>\n";
    }
    ci.xamlContent +=
        "    </Border>\n"
        "  </Grid>\n"
        "</Window>\n";

    std::string rsSrc =
        "module AeroStudio.TearOff;\n"
        "import Aero.UI;\n"
        "import Aero.UI.Workbench;\n"
        "public partial class TearOffPaneWin : Window {\n"
        "    public string CodeSnapshot = \"\";\n"
        "    public bool _redockRequested = false;\n"
        "    public string _paneKind = \"ShellPane\";\n"
        "    public TearOffPaneWin() {\n"
        "        this.InitializeComponent();\n"
        "        var self = this;\n"
        "        if (this.BtnRedock != null) {\n"
        "            this.BtnRedock.Click += (object s, RoutedEventArgs e) => {\n"
        "                self.RequestRedock();\n"
        "            };\n"
        "        }\n"
        "    }\n"
        "    public void RequestRedock() {\n"
        "        this._redockRequested = true;\n"
        "        this.Close();\n"
        "    }\n"
        "    public void ApplyTheme(string themeId) {\n"
        "        string bg = \"#FF0B1120\";\n"
        "        string hdr = \"#FF111827\";\n"
        "        string surf = \"#FF131C2E\";\n"
        "        string brd = \"#FF334155\";\n"
        "        string txt = \"#FFE2E8F0\";\n"
        "        string acc = \"#FF1D4ED8\";\n"
        "        string badge = \"#FF38BDF8\";\n"
        "        if (themeId == \"Midnight\") {\n"
        "            bg = \"#FF050811\"; hdr = \"#FF0A0F1E\"; surf = \"#FF0F1629\"; brd = \"#FF1E293B\"; txt = \"#FFF1F5F9\"; acc = \"#FF4F46E5\"; badge = \"#FF818CF8\";\n"
        "        } else if (themeId == \"Light\") {\n"
        "            bg = \"#FFF1F5F9\"; hdr = \"#FFE2E8F0\"; surf = \"#FFFFFFFF\"; brd = \"#FFCBD5E1\"; txt = \"#FF0F172A\"; acc = \"#FF2563EB\"; badge = \"#FF0284C7\";\n"
        "        } else if (themeId == \"HighContrast\") {\n"
        "            bg = \"#FF000000\"; hdr = \"#FF0A0A0A\"; surf = \"#FF111111\"; brd = \"#FFFFFFFF\"; txt = \"#FFFFFFFF\"; acc = \"#FF00E5FF\"; badge = \"#FF00E5FF\";\n"
        "        }\n"
        "        this.Background = new SolidColorBrush(bg);\n"
        "        if (this.HeaderBar != null) { this.HeaderBar.Background = new SolidColorBrush(hdr); this.HeaderBar.BorderBrush = new SolidColorBrush(brd); }\n"
        "        if (this.BodyHost != null) { this.BodyHost.Background = new SolidColorBrush(bg); }\n"
        "        if (this.TitleLabel != null) { this.TitleLabel.Foreground = new SolidColorBrush(txt); }\n"
        "        if (this.BtnRedock != null) { this.BtnRedock.Background = new SolidColorBrush(acc); this.BtnRedock.Foreground = new SolidColorBrush(themeId == \"HighContrast\" ? \"#FF000000\" : \"#FFFFFFFF\"); }\n";
    if (spec.kind != TearOffPaneKind::CodeEditor && spec.kind != TearOffPaneKind::ViewportSurface) {
        rsSrc +=
            "        if (this.SummaryCard != null) { this.SummaryCard.Background = new SolidColorBrush(surf); this.SummaryCard.BorderBrush = new SolidColorBrush(brd); }\n"
            "        if (this.KindBadge != null) { this.KindBadge.Foreground = new SolidColorBrush(badge); }\n"
            "        if (this.SummaryLabel != null) { this.SummaryLabel.Foreground = new SolidColorBrush(txt); }\n";
    }
    rsSrc +=
        "    }\n"
        "    public void ConfigurePane(string title, string kindName, string summary, string lang, string code, string themeId) {\n"
        "        this._paneKind = kindName;\n"
        "        if (this.TitleLabel != null) { this.TitleLabel.Text = title; }\n";
    if (spec.kind != TearOffPaneKind::CodeEditor && spec.kind != TearOffPaneKind::ViewportSurface) {
        rsSrc +=
            "        if (this.KindBadge != null) { this.KindBadge.Text = kindName; }\n"
            "        if (this.SummaryLabel != null && summary != null && summary.Length > 0) { this.SummaryLabel.Text = summary; }\n";
    }
    rsSrc += "        this.CodeSnapshot = code == null ? \"\" : code;\n";
    if (spec.kind == TearOffPaneKind::CodeEditor) {
        rsSrc +=
            "        if (this.Editor != null) {\n"
            "            this.Editor.Language = lang == null ? \"rs\" : lang;\n"
            "            this.Editor.Text = this.CodeSnapshot;\n"
            "        }\n";
    }
    rsSrc +=
        "        this.ApplyTheme(themeId);\n"
        "    }\n"
        "    public void SetSummaryText(string summary) {\n";
    if (spec.kind != TearOffPaneKind::CodeEditor && spec.kind != TearOffPaneKind::ViewportSurface) {
        rsSrc += "        if (this.SummaryLabel != null && summary != null) { this.SummaryLabel.Text = summary; }\n";
    }
    rsSrc +=
        "    }\n"
        "    public string ReadCode() {\n";
    if (spec.kind == TearOffPaneKind::CodeEditor) {
        rsSrc += "        return this.Editor != null ? this.Editor.Text : this.CodeSnapshot;\n";
    } else {
        rsSrc += "        return this.CodeSnapshot;\n";
    }
    rsSrc +=
        "    }\n"
        "}\n";

    ci.scriptSources.push_back(aero::SourceFile{"TearOffPaneWindow.rs", std::move(rsSrc)});

    if (!entry->windowHost->CompileAndLoad(ci, outError)) {
        wglGuard.InvalidateSavedIf(entry->win32Hglrc);
        wglGuard.SwitchTo(entry->win32Hdc, entry->win32Hglrc);
        entry->windowHost->Shutdown();
        return false;
    }

    entry->cursorManager.RebuildTypeMap(*entry->windowHost);
    const aero::ObjectRef root = entry->windowHost->RootScriptObject();
    if (root.valid()) {
        const std::string kindStr = KindTagName(spec.kind);
        const std::string summary = spec.summaryText.empty()
            ? (entry->title + " [" + kindStr + "]")
            : spec.summaryText;
        (void)entry->windowHost->InvokeScriptMethod(
            root, "ConfigurePane",
            {aero::UnifiedValue{aero::StringValue{entry->title}},
             aero::UnifiedValue{aero::StringValue{kindStr}},
             aero::UnifiedValue{aero::StringValue{summary}},
             aero::UnifiedValue{aero::StringValue{spec.initialLanguage}},
             aero::UnifiedValue{aero::StringValue{spec.initialText}},
             aero::UnifiedValue{aero::StringValue{spec.themeId}}});
    }
    entry->windowHost->StepFrame(0.016f, true);
    entry->cursorManager.ApplyCursor(entry->cursorManager.ResolveCursor(*entry->windowHost));

    windows_[entry->paneId] = std::move(entry);
    return true;
}

bool TearOffWindowManager::TearOffCodePane(
    std::string_view paneId,
    std::string_view title,
    std::string_view language,
    std::string_view initialText,
    std::uint32_t width,
    std::uint32_t height,
    std::string* outError) {
    TearOffPaneSpec spec{};
    spec.paneId = std::string(paneId);
    spec.title = std::string(title);
    spec.defaultZone = "Center";
    spec.kind = TearOffPaneKind::CodeEditor;
    spec.initialLanguage = std::string(language);
    spec.initialText = std::string(initialText);
    spec.width = width;
    spec.height = height;
    return TearOffPane(spec, outError);
}

bool TearOffWindowManager::TearOffViewportPreviewPane(
    std::string_view paneId,
    std::string_view title,
    const std::vector<std::uint8_t>& previewRgbaPixels,
    std::uint32_t texWidth,
    std::uint32_t texHeight,
    std::uint32_t winWidth,
    std::uint32_t winHeight,
    std::string* outError) {
    TearOffPaneSpec spec{};
    spec.paneId = std::string(paneId);
    spec.title = std::string(title);
    spec.defaultZone = "Center";
    spec.kind = TearOffPaneKind::ViewportSurface;
    spec.textureUri = "viewport://tearoff_preview";
    spec.texWidth = texWidth;
    spec.texHeight = texHeight;
    spec.initialRgba = previewRgbaPixels;
    spec.width = winWidth;
    spec.height = winHeight;
    return TearOffPane(spec, outError);
}

bool TearOffWindowManager::UpdateTearOffViewportTexture(
    std::string_view paneId,
    std::uint32_t texWidth,
    std::uint32_t texHeight,
    const std::vector<std::uint8_t>& rgbaPixels,
    std::string_view textureUri) {
    const auto it = windows_.find(std::string(paneId));
    if (it == windows_.end() || !it->second || !it->second->windowHost) return false;
    if (texWidth == 0u || texHeight == 0u || rgbaPixels.empty()) return false;
    ScopedWglContextRestore wglGuard;
    wglGuard.SwitchTo(it->second->win32Hdc, it->second->win32Hglrc);
    aero::NativeTextureHandle texHandle{};
    texHandle.backend = aero::BackendKind::Software;
    texHandle.format = aero::TextureFormat::RGBA8_UNORM;
    texHandle.width = texWidth;
    texHandle.height = texHeight;
    texHandle.flipY = false;
    it->second->windowHost->RegisterExternalViewportTexture(
        std::string(textureUri), texHandle, rgbaPixels);
    return true;
}

bool TearOffWindowManager::UpdateTearOffSummary(std::string_view paneId, std::string_view summaryText) {
    const auto it = windows_.find(std::string(paneId));
    if (it == windows_.end() || !it->second || !it->second->windowHost) return false;
    const aero::ObjectRef root = it->second->windowHost->RootScriptObject();
    if (!root.valid()) return false;
    return it->second->windowHost->InvokeScriptMethod(
        root, "SetSummaryText",
        {aero::UnifiedValue{aero::StringValue{summaryText}}});
}

void TearOffWindowManager::ApplyThemeToAllTearOffWindows(std::string_view themeId) {
    if (windows_.empty()) return;
    ScopedWglContextRestore wglGuard;
    for (auto& [_, w] : windows_) {
        if (!w || !w->windowHost) continue;
        wglGuard.SwitchTo(w->win32Hdc, w->win32Hglrc);
        const aero::ObjectRef root = w->windowHost->RootScriptObject();
        if (root.valid()) {
            (void)w->windowHost->InvokeScriptMethod(
                root, "ApplyTheme",
                {aero::UnifiedValue{aero::StringValue{themeId}}});
        }
    }
}

void TearOffWindowManager::StepAllTearOffWindows(float dtSeconds) {
    if (windows_.empty()) return;
    ScopedWglContextRestore wglGuard;
    for (auto& [_, w] : windows_) {
        if (w && w->windowHost) {
            wglGuard.SwitchTo(w->win32Hdc, w->win32Hglrc);
            const bool forceSync = w->windowHost->WindowHost().NeedsPresent();
            w->windowHost->StepFrame(dtSeconds, forceSync);
            w->cursorManager.ApplyCursor(w->cursorManager.ResolveCursor(*w->windowHost));
        }
    }
}

std::vector<std::string> TearOffWindowManager::CollectCloseRequestedPaneIds() const {
    std::vector<std::string> closed;
    for (const auto& [id, w] : windows_) {
        if (!w || !w->windowHost) continue;
        bool shouldClose = w->windowHost->WindowHost().ShouldClose();
        if (!shouldClose) {
            const aero::ObjectRef root = w->windowHost->RootScriptObject();
            aero::UnifiedValue redockVal{};
            if (root.valid() && w->windowHost->ReadScriptMember(root, "_redockRequested", redockVal)) {
                bool rq = false;
                if (redockVal.tryGetBool(rq) && rq) {
                    shouldClose = true;
                }
            }
        }
        if (shouldClose) {
            closed.push_back(id);
        }
    }
    std::sort(closed.begin(), closed.end());
    return closed;
}

aero::AeroAppHost* TearOffWindowManager::FindWindowHost(std::string_view paneId) noexcept {
    const auto it = windows_.find(std::string(paneId));
    if (it == windows_.end() || !it->second) return nullptr;
    return it->second->windowHost.get();
}

bool TearOffWindowManager::RenderTearOffWindowHeadless(
    std::string_view paneId,
    std::vector<std::uint8_t>& outRgba) {
    const auto it = windows_.find(std::string(paneId));
    if (it == windows_.end() || !it->second || !it->second->windowHost) return false;
    return it->second->windowHost->RenderHeadlessRgba(it->second->width, it->second->height, outRgba);
}

bool TearOffWindowManager::RedockWindow(std::string_view paneId, std::string* outLatestCodeText) {
    const auto it = windows_.find(std::string(paneId));
    if (it == windows_.end()) return false;
    auto& entry = it->second;
    if (entry && entry->windowHost) {
        ScopedWglContextRestore wglGuard;
        wglGuard.InvalidateSavedIf(entry->win32Hglrc);
        wglGuard.SwitchTo(entry->win32Hdc, entry->win32Hglrc);
        if (outLatestCodeText) {
            const aero::ObjectRef root = entry->windowHost->RootScriptObject();
            aero::UnifiedValue retVal{};
            if (root.valid() && entry->windowHost->InvokeScriptMethod(root, "ReadCode", {}, &retVal)) {
                *outLatestCodeText = DecodeUnifiedString(*entry->windowHost, retVal);
            }
            if (outLatestCodeText->empty() && root.valid()) {
                aero::UnifiedValue fieldVal{};
                if (entry->windowHost->ReadScriptMember(root, "CodeSnapshot", fieldVal)) {
                    *outLatestCodeText = DecodeUnifiedString(*entry->windowHost, fieldVal);
                }
            }
        }
        entry->cursorManager.Detach();
        entry->windowHost->Shutdown();
    }
    windows_.erase(it);
    return true;
}

std::vector<std::string> TearOffWindowManager::TornOffPaneIds() const {
    std::vector<std::string> ids;
    ids.reserve(windows_.size());
    for (const auto& [id, _] : windows_) {
        ids.push_back(id);
    }
    std::sort(ids.begin(), ids.end());
    return ids;
}

bool TearOffWindowManager::IsPaneTornOff(std::string_view paneId) const noexcept {
    return windows_.find(std::string(paneId)) != windows_.end();
}

TearOffPaneKind TearOffWindowManager::PaneKind(std::string_view paneId) const noexcept {
    const auto it = windows_.find(std::string(paneId));
    if (it == windows_.end() || !it->second) return TearOffPaneKind::GenericShellPane;
    return it->second->kind;
}

float TearOffWindowManager::WindowDpiScale(std::string_view paneId) const noexcept {
    const auto it = windows_.find(std::string(paneId));
    if (it == windows_.end() || !it->second || !it->second->windowHost) {
        return 1.0f;
    }
    return it->second->windowHost->WindowHost().DpiScale();
}

} // namespace aero_studio
