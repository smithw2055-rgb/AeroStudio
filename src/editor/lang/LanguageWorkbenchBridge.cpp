#include "aero_studio/lang/LanguageWorkbenchBridge.hpp"
#include "aero_studio/lang/EngineScriptSdkManifest.hpp"
#include "aero_studio/lang/XamlDomEditorOps.hpp"
#include "aero/compiler/AeroCompilerV3.hpp"
#include "aero/compiler/StdlibDllLoader.hpp"
#include "realscript/compiler/ModuleBuildCache.h"
#include "realscript/compiler/PrecompiledModule.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>

namespace aero_studio {

namespace {

[[nodiscard]] std::string_view TrimSv(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
        s.remove_suffix(1);
    }
    return s;
}

[[nodiscard]] std::string ExtractAttr(std::string_view line, std::string_view key) {
    const std::string eqPat = std::string(key) + "=";
    std::size_t searchFrom = 0u;
    while (searchFrom < line.size()) {
        const std::size_t p = line.find(eqPat, searchFrom);
        if (p == std::string_view::npos) return {};
        if (p > 0u && line[p - 1u] != ' ' && line[p - 1u] != '\t') {
            searchFrom = p + eqPat.size();
            continue;
        }
        const std::size_t valPos = p + eqPat.size();
        if (valPos >= line.size()) return {};
        if (line[valPos] == '"') {
            const std::size_t end = line.find('"', valPos + 1u);
            if (end == std::string_view::npos) return {};
            return std::string(line.substr(valPos + 1u, end - (valPos + 1u)));
        }
        const std::size_t ws = line.find_first_of(" \t\r\n", valPos);
        return std::string(ws == std::string_view::npos ? line.substr(valPos) : line.substr(valPos, ws - valPos));
    }
    return {};
}

[[nodiscard]] std::string SanitizeScriptIdent(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    for (char c : raw) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (std::isalnum(uc) || c == '_') {
            out.push_back(c);
        } else if (c == '-' || c == '.' || c == ' ') {
            out.push_back('_');
        }
    }
    if (!out.empty() && std::isdigit(static_cast<unsigned char>(out.front()))) {
        out.insert(out.begin(), '_');
    }
    return out;
}

[[nodiscard]] bool CompileAgraphTextToRealScript(std::string_view text, std::string& outCode) {
    outCode.clear();
    if (text.empty() || text.find("domain=\"shader\"") != std::string_view::npos) {
        return false;
    }
    if (text.find("domain=\"bt\"") != std::string_view::npos) {
        BehaviorTreeDocument bt;
        if (!bt.ParseFromText(text, nullptr)) return false;
        outCode = bt.EmitRealScriptCode();
        return !outCode.empty();
    }
    StateGraphDocument sg;
    if (!sg.ParseFromText(text, nullptr)) return false;
    outCode = sg.EmitRealScriptCode();
    return !outCode.empty();
}

[[nodiscard]] std::filesystem::path TryInferProjectRootFromDocPath(std::string_view docPath) {
    if (docPath.empty() || docPath.front() == '$' || docPath.rfind("__", 0) == 0) return {};
    std::error_code ec;
    const std::filesystem::path p = std::filesystem::u8path(docPath.begin(), docPath.end());
    if (!p.is_absolute() && !std::filesystem::exists(p, ec)) return {};
    std::filesystem::path cur = std::filesystem::is_directory(p, ec) ? p : p.parent_path();
    for (int depth = 0; depth < 4 && !cur.empty(); ++depth) {
        if (std::filesystem::exists(cur / "project.aeroproj", ec)) return cur;
        if (std::filesystem::is_directory(cur, ec)) {
            for (const auto& e : std::filesystem::directory_iterator(cur, ec)) {
                if (e.is_regular_file(ec) && e.path().extension() == ".aeroproj") {
                    return cur;
                }
            }
            if (std::filesystem::is_directory(cur / "graphs", ec) &&
                std::filesystem::is_directory(cur / "scripts", ec)) {
                return cur;
            }
        }
        const auto parent = cur.parent_path();
        if (parent == cur) break;
        cur = parent;
    }
    return {};
}

[[nodiscard]] std::string ToLanguageServiceDocPath(std::string_view rawPath) {
    if (rawPath.size() >= 3u && rawPath.substr(rawPath.size() - 3u) == ".rs") {
        return std::string(rawPath.substr(0, rawPath.size() - 3u)) + ".rscript";
    }
    return std::string(rawPath);
}

[[nodiscard]] std::uint64_t Fnv1a64Append(std::uint64_t h, std::string_view data) noexcept {
    for (unsigned char c : data) {
        h ^= static_cast<std::uint64_t>(c);
        h *= 1099511628211ull;
    }
    return h;
}

[[nodiscard]] std::string Hex64(std::uint64_t v) {
    char buf[20];
    std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(v));
    return std::string(buf);
}

[[nodiscard]] std::string SanitizeModuleFilename(std::string_view modName) {
    std::string out;
    out.reserve(modName.size());
    for (char c : modName) {
        const unsigned char uc = static_cast<unsigned char>(c);
        if (std::isalnum(uc) || c == '.' || c == '_' || c == '-') {
            out.push_back(c);
        } else {
            out.push_back('_');
        }
    }
    return out.empty() ? std::string("module") : out;
}

[[nodiscard]] std::uint64_t ComputeStdlibDirectoryFingerprint(const std::filesystem::path& rootDir) {
    std::uint64_t h = 14695981039346656037ull;
    h = Fnv1a64Append(h, "ui_stdlib_stubs_v1|");
    std::error_code ec;
    if (rootDir.empty() || !std::filesystem::is_directory(rootDir, ec)) {
        return 0ull;
    }
    std::vector<std::pair<std::string, std::string>> entries;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(rootDir, ec)) {
        if (ec) break;
        if (!entry.is_regular_file(ec)) continue;
        const auto extU8 = entry.path().extension().generic_u8string();
        const std::string ext(reinterpret_cast<const char*>(extU8.data()), extU8.size());
        if (ext != ".rs" && ext != ".rscript") continue;
        std::error_code relEc;
        const auto rel = std::filesystem::relative(entry.path(), rootDir, relEc);
        const auto u8 = (relEc ? entry.path() : rel).generic_u8string();
        const std::string relStr(reinterpret_cast<const char*>(u8.data()), u8.size());
        const auto sz = entry.file_size(relEc);
        const auto wt = entry.last_write_time(relEc).time_since_epoch().count();
        entries.emplace_back(relStr, std::to_string(sz) + ":" + std::to_string(wt));
    }
    std::sort(entries.begin(), entries.end());
    for (const auto& [k, v] : entries) {
        h = Fnv1a64Append(h, k);
        h = Fnv1a64Append(h, "=");
        h = Fnv1a64Append(h, v);
        h = Fnv1a64Append(h, "\n");
    }
    return entries.empty() ? 0ull : h;
}

[[nodiscard]] std::string ReadTextFileQuick(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in.is_open()) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void WriteTextFileQuick(const std::filesystem::path& p, std::string_view text) {
    std::error_code ec;
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path(), ec);
    }
    std::ofstream out(p, std::ios::binary);
    if (out.is_open()) {
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
    }
}

