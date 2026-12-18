#include "aero/motion/MotionVisualExtension.hpp"
#include "aero_studio/assets/AssetDatabase.hpp"
#include "aero_studio/bindings/StudioWorkbenchSession.hpp"
#include "aero_studio/bridge/IRuntimeSessionBridge.hpp"
#include "aero_studio/debug/ScriptDebuggerSession.hpp"
#include "aero_studio/lang/EngineScriptSdkManifest.hpp"
#include "aero_studio/lang/LanguageWorkbenchBridge.hpp"
#include "aero_studio/project/ProjectManager.hpp"
#include "aero_studio/publish/ProjectAotPackager.hpp"
#include "realscript/game/GameScriptCompiler.h"
#include "realscript/tooling/LspServer.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#include "StartupLauncherWin32.hpp"
#include <fcntl.h>
#include <io.h>
#include <thread>
#endif

namespace {

[[nodiscard]] bool WriteRgbaToBmpFile(
    const std::filesystem::path& outPath,
    std::uint32_t width,
    std::uint32_t height,
    const std::vector<std::uint8_t>& rgba) {
    if (width == 0u || height == 0u || width > 32768u || height > 32768u) {
        return false;
    }
    const std::uint64_t rowBytes64 = static_cast<std::uint64_t>(width) * 4u;
    const std::uint64_t imgBytes64 = rowBytes64 * static_cast<std::uint64_t>(height);
    const std::uint64_t fileSize64 = 54u + imgBytes64;
    if (fileSize64 > 0xFFFFFFFFu || rgba.size() < static_cast<std::size_t>(imgBytes64)) {
        return false;
    }
    std::error_code ec;
    if (outPath.has_parent_path()) {
        std::filesystem::create_directories(outPath.parent_path(), ec);
    }
    std::ofstream ofs(outPath, std::ios::binary);
    if (!ofs.is_open()) return false;

    const std::uint32_t rowBytes = static_cast<std::uint32_t>(rowBytes64);
    const std::uint32_t imgBytes = static_cast<std::uint32_t>(imgBytes64);
    const std::uint32_t fileSize = static_cast<std::uint32_t>(fileSize64);
    std::uint8_t hdr[54] = {};
    hdr[0] = 'B'; hdr[1] = 'M';
    std::memcpy(&hdr[2], &fileSize, 4);
    const std::uint32_t dataOff = 54u;
    std::memcpy(&hdr[10], &dataOff, 4);
    const std::uint32_t infoSize = 40u;
    std::memcpy(&hdr[14], &infoSize, 4);
    const std::int32_t wSigned = static_cast<std::int32_t>(width);
    const std::int32_t hTopDown = -static_cast<std::int32_t>(height);
    std::memcpy(&hdr[18], &wSigned, 4);
    std::memcpy(&hdr[22], &hTopDown, 4);
    const std::uint16_t planes = 1u;
    const std::uint16_t bpp = 32u;
    std::memcpy(&hdr[26], &planes, 2);
    std::memcpy(&hdr[28], &bpp, 2);
    std::memcpy(&hdr[34], &imgBytes, 4);
    ofs.write(reinterpret_cast<const char*>(hdr), 54);

    std::vector<std::uint8_t> bgraRow(rowBytes);
    for (std::uint32_t y = 0u; y < height; ++y) {
        const std::uint8_t* src = rgba.data() + static_cast<std::size_t>(y) * rowBytes;
        for (std::uint32_t x = 0u; x < width; ++x) {
            bgraRow[x * 4u + 0u] = src[x * 4u + 2u];
            bgraRow[x * 4u + 1u] = src[x * 4u + 1u];
            bgraRow[x * 4u + 2u] = src[x * 4u + 0u];
            bgraRow[x * 4u + 3u] = 255u;
        }
        ofs.write(reinterpret_cast<const char*>(bgraRow.data()), rowBytes);
    }
    return ofs.good();
}

[[nodiscard]] std::string ToLowerAscii(std::string_view sv) {
    std::string out(sv);
    for (char& ch : out) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return out;
}

[[nodiscard]] std::string ReadFileUtf8(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in.is_open()) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void RegisterAmbientToolingStubs(realscript::game::GameApi& api) {
    aero_studio::RegisterEngineScriptSdkStubs(api);
}

[[nodiscard]] const char* PresetLabel(aero_studio::AotExportPreset preset) noexcept {
    switch (preset) {
    case aero_studio::AotExportPreset::Debug: return "debug";
    case aero_studio::AotExportPreset::Profile: return "profile";
    case aero_studio::AotExportPreset::ReleaseAot: return "release";
    }
    return "release";
}

[[nodiscard]] bool ParsePresetArg(std::string_view arg, aero_studio::AotExportPreset& outPreset) noexcept {
    const std::string low = ToLowerAscii(arg);
    if (low == "debug") {
        outPreset = aero_studio::AotExportPreset::Debug;
        return true;
    }
    if (low == "profile") {
        outPreset = aero_studio::AotExportPreset::Profile;
        return true;
    }
    if (low == "release" || low == "releaseaot" || low == "release_aot") {
        outPreset = aero_studio::AotExportPreset::ReleaseAot;
        return true;
    }
    return false;
}

[[nodiscard]] std::optional<aero_studio::ProjectSettings> TryLoadProjectSettings(
    const std::filesystem::path& projectDir,
    std::string* outError = nullptr) {
    std::error_code ec;
    std::filesystem::path manifestPath;
    const auto canonicalProj = projectDir / "project.aeroproj";
    if (std::filesystem::is_regular_file(canonicalProj, ec)) {
        manifestPath = canonicalProj;
    } else if (std::filesystem::is_directory(projectDir, ec)) {
        for (const auto& entry : std::filesystem::directory_iterator(projectDir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            if (ToLowerAscii(entry.path().extension().string()) == ".aeroproj") {
                manifestPath = entry.path();
                break;
            }
        }
    }
    if (manifestPath.empty()) {
        return std::nullopt;
    }
    aero_studio::ProjectSettings s{};
    if (!s.LoadFromFile(manifestPath, outError)) {
        return std::nullopt;
    }
    return s;
}

[[nodiscard]] realscript::text::AssetGuid ResolveEntryAssetGuid(
    const aero_studio::AssetDatabase& db,
    const std::optional<aero_studio::ProjectSettings>& settings) {
    if (settings && !settings->startupScenePath.empty()) {
        const auto* rec = db.FindByRelativePath(settings->startupScenePath);
        return rec && rec->kind == aero_studio::AssetKind::Scene ? rec->guid : realscript::text::AssetGuid{};
    }
    if (settings && !settings->startupXamlPath.empty()) {
        const auto* rec = db.FindByRelativePath(settings->startupXamlPath);
        return rec && rec->kind == aero_studio::AssetKind::Xaml ? rec->guid : realscript::text::AssetGuid{};
    }
    const auto scenes = db.AssetsOfKind(aero_studio::AssetKind::Scene);
    for (const auto& s : scenes) {
        if (s.relativePath.find("prefab") == std::string::npos) {
            return s.guid;
        }
    }
    if (!scenes.empty()) {
        return scenes.front().guid;
    }
    const auto xamls = db.AssetsOfKind(aero_studio::AssetKind::Xaml);
    if (!xamls.empty()) {
        return xamls.front().guid;
    }
    return {};
}

[[nodiscard]] std::string InferEntryModuleFromScripts(const std::vector<realscript::compiler::SourceFile>& scripts) {
    for (const auto& s : scripts) {
        std::istringstream in(s.content);
        std::string line;
        while (std::getline(in, line)) {
            const std::size_t pos = line.find("module ");
            if (pos == std::string::npos) continue;
            std::size_t start = pos + 7u;
            while (start < line.size() && std::isspace(static_cast<unsigned char>(line[start]))) ++start;
            const std::size_t semi = line.find(';', start);
            if (semi != std::string::npos && semi > start) {
                std::string mod = line.substr(start, semi - start);
                while (!mod.empty() && std::isspace(static_cast<unsigned char>(mod.back()))) mod.pop_back();
                if (!mod.empty()) return mod;
            }
        }
    }
    return "Mod.Main";
}

[[nodiscard]] int RunLspStdioMode(const std::filesystem::path& projectDir) {
#ifdef _WIN32
    (void)_setmode(_fileno(stdin), _O_BINARY);
    (void)_setmode(_fileno(stdout), _O_BINARY);
#endif
    realscript::game::GameApi stubApi;
    RegisterAmbientToolingStubs(stubApi);

    realscript::tooling::LspServer lsp;
    realscript::compiler::CompilationOptions opts{};
    opts.allowDefaultBuiltinPacks = true;
    lsp.service().setCompilationOptions(opts);
    lsp.service().setAmbientSources(aero_studio::BuildEngineAmbientStubSources(stubApi));

    std::error_code ec;
    if (!projectDir.empty() && std::filesystem::is_directory(projectDir, ec)) {
        aero_studio::AssetDatabase db;
        if (db.OpenProjectRoot(projectDir, nullptr)) {
            for (const auto& g : db.AssetsOfKind(aero_studio::AssetKind::StateGraph)) {
                const std::string txt = ReadFileUtf8(g.absolutePath);
                if (txt.find("domain=\"shader\"") != std::string::npos) {
                    continue;
                }
                const std::string docPath = g.absolutePath.generic_string() + ".g.rscript";
                if (txt.find("domain=\"bt\"") != std::string::npos) {
                    aero_studio::BehaviorTreeDocument bt;
                    if (bt.ParseFromText(txt, nullptr)) {
                        lsp.service().open(docPath, bt.EmitRealScriptCode(), 1);
                    }
                } else {
                    aero_studio::StateGraphDocument sg;
                    if (sg.ParseFromText(txt, nullptr)) {
                        lsp.service().open(docPath, sg.EmitRealScriptCode(), 1);
                    }
                }
            }
            for (const auto& rs : db.AssetsOfKind(aero_studio::AssetKind::RealScript)) {
                std::string p = rs.absolutePath.generic_string();
                if (p.size() >= 3u && p.compare(p.size() - 3u, 3u, ".rs") == 0) {
                    p = p.substr(0, p.size() - 3u) + ".rscript";
                }
                lsp.service().open(p, ReadFileUtf8(rs.absolutePath), 1);
            }
        }
    }
    return lsp.run(std::cin, std::cout);
}

[[nodiscard]] int RunExportCli(
    const std::filesystem::path& projectDir,
    const std::filesystem::path& outDir,
    aero_studio::AotExportPreset preset,
    const std::string& explicitProgramName,
    bool prebuilt, const std::string& bc1) {
    const char* command = prebuilt ? "--export-player" : "--export-aot";
    aero_studio::AssetDatabase db;
    std::string err;
    if (!db.OpenProjectRoot(projectDir, &err)) {
        std::fprintf(stderr, "[AeroStudio] %s failed to open project '%s': %s\n", command,
            projectDir.string().c_str(), err.c_str());
        return 1;
    }

    std::string manifestErr;
    const auto settings = TryLoadProjectSettings(projectDir, &manifestErr);
    if (!manifestErr.empty()) {
        std::fprintf(stderr, "[AeroStudio] %s failed to read project manifest in '%s': %s\n", command,
            projectDir.string().c_str(), manifestErr.c_str());
        return 1;
    }
    const auto entryGuid = ResolveEntryAssetGuid(db, settings);
    if (!entryGuid.valid()) {
        if (settings && !settings->startupScenePath.empty()) {
            std::fprintf(stderr, "[AeroStudio] %s configured startupScenePath '%s' is missing or not a Scene in '%s'\n", command,
                settings->startupScenePath.c_str(), projectDir.string().c_str());
        } else if (settings && !settings->startupXamlPath.empty()) {
            std::fprintf(stderr, "[AeroStudio] %s configured startupXamlPath '%s' is missing or not a Xaml in '%s'\n", command,
                settings->startupXamlPath.c_str(), projectDir.string().c_str());
        } else {
            std::fprintf(stderr, "[AeroStudio] %s found no entry .xaml or .ascene in '%s'\n", command,
                projectDir.string().c_str());
        }
        return 1;
    }

    std::string programName = explicitProgramName;
    if (programName.empty() && settings && !settings->projectName.empty()) {
        programName = settings->projectName;
    }
    if (programName.empty()) {
        programName = projectDir.filename().string();
    }
    if (programName.empty()) {
        programName = "AeroShippableApp";
    }

    aero_studio::ProjectAotPackager packager(db);
    if (!bc1.empty()) std::printf("[AeroStudio] D3D11 BC1 requested: %s\n", bc1.c_str());
    if (prebuilt) {
        aero_studio::PrebuiltPlayerExportOptions options{};
        options.executableName = explicitProgramName.empty() ? "AeroGame" : explicitProgramName;
        if (options.executableName.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") !=
            std::string::npos) {
            std::fprintf(stderr, "[AeroStudio] Player --program-name must be a file stem (letters, digits, _ or -)\n");
            return 2;
        }
        options.d3d11Bc1Terrain = bc1;
        const auto player = packager.ExportPrebuiltPlayerBundle(entryGuid, outDir, options);
        if (!player.succeeded) {
            std::fprintf(stderr, "[AeroStudio] --export-player FAILED:\n");
            for (const auto& d : player.diagnostics) std::fprintf(stderr, "  %s\n", d.c_str());
            return 1;
        }
        std::printf("[AeroStudio] Export Player OK (reachable=%zu, pak_entries=%zu, smoke=passed, out=%s)\n",
            player.reachableAssetCount, player.pakEntryCount, player.executablePath.generic_string().c_str());
        return 0;
    }
    const auto report = packager.CookAndExportNativeAot(entryGuid, outDir, programName, preset, bc1);
    if (!report.succeeded) {
        std::fprintf(stderr, "[AeroStudio] --export-aot FAILED (preset=%s):\n", PresetLabel(preset));
        for (const auto& d : report.diagnostics) {
            std::fprintf(stderr, "  %s\n", d.c_str());
        }
        return 1;
    }

    std::printf(
        "[AeroStudio] Export AOT OK (program=%s, preset=%s, reachable=%zu, pruned_assets=%zu, pruned_mir=%zu, pak_entries=%zu, shaders=%zu, hash=0x%016llx, out=%s)\n",
        programName.c_str(),
        PresetLabel(preset),
        report.reachableAssetCount,
        report.prunedDeadAssetCount,
        report.prunedMirFunctions,
        report.pakEntryCount,
        report.cookedShadersCount,
        static_cast<unsigned long long>(report.aotContentHash),
        outDir.generic_string().c_str());
    return 0;
}

[[nodiscard]] int RunExportModCli(
    const std::filesystem::path& projectDir,
    const std::filesystem::path& outDir,
    const std::string& modId,
    const std::string& explicitEntryModule) {
    aero_studio::AssetDatabase db;
    std::string err;
    if (!db.OpenProjectRoot(projectDir, &err)) {
        std::fprintf(stderr, "[AeroStudio] --export-mod failed to open project '%s': %s\n",
            projectDir.string().c_str(), err.c_str());
        return 1;
    }

    auto isEditorPluginScript = [](std::string rel, const std::string& src) -> bool {
        for (char& ch : rel) {
            if (ch == '\\') ch = '/';
        }
        return rel.rfind("plugins/", 0) == 0 ||
               rel.find("/plugins/") != std::string::npos ||
               src.find("Aero.Editor") != std::string::npos;
    };

    std::vector<realscript::compiler::SourceFile> modScripts;
    for (const auto& g : db.AssetsOfKind(aero_studio::AssetKind::StateGraph)) {
        const std::string txt = ReadFileUtf8(g.absolutePath);
        if (isEditorPluginScript(g.relativePath, txt) || txt.find("domain=\"shader\"") != std::string::npos) {
            continue;
        }
        if (txt.find("domain=\"bt\"") != std::string::npos) {
            aero_studio::BehaviorTreeDocument bt;
            if (bt.ParseFromText(txt, nullptr)) {
                modScripts.push_back({g.relativePath + ".g.rs", bt.EmitRealScriptCode()});
            }
        } else {
            aero_studio::StateGraphDocument sg;
            if (sg.ParseFromText(txt, nullptr)) {
                modScripts.push_back({g.relativePath + ".g.rs", sg.EmitRealScriptCode()});
            }
        }
    }
    for (const auto& rs : db.AssetsOfKind(aero_studio::AssetKind::RealScript)) {
        std::string code = ReadFileUtf8(rs.absolutePath);
        if (isEditorPluginScript(rs.relativePath, code)) {
            continue;
        }
        modScripts.push_back({rs.relativePath, std::move(code)});
    }

    aero_studio::WorkshopModExportSpec spec{};
    spec.modId = modId.empty() ? "community.sample_mod" : modId;
    spec.entryModule = explicitEntryModule.empty() ? InferEntryModuleFromScripts(modScripts) : explicitEntryModule;

    aero_studio::ProjectAotPackager packager(db);
    const auto report = packager.ExportWorkshopModBundle(spec, modScripts, outDir);
    if (!report.succeeded) {
        std::fprintf(stderr, "[AeroStudio] --export-mod FAILED: %s\n", report.error.c_str());
        return 1;
    }

    std::printf(
        "[AeroStudio] Export Mod OK (mod_id=%s, version=%s, entry=%s, scripts=%zu, manifest=%s)\n",
        report.validatedManifest.id.c_str(),
        report.validatedManifest.version.toString().c_str(),
        report.validatedManifest.entryModule.c_str(),
        report.exportedScriptCount,
        report.manifestJsonPath.generic_string().c_str());
    return 0;
}

bool BindProjectProgramForDap(
    const std::filesystem::path& projectDir,
    aero_studio::ScriptDebuggerSession& dapSession,
    std::unique_ptr<realscript::game::GameApi>& outDapApi,
    std::string* outError) {
    aero_studio::AssetDatabase db;
    if (!db.OpenProjectRoot(projectDir, outError)) {
        return false;
    }

    std::vector<realscript::compiler::SourceFile> sources;
    for (const auto& g : db.AssetsOfKind(aero_studio::AssetKind::StateGraph)) {
        const std::string txt = ReadFileUtf8(g.absolutePath);
        if (txt.find("domain=\"shader\"") != std::string::npos) {
            continue;
        }
        if (txt.find("domain=\"bt\"") != std::string::npos) {
            aero_studio::BehaviorTreeDocument bt;
            if (bt.ParseFromText(txt, nullptr)) {
                sources.push_back({g.relativePath + ".g.rs", bt.EmitRealScriptCode()});
            }
        } else {
            aero_studio::StateGraphDocument sg;
            if (sg.ParseFromText(txt, nullptr)) {
                sources.push_back({g.relativePath + ".g.rs", sg.EmitRealScriptCode()});
            }
        }
    }
    for (const auto& rs : db.AssetsOfKind(aero_studio::AssetKind::RealScript)) {
        std::string rel = rs.relativePath;
        for (char& ch : rel) {
            if (ch == '\\') ch = '/';
        }
        if (rel.rfind("plugins/", 0) == 0 || rel.find("/plugins/") != std::string::npos) {
            continue;
        }
        std::string code = ReadFileUtf8(rs.absolutePath);
        if (code.find("Aero.Editor") != std::string::npos) {
            continue;
        }
        sources.push_back({rs.absolutePath.generic_string(), std::move(code)});
    }
    if (sources.empty()) {
        sources.push_back({"__dap_bootstrap.rs", "module Aero.DapBootstrap;\npublic class DapBootstrap {}\n"});
    }
    aero_studio::PrependBehaviorSdkIfMissing(sources);

    outDapApi = std::make_unique<realscript::game::GameApi>(realscript::game::createIsolatedGameApi());
    RegisterAmbientToolingStubs(*outDapApi);
    realscript::game::GameScriptCompiler compiler(*outDapApi);
    const auto compiled = compiler.compile(sources);
    if (!compiled.succeeded()) {
        if (outError) {
            *outError = "Failed to compile project scripts for DAP session";
        }
        return false;
    }

    dapSession.BindProgram(compiled.program.program(), compiled.program.heap());
    return true;
}

#ifdef _WIN32
int RunStartupWorkbench(
    const aero_studio::WorkbenchConfig& config,
    const std::filesystem::path& hubPath,
    std::string_view language,
    std::chrono::steady_clock::time_point processStart) {
    using namespace aero_studio::startup;
    using Clock = std::chrono::steady_clock;
    auto ms = [](Clock::time_point from) {
        return static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - from).count());
    };
    // For reproducible startup measurements without logging users' path or project names.
    const bool trace = GetEnvironmentVariableW(L"AERO_STUDIO_TRACE_STARTUP", nullptr, 0) != 0;
    auto mark = [&](const char* stage, long long elapsed) {
        if (trace) {
            std::printf("[AeroStudio] startup stage=%s elapsed_ms=%lld\n", stage, elapsed);
            std::fflush(stdout);
        }
    };

