#include "aero_studio/editors/SpriteSheetSlicer.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace aero_studio {

namespace {

[[nodiscard]] std::string_view TrimSv(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
        s.remove_prefix(1u);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
        s.remove_suffix(1u);
    }
    return s;
}

[[nodiscard]] std::string ExtractQuoted(std::string_view line, std::string_view key) {
    const std::string pat = std::string(key) + "=\"";
    const std::size_t p = line.find(pat);
    if (p == std::string_view::npos) return {};
    const std::size_t s = p + pat.size();
    const std::size_t e = line.find('"', s);
    return e == std::string_view::npos ? std::string{} : std::string(line.substr(s, e - s));
}

[[nodiscard]] int ExtractInt(std::string_view line, std::string_view key, int defVal) noexcept {
    const std::string pat = std::string(key) + "=";
    const std::size_t p = line.find(pat);
    if (p == std::string_view::npos) return defVal;
    std::string_view rest = line.substr(p + pat.size());
    const std::size_t sp = rest.find(' ');
    if (sp != std::string_view::npos) rest = rest.substr(0u, sp);
    const std::string tmp(rest);
    char* endPtr = nullptr;
    const long v = std::strtol(tmp.c_str(), &endPtr, 10);
    return endPtr != tmp.c_str() ? static_cast<int>(v) : defVal;
}

[[nodiscard]] bool ExtractTuple4Floats(std::string_view line, std::string_view key, float (&out)[4]) noexcept {
    const std::string pat = std::string(key) + "=";
    const std::size_t p = line.find(pat);
    if (p == std::string_view::npos) return false;
    std::string_view rest = line.substr(p + pat.size());
    const std::size_t sp = rest.find(' ');
    if (sp != std::string_view::npos) rest = rest.substr(0u, sp);

    int idx = 0;
    std::size_t pos = 0u;
    while (pos <= rest.size() && idx < 4) {
        const std::size_t cm = rest.find(',', pos);
        const std::string part(cm == std::string_view::npos ? rest.substr(pos) : rest.substr(pos, cm - pos));
        char* endPtr = nullptr;
        const float v = std::strtof(part.c_str(), &endPtr);
        if (endPtr == part.c_str()) return false;
        out[idx++] = v;
        if (cm == std::string_view::npos) break;
        pos = cm + 1u;
    }
    return idx == 4;
}

[[nodiscard]] bool ExtractTuple4Ints(std::string_view line, std::string_view key, int (&out)[4]) noexcept {
    const std::string pat = std::string(key) + "=";
    const std::size_t p = line.find(pat);
    if (p == std::string_view::npos) return false;
    std::string_view rest = line.substr(p + pat.size());
    const std::size_t sp = rest.find(' ');
    if (sp != std::string_view::npos) rest = rest.substr(0u, sp);

    int idx = 0;
    std::size_t pos = 0u;
    while (pos <= rest.size() && idx < 4) {
        const std::size_t cm = rest.find(',', pos);
        const std::string part(cm == std::string_view::npos ? rest.substr(pos) : rest.substr(pos, cm - pos));
        char* endPtr = nullptr;
        const long v = std::strtol(part.c_str(), &endPtr, 10);
        if (endPtr == part.c_str()) return false;
        out[idx++] = static_cast<int>(v);
        if (cm == std::string_view::npos) break;
        pos = cm + 1u;
    }
    return idx == 4;
}

} // namespace

std::vector<SpriteSliceRect> SpriteSheetSlicer::SliceGrid(
    int texW,
    int texH,
    int cols,
    int rows,
    int padding,
    int margin,
    std::string_view namePrefix) {
    std::vector<SpriteSliceRect> slices;
    if (texW <= 0 || texH <= 0 || cols <= 0 || rows <= 0 || padding < 0 || margin < 0) return slices;
    const int usableW = texW - 2 * margin - (cols - 1) * padding;
    const int usableH = texH - 2 * margin - (rows - 1) * padding;
    if (usableW <= 0 || usableH <= 0) return slices;
    const int cellW = usableW / cols;
    const int cellH = usableH / rows;
    if (cellW <= 0 || cellH <= 0) return slices;

    const float invW = 1.0f / static_cast<float>(texW);
    const float invH = 1.0f / static_cast<float>(texH);
    slices.reserve(static_cast<std::size_t>(cols * rows));
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            SpriteSliceRect rect{};
            rect.name = std::string(namePrefix) + std::to_string(r) + "_" + std::to_string(c);
            rect.pxX = margin + c * (cellW + padding);
            rect.pxY = margin + r * (cellH + padding);
            rect.pxW = cellW;
            rect.pxH = cellH;
            rect.u0 = static_cast<float>(rect.pxX) * invW;
            rect.v0 = static_cast<float>(rect.pxY) * invH;
            rect.u1 = static_cast<float>(rect.pxX + rect.pxW) * invW;
            rect.v1 = static_cast<float>(rect.pxY + rect.pxH) * invH;
            slices.push_back(std::move(rect));
        }
    }
    return slices;
}

