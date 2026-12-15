#include "aero_studio/assets/AssetDatabase.hpp"
#include "realscript/tooling/Json.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <sstream>
#include <variant>

#ifdef _WIN32
#include <windows.h>
#endif

namespace aero_studio {

namespace {

// A local publish can use any output folder name. Its cooked files retain the
// source GUIDs; indexing them on the next open replaces the authored records.
bool IsPublisherOutput(const std::filesystem::path& dir) {
    std::error_code ec;
    const auto file = [&](const std::filesystem::path& p) { return std::filesystem::is_regular_file(p, ec); };
    if (file(dir / ".aerostudio-cooked")) return true;
    if (file(dir / "main_ship.cpp") && file(dir / "CMakeLists.ship.txt")) return true;
    // Legacy relocated cooked payload, before the marker was introduced.
    return dir.filename() == "cooked_assets" && file(dir / "game.aeropak") && file(dir / "cook_manifest.txt");
}


constexpr std::uint32_t kThumbMagic = 0x4D485441u; // "ATHM"
constexpr std::uint32_t kThumbDim = 64u;
constexpr std::size_t kThumbHeaderBytes = 16u;

[[nodiscard]] bool TryReadTextFile(const std::filesystem::path& p, std::string& out) {
    out.clear();
    std::ifstream in(p, std::ios::binary);
    if (!in.is_open()) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    if (in.bad()) return false;
    out = ss.str();
    return true;
}

[[nodiscard]] std::string ReadTextFile(const std::filesystem::path& p) {
    std::string out;
    (void)TryReadTextFile(p, out);
    return out;
}

bool WriteTextFile(const std::filesystem::path& p, std::string_view content) {
    std::error_code ec;
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path(), ec);
    }
    std::ofstream out(p, std::ios::binary);
    if (!out.is_open()) return false;
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    return out.good();
}

// Project roots live outside the regular asset index. Only rewrite path fields,
// preserving extension metadata instead of reserializing through ProjectSettings.
template<class Visitor>
bool VisitBuildPaths(const std::string& source, Visitor visit, std::string* output = nullptr) {
    using realscript::tooling::Json;
    const bool bom = source.compare(0, 3, "\xef\xbb\xbf") == 0;
    std::string error;
    auto manifest = Json::parse(bom ? source.substr(3) : source, error);
    if (!manifest || !manifest->isObject()) return false;
    auto& fields = manifest->objectValue();
    bool changed = false;
    auto handle = [&](Json& item) {
        if (!item.isString()) return false;
        auto path = item.stringValue();
        if (!path.empty() && visit(path)) {
            item = Json(std::move(path));
            changed = true;
        }
        return true;
    };
    for (const auto* name : {"startupScenePath", "startupXamlPath"}) {
        auto it = fields.find(name);
        if (it != fields.end() && !handle(it->second)) return false;
    }
    auto roots = fields.find("buildRoots");
    if (roots != fields.end()) {
        if (!roots->second.isArray()) return false;
        for (auto& item : roots->second.arrayValue()) if (!handle(item)) return false;
    }
    if (changed && output) *output = (bom ? "\xef\xbb\xbf" : "") + manifest->dump() + "\n";
    return true;
}

// Stage all writes alongside their originals before replacing any dependency.
// A failed swap rolls back previous swaps, leaving the undo stack untouched.
struct PathRewrite {
    std::filesystem::path file, staged, backup;
    std::string contents;
    bool replaced = false;
};
bool CommitRewrites(std::vector<PathRewrite>& writes) {
    namespace fs = std::filesystem;
    std::error_code ec;
    for (auto& w : writes) {
        const auto attrs = fs::symlink_status(w.file, ec);
        if (ec || !fs::is_regular_file(attrs) ||
            (attrs.permissions() & fs::perms::owner_write) == fs::perms::none) return false;
        w.staged = w.file; w.staged += ".aero-rewrite-tmp";
        w.backup = w.file; w.backup += ".aero-rewrite-bak";
        if (fs::exists(w.staged, ec) || ec || fs::exists(w.backup, ec) || ec) return false;
    }
    auto rollback = [&]() {
        for (auto it = writes.rbegin(); it != writes.rend(); ++it) {
            if (it->replaced) {
                fs::rename(it->file, it->staged, ec);
                if (!ec) fs::rename(it->backup, it->file, ec);
            }
            fs::remove(it->staged, ec);
        }
        return false;
    };
    for (const auto& w : writes) {
        std::ofstream out(w.staged, std::ios::binary);
        out.write(w.contents.data(), static_cast<std::streamsize>(w.contents.size()));
        out.close();
        if (!out) return rollback();
    }
    for (auto& w : writes) {
        fs::rename(w.file, w.backup, ec);
        if (ec) return rollback();
        fs::rename(w.staged, w.file, ec);
        if (ec) {
            fs::rename(w.backup, w.file, ec);
            return rollback();
        }
        w.replaced = true;
    }
    for (const auto& w : writes) fs::remove(w.backup, ec);
    return true;
}

[[nodiscard]] std::string ToLowerStr(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

[[nodiscard]] std::string ToUtf8GenericStr(const std::filesystem::path& p) {
    const auto u8 = p.generic_u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

[[nodiscard]] std::filesystem::path U8Path(std::string_view utf8) {
    return std::filesystem::u8path(utf8.begin(), utf8.end());
}

[[nodiscard]] std::string TrimPathToken(std::string_view sv) {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' || sv.front() == '\n')) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n')) {
        sv.remove_suffix(1);
    }
    if (sv.size() >= 2u &&
        ((sv.front() == '"' && sv.back() == '"') || (sv.front() == '\'' && sv.back() == '\''))) {
        sv = sv.substr(1u, sv.size() - 2u);
    }
    return std::string(sv);
}

[[nodiscard]] std::optional<realscript::text::AssetGuid> ResolveAssetRefByPath(
    std::string_view ownerRelPath,
    std::string_view rawRef,
    const std::unordered_map<std::string, realscript::text::AssetGuid>& pathToGuid) {
    const std::string cleaned = TrimPathToken(rawRef);
    if (cleaned.empty() || cleaned.rfind("viewport://", 0) == 0 ||
        cleaned.rfind("thumb://", 0) == 0 || cleaned.front() == '{') {
        return std::nullopt;
    }
    const std::string directNorm = realscript::text::AssetGuid::normalizeAssetPath(cleaned);
    if (const auto it = pathToGuid.find(directNorm); it != pathToGuid.end()) {
        return it->second;
    }
    const std::filesystem::path ownerDir = U8Path(ownerRelPath).parent_path();
    if (!ownerDir.empty()) {
        const std::filesystem::path joined = (ownerDir / U8Path(directNorm)).lexically_normal();
        const std::string relNorm = realscript::text::AssetGuid::normalizeAssetPath(ToUtf8GenericStr(joined));
        if (const auto it = pathToGuid.find(relNorm); it != pathToGuid.end()) {
            return it->second;
        }
    }
    return std::nullopt;
}

// Match the Anim2D text grammar, not arbitrary substrings: e.g. state.clip is a
// logical clip name and mount.mask is an integer, whereas audio.clip and slot.mask are paths.
bool IsAnimPathField(std::string_view cmd, std::string_view key) {
    if (cmd == "actor") return key == "script" || key == "controller";
    if (cmd == "skin") return key != "name"; // inline per-slot textures
    if (cmd == "slot" || cmd == "material" || cmd == "override" || cmd == "skin_slot")
        return key == "tex" || key == "base" || key == "normal" || key == "emissive" ||
               ((cmd == "slot" || cmd == "material") && key == "mask");
    if (cmd == "equip") return key == "asset" || key == "tex";
    if (cmd == "vframe" || cmd == "frame") return key == "tex";
    if (cmd == "audio") return key == "clip" || key == "path";
    return cmd == "event" && key == "spawn";
}

// Retain exact source spans so edits preserve comments, unrelated fields, and CRLF.
template<class Visitor>
void VisitAnimPathFields(std::string_view line, Visitor visit) {
    const auto ws = [](char c) { return c == ' ' || c == '\t' || c == '\r'; };
    std::size_t i = 0;
    while (i < line.size() && ws(line[i])) ++i;
    const auto cmdStart = i;
    while (i < line.size() && !ws(line[i]) && line[i] != '#') ++i;
    const auto cmd = line.substr(cmdStart, i - cmdStart);
    while (i < line.size()) {
        while (i < line.size() && ws(line[i])) ++i;
        if (i == line.size() || line[i] == '#') break;
        const auto keyStart = i;
        while (i < line.size() && line[i] != '=' && !ws(line[i]) && line[i] != '#') ++i;
        const auto key = line.substr(keyStart, i - keyStart);
        if (i == line.size() || line[i] != '=') continue;
        ++i;
        const auto start = i;
        std::string value;
        const bool quoted = i < line.size() && line[i] == '"';
        if (quoted) {
            ++i;
            while (i < line.size() && line[i] != '"') {
                if (line[i] == '\\' && i + 1u < line.size()) ++i;
                value += line[i++];
            }
            if (i == line.size()) return;
            ++i;
        } else {
            if (i < line.size() && line[i] == '#') ++i; // color literal, not a comment
            while (i < line.size() && !ws(line[i]) && line[i] != '#') ++i;
            value = line.substr(start, i - start);
        }
        if (!value.empty() && IsAnimPathField(cmd, key)) visit(start, i, quoted, value);
    }
}

[[nodiscard]] std::string SanitizeIdentifier(std::string_view raw, std::string_view fallback) {
    std::string out;
    out.reserve(raw.size());
    for (char ch : raw) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (std::isalnum(u) || ch == '_') {
            out.push_back(ch);
        }
    }
    if (out.empty()) {
        out = std::string(fallback);
    } else if (std::isdigit(static_cast<unsigned char>(out.front()))) {
        out.insert(out.begin(), 'A');
    }
    return out;
}

[[nodiscard]] std::optional<realscript::text::AssetGuid> ExtractGuidTokenInLine(std::string_view line) {
    const std::size_t gp = line.find("guid=");
    if (gp == std::string_view::npos) return std::nullopt;
    std::string_view rest = line.substr(gp + 5u);
    if (!rest.empty() && rest.front() == '"') {
        rest.remove_prefix(1);
    }
    if (rest.size() < 36u) return std::nullopt;
    return realscript::text::AssetGuid::parse(rest.substr(0, 36u));
}

[[nodiscard]] std::string DefaultExtensionForKind(AssetKind kind) {
    switch (kind) {
    case AssetKind::Scene: return ".ascene";
    case AssetKind::RealScript: return ".rs";
    case AssetKind::Xaml: return ".xaml";
    case AssetKind::StateGraph: return ".agraph";
    case AssetKind::Data: return ".adata";
    case AssetKind::Material: return ".amat";
    case AssetKind::Sequencer: return ".aseq";
    case AssetKind::Motion: return ".amob";
    case AssetKind::TileSet: return ".atileset";
    default: return {};
    }
}

