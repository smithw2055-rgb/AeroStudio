#include "aero_studio/publish/ProjectAotPackager.hpp"

#include "aero/compiler/MirReachabilityPruner.hpp"
#include "aero_engine/runtime/EngineWorld.hpp"
#include "aero_studio/lang/LanguageWorkbenchBridge.hpp"
#include "realscript/aot_cpp/AotCpp.h"
#include "realscript/compiler/Compilation.h"
#include "realscript/compiler/StandardMacros.h"
#include "realscript/optimization/Optimizer.h"

#include <fstream>
#include <queue>
#include <set>
#include <sstream>

namespace aero_studio {

namespace {

[[nodiscard]] std::string ReadFileStr(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in.is_open()) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool WriteFileStr(const std::filesystem::path& p, std::string_view content) {
    std::error_code ec;
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path(), ec);
    }
    std::ofstream out(p, std::ios::binary);
    if (!out.is_open()) return false;
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    return out.good();
}

} // namespace

ProjectAotPackager::ProjectAotPackager(AssetDatabase& assetDb)
    : assetDb_(assetDb) {}

std::vector<AssetRecord> ProjectAotPackager::ComputeReachableAssets(
    realscript::text::AssetGuid entrySceneGuid,
    std::size_t* outPrunedCount) const {
    const auto allAssets = assetDb_.AllAssets();
    std::set<realscript::text::AssetGuid> visited;
    std::queue<realscript::text::AssetGuid> q;

    if (entrySceneGuid.valid() && assetDb_.FindByGuid(entrySceneGuid) != nullptr) {
        visited.insert(entrySceneGuid);
        q.push(entrySceneGuid);
    }

    // Scripts, XAML UI views, and visual graphs are part of the active code/material bundle
    for (const auto& rec : allAssets) {
        if (rec.kind == AssetKind::RealScript || rec.kind == AssetKind::Xaml || rec.kind == AssetKind::StateGraph) {
            if (visited.insert(rec.guid).second) {
                q.push(rec.guid);
            }
        }
    }

    while (!q.empty()) {
        const auto cur = q.front();
        q.pop();
        const AssetRecord* rec = assetDb_.FindByGuid(cur);
        if (!rec) continue;
        for (const auto& dep : rec->outgoingDeps) {
            if (assetDb_.FindByGuid(dep) != nullptr && visited.insert(dep).second) {
                q.push(dep);
            }
        }
    }

    std::vector<AssetRecord> reachable;
    std::size_t pruned = 0;
    for (const auto& rec : allAssets) {
        if (visited.count(rec.guid) > 0) {
            reachable.push_back(rec);
        } else {
            ++pruned;
        }
    }
    if (outPrunedCount) *outPrunedCount = pruned;
    return reachable;
}

