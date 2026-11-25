#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace aero_engine {

struct TextureImageData {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgba; // width * height * 4, top-left origin, RGBA8

    [[nodiscard]] bool Valid() const noexcept {
        return width > 0u && height > 0u &&
               rgba.size() == static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u;
    }
};

class TextureLoader {
public:
    // Loads PNG (8-bit Gray/RGB/Palette/GrayAlpha/RGBA, stored/fixed/dynamic DEFLATE),
    // BMP (24/32-bit), TGA (24/32-bit uncompressed/RLE & 8-bit gray), and PPM/PGM (P3/P5/P6).
    [[nodiscard]] static bool LoadFromFile(
        const std::filesystem::path& path,
        TextureImageData& outImage,
        std::string* outError = nullptr);

    [[nodiscard]] static bool LoadFromMemory(
        const std::uint8_t* bytes,
        std::size_t size,
        TextureImageData& outImage,
        std::string* outError = nullptr);

    [[nodiscard]] static bool LoadFromDataUri(
        std::string_view dataUri,
        TextureImageData& outImage,
        std::string* outError = nullptr);

    [[nodiscard]] static std::vector<std::uint8_t> DecodeBase64(std::string_view encoded);

    // Deterministic procedural textures & fallback generators
    [[nodiscard]] static TextureImageData MakeSolidColor(
        std::uint32_t width,
        std::uint32_t height,
        std::uint8_t r,
        std::uint8_t g,
        std::uint8_t b,
        std::uint8_t a = 255u);

    [[nodiscard]] static TextureImageData MakeCheckerboard(
        std::uint32_t width = 64u,
        std::uint32_t height = 64u,
        std::uint32_t cellSize = 8u);

    // Deterministic zero-dep RGBA8 PNG encoder (uncompressed zlib blocks + CRC32 + Adler32)
    [[nodiscard]] static bool EncodePng(
        const TextureImageData& image,
        std::vector<std::uint8_t>& outBytes);
};

} // namespace aero_engine