void BaseColorForKind(AssetKind kind, std::uint8_t& r, std::uint8_t& g, std::uint8_t& b) noexcept {
    switch (kind) {
    case AssetKind::Scene:      r = 62;  g = 112; b = 224; break;
    case AssetKind::RealScript: r = 46;  g = 178; b = 118; break;
    case AssetKind::Xaml:       r = 44;  g = 166; b = 204; break;
    case AssetKind::StateGraph: r = 150; g = 88;  b = 220; break;
    case AssetKind::Texture:    r = 216; g = 148; b = 48;  break;
    case AssetKind::MeshGltf:   r = 220; g = 104; b = 52;  break;
    case AssetKind::Audio:      r = 214; g = 74;  b = 146; break;
    case AssetKind::Data:       r = 104; g = 122; b = 148; break;
    case AssetKind::Material:   r = 38;  g = 168; b = 158; break;
    case AssetKind::Sequencer:  r = 214; g = 72;  b = 92;  break;
    case AssetKind::Motion:     r = 46;  g = 196; b = 182; break;
    case AssetKind::TileSet:    r = 74;  g = 184; b = 112; break;
    case AssetKind::Folder:     r = 188; g = 158; b = 78;  break;
    case AssetKind::Custom:     r = 132; g = 112; b = 216; break;
    default:                    r = 96;  g = 104; b = 116; break;
    }
}

[[nodiscard]] bool IsGlyphPixel(AssetKind kind, std::uint32_t x, std::uint32_t y) noexcept {
    const int dx = static_cast<int>(x) - 32;
    const int dy = static_cast<int>(y) - 32;
    switch (kind) {
    case AssetKind::Material: {
        // Lit sphere silhouette in center
        return dx * dx + dy * dy <= 16 * 16;
    }
    case AssetKind::Sequencer: {
        // Timeline track bars + vertical playhead
        const bool playhead = (x >= 31 && x <= 32 && y >= 14 && y <= 50);
        const bool bar1 = (y >= 18 && y <= 23 && x >= 14 && x <= 44);
        const bool bar2 = (y >= 29 && y <= 34 && x >= 22 && x <= 50);
        const bool bar3 = (y >= 40 && y <= 45 && x >= 16 && x <= 38);
        return playhead || bar1 || bar2 || bar3;
    }
    case AssetKind::Motion: {
        // Keyframe diamonds connected by bezier motion curve
        const int d1 = std::abs(static_cast<int>(x) - 18) + std::abs(static_cast<int>(y) - 42);
        const int d2 = std::abs(static_cast<int>(x) - 32) + std::abs(static_cast<int>(y) - 22);
        const int d3 = std::abs(static_cast<int>(x) - 46) + std::abs(static_cast<int>(y) - 36);
        const bool spine = (x >= 18 && x <= 46 && std::abs(static_cast<int>(y) - 34) <= 1);
        return d1 <= 6 || d2 <= 7 || d3 <= 6 || spine;
    }
    case AssetKind::RealScript: {
        // Code lines motif
        const bool l1 = (y >= 18 && y <= 21 && x >= 14 && x <= 44);
        const bool l2 = (y >= 26 && y <= 29 && x >= 20 && x <= 50);
        const bool l3 = (y >= 34 && y <= 37 && x >= 20 && x <= 42);
        const bool l4 = (y >= 42 && y <= 45 && x >= 14 && x <= 36);
        return l1 || l2 || l3 || l4;
    }
    case AssetKind::StateGraph: {
        // Two connected nodes
        const bool n1 = (x >= 12 && x <= 26 && y >= 16 && y <= 28);
        const bool n2 = (x >= 38 && x <= 52 && y >= 36 && y <= 48);
        const bool wire = (x >= 26 && x <= 38 && y >= 22 && y <= 42 && std::abs((static_cast<int>(y) - 22) * 12 - (static_cast<int>(x) - 26) * 20) <= 22);
        return n1 || n2 || wire;
    }
    case AssetKind::Texture: {
        // 8x8 checkerboard inside inner frame
        if (x < 14 || x >= 50 || y < 14 || y >= 50) return false;
        return (((x - 14) / 6) + ((y - 14) / 6)) % 2 == 0;
    }
    case AssetKind::TileSet: {
        // 3x3 separated tile grid icon
        if (x < 14 || x >= 50 || y < 14 || y >= 50) return false;
        const std::uint32_t lx = (x - 14) % 12;
        const std::uint32_t ly = (y - 14) % 12;
        return lx < 10 && ly < 10;
    }
    case AssetKind::Audio: {
        // Centered symmetric waveform bars
        if (x < 14 || x > 50 || (x % 4) >= 2) return false;
        const int halfH = 6 + ((static_cast<int>(x) * 7) % 13);
        return std::abs(dy) <= halfH;
    }
    default: {
        // Isometric diamond / cube emblem for Scene, Mesh, XAML, Data
        return (std::abs(dx) + std::abs(dy)) <= 16 && (std::abs(dx) + std::abs(dy)) >= 11;
    }
    }
}

} // namespace

AssetKind AssetDatabase::ClassifyExtension(std::string_view ext) noexcept {
    if (ext == ".ascene" || ext == ".aprefab") return AssetKind::Scene;
    if (ext == ".rs" || ext == ".cs") return AssetKind::RealScript;
    if (ext == ".xaml" || ext == ".axaml") return AssetKind::Xaml;
    if (ext == ".agraph") return AssetKind::StateGraph;
    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg") return AssetKind::Texture;
    if (ext == ".glb" || ext == ".gltf") return AssetKind::MeshGltf;
    if (ext == ".wav" || ext == ".ogg") return AssetKind::Audio;
    if (ext == ".adata") return AssetKind::Data;
    if (ext == ".amat") return AssetKind::Material;
    if (ext == ".aseq") return AssetKind::Sequencer;
    if (ext == ".anim2d" || ext == ".amob" || ext == ".riv") return AssetKind::Motion;
    if (ext == ".atileset") return AssetKind::TileSet;
    return AssetKind::Unknown;
}

void AssetDatabase::RegisterCustomExtension(std::string ext, std::string importerId) {
    ext = ToLowerStr(std::move(ext));
    while (!ext.empty() && ext.front() == ' ') ext.erase(ext.begin());
    while (!ext.empty() && ext.back() == ' ') ext.pop_back();
    if (ext.empty()) return;
    if (ext.front() != '.') ext.insert(ext.begin(), '.');
    customExtensions_[std::move(ext)] = std::move(importerId);
}

void AssetDatabase::ClearCustomExtensions() {
    customExtensions_.clear();
}

bool AssetDatabase::HasCustomExtension(std::string_view ext) const {
    const std::string low = ToLowerStr(std::string(ext));
    return customExtensions_.find(low) != customExtensions_.end();
}

std::string AssetDatabase::ImporterIdForExtension(std::string_view ext) const {
    const std::string low = ToLowerStr(std::string(ext));
    const auto it = customExtensions_.find(low);
    return it != customExtensions_.end() ? it->second : std::string{};
}

bool AssetDatabase::IsTextHeaderEmbeddedKind(AssetKind kind) noexcept {
    return kind == AssetKind::Scene || kind == AssetKind::RealScript ||
           kind == AssetKind::Xaml || kind == AssetKind::StateGraph ||
           kind == AssetKind::Data || kind == AssetKind::Material ||
           kind == AssetKind::Sequencer || kind == AssetKind::TileSet;
}

bool AssetDatabase::OpenProjectRoot(const std::filesystem::path& projectRoot, std::string* outError) {
    StopBackgroundWatcher();
    std::error_code ec;
    if (!std::filesystem::exists(projectRoot, ec)) {
        std::filesystem::create_directories(projectRoot, ec);
    }
    if (!std::filesystem::is_directory(projectRoot, ec)) {
        if (outError) *outError = "Project root is not a valid directory: " + ToUtf8GenericStr(projectRoot);
        return false;
    }
    projectRoot_ = std::filesystem::weakly_canonical(projectRoot, ec);
    byGuid_.clear();
    pathToGuid_.clear();
    reverseRefs_.clear();
    {
        std::lock_guard<std::mutex> lk(watcherMutex_);
        watcherPendingRescan_ = false;
        pendingWatcherChanges_.clear();
    }
    ScanWorkspace(nullptr);
    return true;
}

void AssetDatabase::AdoptPreparedWorkspace(AssetDatabase& prepared) {
    StopBackgroundWatcher();
    projectRoot_ = std::move(prepared.projectRoot_);
    byGuid_ = std::move(prepared.byGuid_);
    pathToGuid_ = std::move(prepared.pathToGuid_);
    reverseRefs_ = std::move(prepared.reverseRefs_);
    isolationActive_ = false;
    isolatedPrefabGuid_ = {};
    savedMainSceneText_.clear();
    std::lock_guard<std::mutex> lock(watcherMutex_);
    watcherPendingRescan_ = false;
    pendingWatcherChanges_.clear();
}

