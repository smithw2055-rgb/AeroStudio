#include "aero_studio/bridge/IRuntimeSessionBridge.hpp"
#include "aero_studio/debug/ScriptDebuggerSession.hpp"
#include "aero/runtime/AssemblyRuntimeRegistry.hpp"
#include "realscript/tooling/Json.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#endif

namespace aero_studio::bridge {

namespace {

std::string ReadUtf8File(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in.is_open()) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

std::string JsonEscapeSimple(std::string_view sv) {
    std::string out;
    out.reserve(sv.size() + 8u);
    for (unsigned char c : sv) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c >= 0x20u) out.push_back(static_cast<char>(c));
                break;
        }
    }
    return out;
}

std::vector<std::uint8_t> HexDecodeBytes(std::string_view hex) {
    auto nib = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
        if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
        return -1;
    };
    std::vector<std::uint8_t> out;
    out.reserve(hex.size() / 2u);
    for (std::size_t i = 0; i + 1u < hex.size(); i += 2u) {
        const int hi = nib(hex[i]);
        const int lo = nib(hex[i + 1u]);
        if (hi < 0 || lo < 0) break;
        out.push_back(static_cast<std::uint8_t>((hi << 4) | lo));
    }
    return out;
}

// Register lightweight UI / Workbench ambient runtime APIs for StandaloneUiPreviewRunner scripts
void RegisterStandaloneUiSandboxApi(
    realscript::game::GameApi& api,
    std::vector<RuntimeLogItem>* logSink) {
    api.function("Aero.Runtime", "Log", [logSink](std::string msg) {
        if (logSink) logSink->push_back({0, std::move(msg)});
    });
    api.function("Aero.Runtime", "LogWarning", [logSink](std::string msg) {
        if (logSink) logSink->push_back({1, std::move(msg)});
    });
    api.function("Aero.Runtime", "LogError", [logSink](std::string msg) {
        if (logSink) logSink->push_back({2, std::move(msg)});
    });
    // Backwards-compatible minimal Aero.Engine stubs so existing sample scripts also compile & run in UI sandbox
    api.function("Aero.Engine", "Log", [logSink](std::string msg) {
        if (logSink) logSink->push_back({0, std::move(msg)});
    });
    api.function("Aero.Engine", "LogWarning", [logSink](std::string msg) {
        if (logSink) logSink->push_back({1, std::move(msg)});
    });
    api.function("Aero.Engine", "LogError", [logSink](std::string msg) {
        if (logSink) logSink->push_back({2, std::move(msg)});
    });
    api.function("Aero.Engine", "GetDeltaTime", []() -> double { return 1.0 / 60.0; });
    api.function("Aero.Engine", "IsActionPressed", [](std::string) -> bool { return false; });
    api.function("Aero.Engine", "TranslateEntity", [](std::int64_t, double, double, double) -> bool { return true; });
    api.function("Aero.Engine", "SetEntityPosition", [](std::int64_t, double, double, double) -> bool { return true; });
}

} // namespace

// ============================================================================
// StandaloneUiPreviewRunner
// ============================================================================
StandaloneUiPreviewRunner::StandaloneUiPreviewRunner(
    std::filesystem::path studioRootDir,
    std::filesystem::path stdlibDllPath)
    : studioRootDir_(std::move(studioRootDir)),
      stdlibDllPath_(std::move(stdlibDllPath)),
      compilerSession_(std::make_shared<realscript::compiler::CompilerSession>()) {
    scriptApi_ = std::make_unique<realscript::game::GameApi>();
    RegisterStandaloneUiSandboxApi(*scriptApi_, &pendingLogs_);
    scriptCompiler_ = std::make_unique<realscript::game::GameScriptCompiler>(*scriptApi_, compilerSession_, nullptr);
}

StandaloneUiPreviewRunner::~StandaloneUiPreviewRunner() {
    Stop(false);
}

void StandaloneUiPreviewRunner::SetProjectContext(
    std::filesystem::path projectRoot,
    std::string entryXamlRelPath,
    std::string activeXamlText) {
    projectRoot_ = std::move(projectRoot);
    if (!entryXamlRelPath.empty()) {
        entryXamlRelPath_ = std::move(entryXamlRelPath);
    }
    if (!activeXamlText.empty()) {
        activeXamlText_ = std::move(activeXamlText);
    }
}

void StandaloneUiPreviewRunner::SetPreviewResolution(std::uint32_t width, std::uint32_t height) {
    width_ = std::clamp(width, 64u, 4096u);
    height_ = std::clamp(height, 64u, 4096u);
    if (sandboxHost_) {
        sandboxHost_->InjectResize(width_, height_);
        RenderSandboxFrame();
    }
}

