#include "SessionInternal.hpp"
#include "TilemapReplayUiScope.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#include <shobjidl.h>
#ifdef GetObject
#undef GetObject
#endif
#ifdef DrawText
#undef DrawText
#endif
#ifdef PlaySound
#undef PlaySound
#endif
#endif

namespace aero_studio {

using namespace detail;

void StudioWorkbenchSession::RegisterInspectorAndSafetyCommands() {
    auto reg = [this](std::string id, EditorCommandHandler fn) {
        RegisterCommandHandler(std::move(id), std::move(fn));
    };
    auto syncAfterUndoRedo = [this]() { SyncAfterUndoRedo(); };
    auto parseKeyframeRefs = [this](const EditorCommandPayload& payload) -> std::vector<KeyframeRef> {
        return ParseSequencerKeyframeRefs(payload);
    };
    auto handlePaintCellCmd = [this](std::string_view inlineArgs, const EditorCommandPayload& payload) -> bool {
        return HandleTilemapPaintCellCommand(inlineArgs, payload);
    };

    // =========================================================================
    // W3-C: Undo History Jump Panel
    // =========================================================================
    auto historyJumpHandler = [this, syncAfterUndoRedo](const EditorCommandPayload& payload) {
        int targetCount = static_cast<int>(payload.GetExtraInt("targetUndoCount", -1));
        if (targetCount < 0 && payload.rewindIndex >= 0) {
            targetCount = payload.rewindIndex;
        }
        if (targetCount < 0) {
            const int entryIdx = static_cast<int>(payload.GetExtraInt("entryIndex", -2));
            if (entryIdx >= -1) {
                targetCount = entryIdx + 1;
            }
        }
        if (targetCount < 0) return false;
        const bool ok = transactionBus_.JumpToHistoryCount(static_cast<std::size_t>(targetCount));
        syncAfterUndoRedo();
        return ok;
    };
    reg("history_jump", historyJumpHandler);
    reg("undo_history_jump", historyJumpHandler);
    reg("history_clear", [this](const EditorCommandPayload&) {
        const bool wasDirty = IsActiveSceneDirty();
        transactionBus_.Clear();
        if (wasDirty) {
            autoSave_.MarkDirty();
        } else {
            autoSave_.MarkSaved(transactionBus_.Revision(), transactionBus_.CurrentTopCommandId());
        }
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("history_refresh", [this](const EditorCommandPayload&) {
        SyncUndoHistoryToUi();
        return true;
    });

    // =========================================================================
    // W3-C: AutoSave & Crash Recovery
    // =========================================================================
    reg("autosave_now", [this](const EditorCommandPayload&) {
        if (ActiveRuntimeBridge().IsRunning() || assetDb_.IsInPrefabIsolation()) {
            return false;
        }
        const std::string docText = !activeScenePath_.empty()
            ? schemaDoc_.SerializeToText()
            : xamlController_.SourceText();
        if (docText.empty()) return false;
        std::filesystem::path written;
        std::string err;
        const bool ok = autoSave_.SaveSnapshotNow(docText, transactionBus_.Revision(), &written, &err);
        if (ok) {
            AppendConsoleLog(ConsoleSeverity::Info, "AutoSave", "Manual snapshot saved: " + ToUtf8GenericStr(written.filename()));
        } else if (!err.empty()) {
            AppendConsoleLog(ConsoleSeverity::Warn, "AutoSave", err);
        }
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return ok;
    });
    reg("autosave_simulate_crash", [this](const EditorCommandPayload&) {
        autoSave_.SetSimulateCrashOnShutdown(true);
        AppendConsoleLog(ConsoleSeverity::Warn, "AutoSave", "Simulated unclean shutdown; recovery lock preserved");
        SyncAutoSaveToUi();
        return true;
    });
    auto autosaveRecoverHandler = [this](const EditorCommandPayload&) {
        std::string snapText;
        std::string err;
        if (!autoSave_.RecoverSnapshotText(snapText, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Error, "AutoSave", err);
            SyncAutoSaveToUi();
            return false;
        }
        bool loaded = false;
        if (!activeScenePath_.empty() || snapText.find('<') == std::string::npos) {
            loaded = schemaDoc_.ParseFromText(snapText, &err);
        } else {
            loaded = xamlController_.LoadSource(snapText, &err);
            if (loaded) SyncXamlDesignerToUi(true);
        }
        if (!loaded) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Error, "AutoSave", err);
            SyncAutoSaveToUi();
            return false;
        }
        transactionBus_.Clear();
        autoSave_.MarkDirty();
        PruneSelectedEntities();
        if (selectedEntityId_ == 0u && !schemaDoc_.Nodes().empty()) {
            selectedEntityId_ = schemaDoc_.Nodes().front().meta.nodeId;
            selectedEntityIds_ = {selectedEntityId_};
        }
        PruneLockedInspectorEntities();
        AppendConsoleLog(ConsoleSeverity::Info, "AutoSave", "Recovered unsaved document from crash-recovery snapshot");
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        RenderGameViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    };
    reg("autosave_recover", autosaveRecoverHandler);
    reg("autosave_restore", autosaveRecoverHandler);
    reg("autosave_discard", [this](const EditorCommandPayload&) {
        autoSave_.DiscardRecovery();
        AppendConsoleLog(ConsoleSeverity::Info, "AutoSave", "Discarded crash-recovery snapshot");
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("autosave_toggle", [this](const EditorCommandPayload&) {
        autoSave_.SetEnabled(!autoSave_.Config().enabled);
        (void)SavePreferencesToConfig();
        SyncAutoSaveToUi();
        return true;
    });
    reg("autosave_set_interval", [this](const EditorCommandPayload& payload) {
        const double sec = payload.GetExtraDouble("intervalSeconds", static_cast<double>(payload.floatVal));
        if (sec <= 0.0) return false;
        autoSave_.SetIntervalSeconds(sec);
        (void)SavePreferencesToConfig();
        SyncAutoSaveToUi();
        return true;
    });
    reg("autosave_set_config", [this](const EditorCommandPayload& payload) {
        AutoSaveConfig cfg = autoSave_.Config();
        cfg.enabled = payload.GetExtraBool("enabled", payload.boolVal);
        const double sec = payload.GetExtraDouble("intervalSeconds", static_cast<double>(payload.floatVal));
        if (sec > 0.0) {
            cfg.intervalSeconds = sec;
        }
        autoSave_.Configure(cfg);
        (void)SavePreferencesToConfig();
        SyncAutoSaveToUi();
        return true;
    });

    // =========================================================================
    // W3-C: Project Validator (Scan, Locate, Undoable Quick Fix)
    // =========================================================================
    auto validateProjectHandler = [this](const EditorCommandPayload&) {
        (void)RunProjectValidation();
        SyncBuildPublishStateToUi(false);
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetDiagnosticsFilter",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"validator"}}}});
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostActivateDockPane",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"diagnostics"}}}});
        }
        return true;
    };
    reg("validate_project", validateProjectHandler);
    reg("project_validate", validateProjectHandler);
    auto locateIssueHandler = [this](const EditorCommandPayload& payload) {
        const std::string issueId = !payload.textPayload.empty()
            ? payload.textPayload
            : (!payload.propPath.empty() ? payload.propPath : payload.GetExtraString("issueId", ""));
        if (issueId.empty()) return false;
        return LocateValidationIssue(issueId);
    };
    reg("validate_locate", locateIssueHandler);
    reg("validator_locate", locateIssueHandler);
    reg("validator_locate_first", [this](const EditorCommandPayload&) {
        if (lastValidationReport_.issues.empty()) {
            (void)RunProjectValidation();
        }
        if (lastValidationReport_.issues.empty()) return false;
        return LocateValidationIssue(lastValidationReport_.issues.front().id);
    });

    auto quickFixIssueHandler = [this](const EditorCommandPayload& payload) {
        const std::string issueId = !payload.textPayload.empty()
            ? payload.textPayload
            : (!payload.propPath.empty() ? payload.propPath : payload.GetExtraString("issueId", ""));
        if (issueId.empty()) return false;
        return ApplyValidationQuickFix(issueId);
    };
    reg("validate_quick_fix", quickFixIssueHandler);
    reg("validator_quick_fix", quickFixIssueHandler);

    auto validateFixAllHandler = [this](const EditorCommandPayload&) {
        return ApplyAllValidationQuickFixes() > 0u;
    };
    reg("validate_fix_all", validateFixAllHandler);
    reg("validator_quick_fix_all", [this](const EditorCommandPayload&) {
        std::size_t fixedCount = 0u;
        std::unordered_set<std::string> attempted;
        auto issueSig = [](const ValidationIssue& iss) {
            return std::to_string(static_cast<int>(iss.category)) + "\n" +
                   iss.sourcePath + "\n" +
                   std::to_string(iss.entityId) + "\n" +
                   iss.propertyPath + "\n" +
                   iss.brokenTarget;
        };
        for (int guard = 0; guard < 128; ++guard) {
            std::string nextId;
            std::string nextSig;
            for (const auto& iss : lastValidationReport_.issues) {
                if (iss.quickFixKind != ValidationQuickFixKind::RelinkAsset) continue;
                const std::string sig = issueSig(iss);
                if (attempted.find(sig) == attempted.end()) {
                    nextId = iss.id;
                    nextSig = sig;
                    break;
                }
            }
            if (nextId.empty()) break;
            attempted.insert(nextSig);
            if (ApplyValidationQuickFix(nextId)) {
                ++fixedCount;
            }
        }
        return fixedCount > 0u;
    });

    // =========================================================================
    // W3-C: Game Viewport Presets & Play Enhancements
    // =========================================================================
    auto parsePresetStr = [](std::string_view s) -> GameViewportPreset {
        if (s == "1920x1080" || s == "16:9" || s == "16:9 (1920x1080)" || s == "1080p") return GameViewportPreset::Res1920x1080;
        if (s == "1280x720" || s == "720p") return GameViewportPreset::Res1280x720;
        if (s == "16:10" || s == "16x10") return GameViewportPreset::Aspect16x10;
        if (s == "4:3" || s == "4x3") return GameViewportPreset::Aspect4x3;
        if (s == "9:16" || s == "9x16") return GameViewportPreset::Aspect9x16;
        return GameViewportPreset::FreeAspect;
    };
    reg("game_preset_free", [this](const EditorCommandPayload&) { SetGameViewportPreset(GameViewportPreset::FreeAspect); return true; });
    reg("game_preset_1080p", [this](const EditorCommandPayload&) { SetGameViewportPreset(GameViewportPreset::Res1920x1080); return true; });
    reg("game_preset_16_9", [this](const EditorCommandPayload&) { SetGameViewportPreset(GameViewportPreset::Res1920x1080); return true; });
    reg("game_preset_720p", [this](const EditorCommandPayload&) { SetGameViewportPreset(GameViewportPreset::Res1280x720); return true; });
    reg("game_preset_16_10", [this](const EditorCommandPayload&) { SetGameViewportPreset(GameViewportPreset::Aspect16x10); return true; });
    reg("game_preset_4_3", [this](const EditorCommandPayload&) { SetGameViewportPreset(GameViewportPreset::Aspect4x3); return true; });
    reg("game_preset_9_16", [this](const EditorCommandPayload&) { SetGameViewportPreset(GameViewportPreset::Aspect9x16); return true; });
    reg("game_preset_cycle", [this](const EditorCommandPayload&) {
        const int next = (static_cast<int>(gameViewportPreset_) + 1) % 6;
        SetGameViewportPreset(static_cast<GameViewportPreset>(next));
        return true;
    });
    auto setPresetHandler = [this, parsePresetStr](const EditorCommandPayload& payload) {
        const std::string p = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("preset", "Free");
        SetGameViewportPreset(parsePresetStr(p));
        return true;
    };
    reg("set_game_viewport_preset", setPresetHandler);
    reg("game_set_preset", setPresetHandler);

    auto toggleMuteHandler = [this](const EditorCommandPayload&) {
        SetGameAudioMuted(!gameMuteAudio_);
        return true;
    };
    reg("toggle_game_mute", toggleMuteHandler);
    reg("game_toggle_mute", toggleMuteHandler);
    reg("game_toggle_mute_audio", toggleMuteHandler);
    reg("game_set_mute", [this](const EditorCommandPayload& payload) {
        SetGameAudioMuted(payload.GetExtraBool("muted", payload.boolVal));
        return true;
    });

    auto toggleStatsHandler = [this](const EditorCommandPayload&) {
        SetGameStatsHudEnabled(!gameStatsHudEnabled_);
        return true;
    };
    reg("toggle_game_stats_hud", toggleStatsHandler);
    reg("game_toggle_stats", toggleStatsHandler);
    reg("game_toggle_stats_hud", toggleStatsHandler);

    auto toggleMaxHandler = [this](const EditorCommandPayload&) {
        SetGameMaximizeOnPlay(!gameMaximizeOnPlay_);
        return true;
    };
    reg("toggle_game_maximize_on_play", toggleMaxHandler);
    reg("game_toggle_maximize_on_play", toggleMaxHandler);

    // =========================================================================
    // W3-A: Specialized Asset Inspectors (.amat PBR, Texture/SpriteSheet, Audio, glTF)
    // =========================================================================
    auto trimStr = [](std::string_view sv) -> std::string_view {
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1u);
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1u);
        return sv;
    };
    auto parseFloatStr = [trimStr](std::string_view sv, float fallback, bool& okOut) -> float {
        sv = trimStr(sv);
        if (sv.empty()) { okOut = false; return fallback; }
        std::string tmp(sv);
        char* endPtr = nullptr;
        const float v = std::strtof(tmp.c_str(), &endPtr);
        if (endPtr == tmp.c_str() || !std::isfinite(v)) { okOut = false; return fallback; }
        okOut = true;
        return v;
    };
    auto parseIntStr = [trimStr](std::string_view sv, int fallback, bool& okOut) -> int {
        sv = trimStr(sv);
        if (sv.empty()) { okOut = false; return fallback; }
        std::string tmp(sv);
        char* endPtr = nullptr;
        const long v = std::strtol(tmp.c_str(), &endPtr, 10);
        if (endPtr == tmp.c_str() || *endPtr != '\0') { okOut = false; return fallback; }
        okOut = true;
        return static_cast<int>(v);
    };
    auto upsertKeyValueLine = [trimStr](std::string text, std::string_view key, std::string_view val) -> std::string {
        std::istringstream in(text);
        std::ostringstream out;
        std::string line;
        bool replaced = false;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            const std::string_view sv = trimStr(line);
            const std::size_t eq = sv.find('=');
            if (eq != std::string_view::npos && trimStr(sv.substr(0u, eq)) == key) {
                out << key << "=" << val << "\n";
                replaced = true;
            } else {
                out << line << "\n";
            }
        }
        if (!replaced) {
            out << key << "=" << val << "\n";
        }
        return out.str();
    };

    auto refreshMaterialAndViewports = [this]() {
        RenderAssetPreviewAndPublishTexture();
        SyncAssetInspectorToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
    };

    auto selectOrInspectHandler = [this](const EditorCommandPayload& payload) {
        if (payload.assetPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(payload.assetPath);
        if (!rec) return false;
        selectedProjectAssetPath_ = rec->relativePath;
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj,
                "HostSelectAssetPath",
                {aero::UnifiedValue{aero::StringValue{std::string_view{rec->relativePath}}}});
        }

        if (rec->kind == AssetKind::Scene) {
            std::error_code ec;
            if (!activeScenePath_.empty() && std::filesystem::equivalent(rec->absolutePath, activeScenePath_, ec)) {
                ShowEntityInspectorMode();
                if (rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
                }
            } else {
                SyncSceneAssetInspectorToUi(rec->relativePath);
                if (rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
                }
            }
            return true;
        }
        if (rec->kind == AssetKind::Material ||
            rec->kind == AssetKind::Texture ||
            rec->kind == AssetKind::Audio ||
            rec->kind == AssetKind::MeshGltf ||
            rec->kind == AssetKind::TileSet) {
            const bool ok = InspectAsset(rec->relativePath);
            if (ok && rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostActivateDockPane",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
            }
            return ok;
        }
        return true;
    };
    reg("select_asset", selectOrInspectHandler);
    reg("inspect_asset", [this](const EditorCommandPayload& payload) {
        if (payload.assetPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(payload.assetPath);
        if (!rec) return false;
        selectedProjectAssetPath_ = rec->relativePath;
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj,
                "HostSelectAssetPath",
                {aero::UnifiedValue{aero::StringValue{std::string_view{rec->relativePath}}}});
        }
        if (rec->kind == AssetKind::Material ||
            rec->kind == AssetKind::Texture ||
            rec->kind == AssetKind::Audio ||
            rec->kind == AssetKind::MeshGltf ||
            rec->kind == AssetKind::TileSet) {
            const bool ok = InspectAsset(rec->relativePath);
            if (ok) {
                if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostActivateDockPane",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
                }
            }
            return ok;
        }
        if (rec->kind == AssetKind::Scene) {
            SyncSceneAssetInspectorToUi(rec->relativePath);
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostActivateDockPane",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
            }
            return true;
        }
        return ExecuteCommand("open_asset", payload);
    });
    reg("show_entity_inspector", [this](const EditorCommandPayload&) {
        ShowEntityInspectorMode();
        return true;
    });
    reg("inspector_back", [this](const EditorCommandPayload&) {
        ShowEntityInspectorMode();
        return true;
    });
    reg("focus_pane_texture_inspector", [this](const EditorCommandPayload& payload) {
        if (!payload.assetPath.empty()) {
            (void)InspectAsset(payload.assetPath);
        }
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostActivateDockPane",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
        }
        return true;
    });

    auto patchInspectedMaterialKeyValues = [this, upsertKeyValueLine, refreshMaterialAndViewports](
                                               const std::vector<std::pair<std::string, std::string>>& kvs,
                                               std::string_view desc) -> bool {
        if (inspectedAssetKind_ != InspectedAssetKind::Material || inspectedAssetPath_.empty() || kvs.empty()) {
            return false;
        }
        const AssetRecord* rec = assetDb_.FindByRelativePath(inspectedAssetPath_);
        if (!rec) return false;
        const std::filesystem::path absPath = rec->absolutePath;
        const std::string beforeText = detail::ReadFileUtf8(absPath);
        std::string afterText = beforeText;
        for (const auto& [k, v] : kvs) {
            afterText = upsertKeyValueLine(std::move(afterText), k, v);
        }
        if (afterText == beforeText) return true;
        const bool ok = transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
            std::string(desc),
            beforeText,
            afterText,
            [absPath](const std::string& txt) {
                (void)detail::WriteFileUtf8(absPath, txt);
            }));
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            refreshMaterialAndViewports();
        }
        return ok;
    };

    auto applyMaterialPbrString = [trimStr, patchInspectedMaterialKeyValues](std::string_view spec) -> bool {
        if (spec.empty()) return false;
        std::vector<std::pair<std::string, std::string>> kvs;
        std::size_t pos = 0u;
        while (pos <= spec.size()) {
            const std::size_t semi = spec.find(';', pos);
            const std::string_view seg = trimStr((semi == std::string_view::npos) ? spec.substr(pos) : spec.substr(pos, semi - pos));
            pos = (semi == std::string_view::npos) ? spec.size() + 1u : semi + 1u;
            if (seg.empty()) continue;
            const std::size_t eq = seg.find('=');
            if (eq == std::string_view::npos) continue;
            const std::string k(trimStr(seg.substr(0u, eq)));
            const std::string v(trimStr(seg.substr(eq + 1u)));
            if (!k.empty()) kvs.emplace_back(k, v);
        }
        return patchInspectedMaterialKeyValues(kvs, "Edit Material PBR");
    };

    reg("material_set_pbr", [applyMaterialPbrString, patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        if (!payload.textPayload.empty() && payload.textPayload.find('=') != std::string::npos) {
            return applyMaterialPbrString(payload.textPayload);
        }
        if (payload.propPath.empty()) return false;
        const std::string val = !payload.textPayload.empty() ? payload.textPayload : std::to_string(payload.floatVal);
        return patchInspectedMaterialKeyValues({{payload.propPath, val}}, "Edit Material Property");
    });
    commandBus_.RegisterPrefixHandler("material_set_pbr:", [applyMaterialPbrString](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 17u) return false;
        return applyMaterialPbrString(cmdId.substr(17u));
    });

    auto assignShaderGraphHandler = [this, trimStr, patchInspectedMaterialKeyValues](std::string_view rawGraphPath) -> bool {
        const std::string gp(trimStr(rawGraphPath));
        if (!gp.empty()) {
            const AssetRecord* rec = assetDb_.FindByRelativePath(gp);
            if (!rec || rec->kind != AssetKind::StateGraph) {
                AppendConsoleLog(ConsoleSeverity::Error, "Material", "ShaderGraph not found: " + gp);
                return false;
            }
            return patchInspectedMaterialKeyValues({{"custom_shader_graph", rec->relativePath}}, "Assign ShaderGraph");
        }
        return patchInspectedMaterialKeyValues({{"custom_shader_graph", ""}}, "Clear ShaderGraph");
    };
    reg("material_assign_shader_graph", [assignShaderGraphHandler](const EditorCommandPayload& payload) {
        const std::string p = !payload.assetPath.empty() ? payload.assetPath : payload.textPayload;
        return assignShaderGraphHandler(p);
    });
    commandBus_.RegisterPrefixHandler("material_assign_shader_graph:", [assignShaderGraphHandler](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 29u) return assignShaderGraphHandler("");
        return assignShaderGraphHandler(cmdId.substr(29u));
    });

    auto setPreviewSubjectHandler = [this](std::string_view subj, std::int64_t intFallback = -1) -> bool {
        if (inspectedAssetKind_ != InspectedAssetKind::Material) return false;
        if (subj == "Cube" || subj == "cube" || subj == "1" || intFallback == 1) {
            activeMaterialPreviewShape_ = 1;
        } else if (subj == "Plane" || subj == "plane" || subj == "Quad" || subj == "quad" || subj == "2" || intFallback == 2) {
            activeMaterialPreviewShape_ = 2;
        } else {
            activeMaterialPreviewShape_ = 0;
        }
        RenderAssetPreviewAndPublishTexture();
        SyncAssetInspectorToUi();
        return true;
    };
    reg("material_preview_subject", [setPreviewSubjectHandler](const EditorCommandPayload& payload) {
        return setPreviewSubjectHandler(
            payload.textPayload,
            payload.GetExtraInt("intPayload", payload.GetExtraInt("intVal", -1)));
    });
    commandBus_.RegisterPrefixHandler("material_preview_subject:", [setPreviewSubjectHandler](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 25u) return false;
        return setPreviewSubjectHandler(cmdId.substr(25u), -1);
    });
    reg("mat_preview_shape", [setPreviewSubjectHandler](const EditorCommandPayload& payload) {
        return setPreviewSubjectHandler(
            payload.textPayload,
            payload.GetExtraInt("intPayload", payload.GetExtraInt("intVal", -1)));
    });

    auto saveMaterialHandler = [this, refreshMaterialAndViewports](const EditorCommandPayload&) -> bool {
        if (inspectedAssetKind_ != InspectedAssetKind::Material || inspectedAssetPath_.empty()) return false;
        if (const AssetRecord* rec = assetDb_.FindByRelativePath(inspectedAssetPath_)) {
            if (assetDb_.BakeAssetThumbnailToCache(rec->guid, nullptr)) {
                ++bakedThumbnailCount_;
            }
        }
        SyncAssetBrowserToUi();
        refreshMaterialAndViewports();
        return true;
    };
    reg("material_save", saveMaterialHandler);
    reg("mat_save", saveMaterialHandler);
    reg("mat_set_name", [patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        if (payload.textPayload.empty()) return false;
        return patchInspectedMaterialKeyValues({{"name", payload.textPayload}}, "Rename Material");
    });
    reg("mat_set_albedo", [patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        std::string val = payload.textPayload;
        if (val.empty() && (payload.extras.count("colorR") || payload.extras.count("colorG") || payload.extras.count("colorB"))) {
            const float r = static_cast<float>(payload.GetExtraDouble("colorR", 0.8));
            const float g = static_cast<float>(payload.GetExtraDouble("colorG", 0.8));
            const float b = static_cast<float>(payload.GetExtraDouble("colorB", 0.85));
            const float a = static_cast<float>(payload.GetExtraDouble("colorA", 1.0));
            char buf[96]{};
            std::snprintf(buf, sizeof(buf), "%.4f,%.4f,%.4f,%.4f", r, g, b, a);
            val = buf;
        }
        if (val.empty()) return false;
        return patchInspectedMaterialKeyValues({{"albedo", val}}, "Set Material Albedo");
    });
    reg("mat_set_emissive", [patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        std::string val = payload.textPayload;
        if (val.empty() && (payload.extras.count("colorR") || payload.extras.count("colorG") || payload.extras.count("colorB"))) {
            const float r = static_cast<float>(payload.GetExtraDouble("colorR", 0.0));
            const float g = static_cast<float>(payload.GetExtraDouble("colorG", 0.0));
            const float b = static_cast<float>(payload.GetExtraDouble("colorB", 0.0));
            char buf[96]{};
            std::snprintf(buf, sizeof(buf), "%.4f,%.4f,%.4f", r, g, b);
            val = buf;
        }
        if (val.empty()) return false;
        return patchInspectedMaterialKeyValues({{"emissive", val}}, "Set Material Emissive");
    });
    reg("mat_set_metallic", [patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        return patchInspectedMaterialKeyValues({{"metallic", std::to_string(payload.floatVal)}}, "Set Material Metallic");
    });
    reg("mat_set_roughness", [patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        return patchInspectedMaterialKeyValues({{"roughness", std::to_string(payload.floatVal)}}, "Set Material Roughness");
    });
    reg("mat_set_flags", [patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        if (payload.propPath.empty()) return false;
        std::string key = payload.propPath;
        if (key == "doubleSided") key = "double_sided";
        else if (key == "alphaBlend") key = "alpha_blend";
        return patchInspectedMaterialKeyValues({{key, payload.boolVal ? "true" : "false"}}, "Set Material Flag");
    });
    reg("mat_set_slot", [trimStr, patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        std::string slot = payload.propPath;
        if (slot.rfind("material:", 0) == 0) slot = slot.substr(9u);
        if (slot.empty()) return false;
        const std::string val(trimStr(!payload.assetPath.empty() ? std::string_view(payload.assetPath)
                                                                 : std::string_view(payload.textPayload)));
        return patchInspectedMaterialKeyValues({{slot, val}}, "Set Material Slot");
    });
    reg("mat_set_shader_param", [patchInspectedMaterialKeyValues](const EditorCommandPayload& payload) {
        std::string paramId = !payload.propPath.empty() ? payload.propPath : payload.GetExtraString("paramId");
        if (paramId.empty()) return false;
        std::string val = payload.textPayload;
        if (val.empty()) {
            if (payload.extras.count("v0")) {
                const float v0 = static_cast<float>(payload.GetExtraDouble("v0", payload.floatVal));
                const float v1 = static_cast<float>(payload.GetExtraDouble("v1", 0.0));
                const float v2 = static_cast<float>(payload.GetExtraDouble("v2", 0.0));
                const float v3 = static_cast<float>(payload.GetExtraDouble("v3", 1.0));
                const int64_t compCnt = payload.GetExtraInt("compCount", 1);
                char buf[96]{};
                if (compCnt >= 4 || std::fabs(v1) > 1e-6f || std::fabs(v2) > 1e-6f) {
                    std::snprintf(buf, sizeof(buf), "%.4f,%.4f,%.4f,%.4f", v0, v1, v2, v3);
                } else {
                    std::snprintf(buf, sizeof(buf), "%.4f", v0);
                }
                val = buf;
            } else if (payload.extras.count("colorR") || payload.extras.count("valY")) {
                const float v0 = static_cast<float>(payload.GetExtraDouble("colorR", payload.floatVal));
                const float v1 = static_cast<float>(payload.GetExtraDouble("colorG", payload.GetExtraDouble("valY", 0.0)));
                const float v2 = static_cast<float>(payload.GetExtraDouble("colorB", payload.GetExtraDouble("valZ", 0.0)));
                const float v3 = static_cast<float>(payload.GetExtraDouble("colorA", payload.GetExtraDouble("valW", 1.0)));
                char buf[96]{};
                std::snprintf(buf, sizeof(buf), "%.4f,%.4f,%.4f,%.4f", v0, v1, v2, v3);
                val = buf;
            } else {
                char buf[48]{};
                std::snprintf(buf, sizeof(buf), "%.4f", payload.floatVal);
                val = buf;
            }
        }
        return patchInspectedMaterialKeyValues({{"shader_param." + paramId, val}}, "Set Material Shader Param");
    });
    reg("mat_open_shader_graph", [this, trimStr](const EditorCommandPayload& payload) {
        std::string sgPath(trimStr(!payload.assetPath.empty() ? std::string_view(payload.assetPath)
                                                              : std::string_view(payload.textPayload)));
        if (sgPath.empty() && inspectedAssetKind_ == InspectedAssetKind::Material && !inspectedAssetPath_.empty()) {
            if (const AssetRecord* rec = assetDb_.FindByRelativePath(inspectedAssetPath_)) {
                std::istringstream iss(detail::ReadFileUtf8(rec->absolutePath));
                std::string line;
                while (std::getline(iss, line)) {
                    if (!line.empty() && line.back() == '\r') line.pop_back();
                    const auto eq = line.find('=');
                    if (eq == std::string::npos) continue;
                    const std::string_view k = trimStr(std::string_view(line).substr(0u, eq));
                    if (k == "custom_shader_graph" || k == "shaderGraph") {
                        std::string v(trimStr(std::string_view(line).substr(eq + 1u)));
                        if (v.size() >= 2u && v.front() == '"' && v.back() == '"') v = v.substr(1u, v.size() - 2u);
                        sgPath = v;
                        break;
                    }
                }
            }
        }
        if (sgPath.empty()) return false;
        EditorCommandPayload openPl{};
        openPl.assetPath = sgPath;
        return ExecuteCommand("open_asset", openPl);
    });

    auto applyAssetOrbit = [this, trimStr](std::string_view spec, const EditorCommandPayload& payload) -> bool {
        if (!inspectorShowingAsset_) return false;
        if (inspectedAssetKind_ == InspectedAssetKind::MeshGltf ||
            inspectedAssetKind_ == InspectedAssetKind::Material) {
            float dYaw = 0.0f;
            float dPitch = 0.0f;
            bool hasDelta = false;
            if (!spec.empty()) {
                const auto cm = spec.find(',');
                if (cm != std::string_view::npos) {
                    const std::string s0(trimStr(spec.substr(0u, cm)));
                    const std::string s1(trimStr(spec.substr(cm + 1u)));
                    dYaw = std::strtof(s0.c_str(), nullptr);
                    dPitch = std::strtof(s1.c_str(), nullptr);
                    hasDelta = true;
                }
            }
            if (!hasDelta && (payload.extras.count("dx") || payload.extras.count("dy"))) {
                dYaw = static_cast<float>(payload.GetExtraDouble("dx", 0.0));
                dPitch = static_cast<float>(payload.GetExtraDouble("dy", 0.0));
                hasDelta = true;
            }
            if (!hasDelta && (std::fabs(payload.pointerX) > 1e-4f || std::fabs(payload.pointerY) > 1e-4f)) {
                dYaw = payload.pointerX;
                dPitch = payload.pointerY;
                hasDelta = true;
            }
            if (!hasDelta) {
                dYaw = 18.0f;
            }
            activeGltfOrbitYawDeg_ = std::fmod(activeGltfOrbitYawDeg_ + dYaw, 360.0f);
            activeGltfOrbitPitchDeg_ = std::clamp(activeGltfOrbitPitchDeg_ + dPitch, -85.0f, 85.0f);
            if (inspectedAssetKind_ == InspectedAssetKind::Material) {
                SyncAssetInspectorToUi();
                return true;
            }
        }
        RenderAssetPreviewAndPublishTexture();
        return true;
    };
    reg("mat_preview_orbit", [applyAssetOrbit](const EditorCommandPayload& payload) {
        return applyAssetOrbit(payload.textPayload, payload);
    });
    reg("gltf_preview_orbit", [applyAssetOrbit](const EditorCommandPayload& payload) {
        return applyAssetOrbit(payload.textPayload, payload);
    });
    reg("asset_preview_orbit", [applyAssetOrbit](const EditorCommandPayload& payload) {
        return applyAssetOrbit(payload.textPayload, payload);
    });
    commandBus_.RegisterPrefixHandler("asset_preview_orbit:", [applyAssetOrbit](std::string_view cmdId, const EditorCommandPayload& payload) {
        if (cmdId.size() <= 20u) return false;
        return applyAssetOrbit(cmdId.substr(20u), payload);
    });

    auto selectGltfClipHandler = [this, trimStr](std::string_view rawClip) -> bool {
        if (!inspectorShowingAsset_ || inspectedAssetKind_ != InspectedAssetKind::MeshGltf || !activeGltfLoaded_) {
            return false;
        }
        const std::string clip(trimStr(rawClip));
        if (!clip.empty()) {
            const auto it = std::find(activeGltfDoc_.animNames.begin(), activeGltfDoc_.animNames.end(), clip);
            if (it == activeGltfDoc_.animNames.end()) return false;
        }
        activeGltfClipName_ = clip;
        activeGltfClipTimeSec_ = 0.0f;
        RenderAssetPreviewAndPublishTexture();
        SyncAssetInspectorToUi();
        SyncStatusBarToUi();
        return true;
    };
    reg("gltf_preview_select_clip", [selectGltfClipHandler](const EditorCommandPayload& payload) {
        const std::string clip = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("clipName");
        return selectGltfClipHandler(clip);
    });
    commandBus_.RegisterPrefixHandler("gltf_preview_select_clip:", [selectGltfClipHandler](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 25u) return selectGltfClipHandler("");
        return selectGltfClipHandler(cmdId.substr(25u));
    });

    reg("gltf_preview_toggle_play", [this](const EditorCommandPayload&) {
        if (!inspectorShowingAsset_ || inspectedAssetKind_ != InspectedAssetKind::MeshGltf || !activeGltfLoaded_) {
            return false;
        }
        if (activeGltfClipName_.empty() && !activeGltfDoc_.animNames.empty()) {
            activeGltfClipName_ = activeGltfDoc_.animNames.front();
        }
        activeGltfClipPlaying_ = !activeGltfClipPlaying_;
        if (activeGltfClipPlaying_ && activeGltfClipTimeSec_ <= 1e-5f) {
            activeGltfClipTimeSec_ = 0.08f;
        }
        RenderAssetPreviewAndPublishTexture();
        SyncAssetInspectorToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("gltf_save_import", [this, trimStr](const EditorCommandPayload& payload) {
        if (!inspectorShowingAsset_ || inspectedAssetKind_ != InspectedAssetKind::MeshGltf || inspectedAssetPath_.empty()) {
            return false;
        }
        float scaleVal = activeGltfImportScale_;
        bool parsedScale = false;
        if (!payload.textPayload.empty()) {
            std::string_view sv = trimStr(payload.textPayload);
            if (const auto eq = sv.find('='); eq != std::string_view::npos) {
                sv = trimStr(sv.substr(eq + 1u));
            }
            const std::string s(sv);
            char* endp = nullptr;
            const float v = std::strtof(s.c_str(), &endp);
            if (endp != s.c_str() && std::isfinite(v) && v > 0.0f) {
                scaleVal = v;
                parsedScale = true;
            }
        }
        if (!parsedScale && payload.extras.count("scale")) {
            const float v = static_cast<float>(payload.GetExtraDouble("scale", scaleVal));
            if (std::isfinite(v) && v > 0.0f) {
                scaleVal = v;
                parsedScale = true;
            }
        }
        if (!parsedScale && payload.floatVal > 0.0f && std::isfinite(payload.floatVal)) {
            scaleVal = payload.floatVal;
            parsedScale = true;
        }
        if (!parsedScale || !std::isfinite(scaleVal) || scaleVal <= 0.0f) {
            return false;
        }
        scaleVal = std::clamp(scaleVal, 0.001f, 1000.0f);

        std::filesystem::path absPath;
        if (const AssetRecord* rec = assetDb_.FindByRelativePath(inspectedAssetPath_)) {
            absPath = rec->absolutePath;
        } else if (!assetDb_.ProjectRoot().empty()) {
            absPath = assetDb_.ProjectRoot() / U8Path(inspectedAssetPath_);
        }
        if (absPath.empty() || !bridge::GltfPreviewDocument::SaveImportScale(absPath, scaleVal)) {
            return false;
        }

        activeGltfImportScale_ = scaleVal;
        activeGltfStats_.importScale = scaleVal;
        if (activeGltfLoaded_) {
            activeGltfDoc_.importScale = scaleVal;
            for (int k = 0; k < 3; ++k) {
                activeGltfStats_.boundsMin[k] = activeGltfDoc_.rawBoundsMin[k] * scaleVal;
                activeGltfStats_.boundsMax[k] = activeGltfDoc_.rawBoundsMax[k] * scaleVal;
            }
        }
        RenderAssetPreviewAndPublishTexture();
        SyncAssetInspectorToUi();
        if (HasExternalRuntimeConnected() && !ActiveRuntimeBridge().IsRunning()) {
            (void)externalRuntimeBridge_->SyncLoadScene(schemaDoc_.SerializeToText(), true);
        }
        RenderSceneViewportAndPublishTexture();
        SyncStatusBarToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "glTF",
            "Saved .import scale=" + std::to_string(scaleVal) + " for " + inspectedAssetPath_);
        return true;
    });

    reg("gltf_instantiate_in_scene", [this](const EditorCommandPayload& payload) {
        std::string relPath = !payload.assetPath.empty() ? payload.assetPath : inspectedAssetPath_;
        if (relPath.empty()) relPath = selectedProjectAssetPath_;
        if (relPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(relPath);
        if (rec) {
            if (rec->kind != AssetKind::MeshGltf) return false;
            relPath = rec->relativePath;
        }
        std::filesystem::path absPath = rec ? rec->absolutePath : std::filesystem::path{};
        if (absPath.empty() && !assetDb_.ProjectRoot().empty()) {
            absPath = assetDb_.ProjectRoot() / U8Path(relPath);
        }
        bridge::GltfPreviewDocument gDoc{};
        const bool loadedDoc = !absPath.empty() && bridge::GltfPreviewDocument::LoadFromFile(absPath, gDoc, nullptr);
        const float bottomOffset = loadedDoc ? std::max(0.0f, -gDoc.rawBoundsMin[1] * gDoc.importScale) : 0.0f;

        std::string stem = ToUtf8GenericStr(U8Path(relPath).stem());
        if (stem.empty()) stem = "GltfActor";
        const std::string entName = stem + "_" + std::to_string(schemaDoc_.NodeCount() + 1u);

        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;

        const std::uint64_t newId = working.CreateNode(entName, 0u);
        if (newId == 0u) return false;
        char posBuf[96]{};
        std::snprintf(posBuf, sizeof(posBuf), "%.4f,%.4f,%.4f", cameraTarget_.x, bottomOffset, cameraTarget_.z);
        (void)working.SetPropertyDirectWithoutUndo(newId, "Transform", "Position", posBuf);
        (void)working.AddComponentCard(newId, "MeshRenderer3D");
        (void)working.SetPropertyDirectWithoutUndo(newId, "MeshRenderer3D", "Primitive", "ExternalGltf");
        (void)working.SetPropertyDirectWithoutUndo(newId, "MeshRenderer3D", "MeshPath", relPath);
        if (loadedDoc && !gDoc.animNames.empty()) {
            (void)working.AddComponentCard(newId, "Animator3D");
            (void)working.SetPropertyDirectWithoutUndo(newId, "Animator3D", "ClipName", gDoc.animNames.front());
            (void)working.SetPropertyDirectWithoutUndo(newId, "Animator3D", "Playing", "true");
            (void)working.SetPropertyDirectWithoutUndo(newId, "Animator3D", "Loop", "true");
        }

        const std::string after = working.SerializeToText();
        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Instantiate " + entName, before, after,
                [this](const std::string& txt) {
                    (void)schemaDoc_.ParseFromText(txt, nullptr);
                    if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                    }
                }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        selectedEntityId_ = newId;
        selectedEntityIds_ = {newId};
        inspectorShowingAsset_ = false;
        inspectorShowingGraphNode_ = false;
        activeEditorMode_ = EditorContextMode::Scene;
        if (!activeScenePath_.empty()) {
            OpenOrFocusDocumentTab(activeScenePath_, DocumentAssetKind::Scene, true);
        }
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "glTF", "Instantiated " + entName + " (" + relPath + ")");
        return true;
    });

    // Texture Inspector & SpriteSheetSlicer
    auto executeSliceGrid = [this, parseIntStr](std::string_view csvArgs, const EditorCommandPayload& payload) -> bool {
        if (!activeTextureLoaded_ || activeTextureW_ == 0u || activeTextureH_ == 0u) return false;
        int cols = 4, rows = 2, pad = 0, margin = 0;
        const std::string argStr = !csvArgs.empty() ? std::string(csvArgs) : payload.textPayload;
        if (!argStr.empty()) {
            int vals[4] = {4, 2, 0, 0};
            int idx = 0;
            std::size_t pos = 0u;
            while (pos <= argStr.size() && idx < 4) {
                const std::size_t cm = argStr.find(',', pos);
                const std::string_view part = (cm == std::string_view::npos) ? std::string_view(argStr).substr(pos) : std::string_view(argStr).substr(pos, cm - pos);
                bool ok = false;
                const int iv = parseIntStr(part, 0, ok);
                if (!ok) return false;
                vals[idx++] = iv;
                if (cm == std::string_view::npos) break;
                pos = cm + 1u;
            }
            if (idx >= 1) cols = vals[0];
            if (idx >= 2) rows = vals[1];
            if (idx >= 3) pad = vals[2];
            if (idx >= 4) margin = vals[3];
        } else {
            cols = static_cast<int>(payload.GetExtraInt("cols", 4));
            rows = static_cast<int>(payload.GetExtraInt("rows", 2));
            pad = static_cast<int>(payload.GetExtraInt("padding", 0));
            margin = static_cast<int>(payload.GetExtraInt("margin", 0));
        }

        auto slices = SpriteSheetSlicer::SliceGrid(
            static_cast<int>(activeTextureW_),
            static_cast<int>(activeTextureH_),
            cols, rows, pad, margin, "sprite_");
        if (slices.empty()) {
            AppendConsoleLog(ConsoleSeverity::Error, "Texture",
                "Rejected invalid grid slice parameters (" + std::to_string(cols) + "x" + std::to_string(rows) + ")");
            return false;
        }
        activeTexSliceCols_ = cols;
        activeTexSliceRows_ = rows;
        activeTexSlicePad_ = pad;
        activeTexSliceMargin_ = margin;
        activeTextureImport_.gridCols = cols;
        activeTextureImport_.gridRows = rows;
        activeTextureImport_.texW = static_cast<int>(activeTextureW_);
        activeTextureImport_.texH = static_cast<int>(activeTextureH_);
        activeTextureImport_.slices = std::move(slices);
        activeTexSelectedSliceIdx_ = activeTextureImport_.slices.empty() ? -1 : 0;
        if (!activeTextureImport_.slices.empty()) {
            activeTexSliceCellW_ = activeTextureImport_.slices[0].pxW;
            activeTexSliceCellH_ = activeTextureImport_.slices[0].pxH;
        }
        SyncAssetInspectorToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Texture",
            "Generated " + std::to_string(activeTextureImport_.slices.size()) + " grid slices");
        return true;
    };
    reg("texture_slice_grid", [executeSliceGrid](const EditorCommandPayload& payload) {
        return executeSliceGrid("", payload);
    });
    reg("tex_slice_grid", [executeSliceGrid](const EditorCommandPayload& payload) {
        return executeSliceGrid("", payload);
    });
    commandBus_.RegisterPrefixHandler("texture_slice_grid:", [executeSliceGrid](std::string_view cmdId, const EditorCommandPayload& payload) {
        if (cmdId.size() <= 19u) return false;
        return executeSliceGrid(cmdId.substr(19u), payload);
    });

    auto executeSliceCellSize = [this, parseIntStr](const EditorCommandPayload& payload) -> bool {
        if (!activeTextureLoaded_ || activeTextureW_ == 0u || activeTextureH_ == 0u) return false;
        int cellW = activeTexSliceCellW_ > 0 ? activeTexSliceCellW_ : 64;
        int cellH = activeTexSliceCellH_ > 0 ? activeTexSliceCellH_ : 64;
        int pad = activeTexSlicePad_;
        int margin = activeTexSliceMargin_;
        bool skipEmpty = true;
        if (!payload.textPayload.empty()) {
            int vals[5] = {cellW, cellH, pad, margin, 1};
            int idx = 0;
            std::size_t pos = 0u;
            while (pos <= payload.textPayload.size() && idx < 5) {
                const std::size_t cm = payload.textPayload.find(',', pos);
                const std::string_view part = (cm == std::string_view::npos) ? std::string_view(payload.textPayload).substr(pos) : std::string_view(payload.textPayload).substr(pos, cm - pos);
                bool ok = false;
                const int iv = parseIntStr(part, 0, ok);
                if (!ok) return false;
                vals[idx++] = iv;
                if (cm == std::string_view::npos) break;
                pos = cm + 1u;
            }
            if (idx >= 1) cellW = vals[0];
            if (idx >= 2) cellH = vals[1];
            if (idx >= 3) pad = vals[2];
            if (idx >= 4) margin = vals[3];
            if (idx >= 5) skipEmpty = (vals[4] != 0);
        } else {
            cellW = static_cast<int>(payload.GetExtraInt("cellW", cellW));
            cellH = static_cast<int>(payload.GetExtraInt("cellH", cellH));
            pad = static_cast<int>(payload.GetExtraInt("padding", pad));
            margin = static_cast<int>(payload.GetExtraInt("margin", margin));
            skipEmpty = payload.GetExtraBool("skipEmpty", true);
        }
        const std::string prefix = payload.GetExtraString("prefix", "sprite_");
        auto slices = SpriteSheetSlicer::SliceByCellSize(
            static_cast<int>(activeTextureW_),
            static_cast<int>(activeTextureH_),
            cellW, cellH, pad, margin, 0, 0, skipEmpty,
            activeTextureRgba_.empty() ? nullptr : activeTextureRgba_.data(),
            static_cast<std::uint8_t>(std::clamp(activeTexAlphaThresh_, 0, 254)),
            prefix);
        if (slices.empty()) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Texture",
                "Cell-size slicer produced 0 non-empty slices (" + std::to_string(cellW) + "x" + std::to_string(cellH) + ")");
            return false;
        }
        activeTexSliceCellW_ = cellW;
        activeTexSliceCellH_ = cellH;
        activeTexSlicePad_ = pad;
        activeTexSliceMargin_ = margin;
        activeTextureImport_.texW = static_cast<int>(activeTextureW_);
        activeTextureImport_.texH = static_cast<int>(activeTextureH_);
        activeTextureImport_.gridCols = std::max(1, (static_cast<int>(activeTextureW_) - 2 * margin + pad) / std::max(1, cellW + pad));
        activeTextureImport_.gridRows = std::max(1, (static_cast<int>(activeTextureH_) - 2 * margin + pad) / std::max(1, cellH + pad));
        activeTextureImport_.slices = std::move(slices);
        activeTexSelectedSliceIdx_ = 0;
        SyncAssetInspectorToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Texture",
            "Generated " + std::to_string(activeTextureImport_.slices.size()) + " cell-size slices (" + std::to_string(cellW) + "x" + std::to_string(cellH) + ")");
        return true;
    };
    reg("tex_slice_cellsize", executeSliceCellSize);
    reg("texture_slice_cellsize", executeSliceCellSize);

    auto executeSliceAuto = [this, parseIntStr](const EditorCommandPayload& payload) -> bool {
        if (!activeTextureLoaded_ || activeTextureW_ == 0u || activeTextureH_ == 0u || activeTextureRgba_.empty()) return false;
        int alphaThresh = activeTexAlphaThresh_;
        int minSize = 4;
        int mergeGap = 1;
        if (!payload.textPayload.empty()) {
            int vals[3] = {alphaThresh, minSize, mergeGap};
            int idx = 0;
            std::size_t pos = 0u;
            while (pos <= payload.textPayload.size() && idx < 3) {
                const std::size_t cm = payload.textPayload.find(',', pos);
                const std::string_view part = (cm == std::string_view::npos) ? std::string_view(payload.textPayload).substr(pos) : std::string_view(payload.textPayload).substr(pos, cm - pos);
                bool ok = false;
                const int iv = parseIntStr(part, 0, ok);
                if (ok) vals[idx++] = iv;
                if (cm == std::string_view::npos) break;
                pos = cm + 1u;
            }
            if (idx >= 1) alphaThresh = std::clamp(vals[0], 0, 254);
            if (idx >= 2) minSize = std::max(1, vals[1]);
            if (idx >= 3) mergeGap = std::clamp(vals[2], 0, 16);
        } else {
            alphaThresh = std::clamp(static_cast<int>(payload.GetExtraInt("alpha", alphaThresh)), 0, 254);
            minSize = std::max(1, static_cast<int>(payload.GetExtraInt("minSize", 4)));
            mergeGap = std::clamp(static_cast<int>(payload.GetExtraInt("mergeGap", 1)), 0, 16);
        }
        const std::string prefix = payload.GetExtraString("prefix", "sprite_");
        auto slices = SpriteSheetSlicer::AutoSliceByAlpha(
            activeTextureRgba_.data(),
            static_cast<int>(activeTextureW_),
            static_cast<int>(activeTextureH_),
            static_cast<std::uint8_t>(alphaThresh),
            minSize,
            mergeGap,
            prefix);
        if (slices.empty()) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Texture", "Auto-slice found 0 alpha islands");
            return false;
        }
        activeTexAlphaThresh_ = alphaThresh;
        activeTextureImport_.texW = static_cast<int>(activeTextureW_);
        activeTextureImport_.texH = static_cast<int>(activeTextureH_);
        activeTextureImport_.gridCols = 0;
        activeTextureImport_.gridRows = 0;
        activeTextureImport_.slices = std::move(slices);
        activeTexSelectedSliceIdx_ = 0;
        SyncAssetInspectorToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Texture",
            "Auto-sliced " + std::to_string(activeTextureImport_.slices.size()) + " alpha islands");
        return true;
    };
    reg("tex_slice_auto", executeSliceAuto);
    reg("texture_slice_auto", executeSliceAuto);

    reg("tex_slice_select", [this](const EditorCommandPayload& payload) {
        if (!activeTextureLoaded_) return false;
        if (activeTextureImport_.slices.empty()) {
            activeTexSelectedSliceIdx_ = -1;
            SyncAssetInspectorToUi();
            return true;
        }
        if (payload.extras.count("index") || !payload.textPayload.empty()) {
            int idx = static_cast<int>(payload.GetExtraInt("index", -1));
            if (!payload.textPayload.empty() && !payload.extras.count("index")) {
                idx = std::atoi(payload.textPayload.c_str());
            }
            if (idx < 0) {
                activeTexSelectedSliceIdx_ = -1;
            } else {
                activeTexSelectedSliceIdx_ = std::clamp(idx, 0, static_cast<int>(activeTextureImport_.slices.size()) - 1);
            }
            SyncAssetInspectorToUi();
            return true;
        }
        // Select by normalized UV pointer click
        const float u = static_cast<float>(payload.GetExtraDouble("u", payload.pointerX));
        const float v = static_cast<float>(payload.GetExtraDouble("v", payload.pointerY));
        int found = -1;
        float bestArea = 1e9f;
        for (std::size_t i = 0u; i < activeTextureImport_.slices.size(); ++i) {
            const auto& sl = activeTextureImport_.slices[i];
            if (u >= sl.u0 && u <= sl.u1 && v >= sl.v0 && v <= sl.v1) {
                const float area = (sl.u1 - sl.u0) * (sl.v1 - sl.v0);
                if (area < bestArea) {
                    bestArea = area;
                    found = static_cast<int>(i);
                }
            }
        }
        activeTexSelectedSliceIdx_ = found;
        SyncAssetInspectorToUi();
        return true;
    });

    reg("tex_slice_update", [this](const EditorCommandPayload& payload) {
        if (!activeTextureLoaded_ || activeTextureW_ == 0u || activeTextureH_ == 0u) return false;
        const int idx = static_cast<int>(payload.GetExtraInt("index", activeTexSelectedSliceIdx_));
        if (idx < 0 || idx >= static_cast<int>(activeTextureImport_.slices.size())) return false;
        auto& sl = activeTextureImport_.slices[static_cast<std::size_t>(idx)];
        if (payload.extras.count("name")) {
            const std::string nm = payload.GetExtraString("name");
            if (!nm.empty()) sl.name = nm;
        }
        if (payload.extras.count("pxX")) sl.pxX = static_cast<int>(payload.GetExtraInt("pxX", sl.pxX));
        if (payload.extras.count("pxY")) sl.pxY = static_cast<int>(payload.GetExtraInt("pxY", sl.pxY));
        if (payload.extras.count("pxW")) sl.pxW = static_cast<int>(payload.GetExtraInt("pxW", sl.pxW));
        if (payload.extras.count("pxH")) sl.pxH = static_cast<int>(payload.GetExtraInt("pxH", sl.pxH));
        if (payload.extras.count("pivotX")) sl.pivotX = static_cast<float>(payload.GetExtraDouble("pivotX", sl.pivotX));
        if (payload.extras.count("pivotY")) sl.pivotY = static_cast<float>(payload.GetExtraDouble("pivotY", sl.pivotY));
        SpriteSheetSlicer::RecomputeSliceUvs(sl, static_cast<int>(activeTextureW_), static_cast<int>(activeTextureH_));
        activeTexSelectedSliceIdx_ = idx;
        SyncAssetInspectorToUi();
        return true;
    });

    reg("tex_slice_add", [this](const EditorCommandPayload& payload) {
        if (!activeTextureLoaded_ || activeTextureW_ == 0u || activeTextureH_ == 0u) return false;
        const int w = static_cast<int>(activeTextureW_);
        const int h = static_cast<int>(activeTextureH_);
        const int defW = std::clamp(activeTexSliceCellW_ > 0 ? activeTexSliceCellW_ : 64, 4, w);
        const int defH = std::clamp(activeTexSliceCellH_ > 0 ? activeTexSliceCellH_ : 64, 4, h);
        SpriteSliceRect sl{};
        sl.name = payload.GetExtraString("name", "sprite_" + std::to_string(activeTextureImport_.slices.size()));
        sl.pxW = static_cast<int>(payload.GetExtraInt("pxW", defW));
        sl.pxH = static_cast<int>(payload.GetExtraInt("pxH", defH));
        sl.pxX = static_cast<int>(payload.GetExtraInt("pxX", std::max(0, (w - sl.pxW) / 2)));
        sl.pxY = static_cast<int>(payload.GetExtraInt("pxY", std::max(0, (h - sl.pxH) / 2)));
        sl.pivotX = static_cast<float>(payload.GetExtraDouble("pivotX", 0.5));
        sl.pivotY = static_cast<float>(payload.GetExtraDouble("pivotY", 0.5));
        SpriteSheetSlicer::RecomputeSliceUvs(sl, w, h);
        activeTextureImport_.texW = w;
        activeTextureImport_.texH = h;
        activeTextureImport_.slices.push_back(std::move(sl));
        activeTexSelectedSliceIdx_ = static_cast<int>(activeTextureImport_.slices.size()) - 1;
        SyncAssetInspectorToUi();
        return true;
    });

    reg("tex_slice_delete", [this](const EditorCommandPayload& payload) {
        if (!activeTextureLoaded_ || activeTextureImport_.slices.empty()) return false;
        const int idx = static_cast<int>(payload.GetExtraInt("index", activeTexSelectedSliceIdx_));
        if (idx < 0 || idx >= static_cast<int>(activeTextureImport_.slices.size())) return false;
        activeTextureImport_.slices.erase(activeTextureImport_.slices.begin() + idx);
        if (activeTextureImport_.slices.empty()) {
            activeTexSelectedSliceIdx_ = -1;
        } else {
            activeTexSelectedSliceIdx_ = std::min(idx, static_cast<int>(activeTextureImport_.slices.size()) - 1);
        }
        SyncAssetInspectorToUi();
        return true;
    });

    reg("tex_slice_clear", [this](const EditorCommandPayload&) {
        if (!activeTextureLoaded_) return false;
        activeTextureImport_.slices.clear();
        activeTexSelectedSliceIdx_ = -1;
        SyncAssetInspectorToUi();
        return true;
    });

    reg("tex_slice_set_all_pivots", [this](const EditorCommandPayload& payload) {
        if (!activeTextureLoaded_ || activeTextureImport_.slices.empty()) return false;
        const float px = std::clamp(static_cast<float>(payload.GetExtraDouble("pivotX", 0.5)), 0.0f, 1.0f);
        const float py = std::clamp(static_cast<float>(payload.GetExtraDouble("pivotY", 0.5)), 0.0f, 1.0f);
        for (auto& sl : activeTextureImport_.slices) {
            sl.pivotX = px;
            sl.pivotY = py;
        }
        SyncAssetInspectorToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Texture",
            "Applied pivot (" + std::to_string(px) + ", " + std::to_string(py) + ") to all " +
            std::to_string(activeTextureImport_.slices.size()) + " slices");
        return true;
    });

    auto executeSliceNinePatch = [this, parseIntStr](std::string_view csvArgs, const EditorCommandPayload& payload) -> bool {
        if (!activeTextureLoaded_ || activeTextureW_ == 0u || activeTextureH_ == 0u) return false;
        int left = 8, right = 8, top = 8, bottom = 8;
        const std::string argStr = !csvArgs.empty() ? std::string(csvArgs) : payload.textPayload;
        if (!argStr.empty()) {
            int vals[4] = {8, 8, 8, 8};
            int idx = 0;
            std::size_t pos = 0u;
            while (pos <= argStr.size() && idx < 4) {
                const std::size_t cm = argStr.find(',', pos);
                const std::string_view part = (cm == std::string_view::npos) ? std::string_view(argStr).substr(pos) : std::string_view(argStr).substr(pos, cm - pos);
                bool ok = false;
                const int iv = parseIntStr(part, 0, ok);
                if (!ok) return false;
                vals[idx++] = iv;
                if (cm == std::string_view::npos) break;
                pos = cm + 1u;
            }
            if (idx < 4) return false;
            left = vals[0]; right = vals[1]; top = vals[2]; bottom = vals[3];
        } else {
            left = static_cast<int>(payload.GetExtraInt("left", 8));
            right = static_cast<int>(payload.GetExtraInt("right", 8));
            top = static_cast<int>(payload.GetExtraInt("top", 8));
            bottom = static_cast<int>(payload.GetExtraInt("bottom", 8));
        }

        auto slices = SpriteSheetSlicer::SliceNinePatch(
            static_cast<int>(activeTextureW_),
            static_cast<int>(activeTextureH_),
            left, right, top, bottom, "slice9_");
        if (slices.empty()) {
            AppendConsoleLog(ConsoleSeverity::Error, "Texture", "Rejected invalid 9-patch slice borders");
            return false;
        }
        activeTexNineL_ = left;
        activeTexNineR_ = right;
        activeTexNineT_ = top;
        activeTexNineB_ = bottom;
        activeTextureImport_.texW = static_cast<int>(activeTextureW_);
        activeTextureImport_.texH = static_cast<int>(activeTextureH_);
        activeTextureImport_.slices = std::move(slices);
        SyncAssetInspectorToUi();
        return true;
    };
    reg("texture_slice_nine_patch", [executeSliceNinePatch](const EditorCommandPayload& payload) {
        return executeSliceNinePatch("", payload);
    });
    reg("tex_slice_ninepatch", [executeSliceNinePatch](const EditorCommandPayload& payload) {
        return executeSliceNinePatch("", payload);
    });
    commandBus_.RegisterPrefixHandler("texture_slice_nine_patch:", [executeSliceNinePatch](std::string_view cmdId, const EditorCommandPayload& payload) {
        if (cmdId.size() <= 25u) return false;
        return executeSliceNinePatch(cmdId.substr(25u), payload);
    });

    auto applyTextureImportSettings = [this, trimStr, parseFloatStr](std::string_view spec, const EditorCommandPayload& payload) -> bool {
        if (!activeTextureLoaded_) return false;
        const std::string raw = !spec.empty() ? std::string(spec) : payload.textPayload;
        if (!raw.empty() && raw.find('=') != std::string::npos) {
            bool any = false;
            std::size_t pos = 0u;
            while (pos <= raw.size()) {
                const std::size_t sep = raw.find_first_of(",;", pos);
                const std::string_view seg = trimStr((sep == std::string_view::npos) ? std::string_view(raw).substr(pos) : std::string_view(raw).substr(pos, sep - pos));
                pos = (sep == std::string_view::npos) ? raw.size() + 1u : sep + 1u;
                const std::size_t eq = seg.find('=');
                if (eq == std::string_view::npos) continue;
                const std::string_view k = trimStr(seg.substr(0u, eq));
                const std::string_view v = trimStr(seg.substr(eq + 1u));
                if (k == "filter") {
                    activeTextureImport_.filter = (v == "nearest" || v == "Nearest") ? "nearest" : "linear";
                    any = true;
                } else if (k == "wrap") {
                    activeTextureImport_.wrap = (v == "clamp" || v == "Clamp") ? "clamp" : "repeat";
                    any = true;
                } else if (k == "srgb") {
                    activeTextureImport_.srgb = (v == "1" || v == "true" || v == "True");
                    any = true;
                } else if (k == "ppu") {
                    bool ok = false;
                    const float ppu = parseFloatStr(v, 100.0f, ok);
                    if (ok && ppu > 0.0f) {
                        activeTextureImport_.pixelsPerUnit = ppu;
                        any = true;
                    }
                }
            }
            if (any) SyncAssetInspectorToUi();
            return any;
        }
        if (payload.propPath == "filter") {
            activeTextureImport_.filter = (payload.textPayload == "nearest" || payload.textPayload == "Nearest") ? "nearest" : "linear";
        } else if (payload.propPath == "wrap") {
            activeTextureImport_.wrap = (payload.textPayload == "clamp" || payload.textPayload == "Clamp") ? "clamp" : "repeat";
        } else if (payload.propPath == "srgb") {
            activeTextureImport_.srgb = payload.boolVal;
        } else if (payload.propPath == "ppu") {
            if (payload.floatVal > 0.0f && std::isfinite(payload.floatVal)) {
                activeTextureImport_.pixelsPerUnit = payload.floatVal;
            }
        } else {
            return false;
        }
        SyncAssetInspectorToUi();
        return true;
    };
    reg("texture_set_import", [applyTextureImportSettings](const EditorCommandPayload& payload) {
        return applyTextureImportSettings("", payload);
    });
    reg("tex_set_import", [applyTextureImportSettings](const EditorCommandPayload& payload) {
        return applyTextureImportSettings("", payload);
    });
    commandBus_.RegisterPrefixHandler("texture_set_import:", [applyTextureImportSettings](std::string_view cmdId, const EditorCommandPayload& payload) {
        if (cmdId.size() <= 19u) return false;
        return applyTextureImportSettings(cmdId.substr(19u), payload);
    });

    auto saveTextureImportHandler = [this](const EditorCommandPayload&) -> bool {
        if (!activeTextureLoaded_ || inspectedAssetPath_.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(inspectedAssetPath_);
        if (!rec) return false;
        const std::filesystem::path absPath = rec->absolutePath;
        const std::string relPath = rec->relativePath;
        const realscript::text::AssetGuid assetGuid = rec->guid;
        rec = nullptr;

        std::filesystem::path importPath = absPath;
        importPath += ".import";

        activeTextureImport_.guid = assetGuid.toString();
        if (activeTextureImport_.importer.empty()) activeTextureImport_.importer = "texture2d";
        if (activeTextureImport_.texW <= 0) activeTextureImport_.texW = static_cast<int>(activeTextureW_);
        if (activeTextureImport_.texH <= 0) activeTextureImport_.texH = static_cast<int>(activeTextureH_);

        const std::string beforeText = ReadFileUtf8(importPath);
        std::string afterText = SpriteSheetSlicer::SerializeTextureImportToText(activeTextureImport_);
        if (!activeTextureImport_.slices.empty()) {
            afterText += "# @slice count=" + std::to_string(activeTextureImport_.slices.size()) +
                         " nine_slice=" + std::to_string(activeTexNineL_) + "," +
                         std::to_string(activeTexNineR_) + "," +
                         std::to_string(activeTexNineT_) + "," +
                         std::to_string(activeTexNineB_) + "\n";
        }
        // If a PNG was already bound before it was sliced, initialize its empty
        // tilemaps from the authored grid. Never silently reinterpret painted cells.
        const std::string label = "Save Texture .import (" + relPath + ")";
        std::vector<std::unique_ptr<IEditorCommand>> changes;
        changes.push_back(std::make_unique<LambdaTextPatchCommand>(
            label, beforeText, afterText, [importPath](const std::string& txt) {
                (void)WriteFileUtf8(importPath, txt);
            }));
        const int cols = activeTextureImport_.gridCols;
        const int rows = activeTextureImport_.gridRows;
        if (cols > 0 && rows > 0 && cols <= 128 && rows <= 128 && !activeTextureImport_.slices.empty()) {
            const std::string beforeScene = schemaDoc_.SerializeToText();
            EditorTransactionBus tempTx;
            bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
            if (working.ParseFromText(beforeScene, nullptr)) {
                const auto hasPaint = [this](std::uint64_t id, const TilemapDocInfo& info) {
                    if (info.width <= 0 || info.height <= 0 || info.width * info.height > 262144) return true;
                    const int layers = info.isLegacyTilemap2D ? info.layerCount : 1;
                    for (int index = 0; index < layers; ++index) {
                        const auto cells = ReadTilemapLayerCellsOrChunks(schemaDoc_, id, index, info.width, info.height);
                        if (std::any_of(cells.begin(), cells.end(), [](int tile) { return tile > 0; })) return true;
                    }
                    return false;
                };
                bool initialized = false;
                for (const auto& node : schemaDoc_.Nodes()) {
                    const auto id = node.meta.nodeId;
                    const auto tm = ReadTilemapDocInfo(schemaDoc_, id);
                    if (!tm.present || tm.tilesetPath != relPath || !tm.tileSetPath.empty() ||
                        IsNodeOrAncestorLocked(schemaDoc_, id)) continue;
                    const char* card = tm.isGridEntity ? "TilemapGrid"
                        : (tm.isLayerEntity ? "TilemapLayer" : "Tilemap2D");
                    // Inherited layers follow the grid; only their own override can be initialized.
                    if (tm.isLayerEntity && (schemaDoc_.GetPropertyValue(id, card, "TilesetPath").empty() ||
                                            tm.layerKind != 0)) continue;
                    if (tm.tilesetCols == cols && tm.tilesetRows == rows) continue;
                    if (tm.isLayerEntity) {
                        const auto ownCols = schemaDoc_.GetPropertyValue(id, card, "TilesetCols");
                        const auto ownRows = schemaDoc_.GetPropertyValue(id, card, "TilesetRows");
                        if ((!ownCols.empty() && ownCols != "0" && ownCols != "4") ||
                            (!ownRows.empty() && ownRows != "0" && ownRows != "4")) continue;
                    } else if (tm.tilesetCols != 4 || tm.tilesetRows != 4) {
                        continue;
                    }
                    bool hasAuthoredCells = !tm.isGridEntity && hasPaint(id, tm);
                    if (tm.isGridEntity) {
                        for (const auto layer : CollectGridTilemapLayerIds(schemaDoc_, id)) {
                            const auto li = ReadTilemapDocInfo(schemaDoc_, layer);
                            if (li.layerKind == 0 && schemaDoc_.GetPropertyValue(layer, "TilemapLayer", "TilesetPath").empty() &&
                                hasPaint(layer, li)) {
                                hasAuthoredCells = true;
                                break;
                            }
                        }
                    }
                    if (hasAuthoredCells) continue;
                    (void)working.SetPropertyDirectWithoutUndo(id, card, "TilesetCols", std::to_string(cols));
                    (void)working.SetPropertyDirectWithoutUndo(id, card, "TilesetRows", std::to_string(rows));
                    initialized = true;
                }
                if (initialized) {
                    const std::string afterScene = working.SerializeToText();
                    if (afterScene != beforeScene) {
                        changes.push_back(std::make_unique<LambdaTextPatchCommand>(
                            "Initialize tilemap atlas dimensions", beforeScene, afterScene,
                            [this](const std::string& txt) {
                                (void)schemaDoc_.ParseFromText(txt, nullptr);
                                if (HasExternalRuntimeConnected() && !ActiveRuntimeBridge().IsRunning()) {
                                    (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                                }
                            }));
                    }
                }
            }
        }
        const bool ok = changes.size() == 1u
            ? transactionBus_.Commit(std::move(changes.front()))
            : transactionBus_.Commit(std::make_unique<BatchCompositeCommand>(label, std::move(changes)));
        if (!ok) return false;
        transactionBus_.BreakCoalesceChain();

        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        (void)assetDb_.ScanWorkspace();
        if (const AssetRecord* rescanned = assetDb_.FindByRelativePath(relPath)) {
            if (assetDb_.BakeAssetThumbnailToCache(rescanned->guid, nullptr)) {
                ++bakedThumbnailCount_;
            }
        }
        if (wasWatching) assetDb_.StartBackgroundWatcher();

        SyncAssetBrowserToUi();
        SyncAssetInspectorToUi();
        SyncTilemapPaletteToUi();
        RenderSceneViewportAndPublishTexture();
        RenderGameViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Texture",
            "Saved .import sidecar for " + relPath +
            " (" + std::to_string(activeTextureImport_.slices.size()) + " slices)");
        return true;
    };
    reg("texture_save_import", saveTextureImportHandler);
    reg("tex_save_import", saveTextureImportHandler);

    // Audio Preview & Audition
    reg("audio_preview_play", [this](const EditorCommandPayload&) {
        if (!activeAudioLoaded_ || inspectedAssetPath_.empty()) return false;
        if (activeAudioScrubNorm_ >= 0.99f) {
            activeAudioScrubNorm_ = 0.0f;
        }
        audioPreviewPlaying_ = true;
#ifdef _WIN32
        if (!config_.headless && !assetDb_.ProjectRoot().empty()) {
            const std::filesystem::path absWav = assetDb_.ProjectRoot() / U8Path(inspectedAssetPath_);
            std::error_code wec;
            if (std::filesystem::exists(absWav, wec)) {
                (void)PlaySoundW(absWav.wstring().c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
            }
        }
#endif
        SyncAssetInspectorToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Audio", "Auditioning audio: " + inspectedAssetPath_);
        return true;
    });
    reg("audio_preview_stop", [this](const EditorCommandPayload&) {
        audioPreviewPlaying_ = false;
#ifdef _WIN32
        if (!config_.headless) {
            (void)PlaySoundW(nullptr, nullptr, 0);
        }
#endif
        SyncAssetInspectorToUi();
        if (!inspectedAssetPath_.empty()) {
            AppendConsoleLog(ConsoleSeverity::Info, "Audio", "Stopped audio audition: " + inspectedAssetPath_);
        }
        return true;
    });
    reg("audio_preview_scrub", [this](const EditorCommandPayload& payload) {
        if (!activeAudioLoaded_) return false;
        const float rawPos = payload.extras.count("floatPayload")
            ? static_cast<float>(payload.GetExtraDouble("floatPayload", payload.floatVal))
            : payload.floatVal;
        activeAudioScrubNorm_ = std::isfinite(rawPos) ? std::clamp(rawPos, 0.0f, 1.0f) : 0.0f;
        (void)InvokeShellMethod(
            appHost_, "HostSetAudioScrubPosition",
            {aero::UnifiedValue{aero::FloatValue{activeAudioScrubNorm_}}});
        SyncAssetInspectorToUi();
        return true;
    });

#include "SessionXamlLiveTreeCommands.inl"

    // Live Game/Preview Viewport Pointer Forwarding (for StandaloneUiPreviewRunner & External Runtime Host)
    auto forwardGamePointer = [this](bridge::ViewportInputEvent::Kind kind, const EditorCommandPayload& payload) {
        bridge::ViewportInputEvent ev{};
        ev.kind = kind;
        const bool hasPtr = payload.GetExtraBool("hasPointer", false) ||
                            std::fabs(payload.pointerX) > 1e-6f ||
                            std::fabs(payload.pointerY) > 1e-6f;
        ev.normX = hasPtr ? payload.pointerX : 0.5f;
        ev.normY = hasPtr ? payload.pointerY : 0.5f;
        ev.button = payload.button;
        ev.modifiers = static_cast<std::uint32_t>(payload.modifiers);
        ev.wheelDelta = payload.wheelDelta;
        if (xamlInlinePreviewActive_ && uiPreviewRunner_) {
            uiPreviewRunner_->SendPointerEvent(ev);
            RenderXamlPreviewViewportIfNeeded(true);
            for (const auto& item : uiPreviewRunner_->DrainLogs()) {
                ConsoleSeverity sev = ConsoleSeverity::Info;
                if (item.severity >= 2) sev = ConsoleSeverity::Error;
                else if (item.severity == 1) sev = ConsoleSeverity::Warn;
                AppendConsoleLog(sev, "UISandbox", item.message);
            }
            return true;
        }
        ActiveRuntimeBridge().SendPointerEvent(ev);
        RenderGameViewportAndPublishTexture();
        DrainRuntimeDiagnosticsToConsole();
        return true;
    };
    reg("game_viewport_pointer_down", [forwardGamePointer](const EditorCommandPayload& payload) {
        return forwardGamePointer(bridge::ViewportInputEvent::Kind::PointerDown, payload);
    });
    reg("game_viewport_pointer_move", [forwardGamePointer](const EditorCommandPayload& payload) {
        return forwardGamePointer(bridge::ViewportInputEvent::Kind::PointerMove, payload);
    });
    reg("game_viewport_pointer_up", [forwardGamePointer](const EditorCommandPayload& payload) {
        return forwardGamePointer(bridge::ViewportInputEvent::Kind::PointerUp, payload);
    });
    reg("game_viewport_wheel", [forwardGamePointer](const EditorCommandPayload& payload) {
        return forwardGamePointer(bridge::ViewportInputEvent::Kind::Wheel, payload);
    });

    // =========================================================================
    // Phase 8 / Workbench 2.0 Direct-Manipulation E2E Command Handlers
    // =========================================================================
    auto splitCsvViews = [trimStr](std::string_view raw) {
        std::vector<std::string_view> parts;
        std::size_t pos = 0u;
        while (pos <= raw.size()) {
            const std::size_t cm = raw.find(',', pos);
            const std::string_view seg = trimStr(
                (cm == std::string_view::npos) ? raw.substr(pos) : raw.substr(pos, cm - pos));
            parts.push_back(seg);
            if (cm == std::string_view::npos) break;
            pos = cm + 1u;
        }
        return parts;
    };

    // NodeGraph 2.0
    commandBus_.RegisterPrefixHandler("graph_rmb_search_create:", [this, trimStr](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 24u) return false;
        const std::string_view kind = trimStr(cmdId.substr(24u));
        if (kind.empty()) return false;
        const auto existingNodes = graphEditor_.BuildViewNodes();
        const std::size_t idx = existingNodes.size();
        const float nx = 140.0f + static_cast<float>((idx % 3u) * 140u);
        const float ny = 90.0f + static_cast<float>(((idx / 3u) % 2u) * 120u);
        const std::string addedId = graphEditor_.AddNode(kind, nx, ny);
        if (addedId.empty()) return false;
        transactionBus_.BreakCoalesceChain();
        selectedGraphNodeId_ = addedId;
        selectedGraphNodeIds_ = {addedId};
        if (!inspectorLocked_) {
            inspectorShowingGraphNode_ = true;
            inspectorShowingAsset_ = false;
        }
        SyncVisualGraphToUi();
        SyncInspectorToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Graph", "RMB created node '" + addedId + "' (" + std::string(kind) + ")");
        return true;
    });

    commandBus_.RegisterPrefixHandler("graph_box_select:", [this, splitCsvViews, parseFloatStr](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 17u) return false;
        const auto parts = splitCsvViews(cmdId.substr(17u));
        if (parts.size() < 4u) return false;
        bool ok0 = false, ok1 = false, ok2 = false, ok3 = false;
        const float x0 = parseFloatStr(parts[0], 0.0f, ok0);
        const float y0 = parseFloatStr(parts[1], 0.0f, ok1);
        const float x1 = parseFloatStr(parts[2], 0.0f, ok2);
        const float y1 = parseFloatStr(parts[3], 0.0f, ok3);
        if (!ok0 || !ok1 || !ok2 || !ok3) return false;

        const float minX = std::min(x0, x1);
        const float maxX = std::max(x0, x1);
        const float minY = std::min(y0, y1);
        const float maxY = std::max(y0, y1);
        if (maxX - minX <= 1e-3f || maxY - minY <= 1e-3f) {
            selectedGraphNodeIds_.clear();
            selectedGraphNodeId_.clear();
            if (!inspectorLocked_) {
                inspectorShowingGraphNode_ = false;
            }
            SyncVisualGraphToUi();
            SyncInspectorToUi();
            return true;
        }

        std::vector<std::string> hitIds;
        for (const auto& vn : graphEditor_.BuildViewNodes()) {
            const float nw = 180.0f;
            const float nh = 90.0f;
            if (vn.x + nw >= minX && vn.x <= maxX && vn.y + nh >= minY && vn.y <= maxY) {
                hitIds.push_back(vn.id);
            }
        }
        selectedGraphNodeIds_ = std::move(hitIds);
        if (selectedGraphNodeIds_.empty()) {
            selectedGraphNodeId_.clear();
            if (!inspectorLocked_) inspectorShowingGraphNode_ = false;
        } else {
            if (selectedGraphNodeId_.empty() ||
                std::find(selectedGraphNodeIds_.begin(), selectedGraphNodeIds_.end(), selectedGraphNodeId_) == selectedGraphNodeIds_.end()) {
                selectedGraphNodeId_ = selectedGraphNodeIds_.front();
            }
            if (!inspectorLocked_) {
                inspectorShowingGraphNode_ = true;
                inspectorShowingAsset_ = false;
            }
        }
        SyncVisualGraphToUi();
        SyncInspectorToUi();
        return true;
    });

    reg("graph_pin_drag_connect", [this](const EditorCommandPayload& payload) {
        std::string fromNode = payload.graphFromNode;
        std::string toNode = payload.graphToNode;
        std::string fromPin = payload.graphFromPin;
        std::string toPin = payload.graphToPin;
        const auto viewNodes = graphEditor_.BuildViewNodes();
        if (viewNodes.size() < 2u) return false;

        if (fromNode.empty() || toNode.empty()) {
            const auto links = graphEditor_.BuildViewLinks();
            auto isPinConnected = [&](std::string_view dstId, std::string_view pinName) {
                for (const auto& l : links) {
                    if (l.toNodeId == dstId && l.toPin == pinName) return true;
                }
                return false;
            };
            auto isEdgeConnected = [&](std::string_view srcId, std::string_view dstId) {
                for (const auto& l : links) {
                    if (l.fromNodeId == srcId && l.toNodeId == dstId) return true;
                }
                return false;
            };

            std::vector<const VisualGraphViewNode*> srcCandidates;
            for (auto it = viewNodes.rbegin(); it != viewNodes.rend(); ++it) {
                if (it->outputs.empty()) continue;
                if (!selectedGraphNodeId_.empty() && it->id == selectedGraphNodeId_) {
                    srcCandidates.insert(srcCandidates.begin(), &(*it));
                } else {
                    srcCandidates.push_back(&(*it));
                }
            }
            for (const auto* src : srcCandidates) {
                for (auto dit = viewNodes.rbegin(); dit != viewNodes.rend(); ++dit) {
                    if (dit->id == src->id || dit->inputs.empty()) continue;
                    for (const auto& ip : dit->inputs) {
                        if (!isPinConnected(dit->id, ip)) {
                            fromNode = src->id;
                            fromPin = src->outputs.front();
                            toNode = dit->id;
                            toPin = ip;
                            break;
                        }
                    }
                    if (!toNode.empty()) break;
                }
                if (!toNode.empty()) break;
            }
            if (fromNode.empty() || toNode.empty()) {
                for (const auto* src : srcCandidates) {
                    for (const auto& dst : viewNodes) {
                        if (dst.id == src->id || dst.inputs.empty()) continue;
                        if (!isEdgeConnected(src->id, dst.id)) {
                            fromNode = src->id;
                            fromPin = src->outputs.front();
                            toNode = dst.id;
                            toPin = dst.inputs.front();
                            break;
                        }
                    }
                    if (!toNode.empty()) break;
                }
            }
            if (fromNode.empty() || toNode.empty()) {
                fromNode = viewNodes[viewNodes.size() - 2u].id;
                toNode = viewNodes[viewNodes.size() - 1u].id;
            }
        }

        if (fromPin.empty() || toPin.empty()) {
            for (const auto& vn : viewNodes) {
                if (vn.id == fromNode && fromPin.empty() && !vn.outputs.empty()) fromPin = vn.outputs.front();
                if (vn.id == toNode && toPin.empty() && !vn.inputs.empty()) toPin = vn.inputs.front();
            }
        }
        if (graphEditor_.ConnectPins(fromNode, fromPin, toNode, toPin, payload.graphLinkLabel)) {
            transactionBus_.BreakCoalesceChain();
            SyncVisualGraphToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Graph", "Connected " + fromNode + "." + fromPin + " -> " + toNode + "." + toPin);
            return true;
        }
        return false;
    });

    reg("graph_sync_inspector", [this](const EditorCommandPayload&) {
        const auto viewNodes = graphEditor_.BuildViewNodes();
        if ((selectedGraphNodeId_.empty() || !graphEditor_.HasNode(selectedGraphNodeId_)) && !viewNodes.empty()) {
            selectedGraphNodeId_ = viewNodes.front().id;
            selectedGraphNodeIds_ = {selectedGraphNodeId_};
        }
        if (!selectedGraphNodeId_.empty() && !inspectorLocked_) {
            inspectorShowingGraphNode_ = true;
            inspectorShowingAsset_ = false;
        }
        SyncVisualGraphToUi();
        SyncInspectorToUi();
        return true;
    });

    // Sequencer 2.0
    commandBus_.RegisterPrefixHandler("seq_scrub_playhead:", [this, parseFloatStr](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 19u) return false;
        bool ok = false;
        const float reqT = parseFloatStr(cmdId.substr(19u), 0.0f, ok);
        if (!ok) return false;
        const double dur = sequencerEditor_.Clip().Duration();
        double clamped = std::max(0.0, static_cast<double>(reqT));
        if (dur > 0.0) {
            clamped = std::min(clamped, dur);
        } else {
            clamped = 0.0;
        }
        sequencerEditor_.Seek(
            clamped,
            [this](std::uint64_t eid, std::string_view path, float val) {
                ApplyTimelinePreviewSample(eid, path, val);
            });
        SyncInspectorToUi();
        SyncSequencerToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        RenderGameViewportAndPublishTexture();
        return true;
    });

    commandBus_.RegisterPrefixHandler("seq_zoom_timeline:", [this, parseFloatStr](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 18u) return false;
        bool ok = false;
        const float rawZoom = parseFloatStr(cmdId.substr(18u), 1.0f, ok);
        if (!ok) return false;
        const float clampedZoom = std::clamp(rawZoom, 0.1f, 20.0f);
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetSequencerZoom",
                {aero::UnifiedValue{static_cast<double>(clampedZoom)}});
        }
        SyncSequencerToUi();
        return true;
    });

    commandBus_.RegisterPrefixHandler("seq_box_select_keys:", [this, splitCsvViews, parseFloatStr](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 20u) return false;
        const auto parts = splitCsvViews(cmdId.substr(20u));
        if (parts.size() < 2u) return false;
        bool ok0 = false, ok1 = false;
        double t0 = static_cast<double>(parseFloatStr(parts[0], 0.0f, ok0));
        double t1 = static_cast<double>(parseFloatStr(parts[1], 0.0f, ok1));
        if (!ok0 || !ok1) return false;
        if (t0 > t1) std::swap(t0, t1);

        selectedSequencerKeys_.clear();
        const auto& tracks = sequencerEditor_.Clip().floatTracks;
        for (std::size_t ti = 0u; ti < tracks.size(); ++ti) {
            for (std::size_t ki = 0u; ki < tracks[ti].keys.size(); ++ki) {
                const double kt = tracks[ti].keys[ki].time;
                if (kt >= t0 - 1e-4 && kt <= t1 + 1e-4) {
                    selectedSequencerKeys_.push_back(KeyframeRef{ti, ki});
                }
            }
        }
        SyncSequencerToUi();
        return true;
    });

    commandBus_.RegisterPrefixHandler("seq_drag_selected_keys:", [this, splitCsvViews, parseFloatStr](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 23u || selectedSequencerKeys_.empty()) return false;
        const auto parts = splitCsvViews(cmdId.substr(23u));
        bool dtOk = false;
        const double dt = static_cast<double>(parseFloatStr(parts[0], 0.0f, dtOk));
        if (!dtOk) return false;
        float dv = 0.0f;
        if (parts.size() >= 2u && !parts[1].empty()) {
            bool dvOk = false;
            dv = parseFloatStr(parts[1], 0.0f, dvOk);
            if (!dvOk) return false;
        }
        std::vector<KeyframeRef> remapped;
        const bool ok = sequencerEditor_.MoveFloatKeys(selectedSequencerKeys_, dt, dv, "", &remapped);
        if (!ok) return false;
        if (!remapped.empty()) {
            selectedSequencerKeys_ = std::move(remapped);
        }
        transactionBus_.BreakCoalesceChain();
        sequencerEditor_.Seek(
            sequencerEditor_.CurrentTime(),
            [this](std::uint64_t eid, std::string_view path, float val) {
                ApplyTimelinePreviewSample(eid, path, val);
            });
        SyncSequencerToUi();
        SyncInspectorToUi();
        RenderSceneViewportAndPublishTexture();
        RenderGameViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("seq_copy_selected_keys", [this, parseKeyframeRefs](const EditorCommandPayload& payload) {
        const auto refs = parseKeyframeRefs(payload);
        if (refs.empty()) return false;
        std::vector<std::pair<std::size_t, std::size_t>> pairs;
        pairs.reserve(refs.size());
        for (const auto& r : refs) pairs.emplace_back(r.trackIdx, r.keyIdx);
        return sequencerEditor_.CopyKeys(pairs) > 0u;
    });

    commandBus_.RegisterPrefixHandler("seq_drag_bezier_tangent:", [this, splitCsvViews, parseIntStr, parseFloatStr](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 24u) return false;
        const auto parts = splitCsvViews(cmdId.substr(24u));
        if (parts.size() < 3u) return false;
        bool kOk = false, vOk = false;
        const int keyIdxInt = parseIntStr(parts[0], -1, kOk);
        const float val = parseFloatStr(parts[2], 0.0f, vOk);
        if (!kOk || !vOk || keyIdxInt < 0) return false;
        const std::string_view side = parts[1];
        if (side != "in" && side != "out") return false;

        const auto& tracks = sequencerEditor_.Clip().floatTracks;
        const std::size_t ti = activeSequencerTrackIdx_;
        const std::size_t ki = static_cast<std::size_t>(keyIdxInt);
        if (ti >= tracks.size() || ki >= tracks[ti].keys.size()) return false;
        const auto& k = tracks[ti].keys[ki];
        const float newIn = (side == "in") ? val : k.inTangent;
        const float newOut = (side == "out") ? val : k.outTangent;
        if (!sequencerEditor_.SetKeyTangents(ti, ki, newIn, newOut, KeyframeInterpMode::CubicBezier)) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        SyncSequencerToUi();
        RenderSceneViewportAndPublishTexture();
        RenderGameViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    // Tilemap Prefix Handlers (stamp selection & direct cell paint)
    commandBus_.RegisterPrefixHandler("tilemap_palette_select_stamp:", [this](std::string_view cmdId, const EditorCommandPayload&) {
        if (IsTilemapEditingLocked()) return false;
        if (cmdId.size() <= 29u) return false;
        const std::string_view args = cmdId.substr(29u);
        int vals[4] = {0, 0, 1, 1};
        int vi = 0;
        std::size_t pos = 0u;
        while (pos <= args.size() && vi < 4) {
            const std::size_t cm = args.find(',', pos);
            const std::string tok(cm == std::string_view::npos ? args.substr(pos) : args.substr(pos, cm - pos));
            if (!tok.empty()) vals[vi++] = std::atoi(tok.c_str());
            if (cm == std::string_view::npos) break;
            pos = cm + 1u;
        }
        if (vi < 2) return false;
        const TilemapDocInfo info = (selectedEntityId_ != 0u) ? ReadTilemapDocInfo(schemaDoc_, selectedEntityId_) : TilemapDocInfo{};
        const int gCols = std::max(1, info.present ? info.tilesetCols : 4);
        const int c0 = std::max(0, vals[0]);
        const int r0 = std::max(0, vals[1]);
        const int sCols = std::max(1, vals[2]);
        const int sRows = std::max(1, vals[3]);
        std::string csv;
        for (int r = 0; r < sRows; ++r) {
            for (int c = 0; c < sCols; ++c) {
                if (!csv.empty()) csv.push_back(',');
                csv += std::to_string(1 + (r0 + r) * gCols + (c0 + c));
            }
        }
        tilemapActiveTileId_ = 1 + r0 * gCols + c0;
        tilemapStampCols_ = sCols;
        tilemapStampRows_ = sRows;
        tilemapStampCsv_ = std::move(csv);
        tilemapBrushEnabled_ = true;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    commandBus_.RegisterPrefixHandler("tilemap_paint_cell:", [handlePaintCellCmd](std::string_view cmdId, const EditorCommandPayload& payload) {
        if (cmdId.size() <= 19u) return false;
        return handlePaintCellCmd(cmdId.substr(19u), payload);
    });

    // XAML Designer 2.0 Direct Manipulation & Live Edit
    reg("xaml_toggle_alignment_guides", [this](const EditorCommandPayload&) {
        xamlAlignmentGuidesEnabled_ = !xamlAlignmentGuidesEnabled_;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        return true;
    });

    commandBus_.RegisterPrefixHandler("xaml_palette_drag_drop:", [this, splitCsvViews, parseFloatStr](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 23u) return false;
        const auto parts = splitCsvViews(cmdId.substr(23u));
        if (parts.size() < 3u || parts[0].empty()) return false;
        bool okX = false, okY = false;
        const float lx = parseFloatStr(parts[1], 0.0f, okX);
        const float ly = parseFloatStr(parts[2], 0.0f, okY);
        if (!okX || !okY) return false;

        RefreshXamlVisualBounds();
        const std::size_t beforeCount = xamlController_.Dom().ElementCount();
        if (!xamlController_.InsertPaletteControlAt(lx, ly, parts[0])) return false;
        transactionBus_.BreakCoalesceChain();
        if (xamlController_.Dom().ElementCount() > beforeCount) {
            const auto& els = xamlController_.Dom().Elements();
            if (!els.empty()) xamlController_.SelectElement(els.back().id);
        }
        SyncXamlDesignerToUi(true);
        SyncGameViewportHudToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    commandBus_.RegisterPrefixHandler("xaml_handle_drag_resize:", [this, splitCsvViews, parseIntStr, parseFloatStr](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 24u) return false;
        const auto parts = splitCsvViews(cmdId.substr(24u));
        if (parts.size() < 3u) return false;
        bool okH = false, okDx = false, okDy = false;
        const int handleIdx = parseIntStr(parts[0], -999, okH);
        const float dx = parseFloatStr(parts[1], 0.0f, okDx);
        const float dy = parseFloatStr(parts[2], 0.0f, okDy);
        if (!okH || !okDx || !okDy || handleIdx < -1 || handleIdx > 7) return false;

        RefreshXamlVisualBounds();
        if (!xamlController_.ResizeOrMoveSelectedElement(dx, dy, handleIdx, "", xamlAlignmentGuidesEnabled_, 800.0f, 600.0f)) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        xamlController_.ClearAlignmentGuides();
        SyncXamlDesignerToUi(true);
        SyncGameViewportHudToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    commandBus_.RegisterPrefixHandler("xaml_apply_live_edit:", [this](std::string_view cmdId, const EditorCommandPayload&) {
        if (cmdId.size() <= 21u) return false;
        const std::string liveText(cmdId.substr(21u));
        aero::XamlDomDocument probeDom;
        std::string parseErr;
        if (!aero::XamlDomDocument::Parse(liveText, probeDom, &parseErr)) {
            AppendConsoleLog(
                ConsoleSeverity::Error,
                "XAML",
                parseErr.empty() ? "Malformed XAML syntax in live edit" : parseErr);
            return false;
        }
        std::string loadErr;
        if (!xamlController_.LoadSource(liveText, &loadErr)) {
            AppendConsoleLog(
                ConsoleSeverity::Error,
                "XAML",
                loadErr.empty() ? "Failed to apply XAML live edit" : loadErr);
            return false;
        }
        SyncXamlDesignerToUi(true);
        SyncGameViewportHudToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("anim2d_select_part", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return false;
        const std::int64_t idx = payload.GetExtraInt("partIndex", 0);
        const std::string kindStr = payload.GetExtraString("kind");
        if (kindStr == "Actor2D" || kindStr == "ActorRoot" || idx == 0) {
            anim2dCanvasKind_ = "actor";
            anim2dSelectedFocusKind_ = "actor";
            (void)motionEditor_.SelectNode(0u);
        }
        inspectorShowingMotionState_ = false;
        SyncMotionToUi();
        return true;
    });

    reg("atlas_slicer_apply", [this](const EditorCommandPayload& payload) {
        std::string texPath = payload.GetExtraString("texPath", activeAtlasSlicerTexPath_);
        if (texPath.empty()) return false;
        const AssetRecord* rec = assetDb_.FindByRelativePath(texPath);
        if (!rec) return false;
        const SoftwareViewportTexCacheEntry* cached = LoadCachedViewportTexture(texPath);
        if (!cached || !cached->img.Valid() || cached->img.width == 0u || cached->img.height == 0u) return false;
        TextureImportSettings imp = cached->imp;
        imp.guid = rec->guid.toString();
        if (imp.importer.empty()) imp.importer = "texture2d";
        imp.texW = static_cast<int>(cached->img.width);
        imp.texH = static_cast<int>(cached->img.height);
        const std::string mode = payload.GetExtraString("mode", "grid");
        std::vector<SpriteSliceRect> slices;
        if (mode == "auto") {
            const int alphaT = std::clamp(static_cast<int>(payload.GetExtraInt("alpha", 10)), 0, 254);
            slices = SpriteSheetSlicer::AutoSliceByAlpha(cached->img.rgba.data(), imp.texW, imp.texH, static_cast<std::uint8_t>(alphaT), 4, 1, "slice_");
        } else if (mode == "cell") {
            const int cw = std::max(4, static_cast<int>(payload.GetExtraInt("cellW", 32)));
            const int ch = std::max(4, static_cast<int>(payload.GetExtraInt("cellH", 32)));
            const int pad = std::max(0, static_cast<int>(payload.GetExtraInt("pad", 0)));
            const int margin = std::max(0, static_cast<int>(payload.GetExtraInt("margin", 0)));
            slices = SpriteSheetSlicer::SliceByCellSize(imp.texW, imp.texH, cw, ch, pad, margin, 0, 0, true, cached->img.rgba.data(), 10u, "slice_");
        } else {
            const int cols = std::clamp(static_cast<int>(payload.GetExtraInt("cols", 4)), 1, 128);
            const int rows = std::clamp(static_cast<int>(payload.GetExtraInt("rows", 4)), 1, 128);
            const int pad = std::max(0, static_cast<int>(payload.GetExtraInt("pad", 0)));
            const int margin = std::max(0, static_cast<int>(payload.GetExtraInt("margin", 0)));
            imp.gridCols = cols;
            imp.gridRows = rows;
            slices = SpriteSheetSlicer::SliceGrid(imp.texW, imp.texH, cols, rows, pad, margin, "slice_");
        }
        if (slices.empty()) return false;
        imp.slices = std::move(slices);
        std::filesystem::path importPath = rec->absolutePath;
        importPath += ".import";
        const std::string beforeText = ReadFileUtf8(importPath);
        const std::string afterText = SpriteSheetSlicer::SerializeTextureImportToText(imp);
        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Slice Atlas " + rec->relativePath, beforeText, afterText,
                [importPath](const std::string& txt) { (void)WriteFileUtf8(importPath, txt); }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        (void)assetDb_.ScanWorkspace();
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsAnim2d()) {
            SyncAnim2dAtlasSlicesToUi();
            (void)RenderMotionViewportAndPublishTexture();
        } else {
            SyncInspectorToUi();
            RenderSceneViewportAndPublishTexture();
        }
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("scene_pick_sprite_slice", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Scene) return false;
        const auto targets = EffectiveInspectorEntityIds();
        if (targets.size() != 1u) return false;
        const auto target = targets.front();
        if (payload.entityId != 0u && payload.entityId != target) return false;
        const auto slices = DecodeAtlasSliceSelection(payload);
        if (slices.size() != 1u) return false;
        const auto* tn = schemaDoc_.FindTreeNode(target);
        if (!tn || (!NodeHasCardId(tn, "Sprite2D") && !NodeHasCardId(tn, "SpriteRenderer2D"))) return false;
        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;
        const std::string spC = NodeHasCardId(tn, "Sprite2D") ? "Sprite2D" : "SpriteRenderer2D";
        if (!activeAtlasSlicerTexPath_.empty() && working.GetPropertyValue(target, spC, "TexturePath").empty()) {
            (void)working.SetPropertyDirectWithoutUndo(target, spC, "TexturePath", activeAtlasSlicerTexPath_);
        }
        (void)working.SetPropertyDirectWithoutUndo(target, spC, "SliceName", slices.front());
        const std::string after = working.SerializeToText();
        if (before == after) return true;
        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Pick Slice " + slices.front(), before, after,
                [this](const std::string& txt) {
                    (void)schemaDoc_.ParseFromText(txt, nullptr);
                    if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                    }
                }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        SyncInspectorToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        return true;
    });
}

} // namespace aero_studio
