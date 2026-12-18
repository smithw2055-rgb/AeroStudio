#include "SessionInternal.hpp"
#include "SessionXamlTrace.hpp"
#include "XamlDocumentSafety.hpp"
#include "aero_studio/project/RecentProjectDisplay.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <unordered_set>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#ifdef GetObject
#undef GetObject
#endif
#ifdef DrawText
#undef DrawText
#endif
#endif

namespace aero_studio {

using namespace detail;

std::vector<realscript::compiler::SourceFile> StudioWorkbenchSession::GatherProjectScriptsAndGraphs() {
    std::vector<realscript::compiler::SourceFile> sources;

    // 1. Deterministically compile any FSM / BT .agraph assets into in-memory .g.rs units
    for (const auto& graphRec : assetDb_.AssetsOfKind(AssetKind::StateGraph)) {
        const std::string text = ReadFileUtf8(graphRec.absolutePath);
        if (text.find("domain=\"shader\"") != std::string::npos) {
            continue;
        }
        BehaviorTreeDocument btDoc;
        if (text.find("domain=\"bt\"") != std::string::npos && btDoc.ParseFromText(text, nullptr)) {
            sources.push_back(realscript::compiler::SourceFile{
                graphRec.relativePath + ".g.rs",
                btDoc.EmitRealScriptCode()});
            continue;
        }
        StateGraphDocument graphDoc;
        if (graphDoc.ParseFromText(text, nullptr)) {
            sources.push_back(realscript::compiler::SourceFile{
                graphRec.relativePath + ".g.rs",
                graphDoc.EmitRealScriptCode()});
        }
    }

    // 2. Gather project .rs scripts (exclude plugin packages, .cs files, and Aero.Editor plugins)
    for (const auto& rsRec : assetDb_.AssetsOfKind(AssetKind::RealScript)) {
        std::string extLow = ToUtf8GenericStr(rsRec.absolutePath.extension());
        for (char& ch : extLow) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (extLow == ".cs") {
            continue;
        }
        std::string rel = rsRec.relativePath;
        for (char& ch : rel) if (ch == '\\') ch = '/';
        if (rel.rfind("plugins/", 0) == 0 || rel.find("/plugins/") != std::string::npos) {
            continue;
        }
        std::string code = ReadFileUtf8(rsRec.absolutePath);
        if (SourceMentionsEditorModule(code)) {
            continue;
        }
        sources.push_back(realscript::compiler::SourceFile{
            ToUtf8GenericStr(rsRec.absolutePath),
            std::move(code)});
    }
    return sources;
}

void StudioWorkbenchSession::RegisterScriptTypesIntoSchemaRegistry() {
    if (lastRegisteredScriptSchemaGen_ == scriptSchemaGenCounter_) {
        return;
    }
    lastRegisteredScriptSchemaGen_ = scriptSchemaGenCounter_;
    // Authoring always uses the local compiler metadata. The external Play
    // bridge deliberately exposes no editor script types.
    if (!uiPreviewRunner_ || !uiPreviewRunner_->CompiledProgram().valid()) return;
    using realscript::semantic::Accessibility;
    using realscript::semantic::PrimitiveType;
    namespace rs = realscript::runtime;
    const auto& compiled = uiPreviewRunner_->CompiledProgram();
    realscript::game::ScriptRuntime inspectorRuntime(compiled);
    realscript::game::ScriptMetadataRegistry metadata;
    metadata.populateFromProgram(compiled);

    const auto defaultText = [&inspectorRuntime](const rs::Value& value) -> std::optional<std::string> {
        if (const auto* v = std::get_if<bool>(&value)) return *v ? "true" : "false";
        if (const auto* v = std::get_if<std::int64_t>(&value)) return std::to_string(*v);
        if (const auto* v = std::get_if<rs::LongValue>(&value)) return std::to_string(v->value);
        const auto floatText = [](auto number) -> std::optional<std::string> {
            if (!std::isfinite(number)) return std::nullopt;
            char buf[64]{};
            const auto result = std::to_chars(buf, buf + sizeof(buf), number);
            if (result.ec != std::errc{}) return std::nullopt;
            return std::string(buf, result.ptr);
        };
        if (const auto* v = std::get_if<double>(&value)) return floatText(*v);
        if (const auto* v = std::get_if<rs::FloatValue>(&value)) return floatText(v->value);
        if (const auto* v = std::get_if<std::string>(&value)) return *v;
        if (const auto* ref = std::get_if<rs::ObjectRef>(&value);
            ref && ref->valid() && ref->kind == rs::ObjectKind::String && inspectorRuntime.heap()) {
            if (const auto v = inspectorRuntime.heap()->stringView(*ref)) return std::string(*v);
        }
        return std::nullopt;
    };

    for (const auto& typeName : uiPreviewRunner_->AvailableScriptTypes()) {
        if (typeName == "Aero.Behavior::Behavior" || typeName == "Aero.Behavior.Behavior") continue;
        const auto type = inspectorRuntime.findType(typeName);
        if (!type.has_value()) continue;
        const auto scriptSchema = realscript::game::inspectTypeSchema(inspectorRuntime, metadata, typeName);
        if (!scriptSchema.has_value()) continue;

        bridge::ComponentTypeSchema card{};
        card.typeId = typeName;
        card.displayName = typeName;
        card.category = "Scripts";
        card.iconKey = "script";
        card.removable = true;

        const auto appendField = [&](const realscript::game::InspectorFieldSchema& f, bool readOnly) {
            bridge::PropertyFieldSchema pf{};
            pf.path = f.name;
            pf.label = f.name;
            pf.assetFilterExt = f.assetFilter;
            if (f.step.has_value()) pf.step = *f.step;
            if (f.rangeMinF.has_value()) pf.minVal = *f.rangeMinF;
            else if (f.rangeMin.has_value()) pf.minVal = static_cast<double>(*f.rangeMin);
            if (f.rangeMaxF.has_value()) pf.maxVal = *f.rangeMaxF;
            else if (f.rangeMax.has_value()) pf.maxVal = static_cast<double>(*f.rangeMax);

            if (f.referenceKind == realscript::game::InspectorReferenceKind::Entity) {
                pf.kind = bridge::FieldKind::EntityRef;
                pf.defaultValue = "0";
            } else if (f.referenceKind == realscript::game::InspectorReferenceKind::Asset || !f.assetFilter.empty()) {
                pf.kind = bridge::FieldKind::AssetRef;
            } else if (f.isColor) {
                pf.kind = f.isHdr ? bridge::FieldKind::ColorHDR : bridge::FieldKind::Color;
                pf.defaultValue = "1,1,1,1";
            } else if (!f.enumOptions.empty()) {
                pf.kind = bridge::FieldKind::Enum;
                for (const auto& opt : f.enumOptions) {
                    pf.enumOptions.push_back(opt.name);
                }
                if (!pf.enumOptions.empty()) pf.defaultValue = pf.enumOptions.front();
            } else if (f.type == realscript::semantic::PrimitiveType::Bool) {
                pf.kind = bridge::FieldKind::Bool;
                pf.defaultValue = "false";
            } else if (f.type == realscript::semantic::PrimitiveType::Int) {
                pf.kind = bridge::FieldKind::Int;
                pf.defaultValue = "0";
            } else if (f.type == realscript::semantic::PrimitiveType::Float ||
                       f.type == realscript::semantic::PrimitiveType::Double) {
                pf.kind = bridge::FieldKind::Float;
                pf.defaultValue = "0.0";
            } else {
                pf.kind = bridge::FieldKind::String;
            }
            if (const auto* ev = std::get_if<rs::EnumValue>(&f.defaultValue)) {
                for (const auto& item : f.enumOptions) {
                    if (item.value == ev->value) { pf.defaultValue = item.name; break; }
                }
            } else if (const auto val = defaultText(f.defaultValue)) {
                pf.defaultValue = *val;
            }
            if (readOnly) pf.kind = bridge::FieldKind::ReadOnlyText;
            pf.currentValue = pf.defaultValue;
            card.fields.push_back(std::move(pf));
        };

        // GamePack reflection also serves serialization/debugging, so it deliberately
        // contains private fields. The authoring surface follows language accessibility.
        for (const auto& f : scriptSchema->fields) {
            if (f.hiddenInInspector || f.name == "__entityId") continue;
            const auto field = std::find_if(type->descriptor.fields.begin(), type->descriptor.fields.end(),
                [&](const auto& symbol) { return symbol.name == f.name; });
            if (field == type->descriptor.fields.end() || field->accessibility != Accessibility::Public) continue;
            appendField(f, field->readonlyField);
        }

        std::unordered_set<std::string> seenMembers;
        for (const auto& field : type->descriptor.fields) {
            if (!field.synthetic) seenMembers.insert(field.name);
        }
        std::unordered_set<realscript::semantic::SymbolId> visitedTypes;
        std::optional<realscript::game::ScriptObject> prototype;
        bool attemptedPrototype = false;
        for (auto owner = type; owner && visitedTypes.insert(owner->descriptor.id).second;) {
            const auto& desc = owner->descriptor;
            for (const auto& prop : desc.properties) {
                if (!seenMembers.insert(prop.name).second || prop.staticProperty ||
                    prop.accessibility != Accessibility::Public || !prop.getter ||
                    prop.getter->accessibility != Accessibility::Public) continue;
                const auto* attrs = metadata.memberAttributes(owner->canonicalName(), prop.name);
                if (attrs && std::any_of(attrs->begin(), attrs->end(), [](const auto& attr) {
                    const std::string_view name(attr.name);
                    const auto suffix = [](std::string_view full, std::string_view tail) {
                        return full.size() >= tail.size() && full.substr(full.size() - tail.size()) == tail;
                    };
                    return name == "HideInInspector" || name == "HideInInspectorAttribute" ||
                        suffix(name, "::HideInInspector") || suffix(name, "::HideInInspectorAttribute") ||
                        suffix(name, ".HideInInspector") || suffix(name, ".HideInInspectorAttribute");
                })) continue;

                realscript::game::InspectorFieldSchema f{};
                f.name = prop.name;
                f.type = prop.type;
                f.typeName = prop.typeName;
                const bool hasBacking = prop.backingFieldIndex < desc.fields.size();
                if (hasBacking && !attemptedPrototype) {
                    attemptedPrototype = true;
                    rs::RuntimeError error{};
                    prototype = inspectorRuntime.createPrototypeObject(*type, error);
                }
                if (hasBacking && prototype) {
                    // Read auto-property storage instead of invoking arbitrary user getter code.
                    rs::RuntimeError error{};
                    if (auto value = inspectorRuntime.getMember(
                            *prototype, desc.fields[prop.backingFieldIndex].name, error)) {
                        f.defaultValue = std::move(*value);
                    }
                }
                appendField(f, !prop.setter || prop.setter->accessibility != Accessibility::Public);
            }
            if (desc.baseTypeName.empty()) break;
            auto base = inspectorRuntime.findType(desc.baseTypeName);
            owner = std::move(base);
        }
        schemaRegistry_.RegisterSchema(std::move(card));
    }
}

void StudioWorkbenchSession::UpdateUiPreviewRunnerContext() {
    if (!uiPreviewRunner_) return;
    std::string relXaml = "ui/MainHud.xaml";
    if (!activeXamlPath_.empty() && !assetDb_.ProjectRoot().empty()) {
        std::error_code ec;
        const auto r = std::filesystem::relative(activeXamlPath_, assetDb_.ProjectRoot(), ec);
        if (!ec) relXaml = ToUtf8GenericStr(r);
    } else if (!projectSettings_.startupXamlPath.empty()) {
        relXaml = projectSettings_.startupXamlPath;
    }
    uiPreviewRunner_->SetProjectContext(assetDb_.ProjectRoot(), relXaml, xamlController_.SourceText());

    std::vector<bridge::StandaloneUiPreviewRunner::SceneScriptAttachment> attachments;
    const auto& availScripts = uiPreviewRunner_->AvailableScriptTypes();
    for (const auto& n : schemaDoc_.Nodes()) {
        for (const auto& id : n.cardOrder) {
            const auto enabled = n.scriptCardEnabled.find(id);
            if (enabled != n.scriptCardEnabled.end() && !enabled->second) continue;
            if (enabled == n.scriptCardEnabled.end() &&
                std::find(availScripts.begin(), availScripts.end(), id) == availScripts.end()) continue;
            bridge::StandaloneUiPreviewRunner::SceneScriptAttachment att{};
            att.entityId = n.meta.nodeId;
            att.entityName = n.meta.name;
            att.active = n.meta.active;
            att.scriptType = id;
            if (const auto props = n.cardProps.find(id); props != n.cardProps.end()) {
                for (const auto& [name, value] : props->second) att.props.emplace_back(name, value);
            }
            attachments.push_back(std::move(att));
        }
    }
    uiPreviewRunner_->SetSceneScriptAttachments(std::move(attachments));
}

void StudioWorkbenchSession::PollBackgroundAssetChanges() {
    const auto changedGuids = assetDb_.ConsumeBackgroundChangedAssets();
    if (changedGuids.empty()) return;

    bool anyScriptOrGraph = false;
    bool activeScriptChanged = false;
    bool activeXamlChanged = false;
    bool anySceneChanged = false;

    std::error_code ec;
    for (const auto& g : changedGuids) {
        const AssetRecord* rec = assetDb_.FindByGuid(g);
        if (!rec) continue;
        const AssetRecord recCopy = *rec;
        rec = nullptr;
        if (recCopy.kind == AssetKind::RealScript || recCopy.kind == AssetKind::StateGraph) {
            anyScriptOrGraph = true;
            if (!activeScriptPath_.empty() && std::filesystem::equivalent(recCopy.absolutePath, activeScriptPath_, ec)) {
                activeScriptChanged = true;
            }
        } else if (recCopy.kind == AssetKind::Xaml) {
            if (!activeXamlPath_.empty() && std::filesystem::equivalent(recCopy.absolutePath, activeXamlPath_, ec)) {
                activeXamlChanged = true;
            }
        } else if (recCopy.kind == AssetKind::Scene) {
            anySceneChanged = true;
        }
    }

    RunCustomAssetImportersForModified(changedGuids);
    for (const auto& g : changedGuids) {
        if (const AssetRecord* rec = assetDb_.FindByGuid(g)) {
            if (rec->kind == AssetKind::Texture || rec->kind == AssetKind::MeshGltf || rec->kind == AssetKind::Audio) {
                (void)pluginRegistry_.DispatchLifecycleEvent(
                    PluginLifecycleEvent::OnAssetImported,
                    {realscript::runtime::Value{rec->relativePath}});
            }
        }
    }

    SyncAssetBrowserToUi();

    if (activeScriptChanged) {
        const std::string diskCode = ReadFileUtf8(activeScriptPath_);
        const std::string activeScriptKey = ToUtf8GenericStr(activeScriptPath_);
        scriptBuffersByPath_[activeScriptKey] = diskCode;
        const auto diags = langBridge_.OpenOrUpdateDocument(activeScriptKey, diskCode);
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetScriptBuffer",
                {aero::UnifiedValue{aero::StringValue{std::string_view{diskCode}}}});
            (void)appHost_.InvokeScriptMethod(rootObj, "HostClearDiagnostics");
            (void)appHost_.InvokeScriptMethod(rootObj, "HostClearScriptDiagnostics");
            for (const auto& d : diags) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddDiagnostic",
                    {aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.line + 1u)},
                     aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.column + 1u)},
                     aero::UnifiedValue{static_cast<std::int64_t>(2)},
                     aero::UnifiedValue{aero::StringValue{std::string_view{d.message}}}});
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddScriptDiagnostic",
                    {aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.line + 1u)},
                     aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.column + 1u)},
                     aero::UnifiedValue{aero::StringValue{std::string_view{d.message}}}});
            }
            (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitScriptDiagnostics");
        }
    }

    if (anyScriptOrGraph) {
        xamlVmBindingsCacheValid_ = false;
        const auto allSources = GatherProjectScriptsAndGraphs();
        lastReloadStats_ = uiPreviewRunner_->HotReloadScripts(allSources);
        if (uiPreviewRunner_->IsRunning() && lastReloadStats_.succeeded) {
            const std::string_view surface = xamlInlinePreviewActive_ ? "inline" : "game";
            (void)InvokeShellMethod(appHost_, "HostLiveXamlPreviewChanged", {aero::StringValue{surface}});
            if (xamlFocusGraphOn_) SyncXamlFocusGraphToUi(xamlInlinePreviewActive_, true);
        }
        if (HasExternalRuntimeConnected()) {
            lastReloadStats_ = externalRuntimeBridge_->HotReloadScripts(allSources);
        }
        ++scriptSchemaGenCounter_;
        RegisterScriptTypesIntoSchemaRegistry();
        for (const auto& d : lastReloadStats_.diagnostics) {
            AppendConsoleLog(ConsoleSeverity::Error, "WatcherHotReload", d);
        }
        AppendConsoleLog(
            lastReloadStats_.succeeded ? ConsoleSeverity::Info : ConsoleSeverity::Error,
            "Watcher",
            lastReloadStats_.succeeded
                ? ("Auto hot-reloaded scripts (" + std::to_string(lastReloadStats_.updatedInstances) + " instances)")
                : "Auto hot-reload failed on disk change");
        RefreshDebugProgramBinding();
        ScanAndLoadEditorPlugins();
        (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnAfterHotReload);
        SyncInspectorToUi();
    }

    std::string diskXaml;
    if (activeXamlChanged) {
        const auto saved = xamlSavedBuffersByPath_.find(ToUtf8GenericStr(activeXamlPath_));
        if (!ReadXamlSnapshot(activeXamlPath_, diskXaml) || saved == xamlSavedBuffersByPath_.end() ||
            diskXaml == saved->second) {
            activeXamlChanged = false;
        } else {
            bool dirty = xamlController_.SourceText() != saved->second;
            // Invalid or not-yet-debounced edits may only exist in the source editor.
            const auto root = appHost_.RootScriptObject();
            aero::UnifiedValue value{};
            std::string editor;
            if (!dirty && root.valid() && appHost_.InvokeScriptMethod(root, "HostGetXamlBuffer", {}, &value) &&
                ReadUnifiedValueString(appHost_, value, editor)) {
                dirty = !SourceTextMatchesSaved(editor, saved->second);
            }
            if (dirty) {
                activeXamlChanged = false;
                AppendConsoleLog(ConsoleSeverity::Warn, "Watcher", "External changes to " +
                    ToUtf8GenericStr(activeXamlPath_.filename()) +
                    "; kept your unsaved XAML. Use the tab's Reload from Disk, then Undo to restore local edits.");
            }
        }
    }
    if (activeXamlChanged) {
        const std::string xKey = ToUtf8GenericStr(activeXamlPath_);
        xamlBuffersByPath_[xKey] = diskXaml;
        xamlSavedBuffersByPath_[xKey] = diskXaml;
        (void)xamlController_.LoadSource(diskXaml, nullptr);
        SyncProjectLanguageContext();
        UpdateUiPreviewRunnerContext();
        if (ActiveRuntimeBridge().IsRunning()) {
            std::string relXaml = ToUtf8GenericStr(activeXamlPath_.filename());
            if (!assetDb_.ProjectRoot().empty()) {
                const auto r = std::filesystem::relative(activeXamlPath_, assetDb_.ProjectRoot(), ec);
                if (!ec) relXaml = ToUtf8GenericStr(r);
            }
            if (!HasExternalRuntimeConnected() || relXaml == projectSettings_.startupXamlPath) {
                std::string reloadError;
                if (!ActiveRuntimeBridge().HotReloadXaml(relXaml, diskXaml, &reloadError)) {
                    AppendConsoleLog(ConsoleSeverity::Warn, "XAML", "HUD reload failed: " + relXaml + " " + reloadError);
                }
                if (uiPreviewRunner_ && &ActiveRuntimeBridge() == uiPreviewRunner_.get()) {
                    const std::string_view surface = xamlInlinePreviewActive_ ? "inline" : "game";
                    (void)InvokeShellMethod(appHost_, "HostLiveXamlPreviewChanged", {aero::StringValue{surface}});
                    if (xamlFocusGraphOn_) SyncXamlFocusGraphToUi(xamlInlinePreviewActive_, true);
                }
            }
        }
        SyncXamlDesignerToUi(true);
        SyncGameViewportHudToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Watcher", "Reloaded XAML from disk: " + ToUtf8GenericStr(activeXamlPath_.filename()));
    }

    if (anySceneChanged) {
        SyncOutlinerToUi();
        SyncInspectorToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Watcher", "Detected scene/prefab update on disk");
    }
    SyncStatusBarToUi();
}

void StudioWorkbenchSession::OpenScriptInTab(const std::filesystem::path& absPath, bool activatePane) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();

    // Script tabs and the companion split share one editor. Snapshot the
    // document actually displayed, not the last selected script tab.
    const auto& bufferPath = companionSplitActive_ && !companionScriptPath_.empty() &&
        activeEditorMode_ != EditorContextMode::Script ? companionScriptPath_ : activeScriptPath_;
    if (!bufferPath.empty() && rootObj.valid()) {
        aero::UnifiedValue curBuf{};
        std::string curCode;
        if (appHost_.InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &curBuf) &&
            ReadUnifiedValueString(appHost_, curBuf, curCode)) {
            scriptBuffersByPath_[ToUtf8GenericStr(bufferPath)] = std::move(curCode);
        }
    }

    activeScriptPath_ = absPath;
    bool alreadyOpen = false;
    for (const auto& p : openScriptTabs_) {
        if (p == absPath) {
            alreadyOpen = true;
            break;
        }
    }
    if (!alreadyOpen) {
        openScriptTabs_.push_back(absPath);
    }

    const std::string key = ToUtf8GenericStr(absPath);
    std::string code;
    if (const auto it = scriptBuffersByPath_.find(key); it != scriptBuffersByPath_.end()) {
        code = it->second;
    } else {
        code = ReadFileUtf8(absPath);
        scriptBuffersByPath_[key] = code;
        scriptSavedBuffersByPath_[key] = code;
    }
    if (scriptSavedBuffersByPath_.find(key) == scriptSavedBuffersByPath_.end()) {
        scriptSavedBuffersByPath_[key] = ReadFileUtf8(absPath);
    }

    std::string extLow = ToUtf8GenericStr(absPath.extension());
    for (char& ch : extLow) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    const bool isCSharp = (extLow == ".cs");
    const bool isSampleData = XamlDesignDataSynthesizer::IsSampleDataJsonFile(assetDb_.ProjectRoot(), absPath);
    const std::string langTag = isSampleData ? "json" : (isCSharp ? "cs" : "rs");

    std::vector<realscript::tooling::LanguageDiagnostic> diags;
    if (!isCSharp && !isSampleData && activatePane) {
        diags = langBridge_.OpenOrUpdateDocument(key, code);
        scriptDiagnosticsDirty_ = false;
    } else {
        scriptDiagnosticsDirty_ = !isCSharp && !isSampleData;
    }
    if (rootObj.valid()) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetScriptLanguage",
            {aero::UnifiedValue{aero::StringValue{std::string_view{langTag}}}});
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetScriptBuffer",
            {aero::UnifiedValue{aero::StringValue{std::string_view{code}}}});
        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearDiagnostics");
        std::string relScr = ToUtf8GenericStr(absPath.filename());
        if (!assetDb_.ProjectRoot().empty()) {
            std::error_code recEc;
            const auto r = std::filesystem::relative(absPath, assetDb_.ProjectRoot(), recEc);
            if (!recEc) relScr = ToUtf8GenericStr(r);
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetScriptDiagnosticsFile",
            {aero::UnifiedValue{aero::StringValue{std::string_view{relScr}}}});
        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearScriptDiagnostics");
        for (const auto& d : diags) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddDiagnostic",
                {aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.line + 1u)},
                 aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.column + 1u)},
                 aero::UnifiedValue{static_cast<std::int64_t>(2)},
                 aero::UnifiedValue{aero::StringValue{std::string_view{d.message}}}});
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddScriptDiagnostic",
                {aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.line + 1u)},
                 aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.column + 1u)},
                 aero::UnifiedValue{aero::StringValue{std::string_view{d.message}}}});
        }
        (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitScriptDiagnostics");
        if (activatePane) {
            activeEditorMode_ = EditorContextMode::Script;
            const std::string scrName = ToUtf8GenericStr(absPath.filename());
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostActivateDockPane",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetHierarchyContext",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"script"}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{scrName}}}});
        }
    }
    OpenOrFocusDocumentTab(absPath, DocumentAssetKind::Script, activatePane);
    SyncScriptTabsToUi();
    SyncCodeBreakpointsToUi();
    if (activatePane) {
        SyncContextInspectorToUi();
    }
}

