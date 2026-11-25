#include "aero_studio/assets/AssetDatabase.hpp"

#include "aero_engine/anim/Sequencer.hpp"
#include "aero_studio/lang/LanguageWorkbenchBridge.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#endif

namespace aero_studio {

namespace {

constexpr std::uint32_t kThumbMagic = 0x4D485441u; // "ATHM"
constexpr std::uint32_t kThumbDim = 64u;
constexpr std::size_t kThumbHeaderBytes = 16u;

[[nodiscard]] std::string ReadTextFile(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in.is_open()) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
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

[[nodiscard]] std::string ToLowerStr(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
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
    case AssetKind::Folder:     r = 188; g = 158; b = 78;  break;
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
    if (ext == ".ascene") return AssetKind::Scene;
    if (ext == ".rs") return AssetKind::RealScript;
    if (ext == ".xaml" || ext == ".axaml") return AssetKind::Xaml;
    if (ext == ".agraph") return AssetKind::StateGraph;
    if (ext == ".png" || ext == ".jpg" || ext == ".jpeg") return AssetKind::Texture;
    if (ext == ".glb" || ext == ".gltf") return AssetKind::MeshGltf;
    if (ext == ".wav" || ext == ".ogg") return AssetKind::Audio;
    if (ext == ".adata") return AssetKind::Data;
    if (ext == ".amat") return AssetKind::Material;
    if (ext == ".aseq") return AssetKind::Sequencer;
    return AssetKind::Unknown;
}

bool AssetDatabase::IsTextHeaderEmbeddedKind(AssetKind kind) noexcept {
    return kind == AssetKind::Scene || kind == AssetKind::RealScript ||
           kind == AssetKind::Xaml || kind == AssetKind::StateGraph ||
           kind == AssetKind::Data || kind == AssetKind::Material ||
           kind == AssetKind::Sequencer;
}

bool AssetDatabase::OpenProjectRoot(const std::filesystem::path& projectRoot, std::string* outError) {
    StopBackgroundWatcher();
    std::error_code ec;
    if (!std::filesystem::exists(projectRoot, ec)) {
        std::filesystem::create_directories(projectRoot, ec);
    }
    if (!std::filesystem::is_directory(projectRoot, ec)) {
        if (outError) *outError = "Project root is not a valid directory: " + projectRoot.string();
        return false;
    }
    projectRoot_ = std::filesystem::weakly_canonical(projectRoot, ec);
    byGuid_.clear();
    pathToGuid_.clear();
    reverseRefs_.clear();
    sceneCache_.clear();
    ScanWorkspace(nullptr);
    return true;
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
    if (normRel.empty() || normRel.find("..") != std::string::npos) {
        if (outErr) *outErr = "Invalid relative asset path: " + std::string(relPath);
        return false;
    }

    std::error_code ec;
    if (kind == AssetKind::Folder) {
        const std::filesystem::path dirAbs = projectRoot_ / normRel;
        std::filesystem::create_directories(dirAbs, ec);
        if (ec || !std::filesystem::is_directory(dirAbs, ec)) {
            if (outErr) *outErr = "Failed to create folder: " + dirAbs.string();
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

    std::filesystem::path relFs(normRel);
    const std::string curExt = ToLowerStr(relFs.extension().string());
    if (curExt.empty() || ClassifyExtension(curExt) != kind) {
        normRel += requiredExt;
        relFs = std::filesystem::path(normRel);
    }

    const std::filesystem::path absPath = projectRoot_ / relFs;
    if (std::filesystem::exists(absPath, ec)) {
        if (outErr) *outErr = "Asset already exists: " + normRel;
        return false;
    }

    const auto guid = realscript::text::AssetGuid::fromAssetPath(normRel);
    const std::string stem = relFs.stem().string();
    const std::string classId = SanitizeIdentifier(stem, "NewAsset");
    const std::string tplLower = ToLowerStr(std::string(templateName));

    std::string content;
    switch (kind) {
    case AssetKind::Scene: {
        aero_engine::SceneDocument doc;
        doc.SetGuid(guid);
        doc.SetSceneName(stem.empty() ? "NewScene" : stem);
        if (tplLower == "2d") {
            auto& cam = doc.CreateEntity("MainCamera2D");
            aero_engine::CameraComponent cc{};
            cc.projection = aero_engine::CameraProjectionKind::Orthographic2D;
            cc.isPrimary = true;
            cam.camera = cc;
            auto& hero = doc.CreateEntity("SpriteHero");
            hero.sprite2D.emplace();
        } else if (tplLower == "3d") {
            auto& cam = doc.CreateEntity("MainCamera3D");
            cam.localTransform.position = {0.0f, 3.0f, 8.0f};
            cam.camera.emplace();
            auto& sun = doc.CreateEntity("DirectionalLight");
            sun.localTransform.rotationEulerDeg = {-45.0f, 35.0f, 0.0f};
            sun.dirLight3D.emplace();
            auto& cube = doc.CreateEntity("StarterCube");
            cube.mesh3D.emplace();
        } else {
            doc.CreateEntity("Root");
        }
        content = doc.SerializeToText();
        break;
    }
    case AssetKind::RealScript: {
        content = "// @aero-asset guid=" + guid.toString() + "\n";
        if (tplLower == "tool") {
            content +=
                "module Tools;\n"
                "import Aero.Engine;\n\n"
                "[ExecuteInEditMode]\n"
                "public class " + classId + " {\n"
                "    public void OnEditorUpdate(double dt) {\n"
                "    }\n"
                "}\n";
        } else if (tplLower == "plugin") {
            content +=
                "module Plugins;\n"
                "import Aero.Engine;\n\n"
                "public class " + classId + " {\n"
                "    [MenuItem(path = \"Tools/" + classId + "\")]\n"
                "    public static void RunAction() {\n"
                "        Log(\"" + classId + " executed\");\n"
                "    }\n"
                "}\n";
        } else {
            content +=
                "module Game;\n"
                "import Aero.Engine;\n\n"
                "public class " + classId + " {\n"
                "    public double Speed = 4.0;\n\n"
                "    public void OnStart() {\n"
                "    }\n\n"
                "    public void OnUpdate(double dt) {\n"
                "    }\n"
                "}\n";
        }
        break;
    }
    case AssetKind::StateGraph: {
        if (tplLower == "shader") {
            ShaderGraphDocument sg;
            sg.guid = guid;
            sg.materialName = classId;
            sg.nodes.push_back({"base_color", ShaderNodeOp::ColorConst, {0.80f, 0.85f, 0.92f, 1.0f}, "", "", ""});
            sg.nodes.push_back({"rough", ShaderNodeOp::FloatConst, {0.45f, 0.0f, 0.0f, 0.0f}, "", "", ""});
            sg.nodes.push_back({"master", ShaderNodeOp::PbrMaster, {0.0f, 0.0f, 0.0f, 0.0f}, "base_color", "rough", ""});
            content = sg.SerializeToText();
        } else if (tplLower == "bt") {
            BehaviorTreeDocument bt;
            bt.guid = guid;
            bt.moduleName = "Game.AI";
            bt.className = classId;
            bt.rootNodeId = "root";
            bt.nodes.push_back({"root", BtNodeKind::Sequence, "", {"act_idle"}, 40.0f, 40.0f});
            bt.nodes.push_back({"act_idle", BtNodeKind::Action, "Idle", {}, 40.0f, 140.0f});
            content = bt.SerializeToText();
        } else {
            StateGraphDocument fsm;
            fsm.guid = guid;
            fsm.moduleName = "Game.AI";
            fsm.className = classId;
            fsm.states.push_back({"Idle", "Idle", 40.0f, 40.0f, true, "", ""});
            fsm.states.push_back({"Active", "Active", 240.0f, 40.0f, false, "", ""});
            fsm.transitions.push_back({"Idle", "Active", "Activate"});
            content = fsm.SerializeToText();
        }
        break;
    }
    case AssetKind::Sequencer: {
        aero_engine::SequencerClip clip;
        clip.SetGuid(guid);
        clip.SetName(stem.empty() ? "NewSequence" : stem);
        clip.SetDuration(2.0);
        clip.SetLooping(tplLower == "loop");
        content = clip.SerializeToText();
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
    default:
        if (outErr) *outErr = "Unsupported AssetKind";
        return false;
    }

    if (!WriteTextFile(absPath, content)) {
        if (outErr) *outErr = "Failed to write starter asset file: " + absPath.string();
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
    const std::string content = ReadTextFile(absPath);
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
    }

    const auto generated = realscript::text::AssetGuid::fromAssetPath(normRelPath);
    std::string importer = "raw";
    if (kind == AssetKind::Texture) importer = "texture2d";
    else if (kind == AssetKind::MeshGltf) importer = "gltf2_mesh";
    else if (kind == AssetKind::Audio) importer = "audio_clip";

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

std::size_t AssetDatabase::ScanWorkspace(std::vector<realscript::text::AssetGuid>* outModifiedAssets) {
    if (outModifiedAssets) outModifiedAssets->clear();
    if (projectRoot_.empty()) return 0;

    std::error_code ec;
    std::unordered_map<realscript::text::AssetGuid, AssetRecord> nextByGuid;
    std::unordered_map<std::string, realscript::text::AssetGuid> nextPathToGuid;

    for (std::filesystem::recursive_directory_iterator it(projectRoot_, ec), end; it != end; it.increment(ec)) {
        if (ec) break;
        const auto& entry = *it;
        if (entry.is_directory(ec)) {
            const std::string dirName = entry.path().filename().string();
            if (dirName == ".aerocache" || dirName == ".git" || dirName == "build" || dirName == "entities") {
                it.disable_recursion_pending();
            }
            continue;
        }
        if (!entry.is_regular_file(ec)) continue;

        const std::string ext = ToLowerStr(entry.path().extension().string());
        if (ext == ".import" || ext == ".aent") continue;

        const AssetKind kind = ClassifyExtension(ext);
        if (kind == AssetKind::Unknown) continue;

        const std::filesystem::path rel = std::filesystem::relative(entry.path(), projectRoot_, ec);
        const std::string normRel = realscript::text::AssetGuid::normalizeAssetPath(rel.generic_string());

        const std::int64_t writeTicks = entry.last_write_time(ec).time_since_epoch().count();
        const realscript::text::AssetGuid guid = IsTextHeaderEmbeddedKind(kind)
            ? EnsureTextAssetGuid(entry.path(), normRel, kind)
            : EnsureSidecarImportGuid(entry.path(), normRel, kind);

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
            InvalidateSceneCache(guid);
        }

        nextPathToGuid[normRel] = guid;
        nextByGuid[guid] = std::move(rec);
    }

    byGuid_ = std::move(nextByGuid);
    pathToGuid_ = std::move(nextPathToGuid);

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
    const std::string normOld = realscript::text::AssetGuid::normalizeAssetPath(oldRelPath);
    const std::string normNew = realscript::text::AssetGuid::normalizeAssetPath(newRelPath);
    const AssetRecord* rec = FindByRelativePath(normOld);
    if (!rec) {
        if (outError) *outError = "Asset not found: " + normOld;
        return false;
    }

    const std::filesystem::path srcAbs = rec->absolutePath;
    const std::filesystem::path dstAbs = projectRoot_ / normNew;
    std::error_code ec;
    if (dstAbs.has_parent_path()) {
        std::filesystem::create_directories(dstAbs.parent_path(), ec);
    }
    std::filesystem::rename(srcAbs, dstAbs, ec);
    if (ec) {
        if (outError) *outError = "Failed to rename asset file: " + ec.message();
        return false;
    }

    // Move .import sidecar alongside binary assets so GUID remains 100% unchanged!
    std::filesystem::path oldSidecar = srcAbs;
    oldSidecar += ".import";
    if (std::filesystem::exists(oldSidecar, ec)) {
        std::filesystem::path newSidecar = dstAbs;
        newSidecar += ".import";
        std::filesystem::rename(oldSidecar, newSidecar, ec);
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
    for (const auto& refGuid : GetReferencers(targetGuid)) {
        if (const auto* refRec = FindByGuid(refGuid)) {
            report.referencingAssetPaths.push_back(refRec->relativePath);
        }
    }
    std::sort(report.referencingAssetPaths.begin(), report.referencingAssetPaths.end());
    return report;
}

const aero_engine::SceneDocument* AssetDatabase::GetOrLoadSceneAsset(realscript::text::AssetGuid guid) {
    if (!guid.valid()) return nullptr;
    const auto cachedIt = sceneCache_.find(guid);
    if (cachedIt != sceneCache_.end()) {
        return cachedIt->second.get();
    }
    const AssetRecord* rec = FindByGuid(guid);
    if (!rec || rec->kind != AssetKind::Scene) return nullptr;

    auto doc = std::make_unique<aero_engine::SceneDocument>();
    if (!doc->LoadFromFile(rec->absolutePath, nullptr)) {
        return nullptr;
    }
    const aero_engine::SceneDocument* ptr = doc.get();
    sceneCache_[guid] = std::move(doc);
    return ptr;
}

void AssetDatabase::InvalidateSceneCache(realscript::text::AssetGuid guid) {
    sceneCache_.erase(guid);
}

aero_engine::PrefabResolverFn AssetDatabase::MakePrefabResolver() {
    auto thunk = [](void* ud, const realscript::text::AssetGuid& guid, std::string_view fallbackPath) -> const aero_engine::SceneDocument* {
        auto* self = static_cast<AssetDatabase*>(ud);
        if (guid.valid()) {
            if (const auto* byId = self->GetOrLoadSceneAsset(guid)) {
                return byId;
            }
        }
        if (!fallbackPath.empty()) {
            if (const auto* rec = self->FindByRelativePath(fallbackPath)) {
                return self->GetOrLoadSceneAsset(rec->guid);
            }
        }
        return nullptr;
    };
    return aero_engine::PrefabResolver(thunk, this);
}

AssetDatabase::~AssetDatabase() {
    StopBackgroundWatcher();
}

void AssetDatabase::StartBackgroundWatcher() {
    if (watcherRunning_.exchange(true) || projectRoot_.empty()) {
        return;
    }
    watcherThread_ = std::thread([this]() {
#ifdef _WIN32
        HANDLE dirHandle = CreateFileW(
            projectRoot_.wstring().c_str(),
            FILE_LIST_DIRECTORY,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
            nullptr,
            OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED,
            nullptr);
        OVERLAPPED ov{};
        ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        alignas(DWORD) char notifyBuf[4096];

        while (watcherRunning_.load()) {
            if (dirHandle != INVALID_HANDLE_VALUE && ov.hEvent != nullptr) {
                ResetEvent(ov.hEvent);
                DWORD bytesRet = 0;
                const BOOL queued = ReadDirectoryChangesW(
                    dirHandle,
                    notifyBuf,
                    sizeof(notifyBuf),
                    TRUE,
                    FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE,
                    &bytesRet,
                    &ov,
                    nullptr);
                if (queued) {
                    const DWORD waitRes = WaitForSingleObject(ov.hEvent, 120);
                    if (waitRes == WAIT_OBJECT_0 && watcherRunning_.load()) {
                        std::lock_guard<std::mutex> lk(watcherMutex_);
                        std::vector<realscript::text::AssetGuid> mods;
                        ScanWorkspace(&mods);
                        for (const auto& g : mods) {
                            pendingWatcherChanges_.push_back(g);
                        }
                    }
                } else {
                    std::this_thread::sleep_for(std::chrono::milliseconds(120));
                }
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(120));
            }
        }
        if (ov.hEvent != nullptr) {
            CancelIo(dirHandle);
            CloseHandle(ov.hEvent);
        }
        if (dirHandle != INVALID_HANDLE_VALUE) {
            CloseHandle(dirHandle);
        }
#else
        while (watcherRunning_.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
            std::lock_guard<std::mutex> lk(watcherMutex_);
            std::vector<realscript::text::AssetGuid> mods;
            ScanWorkspace(&mods);
            for (const auto& g : mods) pendingWatcherChanges_.push_back(g);
        }
#endif
    });
}

void AssetDatabase::StopBackgroundWatcher() noexcept {
    if (!watcherRunning_.exchange(false)) return;
    if (watcherThread_.joinable()) {
        watcherThread_.join();
    }
}

std::vector<realscript::text::AssetGuid> AssetDatabase::ConsumeBackgroundChangedAssets() {
    std::lock_guard<std::mutex> lk(watcherMutex_);
    std::vector<realscript::text::AssetGuid> out = std::move(pendingWatcherChanges_);
    pendingWatcherChanges_.clear();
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

    // Deterministic 64x64 RGBA preview: 16-byte header ("ATHM", w, h, channels=4) + 64*64*4 RGBA bytes
    std::vector<std::uint8_t> headerAndPixels(kThumbHeaderBytes + kThumbDim * kThumbDim * 4u, 0u);
    const std::uint32_t channels = 4u;
    std::memcpy(headerAndPixels.data() + 0u, &kThumbMagic, 4u);
    std::memcpy(headerAndPixels.data() + 4u, &kThumbDim, 4u);
    std::memcpy(headerAndPixels.data() + 8u, &kThumbDim, 4u);
    std::memcpy(headerAndPixels.data() + 12u, &channels, 4u);

    std::uint8_t baseR = 80, baseG = 90, baseB = 110;
    BaseColorForKind(rec->kind, baseR, baseG, baseB);
    const int guidTint = static_cast<int>((guid.low ^ (guid.high >> 16u)) & 0x1Fu) - 16;

    auto clampU8 = [](int v) -> std::uint8_t {
        return static_cast<std::uint8_t>(std::clamp(v, 0, 255));
    };

    for (std::uint32_t y = 0; y < kThumbDim; ++y) {
        const int grad = static_cast<int>(y) / 3 - 10;
        for (std::uint32_t x = 0; x < kThumbDim; ++x) {
            const std::size_t off = kThumbHeaderBytes + (static_cast<std::size_t>(y) * kThumbDim + x) * 4u;
            const bool outerBorder = (x == 0 || x == kThumbDim - 1u || y == 0 || y == kThumbDim - 1u);
            const bool innerBorder = (x == 1 || x == kThumbDim - 2u || y == 1 || y == kThumbDim - 2u);
            const bool glyph = IsGlyphPixel(rec->kind, x, y);

            if (outerBorder) {
                headerAndPixels[off + 0u] = 28u;
                headerAndPixels[off + 1u] = 32u;
                headerAndPixels[off + 2u] = 40u;
                headerAndPixels[off + 3u] = 255u;
            } else if (innerBorder) {
                headerAndPixels[off + 0u] = clampU8(static_cast<int>(baseR) + 45);
                headerAndPixels[off + 1u] = clampU8(static_cast<int>(baseG) + 45);
                headerAndPixels[off + 2u] = clampU8(static_cast<int>(baseB) + 45);
                headerAndPixels[off + 3u] = 255u;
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
                headerAndPixels[off + 0u] = clampU8(static_cast<int>(baseR) + light + 20);
                headerAndPixels[off + 1u] = clampU8(static_cast<int>(baseG) + light + 20);
                headerAndPixels[off + 2u] = clampU8(static_cast<int>(baseB) + light + 20);
                headerAndPixels[off + 3u] = 255u;
            } else {
                headerAndPixels[off + 0u] = clampU8(static_cast<int>(baseR) / 2 + guidTint - grad);
                headerAndPixels[off + 1u] = clampU8(static_cast<int>(baseG) / 2 + guidTint - grad);
                headerAndPixels[off + 2u] = clampU8(static_cast<int>(baseB) / 2 + guidTint - grad);
                headerAndPixels[off + 3u] = 255u;
            }
        }
    }

    std::ofstream out(thumbFile, std::ios::binary);
    if (!out.is_open()) return false;
    out.write(reinterpret_cast<const char*>(headerAndPixels.data()), static_cast<std::streamsize>(headerAndPixels.size()));
    if (outCacheFile) *outCacheFile = thumbFile;
    return out.good();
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

bool AssetDatabase::EnterPrefabIsolation(
    aero_engine::SceneDocument& activeEditorDoc,
    realscript::text::AssetGuid prefabGuid,
    std::string* outError) {
    if (isolationActive_) {
        if (outError) *outError = "Already in Prefab Isolation Mode";
        return false;
    }
    const AssetRecord* pfRec = FindByGuid(prefabGuid);
    if (!pfRec || pfRec->kind != AssetKind::Scene) {
        if (outError) *outError = "Target prefab asset not found";
        return false;
    }
    savedMainSceneText_ = activeEditorDoc.SerializeToText();
    if (!activeEditorDoc.LoadFromFile(pfRec->absolutePath, outError)) {
        savedMainSceneText_.clear();
        return false;
    }
    isolationActive_ = true;
    isolatedPrefabGuid_ = prefabGuid;
    return true;
}

bool AssetDatabase::ExitPrefabIsolation(
    aero_engine::SceneDocument& activeEditorDoc,
    bool savePrefabChanges,
    std::string* outError) {
    if (!isolationActive_) return false;
    if (savePrefabChanges) {
        if (const AssetRecord* pfRec = FindByGuid(isolatedPrefabGuid_)) {
            if (!activeEditorDoc.SaveToFile(pfRec->absolutePath, outError)) {
                return false;
            }
            InvalidateSceneCache(isolatedPrefabGuid_);
        }
    }
    const bool restored = activeEditorDoc.ParseFromText(savedMainSceneText_, outError);
    savedMainSceneText_.clear();
    isolationActive_ = false;
    isolatedPrefabGuid_ = {};
    return restored;
}

} // namespace aero_studio
