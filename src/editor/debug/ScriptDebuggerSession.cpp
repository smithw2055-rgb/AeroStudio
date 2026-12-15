#include "aero_studio/debug/ScriptDebuggerSession.hpp"

#include "realscript/tooling/Json.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <utility>

namespace aero_studio {

ScriptDebuggerSession::ScriptDebuggerSession()
    : controller_(std::make_shared<realscript::debug::DebugController>()) {
    realscript::compiler::CompilationOptions opts{};
    opts.allowDefaultBuiltinPacks = true;
    lspServer_.service().setCompilationOptions(opts);
}

ScriptDebuggerSession::~ScriptDebuggerSession() {
    StopDapServer();
    DetachFromScriptRuntime();
    DetachFromUiProgram();
    if (managedSession_) {
        managedSession_->terminate();
        managedSession_->join();
        managedSession_.reset();
    }
}

std::string ScriptDebuggerSession::NormalizePathKey(const std::string& path) {
    std::string out = path;
    for (char& ch : out) {
        if (ch == '\\') ch = '/';
    }
    return out;
}

std::string ScriptDebuggerSession::PrimitiveTypeName(realscript::semantic::PrimitiveType t) noexcept {
    const char* name = realscript::semantic::primitiveTypeName(t);
    return name ? std::string(name) : std::string("value");
}

std::string ScriptDebuggerSession::FormatRuntimeValue(
    const realscript::runtime::Value& val,
    const realscript::runtime::ManagedHeap* heap) {
    if (std::holds_alternative<std::monostate>(val) ||
        std::holds_alternative<realscript::runtime::NullObject>(val) ||
        std::holds_alternative<realscript::runtime::NullString>(val) ||
        std::holds_alternative<realscript::runtime::NullArray>(val)) {
        return "null";
    }
    bool b = false;
    if (val.tryGetBool(b)) return b ? "true" : "false";
    std::int64_t i64 = 0;
    if (val.tryGetInt64(i64)) return std::to_string(i64);
    if (const auto* lv = std::get_if<realscript::runtime::LongValue>(&val)) {
        return std::to_string(lv->value);
    }
    double d = 0.0;
    if (val.tryGetDouble(d)) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.6g", d);
        return std::string(buf);
    }
    float f = 0.0f;
    if (val.tryGetFloat(f)) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.6g", static_cast<double>(f));
        return std::string(buf);
    }
    if (const auto* fx = std::get_if<realscript::runtime::FixedValue>(&val)) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%.4f", static_cast<double>(fx->raw) / 256.0);
        return std::string(buf);
    }
    if (const auto* sp = std::get_if<std::string>(&val)) {
        return "\"" + *sp + "\"";
    }
    if (const auto* sv = std::get_if<realscript::runtime::StringValue>(&val)) {
        return "\"" + sv->str() + "\"";
    }
    if (const auto* ref = std::get_if<realscript::runtime::ObjectRef>(&val)) {
        if (!ref->valid()) return "null";
        if (ref->kind == realscript::runtime::ObjectKind::String && heap) {
            if (const auto view = heap->stringView(*ref)) {
                return "\"" + std::string(*view) + "\"";
            }
        }
        return "<object#" + std::to_string(ref->slot) + ">";
    }
    return "<value>";
}

DebugStopSnapshot ScriptDebuggerSession::ConvertStop(
    const realscript::debug::DebugStop& stop,
    const realscript::runtime::ManagedHeap* heapPtr) const {
    DebugStopSnapshot snap{};
    snap.reason = stop.reason;
    snap.breakpointId = stop.breakpointId;
    snap.exceptionId = stop.exceptionId;
    snap.exceptionDescription = stop.exceptionDescription;

    snap.callStack.reserve(stop.frames.size());
    for (const auto& f : stop.frames) {
        CallStackFrame frame{};
        frame.frameId = f.id;
        frame.functionName = f.function;
        frame.sourcePath = f.sourcePath;
        frame.line1Based = f.location.start.line + 1u;
        frame.column1Based = f.location.start.column + 1u;

        for (const auto& arg : f.arguments) {
            frame.arguments.push_back(LocalVariable{
                arg.name,
                FormatRuntimeValue(arg.value, heapPtr),
                PrimitiveTypeName(arg.type),
                true,
            });
        }
        for (const auto& loc : f.locals) {
            frame.locals.push_back(LocalVariable{
                loc.name,
                FormatRuntimeValue(loc.value, heapPtr),
                PrimitiveTypeName(loc.type),
                false,
            });
        }
        snap.callStack.push_back(std::move(frame));
    }
    return snap;
}

