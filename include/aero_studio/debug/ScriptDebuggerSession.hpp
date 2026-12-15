#pragma once

#include "realscript/debug/DapServer.h"
#include "realscript/debug/Debugger.h"
#include "realscript/game/GameScripting.h"
#include "realscript/tooling/LspServer.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace aero_studio {

struct BreakpointEntry {
    std::string filePath;
    std::size_t line1Based = 1;
    std::string condition;
    bool enabled = true;
    bool verified = false;
    std::uint32_t controllerBreakpointId = 0;
};

struct LocalVariable {
    std::string name;
    std::string valueText;
    std::string typeName;
    bool isArgument = false;
};

struct CallStackFrame {
    std::uint32_t frameId = 1;
    std::string functionName;
    std::string sourcePath;
    std::size_t line1Based = 1;
    std::size_t column1Based = 1;
    std::vector<LocalVariable> arguments;
    std::vector<LocalVariable> locals;
};

struct DebugStopSnapshot {
    realscript::debug::StopReason reason = realscript::debug::StopReason::Breakpoint;
    std::uint32_t breakpointId = 0;
    std::string exceptionId;
    std::string exceptionDescription;
    std::vector<CallStackFrame> callStack;
};

// Integrated RealScript Debugger + Embedded DAP TCP Server + In-Process LSP JSON-RPC Bridge
class ScriptDebuggerSession {
public:
    using StopDecisionCallback = std::function<realscript::debug::ResumeMode(const DebugStopSnapshot&, ScriptDebuggerSession&)>;
    using StopObserverCallback = std::function<void(const DebugStopSnapshot&)>;

    ScriptDebuggerSession();
    ~ScriptDebuggerSession();

    ScriptDebuggerSession(const ScriptDebuggerSession&) = delete;
    ScriptDebuggerSession& operator=(const ScriptDebuggerSession&) = delete;

    // Breakpoint management (1-based line numbers; synced automatically to attached DebugController)
    bool ToggleBreakpoint(const std::string& path, std::size_t line1Based);
    void SetConditionalBreakpoint(const std::string& path, std::size_t line1Based, std::string condition);
    bool RemoveBreakpoint(const std::string& path, std::size_t line1Based);
    void ClearAllBreakpoints();
    [[nodiscard]] std::vector<BreakpointEntry> BreakpointsForFile(const std::string& path) const;
    [[nodiscard]] std::vector<BreakpointEntry> AllBreakpoints() const;

    // Runtime & Program attachment
    void AttachToScriptRuntime(realscript::game::ScriptRuntime& rt);
    void DetachFromScriptRuntime();
    std::shared_ptr<realscript::debug::DebugController> AttachToUiProgram(
        std::shared_ptr<const realscript::runtime::ProgramImage> program,
        std::shared_ptr<realscript::runtime::ManagedHeap> heap,
        std::function<std::optional<realscript::debug::ResumeMode>()> suspendAtStop);
    void DetachFromUiProgram();
    [[nodiscard]] realscript::debug::ResumeMode PendingUiResumeMode() const;
    void BindProgram(
        std::shared_ptr<const realscript::runtime::ProgramImage> program,
        std::shared_ptr<realscript::runtime::ManagedHeap> heap = {});

    // Stop notifications:
    // - SetStopDecisionCallback: synchronous inspection hook returning ResumeMode (great for headless / non-blocking UI loops)
    // - SetStopObserverCallback + SetBlockOnStop(true): blocks script execution until Continue/StepOver/StepInto/StepOut
    void SetStopDecisionCallback(StopDecisionCallback callback);
    void SetStopObserverCallback(StopObserverCallback callback);
    void SetBlockOnStop(bool enabled) noexcept;
    void SetStopOnEntry(bool enabled);

    // Stepping & Pause controls
    void Continue();
    void StepOver();
    void StepInto();
    void StepOut();
    void Pause();

