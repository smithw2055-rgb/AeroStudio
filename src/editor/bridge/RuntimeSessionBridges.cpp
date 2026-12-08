#include "aero_studio/bridge/IRuntimeSessionBridge.hpp"
#include "aero_studio/debug/ScriptDebuggerSession.hpp"
#include "aero_studio/lang/EngineScriptSdkManifest.hpp"
#include "aero/compiler/AeroCompilerV3.hpp"
#include "aero/runtime/AssemblyRuntimeRegistry.hpp"
#include "realscript/tooling/Json.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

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

std::string ToUtf8GenericStr(const std::filesystem::path& p) {
    const auto u8 = p.generic_u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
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

struct UiRunnerInputState {
    std::unordered_map<std::string, bool> pressed;
    std::unordered_set<std::string> justPressed;
    std::unordered_set<std::string> justReleased;
};

std::mutex& UiRunnerInputMutex() {
    static std::mutex sMutex;
    return sMutex;
}

std::unordered_map<const StandaloneUiPreviewRunner*, UiRunnerInputState>& UiRunnerInputMap() {
    static std::unordered_map<const StandaloneUiPreviewRunner*, UiRunnerInputState> sMap;
    return sMap;
}

void UpdateUiRunnerAction(const StandaloneUiPreviewRunner* runner, std::string_view action, bool pressed) {
    if (!runner || action.empty()) return;
    std::lock_guard<std::mutex> lock(UiRunnerInputMutex());
    auto& st = UiRunnerInputMap()[runner];
    const std::string key(action);
    const bool wasPressed = st.pressed[key];
    st.pressed[key] = pressed;
    if (pressed && !wasPressed) {
        st.justPressed.insert(key);
    } else if (!pressed && wasPressed) {
        st.justReleased.insert(key);
    }
}

void ClearUiRunnerFrameEdges(const StandaloneUiPreviewRunner* runner) {
    if (!runner) return;
    std::lock_guard<std::mutex> lock(UiRunnerInputMutex());
    auto& map = UiRunnerInputMap();
    const auto it = map.find(runner);
    if (it != map.end()) {
        it->second.justPressed.clear();
        it->second.justReleased.clear();
    }
}

void ResetUiRunnerActions(const StandaloneUiPreviewRunner* runner, bool eraseEntry) {
    if (!runner) return;
    std::lock_guard<std::mutex> lock(UiRunnerInputMutex());
    auto& map = UiRunnerInputMap();
    if (eraseEntry) {
        map.erase(runner);
    } else if (const auto it = map.find(runner); it != map.end()) {
        it->second.pressed.clear();
        it->second.justPressed.clear();
        it->second.justReleased.clear();
    }
}

bool IsUiRunnerActionPressed(const StandaloneUiPreviewRunner* runner, std::string_view action) {
    if (!runner || action.empty()) return false;
    std::lock_guard<std::mutex> lock(UiRunnerInputMutex());
    const auto& map = UiRunnerInputMap();
    const auto it = map.find(runner);
    if (it == map.end()) return false;
    const auto pit = it->second.pressed.find(std::string(action));
    return pit != it->second.pressed.end() && pit->second;
}

bool IsUiRunnerActionJustPressed(const StandaloneUiPreviewRunner* runner, std::string_view action) {
    if (!runner || action.empty()) return false;
    std::lock_guard<std::mutex> lock(UiRunnerInputMutex());
    const auto& map = UiRunnerInputMap();
    const auto it = map.find(runner);
    if (it == map.end()) return false;
    return it->second.justPressed.find(std::string(action)) != it->second.justPressed.end();
}

bool IsUiRunnerActionJustReleased(const StandaloneUiPreviewRunner* runner, std::string_view action) {
    if (!runner || action.empty()) return false;
    std::lock_guard<std::mutex> lock(UiRunnerInputMutex());
    const auto& map = UiRunnerInputMap();
    const auto it = map.find(runner);
    if (it == map.end()) return false;
    return it->second.justReleased.find(std::string(action)) != it->second.justReleased.end();
}

double EvalUiRunnerAxis2DX(const StandaloneUiPreviewRunner* runner, std::string_view axis) {
    if (!runner) return 0.0;
    std::lock_guard<std::mutex> lock(UiRunnerInputMutex());
    const auto& map = UiRunnerInputMap();
    const auto it = map.find(runner);
    if (it == map.end()) return 0.0;
    const auto isOn = [&](const char* k) {
        const auto p = it->second.pressed.find(k);
        return p != it->second.pressed.end() && p->second;
    };
    if (axis.empty() || axis == "Move" || axis == "MoveX" || axis == "Horizontal") {
        double v = 0.0;
        if (isOn("MoveRight") || isOn("Right")) v += 1.0;
        if (isOn("MoveLeft") || isOn("Left")) v -= 1.0;
        return std::clamp(v, -1.0, 1.0);
    }
    return isOn(std::string(axis).c_str()) ? 1.0 : 0.0;
}

double EvalUiRunnerAxis2DY(const StandaloneUiPreviewRunner* runner, std::string_view axis) {
    if (!runner) return 0.0;
    std::lock_guard<std::mutex> lock(UiRunnerInputMutex());
    const auto& map = UiRunnerInputMap();
    const auto it = map.find(runner);
    if (it == map.end()) return 0.0;
    const auto isOn = [&](const char* k) {
        const auto p = it->second.pressed.find(k);
        return p != it->second.pressed.end() && p->second;
    };
    if (axis.empty() || axis == "Move" || axis == "MoveY" || axis == "Vertical") {
        double v = 0.0;
        if (isOn("MoveUp") || isOn("Up")) v += 1.0;
        if (isOn("MoveDown") || isOn("Down")) v -= 1.0;
        return std::clamp(v, -1.0, 1.0);
    }
    return isOn(std::string(axis).c_str()) ? 1.0 : 0.0;
}

// Register unified UI / Workbench ambient runtime APIs for StandaloneUiPreviewRunner scripts
void RegisterStandaloneUiSandboxApi(
    const StandaloneUiPreviewRunner* runner,
    realscript::game::GameApi& api,
    std::vector<RuntimeLogItem>* logSink) {
    EngineScriptStubCallbacks cbs{};
    cbs.onLog = [logSink](int severity, std::string msg) {
        if (logSink) logSink->push_back({severity, std::move(msg)});
    };
    cbs.isActionPressed = [runner](std::string_view action) {
        return IsUiRunnerActionPressed(runner, action);
    };
    cbs.isActionJustPressed = [runner](std::string_view action) {
        return IsUiRunnerActionJustPressed(runner, action);
    };
    cbs.isActionJustReleased = [runner](std::string_view action) {
        return IsUiRunnerActionJustReleased(runner, action);
    };
    cbs.getAxis2DX = [runner](std::string_view axis) {
        return EvalUiRunnerAxis2DX(runner, axis);
    };
    cbs.getAxis2DY = [runner](std::string_view axis) {
        return EvalUiRunnerAxis2DY(runner, axis);
    };
    RegisterEngineScriptSdkStubs(api, std::move(cbs));
}

const std::vector<std::uint8_t>* ReadCachedFontBytes(const char* path) {
    static std::mutex sFontMutex;
    static std::unordered_map<std::string, std::vector<std::uint8_t>> sFontCache;
    std::lock_guard<std::mutex> lock(sFontMutex);
    const std::string key(path);
    if (const auto it = sFontCache.find(key); it != sFontCache.end()) {
        return it->second.empty() ? nullptr : &it->second;
    }
    std::vector<std::uint8_t> bytes;
    std::error_code ec;
    if (std::filesystem::exists(path, ec)) {
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        if (in.is_open()) {
            const auto sz = in.tellg();
            if (sz > 0) {
                bytes.resize(static_cast<std::size_t>(sz));
                in.seekg(0, std::ios::beg);
                if (!in.read(reinterpret_cast<char*>(bytes.data()), sz)) {
                    bytes.clear();
                }
            }
        }
    }
    auto [it, _] = sFontCache.emplace(key, std::move(bytes));
    return it->second.empty() ? nullptr : &it->second;
}

bool ContainsNonAscii(std::string_view s) noexcept {
    for (unsigned char c : s) {
        if (c >= 0x80u) return true;
    }
    return false;
}

std::uint64_t Fnv1aUpdate(std::uint64_t h, std::string_view sv) noexcept {
    for (unsigned char c : sv) {
        h ^= static_cast<std::uint64_t>(c);
        h *= 1099511628211ull;
    }
    h ^= 0xFFull;
    h *= 1099511628211ull;
    return h;
}

std::string_view TrimAsciiWs(std::string_view sv) noexcept {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' || sv.front() == '\n')) {
        sv.remove_prefix(1u);
    }
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n')) {
        sv.remove_suffix(1u);
    }
    return sv;
}

bool IsIdentCharAscii(char c) noexcept {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_';
}

std::string ExtractShortTypeIdent(std::string_view raw) {
    std::string_view s = TrimAsciiWs(raw);
    const std::size_t typeKey = s.find("Type=");
    if (typeKey != std::string_view::npos) {
        s = TrimAsciiWs(s.substr(typeKey + 5u));
        std::size_t endPos = 0u;
        while (endPos < s.size() && s[endPos] != ',' && s[endPos] != '}' &&
               s[endPos] != ' ' && s[endPos] != '\t') {
            ++endPos;
        }
        s = s.substr(0u, endPos);
    }
    const std::size_t sep = s.find_last_of(".:");
    if (sep != std::string_view::npos && sep + 1u < s.size()) {
        s = s.substr(sep + 1u);
    }
    std::string out;
    for (const char c : s) {
        if (IsIdentCharAscii(c)) out.push_back(c);
    }
    return out;
}

// Strips Blend/AeroStudio design-time attributes (d:*, xmlns:d, xmlns:mc, mc:Ignorable) inside XML tags
// while extracting any d:DataContext ViewModel type hint.
std::string SanitizeXamlDesignAttrsForLiveCompile(std::string_view xml, std::string& outVmClassHint) {
    outVmClassHint.clear();
    std::string out;
    out.reserve(xml.size());
    std::size_t i = 0u;
    while (i < xml.size()) {
        if (xml[i] != '<') {
            out.push_back(xml[i++]);
            continue;
        }
        if (xml.compare(i, 4u, "<!--") == 0) {
            const std::size_t endComment = xml.find("-->", i + 4u);
            if (endComment == std::string_view::npos) {
                out.append(xml.substr(i));
                break;
            }
            out.append(xml.substr(i, endComment + 3u - i));
            i = endComment + 3u;
            continue;
        }
        if (i + 1u < xml.size() && (xml[i + 1u] == '/' || xml[i + 1u] == '?' || xml[i + 1u] == '!')) {
            const std::size_t closePos = xml.find('>', i + 1u);
            if (closePos == std::string_view::npos) {
                out.append(xml.substr(i));
                break;
            }
            out.append(xml.substr(i, closePos + 1u - i));
            i = closePos + 1u;
            continue;
        }

        // Parse opening/self-closing element tag
        out.push_back('<');
        ++i;
        while (i < xml.size() && xml[i] != '>' && xml[i] != ' ' && xml[i] != '\t' && xml[i] != '\r' && xml[i] != '\n' && xml[i] != '/') {
            out.push_back(xml[i++]);
        }

        while (i < xml.size() && xml[i] != '>') {
            const std::size_t wsStart = i;
            while (i < xml.size() && (xml[i] == ' ' || xml[i] == '\t' || xml[i] == '\r' || xml[i] == '\n')) {
                ++i;
            }
            if (i >= xml.size()) break;
            if (xml[i] == '>') break;
            if (xml[i] == '/') {
                out.append(xml.substr(wsStart, i - wsStart));
                out.push_back('/');
                ++i;
                continue;
            }

            const std::size_t nameStart = i;
            while (i < xml.size() && xml[i] != '=' && xml[i] != '>' && xml[i] != '/' &&
                   xml[i] != ' ' && xml[i] != '\t' && xml[i] != '\r' && xml[i] != '\n') {
                ++i;
            }
            const std::string_view attrName = xml.substr(nameStart, i - nameStart);
            std::size_t afterName = i;
            while (afterName < xml.size() && (xml[afterName] == ' ' || xml[afterName] == '\t' || xml[afterName] == '\r' || xml[afterName] == '\n')) {
                ++afterName;
            }
            std::string_view attrVal{};
            std::size_t attrEnd = i;
            if (afterName < xml.size() && xml[afterName] == '=') {
                std::size_t vPos = afterName + 1u;
                while (vPos < xml.size() && (xml[vPos] == ' ' || xml[vPos] == '\t' || xml[vPos] == '\r' || xml[vPos] == '\n')) {
                    ++vPos;
                }
                if (vPos < xml.size() && (xml[vPos] == '"' || xml[vPos] == '\'')) {
                    const char q = xml[vPos];
                    const std::size_t qEnd = xml.find(q, vPos + 1u);
                    if (qEnd != std::string_view::npos) {
                        attrVal = xml.substr(vPos + 1u, qEnd - vPos - 1u);
                        attrEnd = qEnd + 1u;
                    } else {
                        attrEnd = xml.size();
                    }
                } else {
                    std::size_t uEnd = vPos;
                    while (uEnd < xml.size() && xml[uEnd] != ' ' && xml[uEnd] != '\t' && xml[uEnd] != '\r' && xml[uEnd] != '\n' && xml[uEnd] != '>' && xml[uEnd] != '/') {
                        ++uEnd;
                    }
                    attrVal = xml.substr(vPos, uEnd - vPos);
                    attrEnd = uEnd;
                }
            }
            i = attrEnd;

            if (attrName == "d:DataContext" && outVmClassHint.empty()) {
                outVmClassHint = ExtractShortTypeIdent(attrVal);
            }
            const bool stripDesignAttr =
                (attrName.size() > 2u && attrName.compare(0u, 2u, "d:") == 0) ||
                attrName == "xmlns:d" ||
                attrName == "xmlns:mc" ||
                attrName == "mc:Ignorable";
            if (!stripDesignAttr) {
                out.append(xml.substr(wsStart, attrEnd - wsStart));
            }
        }
        if (i < xml.size() && xml[i] == '>') {
            out.push_back('>');
            ++i;
        }
    }
    return out;
}

