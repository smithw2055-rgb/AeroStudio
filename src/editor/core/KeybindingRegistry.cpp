#include "aero_studio/core/KeybindingRegistry.hpp"

#include "realscript/tooling/Json.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <fstream>
#include <sstream>
#include <unordered_map>

namespace aero_studio {

namespace {

[[nodiscard]] std::string ToUpperAscii(std::string_view sv) {
    std::string out(sv);
    for (char& ch : out) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    return out;
}

[[nodiscard]] std::string TrimAscii(std::string_view sv) {
    std::size_t s = 0;
    while (s < sv.size() && std::isspace(static_cast<unsigned char>(sv[s]))) ++s;
    std::size_t e = sv.size();
    while (e > s && std::isspace(static_cast<unsigned char>(sv[e - 1u]))) --e;
    return std::string(sv.substr(s, e - s));
}

// Mirrors AeroGUI2 Core.rs KeyCode (0..62)
[[nodiscard]] const char* KeyCodeToName(std::uint16_t code) noexcept {
    switch (code) {
    case 1: return "Tab";
    case 2: return "Enter";
    case 3: return "Space";
    case 4: return "Escape";
    case 5: return "Backspace";
    case 6: return "Delete";
    case 7: return "Left";
    case 8: return "Right";
    case 9: return "Up";
    case 10: return "Down";
    case 11: return "Home";
    case 12: return "End";
    case 13: return "PageUp";
    case 14: return "PageDown";
    case 15: return "A"; case 16: return "B"; case 17: return "C"; case 18: return "D";
    case 19: return "E"; case 20: return "F"; case 21: return "G"; case 22: return "H";
    case 23: return "I"; case 24: return "J"; case 25: return "K"; case 26: return "L";
    case 27: return "M"; case 28: return "N"; case 29: return "O"; case 30: return "P";
    case 31: return "Q"; case 32: return "R"; case 33: return "S"; case 34: return "T";
    case 35: return "U"; case 36: return "V"; case 37: return "W"; case 38: return "X";
    case 39: return "Y"; case 40: return "Z";
    case 41: return "0"; case 42: return "1"; case 43: return "2"; case 44: return "3";
    case 45: return "4"; case 46: return "5"; case 47: return "6"; case 48: return "7";
    case 49: return "8"; case 50: return "9";
    case 51: return "F1"; case 52: return "F2"; case 53: return "F3"; case 54: return "F4";
    case 55: return "F5"; case 56: return "F6"; case 57: return "F7"; case 58: return "F8";
    case 59: return "F9"; case 60: return "F10"; case 61: return "F11"; case 62: return "F12";
    default: return nullptr;
    }
}

[[nodiscard]] std::uint16_t ParseKeyCodeName(std::string_view name) {
    const std::string up = ToUpperAscii(name);
    if (up == "TAB") return 1;
    if (up == "ENTER" || up == "RETURN") return 2;
    if (up == "SPACE") return 3;
    if (up == "ESC" || up == "ESCAPE") return 4;
    if (up == "BACKSPACE" || up == "BACK") return 5;
    if (up == "DEL" || up == "DELETE") return 6;
    if (up == "LEFT") return 7;
    if (up == "RIGHT") return 8;
    if (up == "UP") return 9;
    if (up == "DOWN") return 10;
    if (up == "HOME") return 11;
    if (up == "END") return 12;
    if (up == "PAGEUP" || up == "PGUP") return 13;
    if (up == "PAGEDOWN" || up == "PGDN") return 14;
    if (up.size() == 1 && up[0] >= 'A' && up[0] <= 'Z') {
        return static_cast<std::uint16_t>(15 + (up[0] - 'A'));
    }
    if (up.size() == 1 && up[0] >= '0' && up[0] <= '9') {
        return static_cast<std::uint16_t>(41 + (up[0] - '0'));
    }
    if (up.size() == 2 && up[0] == 'D' && up[1] >= '0' && up[1] <= '9') {
        return static_cast<std::uint16_t>(41 + (up[1] - '0'));
    }
    if (up.size() >= 2 && up[0] == 'F') {
        const char* begin = up.data() + 1;
        const char* end = up.data() + up.size();
        int num = 0;
        const auto [ptr, ec] = std::from_chars(begin, end, num);
        if (ec == std::errc{} && ptr == end && num >= 1 && num <= 12) {
            return static_cast<std::uint16_t>(50 + num);
        }
    }
    return 0;
}

[[nodiscard]] const char* PresetToString(KeybindingPreset p) noexcept {
    switch (p) {
    case KeybindingPreset::UnityUe: return "UnityUe";
    case KeybindingPreset::Godot: return "Godot";
    case KeybindingPreset::Blender: return "Blender";
    }
    return "UnityUe";
}

[[nodiscard]] KeybindingPreset ParsePresetString(std::string_view s) noexcept {
    const std::string up = ToUpperAscii(s);
    if (up == "GODOT") return KeybindingPreset::Godot;
    if (up == "BLENDER") return KeybindingPreset::Blender;
    return KeybindingPreset::UnityUe;
}

} // namespace

std::string KeyChord::ToString() const {
    if (!IsValid()) return {};
    const char* keyName = KeyCodeToName(keyCode);
    if (!keyName) return {};
    std::string out;
    if (modifiers & kModCtrl) out += "Ctrl+";
    if (modifiers & kModAlt) out += "Alt+";
    if (modifiers & kModShift) out += "Shift+";
    out += keyName;
    return out;
}

bool KeyChord::Parse(std::string_view text, KeyChord& outChord) {
    outChord = KeyChord{};
    const std::string trimmed = TrimAscii(text);
    if (trimmed.empty()) return false;

    std::uint8_t mods = 0u;
    std::uint16_t code = 0u;
    std::size_t pos = 0;
    while (pos < trimmed.size()) {
        const std::size_t plus = trimmed.find('+', pos);
        const std::string tok = TrimAscii(
            plus == std::string::npos ? std::string_view(trimmed).substr(pos)
                                      : std::string_view(trimmed).substr(pos, plus - pos));
        if (tok.empty()) return false;
        const std::string up = ToUpperAscii(tok);
        if (up == "CTRL" || up == "CONTROL") {
            mods |= kModCtrl;
        } else if (up == "SHIFT") {
            mods |= kModShift;
        } else if (up == "ALT") {
            mods |= kModAlt;
        } else {
            const std::uint16_t parsedCode = ParseKeyCodeName(tok);
            if (parsedCode == 0u || code != 0u) return false;
            code = parsedCode;
        }
        if (plus == std::string::npos) break;
        pos = plus + 1u;
    }
    if (code == 0u) return false;
    outChord.keyCode = code;
    outChord.modifiers = mods;
    return true;
}

KeybindingRegistry::KeybindingRegistry() {
    LoadPreset(KeybindingPreset::UnityUe);
}

void KeybindingRegistry::LoadPreset(KeybindingPreset preset) {
    activePreset_ = preset;
    entries_.clear();

    auto bind = [&](std::string actionId, std::string displayName, std::string context, std::uint16_t keyCode, std::uint8_t mods = 0u) {
        const std::string key = actionId;
        entries_[key] = KeybindingEntry{
            std::move(actionId),
            std::move(displayName),
            std::move(context),
            KeyChord{keyCode, mods}};
    };

    // Global editor bindings shared across presets
    bind("edit.undo", "Undo", "global", 40, KeyChord::kModCtrl);                             // Ctrl+Z
    bind("edit.redo", "Redo", "global", 39, KeyChord::kModCtrl);                             // Ctrl+Y
    bind("file.save", "Save", "global", 33, KeyChord::kModCtrl);                             // Ctrl+S
    bind("file.save_all", "Save All", "global", 33, KeyChord::kModCtrl | KeyChord::kModShift); // Ctrl+Shift+S
    bind("doc.close_tab", "Close Active Tab", "global", 37, KeyChord::kModCtrl);             // Ctrl+W
    bind("doc.next_tab", "Next Document Tab", "global", 1, KeyChord::kModCtrl);              // Ctrl+Tab
    bind("doc.prev_tab", "Previous Document Tab", "global", 1, KeyChord::kModCtrl | KeyChord::kModShift); // Ctrl+Shift+Tab
    bind("edit.preferences", "Editor Preferences", "global", 33, KeyChord::kModCtrl | KeyChord::kModAlt); // Ctrl+Alt+S
    bind("pane.maximize", "Maximize Active Pane", "global", 3, KeyChord::kModShift);         // Shift+Space
    bind("outliner.rename", "Rename Selected Entity", "outliner", 52, 0);                    // F2
    bind("pie.toggle_play", "Play / Stop", "global", 55, 0);                                 // F5
    bind("pie.eject_camera", "Eject / Possess Camera", "global", 58, 0);                     // F8

    // Camera bookmarks 1..9 (42..50 are D1..D9)
    for (int i = 1; i <= 9; ++i) {
        const std::uint16_t numKey = static_cast<std::uint16_t>(41 + i);
        bind("viewport.bookmark_set_" + std::to_string(i),
             "Save Camera Bookmark " + std::to_string(i),
             "viewport",
             numKey,
             KeyChord::kModCtrl);
        bind("viewport.bookmark_goto_" + std::to_string(i),
             "Jump to Camera Bookmark " + std::to_string(i),
             "viewport",
             numKey,
             0);
    }

    // Hold-RMB Fly camera WASD/QE
    bind("viewport.fly_forward", "Fly Forward", "viewport_fly", 37, 0); // W
    bind("viewport.fly_backward", "Fly Backward", "viewport_fly", 33, 0); // S
    bind("viewport.fly_left", "Fly Left", "viewport_fly", 15, 0); // A
    bind("viewport.fly_right", "Fly Right", "viewport_fly", 18, 0); // D
    bind("viewport.fly_up", "Fly Up", "viewport_fly", 19, 0); // E
    bind("viewport.fly_down", "Fly Down", "viewport_fly", 31, 0); // Q

    // Viewport toggle actions shared across presets (conflict-free)
    bind("viewport.toggle_2d_3d", "Toggle 2D / 3D Viewport", "viewport", 41, 0);               // 0
    bind("viewport.toggle_grid", "Toggle World Grid", "viewport", 21, KeyChord::kModCtrl);      // Ctrl+G
    bind("viewport.toggle_pivot_mode", "Toggle Pivot / Center", "viewport", 40, 0);             // Z
    bind("viewport.toggle_surface_snap", "Toggle Surface Snap", "viewport", 36, 0);             // V

    // Preset-specific viewport & edit bindings
    if (preset == KeybindingPreset::UnityUe) {
        bind("viewport.gizmo_select", "Select Tool", "viewport", 31, 0);       // Q
        bind("viewport.gizmo_translate", "Translate Tool", "viewport", 37, 0); // W
        bind("viewport.gizmo_rotate", "Rotate Tool", "viewport", 19, 0);       // E
        bind("viewport.gizmo_scale", "Scale Tool", "viewport", 32, 0);         // R
        bind("viewport.gizmo_rect2d", "2D Rect Tool", "viewport", 34, 0);      // T
        bind("viewport.focus", "Focus Selected", "viewport", 20, 0);           // F
        bind("viewport.toggle_space", "Toggle Local/World", "viewport", 38, 0);// X
        bind("viewport.toggle_snap", "Toggle Snap", "viewport", 21, 0);        // G
        bind("edit.duplicate", "Duplicate Entity", "global", 18, KeyChord::kModCtrl); // Ctrl+D
        bind("edit.delete", "Delete Selected", "global", 6, 0);                // Delete
    } else if (preset == KeybindingPreset::Godot) {
        bind("viewport.gizmo_select", "Select Tool", "viewport", 31, 0);       // Q
        bind("viewport.gizmo_translate", "Translate Tool", "viewport", 37, 0); // W
        bind("viewport.gizmo_rotate", "Rotate Tool", "viewport", 19, 0);       // E
        bind("viewport.gizmo_scale", "Scale Tool", "viewport", 32, 0);         // R
        bind("viewport.gizmo_rect2d", "2D Rect Tool", "viewport", 34, 0);      // T
        bind("viewport.focus", "Focus Selected", "viewport", 20, 0);           // F
        bind("viewport.toggle_space", "Toggle Local/World", "viewport", 38, KeyChord::kModAlt); // Alt+X
        bind("viewport.toggle_snap", "Toggle Snap", "viewport", 21, 0);        // G
        bind("edit.duplicate", "Duplicate Entity", "global", 18, KeyChord::kModCtrl); // Ctrl+D
        bind("edit.delete", "Delete Selected", "global", 6, 0);                // Delete
    } else {
        // Blender
        bind("viewport.gizmo_translate", "Move / Grab", "viewport", 21, 0);    // G
        bind("viewport.gizmo_rotate", "Rotate", "viewport", 32, 0);            // R
        bind("viewport.gizmo_scale", "Scale", "viewport", 33, 0);              // S
        bind("viewport.gizmo_rect2d", "2D Rect Tool", "viewport", 34, 0);      // T
        bind("viewport.focus", "Focus Selected", "viewport", 20, 0);           // F
        bind("viewport.toggle_space", "Toggle Local/World", "viewport", 38, KeyChord::kModAlt); // Alt+X
        bind("viewport.toggle_snap", "Toggle Snap", "viewport", 21, KeyChord::kModAlt);         // Alt+G
        bind("edit.duplicate", "Duplicate Entity", "global", 18, KeyChord::kModShift); // Shift+D
        bind("edit.delete", "Delete Selected", "global", 38, 0);               // X
    }
}

bool KeybindingRegistry::SetBinding(
    std::string_view actionId,
    KeyChord chord,
    std::string_view context,
    std::string displayName) {
    if (actionId.empty() || !chord.IsValid()) return false;
    const std::string key(actionId);
    auto it = entries_.find(key);
    if (it != entries_.end()) {
        it->second.chord = chord;
        if (!context.empty()) it->second.context = std::string(context);
        if (!displayName.empty()) it->second.displayName = std::move(displayName);
    } else {
        KeybindingEntry entry{};
        entry.actionId = key;
        entry.displayName = displayName.empty() ? key : std::move(displayName);
        entry.context = context.empty() ? std::string("global") : std::string(context);
        entry.chord = chord;
        entries_.emplace(key, std::move(entry));
    }
    return true;
}

bool KeybindingRegistry::ClearBinding(std::string_view actionId) {
    return entries_.erase(std::string(actionId)) > 0u;
}

std::optional<KeyChord> KeybindingRegistry::GetBinding(std::string_view actionId) const {
    const auto it = entries_.find(std::string(actionId));
    if (it == entries_.end() || !it->second.chord.IsValid()) {
        return std::nullopt;
    }
    return it->second.chord;
}

std::string KeybindingRegistry::MatchAction(
    std::uint16_t aeroKeyCode,
    std::uint8_t modifiers,
    std::string_view context) const {
    if (aeroKeyCode == 0u) return {};
    const KeyChord query{aeroKeyCode, modifiers};

    if (!context.empty() && context != "global") {
        for (const auto& [id, entry] : entries_) {
            if (entry.context == context && entry.chord == query) {
                return id;
            }
        }
    }
    for (const auto& [id, entry] : entries_) {
        if (entry.context == "global" && entry.chord == query) {
            return id;
        }
    }
    return {};
}

std::vector<std::string> KeybindingRegistry::FindActionsForChord(
    KeyChord chord,
    std::string_view context) const {
    std::vector<std::string> out;
    if (!chord.IsValid()) return out;
    for (const auto& [id, entry] : entries_) {
        if (!context.empty() && entry.context != context) continue;
        if (entry.chord == chord) {
            out.push_back(id);
        }
    }
    return out;
}

std::vector<KeybindingConflict> KeybindingRegistry::DetectConflicts() const {
    std::vector<KeybindingConflict> conflicts;
    std::vector<const KeybindingEntry*> ordered;
    ordered.reserve(entries_.size());
    for (const auto& [_, e] : entries_) {
        if (e.chord.IsValid()) ordered.push_back(&e);
    }

    for (std::size_t i = 0; i < ordered.size(); ++i) {
        for (std::size_t j = i + 1u; j < ordered.size(); ++j) {
            const KeybindingEntry* a = ordered[i];
            const KeybindingEntry* b = ordered[j];
            if (a->chord != b->chord) continue;
            if (a->context == b->context || a->context == "global" || b->context == "global") {
                conflicts.push_back(KeybindingConflict{
                    a->actionId,
                    b->actionId,
                    a->context == b->context ? a->context : std::string("global"),
                    a->chord});
            }
        }
    }
    return conflicts;
}

std::string KeybindingRegistry::SerializeToJson() const {
    using realscript::tooling::Json;
    Json::Array arr;
    arr.reserve(entries_.size());
    for (const auto& [id, entry] : entries_) {
        Json::Object item{
            {"actionId", Json(entry.actionId)},
            {"displayName", Json(entry.displayName)},
            {"context", Json(entry.context)},
            {"chord", Json(entry.chord.ToString())},
            {"keyCode", Json(static_cast<int>(entry.chord.keyCode))},
            {"modifiers", Json(static_cast<int>(entry.chord.modifiers))},
        };
        arr.emplace_back(std::move(item));
    }
    Json::Object root{
        {"format", Json("aero-keybindings-v1")},
        {"preset", Json(PresetToString(activePreset_))},
        {"bindings", Json(std::move(arr))},
    };
    return Json(std::move(root)).dump();
}

bool KeybindingRegistry::ParseFromJson(std::string_view jsonText, std::string* outError) {
    std::string parseErr;
    const auto parsed = realscript::tooling::Json::parse(std::string(jsonText), parseErr);
    if (!parsed.has_value() || !parsed->isObject()) {
        if (outError) *outError = "Invalid keybindings JSON: " + parseErr;
        return false;
    }

    const auto& obj = *parsed;
    if (const auto* p = obj.find("preset"); p && p->isString()) {
        LoadPreset(ParsePresetString(p->stringValue()));
    } else {
        LoadPreset(KeybindingPreset::UnityUe);
    }

    if (const auto* bindings = obj.find("bindings"); bindings && bindings->isArray()) {
        for (const auto& item : bindings->arrayValue()) {
            if (!item.isObject()) continue;
            const auto* idVal = item.find("actionId");
            if (!idVal || !idVal->isString() || idVal->stringValue().empty()) continue;

            KeyChord chord{};
            bool hasChord = false;
            if (const auto* kcVal = item.find("keyCode"); kcVal && kcVal->isNumber()) {
                chord.keyCode = static_cast<std::uint16_t>(std::max<std::int64_t>(0, kcVal->integerValue(0)));
                if (const auto* modVal = item.find("modifiers"); modVal && modVal->isNumber()) {
                    chord.modifiers = static_cast<std::uint8_t>(std::clamp<std::int64_t>(modVal->integerValue(0), 0, 7));
                }
                hasChord = chord.IsValid();
            }
            if (!hasChord) {
                if (const auto* chordStr = item.find("chord"); chordStr && chordStr->isString()) {
                    hasChord = KeyChord::Parse(chordStr->stringValue(), chord);
                }
            }
            if (!hasChord) continue;

            std::string ctx = "global";
            if (const auto* cVal = item.find("context"); cVal && cVal->isString() && !cVal->stringValue().empty()) {
                ctx = cVal->stringValue();
            }
            std::string disp;
            if (const auto* dVal = item.find("displayName"); dVal && dVal->isString()) {
                disp = dVal->stringValue();
            }
            SetBinding(idVal->stringValue(), chord, ctx, std::move(disp));
        }
    }
    return true;
}

bool KeybindingRegistry::SaveToJsonFile(const std::filesystem::path& path, std::string* outError) const {
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) {
        if (outError) *outError = "Failed to open keybindings file for write: " + path.string();
        return false;
    }
    const std::string data = SerializeToJson();
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    if (!out.good()) {
        if (outError) *outError = "Failed to write keybindings file: " + path.string();
        return false;
    }
    return true;
}

bool KeybindingRegistry::LoadFromJsonFile(const std::filesystem::path& path, std::string* outError) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        if (outError) *outError = "Failed to open keybindings file: " + path.string();
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return ParseFromJson(ss.str(), outError);
}

} // namespace aero_studio