bool StandaloneUiPreviewRunner::RebuildSandboxUi(std::string* outError) {
    std::string xamlSource = activeXamlText_;
    std::filesystem::path xamlAbs = projectRoot_.empty()
        ? std::filesystem::path(entryXamlRelPath_)
        : (projectRoot_ / entryXamlRelPath_);
    if (xamlSource.empty() && std::filesystem::exists(xamlAbs)) {
        xamlSource = ReadUtf8File(xamlAbs);
    }
    if (xamlSource.empty()) {
        xamlSource =
            "<Border xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\" "
            "xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\" Background=\"#FF0F172A\" Padding=\"16\">"
            "<TextBlock Text=\"AeroStudio Standalone UI Preview\" Foreground=\"#FFF8FAFC\" FontSize=\"16\"/>"
            "</Border>";
    }

    // Wrap non-Window roots cleanly so AeroAppHost instantiates a valid Window root if needed
    std::string effectiveXaml = xamlSource;
    if (effectiveXaml.find("<Window") == std::string::npos) {
        // Strip leading XML/comment header lines when embedding inside Window
        std::size_t firstTag = effectiveXaml.find('<');
        while (firstTag != std::string::npos && effectiveXaml.compare(firstTag, 4u, "<!--") == 0) {
            const std::size_t endComment = effectiveXaml.find("-->", firstTag + 4u);
            if (endComment == std::string::npos) break;
            firstTag = effectiveXaml.find('<', endComment + 3u);
        }
        const std::string body = firstTag != std::string::npos ? effectiveXaml.substr(firstTag) : effectiveXaml;
        effectiveXaml =
            "<Window xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
            "        xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
            "        Title=\"UI Preview\" Width=\"" + std::to_string(width_) + "\" Height=\"" + std::to_string(height_) + "\"\n"
            "        Background=\"#FF0F172A\">\n" +
            body + "\n</Window>";
    }

    aero::AeroAppHostConfig hc{};
    hc.viewportWidth = width_;
    hc.viewportHeight = height_;
    hc.headless = true;
    hc.requestedBackend = aero::RequestedBackend::Software;
    hc.preferSoftwareRasterizer = true;
    if (!projectRoot_.empty()) {
        hc.assetSearchDirs.push_back(projectRoot_.generic_string());
        hc.assetSearchDirs.push_back((projectRoot_ / "ui").generic_string());
    }

    auto nextHost = std::make_unique<aero::AeroAppHost>(hc);
    if (!nextHost->InitializeRuntime()) {
        if (outError) *outError = nextHost->LastError();
        return false;
    }

    aero::AeroV3CompileInput input{};
    input.includeStdlib = true;
    input.useStdlibDll = !stdlibDllPath_.empty() && std::filesystem::exists(stdlibDllPath_);
    input.stdlibRootDir = AEROGUI_STDLIB_DIR;
    input.stdlibDllPath = stdlibDllPath_.string();
    {
        auto registerPkgDir = [&](const std::filesystem::path& dir) {
            std::error_code pkgEc;
            if (!dir.empty() && std::filesystem::is_directory(dir, pkgEc)) {
                const std::string dirStr = dir.generic_string();
                aero::AssemblyRuntimeRegistry::Global().AddAssemblySearchDirectory(dirStr);
                input.packageSearchDirs.push_back(dirStr);
            }
        };
#ifdef AEROSTUDIO_PACKAGES_DIR
        registerPkgDir(std::filesystem::path(AEROSTUDIO_PACKAGES_DIR));
#endif
#ifdef AEROGUI_PACKAGES_DIR
        registerPkgDir(std::filesystem::path(AEROGUI_PACKAGES_DIR));
#endif
        if (!stdlibDllPath_.empty()) {
            registerPkgDir(stdlibDllPath_.parent_path() / "packages");
        }
    }
    input.treeShakeStdlib = true;
    input.optimizeBytecode = false;
    input.allowDiskCache = false;
    input.resourceSearchRoot = projectRoot_.empty() ? studioRootDir_.generic_string() : projectRoot_.generic_string();
    input.xamlPath = xamlAbs.generic_string();
    input.xamlContent = effectiveXaml;

    auto appendUiScript = [&](std::string pathStr, std::string content) {
        if (content.find("import Aero.UI") != std::string::npos) {
            input.scriptSources.push_back(aero::SourceFile{std::move(pathStr), std::move(content)});
        }
    };
    if (!latestScripts_.empty()) {
        for (const auto& s : latestScripts_) {
            appendUiScript(s.path, s.content);
        }
    } else if (!projectRoot_.empty()) {
        std::error_code ec;
        for (const char* sub : {"ui", "scripts"}) {
            const auto dir = projectRoot_ / sub;
            if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) continue;
            for (const auto& entry : std::filesystem::recursive_directory_iterator(dir, ec)) {
                if (entry.is_regular_file(ec) && entry.path().extension() == ".rs") {
                    appendUiScript(entry.path().generic_string(), ReadUtf8File(entry.path()));
                }
            }
        }
    }
    if (!input.scriptSources.empty()) {
        input.treeShakeStdlib = false;
    }

    if (!nextHost->CompileAndLoad(input, outError)) {
        nextHost->Shutdown();
        return false;
    }

    if (sandboxHost_) {
        sandboxHost_->Shutdown();
    }
    sandboxHost_ = std::move(nextHost);
    RenderSandboxFrame();
    return true;
}

void StandaloneUiPreviewRunner::RenderSandboxFrame() {
    if (!sandboxHost_) return;
    sandboxHost_->StepFrame(1.0f / 60.0f, true);
    if (sandboxHost_->RenderHeadlessRgba(width_, height_, latestRgba_)) {
        ++frameRevision_;
    }
}

