#include "aero_studio/bridge/IAssetPreviewProvider.hpp"
#include "aero/render/ImageDecoders.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <sstream>

namespace aero_studio::bridge {

namespace {

std::string LowerAscii(std::string_view sv) {
    std::string out(sv);
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

std::string ReadWholeText(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in.is_open()) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

class ImageAssetPreviewProvider final : public IAssetPreviewProvider {
public:
    [[nodiscard]] std::string_view ProviderId() const noexcept override { return "builtin.image"; }

    [[nodiscard]] bool CanHandleExtension(std::string_view ext) const noexcept override {
        return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tga";
    }

    [[nodiscard]] bool InspectAndRenderPreview(
        const std::filesystem::path& absPath,
        std::string_view relativePath,
        AssetPreviewOutput& outPreview,
        std::string* outError) override {
        StudioImageData img{};
        if (!StudioImageLoader::LoadRgbaFromFile(absPath, img, outError)) {
            return false;
        }
        outPreview.summaryTitle = std::string(relativePath);
        outPreview.formatLabel = "RGBA8";
        outPreview.pixelWidth = img.width;
        outPreview.pixelHeight = img.height;
        outPreview.metadataRows = {
            {"Dimensions", std::to_string(img.width) + "x" + std::to_string(img.height)},
            {"Format", "RGBA8"},
            {"Bytes", std::to_string(img.rgba.size())},
        };
        outPreview.previewRgba = std::move(img.rgba);
        return true;
    }
};

class TextDocumentPreviewProvider final : public IAssetPreviewProvider {
public:
    [[nodiscard]] std::string_view ProviderId() const noexcept override { return "builtin.text_doc"; }

    [[nodiscard]] bool CanHandleExtension(std::string_view ext) const noexcept override {
        return ext == ".xaml" || ext == ".rs" || ext == ".cs" || ext == ".agraph" ||
               ext == ".aseq" || ext == ".adata" || ext == ".casset" || ext == ".json" ||
               ext == ".amat" || ext == ".ascene";
    }

    [[nodiscard]] bool InspectAndRenderPreview(
        const std::filesystem::path& absPath,
        std::string_view relativePath,
        AssetPreviewOutput& outPreview,
        std::string* outError) override {
        const std::string text = ReadWholeText(absPath);
        if (text.empty() && !std::filesystem::exists(absPath)) {
            if (outError) *outError = "Asset file does not exist: " + absPath.string();
            return false;
        }
        std::size_t lineCount = text.empty() ? 0u : 1u;
        for (char c : text) {
            if (c == '\n') ++lineCount;
        }
        outPreview.summaryTitle = std::string(relativePath);
        outPreview.formatLabel = "UTF-8";
        outPreview.pixelWidth = 128u;
        outPreview.pixelHeight = 128u;
        outPreview.metadataRows = {
            {"Path", std::string(relativePath)},
            {"Lines", std::to_string(lineCount)},
            {"Bytes", std::to_string(text.size())},
        };
        outPreview.previewRgba.assign(128u * 128u * 4u, 0u);
        for (std::uint32_t y = 0; y < 128u; ++y) {
            for (std::uint32_t x = 0; x < 128u; ++x) {
                const std::size_t off = (static_cast<std::size_t>(y) * 128u + x) * 4u;
                const bool stripe = (y >= 20u && y <= 108u && (y % 14u) < 4u && x >= 18u && x <= 104u);
                outPreview.previewRgba[off + 0u] = stripe ? 96u : 22u;
                outPreview.previewRgba[off + 1u] = stripe ? 165u : 28u;
                outPreview.previewRgba[off + 2u] = stripe ? 250u : 38u;
                outPreview.previewRgba[off + 3u] = 255u;
            }
        }
        return true;
    }
};

class BinaryMediaPreviewProvider final : public IAssetPreviewProvider {
public:
    [[nodiscard]] std::string_view ProviderId() const noexcept override { return "builtin.media_3d_audio"; }

    [[nodiscard]] bool CanHandleExtension(std::string_view ext) const noexcept override {
        return ext == ".wav" || ext == ".ogg" || ext == ".gltf" || ext == ".glb";
    }

    [[nodiscard]] bool InspectAndRenderPreview(
        const std::filesystem::path& absPath,
        std::string_view relativePath,
        AssetPreviewOutput& outPreview,
        std::string* outError) override {
        std::ifstream in(absPath, std::ios::binary | std::ios::ate);
        if (!in.is_open()) {
            if (outError) *outError = "Cannot open media asset: " + absPath.string();
            return false;
        }
        const auto fileSize = static_cast<std::size_t>(in.tellg());
        in.seekg(0, std::ios::beg);
        std::vector<std::uint8_t> head(std::min<std::size_t>(fileSize, 4096u), 0u);
        if (!head.empty()) {
            in.read(reinterpret_cast<char*>(head.data()), static_cast<std::streamsize>(head.size()));
        }
        const std::string ext = LowerAscii(absPath.extension().string());
        const bool isAudio = (ext == ".wav" || ext == ".ogg");

        outPreview.summaryTitle = std::string(relativePath);
        outPreview.formatLabel = isAudio ? "Audio" : "glTF 2.0";
        outPreview.pixelWidth = 128u;
        outPreview.pixelHeight = 128u;
        outPreview.metadataRows = {
            {"Path", std::string(relativePath)},
            {"Format", outPreview.formatLabel},
            {"Bytes", std::to_string(fileSize)},
        };
        if (ext == ".wav" && head.size() >= 28u &&
            head[0] == 'R' && head[1] == 'I' && head[2] == 'F' && head[3] == 'F') {
            const std::uint16_t ch = static_cast<std::uint16_t>(head[22] | (head[23] << 8));
            const std::uint32_t sr = static_cast<std::uint32_t>(
                head[24] | (head[25] << 8) | (head[26] << 16) | (head[27] << 24));
            outPreview.metadataRows.push_back({"Channels", std::to_string(ch)});
            outPreview.metadataRows.push_back({"SampleRate", std::to_string(sr)});
        }

        outPreview.previewRgba.assign(128u * 128u * 4u, 0u);
        for (std::uint32_t y = 0; y < 128u; ++y) {
            for (std::uint32_t x = 0; x < 128u; ++x) {
                const std::size_t off = (static_cast<std::size_t>(y) * 128u + x) * 4u;
                bool accent = false;
                if (isAudio) {
                    const float amp = 28.0f * std::fabs(std::sin(static_cast<float>(x) * 0.18f));
                    accent = std::fabs(static_cast<float>(y) - 64.0f) <= amp;
                } else {
                    const float dx = static_cast<float>(x) - 64.0f;
                    const float dy = static_cast<float>(y) - 64.0f;
                    accent = (dx * dx + dy * dy <= 42.0f * 42.0f);
                }
                outPreview.previewRgba[off + 0u] = accent ? (isAudio ? 56u : 129u) : 18u;
                outPreview.previewRgba[off + 1u] = accent ? (isAudio ? 189u : 140u) : 24u;
                outPreview.previewRgba[off + 2u] = accent ? 248u : 36u;
                outPreview.previewRgba[off + 3u] = 255u;
            }
        }
        return true;
    }
};

} // namespace

bool StudioImageLoader::LoadRgbaFromFile(
    const std::filesystem::path& filePath,
    StudioImageData& outImage,
    std::string* outError) {
    outImage = StudioImageData{};
    aero::DecodedImage decoded{};
    if (!aero::DecodeImageFromFile(filePath.string(), decoded, outError) || !decoded.Valid()) {
        return false;
    }
    outImage.width = decoded.width;
    outImage.height = decoded.height;
    outImage.rgba = std::move(decoded.rgbaPixels);
    return true;
}

AssetPreviewRegistry::AssetPreviewRegistry() {
    RegisterBuiltInProviders();
}

void AssetPreviewRegistry::RegisterBuiltInProviders() {
    providers_.clear();
    RegisterProvider(std::make_unique<ImageAssetPreviewProvider>());
    RegisterProvider(std::make_unique<TextDocumentPreviewProvider>());
    RegisterProvider(std::make_unique<BinaryMediaPreviewProvider>());
}

void AssetPreviewRegistry::RegisterProvider(std::unique_ptr<IAssetPreviewProvider> provider) {
    if (!provider) return;
    providers_.insert(providers_.begin(), std::move(provider));
}

IAssetPreviewProvider* AssetPreviewRegistry::FindProviderForExtension(std::string_view ext) const noexcept {
    const std::string low = LowerAscii(ext);
    for (const auto& p : providers_) {
        if (p && p->CanHandleExtension(low)) {
            return p.get();
        }
    }
    return nullptr;
}

bool AssetPreviewRegistry::InspectAsset(
    const std::filesystem::path& absPath,
    std::string_view relativePath,
    AssetPreviewOutput& outPreview,
    std::string* outError) const {
    const std::string ext = LowerAscii(absPath.extension().string());
    if (auto* provider = FindProviderForExtension(ext)) {
        return provider->InspectAndRenderPreview(absPath, relativePath, outPreview, outError);
    }
    if (outError) *outError = "No preview provider registered for extension: " + ext;
    return false;
}

} // namespace aero_studio::bridge