void StudioWorkbenchSession::SyncProjectLanguageContext() {
    std::vector<realscript::compiler::SourceFile> xamlSources;
    for (const auto& rec : assetDb_.AssetsOfKind(AssetKind::Xaml)) {
        const std::string key = ToUtf8GenericStr(rec.absolutePath);
        std::string text;
        if (const auto it = xamlBuffersByPath_.find(key); it != xamlBuffersByPath_.end()) {
            text = it->second;
        } else {
            text = ReadFileUtf8(rec.absolutePath);
        }
        if (!text.empty()) {
            xamlSources.push_back(realscript::compiler::SourceFile{key, std::move(text)});
        }
    }
    langBridge_.SetXamlCodeBehindSources(xamlSources);

    std::vector<realscript::compiler::SourceFile> scriptSources;
    for (const auto& rec : assetDb_.AssetsOfKind(AssetKind::RealScript)) {
        std::string rel = rec.relativePath;
        for (char& ch : rel) if (ch == '\\') ch = '/';
        if (rel.rfind("plugins/", 0) == 0 || rel.find("/plugins/") != std::string::npos) {
            continue;
        }
        std::string ext = ToUtf8GenericStr(rec.absolutePath.extension());
        for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (ext != ".rs") continue;
        const std::string key = ToUtf8GenericStr(rec.absolutePath);
        std::string text;
        if (const auto it = scriptBuffersByPath_.find(key); it != scriptBuffersByPath_.end()) {
            text = it->second;
        } else {
            text = ReadFileUtf8(rec.absolutePath);
        }
        if (!text.empty()) {
            scriptSources.push_back(realscript::compiler::SourceFile{key, std::move(text)});
        }
    }
    langBridge_.SyncProjectScriptSources(scriptSources);
}

void StudioWorkbenchSession::SyncScriptTabsToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearScriptTabs");
    for (const auto& tabPath : openScriptTabs_) {
        std::string rel = ToUtf8GenericStr(tabPath);
        if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto relPath = std::filesystem::relative(tabPath, assetDb_.ProjectRoot(), ec);
            if (!ec) rel = ToUtf8GenericStr(relPath);
        }
        const std::string title = ToUtf8GenericStr(tabPath.filename());
        const bool isActive = (tabPath == activeScriptPath_);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddScriptTab",
            {aero::UnifiedValue{aero::StringValue{std::string_view{rel}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{title}}},
             aero::UnifiedValue{isActive}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitScriptTabs");
}

bool StudioWorkbenchSession::ApplyXamlBufferPatch(
    const std::filesystem::path& owner, const std::string& expected, const std::string& replacement) {
    if (owner.empty() || std::find(openXamlTabs_.begin(), openXamlTabs_.end(), owner) == openXamlTabs_.end()) {
        AppendConsoleLog(ConsoleSeverity::Warn, "XAML", "Reopen the document before replaying this edit: " + ToUtf8GenericStr(owner));
        return false;
    }
    const auto it = xamlBuffersByPath_.find(ToUtf8GenericStr(owner));
    const bool active = owner == activeXamlPath_;
    if (it == xamlBuffersByPath_.end() || (active ? xamlController_.SourceText() : it->second) != expected) {
        AppendConsoleLog(ConsoleSeverity::Warn, "XAML", "History no longer matches " + ToUtf8GenericStr(owner.filename()));
        return false;
    }
    if (active && !xamlController_.Session().ReplaceIfCurrent(expected, replacement)) return false;
    it->second = replacement;
    if (!active) {
        SyncXamlTabsToUi();
        SyncDocumentTabsToUi();
    }
    return true;
}

void StudioWorkbenchSession::OpenXamlInTab(const std::filesystem::path& absPath, bool activatePane) {
    if (absPath.empty()) return;
    XamlOpenTrace trace("open", activatePane);
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();

    const bool switchingDifferentXaml = !activeXamlPath_.empty() && activeXamlPath_ != absPath;
    if (switchingDifferentXaml) {
        xamlLiveSampleOverrides_.clear();
        xamlStoryboardRecEnabled_ = false;
    }
    if (switchingDifferentXaml && xamlInlinePreviewActive_) {
        xamlInlinePreviewActive_ = false;
        if (uiPreviewRunner_ && uiPreviewRunner_->IsRunning()) {
            uiPreviewRunner_->Stop(false);
        }
        if (rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostSetXamlInlinePreviewMode", {aero::UnifiedValue{false}});
        }
        SyncGameViewportHudToUi();
    }

    if (!activeXamlPath_.empty()) {
        xamlBuffersByPath_[ToUtf8GenericStr(activeXamlPath_)] = xamlController_.SourceText();
    }

    xamlController_.ExitIsolationScope();
    activePreviewVsmGroup_.clear();
    activePreviewVsmState_.clear();
    activePreviewVsmGroupStates_.clear();
    xamlAuthoringResourceStoryboard_.clear();
    xamlStoryboardRecEnabled_ = false;
    xamlStoryboardPlaying_ = false;
    if (rootObj.valid()) (void)appHost_.InvokeScriptMethod(rootObj, "HostResetXamlAnimationAuthoring");

    activeXamlPath_ = absPath;
    bool alreadyOpen = false;
    for (const auto& p : openXamlTabs_) {
        if (p == absPath) {
            alreadyOpen = true;
            break;
        }
    }
    if (!alreadyOpen) {
        openXamlTabs_.push_back(absPath);
    }

    const std::string key = ToUtf8GenericStr(absPath);
    xamlController_.Session().BindPatchTarget(key, [this, owner = absPath](const auto& expected, const auto& next) {
        return ApplyXamlBufferPatch(owner, expected, next);
    });
    std::string xamlText;
    if (const auto it = xamlBuffersByPath_.find(key); it != xamlBuffersByPath_.end()) {
        xamlText = it->second;
        // The watcher only reloads the mounted tab. Refresh clean inactive
        // buffers on activation, but never discard their pending edits.
        const auto saved = xamlSavedBuffersByPath_.find(key);
        if (saved != xamlSavedBuffersByPath_.end() && xamlText == saved->second) {
            std::string disk;
            if (ReadXamlSnapshot(absPath, disk) && disk != saved->second) {
                xamlText = it->second = saved->second = std::move(disk);
            }
        }
    } else {
        xamlText = ReadFileUtf8(absPath);
        xamlBuffersByPath_[key] = xamlText;
        xamlSavedBuffersByPath_[key] = xamlText;
    }
    if (xamlSavedBuffersByPath_.find(key) == xamlSavedBuffersByPath_.end()) {
        xamlSavedBuffersByPath_[key] = ReadFileUtf8(absPath);
    }

    (void)xamlController_.LoadSource(xamlText, nullptr);
    UpdateUiPreviewRunnerContext();
    trace.Checkpoint("source");

    if (activatePane) {
        inspectorShowingAsset_ = false;
        inspectorShowingGraphNode_ = false;
        activeEditorMode_ = EditorContextMode::Xaml;
        if (rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostActivateDockPane",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
        }
    }
    OpenOrFocusDocumentTab(absPath, DocumentAssetKind::Xaml, activatePane);
    trace.Checkpoint("tab");
    SyncXamlDesignerToUi(true, activatePane && !config_.headless);
    trace.Checkpoint("designer");
    SyncInspectorIdentityHeaderToUi();
    SyncStatusBarToUi();
    trace.Checkpoint("status");
}

void StudioWorkbenchSession::SyncXamlTabsToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    if (!activeXamlPath_.empty()) {
        xamlBuffersByPath_[ToUtf8GenericStr(activeXamlPath_)] = xamlController_.SourceText();
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlTabs");
    for (const auto& tabPath : openXamlTabs_) {
        std::string rel = ToUtf8GenericStr(tabPath);
        if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto relPath = std::filesystem::relative(tabPath, assetDb_.ProjectRoot(), ec);
            if (!ec) rel = ToUtf8GenericStr(relPath);
        }
        const std::string title = ToUtf8GenericStr(tabPath.filename());
        const bool isActive = (tabPath == activeXamlPath_);
        const std::string key = ToUtf8GenericStr(tabPath);
        bool isDirty = false;
        const auto curIt = xamlBuffersByPath_.find(key);
        const auto savIt = xamlSavedBuffersByPath_.find(key);
        if (curIt != xamlBuffersByPath_.end() && savIt != xamlSavedBuffersByPath_.end()) {
            isDirty = (curIt->second != savIt->second);
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddXamlTab",
            {aero::UnifiedValue{aero::StringValue{std::string_view{rel}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{title}}},
             aero::UnifiedValue{isActive},
             aero::UnifiedValue{isDirty}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitXamlTabs");
}

const char* StudioWorkbenchSession::DocumentKindTag(DocumentAssetKind kind) noexcept {
    switch (kind) {
        case DocumentAssetKind::Scene: return "scene";
        case DocumentAssetKind::Xaml: return "xaml";
        case DocumentAssetKind::Motion: return "motion";
        case DocumentAssetKind::Sequencer: return "seq";
        case DocumentAssetKind::Graph: return "graph";
        case DocumentAssetKind::Script: return "script";
        case DocumentAssetKind::AssetPreview: return "asset";
    }
    return "scene";
}

std::string StudioWorkbenchSession::RelativeProjectPath(const std::filesystem::path& absPath) const {
    if (absPath.empty()) return {};
    if (!assetDb_.ProjectRoot().empty()) {
        std::error_code ec;
        const auto relPath = std::filesystem::relative(absPath, assetDb_.ProjectRoot(), ec);
        if (!ec) {
            const auto u8 = relPath.generic_u8string();
            std::string s(reinterpret_cast<const char*>(u8.data()), u8.size());
            if (!s.empty() && s.rfind("..", 0) != 0) {
                return s;
            }
        }
    }
    const auto u8 = absPath.generic_u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

void StudioWorkbenchSession::CaptureSavedSceneContent() {
    savedSceneContent_ = activeScenePath_.empty() ? std::string{} : schemaDoc_.SerializeToText();
    cachedSceneDirtyRevision_ = schemaDoc_.ContentRevision();
    cachedSceneDirty_ = false;
}

bool StudioWorkbenchSession::IsActiveSceneDirty() const {
    if (activeScenePath_.empty()) {
        return autoSave_.IsDocumentDirty(transactionBus_.Revision(), transactionBus_.CurrentTopCommandId());
    }
    const auto revision = schemaDoc_.ContentRevision();
    if (cachedSceneDirtyRevision_ != revision) {
        cachedSceneDirty_ = schemaDoc_.SerializeToText() != savedSceneContent_;
        cachedSceneDirtyRevision_ = revision;
    }
    return cachedSceneDirty_;
}

bool StudioWorkbenchSession::IsDocumentTabDirty(const OpenDocumentTab& tab) const {
    const std::string key = ToUtf8GenericStr(tab.absPath);
    if (tab.assetKind == DocumentAssetKind::Scene) {
        std::error_code ec;
        if (!activeScenePath_.empty() &&
            (tab.absPath == activeScenePath_ || std::filesystem::equivalent(tab.absPath, activeScenePath_, ec))) {
            return IsActiveSceneDirty();
        }
        return !preIsolationScenePath_.empty() && tab.absPath == preIsolationScenePath_ && preIsolationSceneWasDirty_;
    }
    if (tab.assetKind == DocumentAssetKind::Xaml) {
        std::string cur;
        std::error_code ec;
        if (!activeXamlPath_.empty() &&
            (tab.absPath == activeXamlPath_ || std::filesystem::equivalent(tab.absPath, activeXamlPath_, ec))) {
            cur = xamlController_.SourceText();
        } else if (const auto it = xamlBuffersByPath_.find(key); it != xamlBuffersByPath_.end()) {
            cur = it->second;
        } else {
            return false;
        }
        const auto savIt = xamlSavedBuffersByPath_.find(key);
        return (savIt != xamlSavedBuffersByPath_.end()) && (cur != savIt->second);
    }
    if (tab.assetKind == DocumentAssetKind::Script) {
        std::string cur;
        bool gotActiveScriptBuf = false;
        std::error_code ec;
        const auto& bufferPath = companionSplitActive_ && !companionScriptPath_.empty() &&
            activeEditorMode_ != EditorContextMode::Script ? companionScriptPath_ : activeScriptPath_;
        if (!bufferPath.empty() &&
            (tab.absPath == bufferPath || std::filesystem::equivalent(tab.absPath, bufferPath, ec))) {
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                aero::UnifiedValue bufVal{};
                if (const_cast<aero::AeroAppHost&>(appHost_).InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &bufVal)) {
                    gotActiveScriptBuf = ReadUnifiedValueString(appHost_, bufVal, cur);
                }
            }
        }
        if (!gotActiveScriptBuf) {
            if (const auto it = scriptBuffersByPath_.find(key); it != scriptBuffersByPath_.end()) {
                cur = it->second;
            } else {
                return false;
            }
        }
        const auto savIt = scriptSavedBuffersByPath_.find(key);
        return savIt != scriptSavedBuffersByPath_.end() && !SourceTextMatchesSaved(cur, savIt->second);
    }
    if (tab.assetKind == DocumentAssetKind::Motion) {
        std::vector<std::uint8_t> cur;
        std::error_code ec;
        if (!activeMotionPath_.empty() && motionEditor_.IsLoaded() &&
            (tab.absPath == activeMotionPath_ || std::filesystem::equivalent(tab.absPath, activeMotionPath_, ec))) {
            (void)motionEditor_.ExportAmobBytes(cur, nullptr);
        } else if (const auto it = motionBuffersByPath_.find(key); it != motionBuffersByPath_.end()) {
            cur = it->second;
        } else {
            return false;
        }
        const auto savIt = motionSavedBytesByPath_.find(key);
        return (savIt != motionSavedBytesByPath_.end()) && !cur.empty() && (cur != savIt->second);
    }
    if (tab.assetKind == DocumentAssetKind::Graph) {
        std::string cur;
        std::error_code ec;
        if (!activeGraphPath_.empty() &&
            (tab.absPath == activeGraphPath_ || std::filesystem::equivalent(tab.absPath, activeGraphPath_, ec))) {
            cur = graphEditor_.SerializeToText();
        } else if (const auto it = graphBuffersByPath_.find(key); it != graphBuffersByPath_.end()) {
            cur = it->second;
        } else {
            return false;
        }
        const auto savIt = graphSavedBuffersByPath_.find(key);
        return (savIt != graphSavedBuffersByPath_.end()) && (cur != savIt->second);
    }
    if (tab.assetKind == DocumentAssetKind::Sequencer) {
        std::string cur;
        std::error_code ec;
        if (!activeSequencerPath_.empty() &&
            (tab.absPath == activeSequencerPath_ || std::filesystem::equivalent(tab.absPath, activeSequencerPath_, ec))) {
            cur = sequencerEditor_.SerializeToText();
        } else if (const auto it = seqBuffersByPath_.find(key); it != seqBuffersByPath_.end()) {
            cur = it->second;
        } else {
            return false;
        }
        const auto savIt = seqSavedBuffersByPath_.find(key);
        return (savIt != seqSavedBuffersByPath_.end()) && (cur != savIt->second);
    }
    return false;
}

void StudioWorkbenchSession::SnapshotCurrentDocumentBuffer() {
    if (companionSplitActive_ && !companionScriptPath_.empty() && activeEditorMode_ != EditorContextMode::Script) {
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            aero::UnifiedValue bufVal{};
            std::string code;
            if (appHost_.InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &bufVal) &&
                ReadUnifiedValueString(appHost_, bufVal, code)) {
                scriptBuffersByPath_[ToUtf8GenericStr(companionScriptPath_)] = std::move(code);
            }
        }
    }
    if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded() && !activeMotionPath_.empty()) {
        std::vector<std::uint8_t> bytes;
        if (motionEditor_.ExportAmobBytes(bytes, nullptr) && !bytes.empty()) {
            motionBuffersByPath_[ToUtf8GenericStr(activeMotionPath_)] = std::move(bytes);
        }
    } else if (activeEditorMode_ == EditorContextMode::Graph && !activeGraphPath_.empty()) {
        graphBuffersByPath_[ToUtf8GenericStr(activeGraphPath_)] = graphEditor_.SerializeToText();
    } else if (activeEditorMode_ == EditorContextMode::Sequencer && !activeSequencerPath_.empty()) {
        seqBuffersByPath_[ToUtf8GenericStr(activeSequencerPath_)] = sequencerEditor_.SerializeToText();
    } else if (activeEditorMode_ == EditorContextMode::Xaml && !activeXamlPath_.empty()) {
        xamlBuffersByPath_[ToUtf8GenericStr(activeXamlPath_)] = xamlController_.SourceText();
    } else if (activeEditorMode_ == EditorContextMode::Script && !activeScriptPath_.empty()) {
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            aero::UnifiedValue bufVal{};
            std::string code;
            if (appHost_.InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &bufVal) &&
                ReadUnifiedValueString(appHost_, bufVal, code)) {
                scriptBuffersByPath_[ToUtf8GenericStr(activeScriptPath_)] = std::move(code);
            }
        }
    }
}

bool StudioWorkbenchSession::RestoreDocumentFromTab(const OpenDocumentTab& tab, bool activateStage) {
    SnapshotCurrentDocumentBuffer();
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    std::error_code ec;

    if (tab.assetKind == DocumentAssetKind::Script) {
        if (companionSplitActive_) {
            companionSplitActive_ = false;
            companionScriptPath_.clear();
            SyncCompanionScriptSplitToUi(false, {});
        }
        activeEditorMode_ = EditorContextMode::Script;
        inspectorShowingAsset_ = false;
        inspectorShowingGraphNode_ = false;
        OpenScriptInTab(tab.absPath, activateStage);
        return true;
    }
    if (tab.assetKind == DocumentAssetKind::Xaml) {
        activeEditorMode_ = EditorContextMode::Xaml;
        inspectorShowingAsset_ = false;
        inspectorShowingGraphNode_ = false;
        OpenXamlInTab(tab.absPath, activateStage);
        return true;
    }
    if (tab.assetKind == DocumentAssetKind::Motion) {
        const std::string key = ToUtf8GenericStr(tab.absPath);
        const bool sameActive = !activeMotionPath_.empty() && motionEditor_.IsLoaded() &&
            (tab.absPath == activeMotionPath_ || std::filesystem::equivalent(tab.absPath, activeMotionPath_, ec));
        if (!sameActive) {
            const auto bufIt = motionBuffersByPath_.find(key);
            if (bufIt != motionBuffersByPath_.end() && !bufIt->second.empty()) {
                motionEditor_.DetachLive();
                std::string ext = ToUtf8GenericStr(tab.absPath.extension());
                for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                const bool loadedTab = (ext == ".anim2d")
                    ? motionEditor_.LoadAnim2dText(
                          std::string(bufIt->second.begin(), bufIt->second.end()),
                          nullptr)
                    : motionEditor_.LoadAmobBytes(
                          bufIt->second.data(), bufIt->second.size(), 0u, 0u, nullptr);
                if (!loadedTab) {
                    return OpenMotionAssetFile(tab.absPath, activateStage);
                }
                activeMotionPath_ = tab.absPath;
                AttachMotionPreviewWorld();
            } else {
                return OpenMotionAssetFile(tab.absPath, activateStage);
            }
        }
        inspectorShowingAsset_ = false;
        inspectorShowingGraphNode_ = false;
        inspectorShowingMotionState_ = false;
        activeEditorMode_ = EditorContextMode::Motion;
        OpenOrFocusDocumentTab(tab.absPath, DocumentAssetKind::Motion, activateStage);
        SyncMotionToUi();
        if (activateStage && rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
            (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"animation"}}}});
            (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
        }
        return true;
    }
    if (tab.assetKind == DocumentAssetKind::Graph) {
        const std::string key = ToUtf8GenericStr(tab.absPath);
        const bool sameActive = !activeGraphPath_.empty() &&
            (tab.absPath == activeGraphPath_ || std::filesystem::equivalent(tab.absPath, activeGraphPath_, ec));
        if (!sameActive) {
            const auto bufIt = graphBuffersByPath_.find(key);
            if (bufIt != graphBuffersByPath_.end() && !bufIt->second.empty()) {
                if (!graphEditor_.LoadFromText(bufIt->second, nullptr)) {
                    EditorCommandPayload openPl{};
                    openPl.assetPath = tab.relPath;
                    return ExecuteCommand("open_asset", openPl);
                }
                activeGraphPath_ = tab.absPath;
                if (graphSavedBuffersByPath_.find(key) == graphSavedBuffersByPath_.end()) {
                    graphSavedBuffersByPath_[key] = ReadFileUtf8(tab.absPath);
                }
            } else {
                EditorCommandPayload openPl{};
                openPl.assetPath = tab.relPath;
                return ExecuteCommand("open_asset", openPl);
            }
        }
        inspectorShowingAsset_ = false;
        inspectorShowingGraphNode_ = false;
        activeEditorMode_ = EditorContextMode::Graph;
        OpenOrFocusDocumentTab(tab.absPath, DocumentAssetKind::Graph, activateStage);
        SyncVisualGraphToUi();
        SyncInspectorToUi();
        if (activateStage && rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
            (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
        }
        return true;
    }
    if (tab.assetKind == DocumentAssetKind::Sequencer) {
        const std::string key = ToUtf8GenericStr(tab.absPath);
        const bool sameActive = !activeSequencerPath_.empty() &&
            (tab.absPath == activeSequencerPath_ || std::filesystem::equivalent(tab.absPath, activeSequencerPath_, ec));
        if (!sameActive) {
            const auto bufIt = seqBuffersByPath_.find(key);
            if (bufIt != seqBuffersByPath_.end() && !bufIt->second.empty()) {
                if (!sequencerEditor_.LoadFromText(bufIt->second, nullptr)) {
                    EditorCommandPayload openPl{};
                    openPl.assetPath = tab.relPath;
                    return ExecuteCommand("open_asset", openPl);
                }
                activeSequencerPath_ = tab.absPath;
                if (seqSavedBuffersByPath_.find(key) == seqSavedBuffersByPath_.end()) {
                    seqSavedBuffersByPath_[key] = ReadFileUtf8(tab.absPath);
                }
            } else {
                EditorCommandPayload openPl{};
                openPl.assetPath = tab.relPath;
                return ExecuteCommand("open_asset", openPl);
            }
        }
        inspectorShowingAsset_ = false;
        inspectorShowingGraphNode_ = false;
        activeEditorMode_ = EditorContextMode::Sequencer;
        OpenOrFocusDocumentTab(tab.absPath, DocumentAssetKind::Sequencer, activateStage);
        SyncSequencerToUi();
        SyncSequencerContextInspectorToUi();
        if (activateStage && rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
            (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"animation"}}}});
            (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
        }
        return true;
    }
    if (tab.assetKind == DocumentAssetKind::Scene) {
        const bool sameActive = !activeScenePath_.empty() &&
            (tab.absPath == activeScenePath_ || std::filesystem::equivalent(tab.absPath, activeScenePath_, ec));
        if (sameActive) {
            inspectorShowingAsset_ = false;
            inspectorShowingGraphNode_ = false;
            activeEditorMode_ = EditorContextMode::Scene;
            OpenOrFocusDocumentTab(tab.absPath, DocumentAssetKind::Scene, activateStage);
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncSceneViewportOverlaysToUi();
            RenderSceneViewportAndPublishTexture();
            if (activateStage && rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
                (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
            }
            return true;
        }
        if (!tab.relPath.empty() && tab.relPath.find("prefab") != std::string::npos) {
            return EnterPrefabIsolationByPath(tab.relPath);
        }
    }

    EditorCommandPayload openPl{};
    openPl.assetPath = tab.relPath;
    return ExecuteCommand("open_asset", openPl);
}