bool StandaloneUiPreviewRunner::Start(std::string* outError) {
    if (!RebuildSandboxUi(outError)) {
        return false;
    }
    if (compiledProgram_.valid()) {
        scriptVm_ = std::make_unique<realscript::game::ScriptRuntime>(compiledProgram_);
    }
    state_ = RuntimeSessionState::Running;
    pendingLogs_.push_back({0, "Standalone UI Play Mode started (" + std::to_string(width_) + "x" + std::to_string(height_) + ")"});
    return true;
}

void StandaloneUiPreviewRunner::Pause(bool paused) {
    if (state_ == RuntimeSessionState::Stopped) return;
    state_ = paused ? RuntimeSessionState::Paused : RuntimeSessionState::Running;
}

void StandaloneUiPreviewRunner::StepSingleFrame(float dtSeconds) {
    if (state_ == RuntimeSessionState::Stopped || !sandboxHost_) return;
    sandboxHost_->StepFrame(dtSeconds, true);
    if (sandboxHost_->RenderHeadlessRgba(width_, height_, latestRgba_)) {
        ++frameRevision_;
    }
}

void StandaloneUiPreviewRunner::Stop(bool keepChanges) {
    (void)keepChanges;
    scriptVm_.reset();
    if (sandboxHost_) {
        sandboxHost_->Shutdown();
        sandboxHost_.reset();
    }
    state_ = RuntimeSessionState::Stopped;
}

void StandaloneUiPreviewRunner::Tick(float dtSeconds) {
    if (state_ != RuntimeSessionState::Running || !sandboxHost_) return;
    sandboxHost_->StepFrame(dtSeconds, false);
    if (sandboxHost_->AnimEngine().HasActiveAnimations()) {
        if (sandboxHost_->RenderHeadlessRgba(width_, height_, latestRgba_)) {
            ++frameRevision_;
        }
    }
}

RuntimeReloadStats StandaloneUiPreviewRunner::HotReloadScripts(
    const std::vector<realscript::compiler::SourceFile>& scriptSources) {
    const auto t0 = std::chrono::steady_clock::now();
    RuntimeReloadStats stats{};
    latestScripts_ = scriptSources;

    std::vector<realscript::compiler::SourceFile> effective;
    bool hasUiScripts = false;
    for (const auto& s : scriptSources) {
        if (s.content.find("import Aero.UI") != std::string::npos) {
            hasUiScripts = true;
        } else {
            effective.push_back(s);
        }
    }
    if (effective.empty()) {
        effective.push_back({"__ui_empty.rs", "module Aero.UiSandbox;\npublic class EmptySandbox {}\n"});
    }

    realscript::game::GameCompileOptions opts{};
    opts.optimizationLevel = realscript::game::GameOptimizationLevel::O0;
    opts.session = compilerSession_;
    const auto res = scriptCompiler_->compile(effective, opts);
    for (const auto& d : res.diagnostics.items()) {
        stats.diagnostics.push_back("[" + d.code + "] " + d.message);
    }
    const auto t1 = std::chrono::steady_clock::now();
    stats.compileAndReloadMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
    if (!res.succeeded()) {
        return stats;
    }

    compiledProgram_ = res.program;
    metadata_ = realscript::game::ScriptMetadataRegistry{};
    metadata_.populateFromProgram(compiledProgram_);

    discoveredScriptTypes_.clear();
    if (compiledProgram_.program()) {
        for (const auto& mod : compiledProgram_.program()->modules()) {
            if (mod.name == "Aero.Engine" || mod.name == "Aero.Runtime" || mod.name.rfind("RealScript", 0) == 0) {
                continue;
            }
            for (const auto& t : mod.types) {
                if (t.kind != realscript::semantic::TypeKind::Class || t.synthetic) continue;
                discoveredScriptTypes_.push_back(realscript::semantic::canonicalTypeName(t));
            }
        }
    }

    if (state_ != RuntimeSessionState::Stopped) {
        scriptVm_ = std::make_unique<realscript::game::ScriptRuntime>(compiledProgram_);
        if (hasUiScripts) {
            std::string uiErr;
            if (!RebuildSandboxUi(&uiErr) && !uiErr.empty()) {
                stats.diagnostics.push_back("[UI] " + uiErr);
                return stats;
            }
        }
        stats.updatedInstances = 1u;
    }
    stats.succeeded = true;
    return stats;
}

bool StandaloneUiPreviewRunner::HotReloadXaml(
    std::string_view assetRelPath,
    std::string_view xamlText,
    std::string* outError) {
    if (!assetRelPath.empty()) {
        entryXamlRelPath_ = std::string(assetRelPath);
    }
    activeXamlText_ = std::string(xamlText);
    if (state_ == RuntimeSessionState::Stopped) {
        return true;
    }
    const bool ok = RebuildSandboxUi(outError);
    if (ok) {
        pendingLogs_.push_back({0, "Hot-reloaded XAML live in UI Play Mode: " + entryXamlRelPath_});
    }
    return ok;
}

