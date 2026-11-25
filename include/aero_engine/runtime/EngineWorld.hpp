#pragma once

#include "aero_engine/audio/AudioEngine.hpp"
#include "aero_engine/physics/DeterministicPhysics.hpp"
#include "aero_engine/world/SceneDocument.hpp"
#include "realscript/game/GameBindings.h"
#include "realscript/game/GameScripting.h"
#include "realscript/game/GameplayMetadata.h"

#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace aero_engine {

namespace InputKey {
inline constexpr std::uint32_t None = 0u;
inline constexpr std::uint32_t Tab = 9u;
inline constexpr std::uint32_t Enter = 13u;
inline constexpr std::uint32_t Shift = 16u;
inline constexpr std::uint32_t Ctrl = 17u;
inline constexpr std::uint32_t Alt = 18u;
inline constexpr std::uint32_t Escape = 27u;
inline constexpr std::uint32_t Space = 32u;
inline constexpr std::uint32_t Left = 37u;
inline constexpr std::uint32_t Up = 38u;
inline constexpr std::uint32_t Right = 39u;
inline constexpr std::uint32_t Down = 40u;
inline constexpr std::uint32_t D0 = '0';
inline constexpr std::uint32_t D1 = '1';
inline constexpr std::uint32_t D2 = '2';
inline constexpr std::uint32_t D3 = '3';
inline constexpr std::uint32_t D4 = '4';
inline constexpr std::uint32_t D5 = '5';
inline constexpr std::uint32_t D6 = '6';
inline constexpr std::uint32_t D7 = '7';
inline constexpr std::uint32_t D8 = '8';
inline constexpr std::uint32_t D9 = '9';
inline constexpr std::uint32_t A = 'A';
inline constexpr std::uint32_t D = 'D';
inline constexpr std::uint32_t E = 'E';
inline constexpr std::uint32_t F = 'F';
inline constexpr std::uint32_t Q = 'Q';
inline constexpr std::uint32_t R = 'R';
inline constexpr std::uint32_t S = 'S';
inline constexpr std::uint32_t W = 'W';
} // namespace InputKey

struct InputAxis2DBinding {
    std::uint32_t negX = 0u;
    std::uint32_t posX = 0u;
    std::uint32_t negY = 0u;
    std::uint32_t posY = 0u;
};

class InputMap {
public:
    InputMap();

    void ResetDefaultBindings();
    void ClearState() noexcept;

    void BindKey(const std::string& action, std::uint32_t keyCode);
    bool UnbindKey(const std::string& action, std::uint32_t keyCode);
    void ClearActionBindings(const std::string& action);

    void BindAxis2D(
        const std::string& axisName,
        std::uint32_t negX,
        std::uint32_t posX,
        std::uint32_t negY,
        std::uint32_t posY);
    void ClearAxis2DBindings(const std::string& axisName);

    void FeedKeyState(std::uint32_t keyCode, bool down);
    void SetActionOverride(const std::string& action, bool pressed);
    void SetAxis2DOverride(const std::string& axisName, PhysicsVec2 value);
    void ClearAxis2DOverride(const std::string& axisName);

    void AdvanceFrame();

    [[nodiscard]] bool IsKeyDown(std::uint32_t keyCode) const noexcept;
    [[nodiscard]] bool IsActionPressed(const std::string& action) const noexcept;
    [[nodiscard]] bool IsActionJustPressed(const std::string& action) const noexcept;
    [[nodiscard]] bool IsActionJustReleased(const std::string& action) const noexcept;
    [[nodiscard]] PhysicsVec2 GetAxis2D(const std::string& axisName) const noexcept;

    void SyncToSceneRuntime(realscript::game::SceneScriptRuntime& sceneRt) const;

    // Converts AeroGUI2 aero::KeyCode integer value to InputKey code
    [[nodiscard]] static std::uint32_t FromAeroKeyCode(std::uint16_t aeroKeyCode) noexcept;
    [[nodiscard]] static std::uint32_t NormalizeKeyCode(std::uint32_t keyCode) noexcept;

private:
    std::map<std::string, std::vector<std::uint32_t>> actionKeyBindings_;
    std::map<std::string, std::vector<InputAxis2DBinding>> axisBindings_;
    std::unordered_map<std::uint32_t, bool> keyStates_;
    std::map<std::string, bool> manualActionStates_;
    std::map<std::string, PhysicsVec2> manualAxisStates_;
    std::map<std::string, bool> previousActionStates_;
};

