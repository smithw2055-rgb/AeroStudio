#pragma once

#include "aero_engine/runtime/EngineWorld.hpp"
#include "aero_engine/world/SceneDocument.hpp"
#include "aero_studio/assets/AssetDatabase.hpp"
#include "aero_studio/core/EditorTransactionBus.hpp"
#include "realscript/game/GameScriptCompiler.h"
#include "realscript/game/GameplayMetadata.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace aero_studio {

enum class EditorSessionMode : std::uint8_t {
    Edit = 0,
    Playing = 1,
    Paused = 2,
};

struct PlayPatchEntry {
    std::uint64_t entityId = 0;
    std::uint64_t prefabSubEntityId = 0;
    std::string componentPropPath;
    aero_engine::ScenePropertyValue newValue{};
};

struct ScriptReloadStats {
    bool succeeded = false;
    double compileAndReloadMs = 0.0;
    std::size_t updatedInstances = 0;
    std::size_t addedDefaultMembers = 0;
    std::vector<std::string> diagnostics;
};

class PieSessionController {
public:
    PieSessionController(
        aero_engine::SceneDocument& editDocument,
        EditorTransactionBus& transactionBus,
        AssetDatabase& assetDb);
    ~PieSessionController();

    // Compiles or incrementally hot-reloads all .rs (and generated .g.rs) scripts
    ScriptReloadStats CompileOrHotReloadScripts(
        const std::vector<realscript::compiler::SourceFile>& scriptSources);

    // Edit <-> Play Lifecycle
    bool StartPlay(std::string* outError = nullptr);
    void PausePlay();
    void ResumePlay();
    void StepSinglePlayFrame(double fixedDt = 1.0 / 60.0);
    void StopPlay(bool keepPlayChanges = false);

    // Per-frame tick from IDE main loop
    void TickFrame(double deltaTime);

    // Unified property mutation:
    // - In Edit Mode: commits Undoable transaction to EditorTransactionBus
    // - In Play/Paused Mode: mutates isolated Play EngineWorld immediately AND appends to PlayPatchLog
    bool ModifyPropertyInActiveDomain(
        std::uint64_t entityId,
        std::uint64_t prefabSubEntityId,
        std::string_view componentPropPath,
        const aero_engine::ScenePropertyValue& newValue,
        std::string mergeKey = {});

    [[nodiscard]] EditorSessionMode Mode() const noexcept { return mode_; }
    [[nodiscard]] bool IsInPlaySession() const noexcept {
        return mode_ == EditorSessionMode::Playing || mode_ == EditorSessionMode::Paused;
    }

    [[nodiscard]] std::vector<aero_engine::FlattenedEntity> CurrentViewportEntities() const;
    [[nodiscard]] aero_engine::EngineWorld* ActivePlayWorld() noexcept { return playWorld_.get(); }
    [[nodiscard]] const aero_engine::EngineWorld* ActivePlayWorld() const noexcept { return playWorld_.get(); }
    [[nodiscard]] aero_engine::EngineWorld* EditToolWorld() noexcept { return editToolWorld_.get(); }

    [[nodiscard]] std::optional<realscript::game::InspectorTypeSchema> GetInspectorSchema(
        const std::string& canonicalTypeName) const;
    [[nodiscard]] std::vector<std::string> AvailableScriptTypes() const;

    void SetEditToolInstructionBudget(std::uint64_t budget) noexcept { editToolBudget_ = budget; }
    [[nodiscard]] const std::string& LastToolTrapDiagnostic() const noexcept { return lastToolTrapDiagnostic_; }
    [[nodiscard]] const std::vector<PlayPatchEntry>& PlayPatchLog() const noexcept { return playPatchLog_; }
    [[nodiscard]] double LastPlayCloneMs() const noexcept { return lastPlayCloneMs_; }

private:
    void RebuildEditToolWorld();

    aero_engine::SceneDocument& editDocument_;
    EditorTransactionBus& transactionBus_;
    AssetDatabase& assetDb_;

    EditorSessionMode mode_ = EditorSessionMode::Edit;
    std::shared_ptr<realscript::compiler::CompilerSession> compilerSession_;
    std::shared_ptr<realscript::compiler::ModuleBuildCache> buildCache_;

    // Edit-mode API & compiled template program
    std::unique_ptr<realscript::game::GameApi> editApi_;
    std::unique_ptr<realscript::game::GameScriptCompiler> editCompiler_;
    realscript::game::GameProgram latestEditProgram_;
    realscript::game::ScriptMetadataRegistry metadata_;
    std::vector<realscript::compiler::SourceFile> latestSources_;
    std::vector<std::string> discoveredScriptTypes_;

    // Sandboxed Edit-Mode [ExecuteInEditMode] tool world
    std::unique_ptr<aero_engine::EngineWorld> editToolWorld_;
    std::uint64_t editToolBudget_ = 200000u;
    bool editToolsTripped_ = false;
    std::string lastToolTrapDiagnostic_;

    // Isolated Play-In-Editor (PIE) heap & world (dropped in O(1) on Stop!)
    std::unique_ptr<realscript::game::GameApi> playApi_;
    std::unique_ptr<aero_engine::EngineWorld> playWorld_;
    std::vector<PlayPatchEntry> playPatchLog_;
    double lastPlayCloneMs_ = 0.0;
};

} // namespace aero_studio
