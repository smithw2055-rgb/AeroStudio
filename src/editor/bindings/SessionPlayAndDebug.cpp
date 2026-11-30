#include "SessionInternal.hpp"

#include <cstdio>

namespace aero_studio {

using namespace detail;

void StudioWorkbenchSession::SyncProfilerToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const ProfilerStatsSummary stats = profiler_.ComputeStatsSummary(60u);
    char aggBuf[220]{};
    std::snprintf(
        aggBuf,
        sizeof(aggBuf),
        " | Avg %.2fms | P95 %.2fms | Max %.2fms | Spikes(>16.6ms): %zu",
        stats.avgTotalCpuMs,
        stats.p95TotalCpuMs,
        stats.maxTotalCpuMs,
        stats.spikeCountOver16_6Ms);

    const std::string rhiLabel = HasExternalRuntimeConnected()
        ? ("External:" + externalRuntimeBridge_->RemoteRhiBackend())
        : std::string(appHost_.ActiveBackendName());

    const std::string summary =
        profiler_.FormatSummaryReport() +
        std::string(aggBuf) +
        " | Snapshots: " + std::to_string(profiler_.SnapshotCount()) +
        " | Index: " + std::to_string(currentRewindSnapshotIndex_) +
        " | Baseline A: #" + std::to_string(diffBaselineSnapshotIndex_) +
        " | RHI: " + rhiLabel;
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetProfilerState",
        {aero::UnifiedValue{aero::StringValue{std::string_view{summary}}},
         aero::UnifiedValue{static_cast<std::int64_t>(profiler_.SnapshotCount())},
         aero::UnifiedValue{static_cast<std::int64_t>(currentRewindSnapshotIndex_)}});

    const auto hist = profiler_.GetFrameTimeHistory(60u);
    (void)appHost_.InvokeScriptMethod(rootObj, "HostBeginProfilerChart");
    for (const auto& s : hist) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddProfilerSample",
            {aero::UnifiedValue{aero::FloatValue{static_cast<float>(s.cpuSimMs)}},
             aero::UnifiedValue{aero::FloatValue{static_cast<float>(s.cpuWorldRenderMs)}},
             aero::UnifiedValue{aero::FloatValue{static_cast<float>(s.cpuUiRenderMs)}}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitProfilerChart");
}

void StudioWorkbenchSession::RefreshDebugProgramBinding() {
    if (uiPreviewRunner_ && uiPreviewRunner_->SandboxScriptVm()) {
        debugger_.BindProgram(
            uiPreviewRunner_->SandboxScriptVm()->program(),
            uiPreviewRunner_->SandboxScriptVm()->heap());
        return;
    }
    if (uiPreviewRunner_ && uiPreviewRunner_->CompiledProgram().valid()) {
        debugger_.BindProgram(
            uiPreviewRunner_->CompiledProgram().program(),
            uiPreviewRunner_->CompiledProgram().heap());
        return;
    }
    const auto sources = GatherProjectScriptsAndGraphs();
    if (sources.empty()) return;
    cachedDebugApi_ = std::make_unique<realscript::game::GameApi>(
        realscript::game::createIsolatedHeap(),
        std::make_shared<realscript::runtime::NativeHandleRegistry>());
    cachedDebugApi_->function("Aero.Runtime", "Log", [](std::string) {});
    cachedDebugApi_->function("Aero.Runtime", "LogWarning", [](std::string) {});
    cachedDebugApi_->function("Aero.Runtime", "LogError", [](std::string) {});
    cachedDebugApi_->function("Aero.Engine", "Log", [](std::string) {});
    cachedDebugApi_->function("Aero.Engine", "LogWarning", [](std::string) {});
    cachedDebugApi_->function("Aero.Engine", "LogError", [](std::string) {});
    cachedDebugApi_->function("Aero.Engine", "GetDeltaTime", []() -> double { return 1.0 / 60.0; });
    cachedDebugApi_->function("Aero.Engine", "IsActionPressed", [](std::string) -> bool { return false; });
    cachedDebugApi_->function("Aero.Engine", "TranslateEntity", [](std::int64_t, double, double, double) -> bool { return true; });
    cachedDebugApi_->function("Aero.Engine", "SetEntityPosition", [](std::int64_t, double, double, double) -> bool { return true; });
    realscript::game::GameScriptCompiler compiler(*cachedDebugApi_);
    const auto res = compiler.compile(sources);
    if (res.succeeded() && res.program.program()) {
        cachedDebugProgram_ = res.program.program();
        debugger_.BindProgram(cachedDebugProgram_, cachedDebugApi_->heap());
    }
}

