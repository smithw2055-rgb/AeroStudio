#include "aero_studio/publish/ProjectAotPackager.hpp"

#include "aero/compiler/MirReachabilityPruner.hpp"
#include "aero_engine/runtime/EngineWorld.hpp"
#include "aero_studio/lang/LanguageWorkbenchBridge.hpp"
#include "realscript/aot_cpp/AotCpp.h"
#include "realscript/compiler/Compilation.h"
#include "realscript/compiler/StandardMacros.h"
#include "realscript/optimization/Optimizer.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <queue>
#include <set>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#else
#include <cstdio>
#endif

namespace aero_studio {

namespace {

constexpr std::uint64_t kFnvOffset = 1469598103934665603ULL;
constexpr std::uint64_t kFnvPrime = 1099511628211ULL;

[[nodiscard]] std::uint64_t ComputeFnv1a64(const std::uint8_t* data, std::size_t size) noexcept {
    std::uint64_t h = kFnvOffset;
    for (std::size_t i = 0; i < size; ++i) {
        h ^= data[i];
        h *= kFnvPrime;
    }
    return h;
}

[[nodiscard]] std::string NormalizePakPath(std::string_view path) {
    std::string out(path);
    for (char& ch : out) {
        if (ch == '\\') ch = '/';
    }
    while (!out.empty() && out.front() == '/') {
        out.erase(out.begin());
    }
    return out;
}

void AppendU32Le(std::vector<std::uint8_t>& buf, std::uint32_t v) {
    for (unsigned s = 0; s < 32; s += 8) {
        buf.push_back(static_cast<std::uint8_t>((v >> s) & 0xFFu));
    }
}

void AppendU64Le(std::vector<std::uint8_t>& buf, std::uint64_t v) {
    for (unsigned s = 0; s < 64; s += 8) {
        buf.push_back(static_cast<std::uint8_t>((v >> s) & 0xFFu));
    }
}

bool ReadU32Le(const std::vector<std::uint8_t>& buf, std::size_t& off, std::uint32_t& out) noexcept {
    if (off + 4u > buf.size()) return false;
    out = 0;
    for (unsigned i = 0; i < 4; ++i) {
        out |= static_cast<std::uint32_t>(buf[off + i]) << (i * 8u);
    }
    off += 4u;
    return true;
}

bool ReadU64Le(const std::vector<std::uint8_t>& buf, std::size_t& off, std::uint64_t& out) noexcept {
    if (off + 8u > buf.size()) return false;
    out = 0;
    for (unsigned i = 0; i < 8; ++i) {
        out |= static_cast<std::uint64_t>(buf[off + i]) << (i * 8u);
    }
    off += 8u;
    return true;
}

[[nodiscard]] std::string ReadFileStr(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in.is_open()) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool ReadFileBytes(const std::filesystem::path& p, std::vector<std::uint8_t>& out) {
    std::ifstream in(p, std::ios::binary | std::ios::ate);
    if (!in.is_open()) return false;
    const auto endPos = in.tellg();
    if (endPos < 0) return false;
    out.resize(static_cast<std::size_t>(endPos));
    in.seekg(0, std::ios::beg);
    if (!out.empty()) {
        in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(out.size()));
    }
    return in.good() || in.eof();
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

bool WriteFileBytes(const std::filesystem::path& p, const std::vector<std::uint8_t>& bytes) {
    std::error_code ec;
    if (p.has_parent_path()) {
        std::filesystem::create_directories(p.parent_path(), ec);
    }
    std::ofstream out(p, std::ios::binary);
    if (!out.is_open()) return false;
    if (!bytes.empty()) {
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    return out.good();
}

[[nodiscard]] const char* PresetName(AotExportPreset preset) noexcept {
    switch (preset) {
    case AotExportPreset::Debug: return "Debug";
    case AotExportPreset::Profile: return "Profile";
    case AotExportPreset::ReleaseAot: return "ReleaseAot";
    }
    return "ReleaseAot";
}

[[nodiscard]] std::string GenerateShipMainCpp(
    const std::string& safeProgramName,
    const std::string& entrySceneRelPath,
    AotExportPreset preset) {
    std::ostringstream s;
    s << "// Auto-generated Zero-RTTI (/GR-) Shippable Game Entrypoint\n"
      << "// Export Preset: " << PresetName(preset) << "\n"
      << "#if defined(_CPPRTTI) || defined(__GXX_RTTI)\n"
      << "#error \"Shippable AeroStudio binary MUST be compiled with /GR- or -fno-rtti!\"\n"
      << "#endif\n\n"
      << "#include \"aot/" << safeProgramName << ".hpp\"\n"
      << "#include \"aero_engine/render/WorldRenderer.hpp\"\n"
      << "#include \"aero_engine/rhi/LightRhi.hpp\"\n"
      << "#include \"aero_engine/runtime/EngineWorld.hpp\"\n"
      << "#include \"aero_engine/world/SceneDocument.hpp\"\n"
      << "#include \"realscript/aot_cpp/AotRuntime.h\"\n"
      << "#include \"realscript/bytecode/Bytecode.h\"\n"
      << "#include \"realscript/game/GameBindings.h\"\n"
      << "#include \"realscript/runtime/Runtime.h\"\n\n"
      << "#include <cstdint>\n"
      << "#include <cstdio>\n"
      << "#include <cstdlib>\n"
      << "#include <cstring>\n"
      << "#include <filesystem>\n"
      << "#include <fstream>\n"
      << "#include <memory>\n"
      << "#include <string>\n"
      << "#include <string_view>\n"
      << "#include <unordered_map>\n"
      << "#include <vector>\n\n"
      << "namespace {\n\n"
      << "constexpr std::uint64_t kShipFnvOffset = 1469598103934665603ULL;\n"
      << "constexpr std::uint64_t kShipFnvPrime = 1099511628211ULL;\n\n"
      << "std::uint64_t ComputeFnv1a(const std::uint8_t* data, std::size_t size) noexcept {\n"
      << "    std::uint64_t h = kShipFnvOffset;\n"
      << "    for (std::size_t i = 0; i < size; ++i) {\n"
      << "        h ^= data[i];\n"
      << "        h *= kShipFnvPrime;\n"
      << "    }\n"
      << "    return h;\n"
      << "}\n\n"
      << "std::string NormalizeRel(std::string_view p) {\n"
      << "    std::string out(p);\n"
      << "    for (char& ch : out) {\n"
      << "        if (ch == '\\\\') ch = '/';\n"
      << "    }\n"
      << "    while (!out.empty() && out.front() == '/') out.erase(out.begin());\n"
      << "    return out;\n"
      << "}\n\n"
      << "bool ReadU32(const std::vector<std::uint8_t>& b, std::size_t& o, std::uint32_t& v) noexcept {\n"
      << "    if (o + 4u > b.size()) return false;\n"
      << "    v = static_cast<std::uint32_t>(b[o]) | (static_cast<std::uint32_t>(b[o + 1u]) << 8u) |\n"
      << "        (static_cast<std::uint32_t>(b[o + 2u]) << 16u) | (static_cast<std::uint32_t>(b[o + 3u]) << 24u);\n"
      << "    o += 4u;\n"
      << "    return true;\n"
      << "}\n\n"
      << "bool ReadU64(const std::vector<std::uint8_t>& b, std::size_t& o, std::uint64_t& v) noexcept {\n"
      << "    std::uint32_t lo = 0, hi = 0;\n"
      << "    if (!ReadU32(b, o, lo) || !ReadU32(b, o, hi)) return false;\n"
      << "    v = static_cast<std::uint64_t>(lo) | (static_cast<std::uint64_t>(hi) << 32u);\n"
      << "    return true;\n"
      << "}\n\n"
      << "struct ShipPakVfs {\n"
      << "    struct Entry {\n"
      << "        std::string path;\n"
      << "        realscript::text::AssetGuid guid{};\n"
      << "        std::uint64_t dataOffset = 0;\n"
      << "        std::uint64_t dataSize = 0;\n"
      << "        std::uint64_t contentHash = 0;\n"
      << "    };\n"
      << "    std::vector<std::uint8_t> buffer;\n"
      << "    std::vector<Entry> entries;\n"
      << "    std::unordered_map<std::string, std::size_t> byPath;\n"
      << "    std::unordered_map<realscript::text::AssetGuid, std::size_t> byGuid;\n"
      << "    std::unordered_map<std::string, std::unique_ptr<aero_engine::SceneDocument>> prefabCache;\n"
      << "    bool loaded = false;\n\n"
      << "    bool LoadAndVerify(const std::filesystem::path& pakPath) {\n"
      << "        std::ifstream in(pakPath, std::ios::binary | std::ios::ate);\n"
      << "        if (!in.is_open()) return false;\n"
      << "        const auto sz = in.tellg();\n"
      << "        if (sz < 32) return false;\n"
      << "        buffer.resize(static_cast<std::size_t>(sz));\n"
      << "        in.seekg(0, std::ios::beg);\n"
      << "        in.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));\n"
      << "        std::size_t off = 0;\n"
      << "        std::uint32_t magic = 0, ver = 0, count = 0, flags = 0;\n"
      << "        std::uint64_t indexOff = 0, totalSz = 0;\n"
      << "        if (!ReadU32(buffer, off, magic) || !ReadU32(buffer, off, ver) || !ReadU32(buffer, off, count) ||\n"
      << "            !ReadU32(buffer, off, flags) || !ReadU64(buffer, off, indexOff) || !ReadU64(buffer, off, totalSz)) return false;\n"
      << "        if (magic != 0x4B415041u || ver != 1u || indexOff > buffer.size() || totalSz > buffer.size()) return false;\n"
      << "        off = static_cast<std::size_t>(indexOff);\n"
      << "        entries.clear();\n"
      << "        byPath.clear();\n"
      << "        byGuid.clear();\n"
      << "        entries.reserve(count);\n"
      << "        for (std::uint32_t i = 0; i < count; ++i) {\n"
      << "            Entry e{};\n"
      << "            std::uint32_t pLen = 0;\n"
      << "            if (!ReadU64(buffer, off, e.guid.high) || !ReadU64(buffer, off, e.guid.low) ||\n"
      << "                !ReadU64(buffer, off, e.dataOffset) || !ReadU64(buffer, off, e.dataSize) ||\n"
      << "                !ReadU64(buffer, off, e.contentHash) || !ReadU32(buffer, off, pLen)) return false;\n"
      << "            if (off + pLen > buffer.size() || e.dataOffset > buffer.size() || e.dataSize > buffer.size() - e.dataOffset) return false;\n"
      << "            e.path.assign(reinterpret_cast<const char*>(buffer.data() + off), pLen);\n"
      << "            off += pLen;\n"
      << "            const std::uint64_t h = ComputeFnv1a(buffer.data() + e.dataOffset, static_cast<std::size_t>(e.dataSize));\n"
      << "            if (h != e.contentHash) return false;\n"
      << "            const std::size_t idx = entries.size();\n"
      << "            byPath[NormalizeRel(e.path)] = idx;\n"
      << "            if (e.guid.valid()) byGuid[e.guid] = idx;\n"
      << "            entries.push_back(std::move(e));\n"
      << "        }\n"
      << "        loaded = true;\n"
      << "        return true;\n"
      << "    }\n\n"
      << "    bool ReadText(std::string_view relPath, std::string& outText) const {\n"
      << "        const auto it = byPath.find(NormalizeRel(relPath));\n"
      << "        if (it == byPath.end()) return false;\n"
      << "        const auto& e = entries[it->second];\n"
      << "        outText.assign(reinterpret_cast<const char*>(buffer.data() + e.dataOffset), static_cast<std::size_t>(e.dataSize));\n"
      << "        return true;\n"
      << "    }\n\n"
      << "    bool ReadTextByGuid(realscript::text::AssetGuid guid, std::string& outPath, std::string& outText) const {\n"
      << "        if (!guid.valid()) return false;\n"
      << "        const auto it = byGuid.find(guid);\n"
      << "        if (it == byGuid.end()) return false;\n"
      << "        const auto& e = entries[it->second];\n"
      << "        outPath = e.path;\n"
      << "        outText.assign(reinterpret_cast<const char*>(buffer.data() + e.dataOffset), static_cast<std::size_t>(e.dataSize));\n"
      << "        return true;\n"
      << "    }\n\n"
      << "    const aero_engine::SceneDocument* ResolvePrefab(const realscript::text::AssetGuid& guid, std::string_view fallbackPath) {\n"
      << "        std::string key;\n"
      << "        std::string txt;\n"
      << "        if (!ReadTextByGuid(guid, key, txt)) {\n"
      << "            key = NormalizeRel(fallbackPath);\n"
      << "            if (key.empty() || !ReadText(key, txt)) return nullptr;\n"
      << "        }\n"
      << "        const auto cached = prefabCache.find(key);\n"
      << "        if (cached != prefabCache.end()) return cached->second.get();\n"
      << "        auto doc = std::make_unique<aero_engine::SceneDocument>();\n"
      << "        if (!doc->ParseFromText(txt, nullptr)) return nullptr;\n"
      << "        const aero_engine::SceneDocument* ptr = doc.get();\n"
      << "        prefabCache[key] = std::move(doc);\n"
      << "        return ptr;\n"
      << "    }\n\n"
      << "    static const aero_engine::SceneDocument* PrefabResolverThunk(\n"
      << "        void* ud, const realscript::text::AssetGuid& guid, std::string_view fallbackPath) {\n"
      << "        return ud ? static_cast<ShipPakVfs*>(ud)->ResolvePrefab(guid, fallbackPath) : nullptr;\n"
      << "    }\n"
      << "};\n\n"
      << "std::filesystem::path LocateAeroPak(const char* argv0, const std::filesystem::path& explicitPak) {\n"
      << "    std::error_code ec;\n"
      << "    if (!explicitPak.empty() && std::filesystem::exists(explicitPak, ec)) return explicitPak;\n"
      << "    std::vector<std::filesystem::path> candidates;\n"
      << "    candidates.push_back(std::filesystem::path(\"cooked_assets\") / \"game.aeropak\");\n"
      << "    if (argv0 && argv0[0] != '\\0') {\n"
      << "        const auto exeDir = std::filesystem::path(argv0).parent_path();\n"
      << "        candidates.push_back(exeDir / \"cooked_assets\" / \"game.aeropak\");\n"
      << "        candidates.push_back(exeDir.parent_path() / \"cooked_assets\" / \"game.aeropak\");\n"
      << "        candidates.push_back(exeDir.parent_path().parent_path() / \"cooked_assets\" / \"game.aeropak\");\n"
      << "    }\n"
      << "    for (const auto& c : candidates) {\n"
      << "        if (std::filesystem::exists(c, ec)) return c;\n"
      << "    }\n"
      << "    return std::filesystem::path(\"cooked_assets\") / \"game.aeropak\";\n"
      << "}\n\n"
      << "} // namespace\n\n"
      << "int main(int argc, char** argv) {\n"
      << "    int frameLimit = 2;\n"
      << "    std::uint32_t renderWidth = 320u;\n"
      << "    std::uint32_t renderHeight = 180u;\n"
      << "    bool preferGl = false;\n"
      << "    std::filesystem::path explicitPak;\n"
      << "    for (int i = 1; i + 1 < argc; ++i) {\n"
      << "        const std::string_view arg(argv[i]);\n"
      << "        if (arg == \"--frames\") {\n"
      << "            frameLimit = std::atoi(argv[++i]);\n"
      << "            if (frameLimit < 1) frameLimit = 1;\n"
      << "        } else if (arg == \"--width\") {\n"
      << "            const int w = std::atoi(argv[++i]);\n"
      << "            if (w >= 64) renderWidth = static_cast<std::uint32_t>(w);\n"
      << "        } else if (arg == \"--height\") {\n"
      << "            const int h = std::atoi(argv[++i]);\n"
      << "            if (h >= 64) renderHeight = static_cast<std::uint32_t>(h);\n"
      << "        } else if (arg == \"--pak\") {\n"
      << "            explicitPak = argv[++i];\n"
      << "        } else if (arg == \"--rhi-backend\") {\n"
      << "            const std::string_view mode(argv[++i]);\n"
      << "            preferGl = (mode == \"gl\" || mode == \"opengl\" || mode == \"opengl33\");\n"
      << "        }\n"
      << "    }\n\n"
      << "    // 1. Bind native C++17 AOT script program (zero compiler/JIT/RTTI footprint)\n"
      << "    const auto& descriptor = aero_aot_ship::" << safeProgramName << "Program();\n"
      << "    if (descriptor.abiMajor != realscript::aot::RuntimeAbiMajor) {\n"
      << "        std::fprintf(stderr, \"[AeroShip] AOT Runtime ABI mismatch\\n\");\n"
      << "        return 2;\n"
      << "    }\n\n"
      << "    realscript::game::GameApi api = realscript::game::createIsolatedGameApi();\n"
      << "    aero_engine::RegisterEngineScriptBindings(api);\n"
      << "    realscript::aot::Program aotProgram(descriptor);\n"
      << "    aotProgram.setBindings(api.bindings());\n"
      << "    aotProgram.setHeap(api.heap());\n\n"
      << "    // 2. Open & FNV-1a verify cooked_assets/game.aeropak and parse entry .ascene\n"
      << "    const std::string entryScenePath = \"" << entrySceneRelPath << "\";\n"
      << "    const std::filesystem::path pakPath = LocateAeroPak(argc > 0 ? argv[0] : nullptr, explicitPak);\n"
      << "    ShipPakVfs pakVfs;\n"
      << "    aero_engine::SceneDocument entryDoc;\n"
      << "    std::string sceneText;\n"
      << "    if (pakVfs.LoadAndVerify(pakPath) && pakVfs.ReadText(entryScenePath, sceneText)) {\n"
      << "        std::string parseErr;\n"
      << "        if (!entryDoc.ParseFromText(sceneText, &parseErr)) {\n"
      << "            std::fprintf(stderr, \"[AeroShip] Scene parse error: %s\\n\", parseErr.c_str());\n"
      << "            return 3;\n"
      << "        }\n"
      << "    } else if (!entryScenePath.empty()) {\n"
      << "        const auto loosePath = pakPath.parent_path() / entryScenePath;\n"
      << "        std::error_code ec;\n"
      << "        if (std::filesystem::exists(loosePath, ec)) {\n"
      << "            std::string loadErr;\n"
      << "            if (!entryDoc.LoadFromFile(loosePath, &loadErr)) {\n"
      << "                std::fprintf(stderr, \"[AeroShip] Loose scene load error: %s\\n\", loadErr.c_str());\n"
      << "                return 3;\n"
      << "            }\n"
      << "        }\n"
      << "    }\n\n"
      << "    // 3. Boot zero-RTTI EngineWorld and step deterministic simulation frames\n"
      << "    realscript::runtime::RuntimeError linkErr{};\n"
      << "    auto linkedImage = realscript::runtime::ProgramImage::link(\n"
      << "        std::vector<realscript::bytecode::Module>{}, linkErr, false);\n"
      << "    if (!linkedImage.has_value()) {\n"
      << "        std::fprintf(stderr, \"[AeroShip] ProgramImage link error: %s\\n\", linkErr.message.c_str());\n"
      << "        return 4;\n"
      << "    }\n"
      << "    auto emptyImage = std::make_shared<const realscript::runtime::ProgramImage>(std::move(*linkedImage));\n"
      << "    const auto shipGameProgram = realscript::game::GameProgram::fromProgramImage(\n"
      << "        emptyImage, api.bindings(), {}, api.heap(), api.nativeHandles());\n"
      << "    aero_engine::EngineWorld world;\n"
      << "    aero_engine::PrefabResolverFn pakResolver = pakVfs.loaded\n"
      << "        ? aero_engine::PrefabResolverFn(&ShipPakVfs::PrefabResolverThunk, &pakVfs)\n"
      << "        : aero_engine::PrefabResolverFn{};\n"
      << "    std::string worldErr;\n"
      << "    if (!world.InitializeFromProgram(shipGameProgram, entryDoc, realscript::game::SceneExecutionMode::Play, pakResolver, &worldErr)) {\n"
      << "        std::fprintf(stderr, \"[AeroShip] EngineWorld init error: %s\\n\", worldErr.c_str());\n"
      << "        return 4;\n"
      << "    }\n\n"
      << "    // 4. Configure primary camera & headless LightRhiTarget (Software / OpenGL33)\n"
      << "    aero_engine::ViewportCamera camera;\n"
      << "    for (const auto& fe : world.LiveEntities()) {\n"
      << "        if (fe.resolved.camera.has_value() && fe.resolved.camera->isPrimary) {\n"
      << "            camera.projection = fe.resolved.camera->projection;\n"
      << "            camera.fovDegrees = fe.resolved.camera->fovDegrees;\n"
      << "            camera.orthoHalfHeight = fe.resolved.camera->orthoHalfHeight;\n"
      << "            camera.position = fe.resolved.localTransform.position;\n"
      << "            break;\n"
      << "        }\n"
      << "    }\n\n"
      << "    aero_engine::LightRhiTarget rhi;\n"
      << "    if (!rhi.Initialize(renderWidth, renderHeight, preferGl)) {\n"
      << "        std::fprintf(stderr, \"[AeroShip] LightRhiTarget init failed\\n\");\n"
      << "        return 5;\n"
      << "    }\n"
      << "    aero_engine::WorldRenderer renderer;\n"
      << "    aero_engine::WorldRenderOptions renderOpts{};\n"
      << "    renderOpts.drawWorldGrid = false;\n"
      << "    renderOpts.drawSelectionOutline = false;\n"
      << "    renderOpts.assetRootDir = pakPath.parent_path();\n\n"
      << "    for (int frame = 0; frame < frameLimit; ++frame) {\n"
      << "        world.StepPlayFrame(1.0 / 60.0);\n"
      << "        renderOpts.elapsedTimeSec = static_cast<float>(world.ElapsedTime());\n"
      << "        renderer.RenderFlattenedScene(rhi, world.LiveEntities(), camera, renderOpts);\n"
      << "    }\n\n"
      << "    std::vector<std::uint8_t> rgba;\n"
      << "    if (!rhi.ReadbackColorRgba(rgba) || rgba.size() != static_cast<std::size_t>(renderWidth) * static_cast<std::size_t>(renderHeight) * 4u) {\n"
      << "        std::fprintf(stderr, \"[AeroShip] Headless frame readback failed\\n\");\n"
      << "        rhi.Shutdown();\n"
      << "        world.Shutdown();\n"
      << "        return 6;\n"
      << "    }\n\n"
      << "    std::printf(\"[AeroShip] Booted %s (ABI %u.%u, %u AOT functions, pak_entries=%zu, entities=%zu, frames=%d, rhi=%s, draws=%u, tris=%u, pixels=%zu, preset=%s)\\n\",\n"
      << "        descriptor.name ? descriptor.name : \"" << safeProgramName << "\",\n"
      << "        descriptor.abiMajor, descriptor.abiMinor, descriptor.functionCount,\n"
      << "        pakVfs.entries.size(), world.LiveEntities().size(), frameLimit,\n"
      << "        rhi.BackendName(), rhi.DrawCallCount(), rhi.TriangleCount(), rgba.size(),\n"
      << "        \"" << PresetName(preset) << "\");\n"
      << "    rhi.Shutdown();\n"
      << "    world.Shutdown();\n"
      << "    return 0;\n"
      << "}\n";
    return s.str();
}

[[nodiscard]] std::string GenerateShipCmake(
    const std::string& safeProgramName,
    AotExportPreset preset) {
    std::ostringstream cm;
    cm << "# Auto-generated Standalone Zero-RTTI (/GR-) Shippable CMake Recipe\n"
       << "# Preset: " << PresetName(preset) << "\n"
       << "# Links ONLY AeroStudio::Engine (/GR-) + RealScript::AotRuntime (zero editor/compiler/debug deps!)\n"
       << "cmake_minimum_required(VERSION 3.20)\n"
       << "project(" << safeProgramName << " LANGUAGES C CXX)\n\n"
       << "set(CMAKE_CXX_STANDARD 17)\n"
       << "set(CMAKE_CXX_STANDARD_REQUIRED ON)\n"
       << "set(CMAKE_CXX_EXTENSIONS OFF)\n\n"
       << "if(MSVC)\n"
       << "    add_link_options(/STACK:8388608)\n"
       << "endif()\n\n"
       << "set(AEROSTUDIO_SOURCE_DIR \"\" CACHE PATH \"Path to AeroStudio source root\")\n"
       << "set(AEROSTUDIO_BUILD_DIR \"\" CACHE PATH \"Path to prebuilt AeroStudio build directory\")\n"
       << "set(REALSCRIPT_BUILD_DIR \"C:/Projects/RealScript/build\" CACHE PATH \"Path to RealScript build directory\")\n"
       << "set(REALSCRIPT_GAMEPACK_BUILD_DIR \"C:/Projects/RealScript-GamePack/build\" CACHE PATH \"Path to RealScript-GamePack build directory\")\n"
       << "set(AEROGUI2_BUILD_DIR \"C:/Projects/AeroGUI2/build\" CACHE PATH \"Path to AeroGUI2 build directory\")\n\n"
       << "find_package(RealScript CONFIG REQUIRED HINTS \"${REALSCRIPT_BUILD_DIR}\")\n"
       << "find_package(RealScriptGamePack CONFIG REQUIRED HINTS \"${REALSCRIPT_GAMEPACK_BUILD_DIR}\")\n"
       << "find_package(AeroGUI2 CONFIG REQUIRED HINTS \"${AEROGUI2_BUILD_DIR}\")\n\n"
       << "if(NOT TARGET AeroStudio::Engine)\n"
       << "    if(NOT AEROSTUDIO_SOURCE_DIR OR NOT AEROSTUDIO_BUILD_DIR)\n"
       << "        message(FATAL_ERROR \"Pass -DAEROSTUDIO_SOURCE_DIR=... and -DAEROSTUDIO_BUILD_DIR=... when building standalone\")\n"
       << "    endif()\n"
       << "    set(_AERO_ENGINE_LIB_RELEASE \"${AEROSTUDIO_BUILD_DIR}/Release/aero_engine.lib\")\n"
       << "    if(NOT EXISTS \"${_AERO_ENGINE_LIB_RELEASE}\" AND EXISTS \"${AEROSTUDIO_BUILD_DIR}/aero_engine.lib\")\n"
       << "        set(_AERO_ENGINE_LIB_RELEASE \"${AEROSTUDIO_BUILD_DIR}/aero_engine.lib\")\n"
       << "    elseif(NOT EXISTS \"${_AERO_ENGINE_LIB_RELEASE}\" AND EXISTS \"${AEROSTUDIO_BUILD_DIR}/libaero_engine.a\")\n"
       << "        set(_AERO_ENGINE_LIB_RELEASE \"${AEROSTUDIO_BUILD_DIR}/libaero_engine.a\")\n"
       << "    endif()\n"
       << "    set(_AERO_ENGINE_LIB_DEBUG \"${AEROSTUDIO_BUILD_DIR}/Debug/aero_engine.lib\")\n"
       << "    if(NOT EXISTS \"${_AERO_ENGINE_LIB_DEBUG}\")\n"
       << "        set(_AERO_ENGINE_LIB_DEBUG \"${_AERO_ENGINE_LIB_RELEASE}\")\n"
       << "    endif()\n"
       << "    add_library(AeroStudio::Engine STATIC IMPORTED)\n"
       << "    set_target_properties(AeroStudio::Engine PROPERTIES\n"
       << "        IMPORTED_CONFIGURATIONS \"RELEASE;DEBUG;RELWITHDEBINFO;MINSIZEREL\"\n"
       << "        INTERFACE_INCLUDE_DIRECTORIES \"${AEROSTUDIO_SOURCE_DIR}/include\"\n"
       << "        INTERFACE_LINK_LIBRARIES \"RealScript::GameRuntime;AeroGUI::aerogui_host\"\n"
       << "        IMPORTED_LOCATION_RELEASE \"${_AERO_ENGINE_LIB_RELEASE}\"\n"
       << "        IMPORTED_LOCATION_DEBUG \"${_AERO_ENGINE_LIB_DEBUG}\"\n"
       << "        IMPORTED_LOCATION_RELWITHDEBINFO \"${_AERO_ENGINE_LIB_RELEASE}\"\n"
       << "        IMPORTED_LOCATION_MINSIZEREL \"${_AERO_ENGINE_LIB_RELEASE}\"\n"
       << "        IMPORTED_LOCATION \"${_AERO_ENGINE_LIB_RELEASE}\"\n"
       << "    )\n"
       << "    if(WIN32)\n"
       << "        set_property(TARGET AeroStudio::Engine APPEND PROPERTY INTERFACE_LINK_LIBRARIES opengl32 gdi32 user32)\n"
       << "    endif()\n"
       << "endif()\n\n"
       << "add_executable(" << safeProgramName << "\n"
       << "    main_ship.cpp\n"
       << "    aot/" << safeProgramName << ".cpp\n"
       << ")\n"
       << "target_include_directories(" << safeProgramName << " PRIVATE \"${CMAKE_CURRENT_SOURCE_DIR}\" \"${CMAKE_CURRENT_SOURCE_DIR}/aot\")\n"
       << "target_link_libraries(" << safeProgramName << " PRIVATE\n"
       << "    AeroStudio::Engine\n"
       << "    RealScript::AotRuntime\n"
       << ")\n"
       << "target_compile_definitions(" << safeProgramName << " PRIVATE\n"
       << "    AERO_SHIP_PRESET_" << (preset == AotExportPreset::Debug ? "DEBUG" : (preset == AotExportPreset::Profile ? "PROFILE" : "RELEASE_AOT")) << "=1\n"
       << ")\n"
       << "if(MSVC)\n"
       << "    target_compile_options(" << safeProgramName << " PRIVATE /GR- /bigobj /utf-8 /W4 /wd4100 /wd4324 /wd4458 /permissive-";
    if (preset == AotExportPreset::Debug) {
        cm << " /Od /Zi";
    } else if (preset == AotExportPreset::Profile) {
        cm << " /O2 /Zi";
    } else {
        cm << " /O2";
    }
    cm << ")\n"
       << "    target_compile_definitions(" << safeProgramName << " PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)\n"
       << "else()\n"
       << "    target_compile_options(" << safeProgramName << " PRIVATE -fno-rtti";
    if (preset == AotExportPreset::Debug) {
        cm << " -O0 -g";
    } else if (preset == AotExportPreset::Profile) {
        cm << " -O2 -g";
    } else {
        cm << " -O3";
    }
    cm << ")\n"
       << "endif()\n\n"
       << "if(EXISTS \"${CMAKE_CURRENT_SOURCE_DIR}/cooked_assets\")\n"
       << "    add_custom_command(TARGET " << safeProgramName << " POST_BUILD\n"
       << "        COMMAND \"${CMAKE_COMMAND}\" -E copy_directory\n"
       << "            \"${CMAKE_CURRENT_SOURCE_DIR}/cooked_assets\"\n"
       << "            \"$<TARGET_FILE_DIR:" << safeProgramName << ">/cooked_assets\"\n"
       << "        COMMENT \"Staging cooked_assets/game.aeropak next to " << safeProgramName << "\"\n"
       << "    )\n"
       << "endif()\n";
    return cm.str();
}

[[nodiscard]] std::filesystem::path DetectCmakeExecutable(const std::filesystem::path& explicitPath) {
    std::error_code ec;
    if (!explicitPath.empty() && std::filesystem::exists(explicitPath, ec)) {
        return explicitPath;
    }
#ifdef _WIN32
    const char* candidates[] = {
        "C:/Program Files/Microsoft Visual Studio/18/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe",
        "C:/Program Files/Microsoft Visual Studio/2022/Community/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe",
        "C:/Program Files/Microsoft Visual Studio/2022/BuildTools/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe",
        "C:/Program Files/CMake/bin/cmake.exe",
    };
    for (const char* c : candidates) {
        if (std::filesystem::exists(c, ec)) {
            return std::filesystem::path(c);
        }
    }
    return std::filesystem::path("cmake.exe");
#else
    return std::filesystem::path("cmake");
#endif
}

[[nodiscard]] std::string QuoteCmdArg(std::string_view arg) {
    std::string out;
    out.reserve(arg.size() + 2u);
    out.push_back('"');
    for (char c : arg) {
        if (c == '"') out += "\\\"";
        else out.push_back(c);
    }
    out.push_back('"');
    return out;
}

bool RunCapturedProcess(
    const std::filesystem::path& workingDir,
    const std::vector<std::string>& args,
    std::string& outCombinedLog,
    int& outExitCode) {
    outCombinedLog.clear();
    outExitCode = -1;
    if (args.empty()) return false;

    std::string cmdLine;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (i > 0u) cmdLine.push_back(' ');
        cmdLine += QuoteCmdArg(args[i]);
    }

#ifdef _WIN32
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE readPipe = nullptr;
    HANDLE writePipe = nullptr;
    if (!CreatePipe(&readPipe, &writePipe, &sa, 0)) {
        outCombinedLog = "CreatePipe failed";
        return false;
    }
    SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = writePipe;
    si.hStdError = writePipe;
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    PROCESS_INFORMATION pi{};
    std::vector<char> mutableCmd(cmdLine.begin(), cmdLine.end());
    mutableCmd.push_back('\0');
    const std::string cwdStr = workingDir.string();
    const BOOL ok = CreateProcessA(
        nullptr,
        mutableCmd.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr,
        cwdStr.empty() ? nullptr : cwdStr.c_str(),
        &si,
        &pi);
    CloseHandle(writePipe);
    if (!ok) {
        CloseHandle(readPipe);
        outCombinedLog = "CreateProcessA failed for: " + cmdLine;
        return false;
    }

    char buf[4096];
    DWORD bytesRead = 0;
    while (ReadFile(readPipe, buf, sizeof(buf), &bytesRead, nullptr) && bytesRead > 0) {
        outCombinedLog.append(buf, bytesRead);
    }
    WaitForSingleObject(pi.hProcess, 180000);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(readPipe);
    outExitCode = static_cast<int>(exitCode);
    return true;
#else
    const std::string fullCmd = (workingDir.empty() ? "" : ("cd " + QuoteCmdArg(workingDir.string()) + " && ")) + cmdLine + " 2>&1";
    FILE* pipe = popen(fullCmd.c_str(), "r");
    if (!pipe) {
        outCombinedLog = "popen failed for: " + cmdLine;
        return false;
    }
    char buf[4096];
    while (std::fgets(buf, sizeof(buf), pipe) != nullptr) {
        outCombinedLog += buf;
    }
    outExitCode = pclose(pipe);
    return true;
#endif
}

[[nodiscard]] std::string ExtractProjectNameFromShipCmake(const std::filesystem::path& cmakePath) {
    const std::string txt = ReadFileStr(cmakePath);
    const std::size_t pos = txt.find("project(");
    if (pos == std::string::npos) return {};
    const std::size_t start = pos + 8u;
    std::size_t end = start;
    while (end < txt.size() && txt[end] != ' ' && txt[end] != ')' && txt[end] != '\r' && txt[end] != '\n') {
        ++end;
    }
    return txt.substr(start, end - start);
}

} // namespace

// ============================================================================
// AeroPakArchive & AeroPakReader (.aeropak deterministic VFS)
// ============================================================================
void AeroPakArchive::AddEntry(
    std::string virtualPath,
    realscript::text::AssetGuid guid,
    std::vector<std::uint8_t> bytes) {
    const std::string norm = NormalizePakPath(virtualPath);
    if (norm.empty()) return;
    entries_[norm] = StagedEntry{guid, std::move(bytes)};
}

void AeroPakArchive::AddTextEntry(
    std::string virtualPath,
    realscript::text::AssetGuid guid,
    std::string_view text) {
    std::vector<std::uint8_t> bytes(text.size());
    if (!text.empty()) {
        std::memcpy(bytes.data(), text.data(), text.size());
    }
    AddEntry(std::move(virtualPath), guid, std::move(bytes));
}

bool AeroPakArchive::AddFile(
    std::string virtualPath,
    realscript::text::AssetGuid guid,
    const std::filesystem::path& diskFile,
    std::string* outError) {
    std::vector<std::uint8_t> bytes;
    if (!ReadFileBytes(diskFile, bytes)) {
        if (outError) *outError = "Failed to read file for .aeropak: " + diskFile.string();
        return false;
    }
    AddEntry(std::move(virtualPath), guid, std::move(bytes));
    return true;
}

std::vector<std::uint8_t> AeroPakArchive::SerializeToBytes() const {
    // Layout:
    //   [0..31]: Header (magic u32, version u32, entryCount u32, flags u32, indexOffset u64, totalSize u64)
    //   [32..indexEnd): Index table sorted lexicographically by virtualPath
    //   [payloadStart..totalSize): 8-byte aligned contiguous payload blocks
    constexpr std::size_t kHeaderSize = 32u;
    std::size_t indexSize = 0u;
    for (const auto& [path, _] : entries_) {
        // guidHigh(8) + guidLow(8) + dataOffset(8) + dataSize(8) + contentHash(8) + pathLen(4) + pathBytes
        indexSize += 44u + path.size();
    }

    auto align8 = [](std::size_t v) noexcept -> std::size_t {
        return (v + 7u) & ~static_cast<std::size_t>(7u);
    };

    const std::size_t payloadStart = align8(kHeaderSize + indexSize);
    std::vector<std::uint64_t> offsets;
    offsets.reserve(entries_.size());
    std::size_t cursor = payloadStart;
    for (const auto& [_, staged] : entries_) {
        offsets.push_back(static_cast<std::uint64_t>(cursor));
        cursor = align8(cursor + staged.bytes.size());
    }
    const std::size_t totalSize = cursor;

    std::vector<std::uint8_t> out;
    out.reserve(totalSize);

    AppendU32Le(out, kMagic);
    AppendU32Le(out, kVersion);
    AppendU32Le(out, static_cast<std::uint32_t>(entries_.size()));
    AppendU32Le(out, 0u);
    AppendU64Le(out, static_cast<std::uint64_t>(kHeaderSize));
    AppendU64Le(out, static_cast<std::uint64_t>(totalSize));

    std::size_t idx = 0u;
    for (const auto& [path, staged] : entries_) {
        const std::uint64_t hash = ComputeFnv1a64(staged.bytes.data(), staged.bytes.size());
        AppendU64Le(out, staged.guid.high);
        AppendU64Le(out, staged.guid.low);
        AppendU64Le(out, offsets[idx++]);
        AppendU64Le(out, static_cast<std::uint64_t>(staged.bytes.size()));
        AppendU64Le(out, hash);
        AppendU32Le(out, static_cast<std::uint32_t>(path.size()));
        out.insert(out.end(), path.begin(), path.end());
    }

    out.resize(payloadStart, 0u);
    idx = 0u;
    for (const auto& [_, staged] : entries_) {
        const std::size_t expectedOff = static_cast<std::size_t>(offsets[idx++]);
        if (out.size() < expectedOff) {
            out.resize(expectedOff, 0u);
        }
        out.insert(out.end(), staged.bytes.begin(), staged.bytes.end());
        const std::size_t alignedEnd = align8(out.size());
        if (out.size() < alignedEnd) {
            out.resize(alignedEnd, 0u);
        }
    }
    return out;
}

bool AeroPakArchive::WriteToFile(const std::filesystem::path& pakPath, std::string* outError) const {
    const auto bytes = SerializeToBytes();
    if (!WriteFileBytes(pakPath, bytes)) {
        if (outError) *outError = "Failed to write .aeropak archive: " + pakPath.string();
        return false;
    }
    return true;
}

bool AeroPakReader::OpenFile(const std::filesystem::path& pakPath, std::string* outError) {
    Close();
    std::vector<std::uint8_t> bytes;
    if (!ReadFileBytes(pakPath, bytes)) {
        if (outError) *outError = "Failed to open .aeropak file: " + pakPath.string();
        return false;
    }
    return OpenBuffer(std::move(bytes), outError);
}

bool AeroPakReader::OpenBuffer(std::vector<std::uint8_t> buffer, std::string* outError) {
    Close();
    buffer_ = std::move(buffer);
    if (!ParseBuffer(outError)) {
        Close();
        return false;
    }
    open_ = true;
    return true;
}

void AeroPakReader::Close() noexcept {
    open_ = false;
    buffer_.clear();
    entries_.clear();
    pathIndex_.clear();
    guidIndex_.clear();
}

bool AeroPakReader::ParseBuffer(std::string* outError) {
    if (buffer_.size() < 32u) {
        if (outError) *outError = "Truncated .aeropak header";
        return false;
    }
    std::size_t off = 0u;
    std::uint32_t magic = 0, version = 0, count = 0, flags = 0;
    std::uint64_t indexOffset = 0, totalSize = 0;
    if (!ReadU32Le(buffer_, off, magic) || !ReadU32Le(buffer_, off, version) ||
        !ReadU32Le(buffer_, off, count) || !ReadU32Le(buffer_, off, flags) ||
        !ReadU64Le(buffer_, off, indexOffset) || !ReadU64Le(buffer_, off, totalSize)) {
        if (outError) *outError = "Failed to parse .aeropak header";
        return false;
    }
    if (magic != AeroPakArchive::kMagic || version != AeroPakArchive::kVersion) {
        if (outError) *outError = "Invalid .aeropak magic or unsupported version";
        return false;
    }
    if (indexOffset > buffer_.size() || totalSize > buffer_.size()) {
        if (outError) *outError = ".aeropak bounds exceed buffer size";
        return false;
    }

    off = static_cast<std::size_t>(indexOffset);
    entries_.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        AeroPakEntryMeta meta{};
        std::uint32_t pathLen = 0;
        if (!ReadU64Le(buffer_, off, meta.guid.high) ||
            !ReadU64Le(buffer_, off, meta.guid.low) ||
            !ReadU64Le(buffer_, off, meta.dataOffset) ||
            !ReadU64Le(buffer_, off, meta.dataSize) ||
            !ReadU64Le(buffer_, off, meta.contentHash) ||
            !ReadU32Le(buffer_, off, pathLen)) {
            if (outError) *outError = "Truncated .aeropak index entry";
            return false;
        }
        if (off + pathLen > buffer_.size()) {
            if (outError) *outError = "Truncated .aeropak entry path";
            return false;
        }
        meta.virtualPath.assign(reinterpret_cast<const char*>(buffer_.data() + off), pathLen);
        off += pathLen;

        if (meta.dataOffset > buffer_.size() || meta.dataSize > buffer_.size() - meta.dataOffset) {
            if (outError) *outError = ".aeropak entry payload out of bounds: " + meta.virtualPath;
            return false;
        }

        const std::size_t idx = entries_.size();
        pathIndex_[meta.virtualPath] = idx;
        if (meta.guid.valid()) {
            guidIndex_[meta.guid] = idx;
        }
        entries_.push_back(std::move(meta));
    }
    return true;
}

