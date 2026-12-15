#include "SessionInternal.hpp"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <unordered_set>

namespace aero_studio {

using namespace detail;

namespace {

std::string FormatEpochMsShort(std::int64_t epochMs) {
    if (epochMs <= 0) return "--:--:--";
    const std::time_t tt = static_cast<std::time_t>(epochMs / 1000);
    std::tm tmBuf{};
#ifdef _WIN32
    localtime_s(&tmBuf, &tt);
#else
    localtime_r(&tt, &tmBuf);
#endif
    std::ostringstream oss;
    oss << std::put_time(&tmBuf, "%H:%M:%S");
    return oss.str();
}

const char* ValidationCategoryLabel(ValidationCategory cat) noexcept {
    switch (cat) {
        case ValidationCategory::BrokenAssetRef: return "BrokenAssetRef";
        case ValidationCategory::MissingScript: return "MissingScript";
        case ValidationCategory::BrokenEntityRef: return "BrokenEntityRef";
        case ValidationCategory::BrokenHierarchy: return "BrokenHierarchy";
        case ValidationCategory::StartupScene: return "StartupScene";
        case ValidationCategory::AssetParseError: return "AssetParseError";
        case ValidationCategory::SceneSetup: return "SceneSetup";
    }
    return "Unknown";
}

const char* QuickFixActionLabel(ValidationQuickFixKind kind) noexcept {
    switch (kind) {
        case ValidationQuickFixKind::RelinkAsset: return "Relink";
        case ValidationQuickFixKind::ClearReference: return "Clear Ref";
        case ValidationQuickFixKind::ResetToDefault: return "Reset";
        case ValidationQuickFixKind::RemoveScript: return "Remove Script";
        case ValidationQuickFixKind::None: default: return "";
    }
}

std::string PatchTextKeyValueLine(
    std::string_view beforeText,
    std::string_view keyName,
    std::string_view newVal) {
    std::string out;
    bool replaced = false;
    std::size_t pos = 0u;
    while (pos <= beforeText.size()) {
        const std::size_t nl = beforeText.find('\n', pos);
        const std::string_view line = (nl == std::string_view::npos)
            ? beforeText.substr(pos)
            : beforeText.substr(pos, nl - pos);
        pos = (nl == std::string_view::npos) ? (beforeText.size() + 1u) : (nl + 1u);

        std::string_view trimmed = line;
        while (!trimmed.empty() && (trimmed.front() == ' ' || trimmed.front() == '\t')) trimmed.remove_prefix(1u);
        if (!replaced && trimmed.rfind(keyName, 0) == 0) {
            const std::size_t eq = line.find('=');
            if (eq != std::string_view::npos) {
                out.append(line.substr(0, eq + 1u));
                out += " \"";
                out.append(newVal.data(), newVal.size());
                out += "\"\n";
                replaced = true;
                continue;
            }
        }
        out.append(line.data(), line.size());
        if (nl != std::string_view::npos) out.push_back('\n');
    }
    return out;
}

bool ApplyIssueFixToSchemaDoc(
    bridge::SchemaDocumentModel& doc,
    const ValidationIssue& issue) {
    if (!doc.NodeExists(issue.entityId)) return false;
    if (issue.category == ValidationCategory::BrokenHierarchy) {
        return doc.ReparentNode(issue.entityId, 0u);
    }
    if (issue.quickFixKind == ValidationQuickFixKind::RemoveScript) {
        return doc.RemoveComponentCard(issue.entityId, issue.brokenTarget);
    }
    const std::size_t slash = issue.propertyPath.find('/');
    if (slash == std::string::npos) return false;
    const std::string cardId = issue.propertyPath.substr(0, slash);
    const std::string propKey = issue.propertyPath.substr(slash + 1u);
    if (cardId == "Signals") {
        return doc.RemoveComponentCard(issue.entityId, "Signals:" + propKey + ":" + issue.brokenTarget) ||
               doc.ApplyPropertyMutation(issue.entityId, "Signals", propKey, "");
    }
    const std::string replacement = (issue.quickFixKind == ValidationQuickFixKind::RelinkAsset)
        ? issue.quickFixCandidate
        : ((issue.category == ValidationCategory::BrokenEntityRef) ? std::string("0") : std::string{});
    return doc.ApplyPropertyMutation(issue.entityId, cardId, propKey, replacement);
}

} // namespace

void StudioWorkbenchSession::SyncUndoHistoryToUi() {
    lastSyncedHistoryRevision_ = transactionBus_.Revision();
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    // History is a modal; title/dirty state is updated separately. Do not
    // regenerate or marshal the entire history during every ordinary edit.
    aero::UnifiedValue openValue{};
    bool open = false;
    if (!appHost_.InvokeScriptMethod(rootObj, "HostIsUndoHistoryOpen", {}, &openValue) ||
        !openValue.tryGetBool(open) || !open) return;

    const int curCount = static_cast<int>(transactionBus_.CurrentHistoryCount());
    const int totCount = static_cast<int>(transactionBus_.TotalHistoryCount());
    const bool isDirty = IsActiveSceneDirty();

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostBeginUndoHistory",
        {aero::UnifiedValue{static_cast<std::int64_t>(curCount)},
         aero::UnifiedValue{static_cast<std::int64_t>(totCount)},
         aero::UnifiedValue{isDirty}});

