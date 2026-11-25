#include "aero_studio/pie/PieSessionController.hpp"

#include <chrono>

namespace aero_studio {

PieSessionController::PieSessionController(
    aero_engine::SceneDocument& editDocument,
    EditorTransactionBus& transactionBus,
    AssetDatabase& assetDb)
    : editDocument_(editDocument),
      transactionBus_(transactionBus),
      assetDb_(assetDb),
      compilerSession_(std::make_shared<realscript::compiler::CompilerSession>()),
      buildCache_(nullptr) {
    editApi_ = std::make_unique<realscript::game::GameApi>();
    aero_engine::RegisterEngineScriptBindings(*editApi_);
    editCompiler_ = std::make_unique<realscript::game::GameScriptCompiler>(*editApi_, compilerSession_, nullptr);
}

PieSessionController::~PieSessionController() {
    StopPlay(false);
    editToolWorld_.reset();
}

ScriptReloadStats PieSessionController::CompileOrHotReloadScripts(
    const std::vector<realscript::compiler::SourceFile>& scriptSources) {
    const auto t0 = std::chrono::steady_clock::now();
    ScriptReloadStats stats{};
    latestSources_ = scriptSources;

    realscript::game::GameCompileOptions opts{};
    opts.optimizationLevel = realscript::game::GameOptimizationLevel::O0;
    opts.session = compilerSession_;
    opts.buildCache = nullptr;
    opts.preferBuildCache = false;
    opts.enableIncrementalBuildSnapshot = true;

    const auto compileRes = editCompiler_->compile(scriptSources, opts);
    for (const auto& d : compileRes.diagnostics.items()) {
        stats.diagnostics.push_back("[" + d.code + "] " + d.message);
    }
    if (!compileRes.succeeded()) {
        const auto t1 = std::chrono::steady_clock::now();
        stats.compileAndReloadMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
        return stats;
    }

    latestEditProgram_ = compileRes.program;
    metadata_ = realscript::game::ScriptMetadataRegistry{};
    metadata_.populateFromProgram(latestEditProgram_);

    // Discover public user script classes from ProgramImage modules
    discoveredScriptTypes_.clear();
    if (latestEditProgram_.program()) {
        for (const auto& mod : latestEditProgram_.program()->modules()) {
            if (mod.name == "Aero.Engine" || mod.name.rfind("RealScript", 0) == 0) continue;
            for (const auto& t : mod.types) {
                if (t.kind != realscript::semantic::TypeKind::Class || t.synthetic) continue;
                discoveredScriptTypes_.push_back(realscript::semantic::canonicalTypeName(t));
            }
        }
    }

    editToolsTripped_ = false;
    lastToolTrapDiagnostic_.clear();

    if (IsInPlaySession() && playWorld_ && playApi_) {
        // Rebind compiled ProgramImage onto the isolated PIE ManagedHeap and hot-reload statefully!
        const auto pieProgram = realscript::game::GameProgram::fromProgramImage(
            latestEditProgram_.program(),
            playApi_->bindings(),
            latestEditProgram_.languageMetadata(),
            playApi_->heap(),
            playApi_->nativeHandles());
        const auto hr = playWorld_->HotReloadScripts(pieProgram, &metadata_);
        stats.updatedInstances = hr.instancesMigrated;
        stats.addedDefaultMembers = hr.fieldsDefaulted;
    } else if (editToolWorld_) {
        const auto hr = editToolWorld_->HotReloadScripts(latestEditProgram_, &metadata_);
        stats.updatedInstances = hr.instancesMigrated;
        stats.addedDefaultMembers = hr.fieldsDefaulted;
    } else {
        RebuildEditToolWorld();
    }

    const auto t1 = std::chrono::steady_clock::now();
    stats.succeeded = true;
    stats.compileAndReloadMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    return stats;
}

void PieSessionController::RebuildEditToolWorld() {
    editToolWorld_.reset();
    if (!latestEditProgram_.valid()) return;

    // Only instantiate sandboxed edit tool world if at least one entity uses an [ExecuteInEditMode]/[Tool] script
    bool anyEditTool = false;
    for (const auto& e : editDocument_.Entities()) {
        for (const auto& sc : e.scripts) {
            if (metadata_.findTypeAttribute(sc.canonicalTypeName, "ExecuteInEditMode") != nullptr ||
                metadata_.findTypeAttribute(sc.canonicalTypeName, "Tool") != nullptr) {
                anyEditTool = true;
                break;
            }
        }
        if (anyEditTool) break;
    }
    if (!anyEditTool) return;

    editToolWorld_ = std::make_unique<aero_engine::EngineWorld>();
    (void)editToolWorld_->InitializeFromProgram(
        latestEditProgram_,
        editDocument_,
        realscript::game::SceneExecutionMode::Editor,
        assetDb_.MakePrefabResolver(),
        nullptr);
}

bool PieSessionController::StartPlay(std::string* outError) {
    if (IsInPlaySession()) return true;

    const auto t0 = std::chrono::steady_clock::now();
    playPatchLog_.clear();

    // Ensure we have a valid compiled GameProgram (synthesize empty placeholder module if project has 0 scripts)
    if (!latestEditProgram_.valid()) {
        std::vector<realscript::compiler::SourceFile> emptyBootstrap{
            {"__aero_empty_scene.rs", "module Aero.GeneratedBootstrap;\npublic class EmptyBootstrap {}\n"}};
        const auto stats = CompileOrHotReloadScripts(emptyBootstrap);
        if (!stats.succeeded) {
            if (outError) *outError = "Cannot enter Play Mode: script compilation failed";
            return false;
        }
    }

    // Allocate isolated PIE ManagedHeap + ValuePoolDomain + NativeHandleRegistry so Play Mode can NEVER pollute Edit Mode!
    playApi_ = std::make_unique<realscript::game::GameApi>(
        realscript::game::createIsolatedHeap(),
        std::make_shared<realscript::runtime::NativeHandleRegistry>());
    aero_engine::RegisterEngineScriptBindings(*playApi_);

    const auto isolatedPlayProgram = realscript::game::GameProgram::fromProgramImage(
        latestEditProgram_.program(),
        playApi_->bindings(),
        latestEditProgram_.languageMetadata(),
        playApi_->heap(),
        playApi_->nativeHandles());

    playWorld_ = std::make_unique<aero_engine::EngineWorld>();
    if (!playWorld_->InitializeFromProgram(
            isolatedPlayProgram,
            editDocument_,
            realscript::game::SceneExecutionMode::Play,
            assetDb_.MakePrefabResolver(),
            outError)) {
        playWorld_.reset();
        playApi_.reset();
        return false;
    }

    mode_ = EditorSessionMode::Playing;
    const auto t1 = std::chrono::steady_clock::now();
    lastPlayCloneMs_ = std::chrono::duration<double, std::milli>(t1 - t0).count();
    return true;
}

void PieSessionController::PausePlay() {
    if (mode_ == EditorSessionMode::Playing) {
        mode_ = EditorSessionMode::Paused;
    }
}

void PieSessionController::ResumePlay() {
    if (mode_ == EditorSessionMode::Paused) {
        mode_ = EditorSessionMode::Playing;
    }
}

void PieSessionController::StepSinglePlayFrame(double fixedDt) {
    if (!IsInPlaySession() || !playWorld_) return;
    mode_ = EditorSessionMode::Paused;
    playWorld_->StepPlayFrame(fixedDt);
}

void PieSessionController::StopPlay(bool keepPlayChanges) {
    if (!IsInPlaySession()) return;

    // Drop entire isolated Play World + ManagedHeap in O(1)!
    playWorld_.reset();
    playApi_.reset();
    mode_ = EditorSessionMode::Edit;

    if (keepPlayChanges && !playPatchLog_.empty()) {
        std::vector<std::unique_ptr<IEditorCommand>> batch;
        batch.reserve(playPatchLog_.size());
        for (const auto& patch : playPatchLog_) {
            batch.push_back(std::make_unique<SetScenePropertyCommand>(
                editDocument_,
                patch.entityId,
                patch.prefabSubEntityId,
                patch.componentPropPath,
                patch.newValue));
        }
        (void)transactionBus_.Commit(std::make_unique<BatchCompositeCommand>(
            "Keep Play Mode Changes (" + std::to_string(batch.size()) + " edits)",
            std::move(batch)));
    }
    playPatchLog_.clear();
    RebuildEditToolWorld();
}

void PieSessionController::TickFrame(double deltaTime) {
    if (mode_ == EditorSessionMode::Playing && playWorld_) {
        playWorld_->StepPlayFrame(deltaTime);
        return;
    }
    if (mode_ == EditorSessionMode::Edit && editToolWorld_ && !editToolsTripped_) {
        std::string trapErr;
        if (!editToolWorld_->StepEditorTools(deltaTime, metadata_, editToolBudget_, &trapErr)) {
            editToolsTripped_ = true;
            lastToolTrapDiagnostic_ = std::move(trapErr);
        } else {
            // Sync [ExecuteInEditMode] preview transforms back to Edit preview
            for (const auto& flat : editToolWorld_->LiveEntities()) {
                if (flat.documentEntityId != 0 && flat.prefabSubEntityId == 0) {
                    if (auto* ent = editDocument_.FindEntity(flat.documentEntityId)) {
                        ent->localTransform = flat.resolved.localTransform;
                    }
                }
            }
        }
    }
}

bool PieSessionController::ModifyPropertyInActiveDomain(
    std::uint64_t entityId,
    std::uint64_t prefabSubEntityId,
    std::string_view componentPropPath,
    const aero_engine::ScenePropertyValue& newValue,
    std::string mergeKey) {
    if (IsInPlaySession() && playWorld_) {
        const std::size_t slash = componentPropPath.find('/');
        if (slash == std::string_view::npos) return false;
        const std::string_view comp = componentPropPath.substr(0, slash);
        const std::string_view prop = componentPropPath.substr(slash + 1u);

        bool applied = false;
        if (comp == "Transform") {
            applied = playWorld_->SetLiveTransformProperty(entityId, prop, newValue);
        } else {
            applied = playWorld_->SetLiveScriptProperty(entityId, std::string(comp), std::string(prop), newValue);
        }
        if (applied) {
            // Coalesce repeated edits to the same (entity, path) in PlayPatchLog
            for (auto& existing : playPatchLog_) {
                if (existing.entityId == entityId &&
                    existing.prefabSubEntityId == prefabSubEntityId &&
                    existing.componentPropPath == componentPropPath) {
                    existing.newValue = newValue;
                    return true;
                }
            }
            playPatchLog_.push_back(PlayPatchEntry{
                entityId,
                prefabSubEntityId,
                std::string(componentPropPath),
                newValue});
        }
        return applied;
    }

    const bool ok = transactionBus_.Commit(std::make_unique<SetScenePropertyCommand>(
        editDocument_,
        entityId,
        prefabSubEntityId,
        std::string(componentPropPath),
        newValue,
        std::move(mergeKey)));
    if (ok && editToolWorld_) {
        RebuildEditToolWorld();
    }
    return ok;
}

std::vector<aero_engine::FlattenedEntity> PieSessionController::CurrentViewportEntities() const {
    if (IsInPlaySession() && playWorld_) {
        return playWorld_->LiveEntities();
    }
    return editDocument_.Flatten(assetDb_.MakePrefabResolver());
}

std::optional<realscript::game::InspectorTypeSchema> PieSessionController::GetInspectorSchema(
    const std::string& canonicalTypeName) const {
    if (!latestEditProgram_.valid()) return std::nullopt;
    realscript::game::ScriptRuntime tempRt(latestEditProgram_);
    return realscript::game::inspectTypeSchema(tempRt, metadata_, canonicalTypeName);
}

std::vector<std::string> PieSessionController::AvailableScriptTypes() const {
    return discoveredScriptTypes_;
}

} // namespace aero_studio