bool AssetDatabase::CreateNewAsset(
    AssetKind kind,
    std::string_view relPath,
    std::string_view templateName,
    realscript::text::AssetGuid* outGuid,
    std::string* outErr) {
    if (projectRoot_.empty()) {
        if (outErr) *outErr = "AssetDatabase has no open project root";
        return false;
    }
    if (relPath.empty()) {
        if (outErr) *outErr = "Relative asset path must not be empty";
        return false;
    }

    std::string normRel = realscript::text::AssetGuid::normalizeAssetPath(relPath);
    while (!normRel.empty() && normRel.front() == '/') {
        normRel.erase(normRel.begin());
    }
    const std::filesystem::path checkRelPath = U8Path(normRel);
    bool hasParentOrInvalid = normRel.empty() ||
        normRel.find('\0') != std::string::npos ||
        normRel.find(':') != std::string::npos ||
        checkRelPath.is_absolute() ||
        checkRelPath.has_root_path();
    if (!hasParentOrInvalid) {
        for (const auto& seg : checkRelPath) {
            if (seg == "..") {
                hasParentOrInvalid = true;
                break;
            }
        }
    }
    if (hasParentOrInvalid) {
        if (outErr) *outErr = "Invalid relative asset path: " + std::string(relPath);
        return false;
    }

    std::error_code ec;
    if (kind == AssetKind::Folder) {
        const std::filesystem::path dirAbs = projectRoot_ / U8Path(normRel);
        std::filesystem::create_directories(dirAbs, ec);
        if (ec || !std::filesystem::is_directory(dirAbs, ec)) {
            if (outErr) *outErr = "Failed to create folder: " + ToUtf8GenericStr(dirAbs);
            return false;
        }
        if (outGuid) {
            *outGuid = realscript::text::AssetGuid::fromAssetPath(normRel);
        }
        return true;
    }

    const std::string requiredExt = DefaultExtensionForKind(kind);
    if (requiredExt.empty()) {
        if (outErr) *outErr = "Unsupported AssetKind for CreateNewAsset";
        return false;
    }

    std::filesystem::path relFs = U8Path(normRel);
    const std::string curExt = ToLowerStr(ToUtf8GenericStr(relFs.extension()));
    if (curExt.empty() || ClassifyExtension(curExt) != kind) {
        normRel += requiredExt;
        relFs = U8Path(normRel);
    }

    const std::filesystem::path absPath = projectRoot_ / relFs;
    if (std::filesystem::exists(absPath, ec)) {
        if (outErr) *outErr = "Asset already exists: " + normRel;
        return false;
    }

    const auto guid = realscript::text::AssetGuid::fromAssetPath(normRel);
    const std::string stem = ToUtf8GenericStr(relFs.stem());
    const std::string classId = SanitizeIdentifier(stem, "NewAsset");
    const std::string tplLower = ToLowerStr(std::string(templateName));

    std::string content;
    switch (kind) {
    case AssetKind::Scene: {
        const std::string sname = stem.empty() ? "NewScene" : stem;
        content =
            "@aero-scene guid=" + guid.toString() + " name=\"" + sname + "\" version=1\n"
            "\n";
        break;
    }
    case AssetKind::RealScript: {
        content = "// @aero-asset guid=" + guid.toString() + "\n";
        if (tplLower == "plugin") {
            content +=
                "module Plugins;\n\n"
                "public class " + classId + " {\n"
                "    [MenuItem(path = \"Tools/" + classId + "\")]\n"
                "    public static void RunAction() {\n"
                "    }\n"
                "}\n";
        } else if (tplLower == "behavior") {
            content +=
                "module App;\n"
                "import Aero.Engine;\n"
                "import Aero.Behavior;\n\n"
                "public class " + classId + " : Behavior {\n"
                "    public void OnStart() {\n"
                "        // This instance belongs to the selected scene object.\n"
                "        long owner = this.GetEntityId();\n"
                "    }\n"
                "}\n";
        } else {
            content +=
                "module App;\n\n"
                "public class " + classId + " {\n"
                "    public int Counter = 0;\n\n"
                "    public void OnAction() {\n"
                "        this.Counter = this.Counter + 1;\n"
                "    }\n"
                "}\n";
        }
        break;
    }
    case AssetKind::StateGraph: {
        if (tplLower == "shader") {
            content =
                "@aero-graph guid=" + guid.toString() + " domain=shader name=\"" + classId + "\" version=1\n"
                "node id=\"base_color\" op=ColorConst val=0.8000,0.8500,0.9200,1.0000\n"
                "node id=\"rough\" op=FloatConst val=0.4500,0.0000,0.0000,0.0000\n"
                "node id=\"master\" op=PbrMaster in0=\"base_color\" in1=\"rough\"\n";
        } else if (tplLower == "bt") {
            content =
                "@aero-graph guid=" + guid.toString() + " domain=bt module=\"App.AI\" class=\"" + classId + "\" root=\"root\" version=1\n"
                "bt_node id=\"root\" kind=Sequence x=40.0 y=40.0 children=\"act_idle\"\n"
                "bt_node id=\"act_idle\" kind=Action action=\"Idle\" x=40.0 y=140.0\n";
        } else {
            content =
                "@aero-graph guid=" + guid.toString() + " module=\"App.State\" class=\"" + classId + "\" version=1\n"
                "state id=\"Idle\" title=\"Idle\" x=40.0 y=40.0 initial=true\n"
                "state id=\"Active\" title=\"Active\" x=240.0 y=40.0 initial=false\n"
                "transition from=\"Idle\" to=\"Active\" trigger=\"Activate\"\n";
        }
        break;
    }
    case AssetKind::Sequencer: {
        const std::string cname = stem.empty() ? "NewSequence" : stem;
        content =
            "@aero-seq guid=" + guid.toString() + " name=\"" + cname + "\" duration=2.0000 loop=" +
            (tplLower == "loop" ? std::string("true") : std::string("false")) + "\n";
        break;
    }
    case AssetKind::Material: {
        content =
            "@aero-material guid=" + guid.toString() + " version=1\n"
            "name=\"" + (stem.empty() ? std::string("NewMaterial") : stem) + "\"\n"
            "albedo=0.8200,0.8600,0.9200,1.0000\n"
            "metallic=0.1500\n"
            "roughness=0.5000\n"
            "unlit=false\n";
        break;
    }
    case AssetKind::Xaml: {
        content =
            "<!-- @aero-asset guid=" + guid.toString() + " -->\n"
            "<UserControl xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
            "             xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
            "             x:Name=\"" + classId + "Root\">\n"
            "    <StackPanel Padding=\"8\">\n"
            "        <TextBlock Text=\"" + classId + "\" />\n"
            "    </StackPanel>\n"
            "</UserControl>\n";
        break;
    }
    case AssetKind::Data: {
        content =
            "# @aero-data guid=" + guid.toString() + "\n"
            "name=\"" + (stem.empty() ? std::string("NewData") : stem) + "\"\n";
        break;
    }
    case AssetKind::TileSet: {
        const std::string tname = stem.empty() ? "NewTileSet" : stem;
        content =
            "@aero-tileset-asset guid=" + guid.toString() + " version=1 name=\"" + tname + "\"\n"
            "tile_px=64,64\n\n"
            "[terrain_set id=1 name=\"DefaultTerrainSet\" mode=\"Blob47\"]\n"
            "terrain id=0 name=\"Ground\" color=\"#4E9A6BFF\" base_tile=1 elevation=0\n";
        break;
    }
    default:
        if (outErr) *outErr = "Unsupported AssetKind";
        return false;
    }

    if (!WriteTextFile(absPath, content)) {
        if (outErr) *outErr = "Failed to write starter asset file: " + ToUtf8GenericStr(absPath);
        return false;
    }

    ScanWorkspace(nullptr);
    if (outGuid) {
        if (const auto* rec = FindByRelativePath(normRel)) {
            *outGuid = rec->guid;
        } else {
            *outGuid = guid;
        }
    }
    return true;
}

realscript::text::AssetGuid AssetDatabase::EnsureTextAssetGuid(
    const std::filesystem::path& absPath,
    std::string_view normRelPath,
    AssetKind kind) {
    std::string content;
    if (!TryReadTextFile(absPath, content)) {
        // Never overwrite a locked/unreadable file with an empty stub!
        return realscript::text::AssetGuid::fromAssetPath(normRelPath);
    }
    const std::size_t nl = content.find('\n');
    const std::string_view firstLine = nl == std::string::npos
        ? std::string_view(content)
        : std::string_view(content).substr(0, nl);

    if (auto existing = ExtractGuidTokenInLine(firstLine)) {
        return *existing;
    }

    const auto generated = realscript::text::AssetGuid::fromAssetPath(normRelPath);
    // Stamp header on new/unstamped text assets so moving the file later preserves its GUID!
    std::string stamped;
    if (kind == AssetKind::RealScript) {
        stamped = "// @aero-asset guid=" + generated.toString() + "\n" + content;
    } else if (kind == AssetKind::Xaml) {
        stamped = "<!-- @aero-asset guid=" + generated.toString() + " -->\n" + content;
    } else if (kind == AssetKind::StateGraph) {
        stamped = "@aero-graph guid=" + generated.toString() + " version=1\n" + content;
    } else if (kind == AssetKind::Data) {
        stamped = "# @aero-data guid=" + generated.toString() + "\n" + content;
    } else if (kind == AssetKind::Material) {
        stamped = "@aero-material guid=" + generated.toString() + " version=1\n" + content;
    } else if (kind == AssetKind::Sequencer) {
        stamped = "@aero-seq guid=" + generated.toString() + " name=\"UntitledClip\" duration=2.0000 loop=false\n" + content;
    } else if (kind == AssetKind::TileSet) {
        stamped = "@aero-tileset-asset guid=" + generated.toString() + " version=1 name=\"TileSet\"\n" + content;
    }
    if (!stamped.empty()) {
        (void)WriteTextFile(absPath, stamped);
    }
    return generated;
}

realscript::text::AssetGuid AssetDatabase::EnsureSidecarImportGuid(
    const std::filesystem::path& absPath,
    std::string_view normRelPath,
    AssetKind kind) {
    std::filesystem::path sidecar = absPath;
    sidecar += ".import";
    const std::string sidecarText = ReadTextFile(sidecar);
    if (!sidecarText.empty()) {
        std::size_t pos = 0;
        while (pos <= sidecarText.size()) {
            const std::size_t nl = sidecarText.find('\n', pos);
            const std::string_view line = nl == std::string::npos
                ? std::string_view(sidecarText).substr(pos)
                : std::string_view(sidecarText).substr(pos, nl - pos);
            pos = nl == std::string::npos ? sidecarText.size() + 1u : nl + 1u;
            if (auto g = ExtractGuidTokenInLine(line)) {
                return *g;
            }
        }
        // Preserve custom plugin-written .import sidecar without overwriting it
        return realscript::text::AssetGuid::fromAssetPath(normRelPath);
    }

    const auto generated = realscript::text::AssetGuid::fromAssetPath(normRelPath);
    if (kind == AssetKind::Custom) {
        // Custom [AssetImporter] plugins own creating .import sidecars on successful import
        return generated;
    }
    std::string importer = "raw";
    if (kind == AssetKind::Texture) importer = "texture2d";
    else if (kind == AssetKind::MeshGltf) importer = "gltf2_mesh";
    else if (kind == AssetKind::Audio) importer = "audio_clip";
    else if (kind == AssetKind::Motion) importer = "aero_motion";

    const std::string outText =
        "@aero-import version=1\n"
        "guid=" + generated.toString() + "\n"
        "importer=" + importer + "\n";
    (void)WriteTextFile(sidecar, outText);
    return generated;
}

void AssetDatabase::ExtractDependencies(AssetRecord& record) {
    record.outgoingDeps.clear();
    if (!IsTextHeaderEmbeddedKind(record.kind)) return;

    const std::string text = ReadTextFile(record.absolutePath);
    // Scan any 36-char UUID following `guid=`, `guid="`, or `guid(` inside text assets
    for (std::size_t i = 0; i + 41u <= text.size(); ++i) {
        if (text.compare(i, 5u, "guid=") == 0 || text.compare(i, 5u, "guid(") == 0) {
            std::size_t uuidStart = i + 5u;
            if (uuidStart < text.size() && text[uuidStart] == '"') {
                ++uuidStart;
            }
            if (uuidStart + 36u <= text.size()) {
                const std::string_view candidate(text.data() + uuidStart, 36u);
                if (auto depGuid = realscript::text::AssetGuid::parse(candidate)) {
                    if (depGuid->valid() && *depGuid != record.guid) {
                        record.outgoingDeps.insert(*depGuid);
                    }
                }
            }
        }
    }
}