    const auto entries = transactionBus_.HistoryEntries();
    for (const auto& e : entries) {
        const std::string timeText = FormatEpochMsShort(e.timestampEpochMs);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddUndoHistoryEntry",
            {aero::UnifiedValue{static_cast<std::int64_t>(e.index)},
             aero::UnifiedValue{aero::StringValue{std::string_view{e.description}}},
             aero::UnifiedValue{static_cast<std::int64_t>(e.revision)},
             aero::UnifiedValue{aero::StringValue{std::string_view{timeText}}},
             aero::UnifiedValue{e.isUndone},
             aero::UnifiedValue{e.isCurrent}});
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitUndoHistory");
}

void StudioWorkbenchSession::SyncAutoSaveToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const auto& cfg = autoSave_.Config();
    const bool isDirty = IsActiveSceneDirty();
    std::string statusText = cfg.enabled ? "AutoSave: ON" : "AutoSave: OFF";
    if (!autoSave_.LastSnapshotTimestampText().empty()) {
        statusText += " (" + autoSave_.LastSnapshotTimestampText() + ")";
    } else if (isDirty) {
        statusText += " (Dirty)";
    }

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetAutoSaveState",
        {aero::UnifiedValue{cfg.enabled},
         aero::UnifiedValue{aero::FloatValue{static_cast<float>(cfg.intervalSeconds)}},
         aero::UnifiedValue{isDirty},
         aero::UnifiedValue{aero::StringValue{std::string_view{statusText}}}});

    const auto& rec = autoSave_.PendingRecovery();
    const auto snapU8 = rec.snapshotPath.generic_u8string();
    const std::string snapStr(reinterpret_cast<const char*>(snapU8.data()), snapU8.size());
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetAutoSaveRecoveryPrompt",
        {aero::UnifiedValue{rec.hasPendingRecovery},
         aero::UnifiedValue{aero::StringValue{std::string_view{snapStr}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{rec.targetDocumentRelPath}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{rec.snapshotTimestampText}}}});
}

void StudioWorkbenchSession::SyncValidationToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostBeginValidationIssues",
        {aero::UnifiedValue{static_cast<std::int64_t>(lastValidationReport_.errorCount)},
         aero::UnifiedValue{static_cast<std::int64_t>(lastValidationReport_.warningCount)},
         aero::UnifiedValue{static_cast<std::int64_t>(lastValidationReport_.infoCount)},
         aero::UnifiedValue{static_cast<std::int64_t>(lastValidationReport_.scannedSceneCount)},
         aero::UnifiedValue{static_cast<std::int64_t>(lastValidationReport_.scannedAssetCount)}});

    for (const auto& iss : lastValidationReport_.issues) {
        const std::string catStr = ValidationCategoryLabel(iss.category);
        const bool canFix = iss.quickFixKind != ValidationQuickFixKind::None;
        const std::string fixLbl = QuickFixActionLabel(iss.quickFixKind);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddValidationIssue",
            {aero::UnifiedValue{aero::StringValue{std::string_view{iss.id}}},
             aero::UnifiedValue{static_cast<std::int64_t>(iss.severity)},
             aero::UnifiedValue{aero::StringValue{std::string_view{catStr}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{iss.sourcePath}}},
             aero::UnifiedValue{static_cast<std::int64_t>(iss.entityId)},
             aero::UnifiedValue{aero::StringValue{std::string_view{iss.entityName}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{iss.propertyPath}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{iss.brokenTarget}}},
             aero::UnifiedValue{canFix},
             aero::UnifiedValue{aero::StringValue{std::string_view{fixLbl}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{iss.message}}}});
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitValidationIssues");
}

