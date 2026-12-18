#pragma once

#include "aero/app/AeroAppHost.hpp"
#include "aero_engine/runtime/HudGamepad.hpp"
#include "aero_studio/bridge/ISchemaInspector.hpp"
#include "aero_studio/bridge/IViewportSurfaceBridge.hpp"
#include "aero_studio/bridge/SharedMemoryProtocol.hpp"
#include "realscript/compiler/Compilation.h"
#include "realscript/game/GameBindings.h"
#include "realscript/game/GameScriptCompiler.h"
#include "realscript/game/GameScripting.h"
#include "realscript/game/GameplayMetadata.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace aero_studio {
class ScriptDebuggerSession;
}

namespace aero_studio::bridge {

enum class RuntimeRunMode : std::uint8_t {
    StandaloneUiRunner = 0, // Built-in pure AeroGUI2 + RealScript UI interactive sandbox
    LaunchExternalHost = 1, // Spawns external engine executable from .aeroproj over Named Pipe IPC
    AttachToProcess = 2,    // Attaches to an already-running external engine Named Pipe / TCP DAP
};

enum class RuntimeSessionState : std::uint8_t {
    Stopped = 0,
    Running = 1,
    Paused = 2,
};

struct RuntimeReloadStats {
    bool succeeded = false;
    double compileAndReloadMs = 0.0;
    std::size_t updatedInstances = 0;
    std::size_t addedDefaultMembers = 0;
    std::vector<std::string> diagnostics;
};

struct RuntimeLogItem {
    int severity = 0; // 0=Info, 1=Warn, 2=Error
    std::string message;
};

enum class LiveSceneTreeResult { Unavailable, Full, Unchanged };

struct LiveSceneTreeTimings {
    double rpcMs = 0.0;
    double parseMs = 0.0;
    std::size_t responseBytes = 0u;
};

struct ProcessMemoryUsage {
    std::uint64_t privateBytes = 0u;
    std::uint64_t workingSetBytes = 0u;
};

[[nodiscard]] std::optional<ProcessMemoryUsage> QueryCurrentProcessMemoryUsage() noexcept;

struct LiveRuntimeEntityNode {
    std::uint64_t id = 0u;
    std::uint64_t parentId = 0u;
    std::string name;
    std::string uniqueName;
    bool active = true;
    bool locked = false;
    bool isPrefab = false;
    bool isRuntimeSpawned = false;
    std::vector<std::string> attachedCardIds;
    bool operator==(const LiveRuntimeEntityNode& other) const {
        return id == other.id && parentId == other.parentId && name == other.name &&
            uniqueName == other.uniqueName && active == other.active && locked == other.locked &&
            isPrefab == other.isPrefab && isRuntimeSpawned == other.isRuntimeSpawned &&
            attachedCardIds == other.attachedCardIds;
    }
};

// A native visual instance is not its authored XAML name or a scene entity.
struct LiveXamlVisualNode {
    aero::VisualNodeId id{};
    int depth = 0;
    std::string name;
    std::string kind;
    bool hitTestVisible = false;
    float width = 0.0f;
    float height = 0.0f;
    int sourceLine = 0;
    int sourceColumn = 0;
    std::string runtimeSummary;
};

// Viewport-normalized drawing data and current native focus, for a read-only
// Studio adorner. A zero world means the sandbox cannot be inspected.
struct LiveXamlFocusGraph {
    std::uint64_t world = 0;
    std::string nodes;
    std::string links;
    std::string current;
    // Direction status: dash = no proven edge, A = authored/unresolved,
    // B = wired but blocked by native flags, R = wired/eligible.
    std::string directions;
    bool limited = false;
};

struct LiveRuntimeInspectData {
    std::uint64_t entityId = 0u;
    std::string name;
    bool active = true;
    bool isRuntimeSpawned = false;
    float position[3]{0.0f, 0.0f, 0.0f};
    float rotationDeg[3]{0.0f, 0.0f, 0.0f};
    float scale[3]{1.0f, 1.0f, 1.0f};
    std::vector<std::tuple<std::string, std::string, std::string>> scriptFields; // (card, name, inlineVal)
};

class IRuntimeSessionBridge {
public:
    virtual ~IRuntimeSessionBridge() = default;