void ScriptDebuggerSession::SyncBreakpointsToControllerLocked(
    realscript::debug::DebugController& ctrl,
    bool updateMetadata) {
    ctrl.clearBreakpoints();
    for (auto& [normPath, list] : breakpointsByFile_) {
        std::vector<realscript::debug::BreakpointSpec> specs;
        std::vector<std::size_t> enabledIndices;
        for (std::size_t i = 0; i < list.size(); ++i) {
            if (!list[i].enabled) {
                if (updateMetadata) {
                    list[i].verified = false;
                    list[i].controllerBreakpointId = 0;
                }
                continue;
            }
            const std::size_t line0 = list[i].line1Based > 0u ? (list[i].line1Based - 1u) : 0u;
            specs.push_back(realscript::debug::BreakpointSpec{{line0, 0u}, list[i].condition});
            enabledIndices.push_back(i);
        }
        if (specs.empty()) continue;

        const auto bound = ctrl.setConditionalBreakpoints(normPath, specs);
        if (!updateMetadata) continue;
        for (const auto idx : enabledIndices) {
            list[idx].verified = false;
            list[idx].controllerBreakpointId = 0;
            const std::size_t reqLine0 = list[idx].line1Based > 0u ? (list[idx].line1Based - 1u) : 0u;
            for (const auto& bp : bound) {
                if (bp.requestedLine == reqLine0 && bp.condition == list[idx].condition) {
                    list[idx].verified = bp.verified;
                    list[idx].controllerBreakpointId = bp.id;
                    break;
                }
            }
        }
    }
}

bool ScriptDebuggerSession::ToggleBreakpoint(const std::string& path, std::size_t line1Based) {
    if (path.empty() || line1Based == 0u) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    const std::string key = NormalizePathKey(path);
    auto& list = breakpointsByFile_[key];
    const auto it = std::find_if(list.begin(), list.end(), [&](const BreakpointEntry& e) {
        return e.line1Based == line1Based;
    });
    bool added = false;
    if (it != list.end()) {
        list.erase(it);
        added = false;
    } else {
        list.push_back(BreakpointEntry{key, line1Based, {}, true, false, 0u});
        std::sort(list.begin(), list.end(), [](const BreakpointEntry& a, const BreakpointEntry& b) {
            return a.line1Based < b.line1Based;
        });
        added = true;
    }
    if (controller_) {
        SyncBreakpointsToControllerLocked(*controller_, true);
    }
    if (uiController_) SyncBreakpointsToControllerLocked(*uiController_, !controller_);
    if (dapServer_ && dapServer_->controller()) {
        SyncBreakpointsToControllerLocked(*dapServer_->controller(), !controller_);
    }
    return added;
}

void ScriptDebuggerSession::SetConditionalBreakpoint(
    const std::string& path,
    std::size_t line1Based,
    std::string condition) {
    if (path.empty() || line1Based == 0u) return;
    std::lock_guard<std::mutex> lock(mutex_);
    const std::string key = NormalizePathKey(path);
    auto& list = breakpointsByFile_[key];
    const auto it = std::find_if(list.begin(), list.end(), [&](const BreakpointEntry& e) {
        return e.line1Based == line1Based;
    });
    if (it != list.end()) {
        it->condition = std::move(condition);
        it->enabled = true;
    } else {
        list.push_back(BreakpointEntry{key, line1Based, std::move(condition), true, false, 0u});
        std::sort(list.begin(), list.end(), [](const BreakpointEntry& a, const BreakpointEntry& b) {
            return a.line1Based < b.line1Based;
        });
    }
    if (controller_) {
        SyncBreakpointsToControllerLocked(*controller_, true);
    }
    if (uiController_) SyncBreakpointsToControllerLocked(*uiController_, !controller_);
    if (dapServer_ && dapServer_->controller()) {
        SyncBreakpointsToControllerLocked(*dapServer_->controller(), !controller_);
    }
}