const AeroPakEntryMeta* AeroPakReader::FindMeta(std::string_view virtualPath) const noexcept {
    if (!open_) return nullptr;
    const std::string norm = NormalizePakPath(virtualPath);
    const auto it = pathIndex_.find(norm);
    return it != pathIndex_.end() ? &entries_[it->second] : nullptr;
}

const AeroPakEntryMeta* AeroPakReader::FindMetaByGuid(realscript::text::AssetGuid guid) const noexcept {
    if (!open_ || !guid.valid()) return nullptr;
    const auto it = guidIndex_.find(guid);
    return it != guidIndex_.end() ? &entries_[it->second] : nullptr;
}

std::optional<AeroPakReader::ByteSpan> AeroPakReader::ReadView(std::string_view virtualPath) const noexcept {
    const AeroPakEntryMeta* meta = FindMeta(virtualPath);
    if (!meta) return std::nullopt;
    return ByteSpan{buffer_.data() + meta->dataOffset, static_cast<std::size_t>(meta->dataSize)};
}

std::optional<AeroPakReader::ByteSpan> AeroPakReader::ReadViewByGuid(realscript::text::AssetGuid guid) const noexcept {
    const AeroPakEntryMeta* meta = FindMetaByGuid(guid);
    if (!meta) return std::nullopt;
    return ByteSpan{buffer_.data() + meta->dataOffset, static_cast<std::size_t>(meta->dataSize)};
}