    [[nodiscard]] virtual RuntimeRunMode RunMode() const noexcept = 0;
    [[nodiscard]] virtual RuntimeSessionState State() const noexcept = 0;
    [[nodiscard]] virtual bool IsRunning() const noexcept { return State() != RuntimeSessionState::Stopped; }
    [[nodiscard]] virtual bool IsPaused() const noexcept { return State() == RuntimeSessionState::Paused; }

    virtual bool Start(std::string* outError = nullptr) = 0;
    virtual void Pause(bool paused) = 0;
    virtual void StepSingleFrame(float dtSeconds = 1.0f / 60.0f) = 0;
    virtual void Stop(bool keepChanges = false) = 0;
    virtual void Tick(float dtSeconds) = 0;

    virtual RuntimeReloadStats HotReloadScripts(
        const std::vector<realscript::compiler::SourceFile>& scriptSources) = 0;
    virtual bool HotReloadXaml(
        std::string_view assetRelPath,
        std::string_view xamlText,
        std::string* outError = nullptr) = 0;

    void PollHudGamepads(bool active);
    virtual void SendGamepadButton(std::uint32_t, aero::GamepadButton, bool) {}
    virtual void SendPointerEvent(const ViewportInputEvent& ev) { (void)ev; }
    virtual void SendInputAction(std::string_view action, bool pressed) { (void)action; (void)pressed; }
    virtual void SendInputKey(std::uint16_t aeroKeyCode, bool pressed, std::uint8_t modifiers = 0u) {
        (void)aeroKeyCode; (void)pressed; (void)modifiers;
    }

    [[nodiscard]] virtual IViewportSurfaceBridge* PreviewViewportBridge() noexcept { return nullptr; }
    [[nodiscard]] virtual std::vector<RuntimeLogItem> DrainLogs() = 0;
    [[nodiscard]] virtual std::string AmbientScriptStubs() const { return {}; }
    [[nodiscard]] virtual const std::vector<std::string>& AvailableScriptTypes() const = 0;
    [[nodiscard]] virtual std::optional<realscript::game::InspectorTypeSchema> GetScriptInspectorSchema(
        std::string_view canonicalTypeName) const = 0;

    virtual bool AttachDebugger(ScriptDebuggerSession& debugger) {
        (void)debugger;
        return false;
    }
protected:
    aero_bridge::HudGamepadEdges hudGamepads_;
};

// Built-in pure UI + RealScript interactive Play Mode sandbox (User Decision A3).
// Compiles & runs the active project's XAML + .rs scripts in an isolated AeroAppHost,
// publishes frames to "viewport://game_main", forwards pointer/key events so buttons,
// bindings, and Storyboards run live inside AeroStudio, and supports live HotReload + DAP debugging!
class StandaloneUiPreviewRunner final : public IRuntimeSessionBridge, public IViewportSurfaceBridge {
public:
    struct SceneScriptAttachment {
        std::uint64_t entityId = 0u;
        std::string entityName;
        bool active = true;
        std::string scriptType;
        std::vector<std::pair<std::string, std::string>> props;
    };

    StandaloneUiPreviewRunner(
        std::filesystem::path studioRootDir,
        std::filesystem::path stdlibDllPath);
    ~StandaloneUiPreviewRunner() override;

    void SetProjectContext(
        std::filesystem::path projectRoot,
        std::string entryXamlRelPath,
        std::string activeXamlText);
    void SetSceneScriptAttachments(std::vector<SceneScriptAttachment> attachments);
    void PrewarmActiveXaml();
    void SetPreviewResolution(std::uint32_t width, std::uint32_t height);
    void SetPreviewResolutionEx(std::uint32_t logicalWidth, std::uint32_t logicalHeight, float dpiScale);
    void SetPreferGpuBackend(bool preferGpu) noexcept {
        previewRenderBackend_ = preferGpu ? aero::RequestedBackend::D3D11 : aero::RequestedBackend::Software;
    }

