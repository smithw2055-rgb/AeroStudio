#pragma once

#include "aero/render/RenderDevice.hpp"
#include "aero_studio/bridge/StudioGizmoTypes.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio::bridge {

struct ViewportResizeDesc {
    std::uint32_t logicalWidth = 0;
    std::uint32_t logicalHeight = 0;
    std::uint32_t physicalWidth = 0;
    std::uint32_t physicalHeight = 0;
    float dpiScale = 1.0f;
    aero::BackendKind hostUiBackend = aero::BackendKind::D3D11;
    void* hostNativeDevice = nullptr; // e.g. ID3D11Device* on AeroStudio D3D11RenderDevice
};

struct ViewportInputEvent {
    enum class Kind : std::uint8_t {
        PointerDown = 0,
        PointerMove = 1,
        PointerUp = 2,
        Wheel = 3,
        KeyDown = 4,
        KeyUp = 5,
        FocusLost = 6,
    };
    Kind kind = Kind::PointerMove;
    float normX = 0.0f;
    float normY = 0.0f;
    float wheelDelta = 0.0f;
    int button = 0;
    std::uint32_t modifiers = 0;
    std::uint16_t keyCode = 0;
};

// Fixed 192-byte POD frame header synchronized alongside external GPU shared textures
// so AeroStudio can render high-DPI vector gizmos & selection bounds locally at zero latency.
struct ViewportFrameMetadata {
    float viewMatrix[16] = {
        1, 0, 0, 0,
        0, 1, 0, 0,
        0, 0, 1, 0,
        0, 0, 0, 1};
    float projMatrix[16] = {
        1, 0, 0, 0,
        0, 1, 0, 0,
        0, 0, 1, 0,
        0, 0, 0, 1};
    float cameraWorldPos[3] = {0.0f, 3.5f, 8.5f};
    std::uint32_t flags = 0u; // bit 0: isOrthographic, bit 1: hasSelectionBounds
    float pivotWorldPos[3] = {0.0f, 0.0f, 0.0f};
    float pivotPad = 0.0f;
    float worldAabbMin[3] = {-0.5f, -0.5f, -0.5f};
    float minPad = 0.0f;
    float worldAabbMax[3] = {0.5f, 0.5f, 0.5f};
    float maxPad = 0.0f;
};
static_assert(sizeof(ViewportFrameMetadata) == 192u, "ViewportFrameMetadata must be exactly 192 bytes");

struct ViewportFrameOutput {
    std::uint64_t frameRevision = 0;        // AeroStudio skips rebinding when unchanged
    aero::NativeTextureHandle gpuTexture{}; // Zero-copy D3D11 SRV / Vulkan / Metal / OpenGL
    std::vector<std::uint8_t> cpuFallback;  // Used only in headless CI or cross-adapter fallback
    std::string overlayBadgeText;
    ViewportFrameMetadata metadata{};
};

class IViewportSurfaceBridge {
public:
    virtual ~IViewportSurfaceBridge() = default;

    [[nodiscard]] virtual std::string_view ChannelUri() const noexcept = 0; // e.g. "viewport://scene_main"
    virtual void OnViewportVisibilityChanged(bool visible) = 0;
    virtual void OnViewportResized(const ViewportResizeDesc& desc) = 0;
    virtual void OnViewportInput(const ViewportInputEvent& ev) = 0;
    virtual bool PollFrameOutput(ViewportFrameOutput& outFrame) = 0;
    [[nodiscard]] virtual std::uint64_t CurrentFrameRevision() const noexcept { return 0u; }

    // Optional WYSIWYG Scene Picking, Streaming Preview Transform & 3-Stage Drag-Drop Ghost Protocol
    [[nodiscard]] virtual std::vector<std::uint64_t> PickEntitiesInRect(int x0, int y0, int x1, int y1) {
        (void)x0; (void)y0; (void)x1; (void)y1;
        return {};
    }
    virtual void PreviewTransform(std::uint64_t nodeId, const StudioTransform3D& worldTrs) {
        (void)nodeId; (void)worldTrs;
    }
    virtual bool BeginAssetDrag(std::string_view assetGuid, std::string_view assetPath, std::string_view ext) {
        (void)assetGuid; (void)assetPath; (void)ext;
        return false;
    }
    virtual bool UpdateAssetDrag(float normX, float normY, bool snapEnabled, float gridStep) {
        (void)normX; (void)normY; (void)snapEnabled; (void)gridStep;
        return false;
    }
    virtual std::uint64_t CommitAssetDrop() { return 0u; }
    virtual void CancelAssetDrag() {}
};

// Stage Backdrop surface for pure UI / XAML HUD authoring when no external 3D engine is mounted.
// Supports loading reference screenshots (.png/.bmp/.tga/.ppm), adjustable opacity, or dark/light blueprint grids.
class StageBackdropSurface final : public IViewportSurfaceBridge {
public:
    enum class Style : std::uint8_t {
        DarkBlueprintGrid = 0,
        LightPaperGrid = 1,
        Checkerboard = 2,
        ReferenceImage = 3,
    };

    explicit StageBackdropSurface(std::string channelUri = "viewport://scene_main");

    void SetStyle(Style style) noexcept;
    [[nodiscard]] Style GetStyle() const noexcept { return style_; }

    void SetOpacity(float opacity01) noexcept;
    [[nodiscard]] float Opacity() const noexcept { return opacity_; }

    bool LoadReferenceImage(const std::filesystem::path& imagePath, std::string* outError = nullptr);
    void ClearReferenceImage() noexcept;
    [[nodiscard]] const std::filesystem::path& ReferenceImagePath() const noexcept { return refImagePath_; }

    [[nodiscard]] std::string_view ChannelUri() const noexcept override { return channelUri_; }
    void OnViewportVisibilityChanged(bool visible) override { visible_ = visible; }
    void OnViewportResized(const ViewportResizeDesc& desc) override;
    void OnViewportInput(const ViewportInputEvent& ev) override { (void)ev; }
    bool PollFrameOutput(ViewportFrameOutput& outFrame) override;
    [[nodiscard]] std::uint64_t CurrentFrameRevision() const noexcept override { return revision_; }

private:
    void RebuildPixels();

    std::string channelUri_;
    Style style_ = Style::DarkBlueprintGrid;
    float opacity_ = 0.85f;
    bool visible_ = true;
    bool dirty_ = true;
    std::uint32_t width_ = 640u;
    std::uint32_t height_ = 360u;
    std::uint64_t revision_ = 1u;

    std::filesystem::path refImagePath_;
    std::uint32_t refW_ = 0u;
    std::uint32_t refH_ = 0u;
    std::vector<std::uint8_t> refRgba_;
    std::vector<std::uint8_t> cachedPixels_;
};

} // namespace aero_studio::bridge
