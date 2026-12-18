#pragma once

#include "aero_studio/project/ProjectManager.hpp"

#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace aero_studio {

inline std::filesystem::path RecentProjectDirectoryTail(const std::filesystem::path& path, std::size_t count) {
    std::filesystem::path result;
    auto cursor = path;
    for (std::size_t i = 0; i < count && !cursor.empty(); ++i) {
        const auto parent = cursor.parent_path();
        if (cursor == parent) return path;
        if (!cursor.filename().empty()) result = result.empty() ? cursor.filename() : cursor.filename() / result;
        cursor = parent;
    }
    return result;
}

inline std::string RecentProjectDisplayHint(
    const RecentProjectEntry& entry,
    const std::vector<RecentProjectEntry>& recents,
    const std::filesystem::path& manifest) {
    auto shortDir = RecentProjectDirectoryTail(entry.projectDir, 2u);
    for (std::size_t depth = 2u; depth <= 24u; ++depth) {
        shortDir = RecentProjectDirectoryTail(entry.projectDir, depth);
        const bool collision = std::any_of(recents.begin(), recents.end(), [&](const auto& other) {
            return entry.name == other.name && entry.projectDir != other.projectDir &&
                shortDir == RecentProjectDirectoryTail(other.projectDir, depth);
        });
        if (!collision) break;
    }
    const auto pathText = shortDir.generic_u8string();
    std::string hint(pathText.begin(), pathText.end());
    ProjectSettings settings;
    if (!manifest.empty() && settings.LoadFromFile(manifest)) {
        hint = "[" + settings.defaultRenderMode + "] " + hint;
    }
    return hint;
}

} // namespace aero_studio
