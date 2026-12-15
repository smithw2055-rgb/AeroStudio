#include "aero_studio/project/ProjectManager.hpp"

#include "realscript/text/AssetGuid.h"
#include "realscript/tooling/Json.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#else
#include <cstdio>
#endif

namespace aero_studio {

namespace {

[[nodiscard]] std::string ToUtf8GenericStr(const std::filesystem::path& p) {
    const auto u8 = p.generic_u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

[[nodiscard]] std::filesystem::path U8Path(std::string_view utf8) {
    return std::filesystem::u8path(utf8.begin(), utf8.end());
}

[[nodiscard]] std::string ReadWholeFile(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in.is_open()) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string text = ss.str();
    if (text.size() >= 3u &&
        static_cast<unsigned char>(text[0]) == 0xEFu &&
        static_cast<unsigned char>(text[1]) == 0xBBu &&
        static_cast<unsigned char>(text[2]) == 0xBFu) {
        text.erase(0u, 3u);
    }
    return text;
}

bool WriteWholeFile(const std::filesystem::path& p, std::string_view content) {
    std::error_code ec;
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path(), ec);
    }
    std::ofstream out(p, std::ios::binary);
    if (!out.is_open()) return false;
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    return out.good();
}

[[nodiscard]] std::string SanitizeProjectStem(std::string_view name) {
    std::string out;
    out.reserve(name.size());
    for (char ch : name) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (std::isalnum(u) || ch == '_' || ch == '-') {
            out.push_back(ch);
        } else if (ch == ' ') {
            out.push_back('_');
        }
    }
    if (out.empty()) out = "AeroProject";
    return out;
}

[[nodiscard]] std::string NormalizeRel(std::string_view p) {
    std::string out(p);
    for (char& ch : out) {
        if (ch == '\\') ch = '/';
    }
    while (out.size() >= 2 && out[0] == '.' && out[1] == '/') {
        out.erase(0, 2);
    }
    return out;
}

[[nodiscard]] std::string TrimLowerAscii(std::string_view sv) {
    std::size_t b = 0u;
    std::size_t e = sv.size();
    while (b < e && std::isspace(static_cast<unsigned char>(sv[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(sv[e - 1u]))) --e;
    std::string out;
    out.reserve(e - b);
    for (std::size_t i = b; i < e; ++i) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(sv[i]))));
    }
    return out;
}

[[nodiscard]] bool IsKnownCapabilityToken(std::string_view tok) noexcept {
    return tok == "ui" || tok == "motion" || tok == "scene2d" || tok == "scene3d" || tok == "script";
}

[[nodiscard]] std::optional<std::filesystem::path> FindGitRepoRoot(const std::filesystem::path& dir) {
    std::error_code ec;
    std::filesystem::path cur = std::filesystem::weakly_canonical(dir, ec);
    if (ec) cur = dir;
    for (int depth = 0; depth < 64 && !cur.empty(); ++depth) {
        if (std::filesystem::exists(cur / ".git", ec)) {
            return cur;
        }
        const auto parent = cur.parent_path();
        if (parent == cur) break;
        cur = parent;
    }
    return std::nullopt;
}

bool RunGitStatusPorcelain(const std::filesystem::path& workingDir, std::string& outStdout, std::string& outErr) {
    outStdout.clear();
    outErr.clear();
#ifdef _WIN32
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE readPipe = nullptr;
    HANDLE writePipe = nullptr;
    if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) {
        outErr = "Failed to create stdout pipe for git status";
        return false;
    }
    SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = writePipe;
    si.hStdError = writePipe;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"git status --porcelain -uall -- .";
    std::wstring cwd = workingDir.wstring();
    const BOOL ok = CreateProcessW(
        nullptr,
        cmd.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr,
        cwd.c_str(),
        &si,
        &pi);

    CloseHandle(writePipe);
    if (!ok) {
        CloseHandle(readPipe);
        outErr = "Failed to spawn git status";
        return false;
    }

    char buf[2048];
    DWORD bytesRead = 0;
    while (ReadFile(readPipe, buf, sizeof(buf), &bytesRead, nullptr) && bytesRead > 0) {
        outStdout.append(buf, bytesRead);
    }
    WaitForSingleObject(pi.hProcess, 5000);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(readPipe);
    if (exitCode != 0) {
        outErr = "git status exited with code " + std::to_string(exitCode);
        return false;
    }
    return true;
#else
    auto quotePosix = [](std::string_view arg) -> std::string {
        std::string out;
        out.reserve(arg.size() + 2u);
        out.push_back('\'');
        for (char c : arg) {
            if (c == '\'') out += "'\\''";
            else out.push_back(c);
        }
        out.push_back('\'');
        return out;
    };
    const std::string cmd = "git -C " + quotePosix(ToUtf8GenericStr(workingDir)) + " status --porcelain -uall -- . 2>/dev/null";
    FILE* pipe = popen(cmd.c_str(), "r");
    if (!pipe) {
        outErr = "Failed to spawn git status";
        return false;
    }
    char buf[2048];
    while (std::fgets(buf, sizeof(buf), pipe) != nullptr) {
        outStdout += buf;
    }
    const int rc = pclose(pipe);
    return rc == 0;
#endif
}

} // namespace

// ============================================================================
// PhysicsLayerConfig
// ============================================================================
PhysicsLayerConfig::PhysicsLayerConfig() {
    layerNames = {
        "Default", "Player", "Enemy", "World",
        "Projectile", "Trigger", "UI", "Debris",
        "Layer8", "Layer9", "Layer10", "Layer11",
        "Layer12", "Layer13", "Layer14", "Layer15",
    };
    collisionMatrix.fill(0xFFFFu);
}

void PhysicsLayerConfig::SetLayersCollide(std::size_t layerA, std::size_t layerB, bool collide) noexcept {
    if (layerA >= kMaxLayers || layerB >= kMaxLayers) return;
    const std::uint16_t bitA = static_cast<std::uint16_t>(1u << layerA);
    const std::uint16_t bitB = static_cast<std::uint16_t>(1u << layerB);
    if (collide) {
        collisionMatrix[layerA] = static_cast<std::uint16_t>(collisionMatrix[layerA] | bitB);
        collisionMatrix[layerB] = static_cast<std::uint16_t>(collisionMatrix[layerB] | bitA);
    } else {
        collisionMatrix[layerA] = static_cast<std::uint16_t>(collisionMatrix[layerA] & ~bitB);
        collisionMatrix[layerB] = static_cast<std::uint16_t>(collisionMatrix[layerB] & ~bitA);
    }
}