    Handoff handoff;
    if (!handoff.IsValid()) return 1;
    std::thread chooser([&] {
        try {
            Launcher launcher(hubPath, language, false);
            handoff.Close(!launcher.Run(handoff));
        } catch (const std::exception& e) {
            std::fprintf(stderr, "[AeroStudio] Launcher failed: %s\n", e.what());
            handoff.Close(true);
        }
    });
    struct JoinChooser {
        Handoff& handoff;
        std::thread& thread;
        ~JoinChooser() {
            if (thread.joinable()) {
                handoff.RequestClose();
                thread.join();
            }
        }
    } join{handoff, chooser};
    if (!handoff.WaitForFirstPaint()) return handoff.Failed() ? 1 : 0;
    mark("launcher_painted", ms(processStart));

    WindowHold hold;
    std::unique_ptr<aero_studio::StudioWorkbenchSession> editor;
    std::string error;
    bool waitForProject = false;
    auto initialize = [&](bool selected) {
        const auto start = Clock::now();
        mark("workbench_warm_start", ms(processStart));
        waitForProject = false;
        hold.Forget();
        error.clear();
        editor = std::make_unique<aero_studio::StudioWorkbenchSession>(config);
        auto& host = editor->AppHost();
        if (!host.InitializeRuntime()) {
            error = "AeroAppHost runtime init failed: " + host.LastError();
            editor.reset();
            return;
        }
        auto* surface = host.WindowHost().DisplaySurface();
        const auto window = surface ? surface->NativeHandle().windowHandle : nullptr;
        if (window && !hold.Install(static_cast<HWND>(window)) && !selected) {
            // If DWM is unavailable, don't run a single editor frame before a choice.
            waitForProject = true;
            editor.reset();
            mark("workbench_waits_for_selection", ms(start));
            return;
        }
        if (!editor->InitializeUI(&error)) {
            editor.reset();
        } else {
            mark("workbench_warm_ready", ms(start));
        }
    };
    if (!handoff.IsClosed()) initialize(false);
    for (;;) {
        auto request = handoff.WaitForRequest();
        if (!request) return handoff.Failed() ? 1 : 0;
        const auto projectStart = request->submittedAt;
        mark("project_selected", static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
            projectStart - processStart).count()));
        error.clear();
        auto fail = [&](std::string why) {
            std::fprintf(stderr, "[AeroStudio] Startup load failed: %s\n", why.c_str());
            (void)handoff.Publish(LoadStage::Failed, std::move(why));
        };
        if (request->kind) {
            if (!handoff.Publish(LoadStage::Creating)) return 0;
            // Project opening owns MRU updates; preparing the template does not.
            aero_studio::ProjectHubService templates;
            if (!templates.CreateProjectFromTemplate(request->directory, request->name, *request->kind, nullptr, &error)) {
                fail(error);
                continue;
            }
        } else {
            if (!handoff.Publish(LoadStage::Opening)) return 0;
            const auto manifest = aero_studio::ProjectHubService::FindProjectManifest(request->directory);
            if (manifest.empty()) {
                fail("Choose a folder containing an .aeroproj file.");
                continue;
            }
            aero_studio::ProjectSettings settings;
            if (!settings.LoadFromFile(manifest, &error)) {
                fail(error.empty() ? "The project settings could not be read." : error);
                continue;
            }
        }
        if (!editor) {
            if (!handoff.Publish(LoadStage::Preparing)) return 0;
            initialize(waitForProject);
            if (!editor) {
                fail(error.empty() ? "Could not initialize the editor." : error);
                continue;
            }
        }
        if (!handoff.Publish(LoadStage::Opening)) return 0;
        if (!editor->OpenProject(request->directory, &error)) {
            // Keep the loaded workbench; OpenProject initializes fresh state on the next attempt.
            fail(error.empty() ? "Could not open the project." : error);
            continue;
        }
        mark("project_loaded", ms(projectStart));
        if (!handoff.Publish(LoadStage::FirstFrame)) return 0;
        editor->StepFrame(0.0f);
        editor->AppHost().StepFrame(0.0f, true);

        const bool bringForward = handoff.IsForeground();
        const HWND window = hold.Window();
        if (handoff.IsClosed()) return 0;
        if (!hold.Reveal()) {
            editor.reset();
            fail("Could not display the editor window.");
            continue;
        }
        if (window && bringForward) (void)SetForegroundWindow(window);
        // Some drivers treat a cloaked swap chain as occluded. Submit the
        // same settled frame once more before dismissing the launcher.
        editor->AppHost().StepFrame(0.0f, true);
        if (!handoff.Publish(LoadStage::Ready)) return 0;
        chooser.join();
        mark("editor_visible", ms(projectStart));
        (void)editor->RunDesktopLoop();
        return 0;
    }
}
#endif