bool LooksLikeViewModelClassName(std::string_view shortName, std::string_view preferredHint) noexcept {
    if (shortName.empty()) return false;
    if (!preferredHint.empty() && shortName == preferredHint) return true;
    return shortName.find("ViewModel") != std::string_view::npos ||
           shortName.find("DataModel") != std::string_view::npos ||
           shortName.find("HudModel") != std::string_view::npos ||
           shortName.find("HudState") != std::string_view::npos ||
           (shortName.size() > 2u && shortName.substr(shortName.size() - 2u) == "Vm");
}

std::string EscapeRealScriptStringLiteral(std::string_view raw) {
    std::string out;
    out.reserve(raw.size() + 4u);
    for (const char c : raw) {
        if (c == '\\' || c == '"') {
            out.push_back('\\');
            out.push_back(c);
        } else if (c == '\n') {
            out += "\\n";
        } else if (c != '\r') {
            out.push_back(c);
        }
    }
    return out;
}

void LoadSandboxSystemFonts(aero::UIResourceStore* store, std::string_view sourceHint) {
#ifdef _WIN32
    if (!store) return;
    auto& fonts = store->Fonts();
    auto tryLoadFont = [&](const char* path, const char* family, bool setDefault) {
        if (const auto* bytes = ReadCachedFontBytes(path)) {
            (void)fonts.LoadTrueTypeFontFromMemory(bytes->data(), bytes->size(), family, setDefault, nullptr);
        }
    };
    // Fast core UI fonts (~1.5 MB total, memory-cached across switches)
    tryLoadFont("C:/Windows/Fonts/segoeui.ttf", "Segoe UI", true);
    tryLoadFont("C:/Windows/Fonts/segoeuib.ttf", "Segoe UI", false);
    tryLoadFont("C:/Windows/Fonts/consola.ttf", "Consolas", false);

    // Load heavier optional/CJK/symbol fonts on demand so switching to Live never stalls on 10MB+ SimHei
    const bool needNonAscii = ContainsNonAscii(sourceHint);
    if (needNonAscii || sourceHint.find("Symbol") != std::string_view::npos) {
        tryLoadFont("C:/Windows/Fonts/seguisym.ttf", "Segoe UI Symbol", false);
    }
    if (needNonAscii || sourceHint.find("SimHei") != std::string_view::npos) {
        tryLoadFont("C:/Windows/Fonts/simhei.ttf", "SimHei", false);
    }
    if (sourceHint.find("Cascadia") != std::string_view::npos) {
        tryLoadFont("C:/Windows/Fonts/CascadiaCode.ttf", "Cascadia Code", false);
        tryLoadFont("C:/Windows/Fonts/CascadiaMono.ttf", "Cascadia Mono", false);
    }
    if (sourceHint.find("JetBrains") != std::string_view::npos) {
        if (ReadCachedFontBytes("C:/Windows/Fonts/JetBrainsMono-Regular.ttf") != nullptr) {
            tryLoadFont("C:/Windows/Fonts/JetBrainsMono-Regular.ttf", "JetBrains Mono", false);
        } else if (ReadCachedFontBytes("C:/Windows/Fonts/CascadiaMono.ttf") != nullptr) {
            tryLoadFont("C:/Windows/Fonts/CascadiaMono.ttf", "JetBrains Mono", false);
        } else {
            tryLoadFont("C:/Windows/Fonts/consola.ttf", "JetBrains Mono", false);
        }
    }
    if (sourceHint.find("Arial") != std::string_view::npos) {
        tryLoadFont("C:/Windows/Fonts/arial.ttf", "Arial", false);
    }
#else
    (void)store;
    (void)sourceHint;
#endif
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
    RegisterStandaloneUiSandboxApi(this, *scriptApi_, &pendingLogs_);
    scriptCompiler_ = std::make_unique<realscript::game::GameScriptCompiler>(*scriptApi_, compilerSession_, nullptr);
}

StandaloneUiPreviewRunner::~StandaloneUiPreviewRunner() {
    Stop(false);
    ResetUiRunnerActions(this, true);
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

void StandaloneUiPreviewRunner::SetSceneScriptAttachments(std::vector<SceneScriptAttachment> attachments) {
    sceneScriptAttachments_ = std::move(attachments);
}

void StandaloneUiPreviewRunner::RebuildSceneScriptRuntime() {
    sceneScriptRt_.reset();
    sceneScriptsStarted_ = false;
    trackedVmComponents_.clear();
    lastSyncedVmValues_.clear();
    if (!scriptVm_) return;
    sceneScriptRt_ = std::make_unique<realscript::game::SceneScriptRuntime>(*scriptVm_);
    sceneScriptRt_->setExecutionMode(realscript::game::SceneExecutionMode::Play);
    std::unordered_set<std::string> attachedTypes;
    for (const auto& att : sceneScriptAttachments_) {
        if (att.entityId == 0u || att.scriptType.empty()) continue;
        if (!att.entityName.empty()) {
            sceneScriptRt_->setEntityName(att.entityId, att.entityName);
        }
        realscript::game::SceneScriptOptions attachOpts{};
        attachOpts.owner = realscript::runtime::Value{
            realscript::runtime::LongValue{static_cast<std::int64_t>(att.entityId)}};
        if (sceneScriptRt_->attachComponent(att.entityId, att.scriptType, attachOpts)) {
            attachedTypes.insert(att.scriptType);
            trackedVmComponents_.emplace_back(att.entityId, att.scriptType);
            for (const auto& [propName, propVal] : att.props) {
                if (propName.empty()) continue;
                if (propVal == "true" || propVal == "false") {
                    (void)sceneScriptRt_->setInspectorMember(
                        att.entityId, att.scriptType, propName,
                        realscript::runtime::Value{propVal == "true"});
                } else {
                    char* endPtr = nullptr;
                    const long long iv = std::strtoll(propVal.c_str(), &endPtr, 10);
                    if (endPtr != propVal.c_str() && *endPtr == '\0') {
                        (void)sceneScriptRt_->setInspectorMember(
                            att.entityId, att.scriptType, propName,
                            realscript::runtime::Value{static_cast<std::int64_t>(iv)});
                    } else {
                        endPtr = nullptr;
                        const double dv = std::strtod(propVal.c_str(), &endPtr);
                        if (endPtr != propVal.c_str() && *endPtr == '\0' && std::isfinite(dv)) {
                            (void)sceneScriptRt_->setInspectorMember(
                                att.entityId, att.scriptType, propName,
                                realscript::runtime::Value{dv});
                        } else {
                            (void)sceneScriptRt_->setInspectorMember(
                                att.entityId, att.scriptType, propName,
                                realscript::runtime::Value{propVal});
                        }
                    }
                }
            }
            (void)sceneScriptRt_->setEntityActive(att.entityId, att.active);
        }
    }

    // Auto-mount standalone ViewModel classes (e.g. HudViewModel in pure UI projects without scene attachments)
    constexpr std::uint64_t kSyntheticVmEntityBase = 990001u;
    std::uint64_t nextVmEid = kSyntheticVmEntityBase;
    for (const auto& canonType : discoveredScriptTypes_) {
        if (attachedTypes.count(canonType) > 0u) continue;
        const std::size_t dot = canonType.find_last_of('.');
        const std::string_view shortName = (dot != std::string::npos)
            ? std::string_view(canonType).substr(dot + 1u)
            : std::string_view(canonType);
        const bool shouldAutoMount =
            LooksLikeViewModelClassName(shortName, preferredVmClassShortName_) ||
            (sceneScriptAttachments_.empty() && hasLiveVmBridge_ && discoveredScriptTypes_.size() == 1u);
        if (!shouldAutoMount) continue;

        const std::uint64_t vmEid = nextVmEid++;
        sceneScriptRt_->setEntityName(vmEid, std::string(shortName));
        realscript::game::SceneScriptOptions attachOpts{};
        attachOpts.owner = realscript::runtime::Value{
            realscript::runtime::LongValue{static_cast<std::int64_t>(vmEid)}};
        if (sceneScriptRt_->attachComponent(vmEid, canonType, attachOpts)) {
            (void)sceneScriptRt_->setEntityActive(vmEid, true);
            attachedTypes.insert(canonType);
            trackedVmComponents_.emplace_back(vmEid, canonType);
        }
    }
}

bool StandaloneUiPreviewRunner::SyncLiveVmToSandboxUi() {
    if (!hasLiveVmBridge_ || discoveredVmProps_.empty() ||
        !sandboxHost_ || !sceneScriptRt_ || !scriptVm_ || trackedVmComponents_.empty()) {
        return false;
    }

    const realscript::runtime::ManagedHeap* progHeap = compiledProgram_.heap().get();
    const realscript::runtime::ManagedHeap* apiHeap = scriptApi_ ? scriptApi_->heap().get() : nullptr;

    bool anyChanged = false;
    for (const auto& prop : discoveredVmProps_) {
        for (const auto& [eid, canonType] : trackedVmComponents_) {
            const auto* compObj = sceneScriptRt_->getComponent(eid, canonType);
            if (!compObj || !compObj->valid()) continue;
            realscript::runtime::RuntimeError err{};
            const auto valOpt = scriptVm_->getMember(*compObj, prop.name, err);
            if (!valOpt.has_value()) continue;
            const auto& val = *valOpt;

            if (prop.kind == LiveVmPropKind::Float) {
                double dv = 0.0;
                float fv = 0.0f;
                std::int64_t iv = 0;
                if (val.tryGetDouble(dv)) {
                    fv = static_cast<float>(dv);
                } else if (val.tryGetFloat(fv)) {
                    // fv populated
                } else if (val.tryGetInt64(iv)) {
                    fv = static_cast<float>(iv);
                } else if (const auto* lv = std::get_if<realscript::runtime::LongValue>(&val)) {
                    fv = static_cast<float>(lv->value);
                } else {
                    continue;
                }
                char keyBuf[48];
                std::snprintf(keyBuf, sizeof(keyBuf), "%.4f", static_cast<double>(fv));
                const std::string keyStr(keyBuf);
                auto& prev = lastSyncedVmValues_[prop.name];
                if (prev != keyStr) {
                    prev = keyStr;
                    anyChanged = sandboxHost_->InvokeScriptFunction(
                        "AeroStudio.LiveBridge.__AeroStudioLiveVmMount.PushFloat",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{prop.name}}},
                         aero::UnifiedValue{aero::FloatValue{fv}}}) || anyChanged;
                }
                break;
            }

            if (prop.kind == LiveVmPropKind::Int) {
                std::int64_t iv = 0;
                double dv = 0.0;
                if (val.tryGetInt64(iv)) {
                    // iv populated
                } else if (const auto* lv = std::get_if<realscript::runtime::LongValue>(&val)) {
                    iv = lv->value;
                } else if (val.tryGetDouble(dv)) {
                    iv = static_cast<std::int64_t>(std::llround(dv));
                } else {
                    continue;
                }
                const std::string keyStr = std::to_string(iv);
                auto& prev = lastSyncedVmValues_[prop.name];
                if (prev != keyStr) {
                    prev = keyStr;
                    anyChanged = sandboxHost_->InvokeScriptFunction(
                        "AeroStudio.LiveBridge.__AeroStudioLiveVmMount.PushInt",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{prop.name}}},
                         aero::UnifiedValue{iv}}) || anyChanged;
                }
                break;
            }

            if (prop.kind == LiveVmPropKind::Bool) {
                bool bv = false;
                if (!val.tryGetBool(bv)) continue;
                const std::string keyStr = bv ? "1" : "0";
                auto& prev = lastSyncedVmValues_[prop.name];
                if (prev != keyStr) {
                    prev = keyStr;
                    anyChanged = sandboxHost_->InvokeScriptFunction(
                        "AeroStudio.LiveBridge.__AeroStudioLiveVmMount.PushBool",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{prop.name}}},
                         aero::UnifiedValue{bv}}) || anyChanged;
                }
                break;
            }

            if (prop.kind == LiveVmPropKind::String) {
                std::string svOut;
                bool gotStr = false;
                if (const auto* sp = std::get_if<std::string>(&val)) {
                    svOut = *sp;
                    gotStr = true;
                } else if (const auto* sv = std::get_if<realscript::runtime::StringValue>(&val)) {
                    svOut = sv->str();
                    gotStr = true;
                } else if (const auto* ref = std::get_if<realscript::runtime::ObjectRef>(&val);
                           ref && ref->valid() && ref->kind == realscript::runtime::ObjectKind::String) {
                    if (progHeap) {
                        if (const auto view = progHeap->stringView(*ref)) {
                            svOut.assign(view->data(), view->size());
                            gotStr = true;
                        }
                    }
                    if (!gotStr && apiHeap) {
                        if (const auto view = apiHeap->stringView(*ref)) {
                            svOut.assign(view->data(), view->size());
                            gotStr = true;
                        }
                    }
                }
                if (!gotStr) continue;
                auto& prev = lastSyncedVmValues_[prop.name];
                if (prev != svOut) {
                    prev = svOut;
                    anyChanged = sandboxHost_->InvokeScriptFunction(
                        "AeroStudio.LiveBridge.__AeroStudioLiveVmMount.PushString",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{prop.name}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{svOut}}}}) || anyChanged;
                }
                break;
            }
        }
    }
    return anyChanged;
}