enum class EngineLogLevel : std::uint8_t {
    Info = 0,
    Warning = 1,
    Error = 2,
};

struct EngineLogEntry {
    EngineLogLevel level = EngineLogLevel::Info;
    std::uint64_t frame = 0u;
    std::string message;
};

struct AudioSourceBinding {
    std::string clipPath;
    float volume = 1.0f;
    float pitch = 1.0f;
    float maxDistance = 25.0f;
    bool loop = false;
    bool spatial3D = true;
    bool playOnStart = false;
    AudioBus bus = AudioBus::SFX;
    AudioVoiceId activeVoice = 0u;
};

class EngineWorld {
public:
    // Pure /GR- static runtime hooks invoked by script bindings (zero std::function in /GR- .cpp!)
    // --- Existing 8 backwards-compatible hooks ---
    static void ScriptHookLog(std::string message);
    static double ScriptHookGetDeltaTime() noexcept;
    static bool ScriptHookIsActionPressed(const std::string& action) noexcept;
    static bool ScriptHookTranslateEntity(std::int64_t docEntityId, double dx, double dy, double dz);
    static bool ScriptHookSetEntityPosition(std::int64_t docEntityId, double x, double y, double z);
    static double ScriptHookGetEntityPositionX(std::int64_t docEntityId) noexcept;
    static double ScriptHookGetEntityPositionY(std::int64_t docEntityId) noexcept;
    static double ScriptHookGetEntityPositionZ(std::int64_t docEntityId) noexcept;

    // --- Entities & Hierarchy ---
    static std::int64_t ScriptHookSpawnEntity(std::string name);
    static bool ScriptHookDestroyEntity(std::int64_t id);
    static bool ScriptHookIsEntityAlive(std::int64_t id) noexcept;
    static std::int64_t ScriptHookFindEntityByName(const std::string& name) noexcept;
    static std::int64_t ScriptHookFindEntityByUniqueName(const std::string& uniqueName) noexcept;
    static bool ScriptHookSetEntityActive(std::int64_t id, bool active);
    static bool ScriptHookIsEntityActive(std::int64_t id) noexcept;
    static bool ScriptHookSetParent(std::int64_t childId, std::int64_t parentId);
    static std::int64_t ScriptHookGetParent(std::int64_t id) noexcept;
    static bool ScriptHookAddToGroup(std::int64_t id, const std::string& group);
    static bool ScriptHookIsInGroup(std::int64_t id, const std::string& group) noexcept;
    static std::int32_t ScriptHookGetGroupCount(const std::string& group) noexcept;

    // --- Transform ---
    static double ScriptHookGetEntityRotationY(std::int64_t id) noexcept;
    static bool ScriptHookSetEntityRotation(std::int64_t id, double rx, double ry, double rz);
    static bool ScriptHookSetEntityScale(std::int64_t id, double sx, double sy, double sz);

    // --- Physics & Raycast ---
    static bool ScriptHookSetVelocity2D(std::int64_t id, double vx, double vy) noexcept;
    static double ScriptHookGetVelocity2DX(std::int64_t id) noexcept;
    static double ScriptHookGetVelocity2DY(std::int64_t id) noexcept;
    static bool ScriptHookAddImpulse2D(std::int64_t id, double ix, double iy) noexcept;
    static bool ScriptHookSetVelocity3D(std::int64_t id, double vx, double vy, double vz) noexcept;
    static double ScriptHookGetVelocity3DX(std::int64_t id) noexcept;
    static double ScriptHookGetVelocity3DY(std::int64_t id) noexcept;
    static double ScriptHookGetVelocity3DZ(std::int64_t id) noexcept;
    static bool ScriptHookAddImpulse3D(std::int64_t id, double ix, double iy, double iz) noexcept;
    static std::int64_t ScriptHookRaycast2DHitEntity(double ox, double oy, double dx, double dy, double maxDist) noexcept;
    static std::int64_t ScriptHookRaycast3DHitEntity(double ox, double oy, double oz, double dx, double dy, double dz, double maxDist) noexcept;