void PrintCliUsage() {
    std::printf(
        "AeroStudio Decoupled UI & RealScript Authoring Workbench CLI\n"
        "Usage: aero_studio [options]\n"
        "  --project <dir>               Open a project directly (default: Project Hub)\n"
        "  --attach-pipe <pipeName>      Attach to external engine IPC pipe (e.g. aero_runtime_host)\n"
        "  --headless-smoke              Render the Project Hub or explicit project and exit\n"
        "  --expect-scene <relPath>      Require this initial project-relative scene in headless mode\n"
        "  --min-scene-nodes <count>     Require this many initial scene nodes (0 allows an empty scene)\n"
        "  --screenshot <path>           Render headless UI screenshot to BMP/TGA/PPM/PNG\n"
        "  --open-asset <relPath>        Open specific asset tab on launch (with --headless-smoke)\n"
        "  --select-entity <idOrName>    Select scene entity before screenshot\n"
        "  --select-xaml <xName>         Select XAML element before screenshot\n"
        "  --drill-down <relPath>        Drill down into child asset before screenshot\n"
        "  --live-backdrop               Enable Live Backdrop before screenshot\n"
        "  --width <px>                  Override initial window width\n"
        "  --height <px>                 Override initial window height\n"
        "  --theme <name>                Initial theme (DarkSlate|Midnight|Light|HighContrast)\n"
        "  --dpi-scale <float>           Override UI DPI scale\n"
        "  --no-high-dpi                 Disable High-DPI scaling\n"
        "  --stencil-jit                 Enable AeroGUI2 tiered StencilJIT execution\n"
        "  --lang <en|zh|jp|ar>          Initial UI language\n"
        "  --ui-backend <auto|d3d11|d3d12|vk|mtl|gl|webgl2|wgpu|sw>\n"
        "                                AeroGUI2 UI render backend (alias: --backend, --rhi-backend)\n"
        "  --export-player <outDir>      Prebuilt Player + .aeropak, verify startup (default AeroGame)\n"
        "  --d3d11-bc1 <terrain.png>     Windows export: replace one TilemapGrid PNG with its matching DDS\n"
        "  --export-aot <outDir>         Headless CI native C++17 AOT cook + .aeropak packaging\n"
        "  --preset <debug|profile|release>  AOT export preset (default: release)\n"
        "  --program-name <name>         Override exported executable/program stem\n"
        "  --export-mod <outDir>         Headless Workshop Mod bundle export\n"
        "  --compile-svg <in.svg> <out.amob>  Compile SVG (with rig groups & blend modes) to .amob\n"
        "  --compile-riv <in.riv> <out.amob>  Compile Rive v7 .riv binary to .amob\n"
        "  --mod-id <id>                 Workshop Mod identifier for --export-mod\n"
        "  --mod-entry <module>          Workshop Mod entry module for --export-mod\n"
        "  --dap-port <port>             Start embedded TCP DAP server on launch (0 = ephemeral)\n"
        "  --lsp-stdio                   Run RealScript LSP server over stdin/stdout\n");
}

} // namespace