void StudioWorkbenchSession::AttachDebuggerToActiveRuntime() {
    debugger_.SetBlockOnStop(false);
    debugger_.SetStopDecisionCallback(
        [this](const DebugStopSnapshot& snap, ScriptDebuggerSession& sess) -> realscript::debug::ResumeMode {
            ++debuggerStopCount_;
            lastDebugCallStack_ = snap.callStack;
            lastDebugLocals_.clear();
            if (!snap.callStack.empty()) {
                const auto& top = snap.callStack.front();
                activeDebugSourcePath_ = top.sourcePath;
                activeDebugExecutionLine_ = top.line1Based;
                lastDebugLocals_ = top.arguments;
                lastDebugLocals_.insert(lastDebugLocals_.end(), top.locals.begin(), top.locals.end());
                if (!lastWatchExpression_.empty()) {
                    std::string evalErr;
                    if (const auto val = sess.EvaluateWatch(lastWatchExpression_, top.frameId, &evalErr)) {
                        lastWatchResult_ = *val;
                        debuggerWatchError_ = false;
                    } else if (!evalErr.empty()) {
                        lastWatchResult_ = evalErr;
                        debuggerWatchError_ = true;
                    }
                }
            }
            if (ActiveRuntimeBridge().State() == bridge::RuntimeSessionState::Running) {
                ActiveRuntimeBridge().Pause(true);
            }
            return realscript::debug::ResumeMode::Continue;
        });
    (void)ActiveRuntimeBridge().AttachDebugger(debugger_);
}

void StudioWorkbenchSession::SyncCodeBreakpointsToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid() || activeScriptPath_.empty()) return;
    const auto bps = debugger_.BreakpointsForFile(activeScriptPath_.generic_string());
    std::string csv;
    for (std::size_t i = 0; i < bps.size(); ++i) {
        if (i > 0) csv += ",";
        csv += std::to_string(bps[i].line1Based);
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetCodeBreakpoints",
        {aero::UnifiedValue{aero::StringValue{std::string_view{csv}}}});
}

void StudioWorkbenchSession::SyncDebuggerToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const auto& rt = ActiveRuntimeBridge();
    const bool isPaused = debugger_.IsPaused() || (rt.IsPaused() && activeDebugExecutionLine_ > 0u);
    const bool dapOn = debugger_.IsDapServerRunning();
    const int dapPort = static_cast<int>(debugger_.DapBoundPort());
    const auto allBps = debugger_.AllBreakpoints();

    std::string status = isPaused ? "PAUSED" : (rt.IsRunning() ? "RUNNING" : "IDLE");
    status += " | BPs: " + std::to_string(allBps.size());
    status += " | Stops: " + std::to_string(debuggerStopCount_);
    if (dapOn) {
        status += " | DAP :" + std::to_string(dapPort);
    }

    int execLineForActiveFile = 0;
    if (activeDebugExecutionLine_ > 0u) {
        if (activeScriptPath_.empty() || activeDebugSourcePath_.empty() ||
            activeScriptPath_.generic_string() == activeDebugSourcePath_ ||
            activeDebugSourcePath_.find(activeScriptPath_.filename().string()) != std::string::npos) {
            execLineForActiveFile = static_cast<int>(activeDebugExecutionLine_);
        }
    }

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetDebuggerState",
        {aero::UnifiedValue{isPaused},
         aero::UnifiedValue{dapOn},
         aero::UnifiedValue{static_cast<std::int64_t>(dapPort)},
         aero::UnifiedValue{aero::StringValue{std::string_view{status}}},
         aero::UnifiedValue{static_cast<std::int64_t>(execLineForActiveFile)}});

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearDebugCallStack");
    for (const auto& f : lastDebugCallStack_) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddDebugFrame",
            {aero::UnifiedValue{static_cast<std::int64_t>(f.frameId)},
             aero::UnifiedValue{aero::StringValue{std::string_view{f.functionName}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{f.sourcePath}}},
             aero::UnifiedValue{static_cast<std::int64_t>(f.line1Based)}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitDebugCallStack");

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearDebugLocals");
    for (const auto& loc : lastDebugLocals_) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddDebugLocal",
            {aero::UnifiedValue{aero::StringValue{std::string_view{loc.name}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{loc.typeName}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{loc.valueText}}},
             aero::UnifiedValue{loc.isArgument}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitDebugLocals");

    if (!lastWatchExpression_.empty()) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetDebugWatchResult",
            {aero::UnifiedValue{aero::StringValue{std::string_view{lastWatchExpression_}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{lastWatchResult_}}},
             aero::UnifiedValue{debuggerWatchError_}});
    }
}

} // namespace aero_studio