    // --- Input & Signals ---
    static bool ScriptHookIsActionJustPressed(const std::string& action) noexcept;
    static bool ScriptHookIsActionJustReleased(const std::string& action) noexcept;
    static double ScriptHookGetAxis2DX(const std::string& axis) noexcept;
    static double ScriptHookGetAxis2DY(const std::string& axis) noexcept;
    static bool ScriptHookEmitSignal(std::int64_t entityId, const std::string& signalName);
    static bool ScriptHookConnectSignal(
        std::int64_t srcId,
        const std::string& srcComp,
        const std::string& signalName,
        std::int64_t dstId,
        const std::string& dstComp,
        const std::string& dstMethod);

    // --- Audio ---
    static std::int64_t ScriptHookPlayAudio(const std::string& clipPath, double volume, bool loop);
    static std::int64_t ScriptHookPlayAudio3D(const std::string& clipPath, double x, double y, double z, double volume, double maxDist);
    static bool ScriptHookStopAudio(std::int64_t voiceId);
    static bool ScriptHookSetBusVolume(const std::string& busName, double volume) noexcept;

    // --- Utilities ---
    static void ScriptHookLogWarning(std::string message);
    static void ScriptHookLogError(std::string message);
    static double ScriptHookGetElapsedTime() noexcept;
    static bool ScriptHookSaveSlot(const std::string& key, const std::string& val);
    static std::string ScriptHookLoadSlot(const std::string& key);

    EngineWorld();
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

    // Component & Signal Registration Hooks (ready for SceneDocument component wiring)
    bool RegisterRigidBody2D(
        std::uint64_t entityId,
        const RigidBodySpec2D& spec,
        bool useEntityTransform = true);
    bool RegisterRigidBody3D(
        std::uint64_t entityId,
        const RigidBodySpec3D& spec,
        bool useEntityTransform = true);
    bool RegisterAudioSource(
        std::uint64_t entityId,
        const AudioSourceBinding& spec);
    bool ConnectSceneSignal(
        std::uint64_t srcEntityId,
        const std::string& srcComp,
        const std::string& signalName,
        std::uint64_t dstEntityId,
        const std::string& dstComp,
        const std::string& dstMethod);
    std::size_t EmitSceneSignal(
        std::uint64_t srcEntityId,
        const std::string& signalName);

    // InputMap & Input Actions
    void BindInputKey(const std::string& action, std::uint32_t keyCode);
    void FeedKeyState(std::uint32_t keyCode, bool down);
    void SetInputAction(const std::string& action, bool pressed);
    void SetInputAxis2D(const std::string& axisName, double x, double y);
    [[nodiscard]] bool IsInputActionPressed(const std::string& action) const noexcept;
    [[nodiscard]] bool IsInputActionJustPressed(const std::string& action) const noexcept;
    [[nodiscard]] bool IsInputActionJustReleased(const std::string& action) const noexcept;
    [[nodiscard]] PhysicsVec2 GetInputAxis2D(const std::string& axisName) const noexcept;
    [[nodiscard]] InputMap& Input() noexcept { return inputMap_; }
    [[nodiscard]] const InputMap& Input() const noexcept { return inputMap_; }

    // Physics & Audio Subsystems
    [[nodiscard]] DeterministicPhysicsWorld& Physics() noexcept { return physicsWorld_; }
    [[nodiscard]] const DeterministicPhysicsWorld& Physics() const noexcept { return physicsWorld_; }
    [[nodiscard]] AudioEngine& Audio() noexcept { return audioEngine_; }
    [[nodiscard]] const AudioEngine& Audio() const noexcept { return audioEngine_; }

    void SetMaxPhysicsSubStep(double maxSubStepSeconds) noexcept {
        fixedPhysicsMaxSubStep_ = maxSubStepSeconds > 1e-4 ? maxSubStepSeconds : (1.0 / 60.0);
    }
    [[nodiscard]] std::vector<std::uint8_t> CapturePhysicsState() const { return physicsWorld_.CaptureState(); }
    bool RestorePhysicsState(const std::vector<std::uint8_t>& bytes);
    [[nodiscard]] std::uint64_t PhysicsStateHash() const noexcept { return physicsWorld_.StateHash(); }

    // Spatial Queries resolving canonical EngineWorld entity IDs
    [[nodiscard]] std::optional<PhysicsRaycastHit2D> Raycast2D(
        PhysicsVec2 origin,
        PhysicsVec2 direction,
        double maxDistance,
        std::uint32_t layerMask = 0xFFFFFFFFu) const;
    [[nodiscard]] std::optional<PhysicsRaycastHit3D> Raycast3D(
        PhysicsVec3 origin,
        PhysicsVec3 direction,
        double maxDistance,
        std::uint32_t layerMask = 0xFFFFFFFFu) const;

