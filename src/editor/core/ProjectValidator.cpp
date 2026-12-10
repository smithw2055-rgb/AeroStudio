#include "aero_studio/core/ProjectValidator.hpp"

#include "aero/compiler/XamlDom.hpp"
#include "aero_engine/anim2d/Anim2DAsset.hpp"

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
        } else if (rec.kind == AssetKind::TileSet) {
            const std::string txt = ReadTextFile(rec.absolutePath);
            if (txt.empty() || txt.find("@aero-tileset-asset") == std::string::npos) {
                ValidationIssue iss{};
                iss.severity = ValidationSeverity::Error;
                iss.category = ValidationCategory::AssetParseError;
                iss.sourcePath = rec.relativePath;
                iss.brokenTarget = rec.relativePath;
                iss.message = "Invalid tileset asset header in '" + rec.relativePath + "'";
                pushIssue(std::move(iss));
            }
        } else if (rec.kind == AssetKind::Motion &&
                   rec.relativePath.size() >= 7u &&
                   ToLowerAscii(rec.relativePath).compare(rec.relativePath.size() - 7u, 7u, ".anim2d") == 0) {
            const std::string txt = ReadTextFile(rec.absolutePath);
            aero_engine::anim2d::Anim2DControllerAsset parsed{};
            std::string parseErr;
            if (txt.empty() || !aero_engine::anim2d::Anim2DControllerAsset::ParseFromText(txt, parsed, &parseErr)) {
                ValidationIssue iss{};
                iss.severity = ValidationSeverity::Error;
                iss.category = ValidationCategory::AssetParseError;
                iss.sourcePath = rec.relativePath;
                iss.brokenTarget = rec.relativePath;
                iss.message = parseErr.empty()
                    ? ("Invalid 2D animation asset in '" + rec.relativePath + "'")
                    : ("Anim2D parse error in '" + rec.relativePath + "': " + parseErr);
                pushIssue(std::move(iss));
            } else {
                auto checkTexOrAnimRef = [&](const std::string& propLabel, const std::string& p) {
                    if (p.empty()) return;
                    const std::string low = ToLowerAscii(p);
                    const bool isSubAnim = (low.size() >= 7u && low.compare(low.size() - 7u, 7u, ".anim2d") == 0);
                    checkAssetRef(
                        rec.relativePath, false, 0u, rec.relativePath, propLabel,
                        p, isSubAnim ? AssetKind::Motion : AssetKind::Texture);
                };
                auto loadImportSlices = [&](const std::string& relTexPath) -> std::unordered_set<std::string> {
                    std::unordered_set<std::string> slices;
                    if (relTexPath.empty()) return slices;
                    std::filesystem::path absTex = U8Path(relTexPath);
                    if (!absTex.is_absolute() && !assetDb.ProjectRoot().empty()) {
                        absTex = (assetDb.ProjectRoot() / absTex).lexically_normal();
                    }
                    std::filesystem::path impPath = absTex;
                    impPath += ".import";
                    const std::string impTxt = ReadTextFile(impPath);
                    if (impTxt.empty()) return slices;
                    std::size_t p = 0u;
                    while (p < impTxt.size()) {
                        const std::size_t nl = impTxt.find('\n', p);
                        const std::string line = (nl == std::string::npos) ? impTxt.substr(p) : impTxt.substr(p, nl - p);
                        p = (nl == std::string::npos) ? impTxt.size() : (nl + 1u);
                        const std::size_t snPos = line.find("name=\"");
                        if (snPos != std::string::npos && (line.find("slice ") != std::string::npos || line.rfind("slice", 0) == 0)) {
                            const std::size_t endQ = line.find('"', snPos + 6u);
                            if (endQ != std::string::npos) slices.insert(line.substr(snPos + 6u, endQ - snPos - 6u));
                        } else if (line.rfind("slice.", 0) == 0) {
                            const std::size_t eq = line.find('=');
                            if (eq != std::string::npos) slices.insert(line.substr(6u, eq - 6u));
                        }
                    }
                    return slices;
                };
                std::unordered_map<std::string, std::unordered_set<std::string>> sliceCacheByTex;
                auto checkSliceExists = [&](const std::string& texPath, const std::string& sliceName, const std::string& ctxLabel) {
                    if (texPath.empty() || sliceName.empty()) return;
                    auto it = sliceCacheByTex.find(texPath);
                    if (it == sliceCacheByTex.end()) {
                        it = sliceCacheByTex.emplace(texPath, loadImportSlices(texPath)).first;
                    }
                    if (!it->second.empty() && !it->second.count(sliceName)) {
                        ValidationIssue iss{};
                        iss.severity = ValidationSeverity::Warning;
                        iss.category = ValidationCategory::BrokenAssetRef;
                        iss.sourcePath = rec.relativePath;
                        iss.brokenTarget = sliceName;
                        iss.message = "Anim2D " + ctxLabel + " in '" + rec.relativePath + "' references missing slice '" + sliceName + "' in '" + texPath + ".import'";
                        pushIssue(std::move(iss));
                    }
                };
                std::unordered_set<std::string> definedSlots;
                for (const auto& sl : parsed.slots) {
                    if (!sl.name.empty()) definedSlots.insert(sl.name);
                }
                std::unordered_set<std::string> definedParams;
                for (const auto& prm : parsed.params) {
                    if (!prm.name.empty()) definedParams.insert(prm.name);
                }
                auto checkSlotRef = [&](const std::string& slotName, const std::string& ctxLabel) {
                    if (slotName.empty() || definedSlots.empty() || definedSlots.count(slotName)) return;
                    ValidationIssue iss{};
                    iss.severity = ValidationSeverity::Warning;
                    iss.category = ValidationCategory::BrokenAssetRef;
                    iss.sourcePath = rec.relativePath;
                    iss.brokenTarget = slotName;
                    iss.message = "Anim2D " + ctxLabel + " in '" + rec.relativePath + "' references undefined slot '" + slotName + "'";
                    pushIssue(std::move(iss));
                };
                if (!parsed.controllerScript.empty()) {
                    checkAssetRef(rec.relativePath, false, 0u, rec.relativePath, "Anim2D/Actor.script", parsed.controllerScript, AssetKind::RealScript);
                }
                for (const auto& sl : parsed.slots) {
                    if (!sl.baseColorPath.empty()) {
                        checkAssetRef(rec.relativePath, false, 0u, rec.relativePath, "Anim2D/Slot.base", sl.baseColorPath, AssetKind::Texture);
                    }
                    if (!sl.normalMapPath.empty()) {
                        checkAssetRef(rec.relativePath, false, 0u, rec.relativePath, "Anim2D/Slot.normal", sl.normalMapPath, AssetKind::Texture);
                    }
                    if (!sl.emissiveMapPath.empty()) {
                        checkAssetRef(rec.relativePath, false, 0u, rec.relativePath, "Anim2D/Slot.emissive", sl.emissiveMapPath, AssetKind::Texture);
                    }
                    if (!sl.maskMapPath.empty()) {
                        checkAssetRef(rec.relativePath, false, 0u, rec.relativePath, "Anim2D/Slot.mask", sl.maskMapPath, AssetKind::Texture);
                    }
                }
                for (const auto& sk : parsed.skins) {
                    for (const auto& ov : sk.overrides) {
                        checkTexOrAnimRef("Anim2D/Skin.base", ov.baseColorPath);
                        if (!ov.normalMapPath.empty()) {
                            checkAssetRef(rec.relativePath, false, 0u, rec.relativePath, "Anim2D/Skin.normal", ov.normalMapPath, AssetKind::Texture);
                        }
                        if (!ov.emissiveMapPath.empty()) {
                            checkAssetRef(rec.relativePath, false, 0u, rec.relativePath, "Anim2D/Skin.emissive", ov.emissiveMapPath, AssetKind::Texture);
                        }
                    }
                }
                for (const auto& eq : parsed.equips) {
                    checkTexOrAnimRef("Anim2D/Equip.asset", eq.assetPath);
                }
                std::unordered_set<std::string> definedClips;
                std::unordered_set<std::string> allDefinedMounts;
                for (const auto& clip : parsed.clips) {
                    if (!clip.name.empty()) {
                        if (!definedClips.insert(clip.name).second) {
                            ValidationIssue iss{};
                            iss.severity = ValidationSeverity::Error;
                            iss.category = ValidationCategory::AssetParseError;
                            iss.sourcePath = rec.relativePath;
                            iss.brokenTarget = clip.name;
                            iss.message = "Anim2D '" + rec.relativePath + "' has duplicate animation clip name '" + clip.name + "'";
                            pushIssue(std::move(iss));
                        }
                    }
                    checkSlotRef(clip.defaultSlot, "Clip(" + clip.name + ").slot");
                    std::unordered_set<std::string> clipMounts;
                    for (const auto& m : clip.mounts) {
                        if (!m.name.empty()) {
                            clipMounts.insert(m.name);
                            allDefinedMounts.insert(m.name);
                        }
                    }
                    for (const auto& m : clip.mounts) {
                        if (!m.attachMountName.empty() && !clipMounts.count(m.attachMountName)) {
                            ValidationIssue iss{};
                            iss.severity = ValidationSeverity::Warning;
                            iss.category = ValidationCategory::BrokenAssetRef;
                            iss.sourcePath = rec.relativePath;
                            iss.brokenTarget = m.attachMountName;
                            iss.message = "Anim2D mount '" + m.name + "' in clip '" + clip.name + "' attaches to missing mount '" + m.attachMountName + "'";
                            pushIssue(std::move(iss));
                        }
                    }
                    for (const auto& vt : clip.visualTracks) {
                        checkSlotRef(vt.slotName, "VisualTrack(" + clip.name + "/" + vt.name + ").slot");
                        if (!vt.attachMountName.empty() && !clipMounts.count(vt.attachMountName)) {
                            ValidationIssue iss{};
                            iss.severity = ValidationSeverity::Warning;
                            iss.category = ValidationCategory::BrokenAssetRef;
                            iss.sourcePath = rec.relativePath;
                            iss.brokenTarget = vt.attachMountName;
                            iss.message = "Anim2D visual track '" + vt.name + "' in clip '" + clip.name + "' attaches to missing mount '" + vt.attachMountName + "'";
                            pushIssue(std::move(iss));
                        }
                        const std::string effSlotName = !vt.slotName.empty() ? vt.slotName : (!clip.defaultSlot.empty() ? clip.defaultSlot : parsed.defaultSlot);
                        std::string slotTex;
                        const std::uint32_t sIdx = parsed.FindSlotIndex(effSlotName);
                        if (sIdx < parsed.slots.size()) slotTex = parsed.slots[sIdx].baseColorPath;
                        for (const auto& vf : vt.frames) {
                            checkTexOrAnimRef("Anim2D/VisualFrame.tex", vf.texturePath);
                            const std::string& effTex = !vf.texturePath.empty() ? vf.texturePath : slotTex;
                            checkSliceExists(effTex, vf.sliceName, "VisualFrame(" + clip.name + "/" + vt.name + ")");
                        }
                        for (const auto& ov : vt.dirOverrides) {
                            checkSliceExists(slotTex, ov.sliceName, "VisualDirOverride(" + clip.name + "/" + vt.name + ")");
                        }
                    }
                    for (const auto& au : clip.audios) {
                        if (!au.audioPath.empty()) {
                            checkAssetRef(rec.relativePath, false, 0u, rec.relativePath, "Anim2D/Audio.path", au.audioPath, AssetKind::Audio);
                        }
                    }
                    for (const auto& ev : clip.events) {
                        if (!ev.spawnMount.empty() && !clipMounts.count(ev.spawnMount)) {
                            ValidationIssue iss{};
                            iss.severity = ValidationSeverity::Warning;
                            iss.category = ValidationCategory::BrokenAssetRef;
                            iss.sourcePath = rec.relativePath;
                            iss.brokenTarget = ev.spawnMount;
                            iss.message = "Anim2D event '" + ev.name + "' in clip '" + clip.name + "' spawns at missing mount '" + ev.spawnMount + "'";
                            pushIssue(std::move(iss));
                        }
                        if (!ev.spawnAsset.empty()) {
                            const std::string low = ToLowerAscii(ev.spawnAsset);
                            AssetKind kind = AssetKind::Unknown;
                            if (low.size() >= 7u && low.compare(low.size() - 7u, 7u, ".anim2d") == 0) kind = AssetKind::Motion;
                            else if (low.size() >= 8u && low.compare(low.size() - 8u, 8u, ".aprefab") == 0) kind = AssetKind::Scene;
                            else if (low.size() >= 4u && (low.compare(low.size() - 4u, 4u, ".png") == 0 || low.compare(low.size() - 4u, 4u, ".jpg") == 0)) kind = AssetKind::Texture;
                            checkAssetRef(rec.relativePath, false, 0u, rec.relativePath, "Anim2D/Event.spawn", ev.spawnAsset, kind);
                        }
                    }
                }
                for (const auto& sk : parsed.skins) {
                    for (const auto& ov : sk.overrides) {
                        checkSlotRef(ov.slotName, "Skin(" + sk.name + ")");
                    }
                }
                for (const auto& eq : parsed.equips) {
                    if (!eq.mountName.empty() && !allDefinedMounts.empty() && !allDefinedMounts.count(eq.mountName)) {
                        ValidationIssue iss{};
                        iss.severity = ValidationSeverity::Warning;
                        iss.category = ValidationCategory::BrokenAssetRef;
                        iss.sourcePath = rec.relativePath;
                        iss.brokenTarget = eq.mountName;
                        iss.message = "Anim2D default equip in '" + rec.relativePath + "' references mount '" + eq.mountName + "' not found in any clip";
                        pushIssue(std::move(iss));
                    }
                }
                auto checkClipRef = [&](const std::string& ownerState, const std::string& clipName) {
                    if (clipName.empty() || definedClips.count(clipName)) return;
                    ValidationIssue iss{};
                    iss.severity = ValidationSeverity::Error;
                    iss.category = ValidationCategory::BrokenAssetRef;
                    iss.sourcePath = rec.relativePath;
                    iss.brokenTarget = clipName;
                    iss.message = "Anim2D state '" + ownerState + "' in '" + rec.relativePath + "' references missing clip '" + clipName + "'";
                    pushIssue(std::move(iss));
                };
                for (const auto& lay : parsed.layers) {
                    std::unordered_set<std::string> layerStates;
                    for (const auto& st : lay.states) {
                        if (!st.name.empty() && !layerStates.insert(st.name).second) {
                            ValidationIssue iss{};
                            iss.severity = ValidationSeverity::Error;
                            iss.category = ValidationCategory::AssetParseError;
                            iss.sourcePath = rec.relativePath;
                            iss.brokenTarget = st.name;
                            iss.message = "Anim2D layer '" + lay.name + "' has duplicate state '" + st.name + "'";
                            pushIssue(std::move(iss));
                        }
                        checkClipRef(st.name, st.clipName);
                        for (const auto& bp : st.blendPoints) {
                            checkClipRef(st.name, bp.clipName);
                        }
                        if (st.kind == aero_engine::anim2d::Anim2DSmStateKind::BlendSpace2D) {
                            if (!st.blendParamX.empty() && !definedParams.count(st.blendParamX)) {
                                ValidationIssue iss{};
                                iss.severity = ValidationSeverity::Warning;
                                iss.category = ValidationCategory::BrokenAssetRef;
                                iss.sourcePath = rec.relativePath;
                                iss.brokenTarget = st.blendParamX;
                                iss.message = "Anim2D BlendSpace2D '" + st.name + "' references missing param_x '" + st.blendParamX + "'";
                                pushIssue(std::move(iss));
                            }
                            if (!st.blendParamY.empty() && !definedParams.count(st.blendParamY)) {
                                ValidationIssue iss{};
                                iss.severity = ValidationSeverity::Warning;
                                iss.category = ValidationCategory::BrokenAssetRef;
                                iss.sourcePath = rec.relativePath;
                                iss.brokenTarget = st.blendParamY;
                                iss.message = "Anim2D BlendSpace2D '" + st.name + "' references missing param_y '" + st.blendParamY + "'";
                                pushIssue(std::move(iss));
                            }
                        }
                    }
                    if (!lay.entryState.empty() && !layerStates.count(lay.entryState)) {
                        ValidationIssue iss{};
                        iss.severity = ValidationSeverity::Error;
                        iss.category = ValidationCategory::BrokenAssetRef;
                        iss.sourcePath = rec.relativePath;
                        iss.brokenTarget = lay.entryState;
                        iss.message = "Anim2D layer '" + lay.name + "' entry state '" + lay.entryState + "' does not exist";
                        pushIssue(std::move(iss));
                    }
                    for (const auto& tr : lay.transitions) {
                        const bool fromSpecial = (tr.fromState == "*" || tr.fromState == "AnyState");
                        if (!fromSpecial && !tr.fromState.empty() && !layerStates.count(tr.fromState)) {
                            ValidationIssue iss{};
                            iss.severity = ValidationSeverity::Warning;
                            iss.category = ValidationCategory::BrokenAssetRef;
                            iss.sourcePath = rec.relativePath;
                            iss.brokenTarget = tr.fromState;
                            iss.message = "Anim2D transition in layer '" + lay.name + "' references missing fromState '" + tr.fromState + "'";
                            pushIssue(std::move(iss));
                        }
                        if (!tr.toState.empty() && !layerStates.count(tr.toState)) {
                            ValidationIssue iss{};
                            iss.severity = ValidationSeverity::Error;
                            iss.category = ValidationCategory::BrokenAssetRef;
                            iss.sourcePath = rec.relativePath;
                            iss.brokenTarget = tr.toState;
                            iss.message = "Anim2D transition in layer '" + lay.name + "' references missing toState '" + tr.toState + "'";
                            pushIssue(std::move(iss));
                        }
                        for (const auto& c : tr.conditions) {
                            if (!c.paramName.empty() && !definedParams.count(c.paramName)) {
                                ValidationIssue iss{};
                                iss.severity = ValidationSeverity::Warning;
                                iss.category = ValidationCategory::BrokenAssetRef;
                                iss.sourcePath = rec.relativePath;
                                iss.brokenTarget = c.paramName;
                                iss.message = "Anim2D transition condition in layer '" + lay.name + "' references undefined parameter '" + c.paramName + "'";
                                pushIssue(std::move(iss));
                            }
                        }
                    }
                    if (!lay.entryState.empty()) {
                        std::unordered_set<std::string> reachable;
                        reachable.insert(lay.entryState);
                        bool grew = true;
                        while (grew) {
                            grew = false;
                            for (const auto& tr : lay.transitions) {
                                if (tr.fromState == "*" || tr.fromState == "AnyState" || reachable.count(tr.fromState)) {
                                    if (reachable.insert(tr.toState).second) grew = true;
                                }
                            }
                        }
                        for (const auto& st : lay.states) {
                            const bool isSpecial = (st.kind == aero_engine::anim2d::Anim2DSmStateKind::Entry ||
                                                    st.kind == aero_engine::anim2d::Anim2DSmStateKind::Exit ||
                                                    st.kind == aero_engine::anim2d::Anim2DSmStateKind::AnyState ||
                                                    st.name == "AnyState" || st.name == "*");
                            if (!isSpecial && !reachable.count(st.name)) {
                                ValidationIssue iss{};
                                iss.severity = ValidationSeverity::Warning;
                                iss.category = ValidationCategory::AssetParseError;
                                iss.sourcePath = rec.relativePath;
                                iss.brokenTarget = st.name;
                                iss.message = "Anim2D state '" + st.name + "' in '" + rec.relativePath + "' is unreachable from entry state";
                                pushIssue(std::move(iss));
                            }
                        }
                    }
                }
            }
        }
    }

    const auto t1 = std::chrono::steady_clock::now();
    report.elapsedMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    return report;
}

} // namespace aero_studio