[[nodiscard]] std::vector<realscript::compiler::SourceFile> LoadOrBuildUiStdlibDeclarationStubs(
    const std::string& stdlibRootDir,
    const std::string& stubCacheDir) {
    std::vector<realscript::compiler::SourceFile> stubs;
    if (stdlibRootDir.empty()) return stubs;

    const std::filesystem::path rootPath(stdlibRootDir);
    const std::uint64_t fp = ComputeStdlibDirectoryFingerprint(rootPath);
    const std::string fpHex = Hex64(fp);
    const std::filesystem::path cacheDirPath = stubCacheDir.empty()
        ? std::filesystem::path{}
        : std::filesystem::path(stubCacheDir);
    const std::filesystem::path manifestPath = (!cacheDirPath.empty() && fp != 0ull)
        ? (cacheDirPath / ("manifest_" + fpHex + ".txt"))
        : std::filesystem::path{};

    // Fast path: load pre-extracted .d.rscript declaration stubs from disk cache (~50-150 KB instead of 1.5 MB full impls)
    if (!manifestPath.empty()) {
        std::error_code ec;
        if (std::filesystem::is_regular_file(manifestPath, ec)) {
            const std::string manifest = ReadTextFileQuick(manifestPath);
            std::vector<realscript::compiler::SourceFile> cached;
            bool allPresent = !manifest.empty();
            std::size_t pos = 0u;
            while (allPresent && pos < manifest.size()) {
                const std::size_t nl = manifest.find('\n', pos);
                std::string_view line = (nl == std::string_view::npos)
                    ? std::string_view(manifest).substr(pos)
                    : std::string_view(manifest).substr(pos, nl - pos);
                pos = (nl == std::string_view::npos) ? manifest.size() : (nl + 1u);
                line = TrimSv(line);
                if (line.empty()) continue;
                const std::size_t tab = line.find('\t');
                if (tab == std::string_view::npos) {
                    allPresent = false;
                    break;
                }
                const std::string modName(line.substr(0u, tab));
                const std::string fileName(line.substr(tab + 1u));
                const std::filesystem::path stubFile = cacheDirPath / fileName;
                if (!std::filesystem::is_regular_file(stubFile, ec)) {
                    allPresent = false;
                    break;
                }
                std::string content = ReadTextFileQuick(stubFile);
                if (content.empty()) {
                    allPresent = false;
                    break;
                }
                cached.push_back(realscript::compiler::SourceFile{
                    "$stdlib/" + SanitizeModuleFilename(modName) + ".d.rscript",
                    std::move(content)});
            }
            if (allPresent && !cached.empty()) {
                return cached;
            }
        }
    }

    // Slow path (once per stdlib change): extract compact public .d.rscript declaration stubs via ModuleBuildCache
    auto pack = aero::LoadStdlibModulePack(stdlibRootDir, aero::AeroStdlibPkg_All);
    if (pack.empty()) return stubs;
    for (auto& sf : pack) {
        sf.path = ToLanguageServiceDocPath(sf.path);
    }

    auto extracted = realscript::compiler::ModuleBuildCache::extractModuleGraph(pack);
    std::string manifestOut;
    if (!extracted.topologicalOrder.empty()) {
        for (const std::string& modName : extracted.topologicalOrder) {
            const auto it = extracted.modules.find(modName);
            if (it == extracted.modules.end()) continue;
            std::string stubText = !it->second.declarationStub.empty()
                ? it->second.declarationStub
                : realscript::compiler::ModuleBuildCache::generateDeclarationStub(it->second);
            if (stubText.empty()) continue;
            const std::string safeMod = SanitizeModuleFilename(modName);
            if (!manifestPath.empty()) {
                const std::string fileName = safeMod + "_" + fpHex + ".d.rscript";
                WriteTextFileQuick(cacheDirPath / fileName, stubText);
                manifestOut += modName + "\t" + fileName + "\n";
            }
            stubs.push_back(realscript::compiler::SourceFile{
                "$stdlib/" + safeMod + ".d.rscript",
                std::move(stubText)});
        }
    }
    if (!stubs.empty()) {
        if (!manifestPath.empty() && !manifestOut.empty()) {
            WriteTextFileQuick(manifestPath, manifestOut);
        }
        return stubs;
    }

    // Fallback if extraction failed completely
    return pack;
}

[[nodiscard]] std::shared_ptr<const realscript::compiler::PrecompiledFrontendPack>
LoadCachedUiStdlibFrontendPack(const std::string& stdlibDllPath) {
    if (stdlibDllPath.empty()) return nullptr;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(std::filesystem::path(stdlibDllPath), ec)) {
        return nullptr;
    }

    static std::mutex s_packMutex;
    static std::string s_cachedPath;
    static std::shared_ptr<const realscript::compiler::PrecompiledFrontendPack> s_cachedPack;

    {
        std::lock_guard<std::mutex> lock(s_packMutex);
        if (s_cachedPack && s_cachedPath == stdlibDllPath) {
            return s_cachedPack;
        }
    }

    auto loaded = aero::LoadStdlibDllFrontendOnly(stdlibDllPath, nullptr);
    if (!loaded || !loaded->frontendPack) {
        return nullptr;
    }

    std::lock_guard<std::mutex> lock(s_packMutex);
    s_cachedPath = stdlibDllPath;
    s_cachedPack = loaded->frontendPack;
    return s_cachedPack;
}

} // namespace

std::string StateGraphDocument::SerializeToText() const {
    const auto effectiveGuid = guid.valid()
        ? guid
        : realscript::text::AssetGuid::fromCanonicalName("agraph", moduleName + "." + className);
    std::string out = "@aero-graph guid=" + effectiveGuid.toString() +
                      " version=1 module=\"" + moduleName + "\" class=\"" + className + "\"\n\n";
    for (const auto& s : states) {
        char coords[64];
        std::snprintf(coords, sizeof(coords), "%.1f,%.1f", s.x, s.y);
        out += "state id=\"" + s.id + "\" title=\"" + (s.title.empty() ? s.id : s.title) +
               "\" pos=" + coords +
               " initial=" + (s.isInitial ? "true" : "false");
        if (!s.onEnterHook.empty()) out += " on_enter=\"" + s.onEnterHook + "\"";
        if (!s.onTickHook.empty()) out += " on_tick=\"" + s.onTickHook + "\"";
        out.push_back('\n');
    }
    if (!transitions.empty()) out.push_back('\n');
    for (const auto& tr : transitions) {
        out += "transition from=\"" + tr.fromStateId + "\" to=\"" + tr.toStateId +
               "\" trigger=\"" + tr.triggerName + "\"\n";
    }
    return out;
}

bool StateGraphDocument::ParseFromText(std::string_view text, std::string* outError) {
    states.clear();
    transitions.clear();
    bool sawHeader = false;

    std::size_t pos = 0;
    while (pos <= text.size()) {
        const std::size_t nl = text.find('\n', pos);
        std::string_view line = nl == std::string_view::npos
            ? text.substr(pos)
            : text.substr(pos, nl - pos);
        pos = nl == std::string_view::npos ? text.size() + 1u : nl + 1u;
        line = TrimSv(line);
        if (line.empty() || line.front() == '#') continue;

        if (line.rfind("@aero-graph", 0) == 0 || line.rfind("@aero-state-graph", 0) == 0) {
            sawHeader = true;
            const std::string guidAttr = ExtractAttr(line, "guid");
            if (guidAttr.size() >= 36u) {
                if (auto g = realscript::text::AssetGuid::parse(std::string_view(guidAttr).substr(0, 36u))) {
                    guid = *g;
                }
            }
            const std::string mod = ExtractAttr(line, "module");
            if (!mod.empty()) moduleName = mod;
            const std::string cls = ExtractAttr(line, "class");
            if (!cls.empty()) className = cls;
            continue;
        }

        if (line.rfind("state ", 0) == 0) {
            StateNodeSpec s{};
            s.id = ExtractAttr(line, "id");
            s.title = ExtractAttr(line, "title");
            if (s.title.empty()) s.title = s.id;
            s.onEnterHook = ExtractAttr(line, "on_enter");
            s.onTickHook = ExtractAttr(line, "on_tick");
            const std::string initStr = ExtractAttr(line, "initial");
            s.isInitial = (initStr == "true" || initStr == "1");
            const std::string posStr = ExtractAttr(line, "pos");
            if (!posStr.empty()) {
                const std::size_t comma = posStr.find(',');
                if (comma != std::string::npos) {
                    s.x = static_cast<float>(std::atof(posStr.substr(0, comma).c_str()));
                    s.y = static_cast<float>(std::atof(posStr.substr(comma + 1u).c_str()));
                }
            } else {
                const std::string xStr = ExtractAttr(line, "x");
                const std::string yStr = ExtractAttr(line, "y");
                if (!xStr.empty()) s.x = static_cast<float>(std::atof(xStr.c_str()));
                if (!yStr.empty()) s.y = static_cast<float>(std::atof(yStr.c_str()));
            }
            if (!s.id.empty()) states.push_back(std::move(s));
        } else if (line.rfind("transition ", 0) == 0) {
            StateTransitionSpec t{};
            t.fromStateId = ExtractAttr(line, "from");
            t.toStateId = ExtractAttr(line, "to");
            t.triggerName = ExtractAttr(line, "trigger");
            if (!t.fromStateId.empty() && !t.toStateId.empty()) {
                transitions.push_back(std::move(t));
            }
        }
    }

    if (!sawHeader || states.empty()) {
        if (outError) *outError = "Invalid or empty .agraph state machine document";
        return false;
    }
    return true;
}