bool PhysicsLayerConfig::LayersCollide(std::size_t layerA, std::size_t layerB) const noexcept {
    if (layerA >= kMaxLayers || layerB >= kMaxLayers) return false;
    const std::uint16_t bitB = static_cast<std::uint16_t>(1u << layerB);
    return (collisionMatrix[layerA] & bitB) != 0u;
}

// ============================================================================
// ProjectSettings (.aeroproj JSON)
// ============================================================================
std::vector<std::string> ProjectSettings::InferredCapabilities() const {
    const std::string modeLower = TrimLowerAscii(defaultRenderMode);
    if (modeLower == "ui" && startupScenePath.empty()) {
        return {"ui", "motion", "script"};
    }
    if (modeLower == "2d") {
        return {"scene2d", "ui", "motion", "script"};
    }
    return {"scene3d", "scene2d", "ui", "motion", "script"};
}

std::vector<std::string> ProjectSettings::EffectiveCapabilities() const {
    std::vector<std::string> out;
    for (const auto& raw : capabilities) {
        const std::string tok = TrimLowerAscii(raw);
        if (!IsKnownCapabilityToken(tok)) continue;
        if (std::find(out.begin(), out.end(), tok) == out.end()) {
            out.push_back(tok);
        }
    }
    if (out.empty()) {
        return InferredCapabilities();
    }
    return out;
}

bool ProjectSettings::HasCapability(std::string_view token) const {
    const std::string want = TrimLowerAscii(token);
    if (want.empty()) return false;
    const auto eff = EffectiveCapabilities();
    return std::find(eff.begin(), eff.end(), want) != eff.end();
}

std::string ProjectSettings::CapabilitiesSummary() const {
    const auto eff = EffectiveCapabilities();
    std::string out;
    for (std::size_t i = 0; i < eff.size(); ++i) {
        if (i > 0u) out.push_back(',');
        out += eff[i];
    }
    return out;
}

std::string ProjectSettings::SerializeToJson() const {
    using realscript::tooling::Json;

    Json::Array actionsArr;
    for (const auto& act : inputActions) {
        Json::Array keysArr;
        for (const auto& k : act.keys) keysArr.emplace_back(k);
        Json::Array mouseArr;
        for (const auto& m : act.mouseButtons) mouseArr.emplace_back(m);
        Json::Object actObj{
            {"actionName", act.actionName},
            {"keys", Json(std::move(keysArr))},
            {"mouseButtons", Json(std::move(mouseArr))},
            {"axisName", act.axisName},
            {"axisScale", static_cast<double>(act.axisScale)},
        };
        actionsArr.emplace_back(std::move(actObj));
    }

    Json::Array layerNamesArr;
    Json::Array matrixArr;
    for (std::size_t i = 0; i < PhysicsLayerConfig::kMaxLayers; ++i) {
        layerNamesArr.emplace_back(physicsLayers.layerNames[i]);
        matrixArr.emplace_back(static_cast<std::int64_t>(physicsLayers.collisionMatrix[i]));
    }

    Json::Object physicsObj{
        {"layerNames", Json(std::move(layerNamesArr))},
        {"collisionMatrix", Json(std::move(matrixArr))},
    };

    Json::Object root{
        {"format", "aeroproj-v2"},
        {"projectName", projectName},
        {"engineVersion", engineVersion},
        {"startupXamlPath", startupXamlPath},
        {"startupScenePath", startupScenePath},
        {"runtimeExecutable", runtimeExecutable},
        {"runtimeArgs", runtimeArgs},
        {"useTextOfpaShards", useTextOfpaShards},
        {"defaultRenderMode", defaultRenderMode},
        {"physicsBackend2D", physicsBackend2D},
        {"physicsBackend3D", physicsBackend3D},
        {"audioBackend", audioBackend},
        {"targetWidth", static_cast<std::int64_t>(targetWidth)},
        {"targetHeight", static_cast<std::int64_t>(targetHeight)},
        {"inputActions", Json(std::move(actionsArr))},
        {"physicsLayers", Json(std::move(physicsObj))},
    };
    if (!buildRoots.empty()) {
        Json::Array roots;
        for (const auto& path : buildRoots) roots.emplace_back(path);
        root["buildRoots"] = Json(std::move(roots));
    }
    if (!capabilities.empty()) {
        Json::Array capsArr;
        for (const auto& c : capabilities) {
            capsArr.emplace_back(c);
        }
        root["capabilities"] = Json(std::move(capsArr));
    }
    return Json(std::move(root)).dump();
}