void StudioWorkbenchSession::OpenOrFocusDocumentTab(
    const std::filesystem::path& absPath,
    DocumentAssetKind kind,
    bool activateStage,
    std::string_view displayNameOverride) {
    if (absPath.empty()) return;
    std::string rel = RelativeProjectPath(absPath);
    if (rel.empty()) rel = ToUtf8GenericStr(absPath.filename());
    std::string disp = displayNameOverride.empty() ? ToUtf8GenericStr(absPath.filename()) : std::string(displayNameOverride);

    OpenDocumentTab* found = nullptr;
    std::error_code ec;
    for (auto& tab : openDocumentTabs_) {
        if (tab.relPath == rel || tab.absPath == absPath ||
            (!tab.absPath.empty() && std::filesystem::equivalent(tab.absPath, absPath, ec))) {
            found = &tab;
            break;
        }
    }
    if (found == nullptr) {
        OpenDocumentTab tab{};
        tab.relPath = rel;
        tab.absPath = absPath;
        tab.assetKind = kind;
        tab.displayName = disp;
        openDocumentTabs_.push_back(std::move(tab));
        found = &openDocumentTabs_.back();
    } else {
        found->assetKind = kind;
        if (!displayNameOverride.empty()) {
            found->displayName = disp;
        }
    }
    if (activateStage || activeDocumentRelPath_.empty()) {
        if (activeDocumentRelPath_ != found->relPath) {
            sceneSelectionUiFrame_ = 0u;
        }
        activeDocumentRelPath_ = found->relPath;
        if (activateStage && kind != DocumentAssetKind::Script && kind != DocumentAssetKind::AssetPreview) {
            lastVisualDocumentRelPath_ = found->relPath;
            if (kind == DocumentAssetKind::Xaml && !assetDb_.ProjectRoot().empty() &&
                !suppressingBreadcrumbReset_) {
                const auto* indexed = assetDb_.FindByRelativePath(found->relPath);
                if (indexed && indexed->kind == AssetKind::Xaml) {
                    const auto path = assetDb_.ProjectRoot() / ".aerocache" / "last-xaml-designer-document";
                    if (ReadFileUtf8(path) != indexed->relativePath) (void)WriteFileUtf8(path, indexed->relativePath);
                }
            }
        }
        if (!suppressingBreadcrumbReset_) {
            breadcrumbStack_.clear();
            BreadcrumbEntry rootBc{};
            rootBc.relPath = found->relPath;
            rootBc.absPath = found->absPath;
            rootBc.assetKind = found->assetKind;
            rootBc.displayName = found->displayName;
            breadcrumbStack_.push_back(std::move(rootBc));
            if (companionSplitActive_ && kind == DocumentAssetKind::Script) {
                companionSplitActive_ = false;
                companionScriptPath_.clear();
                SyncCompanionScriptSplitToUi(false, {});
            } else if (companionSplitActive_) {
                companionSplitActive_ = false;
                companionScriptPath_.clear();
                SyncCompanionScriptSplitToUi(false, {});
            }
        }
    }
    SyncDocumentTabsToUi();
    if (activateStage && !suppressingBreadcrumbReset_) {
        SyncBreadcrumbsToUi();
    }
}

void StudioWorkbenchSession::CaptureHudBackdropForMotion() {
    capturedHudBackdropRgba_.clear();
    capturedHudBackdropW_ = 0u;
    capturedHudBackdropH_ = 0u;
    if (!uiPreviewRunner_ || activeXamlPath_.empty()) return;

    const std::string previewXaml = BuildActiveXamlPreviewMarkup();
    std::string relXaml = RelativeProjectPath(activeXamlPath_);
    if (relXaml.empty()) relXaml = ToUtf8GenericStr(activeXamlPath_.filename());
    uiPreviewRunner_->SetProjectContext(assetDb_.ProjectRoot(), relXaml, previewXaml);
    uiPreviewRunner_->OnViewportVisibilityChanged(true);
    bridge::ViewportFrameOutput hudFrame{};
    if (uiPreviewRunner_->PollFrameOutput(hudFrame) && !hudFrame.cpuFallback.empty()) {
        capturedHudBackdropW_ = hudFrame.gpuTexture.width;
        capturedHudBackdropH_ = hudFrame.gpuTexture.height;
        capturedHudBackdropRgba_ = std::move(hudFrame.cpuFallback);
    }
    UpdateUiPreviewRunnerContext();
}

bool StudioWorkbenchSession::CaptureEyedropperSnapshot() {
    eyedropperRgba_.clear();
    eyedropperW_ = 0u;
    eyedropperH_ = 0u;
    eyedropperDpi_ = 1.0f;

    const bool hasLiveWindow =
        !config_.headless &&
        appHost_.WindowHost().IsInitialized() &&
        !appHost_.WindowHost().IsHeadless() &&
        appHost_.WindowHost().Width() > 0u &&
        appHost_.WindowHost().Height() > 0u;

    if (hasLiveWindow) {
        eyedropperDpi_ = std::max(0.25f, appHost_.WindowHost().DpiScale());
        std::uint32_t capW = 0u;
        std::uint32_t capH = 0u;
        if (appHost_.WindowHost().CaptureFramebufferRgba8(eyedropperRgba_, capW, capH) &&
            capW > 0u && capH > 0u &&
            eyedropperRgba_.size() == static_cast<std::size_t>(capW) * static_cast<std::size_t>(capH) * 4u) {
            eyedropperW_ = capW;
            eyedropperH_ = capH;
            return true;
        }
        if (aero::IRenderContext* rc = appHost_.WindowHost().RenderContext()) {
            rc->SetRetainPresentedBackbuffer(true);
            (void)appHost_.WindowHost().TickAndPresentFrame(0.0f, true, aero::UiPhase_None);
            rc->SetRetainPresentedBackbuffer(false);
            if (appHost_.WindowHost().CaptureFramebufferRgba8(eyedropperRgba_, capW, capH) &&
                capW > 0u && capH > 0u &&
                eyedropperRgba_.size() == static_cast<std::size_t>(capW) * static_cast<std::size_t>(capH) * 4u) {
                eyedropperW_ = capW;
                eyedropperH_ = capH;
                return true;
            }
        }
        return false;
    }

    const std::uint32_t targetW = std::max<std::uint32_t>(1u, config_.windowWidth);
    const std::uint32_t targetH = std::max<std::uint32_t>(1u, config_.windowHeight);
    if (appHost_.RenderHeadlessRgba(targetW, targetH, eyedropperRgba_) &&
        eyedropperRgba_.size() == static_cast<std::size_t>(targetW) * static_cast<std::size_t>(targetH) * 4u) {
        eyedropperW_ = targetW;
        eyedropperH_ = targetH;
        eyedropperDpi_ = 1.0f;
        return true;
    }
    return false;
}

std::string StudioWorkbenchSession::SampleEyedropperPixelHex(float dipX, float dipY) const {
    if (!eyedropperRgba_.empty() && eyedropperW_ > 0u && eyedropperH_ > 0u) {
        const int px = std::clamp<int>(
            static_cast<int>(std::lround(dipX * eyedropperDpi_)),
            0,
            static_cast<int>(eyedropperW_) - 1);
        const int py = std::clamp<int>(
            static_cast<int>(std::lround(dipY * eyedropperDpi_)),
            0,
            static_cast<int>(eyedropperH_) - 1);
        const std::size_t off =
            (static_cast<std::size_t>(py) * static_cast<std::size_t>(eyedropperW_) +
             static_cast<std::size_t>(px)) * 4u;
        if (off + 3u < eyedropperRgba_.size()) {
            char buf[16]{};
            std::snprintf(
                buf, sizeof(buf), "#FF%02X%02X%02X",
                static_cast<unsigned>(eyedropperRgba_[off + 0u]),
                static_cast<unsigned>(eyedropperRgba_[off + 1u]),
                static_cast<unsigned>(eyedropperRgba_[off + 2u]));
            return std::string(buf);
        }
    }
#ifdef _WIN32
    if (!config_.headless && !appHost_.WindowHost().IsHeadless()) {
        POINT pt{};
        if (::GetCursorPos(&pt)) {
            HDC hdc = ::GetDC(nullptr);
            if (hdc != nullptr) {
                const COLORREF cr = ::GetPixel(hdc, pt.x, pt.y);
                ::ReleaseDC(nullptr, hdc);
                if (cr != CLR_INVALID) {
                    char buf[16]{};
                    std::snprintf(
                        buf, sizeof(buf), "#FF%02X%02X%02X",
                        static_cast<unsigned>(GetRValue(cr)),
                        static_cast<unsigned>(GetGValue(cr)),
                        static_cast<unsigned>(GetBValue(cr)));
                    return std::string(buf);
                }
            }
        }
    }
#endif
    return {};
}

void StudioWorkbenchSession::SyncBreadcrumbsToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    std::string pathsPipe;
    std::string labelsPipe;
    std::string kindsPipe;
    for (std::size_t i = 0u; i < breadcrumbStack_.size(); ++i) {
        if (i > 0u) {
            pathsPipe.push_back('|');
            labelsPipe.push_back('|');
            kindsPipe.push_back('|');
        }
        pathsPipe += breadcrumbStack_[i].relPath;
        labelsPipe += breadcrumbStack_[i].displayName;
        kindsPipe += DocumentKindTag(breadcrumbStack_[i].assetKind);
    }

    const bool liveBackdrop = (activeEditorMode_ == EditorContextMode::Motion)
        ? motionLiveBackdrop_
        : ((activeEditorMode_ == EditorContextMode::Xaml) ? xamlLiveBackdropEnabled_ : false);

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetBreadcrumbs",
        {aero::UnifiedValue{aero::StringValue{std::string_view{pathsPipe}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{labelsPipe}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{kindsPipe}}},
         aero::UnifiedValue{liveBackdrop}});
}

bool StudioWorkbenchSession::PushDrillDown(
    const std::filesystem::path& targetAbsPath,
    DocumentAssetKind targetKind,
    std::uint64_t hostEntityId,
    std::int32_t hostXamlElemId) {
    if (targetAbsPath.empty()) {
        AppendConsoleLog(ConsoleSeverity::Error, "Navigation", "Drill-down rejected: empty target path");
        return false;
    }
    std::error_code ec;
    if (!std::filesystem::exists(targetAbsPath, ec)) {
        AppendConsoleLog(ConsoleSeverity::Error, "Navigation",
            "Drill-down target does not exist: " + RelativeProjectPath(targetAbsPath));
        return false;
    }

    const std::string targetRel = RelativeProjectPath(targetAbsPath);
    auto matchesTarget = [&](const std::filesystem::path& candidateAbs, std::string_view candidateRel) -> bool {
        if (!candidateRel.empty() && !targetRel.empty() && candidateRel == targetRel) {
            return true;
        }
        if (!candidateAbs.empty()) {
            std::error_code eqEc;
            if (candidateAbs == targetAbsPath || std::filesystem::equivalent(candidateAbs, targetAbsPath, eqEc)) {
                return true;
            }
        }
        return false;
    };

    for (const auto& bc : breadcrumbStack_) {
        if (matchesTarget(bc.absPath, bc.relPath)) {
            AppendConsoleLog(ConsoleSeverity::Error, "Navigation",
                "Rejected cyclic drill-down into already open breadcrumb: " + targetRel);
            return false;
        }
    }

    std::filesystem::path curActiveAbs;
    if (activeEditorMode_ == EditorContextMode::Scene) curActiveAbs = activeScenePath_;
    else if (activeEditorMode_ == EditorContextMode::Xaml) curActiveAbs = activeXamlPath_;
    else if (activeEditorMode_ == EditorContextMode::Motion) curActiveAbs = activeMotionPath_;
    else if (activeEditorMode_ == EditorContextMode::Sequencer) curActiveAbs = activeSequencerPath_;
    else if (activeEditorMode_ == EditorContextMode::Graph) curActiveAbs = activeGraphPath_;
    else if (activeEditorMode_ == EditorContextMode::Script) curActiveAbs = activeScriptPath_;
    if (!curActiveAbs.empty() && matchesTarget(curActiveAbs, RelativeProjectPath(curActiveAbs))) {
        AppendConsoleLog(ConsoleSeverity::Error, "Navigation",
            "Rejected self-cycle drill-down into active document: " + targetRel);
        return false;
    }

    SnapshotCurrentDocumentBuffer();
    if (companionSplitActive_) {
        companionSplitActive_ = false;
        companionScriptPath_.clear();
        SyncCompanionScriptSplitToUi(false, {});
    }

    // Seed root breadcrumb from current active document if stack is empty or mismatched
    auto seedCurrentAsRoot = [&]() {
        if (!breadcrumbStack_.empty()) return;
        BreadcrumbEntry rootEntry{};
        if (activeEditorMode_ == EditorContextMode::Scene && !activeScenePath_.empty()) {
            rootEntry.absPath = activeScenePath_;
            rootEntry.assetKind = DocumentAssetKind::Scene;
        } else if (activeEditorMode_ == EditorContextMode::Xaml && !activeXamlPath_.empty()) {
            rootEntry.absPath = activeXamlPath_;
            rootEntry.assetKind = DocumentAssetKind::Xaml;
        } else if (activeEditorMode_ == EditorContextMode::Motion && !activeMotionPath_.empty()) {
            rootEntry.absPath = activeMotionPath_;
            rootEntry.assetKind = DocumentAssetKind::Motion;
        } else {
            return;
        }
        rootEntry.relPath = RelativeProjectPath(rootEntry.absPath);
        rootEntry.displayName = ToUtf8GenericStr(rootEntry.absPath.filename());
        breadcrumbStack_.push_back(std::move(rootEntry));
    };
    seedCurrentAsRoot();

    // If drilling down from Scene -> XAML, ensure scene backdrop snapshot is fresh
    if (activeEditorMode_ == EditorContextMode::Scene) {
        RenderSceneViewportAndPublishTexture();
    } else if (activeEditorMode_ == EditorContextMode::Xaml && targetKind == DocumentAssetKind::Motion) {
        CaptureHudBackdropForMotion();
    }

    BreadcrumbEntry child{};
    child.relPath = targetRel;
    child.absPath = targetAbsPath;
    child.assetKind = targetKind;
    child.displayName = ToUtf8GenericStr(targetAbsPath.filename());
    child.hostEntityId = hostEntityId;
    child.hostXamlElemId = hostXamlElemId;
    child.backdropUri = (targetKind == DocumentAssetKind::Motion)
        ? std::string("viewport://backdrop_hud")
        : std::string("viewport://scene_main");
    breadcrumbStack_.push_back(std::move(child));

    // Open child in-place with Live Backdrop auto-enabled
    const bool prevSuppress = suppressingBreadcrumbReset_;
    suppressingBreadcrumbReset_ = true;

    OpenDocumentTab targetTab{};
    targetTab.relPath = targetRel;
    targetTab.absPath = targetAbsPath;
    targetTab.assetKind = targetKind;
    targetTab.displayName = ToUtf8GenericStr(targetAbsPath.filename());
    targetTab.hostTargetId = hostEntityId;

    if (targetKind == DocumentAssetKind::Xaml) {
        xamlLiveBackdropEnabled_ = true;
    } else if (targetKind == DocumentAssetKind::Motion) {
        motionLiveBackdrop_ = true;
    }

    const bool ok = RestoreDocumentFromTab(targetTab, true);
    suppressingBreadcrumbReset_ = prevSuppress;

    if (ok) {
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            if (targetKind == DocumentAssetKind::Xaml) {
                (void)appHost_.InvokeScriptMethod(rootObj, "HostSetLiveBackdropState", {aero::UnifiedValue{true}});
                RenderSceneViewportAndPublishTexture();
            } else if (targetKind == DocumentAssetKind::Motion) {
                SyncMotionStageToUi();
                (void)RenderMotionViewportAndPublishTexture();
                (void)appHost_.InvokeScriptMethod(rootObj, "HostSetLiveBackdropState", {aero::UnifiedValue{true}});
            }
        }
        SyncBreadcrumbsToUi();
        SyncStatusBarToUi();
    } else {
        if (!breadcrumbStack_.empty()) {
            breadcrumbStack_.pop_back();
        }
        AppendConsoleLog(ConsoleSeverity::Error, "Navigation", "Failed to open drill-down target: " + targetRel);
    }
    return ok;
}

bool StudioWorkbenchSession::PopToBreadcrumb(std::size_t index) {
    if (breadcrumbStack_.size() <= 1u || index >= breadcrumbStack_.size() - 1u) {
        return false;
    }
    SnapshotCurrentDocumentBuffer();
    if (companionSplitActive_) {
        companionSplitActive_ = false;
        companionScriptPath_.clear();
        SyncCompanionScriptSplitToUi(false, {});
    }
    const BreadcrumbEntry poppedChild = breadcrumbStack_[index + 1u];
    breadcrumbStack_.resize(index + 1u);
    const BreadcrumbEntry target = breadcrumbStack_.back();

    const bool prevSuppress = suppressingBreadcrumbReset_;
    suppressingBreadcrumbReset_ = true;

    OpenDocumentTab tab{};
    tab.relPath = target.relPath;
    tab.absPath = target.absPath;
    tab.assetKind = target.assetKind;
    tab.displayName = target.displayName;
    const bool ok = RestoreDocumentFromTab(tab, true);
    suppressingBreadcrumbReset_ = prevSuppress;

    if (ok) {
        if (target.assetKind == DocumentAssetKind::Scene) {
            if (poppedChild.hostEntityId != 0u) {
                SelectEntity(poppedChild.hostEntityId);
            }
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(rootObj, "HostSetLiveBackdropState", {aero::UnifiedValue{false}});
            }
        } else if (target.assetKind == DocumentAssetKind::Xaml) {
            if (poppedChild.hostXamlElemId >= 0 &&
                xamlController_.Dom().GetElement(poppedChild.hostXamlElemId) != nullptr) {
                xamlController_.SelectElement(poppedChild.hostXamlElemId);
                SyncXamlDesignerSelectionToUi();
                SyncXamlContextInspectorToUi(true);
            }
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(rootObj, "HostSetLiveBackdropState", {aero::UnifiedValue{xamlLiveBackdropEnabled_}});
            }
        }
        SyncBreadcrumbsToUi();
        lastSyncedIdentityHeaderKey_.clear();
        SyncInspectorIdentityHeaderToUi();
        SyncStatusBarToUi();
    }
    return ok;
}

bool StudioWorkbenchSession::PopDrillDown() {
    if (breadcrumbStack_.size() <= 1u) return false;
    return PopToBreadcrumb(breadcrumbStack_.size() - 2u);
}

std::filesystem::path StudioWorkbenchSession::ResolveCompanionScriptForActiveDocument(
    std::string* outSuggestedRelPath) const {
    const auto scripts = assetDb_.AssetsOfKind(AssetKind::RealScript);
    if (activeEditorMode_ == EditorContextMode::Xaml && !activeXamlPath_.empty()) {
        if (outSuggestedRelPath) {
            *outSuggestedRelPath = "scripts/" + ToUtf8GenericStr(activeXamlPath_.stem()) + ".rs";
        }
        // First check x:Class or stem match without picking unrelated fallback script
        const auto& dom = xamlController_.Dom();
        std::string shortClass;
        if (dom.RootElementId() >= 0) {
            if (const auto clsAttr = dom.GetAttributeValue(dom.RootElementId(), "x:Class")) {
                shortClass = std::string(*clsAttr);
                if (const std::size_t dot = shortClass.rfind('.'); dot != std::string::npos && dot + 1u < shortClass.size()) {
                    shortClass = shortClass.substr(dot + 1u);
                }
            }
        }
        if (!shortClass.empty()) {
            for (const auto& rec : scripts) {
                if (ToUtf8GenericStr(rec.absolutePath.stem()) == shortClass) return rec.absolutePath;
            }
        }
        const std::string xStem = ToUtf8GenericStr(activeXamlPath_.stem());
        for (const auto& rec : scripts) {
            const std::string sStem = ToUtf8GenericStr(rec.absolutePath.stem());
            if (sStem == xStem || sStem == xStem + "ViewModel" || sStem == xStem + "Controller") {
                return rec.absolutePath;
            }
        }
        if (!shortClass.empty() || !scripts.empty()) {
            const std::filesystem::path paired = ResolvePairedXamlCodeBehindPath();
            if (!paired.empty()) return paired;
        }
        return {};
    }

    if (activeEditorMode_ == EditorContextMode::Scene) {
        if (selectedEntityId_ != 0u) {
            if (const auto* tn = schemaDoc_.FindTreeNode(selectedEntityId_)) {
                for (const auto& cid : tn->attachedCardIds) {
                    if (cid.find("::") != std::string::npos || cid.find('.') != std::string::npos) {
                        std::string shortType = cid;
                        if (const std::size_t col = shortType.rfind("::"); col != std::string::npos) {
                            shortType = shortType.substr(col + 2u);
                        } else if (const std::size_t dot = shortType.rfind('.'); dot != std::string::npos) {
                            shortType = shortType.substr(dot + 1u);
                        }
                        if (outSuggestedRelPath) *outSuggestedRelPath = "scripts/" + shortType + ".rs";
                        for (const auto& rec : scripts) {
                            if (ToUtf8GenericStr(rec.absolutePath.stem()) == shortType) {
                                return rec.absolutePath;
                            }
                            const std::string txt = ReadFileUtf8(rec.absolutePath);
                            if (txt.find("class " + shortType) != std::string::npos) {
                                return rec.absolutePath;
                            }
                        }
                    }
                }
            }
        }
        if (!activeScenePath_.empty()) {
            const std::string stem = ToUtf8GenericStr(activeScenePath_.stem());
            if (outSuggestedRelPath) *outSuggestedRelPath = "scripts/" + stem + "Controller.rs";
            for (const auto& rec : scripts) {
                const std::string sStem = ToUtf8GenericStr(rec.absolutePath.stem());
                if (sStem == stem || sStem == stem + "Controller" || sStem == stem + "ViewModel") {
                    return rec.absolutePath;
                }
            }
        }
        if (!scripts.empty()) return scripts.front().absolutePath;
        return {};
    }

    std::filesystem::path activeDoc;
    if (activeEditorMode_ == EditorContextMode::Motion) activeDoc = activeMotionPath_;
    else if (activeEditorMode_ == EditorContextMode::Sequencer) activeDoc = activeSequencerPath_;
    else if (activeEditorMode_ == EditorContextMode::Graph) activeDoc = activeGraphPath_;
    if (!activeDoc.empty()) {
        const std::string stem = ToUtf8GenericStr(activeDoc.stem());
        std::string ext = ToUtf8GenericStr(activeDoc.extension());
        for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (ext == ".anim2d") {
            const std::filesystem::path sameDirRs = activeDoc.parent_path() / (stem + ".rs");
            if (outSuggestedRelPath) *outSuggestedRelPath = RelativeProjectPath(sameDirRs);
            std::error_code ec;
            if (std::filesystem::is_regular_file(sameDirRs, ec)) return sameDirRs;
            if (const auto* a2 = motionEditor_.GetAnim2DAsset(); a2 && !a2->controllerScript.empty() && !assetDb_.ProjectRoot().empty()) {
                const std::filesystem::path csPath = (assetDb_.ProjectRoot() / U8Path(a2->controllerScript)).lexically_normal();
                if (std::filesystem::is_regular_file(csPath, ec)) return csPath;
            }
            for (const auto& rec : scripts) {
                if (ToUtf8GenericStr(rec.absolutePath.stem()) == stem) return rec.absolutePath;
            }
            return {};
        }
        if (outSuggestedRelPath) *outSuggestedRelPath = "scripts/" + stem + ".rs";
        for (const auto& rec : scripts) {
            const std::string sStem = ToUtf8GenericStr(rec.absolutePath.stem());
            if (sStem == stem || sStem == stem + "Controller" || sStem == stem + "ViewModel") {
                return rec.absolutePath;
            }
        }
    } else if (outSuggestedRelPath) {
        *outSuggestedRelPath = "scripts/CompanionScript.rs";
    }
    if (!scripts.empty()) return scripts.front().absolutePath;
    return {};
}

void StudioWorkbenchSession::SyncCompanionScriptSplitToUi(
    bool needsCreateOrSelect,
    std::string_view suggestedRel) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    std::string relPath;
    std::string code;
    if (companionSplitActive_ && !companionScriptPath_.empty()) {
        relPath = RelativeProjectPath(companionScriptPath_);
        const std::string key = ToUtf8GenericStr(companionScriptPath_);
        if (const auto it = scriptBuffersByPath_.find(key); it != scriptBuffersByPath_.end()) {
            code = it->second;
        } else {
            code = ReadFileUtf8(companionScriptPath_);
            scriptBuffersByPath_[key] = code;
            scriptSavedBuffersByPath_[key] = code;
        }
        if (scriptSavedBuffersByPath_.find(key) == scriptSavedBuffersByPath_.end()) {
            scriptSavedBuffersByPath_[key] = ReadFileUtf8(companionScriptPath_);
        }
    }

    std::string candidateScriptsPipe;
    if (needsCreateOrSelect) {
        for (const auto& rec : assetDb_.AssetsOfKind(AssetKind::RealScript)) {
            if (!candidateScriptsPipe.empty()) candidateScriptsPipe.push_back('|');
            candidateScriptsPipe += rec.relativePath;
        }
    }

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetSplitRsState",
        {aero::UnifiedValue{companionSplitActive_},
         aero::UnifiedValue{aero::StringValue{std::string_view{relPath}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{code}}},
         aero::UnifiedValue{needsCreateOrSelect},
         aero::UnifiedValue{aero::StringValue{std::string_view{suggestedRel}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{candidateScriptsPipe}}}});
}

