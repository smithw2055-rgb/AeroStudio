#include "aero_studio/assets/AssetDatabase.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>

namespace aero_studio {

namespace {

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

[[nodiscard]] std::string ToLowerExt(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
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
    return AssetKind::Unknown;
}

bool AssetDatabase::IsTextHeaderEmbeddedKind(AssetKind kind) noexcept {
    return kind == AssetKind::Scene || kind == AssetKind::RealScript ||
           kind == AssetKind::Xaml || kind == AssetKind::StateGraph ||
           kind == AssetKind::Data;
}

bool AssetDatabase::OpenProjectRoot(const std::filesystem::path& projectRoot, std::string* outError) {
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
    if (record.kind != AssetKind::Scene) return;

    const std::string text = ReadTextFile(record.absolutePath);
    // Scan any 36-char UUID following `guid=` or `guid(` inside .ascene
    for (std::size_t i = 0; i + 41u <= text.size(); ++i) {
        if ((text.compare(i, 5u, "guid=") == 0 || text.compare(i, 5u, "guid(") == 0)) {
            const std::string_view candidate(text.data() + i + 5u, 36u);
            if (auto depGuid = realscript::text::AssetGuid::parse(candidate)) {
                if (depGuid->valid() && *depGuid != record.guid) {
                    record.outgoingDeps.insert(*depGuid);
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

        const std::string ext = ToLowerExt(entry.path().extension().string());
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

} // namespace aero_studio