std::string StateGraphDocument::EmitRealScriptCode() const {
    std::string initialState = states.empty() ? "Idle" : states.front().id;
    for (const auto& s : states) {
        if (s.isInitial) {
            initialState = s.id;
            break;
        }
    }

    auto isReservedFsmMethod = [](const std::string& m) {
        return m.empty() ||
               m == "GetState" ||
               m == "GetLastOnEnterHook" ||
               m == "GetLastOnTickHook" ||
               m == "DispatchStateOnEnter" ||
               m == "FireTrigger" ||
               m == "Update";
    };

    std::set<std::string> declaredEnterHooks;
    std::set<std::string> declaredTickHooks;
    std::vector<std::string> orderedEnterHooks;
    std::vector<std::string> orderedTickHooks;
    for (const auto& s : states) {
        const std::string enterId = SanitizeScriptIdent(s.onEnterHook);
        if (!isReservedFsmMethod(enterId) && declaredEnterHooks.insert(enterId).second) {
            orderedEnterHooks.push_back(enterId);
        }
    }
    for (const auto& s : states) {
        const std::string tickId = SanitizeScriptIdent(s.onTickHook);
        if (!isReservedFsmMethod(tickId) &&
            declaredEnterHooks.count(tickId) == 0u &&
            declaredTickHooks.insert(tickId).second) {
            orderedTickHooks.push_back(tickId);
        }
    }

    std::string rs;
    rs.reserve(1536u);
    rs += "// AUTO-GENERATED FROM .agraph BY AEROSTUDIO — DO NOT EDIT MANUALLY\n";
    rs += "module " + moduleName + ";\n\n";
    rs += "public class " + className + " {\n";
    rs += "    public string CurrentState = \"" + initialState + "\";\n";
    rs += "    public string LastOnEnterHook = \"\";\n";
    rs += "    public string LastOnTickHook = \"\";\n";
    rs += "    public int TransitionCount = 0;\n";
    rs += "    public int TickCount = 0;\n\n";
    rs += "    public string GetState() {\n";
    rs += "        return this.CurrentState;\n";
    rs += "    }\n\n";
    rs += "    public string GetLastOnEnterHook() {\n";
    rs += "        return this.LastOnEnterHook;\n";
    rs += "    }\n\n";
    rs += "    public string GetLastOnTickHook() {\n";
    rs += "        return this.LastOnTickHook;\n";
    rs += "    }\n\n";

    for (const auto& eh : orderedEnterHooks) {
        rs += "    public virtual void " + eh + "() {}\n";
    }
    for (const auto& th : orderedTickHooks) {
        rs += "    public virtual void " + th + "(double dt) {}\n";
    }
    if (!orderedEnterHooks.empty() || !orderedTickHooks.empty()) {
        rs += "\n";
    }

    rs += "    public void DispatchStateOnEnter(string stateId) {\n";
    for (const auto& s : states) {
        if (s.onEnterHook.empty()) continue;
        const std::string enterId = SanitizeScriptIdent(s.onEnterHook);
        rs += "        if (stateId == \"" + s.id + "\") {\n";
        rs += "            this.LastOnEnterHook = \"" + s.onEnterHook + "\";\n";
        if (declaredEnterHooks.count(enterId) > 0u) {
            rs += "            this." + enterId + "();\n";
        }
        rs += "            return;\n";
        rs += "        }\n";
    }
    rs += "    }\n\n";

    rs += "    public bool FireTrigger(string triggerName) {\n";
    for (const auto& tr : transitions) {
        rs += "        if (this.CurrentState == \"" + tr.fromStateId + "\" && triggerName == \"" + tr.triggerName + "\") {\n";
        rs += "            this.CurrentState = \"" + tr.toStateId + "\";\n";
        rs += "            this.TransitionCount = this.TransitionCount + 1;\n";
        rs += "            this.DispatchStateOnEnter(\"" + tr.toStateId + "\");\n";
        rs += "            return true;\n";
        rs += "        }\n";
    }
    rs += "        return false;\n";
    rs += "    }\n\n";

    rs += "    public void Update(double dt) {\n";
    rs += "        if (this.TickCount == 0 && this.TransitionCount == 0 && this.LastOnEnterHook == \"\") {\n";
    rs += "            this.DispatchStateOnEnter(this.CurrentState);\n";
    rs += "        }\n";
    rs += "        this.TickCount = this.TickCount + 1;\n";
    for (const auto& s : states) {
        if (s.onTickHook.empty()) continue;
        const std::string tickId = SanitizeScriptIdent(s.onTickHook);
        rs += "        if (this.CurrentState == \"" + s.id + "\") {\n";
        rs += "            this.LastOnTickHook = \"" + s.onTickHook + "\";\n";
        if (declaredTickHooks.count(tickId) > 0u) {
            rs += "            this." + tickId + "(dt);\n";
        } else if (declaredEnterHooks.count(tickId) > 0u) {
            rs += "            this." + tickId + "();\n";
        }
        rs += "        }\n";
    }
    rs += "    }\n";
    rs += "}\n";
    return rs;
}

std::string BehaviorTreeDocument::SerializeToText() const {
    const auto g = guid.valid() ? guid : realscript::text::AssetGuid::fromCanonicalName("bt", moduleName + "." + className);
    std::string out = "@aero-graph guid=" + g.toString() +
                      " domain=\"bt\" module=\"" + moduleName + "\" class=\"" + className +
                      "\" root=\"" + rootNodeId + "\"\n\n";
    for (const auto& n : nodes) {
        const char* kStr = "Sequence";
        if (n.kind == BtNodeKind::Selector) kStr = "Selector";
        else if (n.kind == BtNodeKind::Condition) kStr = "Condition";
        else if (n.kind == BtNodeKind::Action) kStr = "Action";
        out += "bt_node id=\"" + n.id + "\" kind=\"" + kStr + "\" hook=\"" + n.hookName + "\" children=\"";
        for (std::size_t i = 0; i < n.childIds.size(); ++i) {
            if (i > 0) out.push_back(',');
            out += n.childIds[i];
        }
        out += "\"";
        if (!n.blackboardKey.empty()) {
            out += " bb_key=\"" + n.blackboardKey + "\"";
        }
        if (n.kind == BtNodeKind::Condition || std::fabs(n.threshold - 0.5f) > 1e-4f) {
            char tBuf[48];
            std::snprintf(tBuf, sizeof(tBuf), " threshold=%.4f", n.threshold);
            out += tBuf;
        }
        out += "\n";
    }
    return out;
}

