#pragma once

#include "aero/app/AeroAppHost.hpp"
#include "aero_studio/window/StudioCursorManager.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace aero_studio {

enum class TearOffPaneKind : std::uint8_t {
    GenericShellPane = 0,
    CodeEditor = 1,
    ViewportSurface = 2,
    Inspector = 3,
    Outliner = 4,
    Assets = 5,
    Console = 6,
    VisualGraph = 7,
    Sequencer = 8,
    Profiler = 9,
    Debugger = 10,
    XamlDesigner = 11,
    CustomHost = 12,
    History = 13,
    Validator = 14,
    TilemapPalette = 15,
};

struct TearOffPaneSpec {
    std::string paneId;
    std::string title;
    std::string defaultZone = "Center";
    TearOffPaneKind kind = TearOffPaneKind::GenericShellPane;
    std::string themeId = "DarkSlate";
    std::string languageCode = "en";
    std::string flowDirection = "LeftToRight";
    std::string initialText;
    std::string initialLanguage = "rs";
    std::string textureUri = "viewport://tearoff_preview";
    std::uint32_t texWidth = 0u;
    std::uint32_t texHeight = 0u;
    std::vector<std::uint8_t> initialRgba;
    std::string summaryText;
    std::uint32_t width = 820u;
    std::uint32_t height = 580u;
};

struct TearOffWindowEntry {
    std::string paneId;
    std::string title;
    std::string defaultZone = "Center";
    TearOffPaneKind kind = TearOffPaneKind::GenericShellPane;
    std::uint32_t width = 800u;
    std::uint32_t height = 560u;
    void* win32Hdc = nullptr;
    void* win32Hglrc = nullptr;
    std::unique_ptr<aero::AeroAppHost> windowHost;
    StudioCursorManager cursorManager;
};

// Manages secondary independent AeroAppHost windows torn off from the main DockingWorkspace
class TearOffWindowManager {
public:
    TearOffWindowManager(
        std::filesystem::path stdlibDllPath,
        std::filesystem::path cacheDir,
        bool headlessMode = true,
        bool enableHighDpi = true,
        float dpiScale = 0.0f,
        aero::RequestedBackend uiBackend = aero::RequestedBackend::Auto);
    ~TearOffWindowManager();

    bool TearOffPane(const TearOffPaneSpec& spec, std::string* outError = nullptr);

    bool TearOffCodePane(
        std::string_view paneId,
        std::string_view title,
        std::string_view language,
        std::string_view initialText,
        std::uint32_t width = 820u,
        std::uint32_t height = 580u,
        std::string* outError = nullptr);

    bool TearOffViewportPreviewPane(
        std::string_view paneId,
        std::string_view title,
        const std::vector<std::uint8_t>& previewRgbaPixels,
        std::uint32_t texWidth,
        std::uint32_t texHeight,
        std::uint32_t winWidth = 800u,
        std::uint32_t winHeight = 520u,
        std::string* outError = nullptr);

    bool UpdateTearOffViewportTexture(
        std::string_view paneId,
        std::uint32_t texWidth,
        std::uint32_t texHeight,
        const std::vector<std::uint8_t>& rgbaPixels,
        std::string_view textureUri = "viewport://tearoff_preview");

    bool UpdateTearOffSummary(std::string_view paneId, std::string_view summaryText);
    void ApplyThemeToAllTearOffWindows(std::string_view themeId);

    void StepAllTearOffWindows(float dtSeconds = 0.016f);
    [[nodiscard]] std::vector<std::string> CollectCloseRequestedPaneIds() const;
    [[nodiscard]] aero::AeroAppHost* FindWindowHost(std::string_view paneId) noexcept;
    [[nodiscard]] bool RenderTearOffWindowHeadless(
        std::string_view paneId,
        std::vector<std::uint8_t>& outRgba);

    // Reads latest edited text before closing/re-docking a torn-off code pane back into main workbench
    bool RedockWindow(std::string_view paneId, std::string* outLatestCodeText = nullptr);

    [[nodiscard]] std::size_t ActiveWindowCount() const noexcept { return windows_.size(); }
    [[nodiscard]] std::vector<std::string> TornOffPaneIds() const;
    [[nodiscard]] bool IsPaneTornOff(std::string_view paneId) const noexcept;
    [[nodiscard]] TearOffPaneKind PaneKind(std::string_view paneId) const noexcept;
    [[nodiscard]] float WindowDpiScale(std::string_view paneId) const noexcept;

private:
    std::filesystem::path stdlibDllPath_;
    std::filesystem::path cacheDir_;
    bool headless_ = true;
    bool enableHighDpi_ = true;
    float dpiScale_ = 0.0f;
    aero::RequestedBackend uiBackend_ = aero::RequestedBackend::Auto;
    std::unordered_map<std::string, std::unique_ptr<TearOffWindowEntry>> windows_;
};

} // namespace aero_studio