bool StudioWorkbenchSession::SaveCompanionScript(std::string_view code) {
    if (companionScriptPath_.empty()) return false;
    activeScriptPath_ = companionScriptPath_;
    const bool ok = SaveAndHotReloadActiveScript(std::string(code), nullptr);
    if (ok) {
        xamlVmBindingsCacheValid_ = false;
        SyncInspectorVmBindingsToUi();
    }
    return ok;
}

bool StudioWorkbenchSession::CloseDocumentTab(std::string_view relPath, bool force) {
    if (relPath.empty()) return false;
    auto it = std::find_if(openDocumentTabs_.begin(), openDocumentTabs_.end(), [&](const OpenDocumentTab& t) {
        return t.relPath == relPath;
    });
    if (it == openDocumentTabs_.end()) return false;

    const bool dirty = IsDocumentTabDirty(*it);
    if (dirty && !force) {
        const std::string promptRel = it->relPath;
        const std::string promptDisp = it->displayName;
        SyncDocumentTabsToUi();
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostPromptCloseDirtyDocument",
                {aero::UnifiedValue{aero::StringValue{std::string_view{promptRel}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{promptDisp}}}});
        }
        return true;
    }

    const std::size_t idx = static_cast<std::size_t>(it - openDocumentTabs_.begin());
    const OpenDocumentTab removed = *it;
    openDocumentTabs_.erase(it);
    if (lastVisualDocumentRelPath_ == removed.relPath) {
        lastVisualDocumentRelPath_.clear();
    }

    bool breadcrumbsModified = false;
    {
        std::size_t matchBcIdx = breadcrumbStack_.size();
        for (std::size_t bi = 0u; bi < breadcrumbStack_.size(); ++bi) {
            std::error_code bcEc;
            if (breadcrumbStack_[bi].relPath == removed.relPath ||
                (!breadcrumbStack_[bi].absPath.empty() && !removed.absPath.empty() &&
                 (breadcrumbStack_[bi].absPath == removed.absPath ||
                  std::filesystem::equivalent(breadcrumbStack_[bi].absPath, removed.absPath, bcEc)))) {
                matchBcIdx = bi;
                break;
            }
        }
        if (matchBcIdx < breadcrumbStack_.size()) {
            breadcrumbsModified = true;
            if (matchBcIdx + 1u < breadcrumbStack_.size()) {
                breadcrumbStack_.erase(
                    breadcrumbStack_.begin(),
                    breadcrumbStack_.begin() + static_cast<std::ptrdiff_t>(matchBcIdx + 1u));
            } else {
                breadcrumbStack_.pop_back();
            }
        }
    }

    if (removed.assetKind == DocumentAssetKind::Script) {
        openScriptTabs_.erase(
            std::remove(openScriptTabs_.begin(), openScriptTabs_.end(), removed.absPath),
            openScriptTabs_.end());
        if (force) {
            const std::string key = ToUtf8GenericStr(removed.absPath);
            if (const auto savIt = scriptSavedBuffersByPath_.find(key); savIt != scriptSavedBuffersByPath_.end()) {
                scriptBuffersByPath_[key] = savIt->second;
            } else {
                scriptBuffersByPath_.erase(key);
            }
        }
        std::error_code eqEc;
        const bool removedIsActiveScript = !activeScriptPath_.empty() &&
            (removed.absPath == activeScriptPath_ || std::filesystem::equivalent(removed.absPath, activeScriptPath_, eqEc));
        if (removedIsActiveScript) {
            activeScriptPath_.clear();
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostSetScriptBuffer",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{""}}}});
            }
        }
        SyncScriptTabsToUi();
    } else if (removed.assetKind == DocumentAssetKind::Xaml) {
        openXamlTabs_.erase(
            std::remove(openXamlTabs_.begin(), openXamlTabs_.end(), removed.absPath),
            openXamlTabs_.end());
        const std::string key = ToUtf8GenericStr(removed.absPath);
        // Closing/discarding a tab must not resurrect a pre-conflict snapshot on reopen.
        xamlBuffersByPath_.erase(key);
        xamlSavedBuffersByPath_.erase(key);
        for (auto draft = xamlDatasetDrafts_.begin(); draft != xamlDatasetDrafts_.end();) {
            if (draft->first.rfind(key + "\n", 0u) == 0u) draft = xamlDatasetDrafts_.erase(draft);
            else ++draft;
        }
        xamlLocalePreviews_.erase(key);
        std::error_code eqEc;
        const bool removedIsActiveXaml = !activeXamlPath_.empty() &&
            (removed.absPath == activeXamlPath_ || std::filesystem::equivalent(removed.absPath, activeXamlPath_, eqEc));
        if (removedIsActiveXaml) {
            activeXamlPath_.clear();
            xamlLiveSampleOverrides_.clear();
            xamlStoryboardRecEnabled_ = false;
            xamlController_.ExitIsolationScope();
            activePreviewVsmGroup_.clear();
            activePreviewVsmState_.clear();
            activePreviewVsmGroupStates_.clear();
            lastSyncedXamlSource_.clear();
            lastValidatedXamlSource_.clear();
            CancelPendingXamlValidation();
            (void)xamlController_.LoadSource("", nullptr);
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostSetXamlSourceAndPreview",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{""}}}});
            }
        }
        SyncXamlTabsToUi();
    } else if (removed.assetKind == DocumentAssetKind::Motion) {
        const std::string key = ToUtf8GenericStr(removed.absPath);
        if (force) {
            if (const auto savIt = motionSavedBytesByPath_.find(key); savIt != motionSavedBytesByPath_.end()) {
                motionBuffersByPath_[key] = savIt->second;
            } else {
                motionBuffersByPath_.erase(key);
            }
        }
        std::error_code eqEc;
        const bool removedIsActiveMotion = !activeMotionPath_.empty() &&
            (removed.absPath == activeMotionPath_ || std::filesystem::equivalent(removed.absPath, activeMotionPath_, eqEc));
        if (removedIsActiveMotion) {
            motionEditor_.DetachLive();
            activeMotionPath_.clear();
            inspectorShowingMotionState_ = false;
        }
    } else if (removed.assetKind == DocumentAssetKind::Graph) {
        const std::string key = ToUtf8GenericStr(removed.absPath);
        if (force) {
            if (const auto savIt = graphSavedBuffersByPath_.find(key); savIt != graphSavedBuffersByPath_.end()) {
                graphBuffersByPath_[key] = savIt->second;
            } else {
                graphBuffersByPath_.erase(key);
            }
        }
        std::error_code eqEc;
        if (!activeGraphPath_.empty() &&
            (removed.absPath == activeGraphPath_ || std::filesystem::equivalent(removed.absPath, activeGraphPath_, eqEc))) {
            activeGraphPath_.clear();
            selectedGraphNodeId_.clear();
            selectedGraphNodeIds_.clear();
            inspectorShowingGraphNode_ = false;
        }
    } else if (removed.assetKind == DocumentAssetKind::Sequencer) {
        const std::string key = ToUtf8GenericStr(removed.absPath);
        if (force) {
            if (const auto savIt = seqSavedBuffersByPath_.find(key); savIt != seqSavedBuffersByPath_.end()) {
                seqBuffersByPath_[key] = savIt->second;
            } else {
                seqBuffersByPath_.erase(key);
            }
        }
        std::error_code eqEc;
        if (!activeSequencerPath_.empty() &&
            (removed.absPath == activeSequencerPath_ || std::filesystem::equivalent(removed.absPath, activeSequencerPath_, eqEc))) {
            activeSequencerPath_.clear();
        }
    } else if (removed.assetKind == DocumentAssetKind::Scene) {
        std::error_code eqEc;
        const bool removedIsActiveScene = !activeScenePath_.empty() &&
            (removed.absPath == activeScenePath_ || std::filesystem::equivalent(removed.absPath, activeScenePath_, eqEc));
        if (removedIsActiveScene) {
            activeScenePath_.clear();
            CaptureSavedSceneContent();
            schemaDoc_.ReplaceAllNodes({});
            schemaDoc_.SetDocumentName("");
            schemaDoc_.SetDocumentGuid({});
            selectedEntityId_ = 0u;
            selectedEntityIds_.clear();
            inspectorLocked_ = false;
            lockedInspectorEntityIds_.clear();
            transactionBus_.Clear();
            autoSave_.SetActiveDocumentPath("");
            autoSave_.MarkSaved(transactionBus_.Revision(), transactionBus_.CurrentTopCommandId());
            autoSave_.DiscardRecovery();
            if (!openDocumentTabs_.empty()) {
                SyncOutlinerToUi();
                SyncInspectorToUi();
                SyncSceneViewportOverlaysToUi();
                SyncUndoHistoryToUi();
                SyncAutoSaveToUi();
                SyncStatusBarToUi();
            }
        }
    }

    if (breadcrumbsModified) {
        const bool hasSceneAncestor = std::any_of(
            breadcrumbStack_.begin(), breadcrumbStack_.end(),
            [](const BreadcrumbEntry& bc) { return bc.assetKind == DocumentAssetKind::Scene; });
        const bool hasXamlAncestor = std::any_of(
            breadcrumbStack_.begin(), breadcrumbStack_.end(),
            [](const BreadcrumbEntry& bc) { return bc.assetKind == DocumentAssetKind::Xaml; });

        if (removed.assetKind == DocumentAssetKind::Scene && !hasSceneAncestor) {
            lastSceneTearOffRgba_.clear();
            if (activeEditorMode_ == EditorContextMode::Xaml) {
                xamlLiveBackdropEnabled_ = false;
                if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostSetLiveBackdropState", {aero::UnifiedValue{false}});
                }
                RenderSceneViewportAndPublishTexture();
            } else if (activeEditorMode_ == EditorContextMode::Motion) {
                if (!hasXamlAncestor) {
                    motionLiveBackdrop_ = false;
                    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                        (void)appHost_.InvokeScriptMethod(rootObj, "HostSetLiveBackdropState", {aero::UnifiedValue{false}});
                    }
                }
                (void)RenderMotionViewportAndPublishTexture();
            }
        } else if (removed.assetKind == DocumentAssetKind::Xaml && !hasXamlAncestor) {
            capturedHudBackdropRgba_.clear();
            capturedHudBackdropW_ = 0u;
            capturedHudBackdropH_ = 0u;
            if (activeEditorMode_ == EditorContextMode::Motion) {
                if (!hasSceneAncestor) {
                    motionLiveBackdrop_ = false;
                    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                        (void)appHost_.InvokeScriptMethod(rootObj, "HostSetLiveBackdropState", {aero::UnifiedValue{false}});
                    }
                }
                (void)RenderMotionViewportAndPublishTexture();
            }
        }
    }

    const bool wasActive = (activeDocumentRelPath_ == removed.relPath);
    if (openDocumentTabs_.empty()) {
        activeDocumentRelPath_.clear();
        lastVisualDocumentRelPath_.clear();
        breadcrumbStack_.clear();
        xamlStoryboardRecEnabled_ = false;
        activeScenePath_.clear();
        CaptureSavedSceneContent();
        activeScriptPath_.clear();
        activeXamlPath_.clear();
        xamlLiveSampleOverrides_.clear();
        activeGraphPath_.clear();
        activeSequencerPath_.clear();
        activeMotionPath_.clear();
        openScriptTabs_.clear();
        openXamlTabs_.clear();
        schemaDoc_.ReplaceAllNodes({});
        schemaDoc_.SetDocumentName("");
        schemaDoc_.SetDocumentGuid({});
        selectedEntityId_ = 0u;
        selectedEntityIds_.clear();
        inspectorLocked_ = false;
        lockedInspectorEntityIds_.clear();
        transactionBus_.Clear();
        autoSave_.SetActiveDocumentPath("");
        autoSave_.MarkSaved(transactionBus_.Revision(), transactionBus_.CurrentTopCommandId());
        autoSave_.DiscardRecovery();
        xamlController_.ExitIsolationScope();
        activePreviewVsmGroup_.clear();
        activePreviewVsmState_.clear();
        activePreviewVsmGroupStates_.clear();
        lastSyncedXamlSource_.clear();
        lastValidatedXamlSource_.clear();
        CancelPendingXamlValidation();
        (void)xamlController_.LoadSource("", nullptr);
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetScriptBuffer",
                {aero::UnifiedValue{aero::StringValue{std::string_view{""}}}});
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetXamlSourceAndPreview",
                {aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{""}}}});
        }
        SyncScriptTabsToUi();
        SyncXamlTabsToUi();
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncDocumentTabsToUi();
        SyncBreadcrumbsToUi();
        SyncStatusBarToUi();
        return true;
    }
    if (wasActive) {
        if (companionSplitActive_) {
            companionSplitActive_ = false;
            companionScriptPath_.clear();
            SyncCompanionScriptSplitToUi(false, {});
        }
        OpenDocumentTab nextTab = openDocumentTabs_[std::min(idx, openDocumentTabs_.size() - 1u)];
        bool restoreWithPreservedBreadcrumbs = false;
        if (breadcrumbsModified && !breadcrumbStack_.empty()) {
            const BreadcrumbEntry& bcBack = breadcrumbStack_.back();
            for (const auto& t : openDocumentTabs_) {
                std::error_code bcEc;
                if (t.relPath == bcBack.relPath ||
                    (!t.absPath.empty() && !bcBack.absPath.empty() &&
                     (t.absPath == bcBack.absPath || std::filesystem::equivalent(t.absPath, bcBack.absPath, bcEc)))) {
                    nextTab = t;
                    restoreWithPreservedBreadcrumbs = true;
                    break;
                }
            }
        }
        activeDocumentRelPath_ = nextTab.relPath;
        const bool prevSuppress = suppressingBreadcrumbReset_;
        if (restoreWithPreservedBreadcrumbs) {
            suppressingBreadcrumbReset_ = true;
        }
        const bool restored = RestoreDocumentFromTab(nextTab, true);
        suppressingBreadcrumbReset_ = prevSuppress;

        const bool hasSceneAnc = std::any_of(
            breadcrumbStack_.begin(), breadcrumbStack_.end(),
            [](const BreadcrumbEntry& bc) { return bc.assetKind == DocumentAssetKind::Scene; });
        const bool hasXamlAnc = std::any_of(
            breadcrumbStack_.begin(), breadcrumbStack_.end(),
            [](const BreadcrumbEntry& bc) { return bc.assetKind == DocumentAssetKind::Xaml; });
        if (!restoreWithPreservedBreadcrumbs || breadcrumbStack_.size() <= 1u) {
            if (activeEditorMode_ == EditorContextMode::Xaml && !hasSceneAnc) {
                xamlLiveBackdropEnabled_ = false;
                if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostSetLiveBackdropState", {aero::UnifiedValue{false}});
                }
            } else if (activeEditorMode_ == EditorContextMode::Motion && !hasSceneAnc && !hasXamlAnc) {
                motionLiveBackdrop_ = false;
                if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostSetLiveBackdropState", {aero::UnifiedValue{false}});
                }
            } else if (activeEditorMode_ != EditorContextMode::Xaml && activeEditorMode_ != EditorContextMode::Motion) {
                xamlLiveBackdropEnabled_ = false;
                motionLiveBackdrop_ = false;
                if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostSetLiveBackdropState", {aero::UnifiedValue{false}});
                }
            }
        } else if (nextTab.assetKind == DocumentAssetKind::Xaml) {
            RenderSceneViewportAndPublishTexture();
        }
        if (!restored) {
            SyncDocumentTabsToUi();
        }
        SyncBreadcrumbsToUi();
        SyncStatusBarToUi();
        return true;
    }
    SyncDocumentTabsToUi();
    if (breadcrumbsModified) {
        SyncBreadcrumbsToUi();
        SyncStatusBarToUi();
    }
    return true;
}

void StudioWorkbenchSession::SyncDocumentTabsToUi() {
    lastSyncedTabRevision_ = transactionBus_.Revision();
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    std::string activeKind = "empty";
    std::string activeTitle;
    for (auto& tab : openDocumentTabs_) {
        tab.isDirty = IsDocumentTabDirty(tab);
        if (tab.relPath == activeDocumentRelPath_) {
            activeKind = DocumentKindTag(tab.assetKind);
            activeTitle = tab.displayName;
        }
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearDocumentTabs");
    for (const auto& tab : openDocumentTabs_) {
        const bool isActive = (tab.relPath == activeDocumentRelPath_);
        const char* kTag = DocumentKindTag(tab.assetKind);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddDocumentTab",
            {aero::UnifiedValue{aero::StringValue{std::string_view{tab.relPath}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{kTag}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{tab.displayName}}},
             aero::UnifiedValue{isActive},
             aero::UnifiedValue{tab.isDirty}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitDocumentTabs");
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetDocumentStageMode",
        {aero::UnifiedValue{aero::StringValue{std::string_view{activeKind}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{activeDocumentRelPath_}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{activeTitle}}}});
}

std::filesystem::path StudioWorkbenchSession::ResolvePairedXamlCodeBehindPath() const {
    const auto& dom = xamlController_.Dom();
    std::string xClass;
    if (dom.RootElementId() >= 0) {
        if (const auto clsAttr = dom.GetAttributeValue(dom.RootElementId(), "x:Class")) {
            xClass = std::string(*clsAttr);
        }
    }
    std::string shortClass = xClass;
    if (const std::size_t dot = shortClass.rfind('.'); dot != std::string::npos && dot + 1u < shortClass.size()) {
        shortClass = shortClass.substr(dot + 1u);
    }

    const auto scripts = assetDb_.AssetsOfKind(AssetKind::RealScript);
    if (!shortClass.empty()) {
        for (const auto& rec : scripts) {
            if (ToUtf8GenericStr(rec.absolutePath.stem()) == shortClass) {
                return rec.absolutePath;
            }
            std::string content;
            const std::string key = ToUtf8GenericStr(rec.absolutePath);
            if (const auto it = scriptBuffersByPath_.find(key); it != scriptBuffersByPath_.end()) {
                content = it->second;
            } else {
                content = ReadFileUtf8(rec.absolutePath);
            }
            if (content.find("class " + shortClass) != std::string::npos) {
                return rec.absolutePath;
            }
        }
    }
    if (!activeXamlPath_.empty()) {
        const std::string xStem = ToUtf8GenericStr(activeXamlPath_.stem());
        for (const auto& rec : scripts) {
            const std::string sStem = ToUtf8GenericStr(rec.absolutePath.stem());
            if (sStem == xStem || sStem == xStem + "ViewModel" || sStem == xStem + "Controller") {
                return rec.absolutePath;
            }
        }
    }
    if (!activeScriptPath_.empty()) {
        return activeScriptPath_;
    }
    if (!scripts.empty()) {
        return scripts.front().absolutePath;
    }
    return {};
}

bool StudioWorkbenchSession::SaveAndHotReloadActiveScript(
    const std::string& newCode,
    ScriptReloadStats* outStats) {
    if (XamlDesignDataSynthesizer::IsSampleDataJsonFile(assetDb_.ProjectRoot(), activeScriptPath_)) {
        const std::string key = ToUtf8GenericStr(activeScriptPath_);
        const auto saved = scriptSavedBuffersByPath_.find(key);
        std::string error = "Reopen the sample dataset before saving.";
        if (outStats) *outStats = ScriptReloadStats{};
        if (saved == scriptSavedBuffersByPath_.end() ||
            !XamlDesignDataSynthesizer::ReplaceSampleDataJson(
                assetDb_.ProjectRoot(), activeScriptPath_, newCode, saved->second, &error)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "SampleData", error);
            const auto root = appHost_.RootScriptObject();
            if (root.valid()) {
                (void)appHost_.InvokeScriptMethod(root, "HostShowToast",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"warning"}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{error}}}});
            }
            SyncStatusBarToUi();
            return false;
        }
        scriptBuffersByPath_[key] = newCode;
        scriptSavedBuffersByPath_[key] = newCode;
        const auto relative = activeScriptPath_.lexically_relative(assetDb_.ProjectRoot());
        if (!relative.empty()) sessionModifiedRelPaths_.insert(ToUtf8GenericStr(relative));
        xamlBoundsDirty_ = true;
        scriptDiagnosticsDirty_ = false;
        SyncDocumentTabsToUi();
        RefreshGitStatus();
        AppendConsoleLog(ConsoleSeverity::Info, "SampleData", "Saved sample dataset: " + ToUtf8GenericStr(relative));
        SyncStatusBarToUi();
        return true;
    }
    const bool wasWatching = assetDb_.IsWatcherRunning();
    if (wasWatching) assetDb_.StopBackgroundWatcher();

    std::string effectiveCode = newCode;
    if (!activeScriptPath_.empty()) {
        if (!WriteFileUtf8(activeScriptPath_, newCode)) {
            if (wasWatching) assetDb_.StartBackgroundWatcher();
            AppendConsoleLog(
                ConsoleSeverity::Error,
                "Script",
                "Failed to write script file: " + ToUtf8GenericStr(activeScriptPath_.filename()));
            SyncStatusBarToUi();
            return false;
        }
        const std::string skey = ToUtf8GenericStr(activeScriptPath_);
        if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto rel = std::filesystem::relative(activeScriptPath_, assetDb_.ProjectRoot(), ec);
            if (!ec) sessionModifiedRelPaths_.insert(ToUtf8GenericStr(rel));
        }
        (void)assetDb_.ScanWorkspace();
        {
            const std::string diskCode = ReadFileUtf8(activeScriptPath_);
            if (!diskCode.empty() && diskCode != effectiveCode) {
                effectiveCode = diskCode;
                if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostSetScriptBuffer",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{effectiveCode}}}});
                }
            } else if (newCode.empty() && diskCode != newCode) {
                effectiveCode = diskCode;
                if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostSetScriptBuffer",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{effectiveCode}}}});
                }
            }
        }
        scriptBuffersByPath_[skey] = effectiveCode;
        scriptSavedBuffersByPath_[skey] = effectiveCode;
        SyncDocumentTabsToUi();
    }

    std::string activeExt = ToUtf8GenericStr(activeScriptPath_.extension());
    for (char& ch : activeExt) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    const bool isActiveCSharp = (activeExt == ".cs");

    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!activeScriptPath_.empty() && !isActiveCSharp) {
        const auto diags = langBridge_.OpenOrUpdateDocument(ToUtf8GenericStr(activeScriptPath_), effectiveCode);
        if (rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostClearDiagnostics");
            (void)appHost_.InvokeScriptMethod(rootObj, "HostClearScriptDiagnostics");
            for (const auto& d : diags) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddDiagnostic",
                    {aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.line + 1u)},
                     aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.column + 1u)},
                     aero::UnifiedValue{static_cast<std::int64_t>(2)},
                     aero::UnifiedValue{aero::StringValue{std::string_view{d.message}}}});
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddScriptDiagnostic",
                    {aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.line + 1u)},
                     aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.column + 1u)},
                     aero::UnifiedValue{aero::StringValue{std::string_view{d.message}}}});
            }
            (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitScriptDiagnostics");
        }
    }

    if (isActiveCSharp) {
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        if (outStats) *outStats = ScriptReloadStats{};
        AppendConsoleLog(ConsoleSeverity::Info, "Code", "Saved C# script: " + ToUtf8GenericStr(activeScriptPath_.filename()));
        RefreshGitStatus();
        SyncAssetBrowserToUi();
        if (activeEditorMode_ == EditorContextMode::Script) {
            SyncScriptContextInspectorToUi();
        }
        SyncStatusBarToUi();
        return true;
    }

    auto sources = GatherProjectScriptsAndGraphs();
    if (activeScriptPath_.empty()) {
        sources.push_back(realscript::compiler::SourceFile{"inline_live.rs", effectiveCode});
    }
    lastReloadStats_ = uiPreviewRunner_->HotReloadScripts(sources);
    if (uiPreviewRunner_->IsRunning() && lastReloadStats_.succeeded) {
        const std::string_view surface = xamlInlinePreviewActive_ ? "inline" : "game";
        (void)InvokeShellMethod(appHost_, "HostLiveXamlPreviewChanged", {aero::StringValue{surface}});
        if (xamlFocusGraphOn_) SyncXamlFocusGraphToUi(xamlInlinePreviewActive_, true);
    }
    if (HasExternalRuntimeConnected()) {
        lastReloadStats_ = externalRuntimeBridge_->HotReloadScripts(sources);
    }
    ++scriptSchemaGenCounter_;
    RegisterScriptTypesIntoSchemaRegistry();
    if (outStats) *outStats = lastReloadStats_;

    if (wasWatching) assetDb_.StartBackgroundWatcher();

    for (const auto& d : lastReloadStats_.diagnostics) {
        AppendConsoleLog(ConsoleSeverity::Error, "HotReload", d);
    }

    const std::string msg = lastReloadStats_.succeeded
        ? ("[HotReload OK] " + std::to_string(lastReloadStats_.updatedInstances) +
           " instances migrated in " + std::to_string(static_cast<int>(lastReloadStats_.compileAndReloadMs)) + " ms")
        : ("[HotReload Failed] " + (lastReloadStats_.diagnostics.empty() ? std::string("compile error") : lastReloadStats_.diagnostics.front()));
    AppendConsoleLog(lastReloadStats_.succeeded ? ConsoleSeverity::Info : ConsoleSeverity::Error, "HotReload", msg);

    RefreshDebugProgramBinding();
    xamlLanguageService_.RebuildSchema(AEROGUI_STDLIB_DIR, config_.studioRootDir, assetDb_.ProjectRoot());
    xamlLanguageService_.IngestProjectScriptsMap(scriptBuffersByPath_);
    ScanAndLoadEditorPlugins();
    (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnAfterHotReload);
    RefreshGitStatus();
    SyncAssetBrowserToUi();
    SyncInspectorToUi();
    RenderGameViewportAndPublishTexture();
    SyncStatusBarToUi();
    return lastReloadStats_.succeeded;
}