int main(int argc, char** argv) {
    aero::motion::RegisterMotionExtension();
    aero_studio::WorkbenchConfig cfg{};
    std::filesystem::path projectDir;
    bool explicitProjectArg = false;
    bool headlessSmoke = false;
#ifdef _WIN32
    bool launcherLanguageExplicit = false;
    const auto processStart = std::chrono::steady_clock::now();
#endif
    std::filesystem::path expectedSmokeScene;
    std::optional<std::size_t> minSmokeSceneNodes;
    std::filesystem::path screenshotPath;
    std::string openAssetTarget;
    std::string selectEntityTarget;
    std::string selectXamlTarget;
    std::string drillDownTarget;
    bool enableLiveBackdrop = false;
    std::string attachPipeArg;

    bool runLspStdio = false;
    bool runExport = false;
    bool exportPlayer = false;
    std::string bc1Terrain;
    std::filesystem::path exportDir;
    aero_studio::AotExportPreset exportPreset = aero_studio::AotExportPreset::ReleaseAot;
    std::string exportProgramName;

    bool runExportMod = false;
    std::filesystem::path exportModDir;
    std::string exportModId;
    std::string exportModEntry;

    bool runCompileSvg = false;
    bool runCompileRiv = false;
    std::filesystem::path compileMotionIn;
    std::filesystem::path compileMotionOut;

    bool startDapServer = false;
    std::uint16_t dapPort = 0u;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            PrintCliUsage();
            return 0;
        } else if (std::strcmp(argv[i], "--headless-smoke") == 0) {
            headlessSmoke = true;
            cfg.headless = true;
            cfg.preferSoftwareRasterizer = true;
        } else if (std::strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) {
            screenshotPath = argv[++i];
            headlessSmoke = true;
            cfg.headless = true;
            cfg.preferSoftwareRasterizer = true;
        } else if (std::strcmp(argv[i], "--expect-scene") == 0) {
            if (i + 1 >= argc || std::string_view(argv[i + 1]).rfind("--", 0u) == 0u) {
                std::fprintf(stderr, "[AeroStudio] --expect-scene requires a project-relative scene path\n");
                return 2;
            }
            expectedSmokeScene = std::filesystem::u8path(argv[++i]).lexically_normal();
            if (expectedSmokeScene.empty() || expectedSmokeScene.has_root_path() ||
                expectedSmokeScene == "." || *expectedSmokeScene.begin() == "..") {
                std::fprintf(stderr, "[AeroStudio] --expect-scene must stay inside the project directory\n");
                return 2;
            }
        } else if (std::strcmp(argv[i], "--min-scene-nodes") == 0) {
            if (i + 1 >= argc) {
                std::fprintf(stderr, "[AeroStudio] --min-scene-nodes requires a non-negative integer\n");
                return 2;
            }
            const std::string_view value(argv[++i]);
            std::size_t count = 0u;
            const auto parsed = std::from_chars(value.data(), value.data() + value.size(), count);
            if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) {
                std::fprintf(stderr, "[AeroStudio] --min-scene-nodes requires a non-negative integer\n");
                return 2;
            }
            minSmokeSceneNodes = count;
        } else if (std::strcmp(argv[i], "--open-asset") == 0 && i + 1 < argc) {
            openAssetTarget = argv[++i];
        } else if (std::strcmp(argv[i], "--select-entity") == 0 && i + 1 < argc) {
            selectEntityTarget = argv[++i];
        } else if (std::strcmp(argv[i], "--drill-down") == 0 && i + 1 < argc) {
            drillDownTarget = argv[++i];
        } else if (std::strcmp(argv[i], "--live-backdrop") == 0) {
            enableLiveBackdrop = true;
        } else if (std::strcmp(argv[i], "--width") == 0 && i + 1 < argc) {
            const unsigned long w = std::strtoul(argv[++i], nullptr, 10);
            if (w >= 640ul && w <= 3840ul) cfg.windowWidth = static_cast<std::uint32_t>(w);
        } else if (std::strcmp(argv[i], "--height") == 0 && i + 1 < argc) {
            const unsigned long h = std::strtoul(argv[++i], nullptr, 10);
            if (h >= 360ul && h <= 2160ul) cfg.windowHeight = static_cast<std::uint32_t>(h);
        } else if (std::strcmp(argv[i], "--theme") == 0 && i + 1 < argc) {
            cfg.initialTheme = argv[++i];
            cfg.themeExplicitlySet = true;
        } else if (std::strcmp(argv[i], "--select-xaml") == 0 && i + 1 < argc) {
            selectXamlTarget = argv[++i];
        } else if (std::strcmp(argv[i], "--project") == 0) {
            if (i + 1 >= argc || !argv[i + 1][0] || std::string_view(argv[i + 1]).rfind("--", 0u) == 0u) {
                std::fprintf(stderr, "[AeroStudio] --project requires a directory\n");
                return 2;
            }
            projectDir = std::filesystem::u8path(argv[++i]);
            explicitProjectArg = true;
        } else if (std::strcmp(argv[i], "--attach-pipe") == 0 && i + 1 < argc) {
            attachPipeArg = argv[++i];
        } else if (std::strcmp(argv[i], "--dpi-scale") == 0 && i + 1 < argc) {
            char* endPtr = nullptr;
            const float parsed = std::strtof(argv[++i], &endPtr);
            if (endPtr != nullptr && *endPtr == '\0' && parsed > 0.0f) {
                cfg.enableHighDpi = true;
                cfg.dpiScale = parsed;
            }
        } else if (std::strcmp(argv[i], "--no-high-dpi") == 0) {
            cfg.enableHighDpi = false;
            cfg.dpiScale = 1.0f;
        } else if (std::strcmp(argv[i], "--stencil-jit") == 0) {
            cfg.enableStencilJit = true;
        } else if (std::strcmp(argv[i], "--lang") == 0 && i + 1 < argc) {
            cfg.initialLanguage = argv[++i];
#ifdef _WIN32
            launcherLanguageExplicit = true;
#endif
        } else if (std::strcmp(argv[i], "--rhi-backend") == 0 && i + 1 < argc) {
            const char* mode = argv[++i];
            if (std::strcmp(mode, "d3d11") == 0 || std::strcmp(mode, "dx11") == 0) {
                cfg.rhiBackend = aero_studio::RhiBackendPreference::D3D11;
                cfg.preferSoftwareRasterizer = false;
            } else if (std::strcmp(mode, "gl") == 0 || std::strcmp(mode, "opengl") == 0 || std::strcmp(mode, "opengl33") == 0) {
                cfg.rhiBackend = aero_studio::RhiBackendPreference::OpenGL33;
                cfg.preferSoftwareRasterizer = false;
            } else if (std::strcmp(mode, "software") == 0 || std::strcmp(mode, "sw") == 0) {
                cfg.rhiBackend = aero_studio::RhiBackendPreference::Software;
                cfg.preferSoftwareRasterizer = true;
            } else {
                cfg.rhiBackend = aero_studio::RhiBackendPreference::Auto;
            }
        } else if ((std::strcmp(argv[i], "--ui-backend") == 0 || std::strcmp(argv[i], "--backend") == 0) && i + 1 < argc) {
            const char* backendArg = argv[++i];
            aero::RequestedBackend parsedBackend = aero::RequestedBackend::Auto;
            if (!aero::ParseBackendName(backendArg, parsedBackend)) {
                std::fprintf(stderr, "[AeroStudio] Invalid --ui-backend value '%s' (expected auto|d3d11|d3d12|vk|mtl|gl|webgl2|wgpu|sw)\n", backendArg);
                return 2;
            }
            cfg.uiBackend = parsedBackend;
            if (parsedBackend == aero::RequestedBackend::Software) {
                cfg.preferSoftwareRasterizer = true;
            } else if (parsedBackend != aero::RequestedBackend::Auto) {
                cfg.preferSoftwareRasterizer = false;
            }
        } else if (std::strcmp(argv[i], "--lsp-stdio") == 0) {
            runLspStdio = true;
        } else if (std::strcmp(argv[i], "--export-aot") == 0 || std::strcmp(argv[i], "--export-player") == 0) {
            if (runExport || i + 1 >= argc || !argv[i + 1][0] || argv[i + 1][0] == '-') {
                std::fprintf(stderr, "[AeroStudio] Select one export mode and specify its output directory\n");
                return 2;
            }
            runExport = true;
            exportPlayer = std::strcmp(argv[i], "--export-player") == 0;
            exportDir = argv[++i];
        } else if (std::strcmp(argv[i], "--d3d11-bc1") == 0) {
            if (!bc1Terrain.empty() || i + 1 >= argc || !argv[i + 1][0] || argv[i + 1][0] == '-') {
                std::fprintf(stderr, "[AeroStudio] --d3d11-bc1 requires one project-relative terrain PNG path\n");
                return 2;
            }
            bc1Terrain = argv[++i];
        } else if (std::strcmp(argv[i], "--preset") == 0 && i + 1 < argc) {
            const char* presetArg = argv[++i];
            if (!ParsePresetArg(presetArg, exportPreset)) {
                std::fprintf(stderr, "[AeroStudio] Invalid --preset value '%s' (expected debug|profile|release)\n", presetArg);
                return 2;
            }
        } else if (std::strcmp(argv[i], "--program-name") == 0 && i + 1 < argc) {
            exportProgramName = argv[++i];
        } else if (std::strcmp(argv[i], "--export-mod") == 0 && i + 1 < argc) {
            runExportMod = true;
            exportModDir = argv[++i];
        } else if (std::strcmp(argv[i], "--compile-svg") == 0 && i + 2 < argc) {
            runCompileSvg = true;
            compileMotionIn = std::filesystem::u8path(argv[++i]);
            compileMotionOut = std::filesystem::u8path(argv[++i]);
        } else if (std::strcmp(argv[i], "--compile-riv") == 0 && i + 2 < argc) {
            runCompileRiv = true;
            compileMotionIn = std::filesystem::u8path(argv[++i]);
            compileMotionOut = std::filesystem::u8path(argv[++i]);
        } else if (std::strcmp(argv[i], "--mod-id") == 0 && i + 1 < argc) {
            exportModId = argv[++i];
        } else if (std::strcmp(argv[i], "--mod-entry") == 0 && i + 1 < argc) {
            exportModEntry = argv[++i];
        } else if (std::strcmp(argv[i], "--dap-port") == 0 && i + 1 < argc) {
            char* endPtr = nullptr;
            const unsigned long parsed = std::strtoul(argv[++i], &endPtr, 10);
            if (endPtr == nullptr || *endPtr != '\0' || parsed > 65535ul) {
                std::fprintf(stderr, "[AeroStudio] Invalid --dap-port value (expected 0..65535)\n");
                return 2;
            }
            startDapServer = true;
            dapPort = static_cast<std::uint16_t>(parsed);
        }
    }

    if ((!bc1Terrain.empty() && !runExport) || (runExport && (runLspStdio || runExportMod || headlessSmoke))) {
        std::fprintf(stderr, "[AeroStudio] Use --d3d11-bc1 with --export-player or --export-aot only; do not mix commands\n");
        return 2;
    }
    if ((!expectedSmokeScene.empty() || minSmokeSceneNodes.has_value()) &&
        (!headlessSmoke || runLspStdio || runExport || runExportMod)) {
        std::fprintf(stderr, "[AeroStudio] Scene expectations require a headless smoke or screenshot run\n");
        return 2;
    }

    if (runLspStdio) {
        return RunLspStdioMode(explicitProjectArg ? projectDir : std::filesystem::path{});
    }
    if (runCompileSvg || runCompileRiv) {
        std::string compileErr;
        std::vector<std::string> diags;
        const bool ok = runCompileSvg
            ? aero_studio::CompileSvgFileToAmob(compileMotionIn, compileMotionOut, &compileErr, &diags)
            : aero_studio::CompileRivFileToAmob(compileMotionIn, compileMotionOut, &compileErr, &diags);
        for (const auto& d : diags) {
            std::fprintf(stderr, "[AeroStudio] %s\n", d.c_str());
        }
        if (!ok) {
            std::fprintf(stderr, "[AeroStudio] Motion compile FAILED: %s\n", compileErr.c_str());
            return 1;
        }
        std::printf("[AeroStudio] Compiled %s -> %s\n", compileMotionIn.string().c_str(), compileMotionOut.string().c_str());
        return 0;
    }
    if (projectDir.empty() && (runExport || runExportMod || !attachPipeArg.empty() || startDapServer ||
        !expectedSmokeScene.empty() || minSmokeSceneNodes.has_value() || !openAssetTarget.empty() ||
        !selectEntityTarget.empty() || !selectXamlTarget.empty() || !drillDownTarget.empty() || enableLiveBackdrop)) {
        std::fprintf(stderr, "[AeroStudio] Provide --project <directory> for this operation.\n");
        return 1;
    }
    if (runExport) {
        return RunExportCli(projectDir, exportDir, exportPreset, exportProgramName, exportPlayer, bc1Terrain);
    }
    if (runExportMod) {
        return RunExportModCli(projectDir, exportModDir, exportModId, exportModEntry);
    }

