#include "aero_studio/project/ProjectManager.hpp"

#include "aero_engine/world/SceneDocument.hpp"
#include "aero_studio/lang/LanguageWorkbenchBridge.hpp"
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

[[nodiscard]] std::string ReadWholeFile(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in.is_open()) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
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
    std::wstring cmd = L"git status --porcelain -uall";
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
    const std::string cmd = "git -C \"" + workingDir.string() + "\" status --porcelain -uall 2>/dev/null";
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
        {"format", "aeroproj-v1"},
        {"projectName", projectName},
        {"engineVersion", engineVersion},
        {"startupScenePath", startupScenePath},
        {"useTextOfpaShards", useTextOfpaShards},
        {"defaultRenderMode", defaultRenderMode},
        {"targetWidth", static_cast<std::int64_t>(targetWidth)},
        {"targetHeight", static_cast<std::int64_t>(targetHeight)},
        {"inputActions", Json(std::move(actionsArr))},
        {"physicsLayers", Json(std::move(physicsObj))},
    };
    return Json(std::move(root)).dump();
}

bool ProjectSettings::ParseFromJson(std::string_view jsonText, std::string* outError) {
    std::string parseErr;
    const auto parsed = realscript::tooling::Json::parse(std::string(jsonText), parseErr);
    if (!parsed.has_value() || !parsed->isObject()) {
        if (outError) *outError = "Invalid .aeroproj JSON: " + parseErr;
        return false;
    }

    const auto& obj = *parsed;
    if (const auto* v = obj.find("projectName"); v && v->isString()) projectName = v->stringValue();
    if (const auto* v = obj.find("engineVersion"); v && v->isString()) engineVersion = v->stringValue();
    if (const auto* v = obj.find("startupScenePath"); v && v->isString()) startupScenePath = v->stringValue();
    if (const auto* v = obj.find("useTextOfpaShards"); v && v->isBool()) useTextOfpaShards = v->boolValue();
    if (const auto* v = obj.find("defaultRenderMode"); v && v->isString()) defaultRenderMode = v->stringValue();
    if (const auto* v = obj.find("targetWidth"); v && v->isNumber()) {
        targetWidth = static_cast<std::uint32_t>(std::max<std::int64_t>(64, v->integerValue(1280)));
    }
    if (const auto* v = obj.find("targetHeight"); v && v->isNumber()) {
        targetHeight = static_cast<std::uint32_t>(std::max<std::int64_t>(64, v->integerValue(720)));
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
        if (outError) *outError = "Failed to save .aeroproj file: " + path.string();
        return false;
    }
    return true;
}

bool ProjectSettings::LoadFromFile(const std::filesystem::path& path, std::string* outError) {
    const std::string text = ReadWholeFile(path);
    if (text.empty()) {
        if (outError) *outError = "Failed to read .aeroproj file: " + path.string();
        return false;
    }
    return ParseFromJson(text, outError);
}