void StandaloneUiPreviewRunner::SendPointerEvent(const ViewportInputEvent& ev) {
    if (state_ != RuntimeSessionState::Running || !sandboxHost_) return;
    const float px = std::clamp(ev.normX, 0.0f, 1.0f) * static_cast<float>(width_);
    const float py = std::clamp(ev.normY, 0.0f, 1.0f) * static_cast<float>(height_);
    const auto btn = ev.button == 1
        ? aero::PointerButton::Right
        : (ev.button == 2 ? aero::PointerButton::Middle : aero::PointerButton::Left);

    switch (ev.kind) {
        case ViewportInputEvent::Kind::PointerMove:
            sandboxHost_->InjectPointerMove(px, py);
            break;
        case ViewportInputEvent::Kind::PointerDown:
            sandboxHost_->InjectPointerButton(px, py, btn, true);
            ++interactionCount_;
            break;
        case ViewportInputEvent::Kind::PointerUp:
            sandboxHost_->InjectPointerButton(px, py, btn, false);
            ++interactionCount_;
            break;
        case ViewportInputEvent::Kind::Wheel:
            sandboxHost_->InjectMouseWheel(px, py, 0.0f, ev.wheelDelta);
            break;
        case ViewportInputEvent::Kind::KeyDown:
            sandboxHost_->InjectKey(static_cast<aero::KeyCode>(ev.keyCode), true);
            break;
        case ViewportInputEvent::Kind::KeyUp:
            sandboxHost_->InjectKey(static_cast<aero::KeyCode>(ev.keyCode), false);
            break;
        default:
            break;
    }
    RenderSandboxFrame();
}

void StandaloneUiPreviewRunner::SendInputAction(std::string_view action, bool pressed) {
    if (pressed) {
        pendingLogs_.push_back({0, "UI Action triggered: " + std::string(action)});
    }
}

void StandaloneUiPreviewRunner::SendInputKey(std::uint16_t aeroKeyCode, bool pressed) {
    if (state_ != RuntimeSessionState::Running || !sandboxHost_) return;
    sandboxHost_->InjectKey(static_cast<aero::KeyCode>(aeroKeyCode), pressed);
    RenderSandboxFrame();
}

std::vector<RuntimeLogItem> StandaloneUiPreviewRunner::DrainLogs() {
    std::vector<RuntimeLogItem> out = std::move(pendingLogs_);
    pendingLogs_.clear();
    return out;
}

std::string StandaloneUiPreviewRunner::AmbientScriptStubs() const {
    std::string out;
    if (scriptApi_) {
        for (const auto& sf : scriptApi_->generatedSources()) {
            out += sf.content;
            out.push_back('\n');
        }
    }
    return out;
}

std::optional<realscript::game::InspectorTypeSchema> StandaloneUiPreviewRunner::GetScriptInspectorSchema(
    std::string_view canonicalTypeName) const {
    if (!compiledProgram_.valid()) return std::nullopt;
    if (scriptVm_) {
        return realscript::game::inspectTypeSchema(*scriptVm_, metadata_, std::string(canonicalTypeName));
    }
    realscript::game::ScriptRuntime probeRt(compiledProgram_);
    return realscript::game::inspectTypeSchema(probeRt, metadata_, std::string(canonicalTypeName));
}

bool StandaloneUiPreviewRunner::AttachDebugger(ScriptDebuggerSession& debugger) {
    if (!compiledProgram_.valid()) return false;
    debugger.BindProgram(compiledProgram_.program(), scriptApi_ ? scriptApi_->heap() : nullptr);
    if (scriptVm_) {
        debugger.AttachToScriptRuntime(*scriptVm_);
        return true;
    }
    return false;
}

void StandaloneUiPreviewRunner::OnViewportResized(const ViewportResizeDesc& desc) {
    const std::uint32_t nw = desc.physicalWidth > 0u ? desc.physicalWidth : desc.logicalWidth;
    const std::uint32_t nh = desc.physicalHeight > 0u ? desc.physicalHeight : desc.logicalHeight;
    if (nw >= 64u && nh >= 64u && (nw != width_ || nh != height_)) {
        SetPreviewResolution(nw, nh);
    }
}

bool StandaloneUiPreviewRunner::PollFrameOutput(ViewportFrameOutput& outFrame) {
    if (!visible_ || latestRgba_.empty() || publishedRevision_ == frameRevision_) {
        return false;
    }
    publishedRevision_ = frameRevision_;
    outFrame.frameRevision = frameRevision_;
    outFrame.gpuTexture = aero::NativeTextureHandle{};
    outFrame.gpuTexture.backend = aero::BackendKind::Software;
    outFrame.gpuTexture.format = aero::TextureFormat::RGBA8_UNORM;
    outFrame.gpuTexture.width = width_;
    outFrame.gpuTexture.height = height_;
    outFrame.gpuTexture.mipLevels = 1u;
    outFrame.gpuTexture.isPremultiplied = true;
    outFrame.cpuFallback = latestRgba_;
    outFrame.overlayBadgeText = state_ == RuntimeSessionState::Paused
        ? "UI Play Mode (Paused)"
        : "UI Play Mode (Live Interactive)";
    return true;
}