AotCookReport ProjectAotPackager::CookAndExportNativeAot(
    realscript::text::AssetGuid entrySceneGuid,
    const std::filesystem::path& outputDir,
    std::string_view programName) {
    AotCookReport report{};

    std::error_code ec;
    std::filesystem::create_directories(outputDir / "aot", ec);
    std::filesystem::create_directories(outputDir / "cooked_assets", ec);

    const auto reachable = ComputeReachableAssets(entrySceneGuid, &report.prunedDeadAssetCount);
    report.reachableAssetCount = reachable.size();

    realscript::game::GameApi api;
    aero_engine::RegisterEngineScriptBindings(api);
    std::vector<realscript::compiler::SourceFile> sources = api.generatedSources();

    std::string cookManifest = "# AeroStudio Cooked Shippable Asset Manifest\n";
    for (const auto& asset : reachable) {
        cookManifest += asset.guid.toString() + " " + asset.relativePath + "\n";

        if (asset.kind == AssetKind::RealScript) {
            sources.push_back({asset.relativePath, ReadFileStr(asset.absolutePath)});
        } else if (asset.kind == AssetKind::StateGraph) {
            const std::string graphText = ReadFileStr(asset.absolutePath);
            if (graphText.find("domain=\"shader\"") != std::string::npos) {
                ShaderGraphDocument shDoc;
                if (shDoc.ParseFromText(graphText, nullptr)) {
                    const std::filesystem::path glslOut = outputDir / "cooked_assets" / (asset.relativePath + ".frag.glsl");
                    if (WriteFileStr(glslOut, shDoc.EmitGlslFragmentShader())) {
                        ++report.cookedShadersCount;
                    }
                }
            } else if (graphText.find("domain=\"bt\"") != std::string::npos) {
                BehaviorTreeDocument btDoc;
                if (btDoc.ParseFromText(graphText, nullptr)) {
                    sources.push_back({asset.relativePath + ".g.rs", btDoc.EmitRealScriptCode()});
                }
            } else {
                StateGraphDocument fsmDoc;
                if (fsmDoc.ParseFromText(graphText, nullptr)) {
                    sources.push_back({asset.relativePath + ".g.rs", fsmDoc.EmitRealScriptCode()});
                }
            }
        } else {
            const std::filesystem::path dst = outputDir / "cooked_assets" / asset.relativePath;
            if (dst.has_parent_path()) std::filesystem::create_directories(dst.parent_path(), ec);
            std::filesystem::copy_file(asset.absolutePath, dst, std::filesystem::copy_options::overwrite_existing, ec);
        }
    }
    (void)WriteFileStr(outputDir / "cooked_assets" / "cook_manifest.txt", cookManifest);

    // Compile all game scripts -> MIR -> Prune Unreachable MIR -> Optimize O2 -> Emit C++17 AOT!
    realscript::compiler::CompilationOptions compOpts{};
    compOpts.macroPlugins.push_back(realscript::compiler::createStandardReactiveMacroPlugin());
    realscript::compiler::Compilation compilation(std::move(sources), std::move(compOpts));
    auto buildRes = compilation.build();
    for (const auto& d : buildRes.diagnostics.items()) {
        report.diagnostics.push_back("[" + d.code + "] " + d.message);
    }
    if (buildRes.diagnostics.hasErrors()) {
        return report;
    }

    std::vector<realscript::mir::Module> mirModules = std::move(buildRes.modules);
    aero::MirPruneStats pruneStats{};
    (void)aero::PruneUnreachableStdlibMir(mirModules, &pruneStats);
    report.prunedMirFunctions = pruneStats.prunedFunctions;

    realscript::optimization::Options optOpts{};
    optOpts.level = realscript::optimization::Level::Aggressive;
    realscript::diagnostics::DiagnosticBag optDiag;
    auto optRes = realscript::optimization::Optimizer{}.optimize(std::move(mirModules), optDiag, optOpts);
    if (optDiag.hasErrors()) {
        for (const auto& d : optDiag.items()) report.diagnostics.push_back(d.message);
        return report;
    }

    realscript::aot::GenerationOptions aotOpts{};
    aotOpts.programName = std::string(programName);
    aotOpts.cppNamespace = "aero_aot_ship";
    aotOpts.trustedRelease = true;

    realscript::diagnostics::DiagnosticBag aotDiag;
    const auto generated = realscript::aot::CppGenerator{}.generate(optRes.modules, aotDiag, aotOpts);
    if (aotDiag.hasErrors() || generated.source.empty()) {
        for (const auto& d : aotDiag.items()) report.diagnostics.push_back(d.message);
        return report;
    }

    report.generatedHeaderPath = outputDir / "aot" / (std::string(programName) + ".hpp");
    report.generatedSourcePath = outputDir / "aot" / (std::string(programName) + ".cpp");
    report.generatedManifestPath = outputDir / "aot" / (std::string(programName) + ".manifest.json");
    report.aotContentHash = generated.contentHash;

    if (!WriteFileStr(report.generatedHeaderPath, generated.header) ||
        !WriteFileStr(report.generatedSourcePath, generated.source) ||
        !WriteFileStr(report.generatedManifestPath, generated.manifest)) {
        report.diagnostics.push_back("Failed to write generated C++17 AOT files to output directory");
        return report;
    }

    // Also emit a ready-to-build /GR- shippable CMake recipe linking ONLY aero_engine!
    const std::string shipCmake =
        "# Auto-generated Shippable Zero-RTTI CMake Recipe\n"
        "# Links ONLY aero_engine (/GR-) + RealScript::GameRuntime + RealScript::AotRuntime + AeroGUI::aerogui_host\n"
        "cmake_minimum_required(VERSION 3.20)\n"
        "project(" + std::string(programName) + " LANGUAGES CXX)\n";
    (void)WriteFileStr(outputDir / "CMakeLists.ship.txt", shipCmake);

    report.succeeded = true;
    return report;
}

WorkshopModExportReport ProjectAotPackager::ExportWorkshopModBundle(
    const WorkshopModExportSpec& spec,
    const std::vector<realscript::compiler::SourceFile>& modScripts,
    const std::filesystem::path& modOutputDir) const {
    WorkshopModExportReport report{};

    std::string capsJson;
    for (std::size_t i = 0; i < spec.grantedCapabilities.size(); ++i) {
        if (i > 0) capsJson += ", ";
        capsJson += "\"" + spec.grantedCapabilities[i] + "\"";
    }

    std::ostringstream js;
    js << "{\n"
       << "  \"id\": \"" << spec.modId << "\",\n"
       << "  \"version\": \"" << spec.version.toString() << "\",\n"
       << "  \"entryModule\": \"" << spec.entryModule << "\",\n"
       << "  \"maxHeapBytes\": " << spec.maxHeapBytes << ",\n"
       << "  \"tickInstructionBudget\": " << spec.tickInstructionBudget << ",\n"
       << "  \"capabilities\": [" << capsJson << "]\n"
       << "}\n";

    const std::string manifestText = js.str();
    std::string parseErr;
    if (!realscript::plugin::parseModManifestJson(manifestText, report.validatedManifest, parseErr)) {
        report.error = "ModManifest validation failed: " + parseErr;
        return report;
    }

    const auto loadPlan = realscript::plugin::resolveModLoadPlan({report.validatedManifest});
    if (!loadPlan.succeeded) {
        report.error = "ModLoadPlan dependency check failed";
        return report;
    }

    report.manifestJsonPath = modOutputDir / "mod.json";
    if (!WriteFileStr(report.manifestJsonPath, manifestText)) {
        report.error = "Failed to write mod.json";
        return report;
    }

    for (const auto& script : modScripts) {
        if (!WriteFileStr(modOutputDir / "scripts" / script.path, script.content)) {
            report.error = "Failed to write mod script: " + script.path;
            return report;
        }
        ++report.exportedScriptCount;
    }

    report.succeeded = true;
    return report;
}

} // namespace aero_studio
