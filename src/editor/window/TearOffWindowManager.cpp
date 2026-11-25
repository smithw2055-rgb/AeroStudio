#include "aero_studio/window/TearOffWindowManager.hpp"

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

} // namespace

TearOffWindowManager::TearOffWindowManager(
    std::filesystem::path stdlibDllPath,
    std::filesystem::path cacheDir,
    bool headlessMode,
    bool enableHighDpi,
    float dpiScale)
    : stdlibDllPath_(std::move(stdlibDllPath)),
      cacheDir_(std::move(cacheDir)),
      headless_(headlessMode),
      enableHighDpi_(enableHighDpi),
      dpiScale_(dpiScale) {}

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

bool TearOffWindowManager::TearOffCodePane(
    std::string_view paneId,
    std::string_view title,
    std::string_view language,
    std::string_view initialText,
    std::uint32_t width,
    std::uint32_t height,
    std::string* outError) {
    if (IsPaneTornOff(paneId)) {
        (void)RedockWindow(paneId, nullptr);
    }

    ScopedWglContextRestore wglGuard;

    aero::AeroAppHostConfig hc{};
    hc.viewportWidth = width;
    hc.viewportHeight = height;
    hc.headless = headless_;
    hc.preferSoftwareRasterizer = headless_;
    hc.enableHighDpi = enableHighDpi_;
    hc.dpiScale = dpiScale_;
    hc.windowTitle = std::string(title);

    auto entry = std::make_unique<TearOffWindowEntry>();
    entry->paneId = std::string(paneId);
    entry->title = std::string(title);
    entry->width = width;
    entry->height = height;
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
        (void)entry->cursorManager.AttachToCurrentWglWindow();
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
        tryLoadFont("C:/Windows/Fonts/simhei.ttf", "SimHei", false);
        tryLoadFont("C:/Windows/Fonts/arial.ttf", "Arial", false);
    }
#endif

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
        "        FontFamily=\"Segoe UI, SimHei, Arial\"\n"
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

    if (!entry->windowHost->CompileAndLoad(ci, outError)) {
        wglGuard.InvalidateSavedIf(entry->win32Hglrc);
        wglGuard.SwitchTo(entry->win32Hdc, entry->win32Hglrc);
        entry->windowHost->Shutdown();
        return false;
    }

    entry->cursorManager.RebuildTypeMap(*entry->windowHost);
    const aero::ObjectRef root = entry->windowHost->RootScriptObject();
    if (root.valid()) {
        (void)entry->windowHost->InvokeScriptMethod(
            root, "Configure",
            {aero::UnifiedValue{aero::StringValue{language}},
             aero::UnifiedValue{aero::StringValue{initialText}}});
    }
    entry->windowHost->StepFrame(0.016f, true);
    entry->cursorManager.ApplyCursor(entry->cursorManager.ResolveCursor(*entry->windowHost));

    windows_[entry->paneId] = std::move(entry);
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
    if (IsPaneTornOff(paneId)) {
        (void)RedockWindow(paneId, nullptr);
    }

    ScopedWglContextRestore wglGuard;

    aero::AeroAppHostConfig hc{};
    hc.viewportWidth = winWidth;
    hc.viewportHeight = winHeight;
    hc.headless = headless_;
    hc.preferSoftwareRasterizer = headless_;
    hc.enableHighDpi = enableHighDpi_;
    hc.dpiScale = dpiScale_;
    hc.windowTitle = std::string(title);

    auto entry = std::make_unique<TearOffWindowEntry>();
    entry->paneId = std::string(paneId);
    entry->title = std::string(title);
    entry->width = winWidth;
    entry->height = winHeight;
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
        (void)entry->cursorManager.AttachToCurrentWglWindow();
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

    entry->windowHost->RegisterExternalViewportTexture("viewport://tearoff_preview", 0u, texWidth, texHeight, false, previewRgbaPixels);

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

    if (!entry->windowHost->CompileAndLoad(ci, outError)) {
        wglGuard.InvalidateSavedIf(entry->win32Hglrc);
        wglGuard.SwitchTo(entry->win32Hdc, entry->win32Hglrc);
        entry->windowHost->Shutdown();
        return false;
    }
    entry->cursorManager.RebuildTypeMap(*entry->windowHost);
    entry->windowHost->StepFrame(0.016f, true);
    entry->cursorManager.ApplyCursor(entry->cursorManager.ResolveCursor(*entry->windowHost));

    windows_[entry->paneId] = std::move(entry);
    return true;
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
        if (w && w->windowHost && w->windowHost->WindowHost().ShouldClose()) {
            closed.push_back(id);
        }
    }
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

bool TearOffWindowManager::IsPaneTornOff(std::string_view paneId) const noexcept {
    return windows_.find(std::string(paneId)) != windows_.end();
}

float TearOffWindowManager::WindowDpiScale(std::string_view paneId) const noexcept {
    const auto it = windows_.find(std::string(paneId));
    if (it == windows_.end() || !it->second || !it->second->windowHost) {
        return 1.0f;
    }
    return it->second->windowHost->WindowHost().DpiScale();
}

} // namespace aero_studio