#ifdef _WIN32
    if (projectDir.empty()) {
        const std::string_view launcherLanguage = launcherLanguageExplicit ? std::string_view(cfg.initialLanguage) : std::string_view{};
        if (headlessSmoke) {
            std::vector<std::uint8_t> rgba;
            if (!aero_studio::startup::Launcher::Capture(launcherLanguage, cfg.windowWidth, cfg.windowHeight, rgba) ||
                (!screenshotPath.empty() && !WriteRgbaToBmpFile(screenshotPath, cfg.windowWidth, cfg.windowHeight, rgba))) {
                std::fprintf(stderr, "[AeroStudio] Native startup launcher capture failed\n");
                return 1;
            }
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - processStart).count();
            std::printf("[AeroStudio] Startup Project Hub visible; no project loaded "
                "(Win32, %ux%u, initial_scene=\"<none>\", ready_ms=%lld)\n",
                cfg.windowWidth, cfg.windowHeight, static_cast<long long>(elapsed));
            return 0;
        }
        const auto hubPath = std::filesystem::path(AEROSTUDIO_ROOT_DIR) / ".aerocache" / "hub";
        return RunStartupWorkbench(cfg, hubPath, launcherLanguage, processStart);
    }
#endif

    std::unique_ptr<realscript::game::GameApi> dapApi;
    aero_studio::StudioWorkbenchSession studio(cfg);
    std::string err;
    if (!studio.InitializeUI(&err)) {
        std::fprintf(stderr, "[AeroStudio] Failed to initialize self-hosted UI: %s\n", err.c_str());
        return 1;
    }