bool AeroPakReader::VerifyIntegrity(std::string* outError) const {
    if (!open_) {
        if (outError) *outError = "AeroPakReader is not open";
        return false;
    }
    for (const auto& meta : entries_) {
        const std::uint64_t actual = ComputeFnv1a64(
            buffer_.data() + meta.dataOffset,
            static_cast<std::size_t>(meta.dataSize));
        if (actual != meta.contentHash) {
            if (outError) *outError = "Hash mismatch in .aeropak entry: " + meta.virtualPath;
            return false;
        }
    }
    return true;
}

// ============================================================================
// ProjectAotPackager
// ============================================================================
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

    // Scripts, XAML UI views, visual graphs, materials, and animation clips are part of the active project bundle
    for (const auto& rec : allAssets) {
        if (rec.kind == AssetKind::RealScript ||
            rec.kind == AssetKind::Xaml ||
            rec.kind == AssetKind::StateGraph ||
            rec.kind == AssetKind::Material ||
            rec.kind == AssetKind::Sequencer) {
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
    std::string_view programName,
    AotExportPreset preset) {
    AotCookReport report{};
    report.preset = preset;

    std::error_code ec;
    std::filesystem::create_directories(outputDir / "aot", ec);
    std::filesystem::create_directories(outputDir / "cooked_assets", ec);

    const auto reachable = ComputeReachableAssets(entrySceneGuid, &report.prunedDeadAssetCount);
    report.reachableAssetCount = reachable.size();

    realscript::game::GameApi api;
    aero_engine::RegisterEngineScriptBindings(api);
    std::vector<realscript::compiler::SourceFile> sources = api.generatedSources();

    std::string entrySceneRelPath;
    if (const auto* entryRec = assetDb_.FindByGuid(entrySceneGuid)) {
        entrySceneRelPath = entryRec->relativePath;
    }

    AeroPakArchive pak;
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
                    const std::string glslCode = shDoc.EmitGlslFragmentShader();
                    const std::string glslRel = asset.relativePath + ".frag.glsl";
                    const std::filesystem::path glslOut = outputDir / "cooked_assets" / glslRel;
                    if (WriteFileStr(glslOut, glslCode)) {
                        ++report.cookedShadersCount;
                    }
                    pak.AddTextEntry(glslRel, asset.guid, glslCode);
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
            (void)pak.AddFile(asset.relativePath, asset.guid, asset.absolutePath, nullptr);
        }
    }

    // Also cook project.aeroproj if present at project root
    const std::filesystem::path projectManifest = assetDb_.ProjectRoot() / "project.aeroproj";
    if (!assetDb_.ProjectRoot().empty() && std::filesystem::exists(projectManifest, ec)) {
        const std::filesystem::path dstProj = outputDir / "cooked_assets" / "project.aeroproj";
        std::filesystem::copy_file(projectManifest, dstProj, std::filesystem::copy_options::overwrite_existing, ec);
        (void)pak.AddFile("project.aeroproj", realscript::text::AssetGuid::fromAssetPath("project.aeroproj"), projectManifest, nullptr);
    }

    (void)WriteFileStr(outputDir / "cooked_assets" / "cook_manifest.txt", cookManifest);
    pak.AddTextEntry("cook_manifest.txt", {}, cookManifest);

    report.generatedPakPath = outputDir / "cooked_assets" / "game.aeropak";
    std::string pakErr;
    if (!pak.WriteToFile(report.generatedPakPath, &pakErr)) {
        report.diagnostics.push_back(pakErr);
        return report;
    }
    report.pakEntryCount = pak.EntryCount();

    // Compile all game scripts -> MIR -> Prune Unreachable MIR -> Optimize per preset -> Emit C++17 AOT!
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
    if (preset == AotExportPreset::Debug) {
        optOpts.level = realscript::optimization::Level::None;
        optOpts.preserveDebugInfo = true;
    } else if (preset == AotExportPreset::Profile) {
        optOpts.level = realscript::optimization::Level::Basic;
        optOpts.preserveDebugInfo = true;
    } else {
        optOpts.level = realscript::optimization::Level::Aggressive;
        optOpts.preserveDebugInfo = false;
    }

    realscript::diagnostics::DiagnosticBag optDiag;
    auto optRes = realscript::optimization::Optimizer{}.optimize(std::move(mirModules), optDiag, optOpts);
    if (optDiag.hasErrors()) {
        for (const auto& d : optDiag.items()) report.diagnostics.push_back(d.message);
        return report;
    }

    const std::string safeProgramName = realscript::aot::sanitizeCppIdentifier(std::string(programName));
    realscript::aot::GenerationOptions aotOpts{};
    aotOpts.programName = safeProgramName;
    aotOpts.cppNamespace = "aero_aot_ship";
    aotOpts.trustedRelease = (preset == AotExportPreset::ReleaseAot);
    aotOpts.emitLineDirectives = (preset != AotExportPreset::ReleaseAot);

    realscript::diagnostics::DiagnosticBag aotDiag;
    const auto generated = realscript::aot::CppGenerator{}.generate(optRes.modules, aotDiag, aotOpts);
    if (aotDiag.hasErrors() || generated.source.empty()) {
        for (const auto& d : aotDiag.items()) report.diagnostics.push_back(d.message);
        return report;
    }

    report.generatedHeaderPath = outputDir / "aot" / (safeProgramName + ".hpp");
    report.generatedSourcePath = outputDir / "aot" / (safeProgramName + ".cpp");
    report.generatedManifestPath = outputDir / "aot" / (safeProgramName + ".manifest.json");
    report.aotContentHash = generated.contentHash;

    // Also write `aot/realscript_aot_generated.h` since generated .cpp includes "realscript_aot_generated.h"
    const std::filesystem::path generatedCompatHeader = outputDir / "aot" / "realscript_aot_generated.h";
    if (!WriteFileStr(report.generatedHeaderPath, generated.header) ||
        !WriteFileStr(generatedCompatHeader, generated.header) ||
        !WriteFileStr(report.generatedSourcePath, generated.source) ||
        !WriteFileStr(report.generatedManifestPath, generated.manifest)) {
        report.diagnostics.push_back("Failed to write generated C++17 AOT files to output directory");
        return report;
    }

    // Generate complete buildable zero-RTTI main_ship.cpp + CMakeLists.ship.txt (and CMakeLists.txt for direct `cmake -S`)
    report.generatedMainShipPath = outputDir / "main_ship.cpp";
    report.generatedCmakePath = outputDir / "CMakeLists.ship.txt";
    const std::string shipCmakeText = GenerateShipCmake(safeProgramName, preset);
    if (!WriteFileStr(report.generatedMainShipPath, GenerateShipMainCpp(safeProgramName, entrySceneRelPath, preset)) ||
        !WriteFileStr(report.generatedCmakePath, shipCmakeText) ||
        !WriteFileStr(outputDir / "CMakeLists.txt", shipCmakeText)) {
        report.diagnostics.push_back("Failed to write main_ship.cpp or CMakeLists.ship.txt");
        return report;
    }

    report.succeeded = true;
    return report;
}