void AssetDatabase::ResolvePathDependencies(
    std::unordered_map<realscript::text::AssetGuid, AssetRecord>& records,
    const std::unordered_map<std::string, realscript::text::AssetGuid>& pathToGuid) {
    static constexpr const char* kSceneRefKeys[] = {
        "motion.Source=",
        "motion.AssetPath=",
        "prop.MotionScene.Source=",
        "prop.MotionScene.AssetPath=",
        "prop.Animator2D.ControllerPath=",
        "animator2d.controller=",
        "prop.ParticleEmitter2D.TexturePath=",
        "particle2d.tex=",
        "ui.XamlPath=",
        "prop.UiDocumentMount.XamlPath=",
        "prop.UI.XamlPath=",
        "mesh3d.path=",
        "mesh3d.material=",
        "prop.MeshRenderer3D.MeshPath=",
        "prop.MeshRenderer3D.MaterialPath=",
        "sprite2d.tex_path=",
        "sprite2d.normal_path=",
        "sprite2d.emissive_path=",
        "prop.Sprite2D.TexturePath=",
        "prop.Sprite2D.NormalMapPath=",
        "prop.Sprite2D.EmissiveMapPath=",
        "prop.Sprite2D.MaterialPath=",
        "prop.SpriteRenderer2D.TexturePath=",
        "prop.SpriteRenderer2D.NormalMapPath=",
        "prop.SpriteRenderer2D.EmissiveMapPath=",
        "prop.SpriteRenderer2D.MaterialPath=",
        "prop.Tilemap2D.TilesetPath=",
        "prop.TilemapGrid.TilesetPath=",
        "prop.TilemapLayer.TilesetPath=",
        "prop.Tilemap2D.TileSetPath=",
        "prop.TilemapGrid.TileSetPath=",
        "prop.TilemapLayer.TileSetPath=",
        "path=",
        "water_mask=",
        "water_large_normals=",
        "water_detail_normals=",
        "prefab=",
        "prefab.path=",
        "prop.PrefabInstance.PrefabPath=",
        "audio_src.clip=",
        "prop.AudioSource.ClipPath=",
        "sequencer.clip=",
        "prop.SequencerPlayer.ClipPath=",
        "base_color_tex=",
        "normal_tex=",
        "metallic_roughness_tex=",
        "emissive_tex=",
        "custom_shader_graph=",
    };

    for (auto& [srcGuid, rec] : records) {
        const std::string extLow = ToLowerStr(ToUtf8GenericStr(rec.absolutePath.extension()));
        if (rec.kind != AssetKind::Scene && rec.kind != AssetKind::Xaml &&
            rec.kind != AssetKind::Material && rec.kind != AssetKind::Sequencer &&
            rec.kind != AssetKind::TileSet && extLow != ".anim2d") {
            continue;
        }
        const std::string text = ReadTextFile(rec.absolutePath);
        if (text.empty()) continue;

        auto addResolved = [&](std::string_view rawRef) {
            if (auto g = ResolveAssetRefByPath(rec.relativePath, rawRef, pathToGuid)) {
                if (g->valid() && *g != srcGuid) {
                    rec.outgoingDeps.insert(*g);
                }
            }
        };

        if (rec.kind == AssetKind::Xaml) {
            // Scan <MotionView ... Source="..."> tags in XAML
            std::size_t pos = 0u;
            while (pos < text.size()) {
                const std::size_t lt = text.find("<MotionView", pos);
                if (lt == std::string::npos) break;
                const std::size_t nextAfterTag = lt + 11u;
                if (nextAfterTag < text.size() &&
                    !std::isspace(static_cast<unsigned char>(text[nextAfterTag])) &&
                    text[nextAfterTag] != '>' && text[nextAfterTag] != '/') {
                    pos = nextAfterTag;
                    continue;
                }
                const std::size_t gt = text.find('>', lt);
                const std::size_t tagEnd = (gt == std::string::npos) ? text.size() : gt;
                const std::string_view tagView(text.data() + lt, tagEnd - lt);
                for (std::size_t s = 0u; s < tagView.size(); ++s) {
                    if (tagView.compare(s, 6u, "Source") == 0) {
                        const bool prevOk = (s == 0u) || std::isspace(static_cast<unsigned char>(tagView[s - 1u]));
                        if (!prevOk) continue;
                        std::size_t eq = s + 6u;
                        while (eq < tagView.size() && std::isspace(static_cast<unsigned char>(tagView[eq]))) ++eq;
                        if (eq >= tagView.size() || tagView[eq] != '=') continue;
                        ++eq;
                        while (eq < tagView.size() && std::isspace(static_cast<unsigned char>(tagView[eq]))) ++eq;
                        if (eq >= tagView.size() || (tagView[eq] != '"' && tagView[eq] != '\'')) continue;
                        const char q = tagView[eq];
                        const std::size_t valStart = eq + 1u;
                        const std::size_t valEnd = tagView.find(q, valStart);
                        if (valEnd != std::string_view::npos) {
                            addResolved(tagView.substr(valStart, valEnd - valStart));
                            break;
                        }
                    }
                }
                pos = (gt == std::string::npos) ? text.size() : gt + 1u;
            }
            continue;
        }

        // Line-based key=value scanning for .ascene / .aprefab / .amat / .aseq / .anim2d
        std::size_t pos = 0u;
        while (pos < text.size()) {
            const std::size_t nl = text.find('\n', pos);
            const std::size_t lineEnd = (nl == std::string::npos) ? text.size() : nl;
            std::string_view line(text.data() + pos, lineEnd - pos);
            if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
            if (extLow == ".anim2d") {
                VisitAnimPathFields(line, [&](std::size_t, std::size_t, bool, const std::string& path) {
                    addResolved(path);
                });
                pos = (nl == std::string::npos) ? text.size() : nl + 1u;
                continue;
            }
            for (const char* key : kSceneRefKeys) {
                const std::size_t keyLen = std::strlen(key);
                if (line.size() > keyLen && line.compare(0, keyLen, key) == 0) {
                    addResolved(line.substr(keyLen));
                    break;
                }
            }
            pos = (nl == std::string::npos) ? text.size() : nl + 1u;
        }
    }
}

std::size_t AssetDatabase::ScanWorkspace(std::vector<realscript::text::AssetGuid>* outModifiedAssets) {
    if (outModifiedAssets) outModifiedAssets->clear();
    if (projectRoot_.empty()) return 0;

    std::error_code ec;
    std::unordered_map<realscript::text::AssetGuid, AssetRecord> nextByGuid;
    std::unordered_map<std::string, realscript::text::AssetGuid> nextPathToGuid;

    bool scanAborted = false;
    std::filesystem::recursive_directory_iterator it(
        projectRoot_,
        std::filesystem::directory_options::skip_permission_denied,
        ec);
    if (ec) {
        return byGuid_.size();
    }
    for (const std::filesystem::recursive_directory_iterator end; it != end; it.increment(ec)) {
        if (ec) {
            scanAborted = true;
            break;
        }
        const auto& entry = *it;
        std::error_code entryEc;
        if (entry.is_directory(entryEc)) {
            if (entryEc) continue;
            const std::string dirName = ToUtf8GenericStr(entry.path().filename());
            if (dirName == ".aerocache" || dirName == ".git" || dirName == "build" ||
                dirName == "build_aot" || dirName == "entities" || IsPublisherOutput(entry.path())) {
                it.disable_recursion_pending();
            }
            continue;
        }
        if (entryEc || !entry.is_regular_file(entryEc) || entryEc) continue;

        const std::string ext = ToLowerStr(ToUtf8GenericStr(entry.path().extension()));
        if (ext == ".import" || ext == ".aent") continue;

        AssetKind kind = ClassifyExtension(ext);
        if (kind == AssetKind::Unknown && HasCustomExtension(ext)) {
            kind = AssetKind::Custom;
        }
        if (kind == AssetKind::Unknown) continue;

        const std::filesystem::path rel = std::filesystem::relative(entry.path(), projectRoot_, entryEc);
        if (entryEc) continue;
        const std::string normRel = realscript::text::AssetGuid::normalizeAssetPath(ToUtf8GenericStr(rel));

        const std::int64_t writeTicks = entry.last_write_time(entryEc).time_since_epoch().count();
        if (entryEc) continue;
        realscript::text::AssetGuid guid{};
        if (ext == ".cs") {
            const std::string csContent = ReadTextFile(entry.path());
            const std::size_t nl = csContent.find('\n');
            const std::string_view firstLine = nl == std::string::npos
                ? std::string_view(csContent)
                : std::string_view(csContent).substr(0, nl);
            if (auto existing = ExtractGuidTokenInLine(firstLine)) {
                guid = *existing;
            } else {
                guid = realscript::text::AssetGuid::fromAssetPath(normRel);
            }
        } else {
            guid = IsTextHeaderEmbeddedKind(kind)
                ? EnsureTextAssetGuid(entry.path(), normRel, kind)
                : EnsureSidecarImportGuid(entry.path(), normRel, kind);
        }

        AssetRecord rec;
        rec.guid = guid;
        rec.kind = kind;
        rec.relativePath = normRel;
        rec.absolutePath = entry.path();
        rec.lastWriteTicks = writeTicks;
        ExtractDependencies(rec);

        const auto oldIt = byGuid_.find(guid);
        if (oldIt == byGuid_.end() || oldIt->second.lastWriteTicks != writeTicks || oldIt->second.relativePath != normRel) {
            if (outModifiedAssets) outModifiedAssets->push_back(guid);
        }

        nextPathToGuid[normRel] = guid;
        nextByGuid[guid] = std::move(rec);
    }

    if (scanAborted) {
        return byGuid_.size();
    }

    byGuid_ = std::move(nextByGuid);
    pathToGuid_ = std::move(nextPathToGuid);
    ResolvePathDependencies(byGuid_, pathToGuid_);

    // Rebuild bidirectional reverse reference index
    reverseRefs_.clear();
    for (const auto& [srcGuid, rec] : byGuid_) {
        for (const auto& targetGuid : rec.outgoingDeps) {
            reverseRefs_[targetGuid].insert(srcGuid);
        }
    }
    return byGuid_.size();
}

