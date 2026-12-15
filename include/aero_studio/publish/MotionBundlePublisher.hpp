#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace aero_studio::publish {

struct MotionBundleFont {
    std::string family;
    std::filesystem::path projectPath;
    std::filesystem::path licensePath; // Optional redistribution notice, relative to projectRoot.
};

struct MotionBundleRequest {
    std::filesystem::path projectRoot;
    std::filesystem::path destination;
    std::vector<std::uint8_t> amobBytes;
    std::vector<MotionBundleFont> fonts;
};

struct MotionBundleResult {
    bool ok = false;
    std::string error;
    std::vector<std::string> warnings;
    std::size_t assetCount = 0;
};

// The destination must not already exist. Preserves the exact AMOB buffer
// and copies declared, contained project dependencies at their original URI.
[[nodiscard]] MotionBundleResult PublishMotionBundle(const MotionBundleRequest& request);

} // namespace aero_studio::publish