bool ProjectSettings::ParseFromJson(std::string_view jsonText, std::string* outError) {
    if (jsonText.size() >= 3u &&
        static_cast<unsigned char>(jsonText[0]) == 0xEFu &&
        static_cast<unsigned char>(jsonText[1]) == 0xBBu &&
        static_cast<unsigned char>(jsonText[2]) == 0xBFu) {
        jsonText.remove_prefix(3u);
    }
    std::string parseErr;
    const auto parsed = realscript::tooling::Json::parse(std::string(jsonText), parseErr);
    if (!parsed.has_value() || !parsed->isObject()) {
        if (outError) *outError = "Invalid .aeroproj JSON: " + parseErr;
        return false;
    }

    projectName = "UntitledProject";
    engineVersion = "0.2.0";
    startupXamlPath.clear();
    startupScenePath.clear();
    buildRoots.clear();
    runtimeExecutable.clear();
    runtimeArgs.clear();
    useTextOfpaShards = false;
    defaultRenderMode = "UI";
    physicsBackend2D = "Deterministic";
    physicsBackend3D = "Deterministic";
    audioBackend = "WASAPI";
    targetWidth = 1280u;
    targetHeight = 720u;
    capabilities.clear();

    const auto& obj = *parsed;
    if (const auto* v = obj.find("projectName"); v && v->isString()) projectName = v->stringValue();
    if (const auto* v = obj.find("engineVersion"); v && v->isString()) engineVersion = v->stringValue();
    if (const auto* v = obj.find("startupXamlPath"); v && v->isString()) startupXamlPath = v->stringValue();
    if (const auto* v = obj.find("startupScenePath"); v && v->isString()) startupScenePath = v->stringValue();
    if (const auto* v = obj.find("runtimeExecutable"); v && v->isString()) runtimeExecutable = v->stringValue();
    if (const auto* v = obj.find("runtimeArgs"); v && v->isString()) runtimeArgs = v->stringValue();
    if (const auto* v = obj.find("useTextOfpaShards"); v && v->isBool()) useTextOfpaShards = v->boolValue();
    if (const auto* v = obj.find("defaultRenderMode"); v && v->isString()) defaultRenderMode = v->stringValue();
    if (const auto* v = obj.find("physicsBackend2D"); v && v->isString()) physicsBackend2D = v->stringValue();
    if (const auto* v = obj.find("physicsBackend3D"); v && v->isString()) physicsBackend3D = v->stringValue();
    if (const auto* v = obj.find("audioBackend"); v && v->isString()) audioBackend = v->stringValue();
    if (const auto* v = obj.find("targetWidth"); v && v->isNumber()) {
        targetWidth = static_cast<std::uint32_t>(std::max<std::int64_t>(64, v->integerValue(1280)));
    }
    if (const auto* v = obj.find("targetHeight"); v && v->isNumber()) {
        targetHeight = static_cast<std::uint32_t>(std::max<std::int64_t>(64, v->integerValue(720)));
    }
    if (const auto* roots = obj.find("buildRoots")) {
        if (!roots->isArray()) {
            if (outError) *outError = "buildRoots must be an array of asset paths";
            return false;
        }
        for (const auto& item : roots->arrayValue()) {
            if (!item.isString() || item.stringValue().empty()) {
                if (outError) *outError = "Invalid buildRoots path";
                return false;
            }
            const auto assetPath = U8Path(item.stringValue());
            if (assetPath.has_root_path() || std::find(assetPath.begin(), assetPath.end(), "..") != assetPath.end()) {
                if (outError) *outError = "buildRoots must stay inside the project";
                return false;
            }
            buildRoots.push_back(item.stringValue());
        }
    }
    if (const auto* caps = obj.find("capabilities"); caps && caps->isArray()) {
        for (const auto& item : caps->arrayValue()) {
            if (!item.isString()) continue;
            const std::string tok = TrimLowerAscii(item.stringValue());
            if (!tok.empty()) {
                capabilities.push_back(tok);
            }
        }
    }

    inputActions.clear();
    if (const auto* acts = obj.find("inputActions"); acts && acts->isArray()) {
        for (const auto& item : acts->arrayValue()) {
            if (!item.isObject()) continue;
            InputActionBinding binding{};
            if (const auto* n = item.find("actionName"); n && n->isString()) binding.actionName = n->stringValue();
            if (const auto* a = item.find("axisName"); a && a->isString()) binding.axisName = a->stringValue();
            if (const auto* s = item.find("axisScale"); s && s->isNumber()) binding.axisScale = static_cast<float>(s->numberValue(1.0));
            if (const auto* ks = item.find("keys"); ks && ks->isArray()) {
                for (const auto& k : ks->arrayValue()) {
                    if (k.isString()) binding.keys.push_back(k.stringValue());
                }
            }
            if (const auto* ms = item.find("mouseButtons"); ms && ms->isArray()) {
                for (const auto& m : ms->arrayValue()) {
                    if (m.isString()) binding.mouseButtons.push_back(m.stringValue());
                }
            }
            if (!binding.actionName.empty()) {
                inputActions.push_back(std::move(binding));
            }
        }
    }

    physicsLayers = PhysicsLayerConfig{};
    if (const auto* phys = obj.find("physicsLayers"); phys && phys->isObject()) {
        if (const auto* names = phys->find("layerNames"); names && names->isArray()) {
            const auto& arr = names->arrayValue();
            for (std::size_t i = 0; i < std::min(arr.size(), PhysicsLayerConfig::kMaxLayers); ++i) {
                if (arr[i].isString()) physicsLayers.layerNames[i] = arr[i].stringValue();
            }
        }
        if (const auto* mat = phys->find("collisionMatrix"); mat && mat->isArray()) {
            const auto& arr = mat->arrayValue();
            for (std::size_t i = 0; i < std::min(arr.size(), PhysicsLayerConfig::kMaxLayers); ++i) {
                if (arr[i].isNumber()) {
                    physicsLayers.collisionMatrix[i] = static_cast<std::uint16_t>(arr[i].integerValue(0xFFFF) & 0xFFFF);
                }
            }
        }
    }
    return true;
}

bool ProjectSettings::SaveToFile(const std::filesystem::path& path, std::string* outError) const {
    if (!WriteWholeFile(path, SerializeToJson())) {
        if (outError) *outError = "Failed to save .aeroproj file: " + ToUtf8GenericStr(path);
        return false;
    }
    return true;
}

bool ProjectSettings::LoadFromFile(const std::filesystem::path& path, std::string* outError) {
    const std::string text = ReadWholeFile(path);
    if (text.empty()) {
        if (outError) *outError = "Failed to read .aeroproj file: " + ToUtf8GenericStr(path);
        return false;
    }
    return ParseFromJson(text, outError);
}

// ============================================================================
// ProjectHubService
// ============================================================================
std::filesystem::path ProjectHubService::FindProjectManifest(const std::filesystem::path& projectDir) {
    std::error_code ec;
    if (projectDir.empty() || !std::filesystem::is_directory(projectDir, ec)) return {};
    const auto canonical = projectDir / "project.aeroproj";
    if (std::filesystem::is_regular_file(canonical, ec)) return canonical;
    ec.clear();
    std::filesystem::path manifest;
    for (std::filesystem::directory_iterator it(projectDir, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() != ".aeroproj") continue;
        if (!it->is_regular_file(ec)) continue;
        if (!manifest.empty()) return {}; // A directory must identify exactly one project.
        manifest = it->path();
    }
    return ec ? std::filesystem::path{} : manifest;
}

ProjectHubService::ProjectHubService(std::filesystem::path hubDataDir)
    : hubDataDir_(std::move(hubDataDir)) {
    if (!hubDataDir_.empty()) {
        LoadRecentProjects();
    }
}

std::filesystem::path ProjectHubService::RecentProjectsFilePath() const {
    return hubDataDir_.empty() ? std::filesystem::path("recent_projects.txt") : (hubDataDir_ / "recent_projects.txt");
}

bool ProjectHubService::LoadRecentProjects() {
    recents_.clear();
    const std::string text = ReadWholeFile(RecentProjectsFilePath());
    if (text.empty()) return false;

    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line.front() == '#') continue;

        // Format: <epochSec>|<name>|<projectDir>|<aeroProjPath>
        std::vector<std::string> fields;
        std::size_t start = 0;
        while (start <= line.size()) {
            const std::size_t sep = line.find('|', start);
            if (sep == std::string::npos) {
                fields.push_back(line.substr(start));
                break;
            }
            fields.push_back(line.substr(start, sep - start));
            start = sep + 1u;
        }
        if (fields.size() >= 3u) {
            RecentProjectEntry entry{};
            entry.lastOpenedEpochSec = std::strtoll(fields[0].c_str(), nullptr, 10);
            entry.name = fields[1];
            entry.projectDir = U8Path(fields[2]);
            entry.aeroProjPath = fields.size() >= 4u
                ? U8Path(fields[3])
                : (entry.projectDir / U8Path(SanitizeProjectStem(entry.name) + ".aeroproj"));
            recents_.push_back(std::move(entry));
        }
    }
    std::sort(recents_.begin(), recents_.end(), [](const RecentProjectEntry& a, const RecentProjectEntry& b) {
        return a.lastOpenedEpochSec > b.lastOpenedEpochSec;
    });
    return true;
}

