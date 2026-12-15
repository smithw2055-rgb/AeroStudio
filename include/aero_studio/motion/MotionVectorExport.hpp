#pragma once

#include "aero/motion/MotionDocumentView.hpp"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace aero { class FontAtlas; }

namespace aero::motion {

struct MotionVectorBitmap {
    std::uint32_t width = 0, height = 0;
    std::string dataUri;
};

struct MotionVectorExportOptions {
    // Read only authorized project assets. The exporter never opens the URI itself.
    std::function<MotionVectorBitmap(std::string_view)> loadBitmap;
    aero::FontAtlas* fontAtlas = nullptr; // Native preview registry; borrowed for this export.
};

struct MotionVectorExportResult {
    bool ok = false;
    std::string text;
    std::vector<std::string> warnings;
    std::string error;
};

// Exports one artboard and one clip. clipLocalIndex is relative to that
// artboard; the invalid-index sentinel means default, then first, or static.
[[nodiscard]] MotionVectorExportResult ExportMotionSvg(
    const MotionDocumentView& doc, std::uint32_t artboardIndex,
    std::uint32_t clipLocalIndex = kMotionInvalidIndex,
    const MotionVectorExportOptions& options = {});
[[nodiscard]] MotionVectorExportResult ExportMotionLottie(
    const MotionDocumentView& doc, std::uint32_t artboardIndex,
    std::uint32_t clipLocalIndex = kMotionInvalidIndex,
    const MotionVectorExportOptions& options = {});

} // namespace aero::motion