bool AssetDatabase::MoveAsset(
    std::string_view oldRelPath,
    std::string_view newRelPath,
    std::string* outError) {
    if (projectRoot_.empty()) {
        if (outError) *outError = "No open project root";
        return false;
    }
    auto hasUnsafeRelPath = [](std::string_view p) -> bool {
        if (p.empty()) return true;
        if (p.front() == '/' || p.front() == '\\') return true;
        if (p.size() >= 2u && std::isalpha(static_cast<unsigned char>(p[0])) && p[1] == ':') return true;
        std::size_t pos = 0;
        while (pos <= p.size()) {
            const std::size_t sep = p.find_first_of("/\\", pos);
            const std::string_view seg = (sep == std::string_view::npos) ? p.substr(pos) : p.substr(pos, sep - pos);
            if (seg == "..") return true;
            if (sep == std::string_view::npos) break;
            pos = sep + 1u;
        }
        return false;
    };

    const std::string normOld = realscript::text::AssetGuid::normalizeAssetPath(oldRelPath);
    const std::string normNew = realscript::text::AssetGuid::normalizeAssetPath(newRelPath);
    if (normOld.empty() || normNew.empty() || normNew == "." ||
        hasUnsafeRelPath(newRelPath) || hasUnsafeRelPath(normNew)) {
        if (outError) *outError = "Invalid destination asset path: " + std::string(newRelPath);
        return false;
    }
    if (normOld == normNew) {
        if (outError) *outError = "Source and destination paths are identical: " + normNew;
        return false;
    }
    const AssetRecord* rec = FindByRelativePath(normOld);
    if (!rec) {
        if (outError) *outError = "Asset not found: " + normOld;
        return false;
    }

    const std::filesystem::path rootNorm = (projectRoot_ / "x").parent_path().lexically_normal();
    const std::filesystem::path srcAbs = rec->absolutePath;
    const std::filesystem::path dstAbs = (rootNorm / U8Path(normNew)).lexically_normal();
    const std::filesystem::path relToRoot = dstAbs.lexically_relative(rootNorm);
    if (relToRoot.empty() || relToRoot == "." || relToRoot.is_absolute() ||
        (!relToRoot.empty() && *relToRoot.begin() == "..")) {
        if (outError) *outError = "Destination path escapes project root: " + normNew;
        return false;
    }

    std::error_code ec;
    const bool dstExists = std::filesystem::exists(dstAbs, ec);
    std::error_code eqEc;
    const bool sameFile = dstExists && std::filesystem::equivalent(srcAbs, dstAbs, eqEc) && !eqEc;
    if (dstExists && !sameFile) {
        if (outError) *outError = "Destination asset already exists: " + normNew;
        return false;
    }

    std::filesystem::path oldSidecar = srcAbs;
    oldSidecar += ".import";
    std::filesystem::path newSidecar = dstAbs;
    newSidecar += ".import";
    const bool hasOldSidecar = std::filesystem::exists(oldSidecar, ec);
    if (hasOldSidecar) {
        const bool newSidecarExists = std::filesystem::exists(newSidecar, ec);
        std::error_code sideEqEc;
        const bool sameSidecar = newSidecarExists && std::filesystem::equivalent(oldSidecar, newSidecar, sideEqEc) && !sideEqEc;
        if (newSidecarExists && !sameSidecar) {
            if (outError) *outError = "Destination .import sidecar already exists: " + normNew + ".import";
            return false;
        }
    }

    if (dstAbs.has_parent_path()) {
        std::filesystem::create_directories(dstAbs.parent_path(), ec);
    }
    std::filesystem::rename(srcAbs, dstAbs, ec);
    if (ec) {
        if (outError) *outError = "Failed to rename asset file: " + ec.message();
        return false;
    }

    // Move .import sidecar alongside binary assets so GUID remains 100% unchanged!
    if (hasOldSidecar) {
        std::filesystem::rename(oldSidecar, newSidecar, ec);
        if (ec) {
            std::error_code rollbackEc;
            std::filesystem::rename(dstAbs, srcAbs, rollbackEc);
            if (outError) *outError = "Failed to rename .import sidecar: " + ec.message();
            return false;
        }
    }

    ScanWorkspace(nullptr);
    return true;
}

bool AssetDatabase::UpdateAssetPathReferences(
    std::string_view oldRelPath,
    std::string_view newRelPath,
    std::vector<std::string>* outUpdatedFiles) {
    if (outUpdatedFiles) outUpdatedFiles->clear();
    if (projectRoot_.empty()) return false;
    const std::string normOld = realscript::text::AssetGuid::normalizeAssetPath(oldRelPath);
    const std::string normNew = realscript::text::AssetGuid::normalizeAssetPath(newRelPath);
    if (normOld.empty() || normNew.empty() || normOld == normNew) return false;

    static constexpr const char* kPathKeys[] = {
        "mesh3d.path=",
        "mesh3d.material=",
        "prop.MeshRenderer3D.MeshPath=",
        "prop.MeshRenderer3D.MaterialPath=",
        "sprite2d.tex_path=",
        "sprite2d.normal_path=",
        "sprite2d.emissive_path=",
        "prop.Sprite2D.TexturePath=",
        "prop.Sprite2D.NormalMapPath=",
        "prop.Sprite2D.EmissiveMapPath=",
        "prop.Sprite2D.MaterialPath=",
        "prop.SpriteRenderer2D.TexturePath=",
        "prop.SpriteRenderer2D.NormalMapPath=",
        "prop.SpriteRenderer2D.EmissiveMapPath=",
        "prop.SpriteRenderer2D.MaterialPath=",
        "prop.Tilemap2D.TilesetPath=",
        "prop.TilemapGrid.TilesetPath=",
        "prop.TilemapLayer.TilesetPath=",
        "prop.Tilemap2D.TileSetPath=",
        "prop.TilemapGrid.TileSetPath=",
        "prop.TilemapLayer.TileSetPath=",
        "path=",
        "water_mask=",
        "water_large_normals=",
        "water_detail_normals=",
        "prefab=",
        "prefab.path=",
        "prop.PrefabInstance.PrefabPath=",
        "audio_src.clip=",
        "prop.AudioSource.ClipPath=",
        "sequencer.clip=",
        "prop.SequencerPlayer.ClipPath=",
        "base_color_tex=",
        "normal_tex=",
        "metallic_roughness_tex=",
        "emissive_tex=",
        "custom_shader_graph=",
        "ui.XamlPath=",
        "prop.UiDocumentMount.XamlPath=",
        "prop.UI.XamlPath=",
        "motion.Source=",
        "motion.AssetPath=",
        "prop.MotionScene.Source=",
        "prop.MotionScene.AssetPath=",
        "prop.Animator2D.ControllerPath=",
        "animator2d.controller=",
        "prop.ParticleEmitter2D.TexturePath=",
        "particle2d.tex=",
    };

    auto rewriteContent = [&](std::string text, bool& changed) -> std::string {
        changed = false;
        std::string out;
        out.reserve(text.size() + 32u);
        std::size_t pos = 0;
        while (pos < text.size()) {
            const std::size_t nl = text.find('\n', pos);
            const std::size_t lineEnd = (nl == std::string::npos) ? text.size() : nl;
            std::string line = text.substr(pos, lineEnd - pos);
            const bool hasCr = (!line.empty() && line.back() == '\r');
            if (hasCr) line.pop_back();

            bool matchedFixedKey = false;
            for (const char* key : kPathKeys) {
                const std::size_t keyLen = std::strlen(key);
                if (line.size() >= keyLen && line.compare(0, keyLen, key) == 0) {
                    matchedFixedKey = true;
                    std::string val = line.substr(keyLen);
                    bool quoted = (val.size() >= 2u && val.front() == '"' && val.back() == '"');
                    std::string inner = quoted ? val.substr(1u, val.size() - 2u) : val;
                    if (realscript::text::AssetGuid::normalizeAssetPath(inner) == normOld) {
                        line = std::string(key) + (quoted ? ("\"" + normNew + "\"") : normNew);
                        changed = true;
                    }
                    break;
                }
            }
            if (!matchedFixedKey) {
                auto tryRewriteDynamicPrefix = [&](std::string_view prefix) {
                    if (line.size() <= prefix.size() || line.compare(0, prefix.size(), prefix) != 0) return false;
                    const std::size_t eq = line.find('=', prefix.size());
                    if (eq == std::string::npos || eq <= prefix.size()) return false;
                    std::string val = line.substr(eq + 1u);
                    if (val.rfind("str:", 0) == 0) {
                        std::string inner = val.substr(4u);
                        if (inner.size() >= 2u && inner.front() == '"' && inner.back() == '"') {
                            inner = inner.substr(1u, inner.size() - 2u);
                        }
                        if (realscript::text::AssetGuid::normalizeAssetPath(inner) == normOld) {
                            line = line.substr(0, eq + 1u) + "str:\"" + normNew + "\"";
                            changed = true;
                            return true;
                        }
                    } else {
                        const bool q = (val.size() >= 2u && val.front() == '"' && val.back() == '"');
                        const std::string inner = q ? val.substr(1u, val.size() - 2u) : val;
                        if (realscript::text::AssetGuid::normalizeAssetPath(inner) == normOld) {
                            line = line.substr(0, eq + 1u) + (q ? ("\"" + normNew + "\"") : normNew);
                            changed = true;
                            return true;
                        }
                    }
                    return false;
                };
                if (!tryRewriteDynamicPrefix("script.prop.")) {
                    (void)tryRewriteDynamicPrefix("prefab.override.");
                }
            }

            out += line;
            if (hasCr) out.push_back('\r');
            if (nl != std::string::npos) out.push_back('\n');
            pos = (nl == std::string::npos) ? text.size() : nl + 1u;
        }
        return out;
    };

    std::error_code ec;
    std::vector<PathRewrite> writes;
    for (std::filesystem::recursive_directory_iterator it(projectRoot_, ec), end; it != end; it.increment(ec)) {
        if (ec) return false;
        const auto& entry = *it;
        if (entry.is_directory(ec)) {
            const std::string dirName = ToUtf8GenericStr(entry.path().filename());
            if (dirName == ".aerocache" || dirName == ".git" || dirName == "build" || dirName == "build_aot" || IsPublisherOutput(entry.path())) {
                it.disable_recursion_pending();
            }
            continue;
        }
        if (!entry.is_regular_file(ec)) continue;
        const std::string ext = ToLowerStr(ToUtf8GenericStr(entry.path().extension()));
        if (ext == ".aeroproj" && it.depth() == 0) {
            std::string updated;
            if (!VisitBuildPaths(ReadTextFile(entry.path()), [&](std::string& value) {
                if (realscript::text::AssetGuid::normalizeAssetPath(value) != normOld) return false;
                value = normNew;
                return true;
            }, &updated)) return false;
            if (!updated.empty()) writes.push_back({entry.path(), {}, {}, std::move(updated)});
            continue;
        }
        if (ext != ".ascene" && ext != ".aprefab" && ext != ".amat" && ext != ".aseq" && ext != ".agraph" && ext != ".aent" && ext != ".xaml" && ext != ".axaml" && ext != ".anim2d" && ext != ".atileset") {
            continue;
        }
        const std::string orig = ReadTextFile(entry.path());
        if (orig.empty() && (std::filesystem::file_size(entry.path(), ec) != 0u || ec)) return false;
        const auto relFile = std::filesystem::relative(entry.path(), projectRoot_, ec);
        const std::string relFileStr = ec ? std::string{} : ToUtf8GenericStr(relFile);
        if (ext == ".anim2d") {
            // MoveAsset already rescanned. Resolve using the pre-move namespace
            // (root wins over owner-relative), including when this controller itself moved.
            const auto oldOwner = relFileStr == normNew ? normOld : relFileStr;
            const auto oldDir = U8Path(oldOwner).parent_path();
            const auto newDir = U8Path(relFileStr).parent_path();
            auto existed = [&](const std::string& path) {
                return path == normOld || (path != normNew && pathToGuid_.count(path) != 0u);
            };
            std::string updated;
            std::size_t copied = 0;
            for (std::size_t pos = 0; pos < orig.size();) {
                const auto nl = orig.find('\n', pos);
                std::string_view line(orig.data() + pos, (nl == std::string::npos ? orig.size() : nl) - pos);
                VisitAnimPathFields(line, [&](std::size_t begin, std::size_t end, bool quoted, const std::string& raw) {
                    if (raw.front() == '{' || raw.find("://") != std::string::npos ||
                        realscript::text::AssetGuid::parse(raw)) return;
                    const auto direct = realscript::text::AssetGuid::normalizeAssetPath(raw);
                    std::string replacement;
                    if (existed(direct)) {
                        if (direct != normOld) return;
                        replacement = normNew;
                    } else {
                        const auto target = ToUtf8GenericStr((oldDir / U8Path(direct)).lexically_normal());
                        if (!existed(target) || (target != normOld && oldDir == newDir)) return;
                        const auto& dest = target == normOld ? normNew : target;
                        replacement = ToUtf8GenericStr(U8Path(dest).lexically_relative(newDir));
                        // A root asset of the same name would shadow this relative token.
                        if (replacement.empty() || (replacement != dest && pathToGuid_.count(replacement)))
                            replacement = dest;
                        else if (raw.rfind("./", 0) == 0 && replacement.rfind("..", 0) != 0)
                            replacement = "./" + replacement;
                    }
                    if (replacement == raw) return;
                    updated.append(orig, copied, pos + begin - copied);
                    if (quoted || replacement.find_first_of(" \t#\"") != std::string::npos) {
                        updated.push_back('"');
                        for (char ch : replacement) {
                            if (ch == '"' || ch == '\\') updated.push_back('\\');
                            updated.push_back(ch);
                        }
                        updated.push_back('"');
                    } else updated += replacement;
                    copied = pos + end;
                });
                pos = nl == std::string::npos ? orig.size() : nl + 1u;
            }
            if (copied != 0) {
                updated.append(orig, copied, std::string::npos);
                writes.push_back({entry.path(), {}, {}, std::move(updated)});
            }
            continue;
        }
        if (ext == ".xaml" || ext == ".axaml") {
            // Rewrite <MotionView ... Source="..."> matching normOld (direct or relative to XAML dir)
            std::string updated = orig;
            bool changed = false;
            const std::filesystem::path xamlDir = U8Path(relFileStr).parent_path();
            std::size_t pos = 0u;
            while (pos < updated.size()) {
                const std::size_t lt = updated.find("<MotionView", pos);
                if (lt == std::string::npos) break;
                const std::size_t gt = updated.find('>', lt);
                const std::size_t tagEnd = (gt == std::string::npos) ? updated.size() : gt;
                std::size_t s = lt;
                bool matchedTag = false;
                while (s < tagEnd) {
                    if (updated.compare(s, 6u, "Source") == 0 && s > lt &&
                        std::isspace(static_cast<unsigned char>(updated[s - 1u]))) {
                        std::size_t eq = s + 6u;
                        while (eq < tagEnd && std::isspace(static_cast<unsigned char>(updated[eq]))) ++eq;
                        if (eq < tagEnd && updated[eq] == '=') {
                            ++eq;
                            while (eq < tagEnd && std::isspace(static_cast<unsigned char>(updated[eq]))) ++eq;
                            if (eq < tagEnd && (updated[eq] == '"' || updated[eq] == '\'')) {
                                const char q = updated[eq];
                                const std::size_t valStart = eq + 1u;
                                const std::size_t valEnd = updated.find(q, valStart);
                                if (valEnd != std::string::npos && valEnd < tagEnd) {
                                    const std::string curVal = updated.substr(valStart, valEnd - valStart);
                                    std::string curNorm = realscript::text::AssetGuid::normalizeAssetPath(curVal);
                                    bool matches = (curNorm == normOld);
                                    if (!matches && !xamlDir.empty()) {
                                        const std::string joinedNorm = realscript::text::AssetGuid::normalizeAssetPath(
                                            ToUtf8GenericStr((xamlDir / U8Path(curNorm)).lexically_normal()));
                                        matches = (joinedNorm == normOld);
                                    }
                                    if (matches) {
                                        updated.replace(valStart, valEnd - valStart, normNew);
                                        changed = true;
                                        pos = valStart + normNew.size();
                                        matchedTag = true;
                                        break;
                                    }
                                }
                            }
                        }
                    }
                    ++s;
                }
                if (!matchedTag) {
                    pos = (gt == std::string::npos) ? updated.size() : gt + 1u;
                }
            }
            if (changed) writes.push_back({entry.path(), {}, {}, std::move(updated)});
            continue;
        }
        if (orig.find(normOld) == std::string::npos) {
            // Also check backslash variant just in case
            std::string backOld = normOld;
            std::replace(backOld.begin(), backOld.end(), '/', '\\');
            if (orig.find(backOld) == std::string::npos) continue;
        }
        bool changed = false;
        const std::string updated = rewriteContent(orig, changed);
        if (changed) writes.push_back({entry.path(), {}, {}, updated});
    }
    if (ec || !CommitRewrites(writes)) return false;
    if (outUpdatedFiles) {
        for (const auto& w : writes)
            outUpdatedFiles->push_back(ToUtf8GenericStr(w.file.lexically_relative(projectRoot_)));
    }
    if (!writes.empty()) ScanWorkspace(nullptr);
    return true;
}