bool BehaviorTreeDocument::ParseFromText(std::string_view text, std::string* outError) {
    nodes.clear();
    bool sawHeader = false;
    std::size_t pos = 0;
    while (pos <= text.size()) {
        const std::size_t nl = text.find('\n', pos);
        std::string_view line = nl == std::string_view::npos ? text.substr(pos) : text.substr(pos, nl - pos);
        pos = nl == std::string_view::npos ? text.size() + 1u : nl + 1u;
        line = TrimSv(line);
        if (line.empty() || line.front() == '#') continue;
        if (line.rfind("@aero-graph", 0) == 0) {
            sawHeader = true;
            const std::string m = ExtractAttr(line, "module");
            if (!m.empty()) moduleName = m;
            const std::string c = ExtractAttr(line, "class");
            if (!c.empty()) className = c;
            const std::string r = ExtractAttr(line, "root");
            if (!r.empty()) rootNodeId = r;
            continue;
        }
        if (line.rfind("bt_node ", 0) == 0) {
            BehaviorTreeNodeSpec spec{};
            spec.id = ExtractAttr(line, "id");
            const std::string k = ExtractAttr(line, "kind");
            if (k == "Selector") spec.kind = BtNodeKind::Selector;
            else if (k == "Condition") spec.kind = BtNodeKind::Condition;
            else if (k == "Action") spec.kind = BtNodeKind::Action;
            else spec.kind = BtNodeKind::Sequence;
            spec.hookName = ExtractAttr(line, "hook");
            spec.blackboardKey = ExtractAttr(line, "bb_key");
            {
                const std::size_t tp = line.find("threshold=");
                if (tp != std::string_view::npos) {
                    std::string_view rest = line.substr(tp + 10u);
                    const std::size_t sp = rest.find_first_of(" \t\r\n");
                    if (sp != std::string_view::npos) rest = rest.substr(0u, sp);
                    const float parsed = static_cast<float>(std::atof(std::string(rest).c_str()));
                    if (std::isfinite(parsed)) spec.threshold = parsed;
                }
            }
            const std::string ch = ExtractAttr(line, "children");
            if (!ch.empty()) {
                std::size_t s = 0;
                while (s <= ch.size()) {
                    const std::size_t cm = ch.find(',', s);
                    const std::string item = cm == std::string::npos ? ch.substr(s) : ch.substr(s, cm - s);
                    if (!item.empty()) spec.childIds.push_back(item);
                    if (cm == std::string::npos) break;
                    s = cm + 1u;
                }
            }
            if (!spec.id.empty()) nodes.push_back(std::move(spec));
        }
    }
    if (!sawHeader || nodes.empty()) {
        if (outError) *outError = "Invalid BehaviorTree .agraph";
        return false;
    }
    return true;
}

std::string BehaviorTreeDocument::EmitRealScriptCode() const {
    // Status codes: 0 = Failure, 1 = Success, 2 = Running
    std::set<std::string> validNodeIds;
    for (const auto& n : nodes) {
        const std::string sid = SanitizeScriptIdent(n.id);
        if (!sid.empty()) validNodeIds.insert(sid);
    }

    std::string effectiveRoot = SanitizeScriptIdent(rootNodeId);
    if (validNodeIds.count(effectiveRoot) == 0u && !nodes.empty()) {
        effectiveRoot = SanitizeScriptIdent(nodes.front().id);
    }

    auto isReservedBtMethod = [](const std::string& m) {
        return m.empty() ||
               m == "GetLastAction" ||
               m == "GetActiveNodeId" ||
               m == "TickTree" ||
               m.rfind("Eval_", 0) == 0;
    };

    std::set<std::string> declaredCondHooks;
    std::set<std::string> declaredActionHooks;
    std::vector<std::pair<std::string, float>> orderedCondHooks;
    std::vector<std::string> orderedActionHooks;
    for (const auto& n : nodes) {
        const std::string hid = SanitizeScriptIdent(n.hookName);
        if (isReservedBtMethod(hid)) continue;
        if (n.kind == BtNodeKind::Condition) {
            if (declaredCondHooks.insert(hid).second) {
                orderedCondHooks.emplace_back(hid, n.threshold);
            }
        } else if (n.kind == BtNodeKind::Action) {
            if (declaredCondHooks.count(hid) == 0u && declaredActionHooks.insert(hid).second) {
                orderedActionHooks.push_back(hid);
            }
        }
    }

    std::string rs = "// AUTO-GENERATED BEHAVIOR TREE FROM .agraph BY AEROSTUDIO\n";
    rs += "module " + moduleName + ";\n\n";
    rs += "public class " + className + " {\n";
    rs += "    public string ActiveNodeId = \"\";\n";
    rs += "    public string LastAction = \"\";\n";
    rs += "    public bool BlackboardFlag = false;\n";
    rs += "    public bool UseBlackboardValue = false;\n";
    rs += "    public double BlackboardValue = 0.0;\n";
    rs += "    public string LastBlackboardKey = \"\";\n";
    rs += "    public double LastThreshold = 0.5;\n\n";
    rs += "    public string GetLastAction() {\n";
    rs += "        return this.LastAction;\n";
    rs += "    }\n\n";
    rs += "    public string GetActiveNodeId() {\n";
    rs += "        return this.ActiveNodeId;\n";
    rs += "    }\n\n";

    for (const auto& [ch, thresh] : orderedCondHooks) {
        char tBuf[48];
        std::snprintf(tBuf, sizeof(tBuf), "%.4f", thresh);
        rs += "    public virtual bool " + ch + "() {\n";
        rs += std::string("        return this.BlackboardFlag || (this.UseBlackboardValue && this.BlackboardValue >= ") + tBuf + ");\n";
        rs += "    }\n";
    }
    for (const auto& ah : orderedActionHooks) {
        rs += "    public virtual int " + ah + "() { return 1; }\n";
    }
    if (!orderedCondHooks.empty() || !orderedActionHooks.empty()) {
        rs += "\n";
    }

    rs += "    public int TickTree() {\n";
    if (!effectiveRoot.empty() && validNodeIds.count(effectiveRoot) > 0u) {
        rs += "        return this.Eval_" + effectiveRoot + "();\n";
    } else {
        rs += "        return 0;\n";
    }
    rs += "    }\n\n";

    for (const auto& n : nodes) {
        const std::string safeId = SanitizeScriptIdent(n.id);
        if (safeId.empty()) continue;
        rs += "    private int Eval_" + safeId + "() {\n";
        rs += "        this.ActiveNodeId = \"" + n.id + "\";\n";
        if (n.kind == BtNodeKind::Selector) {
            for (const auto& c : n.childIds) {
                const std::string safeChild = SanitizeScriptIdent(c);
                if (validNodeIds.count(safeChild) == 0u) continue;
                rs += "        int r_" + safeChild + " = this.Eval_" + safeChild + "();\n";
                rs += "        if (r_" + safeChild + " != 0) { return r_" + safeChild + "; }\n";
            }
            rs += "        return 0;\n";
        } else if (n.kind == BtNodeKind::Sequence) {
            for (const auto& c : n.childIds) {
                const std::string safeChild = SanitizeScriptIdent(c);
                if (validNodeIds.count(safeChild) == 0u) continue;
                rs += "        int r_" + safeChild + " = this.Eval_" + safeChild + "();\n";
                rs += "        if (r_" + safeChild + " != 1) { return r_" + safeChild + "; }\n";
            }
            rs += "        return 1;\n";
        } else if (n.kind == BtNodeKind::Condition) {
            char tBuf[48];
            std::snprintf(tBuf, sizeof(tBuf), "%.4f", n.threshold);
            if (!n.blackboardKey.empty()) {
                rs += "        this.LastBlackboardKey = \"" + n.blackboardKey + "\";\n";
                rs += std::string("        this.LastThreshold = ") + tBuf + ";\n";
            }
            const std::string hid = SanitizeScriptIdent(n.hookName);
            if (declaredCondHooks.count(hid) > 0u) {
                rs += "        return this." + hid + "() ? 1 : 0;\n";
            } else {
                rs += std::string("        return (this.BlackboardFlag || (this.UseBlackboardValue && this.BlackboardValue >= ") + tBuf + ")) ? 1 : 0;\n";
            }
        } else {
            const std::string actLabel = n.hookName.empty() ? n.id : n.hookName;
            rs += "        this.LastAction = \"" + actLabel + "\";\n";
            const std::string hid = SanitizeScriptIdent(n.hookName);
            if (declaredActionHooks.count(hid) > 0u) {
                rs += "        return this." + hid + "();\n";
            } else {
                rs += "        return 1;\n";
            }
        }
        rs += "    }\n\n";
    }
    rs += "}\n";
    return rs;
}

std::string ShaderGraphDocument::SerializeToText() const {
    const auto g = guid.valid() ? guid : realscript::text::AssetGuid::fromCanonicalName("shader", materialName);
    std::string out = "@aero-graph guid=" + g.toString() + " domain=\"shader\" material=\"" + materialName + "\"\n\n";
    for (const auto& n : nodes) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "shader_node id=\"%s\" op=%d val=%.4f,%.4f,%.4f,%.4f",
                      n.id.c_str(), static_cast<int>(n.op), n.values[0], n.values[1], n.values[2], n.values[3]);
        out += buf;
        if (!n.inputA.empty()) out += " inA=\"" + n.inputA + "\"";
        if (!n.inputB.empty()) out += " inB=\"" + n.inputB + "\"";
        if (!n.inputT.empty()) out += " inT=\"" + n.inputT + "\"";
        out.push_back('\n');
    }
    return out;
}