    [[nodiscard]] bool WaitForPaused(std::chrono::milliseconds timeout) const;
    [[nodiscard]] bool IsPaused() const noexcept;
    [[nodiscard]] std::optional<DebugStopSnapshot> CurrentStop() const;
    [[nodiscard]] std::vector<CallStackFrame> CallStack() const;
    [[nodiscard]] std::vector<LocalVariable> LocalsForFrame(std::uint32_t frameId = 1) const;

    [[nodiscard]] std::optional<std::string> EvaluateWatch(
        const std::string& expr,
        std::uint32_t frameId = 1,
        std::string* outError = nullptr) const;

    // Optional dedicated DebugSession launcher for out-of-band script function runs
    bool LaunchWithDebugSession(
        const std::string& qualifiedFunction,
        std::vector<realscript::runtime::Value> arguments = {},
        bool stopOnEntry = false);
    [[nodiscard]] std::shared_ptr<realscript::debug::DebugSession> ManagedDebugSession() const noexcept;
    [[nodiscard]] std::shared_ptr<realscript::debug::DebugController> Controller() const noexcept;

    // One-click external IDE bridge: Embedded DAP TCP server
    bool StartDapServer(
        std::uint16_t port = 0,
        const std::string& bindAddr = "127.0.0.1",
        std::string* outError = nullptr);
    void StopDapServer() noexcept;
    [[nodiscard]] bool IsDapServerRunning() const noexcept;
    [[nodiscard]] std::uint16_t DapBoundPort() const noexcept;
    [[nodiscard]] std::string DapBoundAddress() const;

    // In-process LSP JSON-RPC bridge backed by realscript::tooling::LspServer + LanguageService
    std::string HandleLspJsonRpc(
        const std::string& reqJson,
        std::vector<std::string>* outNotifications = nullptr);
    [[nodiscard]] realscript::tooling::LspServer& Lsp() noexcept { return lspServer_; }
    [[nodiscard]] realscript::tooling::LanguageService& LanguageService() noexcept { return lspServer_.service(); }

private:
    static std::string NormalizePathKey(const std::string& path);
    static std::string FormatRuntimeValue(
        const realscript::runtime::Value& val,
        const realscript::runtime::ManagedHeap* heap);
    static std::string PrimitiveTypeName(realscript::semantic::PrimitiveType t) noexcept;

    DebugStopSnapshot ConvertStop(
        const realscript::debug::DebugStop& stop,
        const realscript::runtime::ManagedHeap* heap) const;
    void SyncBreakpointsToControllerLocked(
        realscript::debug::DebugController& ctrl,
        bool updateMetadata = true);
    realscript::debug::ResumeMode OnControllerStop(
        const realscript::debug::DebugStop& stop, bool fromUi = false);
    void ResumeWithMode(realscript::debug::ResumeMode mode);

    mutable std::mutex mutex_;
    mutable std::condition_variable pauseCv_;
    std::condition_variable resumeCv_;

    std::shared_ptr<realscript::debug::DebugController> controller_;
    std::shared_ptr<realscript::debug::DebugController> uiController_;
    std::shared_ptr<realscript::runtime::ManagedHeap> uiHeap_;
    std::function<std::optional<realscript::debug::ResumeMode>()> suspendUiAtStop_;
    bool lastStopFromUi_ = false;
    std::shared_ptr<realscript::debug::DebugSession> managedSession_;
    realscript::game::ScriptRuntime* attachedRuntime_ = nullptr;
    std::shared_ptr<const realscript::runtime::ProgramImage> boundProgram_;
    std::shared_ptr<realscript::runtime::ManagedHeap> boundHeap_;

    std::unordered_map<std::string, std::vector<BreakpointEntry>> breakpointsByFile_;
    StopDecisionCallback stopDecisionCb_;
    StopObserverCallback stopObserverCb_;
    bool blockOnStop_ = false;
    bool paused_ = false;
    bool resumePending_ = false;
    realscript::debug::ResumeMode pendingResumeMode_ = realscript::debug::ResumeMode::Continue;
    std::optional<DebugStopSnapshot> currentStop_;

    std::unique_ptr<realscript::debug::EmbeddedDapServer> dapServer_;
    mutable std::mutex lspMutex_;
    realscript::tooling::LspServer lspServer_;
};

} // namespace aero_studio