bool ScriptDebuggerSession::RemoveBreakpoint(const std::string& path, std::size_t line1Based) {
    std::lock_guard<std::mutex> lock(mutex_);
    const std::string key = NormalizePathKey(path);
    auto mapIt = breakpointsByFile_.find(key);
    if (mapIt == breakpointsByFile_.end()) return false;
    auto& list = mapIt->second;
    const auto it = std::find_if(list.begin(), list.end(), [&](const BreakpointEntry& e) {
        return e.line1Based == line1Based;
    });
    if (it == list.end()) return false;
    list.erase(it);
    if (controller_) {
        SyncBreakpointsToControllerLocked(*controller_, true);
    }
    if (uiController_) SyncBreakpointsToControllerLocked(*uiController_, !controller_);
    if (dapServer_ && dapServer_->controller()) {
        SyncBreakpointsToControllerLocked(*dapServer_->controller(), !controller_);
    }
    return true;
}

void ScriptDebuggerSession::ClearAllBreakpoints() {
    std::lock_guard<std::mutex> lock(mutex_);
    breakpointsByFile_.clear();
    if (controller_) {
        controller_->clearBreakpoints();
    }
    if (uiController_) uiController_->clearBreakpoints();
    if (dapServer_ && dapServer_->controller()) {
        dapServer_->controller()->clearBreakpoints();
    }
}

std::vector<BreakpointEntry> ScriptDebuggerSession::BreakpointsForFile(const std::string& path) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const std::string key = NormalizePathKey(path);
    const auto it = breakpointsByFile_.find(key);
    return it != breakpointsByFile_.end() ? it->second : std::vector<BreakpointEntry>{};
}

std::vector<BreakpointEntry> ScriptDebuggerSession::AllBreakpoints() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<BreakpointEntry> all;
    for (const auto& [_, list] : breakpointsByFile_) {
        all.insert(all.end(), list.begin(), list.end());
    }
    std::sort(all.begin(), all.end(), [](const BreakpointEntry& a, const BreakpointEntry& b) {
        if (a.filePath != b.filePath) return a.filePath < b.filePath;
        return a.line1Based < b.line1Based;
    });
    return all;
}

void ScriptDebuggerSession::BindProgram(
    std::shared_ptr<const realscript::runtime::ProgramImage> program,
    std::shared_ptr<realscript::runtime::ManagedHeap> heap) {
    std::lock_guard<std::mutex> lock(mutex_);
    boundProgram_ = std::move(program);
    boundHeap_ = std::move(heap);
    if (boundProgram_ && controller_) {
        controller_->bindProgram(*boundProgram_);
        SyncBreakpointsToControllerLocked(*controller_);
    }
    if (dapServer_ && boundProgram_) {
        dapServer_->rebindProgram(boundProgram_);
        if (auto dapCtrl = dapServer_->controller()) {
            SyncBreakpointsToControllerLocked(*dapCtrl);
        }
    }
}

void ScriptDebuggerSession::AttachToScriptRuntime(realscript::game::ScriptRuntime& rt) {
    std::lock_guard<std::mutex> lock(mutex_);
    attachedRuntime_ = &rt;
    boundProgram_ = rt.program();
    boundHeap_ = rt.heap();
    if (!controller_) {
        controller_ = std::make_shared<realscript::debug::DebugController>();
    }
    controller_->resetTermination();
    controller_->setStopHandler([this](const realscript::debug::DebugStop& stop) {
        return OnControllerStop(stop);
    });
    rt.setDebugger(controller_);
    SyncBreakpointsToControllerLocked(*controller_);
}

void ScriptDebuggerSession::DetachFromScriptRuntime() {
    realscript::game::ScriptRuntime* rt = nullptr;
    std::shared_ptr<realscript::debug::DebugController> ctrl;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        rt = attachedRuntime_;
        attachedRuntime_ = nullptr;
        ctrl = controller_;
        if (paused_) {
            pendingResumeMode_ = realscript::debug::ResumeMode::Continue;
            resumePending_ = true;
            paused_ = false;
        }
    }
    resumeCv_.notify_all();
    if (ctrl) {
        ctrl->setStopHandler({});
    }
    if (rt) {
        rt->setDebugger(nullptr);
    }
}

