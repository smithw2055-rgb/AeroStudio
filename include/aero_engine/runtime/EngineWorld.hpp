#pragma once

#include "aero_engine/world/SceneDocument.hpp"
#include "realscript/game/GameBindings.h"
#include "realscript/game/GameScripting.h"
#include "realscript/game/GameplayMetadata.h"

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace aero_engine {

class EngineWorld {
public:
    // Pure /GR- static runtime hooks invoked by script bindings
    static void ScriptHookLog(std::string message);
    static double ScriptHookGetDeltaTime() noexcept;
    static bool ScriptHookIsActionPressed(const std::string& action) noexcept;
    static bool ScriptHookTranslateEntity(std::int64_t docEntityId, double dx, double dy, double dz);
    static bool ScriptHookSetEntityPosition(std::int64_t docEntityId, double x, double y, double z);
    static double ScriptHookGetEntityPositionX(std::int64_t docEntityId) noexcept;
    static double ScriptHookGetEntityPositionY(std::int64_t docEntityId) noexcept;
    static double ScriptHookGetEntityPositionZ(std::int64_t docEntityId) noexcept;

    EngineWorld() = default;
    ~EngineWorld() noexcept;
    EngineWorld(const EngineWorld&) = delete;
    EngineWorld& operator=(const EngineWorld&) = delete;

    bool InitializeFromProgram(
        const realscript::game::GameProgram& program,
        const SceneDocument& sceneDoc,
        realscript::game::SceneExecutionMode mode,
        const PrefabResolverFn& resolver = nullptr,
        std::string* outError = nullptr);

    void Shutdown() noexcept;

    void StepPlayFrame(double deltaTime);
    void SyncFromRestoredSnapshot();

    // Executes [ExecuteInEditMode] tool callbacks with a strict per-frame instruction budget
    bool StepEditorTools(
        double deltaTime,
        const realscript::game::ScriptMetadataRegistry& metadata,
        std::uint64_t instructionBudget,
        std::string* outBudgetTrapError = nullptr);

    [[nodiscard]] realscript::game::SceneHotReloadReport HotReloadScripts(
        const realscript::game::GameProgram& newProgram,
        const realscript::game::ScriptMetadataRegistry* metadata = nullptr);

    bool SetLiveScriptProperty(
        std::uint64_t documentEntityId,
        const std::string& canonicalTypeName,
        const std::string& memberName,
        const ScenePropertyValue& value);

    [[nodiscard]] bool ReadLiveScriptProperty(
        std::uint64_t documentEntityId,
        const std::string& canonicalTypeName,
        const std::string& memberName,
        ScenePropertyValue& outValue) const;

    bool SetLiveTransformProperty(
        std::uint64_t documentEntityId,
        std::string_view propSubPath,
        const ScenePropertyValue& value);

    void SetInputAction(const std::string& action, bool pressed);
    [[nodiscard]] bool IsInputActionPressed(const std::string& action) const noexcept;

    [[nodiscard]] realscript::game::SceneEntityId LookupRuntimeEntity(std::uint64_t documentEntityId) const noexcept;
    [[nodiscard]] const std::vector<FlattenedEntity>& LiveEntities() const noexcept { return liveEntities_; }
    [[nodiscard]] realscript::game::SceneScriptRuntime* SceneRuntime() noexcept { return sceneRuntime_.get(); }
    [[nodiscard]] const realscript::game::SceneScriptRuntime* SceneRuntime() const noexcept { return sceneRuntime_.get(); }
    [[nodiscard]] realscript::game::ScriptRuntime* ScriptVm() noexcept { return scriptRuntime_.get(); }
    [[nodiscard]] const std::vector<std::string>& ConsoleLogs() const noexcept { return consoleLogs_; }
    void AppendConsoleLog(std::string msg) { consoleLogs_.push_back(std::move(msg)); }

    [[nodiscard]] static realscript::runtime::Value ToRuntimeValue(const ScenePropertyValue& prop);
    [[nodiscard]] static ScenePropertyValue FromRuntimeValue(const realscript::runtime::Value& val);

private:
    void SyncRuntimeTransformsToLiveEntities();

    double lastDeltaTime_ = 0.016;
    std::unique_ptr<realscript::game::ScriptRuntime> scriptRuntime_;
    std::unique_ptr<realscript::game::SceneScriptRuntime> sceneRuntime_;
    std::vector<FlattenedEntity> liveEntities_;
    std::unordered_map<std::uint64_t, realscript::game::SceneEntityId> docOrFlatIdToRuntime_;
    std::unordered_map<realscript::game::SceneEntityId, std::size_t> runtimeToLiveIndex_;
    std::vector<std::string> consoleLogs_;
};

// Inline in caller's translation unit so std::function / std::shared_ptr inside HostApi
// always matches the caller's RTTI configuration on MSVC.
inline void RegisterEngineScriptBindings(realscript::game::GameApi& api) {
    api.function("Aero.Engine", "Log", [](std::string message) {
        EngineWorld::ScriptHookLog(std::move(message));
    });
    api.function("Aero.Engine", "GetDeltaTime", []() -> double {
        return EngineWorld::ScriptHookGetDeltaTime();
    });
    api.function("Aero.Engine", "IsActionPressed", [](std::string action) -> bool {
        return EngineWorld::ScriptHookIsActionPressed(action);
    });
    api.function("Aero.Engine", "TranslateEntity", [](std::int64_t docEntityId, double dx, double dy, double dz) -> bool {
        return EngineWorld::ScriptHookTranslateEntity(docEntityId, dx, dy, dz);
    });
    api.function("Aero.Engine", "SetEntityPosition", [](std::int64_t docEntityId, double x, double y, double z) -> bool {
        return EngineWorld::ScriptHookSetEntityPosition(docEntityId, x, y, z);
    });
    api.function("Aero.Engine", "GetEntityPositionX", [](std::int64_t docEntityId) -> double {
        return EngineWorld::ScriptHookGetEntityPositionX(docEntityId);
    });
    api.function("Aero.Engine", "GetEntityPositionY", [](std::int64_t docEntityId) -> double {
        return EngineWorld::ScriptHookGetEntityPositionY(docEntityId);
    });
    api.function("Aero.Engine", "GetEntityPositionZ", [](std::int64_t docEntityId) -> double {
        return EngineWorld::ScriptHookGetEntityPositionZ(docEntityId);
    });
}

} // namespace aero_engine