void StandaloneUiPreviewRunner::SetPreviewResolution(std::uint32_t width, std::uint32_t height) {
    SetPreviewResolutionEx(width, height, dpiScale_);
}

void StandaloneUiPreviewRunner::SetPreviewResolutionEx(
    std::uint32_t logicalWidth,
    std::uint32_t logicalHeight,
    float dpiScale) {
    const float nextDpi = std::clamp(std::isfinite(dpiScale) && dpiScale > 0.0f ? dpiScale : 1.0f, 1.0f, 4.0f);
    const std::uint32_t nextLogicalW = std::clamp(logicalWidth, 64u, 4096u);
    const std::uint32_t nextLogicalH = std::clamp(logicalHeight, 64u, 4096u);
    const std::uint32_t nextPhysW = std::clamp(
        static_cast<std::uint32_t>(std::lround(static_cast<float>(nextLogicalW) * nextDpi)), 64u, 4096u);
    const std::uint32_t nextPhysH = std::clamp(
        static_cast<std::uint32_t>(std::lround(static_cast<float>(nextLogicalH) * nextDpi)), 64u, 4096u);

    const bool dpiChanged = std::fabs(nextDpi - dpiScale_) > 1e-3f;
    const bool sizeChanged = (nextLogicalW != logicalWidth_ || nextLogicalH != logicalHeight_ ||
                              nextPhysW != width_ || nextPhysH != height_);
    logicalWidth_ = nextLogicalW;
    logicalHeight_ = nextLogicalH;
    dpiScale_ = nextDpi;
    width_ = nextPhysW;
    height_ = nextPhysH;

    if (sandboxHost_ && (dpiChanged || sizeChanged)) {
        if (dpiChanged) {
            sandboxHost_->WindowHost().UpdateDpiScale(dpiScale_);
        }
        sandboxHost_->InjectResize(width_, height_);
        RenderSandboxFrame();
    }
}