bool StudioWorkbenchSession::SaveActiveXaml(const std::string& newXaml, std::string* outError) {
    if (activeXamlPath_.empty()) {
        if (outError) *outError = "No active XAML path";
        return false;
    }

    const bool wasWatching = assetDb_.IsWatcherRunning();
    if (wasWatching) assetDb_.StopBackgroundWatcher();
    // Always check disk here too: the watcher is asynchronous, and inactive
    // tabs may never have received a change event.
    const auto saved = xamlSavedBuffersByPath_.find(ToUtf8GenericStr(activeXamlPath_));
    std::string disk;
    if (saved == xamlSavedBuffersByPath_.end() || !ReadXamlSnapshot(activeXamlPath_, disk) ||
        (disk != saved->second && disk != newXaml)) {
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        const std::string message = "Save blocked: " + ToUtf8GenericStr(activeXamlPath_.filename()) +
            " changed externally or is unreadable. Use the tab's Reload from Disk after checking the file.";
        AppendConsoleLog(ConsoleSeverity::Error, "XAML", message);
        if (outError) *outError = message;
        return false;
    }
    // Reject stale source payloads even if their destination tab is clean.
    const auto incoming = XamlAssetHeader(newXaml);
    if (!incoming.empty() && !XamlAssetHeader(disk).empty() && incoming != XamlAssetHeader(disk)) {
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        const std::string message = "Save blocked: XAML belongs to a different asset.";
        AppendConsoleLog(ConsoleSeverity::Error, "XAML", message);
        if (outError) *outError = message;
        return false;
    }
    // An unchanged code editor can normalize CRLF. Do not rewrite a clean
    // tab simply because it was active when Ctrl+S was pressed.
    const bool written = SourceTextMatchesSaved(disk, newXaml) || WriteFileUtf8(activeXamlPath_, newXaml);
    std::string relXaml = ToUtf8GenericStr(activeXamlPath_.filename());
    std::string effectiveXaml = newXaml;
    if (written) {
        if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto rel = std::filesystem::relative(activeXamlPath_, assetDb_.ProjectRoot(), ec);
            if (!ec) {
                relXaml = ToUtf8GenericStr(rel);
                sessionModifiedRelPaths_.insert(relXaml);
            }
        }
        (void)assetDb_.ScanWorkspace();
        const std::string diskXaml = ReadFileUtf8(activeXamlPath_);
        if (!diskXaml.empty() && diskXaml != newXaml) {
            effectiveXaml = diskXaml;
        }
    }
    if (wasWatching) assetDb_.StartBackgroundWatcher();

    if (!written) {
        if (outError) *outError = "Failed to write XAML file: " + ToUtf8GenericStr(activeXamlPath_);
        AppendConsoleLog(ConsoleSeverity::Error, "XAML", "Failed to save " + ToUtf8GenericStr(activeXamlPath_.filename()));
        return false;
    }

    std::string parseErr;
    // The inspector already edited this exact DOM. Saving it must not reset
    // the selection, key object, artboard scope, or live preview.
    const bool reloadDesigner = effectiveXaml != xamlController_.SourceText() ||
        xamlController_.Dom().RootElementId() < 0;
    bool parsedOk = true;
    if (reloadDesigner) {
        struct SelectionAnchor {
            std::string name;
            std::string tag;
            std::vector<std::pair<std::string, std::size_t>> route;
        };
        const auto nameOf = [](const auto& dom, std::int32_t id) {
            if (const auto name = dom.GetAttributeValue(id, "x:Name")) return std::string(*name);
            if (const auto name = dom.GetAttributeValue(id, "Name")) return std::string(*name);
            return std::string{};
        };
        const auto capture = [&](std::int32_t id) {
            SelectionAnchor anchor;
            const auto& dom = xamlController_.Dom();
            if (const auto* item = dom.GetElement(id)) {
                anchor.tag = item->rawName;
                anchor.name = nameOf(dom, id);
            }
            for (const auto* child = dom.GetElement(id); child && child->parentId >= 0;) {
                const auto* parent = dom.GetElement(child->parentId);
                if (!parent) { anchor.tag.clear(); break; }
                const auto slot = std::find(parent->children.begin(), parent->children.end(), child->id);
                if (slot == parent->children.end()) { anchor.tag.clear(); break; }
                anchor.route.emplace_back(child->rawName,
                    static_cast<std::size_t>(slot - parent->children.begin()));
                child = parent;
            }
            std::reverse(anchor.route.begin(), anchor.route.end());
            return anchor;
        };
        const auto resolve = [&](const SelectionAnchor& anchor) -> std::int32_t {
            if (anchor.tag.empty()) return -1;
            const auto& dom = xamlController_.Dom();
            auto id = dom.RootElementId();
            for (const auto& [tag, index] : anchor.route) {
                const auto* parent = dom.GetElement(id);
                const auto* child = parent && index < parent->children.size()
                    ? dom.GetElement(parent->children[index]) : nullptr;
                id = child && child->rawName == tag ? child->id : -1;
            }
            if (const auto* elem = dom.GetElement(id); elem && elem->rawName == anchor.tag &&
                    (anchor.name.empty() || nameOf(dom, id) == anchor.name)) {
                return id;
            }
            if (anchor.name.empty()) return -1;
            auto matching = std::int32_t{-1};
            for (const auto& element : dom.Elements()) {
                if (element.rawName != anchor.tag || nameOf(dom, element.id) != anchor.name) continue;
                if (matching >= 0) return -1;
                matching = element.id;
            }
            return matching;
        };
        const auto primary = capture(xamlController_.SelectedElementId());
        const auto key = capture(xamlController_.KeyObjectElementId());
        const auto scope = capture(xamlController_.IsolatedScopeElementId());
        std::vector<SelectionAnchor> selected;
        for (const auto id : xamlController_.SelectedElementIds()) selected.push_back(capture(id));
        parsedOk = xamlController_.LoadSource(effectiveXaml, &parseErr);
        if (parsedOk) {
            const auto scopeId = resolve(scope);
            if (scopeId >= 0) (void)xamlController_.EnterIsolationScope(scopeId);
            const auto primaryId = resolve(primary);
            xamlController_.SelectElement(-1);
            for (const auto& anchor : selected) {
                const auto id = resolve(anchor);
                if (id >= 0 && id != primaryId && !xamlController_.IsElementSelected(id)) {
                    xamlController_.ToggleSelectElement(id);
                }
            }
            if (primaryId >= 0) xamlController_.ToggleSelectElement(primaryId);
            const auto keyId = resolve(key);
            if (keyId >= 0 && xamlController_.IsElementSelected(keyId)) xamlController_.PromoteKeyObject(keyId);
        }
    }
    if (!parsedOk && outError) *outError = parseErr;
    {
        const std::string xKey = ToUtf8GenericStr(activeXamlPath_);
        xamlBuffersByPath_[xKey] = effectiveXaml;
        xamlSavedBuffersByPath_[xKey] = effectiveXaml;
    }

    SyncProjectLanguageContext();
    UpdateUiPreviewRunnerContext();
    const bool reloadHud = ActiveRuntimeBridge().IsRunning() &&
        (!HasExternalRuntimeConnected() || relXaml == projectSettings_.startupXamlPath);
    std::string reloadError;
    const bool applied = reloadHud && ActiveRuntimeBridge().HotReloadXaml(relXaml, effectiveXaml, &reloadError);
    if (applied) RenderGameViewportAndPublishTexture();
    if (reloadHud && uiPreviewRunner_ && &ActiveRuntimeBridge() == uiPreviewRunner_.get()) {
        const std::string_view surface = xamlInlinePreviewActive_ ? "inline" : "game";
        (void)InvokeShellMethod(appHost_, "HostLiveXamlPreviewChanged", {aero::StringValue{surface}});
        // A failed save reload may intentionally retain the old mounted UI.
        // Re-read the real router instead of unconditionally blanking its graph.
        if (xamlFocusGraphOn_) SyncXamlFocusGraphToUi(xamlInlinePreviewActive_, true);
    }

    if (reloadDesigner) SyncXamlDesignerToUi(true);
    SyncDocumentTabsToUi();
    RefreshGitStatus();
    SyncAssetBrowserToUi();
    SyncGameViewportHudToUi();
    // Save succeeded even if the running host kept its previous program.
    std::string result = (applied ? "Saved & reloaded XAML: " : "Saved XAML: ") + relXaml;
    if (!parsedOk) result += "; parse warning: " + parseErr;
    if (reloadHud && !applied) result += "; HUD reload failed: " + reloadError;
    AppendConsoleLog(parsedOk && (!reloadHud || applied) ? ConsoleSeverity::Info : ConsoleSeverity::Warn,
                     "XAML", result);
    SyncStatusBarToUi();
    return true;
}

bool StudioWorkbenchSession::SaveActiveMotion(std::string* outError) {
    if (!motionEditor_.IsLoaded()) {
        if (outError) *outError = "No active motion document loaded";
        return false;
    }
    std::filesystem::path target = activeMotionPath_.empty() ? motionEditor_.ActiveFilePath() : activeMotionPath_;
    if (target.empty()) {
        if (outError) *outError = "No active motion file path";
        return false;
    }
    const std::filesystem::path prevPath = activeMotionPath_;
    const bool wasWatching = assetDb_.IsWatcherRunning();
    if (wasWatching) assetDb_.StopBackgroundWatcher();
    std::string saveErr;
    const bool ok = motionEditor_.SaveAmobFile(target, &saveErr);
    if (ok) {
        activeMotionPath_ = motionEditor_.ActiveFilePath();
        const std::string mKey = ToUtf8GenericStr(activeMotionPath_);
        std::vector<std::uint8_t> savedBytes;
        if (motionEditor_.ExportAmobBytes(savedBytes, nullptr) && !savedBytes.empty()) {
            motionBuffersByPath_[mKey] = savedBytes;
            motionSavedBytesByPath_[mKey] = std::move(savedBytes);
        }
        if (!prevPath.empty() && prevPath != activeMotionPath_) {
            const std::string prevKey = ToUtf8GenericStr(prevPath);
            motionBuffersByPath_.erase(prevKey);
            motionSavedBytesByPath_.erase(prevKey);
            const std::string newRel = RelativeProjectPath(activeMotionPath_);
            const std::string newName = ToUtf8GenericStr(activeMotionPath_.filename());
            for (auto& tab : openDocumentTabs_) {
                std::error_code eqEc;
                if (tab.assetKind == DocumentAssetKind::Motion &&
                    (tab.absPath == prevPath || std::filesystem::equivalent(tab.absPath, prevPath, eqEc))) {
                    const std::string oldRel = tab.relPath;
                    tab.absPath = activeMotionPath_;
                    tab.relPath = newRel;
                    tab.displayName = newName;
                    if (activeDocumentRelPath_ == oldRel) {
                        activeDocumentRelPath_ = newRel;
                    }
                    break;
                }
            }
            SyncMotionHierarchyToUi();
            if (activeEditorMode_ == EditorContextMode::Motion) {
                SyncInspectorToUi();
            }
        }
        if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto rel = std::filesystem::relative(activeMotionPath_, assetDb_.ProjectRoot(), ec);
            if (!ec) sessionModifiedRelPaths_.insert(ToUtf8GenericStr(rel));
            (void)assetDb_.ScanWorkspace(nullptr);
        }
    }
    if (wasWatching) assetDb_.StartBackgroundWatcher();

    if (ok) {
        RefreshGitStatus();
        SyncAssetBrowserToUi();
        SyncDocumentTabsToUi();
        SyncStatusBarToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Motion", "Saved .amob: " + ToUtf8GenericStr(activeMotionPath_.filename()));
    } else {
        if (outError) *outError = saveErr;
        AppendConsoleLog(ConsoleSeverity::Error, "Motion", saveErr.empty() ? "Failed to save .amob" : saveErr);
    }
    return ok;
}

bool StudioWorkbenchSession::SaveActiveSequencer(std::string* outError) {
    std::filesystem::path targetPath = activeSequencerPath_.empty()
        ? sequencerEditor_.ActiveFilePath()
        : activeSequencerPath_;
    if (targetPath.empty() && !assetDb_.ProjectRoot().empty()) {
        std::string clipName = sequencerEditor_.Clip().Name();
        if (clipName.empty()) clipName = "MainTimeline";
        for (char& ch : clipName) {
            if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '_') ch = '_';
        }
        targetPath = assetDb_.ProjectRoot() / "animations" / (clipName + ".aseq");
    }
    if (targetPath.empty()) {
        if (outError) *outError = "No target .aseq path available to save";
        AppendConsoleLog(ConsoleSeverity::Warn, "Sequencer", "No target .aseq path available to save");
        return false;
    }
    const bool wasWatching = assetDb_.IsWatcherRunning();
    if (wasWatching) assetDb_.StopBackgroundWatcher();
    std::string saveErr;
    const bool saved = sequencerEditor_.SaveToFile(targetPath, &saveErr);
    if (saved) {
        activeSequencerPath_ = targetPath;
        const std::string sKey = ToUtf8GenericStr(targetPath);
        const std::string sTxt = sequencerEditor_.SerializeToText();
        seqBuffersByPath_[sKey] = sTxt;
        seqSavedBuffersByPath_[sKey] = sTxt;
        if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto rel = std::filesystem::relative(targetPath, assetDb_.ProjectRoot(), ec);
            if (!ec) sessionModifiedRelPaths_.insert(ToUtf8GenericStr(rel));
        }
        (void)assetDb_.ScanWorkspace();
    }
    if (wasWatching) assetDb_.StartBackgroundWatcher();
    if (saved) {
        RefreshGitStatus();
        SyncAssetBrowserToUi();
        SyncSequencerToUi();
        SyncDocumentTabsToUi();
        SyncStatusBarToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Sequencer", "Saved .aseq clip: " + ToUtf8GenericStr(targetPath.filename()));
    } else {
        if (outError) *outError = saveErr;
        AppendConsoleLog(ConsoleSeverity::Error, "Sequencer", saveErr.empty() ? "Failed to save .aseq clip" : saveErr);
    }
    return saved;
}

bool StudioWorkbenchSession::SaveActiveGraph(std::string* outError) {
    std::filesystem::path targetPath = activeGraphPath_.empty()
        ? graphEditor_.ActiveFilePath()
        : activeGraphPath_;
    if (targetPath.empty() && !assetDb_.ProjectRoot().empty()) {
        targetPath = assetDb_.ProjectRoot() / "graphs" / "VisualGraph.agraph";
    }
    if (targetPath.empty()) {
        if (outError) *outError = "No target .agraph path available to save";
        return false;
    }
    const bool wasWatching = assetDb_.IsWatcherRunning();
    if (wasWatching) assetDb_.StopBackgroundWatcher();
    std::string saveErr;
    const bool saved = graphEditor_.SaveToFile(targetPath, &saveErr);
    if (saved) {
        activeGraphPath_ = targetPath;
        const std::string gKey = ToUtf8GenericStr(targetPath);
        const std::string gTxt = graphEditor_.SerializeToText();
        graphBuffersByPath_[gKey] = gTxt;
        graphSavedBuffersByPath_[gKey] = gTxt;
        if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto rel = std::filesystem::relative(targetPath, assetDb_.ProjectRoot(), ec);
            if (!ec) sessionModifiedRelPaths_.insert(ToUtf8GenericStr(rel));
        }
        (void)assetDb_.ScanWorkspace();
    }
    if (wasWatching) assetDb_.StartBackgroundWatcher();
    if (saved) {
        RefreshGitStatus();
        SyncAssetBrowserToUi();
        SyncDocumentTabsToUi();
        SyncStatusBarToUi();
    } else if (outError) {
        *outError = saveErr;
    }
    return saved;
}

std::filesystem::path StudioWorkbenchSession::ProjectSettingsFilePath() const {
    if (!projectSettingsPath_.empty()) return projectSettingsPath_;
    if (!assetDb_.ProjectRoot().empty()) return assetDb_.ProjectRoot() / "project.aeroproj";
    return {};
}

std::filesystem::path StudioWorkbenchSession::OfpaSceneDirPath() const {
    if (activeScenePath_.empty()) return {};
    return activeScenePath_.parent_path() / U8Path(ToUtf8GenericStr(activeScenePath_.stem()) + "_ofpa");
}

bool StudioWorkbenchSession::SaveProjectSettings(std::string* outError) {
    const std::filesystem::path target = ProjectSettingsFilePath();
    if (target.empty()) {
        if (outError) *outError = "No open project directory for project.aeroproj";
        return false;
    }
    projectSettingsPath_ = target;
    const bool wasWatching = assetDb_.IsWatcherRunning();
    if (wasWatching) assetDb_.StopBackgroundWatcher();
    const bool ok = projectSettings_.SaveToFile(target, outError);
    if (wasWatching) assetDb_.StartBackgroundWatcher();
    if (ok) {
        AppendConsoleLog(ConsoleSeverity::Info, "ProjectSettings",
            "Saved " + ToUtf8GenericStr(target.filename()) +
            (projectSettings_.useTextOfpaShards ? " (Text-OFPA Shards ON)" : " (Monolithic .ascene)"));
        SyncProjectSettingsToUi();
        SyncStatusBarToUi();
    }
    return ok;
}

bool StudioWorkbenchSession::CreateProjectFromTemplateAndOpen(
    const std::filesystem::path& destDir,
    std::string_view name,
    TemplateKind kind,
    std::string* outError) {
    std::filesystem::path createdProjPath;
    if (!projectHub_.CreateProjectFromTemplate(destDir, name, kind, &createdProjPath, outError)) {
        return false;
    }
    return OpenProject(destDir, outError);
}

void StudioWorkbenchSession::RefreshGitStatus() {
    if (assetDb_.ProjectRoot().empty()) {
        lastGitStatus_ = {};
        return;
    }
    lastGitStatus_ = gitScanner_.ScanDirectory(assetDb_.ProjectRoot(), &fsTimestampBaseline_);
    for (const auto& rel : sessionModifiedRelPaths_) {
        if (lastGitStatus_.StatusFor(rel) == VcsFileStatus::Clean) {
            lastGitStatus_.statusByRelativePath[rel] = VcsFileStatus::Modified;
        }
    }
}

bool StudioWorkbenchSession::SaveActiveScene(std::string* outError) {
    if (activeScenePath_.empty()) {
        if (!activeXamlPath_.empty()) {
            return SaveActiveXaml(xamlController_.SourceText(), outError);
        }
        if (outError) *outError = "No active scene/document path";
        return false;
    }
    const bool wasWatching = assetDb_.IsWatcherRunning();
    if (wasWatching) assetDb_.StopBackgroundWatcher();
    bool ok = schemaDoc_.SaveToFile(activeScenePath_, outError);
    if (ok && projectSettings_.useTextOfpaShards && !assetDb_.IsInPrefabIsolation()) {
        const std::filesystem::path ofpaDir = OfpaSceneDirPath();
        ok = schemaDoc_.SaveShardedDirectory(ofpaDir, outError);
    }
    if (ok) {
        if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto rel = std::filesystem::relative(activeScenePath_, assetDb_.ProjectRoot(), ec);
            if (!ec) sessionModifiedRelPaths_.insert(ToUtf8GenericStr(rel));
        }
        (void)assetDb_.ScanWorkspace();
    }
    if (wasWatching) assetDb_.StartBackgroundWatcher();

    if (ok) {
        transactionBus_.BreakCoalesceChain();
        autoSave_.MarkSaved(transactionBus_.Revision(), transactionBus_.CurrentTopCommandId());
        CaptureSavedSceneContent();
        autoSave_.DiscardRecovery();
        RefreshGitStatus();
        SyncAssetBrowserToUi();
        if (projectSettings_.useTextOfpaShards || !schemaDoc_.GetShardLockOwner(selectedEntityId_).empty()) {
            SyncOutlinerToUi();
        }
        AppendConsoleLog(ConsoleSeverity::Info, "Scene",
            std::string(projectSettings_.useTextOfpaShards ? "[Saved OFPA] " : "[Saved] ") +
            ToUtf8GenericStr(activeScenePath_.filename()));
        SyncAutoSaveToUi();
        SyncUndoHistoryToUi();
        SyncDocumentTabsToUi();
        SyncStatusBarToUi();
        (void)pluginRegistry_.DispatchLifecycleEvent(PluginLifecycleEvent::OnSceneSaved);
    }
    return ok;
}

