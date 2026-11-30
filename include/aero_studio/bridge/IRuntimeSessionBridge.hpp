#pragma once

#include "aero/app/AeroAppHost.hpp"
#include "aero_studio/bridge/ISchemaInspector.hpp"
#include "aero_studio/bridge/IViewportSurfaceBridge.hpp"
#include "realscript/compiler/Compilation.h"
#include "realscript/game/GameBindings.h"
#include "realscript/game/GameScriptCompiler.h"
#include "realscript/game/GameScripting.h"
#include "realscript/game/GameplayMetadata.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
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

    virtual void SendPointerEvent(const ViewportInputEvent& ev) { (void)ev; }
    virtual void SendInputAction(std::string_view action, bool pressed) { (void)action; (void)pressed; }
    virtual void SendInputKey(std::uint16_t aeroKeyCode, bool pressed) { (void)aeroKeyCode; (void)pressed; }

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
};

// Built-in pure UI + RealScript interactive Play Mode sandbox (User Decision A3).
// Compiles & runs the active project's XAML + .rs scripts in an isolated AeroAppHost,
// publishes frames to "viewport://game_main", forwards pointer/key events so buttons,
// bindings, and Storyboards run live inside AeroStudio, and supports live HotReload + DAP debugging!
class StandaloneUiPreviewRunner final : public IRuntimeSessionBridge, public IViewportSurfaceBridge {
public:
    StandaloneUiPreviewRunner(
        std::filesystem::path studioRootDir,
        std::filesystem::path stdlibDllPath);
    ~StandaloneUiPreviewRunner() override;

    void SetProjectContext(
        std::filesystem::path projectRoot,
        std::string entryXamlRelPath,
        std::string activeXamlText);
    void SetPreviewResolution(std::uint32_t width, std::uint32_t height);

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
    void SendInputKey(std::uint16_t aeroKeyCode, bool pressed) override;

    [[nodiscard]] IViewportSurfaceBridge* PreviewViewportBridge() noexcept override { return this; }
    [[nodiscard]] std::vector<RuntimeLogItem> DrainLogs() override;
    [[nodiscard]] std::string AmbientScriptStubs() const override;
    [[nodiscard]] const std::vector<std::string>& AvailableScriptTypes() const override { return discoveredScriptTypes_; }
    [[nodiscard]] std::optional<realscript::game::InspectorTypeSchema> GetScriptInspectorSchema(
        std::string_view canonicalTypeName) const override;
    bool AttachDebugger(ScriptDebuggerSession& debugger) override;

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
    bool RebuildSandboxUi(std::string* outError = nullptr);
    void RenderSandboxFrame();

    std::filesystem::path studioRootDir_;
    std::filesystem::path stdlibDllPath_;
    std::filesystem::path projectRoot_;
    std::string entryXamlRelPath_ = "ui/MainHud.xaml";
    std::string activeXamlText_;

    RuntimeSessionState state_ = RuntimeSessionState::Stopped;
    std::uint32_t width_ = 800u;
    std::uint32_t height_ = 450u;
    bool visible_ = true;
    std::uint64_t frameRevision_ = 0u;
    std::uint64_t publishedRevision_ = 0u;
    std::uint64_t interactionCount_ = 0u;
    std::vector<std::uint8_t> latestRgba_;

    std::unique_ptr<aero::AeroAppHost> sandboxHost_;
    std::shared_ptr<realscript::compiler::CompilerSession> compilerSession_;
    std::unique_ptr<realscript::game::GameApi> scriptApi_;
    std::unique_ptr<realscript::game::GameScriptCompiler> scriptCompiler_;
    realscript::game::GameProgram compiledProgram_;
    realscript::game::ScriptMetadataRegistry metadata_;
    std::unique_ptr<realscript::game::ScriptRuntime> scriptVm_;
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
    [[nodiscard]] const std::string& RemoteEngineName() const noexcept { return remoteEngineName_; }
    [[nodiscard]] const std::string& RemoteRhiBackend() const noexcept { return remoteRhiBackend_; }
    [[nodiscard]] bool HasZeroCopyDxgiShare() const noexcept { return sharedD3dSrv_ != nullptr; }

    // Forward master-DOM scene mutations to Slave Engine World
    bool SyncLoadScene(std::string_view sceneRelOrText, bool isRawText = false);
    bool SyncPatchProperty(std::uint64_t entityId, std::string_view propPath, std::string_view value);

    // IRuntimeSessionBridge
    [[nodiscard]] RuntimeRunMode RunMode() const noexcept override { return runMode_; }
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
    bool BeginAssetDrag(std::string_view assetGuid, std::string_view assetPath, std::string_view ext) override;
    bool UpdateAssetDrag(float normX, float normY, bool snapEnabled, float gridStep) override;
    std::uint64_t CommitAssetDrop() override;
    void CancelAssetDrag() override;

private:
    std::string SendRpcRequest(std::string_view jsonLine);
    void ReleaseSharedD3dResources() noexcept;
    bool TryOpenSharedD3dTexture(std::uintptr_t rawSharedHandle);

    RuntimeRunMode runMode_ = RuntimeRunMode::LaunchExternalHost;
    RuntimeSessionState state_ = RuntimeSessionState::Stopped;
    bool connected_ = false;
    bool visible_ = true;
    std::uint64_t nextRpcId_ = 1u;

    void* pipeHandle_ = nullptr;
    void* childProcessHandle_ = nullptr;
    void* hostD3dDevice_ = nullptr;
    std::uintptr_t openedSharedHandle_ = 0u;
    void* sharedD3dTex_ = nullptr;
    void* sharedD3dSrv_ = nullptr;

    std::uint32_t width_ = 640u;
    std::uint32_t height_ = 360u;
    float lastNormX_ = 0.5f;
    float lastNormY_ = 0.5f;
    int heldButtons_ = 0;

    std::string remoteEngineName_;
    std::string remoteRhiBackend_;
    std::string remoteAmbientStubs_;
    std::vector<RuntimeLogItem> pendingLogs_;
    std::vector<std::string> emptyTypes_;
};

} // namespace aero_studio::bridge
