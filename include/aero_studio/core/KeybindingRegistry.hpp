#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio {

enum class KeybindingPreset : std::uint8_t {
    UnityUe = 0,
    Godot = 1,
    Blender = 2,
};

struct KeyChord {
    std::uint16_t keyCode = 0;  // Matches aero::KeyCode (1=Tab..62=F12)
    std::uint8_t modifiers = 0; // Bitmask: 1=Shift, 2=Ctrl, 4=Alt

    static constexpr std::uint8_t kModShift = 1u;
    static constexpr std::uint8_t kModCtrl = 2u;
    static constexpr std::uint8_t kModAlt = 4u;

    [[nodiscard]] bool IsValid() const noexcept { return keyCode != 0u; }
    [[nodiscard]] std::string ToString() const;
    [[nodiscard]] static bool Parse(std::string_view text, KeyChord& outChord);

    bool operator==(const KeyChord& rhs) const noexcept {
        return keyCode == rhs.keyCode && modifiers == rhs.modifiers;
    }
    bool operator!=(const KeyChord& rhs) const noexcept {
        return !(*this == rhs);
    }
};

struct KeybindingEntry {
    std::string actionId;
    std::string displayName;
    std::string context = "global"; // "global", "viewport", "viewport_fly", "outliner", "graph", "sequencer"
    KeyChord chord{};
};

struct KeybindingConflict {
    std::string actionA;
    std::string actionB;
    std::string context;
    KeyChord chord{};
};

class KeybindingRegistry {
public:
    KeybindingRegistry();

    void LoadPreset(KeybindingPreset preset);
    [[nodiscard]] KeybindingPreset ActivePreset() const noexcept { return activePreset_; }

    bool SetBinding(
        std::string_view actionId,
        KeyChord chord,
        std::string_view context = "global",
        std::string displayName = {});
    bool ClearBinding(std::string_view actionId);
    [[nodiscard]] std::optional<KeyChord> GetBinding(std::string_view actionId) const;

    [[nodiscard]] std::string MatchAction(
        std::uint16_t aeroKeyCode,
        std::uint8_t modifiers,
        std::string_view context = "global") const;
    [[nodiscard]] std::vector<std::string> FindActionsForChord(
        KeyChord chord,
        std::string_view context = {}) const;
    [[nodiscard]] std::vector<KeybindingConflict> DetectConflicts() const;
    [[nodiscard]] const std::map<std::string, KeybindingEntry>& Entries() const noexcept { return entries_; }

    [[nodiscard]] std::string SerializeToJson() const;
    [[nodiscard]] bool ParseFromJson(std::string_view jsonText, std::string* outError = nullptr);
    [[nodiscard]] bool SaveToJsonFile(const std::filesystem::path& path, std::string* outError = nullptr) const;
    [[nodiscard]] bool LoadFromJsonFile(const std::filesystem::path& path, std::string* outError = nullptr);

private:
    KeybindingPreset activePreset_ = KeybindingPreset::UnityUe;
    std::map<std::string, KeybindingEntry> entries_;
};

} // namespace aero_studio