bool StudioWorkbenchSession::EnterPrefabIsolationByPath(std::string_view relPath) {
    if (relPath.empty()) return false;
    const AssetRecord* rec = assetDb_.FindByRelativePath(relPath);
    if (!rec || rec->kind != AssetKind::Scene) return false;

    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (assetDb_.IsInPrefabIsolation()) {
        if (assetDb_.IsolatedPrefabGuid() == rec->guid) {
            inspectorShowingAsset_ = false;
            inspectorShowingGraphNode_ = false;
            activeEditorMode_ = EditorContextMode::Scene;
            OpenOrFocusDocumentTab(rec->absolutePath, DocumentAssetKind::Scene, true);
            if (rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
                (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
            }
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncAssetBrowserToUi();
            SyncSceneViewportOverlaysToUi();
            RenderSceneViewportAndPublishTexture();
            SyncStatusBarToUi();
            return true;
        }
        (void)ExitPrefabIsolation(true);
    }

    const std::filesystem::path savedMainScenePath = activeScenePath_;
    const bool wasSceneDirty = !savedMainScenePath.empty() && IsActiveSceneDirty();
    std::string isoText;
    if (!assetDb_.EnterDocumentIsolation(schemaDoc_.SerializeToText(), rec->guid, isoText, nullptr) ||
        !schemaDoc_.ParseFromText(isoText, nullptr)) {
        return false;
    }

    preIsolationScenePath_ = savedMainScenePath;
    preIsolationSavedSceneContent_ = std::move(savedSceneContent_);
    preIsolationSceneWasDirty_ = wasSceneDirty;
    activeScenePath_ = rec->absolutePath;
    schemaDoc_.SetDocumentGuid(rec->guid);
    schemaDoc_.SetDocumentName(ToUtf8GenericStr(rec->absolutePath.stem()));

    inspectorLocked_ = false;
    lockedInspectorEntityIds_.clear();
    inspectorShowingAsset_ = false;
    inspectorShowingGraphNode_ = false;
    activeEditorMode_ = EditorContextMode::Scene;

    std::vector<bridge::SchemaTreeNode> tree;
    schemaDoc_.EnumerateTreeNodes(tree);
    selectedEntityId_ = tree.empty() ? 0u : tree.front().nodeId;
    selectedEntityIds_.clear();
    if (selectedEntityId_ != 0u) selectedEntityIds_.push_back(selectedEntityId_);

    transactionBus_.Clear();
    autoSave_.SetActiveDocumentPath(rec->relativePath);
    autoSave_.MarkSaved(transactionBus_.Revision(), transactionBus_.CurrentTopCommandId());
    CaptureSavedSceneContent();

    OpenOrFocusDocumentTab(rec->absolutePath, DocumentAssetKind::Scene, true);
    if (rootObj.valid()) {
        (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
        (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
    }
    if (HasExternalRuntimeConnected()) {
        (void)externalRuntimeBridge_->SyncLoadScene(isoText, true);
    }
    FocusCameraOnSelected();
    SyncOutlinerToUi();
    SyncInspectorToUi();
    SyncAssetBrowserToUi();
    SyncSceneViewportOverlaysToUi();
    RenderSceneViewportAndPublishTexture();
    SyncUndoHistoryToUi();
    SyncAutoSaveToUi();
    SyncStatusBarToUi();
    return true;
}

bool StudioWorkbenchSession::ExitPrefabIsolation(bool saveChanges) {
    if (!assetDb_.IsInPrefabIsolation()) return false;
    const bool wasWatching = assetDb_.IsWatcherRunning();
    if (wasWatching) assetDb_.StopBackgroundWatcher();
    std::string restoredText;
    const bool exited = assetDb_.ExitDocumentIsolation(schemaDoc_.SerializeToText(), saveChanges, restoredText, nullptr);
    if (wasWatching) assetDb_.StartBackgroundWatcher();
    if (!exited || !schemaDoc_.ParseFromText(restoredText, nullptr)) {
        return false;
    }

    activeScenePath_ = preIsolationScenePath_;
    preIsolationScenePath_.clear();
    savedSceneContent_ = std::move(preIsolationSavedSceneContent_);
    preIsolationSceneWasDirty_ = false;
    cachedSceneDirtyRevision_ = ~std::uint64_t{0};
    inspectorLocked_ = false;
    lockedInspectorEntityIds_.clear();
    inspectorShowingAsset_ = false;
    inspectorShowingGraphNode_ = false;
    activeEditorMode_ = EditorContextMode::Scene;

    std::vector<bridge::SchemaTreeNode> tree;
    schemaDoc_.EnumerateTreeNodes(tree);
    selectedEntityId_ = tree.empty() ? 0u : tree.front().nodeId;
    selectedEntityIds_.clear();
    if (selectedEntityId_ != 0u) selectedEntityIds_.push_back(selectedEntityId_);

    transactionBus_.Clear();
    if (!activeScenePath_.empty()) {
        autoSave_.SetActiveDocumentPath(RelativeProjectPath(activeScenePath_));
        autoSave_.MarkSaved(transactionBus_.Revision(), transactionBus_.CurrentTopCommandId());
        if (IsActiveSceneDirty()) autoSave_.MarkDirty();
        OpenOrFocusDocumentTab(activeScenePath_, DocumentAssetKind::Scene, true);
    }
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (rootObj.valid()) {
        (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
        (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
    }
    if (HasExternalRuntimeConnected()) {
        (void)externalRuntimeBridge_->SyncLoadScene(restoredText, true);
    }
    SyncOutlinerToUi();
    SyncInspectorToUi();
    SyncAssetBrowserToUi();
    SyncSceneViewportOverlaysToUi();
    RenderSceneViewportAndPublishTexture();
    SyncUndoHistoryToUi();
    SyncAutoSaveToUi();
    SyncStatusBarToUi();
    return true;
}

std::string StudioWorkbenchSession::ResolveScriptTypeForAssetPath(std::string_view relPath) const {
    const AssetRecord* rec = assetDb_.FindByRelativePath(relPath);
    if (!rec || rec->kind != AssetKind::RealScript) return {};
    const std::string code = ReadFileUtf8(rec->absolutePath);
    std::string modName;
    std::string clsName;
    std::size_t pos = 0;
    while (pos < code.size()) {
        const std::size_t nl = code.find('\n', pos);
        std::string line = code.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        pos = (nl == std::string::npos) ? code.size() : nl + 1u;
        const std::size_t modPos = line.find("module ");
        if (modName.empty() && modPos != std::string::npos) {
            std::string rest = line.substr(modPos + 7u);
            const std::size_t semi = rest.find(';');
            if (semi != std::string::npos) rest = rest.substr(0, semi);
            for (char c : rest) {
                if (std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '_') modName.push_back(c);
            }
        }
        const std::size_t clsPos = line.find("class ");
        if (clsName.empty() && clsPos != std::string::npos) {
            std::string rest = line.substr(clsPos + 6u);
            std::size_t i = 0;
            while (i < rest.size() && std::isspace(static_cast<unsigned char>(rest[i]))) ++i;
            while (i < rest.size() && (std::isalnum(static_cast<unsigned char>(rest[i])) || rest[i] == '_')) {
                clsName.push_back(rest[i]);
                ++i;
            }
        }
        if (!clsName.empty()) break;
    }
    if (clsName.empty()) {
        clsName = ToUtf8GenericStr(rec->absolutePath.stem());
    }
    const std::string candidateColon = modName.empty() ? clsName : (modName + "::" + clsName);
    const std::string candidateDot = modName.empty() ? clsName : (modName + "." + clsName);
    const auto& avail = uiPreviewRunner_->AvailableScriptTypes();
    for (const auto& t : avail) {
        if (t == candidateColon || t == candidateDot || t == clsName) return t;
    }
    for (const auto& t : avail) {
        if ((t.size() > clsName.size() + 2u &&
             t.compare(t.size() - clsName.size() - 2u, clsName.size() + 2u, "::" + clsName) == 0) ||
            (t.size() > clsName.size() + 1u &&
             t.compare(t.size() - clsName.size() - 1u, clsName.size() + 1u, "." + clsName) == 0)) {
            return t;
        }
    }
    return {};
}

std::size_t StudioWorkbenchSession::ResidentAssetThumbnailCount() const noexcept {
    return static_cast<std::size_t>(std::count_if(residentAssetThumbnails_.begin(),
        residentAssetThumbnails_.end(), [](const auto& entry) { return entry.second.ready; }));
}

void StudioWorkbenchSession::SyncVisibleAssetThumbnails() {
    constexpr std::size_t kMaxResident = 48u;
    constexpr std::size_t kNewPerFrame = 4u;
    const auto root = appHost_.RootScriptObject();
    aero::UnifiedValue result{};
    std::string demand;
    if (!root.valid()) return;
    if (appHost_.InvokeScriptMethod(root, "HostAssetThumbnailDemand",
        {aero::UnifiedValue{static_cast<std::int64_t>(kMaxResident)}}, &result)) {
        if (const auto* value = std::get_if<aero::StringValue>(&result)) {
            demand.assign(value->str());
        } else if (const auto* ref = std::get_if<aero::ObjectRef>(&result); ref && ref->valid() &&
                   ref->kind == realscript::runtime::ObjectKind::String) {
            if (const auto text = appHost_.Domains().uiHeap().stringView(*ref)) demand.assign(*text);
        }
    }
    const bool rebind = demand != lastVisibleAssetThumbDemand_;
    if (!rebind && !pendingVisibleAssetThumbnails_ && (!demand.empty() || residentAssetThumbnails_.empty())) return;
    lastVisibleAssetThumbDemand_ = demand;
    pendingVisibleAssetThumbnails_ = false;

    // The first field is the shell's card generation; preserve the order of the visible GUIDs.
    std::vector<std::string> ordered;
    std::unordered_set<std::string> wanted;
    std::string_view rest{demand};
    const auto delimiter = rest.find('|');
    if (delimiter != std::string_view::npos) rest.remove_prefix(delimiter + 1u);
    else rest = {};
    while (!rest.empty() && ordered.size() < kMaxResident) {
        const auto next = rest.find('|');
        const auto guid = rest.substr(0, next);
        if (const auto parsed = realscript::text::AssetGuid::parse(guid);
            parsed && assetDb_.FindByGuid(*parsed) && wanted.emplace(guid).second) {
            ordered.emplace_back(guid);
        }
        if (next == std::string_view::npos) break;
        rest.remove_prefix(next + 1u);
    }

    const auto setCard = [&](std::string_view guid, std::string_view uri) {
        (void)appHost_.InvokeScriptMethod(root, "HostSetVisibleAssetThumbnail",
            {aero::UnifiedValue{aero::StringValue{guid}}, aero::UnifiedValue{aero::StringValue{uri}}});
    };
    for (auto it = residentAssetThumbnails_.begin(); it != residentAssetThumbnails_.end();) {
        if (wanted.find(it->first) != wanted.end()) { ++it; continue; }
        if (it->second.ready) {
            setCard(it->first, "");
            appHost_.UnregisterExternalViewportTexture("thumb://" + it->first);
        }
        it = residentAssetThumbnails_.erase(it);
    }

    std::size_t generated = 0u;
    for (const auto& key : ordered) {
        const auto guid = realscript::text::AssetGuid::parse(key);
        const auto* rec = guid ? assetDb_.FindByGuid(*guid) : nullptr;
        if (!rec) continue;
        const auto existing = residentAssetThumbnails_.find(key);
        if (existing != residentAssetThumbnails_.end() &&
            existing->second.assetWriteTicks == rec->lastWriteTicks && existing->second.kind == rec->kind) {
            if (rebind && existing->second.ready) setCard(key, "thumb://" + key);
            continue;
        }
        if (generated == kNewPerFrame) {
            pendingVisibleAssetThumbnails_ = true;
            continue;
        }
        ++generated;
        const std::string uri = "thumb://" + key;
        std::uint32_t w = 0u, h = 0u;
        std::vector<std::uint8_t> rgba;
        const bool ok = assetDb_.GenerateAssetThumbnailRgba(*guid, w, h, rgba) &&
            PublishCpuRgbaTexture(appHost_, uri, w, h, std::move(rgba));
        if (ok) {
            setCard(key, uri);
        } else if (existing != residentAssetThumbnails_.end() && existing->second.ready) {
            setCard(key, "");
            appHost_.UnregisterExternalViewportTexture(uri);
        }
        residentAssetThumbnails_[key] = {rec->lastWriteTicks, rec->kind, ok};
    }
}

void StudioWorkbenchSession::UnregisterCachedAssetThumbnails() {
    for (const auto& [key, entry] : residentAssetThumbnails_) {
        if (entry.ready) appHost_.UnregisterExternalViewportTexture("thumb://" + key);
    }
    residentAssetThumbnails_.clear();
    lastVisibleAssetThumbDemand_.clear();
    pendingVisibleAssetThumbnails_ = false;
    lastPublishedAssetCatalogKey_.clear();
    for (const auto& uri : registeredTilesetUris_) {
        appHost_.UnregisterExternalViewportTexture(uri);
    }
    registeredTilesetUris_.clear();
    tilemapPaletteAtlas_.reset();
    anim2dAtlasCache_.reset();
}

void StudioWorkbenchSession::SyncAssetBrowserToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    // Asset edits may invalidate a current glyph; thumbnails do not participate in the catalog key.
    lastVisibleAssetThumbDemand_.clear();

    // Compare the complete presentation payload (including VCS and subassets), not just paths.
    // Keep the exact, length-prefixed key in native code; avoid moving the entire key through the script VM.
    struct AssetBrowserRow {
        const AssetRecord* record = nullptr;
        std::string kindTag;
        std::string vcsBadge;
        std::string guid;
        std::string subLabels;
        std::string subKinds;
        bool isPrefab = false;
    };

    const auto folders = assetDb_.AllFolders();
    const auto all = assetDb_.AllAssets();
    std::vector<AssetBrowserRow> rows;
    rows.reserve(all.size());
    std::string catalogKey;
    catalogKey.reserve(all.size() * 160u);
    const auto appendKeyField = [&catalogKey](std::string_view value) {
        catalogKey += std::to_string(value.size());
        catalogKey.push_back(':');
        catalogKey.append(value);
    };
    appendKeyField(std::to_string(folders.size()));
    for (const auto& folder : folders) appendKeyField(folder);
    appendKeyField(std::to_string(all.size()));

    for (const auto& rec : all) {
        std::string kindTag = "Asset";
        switch (rec.kind) {
            case AssetKind::Scene: kindTag = (rec.relativePath.find("prefab") != std::string::npos) ? "Prefab" : "Scene"; break;
            case AssetKind::RealScript: kindTag = "Script"; break;
            case AssetKind::Xaml: kindTag = "XAML"; break;
            case AssetKind::StateGraph: kindTag = "Graph"; break;
            case AssetKind::Texture: kindTag = "Tex"; break;
            case AssetKind::MeshGltf: kindTag = "glTF"; break;
            case AssetKind::Audio: kindTag = "Audio"; break;
            case AssetKind::Data: kindTag = "Data"; break;
            case AssetKind::Material: kindTag = "Material"; break;
            case AssetKind::Sequencer: kindTag = "Seq"; break;
            case AssetKind::Motion: kindTag = "Motion"; break;
            case AssetKind::TileSet: kindTag = "TileSet"; break;
            case AssetKind::Custom: kindTag = "Custom"; break;
            default: break;
        }
        const bool isPrefab = (rec.kind == AssetKind::Scene) &&
                              (rec.relativePath.find("prefab") != std::string::npos);
        std::string vcsBadge = VcsBadgeForStatus(lastGitStatus_.StatusFor(rec.relativePath));
        std::string guidStr = rec.guid.toString();
        std::string subLabelsPipe;
        std::string subKindsPipe;
        auto appendSubItem = [&](std::string_view lbl, std::string_view knd) {
            if (lbl.empty()) return;
            if (!subLabelsPipe.empty()) {
                subLabelsPipe.push_back('|');
                subKindsPipe.push_back('|');
            }
            for (char ch : lbl) {
                subLabelsPipe.push_back(ch == '|' ? '_' : ch);
            }
            subKindsPipe.append(knd);
        };

        if (rec.kind == AssetKind::Texture) {
            std::filesystem::path importPath = rec.absolutePath;
            importPath += ".import";
            std::error_code impEc;
            if (std::filesystem::exists(importPath, impEc)) {
                TextureImportSettings imp{};
                if (SpriteSheetSlicer::LoadTextureImportSidecar(importPath, imp, nullptr)) {
                    for (const auto& sl : imp.slices) {
                        appendSubItem(sl.name, "SpriteSlice");
                    }
                }
            }
        } else if (rec.kind == AssetKind::MeshGltf) {
            std::vector<std::string> meshNames;
            std::vector<std::string> animNames;
            if (ExtractGltfSubAssetNames(rec.absolutePath, meshNames, animNames)) {
                for (const auto& mn : meshNames) {
                    appendSubItem(mn, "SubMesh");
                }
                for (const auto& an : animNames) {
                    appendSubItem(an, "AnimationClip");
                }
            }
        }

        appendKeyField(rec.relativePath);
        appendKeyField(kindTag);
        appendKeyField(isPrefab ? "1" : "0");
        appendKeyField(vcsBadge);
        appendKeyField(guidStr);
        appendKeyField(subLabelsPipe);
        appendKeyField(subKindsPipe);
        rows.push_back({&rec, std::move(kindTag), std::move(vcsBadge), std::move(guidStr),
            std::move(subLabelsPipe), std::move(subKindsPipe), isPrefab});
    }

    bool shellHasCatalog = false;
    if (catalogKey == lastPublishedAssetCatalogKey_) {
        aero::UnifiedValue result{};
        if (appHost_.InvokeScriptMethod(rootObj, "HostHasNativeAssetCatalog", {}, &result)) {
            (void)result.tryGetBool(shellHasCatalog);
        }
    }
    bool publishSucceeded = true;
    if (!shellHasCatalog) {
        publishSucceeded &= appHost_.InvokeScriptMethod(rootObj, "HostClearAssetFolders");
        for (const auto& folder : folders) {
            publishSucceeded &= appHost_.InvokeScriptMethod(
                rootObj, "HostAddAssetFolder",
                {aero::UnifiedValue{aero::StringValue{std::string_view{folder}}}});
        }
        publishSucceeded &= appHost_.InvokeScriptMethod(rootObj, "HostClearAssets");
        for (const auto& row : rows) {
            publishSucceeded &= appHost_.InvokeScriptMethod(
                rootObj, "HostAddAssetEx",
                {aero::UnifiedValue{aero::StringValue{std::string_view{row.record->relativePath}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{row.kindTag}}},
                 aero::UnifiedValue{row.isPrefab},
                 aero::UnifiedValue{aero::StringValue{std::string_view{row.vcsBadge}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{row.guid}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{}}}});
            if (!row.subLabels.empty()) {
                publishSucceeded &= appHost_.InvokeScriptMethod(
                    rootObj, "HostSetAssetSubItems",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{row.record->relativePath}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{row.subLabels}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{row.subKinds}}}});
            }
        }
    }
    if (!selectedProjectAssetPath_.empty()) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSelectAssetPath",
            {aero::UnifiedValue{aero::StringValue{std::string_view{selectedProjectAssetPath_}}}});
    }
    if (!shellHasCatalog) {
        publishSucceeded &= appHost_.InvokeScriptMethod(rootObj, "HostCommitAssets");
        if (publishSucceeded && appHost_.InvokeScriptMethod(rootObj, "HostMarkNativeAssetCatalog")) {
            lastPublishedAssetCatalogKey_ = std::move(catalogKey);
        } else {
            lastPublishedAssetCatalogKey_.clear();
        }
    }

    std::string isoPath;
    if (assetDb_.IsInPrefabIsolation()) {
        if (const auto* isoRec = assetDb_.FindByGuid(assetDb_.IsolatedPrefabGuid())) {
            isoPath = isoRec->relativePath;
        }
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetPrefabIsolationBanner",
        {aero::UnifiedValue{assetDb_.IsInPrefabIsolation()},
         aero::UnifiedValue{aero::StringValue{std::string_view{isoPath}}}});
}

void StudioWorkbenchSession::SyncProjectHubToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    // Listing the hub is read-only. Skip unavailable entries without modifying the MRU file.
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearRecentProjects");
    const auto& recent = projectHub_.RecentProjects();
    for (const auto& r : recent) {
        const auto manifest = ProjectHubService::FindProjectManifest(r.projectDir);
        if (manifest.empty()) continue;
        const std::string dirStr = ToUtf8GenericStr(r.projectDir);
        const auto hint = RecentProjectDisplayHint(r, recent, manifest);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddRecentProject",
            {aero::UnifiedValue{aero::StringValue{std::string_view{r.name}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{dirStr}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{hint}}}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitRecentProjects");

}

void StudioWorkbenchSession::SyncProjectSettingsToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetProjectSettings",
        {aero::UnifiedValue{aero::StringValue{std::string_view{projectSettings_.projectName}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{projectSettings_.startupScenePath}}},
         aero::UnifiedValue{projectSettings_.useTextOfpaShards},
         aero::UnifiedValue{aero::StringValue{std::string_view{projectSettings_.defaultRenderMode}}}});
    (void)InvokeShellMethod(
        appHost_, "HostSetProjectSettingsExtended",
        {aero::UnifiedValue{aero::StringValue{std::string_view{projectSettings_.defaultRenderMode}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{projectSettings_.physicsBackend2D}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{projectSettings_.startupXamlPath}}}});
    (void)InvokeShellMethod(
        appHost_, "HostSetProjectSettings3D",
        {aero::UnifiedValue{aero::StringValue{std::string_view{projectSettings_.physicsBackend3D}}}});

    const std::string capsSummary = projectSettings_.CapabilitiesSummary();
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetProjectCapabilities",
        {aero::UnifiedValue{aero::StringValue{std::string_view{capsSummary}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{projectSettings_.defaultRenderMode}}},
         aero::UnifiedValue{projectSettings_.HasCapability("scene3d")},
         aero::UnifiedValue{projectSettings_.HasCapability("scene2d")},
         aero::UnifiedValue{projectSettings_.HasCapability("ui")},
         aero::UnifiedValue{projectSettings_.HasCapability("motion")},
         aero::UnifiedValue{projectSettings_.HasCapability("script")}});

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearProjectInputBindings");
    for (const auto& act : projectSettings_.inputActions) {
        std::string keysCsv;
        for (std::size_t i = 0; i < act.keys.size(); ++i) {
            if (i > 0) keysCsv += ", ";
            keysCsv += act.keys[i];
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddProjectInputBinding",
            {aero::UnifiedValue{aero::StringValue{std::string_view{act.actionName}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{keysCsv}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{act.axisName}}}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitProjectInputBindings");

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearPhysicsLayers");
    for (std::size_t i = 0; i < 8u && i < PhysicsLayerConfig::kMaxLayers; ++i) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddPhysicsLayer",
            {aero::UnifiedValue{static_cast<std::int64_t>(i)},
             aero::UnifiedValue{aero::StringValue{std::string_view{projectSettings_.physicsLayers.layerNames[i]}}}});
    }
    for (std::size_t a = 0; a < 8u; ++a) {
        for (std::size_t b = a; b < 8u; ++b) {
            (void)InvokeShellMethod(
                appHost_, "HostSetPhysicsLayerPair",
                {aero::UnifiedValue{static_cast<std::int64_t>(a)},
                 aero::UnifiedValue{static_cast<std::int64_t>(b)},
                 aero::UnifiedValue{projectSettings_.physicsLayers.LayersCollide(a, b)}});
        }
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitPhysicsLayers");
}

void StudioWorkbenchSession::ClearInspectedAsset() {
#ifdef _WIN32
    if (audioPreviewPlaying_ && !config_.headless) {
        (void)PlaySoundW(nullptr, nullptr, 0);
    }
#endif
    audioPreviewPlaying_ = false;
    inspectedAssetKind_ = InspectedAssetKind::None;
    inspectedAssetPath_.clear();
    inspectorShowingAsset_ = false;
    inspectorShowingGraphNode_ = false;
    activeTextureImport_ = TextureImportSettings{};
    activeTextureW_ = 0u;
    activeTextureH_ = 0u;
    activeTextureFormat_ = "RGBA8";
    activeTextureLoaded_ = false;
    std::vector<std::uint8_t>().swap(activeTextureRgba_);
    activeAudioPeaks_.clear();
    activeAudioSampleRate_ = 0u;
    activeAudioChannels_ = 0u;
    activeAudioFrameCount_ = 0u;
    activeAudioDurationSec_ = 0.0;
    activeAudioLoaded_ = false;
    activeGltfStats_ = GltfInspectStats{};
    activeGltfDoc_ = bridge::GltfPreviewDocument{};
    activeGltfLoaded_ = false;
    activeGltfClipName_.clear();
    activeGltfClipPlaying_ = false;
    activeGltfClipTimeSec_ = 0.0f;
    activeGltfOrbitYawDeg_ = 32.0f;
    activeGltfOrbitPitchDeg_ = 22.0f;
    activeGltfImportScale_ = 1.0f;
    std::vector<std::uint8_t>().swap(activeAssetPreviewRgba_);
    activeAssetPreviewW_ = 0u;
    activeAssetPreviewH_ = 0u;
}

std::string StudioWorkbenchSession::ResolveCurrentInspectorBackLabel() const {
    if (inspectorShowingAsset_) {
        return prevInspectorBackLabel_.empty() ? std::string("Entity") : prevInspectorBackLabel_;
    }
    if (!inspectorLocked_ && inspectorShowingGraphNode_ && !selectedGraphNodeId_.empty()) {
        return "Node: " + selectedGraphNodeId_;
    }
    if (!inspectorLocked_ && activeEditorMode_ == EditorContextMode::Xaml) {
        const auto& xDom = xamlController_.Dom();
        std::int32_t elId = xamlController_.KeyObjectElementId() >= 0
            ? xamlController_.KeyObjectElementId()
            : xamlController_.SelectedElementId();
        if (elId < 0) elId = xDom.RootElementId();
        if (const auto* el = xDom.GetElement(elId)) {
            for (const auto& attr : el->attributes) {
                if ((attr.rawName == "x:Name" || attr.localName == "Name") && !attr.value.empty()) {
                    return "#" + attr.value;
                }
            }
            const std::string& t = el->localName.empty() ? el->rawName : el->localName;
            if (!t.empty()) return "<" + t + ">";
        }
        return "XAML";
    }
    if (!inspectorLocked_ && activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
        const auto nodes = motionEditor_.GetNodes();
        const std::uint32_t selIdx = motionEditor_.SelectedNodeIndex();
        if (selIdx < nodes.size() && !nodes[selIdx].name.empty()) {
            return "Bone: " + nodes[selIdx].name;
        }
        return "Motion";
    }
    if (!inspectorLocked_ && activeEditorMode_ == EditorContextMode::Graph) {
        return "Graph";
    }
    if (!inspectorLocked_ && activeEditorMode_ == EditorContextMode::Sequencer) {
        return "Sequencer";
    }
    if (!inspectorLocked_ && activeEditorMode_ == EditorContextMode::Script) {
        return "Script";
    }
    const auto ids = EffectiveInspectorEntityIds();
    if (!ids.empty()) {
        if (const auto* tn = schemaDoc_.FindTreeNode(ids.front()); tn && !tn->name.empty()) {
            return "Entity: " + tn->name;
        }
    }
    return "Entity";
}

void StudioWorkbenchSession::ShowEntityInspectorMode() {
    const bool wasShowingAsset = inspectorShowingAsset_;
    inspectorShowingAsset_ = false;
    inspectedAssetKind_ = InspectedAssetKind::None;
    inspectedAssetPath_.clear();
    if (wasShowingAsset &&
        prevNonAssetEditorMode_ != EditorContextMode::AssetPreview &&
        prevNonAssetEditorMode_ != EditorContextMode::Scene) {
        activeEditorMode_ = prevNonAssetEditorMode_;
        inspectorShowingGraphNode_ = prevInspectorGraphNode_;
        if (activeEditorMode_ == EditorContextMode::Xaml) {
            SyncXamlContextInspectorToUi(false);
            lastSyncedIdentityHeaderKey_.clear();
            SyncInspectorIdentityHeaderToUi();
            return;
        }
        SyncInspectorToUi();
        return;
    }
    inspectorShowingGraphNode_ = false;
    activeEditorMode_ = EditorContextMode::Scene;
    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
        (void)appHost_.InvokeScriptMethod(rootObj, "HostShowEntityInspector");
    }
    SyncInspectorToUi();
}