const ValidationReport& StudioWorkbenchSession::RunProjectValidation() {
    lastValidationReport_ = validator_.Validate(
        assetDb_,
        projectSettings_,
        activeScenePath_.empty() ? nullptr : &schemaDoc_,
        activeScenePath_,
        &ActiveRuntimeBridge());
    SyncValidationToUi();
    AppendConsoleLog(
        lastValidationReport_.errorCount > 0u ? ConsoleSeverity::Warn : ConsoleSeverity::Info,
        "Validator",
        "Scanned " + std::to_string(lastValidationReport_.scannedSceneCount) + " scene(s), " +
        std::to_string(lastValidationReport_.scannedAssetCount) + " asset(s): " +
        std::to_string(lastValidationReport_.errorCount) + " error(s), " +
        std::to_string(lastValidationReport_.warningCount) + " warning(s)");
    for (const auto& iss : lastValidationReport_.issues) {
        const std::string detail = iss.brokenTarget.empty()
            ? iss.message
            : (iss.brokenTarget + " (" + iss.message + ")");
        AppendConsoleLog(
            ConsoleSeverity::Warn,
            "Validator",
            iss.sourcePath + " -> " + detail);
    }
    return lastValidationReport_;
}

bool StudioWorkbenchSession::LocateValidationIssue(std::string_view issueId) {
    const ValidationIssue* iss = lastValidationReport_.FindById(issueId);
    if (!iss) return false;
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (iss->entityId != 0u && iss->inActiveScene) {
        if (schemaDoc_.NodeExists(iss->entityId)) {
            SelectEntity(iss->entityId);
            FocusCameraOnSelected();
            if (rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostActivateDockPane",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
            }
            return true;
        }
    }
    if (!iss->sourcePath.empty()) {
        if (rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSelectAssetInDrawer",
                {aero::UnifiedValue{aero::StringValue{std::string_view{iss->sourcePath}}}});
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostActivateDockPane",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"project"}}}});
        }
        return true;
    }
    return false;
}

