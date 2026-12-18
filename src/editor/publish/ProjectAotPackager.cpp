#include "aero_studio/publish/ProjectAotPackager.hpp"

#include "aero/compiler/AeroCompilerV3.hpp"
#include "../editors/XamlProjectComponents.hpp"
#include "aero/compiler/MirReachabilityPruner.hpp"
#include "aero_studio/lang/EngineScriptSdkManifest.hpp"
#include "aero_studio/lang/LanguageWorkbenchBridge.hpp"
#include "aero_studio/project/ProjectManager.hpp"
#include "realscript/aot_cpp/AotCpp.h"
#include "realscript/bytecode/Bytecode.h"
#include "realscript/compiler/Compilation.h"
#include "realscript/compiler/StandardMacros.h"
#include "realscript/optimization/Optimizer.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <queue>
#include <set>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include "aero_engine/assets/OpaqueBc1.hpp"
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

[[nodiscard]] std::string ToUtf8GenericStr(const std::filesystem::path& p) {
    const auto u8 = p.generic_u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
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
    out.close();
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
    out.close();
    return out.good();
}

#ifdef _WIN32
// Require an exact RGBA match to the author's PNG, not just newer timestamps
// or matching dimensions. Only the verified DDS snapshot goes to the archive.
bool MatchesPng(const std::filesystem::path& png, const aero_engine::OpaqueBc1View& view) {
    using Microsoft::WRL::ComPtr;
    struct Apartment {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        ~Apartment() { if (SUCCEEDED(hr)) CoUninitialize(); }
    } com;
    if (FAILED(com.hr) && com.hr != RPC_E_CHANGED_MODE) return false;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> rgba;
    GUID container{};
    UINT w = 0, h = 0;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateDecoderFromFilename(png.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetContainerFormat(&container)) || !IsEqualGUID(container, GUID_ContainerFormatPng) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&w, &h)) || w != view.width || h != view.height ||
        FAILED(factory->CreateFormatConverter(&rgba)) ||
        FAILED(rgba->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
                                nullptr, 0., WICBitmapPaletteTypeCustom))) return false;
    std::vector<std::uint8_t> decoded;
    if (!aero_engine::DecodeOpaqueBc1Rgba8(view, decoded)) return false;
    if (w == 0u || h == 0u || w > 16384u || h > 16384u) return false;
    constexpr UINT rows = 64;
    const std::size_t stride = static_cast<std::size_t>(w) * 4u;
    const std::size_t totalBytes = stride * static_cast<std::size_t>(h);
    if (decoded.size() < totalBytes) return false;
    std::vector<std::uint8_t> strip(stride * static_cast<std::size_t>(rows));
    for (UINT y = 0; y < h; y += rows) {
        const auto n = (std::min)(h - y, rows);
        const std::size_t copyBytes = stride * static_cast<std::size_t>(n);
        const std::size_t byteOffset = stride * static_cast<std::size_t>(y);
        WICRect rect{0, static_cast<INT>(y), static_cast<INT>(w), static_cast<INT>(n)};
        if (FAILED(rgba->CopyPixels(&rect, static_cast<UINT>(stride), static_cast<UINT>(copyBytes), strip.data())) ||
            std::memcmp(strip.data(), decoded.data() + byteOffset, copyBytes) != 0) return false;
    }
    return true;
}
#endif

// The compact target deliberately does not search for sidecars. One explicit
// logical terrain key per build; never substitute arbitrary UI/sprite PNGs.
bool PrepareTerrainBc1(const std::filesystem::path& root, const std::vector<AssetRecord>& reachable,
                       std::string_view key, const std::filesystem::path& cooked, bool stageLoose,
                       std::vector<std::uint8_t>& payload, std::vector<std::string>& diagnostics) {
    if (key.empty()) return true;
    auto fail = [&](std::string why) {
        diagnostics.push_back("D3D11 BC1 " + std::string(key) + ": " + why);
        return false;
    };
#ifndef _WIN32
    (void)root; (void)reachable; (void)cooked; (void)stageLoose; (void)payload;
    return fail("requires the Windows publisher");
#else
    const auto selected = std::find_if(reachable.begin(), reachable.end(), [&](const AssetRecord& a) {
        return a.kind == AssetKind::Texture && a.relativePath == key;
    });
    auto lowerExt = [](const std::filesystem::path& p) {
        std::string s = ToUtf8GenericStr(p.extension());
        for (char& ch : s) {
            if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        }
        return s;
    };
    if (selected == reachable.end() || key.rfind("textures/terrain/", 0) != 0 ||
        lowerExt(selected->absolutePath) != ".png")
        return fail("expected a reachable textures/terrain/*.png key");

    const std::string reference = "prop.TilemapGrid.TilesetPath=\"" + std::string(key) + "\"";
    bool used = false;
    for (const auto& a : reachable) {
        if (a.kind != AssetKind::Scene && a.kind != AssetKind::Xaml && a.kind != AssetKind::RealScript &&
            a.kind != AssetKind::Material && a.kind != AssetKind::TileSet && a.kind != AssetKind::StateGraph &&
            a.kind != AssetKind::Sequencer) continue;
        std::istringstream lines(ReadFileStr(a.absolutePath));
        std::string line;
        while (std::getline(lines, line)) {
            if (line.find(key) == std::string::npos) continue;
            const auto first = line.find_first_not_of(" \t");
            const auto last = line.find_last_not_of(" \t\r");
            if (a.kind != AssetKind::Scene || line.substr(first, last - first + 1) != reference)
                return fail("unsupported non-grid or shared reference in " + a.relativePath);
            used = true;
        }
    }
    if (!used) return fail("not directly referenced by a scene TilemapGrid");

    std::error_code ec;
    const auto canonicalRoot = std::filesystem::canonical(root, ec);
    if (ec) return fail("invalid project root");
    const auto relative = std::filesystem::u8path(key);
    auto dds = relative;
    dds.replace_extension(".dds");
    for (const auto& rel : {relative, dds}) {
        const auto path = std::filesystem::canonical(root / rel, ec);
        if (ec || path.lexically_relative(canonicalRoot) != rel || !std::filesystem::is_regular_file(path, ec))
            return fail("missing or redirected input " + ToUtf8GenericStr(rel));
        // Never silently ship a stale loose copy in a reused Player folder.
        const auto dst = cooked / rel;
        if (std::filesystem::exists(dst, ec) && (!stageLoose || rel == dds))
            return fail("stale loose texture; use a clean output folder");
    }
    const auto src = root / dds;
    const auto bytes = std::filesystem::file_size(src, ec);
    if (ec || bytes < 136u || bytes > 128u + 16384u * 16384u / 2u ||
        !ReadFileBytes(src, payload) || payload.size() != bytes)
        return fail("invalid DDS length or read failure");
    aero_engine::OpaqueBc1View view{};
    if (!aero_engine::ParseOpaqueBc1Dds(payload.data(), payload.size(), view))
        return fail("expected a single-level opaque DXT1 DDS");
    if (!MatchesPng(root / relative, view))
        return fail("PNG dimensions or decoded pixels differ from DDS; regenerate both from the same source");
    if (stageLoose) {
        const auto dst = cooked / relative;
        const auto folder = std::filesystem::canonical(cooked, ec);
        if (ec || std::filesystem::weakly_canonical(dst, ec).lexically_relative(folder) != relative || ec ||
            (std::filesystem::exists(dst, ec) && std::filesystem::hard_link_count(dst, ec) != 1u) ||
            ec || !WriteFileBytes(dst, payload))
            return fail("cannot stage verified texture");
    }
    return true;
#endif
}