bool ProjectHubService::SaveRecentProjects() const {
    if (hubDataDir_.empty()) return false;
    std::ostringstream out;
    out << "# AeroStudio Recent Projects (epoch|name|projectDir|aeroProjPath)\n";
    for (const auto& entry : recents_) {
        out << entry.lastOpenedEpochSec << "|"
            << entry.name << "|"
            << ToUtf8GenericStr(entry.projectDir) << "|"
            << ToUtf8GenericStr(entry.aeroProjPath) << "\n";
    }
    return WriteWholeFile(RecentProjectsFilePath(), out.str());
}

void ProjectHubService::RecordRecentProject(
    std::string name,
    const std::filesystem::path& projectDir,
    const std::filesystem::path& aeroProjPath) {
    std::error_code ec;
    const auto canonDir = std::filesystem::weakly_canonical(projectDir, ec);
    const std::filesystem::path normDir = ec ? projectDir : canonDir;
    const std::filesystem::path resolvedProj = aeroProjPath.empty()
        ? (normDir / (SanitizeProjectStem(name) + ".aeroproj"))
        : aeroProjPath;

    recents_.erase(
        std::remove_if(recents_.begin(), recents_.end(), [&](const RecentProjectEntry& e) {
            std::error_code ec2;
            const auto c = std::filesystem::weakly_canonical(e.projectDir, ec2);
            return (ec2 ? e.projectDir : c) == normDir;
        }),
        recents_.end());

    const auto nowSec = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    recents_.insert(recents_.begin(), RecentProjectEntry{std::move(name), normDir, resolvedProj, nowSec});
    if (recents_.size() > 20u) {
        recents_.resize(20u);
    }
    if (!hubDataDir_.empty()) {
        (void)SaveRecentProjects();
    }
}

bool ProjectHubService::RemoveRecentProject(const std::filesystem::path& projectDir) {
    std::error_code ec;
    const auto canonDir = std::filesystem::weakly_canonical(projectDir, ec);
    const std::filesystem::path normDir = ec ? projectDir : canonDir;
    const std::size_t before = recents_.size();
    recents_.erase(
        std::remove_if(recents_.begin(), recents_.end(), [&](const RecentProjectEntry& e) {
            std::error_code ec2;
            const auto c = std::filesystem::weakly_canonical(e.projectDir, ec2);
            return (ec2 ? e.projectDir : c) == normDir;
        }),
        recents_.end());
    if (recents_.size() != before) {
        if (!hubDataDir_.empty()) (void)SaveRecentProjects();
        return true;
    }
    return false;
}