std::vector<SpriteSliceRect> SpriteSheetSlicer::SliceNinePatch(
    int texW,
    int texH,
    int left,
    int right,
    int top,
    int bottom,
    std::string_view namePrefix) {
    std::vector<SpriteSliceRect> slices;
    if (texW <= 0 || texH <= 0 || left < 0 || right < 0 || top < 0 || bottom < 0) return slices;
    if (left + right > texW || top + bottom > texH) return slices;

    const int xs[4] = {0, left, texW - right, texW};
    const int ys[4] = {0, top, texH - bottom, texH};
    static constexpr const char* kRegionNames[3][3] = {
        {"top_left", "top_center", "top_right"},
        {"middle_left", "center", "middle_right"},
        {"bottom_left", "bottom_center", "bottom_right"},
    };
    const float invW = 1.0f / static_cast<float>(texW);
    const float invH = 1.0f / static_cast<float>(texH);
    slices.reserve(9u);
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            SpriteSliceRect rect{};
            rect.name = std::string(namePrefix) + kRegionNames[r][c];
            rect.pxX = xs[c];
            rect.pxY = ys[r];
            rect.pxW = xs[c + 1] - xs[c];
            rect.pxH = ys[r + 1] - ys[r];
            rect.u0 = static_cast<float>(rect.pxX) * invW;
            rect.v0 = static_cast<float>(rect.pxY) * invH;
            rect.u1 = static_cast<float>(rect.pxX + rect.pxW) * invW;
            rect.v1 = static_cast<float>(rect.pxY + rect.pxH) * invH;
            slices.push_back(std::move(rect));
        }
    }
    return slices;
}

std::string SpriteSheetSlicer::SerializeSlicesToText(
    const std::vector<SpriteSliceRect>& slices,
    int texW,
    int texH) {
    std::string out = "@aero-spritesheet version=1 tex_w=" + std::to_string(texW) +
                      " tex_h=" + std::to_string(texH) + "\n";
    for (const auto& s : slices) {
        char buf[256];
        std::snprintf(buf, sizeof(buf), "px=%d,%d,%d,%d uv=%.6f,%.6f,%.6f,%.6f\n",
                      s.pxX, s.pxY, s.pxW, s.pxH, s.u0, s.v0, s.u1, s.v1);
        out += "slice name=\"" + s.name + "\" " + buf;
    }
    return out;
}