// ============================================================================
// ExternalProcessRuntimeBridge
// ============================================================================
ExternalProcessRuntimeBridge::ExternalProcessRuntimeBridge() = default;

ExternalProcessRuntimeBridge::~ExternalProcessRuntimeBridge() {
    DisconnectAndTerminate();
}

void ExternalProcessRuntimeBridge::ReleaseSharedD3dResources() noexcept {
#ifdef _WIN32
    if (sharedD3dSrv_) {
        static_cast<ID3D11ShaderResourceView*>(sharedD3dSrv_)->Release();
        sharedD3dSrv_ = nullptr;
    }
    if (sharedD3dTex_) {
        static_cast<ID3D11Texture2D*>(sharedD3dTex_)->Release();
        sharedD3dTex_ = nullptr;
    }
    openedSharedHandle_ = 0u;
#endif
}

bool ExternalProcessRuntimeBridge::TryOpenSharedD3dTexture(std::uintptr_t rawSharedHandle) {
#ifdef _WIN32
    if (rawSharedHandle == 0u || hostD3dDevice_ == nullptr) return false;
    if (rawSharedHandle == openedSharedHandle_ && sharedD3dSrv_ != nullptr) {
        return true;
    }
    ReleaseSharedD3dResources();
    auto* d3dDev = static_cast<ID3D11Device*>(hostD3dDevice_);
    ID3D11Texture2D* tex = nullptr;
    const HRESULT hr = d3dDev->OpenSharedResource(
        reinterpret_cast<HANDLE>(rawSharedHandle),
        __uuidof(ID3D11Texture2D),
        reinterpret_cast<void**>(&tex));
    if (FAILED(hr) || !tex) return false;

    ID3D11ShaderResourceView* srv = nullptr;
    if (FAILED(d3dDev->CreateShaderResourceView(tex, nullptr, &srv)) || !srv) {
        tex->Release();
        return false;
    }
    sharedD3dTex_ = tex;
    sharedD3dSrv_ = srv;
    openedSharedHandle_ = rawSharedHandle;
    return true;
#else
    (void)rawSharedHandle;
    return false;
#endif
}

std::string ExternalProcessRuntimeBridge::SendRpcRequest(std::string_view jsonLine) {
#ifdef _WIN32
    if (!connected_ || !pipeHandle_ || pipeHandle_ == INVALID_HANDLE_VALUE) return {};
    HANDLE hPipe = static_cast<HANDLE>(pipeHandle_);
    std::string msg(jsonLine);
    msg.push_back('\n');
    DWORD written = 0;
    if (!WriteFile(hPipe, msg.data(), static_cast<DWORD>(msg.size()), &written, nullptr)) {
        connected_ = false;
        return {};
    }
    std::string resp;
    char ch = 0;
    DWORD readBytes = 0;
    while (ReadFile(hPipe, &ch, 1, &readBytes, nullptr) && readBytes == 1) {
        if (ch == '\n') break;
        if (ch != '\r') resp.push_back(ch);
    }
    return resp;
#else
    (void)jsonLine;
    return {};
#endif
}

bool ExternalProcessRuntimeBridge::LaunchHostProcess(
    const std::filesystem::path& hostExe,
    const std::filesystem::path& projectRoot,
    std::string_view extraArgs,
    ComponentSchemaRegistry* targetSchemaRegistry,
    std::string* outError) {
    DisconnectAndTerminate();
#ifdef _WIN32
    if (!std::filesystem::exists(hostExe)) {
        if (outError) *outError = "External runtime executable not found: " + hostExe.string();
        return false;
    }
    const std::string pipeId = "aerostudio_ipc_" + std::to_string(GetCurrentProcessId()) + "_" + std::to_string(++nextRpcId_);
    std::string cmdLine = "\"" + hostExe.string() + "\" --aero-ipc " + pipeId;
    if (!projectRoot.empty()) {
        cmdLine += " --project \"" + projectRoot.string() + "\"";
    }
    if (!extraArgs.empty()) {
        cmdLine += " " + std::string(extraArgs);
    }

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    const std::string workDir = projectRoot.empty() ? hostExe.parent_path().string() : projectRoot.string();
    if (!CreateProcessA(
            nullptr,
            cmdLine.data(),
            nullptr,
            nullptr,
            FALSE,
            CREATE_NO_WINDOW,
            nullptr,
            workDir.c_str(),
            &si,
            &pi)) {
        if (outError) *outError = "Failed to spawn external runtime process: " + hostExe.string();
        return false;
    }
    CloseHandle(pi.hThread);
    childProcessHandle_ = pi.hProcess;
    runMode_ = RuntimeRunMode::LaunchExternalHost;
    return AttachToPipe(pipeId, targetSchemaRegistry, outError);
#else
    (void)hostExe; (void)projectRoot; (void)extraArgs; (void)targetSchemaRegistry;
    if (outError) *outError = "Named Pipe IPC host launch requires Windows";
    return false;
#endif
}