#ifdef _WIN32
    if (!screenshotPath.empty() && studio.AppHost().ResourceStore()) {
        auto& fonts = studio.AppHost().ResourceStore()->Fonts();
        auto tryLoad = [&](const char* path, const char* family, bool def) {
            std::error_code fec;
            if (std::filesystem::exists(path, fec)) {
                (void)fonts.LoadTrueTypeFontFromFile(path, family, def, nullptr);
            }
        };
        tryLoad("C:/Windows/Fonts/segoeui.ttf", "Segoe UI", true);
        tryLoad("C:/Windows/Fonts/segoeuib.ttf", "Segoe UI", false);
        tryLoad("C:/Windows/Fonts/seguisym.ttf", "Segoe UI Symbol", false);
        tryLoad("C:/Windows/Fonts/CascadiaCode.ttf", "Cascadia Code", false);
        tryLoad("C:/Windows/Fonts/CascadiaMono.ttf", "Cascadia Mono", false);
        tryLoad("C:/Windows/Fonts/consola.ttf", "Consolas", false);
        tryLoad("C:/Windows/Fonts/consolab.ttf", "Consolas", false);
        std::error_code monoEc;
        if (std::filesystem::exists("C:/Windows/Fonts/CascadiaMono.ttf", monoEc)) {
            tryLoad("C:/Windows/Fonts/CascadiaMono.ttf", "JetBrains Mono", false);
        } else {
            tryLoad("C:/Windows/Fonts/consola.ttf", "JetBrains Mono", false);
        }
        tryLoad("C:/Windows/Fonts/simhei.ttf", "SimHei", false);
    }