bool StandaloneUiPreviewRunner::BuildSandboxCompileInput(
    aero::AeroV3CompileInput& outInput,
    std::string& outEffectiveXaml,
    std::string& outCacheKey) const {
    std::string xamlSource = activeXamlText_;
    const std::filesystem::path relXamlFs = std::filesystem::u8path(entryXamlRelPath_.begin(), entryXamlRelPath_.end());
    std::filesystem::path xamlAbs = projectRoot_.empty()
        ? relXamlFs
        : (projectRoot_ / relXamlFs);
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

    // Strip design-time d:* / mc:Ignorable attributes (while extracting any d:DataContext ViewModel hint)
    std::string vmHint;
    std::string effectiveXaml = SanitizeXamlDesignAttrsForLiveCompile(xamlSource, vmHint);
    preferredVmClassShortName_ = vmHint;
    if (effectiveXaml.find("<Window") == std::string::npos) {
        std::size_t firstTag = effectiveXaml.find('<');
        while (firstTag != std::string::npos && effectiveXaml.compare(firstTag, 4u, "<!--") == 0) {
            const std::size_t endComment = effectiveXaml.find("-->", firstTag + 4u);
            if (endComment == std::string::npos) break;
            firstTag = effectiveXaml.find('<', endComment + 3u);
        }
        std::string body = firstTag != std::string::npos ? effectiveXaml.substr(firstTag) : effectiveXaml;
        const std::size_t openEnd = body.find('>');
        if (openEnd != std::string::npos) {
            const std::size_t xCls = body.find("x:Class");
            if (xCls != std::string::npos && xCls < openEnd) {
                const std::size_t eq = body.find('=', xCls + 7u);
                const std::size_t q1 = (eq != std::string::npos && eq < openEnd) ? body.find_first_of("\"'", eq + 1u) : std::string::npos;
                const std::size_t q2 = (q1 != std::string::npos && q1 < openEnd) ? body.find(body[q1], q1 + 1u) : std::string::npos;
                if (q2 != std::string::npos && q2 < openEnd) {
                    body.erase(xCls, q2 - xCls + 1u);
                }
            }
        }
        effectiveXaml =
            "<Window xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
            "        xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
            "        Title=\"UI Preview\" Background=\"#FF0F172A\">\n" +
            body + "\n</Window>";
    }

    aero::AeroV3CompileInput input{};
    input.includeStdlib = true;
    input.useStdlibDll = !stdlibDllPath_.empty() && std::filesystem::exists(stdlibDllPath_);
    input.stdlibRootDir = AEROGUI_STDLIB_DIR;
    input.stdlibDllPath = ToUtf8GenericStr(stdlibDllPath_);
    {
        auto registerPkgDir = [&](const std::filesystem::path& dir) {
            std::error_code pkgEc;
            if (!dir.empty() && std::filesystem::is_directory(dir, pkgEc)) {
                const std::string dirStr = ToUtf8GenericStr(dir);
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
    input.allowDiskCache = !studioRootDir_.empty();
    if (!studioRootDir_.empty()) {
        input.cacheDir = ToUtf8GenericStr(studioRootDir_ / ".aerocache");
    }
    input.resourceSearchRoot = projectRoot_.empty() ? ToUtf8GenericStr(studioRootDir_) : ToUtf8GenericStr(projectRoot_);
    const auto xamlU8 = xamlAbs.generic_u8string();
    input.xamlPath = std::string(reinterpret_cast<const char*>(xamlU8.data()), xamlU8.size());
    input.xamlContent = effectiveXaml;

    auto extractRootXamlClassShortName = [](std::string_view xml) -> std::string {
        std::size_t firstTag = xml.find('<');
        while (firstTag != std::string_view::npos && xml.compare(firstTag, 4u, "<!--") == 0) {
            const std::size_t endComment = xml.find("-->", firstTag + 4u);
            if (endComment == std::string_view::npos) break;
            firstTag = xml.find('<', endComment + 3u);
        }
        if (firstTag == std::string_view::npos) return {};
        const std::size_t tagEnd = xml.find('>', firstTag);
        if (tagEnd == std::string_view::npos) return {};
        const std::string_view rootOpenTag = xml.substr(firstTag, tagEnd - firstTag);
        const std::size_t pos = rootOpenTag.find("x:Class");
        if (pos == std::string_view::npos) return {};
        const std::size_t eq = rootOpenTag.find('=', pos + 7u);
        if (eq == std::string_view::npos) return {};
        const std::size_t q1 = rootOpenTag.find_first_of("\"'", eq + 1u);
        if (q1 == std::string_view::npos) return {};
        const char quote = rootOpenTag[q1];
        const std::size_t q2 = rootOpenTag.find(quote, q1 + 1u);
        if (q2 == std::string_view::npos || q2 <= q1 + 1u) return {};
        std::string full(rootOpenTag.substr(q1 + 1u, q2 - q1 - 1u));
        const std::size_t dot = full.find_last_of('.');
        return dot != std::string::npos ? full.substr(dot + 1u) : full;
    };
    const std::string activeXamlClass = extractRootXamlClassShortName(effectiveXaml);

    auto extractPartialClassName = [](std::string_view src) -> std::string {
        const std::size_t pPos = src.find("partial class ");
        if (pPos == std::string_view::npos) return {};
        std::size_t i = pPos + 14u;
        while (i < src.size() && (src[i] == ' ' || src[i] == '\t')) ++i;
        const std::size_t start = i;
        while (i < src.size()) {
            const char c = src[i];
            const bool isId = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
            if (!isId) break;
            ++i;
        }
        return std::string(src.substr(start, i - start));
    };

    std::vector<std::pair<std::string, std::string>> nonUiScripts;
    auto processCandidateScript = [&](std::string pathStr, std::string content) {
        if (content.find("import Aero.UI") == std::string::npos) {
            nonUiScripts.emplace_back(std::move(pathStr), std::move(content));
            return;
        }
        const std::string partialCls = extractPartialClassName(content);
        const bool isCodeBehind = (content.find("InitializeComponent(") != std::string::npos) ||
                                  (!partialCls.empty() &&
                                   (content.find(": Window") != std::string::npos ||
                                    content.find(": UserControl") != std::string::npos ||
                                    content.find(": Page") != std::string::npos));
        if (isCodeBehind) {
            if (activeXamlClass.empty() || partialCls != activeXamlClass) {
                return;
            }
        }
        input.scriptSources.push_back(aero::SourceFile{std::move(pathStr), std::move(content)});
    };
    if (!latestScripts_.empty()) {
        for (const auto& s : latestScripts_) {
            processCandidateScript(s.path, s.content);
        }
    } else if (!projectRoot_.empty()) {
        std::error_code ec;
        for (const char* sub : {"ui", "scripts", "anims", "animations"}) {
            const auto dir = projectRoot_ / sub;
            if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) continue;
            for (const auto& entry : std::filesystem::recursive_directory_iterator(dir, ec)) {
                if (entry.is_regular_file(ec) && entry.path().extension() == ".rs") {
                    const auto u8 = entry.path().generic_u8string();
                    processCandidateScript(
                        std::string(reinterpret_cast<const char*>(u8.data()), u8.size()),
                        ReadUtf8File(entry.path()));
                }
            }
        }
    }

    // Discover public ViewModel fields/properties from non-UI scripts and emit observable DataContext bridge
    discoveredVmProps_.clear();
    hasLiveVmBridge_ = false;
    if (!nonUiScripts.empty()) {
        struct RawClassBlock {
            std::string className;
            bool preferred = false;
            std::string body;
        };
        std::vector<RawClassBlock> classBlocks;
        for (const auto& [_, src] : nonUiScripts) {
            std::size_t searchPos = 0u;
            while (searchPos < src.size()) {
                const std::size_t clsPos = src.find("class ", searchPos);
                if (clsPos == std::string::npos) break;
                if (clsPos > 0u && IsIdentCharAscii(src[clsPos - 1u])) {
                    searchPos = clsPos + 6u;
                    continue;
                }
                std::size_t ni = clsPos + 6u;
                while (ni < src.size() && (src[ni] == ' ' || src[ni] == '\t')) ++ni;
                const std::size_t nStart = ni;
                while (ni < src.size() && IsIdentCharAscii(src[ni])) ++ni;
                const std::string clsName = src.substr(nStart, ni - nStart);
                const std::size_t openBrace = src.find('{', ni);
                if (clsName.empty() || openBrace == std::string::npos) break;
                int depth = 1;
                std::size_t ci = openBrace + 1u;
                while (ci < src.size() && depth > 0) {
                    if (src[ci] == '{') ++depth;
                    else if (src[ci] == '}') --depth;
                    ++ci;
                }
                const std::size_t closeBrace = (depth == 0 && ci > openBrace + 1u) ? (ci - 1u) : src.size();
                classBlocks.push_back(RawClassBlock{
                    clsName,
                    LooksLikeViewModelClassName(clsName, preferredVmClassShortName_),
                    src.substr(openBrace + 1u, closeBrace - openBrace - 1u)});
                searchPos = ci;
            }
        }
        std::stable_sort(classBlocks.begin(), classBlocks.end(), [](const RawClassBlock& a, const RawClassBlock& b) {
            return a.preferred && !b.preferred;
        });

        std::unordered_set<std::string> seenProps;
        for (const auto& blk : classBlocks) {
            std::istringstream ls(blk.body);
            std::string rawLine;
            while (std::getline(ls, rawLine)) {
                std::string_view ln = TrimAsciiWs(rawLine);
                if (ln.compare(0u, 7u, "public ") != 0) continue;
                ln = TrimAsciiWs(ln.substr(7u));
                if (ln.compare(0u, 7u, "static ") == 0 || ln.compare(0u, 6u, "const ") == 0 ||
                    ln.compare(0u, 6u, "class ") == 0 || ln.compare(0u, 5u, "void ") == 0) {
                    continue;
                }
                std::size_t tEnd = 0u;
                while (tEnd < ln.size() && IsIdentCharAscii(ln[tEnd])) ++tEnd;
                const std::string_view typeTok = ln.substr(0u, tEnd);
                if (typeTok.empty()) continue;

                LiveVmPropKind kind = LiveVmPropKind::String;
                std::string fallbackLit = "\"\"";
                if (typeTok == "float" || typeTok == "double") {
                    kind = LiveVmPropKind::Float;
                    fallbackLit = "0.0f";
                } else if (typeTok == "int" || typeTok == "long") {
                    kind = LiveVmPropKind::Int;
                    fallbackLit = "0";
                } else if (typeTok == "bool") {
                    kind = LiveVmPropKind::Bool;
                    fallbackLit = "false";
                } else if (typeTok == "string") {
                    kind = LiveVmPropKind::String;
                    fallbackLit = "\"\"";
                } else {
                    continue;
                }

                std::string_view rest = TrimAsciiWs(ln.substr(tEnd));
                std::size_t mEnd = 0u;
                while (mEnd < rest.size() && IsIdentCharAscii(rest[mEnd])) ++mEnd;
                const std::string memberName(rest.substr(0u, mEnd));
                if (memberName.empty()) continue;
                std::string_view tail = TrimAsciiWs(rest.substr(mEnd));
                if (!tail.empty() && tail.front() == '(') {
                    continue; // Method declaration, not a field/property
                }

                // Extract optional initializer literal (`= ...;`)
                const std::size_t eqPos = tail.find('=');
                const std::size_t semiPos = tail.find(';');
                if (eqPos != std::string_view::npos && semiPos != std::string_view::npos && eqPos + 1u < semiPos) {
                    std::string_view initSv = TrimAsciiWs(tail.substr(eqPos + 1u, semiPos - eqPos - 1u));
                    if (kind == LiveVmPropKind::Float) {
                        char* ep = nullptr;
                        const std::string tmpInit(initSv);
                        const double dv = std::strtod(tmpInit.c_str(), &ep);
                        if (ep != tmpInit.c_str() && std::isfinite(dv)) {
                            char fBuf[48];
                            std::snprintf(fBuf, sizeof(fBuf), "%.4ff", dv);
                            fallbackLit = fBuf;
                        }
                    } else if (kind == LiveVmPropKind::Int) {
                        char* ep = nullptr;
                        const std::string tmpInit(initSv);
                        const long long iv = std::strtoll(tmpInit.c_str(), &ep, 10);
                        if (ep != tmpInit.c_str()) {
                            fallbackLit = std::to_string(iv);
                        }
                    } else if (kind == LiveVmPropKind::Bool) {
                        if (initSv == "true" || initSv == "false") {
                            fallbackLit = std::string(initSv);
                        }
                    } else if (kind == LiveVmPropKind::String) {
                        if (initSv.size() >= 2u && initSv.front() == '"' && initSv.back() == '"') {
                            fallbackLit = "\"" + EscapeRealScriptStringLiteral(initSv.substr(1u, initSv.size() - 2u)) + "\"";
                        }
                    }
                }

                if (seenProps.insert(memberName).second) {
                    discoveredVmProps_.push_back(LiveVmPropDesc{memberName, kind, fallbackLit});
                }
            }
        }
    }

    if (!discoveredVmProps_.empty()) {
        hasLiveVmBridge_ = true;
        std::ostringstream bs;
        bs << "module AeroStudio.LiveBridge;\n\nimport Aero.UI;\n\n";
        bs << "public class __AeroStudioLiveVmBridge : ObservableObject {\n";
        for (const auto& p : discoveredVmProps_) {
            const char* rsType = "string";
            if (p.kind == LiveVmPropKind::Float) rsType = "float";
            else if (p.kind == LiveVmPropKind::Int) rsType = "int";
            else if (p.kind == LiveVmPropKind::Bool) rsType = "bool";
            bs << "    public " << rsType << " " << p.name << " = " << p.defaultLiteral << ";\n";
        }
        auto emitSetter = [&](const char* fnName, const char* paramType, LiveVmPropKind matchKind) {
            bs << "\n    public void " << fnName << "(string propName, " << paramType << " val) {\n";
            for (const auto& p : discoveredVmProps_) {
                if (p.kind != matchKind) continue;
                bs << "        if (propName == \"" << p.name << "\") {\n"
                   << "            if (this." << p.name << " == val) { return; }\n"
                   << "            this." << p.name << " = val;\n"
                   << "            this.NotifyPropertyChanged(propName);\n"
                   << "            BindingEngine.Flush();\n"
                   << "            return;\n"
                   << "        }\n";
            }
            bs << "    }\n";
        };
        emitSetter("__SetFloat", "float", LiveVmPropKind::Float);
        emitSetter("__SetInt", "int", LiveVmPropKind::Int);
        emitSetter("__SetBool", "bool", LiveVmPropKind::Bool);
        emitSetter("__SetString", "string", LiveVmPropKind::String);
        bs << "}\n\n"
           << "public class __AeroStudioLiveVmMount {\n"
           << "    private static __AeroStudioLiveVmBridge _bridge = null;\n\n"
           << "    public static void EnsureMounted(object rootObj) {\n"
           << "        if (rootObj == null) { return; }\n"
           << "        if (_bridge == null) { _bridge = new __AeroStudioLiveVmBridge(); }\n"
           << "        UIElement rootEl = rootObj as UIElement;\n"
           << "        if (rootEl != null && rootEl.DataContext == null) {\n"
           << "            rootEl.DataContext = _bridge;\n"
           << "            BindingEngine.Flush();\n"
           << "        }\n"
           << "    }\n"
           << "    public static void PushFloat(string propName, float val) { if (_bridge != null) { _bridge.__SetFloat(propName, val); } }\n"
           << "    public static void PushInt(string propName, int val) { if (_bridge != null) { _bridge.__SetInt(propName, val); } }\n"
           << "    public static void PushBool(string propName, bool val) { if (_bridge != null) { _bridge.__SetBool(propName, val); } }\n"
           << "    public static void PushString(string propName, string val) { if (_bridge != null) { _bridge.__SetString(propName, val); } }\n"
           << "}\n";
        input.scriptSources.push_back(aero::SourceFile{"__aero_studio_vm_bridge.g.rs", bs.str()});
    }
    if (!input.scriptSources.empty()) {
        input.treeShakeStdlib = false;
    }

    std::uint64_t h = 14695981039346656037ull;
    h = Fnv1aUpdate(h, input.xamlPath);
    h = Fnv1aUpdate(h, effectiveXaml);
    for (const auto& s : input.scriptSources) {
        h = Fnv1aUpdate(h, s.path);
        h = Fnv1aUpdate(h, s.content);
    }
    outCacheKey = std::to_string(h) + ":" + std::to_string(effectiveXaml.size()) + ":" + std::to_string(input.scriptSources.size());
    outEffectiveXaml = std::move(effectiveXaml);
    outInput = std::move(input);
    return true;
}

void StandaloneUiPreviewRunner::PrewarmActiveXaml() {
#ifdef _WIN32
    (void)ReadCachedFontBytes("C:/Windows/Fonts/segoeui.ttf");
    (void)ReadCachedFontBytes("C:/Windows/Fonts/segoeuib.ttf");
    (void)ReadCachedFontBytes("C:/Windows/Fonts/consola.ttf");
#endif
    aero::AeroV3CompileInput input{};
    std::string effectiveXaml;
    std::string cacheKey;
    if (!BuildSandboxCompileInput(input, effectiveXaml, cacheKey)) {
        return;
    }
    if (cachedProgramImage_ && cachedProgramKey_ == cacheKey) {
        return;
    }
    aero::AeroCompilerV3 compiler{};
    aero::AeroV3CompileResult res = compiler.Compile(input);
    if (res.succeeded && res.programImage) {
        cachedProgramKey_ = std::move(cacheKey);
        cachedProgramImage_ = std::move(res.programImage);
        cachedRootClassName_ = std::move(res.rootClassName);
    }
}

bool StandaloneUiPreviewRunner::RebuildSandboxUi(std::string* outError) {
    aero::AeroV3CompileInput input{};
    std::string effectiveXaml;
    std::string cacheKey;
    if (!BuildSandboxCompileInput(input, effectiveXaml, cacheKey)) {
        return false;
    }

    if (!cachedProgramImage_ || cachedProgramKey_ != cacheKey) {
        aero::AeroCompilerV3 compiler{};
        aero::AeroV3CompileResult res = compiler.Compile(input);
        if (!res.succeeded || !res.programImage) {
            if (outError) {
                if (!res.diagnostics.empty()) {
                    std::ostringstream ds;
                    for (std::size_t di = 0; di < res.diagnostics.size(); ++di) {
                        if (di > 0) ds << "\n";
                        ds << res.diagnostics[di];
                    }
                    *outError = ds.str();
                } else {
                    *outError = "Failed to compile XAML Live Preview.";
                }
            }
            return false;
        }
        cachedProgramKey_ = std::move(cacheKey);
        cachedProgramImage_ = std::move(res.programImage);
        cachedRootClassName_ = std::move(res.rootClassName);
    }

    aero::AeroAppHostConfig hc{};
    hc.viewportWidth = logicalWidth_;
    hc.viewportHeight = logicalHeight_;
    hc.enableHighDpi = (dpiScale_ > 1.01f);
    hc.dpiScale = dpiScale_;
    hc.headless = true;
    hc.requestedBackend = preferGpuD3D11_ ? aero::RequestedBackend::D3D11 : aero::RequestedBackend::Software;
    hc.preferSoftwareRasterizer = !preferGpuD3D11_;
    if (!projectRoot_.empty()) {
        hc.assetSearchDirs.push_back(ToUtf8GenericStr(projectRoot_));
        hc.assetSearchDirs.push_back(ToUtf8GenericStr(projectRoot_ / "ui"));
    }

    auto nextHost = std::make_unique<aero::AeroAppHost>(hc);
    if (!nextHost->InitializeRuntime()) {
        if (outError) *outError = nextHost->LastError();
        return false;
    }
    LoadSandboxSystemFonts(nextHost->ResourceStore().get(), effectiveXaml);

    if (!nextHost->LoadProgramImage(cachedProgramImage_, cachedRootClassName_)) {
        if (outError) *outError = nextHost->LastError();
        nextHost->Shutdown();
        return false;
    }

    if (sandboxHost_) {
        sandboxHost_->Shutdown();
    }
    sandboxHost_ = std::move(nextHost);
    lastSyncedVmValues_.clear();
    if (hasLiveVmBridge_ && sandboxHost_->RootScriptObject().valid()) {
        (void)sandboxHost_->InvokeScriptFunction(
            "AeroStudio.LiveBridge.__AeroStudioLiveVmMount.EnsureMounted",
            {aero::UnifiedValue{sandboxHost_->RootScriptObject()}});
        (void)SyncLiveVmToSandboxUi();
    }
    pendingFrameCaptures_ = std::max<std::uint32_t>(pendingFrameCaptures_, 2u);
    RenderSandboxFrame();
    return true;
}

bool StandaloneUiPreviewRunner::CaptureSandboxRgba() {
    if (!sandboxHost_) return false;
    auto& winHost = sandboxHost_->WindowHost();
    if (winHost.IsInitialized()) {
        (void)winHost.TickAndPresentFrame(0.0f, true, aero::UiPhase_RenderRecord);
        std::uint32_t capW = 0u;
        std::uint32_t capH = 0u;
        if (winHost.CaptureFramebufferRgba8(latestRgba_, capW, capH) &&
            capW > 0u && capH > 0u &&
            latestRgba_.size() == static_cast<std::size_t>(capW) * static_cast<std::size_t>(capH) * 4u) {
            width_ = capW;
            height_ = capH;
            ++frameRevision_;
            return true;
        }
    }
    if (sandboxHost_->RenderHeadlessRgba(width_, height_, latestRgba_)) {
        ++frameRevision_;
        return true;
    }
    return false;
}

void StandaloneUiPreviewRunner::RenderSandboxFrame() {
    if (!sandboxHost_) return;
    sandboxHost_->StepFrame(1.0f / 60.0f, true);
    (void)CaptureSandboxRgba();
}

bool StandaloneUiPreviewRunner::Start(std::string* outError) {
    if (!compiledProgram_.valid()) {
        std::vector<realscript::compiler::SourceFile> initialSources = latestScripts_;
        if (initialSources.empty() && !projectRoot_.empty()) {
            std::error_code ec;
            for (const char* sub : {"scripts", "anims", "animations", "ui"}) {
                const auto dir = projectRoot_ / sub;
                if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) continue;
                for (const auto& entry : std::filesystem::recursive_directory_iterator(dir, ec)) {
                    if (entry.is_regular_file(ec) && entry.path().extension() == ".rs") {
                        initialSources.push_back(realscript::compiler::SourceFile{
                            ToUtf8GenericStr(entry.path()),
                            ReadUtf8File(entry.path())});
                    }
                }
            }
        }
        if (!initialSources.empty()) {
            (void)HotReloadScripts(initialSources);
        }
    }
    if (!RebuildSandboxUi(outError)) {
        return false;
    }
    if (compiledProgram_.valid()) {
        scriptVm_ = std::make_unique<realscript::game::ScriptRuntime>(compiledProgram_);
        RebuildSceneScriptRuntime();
        if (sceneScriptRt_) {
            sceneScriptRt_->start();
            sceneScriptsStarted_ = true;
            if (SyncLiveVmToSandboxUi()) {
                RenderSandboxFrame();
            }
        }
    }
    pendingFrameCaptures_ = std::max<std::uint32_t>(pendingFrameCaptures_, 2u);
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
    if (sceneScriptRt_) {
        if (!sceneScriptsStarted_) {
            sceneScriptRt_->start();
            sceneScriptsStarted_ = true;
        }
        sceneScriptRt_->update(static_cast<double>(dtSeconds));
        (void)SyncLiveVmToSandboxUi();
    }
    sandboxHost_->StepFrame(dtSeconds, true);
    ClearUiRunnerFrameEdges(this);
    (void)CaptureSandboxRgba();
}

void StandaloneUiPreviewRunner::Stop(bool keepChanges) {
    (void)keepChanges;
    ResetUiRunnerActions(this, false);
    sceneScriptRt_.reset();
    sceneScriptsStarted_ = false;
    trackedVmComponents_.clear();
    lastSyncedVmValues_.clear();
    pendingFrameCaptures_ = 0u;
    scriptVm_.reset();
    if (sandboxHost_) {
        sandboxHost_->Shutdown();
        sandboxHost_.reset();
    }
    state_ = RuntimeSessionState::Stopped;
}

void StandaloneUiPreviewRunner::Tick(float dtSeconds) {
    if (state_ != RuntimeSessionState::Running || !sandboxHost_) return;
    bool vmChanged = false;
    if (sceneScriptRt_) {
        if (!sceneScriptsStarted_) {
            sceneScriptRt_->start();
            sceneScriptsStarted_ = true;
        }
        if (state_ == RuntimeSessionState::Running) {
            sceneScriptRt_->update(static_cast<double>(dtSeconds));
        }
        vmChanged = SyncLiveVmToSandboxUi();
    }
    const bool preDirty = sandboxHost_->World().HasAnyDirty();
    sandboxHost_->StepFrame(dtSeconds, vmChanged || pendingFrameCaptures_ > 0u || preDirty);
    const bool postDirty = sandboxHost_->World().HasAnyDirty();
    ClearUiRunnerFrameEdges(this);
    if (vmChanged || pendingFrameCaptures_ > 0u || preDirty || postDirty ||
        sandboxHost_->AnimEngine().HasActiveAnimations()) {
        if (pendingFrameCaptures_ > 0u) {
            --pendingFrameCaptures_;
        }
        (void)CaptureSandboxRgba();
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
        compiledProgram_ = {};
        metadata_ = realscript::game::ScriptMetadataRegistry{};
        discoveredScriptTypes_.clear();
        if (state_ != RuntimeSessionState::Stopped) {
            sceneScriptRt_.reset();
            sceneScriptsStarted_ = false;
            scriptVm_.reset();
            if (hasUiScripts) {
                std::string uiErr;
                if (!RebuildSandboxUi(&uiErr) && !uiErr.empty()) {
                    stats.diagnostics.push_back("[UI] " + uiErr);
                    return stats;
                }
                stats.updatedInstances = 1u;
            }
        }
        const auto t1 = std::chrono::steady_clock::now();
        stats.compileAndReloadMs = std::chrono::duration<double, std::milli>(t1 - t0).count();
        stats.succeeded = true;
        return stats;
    }

    realscript::game::GameCompileOptions opts{};
    opts.optimizationLevel = realscript::game::GameOptimizationLevel::O0;
    opts.session = compilerSession_;
    PrependBehaviorSdkIfMissing(effective);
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
            if (mod.name == "Aero.Engine" || mod.name == "Aero.Runtime" ||
                mod.name == "Aero.Behavior" || mod.name.rfind("RealScript", 0) == 0) {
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
        RebuildSceneScriptRuntime();
        std::string uiErr;
        if ((hasUiScripts || hasLiveVmBridge_ || !discoveredScriptTypes_.empty()) &&
            !RebuildSandboxUi(&uiErr) && !uiErr.empty()) {
            stats.diagnostics.push_back("[UI] " + uiErr);
            return stats;
        }
        if (sceneScriptRt_) {
            sceneScriptRt_->start();
            sceneScriptsStarted_ = true;
            if (SyncLiveVmToSandboxUi()) {
                RenderSandboxFrame();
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
    const float vpW = static_cast<float>(std::max<std::uint32_t>(sandboxHost_->Config().viewportWidth, 1u));
    const float vpH = static_cast<float>(std::max<std::uint32_t>(sandboxHost_->Config().viewportHeight, 1u));
    const float px = std::clamp(ev.normX, 0.0f, 1.0f) * vpW;
    const float py = std::clamp(ev.normY, 0.0f, 1.0f) * vpH;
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
    pendingFrameCaptures_ = std::max<std::uint32_t>(pendingFrameCaptures_, 2u);
    RenderSandboxFrame();
}

void StandaloneUiPreviewRunner::SendInputAction(std::string_view action, bool pressed) {
    UpdateUiRunnerAction(this, action, pressed);
    pendingFrameCaptures_ = std::max<std::uint32_t>(pendingFrameCaptures_, 2u);
    if (pressed) {
        pendingLogs_.push_back({0, "UI Action triggered: " + std::string(action)});
    }
}

void StandaloneUiPreviewRunner::SendInputKey(std::uint16_t aeroKeyCode, bool pressed) {
    if (state_ != RuntimeSessionState::Running || !sandboxHost_) return;
    sandboxHost_->InjectKey(static_cast<aero::KeyCode>(aeroKeyCode), pressed);
    pendingFrameCaptures_ = std::max<std::uint32_t>(pendingFrameCaptures_, 2u);
    RenderSandboxFrame();
}

std::vector<RuntimeLogItem> StandaloneUiPreviewRunner::DrainLogs() {
    std::vector<RuntimeLogItem> out = std::move(pendingLogs_);
    pendingLogs_.clear();
    return out;
}

std::string StandaloneUiPreviewRunner::AmbientScriptStubs() const {
    if (scriptApi_) {
        return BuildEngineAmbientStubText(*scriptApi_);
    }
    realscript::game::GameApi fallbackApi;
    RegisterEngineScriptSdkStubs(fallbackApi);
    return BuildEngineAmbientStubText(fallbackApi);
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
    if (compiledProgram_.valid()) {
        debugger.BindProgram(compiledProgram_.program(), scriptApi_ ? scriptApi_->heap() : nullptr);
        if (scriptVm_) {
            debugger.AttachToScriptRuntime(*scriptVm_);
            return true;
        }
        return false;
    }
    if (sandboxHost_ && sandboxHost_->Program()) {
        const auto* interp = sandboxHost_->ScriptInterpreter();
        debugger.BindProgram(sandboxHost_->Program(), interp ? interp->heap() : nullptr);
        return true;
    }
    return false;
}

void StandaloneUiPreviewRunner::OnViewportResized(const ViewportResizeDesc& desc) {
    preferGpuD3D11_ = (desc.hostUiBackend == aero::BackendKind::D3D11 && desc.hostNativeDevice != nullptr);
    const float nextDpi = std::clamp(std::isfinite(desc.dpiScale) && desc.dpiScale > 0.0f ? desc.dpiScale : 1.0f, 1.0f, 4.0f);
    const std::uint32_t lw = desc.logicalWidth > 0u
        ? desc.logicalWidth
        : (desc.physicalWidth > 0u ? static_cast<std::uint32_t>(std::lround(static_cast<float>(desc.physicalWidth) / nextDpi)) : logicalWidth_);
    const std::uint32_t lh = desc.logicalHeight > 0u
        ? desc.logicalHeight
        : (desc.physicalHeight > 0u ? static_cast<std::uint32_t>(std::lround(static_cast<float>(desc.physicalHeight) / nextDpi)) : logicalHeight_);
    if (lw >= 64u && lh >= 64u) {
        SetPreviewResolutionEx(lw, lh, nextDpi);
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
namespace {

struct CachedBridgeCameraState {
    bool valid = false;
    float px = 0.0f;
    float py = 3.5f;
    float pz = 8.5f;
    float tx = 0.0f;
    float ty = 0.5f;
    float tz = 0.0f;
    float fov = 60.0f;
    float orthoHalfHeight = 6.0f;
    bool ortho = false;
};

struct BridgeShmEntry {
    const aero_bridge::shm::ShmSharedHeader* header = nullptr;
    CachedBridgeCameraState camera{};
};

std::mutex& BridgeShmRegistryMutex() noexcept {
    static std::mutex sMutex;
    return sMutex;
}

std::unordered_map<const ExternalProcessRuntimeBridge*, BridgeShmEntry>& BridgeShmRegistry() noexcept {
    static std::unordered_map<const ExternalProcessRuntimeBridge*, BridgeShmEntry> sMap;
    return sMap;
}

void RegisterBridgeShmHeader(
    const ExternalProcessRuntimeBridge* self,
    const aero_bridge::shm::ShmSharedHeader* header) {
    std::lock_guard<std::mutex> lock(BridgeShmRegistryMutex());
    BridgeShmRegistry()[self].header = header;
}

void UnregisterBridgeShmHeader(const ExternalProcessRuntimeBridge* self, bool eraseAll) {
    std::lock_guard<std::mutex> lock(BridgeShmRegistryMutex());
    auto& reg = BridgeShmRegistry();
    if (eraseAll) {
        reg.erase(self);
    } else if (auto it = reg.find(self); it != reg.end()) {
        it->second.header = nullptr;
    }
}

void SaveBridgeCameraState(const ExternalProcessRuntimeBridge* self, const CachedBridgeCameraState& cam) {
    std::lock_guard<std::mutex> lock(BridgeShmRegistryMutex());
    BridgeShmRegistry()[self].camera = cam;
}

CachedBridgeCameraState LoadBridgeCameraState(const ExternalProcessRuntimeBridge* self) {
    std::lock_guard<std::mutex> lock(BridgeShmRegistryMutex());
    const auto& reg = BridgeShmRegistry();
    if (const auto it = reg.find(self); it != reg.end()) {
        return it->second.camera;
    }
    return {};
}

} // namespace

struct ExternalBridgeLiveTelemetry {
    bool shmOpen = false;
    std::uint32_t liveEntityCount = 0u;
    std::uint32_t rhiDrawCalls = 0u;
    float cpuSimMs = 0.0f;
    std::uint64_t publishedFrameRev = 0u;
};

bool QueryExternalBridgeLiveTelemetry(
    const ExternalProcessRuntimeBridge* bridge,
    ExternalBridgeLiveTelemetry& outTelemetry) noexcept {
    outTelemetry = ExternalBridgeLiveTelemetry{};
    if (!bridge || !bridge->IsConnected()) return false;
    std::lock_guard<std::mutex> lock(BridgeShmRegistryMutex());
    const auto& reg = BridgeShmRegistry();
    const auto it = reg.find(bridge);
    if (it == reg.end() || it->second.header == nullptr) {
        return false;
    }
    const auto* hdr = it->second.header;
    outTelemetry.shmOpen = true;
    outTelemetry.liveEntityCount = hdr->liveEntityCount.load(std::memory_order_relaxed);
    outTelemetry.rhiDrawCalls = hdr->rhiDrawCalls.load(std::memory_order_relaxed);
    outTelemetry.cpuSimMs = hdr->cpuSimMs;
    outTelemetry.publishedFrameRev = hdr->publishedFrameRev.load(std::memory_order_acquire);
    return true;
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

struct ExternalProcessRuntimeBridge::PipeRequest {
#ifdef _WIN32
    PipeRequest(HANDLE pipe, std::string_view line) : pipe_(pipe), message_(line) {
        message_.push_back('\n');
        io_.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    }
    ~PipeRequest() {
        if (pending_) {
            CancelIoEx(pipe_, &io_);
            DWORD ignored = 0;
            GetOverlappedResult(pipe_, &io_, &ignored, TRUE);
        }
        if (io_.hEvent) CloseHandle(io_.hEvent);
    }

    // One request owns the byte stream until its complete newline-delimited response.
    bool Advance(bool wait) {
        started = true;
        if (!io_.hEvent) return true;
        for (;;) {
            DWORD bytes = 0;
            if (!pending_) {
                ResetEvent(io_.hEvent);
                const bool writing = sent_ < message_.size();
                const BOOL ok = writing
                    ? WriteFile(pipe_, message_.data() + sent_,
                          static_cast<DWORD>(std::min<std::size_t>(message_.size() - sent_, sizeof(chunk_))),
                          nullptr, &io_)
                    : ReadFile(pipe_, chunk_, sizeof(chunk_), nullptr, &io_);
                if (!ok && GetLastError() != ERROR_IO_PENDING) return true;
                pending_ = true;
            }
            if (!GetOverlappedResult(pipe_, &io_, &bytes, wait ? TRUE : FALSE)) {
                if (GetLastError() == ERROR_IO_INCOMPLETE) return false;
                pending_ = false;
                return true;
            }
            pending_ = false;
            if (bytes == 0) return true;
            if (sent_ < message_.size()) {
                sent_ += bytes;
                continue;
            }
            const auto* newline = static_cast<const char*>(std::memchr(chunk_, '\n', bytes));
            response.append(chunk_, newline ? static_cast<std::size_t>(newline - chunk_) : bytes);
            if (newline) {
                if (!response.empty() && response.back() == '\r') response.pop_back();
                succeeded = true;
                return true;
            }
        }
    }

    std::string response;
    bool succeeded = false;
    bool started = false;
    const std::chrono::steady_clock::time_point startedAt = std::chrono::steady_clock::now();

private:
    HANDLE pipe_;
    OVERLAPPED io_{};
    bool pending_ = false;
    std::size_t sent_ = 0;
    std::string message_;
    char chunk_[65536];
#endif
};

ExternalProcessRuntimeBridge::ExternalProcessRuntimeBridge() = default;

ExternalProcessRuntimeBridge::~ExternalProcessRuntimeBridge() {
    DisconnectAndTerminate();
    UnregisterBridgeShmHeader(this, true);
}

std::string ExternalProcessRuntimeBridge::SendRpcRequest(std::string_view jsonLine) {
#ifdef _WIN32
    if (!connected_ || playRequest_) return {};
    PipeRequest request(static_cast<HANDLE>(pipeHandle_), jsonLine);
    (void)request.Advance(true);
    if (!request.succeeded) {
        connected_ = false;
        return {};
    }
    return std::move(request.response);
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
    launchedHostExe_ = hostExe;
    launchedProjectRoot_ = projectRoot;
    launchedExtraArgs_ = std::string(extraArgs);
    launchedSchemaRegistry_ = targetSchemaRegistry;

    const std::uint64_t seqId = ++nextRpcId_;
    const std::string pipeId = "aerostudio_ipc_" + std::to_string(GetCurrentProcessId()) + "_" + std::to_string(seqId);
    const std::string shmId = "aerostudio_shm_" + std::to_string(GetCurrentProcessId()) + "_" + std::to_string(seqId);
    std::string cmdLine = "\"" + hostExe.string() + "\" --aero-ipc " + pipeId + " --aero-shm " + shmId;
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
    childProcessId_ = static_cast<std::uint32_t>(pi.dwProcessId);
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
    bool childExited = false;
    for (int i = 0; i < 440; ++i) {
        hPipe = CreateFileA(fullPipe.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
            FILE_FLAG_OVERLAPPED, nullptr);
        if (hPipe != INVALID_HANDLE_VALUE) break;
        if (childProcessHandle_ && (i % 4) == 0 &&
            WaitForSingleObject(static_cast<HANDLE>(childProcessHandle_), 0) == WAIT_OBJECT_0) {
            childExited = true;
            break;
        }
        Sleep(i < 40 ? 2 : 15);
    }
    if (hPipe == INVALID_HANDLE_VALUE) {
        if (outError) {
            *outError = childExited
                ? ("Runtime host process exited before opening IPC pipe: " + fullPipe)
                : ("Timed out connecting to runtime IPC pipe: " + fullPipe);
        }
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
    if (remoteAmbientStubs_.empty()) {
        realscript::game::GameApi fallbackApi;
        RegisterEngineScriptSdkStubs(fallbackApi);
        remoteAmbientStubs_ = BuildEngineAmbientStubText(fallbackApi);
    } else if (remoteAmbientStubs_.find("module Aero.Behavior;") == std::string::npos) {
        remoteAmbientStubs_ += "\n";
        remoteAmbientStubs_ += BuildBehaviorSdkSourceFile().content;
        remoteAmbientStubs_ += "\n";
    }
    if (const auto* shm = parsed->find("shmName"); shm && shm->isString() && !shm->stringValue().empty()) {
        if (shmChannel_.AttachClient(shm->stringValue())) {
            RegisterBridgeShmHeader(this, shmChannel_.Header());
        }
    }
    if (targetSchemaRegistry) {
        if (const auto* schemas = parsed->find("componentSchemas"); schemas && schemas->isArray()) {
            (void)targetSchemaRegistry->RegisterSchemasFromJson(schemas->dump(), nullptr);
        }
    }
    pendingLogs_.push_back({
        0,
        "Connected to external runtime '" + remoteEngineName_ + "' [" + remoteRhiBackend_ +
            (shmChannel_.IsOpen() ? " + SHM Ring" : "") + "]"});
    return true;
#else
    (void)pipeName; (void)targetSchemaRegistry; (void)outError;
    return false;
#endif
}

void ExternalProcessRuntimeBridge::DisconnectAndTerminate() noexcept {
    const bool interruptedPlay = IsStartingPlay();
    playRequest_.reset();
    cancelPlayStart_ = false;
    stopRestoreSceneText_.clear();
    pendingViewportResize_ = false;
    ReleaseSharedD3dResources();
    UnregisterBridgeShmHeader(this, false);
    shmChannel_.Close();
#ifdef _WIN32
    if (connected_ && !interruptedPlay && pipeHandle_ && pipeHandle_ != INVALID_HANDLE_VALUE) {
        (void)SendRpcRequest("{\"id\":999999,\"method\":\"shutdown\"}");
    }
    if (pipeHandle_ && pipeHandle_ != INVALID_HANDLE_VALUE) {
        CloseHandle(static_cast<HANDLE>(pipeHandle_));
    }
    pipeHandle_ = nullptr;
    connected_ = false;

    if (childProcessHandle_) {
        HANDLE hProc = static_cast<HANDLE>(childProcessHandle_);
        if (interruptedPlay || WaitForSingleObject(hProc, 1500) == WAIT_TIMEOUT) {
            TerminateProcess(hProc, 0);
        }
        CloseHandle(hProc);
        childProcessHandle_ = nullptr;
    }
#endif
    childProcessId_ = 0u;
    state_ = RuntimeSessionState::Stopped;
}

std::uint64_t ExternalProcessRuntimeBridge::ProcessedSharedMemoryCommands() const noexcept {
    if (const auto* hdr = shmChannel_.Header()) {
        return hdr->processedShmCmdCount.load(std::memory_order_acquire);
    }
    return 0u;
}

bool ExternalProcessRuntimeBridge::NeedsDaemonRecovery() const noexcept {
#ifdef _WIN32
    return !IsStartingPlay() && runMode_ == RuntimeRunMode::LaunchExternalHost &&
           childProcessHandle_ && !launchedHostExe_.empty() &&
           (!connected_ || WaitForSingleObject(static_cast<HANDLE>(childProcessHandle_), 0) == WAIT_OBJECT_0);
#else
    return false;
#endif
}

bool ExternalProcessRuntimeBridge::CheckAndRecoverDaemon(std::string_view fallbackSceneText) {
#ifdef _WIN32
    if (!NeedsDaemonRecovery()) return false;
    HANDLE hProc = static_cast<HANDLE>(childProcessHandle_);

    CachedBridgeCameraState savedCam = LoadBridgeCameraState(this);
    if (const auto* hdr = shmChannel_.Header()) {
        savedCam.px = hdr->cameraPos[0];
        savedCam.py = hdr->cameraPos[1];
        savedCam.pz = hdr->cameraPos[2];
        savedCam.ortho = (hdr->runtimeFlags.load(std::memory_order_relaxed) & 4u) != 0u;
        savedCam.valid = true;
    }

    const auto savedExe = launchedHostExe_;
    const auto savedProj = launchedProjectRoot_;
    const auto savedArgs = launchedExtraArgs_;
    auto* savedSchemas = launchedSchemaRegistry_;
    const auto savedSceneArg = lastLoadedSceneArg_;
    const bool savedSceneRaw = lastLoadedSceneWasRawText_;
    const std::uint32_t savedW = width_;
    const std::uint32_t savedH = height_;
    const std::uint32_t nextCrashCount = crashRecoveryCount_ + 1u;

    ReleaseSharedD3dResources();
    UnregisterBridgeShmHeader(this, false);
    shmChannel_.Close();
    if (pipeHandle_ && pipeHandle_ != INVALID_HANDLE_VALUE) {
        CloseHandle(static_cast<HANDLE>(pipeHandle_));
    }
    pipeHandle_ = nullptr;
    connected_ = false;
    if (WaitForSingleObject(hProc, 0) == WAIT_TIMEOUT) TerminateProcess(hProc, 0);
    CloseHandle(hProc);
    childProcessHandle_ = nullptr;
    childProcessId_ = 0u;
    state_ = RuntimeSessionState::Stopped;

    if (!LaunchHostProcess(savedExe, savedProj, savedArgs, savedSchemas, nullptr)) {
        crashRecoveryCount_ = nextCrashCount;
        return false;
    }
    crashRecoveryCount_ = nextCrashCount;
    if (savedW >= 16u && savedH >= 16u) {
        width_ = savedW;
        height_ = savedH;
        (void)SendRpcRequest(
            "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"resize_viewport\",\"width\":" +
            std::to_string(width_) + ",\"height\":" + std::to_string(height_) + "}");
    }
    if (!fallbackSceneText.empty()) {
        (void)SyncLoadScene(fallbackSceneText, true);
    } else if (!savedSceneArg.empty()) {
        (void)SyncLoadScene(savedSceneArg, savedSceneRaw);
    }
    if (savedCam.valid) {
        SaveBridgeCameraState(this, savedCam);
        char camRpc[320]{};
        std::snprintf(
            camRpc,
            sizeof(camRpc),
            "{\"id\":%llu,\"method\":\"set_camera\",\"px\":%.4f,\"py\":%.4f,\"pz\":%.4f,\"tx\":%.4f,\"ty\":%.4f,\"tz\":%.4f,\"fov\":%.2f,\"orthoHalfHeight\":%.4f,\"ortho\":%s}",
            static_cast<unsigned long long>(++nextRpcId_),
            savedCam.px, savedCam.py, savedCam.pz,
            savedCam.tx, savedCam.ty, savedCam.tz,
            savedCam.fov,
            savedCam.orthoHalfHeight,
            savedCam.ortho ? "true" : "false");
        (void)SendRpcRequest(camRpc);
    }
    pendingLogs_.push_back({
        1,
        "Daemon process crashed; auto-restarted aero_runtime_host (#" + std::to_string(crashRecoveryCount_) + ")"});
    return true;
#else
    (void)fallbackSceneText;
    return false;
#endif
}

bool ExternalProcessRuntimeBridge::SyncLoadScene(std::string_view sceneRelOrText, bool isRawText) {
    if (!connected_ || IsStartingPlay()) return false;
    lastLoadedSceneArg_ = std::string(sceneRelOrText);
    lastLoadedSceneWasRawText_ = isRawText;
    const std::string field = isRawText ? "sceneText" : "path";
    const std::string resp = SendRpcRequest(
        "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"load_scene\",\"" + field + "\":\"" +
        JsonEscapeSimple(sceneRelOrText) + "\"}");
    return resp.find("\"ok\":true") != std::string::npos;
}

bool ExternalProcessRuntimeBridge::SyncPatchBinaryField(
    std::uint64_t entityId,
    std::uint32_t componentTypeHash,
    std::uint16_t fieldOffset,
    const void* bytes,
    std::uint16_t byteSize) {
    if (!connected_ || IsStartingPlay() || !shmChannel_.IsOpen() || !bytes || byteSize == 0u || byteSize > 256u) {
        return false;
    }
    aero_bridge::shm::ShmPatchFieldBinaryPayload hdr{};
    hdr.entityId = entityId;
    hdr.componentTypeHash = componentTypeHash;
    hdr.fieldOffset = fieldOffset;
    hdr.byteSize = byteSize;

    std::uint8_t packet[sizeof(hdr) + 256u]{};
    std::memcpy(packet, &hdr, sizeof(hdr));
    std::memcpy(packet + sizeof(hdr), bytes, byteSize);
    return shmChannel_.PushCommand(
        aero_bridge::shm::ShmOpCode::PatchFieldBinary,
        packet,
        static_cast<std::uint32_t>(sizeof(hdr) + byteSize));
}

bool ExternalProcessRuntimeBridge::SyncPatchProperty(std::uint64_t entityId, std::string_view propPath, std::string_view value) {
    if (!connected_) return false;
    if (entityId == 0u && propPath == "__editor_camera") {
        float vals[9]{0.0f, 3.5f, 8.5f, 0.0f, 0.5f, 0.0f, 60.0f, 0.0f, 6.0f};
        std::size_t idx = 0u;
        std::size_t pos = 0u;
        while (pos < value.size() && idx < 9u) {
            const std::size_t sep = value.find(',', pos);
            const std::string tok(sep == std::string_view::npos ? value.substr(pos) : value.substr(pos, sep - pos));
            vals[idx++] = std::strtof(tok.c_str(), nullptr);
            if (sep == std::string_view::npos) break;
            pos = sep + 1u;
        }
        CachedBridgeCameraState cam{};
        cam.valid = true;
        cam.px = vals[0]; cam.py = vals[1]; cam.pz = vals[2];
        cam.tx = vals[3]; cam.ty = vals[4]; cam.tz = vals[5];
        cam.fov = vals[6] > 1.0f ? vals[6] : 60.0f;
        cam.ortho = (vals[7] > 0.5f);
        cam.orthoHalfHeight = std::clamp(vals[8] > 0.1f ? vals[8] : 6.0f, 0.25f, 150.0f);
        SaveBridgeCameraState(this, cam);
        char camRpc[320]{};
        std::snprintf(
            camRpc,
            sizeof(camRpc),
            "{\"id\":%llu,\"method\":\"set_camera\",\"px\":%.4f,\"py\":%.4f,\"pz\":%.4f,\"tx\":%.4f,\"ty\":%.4f,\"tz\":%.4f,\"fov\":%.2f,\"orthoHalfHeight\":%.4f,\"ortho\":%s}",
            static_cast<unsigned long long>(++nextRpcId_),
            cam.px, cam.py, cam.pz, cam.tx, cam.ty, cam.tz, cam.fov, cam.orthoHalfHeight,
            cam.ortho ? "true" : "false");
        const std::string resp = SendRpcRequest(camRpc);
        return resp.find("\"ok\":true") != std::string::npos;
    }
    const std::string resp = SendRpcRequest(
        "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"patch_property\",\"entityId\":" +
        std::to_string(entityId) + ",\"path\":\"" + JsonEscapeSimple(propPath) + "\",\"value\":\"" +
        JsonEscapeSimple(value) + "\"}");
    return resp.find("\"ok\":true") != std::string::npos;
}

bool ExternalProcessRuntimeBridge::SyncPaintTileChunk(
    std::uint64_t entityId,
    int layerIdx,
    int chunkX,
    int chunkY,
    int chunkSize,
    const int* cells,
    std::size_t count) {
    if (!connected_ || IsStartingPlay() || !shmChannel_.IsOpen() || !cells || chunkSize <= 0 || chunkSize > 64) {
        return false;
    }
    const std::size_t expected = static_cast<std::size_t>(chunkSize) * static_cast<std::size_t>(chunkSize);
    if (count < expected) return false;

    aero_bridge::shm::ShmPaintTileChunkPayload hdr{};
    hdr.entityId = entityId;
    hdr.layerIdx = static_cast<std::int32_t>(layerIdx);
    hdr.chunkX = static_cast<std::int32_t>(chunkX);
    hdr.chunkY = static_cast<std::int32_t>(chunkY);
    hdr.chunkSize = static_cast<std::int32_t>(chunkSize);

    std::vector<std::uint8_t> packet(sizeof(hdr) + expected * sizeof(std::int32_t));
    std::memcpy(packet.data(), &hdr, sizeof(hdr));
    auto* dstInts = reinterpret_cast<std::int32_t*>(packet.data() + sizeof(hdr));
    for (std::size_t i = 0u; i < expected; ++i) {
        dstInts[i] = static_cast<std::int32_t>(cells[i]);
    }
    return shmChannel_.PushCommand(
        aero_bridge::shm::ShmOpCode::PaintTileChunk,
        packet.data(),
        static_cast<std::uint32_t>(packet.size()));
}

bool ExternalProcessRuntimeBridge::EnumerateLiveSceneTree(std::vector<LiveRuntimeEntityNode>& outNodes) {
    outNodes.clear();
    if (!connected_) return false;
    const std::string resp = SendRpcRequest(
        "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"enumerate_tree\"}");
    std::string parseErr;
    const auto parsed = realscript::tooling::Json::parse(resp, parseErr);
    if (!parsed.has_value() || !parsed->isObject()) return false;
    if (const auto* ej = parsed->find("ejected"); ej && ej->isBool()) {
        cameraEjected_ = ej->boolValue();
    }
    const auto* arr = parsed->find("nodes");
    if (!arr || !arr->isArray()) return false;
    outNodes.reserve(arr->arrayValue().size());
    for (const auto& item : arr->arrayValue()) {
        if (!item.isObject()) continue;
        LiveRuntimeEntityNode n{};
        if (const auto* v = item.find("id"); v && v->isNumber()) n.id = static_cast<std::uint64_t>(v->integerValue(0));
        if (const auto* v = item.find("parentId"); v && v->isNumber()) n.parentId = static_cast<std::uint64_t>(v->integerValue(0));
        if (const auto* v = item.find("name"); v && v->isString()) n.name = v->stringValue();
        if (const auto* v = item.find("uniqueName"); v && v->isString()) n.uniqueName = v->stringValue();
        if (const auto* v = item.find("active"); v && v->isBool()) n.active = v->boolValue();
        if (const auto* v = item.find("locked"); v && v->isBool()) n.locked = v->boolValue();
        if (const auto* v = item.find("isPrefab"); v && v->isBool()) n.isPrefab = v->boolValue();
        if (const auto* v = item.find("isRuntimeSpawned"); v && v->isBool()) n.isRuntimeSpawned = v->boolValue();
        if (const auto* cards = item.find("cards"); cards && cards->isArray()) {
            for (const auto& c : cards->arrayValue()) {
                if (c.isString()) n.attachedCardIds.push_back(c.stringValue());
            }
        }
        if (n.id != 0u) outNodes.push_back(std::move(n));
    }
    return true;
}

bool ExternalProcessRuntimeBridge::InspectLiveEntity(std::uint64_t entityId, LiveRuntimeInspectData& outData) {
    outData = LiveRuntimeInspectData{};
    if (!connected_ || entityId == 0u) return false;
    const std::string resp = SendRpcRequest(
        "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"inspect_live_entity\",\"entityId\":" +
        std::to_string(entityId) + "}");
    std::string parseErr;
    const auto parsed = realscript::tooling::Json::parse(resp, parseErr);
    if (!parsed.has_value() || !parsed->isObject()) return false;
    if (const auto* ok = parsed->find("ok"); !ok || !ok->isBool() || !ok->boolValue()) return false;
    outData.entityId = entityId;
    if (const auto* v = parsed->find("name"); v && v->isString()) outData.name = v->stringValue();
    if (const auto* v = parsed->find("active"); v && v->isBool()) outData.active = v->boolValue();
    if (const auto* v = parsed->find("isRuntimeSpawned"); v && v->isBool()) outData.isRuntimeSpawned = v->boolValue();
    auto readVec3 = [&](const char* key, float dst[3]) {
        if (const auto* arr = parsed->find(key); arr && arr->isArray() && arr->arrayValue().size() >= 3u) {
            for (int i = 0; i < 3; ++i) dst[i] = static_cast<float>(arr->arrayValue()[static_cast<std::size_t>(i)].numberValue());
        }
    };
    readVec3("pos", outData.position);
    readVec3("rot", outData.rotationDeg);
    readVec3("scale", outData.scale);
    if (const auto* sfs = parsed->find("scriptFields"); sfs && sfs->isArray()) {
        for (const auto& sf : sfs->arrayValue()) {
            if (!sf.isObject()) continue;
            const auto* c = sf.find("card");
            const auto* n = sf.find("name");
            const auto* val = sf.find("value");
            if (c && c->isString() && n && n->isString() && val && val->isString()) {
                outData.scriptFields.emplace_back(c->stringValue(), n->stringValue(), val->stringValue());
            }
        }
    }
    return true;
}

bool ExternalProcessRuntimeBridge::SetCameraEjected(bool ejected) {
    if (!connected_ || state_ == RuntimeSessionState::Stopped) {
        cameraEjected_ = false;
        return false;
    }
    const std::string resp = SendRpcRequest(
        "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"set_eject_camera\",\"ejected\":" +
        (ejected ? "true" : "false") + "}");
    const bool ok = resp.find("\"ok\":true") != std::string::npos;
    if (ok) {
        cameraEjected_ = resp.find("\"ejected\":true") != std::string::npos;
    }
    return ok;
}

std::string ExternalProcessRuntimeBridge::TakeKeptPlaySceneText() {
    std::string out = std::move(keptPlaySceneText_);
    keptPlaySceneText_.clear();
    return out;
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
    SetPlayRunning();
    return true;
}

void ExternalProcessRuntimeBridge::SetPlayRunning() noexcept {
    state_ = RuntimeSessionState::Running;
    cameraEjected_ = false;
    keptPlaySceneText_.clear();
}

bool ExternalProcessRuntimeBridge::BeginPlay(std::string_view sceneText) {
#ifdef _WIN32
    if (!connected_ || IsStartingPlay() || IsRunning()) return false;
    cancelPlayStart_ = false;
    auto pipe = static_cast<HANDLE>(pipeHandle_);
    if (sceneText.empty()) {
        playRequestPhase_ = PlayRequestPhase::Play;
        playRequest_ = std::make_unique<PipeRequest>(pipe,
            "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"play\",\"previewScriptOptLevel\":\"O0\"}");
    } else {
        playRequestPhase_ = PlayRequestPhase::LoadScene;
        lastLoadedSceneArg_ = sceneText;
        lastLoadedSceneWasRawText_ = true;
        playRequest_ = std::make_unique<PipeRequest>(pipe,
            "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"load_scene\",\"sceneText\":\"" +
            JsonEscapeSimple(sceneText) + "\"}");
    }
    return true;
#else
    (void)sceneText;
    return false;
#endif
}

bool ExternalProcessRuntimeBridge::BeginStop(bool keepChanges, std::string_view restoreSceneText) {
#ifdef _WIN32
    if (!connected_ || playRequest_ || !IsRunning()) return false;
    cancelPlayStart_ = false;
    keepChangesOnStop_ = keepChanges;
    stopRestoreSceneText_ = restoreSceneText;
    playRequestPhase_ = PlayRequestPhase::Stop;
    playRequest_ = std::make_unique<PipeRequest>(static_cast<HANDLE>(pipeHandle_),
        "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"stop\",\"keepChanges\":" +
        (keepChanges ? "true" : "false") + "}");
    return true;
#else
    (void)keepChanges;
    (void)restoreSceneText;
    return false;
#endif
}

ExternalProcessRuntimeBridge::PlayStartResult ExternalProcessRuntimeBridge::PollPlayStart(std::string& error) {
#ifdef _WIN32
    if (!playRequest_) return PlayStartResult::Pending;
    if (cancelPlayStart_ && !playRequest_->started && playRequestPhase_ != PlayRequestPhase::Stop) {
        playRequest_.reset();
        return PlayStartResult::Cancelled;
    }
    const bool stopping = playRequestPhase_ == PlayRequestPhase::Stop ||
                          playRequestPhase_ == PlayRequestPhase::RestoreScene;
    if (!playRequest_->Advance(false)) {
        const auto timeout = std::chrono::seconds(stopping ? 5 : 45);
        if (std::chrono::steady_clock::now() - playRequest_->startedAt < timeout) {
            return PlayStartResult::Pending;
        }
        error = stopping ? "Runtime stop request timed out" : "Runtime Play request timed out";
        playRequest_.reset();
        connected_ = false;
        if (stopping) FinishStop({}, false);
        stopRestoreSceneText_.clear();
        return PlayStartResult::Failed;
    }

    const auto phase = playRequestPhase_;
    const bool received = playRequest_->succeeded;
    const std::string response = std::move(playRequest_->response);
    playRequest_.reset();
    if (!received || response.find("\"ok\":true") == std::string::npos) {
        if (!received || stopping) connected_ = false;
        error = (phase == PlayRequestPhase::LoadScene ? "Runtime scene load failed" :
            stopping ? "Runtime stop or scene restore failed" : "Runtime Play failed");
        if (stopping) FinishStop({}, false);
        stopRestoreSceneText_.clear();
        if (!response.empty()) error += ": " + response;
        return PlayStartResult::Failed;
    }

    auto pipe = static_cast<HANDLE>(pipeHandle_);
    if (phase == PlayRequestPhase::LoadScene && !cancelPlayStart_) {
        playRequestPhase_ = PlayRequestPhase::Play;
        playRequest_ = std::make_unique<PipeRequest>(pipe,
            "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"play\",\"previewScriptOptLevel\":\"O0\"}");
        return PlayStartResult::Pending;
    }
    if (phase == PlayRequestPhase::Play && cancelPlayStart_) {
        playRequestPhase_ = PlayRequestPhase::Stop;
        playRequest_ = std::make_unique<PipeRequest>(pipe,
            "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"stop\",\"keepChanges\":false}");
        return PlayStartResult::Pending;
    }
    if (phase == PlayRequestPhase::Play) {
        SetPlayRunning();
        return PlayStartResult::Started;
    }
    if (stopping && !cancelPlayStart_) {
        if (phase == PlayRequestPhase::Stop) {
            FinishStop(response, keepChangesOnStop_);
            if (!stopRestoreSceneText_.empty()) {
                playRequestPhase_ = PlayRequestPhase::RestoreScene;
                lastLoadedSceneArg_ = std::move(stopRestoreSceneText_);
                stopRestoreSceneText_.clear();
                lastLoadedSceneWasRawText_ = true;
                playRequest_ = std::make_unique<PipeRequest>(pipe,
                    "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"load_scene\",\"sceneText\":\"" +
                    JsonEscapeSimple(lastLoadedSceneArg_) + "\"}");
                return PlayStartResult::Pending;
            }
        }
        return PlayStartResult::Stopped;
    }
    return PlayStartResult::Cancelled;
#else
    (void)error;
    return PlayStartResult::Pending;
#endif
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
    if (playRequest_) return;
    std::string response;
    if (connected_) {
        response = SendRpcRequest(
            "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"stop\",\"keepChanges\":" +
            (keepChanges ? "true" : "false") + "}");
    }
    FinishStop(response, keepChanges);
}

void ExternalProcessRuntimeBridge::FinishStop(const std::string& response, bool keepChanges) {
    keptPlaySceneText_.clear();
    cameraEjected_ = false;
    if (keepChanges) {
        std::string err;
        if (const auto parsed = realscript::tooling::Json::parse(response, err); parsed && parsed->isObject()) {
            if (const auto* ks = parsed->find("keptSceneText"); ks && ks->isString()) {
                keptPlaySceneText_ = ks->stringValue();
            }
        }
    }
    state_ = RuntimeSessionState::Stopped;
}

void ExternalProcessRuntimeBridge::Tick(float dtSeconds) {
    (void)dtSeconds;
    FlushPendingViewportResize();
}

bool ExternalProcessRuntimeBridge::BakeNavMesh3D(std::size_t& outWalkableCells) {
    outWalkableCells = 0u;
    if (!connected_) return false;
    const std::string resp = SendRpcRequest(
        "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"bake_navmesh_3d\"}");
    std::string err;
    if (const auto parsed = realscript::tooling::Json::parse(resp, err); parsed && parsed->isObject()) {
        if (const auto* wc = parsed->find("walkableCells"); wc && wc->isNumber()) {
            outWalkableCells = static_cast<std::size_t>(std::max<std::int64_t>(0, wc->integerValue(0)));
        }
        if (const auto* ok = parsed->find("ok"); ok && ok->isBool()) {
            return ok->boolValue();
        }
    }
    return resp.find("\"ok\":true") != std::string::npos;
}

bool ExternalProcessRuntimeBridge::SetNavMeshGizmos(bool enabled) {
    if (!connected_) return false;
    const std::string resp = SendRpcRequest(
        "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"set_navmesh_gizmos\",\"enabled\":" +
        (enabled ? "true" : "false") + "}");
    if (resp.find("\"ok\":true") != std::string::npos) {
        return true;
    }
    const std::string fb = SendRpcRequest(
        "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"toggle_navmesh_gizmos\",\"enabled\":" +
        (enabled ? "true" : "false") + "}");
    return fb.find("\"ok\":true") != std::string::npos;
}

bool ExternalProcessRuntimeBridge::SetTilemapRenderOptions(bool dimInactive, int debugOverlay) {
    if (!connected_) return false;
    const std::string resp = SendRpcRequest(
        "{\"id\":" + std::to_string(++nextRpcId_) +
        ",\"method\":\"set_tilemap_render_options\",\"dimInactive\":" +
        (dimInactive ? "true" : "false") +
        ",\"debugOverlay\":" + std::to_string(debugOverlay) + "}");
    return resp.find("\"ok\":true") != std::string::npos;
}

void ExternalProcessRuntimeBridge::SendPointerEvent(const ViewportInputEvent& ev) {
    if (!connected_) return;
    if (ev.kind == ViewportInputEvent::Kind::PointerDown ||
        ev.kind == ViewportInputEvent::Kind::PointerUp) {
        lastPieNormX_ = ev.normX;
        lastPieNormY_ = ev.normY;
        hasLastPiePos_ = true;
        const bool isDown = (ev.kind == ViewportInputEvent::Kind::PointerDown);
        (void)SendRpcRequest(
            "{\"id\":" + std::to_string(++nextRpcId_) +
            ",\"method\":\"feed_mouse\",\"dx\":0.0,\"dy\":0.0,\"button\":" +
            std::to_string(ev.button) + ",\"down\":" + (isDown ? "true" : "false") +
            ",\"normX\":" + std::to_string(ev.normX) + ",\"normY\":" + std::to_string(ev.normY) + "}");
    } else if (ev.kind == ViewportInputEvent::Kind::PointerMove) {
        const float dxPx = hasLastPiePos_
            ? ((ev.normX - lastPieNormX_) * static_cast<float>(std::max<std::uint32_t>(1u, width_)))
            : 0.0f;
        const float dyPx = hasLastPiePos_
            ? ((ev.normY - lastPieNormY_) * static_cast<float>(std::max<std::uint32_t>(1u, height_)))
            : 0.0f;
        lastPieNormX_ = ev.normX;
        lastPieNormY_ = ev.normY;
        hasLastPiePos_ = true;
        (void)SendRpcRequest(
            "{\"id\":" + std::to_string(++nextRpcId_) +
            ",\"method\":\"feed_mouse\",\"dx\":" + std::to_string(dxPx) +
            ",\"dy\":" + std::to_string(dyPx) +
            ",\"normX\":" + std::to_string(ev.normX) + ",\"normY\":" + std::to_string(ev.normY) + "}");
    } else if (ev.kind == ViewportInputEvent::Kind::Wheel) {
        lastPieNormX_ = ev.normX;
        lastPieNormY_ = ev.normY;
        hasLastPiePos_ = true;
        (void)SendRpcRequest(
            "{\"id\":" + std::to_string(++nextRpcId_) +
            ",\"method\":\"feed_mouse\",\"dx\":0.0,\"dy\":0.0,\"wheelDelta\":" +
            std::to_string(ev.wheelDelta) +
            ",\"normX\":" + std::to_string(ev.normX) + ",\"normY\":" + std::to_string(ev.normY) + "}");
    }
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
    pendingViewportResize_ = true;
    FlushPendingViewportResize();
}

void ExternalProcessRuntimeBridge::FlushPendingViewportResize() {
    if (pendingViewportResize_ && connected_ && !IsStartingPlay()) {
        pendingViewportResize_ = false;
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
            if (shmChannel_.IsOpen()) {
                aero_bridge::shm::ShmCameraInputPayload p{};
                p.mode = 1u;
                p.dx = dx;
                p.dy = dy;
                if (shmChannel_.PushCommand(aero_bridge::shm::ShmOpCode::CameraInput, &p, sizeof(p))) {
                    return;
                }
            }
            (void)SendRpcRequest(
                "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"viewport_input\",\"kind\":\"orbit\",\"dx\":" +
                std::to_string(dx) + ",\"dy\":" + std::to_string(dy) + "}");
        } else if ((heldButtons_ & 4) != 0) {
            if (shmChannel_.IsOpen()) {
                aero_bridge::shm::ShmCameraInputPayload p{};
                p.mode = 2u;
                p.dx = dx;
                p.dy = dy;
                if (shmChannel_.PushCommand(aero_bridge::shm::ShmOpCode::CameraInput, &p, sizeof(p))) {
                    return;
                }
            }
            (void)SendRpcRequest(
                "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"viewport_input\",\"kind\":\"pan\",\"dx\":" +
                std::to_string(dx) + ",\"dy\":" + std::to_string(dy) + "}");
        }
    } else if (ev.kind == ViewportInputEvent::Kind::Wheel && ev.wheelDelta != 0.0f) {
        if (shmChannel_.IsOpen()) {
            aero_bridge::shm::ShmCameraInputPayload p{};
            p.mode = 3u;
            p.wheel = ev.wheelDelta;
            if (shmChannel_.PushCommand(aero_bridge::shm::ShmOpCode::CameraInput, &p, sizeof(p))) {
                return;
            }
        }
        (void)SendRpcRequest(
            "{\"id\":" + std::to_string(++nextRpcId_) + ",\"method\":\"viewport_input\",\"wheel\":" +
            std::to_string(ev.wheelDelta) + "}");
    }
}

bool ExternalProcessRuntimeBridge::PollFrameOutput(ViewportFrameOutput& outFrame) {
    if (!connected_ || !visible_) return false;

    // Zero-blocking Shared-Memory fast path when host D3D11 device + DXGI shared texture are active
    if (const auto* hdr = shmChannel_.Header(); hdr != nullptr && hostD3dDevice_ != nullptr) {
        const std::uint32_t slot = hdr->activeSharedTexSlot.load(std::memory_order_acquire) & 1u;
        const auto rawShared = static_cast<std::uintptr_t>(hdr->sharedNtHandles[slot].load(std::memory_order_acquire));
        if (rawShared != 0u && TryOpenSharedD3dTexture(rawShared)) {
            outFrame.frameRevision = hdr->publishedFrameRev.load(std::memory_order_acquire);
            const std::uint32_t w = hdr->viewportWidth.load(std::memory_order_relaxed);
            const std::uint32_t h = hdr->viewportHeight.load(std::memory_order_relaxed);
            std::memcpy(outFrame.metadata.viewMatrix, hdr->viewMatrix, sizeof(outFrame.metadata.viewMatrix));
            std::memcpy(outFrame.metadata.projMatrix, hdr->projMatrix, sizeof(outFrame.metadata.projMatrix));
            std::memcpy(outFrame.metadata.cameraWorldPos, hdr->cameraPos, sizeof(outFrame.metadata.cameraWorldPos));
            std::memcpy(outFrame.metadata.pivotWorldPos, hdr->selectionPivotWorld, sizeof(outFrame.metadata.pivotWorldPos));
            std::memcpy(outFrame.metadata.worldAabbMin, hdr->selectionAabbMin, sizeof(outFrame.metadata.worldAabbMin));
            std::memcpy(outFrame.metadata.worldAabbMax, hdr->selectionAabbMax, sizeof(outFrame.metadata.worldAabbMax));

            outFrame.gpuTexture = aero::NativeTextureHandle{};
            outFrame.gpuTexture.backend = aero::BackendKind::D3D11;
            outFrame.gpuTexture.format = aero::TextureFormat::RGBA8_UNORM;
            outFrame.gpuTexture.width = w > 0u ? w : width_;
            outFrame.gpuTexture.height = h > 0u ? h : height_;
            outFrame.gpuTexture.mipLevels = 1u;
            outFrame.gpuTexture.isPremultiplied = true;
            outFrame.gpuTexture.primary = reinterpret_cast<std::uintptr_t>(sharedD3dSrv_);
            outFrame.cpuFallback.clear();
            outFrame.overlayBadgeText = remoteEngineName_ + " (" + remoteRhiBackend_ + " Zero-Copy SHM+DXGI)";
            return true;
        }
    }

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
    if (const auto* hdr = shmChannel_.Header()) {
        std::memcpy(outFrame.metadata.cameraWorldPos, hdr->cameraPos, sizeof(outFrame.metadata.cameraWorldPos));
        std::memcpy(outFrame.metadata.pivotWorldPos, hdr->selectionPivotWorld, sizeof(outFrame.metadata.pivotWorldPos));
        std::memcpy(outFrame.metadata.worldAabbMin, hdr->selectionAabbMin, sizeof(outFrame.metadata.worldAabbMin));
        std::memcpy(outFrame.metadata.worldAabbMax, hdr->selectionAabbMax, sizeof(outFrame.metadata.worldAabbMax));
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

void ExternalProcessRuntimeBridge::PreviewTransform(std::uint64_t nodeId, const StudioTransform3D& worldTrs) {
    if (!connected_) return;
    if (shmChannel_.IsOpen()) {
        aero_bridge::shm::ShmPreviewTrsPayload pkt{};
        pkt.entityId = nodeId;
        pkt.pos[0] = worldTrs.position.x;
        pkt.pos[1] = worldTrs.position.y;
        pkt.pos[2] = worldTrs.position.z;
        pkt.eulerDeg[0] = worldTrs.rotationEulerDeg.x;
        pkt.eulerDeg[1] = worldTrs.rotationEulerDeg.y;
        pkt.eulerDeg[2] = worldTrs.rotationEulerDeg.z;
        pkt.scale[0] = worldTrs.scale.x;
        pkt.scale[1] = worldTrs.scale.y;
        pkt.scale[2] = worldTrs.scale.z;
        if (shmChannel_.PushCommand(aero_bridge::shm::ShmOpCode::PreviewGizmoTrs, &pkt, sizeof(pkt))) {
            return;
        }
    }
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
    if (!connected_) return false;
    if (shmChannel_.IsOpen()) {
        aero_bridge::shm::ShmAssetDragPayload pkt{};
        pkt.normX = normX;
        pkt.normY = normY;
        pkt.snapEnabled = snapEnabled ? 1u : 0u;
        pkt.gridStep = gridStep;
        if (shmChannel_.PushCommand(aero_bridge::shm::ShmOpCode::AssetDragUpdate, &pkt, sizeof(pkt))) {
            return true;
        }
    }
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