bool ProjectHubService::CreateProjectFromTemplate(
    const std::filesystem::path& destDir,
    std::string_view name,
    TemplateKind kind,
    std::filesystem::path* outAeroProjPath,
    std::string* outError) {
    if (destDir.empty() || name.empty()) {
        if (outError) *outError = "Destination directory and project name are required";
        return false;
    }

    if (std::any_of(name.begin(), name.end(), [](char ch) {
        return static_cast<unsigned char>(ch) < 32u || std::string_view{"<>\\\"|&"}.find(ch) != std::string_view::npos;
    })) {
        if (outError) *outError = "Project name contains unsupported characters";
        return false;
    }
    std::error_code ec;
    const bool exists = std::filesystem::exists(destDir, ec);
    if (ec || (exists && (!std::filesystem::is_directory(destDir, ec) ||
        !std::filesystem::is_empty(destDir, ec))) || ec) {
        if (outError) *outError = "Choose an empty or new project folder";
        return false;
    }
    for (const auto* folder : {"scenes", "scripts", "ui", "graphs"}) {
        std::filesystem::create_directories(destDir / folder, ec);
        if (ec) {
            if (outError) *outError = "Failed to create project directory tree: " + ec.message();
            return false;
        }
    }
    const bool blank = kind == TemplateKind::Blank || kind == TemplateKind::Blank3D;

    const std::string projName(name);
    const std::string projStem = SanitizeProjectStem(name);

    ProjectSettings settings{};
    settings.projectName = projName;
    settings.startupXamlPath = "ui/MainHud.xaml";
    settings.startupScenePath = "scenes/Main.ascene";
    settings.targetWidth = 1280u;
    settings.targetHeight = 720u;

    const auto sceneGuid = realscript::text::AssetGuid::fromAssetPath("scenes/Main.ascene");
    std::string sceneText =
        "@aero-scene guid=" + sceneGuid.toString() + " name=\"" + projName + "_Main\" version=1\n"
        "[entity id=1 parent=0 name=\"UiAppRoot\" active=true locked=false]\n"
        "transform.pos=0.0000,0.0000,0.0000\n"
        "transform.rot=0.0000,0.0000,0.0000\n"
        "transform.scale=1.0000,1.0000,1.0000\n";

    std::string scriptRelPath = "scripts/UiAppController.rs";
    const auto scriptGuid = realscript::text::AssetGuid::fromAssetPath(scriptRelPath);
    std::string scriptCode =
        "// @aero-asset guid=" + scriptGuid.toString() + "\n"
        "module App;\n\n"
        "public class UiAppController {\n"
        "    public int ClickCount = 0;\n\n"
        "    public void OnAction() {\n"
        "        this.ClickCount = this.ClickCount + 1;\n"
        "    }\n"
        "}\n";

    switch (kind) {
    case TemplateKind::Blank:
    case TemplateKind::Blank3D:
        settings.defaultRenderMode = kind == TemplateKind::Blank ? "2D" : "3D";
        settings.capabilities = {kind == TemplateKind::Blank ? "scene2d" : "scene3d", "ui", "motion", "script"};
        settings.startupXamlPath.clear();
        sceneText.resize(sceneText.find('\n') + 1u); // Retain the scene header, not the UI app demo entity.
        break;
    case TemplateKind::Platformer2D: {
        settings.defaultRenderMode = "2D";
        settings.capabilities = {"scene2d", "ui", "motion", "script"};
        settings.inputActions.push_back({"MoveLeft", {"A", "Left"}, {}, "MoveX", -1.0f});
        settings.inputActions.push_back({"MoveRight", {"D", "Right"}, {}, "MoveX", 1.0f});
        settings.inputActions.push_back({"Jump", {"Space", "W", "Up"}, {}, "", 1.0f});

        scriptRelPath = "scripts/PlayerController2D.rs";
        const auto platScriptGuid = realscript::text::AssetGuid::fromAssetPath(scriptRelPath);
        scriptCode =
            "// @aero-asset guid=" + platScriptGuid.toString() + "\n"
            "module App;\n"
            "import Aero.Engine;\n"
            "import Aero.Behavior;\n\n"
            "public class PlayerController2D : Behavior {\n"
            "    public double MoveSpeed = 6.0;\n"
            "    public double JumpSpeed = 9.5;\n"
            "    public double Gravity = -22.0;\n"
            "    private double _vy = 0.0;\n\n"
            "    public void OnUpdate(double dt) {\n"
            "        double vx = GetAxis2DX(\"MoveX\") * this.MoveSpeed;\n"
            "        if (this.IsOnFloor2D()) {\n"
            "            if (this._vy < 0.0) { this._vy = 0.0; }\n"
            "            if (IsActionJustPressed(\"Jump\")) {\n"
            "                this._vy = this.JumpSpeed;\n"
            "            }\n"
            "        } else {\n"
            "            this._vy = this._vy + this.Gravity * dt;\n"
            "        }\n"
            "        if (vx < -0.05) { this.SetFlip2D(true, false); }\n"
            "        else if (vx > 0.05) { this.SetFlip2D(false, false); }\n"
            "        this.MoveAndSlide2D(vx, this._vy, dt);\n"
            "    }\n"
            "}\n";

        sceneText =
            "@aero-scene guid=" + sceneGuid.toString() + " version=2 name=\"" + projName + "_Main\"\n\n"
            "[entity id=1]\n"
            "name=\"Camera2D\"\n"
            "parent=0\n"
            "active=true\n"
            "locked=false\n"
            "card.add=\"Transform\"\n"
            "prop.Transform.Position=\"0,2,10\"\n"
            "prop.Transform.Rotation=\"0,0,0\"\n"
            "prop.Transform.Scale=\"1,1,1\"\n"
            "card.add=\"CameraComponent\"\n"
            "prop.CameraComponent.Projection=\"Orthographic2D\"\n"
            "prop.CameraComponent.OrthoHalfHeight=\"5.5\"\n"
            "prop.CameraComponent.PositionSmoothing=\"8.0\"\n"
            "prop.CameraComponent.IsPrimary=\"true\"\n\n"
            "[entity id=2]\n"
            "name=\"LevelTilemapGrid\"\n"
            "parent=0\n"
            "active=true\n"
            "locked=false\n"
            "card.add=\"Transform\"\n"
            "prop.Transform.Position=\"-8,-2,0\"\n"
            "prop.Transform.Rotation=\"0,0,0\"\n"
            "prop.Transform.Scale=\"1,1,1\"\n"
            "card.add=\"TilemapGrid\"\n"
            "prop.TilemapGrid.Width=\"16\"\n"
            "prop.TilemapGrid.Height=\"2\"\n"
            "prop.TilemapGrid.TileSize=\"1.0\"\n"
            "prop.TilemapGrid.TilesetCols=\"4\"\n"
            "prop.TilemapGrid.TilesetRows=\"4\"\n\n"
            "[entity id=3]\n"
            "name=\"GroundTerrain\"\n"
            "parent=2\n"
            "active=true\n"
            "locked=false\n"
            "card.add=\"Transform\"\n"
            "prop.Transform.Position=\"0,0,0\"\n"
            "prop.Transform.Rotation=\"0,0,0\"\n"
            "prop.Transform.Scale=\"1,1,1\"\n"
            "card.add=\"TilemapLayer\"\n"
            "prop.TilemapLayer.LayerKind=\"Collision\"\n"
            "prop.TilemapLayer.SortingOrder=\"0\"\n"
            "prop.TilemapLayer.CollisionEnabled=\"true\"\n"
            "prop.TilemapLayer.Color=\"#FF38A673\"\n"
            "prop.TilemapLayer.Cells=\"1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1\"\n\n"
            "[entity id=4]\n"
            "name=\"PlayerHero\"\n"
            "unique_name=\"Player\"\n"
            "parent=0\n"
            "active=true\n"
            "locked=false\n"
            "card.add=\"Transform\"\n"
            "prop.Transform.Position=\"0,1,0\"\n"
            "prop.Transform.Rotation=\"0,0,0\"\n"
            "prop.Transform.Scale=\"1,1,1\"\n"
            "card.add=\"Sprite2D\"\n"
            "prop.Sprite2D.Color=\"#FF38BDF8\"\n"
            "prop.Sprite2D.Size=\"0.9,1.4\"\n"
            "card.add=\"CharacterBody2D\"\n"
            "prop.CharacterBody2D.CoyoteTime=\"0.12\"\n"
            "prop.CharacterBody2D.OneWayCollision=\"true\"\n"
            "card.add=\"Collision2D\"\n"
            "prop.Collision2D.HalfExtents=\"0.4,0.7\"\n"
            "script.begin=\"App::PlayerController2D\",true\n"
            "script.prop.MoveSpeed=6.0\n"
            "script.prop.JumpSpeed=9.5\n";
        break;
    }
    case TemplateKind::Action3D: {
        settings.defaultRenderMode = "3D";
        settings.physicsBackend3D = "Deterministic";
        settings.capabilities = {"scene3d", "scene2d", "ui", "motion", "script"};
        settings.inputActions.push_back({"MoveLeft", {"A", "Left"}, {}, "MoveX", -1.0f});
        settings.inputActions.push_back({"MoveRight", {"D", "Right"}, {}, "MoveX", 1.0f});
        settings.inputActions.push_back({"MoveForward", {"W", "Up"}, {}, "MoveZ", -1.0f});
        settings.inputActions.push_back({"MoveBack", {"S", "Down"}, {}, "MoveZ", 1.0f});
        settings.inputActions.push_back({"Jump", {"Space"}, {}, "", 1.0f});
        settings.inputActions.push_back({"Sprint", {"Shift"}, {}, "", 1.0f});
        settings.inputActions.push_back({"Shoot", {"J", "F"}, {"Left"}, "", 1.0f});

        scriptRelPath = "scripts/PlayerController3D.rs";
        const auto act3dScriptGuid = realscript::text::AssetGuid::fromAssetPath(scriptRelPath);
        scriptCode =
            "// @aero-asset guid=" + act3dScriptGuid.toString() + "\n"
            "module App;\n"
            "import Aero.Engine;\n"
            "import Aero.Behavior;\n\n"
            "public class PlayerController3D : Behavior {\n"
            "    public double MoveSpeed = 6.5;\n"
            "    public double SprintMultiplier = 1.45;\n"
            "    public double JumpSpeed = 8.5;\n"
            "    public double Gravity = -20.0;\n"
            "    private double _vy = 0.0;\n"
            "    private double _yawDeg = 0.0;\n"
            "    private double _pitchDeg = -18.0;\n"
            "    private long _camId = 0;\n\n"
            "    private double WrapRad(double a) {\n"
            "        while (a > 3.14159265) { a = a - 6.28318530; }\n"
            "        while (a < -3.14159265) { a = a + 6.28318530; }\n"
            "        return a;\n"
            "    }\n\n"
            "    private double SinRad(double a) {\n"
            "        double x = this.WrapRad(a);\n"
            "        double x2 = x * x;\n"
            "        return x * (1.0 - x2 / 6.0 + (x2 * x2) / 120.0 - (x2 * x2 * x2) / 5040.0);\n"
            "    }\n\n"
            "    private double CosRad(double a) {\n"
            "        return this.SinRad(a + 1.57079632);\n"
            "    }\n\n"
            "    public void OnStart() {\n"
            "        AddToGroup(this.GetEntityId(), \"Player\");\n"
            "        this._camId = FindEntityByUniqueName(\"MainCamera3D\");\n"
            "    }\n\n"
            "    public void OnUpdate(double dt) {\n"
            "        if (dt <= 0.0 || dt > 0.25) { dt = 1.0 / 60.0; }\n"
            "        this._yawDeg = this._yawDeg - GetMouseDeltaX() * 0.18;\n"
            "        this._pitchDeg = this._pitchDeg - GetMouseDeltaY() * 0.12;\n"
            "        if (this._pitchDeg < -55.0) { this._pitchDeg = -55.0; }\n"
            "        if (this._pitchDeg > 15.0) { this._pitchDeg = 15.0; }\n"
            "        if (this._camId > 0) {\n"
            "            SetEntityRotation(this._camId, this._pitchDeg, this._yawDeg, 0.0);\n"
            "        }\n\n"
            "        double moveX = GetAxis2DX(\"MoveX\");\n"
            "        if (moveX > -0.01 && moveX < 0.01) {\n"
            "            if (IsActionPressed(\"MoveRight\")) { moveX = moveX + 1.0; }\n"
            "            if (IsActionPressed(\"MoveLeft\")) { moveX = moveX - 1.0; }\n"
            "        }\n"
            "        double moveZ = GetAxis2DX(\"MoveZ\");\n"
            "        if (moveZ > -0.01 && moveZ < 0.01) {\n"
            "            double axisZY = GetAxis2DY(\"MoveZ\");\n"
            "            if (axisZY < -0.01 || axisZY > 0.01) { moveZ = axisZY; }\n"
            "            else {\n"
            "                if (IsActionPressed(\"MoveBack\")) { moveZ = moveZ + 1.0; }\n"
            "                if (IsActionPressed(\"MoveForward\")) { moveZ = moveZ - 1.0; }\n"
            "            }\n"
            "        }\n\n"
            "        double yawRad = this._yawDeg * 0.01745329;\n"
            "        double cosY = this.CosRad(yawRad);\n"
            "        double sinY = this.SinRad(yawRad);\n"
            "        double dirX = moveX * cosY + moveZ * sinY;\n"
            "        double dirZ = -moveX * sinY + moveZ * cosY;\n"
            "        double spd = IsActionPressed(\"Sprint\") ? (this.MoveSpeed * this.SprintMultiplier) : this.MoveSpeed;\n\n"
            "        if (this.IsOnFloor3D()) {\n"
            "            if (this._vy < 0.0) { this._vy = -0.5; }\n"
            "            if (IsActionJustPressed(\"Jump\")) {\n"
            "                this._vy = this.JumpSpeed;\n"
            "            }\n"
            "        } else {\n"
            "            this._vy = this._vy + this.Gravity * dt;\n"
            "        }\n\n"
            "        this.MoveAndSlide3D(dirX * spd, this._vy, dirZ * spd, dt);\n"
            "        if (dirX * dirX + dirZ * dirZ > 0.01) {\n"
            "            this.LookAt3D(this.PosX() + dirX * 4.0, this.PosY(), this.PosZ() + dirZ * 4.0);\n"
            "        }\n"
            "        if (IsActionJustPressed(\"Shoot\")) {\n"
            "            AddCameraTrauma(0.12);\n"
            "        }\n"
            "        if (this.PosY() < -10.0) {\n"
            "            this.SetPosition(0.0, 1.0, 0.0);\n"
            "            this._vy = 0.0;\n"
            "        }\n"
            "    }\n"
            "}\n";

        sceneText =
            "@aero-scene guid=" + sceneGuid.toString() + " version=2 name=\"" + projName + "_Main\"\n\n"
            "[entity id=1]\n"
            "name=\"WorldEnvironment\"\n"
            "parent=0\n"
            "active=true\n"
            "locked=false\n"
            "card.add=\"Transform\"\n"
            "prop.Transform.Position=\"0,0,0\"\n"
            "prop.Transform.Rotation=\"0,0,0\"\n"
            "prop.Transform.Scale=\"1,1,1\"\n"
            "card.add=\"WorldEnvironment\"\n"
            "prop.WorldEnvironment.SkyTop=\"0.05,0.09,0.20,1.0\"\n"
            "prop.WorldEnvironment.SkyHorizon=\"0.14,0.32,0.52,1.0\"\n"
            "prop.WorldEnvironment.GroundColor=\"0.06,0.08,0.12,1.0\"\n"
            "prop.WorldEnvironment.FogDensity=\"0.008\"\n"
            "prop.WorldEnvironment.FogColor=\"0.10,0.20,0.34,1.0\"\n"
            "prop.WorldEnvironment.Exposure=\"1.10\"\n"
            "prop.WorldEnvironment.IblIntensity=\"1.05\"\n"
            "prop.WorldEnvironment.EnableBloom=\"true\"\n"
            "prop.WorldEnvironment.EnableSsao=\"true\"\n"
            "prop.WorldEnvironment.EnableFxaa=\"true\"\n\n"
            "[entity id=2]\n"
            "name=\"SunLight\"\n"
            "parent=0\n"
            "active=true\n"
            "locked=false\n"
            "card.add=\"Transform\"\n"
            "prop.Transform.Position=\"6,14,8\"\n"
            "prop.Transform.Rotation=\"-45,30,0\"\n"
            "prop.Transform.Scale=\"1,1,1\"\n"
            "card.add=\"DirectionalLight3D\"\n"
            "prop.DirectionalLight3D.Color=\"#FFFFF7EB\"\n"
            "prop.DirectionalLight3D.Intensity=\"1.35\"\n"
            "prop.DirectionalLight3D.CastShadows=\"true\"\n\n"
            "[entity id=3]\n"
            "name=\"ArenaFloor\"\n"
            "parent=0\n"
            "active=true\n"
            "locked=false\n"
            "card.add=\"Transform\"\n"
            "prop.Transform.Position=\"0,-0.25,0\"\n"
            "prop.Transform.Rotation=\"0,0,0\"\n"
            "prop.Transform.Scale=\"24,0.5,24\"\n"
            "card.add=\"MeshRenderer3D\"\n"
            "prop.MeshRenderer3D.Primitive=\"Cube\"\n"
            "prop.MeshRenderer3D.Albedo=\"#FF2B3548\"\n"
            "prop.MeshRenderer3D.Roughness=\"0.80\"\n"
            "card.add=\"Collider3D\"\n"
            "prop.Collider3D.Shape=\"Box\"\n"
            "prop.Collider3D.HalfExtents=\"12,0.25,12\"\n\n"
            "[entity id=4]\n"
            "name=\"PlayerHero3D\"\n"
            "unique_name=\"Player\"\n"
            "parent=0\n"
            "active=true\n"
            "locked=false\n"
            "card.add=\"Transform\"\n"
            "prop.Transform.Position=\"0,1.0,0\"\n"
            "prop.Transform.Rotation=\"0,0,0\"\n"
            "prop.Transform.Scale=\"1,1,1\"\n"
            "card.add=\"MeshRenderer3D\"\n"
            "prop.MeshRenderer3D.Primitive=\"Cube\"\n"
            "prop.MeshRenderer3D.Albedo=\"#FF38BDF8\"\n"
            "prop.MeshRenderer3D.Metallic=\"0.35\"\n"
            "prop.MeshRenderer3D.Roughness=\"0.35\"\n"
            "card.add=\"CharacterBody3D\"\n"
            "prop.CharacterBody3D.Radius=\"0.4\"\n"
            "prop.CharacterBody3D.Height=\"1.8\"\n"
            "prop.CharacterBody3D.MaxSlopeAngle=\"45.0\"\n"
            "prop.CharacterBody3D.StepHeight=\"0.35\"\n"
            "prop.CharacterBody3D.FloorSnapLength=\"0.20\"\n"
            "prop.CharacterBody3D.CoyoteTime=\"0.12\"\n"
            "card.add=\"Collider3D\"\n"
            "prop.Collider3D.Shape=\"Capsule\"\n"
            "prop.Collider3D.HalfExtents=\"0.4,0.9,0.4\"\n"
            "script.begin=\"App::PlayerController3D\",true\n"
            "script.prop.MoveSpeed=float(6.5)\n"
            "script.prop.JumpSpeed=float(8.5)\n\n"
            "[entity id=5]\n"
            "name=\"MainCamera3D\"\n"
            "unique_name=\"MainCamera3D\"\n"
            "parent=0\n"
            "active=true\n"
            "locked=false\n"
            "card.add=\"Transform\"\n"
            "prop.Transform.Position=\"0,3.2,5.5\"\n"
            "prop.Transform.Rotation=\"-18,0,0\"\n"
            "prop.Transform.Scale=\"1,1,1\"\n"
            "card.add=\"CameraComponent\"\n"
            "prop.CameraComponent.Projection=\"Perspective3D\"\n"
            "prop.CameraComponent.FovDegrees=\"60\"\n"
            "prop.CameraComponent.IsPrimary=\"true\"\n"
            "prop.CameraComponent.FollowTargetId=\"4\"\n"
            "prop.CameraComponent.ArmLength=\"5.5\"\n"
            "prop.CameraComponent.SocketOffset=\"0,1.6,0\"\n"
            "prop.CameraComponent.SpringCollision=\"true\"\n"
            "prop.CameraComponent.PositionSmoothing=\"10.0\"\n"
            "card.add=\"AudioListener\"\n"
            "prop.AudioListener.Enabled=\"true\"\n";
        break;
    }
    case TemplateKind::UiApp:
        settings.defaultRenderMode = "UI";
        settings.capabilities = {"ui", "motion", "script"};
        settings.inputActions.push_back({"Submit", {"Enter"}, {"Left"}, "", 1.0f});
        break;
    }

    const auto graphGuid = realscript::text::AssetGuid::fromAssetPath("graphs/MainState.agraph");
    const std::string graphText =
        "@aero-graph guid=" + graphGuid.toString() + " version=1 module=\"App.State\" class=\"MainStateMachine\"\n\n"
        "state id=\"Boot\" title=\"Boot\" pos=40.0,40.0 initial=true on_enter=\"OnEnterBoot\"\n"
        "state id=\"Active\" title=\"Active\" pos=240.0,40.0 initial=false on_enter=\"OnEnterActive\" on_tick=\"OnTickActive\"\n\n"
        "transition from=\"Boot\" to=\"Active\" trigger=\"Start\"\n";

    const auto xamlGuid = realscript::text::AssetGuid::fromAssetPath("ui/MainHud.xaml");
    const std::string xamlCode =
        "<!-- @aero-asset guid=" + xamlGuid.toString() + " -->\n"
        "<Border xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
        "        xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
        "        x:Name=\"HudRoot\" Background=\"#FF111827\" Padding=\"16\" CornerRadius=\"8\">\n"
        "    <StackPanel Spacing=\"8\">\n"
        "        <TextBlock x:Name=\"TitleText\" Text=\"" + projName + "\" FontSize=\"18\" Foreground=\"#FFF8FAFC\" />\n"
        "        <Button x:Name=\"PrimaryActionBtn\" Content=\"Launch Action\" Width=\"160\" Height=\"32\" />\n"
        "    </StackPanel>\n"
        "</Border>\n";

    const std::filesystem::path aeroProjPath = destDir / (projStem + ".aeroproj");
    if (!settings.SaveToFile(aeroProjPath, outError)) return false;
    if (!WriteWholeFile(destDir / "scenes" / "Main.ascene", sceneText)) {
        if (outError) *outError = "Failed to write starter scene";
        return false;
    }
    if (!blank && !WriteWholeFile(destDir / U8Path(scriptRelPath), scriptCode)) {
        if (outError) *outError = "Failed to write starter script";
        return false;
    }
    if (!blank && !WriteWholeFile(destDir / "ui" / "MainHud.xaml", xamlCode)) {
        if (outError) *outError = "Failed to write starter XAML";
        return false;
    }
    if (!blank && !WriteWholeFile(destDir / "graphs" / "MainState.agraph", graphText)) {
        if (outError) *outError = "Failed to write starter state graph";
        return false;
    }

    RecordRecentProject(projName, destDir, aeroProjPath);
    if (outAeroProjPath) *outAeroProjPath = aeroProjPath;
    return true;
}