#endif
    if (projectDir.empty()) {
        if (!studio.ExecuteCommand("open_project_hub")) {
            std::fprintf(stderr, "[AeroStudio] Failed to open Project Hub.\n");
            return 1;
        }
    } else if (!studio.OpenProject(projectDir, &err)) {
        std::fprintf(stderr, "[AeroStudio] Failed to open project '%s': %s\n", projectDir.string().c_str(), err.c_str());
        return 1;
    }
    if (!attachPipeArg.empty()) {
        std::string attachErr;
        if (!studio.AttachExternalRuntimePipe(attachPipeArg, &attachErr)) {
            std::fprintf(stderr, "[AeroStudio] Warning: failed to attach external pipe '%s': %s\n",
                attachPipeArg.c_str(), attachErr.c_str());
        }
    }

    if (startDapServer) {
        std::string dapErr;
        if (!BindProjectProgramForDap(projectDir, studio.Debugger(), dapApi, &dapErr) ||
            !studio.Debugger().StartDapServer(dapPort, "127.0.0.1", &dapErr)) {
            std::fprintf(stderr, "[AeroStudio] Failed to start DAP server on port %u: %s\n",
                static_cast<unsigned>(dapPort), dapErr.c_str());
            return 1;
        }
        std::printf(
            "[AeroStudio] DAP server listening on %s:%u\n",
            studio.Debugger().DapBoundAddress().c_str(),
            static_cast<unsigned>(studio.Debugger().DapBoundPort()));
    }

    if (headlessSmoke) {
        for (int f = 0; f < 4; ++f) {
            studio.StepFrame(1.0f / 60.0f);
        }
        if (projectDir.empty()) {
            const auto root = studio.AppHost().RootScriptObject();
            aero::UnifiedValue hubVisible{};
            bool visible = false;
            const bool hubReady = root.valid() &&
                studio.AppHost().InvokeScriptMethod(root, "IsProjectHubVisible", {}, &hubVisible) &&
                hubVisible.tryGetBool(visible) && visible;
            const bool projectLoaded = !studio.ProjectSettingsFilePath().empty() || !studio.ActiveScenePath().empty();
            if (!hubReady || projectLoaded || studio.HasExternalRuntimeConnected()) {
                std::fprintf(stderr, "[AeroStudio] Startup smoke failed: hub=%d project=%d runtime=%d\n",
                    hubReady, projectLoaded, studio.HasExternalRuntimeConnected());
                return 1;
            }
            std::printf("[AeroStudio] Startup Project Hub visible; no project loaded\n");
        }
        // Validate the initial project state before optional asset navigation or prefab drill-down.
        if (expectedSmokeScene.empty() && explicitProjectArg) {
            // OpenProject may synthesize settings for a directory without a manifest.
            // Only use what was declared on disk, not a fallback scene chosen by the session.
            const auto manifestPath = studio.ProjectSettingsFilePath();
            std::error_code ec;
            const bool hasManifest = !manifestPath.empty() && std::filesystem::exists(manifestPath, ec);
            aero_studio::ProjectSettings declared;
            std::string manifestError;
            if (ec || (hasManifest && !declared.LoadFromFile(manifestPath, &manifestError))) {
                std::fprintf(stderr, "[AeroStudio] Headless smoke could not read manifest '%s': %s\n",
                    manifestPath.u8string().c_str(), ec ? ec.message().c_str() : manifestError.c_str());
                studio.Debugger().StopDapServer();
                return 1;
            }
            if (hasManifest && !declared.startupScenePath.empty()) {
                expectedSmokeScene = std::filesystem::u8path(declared.startupScenePath);
            }
        }
        const auto expectedNodeCount = minSmokeSceneNodes.value_or(expectedSmokeScene.empty() ? 0u : 1u);
        const auto actualNodeCount = studio.SchemaDoc().NodeCount();
        const auto activeScene = studio.ActiveScenePath();
        if (!expectedSmokeScene.empty()) {
            std::error_code ec;
            const auto expectedPath = (projectDir / expectedSmokeScene).lexically_normal();
            const bool sceneMatches = !activeScene.empty() && std::filesystem::equivalent(expectedPath, activeScene, ec);
            if (!sceneMatches || ec) {
                std::fprintf(stderr,
                    "[AeroStudio] Headless smoke failed: expected initial scene '%s', loaded '%s' (nodes=%zu%s%s)\n",
                    expectedPath.u8string().c_str(), activeScene.empty() ? "<none>" : activeScene.u8string().c_str(),
                    actualNodeCount, ec ? ", " : "", ec ? ec.message().c_str() : "");
                studio.Debugger().StopDapServer();
                return 1;
            }
        }
        if (actualNodeCount < expectedNodeCount) {
            std::fprintf(stderr,
                "[AeroStudio] Headless smoke failed: scene '%s' has %zu nodes; expected at least %zu\n",
                activeScene.empty() ? "<none>" : activeScene.u8string().c_str(), actualNodeCount, expectedNodeCount);
            studio.Debugger().StopDapServer();
            return 1;
        }

        if (!openAssetTarget.empty()) {
            aero_studio::EditorCommandPayload openPay{};
            openPay.assetPath = openAssetTarget;
            if (!studio.ExecuteCommand("open_asset", openPay)) {
                std::fprintf(stderr, "[AeroStudio] Failed to open asset '%s'\n", openAssetTarget.c_str());
                studio.Debugger().StopDapServer();
                return 1;
            }
            for (int f = 0; f < 4; ++f) {
                studio.StepFrame(1.0f / 60.0f);
            }
        }
        if (!selectEntityTarget.empty()) {
            std::uint64_t targetEntId = 0u;
            char* endPtr = nullptr;
            const unsigned long long parsedId = std::strtoull(selectEntityTarget.c_str(), &endPtr, 10);
            if (endPtr != selectEntityTarget.c_str() && *endPtr == '\0') {
                targetEntId = static_cast<std::uint64_t>(parsedId);
            } else {
                std::vector<aero_studio::bridge::SchemaTreeNode> nodes;
                studio.SchemaDoc().EnumerateTreeNodes(nodes);
                for (const auto& n : nodes) {
                    if (n.name == selectEntityTarget || n.uniqueName == selectEntityTarget) {
                        targetEntId = n.nodeId;
                        break;
                    }
                }
            }
            if (targetEntId != 0u) {
                aero_studio::EditorCommandPayload selEnt{};
                selEnt.entityId = targetEntId;
                (void)studio.ExecuteCommand("select_entity", selEnt);
                for (int f = 0; f < 2; ++f) {
                    studio.StepFrame(1.0f / 60.0f);
                }
            }
        }
        auto runSelectXaml = [&]() {
            if (selectXamlTarget.empty()) return;
            if (studio.ActiveEditorContextMode() != aero_studio::EditorContextMode::Xaml &&
                !studio.ActiveXamlPath().empty()) {
                std::error_code rec;
                const auto relX = std::filesystem::relative(studio.ActiveXamlPath(), projectDir, rec);
                aero_studio::EditorCommandPayload openPay{};
                openPay.assetPath = (!rec && !relX.empty()) ? relX.generic_string() : studio.ActiveXamlPath().generic_string();
                (void)studio.ExecuteCommand("open_asset", openPay);
                for (int f = 0; f < 4; ++f) {
                    studio.StepFrame(1.0f / 60.0f);
                }
            }
            const auto& dom = studio.XamlController().Dom();
            for (const auto& el : dom.Elements()) {
                const auto xn = dom.GetAttributeValue(el.id, "x:Name");
                const auto nm = dom.GetAttributeValue(el.id, "Name");
                if ((xn && *xn == selectXamlTarget) || (nm && *nm == selectXamlTarget)) {
                    aero_studio::EditorCommandPayload selPay{};
                    selPay.entityId = static_cast<std::uint64_t>(el.id);
                    selPay.SetExtraString("elementId", std::to_string(el.id));
                    (void)studio.ExecuteCommand("xaml_select_element", selPay);
                    break;
                }
            }
            for (int f = 0; f < 4; ++f) {
                studio.StepFrame(1.0f / 60.0f);
            }
        };
        auto endsWithXaml = [](const std::string& p) -> bool {
            if (p.size() < 5u) return false;
            std::string ext = p.substr(p.size() - 5u);
            for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            return ext == ".xaml";
        };
        bool ranSelectXaml = false;
        if (!selectXamlTarget.empty() &&
            (studio.ActiveEditorContextMode() == aero_studio::EditorContextMode::Xaml ||
             (!drillDownTarget.empty() && !endsWithXaml(drillDownTarget)))) {
            runSelectXaml();
            ranSelectXaml = true;
        }
        if (!drillDownTarget.empty()) {
            aero_studio::EditorCommandPayload ddPay{};
            ddPay.assetPath = drillDownTarget;
            ddPay.entityId = studio.SelectedEntityId();
            if (!studio.ExecuteCommand("drill_down", ddPay)) {
                std::fprintf(stderr, "[AeroStudio] Failed to drill down to '%s'\n", drillDownTarget.c_str());
                studio.Debugger().StopDapServer();
                return 1;
            }
            for (int f = 0; f < 4; ++f) {
                studio.StepFrame(1.0f / 60.0f);
            }
        }
        if (enableLiveBackdrop) {
            aero_studio::EditorCommandPayload lbPay{};
            lbPay.boolVal = true;
            lbPay.SetExtraBool("enabled", true);
            (void)studio.ExecuteCommand("toggle_live_backdrop", lbPay);
            for (int f = 0; f < 2; ++f) {
                studio.StepFrame(1.0f / 60.0f);
            }
        }
        if (!ranSelectXaml && !selectXamlTarget.empty()) {
            runSelectXaml();
        }
        std::vector<std::uint8_t> rgba;
        const auto expectedRgbaBytes = static_cast<std::size_t>(cfg.windowWidth) * cfg.windowHeight * 4u;
        if (expectedRgbaBytes == 0u || !studio.AppHost().RenderHeadlessRgba(cfg.windowWidth, cfg.windowHeight, rgba) ||
            rgba.size() != expectedRgbaBytes) {
            std::fprintf(stderr,
                "[AeroStudio] Headless smoke render failed: headless UI RGBA readback has %zu bytes; expected %zu\n",
                rgba.size(), expectedRgbaBytes);
            studio.Debugger().StopDapServer();
            return 1;
        }
        if (!screenshotPath.empty()) {
            if (!WriteRgbaToBmpFile(screenshotPath, cfg.windowWidth, cfg.windowHeight, rgba)) {
                std::fprintf(stderr, "[AeroStudio] Failed to write screenshot '%s'\n", screenshotPath.string().c_str());
                return 1;
            }
        }
        const char* bridgeLabel = studio.HasExternalRuntimeConnected() ? "ExternalHost" : "StandaloneUiRunner";
        std::printf(
            "[AeroStudio] Headless smoke OK (%ux%u, dpi=%.0f%%, lang=%s, ui=%.*s, runtime=%s, project=%s, nodes=%zu, initial_scene=\"%s\", initial_nodes=%zu, headless_ui_rgba_bytes=%zu)\n",
            cfg.windowWidth,
            cfg.windowHeight,
            studio.WindowDpiScale() * 100.0f,
            studio.ActiveLanguageCode().c_str(),
            static_cast<int>(studio.ActiveUiBackendName().size()),
            studio.ActiveUiBackendName().data(),
            bridgeLabel,
            projectDir.filename().string().c_str(),
            studio.SchemaDoc().NodeCount(),
            activeScene.empty() ? "<none>" : activeScene.u8string().c_str(),
            actualNodeCount,
            rgba.size());
        studio.Debugger().StopDapServer();
        return 0;
    }

    (void)studio.RunDesktopLoop();
    studio.Debugger().StopDapServer();
    return 0;
}