bool ExternalProcessRuntimeBridge::AttachToPipe(
    std::string_view pipeName,
    ComponentSchemaRegistry* targetSchemaRegistry,
    std::string* outError) {
#ifdef _WIN32
    const std::string fullPipe = pipeName.rfind("\\\\.\\pipe\\", 0) == 0
        ? std::string(pipeName)
        : ("\\\\.\\pipe\\" + std::string(pipeName));
    HANDLE hPipe = INVALID_HANDLE_VALUE;
    for (int i = 0; i < 120; ++i) {
        hPipe = CreateFileA(fullPipe.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (hPipe != INVALID_HANDLE_VALUE) break;
        Sleep(25);
    }
    if (hPipe == INVALID_HANDLE_VALUE) {
        if (outError) *outError = "Timed out connecting to runtime IPC pipe: " + fullPipe;
        return false;
    }
    pipeHandle_ = hPipe;
    connected_ = true;
    if (!childProcessHandle_) {
        runMode_ = RuntimeRunMode::AttachToProcess;
    }

    const std::string hsResp = SendRpcRequest("{\"id\":1,\"method\":\"handshake\"}");
    std::string parseErr;
    const auto parsed = realscript::tooling::Json::parse(hsResp, parseErr);
    if (!parsed.has_value() || !parsed->isObject()) {
        if (outError) *outError = "Invalid handshake response from external runtime: " + parseErr;
        DisconnectAndTerminate();
        return false;
    }
    if (const auto* eng = parsed->find("engine"); eng && eng->isString()) remoteEngineName_ = eng->stringValue();
    if (const auto* rhi = parsed->find("rhiBackend"); rhi && rhi->isString()) remoteRhiBackend_ = rhi->stringValue();
    if (const auto* amb = parsed->find("ambientStubs"); amb && amb->isString()) remoteAmbientStubs_ = amb->stringValue();
    if (targetSchemaRegistry) {
        if (const auto* schemas = parsed->find("componentSchemas"); schemas && schemas->isArray()) {
            (void)targetSchemaRegistry->RegisterSchemasFromJson(schemas->dump(), nullptr);
        }
    }
    pendingLogs_.push_back({0, "Connected to external runtime '" + remoteEngineName_ + "' [" + remoteRhiBackend_ + "]"});
    return true;
#else
    (void)pipeName; (void)targetSchemaRegistry; (void)outError;
    return false;
#endif
}

void ExternalProcessRuntimeBridge::DisconnectAndTerminate() noexcept {
    ReleaseSharedD3dResources();
#ifdef _WIN32
    if (connected_ && pipeHandle_ && pipeHandle_ != INVALID_HANDLE_VALUE) {
        (void)SendRpcRequest("{\"id\":999999,\"method\":\"shutdown\"}");
    }
    if (pipeHandle_ && pipeHandle_ != INVALID_HANDLE_VALUE) {
        CloseHandle(static_cast<HANDLE>(pipeHandle_));
    }
    pipeHandle_ = nullptr;
    connected_ = false;

    if (childProcessHandle_) {
        HANDLE hProc = static_cast<HANDLE>(childProcessHandle_);
        if (WaitForSingleObject(hProc, 1500) == WAIT_TIMEOUT) {
            TerminateProcess(hProc, 0);
        }
        CloseHandle(hProc);
        childProcessHandle_ = nullptr;
    }
#endif
    state_ = RuntimeSessionState::Stopped;
}

bool ExternalProcessRuntimeBridge::SyncLoadScene(std::string_view sceneRelOrText, bool isRawText) {
    if (!connected_) return false;
    const std::string field = isRawText ? "sceneText" : "path";
    const std::string resp = SendRpcRequest(
        "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"load_scene\",\"" + field + "\":\"" +
        JsonEscapeSimple(sceneRelOrText) + "\"}");
    return resp.find("\"ok\":true") != std::string::npos;
}

bool ExternalProcessRuntimeBridge::SyncPatchProperty(std::uint64_t entityId, std::string_view propPath, std::string_view value) {
    if (!connected_) return false;
    const std::string resp = SendRpcRequest(
        "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"patch_property\",\"entityId\":" +
        std::to_string(entityId) + ",\"path\":\"" + JsonEscapeSimple(propPath) + "\",\"value\":\"" +
        JsonEscapeSimple(value) + "\"}");
    return resp.find("\"ok\":true") != std::string::npos;
}

bool ExternalProcessRuntimeBridge::Start(std::string* outError) {
    if (!connected_) {
        if (outError) *outError = "External runtime host is not connected";
        return false;
    }
    const std::string resp = SendRpcRequest("{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"play\"}");
    if (resp.find("\"ok\":true") == std::string::npos) {
        if (outError) *outError = "External runtime play failed: " + resp;
        return false;
    }
    state_ = RuntimeSessionState::Running;
    return true;
}

void ExternalProcessRuntimeBridge::Pause(bool paused) {
    if (!connected_ || state_ == RuntimeSessionState::Stopped) return;
    (void)SendRpcRequest("{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"pause\"}");
    state_ = paused ? RuntimeSessionState::Paused : RuntimeSessionState::Running;
}

void ExternalProcessRuntimeBridge::StepSingleFrame(float dtSeconds) {
    if (!connected_) return;
    (void)SendRpcRequest(
        "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"step\",\"dt\":" + std::to_string(dtSeconds) + "}");
}

void ExternalProcessRuntimeBridge::Stop(bool keepChanges) {
    (void)keepChanges;
    if (connected_) {
        (void)SendRpcRequest("{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"stop\"}");
    }
    state_ = RuntimeSessionState::Stopped;
}

void ExternalProcessRuntimeBridge::Tick(float dtSeconds) {
    (void)dtSeconds;
}

RuntimeReloadStats ExternalProcessRuntimeBridge::HotReloadScripts(
    const std::vector<realscript::compiler::SourceFile>& scriptSources) {
    (void)scriptSources;
    RuntimeReloadStats stats{};
    if (!connected_) return stats;
    const std::string resp = SendRpcRequest("{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"hot_reload_script\"}");
    stats.succeeded = resp.find("\"ok\":true") != std::string::npos;
    return stats;
}

bool ExternalProcessRuntimeBridge::HotReloadXaml(
    std::string_view assetRelPath,
    std::string_view xamlText,
    std::string* outError) {
    if (!connected_) {
        if (outError) *outError = "External runtime not connected";
        return false;
    }
    const std::string resp = SendRpcRequest(
        "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"hot_reload_xaml\",\"path\":\"" +
        JsonEscapeSimple(assetRelPath) + "\",\"xamlText\":\"" + JsonEscapeSimple(xamlText) + "\"}");
    return resp.find("\"ok\":true") != std::string::npos;
}

std::vector<RuntimeLogItem> ExternalProcessRuntimeBridge::DrainLogs() {
    auto out = std::move(pendingLogs_);
    pendingLogs_.clear();
    return out;
}

void ExternalProcessRuntimeBridge::OnViewportResized(const ViewportResizeDesc& desc) {
    hostD3dDevice_ = desc.hostUiBackend == aero::BackendKind::D3D11 ? desc.hostNativeDevice : nullptr;
    const std::uint32_t nw = std::max(16u, desc.physicalWidth > 0u ? desc.physicalWidth : desc.logicalWidth);
    const std::uint32_t nh = std::max(16u, desc.physicalHeight > 0u ? desc.physicalHeight : desc.logicalHeight);
    if (nw == width_ && nh == height_) return;
    width_ = nw;
    height_ = nh;
    ReleaseSharedD3dResources();
    if (connected_) {
        (void)SendRpcRequest(
            "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"resize_viewport\",\"width\":" +
            std::to_string(width_) + ",\"height\":" + std::to_string(height_) + "}");
    }
}

void ExternalProcessRuntimeBridge::OnViewportInput(const ViewportInputEvent& ev) {
    if (!connected_) return;
    if (ev.kind == ViewportInputEvent::Kind::PointerDown) {
        heldButtons_ |= (1 << ev.button);
        lastNormX_ = ev.normX;
        lastNormY_ = ev.normY;
    } else if (ev.kind == ViewportInputEvent::Kind::PointerUp) {
        heldButtons_ &= ~(1 << ev.button);
    } else if (ev.kind == ViewportInputEvent::Kind::PointerMove) {
        const float dx = ev.normX - lastNormX_;
        const float dy = ev.normY - lastNormY_;
        lastNormX_ = ev.normX;
        lastNormY_ = ev.normY;
        if ((heldButtons_ & 2) != 0) {
            (void)SendRpcRequest(
                "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"viewport_input\",\"kind\":\"orbit\",\"dx\":" +
                std::to_string(dx) + ",\"dy\":" + std::to_string(dy) + "}");
        } else if ((heldButtons_ & 4) != 0) {
            (void)SendRpcRequest(
                "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"viewport_input\",\"kind\":\"pan\",\"dx\":" +
                std::to_string(dx) + ",\"dy\":" + std::to_string(dy) + "}");
        }
    } else if (ev.kind == ViewportInputEvent::Kind::Wheel && ev.wheelDelta != 0.0f) {
        (void)SendRpcRequest(
            "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"viewport_input\",\"wheel\":" +
            std::to_string(ev.wheelDelta) + "}");
    }
}

bool ExternalProcessRuntimeBridge::PollFrameOutput(ViewportFrameOutput& outFrame) {
    if (!connected_ || !visible_) return false;
    const bool wantCpuFallback = (hostD3dDevice_ == nullptr);
    const std::string resp = SendRpcRequest(
        "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"poll_frame\",\"includeRgba\":" +
        (wantCpuFallback ? "true" : "false") + "}");
    std::string err;
    const auto parsed = realscript::tooling::Json::parse(resp, err);
    if (!parsed.has_value() || !parsed->isObject()) return false;

    outFrame.frameRevision = static_cast<std::uint64_t>(parsed->find("frameRevision") ? parsed->find("frameRevision")->integerValue(0) : 0);
    const auto w = static_cast<std::uint32_t>(parsed->find("width") ? parsed->find("width")->integerValue(width_) : width_);
    const auto h = static_cast<std::uint32_t>(parsed->find("height") ? parsed->find("height")->integerValue(height_) : height_);

    if (const auto* vm = parsed->find("viewMatrix"); vm && vm->isArray() && vm->arrayValue().size() == 16u) {
        for (std::size_t i = 0; i < 16u; ++i) outFrame.metadata.viewMatrix[i] = static_cast<float>(vm->arrayValue()[i].numberValue());
    }
    if (const auto* pm = parsed->find("projMatrix"); pm && pm->isArray() && pm->arrayValue().size() == 16u) {
        for (std::size_t i = 0; i < 16u; ++i) outFrame.metadata.projMatrix[i] = static_cast<float>(pm->arrayValue()[i].numberValue());
    }

    std::uintptr_t rawShared = 0u;
    if (const auto* sh = parsed->find("dxgiSharedHandle"); sh && sh->isNumber()) {
        rawShared = static_cast<std::uintptr_t>(sh->integerValue(0));
    }

    outFrame.gpuTexture = aero::NativeTextureHandle{};
    outFrame.gpuTexture.format = aero::TextureFormat::RGBA8_UNORM;
    outFrame.gpuTexture.width = w;
    outFrame.gpuTexture.height = h;
    outFrame.gpuTexture.mipLevels = 1u;
    outFrame.gpuTexture.isPremultiplied = true;

    if (rawShared != 0u && TryOpenSharedD3dTexture(rawShared)) {
        outFrame.gpuTexture.backend = aero::BackendKind::D3D11;
        outFrame.gpuTexture.primary = reinterpret_cast<std::uintptr_t>(sharedD3dSrv_);
        outFrame.cpuFallback.clear();
        outFrame.overlayBadgeText = remoteEngineName_ + " (" + remoteRhiBackend_ + " Zero-Copy DXGI)";
        return true;
    }

    outFrame.gpuTexture.backend = aero::BackendKind::Software;
    if (const auto* hex = parsed->find("rgbaHex"); hex && hex->isString()) {
        outFrame.cpuFallback = HexDecodeBytes(hex->stringValue());
    } else if (!wantCpuFallback) {
        // Fallback if shared texture could not be opened across different GPU adapters
        const std::string fbResp = SendRpcRequest(
            "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"poll_frame\",\"includeRgba\":true}");
        if (const auto fbParsed = realscript::tooling::Json::parse(fbResp, err); fbParsed && fbParsed->isObject()) {
            if (const auto* hex2 = fbParsed->find("rgbaHex"); hex2 && hex2->isString()) {
                outFrame.cpuFallback = HexDecodeBytes(hex2->stringValue());
            }
        }
    }
    outFrame.overlayBadgeText = remoteEngineName_ + " (" + remoteRhiBackend_ + " IPC)";
    return !outFrame.cpuFallback.empty();
}

std::vector<std::uint64_t> ExternalProcessRuntimeBridge::PickEntitiesInRect(int x0, int y0, int x1, int y1) {
    std::vector<std::uint64_t> out;
    if (!connected_) return out;
    const std::string resp = SendRpcRequest(
        "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"pick_rect\",\"x0\":" + std::to_string(x0) +
        ",\"y0\":" + std::to_string(y0) + ",\"x1\":" + std::to_string(x1) + ",\"y1\":" + std::to_string(y1) + "}");
    std::string err;
    if (const auto parsed = realscript::tooling::Json::parse(resp, err); parsed && parsed->isObject()) {
        if (const auto* arr = parsed->find("entityIds"); arr && arr->isArray()) {
            for (const auto& v : arr->arrayValue()) {
                if (v.isNumber()) out.push_back(static_cast<std::uint64_t>(v.integerValue(0)));
            }
        }
    }
    return out;
}

bool ExternalProcessRuntimeBridge::BeginAssetDrag(std::string_view assetGuid, std::string_view assetPath, std::string_view ext) {
    (void)assetGuid; (void)ext;
    if (!connected_) return false;
    const std::string resp = SendRpcRequest(
        "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"begin_asset_drag\",\"assetPath\":\"" +
        JsonEscapeSimple(assetPath) + "\"}");
    return resp.find("\"ok\":true") != std::string::npos;
}

bool ExternalProcessRuntimeBridge::UpdateAssetDrag(float normX, float normY, bool snapEnabled, float gridStep) {
    (void)snapEnabled; (void)gridStep;
    if (!connected_) return false;
    const std::string resp = SendRpcRequest(
        "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"update_asset_drag\",\"normX\":" +
        std::to_string(normX) + ",\"normY\":" + std::to_string(normY) + "}");
    return resp.find("\"ok\":true") != std::string::npos;
}

std::uint64_t ExternalProcessRuntimeBridge::CommitAssetDrop() {
    if (!connected_) return 0u;
    const std::string resp = SendRpcRequest("{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"commit_asset_drop\"}");
    std::string err;
    if (const auto parsed = realscript::tooling::Json::parse(resp, err); parsed && parsed->isObject()) {
        if (const auto* eid = parsed->find("entityId"); eid && eid->isNumber()) {
            return static_cast<std::uint64_t>(eid->integerValue(0));
        }
    }
    return 0u;
}

void ExternalProcessRuntimeBridge::CancelAssetDrag() {
    if (connected_) {
        (void)SendRpcRequest("{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"cancel_asset_drag\"}");
    }
}

} // namespace aero_studio::bridge