// ============================================================================
// GitStatusScanner
// ============================================================================
VcsFileStatus GitStatusReport::StatusFor(std::string_view relativePath) const {
    const std::string norm = NormalizeRel(relativePath);
    const auto it = statusByRelativePath.find(norm);
    return it != statusByRelativePath.end() ? it->second : VcsFileStatus::Clean;
}

std::map<std::string, VcsFileStatus> GitStatusScanner::ParsePorcelainOutput(
    std::string_view porcelainOutput,
    std::string_view relativePrefix) {
    std::map<std::string, VcsFileStatus> result;
    std::string normPrefix = NormalizeRel(relativePrefix);
    if (!normPrefix.empty() && normPrefix.back() != '/') {
        normPrefix.push_back('/');
    }

    std::size_t pos = 0;
    while (pos < porcelainOutput.size()) {
        const std::size_t nl = porcelainOutput.find('\n', pos);
        std::string_view line = (nl == std::string_view::npos)
            ? porcelainOutput.substr(pos)
            : porcelainOutput.substr(pos, nl - pos);
        pos = (nl == std::string_view::npos) ? porcelainOutput.size() : (nl + 1u);

        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (line.size() < 4u) continue;

        const char x = line[0];
        const char y = line[1];
        std::string_view rawPath = line.substr(3u);

        // Handle rename syntax: "old/path -> new/path"
        const std::size_t arrow = rawPath.find(" -> ");
        if (arrow != std::string_view::npos) {
            rawPath = rawPath.substr(arrow + 4u);
        }
        // Strip surrounding quotes if Git quoted paths with spaces
        if (rawPath.size() >= 2u && rawPath.front() == '"' && rawPath.back() == '"') {
            rawPath = rawPath.substr(1u, rawPath.size() - 2u);
        }

        std::string normPath = NormalizeRel(rawPath);
        if (!normPrefix.empty()) {
            if (normPath.rfind(normPrefix, 0) != 0) continue;
            normPath = normPath.substr(normPrefix.size());
        }
        if (normPath.empty()) continue;

        VcsFileStatus st = VcsFileStatus::Clean;
        const bool isConflict =
            (x == 'U' || y == 'U') ||
            (x == 'A' && y == 'A') ||
            (x == 'D' && y == 'D');
        if (isConflict) {
            st = VcsFileStatus::Conflict;
        } else if (x == '?' && y == '?') {
            st = VcsFileStatus::Untracked;
        } else if (x == 'A' || y == 'A') {
            st = VcsFileStatus::Added;
        } else if (x == 'M' || y == 'M' || x == 'R' || y == 'R' || x == 'D' || y == 'D' || x == 'C' || x == 'T' || y == 'T') {
            st = VcsFileStatus::Modified;
        }

        if (st != VcsFileStatus::Clean) {
            result[normPath] = st;
        }
    }
    return result;
}