bool ShaderGraphDocument::ParseFromText(std::string_view text, std::string* outError) {
    nodes.clear();
    bool sawHdr = false;
    std::size_t pos = 0;
    while (pos <= text.size()) {
        const std::size_t nl = text.find('\n', pos);
        std::string_view line = nl == std::string_view::npos ? text.substr(pos) : text.substr(pos, nl - pos);
        pos = nl == std::string_view::npos ? text.size() + 1u : nl + 1u;
        line = TrimSv(line);
        if (line.empty() || line.front() == '#') continue;
        if (line.rfind("@aero-graph", 0) == 0) {
            sawHdr = true;
            const std::string m = ExtractAttr(line, "material");
            if (!m.empty()) materialName = m;
            continue;
        }
        if (line.rfind("shader_node ", 0) == 0) {
            ShaderNodeSpec sn{};
            sn.id = ExtractAttr(line, "id");
            sn.inputA = ExtractAttr(line, "inA");
            if (sn.inputA.empty()) sn.inputA = ExtractAttr(line, "a");
            sn.inputB = ExtractAttr(line, "inB");
            if (sn.inputB.empty()) sn.inputB = ExtractAttr(line, "b");
            sn.inputT = ExtractAttr(line, "inT");
            if (sn.inputT.empty()) sn.inputT = ExtractAttr(line, "t");
            std::size_t opPos = std::string_view::npos;
            {
                std::size_t searchPos = 0u;
                while ((searchPos = line.find("op=", searchPos)) != std::string_view::npos) {
                    if (searchPos == 0u || line[searchPos - 1u] == ' ' || line[searchPos - 1u] == '\t') {
                        opPos = searchPos;
                        break;
                    }
                    searchPos += 3u;
                }
            }
            if (opPos != std::string_view::npos) {
                std::string_view rest = line.substr(opPos + 3u);
                std::string opToken;
                if (!rest.empty() && rest.front() == '"') {
                    const std::size_t endQ = rest.find('"', 1u);
                    if (endQ == std::string_view::npos) {
                        if (outError) *outError = "Unterminated ShaderGraph op quote";
                        return false;
                    }
                    opToken = std::string(rest.substr(1u, endQ - 1u));
                } else {
                    const std::size_t ws = rest.find_first_of(" \t\r\n");
                    opToken = std::string(ws == std::string_view::npos ? rest : rest.substr(0u, ws));
                }
                if (opToken.empty()) {
                    if (outError) *outError = "Empty ShaderGraph op";
                    return false;
                }
                std::string lowOp = opToken;
                for (char& ch : lowOp) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                if (lowOp == "uvcoord" || lowOp == "uv") sn.op = ShaderNodeOp::UvCoord;
                else if (lowOp == "timescalar" || lowOp == "time") sn.op = ShaderNodeOp::TimeScalar;
                else if (lowOp == "colorconst" || lowOp == "color") sn.op = ShaderNodeOp::ColorConst;
                else if (lowOp == "floatconst" || lowOp == "float" || lowOp == "scalar") sn.op = ShaderNodeOp::FloatConst;
                else if (lowOp == "multiply" || lowOp == "mul") sn.op = ShaderNodeOp::Multiply;
                else if (lowOp == "add") sn.op = ShaderNodeOp::Add;
                else if (lowOp == "lerp" || lowOp == "mix") sn.op = ShaderNodeOp::Lerp;
                else if (lowOp == "fresnel") sn.op = ShaderNodeOp::Fresnel;
                else if (lowOp == "pbrmaster" || lowOp == "master" || lowOp == "pbr") sn.op = ShaderNodeOp::PbrMaster;
                else {
                    if (std::isspace(static_cast<unsigned char>(opToken.front()))) {
                        if (outError) *outError = "Unknown ShaderGraph op: " + opToken;
                        return false;
                    }
                    errno = 0;
                    char* endPtr = nullptr;
                    const long opNum = std::strtol(opToken.c_str(), &endPtr, 10);
                    if (errno != 0 || endPtr == opToken.c_str() || *endPtr != '\0' ||
                        opNum < 0 || opNum > static_cast<long>(ShaderNodeOp::PbrMaster)) {
                        if (outError) *outError = "Invalid ShaderGraph op: " + opToken;
                        return false;
                    }
                    sn.op = static_cast<ShaderNodeOp>(opNum);
                }
            }
            const std::size_t vp = line.find("val=");
            if (vp != std::string_view::npos) {
                std::string_view rest = line.substr(vp + 4u);
                const std::size_t sp = rest.find(' ');
                if (sp != std::string_view::npos) rest = rest.substr(0, sp);
                int idx = 0;
                std::size_t cs = 0;
                while (cs <= rest.size() && idx < 4) {
                    const std::size_t cm = rest.find(',', cs);
                    const std::string part = std::string(cm == std::string::npos ? rest.substr(cs) : rest.substr(cs, cm - cs));
                    const float parsedVal = static_cast<float>(std::atof(part.c_str()));
                    sn.values[idx++] = std::isfinite(parsedVal) ? parsedVal : 0.0f;
                    if (cm == std::string::npos) break;
                    cs = cm + 1u;
                }
            } else {
                auto tryScalarField = [&](std::string_view keyName, int outIdx) {
                    std::string needle(keyName);
                    needle.push_back('=');
                    std::size_t searchPos = 0u;
                    while ((searchPos = line.find(needle, searchPos)) != std::string_view::npos) {
                        if (searchPos == 0u || line[searchPos - 1u] == ' ' || line[searchPos - 1u] == '\t') {
                            std::string_view rest = line.substr(searchPos + needle.size());
                            if (!rest.empty() && rest.front() != '"') {
                                const std::size_t sp = rest.find(' ');
                                if (sp != std::string_view::npos) rest = rest.substr(0, sp);
                                const float parsedVal = static_cast<float>(std::atof(std::string(rest).c_str()));
                                sn.values[outIdx] = std::isfinite(parsedVal) ? parsedVal : 0.0f;
                            }
                            break;
                        }
                        searchPos += needle.size();
                    }
                };
                if (sn.op == ShaderNodeOp::ColorConst) {
                    tryScalarField("r", 0);
                    tryScalarField("g", 1);
                    tryScalarField("b", 2);
                    tryScalarField("a", 3);
                } else {
                    tryScalarField("v", 0);
                }
            }
            if (!sn.id.empty()) nodes.push_back(std::move(sn));
        }
    }
    if (!sawHdr || nodes.empty()) {
        if (outError) *outError = "Invalid ShaderGraph .agraph";
        return false;
    }
    return true;
}