bool SpriteSheetSlicer::ParseSlicesFromText(
    std::string_view text,
    std::vector<SpriteSliceRect>& outSlices,
    int* outTexW,
    int* outTexH) {
    outSlices.clear();
    bool sawHeader = false;
    int parsedW = 0, parsedH = 0;
    std::size_t pos = 0u;
    while (pos <= text.size()) {
        const std::size_t nl = text.find('\n', pos);
        std::string_view line = (nl == std::string_view::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
        pos = (nl == std::string_view::npos) ? text.size() + 1u : nl + 1u;
        line = TrimSv(line);
        if (line.empty() || line.front() == '#') continue;
        if (line.rfind("@aero-spritesheet", 0) == 0) {
            sawHeader = true;
            parsedW = ExtractInt(line, "tex_w", 0);
            parsedH = ExtractInt(line, "tex_h", 0);
        } else if (line.rfind("slice ", 0) == 0) {
            SpriteSliceRect rect{};
            rect.name = ExtractQuoted(line, "name");
            int px[4]{};
            float uv[4]{};
            if (!ExtractTuple4Ints(line, "px", px) || !ExtractTuple4Floats(line, "uv", uv)) return false;
            rect.pxX = px[0]; rect.pxY = px[1]; rect.pxW = px[2]; rect.pxH = px[3];
            rect.u0 = uv[0]; rect.v0 = uv[1]; rect.u1 = uv[2]; rect.v1 = uv[3];
            if (!rect.name.empty()) outSlices.push_back(std::move(rect));
        }
    }
    if (!sawHeader) return false;
    if (outTexW) *outTexW = parsedW;
    if (outTexH) *outTexH = parsedH;
    return true;
}

bool SpriteSheetSlicer::SaveImportSidecar(
    const std::filesystem::path& importFilePath,
    const std::vector<SpriteSliceRect>& slices,
    int texW,
    int texH,
    std::string* outError) {
    if (importFilePath.empty()) {
        if (outError) *outError = "Import sidecar path cannot be empty";
        return false;
    }
    TextureImportSettings existing{};
    bool hasExisting = false;
    {
        std::ifstream ifs(importFilePath, std::ios::binary);
        if (ifs.is_open()) {
            std::ostringstream ss;
            ss << ifs.rdbuf();
            if (ParseTextureImportFromText(ss.str(), existing)) {
                hasExisting = !existing.guid.empty() || !existing.importer.empty();
            }
        }
    }
    if (hasExisting) {
        existing.slices = slices;
        if (texW > 0) existing.texW = texW;
        if (texH > 0) existing.texH = texH;
        return SaveTextureImportSidecar(importFilePath, existing, outError);
    }
    std::error_code ec;
    if (importFilePath.has_parent_path()) std::filesystem::create_directories(importFilePath.parent_path(), ec);
    std::ofstream ofs(importFilePath, std::ios::binary | std::ios::trunc);
    if (!ofs) {
        if (outError) *outError = "Failed to open import sidecar for writing";
        return false;
    }
    const std::string text = SerializeSlicesToText(slices, texW, texH);
    ofs.write(text.data(), static_cast<std::streamsize>(text.size()));
    return ofs.good();
}

bool SpriteSheetSlicer::LoadImportSidecar(
    const std::filesystem::path& importFilePath,
    std::vector<SpriteSliceRect>& outSlices,
    int* outTexW,
    int* outTexH,
    std::string* outError) {
    std::ifstream ifs(importFilePath, std::ios::binary);
    if (!ifs) {
        if (outError) *outError = "Failed to open import sidecar";
        return false;
    }
    std::ostringstream ss;
    ss << ifs.rdbuf();
    if (!ParseSlicesFromText(ss.str(), outSlices, outTexW, outTexH)) {
        if (outError) *outError = "Invalid spritesheet import sidecar format";
        return false;
    }
    return true;
}

std::string SpriteSheetSlicer::SerializeTextureImportToText(const TextureImportSettings& settings) {
    std::string out = "@aero-import version=1\n";
    if (!settings.guid.empty()) out += "guid=" + settings.guid + "\n";
    out += "importer=" + (settings.importer.empty() ? std::string("texture2d") : settings.importer) + "\n";
    out += "filter=" + std::string((settings.filter == "nearest" || settings.filter == "Nearest") ? "nearest" : "linear") + "\n";
    out += "wrap=" + std::string((settings.wrap == "clamp" || settings.wrap == "Clamp") ? "clamp" : "repeat") + "\n";
    out += std::string("srgb=") + (settings.srgb ? "true" : "false") + "\n";
    char ppuBuf[64];
    const float ppu = (settings.pixelsPerUnit > 0.0f && std::isfinite(settings.pixelsPerUnit)) ? settings.pixelsPerUnit : 100.0f;
    std::snprintf(ppuBuf, sizeof(ppuBuf), "ppu=%.4f\n", ppu);
    out += ppuBuf;
    if (!settings.slices.empty() || settings.texW > 0 || settings.texH > 0) {
        out += SerializeSlicesToText(settings.slices, settings.texW, settings.texH);
    }
    return out;
}

bool SpriteSheetSlicer::ParseTextureImportFromText(std::string_view text, TextureImportSettings& outSettings) {
    outSettings = TextureImportSettings{};
    bool sawImport = false, sawSprite = false;
    std::size_t pos = 0u;
    while (pos <= text.size()) {
        const std::size_t nl = text.find('\n', pos);
        std::string_view line = (nl == std::string_view::npos) ? text.substr(pos) : text.substr(pos, nl - pos);
        pos = (nl == std::string_view::npos) ? text.size() + 1u : nl + 1u;
        line = TrimSv(line);
        if (line.empty() || line.front() == '#') continue;
        if (line.rfind("@aero-import", 0) == 0) sawImport = true;
        else if (line.rfind("@aero-spritesheet", 0) == 0) {
            sawSprite = true;
            outSettings.texW = ExtractInt(line, "tex_w", 0);
            outSettings.texH = ExtractInt(line, "tex_h", 0);
        } else if (line.rfind("guid=", 0) == 0) outSettings.guid = std::string(TrimSv(line.substr(5u)));
        else if (line.rfind("importer=", 0) == 0) outSettings.importer = std::string(TrimSv(line.substr(9u)));
        else if (line.rfind("filter=", 0) == 0) {
            const auto v = TrimSv(line.substr(7u));
            outSettings.filter = (v == "nearest" || v == "Nearest") ? "nearest" : "linear";
        } else if (line.rfind("wrap=", 0) == 0) {
            const auto v = TrimSv(line.substr(5u));
            outSettings.wrap = (v == "clamp" || v == "Clamp") ? "clamp" : "repeat";
        } else if (line.rfind("srgb=", 0) == 0) {
            const auto v = TrimSv(line.substr(5u));
            outSettings.srgb = (v == "true" || v == "1");
        } else if (line.rfind("ppu=", 0) == 0) {
            const std::string tmp(TrimSv(line.substr(4u)));
            char* ep = nullptr;
            const float f = std::strtof(tmp.c_str(), &ep);
            if (ep != tmp.c_str() && f > 0.0f && std::isfinite(f)) outSettings.pixelsPerUnit = f;
        } else if (line.rfind("slice ", 0) == 0) {
            SpriteSliceRect rect{};
            rect.name = ExtractQuoted(line, "name");
            int px[4]{};
            float uv[4]{};
            if (!ExtractTuple4Ints(line, "px", px) || !ExtractTuple4Floats(line, "uv", uv)) return false;
            rect.pxX = px[0]; rect.pxY = px[1]; rect.pxW = px[2]; rect.pxH = px[3];
            rect.u0 = uv[0]; rect.v0 = uv[1]; rect.u1 = uv[2]; rect.v1 = uv[3];
            if (!rect.name.empty()) outSettings.slices.push_back(std::move(rect));
        }
    }
    return sawImport || sawSprite || !outSettings.guid.empty();
}

bool SpriteSheetSlicer::SaveTextureImportSidecar(
    const std::filesystem::path& importFilePath,
    const TextureImportSettings& settings,
    std::string* outError) {
    if (importFilePath.empty()) {
        if (outError) *outError = "Import sidecar path cannot be empty";
        return false;
    }
    TextureImportSettings merged = settings;
    {
        std::ifstream ifs(importFilePath, std::ios::binary);
        if (ifs.is_open()) {
            std::ostringstream ss;
            ss << ifs.rdbuf();
            TextureImportSettings existing{};
            if (ParseTextureImportFromText(ss.str(), existing)) {
                if (merged.guid.empty() && !existing.guid.empty()) merged.guid = existing.guid;
                if (merged.importer.empty() && !existing.importer.empty()) merged.importer = existing.importer;
            }
        }
    }
    std::error_code ec;
    if (importFilePath.has_parent_path()) std::filesystem::create_directories(importFilePath.parent_path(), ec);
    std::ofstream ofs(importFilePath, std::ios::binary | std::ios::trunc);
    if (!ofs) {
        if (outError) *outError = "Failed to open import sidecar for writing";
        return false;
    }
    const std::string text = SerializeTextureImportToText(merged);
    ofs.write(text.data(), static_cast<std::streamsize>(text.size()));
    return ofs.good();
}

bool SpriteSheetSlicer::LoadTextureImportSidecar(
    const std::filesystem::path& importFilePath,
    TextureImportSettings& outSettings,
    std::string* outError) {
    std::ifstream ifs(importFilePath, std::ios::binary);
    if (!ifs) {
        if (outError) *outError = "Failed to open import sidecar";
        return false;
    }
    std::ostringstream ss;
    ss << ifs.rdbuf();
    if (!ParseTextureImportFromText(ss.str(), outSettings)) {
        if (outError) *outError = "Invalid texture import sidecar format";
        return false;
    }
    return true;
}

} // namespace aero_studio
