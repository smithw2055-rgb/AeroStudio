#include "aero_studio/core/ProjectValidator.hpp"

#include "aero/compiler/XamlDom.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <sstream>
#include <unordered_set>

namespace aero_studio {

namespace {

std::string ReadTextFile(const std::filesystem::path& p) {
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open()) return {};
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

std::string ToLowerAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string NormalizeRel(std::string_view p) {
    return realscript::text::AssetGuid::normalizeAssetPath(p);
}

std::string ToUtf8GenericStr(const std::filesystem::path& p) {
    const auto u8 = p.generic_u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

std::filesystem::path U8Path(std::string_view utf8) {
    return std::filesystem::u8path(utf8.begin(), utf8.end());
}

std::string FindRelinkCandidateByFilename(
    const AssetDatabase& assetDb,
    AssetKind expectedKind,
    std::string_view brokenPath) {
    if (brokenPath.empty()) return {};
    const std::string targetFile = ToUtf8GenericStr(U8Path(NormalizeRel(brokenPath)).filename());
    if (targetFile.empty()) return {};
    const std::string targetLower = ToLowerAscii(targetFile);

    const auto candidates = (expectedKind == AssetKind::Unknown)
        ? assetDb.AllAssets()
        : assetDb.AssetsOfKind(expectedKind);

    for (const auto& rec : candidates) {
        if (ToUtf8GenericStr(U8Path(rec.relativePath).filename()) == targetFile) {
            return rec.relativePath;
        }
    }
    for (const auto& rec : candidates) {
        if (ToLowerAscii(ToUtf8GenericStr(U8Path(rec.relativePath).filename())) == targetLower) {
            return rec.relativePath;
        }
    }
    return {};
}

} // namespace

const ValidationIssue* ValidationReport::FindById(std::string_view id) const noexcept {
    for (const auto& issue : issues) {
        if (issue.id == id) return &issue;
    }
    return nullptr;
}

ValidationReport ProjectValidator::Validate(
    const AssetDatabase& assetDb,
    const ProjectSettings& settings,
    const bridge::ISchemaDocumentHost* activeSchemaDoc,
    const std::filesystem::path& activeDocPath,
    const bridge::IRuntimeSessionBridge* runtimeBridge) const {
    (void)runtimeBridge;
    const auto t0 = std::chrono::steady_clock::now();
    ValidationReport report{};
    std::size_t nextId = 1u;

    auto pushIssue = [&](ValidationIssue issue) {
        issue.id = "issue_" + std::to_string(nextId++);
        if (issue.severity == ValidationSeverity::Error) ++report.errorCount;
        else if (issue.severity == ValidationSeverity::Warning) ++report.warningCount;
        else ++report.infoCount;
        report.issues.push_back(std::move(issue));
    };

    // 1. Validate project.aeroproj startup XAML or startup Scene
    if (!assetDb.ProjectRoot().empty()) {
        const auto xamls = assetDb.AssetsOfKind(AssetKind::Xaml);
        const auto scenes = assetDb.AssetsOfKind(AssetKind::Scene);

        const bool hasValidXaml = !settings.startupXamlPath.empty() &&
            assetDb.FindByRelativePath(settings.startupXamlPath) != nullptr;
        const bool hasValidScene = !settings.startupScenePath.empty() &&
            assetDb.FindByRelativePath(settings.startupScenePath) != nullptr;

        const bool missingExplicitXaml = !settings.startupXamlPath.empty() && !hasValidXaml;
        const bool missingExplicitScene = !settings.startupScenePath.empty() && !hasValidScene;

        if (missingExplicitXaml) {
            const std::string candidate = !xamls.empty() ? xamls.front().relativePath : std::string{};
            ValidationIssue iss{};
            iss.severity = ValidationSeverity::Error;
            iss.category = ValidationCategory::StartupScene;
            iss.sourcePath = "project.aeroproj";
            iss.propertyPath = "startupXamlPath";
            iss.brokenTarget = settings.startupXamlPath;
            iss.quickFixKind = !candidate.empty() ? ValidationQuickFixKind::RelinkAsset : ValidationQuickFixKind::ClearReference;
            iss.quickFixCandidate = candidate;
            iss.message = "Missing startup XAML '" + settings.startupXamlPath + "'";
            pushIssue(std::move(iss));
        }
        if (missingExplicitScene) {
            const std::string candidate = !scenes.empty() ? scenes.front().relativePath : std::string{};
            ValidationIssue iss{};
            iss.severity = ValidationSeverity::Error;
            iss.category = ValidationCategory::StartupScene;
            iss.sourcePath = "project.aeroproj";
            iss.propertyPath = "startupScenePath";
            iss.brokenTarget = settings.startupScenePath;
            iss.quickFixKind = !candidate.empty() ? ValidationQuickFixKind::RelinkAsset : ValidationQuickFixKind::ClearReference;
            iss.quickFixCandidate = candidate;
            iss.message = "Missing startup scene '" + settings.startupScenePath + "'";
            pushIssue(std::move(iss));
        }
        if (settings.startupXamlPath.empty() && settings.startupScenePath.empty() && xamls.empty() && scenes.empty()) {
            ValidationIssue iss{};
            iss.severity = ValidationSeverity::Warning;
            iss.category = ValidationCategory::StartupScene;
            iss.sourcePath = "project.aeroproj";
            iss.propertyPath = "startupXamlPath";
            iss.message = "Project has no startup XAML or scene configured";
            pushIssue(std::move(iss));
        }
    }

    auto checkAssetRef = [&](const std::string& sourcePath,
                             bool inActiveDoc,
                             std::uint64_t nodeId,
                             const std::string& nodeName,
                             const std::string& propPath,
                             const std::string& relPath,
                             AssetKind expectedKind) {
        if (relPath.empty() || relPath.rfind("viewport://", 0) == 0 || relPath.rfind("thumb://", 0) == 0) return;
        if (assetDb.FindByRelativePath(relPath) != nullptr) return;
        const std::string candidate = FindRelinkCandidateByFilename(assetDb, expectedKind, relPath);
        ValidationIssue iss{};
        iss.severity = ValidationSeverity::Error;
        iss.category = ValidationCategory::BrokenAssetRef;
        iss.sourcePath = sourcePath;
        iss.inActiveScene = inActiveDoc;
        iss.entityId = nodeId;
        iss.entityName = nodeName;
        iss.propertyPath = propPath;
        iss.brokenTarget = relPath;
        if (!candidate.empty()) {
            iss.quickFixKind = ValidationQuickFixKind::RelinkAsset;
            iss.quickFixCandidate = candidate;
            iss.message = "Broken " + propPath + " '" + relPath + "' -> relink '" + candidate + "'";
        } else {
            iss.quickFixKind = ValidationQuickFixKind::ClearReference;
            iss.message = "Missing " + propPath + " target '" + relPath + "'";
        }
        pushIssue(std::move(iss));
    };

    // 2. Validate active Schema DOM hierarchy & AssetRef / EntityRef fields
    if (activeSchemaDoc) {
        ++report.scannedSceneCount;
        const std::string docPathStr = activeDocPath.empty() ? "ActiveSchemaDoc" : ToUtf8GenericStr(activeDocPath.filename());
        std::vector<bridge::SchemaTreeNode> nodes;
        activeSchemaDoc->EnumerateTreeNodes(nodes);
        std::unordered_set<std::uint64_t> knownIds;
        for (const auto& n : nodes) knownIds.insert(n.nodeId);

        for (const auto& n : nodes) {
            if (n.parentId != 0u && knownIds.count(n.parentId) == 0u) {
                ValidationIssue iss{};
                iss.severity = ValidationSeverity::Error;
                iss.category = ValidationCategory::BrokenHierarchy;
                iss.sourcePath = docPathStr;
                iss.inActiveScene = true;
                iss.entityId = n.nodeId;
                iss.entityName = n.name;
                iss.propertyPath = "parentId";
                iss.brokenTarget = std::to_string(n.parentId);
                iss.quickFixKind = ValidationQuickFixKind::ResetToDefault;
                iss.message = "Node '" + n.name + "' references missing parent #" + std::to_string(n.parentId);
                pushIssue(std::move(iss));
            }
            std::vector<bridge::PropertyCardSchema> cards;
            if (activeSchemaDoc->GetNodePropertySchema(n.nodeId, cards)) {
                for (const auto& c : cards) {
                    for (const auto& f : c.fields) {
                        if (f.kind == bridge::FieldKind::AssetRef && !f.currentValue.empty()) {
                            checkAssetRef(docPathStr, true, n.nodeId, n.name, c.cardId + "/" + f.path, f.currentValue, AssetKind::Unknown);
                        } else if (f.kind == bridge::FieldKind::EntityRef && !f.currentValue.empty()) {
                            const std::uint64_t targetId = std::strtoull(f.currentValue.c_str(), nullptr, 10);
                            if (targetId != 0u && knownIds.count(targetId) == 0u) {
                                ValidationIssue iss{};
                                iss.severity = ValidationSeverity::Error;
                                iss.category = ValidationCategory::BrokenEntityRef;
                                iss.sourcePath = docPathStr;
                                iss.inActiveScene = true;
                                iss.entityId = n.nodeId;
                                iss.entityName = n.name;
                                iss.propertyPath = c.cardId + "/" + f.path;
                                iss.brokenTarget = f.currentValue;
                                iss.quickFixKind = ValidationQuickFixKind::ClearReference;
                                iss.message = "Field '" + iss.propertyPath + "' references missing node #" + f.currentValue;
                                pushIssue(std::move(iss));
                            }
                        }
                    }
                }
            }
        }
    }

    // 3. Validate disk assets (.xaml DOM parse, .agraph headers, .aseq headers)
    const auto allAssets = assetDb.AllAssets();
    report.scannedAssetCount = allAssets.size();
    for (const auto& rec : allAssets) {
        if (rec.kind == AssetKind::Xaml) {
            const std::string xamlText = ReadTextFile(rec.absolutePath);
            aero::XamlDomDocument dom;
            std::string parseErr;
            if (xamlText.empty() || !aero::XamlDomDocument::Parse(xamlText, dom, &parseErr)) {
                ValidationIssue iss{};
                iss.severity = ValidationSeverity::Error;
                iss.category = ValidationCategory::AssetParseError;
                iss.sourcePath = rec.relativePath;
                iss.brokenTarget = rec.relativePath;
                iss.message = "Invalid XAML '" + rec.relativePath + "': " + parseErr;
                pushIssue(std::move(iss));
            } else {
                const std::filesystem::path xamlParent = U8Path(rec.relativePath).parent_path();
                for (const auto& el : dom.Elements()) {
                    const std::string tag = el.localName.empty() ? el.rawName : el.localName;
                    if (tag != "MotionView") continue;
                    const auto srcOpt = dom.GetAttributeValue(el.id, "Source");
                    if (!srcOpt || srcOpt->empty()) continue;
                    const std::string srcVal(*srcOpt);
                    if (srcVal.front() == '{') continue;
                    bool resolved = (assetDb.FindByRelativePath(srcVal) != nullptr);
                    if (!resolved && !xamlParent.empty()) {
                        const auto relU8 = (xamlParent / U8Path(srcVal)).lexically_normal().generic_u8string();
                        const std::string joined(reinterpret_cast<const char*>(relU8.data()), relU8.size());
                        resolved = (assetDb.FindByRelativePath(joined) != nullptr);
                    }
                    if (!resolved) {
                        std::string elName = "MotionView";
                        if (const auto xn = dom.GetAttributeValue(el.id, "x:Name"); xn && !xn->empty()) {
                            elName = std::string(*xn);
                        }
                        checkAssetRef(rec.relativePath, false, 0u, elName, "MotionView/Source", srcVal, AssetKind::Motion);
                    }
                }
            }
        } else if (rec.kind == AssetKind::StateGraph) {
            const std::string txt = ReadTextFile(rec.absolutePath);
            if (txt.empty() || txt.find("@aero-graph") == std::string::npos) {
                ValidationIssue iss{};
                iss.severity = ValidationSeverity::Error;
                iss.category = ValidationCategory::AssetParseError;
                iss.sourcePath = rec.relativePath;
                iss.brokenTarget = rec.relativePath;
                iss.message = "Invalid visual graph header in '" + rec.relativePath + "'";
                pushIssue(std::move(iss));
            }
        } else if (rec.kind == AssetKind::Sequencer) {
            const std::string txt = ReadTextFile(rec.absolutePath);
            if (txt.empty() || txt.find("@aero-seq") == std::string::npos) {
                ValidationIssue iss{};
                iss.severity = ValidationSeverity::Error;
                iss.category = ValidationCategory::AssetParseError;
                iss.sourcePath = rec.relativePath;
                iss.brokenTarget = rec.relativePath;
                iss.message = "Invalid timeline clip header in '" + rec.relativePath + "'";
                pushIssue(std::move(iss));
            }
        }
    }

    const auto t1 = std::chrono::steady_clock::now();
    report.elapsedMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    return report;
}

} // namespace aero_studio