std::shared_ptr<realscript::debug::DebugController> ScriptDebuggerSession::AttachToUiProgram(
    std::shared_ptr<const realscript::runtime::ProgramImage> program,
    std::shared_ptr<realscript::runtime::ManagedHeap> heap,
    std::function<std::optional<realscript::debug::ResumeMode>()> suspendAtStop) {
    DetachFromUiProgram();
    if (!program || !heap) return {};
    auto ctrl = std::make_shared<realscript::debug::DebugController>();
    ctrl->bindProgram(*program);
    ctrl->setStopHandler([this](const realscript::debug::DebugStop& stop) {
        return OnControllerStop(stop, true);
    });
    std::lock_guard<std::mutex> lock(mutex_);
    uiHeap_ = std::move(heap);
    suspendUiAtStop_ = std::move(suspendAtStop);
    uiController_ = std::move(ctrl);
    SyncBreakpointsToControllerLocked(*uiController_);
    return uiController_;
}

void ScriptDebuggerSession::DetachFromUiProgram() {
    std::shared_ptr<realscript::debug::DebugController> ctrl;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ctrl = std::move(uiController_);
        uiHeap_.reset();
        suspendUiAtStop_ = {};
        if (lastStopFromUi_) {
            lastStopFromUi_ = false;
            currentStop_.reset();
        }
    }
    if (ctrl) ctrl->setStopHandler({});
}

realscript::debug::ResumeMode ScriptDebuggerSession::PendingUiResumeMode() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return pendingResumeMode_;
}

void ScriptDebuggerSession::SetStopDecisionCallback(StopDecisionCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    stopDecisionCb_ = std::move(callback);
}

void ScriptDebuggerSession::SetStopObserverCallback(StopObserverCallback callback) {
    std::lock_guard<std::mutex> lock(mutex_);
    stopObserverCb_ = std::move(callback);
}

void ScriptDebuggerSession::SetBlockOnStop(bool enabled) noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    blockOnStop_ = enabled;
}

void ScriptDebuggerSession::SetStopOnEntry(bool enabled) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (controller_) {
        controller_->stopOnEntry(enabled);
    }
}

realscript::debug::ResumeMode ScriptDebuggerSession::OnControllerStop(
    const realscript::debug::DebugStop& stop, bool fromUi) {
    DebugStopSnapshot snap;
    StopDecisionCallback decisionCb;
    StopObserverCallback observerCb;
    std::function<std::optional<realscript::debug::ResumeMode>()> suspendUi;
    bool shouldBlock = false;

    {
        std::lock_guard<std::mutex> lock(mutex_);
        snap = ConvertStop(stop, fromUi ? uiHeap_.get() : boundHeap_.get());
        currentStop_ = snap;
        lastStopFromUi_ = fromUi;
        decisionCb = stopDecisionCb_;
        observerCb = stopObserverCb_;
        if (fromUi) suspendUi = suspendUiAtStop_;
        shouldBlock = blockOnStop_;
        if (shouldBlock && !decisionCb) {
            paused_ = true;
            resumePending_ = false;
        }
    }

    if (observerCb) {
        observerCb(snap);
    }
    if (decisionCb) {
        const auto decision = decisionCb(snap, *this);
        if (suspendUi && decision == realscript::debug::ResumeMode::Continue) {
            {
                std::lock_guard<std::mutex> lock(mutex_);
                pendingResumeMode_ = realscript::debug::ResumeMode::Continue;
            }
            if (const auto resumed = suspendUi()) return *resumed;
        }
        return decision;
    }
    if (!shouldBlock) {
        return realscript::debug::ResumeMode::Continue;
    }

    pauseCv_.notify_all();
    std::unique_lock<std::mutex> waitLock(mutex_);
    resumeCv_.wait(waitLock, [this]() { return resumePending_; });
    const auto mode = pendingResumeMode_;
    resumePending_ = false;
    paused_ = false;
    return mode;
}

void ScriptDebuggerSession::ResumeWithMode(realscript::debug::ResumeMode mode) {
    std::shared_ptr<realscript::debug::DebugSession> sess;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        pendingResumeMode_ = mode;
        resumePending_ = true;
        paused_ = false;
        sess = managedSession_;
    }
    resumeCv_.notify_all();
    if (sess && sess->paused()) {
        sess->resume(mode);
    }
}

void ScriptDebuggerSession::Continue() {
    ResumeWithMode(realscript::debug::ResumeMode::Continue);
}

void ScriptDebuggerSession::StepOver() {
    ResumeWithMode(realscript::debug::ResumeMode::StepOver);
}

void ScriptDebuggerSession::StepInto() {
    ResumeWithMode(realscript::debug::ResumeMode::StepIn);
}