std::string ShaderGraphDocument::EmitGlslFragmentShader() const {
    std::string glsl =
        "#version 330 core\n"
        "// AUTO-GENERATED PBR SHADER FROM .agraph (" + materialName + ")\n"
        "in vec2 vUv;\n"
        "in vec3 vWorldNormal;\n"
        "in vec3 vViewDir;\n"
        "uniform float uTime;\n"
        "uniform vec3 uSunDir;\n"
        "out vec4 FragColor;\n\n"
        "void main() {\n";

    std::string albedoVar = "vec3(0.8, 0.8, 0.8)";
    std::string roughVar = "vec3(0.5)";
    for (const auto& n : nodes) {
        char line[256];
        switch (n.op) {
            case ShaderNodeOp::UvCoord:
                std::snprintf(line, sizeof(line), "    vec3 n_%s = vec3(vUv, 0.0);\n", n.id.c_str());
                glsl += line;
                break;
            case ShaderNodeOp::TimeScalar:
                std::snprintf(line, sizeof(line), "    vec3 n_%s = vec3(uTime);\n", n.id.c_str());
                glsl += line;
                break;
            case ShaderNodeOp::ColorConst:
                std::snprintf(line, sizeof(line), "    vec3 n_%s = vec3(%.4f, %.4f, %.4f);\n",
                              n.id.c_str(), n.values[0], n.values[1], n.values[2]);
                glsl += line;
                break;
            case ShaderNodeOp::FloatConst:
                std::snprintf(line, sizeof(line), "    vec3 n_%s = vec3(%.4f);\n", n.id.c_str(), n.values[0]);
                glsl += line;
                break;
            case ShaderNodeOp::Multiply:
                std::snprintf(line, sizeof(line), "    vec3 n_%s = n_%s * n_%s;\n",
                              n.id.c_str(), n.inputA.c_str(), n.inputB.c_str());
                glsl += line;
                break;
            case ShaderNodeOp::Add:
                std::snprintf(line, sizeof(line), "    vec3 n_%s = n_%s + n_%s;\n",
                              n.id.c_str(), n.inputA.c_str(), n.inputB.c_str());
                glsl += line;
                break;
            case ShaderNodeOp::Lerp:
                std::snprintf(line, sizeof(line), "    vec3 n_%s = mix(n_%s, n_%s, clamp(n_%s.x, 0.0, 1.0));\n",
                              n.id.c_str(), n.inputA.c_str(), n.inputB.c_str(), n.inputT.c_str());
                glsl += line;
                break;
            case ShaderNodeOp::Fresnel:
                std::snprintf(line, sizeof(line),
                              "    vec3 n_%s = vec3(pow(1.0 - max(dot(normalize(vWorldNormal), normalize(vViewDir)), 0.0), %.4f));\n",
                              n.id.c_str(), n.values[0] > 0.0f ? n.values[0] : 4.0f);
                glsl += line;
                break;
            case ShaderNodeOp::PbrMaster:
                if (!n.inputA.empty()) albedoVar = "n_" + n.inputA;
                if (!n.inputB.empty()) roughVar = "n_" + n.inputB;
                break;
        }
    }

    glsl += "    vec3 N = normalize(vWorldNormal);\n";
    glsl += "    float ndl = max(dot(N, normalize(-uSunDir)), 0.15);\n";
    glsl += "    vec3 lit = (" + albedoVar + ") * ndl * (1.15 - 0.25 * (" + roughVar + ").x);\n";
    glsl += "    FragColor = vec4(lit, 1.0);\n";
    glsl += "}\n";
    return glsl;
}

XamlSplitDesignerSession::XamlSplitDesignerSession(EditorTransactionBus& transactionBus)
    : transactionBus_(transactionBus) {}

bool XamlSplitDesignerSession::LoadSource(std::string xamlText, std::string* outError) {
    selectedElementId_ = -1;
    return aero::XamlDomDocument::Parse(xamlText, dom_, outError);
}

namespace {
class XamlTextPatch final : public IEditorCommand {
public:
    XamlTextPatch(std::string label, std::string document, std::string before, std::string after,
                  std::string mergeKey, XamlSplitDesignerSession::PatchTarget apply)
        : label_(std::move(label)), document_(std::move(document)), before_(std::move(before)),
          after_(std::move(after)), mergeKey_(std::move(mergeKey)), apply_(std::move(apply)) {}

    bool Execute() override { return apply_(before_, after_); }
    bool TryUndo() override { return apply_(after_, before_); }
    void Undo() override { (void)TryUndo(); }
    std::string Description() const override { return label_; }
    std::string MergeKey() const override { return mergeKey_; }
    bool TryMergeWith(const IEditorCommand& next) override {
        const auto* patch = dynamic_cast<const XamlTextPatch*>(&next);
        if (!patch || mergeKey_.empty() || patch->mergeKey_ != mergeKey_ ||
            patch->document_ != document_ || patch->before_ != after_) return false;
        after_ = patch->after_;
        return true;
    }
private:
    std::string label_, document_, before_, after_, mergeKey_;
    XamlSplitDesignerSession::PatchTarget apply_;
};
} // namespace

void XamlSplitDesignerSession::BindPatchTarget(std::string documentKey, PatchTarget target) {
    if (documentKey_ != documentKey) transactionBus_.BreakCoalesceChain();
    documentKey_ = std::move(documentKey);
    patchTarget_ = std::move(target);
}

bool XamlSplitDesignerSession::ReplaceIfCurrent(const std::string& expected, const std::string& replacement) {
    if (dom_.SourceText() != expected) return false;
    aero::XamlDomDocument next;
    if (!aero::XamlDomDocument::Parse(replacement, next, nullptr)) return false;
    dom_ = std::move(next);
    return true;
}

bool XamlSplitDesignerSession::CommitPatch(std::string description, std::string replacement, std::string mergeKey) {
    auto target = patchTarget_;
    if (!target) {
        target = [this](const auto& expected, const auto& text) { return ReplaceIfCurrent(expected, text); };
    }
    return transactionBus_.Commit(std::make_unique<XamlTextPatch>(
        std::move(description), documentKey_, dom_.SourceText(), std::move(replacement),
        std::move(mergeKey), std::move(target)));
}

std::int32_t XamlSplitDesignerSession::SyncSelectionFromCodeCursor(
    std::int32_t line1Based,
    std::int32_t col1Based) noexcept {
    selectedElementId_ = dom_.FindElementAtLineCol(line1Based, col1Based);
    return selectedElementId_;
}

bool XamlSplitDesignerSession::SetAttributeFromDesigner(
    std::int32_t elementId,
    std::string_view attrName,
    std::string_view newValue,
    std::string mergeKey) {
    aero::XamlDomDocument working = dom_;
    if (!working.SetAttributeInPlace(elementId, attrName, newValue, nullptr)) {
        return false;
    }
    return CommitPatch("Set XAML " + std::string(attrName), working.SourceText(), std::move(mergeKey));
}

bool XamlSplitDesignerSession::RemoveAttributeFromDesigner(
    std::int32_t elementId,
    std::string_view attrName,
    std::string mergeKey) {
    aero::XamlDomDocument working = dom_;
    if (!working.RemoveAttributeInPlace(elementId, attrName, nullptr)) {
        return false;
    }
    return CommitPatch("Reset XAML " + std::string(attrName), working.SourceText(), std::move(mergeKey));
}

bool XamlSplitDesignerSession::InsertChildControlFromPalette(
    std::int32_t parentElementId,
    std::string_view childTagSnippet) {
    aero::XamlDomDocument working = dom_;
    if (!working.InsertChildInPlace(parentElementId, childTagSnippet, 4u, nullptr)) {
        return false;
    }
    return CommitPatch("Insert XAML Control", working.SourceText());
}

bool XamlSplitDesignerSession::InsertChildAtIndexFromDesigner(
    std::int32_t parentElementId,
    std::size_t childIndex,
    std::string_view childTagSnippet,
    std::string mergeKey) {
    aero::XamlDomDocument working = dom_;
    if (!xaml_ops::InsertChildAtIndexInPlace(working, parentElementId, childIndex, childTagSnippet, 4u, nullptr)) {
        return false;
    }
    return CommitPatch("Insert XAML Control at Slot", working.SourceText(), std::move(mergeKey));
}

bool XamlSplitDesignerSession::RemoveElementFromDesigner(
    std::int32_t elementId,
    std::string mergeKey) {
    aero::XamlDomDocument working = dom_;
    if (!working.RemoveElementInPlace(elementId, nullptr)) {
        return false;
    }
    return CommitPatch("Delete XAML Element", working.SourceText(), std::move(mergeKey));
}

bool XamlSplitDesignerSession::WrapElementsFromDesigner(
    const std::vector<std::int32_t>& elementIds,
    std::string_view wrapperTag,
    std::string_view wrapperAttributes,
    std::string mergeKey) {
    aero::XamlDomDocument working = dom_;
    if (!xaml_ops::WrapElementsInPlace(working, elementIds, wrapperTag, wrapperAttributes, 4u, nullptr)) {
        return false;
    }
    return CommitPatch("Wrap in <" + std::string(wrapperTag) + ">", working.SourceText(), std::move(mergeKey));
}