    // IRuntimeSessionBridge
    [[nodiscard]] RuntimeRunMode RunMode() const noexcept override { return RuntimeRunMode::StandaloneUiRunner; }
    [[nodiscard]] RuntimeSessionState State() const noexcept override { return state_; }
    bool Start(std::string* outError = nullptr) override;
    void Pause(bool paused) override;
    void StepSingleFrame(float dtSeconds = 1.0f / 60.0f) override;
    void Stop(bool keepChanges = false) override;
    void Tick(float dtSeconds) override;

    RuntimeReloadStats HotReloadScripts(
        const std::vector<realscript::compiler::SourceFile>& scriptSources) override;
    bool HotReloadXaml(
        std::string_view assetRelPath,
        std::string_view xamlText,
        std::string* outError = nullptr) override;

    void SendPointerEvent(const ViewportInputEvent& ev) override;
    void SendInputAction(std::string_view action, bool pressed) override;
    void SendGamepadButton(std::uint32_t index, aero::GamepadButton button, bool down) override;
    void SendInputKey(std::uint16_t aeroKeyCode, bool pressed, std::uint8_t modifiers = 0u) override;

    [[nodiscard]] IViewportSurfaceBridge* PreviewViewportBridge() noexcept override { return this; }
    [[nodiscard]] std::vector<RuntimeLogItem> DrainLogs() override;
    [[nodiscard]] std::string AmbientScriptStubs() const override;
    [[nodiscard]] const std::vector<std::string>& AvailableScriptTypes() const override { return discoveredScriptTypes_; }
    [[nodiscard]] std::optional<realscript::game::InspectorTypeSchema> GetScriptInspectorSchema(
        std::string_view canonicalTypeName) const override;
    bool AttachDebugger(ScriptDebuggerSession& debugger) override;

    // Standalone-only. The external runtime SPI has no XAML visual identity.
    [[nodiscard]] std::uint64_t LiveXamlWorldId() const noexcept;
    [[nodiscard]] LiveXamlFocusGraph SnapshotXamlFocusGraph() const;
    [[nodiscard]] std::vector<LiveXamlVisualNode> SnapshotLiveXaml(std::size_t precisionLimit = 320) const;
    [[nodiscard]] std::optional<LiveXamlVisualNode> InspectLiveXaml(
        std::uint64_t world, aero::VisualNodeId id) const;
    [[nodiscard]] std::optional<LiveXamlVisualNode> PickLiveXaml(
        std::uint64_t world, float normX, float normY);
    [[nodiscard]] const std::string& MountedXamlPath() const noexcept { return mountedXamlPath_; }
    [[nodiscard]] const std::string& MountedXamlText() const noexcept { return mountedXamlText_; }

    // Access to isolated sandbox host & script VM for tests / snapshots
    [[nodiscard]] aero::AeroAppHost* SandboxUiHost() noexcept { return sandboxHost_.get(); }
    [[nodiscard]] realscript::game::ScriptRuntime* SandboxScriptVm() noexcept { return scriptVm_.get(); }
    [[nodiscard]] const realscript::game::GameProgram& CompiledProgram() const noexcept { return compiledProgram_; }
    [[nodiscard]] std::uint64_t InteractionCount() const noexcept { return interactionCount_; }

    // IViewportSurfaceBridge ("viewport://game_main")
    [[nodiscard]] std::string_view ChannelUri() const noexcept override { return "viewport://game_main"; }
    void OnViewportVisibilityChanged(bool visible) override { visible_ = visible; }
    void OnViewportResized(const ViewportResizeDesc& desc) override;
    void OnViewportInput(const ViewportInputEvent& ev) override { SendPointerEvent(ev); }
    bool PollFrameOutput(ViewportFrameOutput& outFrame) override;

private:
    enum class LiveVmPropKind : std::uint8_t {
        Float = 0,
        Int = 1,
        Bool = 2,
        String = 3,
    };
    struct LiveVmPropDesc {
        std::string name;
        LiveVmPropKind kind = LiveVmPropKind::String;
        std::string defaultLiteral;
    };