ShipBuildReport ProjectAotPackager::BuildShippableExecutable(
    const std::filesystem::path& exportedDir,
    const ShipBuildOptions& options) {
    ShipBuildReport report{};
    std::error_code ec;
    if (!std::filesystem::is_directory(exportedDir, ec)) {
        report.error = "Exported directory does not exist: " + exportedDir.string();
        return report;
    }

    const std::filesystem::path shipCmake = exportedDir / "CMakeLists.ship.txt";
    const std::filesystem::path rootCmake = exportedDir / "CMakeLists.txt";
    if (!std::filesystem::exists(rootCmake, ec)) {
        if (!std::filesystem::exists(shipCmake, ec)) {
            report.error = "Neither CMakeLists.txt nor CMakeLists.ship.txt found in " + exportedDir.string();
            return report;
        }
        std::filesystem::copy_file(shipCmake, rootCmake, std::filesystem::copy_options::overwrite_existing, ec);
    }

    const std::string targetName = ExtractProjectNameFromShipCmake(rootCmake);
    const std::filesystem::path cmakeExe = DetectCmakeExecutable(options.cmakeExecutable);
    const std::filesystem::path buildDir = exportedDir / "ship_build";
    const std::string buildCfg = options.buildConfig.empty() ? "Release" : options.buildConfig;

    std::filesystem::path studioSrc = options.aeroStudioSourceDir;
    if (studioSrc.empty()) {
        studioSrc = std::filesystem::path(AEROSTUDIO_ROOT_DIR);
    }
    std::filesystem::path studioBuild = options.aeroStudioBuildDir;
    if (studioBuild.empty()) {
        studioBuild = studioSrc / "build";
    }

    // 1. Configure standalone /GR- CMake project
    std::vector<std::string> configureArgs = {
        cmakeExe.string(),
        "-S", exportedDir.generic_string(),
        "-B", buildDir.generic_string(),
        "-DAEROSTUDIO_SOURCE_DIR=" + studioSrc.generic_string(),
        "-DAEROSTUDIO_BUILD_DIR=" + studioBuild.generic_string(),
        "-DREALSCRIPT_BUILD_DIR=" + options.realScriptBuildDir.generic_string(),
        "-DREALSCRIPT_GAMEPACK_BUILD_DIR=" + options.realScriptGamePackBuildDir.generic_string(),
        "-DAEROGUI2_BUILD_DIR=" + options.aeroGui2BuildDir.generic_string(),
    };
    std::string cfgLog;
    int cfgExit = -1;
    if (!RunCapturedProcess(exportedDir, configureArgs, cfgLog, cfgExit)) {
        report.buildLog = cfgLog;
        report.error = "Failed to invoke CMake configure: " + cfgLog;
        return report;
    }
    report.buildLog += "=== CONFIGURE ===\n" + cfgLog + "\n";
    report.exitCode = cfgExit;
    if (cfgExit != 0) {
        report.error = "CMake configure failed with exit code " + std::to_string(cfgExit);
        return report;
    }
    report.configureSucceeded = true;

    // 2. Compile & link zero-RTTI executable
    std::vector<std::string> buildArgs = {
        cmakeExe.string(),
        "--build", buildDir.generic_string(),
        "--config", buildCfg,
        "--parallel", "4",
    };
    std::string bldLog;
    int bldExit = -1;
    if (!RunCapturedProcess(exportedDir, buildArgs, bldLog, bldExit)) {
        report.buildLog += bldLog;
        report.error = "Failed to invoke CMake build: " + bldLog;
        return report;
    }
    report.buildLog += "=== BUILD ===\n" + bldLog + "\n";
    report.exitCode = bldExit;
    if (bldExit != 0) {
        report.error = "CMake build failed with exit code " + std::to_string(bldExit);
        return report;
    }
    report.buildSucceeded = true;

    // Locate built executable
#ifdef _WIN32
    const std::string exeSuffix = ".exe";
#else
    const std::string exeSuffix;
#endif
    std::vector<std::filesystem::path> exeCandidates;
    if (!targetName.empty()) {
        exeCandidates.push_back(buildDir / buildCfg / (targetName + exeSuffix));
        exeCandidates.push_back(buildDir / (targetName + exeSuffix));
    }
    for (const auto& cand : exeCandidates) {
        if (std::filesystem::exists(cand, ec)) {
            report.executablePath = cand;
            break;
        }
    }
    if (report.executablePath.empty()) {
        report.error = "Built shippable executable not found in " + buildDir.string();
        return report;
    }

    // 3. Optional standalone smoke execution
    if (options.runSmokeAfterBuild) {
        const int frames = options.smokeFrames > 0 ? options.smokeFrames : 2;
        std::vector<std::string> runArgs = {
            report.executablePath.string(),
            "--frames", std::to_string(frames),
            "--rhi-backend", "software",
        };
        int runExit = -1;
        if (!RunCapturedProcess(exportedDir, runArgs, report.smokeOutput, runExit)) {
            report.error = "Failed to launch built shippable executable";
            return report;
        }
        report.exitCode = runExit;
        report.smokeRunSucceeded = (runExit == 0);
        if (!report.smokeRunSucceeded) {
            report.error = "Shippable executable exited with code " + std::to_string(runExit);
        }
    }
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