bool StudioWorkbenchSession::InspectAsset(std::string_view relPath) {
    if (relPath.empty()) return false;
    const AssetRecord* rec = assetDb_.FindByRelativePath(relPath);
    if (!rec) {
        AppendConsoleLog(ConsoleSeverity::Error, "Assets", "Asset not found: " + std::string(relPath));
        return false;
    }
    const AssetRecord recCopy = *rec;
    rec = nullptr;

    if (!inspectorShowingAsset_) {
        prevNonAssetEditorMode_ = activeEditorMode_;
        prevInspectorGraphNode_ = inspectorShowingGraphNode_;
        prevInspectorBackLabel_ = ResolveCurrentInspectorBackLabel();
    }

    audioPreviewPlaying_ = false;

    if (recCopy.kind == AssetKind::TileSet) {
        TileSetDocument loadedTs{};
        std::string tsErr;
        if (!loadedTs.LoadFromFile(recCopy.absolutePath, &tsErr)) {
            AppendConsoleLog(ConsoleSeverity::Error, "TileSet",
                tsErr.empty() ? ("Failed to parse .atileset: " + recCopy.relativePath) : tsErr);
            return false;
        }
        activeTileSetDoc_ = std::move(loadedTs);
        activeTileSetFilePath_ = recCopy.absolutePath;
        activeTileSetRelPath_ = recCopy.relativePath;
        if (inspectedTileId_ <= 0) inspectedTileId_ = 1;
        if (inspectedTileIds_.empty()) inspectedTileIds_.push_back(inspectedTileId_);
        inspectedAssetKind_ = InspectedAssetKind::TileSet;
        inspectedAssetPath_ = recCopy.relativePath;
        inspectorShowingAsset_ = true;
        inspectorShowingGraphNode_ = false;
        inspectorShowingTile_ = true;
        activeEditorMode_ = EditorContextMode::AssetPreview;
        SyncAssetInspectorToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "TileSet", "Inspected TileSet asset: " + recCopy.relativePath);
        return true;
    }

    bridge::AssetPreviewOutput preview{};
    std::string err;
    if (!previewRegistry_.InspectAsset(recCopy.absolutePath, recCopy.relativePath, preview, &err)) {
        AppendConsoleLog(ConsoleSeverity::Error, "AssetPreview",
            err.empty() ? ("Failed to inspect asset: " + recCopy.relativePath) : err);
        return false;
    }

    if (recCopy.kind == AssetKind::Texture) {
        std::vector<std::uint8_t>().swap(activeAssetPreviewRgba_);
        activeAssetPreviewW_ = 0u;
        activeAssetPreviewH_ = 0u;
        const std::size_t expectedBytes =
            static_cast<std::size_t>(preview.pixelWidth) * static_cast<std::size_t>(preview.pixelHeight) * 4u;
        if (preview.pixelWidth > 0u && preview.pixelHeight > 0u && preview.previewRgba.size() == expectedBytes) {
            activeTextureW_ = preview.pixelWidth;
            activeTextureH_ = preview.pixelHeight;
            activeTextureRgba_ = std::move(preview.previewRgba);
        } else {
            bridge::StudioImageData img{};
            if (!bridge::StudioImageLoader::LoadRgbaFromFile(recCopy.absolutePath, img, &err) || !img.Valid()) {
                return false;
            }
            activeTextureW_ = img.width;
            activeTextureH_ = img.height;
            activeTextureRgba_ = std::move(img.rgba);
        }
        activeTextureFormat_ = "RGBA8";
        activeTextureLoaded_ = true;

        activeTextureImport_ = TextureImportSettings{};
        std::filesystem::path importPath = recCopy.absolutePath;
        importPath += ".import";
        (void)SpriteSheetSlicer::LoadTextureImportSidecar(importPath, activeTextureImport_, nullptr);
        if (activeTextureImport_.guid.empty()) activeTextureImport_.guid = recCopy.guid.toString();
        if (activeTextureImport_.importer.empty()) activeTextureImport_.importer = "texture2d";
        if (activeTextureImport_.texW <= 0) activeTextureImport_.texW = static_cast<int>(activeTextureW_);
        if (activeTextureImport_.texH <= 0) activeTextureImport_.texH = static_cast<int>(activeTextureH_);

        // Infer grid & 9-slice parameters from .import sidecar so UI slicer boxes populate accurately
        activeTexSliceCols_ = 4;
        activeTexSliceRows_ = 4;
        activeTexSlicePad_ = 0;
        activeTexSliceMargin_ = 0;
        activeTexNineL_ = 8;
        activeTexNineR_ = 8;
        activeTexNineT_ = 8;
        activeTexNineB_ = 8;
        activeTexSelectedSliceIdx_ = activeTextureImport_.slices.empty() ? -1 : 0;
        activeTexSliceCellW_ = std::max(8, static_cast<int>(activeTextureW_ / 4u));
        activeTexSliceCellH_ = std::max(8, static_cast<int>(activeTextureH_ / 4u));
        activeTexAlphaThresh_ = 10;
        if (activeTextureImport_.gridCols > 0) activeTexSliceCols_ = activeTextureImport_.gridCols;
        if (activeTextureImport_.gridRows > 0) activeTexSliceRows_ = activeTextureImport_.gridRows;
        const std::string rawImp = ReadFileUtf8(importPath);
        if (!rawImp.empty()) {
            auto parseIntsCsv = [](std::string_view sv, int* dst, int maxN) -> int {
                int n = 0;
                std::size_t p = 0u;
                while (p <= sv.size() && n < maxN) {
                    const std::size_t cm = sv.find(',', p);
                    std::string_view tok = (cm == std::string_view::npos) ? sv.substr(p) : sv.substr(p, cm - p);
                    while (!tok.empty() && (tok.front() == ' ' || tok.front() == '"')) tok.remove_prefix(1u);
                    while (!tok.empty() && (tok.back() == ' ' || tok.back() == '\r' || tok.back() == '\n' || tok.back() == '"')) tok.remove_suffix(1u);
                    if (!tok.empty()) dst[n++] = std::atoi(std::string(tok).c_str());
                    if (cm == std::string_view::npos) break;
                    p = cm + 1u;
                }
                return n;
            };
            std::istringstream impIn(rawImp);
            std::string impLine;
            while (std::getline(impIn, impLine)) {
                if (!impLine.empty() && impLine.back() == '\r') impLine.pop_back();
                const auto eq = impLine.find('=');
                if (eq == std::string::npos) continue;
                const std::string k = impLine.substr(0u, eq);
                const std::string_view v = std::string_view(impLine).substr(eq + 1u);
                int vals[4]{};
                if ((k == "nine_slice_borders" || k == "nine_slice" || k == "borders") && parseIntsCsv(v, vals, 4) == 4) {
                    if (k == "nine_slice_borders") {
                        // L,T,R,B convention
                        activeTexNineL_ = std::max(0, vals[0]);
                        activeTexNineT_ = std::max(0, vals[1]);
                        activeTexNineR_ = std::max(0, vals[2]);
                        activeTexNineB_ = std::max(0, vals[3]);
                    } else {
                        activeTexNineL_ = std::max(0, vals[0]);
                        activeTexNineR_ = std::max(0, vals[1]);
                        activeTexNineT_ = std::max(0, vals[2]);
                        activeTexNineB_ = std::max(0, vals[3]);
                    }
                } else if (k == "grid" && parseIntsCsv(v, vals, 4) >= 2) {
                    activeTexSliceCols_ = std::max(1, vals[0]);
                    activeTexSliceRows_ = std::max(1, vals[1]);
                    activeTexSlicePad_ = std::max(0, vals[2]);
                    activeTexSliceMargin_ = std::max(0, vals[3]);
                }
            }
        }
        const auto& sls = activeTextureImport_.slices;
        if (sls.size() == 9u && sls[0].name.find("top_left") != std::string::npos) {
            activeTexNineL_ = std::max(0, sls[0].pxW);
            activeTexNineR_ = std::max(0, sls[2].pxW);
            activeTexNineT_ = std::max(0, sls[0].pxH);
            activeTexNineB_ = std::max(0, sls[6].pxH);
        } else if (!sls.empty() && sls[0].pxW > 0 && sls[0].pxH > 0) {
            std::set<int> xs, ys;
            bool uniform = true;
            for (const auto& s : sls) {
                if (s.pxW != sls[0].pxW || s.pxH != sls[0].pxH) { uniform = false; break; }
                xs.insert(s.pxX);
                ys.insert(s.pxY);
            }
            if (uniform && !xs.empty() && !ys.empty() && xs.size() * ys.size() == sls.size()) {
                activeTexSliceCols_ = static_cast<int>(xs.size());
                activeTexSliceRows_ = static_cast<int>(ys.size());
                activeTexSliceMargin_ = *xs.begin();
                if (xs.size() >= 2u) {
                    auto it2 = std::next(xs.begin());
                    activeTexSlicePad_ = std::max(0, *it2 - (*xs.begin() + sls[0].pxW));
                }
            }
            activeTexSliceCellW_ = std::max(1, sls[0].pxW);
            activeTexSliceCellH_ = std::max(1, sls[0].pxH);
        }

        inspectedAssetKind_ = InspectedAssetKind::Texture;
    } else if (recCopy.kind == AssetKind::Audio) {
        activeAudioSampleRate_ = 44100u;
        activeAudioChannels_ = 2u;
        activeAudioFrameCount_ = 0u;
        activeAudioDurationSec_ = 0.0;
        activeAudioScrubNorm_ = 0.0f;
        for (const auto& [k, v] : preview.metadataRows) {
            if (k == "SampleRate") activeAudioSampleRate_ = static_cast<std::uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
            else if (k == "Channels") activeAudioChannels_ = static_cast<std::uint16_t>(std::strtoul(v.c_str(), nullptr, 10));
            else if (k == "Frames") activeAudioFrameCount_ = static_cast<std::uint64_t>(std::strtoull(v.c_str(), nullptr, 10));
            else if (k == "Duration") activeAudioDurationSec_ = std::strtod(v.c_str(), nullptr);
        }
        activeAudioPeaks_.assign(64u, 0.0f);
        bool parsedWavPcm = false;
        {
            std::ifstream wavIn(recCopy.absolutePath, std::ios::binary | std::ios::ate);
            if (wavIn.is_open()) {
                const auto fsz = wavIn.tellg();
                if (fsz >= 44 && fsz <= 64 * 1024 * 1024) {
                    std::vector<std::uint8_t> buf(static_cast<std::size_t>(fsz));
                    wavIn.seekg(0, std::ios::beg);
                    if (wavIn.read(reinterpret_cast<char*>(buf.data()), fsz)) {
                        auto rd16 = [&](std::size_t o) -> std::uint16_t {
                            return static_cast<std::uint16_t>(buf[o] | (static_cast<std::uint16_t>(buf[o + 1u]) << 8u));
                        };
                        auto rd32 = [&](std::size_t o) -> std::uint32_t {
                            return static_cast<std::uint32_t>(buf[o]) |
                                   (static_cast<std::uint32_t>(buf[o + 1u]) << 8u) |
                                   (static_cast<std::uint32_t>(buf[o + 2u]) << 16u) |
                                   (static_cast<std::uint32_t>(buf[o + 3u]) << 24u);
                        };
                        if (buf.size() >= 12u &&
                            std::memcmp(buf.data(), "RIFF", 4u) == 0 &&
                            std::memcmp(buf.data() + 8u, "WAVE", 4u) == 0) {
                            std::uint16_t fmtTag = 1u;
                            std::uint16_t nCh = 1u;
                            std::uint32_t sRate = 44100u;
                            std::uint16_t bits = 16u;
                            std::size_t dataOff = 0u;
                            std::size_t dataLen = 0u;
                            std::size_t off = 12u;
                            while (off + 8u <= buf.size()) {
                                const std::uint32_t cLen = rd32(off + 4u);
                                if (std::memcmp(buf.data() + off, "fmt ", 4u) == 0 && off + 8u + 16u <= buf.size()) {
                                    fmtTag = rd16(off + 8u);
                                    nCh = std::max<std::uint16_t>(1u, rd16(off + 10u));
                                    sRate = std::max<std::uint32_t>(1u, rd32(off + 12u));
                                    bits = rd16(off + 22u);
                                } else if (std::memcmp(buf.data() + off, "data", 4u) == 0) {
                                    dataOff = off + 8u;
                                    dataLen = std::min<std::size_t>(cLen, buf.size() - dataOff);
                                    break;
                                }
                                off += 8u + cLen + (cLen & 1u);
                            }
                            const std::size_t bytesPerSample = std::max<std::size_t>(1u, bits / 8u);
                            const std::size_t frameStride = bytesPerSample * nCh;
                            if (dataOff > 0u && dataLen >= frameStride && (fmtTag == 1u || fmtTag == 3u)) {
                                const std::size_t totalFrames = dataLen / frameStride;
                                activeAudioChannels_ = nCh;
                                activeAudioSampleRate_ = sRate;
                                activeAudioFrameCount_ = totalFrames;
                                activeAudioDurationSec_ = static_cast<double>(totalFrames) / static_cast<double>(sRate);
                                float globalMax = 0.0f;
                                for (std::size_t bin = 0u; bin < 64u; ++bin) {
                                    const std::size_t f0 = (bin * totalFrames) / 64u;
                                    const std::size_t f1 = std::max(f0 + 1u, ((bin + 1u) * totalFrames) / 64u);
                                    float peak = 0.0f;
                                    for (std::size_t f = f0; f < f1 && f < totalFrames; ++f) {
                                        for (std::uint16_t c = 0u; c < nCh; ++c) {
                                            const std::size_t sPos = dataOff + f * frameStride + c * bytesPerSample;
                                            float amp = 0.0f;
                                            if (fmtTag == 3u && bits == 32u && sPos + 4u <= buf.size()) {
                                                float fv = 0.0f;
                                                std::memcpy(&fv, buf.data() + sPos, 4u);
                                                if (std::isfinite(fv)) amp = std::fabs(fv);
                                            } else if (bits == 16u && sPos + 2u <= buf.size()) {
                                                const auto sv = static_cast<std::int16_t>(rd16(sPos));
                                                amp = std::fabs(static_cast<float>(sv) / 32768.0f);
                                            } else if (bits == 8u && sPos < buf.size()) {
                                                amp = std::fabs((static_cast<int>(buf[sPos]) - 128) / 128.0f);
                                            } else if (bits == 24u && sPos + 3u <= buf.size()) {
                                                std::int32_t v24 = static_cast<std::int32_t>(buf[sPos]) |
                                                                   (static_cast<std::int32_t>(buf[sPos + 1u]) << 8) |
                                                                   (static_cast<std::int32_t>(static_cast<std::int8_t>(buf[sPos + 2u])) << 16);
                                                amp = std::fabs(static_cast<float>(v24) / 8388608.0f);
                                            } else if (bits == 32u && sPos + 4u <= buf.size()) {
                                                const auto v32 = static_cast<std::int32_t>(rd32(sPos));
                                                amp = std::fabs(static_cast<float>(static_cast<double>(v32) / 2147483648.0));
                                            }
                                            if (amp > peak) peak = amp;
                                        }
                                    }
                                    activeAudioPeaks_[bin] = std::clamp(peak, 0.0f, 1.0f);
                                    if (activeAudioPeaks_[bin] > globalMax) globalMax = activeAudioPeaks_[bin];
                                }
                                if (globalMax > 1e-4f && globalMax < 0.95f) {
                                    const float normScale = 1.0f / globalMax;
                                    for (float& pk : activeAudioPeaks_) {
                                        pk = std::clamp(pk * normScale, 0.02f, 1.0f);
                                    }
                                }
                                parsedWavPcm = true;
                            }
                        }
                    }
                }
            }
        }
        if (!parsedWavPcm) {
            for (std::size_t i = 0u; i < 64u; ++i) {
                activeAudioPeaks_[i] = 0.25f + 0.55f * std::fabs(std::sin(static_cast<float>(i) * 0.27f));
            }
        }
        activeAudioLoaded_ = true;
        inspectedAssetKind_ = InspectedAssetKind::Audio;
    } else if (recCopy.kind == AssetKind::MeshGltf) {
        activeGltfStats_ = GltfInspectStats{};
        activeGltfDoc_ = bridge::GltfPreviewDocument{};
        if (preview.gltfDocument) {
            activeGltfDoc_ = std::move(*preview.gltfDocument);
        }
        if (preview.gltfDocument ||
            bridge::GltfPreviewDocument::LoadFromFile(recCopy.absolutePath, activeGltfDoc_, nullptr)) {
            activeGltfStats_.meshCount = activeGltfDoc_.meshCount;
            activeGltfStats_.nodeCount = activeGltfDoc_.nodeCount;
            activeGltfStats_.materialCount = activeGltfDoc_.materialCount;
            activeGltfStats_.textureCount = activeGltfDoc_.textureCount;
            activeGltfStats_.vertexCount = activeGltfDoc_.vertexCount;
            activeGltfStats_.triangleCount = activeGltfDoc_.triangleCount;
            activeGltfStats_.importScale = activeGltfDoc_.importScale;
            for (int k = 0; k < 3; ++k) {
                activeGltfStats_.boundsMin[k] = activeGltfDoc_.rawBoundsMin[k] * activeGltfDoc_.importScale;
                activeGltfStats_.boundsMax[k] = activeGltfDoc_.rawBoundsMax[k] * activeGltfDoc_.importScale;
            }
            activeGltfStats_.meshNames = activeGltfDoc_.meshNames;
            activeGltfStats_.animNames = activeGltfDoc_.animNames;
            activeGltfStats_.jointNames = activeGltfDoc_.jointNames;
        } else {
            for (const auto& [k, v] : preview.metadataRows) {
                if (k == "Meshes") activeGltfStats_.meshCount = static_cast<std::size_t>(std::strtoull(v.c_str(), nullptr, 10));
                else if (k == "Nodes") activeGltfStats_.nodeCount = static_cast<std::size_t>(std::strtoull(v.c_str(), nullptr, 10));
                else if (k == "Materials") activeGltfStats_.materialCount = static_cast<std::size_t>(std::strtoull(v.c_str(), nullptr, 10));
                else if (k == "Textures") activeGltfStats_.textureCount = static_cast<std::size_t>(std::strtoull(v.c_str(), nullptr, 10));
                else if (k == "Vertices") activeGltfStats_.vertexCount = static_cast<std::size_t>(std::strtoull(v.c_str(), nullptr, 10));
                else if (k == "Triangles") activeGltfStats_.triangleCount = static_cast<std::size_t>(std::strtoull(v.c_str(), nullptr, 10));
            }
            activeGltfStats_.importScale = bridge::GltfPreviewDocument::LoadImportScale(recCopy.absolutePath);
        }
        if (activeGltfStats_.meshCount == 0u) activeGltfStats_.meshCount = 1u;
        activeGltfImportScale_ = activeGltfStats_.importScale;
        activeGltfClipName_ = activeGltfStats_.animNames.empty() ? std::string{} : activeGltfStats_.animNames.front();
        activeGltfClipPlaying_ = false;
        activeGltfClipTimeSec_ = 0.0f;
        activeGltfOrbitYawDeg_ = 32.0f;
        activeGltfOrbitPitchDeg_ = 22.0f;
        activeGltfLoaded_ = true;
        inspectedAssetKind_ = InspectedAssetKind::MeshGltf;
    } else if (recCopy.kind == AssetKind::Material) {
        inspectedAssetKind_ = InspectedAssetKind::Material;
    } else {
        return false;
    }

    inspectedAssetPath_ = recCopy.relativePath;
    inspectorShowingAsset_ = true;
    inspectorShowingGraphNode_ = false;
    activeEditorMode_ = EditorContextMode::AssetPreview;
    if (inspectedAssetKind_ == InspectedAssetKind::MeshGltf && preview.gltfDocument &&
        !activeGltfDoc_.submeshes.empty() && !preview.previewRgba.empty()) {
        // The provider rendered the same initial orbit and first animation frame.
        activeAssetPreviewW_ = preview.pixelWidth;
        activeAssetPreviewH_ = preview.pixelHeight;
        activeAssetPreviewRgba_ = std::move(preview.previewRgba);
        (void)PublishCpuRgbaTexture(appHost_, "viewport://asset_preview", activeAssetPreviewW_, activeAssetPreviewH_,
                                    activeAssetPreviewRgba_);
    } else {
        RenderAssetPreviewAndPublishTexture();
    }
    SyncAssetInspectorToUi();
    AppendConsoleLog(ConsoleSeverity::Info, "AssetPreview", "Inspected asset: " + recCopy.relativePath);
    return true;
}

void StudioWorkbenchSession::RenderAssetPreviewAndPublishTexture() {
    if (!inspectorShowingAsset_) return;
    if (inspectedAssetKind_ == InspectedAssetKind::Texture && activeTextureLoaded_ && !activeTextureRgba_.empty()) {
        constexpr std::uint32_t kMaxPreviewDim = 1536u;
        if (activeTextureW_ > kMaxPreviewDim || activeTextureH_ > kMaxPreviewDim) {
            const float scale = std::min(
                static_cast<float>(kMaxPreviewDim) / static_cast<float>(activeTextureW_),
                static_cast<float>(kMaxPreviewDim) / static_cast<float>(activeTextureH_));
            const std::uint32_t pw = std::max(1u, static_cast<std::uint32_t>(std::lround(activeTextureW_ * scale)));
            const std::uint32_t ph = std::max(1u, static_cast<std::uint32_t>(std::lround(activeTextureH_ * scale)));
            std::vector<std::uint8_t> downsampled(static_cast<std::size_t>(pw) * static_cast<std::size_t>(ph) * 4u);
            for (std::uint32_t dy = 0u; dy < ph; ++dy) {
                const std::uint32_t sy = std::min(activeTextureH_ - 1u, (dy * activeTextureH_) / ph);
                const std::uint8_t* srcRow = activeTextureRgba_.data() + static_cast<std::size_t>(sy) * activeTextureW_ * 4u;
                std::uint8_t* dstRow = downsampled.data() + static_cast<std::size_t>(dy) * pw * 4u;
                for (std::uint32_t dx = 0u; dx < pw; ++dx) {
                    const std::uint32_t sx = std::min(activeTextureW_ - 1u, (dx * activeTextureW_) / pw);
                    std::memcpy(dstRow + static_cast<std::size_t>(dx) * 4u, srcRow + static_cast<std::size_t>(sx) * 4u, 4u);
                }
            }
            (void)PublishCpuRgbaTexture(appHost_, "viewport://asset_preview", pw, ph, std::move(downsampled));
        } else {
            (void)PublishCpuRgbaTexture(appHost_, "viewport://asset_preview", activeTextureW_, activeTextureH_, activeTextureRgba_);
        }
    } else if (inspectedAssetKind_ == InspectedAssetKind::MeshGltf && activeGltfLoaded_ && !activeGltfDoc_.submeshes.empty()) {
        activeGltfDoc_.importScale = activeGltfImportScale_;
        activeAssetPreviewW_ = 224u;
        activeAssetPreviewH_ = 224u;
        activeGltfDoc_.RenderOrbitPreviewRgba(
            activeAssetPreviewW_,
            activeAssetPreviewH_,
            activeGltfOrbitYawDeg_,
            activeGltfOrbitPitchDeg_,
            activeGltfClipName_,
            activeGltfClipTimeSec_,
            activeAssetPreviewRgba_);
        (void)PublishCpuRgbaTexture(appHost_, "viewport://asset_preview", activeAssetPreviewW_, activeAssetPreviewH_, activeAssetPreviewRgba_);
    } else if (!activeAssetPreviewRgba_.empty() && activeAssetPreviewW_ > 0u && activeAssetPreviewH_ > 0u) {
        (void)PublishCpuRgbaTexture(appHost_, "viewport://asset_preview", activeAssetPreviewW_, activeAssetPreviewH_, activeAssetPreviewRgba_);
    }
}

