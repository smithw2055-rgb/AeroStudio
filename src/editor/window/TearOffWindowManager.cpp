#include "aero_studio/window/TearOffWindowManager.hpp"

#include "aero/compiler/AeroCompilerV3.hpp"

namespace aero_studio {

namespace {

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

} // namespace

TearOffWindowManager::TearOffWindowManager(
    std::filesystem::path stdlibDllPath,
    std::filesystem::path cacheDir,
    bool headlessMode)
    : stdlibDllPath_(std::move(stdlibDllPath)),
      cacheDir_(std::move(cacheDir)),
      headless_(headlessMode) {}

TearOffWindowManager::~TearOffWindowManager() {
    for (auto& [_, w] : windows_) {
        if (w.windowHost) w.windowHost->Shutdown();
    }
    windows_.clear();
}

bool TearOffWindowManager::TearOffCodePane(
    std::string_view paneId,
    std::string_view title,
    std::string_view language,
    std::string_view initialText,
    std::uint32_t width,
    std::uint32_t height,
    std::string* outError) {
    aero::AeroAppHostConfig hc{};
    hc.viewportWidth = width;
    hc.viewportHeight = height;
    hc.headless = headless_;
    hc.preferSoftwareRasterizer = headless_;
    hc.windowTitle = std::string(title);

    auto host = std::make_unique<aero::AeroAppHost>(hc);
    if (!host->InitializeRuntime()) {
        if (outError) *outError = host->LastError();
        return false;
    }

    aero::AeroV3CompileInput ci{};
    ci.includeStdlib = true;
    ci.useStdlibDll = true;
    ci.stdlibDllPath = stdlibDllPath_.string();
    ci.allowDiskCache = false;
    ci.xamlPath = "TearOffCodeWindow.xaml";
    ci.xamlContent =
        "<Window xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
        "        xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
        "        x:Class=\"AeroStudio.TearOff.TearOffCodeWin\"\n"
        "        Background=\"#FF090D16\">\n"
        "  <CodeEditorView x:Name=\"Editor\" />\n"
        "</Window>\n";
    ci.scriptSources.push_back(aero::SourceFile{
        "TearOffCodeWindow.rs",
        "module AeroStudio.TearOff;\n"
        "import Aero.UI;\n"
        "public partial class TearOffCodeWin : Window {\n"
        "    public string CodeSnapshot = \"\";\n"
        "    public TearOffCodeWin() {\n"
        "        this.InitializeComponent();\n"
        "    }\n"
        "    public void Configure(string lang, string code) {\n"
        "        this.Editor.Language = lang;\n"
        "        this.Editor.Text = code;\n"
        "        this.CodeSnapshot = code;\n"
        "    }\n"
        "    public string ReadCode() {\n"
        "        return this.Editor.Text;\n"
        "    }\n"
        "}\n"});

    if (!host->CompileAndLoad(ci, outError)) {
        return false;
    }

    const aero::ObjectRef root = host->RootScriptObject();
    if (root.valid()) {
        (void)host->InvokeScriptMethod(
            root, "Configure",
            {aero::UnifiedValue{aero::StringValue{language}},
             aero::UnifiedValue{aero::StringValue{initialText}}});
    }
    host->StepFrame(0.016f, true);

    TearOffWindowEntry entry{};
    entry.paneId = std::string(paneId);
    entry.title = std::string(title);
    entry.width = width;
    entry.height = height;
    entry.windowHost = std::move(host);
    windows_[entry.paneId] = std::move(entry);
    return true;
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
    aero::AeroAppHostConfig hc{};
    hc.viewportWidth = winWidth;
    hc.viewportHeight = winHeight;
    hc.headless = headless_;
    hc.preferSoftwareRasterizer = headless_;
    hc.windowTitle = std::string(title);

    auto host = std::make_unique<aero::AeroAppHost>(hc);
    if (!host->InitializeRuntime()) {
        if (outError) *outError = host->LastError();
        return false;
    }
    host->RegisterExternalViewportTexture("viewport://tearoff_preview", 0u, texWidth, texHeight, false, previewRgbaPixels);

    aero::AeroV3CompileInput ci{};
    ci.includeStdlib = true;
    ci.useStdlibDll = true;
    ci.stdlibDllPath = stdlibDllPath_.string();
    ci.allowDiskCache = !cacheDir_.empty();
    ci.cacheDir = cacheDir_.generic_string();
    ci.xamlPath = "TearOffViewportWin.xaml";
    ci.xamlContent =
        "<Window xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
        "        xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
        "        x:Class=\"AeroStudio.TearOff.TearOffViewportWin\"\n"
        "        Background=\"#FF090D16\">\n"
        "  <ViewportSurface x:Name=\"PreviewSurface\" TextureUri=\"viewport://tearoff_preview\" OverlayBadgeText=\"Secondary Tear-Off Preview\" />\n"
        "</Window>\n";
    ci.scriptSources.push_back(aero::SourceFile{
        "TearOffViewportWin.rs",
        "module AeroStudio.TearOff;\n"
        "import Aero.UI;\n"
        "public partial class TearOffViewportWin : Window {\n"
        "    public TearOffViewportWin() { this.InitializeComponent(); }\n"
        "}\n"});

    if (!host->CompileAndLoad(ci, outError)) {
        return false;
    }
    host->StepFrame(0.016f, true);

    TearOffWindowEntry entry{};
    entry.paneId = std::string(paneId);
    entry.title = std::string(title);
    entry.width = winWidth;
    entry.height = winHeight;
    entry.windowHost = std::move(host);
    windows_[entry.paneId] = std::move(entry);
    return true;
}

void TearOffWindowManager::StepAllTearOffWindows(float dtSeconds) {
    for (auto& [_, w] : windows_) {
        if (w.windowHost) {
            w.windowHost->StepFrame(dtSeconds, true);
        }
    }
}

bool TearOffWindowManager::RenderTearOffWindowHeadless(
    std::string_view paneId,
    std::vector<std::uint8_t>& outRgba) {
    const auto it = windows_.find(std::string(paneId));
    if (it == windows_.end() || !it->second.windowHost) return false;
    return it->second.windowHost->RenderHeadlessRgba(it->second.width, it->second.height, outRgba);
}

bool TearOffWindowManager::RedockWindow(std::string_view paneId, std::string* outLatestCodeText) {
    const auto it = windows_.find(std::string(paneId));
    if (it == windows_.end()) return false;
    if (outLatestCodeText && it->second.windowHost) {
        const aero::ObjectRef root = it->second.windowHost->RootScriptObject();
        aero::UnifiedValue retVal{};
        if (root.valid() && it->second.windowHost->InvokeScriptMethod(root, "ReadCode", {}, &retVal)) {
            *outLatestCodeText = DecodeUnifiedString(*it->second.windowHost, retVal);
        }
        if (outLatestCodeText->empty() && root.valid()) {
            aero::UnifiedValue fieldVal{};
            if (it->second.windowHost->ReadScriptMember(root, "CodeSnapshot", fieldVal)) {
                *outLatestCodeText = DecodeUnifiedString(*it->second.windowHost, fieldVal);
            }
        }
    }
    if (it->second.windowHost) {
        it->second.windowHost->Shutdown();
    }
    windows_.erase(it);
    return true;
}

bool TearOffWindowManager::IsPaneTornOff(std::string_view paneId) const noexcept {
    return windows_.find(std::string(paneId)) != windows_.end();
}

} // namespace aero_studio