    bool BuildSandboxCompileInput(
        aero::AeroV3CompileInput& outInput,
        std::string& outEffectiveXaml,
        std::string& outCacheKey,
        std::string* outAuthoredXaml = nullptr) const;
    [[nodiscard]] aero::Point SandboxPointer(float normX, float normY) const noexcept;
    void IndexMountedXamlSource();
    bool RebuildSandboxUi(std::string* outError = nullptr);
    bool AttachSandboxUiDebugger();
    void ExecuteSandboxFrame(std::function<void()> operation);
    void ResumeSandboxFrame(bool terminate = false);
    [[nodiscard]] bool IsSandboxFrameSuspended() const noexcept;
    struct DebugFrame;
    void RebuildSceneScriptRuntime();
    bool SyncLiveVmToSandboxUi();
    void RenderSandboxFrame();
    bool CaptureSandboxRgba();

    std::filesystem::path studioRootDir_;
    std::filesystem::path stdlibDllPath_;
    std::filesystem::path projectRoot_;
    std::string entryXamlRelPath_ = "ui/MainHud.xaml";
    std::string activeXamlText_;

    RuntimeSessionState state_ = RuntimeSessionState::Stopped;
    std::uint32_t logicalWidth_ = 800u;
    std::uint32_t logicalHeight_ = 450u;
    float dpiScale_ = 1.0f;
    std::uint32_t width_ = 800u;
    std::uint32_t height_ = 450u;
    bool visible_ = true;
    aero::RequestedBackend previewRenderBackend_ = aero::RequestedBackend::Software;
    // Borrowed handles, owned exclusively by sandboxHost_'s Win32 OpenGL context.
    void* previewGlDc_ = nullptr;
    void* previewGlContext_ = nullptr;
    bool previewTracedNativeReadback_ = false;
    std::uint64_t frameRevision_ = 0u;
    std::uint64_t publishedRevision_ = 0u;
    std::uint64_t interactionCount_ = 0u;
    std::uint32_t pendingFrameCaptures_ = 0u;
    std::vector<std::uint8_t> latestRgba_;

    mutable bool hasLiveVmBridge_ = false;
    mutable std::string preferredVmClassShortName_;
    mutable std::vector<LiveVmPropDesc> discoveredVmProps_;
    std::vector<std::pair<std::uint64_t, std::string>> trackedVmComponents_;
    std::unordered_map<std::string, std::string> lastSyncedVmValues_;

    struct LiveXamlOrigin {
        aero::VisualNodeId id{};
        aero::ObjectRef owner{};
        int line = 0;
        int column = 0;
        std::string tabIndex;
        std::array<bool, 4> authoredXYFocus{};
    };
    std::string mountedXamlPath_;
    std::string mountedXamlText_;
    std::vector<LiveXamlOrigin> liveXamlOrigins_;
    std::unique_ptr<aero::AeroAppHost> sandboxHost_;
    ScriptDebuggerSession* debuggerSession_ = nullptr;
    std::shared_ptr<realscript::debug::DebugController> uiDebugController_;
    std::unique_ptr<DebugFrame> debugFrame_;
    struct DeferredPreviewSize {
        std::uint32_t width, height;
        float dpiScale;
    };
    std::optional<DeferredPreviewSize> deferredPreviewSize_;
    std::string cachedProgramKey_;
    std::shared_ptr<const aero::ProgramImage> cachedProgramImage_;
    std::string cachedRootClassName_;
    std::shared_ptr<realscript::compiler::CompilerSession> compilerSession_;
    std::unique_ptr<realscript::game::GameApi> scriptApi_;
    std::unique_ptr<realscript::game::GameScriptCompiler> scriptCompiler_;
    realscript::game::GameProgram compiledProgram_;
    realscript::game::ScriptMetadataRegistry metadata_;
    std::unique_ptr<realscript::game::ScriptRuntime> scriptVm_;
    std::unique_ptr<realscript::game::SceneScriptRuntime> sceneScriptRt_;
    std::vector<SceneScriptAttachment> sceneScriptAttachments_;
    bool sceneScriptsStarted_ = false;
    std::vector<realscript::compiler::SourceFile> latestScripts_;
    std::vector<std::string> discoveredScriptTypes_;
    std::vector<RuntimeLogItem> pendingLogs_;
};

// Cross-process Named Pipe JSON-RPC + Zero-Copy DXGI Shared Texture Bridge to External Engine Hosts
// (e.g. C:/Projects/AeroEngine/build/Release/aero_runtime_host.exe or custom C++/Unreal/Unity hosts).
class ExternalProcessRuntimeBridge final : public IRuntimeSessionBridge, public IViewportSurfaceBridge {
public:
    ExternalProcessRuntimeBridge();
    ~ExternalProcessRuntimeBridge() override;