void ScriptDebuggerSession::StepOut() {
    ResumeWithMode(realscript::debug::ResumeMode::StepOut);
}

void ScriptDebuggerSession::Pause() {
    std::shared_ptr<realscript::debug::DebugController> ctrl;
    std::shared_ptr<realscript::debug::DebugSession> sess;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ctrl = controller_;
        sess = managedSession_;
    }
    if (ctrl) {
        ctrl->requestPause();
    }
    if (sess) {
        sess->pause();
    }
}

bool ScriptDebuggerSession::WaitForPaused(std::chrono::milliseconds timeout) const {
    std::unique_lock<std::mutex> lock(mutex_);
    if (timeout.count() <= 0) {
        return paused_;
    }
    return pauseCv_.wait_for(lock, timeout, [this]() { return paused_; });
}

bool ScriptDebuggerSession::IsPaused() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    if (paused_) return true;
    return managedSession_ ? managedSession_->paused() : false;
}

std::optional<DebugStopSnapshot> ScriptDebuggerSession::CurrentStop() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (currentStop_.has_value()) {
        return currentStop_;
    }
    if (managedSession_) {
        if (const auto s = managedSession_->currentStop()) {
            return ConvertStop(*s, boundHeap_.get());
        }
    }
    return std::nullopt;
}

std::vector<CallStackFrame> ScriptDebuggerSession::CallStack() const {
    if (const auto s = CurrentStop()) {
        return s->callStack;
    }
    return {};
}

std::vector<LocalVariable> ScriptDebuggerSession::LocalsForFrame(std::uint32_t frameId) const {
    const auto stack = CallStack();
    for (const auto& frame : stack) {
        if (frame.frameId == frameId) {
            std::vector<LocalVariable> combined = frame.arguments;
            combined.insert(combined.end(), frame.locals.begin(), frame.locals.end());
            return combined;
        }
    }
    return {};
}

std::optional<std::string> ScriptDebuggerSession::EvaluateWatch(
    const std::string& expr,
    std::uint32_t frameId,
    std::string* outError) const {
    std::shared_ptr<realscript::debug::DebugController> ctrl;
    std::shared_ptr<realscript::debug::DebugSession> sess;
    std::shared_ptr<realscript::runtime::ManagedHeap> heap;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        ctrl = lastStopFromUi_ ? uiController_ : controller_;
        sess = managedSession_;
        heap = lastStopFromUi_ ? uiHeap_ : boundHeap_;
    }
    if (sess && sess->paused()) {
        if (const auto val = sess->evaluate(expr, frameId, outError)) {
            return FormatRuntimeValue(*val, heap.get());
        }
        return std::nullopt;
    }
    if (!ctrl) {
        if (outError) *outError = "No active DebugController";
        return std::nullopt;
    }
    const auto val = ctrl->evaluate(expr, frameId, heap.get(), outError);
    if (!val.has_value()) return std::nullopt;
    return FormatRuntimeValue(*val, heap.get());
}

bool ScriptDebuggerSession::LaunchWithDebugSession(
    const std::string& qualifiedFunction,
    std::vector<realscript::runtime::Value> arguments,
    bool stopOnEntry) {
    std::shared_ptr<realscript::debug::DebugSession> prevSession;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!boundProgram_) return false;
        prevSession = std::move(managedSession_);
    }
    if (prevSession) {
        prevSession->terminate();
        prevSession->join();
    }
    std::lock_guard<std::mutex> lock(mutex_);
    if (!boundProgram_) return false;
    managedSession_ = std::make_shared<realscript::debug::DebugSession>(boundProgram_, boundHeap_);
    if (auto sessCtrl = managedSession_->controller()) {
        SyncBreakpointsToControllerLocked(*sessCtrl, !controller_);
    }
    return managedSession_->launch(qualifiedFunction, std::move(arguments), stopOnEntry);
}

std::shared_ptr<realscript::debug::DebugSession> ScriptDebuggerSession::ManagedDebugSession() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return managedSession_;
}

std::shared_ptr<realscript::debug::DebugController> ScriptDebuggerSession::Controller() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return controller_;
}