bool XamlSplitDesignerSession::ApplySourcePatchFromDesigner(
    const std::string& nextText,
    std::string description,
    std::string mergeKey) {
    const std::string beforeText = dom_.SourceText();
    if (nextText == beforeText) return false;
    aero::XamlDomDocument probe;
    if (!aero::XamlDomDocument::Parse(nextText, probe, nullptr)) {
        return false;
    }
    return CommitPatch(std::move(description), nextText, std::move(mergeKey));
}

LanguageWorkbenchBridge::LanguageWorkbenchBridge() {
    realscript::compiler::CompilationOptions opts{};
    opts.allowDefaultBuiltinPacks = true;
    service_.setCompilationOptions(opts);
    realscript::game::GameApi defaultApi;
    RegisterEngineScriptSdkStubs(defaultApi);
    engineAmbientSources_ = BuildEngineAmbientStubSources(defaultApi);
    ambientDirty_ = true;
#ifdef AEROGUI_STDLIB_DIR
    stdlibRootDir_ = AEROGUI_STDLIB_DIR;
#endif
#ifdef AEROGUI_STDLIB_DLL_PATH
    stdlibDllPath_ = AEROGUI_STDLIB_DLL_PATH;
#endif
#ifdef AEROSTUDIO_ROOT_DIR
    stubCacheDir_ = (std::filesystem::path(AEROSTUDIO_ROOT_DIR) / ".aerocache" / "ui_stdlib_stubs").generic_string();
#endif
}

void LanguageWorkbenchBridge::SetStubCacheDir(std::string_view cacheDir) {
    if (stubCacheDir_ == cacheDir) return;
    stubCacheDir_ = std::string(cacheDir);
}

void LanguageWorkbenchBridge::SetUiStdlibRootDir(std::string_view stdlibRootDir) {
    if (stdlibRootDir_ == stdlibRootDir) return;
    stdlibRootDir_ = std::string(stdlibRootDir);
    useCustomStdlibRoot_ = true;
    stdlibLoaded_ = false;
    stdlibAmbientSources_.clear();
    if (uiPrecompiledAttached_) {
        realscript::compiler::CompilationOptions opts{};
        opts.allowDefaultBuiltinPacks = true;
        service_.setCompilationOptions(opts);
        uiPrecompiledAttached_ = false;
    }
    if (needUiStdlib_) {
        ambientDirty_ = true;
    }
}

void LanguageWorkbenchBridge::SetUiStdlibDllPath(std::string_view stdlibDllPath) {
    if (stdlibDllPath_ == stdlibDllPath) return;
    stdlibDllPath_ = std::string(stdlibDllPath);
    useCustomStdlibRoot_ = false;
    stdlibLoaded_ = false;
    stdlibAmbientSources_.clear();
    if (uiPrecompiledAttached_) {
        realscript::compiler::CompilationOptions opts{};
        opts.allowDefaultBuiltinPacks = true;
        service_.setCompilationOptions(opts);
        uiPrecompiledAttached_ = false;
    }
    if (needUiStdlib_) {
        ambientDirty_ = true;
    }
}

void LanguageWorkbenchBridge::EnsureAmbientSourcesSynced(std::string_view activeContent) {
    if (!needUiStdlib_) {
        if (!xamlGeneratedSources_.empty() ||
            activeContent.find("Aero.UI") != std::string_view::npos ||
            activeContent.find("Aero.Native") != std::string_view::npos) {
            needUiStdlib_ = true;
            ambientDirty_ = true;
        }
    }
    if (needUiStdlib_ && !stdlibLoaded_) {
        std::shared_ptr<const realscript::compiler::PrecompiledFrontendPack> precompiledPack;
        if (!useCustomStdlibRoot_) {
            precompiledPack = LoadCachedUiStdlibFrontendPack(stdlibDllPath_);
        }
        if (precompiledPack) {
            if (!uiPrecompiledAttached_) {
                realscript::compiler::CompilationOptions opts{};
                opts.allowDefaultBuiltinPacks = true;
                opts.precompiledModules = std::move(precompiledPack);
                service_.setCompilationOptions(std::move(opts));
                uiPrecompiledAttached_ = true;
            }
            stdlibAmbientSources_.clear();
        } else {
            stdlibAmbientSources_ = LoadOrBuildUiStdlibDeclarationStubs(stdlibRootDir_, stubCacheDir_);
        }
        stdlibLoaded_ = true;
        ambientDirty_ = true;
    }
    if (!ambientDirty_) return;

    std::vector<realscript::compiler::SourceFile> merged;
    merged.reserve(engineAmbientSources_.size() +
                   (needUiStdlib_ ? (stdlibAmbientSources_.size() + xamlGeneratedSources_.size()) : 0u));
    for (const auto& sf : engineAmbientSources_) {
        merged.push_back(sf);
    }
    if (needUiStdlib_) {
        for (const auto& sf : stdlibAmbientSources_) {
            merged.push_back(sf);
        }
        for (const auto& sf : xamlGeneratedSources_) {
            merged.push_back(sf);
        }
    }
    service_.setAmbientSources(std::move(merged));
    ambientDirty_ = false;
}

void LanguageWorkbenchBridge::InjectEngineAmbientStubs(const realscript::game::GameApi& api) {
    engineAmbientSources_ = BuildEngineAmbientStubSources(api);
    ambientDirty_ = true;
    EnsureAmbientSourcesSynced({});
}

void LanguageWorkbenchBridge::InjectAmbientStubText(std::string_view stubSource) {
    std::vector<realscript::compiler::SourceFile> files;
    std::size_t idx = 0u;
    std::string current;
    std::size_t pos = 0u;
    while (pos <= stubSource.size()) {
        const std::size_t nl = stubSource.find('\n', pos);
        const std::string_view line = (nl == std::string_view::npos)
            ? stubSource.substr(pos)
            : stubSource.substr(pos, nl - pos);
        pos = (nl == std::string_view::npos) ? (stubSource.size() + 1u) : (nl + 1u);

        const std::string_view trimmed = TrimSv(line);
        if (trimmed.rfind("module ", 0) == 0 && !current.empty()) {
            files.push_back({"__ambient_stub_" + std::to_string(idx++) + ".rscript", std::move(current)});
            current.clear();
        }
        current.append(line.data(), line.size());
        current.push_back('\n');
    }
    if (!TrimSv(current).empty()) {
        files.push_back({"__ambient_stub_" + std::to_string(idx++) + ".rscript", std::move(current)});
    }
    engineAmbientSources_ = std::move(files);
    ambientDirty_ = true;
    EnsureAmbientSourcesSynced({});
}

void LanguageWorkbenchBridge::SetXamlCodeBehindSources(
    const std::vector<realscript::compiler::SourceFile>& xamlFiles) {
    std::vector<realscript::compiler::SourceFile> nextGenerated;
    nextGenerated.reserve(xamlFiles.size());
    for (const auto& xf : xamlFiles) {
        if (xf.content.find("x:Class") == std::string::npos) {
            continue;
        }
        std::vector<std::string> emitDiags;
        std::string partialRs = aero::AeroCompilerV3::EmitPartialRsStub(xf.path, xf.content, &emitDiags);
        if (!partialRs.empty()) {
            std::string genPath = xf.path;
            if (genPath.size() >= 5u && genPath.substr(genPath.size() - 5u) == ".xaml") {
                genPath = genPath.substr(0u, genPath.size() - 5u);
            }
            genPath += ".g.rscript";
            nextGenerated.push_back(realscript::compiler::SourceFile{std::move(genPath), std::move(partialRs)});
        }
    }
    bool changed = (nextGenerated.size() != xamlGeneratedSources_.size());
    if (!changed) {
        for (std::size_t i = 0u; i < nextGenerated.size(); ++i) {
            if (nextGenerated[i].path != xamlGeneratedSources_[i].path ||
                nextGenerated[i].content != xamlGeneratedSources_[i].content) {
                changed = true;
                break;
            }
        }
    }
    if (changed) {
        xamlGeneratedSources_ = std::move(nextGenerated);
        if (!xamlGeneratedSources_.empty()) {
            needUiStdlib_ = true;
        }
        ambientDirty_ = true;
    }
}