// Runtime font discovery is independent of AssetKind: only direct children of the
// project's ui/fonts directory are eligible. Never follow a directory/link into
// other content. Use identical validated bytes for the pak and loose staging.
bool CookProjectFonts(const std::filesystem::path& root, const std::filesystem::path& cooked,
                      AeroPakArchive& pak, std::vector<std::string>& diagnostics,
                      std::string* manifest = nullptr) {
    namespace fs = std::filesystem;
    auto fail = [&](const std::string& s) { diagnostics.push_back("Font cook: " + s); return false; };
    auto lower = [](std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c += 'a' - 'A'; return s; };
    auto link = [](const fs::path& p, std::error_code& ec) {
#ifdef _WIN32
        const auto attrs = GetFileAttributesW(p.c_str());
        if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) return true;
#endif
        return fs::is_symlink(fs::symlink_status(p, ec));
    };
    std::error_code ec;
    const auto dir = root / "ui" / "fonts";
    if (!fs::exists(dir, ec)) return !ec || fail("cannot inspect ui/fonts: " + ec.message());
    if (link(dir.parent_path(), ec) || ec || link(dir, ec) || ec || !fs::is_directory(dir, ec) || ec)
        return fail("ui/fonts must be a real project directory");
    std::vector<fs::path> files;
    size_t scanned = 0;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        if (++scanned > 512) return fail("ui/fonts contains more than 512 entries");
        const auto name = lower(ToUtf8GenericStr(it->path().filename()));
        const auto ext = lower(ToUtf8GenericStr(it->path().extension()));
        const bool ofl = name == "ofl.txt" || (name.size() > 8 && name.compare(name.size()-8, 8, "-ofl.txt") == 0);
        if (ext != ".ttf" && ext != ".otf" && !ofl) continue;
        if (link(it->path(), ec) || ec || !it->is_regular_file(ec) || ec) return fail("not a regular file: " + name);
        files.push_back(it->path());
        if (files.size() > 64) return fail("at most 64 font and license files are supported");
    }
    if (ec) return fail("cannot enumerate ui/fonts: " + ec.message());
    if (files.empty()) return true;
    std::sort(files.begin(), files.end());
    const auto dstDir = cooked / "ui" / "fonts";
    for (const auto& p : {cooked, dstDir.parent_path(), dstDir}) {
        const bool exists = fs::exists(p, ec);
        if (ec || (exists && (link(p, ec) || ec))) return fail("linked or unreadable staging directory");
        fs::create_directories(p, ec);
        if (ec) return fail("cannot create staging directory: " + ec.message());
    }
    std::uintmax_t total = 0;
    std::set<std::string> names;
    for (const auto& file : files) {
        const auto filename = ToUtf8GenericStr(file.filename());
        const auto rel = "ui/fonts/" + filename;
        const bool notice = lower(ToUtf8GenericStr(file.extension())) == ".txt";
        const auto n = fs::file_size(file, ec);
        if (ec || n == 0 || n > (notice ? 128u*1024u : 32u*1024u*1024u) ||
            (total += n) > 128u*1024u*1024u || !names.insert(lower(filename)).second)
            return fail("invalid size, budget, or case-ambiguous name: " + rel);
        std::vector<std::uint8_t> b(static_cast<size_t>(n));
        std::ifstream in(file, std::ios::binary);
        if (!in.read(reinterpret_cast<char*>(b.data()), static_cast<std::streamsize>(n)) ||
            in.peek() != std::char_traits<char>::eof()) return fail("cannot read stable bytes: " + rel);
        if (notice) {
            if (std::find(b.begin(), b.end(), 0) != b.end() ||
                lower(std::string(b.begin(), b.end())).find("sil open font license") == std::string::npos)
                return fail("expected an OFL notice: " + rel);
        } else {
            const bool otf = lower(ToUtf8GenericStr(file.extension())) == ".otf";
            if (b.size() < 12 || (otf ? std::memcmp(b.data(), "OTTO", 4) != 0 :
                (std::memcmp(b.data(), "\0\1\0\0", 4) != 0 && std::memcmp(b.data(), "true", 4) != 0)))
                return fail("invalid sfnt header: " + rel);
            const size_t count = (static_cast<size_t>(b[4]) << 8) | b[5];
            if (!count || count > (b.size()-12)/16) return fail("invalid sfnt table directory: " + rel);
            auto be32 = [&](size_t i) { return (std::uint32_t(b[i]) << 24) | (std::uint32_t(b[i+1]) << 16) |
                                                (std::uint32_t(b[i+2]) << 8) | b[i+3]; };
            for (size_t i=0; i<count; ++i) {
                const auto off = be32(12+16*i+8), len = be32(12+16*i+12);
                if (off > b.size() || len > b.size()-off) return fail("sfnt table outside file: " + rel);
            }
        }
        const auto dst = dstDir / file.filename();
        if (fs::exists(dst, ec) && (link(dst, ec) || ec)) return fail("linked staging file: " + rel);
        if (ec || !WriteFileBytes(dst, b)) return fail("could not stage " + rel);
        const auto guid = realscript::text::AssetGuid::fromAssetPath(rel);
        pak.AddEntry(rel, guid, std::move(b));
        if (manifest) *manifest += guid.toString() + " " + rel + "\n";
    }
    return true;
}

[[nodiscard]] const char* PresetName(AotExportPreset preset) noexcept {
    switch (preset) {
    case AotExportPreset::Debug: return "Debug";
    case AotExportPreset::Profile: return "Profile";
    case AotExportPreset::ReleaseAot: return "ReleaseAot";
    }
    return "ReleaseAot";
}

void RegisterShippableEngineApi(realscript::game::GameApi& api) {
    RegisterEngineScriptSdkStubs(api);
}

void StripHostNativeStubsMir(
    std::vector<realscript::mir::Module>& modules,
    const realscript::game::GameApi& api) {
    const auto nativeModules = api.nativeModules();
    const auto& nativeBindings = api.nativeBindingNames();
    for (auto& module : modules) {
        if (nativeModules.find(module.name) != nativeModules.end()) {
            module.functions.erase(
                std::remove_if(
                    module.functions.begin(),
                    module.functions.end(),
                    [&](const realscript::mir::Function& function) {
                        return nativeBindings.find(
                            module.name + "::" + function.name) != nativeBindings.end();
                    }),
                module.functions.end());
        }
    }
}

realscript::compiler::SourceFile BuildShippableBehaviorSdkSource() {
    return BuildBehaviorSdkSourceFile();
}

