#include "aero_studio/bridge/IViewportSurfaceBridge.hpp"
#include "aero_studio/bridge/IAssetPreviewProvider.hpp"

#include <algorithm>
#include <cmath>

namespace aero_studio::bridge {

StageBackdropSurface::StageBackdropSurface(std::string channelUri)
    : channelUri_(std::move(channelUri)) {}

void StageBackdropSurface::SetStyle(Style style) noexcept {
    if (style_ != style) {
        style_ = style;
        dirty_ = true;
        ++revision_;
    }
}

void StageBackdropSurface::SetOpacity(float opacity01) noexcept {
    const float clamped = std::clamp(opacity01, 0.0f, 1.0f);
    if (std::fabs(opacity_ - clamped) > 1e-4f) {
        opacity_ = clamped;
        dirty_ = true;
        ++revision_;
    }
}

bool StageBackdropSurface::LoadReferenceImage(const std::filesystem::path& imagePath, std::string* outError) {
    StudioImageData img{};
    if (!StudioImageLoader::LoadRgbaFromFile(imagePath, img, outError)) {
        return false;
    }
    refImagePath_ = imagePath;
    refW_ = img.width;
    refH_ = img.height;
    refRgba_ = std::move(img.rgba);
    style_ = Style::ReferenceImage;
    dirty_ = true;
    ++revision_;
    return true;
}

void StageBackdropSurface::ClearReferenceImage() noexcept {
    refImagePath_.clear();
    refW_ = 0u;
    refH_ = 0u;
    refRgba_.clear();
    if (style_ == Style::ReferenceImage) {
        style_ = Style::DarkBlueprintGrid;
    }
    dirty_ = true;
    ++revision_;
}

void StageBackdropSurface::OnViewportResized(const ViewportResizeDesc& desc) {
    const std::uint32_t nextW = std::clamp(desc.physicalWidth > 0u ? desc.physicalWidth : desc.logicalWidth, 16u, 4096u);
    const std::uint32_t nextH = std::clamp(desc.physicalHeight > 0u ? desc.physicalHeight : desc.logicalHeight, 16u, 4096u);
    if (nextW != width_ || nextH != height_) {
        width_ = nextW;
        height_ = nextH;
        dirty_ = true;
        ++revision_;
    }
}

void StageBackdropSurface::RebuildPixels() {
    cachedPixels_.assign(static_cast<std::size_t>(width_) * height_ * 4u, 0u);
    const auto alphaU8 = static_cast<std::uint8_t>(std::clamp(opacity_ * 255.0f, 0.0f, 255.0f));

    for (std::uint32_t y = 0; y < height_; ++y) {
        for (std::uint32_t x = 0; x < width_; ++x) {
            const std::size_t off = (static_cast<std::size_t>(y) * width_ + x) * 4u;
            std::uint8_t r = 18u, g = 24u, b = 34u;

            if (style_ == Style::ReferenceImage && refW_ > 0u && refH_ > 0u && !refRgba_.empty()) {
                const std::uint32_t sx = std::min(refW_ - 1u, (x * refW_) / width_);
                const std::uint32_t sy = std::min(refH_ - 1u, (y * refH_) / height_);
                const std::size_t sOff = (static_cast<std::size_t>(sy) * refW_ + sx) * 4u;
                r = static_cast<std::uint8_t>((static_cast<unsigned>(refRgba_[sOff + 0u]) * alphaU8) / 255u);
                g = static_cast<std::uint8_t>((static_cast<unsigned>(refRgba_[sOff + 1u]) * alphaU8) / 255u);
                b = static_cast<std::uint8_t>((static_cast<unsigned>(refRgba_[sOff + 2u]) * alphaU8) / 255u);
            } else {
                if (style_ == Style::LightPaperGrid) {
                    const bool major = (x % 64u == 0u) || (y % 64u == 0u);
                    const bool minor = (x % 16u == 0u) || (y % 16u == 0u);
                    r = major ? 203u : (minor ? 226u : 241u);
                    g = major ? 213u : (minor ? 232u : 245u);
                    b = major ? 225u : (minor ? 240u : 249u);
                } else if (style_ == Style::Checkerboard) {
                    const bool odd = (((x / 16u) + (y / 16u)) & 1u) != 0u;
                    r = odd ? 34u : 24u;
                    g = odd ? 40u : 29u;
                    b = odd ? 52u : 38u;
                } else {
                    const bool major = (x % 64u == 0u) || (y % 64u == 0u);
                    const bool minor = (x % 16u == 0u) || (y % 16u == 0u);
                    r = major ? 62u : (minor ? 38u : 24u);
                    g = major ? 92u : (minor ? 54u : 34u);
                    b = major ? 136u : (minor ? 78u : 50u);
                }
                if (alphaU8 < 255u) {
                    r = static_cast<std::uint8_t>((static_cast<unsigned>(r) * alphaU8) / 255u);
                    g = static_cast<std::uint8_t>((static_cast<unsigned>(g) * alphaU8) / 255u);
                    b = static_cast<std::uint8_t>((static_cast<unsigned>(b) * alphaU8) / 255u);
                }
            }

            cachedPixels_[off + 0u] = r;
            cachedPixels_[off + 1u] = g;
            cachedPixels_[off + 2u] = b;
            cachedPixels_[off + 3u] = 255u;
        }
    }
    dirty_ = false;
}

bool StageBackdropSurface::PollFrameOutput(ViewportFrameOutput& outFrame) {
    if (!visible_) return false;
    if (dirty_ || cachedPixels_.empty()) {
        RebuildPixels();
    }
    outFrame.frameRevision = revision_;
    outFrame.gpuTexture = aero::NativeTextureHandle{};
    outFrame.gpuTexture.backend = aero::BackendKind::Software;
    outFrame.gpuTexture.format = aero::TextureFormat::RGBA8_UNORM;
    outFrame.gpuTexture.width = width_;
    outFrame.gpuTexture.height = height_;
    outFrame.gpuTexture.mipLevels = 1u;
    outFrame.gpuTexture.isPremultiplied = true;
    outFrame.cpuFallback = cachedPixels_;
    outFrame.overlayBadgeText = style_ == Style::ReferenceImage
        ? ("Stage Backdrop: " + [&]() {
              const auto u8 = refImagePath_.filename().generic_u8string();
              return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
          }())
        : "Stage Backdrop (Pure Hardware UI)";
    return true;
}

} // namespace aero_studio::bridge
