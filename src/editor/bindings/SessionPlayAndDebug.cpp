#include "SessionInternal.hpp"
#include "aero_studio/lang/EngineScriptSdkManifest.hpp"

#include <cstdio>

namespace aero_studio {

using namespace detail;

void StudioWorkbenchSession::SyncProfilerToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const ProfilerStatsSummary stats = profiler_.ComputeStatsSummary(60u);
    char aggBuf[275]{};
    std::snprintf(
        aggBuf,
        sizeof(aggBuf),
        "\nLast 60 steps: avg %.2f ms | p95 %.2f | max %.2f | >16.6 ms: %zu | tail max %.2f",
        stats.avgTotalCpuMs,
        stats.p95TotalCpuMs,
        stats.maxTotalCpuMs,
        stats.spikeCountOver16_6Ms,
        stats.maxFrameRemainderMs);

    const std::uint32_t hostPid = HasExternalRuntimeConnected() ? externalRuntimeBridge_->ChildProcessId() : 0u;
    const auto now = std::chrono::steady_clock::now();
    if (now - lastProfilerMemorySampleAt_ >= std::chrono::seconds(1) || hostPid != profilerHostMemoryPid_) {
        lastProfilerMemorySampleAt_ = now;
        profilerHostMemoryPid_ = hostPid;
        studioMemorySample_ = bridge::QueryCurrentProcessMemoryUsage();
        hostMemorySample_ = hostPid != 0u ? externalRuntimeBridge_->QueryChildProcessMemoryUsage() : std::nullopt;
    }
    const auto formatMemory = [](const std::optional<bridge::ProcessMemoryUsage>& usage) {
        if (!usage) return std::string("n/a");
        constexpr double mib = 1024.0 * 1024.0;
        char buf[96]{};
        std::snprintf(buf, sizeof(buf), "%.1f / %.1f MiB",
            static_cast<double>(usage->privateBytes) / mib, static_cast<double>(usage->workingSetBytes) / mib);
        return std::string(buf);
    };
    std::string remoteLine = "\nPIE poll peaks (ms):";
    if (stats.remoteHierarchyPollCount != 0u) {
        char buf[224]{};
        std::snprintf(buf, sizeof(buf), " hierarchy %.2f (%zu polls: %zu full, %zu unchanged, %zu B; RPC %.2f, parse %.2f, apply %.2f)",
            stats.maxRemoteHierarchyMs, stats.remoteHierarchyPollCount, stats.remoteHierarchyFullCount,
            stats.remoteHierarchyUnchangedCount, stats.remoteHierarchyResponseBytes,
            stats.maxRemoteHierarchyRpcMs, stats.maxRemoteHierarchyParseMs, stats.maxRemoteHierarchyApplyMs);
        remoteLine += buf;
    } else {
        remoteLine += " hierarchy n/a";
    }
    if (stats.remoteInspectorPollCount != 0u) {
        char buf[96]{};
        std::snprintf(buf, sizeof(buf), " | inspector %.2f (%zu polls)",
            stats.maxRemoteInspectorMs, stats.remoteInspectorPollCount);
        remoteLine += buf;
    } else {
        remoteLine += " | inspector n/a";
    }

    const std::string rhiLabel = HasExternalRuntimeConnected()
        ? ("External:" + externalRuntimeBridge_->RemoteRhiBackend())
        : std::string(appHost_.ActiveBackendName());

    const std::string summary =
        profiler_.FormatSummaryReport() +
        std::string(aggBuf) + remoteLine +
        "\nMemory (private / working set): Studio " + formatMemory(studioMemorySample_) +
        " | Host " + formatMemory(hostMemorySample_) +
        "\nSnapshots: " + std::to_string(profiler_.SnapshotCount()) +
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
             aero::UnifiedValue{aero::FloatValue{static_cast<float>(s.cpuUiRenderMs)}},
             aero::UnifiedValue{aero::FloatValue{static_cast<float>(s.frameRemainderMs)}}});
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
    auto sources = GatherProjectScriptsAndGraphs();
    if (sources.empty()) return;
    cachedDebugApi_ = std::make_unique<realscript::game::GameApi>(
        realscript::game::createIsolatedHeap(),
        std::make_shared<realscript::runtime::NativeHandleRegistry>());
    RegisterEngineScriptSdkStubs(*cachedDebugApi_);
    PrependBehaviorSdkIfMissing(sources);
    realscript::game::GameScriptCompiler compiler(*cachedDebugApi_);
    const auto res = compiler.compile(sources);
    if (res.succeeded() && res.program.program()) {
        cachedDebugProgram_ = res.program.program();
        debugger_.BindProgram(cachedDebugProgram_, cachedDebugApi_->heap());
    }
}

void StudioWorkbenchSession::AttachDebuggerToActiveRuntime() {
    lastBpStopFrame_ = ~0ull;
    debugger_.SetBlockOnStop(false);
    debugger_.SetStopDecisionCallback(
        [this](const DebugStopSnapshot& snap, ScriptDebuggerSession& sess) -> realscript::debug::ResumeMode {
            if (snap.reason == realscript::debug::StopReason::Breakpoint &&
                ActiveRuntimeBridge().State() == bridge::RuntimeSessionState::Paused &&
                lastBpStopFrame_ == frameCounter_ &&
                !snap.callStack.empty() &&
                snap.callStack.front().sourcePath == activeDebugSourcePath_ &&
                snap.callStack.front().line1Based == activeDebugExecutionLine_) {
                return realscript::debug::ResumeMode::Continue;
            }
            if (snap.reason == realscript::debug::StopReason::Breakpoint) {
                lastBpStopFrame_ = frameCounter_;
            }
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
    const auto bps = debugger_.BreakpointsForFile(ToUtf8GenericStr(activeScriptPath_));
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
            ToUtf8GenericStr(activeScriptPath_) == activeDebugSourcePath_ ||
            activeDebugSourcePath_.find(ToUtf8GenericStr(activeScriptPath_.filename())) != std::string::npos) {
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