void LanguageWorkbenchBridge::SyncProjectScriptSources(
    const std::vector<realscript::compiler::SourceFile>& scriptFiles) {
    std::vector<std::string> nextPaths;
    nextPaths.reserve(scriptFiles.size() + 8u);

    auto upsertDoc = [&](const std::string& lsPath, const std::string& content) {
        if (lsPath.empty()) return;
        if (std::find(nextPaths.begin(), nextPaths.end(), lsPath) == nextPaths.end()) {
            nextPaths.push_back(lsPath);
        }
        if (!service_.isOpenDocument(lsPath)) {
            service_.open(lsPath, content, nextVersion_++);
        } else if (service_.documentContent(lsPath) != content) {
            service_.update(lsPath, content, nextVersion_++);
        }
    };

    std::filesystem::path inferredProjectRoot;
    for (const auto& sf : scriptFiles) {
        if (inferredProjectRoot.empty()) {
            inferredProjectRoot = TryInferProjectRootFromDocPath(sf.path);
        }
        if (sf.path.size() >= 7u && sf.path.substr(sf.path.size() - 7u) == ".agraph") {
            std::string genRs;
            if (CompileAgraphTextToRealScript(sf.content, genRs)) {
                upsertDoc(ToLanguageServiceDocPath(sf.path + ".g.rs"), genRs);
            }
            continue;
        }
        const bool isRs = sf.path.size() >= 3u && sf.path.substr(sf.path.size() - 3u) == ".rs";
        const bool isRscript = sf.path.size() >= 8u && sf.path.substr(sf.path.size() - 8u) == ".rscript";
        if (!isRs && !isRscript) {
            continue;
        }
        upsertDoc(ToLanguageServiceDocPath(sf.path), sf.content);
    }

    // Auto-populate generated .agraph.g.rs virtual units from project .agraph files on disk
    if (!inferredProjectRoot.empty()) {
        std::error_code ec;
        for (std::filesystem::recursive_directory_iterator it(inferredProjectRoot, ec), end; it != end; it.increment(ec)) {
            if (ec) break;
            if (it->is_directory(ec)) {
                const std::string dn = it->path().filename().string();
                if (dn == ".git" || dn == ".aerocache" || dn == "build" || dn == "plugins") {
                    it.disable_recursion_pending();
                }
                continue;
            }
            if (!it->is_regular_file(ec)) continue;
            if (it->path().extension() != ".agraph") continue;
            const auto u8 = it->path().generic_u8string();
            const std::string absGraphPath(reinterpret_cast<const char*>(u8.data()), u8.size());
            const std::string lsPath = ToLanguageServiceDocPath(absGraphPath + ".g.rs");
            if (std::find(nextPaths.begin(), nextPaths.end(), lsPath) != nextPaths.end()) {
                continue;
            }
            std::string genRs;
            if (CompileAgraphTextToRealScript(ReadTextFileQuick(it->path()), genRs)) {
                upsertDoc(lsPath, genRs);
            }
        }
    }

    for (const auto& oldPath : syncedProjectDocPaths_) {
        if (std::find(nextPaths.begin(), nextPaths.end(), oldPath) == nextPaths.end() &&
            service_.isOpenDocument(oldPath)) {
            service_.close(oldPath);
        }
    }
    syncedProjectDocPaths_ = std::move(nextPaths);
}

void LanguageWorkbenchBridge::ResetProjectSources() {
    for (const auto& oldPath : syncedProjectDocPaths_) {
        if (service_.isOpenDocument(oldPath)) {
            service_.close(oldPath);
        }
    }
    syncedProjectDocPaths_.clear();
    if (!xamlGeneratedSources_.empty()) {
        xamlGeneratedSources_.clear();
        ambientDirty_ = true;
    }
}

std::vector<realscript::tooling::LanguageDiagnostic> LanguageWorkbenchBridge::OpenOrUpdateDocument(
    const std::string& virtualOrAbsPath,
    const std::string& content) {
    if (virtualOrAbsPath.size() >= 7u &&
        virtualOrAbsPath.substr(virtualOrAbsPath.size() - 7u) == ".agraph") {
        std::string genRs;
        if (!CompileAgraphTextToRealScript(content, genRs)) {
            return {};
        }
        EnsureAmbientSourcesSynced(genRs);
        const std::string lsPath = ToLanguageServiceDocPath(virtualOrAbsPath + ".g.rs");
        if (!service_.isOpenDocument(lsPath)) {
            service_.open(lsPath, genRs, nextVersion_++);
        } else if (service_.documentContent(lsPath) != genRs) {
            service_.update(lsPath, genRs, nextVersion_++);
        }
        if (std::find(syncedProjectDocPaths_.begin(), syncedProjectDocPaths_.end(), lsPath) == syncedProjectDocPaths_.end()) {
            syncedProjectDocPaths_.push_back(lsPath);
        }
        auto diags = service_.diagnostics(lsPath);
        for (auto& d : diags) {
            d.location.path = virtualOrAbsPath;
        }
        return diags;
    }

    if (syncedProjectDocPaths_.empty()) {
        const auto inferredRoot = TryInferProjectRootFromDocPath(virtualOrAbsPath);
        if (!inferredRoot.empty()) {
            std::error_code ec;
            const auto graphsDir = inferredRoot / "graphs";
            if (std::filesystem::is_directory(graphsDir, ec)) {
                for (const auto& entry : std::filesystem::recursive_directory_iterator(graphsDir, ec)) {
                    if (ec || !entry.is_regular_file(ec) || entry.path().extension() != ".agraph") continue;
                    std::string genRs;
                    if (CompileAgraphTextToRealScript(ReadTextFileQuick(entry.path()), genRs)) {
                        const auto u8 = entry.path().generic_u8string();
                        const std::string absG(reinterpret_cast<const char*>(u8.data()), u8.size());
                        const std::string gLsPath = ToLanguageServiceDocPath(absG + ".g.rs");
                        if (!service_.isOpenDocument(gLsPath)) {
                            service_.open(gLsPath, genRs, nextVersion_++);
                        }
                        syncedProjectDocPaths_.push_back(gLsPath);
                    }
                }
            }
        }
    }

    EnsureAmbientSourcesSynced(content);
    const std::string lsPath = ToLanguageServiceDocPath(virtualOrAbsPath);
    if (!service_.isOpenDocument(lsPath)) {
        service_.open(lsPath, content, nextVersion_++);
    } else if (service_.documentContent(lsPath) != content) {
        service_.update(lsPath, content, nextVersion_++);
    }
    if (virtualOrAbsPath.size() >= 3u &&
        virtualOrAbsPath.substr(virtualOrAbsPath.size() - 3u) == ".rs") {
        xamlService_.IngestRawScriptSource(content);
        xamlService_.FinalizeSchema();
    }
    auto diags = service_.diagnostics(lsPath);
    for (auto& d : diags) {
        d.location.path = virtualOrAbsPath;
    }
    return diags;
}

std::vector<realscript::tooling::CompletionItem> LanguageWorkbenchBridge::CompleteAt(
    const std::string& path,
    std::size_t line0Based,
    std::size_t col0Based) {
    const std::string lsPath = ToLanguageServiceDocPath(path);
    EnsureAmbientSourcesSynced(service_.documentContent(lsPath));
    return service_.completion(lsPath, realscript::text::LinePosition{line0Based, col0Based});
}

std::optional<realscript::tooling::HoverInfo> LanguageWorkbenchBridge::HoverAt(
    const std::string& path,
    std::size_t line0Based,
    std::size_t col0Based) {
    const std::string lsPath = ToLanguageServiceDocPath(path);
    EnsureAmbientSourcesSynced(service_.documentContent(lsPath));
    return service_.hover(lsPath, realscript::text::LinePosition{line0Based, col0Based});
}

std::string LanguageWorkbenchBridge::FormatDocumentText(const std::string& path) {
    const std::string lsPath = ToLanguageServiceDocPath(path);
    const std::string original = service_.documentContent(lsPath);
    const auto edits = service_.formatDocument(lsPath, 4u);
    if (edits.empty()) return original;
    if (edits.size() == 1u) {
        return edits.front().replacement;
    }
    return original;
}

} // namespace aero_studio