std::unordered_map<std::string, std::int64_t> GitStatusScanner::CaptureFilesystemTimestamps(
    const std::filesystem::path& projectRoot) {
    std::unordered_map<std::string, std::int64_t> out;
    std::error_code ec;
    if (!std::filesystem::is_directory(projectRoot, ec)) return out;

    for (std::filesystem::recursive_directory_iterator it(projectRoot, ec), end; it != end; it.increment(ec)) {
        if (ec) break;
        const auto& entry = *it;
        if (entry.is_directory(ec)) {
            const std::string name = ToUtf8GenericStr(entry.path().filename());
            if (name == ".git" || name == ".aerocache" || name == "build") {
                it.disable_recursion_pending();
            }
            continue;
        }
        if (!entry.is_regular_file(ec)) continue;
        const auto rel = std::filesystem::relative(entry.path(), projectRoot, ec);
        if (ec) continue;
        out[NormalizeRel(ToUtf8GenericStr(rel))] = entry.last_write_time(ec).time_since_epoch().count();
    }
    return out;
}

GitStatusReport GitStatusScanner::ScanDirectory(
    const std::filesystem::path& projectRoot,
    const std::unordered_map<std::string, std::int64_t>* baselineTimestamps) const {
    GitStatusReport report{};
    std::error_code ec;
    if (!std::filesystem::is_directory(projectRoot, ec)) {
        report.error = "Project root is not a valid directory";
        return report;
    }

    if (const auto gitRoot = FindGitRepoRoot(projectRoot)) {
        std::string porcelain;
        std::string gitErr;
        if (RunGitStatusPorcelain(*gitRoot, porcelain, gitErr)) {
            report.isGitRepo = true;
            const auto canonProj = std::filesystem::weakly_canonical(projectRoot, ec);
            const auto relSub = std::filesystem::relative(ec ? projectRoot : canonProj, *gitRoot, ec);
            std::string subPrefix = (ec || relSub == ".") ? std::string{} : ToUtf8GenericStr(relSub);
            report.statusByRelativePath = ParsePorcelainOutput(porcelain, subPrefix);
            return report;
        }
        report.error = gitErr;
    }

    // Pure-filesystem timestamp fallback when not inside a Git repository
    report.isGitRepo = false;
    const auto current = CaptureFilesystemTimestamps(projectRoot);
    if (baselineTimestamps != nullptr) {
        for (const auto& [relPath, ticks] : current) {
            const auto baseIt = baselineTimestamps->find(relPath);
            if (baseIt == baselineTimestamps->end()) {
                report.statusByRelativePath[relPath] = VcsFileStatus::Untracked;
            } else if (baseIt->second != ticks) {
                report.statusByRelativePath[relPath] = VcsFileStatus::Modified;
            }
        }
    }
    return report;
}

std::future<GitStatusReport> GitStatusScanner::ScanDirectoryAsync(
    const std::filesystem::path& projectRoot,
    std::unordered_map<std::string, std::int64_t> baselineTimestamps) const {
    return std::async(std::launch::async, [this, projectRoot, baseline = std::move(baselineTimestamps)]() {
        const auto* basePtr = baseline.empty() ? nullptr : &baseline;
        return ScanDirectory(projectRoot, basePtr);
    });
}

} // namespace aero_studio