bool StudioWorkbenchSession::ApplyValidationQuickFix(std::string_view issueId) {
    const ValidationIssue* found = lastValidationReport_.FindById(issueId);
    if (!found || found->quickFixKind == ValidationQuickFixKind::None) {
        return false;
    }
    const ValidationIssue issue = *found;
    bool fixed = false;

    if (issue.inActiveScene) {
        fixed = ApplyIssueFixToSchemaDoc(schemaDoc_, issue);
        if (fixed) {
            transactionBus_.BreakCoalesceChain();
        }
    } else if (issue.category == ValidationCategory::StartupScene) {
        if (!projectSettingsPath_.empty()) {
            const bool isXamlKey = (issue.propertyPath == "startupXamlPath");
            const std::string& curPath = isXamlKey
                ? projectSettings_.startupXamlPath
                : projectSettings_.startupScenePath;
            if (issue.quickFixKind == ValidationQuickFixKind::ClearReference && curPath.empty()) {
                return false;
            }
            const std::string beforeText = ReadFileUtf8(projectSettingsPath_);
            ProjectSettings nextSettings = projectSettings_;
            const std::string nextVal = (issue.quickFixKind == ValidationQuickFixKind::RelinkAsset)
                ? issue.quickFixCandidate
                : std::string{};
            if (isXamlKey) nextSettings.startupXamlPath = nextVal;
            else nextSettings.startupScenePath = nextVal;
            const std::string afterText = nextSettings.SerializeToJson();
            if (afterText == beforeText) {
                return false;
            }
            const std::filesystem::path targetPath = projectSettingsPath_;
            fixed = transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Quick Fix: " + issue.propertyPath,
                beforeText,
                afterText,
                [this, targetPath](const std::string& text) {
                    (void)WriteFileUtf8(targetPath, text);
                    (void)projectSettings_.ParseFromJson(text, nullptr);
                    SyncProjectSettingsToUi();
                }));
            if (fixed) transactionBus_.BreakCoalesceChain();
        }
    } else if (const AssetRecord* rec = assetDb_.FindByRelativePath(issue.sourcePath)) {
        const std::filesystem::path absPath = rec->absolutePath;
        const std::string relPath = rec->relativePath;
        const std::string beforeText = ReadFileUtf8(absPath);
        std::string afterText;

        if (rec->kind == AssetKind::Material) {
            const std::string val = (issue.quickFixKind == ValidationQuickFixKind::RelinkAsset)
                ? issue.quickFixCandidate
                : std::string{};
            std::string keyName;
            if (issue.propertyPath == "Material/BaseColorTex") keyName = "base_color_tex";
            else if (issue.propertyPath == "Material/NormalTex") keyName = "normal_tex";
            else if (issue.propertyPath == "Material/MetallicRoughnessTex") keyName = "metallic_roughness_tex";
            else if (issue.propertyPath == "Material/EmissiveTex") keyName = "emissive_tex";
            else if (issue.propertyPath == "Material/CustomShaderGraph") keyName = "custom_shader_graph";
            if (!keyName.empty()) {
                afterText = PatchTextKeyValueLine(beforeText, keyName, val);
            }
        } else if (rec->kind == AssetKind::Scene) {
            EditorTransactionBus tempTx;
            bridge::SchemaDocumentModel diskDoc(tempTx, schemaRegistry_);
            if (diskDoc.ParseFromText(beforeText, nullptr)) {
                if (ApplyIssueFixToSchemaDoc(diskDoc, issue)) {
                    afterText = diskDoc.SerializeToText();
                }
            }
        } else if (rec->kind == AssetKind::Sequencer) {
            TimelineClip clip;
            if (clip.ParseFromText(beforeText, nullptr)) {
                const std::string val = (issue.quickFixKind == ValidationQuickFixKind::RelinkAsset)
                    ? issue.quickFixCandidate
                    : std::string{};
                for (std::size_t ti = 0; ti < clip.spriteTracks.size(); ++ti) {
                    for (std::size_t ki = 0; ki < clip.spriteTracks[ti].keys.size(); ++ki) {
                        const std::string keyPath = "Sequencer/SpriteKey[" + std::to_string(ti) + ":" + std::to_string(ki) + "]";
                        if (issue.propertyPath == keyPath) {
                            clip.spriteTracks[ti].keys[ki].spritePath = val;
                            afterText = clip.SerializeToText();
                        }
                    }
                }
            }
        } else if (rec->kind == AssetKind::Xaml) {
            aero::XamlDomDocument dom;
            if (aero::XamlDomDocument::Parse(beforeText, dom, nullptr)) {
                const std::string val = (issue.quickFixKind == ValidationQuickFixKind::RelinkAsset)
                    ? issue.quickFixCandidate
                    : std::string{};
                bool patchedAny = false;
                for (const auto& el : dom.Elements()) {
                    const std::string tag = el.localName.empty() ? el.rawName : el.localName;
                    if (tag != "MotionView") continue;
                    const auto srcOpt = dom.GetAttributeValue(el.id, "Source");
                    if (!srcOpt || *srcOpt != issue.brokenTarget) continue;
                    if (!issue.entityName.empty() && issue.entityName != "MotionView") {
                        const auto xn = dom.GetAttributeValue(el.id, "x:Name");
                        if (!xn || *xn != issue.entityName) continue;
                    }
                    if (val.empty()) {
                        (void)dom.RemoveAttributeInPlace(el.id, "Source", nullptr);
                    } else {
                        (void)dom.SetAttributeInPlace(el.id, "Source", val, nullptr);
                    }
                    patchedAny = true;
                    break;
                }
                if (patchedAny) {
                    afterText = dom.SourceText();
                }
            }
        }

        if (!afterText.empty() && afterText != beforeText) {
            fixed = transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Quick Fix: " + relPath,
                beforeText,
                afterText,
                [this, absPath](const std::string& text) {
                    const bool wasWatching = assetDb_.IsWatcherRunning();
                    if (wasWatching) assetDb_.StopBackgroundWatcher();
                    (void)WriteFileUtf8(absPath, text);
                    (void)assetDb_.ScanWorkspace();
                    if (wasWatching) assetDb_.StartBackgroundWatcher();
                }));
            if (fixed) transactionBus_.BreakCoalesceChain();
        }
    }

    if (fixed) {
        (void)RunProjectValidation();
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncAssetBrowserToUi();
        SyncUndoHistoryToUi();
        RenderSceneViewportAndPublishTexture();
        RenderGameViewportAndPublishTexture();
        SyncStatusBarToUi();
    }
    return fixed;
}

std::size_t StudioWorkbenchSession::ApplyAllValidationQuickFixes() {
    std::size_t fixedCount = 0u;
    std::unordered_set<std::string> attempted;
    auto issueSignature = [](const ValidationIssue& iss) {
        return std::to_string(static_cast<int>(iss.category)) + "\n" +
               iss.sourcePath + "\n" +
               std::to_string(iss.entityId) + "\n" +
               iss.propertyPath + "\n" +
               iss.brokenTarget;
    };
    for (int guard = 0; guard < 128; ++guard) {
        std::string nextFixId;
        std::string nextSig;
        for (const auto& iss : lastValidationReport_.issues) {
            if (iss.quickFixKind == ValidationQuickFixKind::None) continue;
            const std::string sig = issueSignature(iss);
            if (attempted.find(sig) == attempted.end()) {
                nextFixId = iss.id;
                nextSig = sig;
                break;
            }
        }
        if (nextFixId.empty()) break;
        attempted.insert(nextSig);
        if (ApplyValidationQuickFix(nextFixId)) {
            ++fixedCount;
        }
    }
    return fixedCount;
}

} // namespace aero_studio