bool AssetDatabase::DuplicateAsset(
    std::string_view relPath,
    std::string* outNewRelPath,
    std::string* outError) {
    if (projectRoot_.empty()) {
        if (outError) *outError = "No open project root";
        return false;
    }
    const std::string normRel = realscript::text::AssetGuid::normalizeAssetPath(relPath);
    const AssetRecord* rec = FindByRelativePath(normRel);
    if (!rec) {
        if (outError) *outError = "Asset not found: " + normRel;
        return false;
    }

    const std::filesystem::path relFs = U8Path(normRel);
    const std::filesystem::path parentRel = relFs.parent_path();
    const std::string stem = ToUtf8GenericStr(relFs.stem());
    const std::string ext = ToUtf8GenericStr(relFs.extension());
    std::string candidateRel;
    std::filesystem::path candidateAbs;
    std::error_code ec;
    for (int idx = 1; idx < 1000; ++idx) {
        const std::string fileName = stem + "_Copy" + (idx == 1 ? std::string() : std::to_string(idx)) + ext;
        candidateRel = parentRel.empty() ? fileName : (ToUtf8GenericStr(parentRel) + "/" + fileName);
        candidateAbs = projectRoot_ / U8Path(candidateRel);
        if (!std::filesystem::exists(candidateAbs, ec)) break;
    }
    if (std::filesystem::exists(candidateAbs, ec)) {
        if (outError) *outError = "Could not pick unique duplicate filename";
        return false;
    }

    const auto newGuid = realscript::text::AssetGuid::fromAssetPath(candidateRel);
    if (IsTextHeaderEmbeddedKind(rec->kind)) {
        std::string text = ReadTextFile(rec->absolutePath);
        const std::string oldGuidStr = rec->guid.toString();
        const std::string newGuidStr = newGuid.toString();
        const std::size_t gp = text.find(oldGuidStr);
        if (gp != std::string::npos) {
            text.replace(gp, oldGuidStr.size(), newGuidStr);
        }
        if (!WriteTextFile(candidateAbs, text)) {
            if (outError) *outError = "Failed to write duplicate asset";
            return false;
        }
    } else {
        std::filesystem::copy_file(rec->absolutePath, candidateAbs, ec);
        if (ec) {
            if (outError) *outError = "Failed to copy asset: " + ec.message();
            return false;
        }
        std::filesystem::path sidecar = candidateAbs;
        sidecar += ".import";
        std::filesystem::path srcSidecar = rec->absolutePath;
        srcSidecar += ".import";
        std::string sidecarText;
        if (std::filesystem::exists(srcSidecar, ec)) {
            const std::string srcText = ReadTextFile(srcSidecar);
            if (!srcText.empty()) {
                bool replacedGuid = false;
                std::size_t pos = 0;
                while (pos < srcText.size()) {
                    const std::size_t nl = srcText.find('\n', pos);
                    const std::size_t lineEnd = (nl == std::string::npos) ? srcText.size() : nl;
                    std::string line = srcText.substr(pos, lineEnd - pos);
                    const bool hasCr = (!line.empty() && line.back() == '\r');
                    if (hasCr) line.pop_back();
                    if (line.rfind("guid=", 0) == 0) {
                        line = "guid=" + newGuid.toString();
                        replacedGuid = true;
                    }
                    sidecarText += line;
                    if (hasCr) sidecarText.push_back('\r');
                    if (nl != std::string::npos) sidecarText.push_back('\n');
                    pos = (nl == std::string::npos) ? srcText.size() : nl + 1u;
                }
                if (!replacedGuid) {
                    if (!sidecarText.empty() && sidecarText.back() != '\n') sidecarText.push_back('\n');
                    sidecarText += "guid=" + newGuid.toString() + "\n";
                }
            }
        }
        if (sidecarText.empty()) {
            std::string importer = "binary";
            if (rec->kind == AssetKind::Texture) importer = "texture2d";
            else if (rec->kind == AssetKind::MeshGltf) importer = "gltf2_mesh";
            else if (rec->kind == AssetKind::Audio) importer = "audio_clip";
            else if (rec->kind == AssetKind::Motion) importer = "aero_motion";
            sidecarText = "@aero-import version=1\nguid=" + newGuid.toString() + "\nimporter=" + importer + "\n";
        }
        (void)WriteTextFile(sidecar, sidecarText);
    }

    ScanWorkspace(nullptr);
    if (const auto* newRec = FindByRelativePath(candidateRel)) {
        (void)BakeAssetThumbnailToCache(newRec->guid, nullptr);
    }
    if (outNewRelPath) *outNewRelPath = candidateRel;
    return true;
}

bool AssetDatabase::DeleteAssetFile(std::string_view relPath, std::string* outError) {
    if (projectRoot_.empty()) {
        if (outError) *outError = "No open project root";
        return false;
    }
    const std::string normRel = realscript::text::AssetGuid::normalizeAssetPath(relPath);
    const AssetRecord* rec = FindByRelativePath(normRel);
    if (!rec) {
        if (outError) *outError = "Asset not found: " + normRel;
        return false;
    }
    const std::filesystem::path absTarget = rec->absolutePath;
    const realscript::text::AssetGuid guid = rec->guid;
    std::error_code ec;
    const bool removed = std::filesystem::remove(absTarget, ec);
    if (!removed) {
        if (outError) *outError = ec ? ec.message() : "Failed to remove file";
        return false;
    }
    std::filesystem::path sidecar = absTarget;
    sidecar += ".import";
    if (std::filesystem::exists(sidecar, ec)) {
        (void)std::filesystem::remove(sidecar, ec);
    }
    const std::filesystem::path thumbFile = projectRoot_ / ".aerocache" / "thumbs" / (guid.toString() + ".rgba");
    if (std::filesystem::exists(thumbFile, ec)) {
        (void)std::filesystem::remove(thumbFile, ec);
    }
    ScanWorkspace(nullptr);
    return true;
}

const AssetRecord* AssetDatabase::FindByGuid(realscript::text::AssetGuid guid) const noexcept {
    const auto it = byGuid_.find(guid);
    return it != byGuid_.end() ? &it->second : nullptr;
}