    bool LaunchHostProcess(
        const std::filesystem::path& hostExe,
        const std::filesystem::path& projectRoot,
        std::string_view extraArgs,
        ComponentSchemaRegistry* targetSchemaRegistry = nullptr,
        std::string* outError = nullptr);

    bool AttachToPipe(
        std::string_view pipeName,
        ComponentSchemaRegistry* targetSchemaRegistry = nullptr,
        std::string* outError = nullptr);

    void DisconnectAndTerminate() noexcept;
    [[nodiscard]] bool IsConnected() const noexcept { return connected_; }
    [[nodiscard]] bool SupportsHudKeyboard() const noexcept { return connected_ && supportsHudKeyboard_; }
    void SendGamepadButton(std::uint32_t index, aero::GamepadButton button, bool down) override;
    void SendInputKey(std::uint16_t aeroKeyCode, bool pressed, std::uint8_t modifiers = 0u) override;
    void ReleaseInputKeys();
    [[nodiscard]] const std::string& RemoteEngineName() const noexcept { return remoteEngineName_; }
    [[nodiscard]] const std::string& RemoteRhiBackend() const noexcept { return remoteRhiBackend_; }
    [[nodiscard]] bool HasZeroCopyDxgiShare() const noexcept { return sharedD3dSrv_ != nullptr; }
    [[nodiscard]] bool HasSharedMemoryRing() const noexcept { return shmChannel_.IsOpen(); }
    bool PopCursorTelemetry(std::vector<std::uint8_t>& packet) {
        aero_bridge::shm::ShmOpCode opcode{};
        while (shmChannel_.PopTelemetry(opcode, packet))
            if (opcode == aero_bridge::shm::ShmOpCode::GameCursorPixels) return true;
        return false;
    }
    [[nodiscard]] bool HasLoadedHudInPlayFrame() const noexcept {
        // AeroEngine reports a generation only after its live HUD host loads the XAML.
        // Other hosts may use the same protocol without compositing project HUDs.
        if (!connected_ || remoteEngineName_ != "AeroEngine") return false;
        const auto* header = shmChannel_.Header();
        if (!header || header->publishedFrameRev.load(std::memory_order_acquire) == 0u) return false;
        constexpr std::uint32_t playing = 1u << 0u;
        constexpr std::uint32_t ejectedCamera = 1u << 3u;
        const auto flags = header->runtimeFlags.load(std::memory_order_relaxed);
        return (flags & playing) != 0u && (flags & ejectedCamera) == 0u &&
            header->xamlReloadGeneration.load(std::memory_order_acquire) != 0u;
    }
    [[nodiscard]] std::uint32_t CrashRecoveryCount() const noexcept { return crashRecoveryCount_; }
    [[nodiscard]] std::uint32_t ChildProcessId() const noexcept { return childProcessId_; }
    [[nodiscard]] std::optional<ProcessMemoryUsage> QueryChildProcessMemoryUsage() const noexcept;
    [[nodiscard]] std::uint64_t ProcessedSharedMemoryCommands() const noexcept;