void StudioWorkbenchSession::SyncAssetInspectorToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    if (!inspectorShowingAsset_ || inspectedAssetKind_ == InspectedAssetKind::None) {
        (void)appHost_.InvokeScriptMethod(rootObj, "HostShowEntityInspector");
        return;
    }

    if (inspectedAssetKind_ == InspectedAssetKind::TileSet) {
        SyncTileInspectorToUi();
        (void)appHost_.InvokeScriptMethod(
            rootObj,
            "HostSetInspectorBackTarget",
            {aero::UnifiedValue{aero::StringValue{std::string_view{prevInspectorBackLabel_}}}});
        return;
    }

    if (inspectedAssetKind_ == InspectedAssetKind::Material) {
        std::string matName = ToUtf8GenericStr(U8Path(inspectedAssetPath_).stem());
        float albR = 0.8f, albG = 0.8f, albB = 0.85f, albA = 1.0f;
        float metallic = 0.2f, roughness = 0.4f;
        float emR = 0.0f, emG = 0.0f, emB = 0.0f;
        bool doubleSided = false, alphaBlend = false, unlit = false;
        std::string baseTex, normalTex, mrTex, emTex, shaderGraph;
        std::map<std::string, std::array<float, 4>> shaderParamOverrides;

        auto unquoteVal = [](std::string_view sv) -> std::string {
            while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t')) sv.remove_prefix(1u);
            while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n')) sv.remove_suffix(1u);
            if (sv.size() >= 2u && sv.front() == '"' && sv.back() == '"') {
                return std::string(sv.substr(1u, sv.size() - 2u));
            }
            return std::string(sv);
        };
        auto parseFloats4 = [](std::string_view sv, float* dst, int maxC) -> int {
            while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '"')) sv.remove_prefix(1u);
            while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '"')) sv.remove_suffix(1u);
            if (!sv.empty() && sv.front() == '#') {
                const std::string_view hex = sv.substr(1u);
                auto hexNib = [](char c) -> int {
                    if (c >= '0' && c <= '9') return c - '0';
                    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
                    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
                    return -1;
                };
                auto hexByte = [&](std::size_t off) -> int {
                    const int hi = hexNib(hex[off]);
                    const int lo = hexNib(hex[off + 1u]);
                    return (hi >= 0 && lo >= 0) ? ((hi << 4) | lo) : -1;
                };
                if (hex.size() == 6u || hex.size() == 8u) {
                    const int r = hexByte(0u);
                    const int g = hexByte(2u);
                    const int b = hexByte(4u);
                    const int a = (hex.size() == 8u) ? hexByte(6u) : 255;
                    if (r >= 0 && g >= 0 && b >= 0 && a >= 0) {
                        const float vals[4] = {r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f};
                        const int cnt = std::min(maxC, 4);
                        for (int i = 0; i < cnt; ++i) dst[i] = vals[i];
                        return cnt;
                    }
                } else if (hex.size() == 3u) {
                    const int r = hexNib(hex[0]);
                    const int g = hexNib(hex[1]);
                    const int b = hexNib(hex[2]);
                    if (r >= 0 && g >= 0 && b >= 0) {
                        const float vals[4] = {(r * 17) / 255.0f, (g * 17) / 255.0f, (b * 17) / 255.0f, 1.0f};
                        const int cnt = std::min(maxC, 4);
                        for (int i = 0; i < cnt; ++i) dst[i] = vals[i];
                        return cnt;
                    }
                }
            }
            int n = 0;
            std::size_t p = 0u;
            while (p <= sv.size() && n < maxC) {
                const std::size_t cm = sv.find(',', p);
                std::string_view tok = (cm == std::string_view::npos) ? sv.substr(p) : sv.substr(p, cm - p);
                while (!tok.empty() && (tok.front() == ' ' || tok.front() == '"')) tok.remove_prefix(1u);
                while (!tok.empty() && (tok.back() == ' ' || tok.back() == '"')) tok.remove_suffix(1u);
                if (!tok.empty()) dst[n++] = std::strtof(std::string(tok).c_str(), nullptr);
                if (cm == std::string_view::npos) break;
                p = cm + 1u;
            }
            return n;
        };
        auto parseBoolVal = [](const std::string& s) -> bool {
            return s == "1" || s == "true" || s == "True";
        };

        std::filesystem::path absMat;
        if (const AssetRecord* rec = assetDb_.FindByRelativePath(inspectedAssetPath_)) {
            absMat = rec->absolutePath;
        } else if (!assetDb_.ProjectRoot().empty()) {
            absMat = assetDb_.ProjectRoot() / U8Path(inspectedAssetPath_);
        }
        const std::string matText = absMat.empty() ? std::string{} : ReadFileUtf8(absMat);
        if (!matText.empty()) {
            std::istringstream iss(matText);
            std::string line;
            while (std::getline(iss, line)) {
                if (!line.empty() && line.back() == '\r') line.pop_back();
                if (line.empty() || line.front() == '#') continue;
                if (line.rfind("@aero-material", 0) == 0) {
                    const auto np = line.find("name=\"");
                    if (np != std::string::npos) {
                        const auto ep = line.find('"', np + 6u);
                        if (ep != std::string::npos && ep > np + 6u) {
                            matName = line.substr(np + 6u, ep - (np + 6u));
                        }
                    }
                    continue;
                }
                const auto eq = line.find('=');
                if (eq == std::string::npos) continue;
                std::string k = unquoteVal(std::string_view(line).substr(0u, eq));
                const std::string v = unquoteVal(std::string_view(line).substr(eq + 1u));
                float cv[4] = {0.0f, 0.0f, 0.0f, 1.0f};
                if (k == "name" && !v.empty()) matName = v;
                else if (k == "albedo") {
                    const int cnt = parseFloats4(v, cv, 4);
                    if (cnt >= 3) { albR = cv[0]; albG = cv[1]; albB = cv[2]; if (cnt >= 4) albA = cv[3]; }
                } else if (k == "metallic") metallic = std::clamp(std::strtof(v.c_str(), nullptr), 0.0f, 1.0f);
                else if (k == "roughness") roughness = std::clamp(std::strtof(v.c_str(), nullptr), 0.0f, 1.0f);
                else if (k == "emissive") {
                    const int cnt = parseFloats4(v, cv, 4);
                    if (cnt >= 3) { emR = cv[0]; emG = cv[1]; emB = cv[2]; }
                } else if (k == "double_sided" || k == "doubleSided") doubleSided = parseBoolVal(v);
                else if (k == "alpha_blend" || k == "alphaBlend") alphaBlend = parseBoolVal(v);
                else if (k == "unlit") unlit = parseBoolVal(v);
                else if (k == "base_color_tex" || k == "albedoTex" || k == "albedo_tex") baseTex = v;
                else if (k == "normal_tex" || k == "normalTex") normalTex = v;
                else if (k == "metallic_roughness_tex" || k == "metallicRoughnessTex") mrTex = v;
                else if (k == "emissive_tex" || k == "emissiveTex") emTex = v;
                else if (k == "custom_shader_graph" || k == "shaderGraph") shaderGraph = v;
                else if (k.rfind("shader_param.", 0) == 0) {
                    std::array<float, 4> sp{0.0f, 0.0f, 0.0f, 1.0f};
                    (void)parseFloats4(v, sp.data(), 4);
                    shaderParamOverrides[k.substr(13u)] = sp;
                }
            }
        }

        // Synthesize shaded PBR preview sphere/cube/plane reflecting actual material parameters & orbit light
        {
            constexpr std::uint32_t kSz = 160u;
            activeAssetPreviewW_ = kSz;
            activeAssetPreviewH_ = kSz;
            activeAssetPreviewRgba_.assign(kSz * kSz * 4u, 0u);
            const float yawRad = activeGltfOrbitYawDeg_ * 0.0174532925f;
            const float pitchRad = activeGltfOrbitPitchDeg_ * 0.0174532925f;
            float lx = -std::sin(yawRad) * std::cos(pitchRad);
            float ly = std::sin(pitchRad) + 0.35f;
            float lz = std::cos(yawRad) * std::cos(pitchRad);
            const float lLen = std::max(1e-4f, std::sqrt(lx * lx + ly * ly + lz * lz));
            lx /= lLen; ly /= lLen; lz /= lLen;
            const float halfC = static_cast<float>(kSz - 1u) * 0.5f;
            const float radPx = static_cast<float>(kSz) * 0.375f;
            for (std::uint32_t y = 0u; y < kSz; ++y) {
                for (std::uint32_t x = 0u; x < kSz; ++x) {
                    const std::size_t o = (static_cast<std::size_t>(y) * kSz + x) * 4u;
                    const float nx = (static_cast<float>(x) - halfC) / radPx;
                    const float ny = (halfC - static_cast<float>(y)) / radPx;
                    const float r2 = nx * nx + ny * ny;
                    bool inside = (activeMaterialPreviewShape_ == 1)
                        ? (std::fabs(nx) <= 0.78f && std::fabs(ny) <= 0.78f)
                        : ((activeMaterialPreviewShape_ == 2) ? (std::fabs(nx) <= 0.86f && std::fabs(ny) <= 0.56f) : (r2 <= 1.0f));
                    if (inside) {
                        float snx = nx, sny = ny, snz = 1.0f;
                        if (activeMaterialPreviewShape_ == 1) {
                            const float edge = std::max(std::fabs(nx), std::fabs(ny));
                            snx = nx * 0.45f;
                            sny = ny * 0.45f;
                            snz = (edge > 0.68f) ? 0.45f : 0.88f;
                        } else if (activeMaterialPreviewShape_ == 2) {
                            snx = nx * 0.18f;
                            sny = 0.55f + ny * 0.25f;
                            snz = 0.80f;
                        } else {
                            snz = (r2 < 1.0f) ? std::sqrt(1.0f - r2) : 0.25f;
                        }
                        const float nLen = std::max(1e-4f, std::sqrt(snx * snx + sny * sny + snz * snz));
                        snx /= nLen; sny /= nLen; snz /= nLen;
                        const float ndotl = unlit ? 1.0f : std::max(0.14f, snx * lx + sny * ly + snz * lz);
                        float hx = lx, hy = ly, hz = lz + 1.0f;
                        const float hLen = std::max(1e-4f, std::sqrt(hx * hx + hy * hy + hz * hz));
                        hx /= hLen; hy /= hLen; hz /= hLen;
                        const float ndoth = std::max(0.0f, snx * hx + sny * hy + snz * hz);
                        const float spec = unlit ? 0.0f : std::pow(ndoth, 64.0f + (6.0f - 64.0f) * roughness) * (0.25f + 0.85f * metallic);
                        const float cr = std::clamp(albR * ndotl + spec + emR, 0.0f, 1.0f);
                        const float cg = std::clamp(albG * ndotl + spec + emG, 0.0f, 1.0f);
                        const float cb = std::clamp(albB * ndotl + spec + emB, 0.0f, 1.0f);
                        activeAssetPreviewRgba_[o + 0u] = static_cast<std::uint8_t>(cr * 255.0f);
                        activeAssetPreviewRgba_[o + 1u] = static_cast<std::uint8_t>(cg * 255.0f);
                        activeAssetPreviewRgba_[o + 2u] = static_cast<std::uint8_t>(cb * 255.0f);
                        activeAssetPreviewRgba_[o + 3u] = 255u;
                    } else {
                        const bool check = (((x / 14u) + (y / 14u)) & 1u) == 0u;
                        const std::uint8_t bg = check ? 22u : 28u;
                        activeAssetPreviewRgba_[o + 0u] = bg;
                        activeAssetPreviewRgba_[o + 1u] = static_cast<std::uint8_t>(bg + 4u);
                        activeAssetPreviewRgba_[o + 2u] = static_cast<std::uint8_t>(bg + 10u);
                        activeAssetPreviewRgba_[o + 3u] = 255u;
                    }
                }
            }
            (void)PublishCpuRgbaTexture(appHost_, "viewport://asset_preview", activeAssetPreviewW_, activeAssetPreviewH_, activeAssetPreviewRgba_);
        }

        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetMaterialInspector",
            {aero::UnifiedValue{aero::StringValue{std::string_view{inspectedAssetPath_}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{matName}}},
             aero::UnifiedValue{aero::FloatValue{albR}},
             aero::UnifiedValue{aero::FloatValue{albG}},
             aero::UnifiedValue{aero::FloatValue{albB}},
             aero::UnifiedValue{aero::FloatValue{albA}},
             aero::UnifiedValue{aero::FloatValue{metallic}},
             aero::UnifiedValue{aero::FloatValue{roughness}},
             aero::UnifiedValue{aero::FloatValue{emR}},
             aero::UnifiedValue{aero::FloatValue{emG}},
             aero::UnifiedValue{aero::FloatValue{emB}},
             aero::UnifiedValue{doubleSided},
             aero::UnifiedValue{alphaBlend},
             aero::UnifiedValue{unlit},
             aero::UnifiedValue{aero::StringValue{std::string_view{baseTex}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{normalTex}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{mrTex}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{emTex}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{shaderGraph}}},
             aero::UnifiedValue{static_cast<std::int64_t>(activeMaterialPreviewShape_)},
             aero::UnifiedValue{false}});
        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearMaterialShaderParams");
        if (!shaderGraph.empty()) {
            if (const AssetRecord* sgRec = assetDb_.FindByRelativePath(shaderGraph)) {
                EditorTransactionBus tmpTx;
                VisualGraphEditorController tmpGraph(tmpTx);
                if (tmpGraph.LoadFromFile(sgRec->absolutePath, nullptr) &&
                    tmpGraph.Domain() == VisualGraphDomain::ShaderGraph) {
                    for (const auto& sn : tmpGraph.ShaderGraph().nodes) {
                        if (sn.op != ShaderNodeOp::ColorConst &&
                            sn.op != ShaderNodeOp::FloatConst &&
                            sn.op != ShaderNodeOp::Fresnel) {
                            continue;
                        }
                        std::array<float, 4> vals = {sn.values[0], sn.values[1], sn.values[2], sn.values[3]};
                        if (const auto oit = shaderParamOverrides.find(sn.id); oit != shaderParamOverrides.end()) {
                            vals = oit->second;
                            shaderParamOverrides.erase(oit);
                        }
                        const char* opName = (sn.op == ShaderNodeOp::ColorConst) ? "Color" : ((sn.op == ShaderNodeOp::Fresnel) ? "Fresnel" : "Float");
                        const int compCnt = (sn.op == ShaderNodeOp::ColorConst) ? 4 : 1;
                        (void)appHost_.InvokeScriptMethod(
                            rootObj, "HostAddMaterialShaderParam",
                            {aero::UnifiedValue{aero::StringValue{std::string_view{sn.id}}},
                             aero::UnifiedValue{aero::StringValue{std::string_view{opName}}},
                             aero::UnifiedValue{static_cast<std::int64_t>(compCnt)},
                             aero::UnifiedValue{aero::FloatValue{vals[0]}},
                             aero::UnifiedValue{aero::FloatValue{vals[1]}},
                             aero::UnifiedValue{aero::FloatValue{vals[2]}},
                             aero::UnifiedValue{aero::FloatValue{vals[3]}}});
                    }
                }
            }
        }
        for (const auto& [paramId, vals] : shaderParamOverrides) {
            const int compCnt = (std::fabs(vals[1]) > 1e-6f || std::fabs(vals[2]) > 1e-6f) ? 4 : 1;
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddMaterialShaderParam",
                {aero::UnifiedValue{aero::StringValue{std::string_view{paramId}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{compCnt == 4 ? "Color" : "Param"}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(compCnt)},
                 aero::UnifiedValue{aero::FloatValue{vals[0]}},
                 aero::UnifiedValue{aero::FloatValue{vals[1]}},
                 aero::UnifiedValue{aero::FloatValue{vals[2]}},
                 aero::UnifiedValue{aero::FloatValue{vals[3]}}});
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostShowAssetInspector",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"Material"}}}});
    } else if (inspectedAssetKind_ == InspectedAssetKind::Texture) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetTextureInspector",
            {aero::UnifiedValue{aero::StringValue{std::string_view{inspectedAssetPath_}}},
             aero::UnifiedValue{static_cast<std::int64_t>(activeTextureW_)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeTextureH_)},
             aero::UnifiedValue{aero::StringValue{std::string_view{activeTextureFormat_}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{activeTextureImport_.filter}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{activeTextureImport_.wrap}}},
             aero::UnifiedValue{activeTextureImport_.srgb},
             aero::UnifiedValue{aero::FloatValue{activeTextureImport_.pixelsPerUnit}}});
        (void)InvokeShellMethod(
            appHost_, "HostSetTextureSlicerParams",
            {aero::UnifiedValue{static_cast<std::int64_t>(activeTexSliceCols_)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeTexSliceRows_)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeTexSlicePad_)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeTexSliceMargin_)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeTexNineL_)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeTexNineR_)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeTexNineT_)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeTexNineB_)}});

        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearTextureSlices");
        for (std::size_t si = 0u; si < activeTextureImport_.slices.size(); ++si) {
            const auto& sl = activeTextureImport_.slices[si];
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddTextureSlice",
                {aero::UnifiedValue{aero::StringValue{std::string_view{sl.name}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(sl.pxX)},
                 aero::UnifiedValue{static_cast<std::int64_t>(sl.pxY)},
                 aero::UnifiedValue{static_cast<std::int64_t>(sl.pxW)},
                 aero::UnifiedValue{static_cast<std::int64_t>(sl.pxH)},
                 aero::UnifiedValue{aero::FloatValue{sl.u0}},
                 aero::UnifiedValue{aero::FloatValue{sl.v0}},
                 aero::UnifiedValue{aero::FloatValue{sl.u1}},
                 aero::UnifiedValue{aero::FloatValue{sl.v1}}});
            (void)InvokeShellMethod(
                appHost_, "HostSetTextureSlicePivot",
                {aero::UnifiedValue{static_cast<std::int64_t>(si)},
                 aero::UnifiedValue{aero::FloatValue{sl.pivotX}},
                 aero::UnifiedValue{aero::FloatValue{sl.pivotY}}});
        }
        if (activeTextureImport_.slices.empty()) {
            activeTexSelectedSliceIdx_ = -1;
        } else if (activeTexSelectedSliceIdx_ >= static_cast<int>(activeTextureImport_.slices.size())) {
            activeTexSelectedSliceIdx_ = static_cast<int>(activeTextureImport_.slices.size()) - 1;
        }
        if (activeTexSelectedSliceIdx_ >= 0 &&
            activeTexSelectedSliceIdx_ < static_cast<int>(activeTextureImport_.slices.size())) {
            const auto& sel = activeTextureImport_.slices[static_cast<std::size_t>(activeTexSelectedSliceIdx_)];
            (void)InvokeShellMethod(
                appHost_, "HostSetSelectedTextureSlice",
                {aero::UnifiedValue{static_cast<std::int64_t>(activeTexSelectedSliceIdx_)},
                 aero::UnifiedValue{aero::StringValue{std::string_view{sel.name}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(sel.pxX)},
                 aero::UnifiedValue{static_cast<std::int64_t>(sel.pxY)},
                 aero::UnifiedValue{static_cast<std::int64_t>(sel.pxW)},
                 aero::UnifiedValue{static_cast<std::int64_t>(sel.pxH)},
                 aero::UnifiedValue{aero::FloatValue{sel.pivotX}},
                 aero::UnifiedValue{aero::FloatValue{sel.pivotY}},
                 aero::UnifiedValue{static_cast<std::int64_t>(activeTexSliceCellW_)},
                 aero::UnifiedValue{static_cast<std::int64_t>(activeTexSliceCellH_)},
                 aero::UnifiedValue{static_cast<std::int64_t>(activeTexAlphaThresh_)}});
        } else {
            (void)InvokeShellMethod(
                appHost_, "HostSetSelectedTextureSlice",
                {aero::UnifiedValue{static_cast<std::int64_t>(-1)},
                 aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(0)},
                 aero::UnifiedValue{static_cast<std::int64_t>(0)},
                 aero::UnifiedValue{static_cast<std::int64_t>(0)},
                 aero::UnifiedValue{static_cast<std::int64_t>(0)},
                 aero::UnifiedValue{aero::FloatValue{0.5f}},
                 aero::UnifiedValue{aero::FloatValue{0.5f}},
                 aero::UnifiedValue{static_cast<std::int64_t>(activeTexSliceCellW_)},
                 aero::UnifiedValue{static_cast<std::int64_t>(activeTexSliceCellH_)},
                 aero::UnifiedValue{static_cast<std::int64_t>(activeTexAlphaThresh_)}});
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostShowAssetInspector",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"Texture"}}}});
    } else if (inspectedAssetKind_ == InspectedAssetKind::Audio) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetAudioInspector",
            {aero::UnifiedValue{aero::StringValue{std::string_view{inspectedAssetPath_}}},
             aero::UnifiedValue{static_cast<std::int64_t>(activeAudioSampleRate_)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeAudioChannels_)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeAudioFrameCount_)},
             aero::UnifiedValue{aero::FloatValue{static_cast<float>(activeAudioDurationSec_)}},
             aero::UnifiedValue{audioPreviewPlaying_}});

        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearAudioPeaks");
        for (float pk : activeAudioPeaks_) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddAudioPeak",
                {aero::UnifiedValue{aero::FloatValue{pk}}});
        }
        (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitAudioWaveform");
        (void)InvokeShellMethod(
            appHost_, "HostSetAudioScrubPosition",
            {aero::UnifiedValue{aero::FloatValue{activeAudioScrubNorm_}}});
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostShowAssetInspector",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"Audio"}}}});
    } else if (inspectedAssetKind_ == InspectedAssetKind::MeshGltf) {
        char boundsBuf[160];
        std::snprintf(boundsBuf, sizeof(boundsBuf),
            "[%.2f, %.2f, %.2f] .. [%.2f, %.2f, %.2f]",
            activeGltfStats_.boundsMin[0], activeGltfStats_.boundsMin[1], activeGltfStats_.boundsMin[2],
            activeGltfStats_.boundsMax[0], activeGltfStats_.boundsMax[1], activeGltfStats_.boundsMax[2]);
        std::string namesSummary;
        for (std::size_t i = 0; i < activeGltfStats_.meshNames.size() && i < 6u; ++i) {
            if (i > 0u) namesSummary += ", ";
            namesSummary += activeGltfStats_.meshNames[i];
        }
        auto joinCsv = [](const std::vector<std::string>& items) {
            std::string out;
            for (std::size_t i = 0u; i < items.size(); ++i) {
                if (i > 0u) out.push_back(',');
                out += items[i];
            }
            return out;
        };
        const std::string meshNamesCsv = joinCsv(activeGltfStats_.meshNames);
        const std::string animNamesCsv = joinCsv(activeGltfStats_.animNames);
        const std::string jointNamesCsv = joinCsv(activeGltfStats_.jointNames);

        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetGltfInspector",
            {aero::UnifiedValue{aero::StringValue{std::string_view{inspectedAssetPath_}}},
             aero::UnifiedValue{static_cast<std::int64_t>(activeGltfStats_.meshCount)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeGltfStats_.nodeCount)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeGltfStats_.materialCount)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeGltfStats_.textureCount)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeGltfStats_.vertexCount)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeGltfStats_.triangleCount)},
             aero::UnifiedValue{aero::StringValue{std::string_view{boundsBuf}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{namesSummary}}}});
        (void)InvokeShellMethod(
            appHost_, "HostSetGltfInspectorExtended",
            {aero::UnifiedValue{aero::StringValue{std::string_view{inspectedAssetPath_}}},
             aero::UnifiedValue{static_cast<std::int64_t>(activeGltfStats_.meshCount)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeGltfStats_.nodeCount)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeGltfStats_.materialCount)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeGltfStats_.textureCount)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeGltfStats_.vertexCount)},
             aero::UnifiedValue{static_cast<std::int64_t>(activeGltfStats_.triangleCount)},
             aero::UnifiedValue{aero::StringValue{std::string_view{boundsBuf}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{meshNamesCsv}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{animNamesCsv}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{jointNamesCsv}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{activeGltfClipName_}}},
             aero::UnifiedValue{activeGltfClipPlaying_},
             aero::UnifiedValue{aero::FloatValue{activeGltfImportScale_}}});
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostShowAssetInspector",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"MeshGltf"}}}});
    }

    (void)appHost_.InvokeScriptMethod(
        rootObj,
        "HostSetInspectorBackTarget",
        {aero::UnifiedValue{aero::StringValue{std::string_view{prevInspectorBackLabel_}}}});
}

} // namespace aero_studio
