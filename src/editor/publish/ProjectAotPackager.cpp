#include "aero_studio/publish/ProjectAotPackager.hpp"

#include "aero/compiler/MirReachabilityPruner.hpp"
#include "aero_engine/runtime/EngineWorld.hpp"
#include "aero_studio/lang/LanguageWorkbenchBridge.hpp"
#include "realscript/aot_cpp/AotCpp.h"
#include "realscript/compiler/Compilation.h"
#include "realscript/compiler/StandardMacros.h"
#include "realscript/optimization/Optimizer.h"

#include <cstring>
#include <fstream>
#include <queue>
#include <set>
#include <sstream>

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
      << "#include \"aero_engine/runtime/EngineWorld.hpp\"\n"
      << "#include \"aero_engine/world/SceneDocument.hpp\"\n"
      << "#include \"realscript/aot_cpp/AotRuntime.h\"\n"
      << "#include \"realscript/game/GameBindings.h\"\n\n"
      << "#include <cstdint>\n"
      << "#include <cstdio>\n"
      << "#include <cstdlib>\n"
      << "#include <cstring>\n"
      << "#include <filesystem>\n"
      << "#include <fstream>\n"
      << "#include <string>\n"
      << "#include <string_view>\n"
      << "#include <vector>\n\n"
      << "namespace {\n\n"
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
      << "bool LoadTextFromAeroPak(const std::filesystem::path& pakPath, std::string_view targetPath, std::string& outText) {\n"
      << "    std::ifstream in(pakPath, std::ios::binary | std::ios::ate);\n"
      << "    if (!in.is_open()) return false;\n"
      << "    const auto sz = in.tellg();\n"
      << "    if (sz < 32) return false;\n"
      << "    std::vector<std::uint8_t> buf(static_cast<std::size_t>(sz));\n"
      << "    in.seekg(0, std::ios::beg);\n"
      << "    in.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(buf.size()));\n"
      << "    std::size_t off = 0;\n"
      << "    std::uint32_t magic = 0, ver = 0, count = 0, flags = 0;\n"
      << "    std::uint64_t indexOff = 0, totalSz = 0;\n"
      << "    if (!ReadU32(buf, off, magic) || !ReadU32(buf, off, ver) || !ReadU32(buf, off, count) ||\n"
      << "        !ReadU32(buf, off, flags) || !ReadU64(buf, off, indexOff) || !ReadU64(buf, off, totalSz)) return false;\n"
      << "    if (magic != 0x4B415041u || ver != 1u || indexOff > buf.size()) return false;\n"
      << "    off = static_cast<std::size_t>(indexOff);\n"
      << "    for (std::uint32_t i = 0; i < count; ++i) {\n"
      << "        std::uint64_t gh = 0, gl = 0, dOff = 0, dSz = 0, hash = 0;\n"
      << "        std::uint32_t pLen = 0;\n"
      << "        if (!ReadU64(buf, off, gh) || !ReadU64(buf, off, gl) || !ReadU64(buf, off, dOff) ||\n"
      << "            !ReadU64(buf, off, dSz) || !ReadU64(buf, off, hash) || !ReadU32(buf, off, pLen)) return false;\n"
      << "        if (off + pLen > buf.size()) return false;\n"
      << "        const std::string_view p(reinterpret_cast<const char*>(buf.data() + off), pLen);\n"
      << "        off += pLen;\n"
      << "        if (p == targetPath && dOff + dSz <= buf.size()) {\n"
      << "            outText.assign(reinterpret_cast<const char*>(buf.data() + dOff), static_cast<std::size_t>(dSz));\n"
      << "            return true;\n"
      << "        }\n"
      << "    }\n"
      << "    return false;\n"
      << "}\n\n"
      << "} // namespace\n\n"
      << "int main(int argc, char** argv) {\n"
      << "    int frameLimit = 1;\n"
      << "    for (int i = 1; i + 1 < argc; ++i) {\n"
      << "        if (std::string_view(argv[i]) == \"--frames\") {\n"
      << "            frameLimit = std::atoi(argv[i + 1]);\n"
      << "            if (frameLimit < 1) frameLimit = 1;\n"
      << "        }\n"
      << "    }\n\n"
      << "    // 1. Bind native C++17 AOT script program (zero compiler/JIT/RTTI footprint)\n"
      << "    const auto& descriptor = aero_aot_ship::" << safeProgramName << "Program();\n"
      << "    if (descriptor.abiMajor != realscript::aot::RuntimeAbiMajor) {\n"
      << "        std::fprintf(stderr, \"AOT Runtime ABI mismatch\\n\");\n"
      << "        return 2;\n"
      << "    }\n\n"
      << "    realscript::game::GameApi api;\n"
      << "    aero_engine::RegisterEngineScriptBindings(api);\n"
      << "    realscript::aot::Program aotProgram(descriptor);\n"
      << "    aotProgram.setBindings(api.bindings());\n"
      << "    aotProgram.setHeap(api.heap());\n\n"
      << "    // 2. Load entry scene from cooked_assets/game.aeropak (or loose fallback)\n"
      << "    const std::string entryScenePath = \"" << entrySceneRelPath << "\";\n"
      << "    aero_engine::SceneDocument entryDoc;\n"
      << "    std::string sceneText;\n"
      << "    const std::filesystem::path pakPath = std::filesystem::path(\"cooked_assets\") / \"game.aeropak\";\n"
      << "    if (LoadTextFromAeroPak(pakPath, entryScenePath, sceneText)) {\n"
      << "        std::string parseErr;\n"
      << "        if (!entryDoc.ParseFromText(sceneText, &parseErr)) {\n"
      << "            std::fprintf(stderr, \"Scene parse error: %s\\n\", parseErr.c_str());\n"
      << "            return 3;\n"
      << "        }\n"
      << "    } else if (!entryScenePath.empty()) {\n"
      << "        const auto loosePath = std::filesystem::path(\"cooked_assets\") / entryScenePath;\n"
      << "        if (std::filesystem::exists(loosePath)) {\n"
      << "            (void)entryDoc.LoadFromFile(loosePath, nullptr);\n"
      << "        }\n"
      << "    }\n\n"
      << "    std::printf(\"[AeroShip] Booted %s (ABI %u.%u, %u AOT functions, %zu entities, preset=%s)\\n\",\n"
      << "        descriptor.name ? descriptor.name : \"" << safeProgramName << "\",\n"
      << "        descriptor.abiMajor, descriptor.abiMinor, descriptor.functionCount,\n"
      << "        entryDoc.Entities().size(), \"" << PresetName(preset) << "\");\n"
      << "    for (int frame = 0; frame < frameLimit; ++frame) {\n"
      << "        (void)frame;\n"
      << "    }\n"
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
       << "    add_library(AeroStudio::Engine STATIC IMPORTED)\n"
       << "    set_target_properties(AeroStudio::Engine PROPERTIES\n"
       << "        INTERFACE_INCLUDE_DIRECTORIES \"${AEROSTUDIO_SOURCE_DIR}/include\"\n"
       << "        INTERFACE_LINK_LIBRARIES \"RealScript::GameRuntime;AeroGUI::aerogui_host\"\n"
       << "        IMPORTED_LOCATION_RELEASE \"${AEROSTUDIO_BUILD_DIR}/Release/aero_engine.lib\"\n"
       << "        IMPORTED_LOCATION_DEBUG \"${AEROSTUDIO_BUILD_DIR}/Debug/aero_engine.lib\"\n"
       << "        IMPORTED_LOCATION \"${AEROSTUDIO_BUILD_DIR}/Release/aero_engine.lib\"\n"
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
       << "    target_compile_options(" << safeProgramName << " PRIVATE /GR- /utf-8 /W4 /wd4100 /wd4324 /wd4458 /permissive-";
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
       << "endif()\n";
    return cm.str();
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

    // Generate complete buildable zero-RTTI main_ship.cpp + CMakeLists.ship.txt
    report.generatedMainShipPath = outputDir / "main_ship.cpp";
    report.generatedCmakePath = outputDir / "CMakeLists.ship.txt";
    if (!WriteFileStr(report.generatedMainShipPath, GenerateShipMainCpp(safeProgramName, entrySceneRelPath, preset)) ||
        !WriteFileStr(report.generatedCmakePath, GenerateShipCmake(safeProgramName, preset))) {
        report.diagnostics.push_back("Failed to write main_ship.cpp or CMakeLists.ship.txt");
        return report;
    }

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