    // Save/Load Slots
    bool SaveSlot(const std::string& key, const std::string& value);
    [[nodiscard]] std::string LoadSlot(const std::string& key) const;

    // Entity Lookup & Timing
    [[nodiscard]] realscript::game::SceneEntityId LookupRuntimeEntity(std::uint64_t documentEntityId) const noexcept;
    [[nodiscard]] std::uint64_t ExternalIdForRuntime(realscript::game::SceneEntityId runtimeEntityId) const noexcept;
    [[nodiscard]] std::uint64_t NormalizeEntityId(std::uint64_t anyEntityId) const noexcept;
    [[nodiscard]] std::uint64_t FindEntityByUniqueName(std::string_view uniqueName) const noexcept;
    [[nodiscard]] const std::vector<FlattenedEntity>& LiveEntities() const noexcept { return liveEntities_; }
    [[nodiscard]] realscript::game::SceneScriptRuntime* SceneRuntime() noexcept { return sceneRuntime_.get(); }
    [[nodiscard]] const realscript::game::SceneScriptRuntime* SceneRuntime() const noexcept { return sceneRuntime_.get(); }
    [[nodiscard]] realscript::game::ScriptRuntime* ScriptVm() noexcept { return scriptRuntime_.get(); }
    [[nodiscard]] double ElapsedTime() const noexcept { return elapsedTime_; }
    [[nodiscard]] std::uint64_t FrameCount() const noexcept { return frameCount_; }

    // Console & Structured Logs (backwards-compatible ConsoleLogs() + structured EngineLogEntry)
    [[nodiscard]] const std::vector<std::string>& ConsoleLogs() const noexcept { return consoleLogs_; }
    [[nodiscard]] const std::vector<EngineLogEntry>& StructuredLogs() const noexcept { return structuredLogs_; }
    void AppendConsoleLog(std::string msg, EngineLogLevel level = EngineLogLevel::Info);
    void ClearConsoleLogs() noexcept {
        consoleLogs_.clear();
        structuredLogs_.clear();
    }

    [[nodiscard]] static realscript::runtime::Value ToRuntimeValue(const ScenePropertyValue& prop);
    [[nodiscard]] static ScenePropertyValue FromRuntimeValue(const realscript::runtime::Value& val);

private:
    void SyncPhysicsPositionsToSceneRuntime();
    void SyncRuntimeTransformsToLiveEntities();
    void SyncAudioSourcesAndListener();
    void DispatchSolidPhysicsCallbacks();

    double lastDeltaTime_ = 0.016;
    double elapsedTime_ = 0.0;
    std::uint64_t frameCount_ = 0u;
    double fixedPhysicsMaxSubStep_ = 1.0 / 60.0;

    std::unique_ptr<realscript::game::ScriptRuntime> scriptRuntime_;
    std::unique_ptr<realscript::game::SceneScriptRuntime> sceneRuntime_;
    DeterministicPhysicsWorld physicsWorld_;
    AudioEngine audioEngine_;
    InputMap inputMap_;

    std::vector<FlattenedEntity> liveEntities_;
    std::unordered_map<std::uint64_t, realscript::game::SceneEntityId> docOrFlatIdToRuntime_;
    std::unordered_map<realscript::game::SceneEntityId, std::uint64_t> runtimeToExternalId_;
    std::unordered_map<realscript::game::SceneEntityId, std::size_t> runtimeToLiveIndex_;
    std::unordered_map<std::string, std::uint64_t> uniqueNameToExternalId_;
    std::unordered_set<std::uint64_t> pendingDestroyedExternalIds_;
    std::uint64_t nextExternalEntityId_ = 1u;

    struct DynamicSignalConnection {
        std::uint64_t srcEntityId = 0u;
        std::string srcComp;
        std::string signalName;
        std::uint64_t dstEntityId = 0u;
        std::string dstComp;
        std::string dstMethod;
    };

    std::unordered_map<std::uint64_t, AudioSourceBinding> audioSources_;
    std::uint64_t audioListenerEntityId_ = 0u;
    std::vector<DynamicSignalConnection> dynamicSignals_;
    std::unordered_map<std::string, std::string> saveSlots_;
    std::set<std::pair<std::uint64_t, std::uint64_t>> prevSolidContacts2D_;
    std::set<std::pair<std::uint64_t, std::uint64_t>> prevSolidContacts3D_;

