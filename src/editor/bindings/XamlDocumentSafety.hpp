#pragma once

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

namespace aero_studio::detail {

inline std::string_view XamlAssetHeader(std::string_view text) {
    const auto line = text.substr(0, text.find_first_of("\r\n"));
    constexpr std::string_view prefix = "<!-- @aero-asset guid=";
    return line.substr(0, prefix.size()) == prefix ? line : std::string_view{};
}

// An unreadable or deleted file is not an empty document.
inline bool ReadXamlSnapshot(const std::filesystem::path& file, std::string& text) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    std::ostringstream bytes;
    bytes << in.rdbuf();
    if (in.bad() || bytes.bad()) return false;
    text = bytes.str();
    return true;
}

// The code editor can return LF for CRLF text loaded from disk. Ignore
// that representation change only; whitespace and added/removed lines
// still affect dirty state. Do not normalize or rewrite the saved file.
inline bool SourceTextMatchesSaved(std::string_view current, std::string_view saved) {
    if (current == saved) return true;
    const auto nextCharacter = [](std::string_view& text) {
        if (text.size() >= 2u && text[0] == '\r' && text[1] == '\n') {
            text.remove_prefix(1);
        }
        const char ch = text.front();
        text.remove_prefix(1);
        return ch;
    };
    while (!current.empty() && !saved.empty()) {
        if (nextCharacter(current) != nextCharacter(saved)) return false;
    }
    return current.empty() && saved.empty();
}

} // namespace aero_studio::detail