bool ScriptDebuggerSession::StartDapServer(
    std::uint16_t port,
    const std::string& bindAddr,
    std::string* outError) {
    const char* allowRemote = std::getenv("AEROSTUDIO_ALLOW_REMOTE_DAP");
    const bool remoteAllowed = (allowRemote != nullptr && std::string_view(allowRemote) == "1");
    const bool isLoopback = bindAddr.empty() || bindAddr == "127.0.0.1" || bindAddr == "localhost" || bindAddr == "::1";
    if (!isLoopback && !remoteAllowed) {
        if (outError) {
            *outError = "Refusing to bind unauthenticated DAP server to non-loopback address '" + bindAddr +
                "'. Set AEROSTUDIO_ALLOW_REMOTE_DAP=1 to override.";
        }
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    if (!boundProgram_) {
        if (outError) *outError = "Cannot start DAP server: no ProgramImage bound";
        return false;
    }
    if (dapServer_ && dapServer_->isRunning()) {
        return true;
    }
    dapServer_ = std::make_unique<realscript::debug::EmbeddedDapServer>(boundProgram_, boundHeap_);
    if (!dapServer_->start(port, bindAddr)) {
        if (outError) *outError = "Failed to bind EmbeddedDapServer on " + bindAddr + ":" + std::to_string(port);
        dapServer_.reset();
        return false;
    }
    if (auto dapCtrl = dapServer_->controller()) {
        SyncBreakpointsToControllerLocked(*dapCtrl, !controller_);
        if (attachedRuntime_) {
            attachedRuntime_->setDebugger(dapCtrl);
        }
    }
    return true;
}

void ScriptDebuggerSession::StopDapServer() noexcept {
    std::unique_ptr<realscript::debug::EmbeddedDapServer> toStop;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        toStop = std::move(dapServer_);
        if (attachedRuntime_ && controller_) {
            attachedRuntime_->setDebugger(controller_);
        }
    }
    if (toStop) {
        toStop->stop();
    }
}

bool ScriptDebuggerSession::IsDapServerRunning() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return dapServer_ && dapServer_->isRunning();
}

std::uint16_t ScriptDebuggerSession::DapBoundPort() const noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    return dapServer_ ? dapServer_->boundPort() : 0u;
}

std::string ScriptDebuggerSession::DapBoundAddress() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return dapServer_ ? dapServer_->boundAddress() : std::string{};
}

std::string ScriptDebuggerSession::HandleLspJsonRpc(
    const std::string& reqJson,
    std::vector<std::string>* outNotifications) {
    if (outNotifications) outNotifications->clear();

    std::string parseErr;
    auto parsed = realscript::tooling::Json::parse(reqJson, parseErr);
    if (!parsed.has_value()) {
        realscript::tooling::Json::Object errObj{
            {"jsonrpc", "2.0"},
            {"id", nullptr},
            {"error", realscript::tooling::Json::Object{
                {"code", -32700},
                {"message", "Parse error: " + parseErr},
            }},
        };
        return realscript::tooling::Json(std::move(errObj)).dump();
    }

    // RealScript LanguageService accepts .rscript document URIs; transparently map AeroStudio .rs URIs -> .rscript
    std::function<void(realscript::tooling::Json&)> normalizeRsUris = [&](realscript::tooling::Json& node) {
        if (node.isObject()) {
            auto& obj = node.objectValue();
            for (auto& [k, v] : obj) {
                if (k == "uri" && v.isString()) {
                    const std::string& u = v.stringValue();
                    if (u.size() >= 3u && u.compare(u.size() - 3u, 3u, ".rs") == 0) {
                        v = realscript::tooling::Json(u.substr(0, u.size() - 3u) + ".rscript");
                    }
                } else {
                    normalizeRsUris(v);
                }
            }
        } else if (node.isArray()) {
            for (auto& elem : node.arrayValue()) {
                normalizeRsUris(elem);
            }
        }
    };
    normalizeRsUris(*parsed);

    std::ostringstream notifStream;
    realscript::tooling::Json resp;
    {
        std::lock_guard<std::mutex> lspLock(lspMutex_);
        resp = lspServer_.handle(*parsed, &notifStream);
    }

    if (outNotifications) {
        const std::string rawNotifs = notifStream.str();
        if (!rawNotifs.empty()) {
            std::istringstream in(rawNotifs);
            std::string body;
            while (realscript::tooling::readProtocolMessage(in, body)) {
                outNotifications->push_back(std::move(body));
                body.clear();
            }
        }
    }

    if (resp.isNull()) {
        return {};
    }
    return resp.dump();
}

} // namespace aero_studio