const AssetRecord* AssetDatabase::FindByRelativePath(std::string_view relPath) const noexcept {
    const std::string norm = realscript::text::AssetGuid::normalizeAssetPath(relPath);
    const auto it = pathToGuid_.find(norm);
    if (it == pathToGuid_.end()) return nullptr;
    return FindByGuid(it->second);
}

std::vector<AssetRecord> AssetDatabase::AllAssets() const {
    std::vector<AssetRecord> list;
    list.reserve(byGuid_.size());
    for (const auto& [_, rec] : byGuid_) {
        list.push_back(rec);
    }
    std::sort(list.begin(), list.end(), [](const AssetRecord& a, const AssetRecord& b) {
        return a.relativePath < b.relativePath;
    });
    return list;
}

std::vector<AssetRecord> AssetDatabase::AssetsOfKind(AssetKind kind) const {
    std::vector<AssetRecord> list;
    for (const auto& [_, rec] : byGuid_) {
        if (rec.kind == kind) list.push_back(rec);
    }
    std::sort(list.begin(), list.end(), [](const AssetRecord& a, const AssetRecord& b) {
        return a.relativePath < b.relativePath;
    });
    return list;
}

std::vector<std::string> AssetDatabase::AllFolders() const {
    std::vector<std::string> folders;
    if (projectRoot_.empty()) return folders;
    std::error_code ec;
    for (std::filesystem::recursive_directory_iterator it(projectRoot_, ec), end; it != end; it.increment(ec)) {
        if (ec) break;
        const auto& entry = *it;
        if (!entry.is_directory(ec)) continue;
        const std::string dirName = ToUtf8GenericStr(entry.path().filename());
        if (dirName == ".aerocache" || dirName == ".git" || dirName == "build" ||
            dirName == "build_aot" || dirName == "entities" || IsPublisherOutput(entry.path())) {
            it.disable_recursion_pending();
            continue;
        }
        const auto rel = std::filesystem::relative(entry.path(), projectRoot_, ec);
        if (ec) continue;
        std::string norm = realscript::text::AssetGuid::normalizeAssetPath(ToUtf8GenericStr(rel));
        if (!norm.empty() && norm != ".") {
            folders.push_back(std::move(norm));
        }
    }
    std::sort(folders.begin(), folders.end());
    folders.erase(std::unique(folders.begin(), folders.end()), folders.end());
    return folders;
}

std::vector<realscript::text::AssetGuid> AssetDatabase::GetReferencers(realscript::text::AssetGuid targetGuid) const {
    std::vector<realscript::text::AssetGuid> out;
    const auto it = reverseRefs_.find(targetGuid);
    if (it != reverseRefs_.end()) {
        out.assign(it->second.begin(), it->second.end());
    }
    return out;
}

AssetReferenceReport AssetDatabase::GetAssetReferenceReport(realscript::text::AssetGuid guid) const {
    AssetReferenceReport report{};
    report.targetGuid = guid;

    auto nodeLess = [](const AssetReferenceNode& a, const AssetReferenceNode& b) {
        if (a.relativePath != b.relativePath) return a.relativePath < b.relativePath;
        return a.guid < b.guid;
    };

    if (const auto* targetRec = FindByGuid(guid)) {
        report.targetPath = targetRec->relativePath;
        report.targetKind = targetRec->kind;
        for (const auto& depGuid : targetRec->outgoingDeps) {
            AssetReferenceNode node{};
            node.guid = depGuid;
            if (const auto* depRec = FindByGuid(depGuid)) {
                node.relativePath = depRec->relativePath;
                node.kind = depRec->kind;
            }
            report.outgoingDeps.push_back(std::move(node));
        }
    }

    for (const auto& refGuid : GetReferencers(guid)) {
        AssetReferenceNode node{};
        node.guid = refGuid;
        if (const auto* refRec = FindByGuid(refGuid)) {
            node.relativePath = refRec->relativePath;
            node.kind = refRec->kind;
        }
        report.incomingReferencers.push_back(std::move(node));
    }

    std::error_code ec;
    for (std::filesystem::directory_iterator it(projectRoot_, ec), end; it != end; it.increment(ec)) {
        if (ec) break;
        if (ToLowerStr(ToUtf8GenericStr(it->path().extension())) != ".aeroproj") continue;
        bool referenced = false;
        const bool valid = VisitBuildPaths(ReadTextFile(it->path()), [&](std::string& value) {
            if (realscript::text::AssetGuid::normalizeAssetPath(value) == report.targetPath)
                referenced = true;
            return false;
        });
        if (referenced || !valid) {
            AssetReferenceNode node{};
            node.relativePath = ToUtf8GenericStr(it->path().filename());
            report.incomingReferencers.push_back(std::move(node));
        }
    }
    if (ec) {
        AssetReferenceNode unavailable{};
        unavailable.relativePath = "Cannot verify project manifest";
        report.incomingReferencers.push_back(std::move(unavailable));
    }
    std::sort(report.outgoingDeps.begin(), report.outgoingDeps.end(), nodeLess);
    std::sort(report.incomingReferencers.begin(), report.incomingReferencers.end(), nodeLess);
    return report;
}

DeleteImpactReport AssetDatabase::AnalyzeDeleteImpact(realscript::text::AssetGuid targetGuid) const {
    DeleteImpactReport report{};
    report.targetGuid = targetGuid;
    if (const auto* targetRec = FindByGuid(targetGuid)) {
        report.targetPath = targetRec->relativePath;
    }
    for (const auto& node : GetAssetReferenceReport(targetGuid).incomingReferencers) {
        report.referencingAssetPaths.push_back(node.relativePath);
    }
    std::sort(report.referencingAssetPaths.begin(), report.referencingAssetPaths.end());
    return report;
}

AssetDatabase::~AssetDatabase() {
    StopBackgroundWatcher();
}

void AssetDatabase::StartBackgroundWatcher() {
    std::lock_guard<std::mutex> lifeLk(watcherLifecycleMutex_);
    if (projectRoot_.empty()) {
        return;
    }
    if (watcherRunning_.load() || watcherThread_.joinable()) {
        return;
    }
    watcherRunning_.store(true);
    {
        std::lock_guard<std::mutex> lk(watcherMutex_);
        watcherPendingRescan_ = false;
        pendingWatcherChanges_.clear();
    }
    const std::filesystem::path watchRoot = projectRoot_;
#ifdef _WIN32
    HANDLE stopEvt = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    watcherStopEvent_ = stopEvt;
#endif
    watcherThread_ = std::thread([this, watchRoot
#ifdef _WIN32
        , stopEvt
#endif
    ]() {
#ifdef _WIN32
        HANDLE dirHandle = CreateFileW(
            watchRoot.wstring().c_str(),
            FILE_LIST_DIRECTORY,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr,
            OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED,
            nullptr);
        OVERLAPPED ov{};
        ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        alignas(DWORD) char notifyBuf[8192]{};
        bool ioPending = false;

        while (watcherRunning_.load()) {
            if (dirHandle != INVALID_HANDLE_VALUE && ov.hEvent != nullptr) {
                if (!ioPending) {
                    ResetEvent(ov.hEvent);
                    ov.Internal = 0;
                    ov.InternalHigh = 0;
                    ov.Offset = 0;
                    ov.OffsetHigh = 0;
                    DWORD bytesRet = 0;
                    const BOOL queued = ReadDirectoryChangesW(
                        dirHandle,
                        notifyBuf,
                        sizeof(notifyBuf),
                        TRUE,
                        FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME |
                        FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE,
                        &bytesRet,
                        &ov,
                        nullptr);
                    if (queued) {
                        ioPending = true;
                    } else {
                        if (stopEvt) {
                            WaitForSingleObject(stopEvt, 120);
                        } else {
                            std::this_thread::sleep_for(std::chrono::milliseconds(120));
                        }
                        continue;
                    }
                }

                DWORD waitRes = WAIT_TIMEOUT;
                if (stopEvt != nullptr) {
                    HANDLE handles[2] = {stopEvt, ov.hEvent};
                    waitRes = WaitForMultipleObjects(2, handles, FALSE, INFINITE);
                    if (waitRes == WAIT_OBJECT_0) {
                        break;
                    }
                } else {
                    waitRes = WaitForSingleObject(ov.hEvent, 120);
                }
                const bool ioSignaled = (stopEvt != nullptr)
                    ? (waitRes == WAIT_OBJECT_0 + 1)
                    : (waitRes == WAIT_OBJECT_0);
                if (ioSignaled) {
                    DWORD bytesRet = 0;
                    const BOOL ok = GetOverlappedResult(dirHandle, &ov, &bytesRet, FALSE);
                    ioPending = false;
                    if (ok && watcherRunning_.load()) {
                        bool relevantChange = (bytesRet == 0);
                        if (bytesRet > 0) {
                            std::size_t offset = 0;
                            while (offset + offsetof(FILE_NOTIFY_INFORMATION, FileName) <= bytesRet) {
                                const auto* fni = reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(notifyBuf + offset);
                                const std::size_t maxBytes = bytesRet - (offset + offsetof(FILE_NOTIFY_INFORMATION, FileName));
                                const std::size_t safeBytes = (std::min)(static_cast<std::size_t>(fni->FileNameLength), maxBytes);
                                const std::size_t nameChars = safeBytes / sizeof(WCHAR);
                                const std::wstring_view wname(fni->FileName, nameChars);
                                auto equalsAsciiInsensitive = [](std::wstring_view a, std::wstring_view b) -> bool {
                                    if (a.size() != b.size()) return false;
                                    for (std::size_t idx = 0; idx < a.size(); ++idx) {
                                        wchar_t ca = a[idx];
                                        wchar_t cb = b[idx];
                                        if (ca >= L'A' && ca <= L'Z') ca = static_cast<wchar_t>(ca - L'A' + L'a');
                                        if (cb >= L'A' && cb <= L'Z') cb = static_cast<wchar_t>(cb - L'A' + L'a');
                                        if (ca != cb) return false;
                                    }
                                    return true;
                                };
                                auto startsWithDir = [&](std::wstring_view dir) {
                                    if (equalsAsciiInsensitive(wname, dir)) return true;
                                    if (wname.size() > dir.size() &&
                                        equalsAsciiInsensitive(wname.substr(0, dir.size()), dir)) {
                                        const wchar_t sep = wname[dir.size()];
                                        return sep == L'\\' || sep == L'/';
                                    }
                                    return false;
                                };
                                if (!startsWithDir(L".aerocache") &&
                                    !startsWithDir(L".git") &&
                                    !startsWithDir(L"build") &&
                                    !startsWithDir(L"build_aot") &&
                                    !startsWithDir(L"entities")) {
                                    relevantChange = true;
                                    break;
                                }
                                if (fni->NextEntryOffset == 0) {
                                    break;
                                }
                                offset += fni->NextEntryOffset;
                            }
                        }
                        if (relevantChange) {
                            std::lock_guard<std::mutex> lk(watcherMutex_);
                            watcherPendingRescan_ = true;
                        }
                    }
                } else if (waitRes == WAIT_TIMEOUT) {
                    // Keep waiting on the same pending OVERLAPPED I/O without re-issuing ReadDirectoryChangesW.
                } else {
                    if (ioPending) {
                        CancelIo(dirHandle);
                        DWORD cancelBytes = 0;
                        GetOverlappedResult(dirHandle, &ov, &cancelBytes, TRUE);
                        ioPending = false;
                    }
                    if (stopEvt) {
                        WaitForSingleObject(stopEvt, 120);
                    } else {
                        std::this_thread::sleep_for(std::chrono::milliseconds(120));
                    }
                }
            } else {
                if (stopEvt) {
                    WaitForSingleObject(stopEvt, 120);
                } else {
                    std::this_thread::sleep_for(std::chrono::milliseconds(120));
                }
            }
        }
        if (ioPending && dirHandle != INVALID_HANDLE_VALUE) {
            CancelIo(dirHandle);
            DWORD cancelBytes = 0;
            GetOverlappedResult(dirHandle, &ov, &cancelBytes, TRUE);
            ioPending = false;
        }
        if (ov.hEvent != nullptr) {
            CloseHandle(ov.hEvent);
        }
        if (dirHandle != INVALID_HANDLE_VALUE) {
            CloseHandle(dirHandle);
        }
#else
        while (watcherRunning_.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
            if (watcherRunning_.load()) {
                std::lock_guard<std::mutex> lk(watcherMutex_);
                watcherPendingRescan_ = true;
            }
        }
#endif
    });
}