[[nodiscard]] std::filesystem::path DiscoverProjectManifestFile(const std::filesystem::path& projectRoot) {
    if (projectRoot.empty()) return {};
    std::error_code ec;
    const std::filesystem::path canonical = projectRoot / "project.aeroproj";
    if (std::filesystem::exists(canonical, ec)) {
        return canonical;
    }
    const std::string stemName = projectRoot.filename().string();
    if (!stemName.empty()) {
        const std::filesystem::path stemCandidate = projectRoot / (stemName + ".aeroproj");
        if (std::filesystem::exists(stemCandidate, ec)) {
            return stemCandidate;
        }
    }
    if (std::filesystem::is_directory(projectRoot, ec)) {
        for (const auto& entry : std::filesystem::directory_iterator(projectRoot, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            std::string ext = entry.path().extension().string();
            for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (ext == ".aeroproj") {
                return entry.path();
            }
        }
    }
    return {};
}

// A configured HUD is part of the game, not an optional editor preview.
// Return its compiler diagnostics to both native and prebuilt publishers.
bool CookStartupHud(const std::filesystem::path& root,
                    const std::filesystem::path& manifest,
                    const std::vector<AssetRecord>& reachable,
                    AeroPakArchive& pak, std::vector<std::string>& diagnostics) {
    if (manifest.empty()) return true;
    ProjectSettings settings{};
    std::string error;
    if (!settings.LoadFromFile(manifest, &error)) {
        diagnostics.insert(diagnostics.begin(), "Cannot read project manifest: " + error);
        return false;
    }
    if (settings.startupXamlPath.empty()) return true;
    const auto rel = std::filesystem::u8path(settings.startupXamlPath);
    bool hasParentTraversal = false;
    for (const auto& part : rel) {
        if (part == "..") {
            hasParentTraversal = true;
            break;
        }
    }
    std::error_code ec;
    const auto candidate = root / rel;
    bool insideRoot = false;
    if (!rel.has_root_path() && !hasParentTraversal && std::filesystem::is_regular_file(candidate, ec)) {
        const auto canonRoot = std::filesystem::weakly_canonical(root, ec);
        const auto canonFile = ec ? std::filesystem::path{} : std::filesystem::weakly_canonical(candidate, ec);
        if (!ec && !canonRoot.empty() && !canonFile.empty()) {
            const auto relCanon = canonFile.lexically_relative(canonRoot);
            insideRoot = !relCanon.empty() && !relCanon.has_root_path() && *relCanon.begin() != "..";
        }
    }
    if (!insideRoot) {
        diagnostics.insert(diagnostics.begin(), "Configured startup HUD not found: " + settings.startupXamlPath);
        return false;
    }
    aero::AeroV3CompileInput in{};
    in.includeStdlib = true;
    in.stdlibRootDir = AEROGUI_STDLIB_DIR;
    // Discover the same SDK extension assemblies as Live Preview (e.g. Aero.UI.Motion).
    in.packageSearchDirs.emplace_back(AEROGUI_PACKAGES_DIR);
    in.xamlPath = NormalizePakPath(ToUtf8GenericStr(rel.lexically_normal()));
    in.xamlContent = ReadFileStr(candidate);
    in.resourceSearchRoot = ToUtf8GenericStr(root);
    auto componentGraph = xaml_components::Collect(root, in.xamlContent);
    if (!componentGraph.diagnostic.empty()) {
        diagnostics.push_back(std::move(componentGraph.diagnostic));
        return false;
    }
    std::set<std::filesystem::path> pairedPaths;
    for (auto& component : componentGraph.components) {
        if (const auto script = xaml_components::ScriptFor(component); !script.empty()) {
            auto code = xaml_components::ReadBounded(script);
            if (!code.empty() && pairedPaths.insert(script).second)
                in.scriptSources.push_back({xaml_components::Utf8(script), std::move(code)});
        }
        in.additionalXamlSources.push_back(std::move(component.xaml));
    }
    // Use the same game/UI classification as the script cook. Code-behind
    // may live under scripts/ as well as ui/ (e.g. the HUD Workbench sample).
    for (const auto& asset : reachable) {
        if (asset.kind != AssetKind::RealScript) continue;
        std::error_code scriptEc;
        const auto full = std::filesystem::canonical(asset.absolutePath, scriptEc);
        if (!scriptEc && pairedPaths.count(full)) continue;
        auto code = ReadFileStr(asset.absolutePath);
        if (code.find("import Aero.UI") != std::string::npos)
            in.scriptSources.push_back({asset.relativePath, std::move(code)});
    }
    aero::AeroCompilerV3 compiler;
    const auto result = compiler.Compile(in);
    if (!result.succeeded || result.programImageBytes.empty()) {
        diagnostics.insert(diagnostics.begin(), "Could not compile startup HUD: " + settings.startupXamlPath +
            (result.diagnostics.empty() ? std::string{} : ": " + result.diagnostics.front()));
        if (result.diagnostics.size() > 1u) {
            diagnostics.insert(diagnostics.end(), result.diagnostics.begin() + 1, result.diagnostics.end());
        }
        return false;
    }
    pak.AddEntry("ui/hud.arbc", realscript::text::AssetGuid::fromAssetPath("ui/hud.arbc"), result.programImageBytes);
    return true;
}

[[nodiscard]] std::string EscapeJsonAndCppString(std::string_view input) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(input.size() + 8u);
    for (unsigned char c : input) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '"':  out += "\\\""; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20u) {
                    out += "\\u00";
                    out.push_back(kHex[(c >> 4u) & 0xFu]);
                    out.push_back(kHex[c & 0xFu]);
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

[[nodiscard]] bool IsSafeRelativeSubpath(std::string_view raw) {
    if (raw.empty() || raw.find('\0') != std::string_view::npos || raw.find(':') != std::string_view::npos) {
        return false;
    }
    const std::filesystem::path p = std::filesystem::u8path(raw.begin(), raw.end());
    if (p.is_absolute() || p.has_root_path()) return false;
    for (const auto& part : p) {
        if (part == "..") return false;
    }
    return true;
}

[[nodiscard]] bool IsSameNormalizedPath(const std::filesystem::path& candidate, const std::filesystem::path& root) {
    if (candidate.empty() || root.empty()) return false;
    std::error_code ec;
    const auto cCand = std::filesystem::weakly_canonical(candidate, ec);
    if (ec) return false;
    const auto cRoot = std::filesystem::weakly_canonical(root, ec);
    if (ec) return false;
    return cCand == cRoot;
}

[[nodiscard]] std::string GenerateShipMainCpp(
    const std::string& safeProgramName,
    const std::string& entrySceneRelPath,
    AotExportPreset preset) {
    const std::string escapedScene = EscapeJsonAndCppString(entrySceneRelPath);
    std::ostringstream s;
    s << "// Auto-generated Zero-RTTI (/GR-) Shippable Game + RealScript AOT Entrypoint\n"
      << "// Export Preset: " << PresetName(preset) << "\n"
      << "#if defined(_CPPRTTI) || defined(__GXX_RTTI)\n"
      << "#error \"Shippable AeroStudio AOT binary MUST be compiled with /GR- or -fno-rtti!\"\n"
      << "#endif\n\n"
      << "#include \"aot/" << safeProgramName << ".hpp\"\n"
      << "#include \"aero_engine/runtime/PlayerMain.hpp\"\n\n"
      << "int main(int argc, char** argv) {\n"
      << "    aero_engine::AeroPlayerConfig cfg{};\n"
      << "    cfg.title = \"" << safeProgramName << "\";\n"
      << "    cfg.presetName = \"" << PresetName(preset) << "\";\n"
      << "    cfg.startupSceneOverride = \"" << escapedScene << "\";\n"
      << "    cfg.aotDescriptor = &aero_aot_ship::" << safeProgramName << "Program();\n"
      << "    return aero_engine::AeroPlayerRun(argc, argv, cfg, nullptr);\n"
      << "}\n";
    return s.str();
}

[[nodiscard]] std::string GenerateShipCmake(
    const std::string& safeProgramName,
    AotExportPreset preset) {
    std::ostringstream cm;
    cm << "# Auto-generated Standalone Zero-RTTI (/GR-) UI + RealScript AOT SDK CMake Recipe\n"
       << "cmake_minimum_required(VERSION 3.20)\n"
       << "project(" << safeProgramName << " LANGUAGES C CXX)\n\n"
       << "set(CMAKE_CXX_STANDARD 17)\n"
       << "set(CMAKE_CXX_STANDARD_REQUIRED ON)\n"
       << "set(CMAKE_CXX_EXTENSIONS OFF)\n\n"
       << "if(MSVC)\n"
       << "    add_link_options(/STACK:8388608)\n"
       << "endif()\n\n"
       << "set(AEROENGINE_BUILD_DIR \"" << AEROSTUDIO_ENGINE_PACKAGE_DIR << "\" CACHE PATH \"Path to AeroEngine build directory\")\n"
       << "set(REALSCRIPT_BUILD_DIR \"" << AEROSTUDIO_RS_PACKAGE_DIR << "\" CACHE PATH \"Path to RealScript build directory\")\n"
       << "set(REALSCRIPT_GAMEPACK_BUILD_DIR \"" << AEROSTUDIO_GP_PACKAGE_DIR << "\" CACHE PATH \"Path to RealScript-GamePack build directory\")\n"
       << "set(AEROGUI2_BUILD_DIR \"" << AEROSTUDIO_GUI_PACKAGE_DIR << "\" CACHE PATH \"Path to AeroGUI2 build directory\")\n\n"
       << "set(RealScript_DIR \"${REALSCRIPT_BUILD_DIR}\")\n"
       << "set(RealScriptGamePack_DIR \"${REALSCRIPT_GAMEPACK_BUILD_DIR}\")\n"
       << "set(AeroGUI2_DIR \"${AEROGUI2_BUILD_DIR}\")\n"
       << "set(AeroEngine_DIR \"${AEROENGINE_BUILD_DIR}\")\n"
       << "find_package(RealScript REQUIRED CONFIG PATHS \"${REALSCRIPT_BUILD_DIR}\" NO_DEFAULT_PATH)\n"
       << "find_package(RealScriptGamePack REQUIRED CONFIG PATHS \"${REALSCRIPT_GAMEPACK_BUILD_DIR}\" NO_DEFAULT_PATH)\n"
       << "find_package(AeroGUI2 REQUIRED CONFIG PATHS \"${AEROGUI2_BUILD_DIR}\" NO_DEFAULT_PATH)\n"
       << "find_package(AeroEngine REQUIRED CONFIG PATHS \"${AEROENGINE_BUILD_DIR}\" NO_DEFAULT_PATH)\n"
       << "add_executable(" << safeProgramName << "\n"
       << "    main_ship.cpp\n"
       << "    aot/" << safeProgramName << ".cpp\n"
       << ")\n"
       << "target_include_directories(" << safeProgramName << " PRIVATE \"${CMAKE_CURRENT_SOURCE_DIR}\" \"${CMAKE_CURRENT_SOURCE_DIR}/aot\")\n"
       << "if(TARGET AeroEngine::PlayerMain)\n"
       << "    target_link_libraries(" << safeProgramName << " PRIVATE AeroEngine::PlayerMain RealScript::AotRuntime)\n"
       << "elseif(TARGET AeroEngine::aero_player_main)\n"
       << "    target_link_libraries(" << safeProgramName << " PRIVATE AeroEngine::aero_player_main RealScript::AotRuntime)\n"
       << "else()\n"
       << "    message(FATAL_ERROR \"The selected AeroEngine package does not export PlayerMain; refusing to build a placeholder game.\")\n"
       << "endif()\n"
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
#ifdef _WIN32
    std::string out;
    out.reserve(arg.size() + 2u);
    out.push_back('"');
    std::size_t backslashes = 0u;
    for (char c : arg) {
        if (c == '\\') {
            ++backslashes;
        } else if (c == '"') {
            out.append(backslashes * 2u + 1u, '\\');
            out.push_back('"');
            backslashes = 0u;
        } else {
            if (backslashes > 0u) {
                out.append(backslashes, '\\');
                backslashes = 0u;
            }
            out.push_back(c);
        }
    }
    if (backslashes > 0u) {
        out.append(backslashes * 2u, '\\');
    }
    out.push_back('"');
    return out;
#else
    std::string out;
    out.reserve(arg.size() + 2u);
    out.push_back('\'');
    for (char c : arg) {
        if (c == '\'') out += "'\\''";
        else out.push_back(c);
    }
    out.push_back('\'');
    return out;
#endif
}

bool RunCapturedProcess(
    const std::filesystem::path& workingDir,
    const std::vector<std::string>& args,
    std::string& outCombinedLog,
    int& outExitCode, [[maybe_unused]] unsigned timeoutMs = 0) {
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
    const ULONGLONG started = GetTickCount64();
    bool timedOut = false;
    for (;;) {
        DWORD available = 0;
        if (!PeekNamedPipe(readPipe, nullptr, 0, nullptr, &available, nullptr)) break;
        if (timeoutMs && GetTickCount64() - started >= timeoutMs) {
            timedOut = true;
            (void)TerminateProcess(pi.hProcess, 124);
            break;
        }
        if (available != 0) {
            if (!ReadFile(readPipe, buf, (std::min)(available, static_cast<DWORD>(sizeof(buf))), &bytesRead, nullptr)) break;
            outCombinedLog.append(buf, bytesRead);
        } else if (WaitForSingleObject(pi.hProcess, 10) == WAIT_OBJECT_0) {
            if (!PeekNamedPipe(readPipe, nullptr, 0, nullptr, &available, nullptr) || !available) break;
        }
    }
    // The process may close its pipes before exiting.
    DWORD waitMs = INFINITE;
    if (timeoutMs) {
        const auto elapsed = GetTickCount64() - started;
        waitMs = elapsed >= timeoutMs ? 0u : static_cast<DWORD>(timeoutMs - elapsed);
    }
    if (WaitForSingleObject(pi.hProcess, waitMs) == WAIT_TIMEOUT) {
        timedOut = true;
        (void)TerminateProcess(pi.hProcess, 124);
    }
    if (timedOut) {
        (void)WaitForSingleObject(pi.hProcess, 1000);
        outCombinedLog += "\n[Studio] Player verification timeout\n";
    }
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

// Only accept records emitted by the actual player. A successful process exit,
// matching counts, or a boot-like message from generated glue is not proof.
bool VerifyPlayerBoot(const std::filesystem::path& exe, const std::string& mode,
                      const std::string& entry, const std::string& count, const std::string& digest,
                      int frames, bool windowed, std::string& allOutput, int& exitCode) {
    frames = std::clamp(frames, 1, 600);
    std::string out;
    const bool launched = RunCapturedProcess(exe.parent_path(),
        {std::filesystem::absolute(exe).string(), windowed ? "--windowed-frames" : "--frames",
         std::to_string(frames)}, out, exitCode, 120000);
    allOutput += out;
    if (!launched || exitCode != 0 || entry.empty() || digest.empty() ||
        out.find("[ScriptError]") != std::string::npos || out.find("[EngineError]") != std::string::npos) return false;
    const auto start = out.find("[AeroShip] Booted ");
    if (start == std::string::npos) return false;
    const auto record = out.substr(start, out.find_first_of("\r\n",start) - start);
    const auto field = [](const std::string& line, const std::string& token) {
        return line.find(token + ",") != std::string::npos || line.find(token + ")") != std::string::npos;
    };
    if (!field(record, ", mode=" + mode) || !field(record, ", entryScene=" + entry) ||
        !field(record, ", pakHash=" + digest) || !field(record, ", pak_entries=" + count) ||
        !field(record, ", frames=" + std::to_string(frames))) return false;
    if (!windowed) return true;
    return field(out, "backend=D3D11") && field(out, "presentCount=" + std::to_string(frames));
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
    constexpr std::uint64_t kMinEntryBytes = 44u;
    if (static_cast<std::uint64_t>(count) > (static_cast<std::uint64_t>(buffer_.size()) - indexOffset) / kMinEntryBytes) {
        if (outError) *outError = ".aeropak entry count exceeds archive bounds";
        return false;
    }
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
    std::size_t* outPrunedCount,
    std::vector<std::string>* diagnostics) const {
    const auto allAssets = assetDb_.AllAssets();
    std::set<realscript::text::AssetGuid> visited;
    std::queue<realscript::text::AssetGuid> q;

    if (entrySceneGuid.valid() && assetDb_.FindByGuid(entrySceneGuid) != nullptr) {
        visited.insert(entrySceneGuid);
        q.push(entrySceneGuid);
    }

    // Scripts, XAML UI views, visual graphs, materials, and animation clips are part of the active project bundle
    // (excluding editor-only plugin packages under plugins/ and editor-only scripts).
    auto isEditorPluginPath = [](std::string rel) -> bool {
        for (char& ch : rel) {
            if (ch == '\\') ch = '/';
        }
        return rel.rfind("plugins/", 0) == 0 || rel.find("/plugins/") != std::string::npos;
    };
    ProjectSettings settings{};
    std::string manifestError;
    const auto manifest = DiscoverProjectManifestFile(assetDb_.ProjectRoot());
    if (!manifest.empty() && !settings.LoadFromFile(manifest, &manifestError)) {
        if (diagnostics) diagnostics->push_back("Cannot read project manifest: " + manifestError);
        return {};
    }
    for (const auto& path : settings.buildRoots) {
        const auto* root = assetDb_.FindByRelativePath(path);
        if (!root || isEditorPluginPath(root->relativePath)) {
            if (diagnostics) diagnostics->push_back("Missing or editor-only build root: " + path);
            return {};
        }
        if (visited.insert(root->guid).second) q.push(root->guid);
    }
    for (const auto& rec : allAssets) {
        if (isEditorPluginPath(rec.relativePath)) {
            continue;
        }
        if (rec.kind == AssetKind::RealScript) {
            const std::string src = ReadFileStr(rec.absolutePath);
            if (src.find("Aero.Editor") != std::string::npos) {
                continue;
            }
        }
        const bool defaultScene = settings.buildRoots.empty() && rec.kind == AssetKind::Scene &&
            rec.relativePath.rfind("scenes/", 0) == 0 && rec.absolutePath.extension() == ".ascene";
        if (defaultScene || rec.kind == AssetKind::RealScript ||
            rec.kind == AssetKind::Xaml ||
            rec.kind == AssetKind::StateGraph ||
            rec.kind == AssetKind::Material ||
            rec.kind == AssetKind::Sequencer ||
            rec.kind == AssetKind::TileSet) {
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
            if (!assetDb_.FindByGuid(dep)) {
                if (diagnostics) diagnostics->push_back("Missing dependency " + dep.toString() +
                    " referenced by " + rec->relativePath);
                return {};
            }
            if (visited.insert(dep).second) q.push(dep);
        }
        // Also scan text-authored scenes, scripts, XAML, materials, and sequencers for direct relative-path references
        // (e.g. prop.Sprite2D.TexturePath="textures/...", prop.Tilemap2D.TilesetPath="...", PlayAudio("audio/..."))
        if (rec->kind == AssetKind::Scene ||
            rec->kind == AssetKind::RealScript ||
            rec->kind == AssetKind::Xaml ||
            rec->kind == AssetKind::Material ||
            rec->kind == AssetKind::Sequencer ||
            rec->kind == AssetKind::StateGraph ||
            rec->kind == AssetKind::TileSet) {
            const std::string text = ReadFileStr(rec->absolutePath);
            if (!text.empty()) {
                for (const auto& cand : allAssets) {
                    if (visited.count(cand.guid) > 0 || isEditorPluginPath(cand.relativePath)) continue;
                    const std::string normCand = NormalizePakPath(cand.relativePath);
                    if (!normCand.empty() && text.find(normCand) != std::string::npos) {
                        if (visited.insert(cand.guid).second) {
                            q.push(cand.guid);
                        }
                    }
                }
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
    AotExportPreset preset,
    std::string_view d3d11Bc1Terrain) {
    AotCookReport report{};
    report.preset = preset;

    std::error_code ec;
    if (IsSameNormalizedPath(outputDir, assetDb_.ProjectRoot())) {
        report.diagnostics.push_back("Select a separate build output folder, not the project source root");
        return report;
    }
    std::filesystem::create_directories(outputDir / "aot", ec);
    // Reserve the generated subtree before publishing source-GUID-preserving
    // assets, even if a later compile fails before the package is finalized.
    if (ec || std::filesystem::equivalent(outputDir, assetDb_.ProjectRoot(), ec)) {
        report.diagnostics.push_back("Select a separate build output folder, not the project source root");
        return report;
    }
    ec.clear();
    std::filesystem::create_directories(outputDir / "cooked_assets", ec);
    if (ec || !WriteFileStr(outputDir / "cooked_assets" / ".aerostudio-cooked", "AeroStudio cooked assets v1\n")) {
        report.diagnostics.push_back("Could not initialize cooked output directory");
        return report;
    }

    if (!entrySceneGuid.valid() || !assetDb_.FindByGuid(entrySceneGuid)) {
        report.diagnostics.push_back("Build entry is missing from the project asset database");
        return report;
    }
    const auto reachable = ComputeReachableAssets(entrySceneGuid, &report.prunedDeadAssetCount, &report.diagnostics);
    if (reachable.empty()) return report;
    report.reachableAssetCount = reachable.size();
    std::vector<std::uint8_t> bc1;
    if (!PrepareTerrainBc1(assetDb_.ProjectRoot(), reachable, d3d11Bc1Terrain, outputDir / "cooked_assets",
                            true, bc1, report.diagnostics)) return report;

    realscript::game::GameApi api;
    RegisterShippableEngineApi(api);
    std::vector<realscript::compiler::SourceFile> sources = api.generatedSources();
    sources.push_back(BuildShippableBehaviorSdkSource());

    std::string entrySceneRelPath;
    if (const auto* entryRec = assetDb_.FindByGuid(entrySceneGuid)) {
        entrySceneRelPath = entryRec->relativePath;
    }

    AeroPakArchive pak;
    std::string cookManifest = "# AeroStudio Cooked Shippable Asset Manifest\n";
    std::string packError;
    if (!CookProjectFonts(assetDb_.ProjectRoot(), outputDir / "cooked_assets", pak, report.diagnostics, &cookManifest)) return report;
    for (const auto& asset : reachable) {
        cookManifest += asset.guid.toString() + " " + asset.relativePath + "\n";

        if (asset.kind == AssetKind::RealScript) {
            const std::string rsCode = ReadFileStr(asset.absolutePath);
            if (rsCode.empty() && (!std::filesystem::is_regular_file(asset.absolutePath, ec) ||
                                   std::filesystem::file_size(asset.absolutePath, ec) != 0u || ec)) {
                report.diagnostics.push_back("Cannot read script " + asset.relativePath);
                return report;
            }
            if (rsCode.find("import Aero.UI") != std::string::npos) {
                const std::filesystem::path dst = outputDir / "cooked_assets" / asset.relativePath;
                if (dst.has_parent_path()) std::filesystem::create_directories(dst.parent_path(), ec);
                if (!std::filesystem::copy_file(asset.absolutePath, dst, std::filesystem::copy_options::overwrite_existing, ec)) {
                    report.diagnostics.push_back("Cannot stage " + ToUtf8GenericStr(asset.absolutePath) + ": " + ec.message());
                    return report;
                }
                if (!pak.AddFile(asset.relativePath, asset.guid, asset.absolutePath, &packError)) {
                    report.diagnostics.push_back(packError);
                    return report;
                }
            } else {
                sources.push_back({asset.relativePath, rsCode});
            }
        } else if (asset.kind == AssetKind::StateGraph) {
            const std::string graphText = ReadFileStr(asset.absolutePath);
            if (graphText.find("domain=\"shader\"") != std::string::npos) {
                ShaderGraphDocument shDoc;
                if (!shDoc.ParseFromText(graphText, &packError)) {
                    report.diagnostics.push_back("Invalid graph " + asset.relativePath + ": " + packError);
                    return report;
                }
                const std::string glslCode = shDoc.EmitGlslFragmentShader();
                const std::string glslRel = asset.relativePath + ".frag.glsl";
                const std::filesystem::path glslOut = outputDir / "cooked_assets" / glslRel;
                if (!WriteFileStr(glslOut, glslCode)) {
                    report.diagnostics.push_back("Cannot stage shader " + glslRel);
                    return report;
                }
                ++report.cookedShadersCount;
                pak.AddTextEntry(glslRel, asset.guid, glslCode);
            } else if (graphText.find("domain=\"bt\"") != std::string::npos) {
                BehaviorTreeDocument btDoc;
                if (!btDoc.ParseFromText(graphText, &packError)) {
                    report.diagnostics.push_back("Invalid graph " + asset.relativePath + ": " + packError);
                    return report;
                }
                sources.push_back({asset.relativePath + ".g.rs", btDoc.EmitRealScriptCode()});
            } else {
                StateGraphDocument fsmDoc;
                if (!fsmDoc.ParseFromText(graphText, &packError)) {
                    report.diagnostics.push_back("Invalid graph " + asset.relativePath + ": " + packError);
                    return report;
                }
                sources.push_back({asset.relativePath + ".g.rs", fsmDoc.EmitRealScriptCode()});
            }
        } else {
            if (asset.relativePath == d3d11Bc1Terrain) {
                pak.AddEntry(asset.relativePath, asset.guid, std::move(bc1));
            } else {
                const std::filesystem::path dst = outputDir / "cooked_assets" / asset.relativePath;
                if (dst.has_parent_path()) std::filesystem::create_directories(dst.parent_path(), ec);
                if (!std::filesystem::copy_file(asset.absolutePath, dst, std::filesystem::copy_options::overwrite_existing, ec)) {
                    report.diagnostics.push_back("Cannot stage " + ToUtf8GenericStr(asset.absolutePath) + ": " + ec.message());
                    return report;
                }
                if (!pak.AddFile(asset.relativePath, asset.guid, asset.absolutePath, &packError)) {
                    report.diagnostics.push_back(packError);
                    return report;
                }
            }

            std::filesystem::path sidecarAbs = asset.absolutePath;
            sidecarAbs += ".import";
            if (std::filesystem::exists(sidecarAbs, ec) && std::filesystem::is_regular_file(sidecarAbs, ec)) {
                const std::string sidecarRel = asset.relativePath + ".import";
                const std::filesystem::path sidecarDst = outputDir / "cooked_assets" / sidecarRel;
                if (sidecarDst.has_parent_path()) std::filesystem::create_directories(sidecarDst.parent_path(), ec);
                if (!std::filesystem::copy_file(sidecarAbs, sidecarDst, std::filesystem::copy_options::overwrite_existing, ec)) {
                    report.diagnostics.push_back("Cannot stage " + ToUtf8GenericStr(sidecarAbs) + ": " + ec.message());
                    return report;
                }
                if (!pak.AddFile(
                    sidecarRel,
                    realscript::text::AssetGuid::fromAssetPath(sidecarRel),
                    sidecarAbs, &packError)) {
                    report.diagnostics.push_back(packError);
                    return report;
                }
                cookManifest += realscript::text::AssetGuid::fromAssetPath(sidecarRel).toString() + " " + sidecarRel + "\n";
            }

            if (asset.kind == AssetKind::MeshGltf) {
                std::string ext = asset.absolutePath.extension().string();
                for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                if (ext == ".gltf") {
                    std::filesystem::path binAbs = asset.absolutePath;
                    binAbs.replace_extension(".bin");
                    if (std::filesystem::exists(binAbs, ec) && std::filesystem::is_regular_file(binAbs, ec)) {
                        std::filesystem::path binRelFs = std::filesystem::path(asset.relativePath);
                        binRelFs.replace_extension(".bin");
                        const std::string binRel = NormalizePakPath(binRelFs.generic_string());
                        const std::filesystem::path binDst = outputDir / "cooked_assets" / binRel;
                        if (binDst.has_parent_path()) std::filesystem::create_directories(binDst.parent_path(), ec);
                        if (!std::filesystem::copy_file(binAbs, binDst, std::filesystem::copy_options::overwrite_existing, ec)) {
                            report.diagnostics.push_back("Cannot stage " + ToUtf8GenericStr(binAbs) + ": " + ec.message());
                            return report;
                        }
                        if (!pak.AddFile(
                            binRel,
                            realscript::text::AssetGuid::fromAssetPath(binRel),
                            binAbs, &packError)) {
                            report.diagnostics.push_back(packError);
                            return report;
                        }
                        cookManifest += realscript::text::AssetGuid::fromAssetPath(binRel).toString() + " " + binRel + "\n";
                    }
                }
            }
        }
    }

    // Also cook project.aeroproj (falling back to <ProjectStem>.aeroproj if project.aeroproj is absent)
    const std::filesystem::path projectManifest = DiscoverProjectManifestFile(assetDb_.ProjectRoot());
    if (!projectManifest.empty() && std::filesystem::exists(projectManifest, ec)) {
        const std::filesystem::path dstProj = outputDir / "cooked_assets" / "project.aeroproj";
        if (!std::filesystem::copy_file(projectManifest, dstProj, std::filesystem::copy_options::overwrite_existing, ec)) {
            report.diagnostics.push_back("Cannot stage " + ToUtf8GenericStr(projectManifest) + ": " + ec.message());
            return report;
        }
        if (!pak.AddFile("project.aeroproj", realscript::text::AssetGuid::fromAssetPath("project.aeroproj"), projectManifest, &packError)) {
            report.diagnostics.push_back(packError);
            return report;
        }
        const std::string origName = projectManifest.filename().string();
        if (!origName.empty() && origName != "project.aeroproj") {
            const std::filesystem::path dstStem = outputDir / "cooked_assets" / origName;
            if (!std::filesystem::copy_file(projectManifest, dstStem, std::filesystem::copy_options::overwrite_existing, ec)) {
                report.diagnostics.push_back("Cannot stage " + ToUtf8GenericStr(projectManifest) + ": " + ec.message());
                return report;
            }
            if (!pak.AddFile(origName, realscript::text::AssetGuid::fromAssetPath(origName), projectManifest, &packError)) {
                report.diagnostics.push_back(packError);
                return report;
            }
        }
    }

    if (!WriteFileStr(outputDir / "cooked_assets" / "cook_manifest.txt", cookManifest)) {
        report.diagnostics.push_back("Could not write cook_manifest.txt");
        return report;
    }
    pak.AddTextEntry("cook_manifest.txt", {}, cookManifest);

    // Compile all game scripts -> MIR -> Prune Unreachable MIR -> Optimize per preset -> Emit Bytecode (.rslb) + C++17 AOT!
    realscript::compiler::CompilationOptions compOpts{};
    compOpts.macroPlugins.push_back(realscript::compiler::createStandardReactiveMacroPlugin());
    realscript::compiler::Compilation compilation(std::move(sources), std::move(compOpts));
    auto buildRes = compilation.build();
    for (const auto& d : buildRes.diagnostics.items()) {
        report.diagnostics.push_back((d.sourceName.empty() ? std::string{} : d.sourceName + "@" + std::to_string(d.span.start) + ": ") + "[" + d.code + "] " + d.message);
    }
    if (buildRes.diagnostics.hasErrors()) {
        return report;
    }

    std::vector<realscript::mir::Module> mirModules = std::move(buildRes.modules);
    // Strip host native stub bodies (__rs_native_*) BEFORE pruning, O1/O2 optimization,
    // bytecode lowering, and AOT C++ emission so runtime BindingRegistry hooks are invoked!
    StripHostNativeStubsMir(mirModules, api);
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

    // Emit precompiled LazyBytecodeBundle (scripts/game.rslb) into game.aeropak so PlayerMain
    // loads ProgramImage + AOT descriptor cleanly with zero runtime compiler!
    {
        realscript::bytecode::Lowerer bcLowerer;
        std::vector<realscript::bytecode::Module> bcModules;
        bcModules.reserve(optRes.modules.size());
        for (const auto& mm : optRes.modules) {
            bcModules.push_back(bcLowerer.lower(mm));
        }
        const std::vector<std::uint8_t> rslbBytes = realscript::bytecode::encodeLazyBytecodeBundle(bcModules);
        pak.AddEntry(
            "scripts/game.rslb",
            realscript::text::AssetGuid::fromAssetPath("scripts/game.rslb"),
            rslbBytes);
    }

    if (!CookStartupHud(assetDb_.ProjectRoot(), projectManifest, reachable, pak, report.diagnostics)) return report;

    report.generatedPakPath = outputDir / "cooked_assets" / "game.aeropak";
    {
        const auto bytes = pak.SerializeToBytes();
        std::ostringstream expected;
        expected << entrySceneRelPath << '\n' << pak.EntryCount() << '\n' << "0x"
                 << std::hex << std::setw(16) << std::setfill('0') << ComputeFnv1a64(bytes.data(), bytes.size()) << '\n';
        if (!WriteFileBytes(report.generatedPakPath, bytes) ||
            !WriteFileStr(outputDir / "ship.verify", expected.str())) {
            report.diagnostics.push_back("Failed to write cooked package or verification contract");
            return report;
        }
    }
    report.pakEntryCount = pak.EntryCount();

    const std::string safeProgramName = realscript::aot::sanitizeCppIdentifier(std::string(programName));
    realscript::aot::GenerationOptions aotOpts{};
    aotOpts.programName = safeProgramName;
    aotOpts.cppNamespace = "aero_aot_ship";
    aotOpts.trustedRelease = (preset == AotExportPreset::ReleaseAot);
    aotOpts.emitMode = (preset == AotExportPreset::ReleaseAot)
        ? realscript::aot::AotEmitMode::TrustedReleaseOnly
        : realscript::aot::AotEmitMode::FullMultiTier;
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

PrebuiltPlayerExportReport ProjectAotPackager::ExportPrebuiltPlayerBundle(
    realscript::text::AssetGuid entrySceneGuid,
    const std::filesystem::path& outputDir,
    const PrebuiltPlayerExportOptions& options) {
    PrebuiltPlayerExportReport report{};
    std::error_code ec;
    // Reserve the generated subtree before publishing source-GUID-preserving
    // assets, even if a later compile fails before the package is finalized.
    if (IsSameNormalizedPath(outputDir, assetDb_.ProjectRoot()) ||
        std::filesystem::equivalent(outputDir, assetDb_.ProjectRoot(), ec)) {
        report.diagnostics.push_back("Select a separate build output folder, not the project source root");
        return report;
    }
    ec.clear();
    std::filesystem::create_directories(outputDir / "cooked_assets", ec);
    if (ec || !WriteFileStr(outputDir / "cooked_assets" / ".aerostudio-cooked", "AeroStudio cooked assets v1\n")) {
        report.diagnostics.push_back("Could not initialize cooked output directory");
        return report;
    }

    // Discover prebuilt aero_player.exe
    std::filesystem::path playerExe = options.prebuiltPlayerExe;
    if (!playerExe.empty() && !std::filesystem::is_regular_file(playerExe, ec)) {
        report.diagnostics.push_back("Explicit prebuilt player not found: " + ToUtf8GenericStr(playerExe));
        return report;
    }
    if (playerExe.empty()) {
        std::vector<std::filesystem::path> candidates;
#ifdef _WIN32
        wchar_t modPathW[1024]{};
        if (GetModuleFileNameW(nullptr, modPathW, 1023) > 0) {
            const std::filesystem::path exeDir = std::filesystem::path(modPathW).parent_path();
            candidates.push_back(exeDir / "aero_player.exe");
            candidates.push_back(exeDir / "bin" / "aero_player.exe");
        }
#endif
        candidates.push_back(std::filesystem::path(AEROSTUDIO_ENGINE_PACKAGE_DIR) / "Release" / "aero_player.exe");
        candidates.push_back(std::filesystem::path(AEROSTUDIO_ENGINE_PACKAGE_DIR) / "aero_player.exe");
        candidates.push_back(std::filesystem::path(AEROSTUDIO_ROOT_DIR) / "bin" / "aero_player.exe");
        for (const auto& c : candidates) {
            if (std::filesystem::exists(c, ec)) {
                playerExe = c;
                break;
            }
        }
    }
    if (playerExe.empty() || !std::filesystem::exists(playerExe, ec)) {
        report.diagnostics.push_back("Prebuilt aero_player.exe template not found");
        return report;
    }

    if (!entrySceneGuid.valid() || !assetDb_.FindByGuid(entrySceneGuid)) {
        report.diagnostics.push_back("Build entry is missing from the project asset database");
        return report;
    }
    const auto reachable = ComputeReachableAssets(entrySceneGuid, nullptr, &report.diagnostics);
    if (reachable.empty()) return report;
    report.reachableAssetCount = reachable.size();
    std::vector<std::uint8_t> bc1;
    if (!PrepareTerrainBc1(assetDb_.ProjectRoot(), reachable, options.d3d11Bc1Terrain, outputDir / "cooked_assets",
                            false, bc1, report.diagnostics)) return report;

    realscript::game::GameApi api;
    RegisterShippableEngineApi(api);
    std::vector<realscript::compiler::SourceFile> sources = api.generatedSources();
    sources.push_back(BuildShippableBehaviorSdkSource());

    AeroPakArchive pak;
    std::string packError;
    if (!CookProjectFonts(assetDb_.ProjectRoot(), outputDir / "cooked_assets", pak, report.diagnostics)) return report;
    for (const auto& asset : reachable) {
        if (asset.kind == AssetKind::RealScript) {
            const std::string rsCode = ReadFileStr(asset.absolutePath);
            if (rsCode.empty() && (!std::filesystem::is_regular_file(asset.absolutePath, ec) ||
                                   std::filesystem::file_size(asset.absolutePath, ec) != 0u || ec)) {
                report.diagnostics.push_back("Cannot read script " + asset.relativePath);
                return report;
            }
            if (rsCode.find("import Aero.UI") != std::string::npos) {
                if (!pak.AddFile(asset.relativePath, asset.guid, asset.absolutePath, &packError)) {
                    report.diagnostics.push_back(packError);
                    return report;
                }
            } else {
                sources.push_back({asset.relativePath, rsCode});
            }
        } else if (asset.kind == AssetKind::StateGraph) {
            const std::string graphText = ReadFileStr(asset.absolutePath);
            if (graphText.find("domain=\"shader\"") != std::string::npos) {
                ShaderGraphDocument shDoc;
                if (!shDoc.ParseFromText(graphText, &packError)) {
                    report.diagnostics.push_back("Invalid graph " + asset.relativePath + ": " + packError);
                    return report;
                }
                pak.AddTextEntry(asset.relativePath + ".frag.glsl", asset.guid, shDoc.EmitGlslFragmentShader());
            } else if (graphText.find("domain=\"bt\"") != std::string::npos) {
                BehaviorTreeDocument btDoc;
                if (!btDoc.ParseFromText(graphText, &packError)) {
                    report.diagnostics.push_back("Invalid graph " + asset.relativePath + ": " + packError);
                    return report;
                }
                sources.push_back({asset.relativePath + ".g.rs", btDoc.EmitRealScriptCode()});
            } else {
                StateGraphDocument fsmDoc;
                if (!fsmDoc.ParseFromText(graphText, &packError)) {
                    report.diagnostics.push_back("Invalid graph " + asset.relativePath + ": " + packError);
                    return report;
                }
                sources.push_back({asset.relativePath + ".g.rs", fsmDoc.EmitRealScriptCode()});
            }
        } else {
            if (asset.relativePath == options.d3d11Bc1Terrain) {
                pak.AddEntry(asset.relativePath, asset.guid, std::move(bc1));
            } else {
                if (!pak.AddFile(asset.relativePath, asset.guid, asset.absolutePath, &packError)) {
                    report.diagnostics.push_back(packError);
                    return report;
                }
            }

            std::filesystem::path sidecarAbs = asset.absolutePath;
            sidecarAbs += ".import";
            if (std::filesystem::exists(sidecarAbs, ec) && std::filesystem::is_regular_file(sidecarAbs, ec)) {
                const std::string sidecarRel = asset.relativePath + ".import";
                if (!pak.AddFile(
                    sidecarRel,
                    realscript::text::AssetGuid::fromAssetPath(sidecarRel),
                    sidecarAbs, &packError)) {
                    report.diagnostics.push_back(packError);
                    return report;
                }
            }

            if (asset.kind == AssetKind::MeshGltf) {
                std::string ext = asset.absolutePath.extension().string();
                for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                if (ext == ".gltf") {
                    std::filesystem::path binAbs = asset.absolutePath;
                    binAbs.replace_extension(".bin");
                    if (std::filesystem::exists(binAbs, ec) && std::filesystem::is_regular_file(binAbs, ec)) {
                        std::filesystem::path binRelFs = std::filesystem::path(asset.relativePath);
                        binRelFs.replace_extension(".bin");
                        const std::string binRel = NormalizePakPath(binRelFs.generic_string());
                        if (!pak.AddFile(
                            binRel,
                            realscript::text::AssetGuid::fromAssetPath(binRel),
                            binAbs, &packError)) {
                            report.diagnostics.push_back(packError);
                            return report;
                        }
                    }
                }
            }
        }
    }

    const std::filesystem::path projectManifest = DiscoverProjectManifestFile(assetDb_.ProjectRoot());
    if (!projectManifest.empty() && std::filesystem::exists(projectManifest, ec)) {
        if (!pak.AddFile("project.aeroproj", realscript::text::AssetGuid::fromAssetPath("project.aeroproj"), projectManifest, &packError)) {
            report.diagnostics.push_back(packError);
            return report;
        }
        const std::string origName = projectManifest.filename().string();
        if (!origName.empty() && origName != "project.aeroproj") {
            if (!pak.AddFile(origName, realscript::text::AssetGuid::fromAssetPath(origName), projectManifest, &packError)) {
                report.diagnostics.push_back(packError);
                return report;
            }
        }
    }

    realscript::compiler::CompilationOptions compOpts{};
    compOpts.macroPlugins.push_back(realscript::compiler::createStandardReactiveMacroPlugin());
    realscript::compiler::Compilation compilation(std::move(sources), std::move(compOpts));
    auto buildRes = compilation.build();
    for (const auto& d : buildRes.diagnostics.items()) {
        report.diagnostics.push_back((d.sourceName.empty() ? std::string{} : d.sourceName + "@" + std::to_string(d.span.start) + ": ") + "[" + d.code + "] " + d.message);
    }
    if (buildRes.diagnostics.hasErrors()) {
        return report;
    }

    std::vector<realscript::mir::Module> mirModules = std::move(buildRes.modules);
    StripHostNativeStubsMir(mirModules, api);
    (void)aero::PruneUnreachableStdlibMir(mirModules, nullptr);

    realscript::optimization::Options optOpts{};
    optOpts.level = realscript::optimization::Level::Aggressive;
    optOpts.preserveDebugInfo = false;
    realscript::diagnostics::DiagnosticBag optDiag;
    auto optRes = realscript::optimization::Optimizer{}.optimize(std::move(mirModules), optDiag, optOpts);
    if (optDiag.hasErrors()) {
        for (const auto& d : optDiag.items()) report.diagnostics.push_back(d.message);
        return report;
    }

    realscript::bytecode::Lowerer bcLowerer;
    std::vector<realscript::bytecode::Module> bcModules;
    bcModules.reserve(optRes.modules.size());
    for (const auto& mm : optRes.modules) {
        bcModules.push_back(bcLowerer.lower(mm));
    }
    pak.AddEntry(
        "scripts/game.rslb",
        realscript::text::AssetGuid::fromAssetPath("scripts/game.rslb"),
        realscript::bytecode::encodeLazyBytecodeBundle(bcModules));

    if (!CookStartupHud(assetDb_.ProjectRoot(), projectManifest, reachable, pak, report.diagnostics)) return report;

    const std::vector<std::uint8_t> pakBytes = pak.SerializeToBytes();
    report.pakEntryCount = pak.EntryCount();
    report.pakPath = outputDir / "cooked_assets" / "game.aeropak";
    if (!WriteFileBytes(report.pakPath, pakBytes)) {
        report.diagnostics.push_back("Failed to write game.aeropak");
        return report;
    }

    const std::string safeExeStem = options.executableName.empty() ? "AeroGame" : options.executableName;
    if (safeExeStem == "." || safeExeStem == ".." ||
        safeExeStem.find_first_of("/\\:*?\"<>|\r\n\0") != std::string::npos) {
        report.diagnostics.push_back("Invalid exported executableName: " + safeExeStem);
        return report;
    }
#ifdef _WIN32
    report.executablePath = outputDir / (safeExeStem + ".exe");
#else
    report.executablePath = outputDir / safeExeStem;
#endif

    std::vector<std::uint8_t> exeBytes;
    if (!ReadFileBytes(playerExe, exeBytes)) {
        report.diagnostics.push_back("Failed to read prebuilt aero_player.exe");
        return report;
    }
    if (options.singleFileExecutable) {
        exeBytes.insert(exeBytes.end(), pakBytes.begin(), pakBytes.end());
        AppendU64Le(exeBytes, static_cast<std::uint64_t>(pakBytes.size()));
        AppendU32Le(exeBytes, 0x4C525441u); // "ATRL" trailer magic
    }
    if (!WriteFileBytes(report.executablePath, exeBytes)) {
        report.diagnostics.push_back("Failed to write exported player executable");
        return report;
    }

    // Stage aerogui_stdlib.dll alongside exported executable if present
    std::filesystem::path stdlibDll = options.stdlibDllPath;
    if (stdlibDll.empty() || !std::filesystem::exists(stdlibDll, ec)) {
        const auto nextToPlayer = playerExe.parent_path() / "aerogui_stdlib.dll";
        if (std::filesystem::exists(nextToPlayer, ec)) {
            stdlibDll = nextToPlayer;
        } else if (std::filesystem::exists("C:/Projects/AeroGUI2/build/Release/aerogui_stdlib.dll", ec)) {
            stdlibDll = "C:/Projects/AeroGUI2/build/Release/aerogui_stdlib.dll";
        }
    }
    if (!stdlibDll.empty() && std::filesystem::exists(stdlibDll, ec)) {
        if (!std::filesystem::copy_file(stdlibDll, outputDir / "aerogui_stdlib.dll",
                                         std::filesystem::copy_options::overwrite_existing, ec)) {
            report.diagnostics.push_back("Could not stage aerogui_stdlib.dll: " + ec.message());
            return report;
        }
    }

    if (options.runSmokeAfterExport || options.runWindowedSmoke) {
        std::ostringstream hash;
        hash << "0x" << std::hex << std::setw(16) << std::setfill('0')
             << ComputeFnv1a64(pakBytes.data(), pakBytes.size());
        const auto entry = assetDb_.FindByGuid(entrySceneGuid)->relativePath;
        const auto run = [&](bool windowed) {
            return VerifyPlayerBoot(report.executablePath, "PrebuiltPlayer", entry,
                std::to_string(report.pakEntryCount), hash.str(), options.smokeFrames, windowed,
                report.smokeOutput, report.smokeExitCode);
        };
        report.smokeRunSucceeded = run(false) && (!options.runWindowedSmoke || run(true));
        if (!report.smokeRunSucceeded) {
            report.diagnostics.push_back("Prebuilt player did not verify the requested scene, package, or presentation (exit " +
                std::to_string(report.smokeExitCode) + "): " + report.smokeOutput);
            return report;
        }
    }

    report.succeeded = true;
    return report;
}

ShipBuildReport ProjectAotPackager::BuildShippableExecutable(
    const std::filesystem::path& exportedDir,
    const ShipBuildOptions& requested) {
    auto options = requested;
    if (options.aeroEngineBuildDir.empty()) options.aeroEngineBuildDir = AEROSTUDIO_ENGINE_PACKAGE_DIR;
    if (options.realScriptBuildDir.empty()) options.realScriptBuildDir = AEROSTUDIO_RS_PACKAGE_DIR;
    if (options.realScriptGamePackBuildDir.empty()) options.realScriptGamePackBuildDir = AEROSTUDIO_GP_PACKAGE_DIR;
    if (options.aeroGui2BuildDir.empty()) options.aeroGui2BuildDir = AEROSTUDIO_GUI_PACKAGE_DIR;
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
        if (!std::filesystem::copy_file(shipCmake, rootCmake, std::filesystem::copy_options::overwrite_existing, ec) || ec) {
            report.error = "Failed to copy CMakeLists.ship.txt to CMakeLists.txt: " + ec.message();
            return report;
        }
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

    if (!std::filesystem::is_regular_file(options.aeroEngineBuildDir / "AeroEngineConfig.cmake", ec)) {
        report.error = "Selected AeroEngine package is missing: " + options.aeroEngineBuildDir.string();
        return report;
    }
    std::string entry, count, digest;
    if (options.runSmokeAfterBuild || options.runWindowedSmoke) {
        std::ifstream contract(exportedDir / "ship.verify");
        if (!std::getline(contract, entry) || !std::getline(contract, count) || !std::getline(contract, digest) ||
            entry.empty() || count.empty() || digest.size() != 18) {
            report.error = "Missing or invalid ship.verify; recook this export before verification";
            return report;
        }
    }

    // 1. Configure standalone /GR- CMake project
    std::vector<std::string> configureArgs = {
        cmakeExe.string(),
        "-S", exportedDir.generic_string(),
        "-B", buildDir.generic_string(),
        "-DAEROSTUDIO_SOURCE_DIR=" + studioSrc.generic_string(),
        "-DAEROSTUDIO_BUILD_DIR=" + studioBuild.generic_string(),
        "-DAEROENGINE_BUILD_DIR=" + options.aeroEngineBuildDir.generic_string(),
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

    if (options.runSmokeAfterBuild || options.runWindowedSmoke) {
        const auto run = [&](bool windowed) {
            return VerifyPlayerBoot(report.executablePath, "NativeAOT", entry, count, digest,
                options.smokeFrames, windowed, report.smokeOutput, report.exitCode);
        };
        report.smokeRunSucceeded = run(false) && (!options.runWindowedSmoke || run(true));
        if (!report.smokeRunSucceeded)
            report.error = "Native player did not verify the requested scene, package, or presentation (exit " +
                std::to_string(report.exitCode) + "): " + report.smokeOutput;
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
        capsJson += "\"" + EscapeJsonAndCppString(spec.grantedCapabilities[i]) + "\"";
    }

    std::ostringstream js;
    js << "{\n"
       << "  \"id\": \"" << EscapeJsonAndCppString(spec.modId) << "\",\n"
       << "  \"version\": \"" << EscapeJsonAndCppString(spec.version.toString()) << "\",\n"
       << "  \"entryModule\": \"" << EscapeJsonAndCppString(spec.entryModule) << "\",\n"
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
        if (!IsSafeRelativeSubpath(script.path)) {
            report.error = "Unsafe mod script path: " + script.path;
            return report;
        }
        if (!WriteFileStr(modOutputDir / "scripts" / std::filesystem::u8path(script.path), script.content)) {
            report.error = "Failed to write mod script: " + script.path;
            return report;
        }
        ++report.exportedScriptCount;
    }

    report.succeeded = true;
    return report;
}

} // namespace aero_studio