    std::vector<std::string> consoleLogs_;
    std::vector<EngineLogEntry> structuredLogs_;
};

// Inline in caller's translation unit so std::function / std::shared_ptr inside HostApi
// always matches the caller's RTTI configuration on MSVC (/GR vs /GR-).
inline void RegisterEngineScriptBindings(realscript::game::GameApi& api) {
    // --- Existing 8 Backwards-Compatible Bindings ---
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

    // --- Entities & Hierarchy ---
    api.function("Aero.Engine", "SpawnEntity", [](std::string name) -> std::int64_t {
        return EngineWorld::ScriptHookSpawnEntity(std::move(name));
    });
    api.function("Aero.Engine", "DestroyEntity", [](std::int64_t id) -> bool {
        return EngineWorld::ScriptHookDestroyEntity(id);
    });
    api.function("Aero.Engine", "IsEntityAlive", [](std::int64_t id) -> bool {
        return EngineWorld::ScriptHookIsEntityAlive(id);
    });
    api.function("Aero.Engine", "FindEntityByName", [](std::string name) -> std::int64_t {
        return EngineWorld::ScriptHookFindEntityByName(name);
    });
    api.function("Aero.Engine", "FindEntityByUniqueName", [](std::string uniqueName) -> std::int64_t {
        return EngineWorld::ScriptHookFindEntityByUniqueName(uniqueName);
    });
    api.function("Aero.Engine", "SetEntityActive", [](std::int64_t id, bool active) -> bool {
        return EngineWorld::ScriptHookSetEntityActive(id, active);
    });
    api.function("Aero.Engine", "IsEntityActive", [](std::int64_t id) -> bool {
        return EngineWorld::ScriptHookIsEntityActive(id);
    });
    api.function("Aero.Engine", "SetParent", [](std::int64_t childId, std::int64_t parentId) -> bool {
        return EngineWorld::ScriptHookSetParent(childId, parentId);
    });
    api.function("Aero.Engine", "GetParent", [](std::int64_t id) -> std::int64_t {
        return EngineWorld::ScriptHookGetParent(id);
    });
    api.function("Aero.Engine", "AddToGroup", [](std::int64_t id, std::string group) -> bool {
        return EngineWorld::ScriptHookAddToGroup(id, group);
    });
    api.function("Aero.Engine", "IsInGroup", [](std::int64_t id, std::string group) -> bool {
        return EngineWorld::ScriptHookIsInGroup(id, group);
    });
    api.function("Aero.Engine", "GetGroupCount", [](std::string group) -> std::int32_t {
        return EngineWorld::ScriptHookGetGroupCount(group);
    });

    // --- Transform ---
    api.function("Aero.Engine", "GetEntityRotationY", [](std::int64_t id) -> double {
        return EngineWorld::ScriptHookGetEntityRotationY(id);
    });
    api.function("Aero.Engine", "SetEntityRotation", [](std::int64_t id, double rx, double ry, double rz) -> bool {
        return EngineWorld::ScriptHookSetEntityRotation(id, rx, ry, rz);
    });
    api.function("Aero.Engine", "SetEntityScale", [](std::int64_t id, double sx, double sy, double sz) -> bool {
        return EngineWorld::ScriptHookSetEntityScale(id, sx, sy, sz);
    });

    // --- Physics & Raycast ---
    api.function("Aero.Engine", "SetVelocity2D", [](std::int64_t id, double vx, double vy) -> bool {
        return EngineWorld::ScriptHookSetVelocity2D(id, vx, vy);
    });
    api.function("Aero.Engine", "GetVelocity2DX", [](std::int64_t id) -> double {
        return EngineWorld::ScriptHookGetVelocity2DX(id);
    });
    api.function("Aero.Engine", "GetVelocity2DY", [](std::int64_t id) -> double {
        return EngineWorld::ScriptHookGetVelocity2DY(id);
    });
    api.function("Aero.Engine", "AddImpulse2D", [](std::int64_t id, double ix, double iy) -> bool {
        return EngineWorld::ScriptHookAddImpulse2D(id, ix, iy);
    });
    api.function("Aero.Engine", "SetVelocity3D", [](std::int64_t id, double vx, double vy, double vz) -> bool {
        return EngineWorld::ScriptHookSetVelocity3D(id, vx, vy, vz);
    });
    api.function("Aero.Engine", "GetVelocity3DX", [](std::int64_t id) -> double {
        return EngineWorld::ScriptHookGetVelocity3DX(id);
    });
    api.function("Aero.Engine", "GetVelocity3DY", [](std::int64_t id) -> double {
        return EngineWorld::ScriptHookGetVelocity3DY(id);
    });
    api.function("Aero.Engine", "GetVelocity3DZ", [](std::int64_t id) -> double {
        return EngineWorld::ScriptHookGetVelocity3DZ(id);
    });
    api.function("Aero.Engine", "AddImpulse3D", [](std::int64_t id, double ix, double iy, double iz) -> bool {
        return EngineWorld::ScriptHookAddImpulse3D(id, ix, iy, iz);
    });
    api.function("Aero.Engine", "Raycast2DHitEntity", [](double ox, double oy, double dx, double dy, double maxDist) -> std::int64_t {
        return EngineWorld::ScriptHookRaycast2DHitEntity(ox, oy, dx, dy, maxDist);
    });
    api.function("Aero.Engine", "Raycast3DHitEntity", [](double ox, double oy, double oz, double dx, double dy, double dz, double maxDist) -> std::int64_t {
        return EngineWorld::ScriptHookRaycast3DHitEntity(ox, oy, oz, dx, dy, dz, maxDist);
    });

    // --- Input & Signals ---
    api.function("Aero.Engine", "IsActionJustPressed", [](std::string action) -> bool {
        return EngineWorld::ScriptHookIsActionJustPressed(action);
    });
    api.function("Aero.Engine", "IsActionJustReleased", [](std::string action) -> bool {
        return EngineWorld::ScriptHookIsActionJustReleased(action);
    });
    api.function("Aero.Engine", "GetAxis2DX", [](std::string axis) -> double {
        return EngineWorld::ScriptHookGetAxis2DX(axis);
    });
    api.function("Aero.Engine", "GetAxis2DY", [](std::string axis) -> double {
        return EngineWorld::ScriptHookGetAxis2DY(axis);
    });
    api.function("Aero.Engine", "EmitSignal", [](std::int64_t entityId, std::string signalName) -> bool {
        return EngineWorld::ScriptHookEmitSignal(entityId, signalName);
    });
    api.function("Aero.Engine", "ConnectSignal", [](std::int64_t srcId, std::string srcComp, std::string signalName, std::int64_t dstId, std::string dstComp, std::string dstMethod) -> bool {
        return EngineWorld::ScriptHookConnectSignal(srcId, srcComp, signalName, dstId, dstComp, dstMethod);
    });

    // --- Audio ---
    api.function("Aero.Engine", "PlayAudio", [](std::string clipPath, double volume, bool loop) -> std::int64_t {
        return EngineWorld::ScriptHookPlayAudio(clipPath, volume, loop);
    });
    api.function("Aero.Engine", "PlayAudio3D", [](std::string clipPath, double x, double y, double z, double volume, double maxDist) -> std::int64_t {
        return EngineWorld::ScriptHookPlayAudio3D(clipPath, x, y, z, volume, maxDist);
    });
    api.function("Aero.Engine", "StopAudio", [](std::int64_t voiceId) -> bool {
        return EngineWorld::ScriptHookStopAudio(voiceId);
    });
    api.function("Aero.Engine", "SetBusVolume", [](std::string busName, double volume) -> bool {
        return EngineWorld::ScriptHookSetBusVolume(busName, volume);
    });

    // --- Utilities ---
    api.function("Aero.Engine", "LogWarning", [](std::string message) {
        EngineWorld::ScriptHookLogWarning(std::move(message));
    });
    api.function("Aero.Engine", "LogError", [](std::string message) {
        EngineWorld::ScriptHookLogError(std::move(message));
    });
    api.function("Aero.Engine", "GetElapsedTime", []() -> double {
        return EngineWorld::ScriptHookGetElapsedTime();
    });
    api.function("Aero.Engine", "SaveSlot", [](std::string key, std::string val) -> bool {
        return EngineWorld::ScriptHookSaveSlot(key, val);
    });
    api.function("Aero.Engine", "LoadSlot", [](std::string key) -> std::string {
        return EngineWorld::ScriptHookLoadSlot(key);
    });
}

} // namespace aero_engine