void AssetDatabase::StopBackgroundWatcher() noexcept {
    std::lock_guard<std::mutex> lifeLk(watcherLifecycleMutex_);
    watcherRunning_.store(false);
#ifdef _WIN32
    if (watcherStopEvent_ != nullptr) {
        SetEvent(static_cast<HANDLE>(watcherStopEvent_));
    }
#endif
    if (watcherThread_.joinable()) {
        watcherThread_.join();
    }
#ifdef _WIN32
    if (watcherStopEvent_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(watcherStopEvent_));
        watcherStopEvent_ = nullptr;
    }
#endif
}

std::vector<realscript::text::AssetGuid> AssetDatabase::ConsumeBackgroundChangedAssets() {
    bool needRescan = false;
    std::vector<realscript::text::AssetGuid> out;
    {
        std::lock_guard<std::mutex> lk(watcherMutex_);
        needRescan = watcherPendingRescan_;
        watcherPendingRescan_ = false;
        out = std::move(pendingWatcherChanges_);
        pendingWatcherChanges_.clear();
    }
    if (needRescan && !projectRoot_.empty()) {
        std::vector<realscript::text::AssetGuid> mods;
        ScanWorkspace(&mods);
        for (const auto& g : mods) {
            if (std::find(out.begin(), out.end(), g) == out.end()) {
                out.push_back(g);
            }
        }
    }
    return out;
}

bool AssetDatabase::BakeAssetThumbnailToCache(
    realscript::text::AssetGuid guid,
    std::filesystem::path* outCacheFile) {
    const AssetRecord* rec = FindByGuid(guid);
    if (!rec || projectRoot_.empty()) return false;

    const std::filesystem::path cacheDir = projectRoot_ / ".aerocache" / "thumbs";
    std::error_code ec;
    std::filesystem::create_directories(cacheDir, ec);
    const std::filesystem::path thumbFile = cacheDir / (guid.toString() + ".rgba");
    const std::uintmax_t expectedBytes = static_cast<std::uintmax_t>(kThumbHeaderBytes + kThumbDim * kThumbDim * 4u);
    if (std::filesystem::is_regular_file(thumbFile, ec) && !ec &&
        std::filesystem::file_size(thumbFile, ec) == expectedBytes && !ec) {
        if (outCacheFile) *outCacheFile = thumbFile;
        return true;
    }

    std::uint32_t width = 0u, height = 0u;
    std::vector<std::uint8_t> rgba;
    if (!GenerateAssetThumbnailRgba(guid, width, height, rgba)) return false;

    // Keep the existing explicit on-disk file format.
    const std::uint32_t header[] = {kThumbMagic, width, height, 4u};
    std::ofstream out(thumbFile, std::ios::binary);
    if (!out.is_open()) return false;
    out.write(reinterpret_cast<const char*>(header), sizeof(header));
    out.write(reinterpret_cast<const char*>(rgba.data()), static_cast<std::streamsize>(rgba.size()));
    if (outCacheFile) *outCacheFile = thumbFile;
    return out.good();
}

bool AssetDatabase::GenerateAssetThumbnailRgba(
    realscript::text::AssetGuid guid,
    std::uint32_t& outW,
    std::uint32_t& outH,
    std::vector<std::uint8_t>& outRgba) const {
    outW = outH = 0u;
    outRgba.clear();
    const AssetRecord* rec = FindByGuid(guid);
    if (!rec) return false;
    outRgba.resize(static_cast<std::size_t>(kThumbDim) * kThumbDim * 4u);

    std::uint8_t baseR = 80, baseG = 90, baseB = 110;
    BaseColorForKind(rec->kind, baseR, baseG, baseB);
    const int guidTint = static_cast<int>((guid.low ^ (guid.high >> 16u)) & 0x1Fu) - 16;

    auto clampU8 = [](int v) -> std::uint8_t {
        return static_cast<std::uint8_t>(std::clamp(v, 0, 255));
    };

    for (std::uint32_t y = 0; y < kThumbDim; ++y) {
        const int grad = static_cast<int>(y) / 3 - 10;
        for (std::uint32_t x = 0; x < kThumbDim; ++x) {
            const std::size_t off = (static_cast<std::size_t>(y) * kThumbDim + x) * 4u;
            const bool outerBorder = (x == 0 || x == kThumbDim - 1u || y == 0 || y == kThumbDim - 1u);
            const bool innerBorder = (x == 1 || x == kThumbDim - 2u || y == 1 || y == kThumbDim - 2u);
            const bool glyph = IsGlyphPixel(rec->kind, x, y);

            if (outerBorder) {
                outRgba[off + 0u] = 28u;
                outRgba[off + 1u] = 32u;
                outRgba[off + 2u] = 40u;
                outRgba[off + 3u] = 255u;
            } else if (innerBorder) {
                outRgba[off + 0u] = clampU8(static_cast<int>(baseR) + 45);
                outRgba[off + 1u] = clampU8(static_cast<int>(baseG) + 45);
                outRgba[off + 2u] = clampU8(static_cast<int>(baseB) + 45);
                outRgba[off + 3u] = 255u;
            } else if (glyph) {
                // Soft directional shading for Material sphere, crisp bright emblem for other asset kinds
                int light = 0;
                if (rec->kind == AssetKind::Material) {
                    const float nx = (static_cast<float>(x) - 32.0f) / 16.0f;
                    const float ny = (static_cast<float>(y) - 32.0f) / 16.0f;
                    const float nz = std::sqrt(std::max(0.0f, 1.0f - nx * nx - ny * ny));
                    const float ndotl = std::max(0.15f, -0.45f * nx - 0.55f * ny + 0.70f * nz);
                    light = static_cast<int>((ndotl - 0.5f) * 140.0f);
                } else {
                    light = 75;
                }
                outRgba[off + 0u] = clampU8(static_cast<int>(baseR) + light + 20);
                outRgba[off + 1u] = clampU8(static_cast<int>(baseG) + light + 20);
                outRgba[off + 2u] = clampU8(static_cast<int>(baseB) + light + 20);
                outRgba[off + 3u] = 255u;
            } else {
                outRgba[off + 0u] = clampU8(static_cast<int>(baseR) / 2 + guidTint - grad);
                outRgba[off + 1u] = clampU8(static_cast<int>(baseG) / 2 + guidTint - grad);
                outRgba[off + 2u] = clampU8(static_cast<int>(baseB) / 2 + guidTint - grad);
                outRgba[off + 3u] = 255u;
            }
        }
    }

    outW = outH = kThumbDim;
    return true;
}

bool AssetDatabase::LoadThumbnailRgba(
    realscript::text::AssetGuid guid,
    std::uint32_t& outW,
    std::uint32_t& outH,
    std::vector<std::uint8_t>& outRgba) const {
    outW = 0;
    outH = 0;
    outRgba.clear();
    if (!guid.valid() || projectRoot_.empty()) return false;

    const std::filesystem::path thumbFile = projectRoot_ / ".aerocache" / "thumbs" / (guid.toString() + ".rgba");
    std::ifstream in(thumbFile, std::ios::binary);
    if (!in.is_open()) return false;

    std::uint32_t header[4]{};
    in.read(reinterpret_cast<char*>(header), sizeof(header));
    if (!in.good()) return false;
    if (header[0] != kThumbMagic || header[1] == 0u || header[2] == 0u || header[1] > 1024u || header[2] > 1024u) {
        return false;
    }

    const std::size_t expectedBytes = static_cast<std::size_t>(header[1]) * static_cast<std::size_t>(header[2]) * 4u;
    std::vector<std::uint8_t> pixels(expectedBytes);
    in.read(reinterpret_cast<char*>(pixels.data()), static_cast<std::streamsize>(expectedBytes));
    if (static_cast<std::size_t>(in.gcount()) != expectedBytes) {
        return false;
    }

    outW = header[1];
    outH = header[2];
    outRgba = std::move(pixels);
    return true;
}

bool AssetDatabase::EnterDocumentIsolation(
    std::string currentMainDocText,
    realscript::text::AssetGuid targetGuid,
    std::string& outIsolatedDocText,
    std::string* outError) {
    if (isolationActive_) {
        if (outError) *outError = "Already in Document Isolation Mode";
        return false;
    }
    const AssetRecord* rec = FindByGuid(targetGuid);
    if (!rec) {
        if (outError) *outError = "Target asset not found for isolation";
        return false;
    }
    outIsolatedDocText = ReadTextFile(rec->absolutePath);
    if (outIsolatedDocText.empty()) {
        if (outError) *outError = "Failed to load isolated asset text";
        return false;
    }
    savedMainSceneText_ = std::move(currentMainDocText);
    isolationActive_ = true;
    isolatedPrefabGuid_ = targetGuid;
    return true;
}

bool AssetDatabase::ExitDocumentIsolation(
    std::string_view editedIsolatedDocText,
    bool saveChanges,
    std::string& outRestoredMainDocText,
    std::string* outError) {
    if (!isolationActive_) return false;
    if (saveChanges) {
        if (const AssetRecord* rec = FindByGuid(isolatedPrefabGuid_)) {
            if (!WriteTextFile(rec->absolutePath, editedIsolatedDocText)) {
                if (outError) *outError = "Failed to save isolated asset changes";
                return false;
            }
        }
    }
    outRestoredMainDocText = std::move(savedMainSceneText_);
    savedMainSceneText_.clear();
    isolationActive_ = false;
    isolatedPrefabGuid_ = {};
    return true;
}

} // namespace aero_studio
