#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace aero_studio::xaml_timeline_draft {
inline std::string Token(std::string_view document, std::string_view source,
                         std::int32_t scope, std::int32_t board, std::int32_t state) {
    // Source is part of the token so no stored DOM id can address a later parse.
    return std::to_string(std::hash<std::string_view>{}(document)) + ":" +
           std::to_string(std::hash<std::string_view>{}(source)) + ":" +
           std::to_string(scope) + ":" + std::to_string(board) + ":" + std::to_string(state);
}
} // namespace aero_studio::xaml_timeline_draft