    // Daemon crash watchdog: detects terminated child host, respawns, and replays scene state
    bool CheckAndRecoverDaemon(std::string_view fallbackSceneText = {});
    [[nodiscard]] bool NeedsDaemonRecovery() const noexcept;

    enum class PlayStartResult { Pending, Started, Cancelled, Stopped, Failed };
    bool BeginPlay(std::string_view sceneText);
    bool BeginStop(bool keepChanges, std::string_view restoreSceneText);
    [[nodiscard]] bool IsStartingPlay() const noexcept { return playRequest_ != nullptr; }
    [[nodiscard]] bool IsCancellingPlay() const noexcept { return cancelPlayStart_ && IsStartingPlay(); }
    void CancelPlayStart() noexcept { cancelPlayStart_ = true; }
    PlayStartResult PollPlayStart(std::string& error);

    // Forward master-DOM scene mutations to Slave Engine World
    bool SyncLoadScene(std::string_view sceneRelOrText, bool isRawText = false);
    bool SyncPatchProperty(std::uint64_t entityId, std::string_view propPath, std::string_view value);
    bool SyncPatchBinaryField(
        std::uint64_t entityId,
        std::uint32_t componentTypeHash,
        std::uint16_t fieldOffset,
        const void* bytes,
        std::uint16_t byteSize);
    bool SyncPaintTileChunk(
        std::uint64_t entityId,
        int layerIdx,
        int chunkX,
        int chunkY,
        int chunkSize,
        const int* cells,
        std::size_t count);
    LiveSceneTreeResult EnumerateLiveSceneTree(
        std::vector<LiveRuntimeEntityNode>& outNodes, bool allowUnchanged, LiveSceneTreeTimings* timings = nullptr);
    bool EnumerateLiveSceneTree(std::vector<LiveRuntimeEntityNode>& outNodes, LiveSceneTreeTimings* timings = nullptr) {
        return EnumerateLiveSceneTree(outNodes, false, timings) == LiveSceneTreeResult::Full;
    }
    bool InspectLiveEntity(std::uint64_t entityId, LiveRuntimeInspectData& outData);
    bool SetCameraEjected(bool ejected);
    [[nodiscard]] bool IsCameraEjected() const noexcept { return cameraEjected_; }
    [[nodiscard]] std::string TakeKeptPlaySceneText();
    bool BakeNavMesh3D(std::size_t& outWalkableCells);
    bool SetNavMeshGizmos(bool enabled);
    bool SetTilemapRenderOptions(bool dimInactive, int debugOverlay);

    // IRuntimeSessionBridge
    [[nodiscard]] RuntimeRunMode RunMode() const noexcept override { return runMode_; }
    [[nodiscard]] RuntimeSessionState State() const noexcept override { return state_; }
    bool Start(std::string* outError = nullptr) override;
    void Pause(bool paused) override;
    void StepSingleFrame(float dtSeconds = 1.0f / 60.0f) override;
    void Stop(bool keepChanges = false) override;
    void Tick(float dtSeconds) override;
    void SendPointerEvent(const ViewportInputEvent& ev) override;

    RuntimeReloadStats HotReloadScripts(
        const std::vector<realscript::compiler::SourceFile>& scriptSources) override;
    bool HotReloadXaml(
        std::string_view assetRelPath,
        std::string_view xamlText,
        std::string* outError = nullptr) override;

    [[nodiscard]] IViewportSurfaceBridge* PreviewViewportBridge() noexcept override { return this; }
    [[nodiscard]] std::vector<RuntimeLogItem> DrainLogs() override;
    [[nodiscard]] std::string AmbientScriptStubs() const override { return remoteAmbientStubs_; }
    [[nodiscard]] const std::vector<std::string>& AvailableScriptTypes() const override { return emptyTypes_; }
    [[nodiscard]] std::optional<realscript::game::InspectorTypeSchema> GetScriptInspectorSchema(
        std::string_view canonicalTypeName) const override {
        (void)canonicalTypeName;
        return std::nullopt;
    }