// ============================================================================
// ProjectHubService
// ============================================================================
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
            entry.projectDir = std::filesystem::path(fields[2]);
            entry.aeroProjPath = fields.size() >= 4u
                ? std::filesystem::path(fields[3])
                : (entry.projectDir / (SanitizeProjectStem(entry.name) + ".aeroproj"));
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
            << entry.projectDir.generic_string() << "|"
            << entry.aeroProjPath.generic_string() << "\n";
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

    std::error_code ec;
    std::filesystem::create_directories(destDir / "scenes", ec);
    std::filesystem::create_directories(destDir / "scripts", ec);
    std::filesystem::create_directories(destDir / "ui", ec);
    std::filesystem::create_directories(destDir / "graphs", ec);
    if (ec) {
        if (outError) *outError = "Failed to create project directory tree: " + ec.message();
        return false;
    }

    const std::string projName(name);
    const std::string projStem = SanitizeProjectStem(name);

    ProjectSettings settings{};
    settings.projectName = projName;
    settings.startupScenePath = "scenes/Main.ascene";
    settings.targetWidth = 1280u;
    settings.targetHeight = 720u;

    aero_engine::SceneDocument scene;
    scene.SetSceneName(projName + "_Main");
    scene.SetGuid(realscript::text::AssetGuid::fromAssetPath("scenes/Main.ascene"));

    std::string scriptRelPath;
    std::string scriptCode;
    std::string xamlCode;
    StateGraphDocument graph;
    graph.guid = realscript::text::AssetGuid::fromAssetPath("graphs/MainState.agraph");
    graph.moduleName = "Game.AI";
    graph.className = "MainStateMachine";
    graph.states.push_back({"Boot", "Boot", 40.0f, 40.0f, true, "", ""});
    graph.states.push_back({"Playing", "Playing", 240.0f, 40.0f, false, "", ""});
    graph.transitions.push_back({"Boot", "Playing", "StartGame"});

    switch (kind) {
    case TemplateKind::Blank: {
        settings.defaultRenderMode = "3D";
        settings.inputActions.push_back({"Confirm", {"Enter", "Space"}, {"Left"}, "", 1.0f});

        auto& cam = scene.CreateEntity("MainCamera");
        cam.localTransform.position = {0.0f, 2.0f, 6.0f};
        cam.camera.emplace();

        auto& ctrl = scene.CreateEntity("GameController");
        aero_engine::ScriptComponentData sc{};
        sc.canonicalTypeName = "Game::Bootstrap";
        ctrl.scripts.push_back(sc);

        scriptRelPath = "scripts/Bootstrap.rs";
        const auto scriptGuid = realscript::text::AssetGuid::fromAssetPath(scriptRelPath);
        scriptCode =
            "// @aero-asset guid=" + scriptGuid.toString() + "\n"
            "module Game;\n"
            "import Aero.Engine;\n\n"
            "public class Bootstrap {\n"
            "    public void OnStart() {\n"
            "        Log(\"Blank project started\");\n"
            "    }\n"
            "}\n";
        break;
    }
    case TemplateKind::Platformer2D: {
        settings.defaultRenderMode = "2D";
        settings.inputActions.push_back({"MoveLeft", {"A", "Left"}, {}, "MoveX", -1.0f});
        settings.inputActions.push_back({"MoveRight", {"D", "Right"}, {}, "MoveX", 1.0f});
        settings.inputActions.push_back({"Jump", {"Space", "W", "Up"}, {}, "", 1.0f});
        settings.physicsLayers.SetLayersCollide(1, 3, true); // Player vs World

        auto& cam = scene.CreateEntity("Camera2D");
        aero_engine::CameraComponent cc{};
        cc.projection = aero_engine::CameraProjectionKind::Orthographic2D;
        cc.orthoHalfHeight = 6.0f;
        cc.isPrimary = true;
        cam.camera = cc;

        auto& ground = scene.CreateEntity("TilemapGround");
        aero_engine::Tilemap2D tm{};
        tm.width = 12;
        tm.height = 4;
        tm.tileSize = 1.0f;
        tm.cells.assign(48u, 0);
        for (int x = 0; x < 12; ++x) tm.cells[static_cast<std::size_t>(x)] = 1;
        ground.tilemap2D = tm;

        auto& player = scene.CreateEntity("Hero2D");
        player.localTransform.position = {0.0f, 2.0f, 0.0f};
        player.sprite2D.emplace();
        player.collider2D.emplace();
        aero_engine::ScriptComponentData sc{};
        sc.canonicalTypeName = "Game::PlatformerController";
        sc.properties["MoveSpeed"] = aero_engine::ScenePropertyValue(5.5);
        player.scripts.push_back(sc);

        scriptRelPath = "scripts/PlatformerController.rs";
        const auto scriptGuid = realscript::text::AssetGuid::fromAssetPath(scriptRelPath);
        scriptCode =
            "// @aero-asset guid=" + scriptGuid.toString() + "\n"
            "module Game;\n"
            "import Aero.Engine;\n\n"
            "public class PlatformerController {\n"
            "    public double MoveSpeed = 5.5;\n\n"
            "    public void OnStart() {\n"
            "        Log(\"Platformer2D hero ready\");\n"
            "    }\n\n"
            "    public void OnUpdate(double dt) {\n"
            "        if (IsActionPressed(\"MoveRight\")) {\n"
            "            TranslateEntity(3, this.MoveSpeed * dt, 0.0, 0.0);\n"
            "        }\n"
            "        if (IsActionPressed(\"MoveLeft\")) {\n"
            "            TranslateEntity(3, -this.MoveSpeed * dt, 0.0, 0.0);\n"
            "        }\n"
            "    }\n"
            "}\n";
        break;
    }
    case TemplateKind::Action3D: {
        settings.defaultRenderMode = "3D";
        settings.inputActions.push_back({"MoveForward", {"W", "Up"}, {}, "MoveZ", -1.0f});
        settings.inputActions.push_back({"MoveBack", {"S", "Down"}, {}, "MoveZ", 1.0f});
        settings.inputActions.push_back({"Attack", {"J"}, {"Left"}, "", 1.0f});

        auto& cam = scene.CreateEntity("Camera3D");
        cam.localTransform.position = {0.0f, 4.0f, 9.0f};
        cam.camera.emplace();

        auto& sun = scene.CreateEntity("SunLight");
        sun.localTransform.rotationEulerDeg = {-45.0f, 35.0f, 0.0f};
        sun.dirLight3D.emplace();

        auto& floor = scene.CreateEntity("ArenaFloor");
        floor.localTransform.scale = {12.0f, 0.25f, 12.0f};
        aero_engine::MeshRenderer3D floorMesh{};
        floorMesh.primitive = aero_engine::MeshPrimitiveKind::Plane;
        floor.mesh3D = floorMesh;

        auto& actor = scene.CreateEntity("Hero3D");
        actor.localTransform.position = {0.0f, 1.0f, 0.0f};
        actor.mesh3D.emplace();
        actor.collider3D.emplace();
        aero_engine::ScriptComponentData sc{};
        sc.canonicalTypeName = "Game::ActionHero3D";
        sc.properties["MoveSpeed"] = aero_engine::ScenePropertyValue(6.0);
        actor.scripts.push_back(sc);

        scriptRelPath = "scripts/ActionHero3D.rs";
        const auto scriptGuid = realscript::text::AssetGuid::fromAssetPath(scriptRelPath);
        scriptCode =
            "// @aero-asset guid=" + scriptGuid.toString() + "\n"
            "module Game;\n"
            "import Aero.Engine;\n\n"
            "public class ActionHero3D {\n"
            "    public double MoveSpeed = 6.0;\n\n"
            "    public void OnStart() {\n"
            "        Log(\"Action3D arena ready\");\n"
            "    }\n\n"
            "    public void OnUpdate(double dt) {\n"
            "        if (IsActionPressed(\"MoveForward\")) {\n"
            "            TranslateEntity(4, 0.0, 0.0, -this.MoveSpeed * dt);\n"
            "        }\n"
            "    }\n"
            "}\n";
        break;
    }
    case TemplateKind::UiApp: {
        settings.defaultRenderMode = "2D";
        settings.inputActions.push_back({"Submit", {"Enter"}, {"Left"}, "", 1.0f});

        auto& cam = scene.CreateEntity("UiCamera");
        aero_engine::CameraComponent cc{};
        cc.projection = aero_engine::CameraProjectionKind::Orthographic2D;
        cam.camera = cc;

        auto& appHost = scene.CreateEntity("UiAppHost");
        aero_engine::ScriptComponentData sc{};
        sc.canonicalTypeName = "Game::UiAppController";
        appHost.scripts.push_back(sc);

        scriptRelPath = "scripts/UiAppController.rs";
        const auto scriptGuid = realscript::text::AssetGuid::fromAssetPath(scriptRelPath);
        scriptCode =
            "// @aero-asset guid=" + scriptGuid.toString() + "\n"
            "module Game;\n"
            "import Aero.Engine;\n\n"
            "public class UiAppController {\n"
            "    public int ClickCount = 0;\n\n"
            "    public void OnStart() {\n"
            "        Log(\"UiApp initialized\");\n"
            "    }\n"
            "}\n";
        break;
    }
    }

    const auto xamlGuid = realscript::text::AssetGuid::fromAssetPath("ui/MainHud.xaml");
    xamlCode =
        "<!-- @aero-asset guid=" + xamlGuid.toString() + " -->\n"
        "<Border xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\"\n"
        "        xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"\n"
        "        x:Name=\"HudRoot\" Padding=\"12\">\n"
        "    <StackPanel Spacing=\"6\">\n"
        "        <TextBlock x:Name=\"TitleText\" Text=\"" + projName + "\" />\n"
        "        <Button x:Name=\"PrimaryActionBtn\" Content=\"Start\" />\n"
        "    </StackPanel>\n"
        "</Border>\n";

    const std::filesystem::path aeroProjPath = destDir / (projStem + ".aeroproj");
    if (!settings.SaveToFile(aeroProjPath, outError)) return false;
    if (!scene.SaveToFile(destDir / "scenes" / "Main.ascene", outError)) return false;
    if (!WriteWholeFile(destDir / scriptRelPath, scriptCode)) {
        if (outError) *outError = "Failed to write starter script";
        return false;
    }
    if (!WriteWholeFile(destDir / "ui" / "MainHud.xaml", xamlCode)) {
        if (outError) *outError = "Failed to write starter XAML";
        return false;
    }
    if (!WriteWholeFile(destDir / "graphs" / "MainState.agraph", graph.SerializeToText())) {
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
            const std::string name = entry.path().filename().string();
            if (name == ".git" || name == ".aerocache" || name == "build") {
                it.disable_recursion_pending();
            }
            continue;
        }
        if (!entry.is_regular_file(ec)) continue;
        const auto rel = std::filesystem::relative(entry.path(), projectRoot, ec);
        if (ec) continue;
        out[NormalizeRel(rel.generic_string())] = entry.last_write_time(ec).time_since_epoch().count();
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
            std::string subPrefix = (ec || relSub == ".") ? std::string{} : relSub.generic_string();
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