    // IViewportSurfaceBridge ("viewport://scene_main")
    [[nodiscard]] std::string_view ChannelUri() const noexcept override { return "viewport://scene_main"; }
    void OnViewportVisibilityChanged(bool visible) override { visible_ = visible; }
    void OnViewportResized(const ViewportResizeDesc& desc) override;
    void OnViewportInput(const ViewportInputEvent& ev) override;
    bool PollFrameOutput(ViewportFrameOutput& outFrame) override;

    [[nodiscard]] std::vector<std::uint64_t> PickEntitiesInRect(int x0, int y0, int x1, int y1) override;
    void PreviewTransform(std::uint64_t nodeId, const StudioTransform3D& worldTrs) override;
    bool BeginAssetDrag(std::string_view assetGuid, std::string_view assetPath, std::string_view ext) override;
    bool UpdateAssetDrag(float normX, float normY, bool snapEnabled, float gridStep) override;
    std::uint64_t CommitAssetDrop() override;
    void CancelAssetDrag() override;

private:
    struct PipeRequest;
    enum class PlayRequestPhase { LoadScene, Play, Stop, RestoreScene };
    std::string SendRpcRequest(std::string_view jsonLine);
    void FinishStop(const std::string& response, bool keepChanges);
    void SetPlayRunning() noexcept;
    void FlushPendingViewportResize();
    void ReleaseSharedD3dResources() noexcept;
    bool TryOpenSharedD3dTexture(std::uintptr_t rawSharedHandle, std::uint64_t frameRevision);

    RuntimeRunMode runMode_ = RuntimeRunMode::LaunchExternalHost;
    RuntimeSessionState state_ = RuntimeSessionState::Stopped;
    bool connected_ = false;
    bool visible_ = true;
    std::uint64_t nextRpcId_ = 1u;
    std::uint64_t liveSceneTreeRevision_ = 0u;

    void* pipeHandle_ = nullptr;
    std::unique_ptr<PipeRequest> playRequest_;
    PlayRequestPhase playRequestPhase_ = PlayRequestPhase::Play;
    bool cancelPlayStart_ = false;
    bool keepChangesOnStop_ = false;
    std::string stopRestoreSceneText_;
    bool pendingViewportResize_ = false;
    void* childProcessHandle_ = nullptr;
    void* hostD3dDevice_ = nullptr;
    std::uintptr_t openedSharedHandle_ = 0u;
    void* sharedD3dTex_ = nullptr;
    void* sharedD3dSrv_ = nullptr;
    void* sharedD3dMutex_ = nullptr;
    void* sharedD3dSnapshotTex_ = nullptr;
    void* retiredD3dSnapshotSrv_ = nullptr;
    std::uint64_t sharedD3dSnapshotRevision_ = 0u;

    std::uint32_t width_ = 640u;
    std::uint32_t height_ = 360u;
    float lastNormX_ = 0.5f;
    float lastNormY_ = 0.5f;
    float lastPieNormX_ = 0.5f;
    float lastPieNormY_ = 0.5f;
    bool hasLastPiePos_ = false;
    int heldButtons_ = 0;

    bool supportsHudKeyboard_ = false;
    bool supportsHudGamepad_ = false;
    std::string remoteEngineName_;
    std::string remoteRhiBackend_;
    std::string remoteAmbientStubs_;
    std::vector<RuntimeLogItem> pendingLogs_;
    std::vector<std::string> emptyTypes_;

    aero_bridge::shm::ShmChannel shmChannel_;
    std::filesystem::path launchedHostExe_;
    std::filesystem::path launchedProjectRoot_;
    std::string launchedExtraArgs_;
    ComponentSchemaRegistry* launchedSchemaRegistry_ = nullptr;
    std::string lastLoadedSceneArg_;
    bool lastLoadedSceneWasRawText_ = false;
    std::uint32_t crashRecoveryCount_ = 0u;
    std::uint32_t childProcessId_ = 0u;
    bool cameraEjected_ = false;
    std::string keptPlaySceneText_;
    std::string pipeReadBuffer_;
};

} // namespace aero_studio::bridge
