#include "aero_studio/bridge/IAssetPreviewProvider.hpp"
#include "aero/render/ImageDecoders.hpp"
#include "realscript/tooling/Json.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

namespace aero_studio::bridge {

namespace {

std::string ToUtf8GenericStr(const std::filesystem::path& p) {
    const auto u8 = p.generic_u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

std::filesystem::path U8PathLocal(std::string_view sv) {
    return std::filesystem::u8path(sv.begin(), sv.end());
}

std::string LowerAscii(std::string_view sv) {
    std::string out(sv);
    for (char& c : out) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

std::string TrimAsciiView(std::string_view sv) {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1u);
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1u);
    if (sv.size() >= 2u && sv.front() == '"' && sv.back() == '"') {
        sv = sv.substr(1u, sv.size() - 2u);
    }
    return std::string(sv);
}

std::string ReadWholeText(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in.is_open()) return {};
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

bool ReadWholeBinary(const std::filesystem::path& p, std::vector<std::uint8_t>& outBytes) {
    outBytes.clear();
    std::ifstream in(p, std::ios::binary | std::ios::ate);
    if (!in.is_open()) return false;
    const std::streamoff sz = in.tellg();
    if (sz <= 0) return false;
    outBytes.resize(static_cast<std::size_t>(sz));
    in.seekg(0, std::ios::beg);
    return static_cast<bool>(in.read(reinterpret_cast<char*>(outBytes.data()), sz));
}

bool DecodeBase64Buffer(std::string_view b64, std::vector<std::uint8_t>& out) {
    out.clear();
    std::uint32_t acc = 0u;
    int bits = -8;
    for (char ch : b64) {
        if (ch == '=') break;
        if (std::isspace(static_cast<unsigned char>(ch))) continue;
        int d = -1;
        if (ch >= 'A' && ch <= 'Z') d = ch - 'A';
        else if (ch >= 'a' && ch <= 'z') d = ch - 'a' + 26;
        else if (ch >= '0' && ch <= '9') d = ch - '0' + 52;
        else if (ch == '+') d = 62;
        else if (ch == '/') d = 63;
        if (d < 0) return false;
        acc = (acc << 6u) | static_cast<std::uint32_t>(d);
        bits += 6;
        if (bits >= 0) {
            out.push_back(static_cast<std::uint8_t>((acc >> static_cast<unsigned>(bits)) & 0xFFu));
            bits -= 8;
        }
    }
    return true;
}

using Mat4Col = std::array<float, 16>;

Mat4Col Mat4Identity() noexcept {
    return {1.0f, 0.0f, 0.0f, 0.0f,
            0.0f, 1.0f, 0.0f, 0.0f,
            0.0f, 0.0f, 1.0f, 0.0f,
            0.0f, 0.0f, 0.0f, 1.0f};
}

Mat4Col Mat4Mul(const Mat4Col& a, const Mat4Col& b) noexcept {
    Mat4Col c{};
    for (std::size_t col = 0u; col < 4u; ++col) {
        for (std::size_t row = 0u; row < 4u; ++row) {
            float sum = 0.0f;
            for (std::size_t k = 0u; k < 4u; ++k) {
                sum += a[k * 4u + row] * b[col * 4u + k];
            }
            c[col * 4u + row] = sum;
        }
    }
    return c;
}

Mat4Col Mat4FromTrs(const float t[3], const float qIn[4], const float s[3]) noexcept {
    float qx = qIn[0], qy = qIn[1], qz = qIn[2], qw = qIn[3];
    const float qLen = std::sqrt(qx * qx + qy * qy + qz * qz + qw * qw);
    if (qLen > 1e-6f) {
        qx /= qLen; qy /= qLen; qz /= qLen; qw /= qLen;
    } else {
        qx = 0.0f; qy = 0.0f; qz = 0.0f; qw = 1.0f;
    }
    const float xx = qx * qx, yy = qy * qy, zz = qz * qz;
    const float xy = qx * qy, xz = qx * qz, yz = qy * qz;
    const float xw = qx * qw, yw = qy * qw, zw = qz * qw;
    Mat4Col m{};
    m[0] = (1.0f - 2.0f * (yy + zz)) * s[0];
    m[1] = (2.0f * (xy + zw)) * s[0];
    m[2] = (2.0f * (xz - yw)) * s[0];
    m[3] = 0.0f;

    m[4] = (2.0f * (xy - zw)) * s[1];
    m[5] = (1.0f - 2.0f * (xx + zz)) * s[1];
    m[6] = (2.0f * (yz + xw)) * s[1];
    m[7] = 0.0f;

    m[8]  = (2.0f * (xz + yw)) * s[2];
    m[9]  = (2.0f * (yz - xw)) * s[2];
    m[10] = (1.0f - 2.0f * (xx + yy)) * s[2];
    m[11] = 0.0f;

    m[12] = t[0];
    m[13] = t[1];
    m[14] = t[2];
    m[15] = 1.0f;
    return m;
}

void TransformPoint3(const Mat4Col& m, float x, float y, float z, float& ox, float& oy, float& oz) noexcept {
    ox = m[0] * x + m[4] * y + m[8] * z + m[12];
    oy = m[1] * x + m[5] * y + m[9] * z + m[13];
    oz = m[2] * x + m[6] * y + m[10] * z + m[14];
}

void TransformNormal3(const Mat4Col& m, float nx, float ny, float nz, float& onx, float& ony, float& onz) noexcept {
    onx = m[0] * nx + m[4] * ny + m[8] * nz;
    ony = m[1] * nx + m[5] * ny + m[9] * nz;
    onz = m[2] * nx + m[6] * ny + m[10] * nz;
    const float len = std::sqrt(onx * onx + ony * ony + onz * onz);
    if (len > 1e-6f) {
        onx /= len; ony /= len; onz /= len;
    } else {
        onx = 0.0f; ony = 1.0f; onz = 0.0f;
    }
}

void SlerpQuat(const float a[4], const float bIn[4], float t, float outQ[4]) noexcept {
    float bx = bIn[0], by = bIn[1], bz = bIn[2], bw = bIn[3];
    float cosHalf = a[0] * bx + a[1] * by + a[2] * bz + a[3] * bw;
    if (cosHalf < 0.0f) {
        bx = -bx; by = -by; bz = -bz; bw = -bw;
        cosHalf = -cosHalf;
    }
    if (cosHalf > 0.9995f) {
        outQ[0] = a[0] + (bx - a[0]) * t;
        outQ[1] = a[1] + (by - a[1]) * t;
        outQ[2] = a[2] + (bz - a[2]) * t;
        outQ[3] = a[3] + (bw - a[3]) * t;
    } else {
        const float halfTheta = std::acos(std::clamp(cosHalf, -1.0f, 1.0f));
        const float sinHalf = std::sqrt(std::max(1.0f - cosHalf * cosHalf, 1e-8f));
        const float ra = std::sin((1.0f - t) * halfTheta) / sinHalf;
        const float rb = std::sin(t * halfTheta) / sinHalf;
        outQ[0] = a[0] * ra + bx * rb;
        outQ[1] = a[1] * ra + by * rb;
        outQ[2] = a[2] * ra + bz * rb;
        outQ[3] = a[3] * ra + bw * rb;
    }
    const float len = std::sqrt(outQ[0] * outQ[0] + outQ[1] * outQ[1] + outQ[2] * outQ[2] + outQ[3] * outQ[3]);
    if (len > 1e-6f) {
        outQ[0] /= len; outQ[1] /= len; outQ[2] /= len; outQ[3] /= len;
    } else {
        outQ[0] = 0.0f; outQ[1] = 0.0f; outQ[2] = 0.0f; outQ[3] = 1.0f;
    }
}

std::array<float, 4> SampleAnimValue(const GltfPreviewAnimSampler& s, float t, bool isQuat) noexcept {
    if (s.times.empty() || s.values.empty()) {
        return isQuat ? std::array<float, 4>{0.0f, 0.0f, 0.0f, 1.0f}
                      : std::array<float, 4>{0.0f, 0.0f, 0.0f, 0.0f};
    }
    const std::size_t n = std::min(s.times.size(), s.values.size());
    if (n == 1u || t <= s.times.front()) {
        return s.values.front();
    }
    if (t >= s.times[n - 1u]) {
        return s.values[n - 1u];
    }
    auto it = std::upper_bound(s.times.begin(), s.times.begin() + static_cast<std::ptrdiff_t>(n), t);
    std::size_t k1 = static_cast<std::size_t>(std::distance(s.times.begin(), it));
    if (k1 == 0u) k1 = 1u;
    if (k1 >= n) k1 = n - 1u;
    const std::size_t k0 = k1 - 1u;
    if (s.step) {
        return s.values[k0];
    }
    const float dt = std::max(s.times[k1] - s.times[k0], 1e-6f);
    const float u = std::clamp((t - s.times[k0]) / dt, 0.0f, 1.0f);
    const auto& v0 = s.values[k0];
    const auto& v1 = s.values[k1];
    if (isQuat) {
        float q[4]{};
        SlerpQuat(v0.data(), v1.data(), u, q);
        return {q[0], q[1], q[2], q[3]};
    }
    return {
        v0[0] + (v1[0] - v0[0]) * u,
        v0[1] + (v1[1] - v0[1]) * u,
        v0[2] + (v1[2] - v0[2]) * u,
        v0[3] + (v1[3] - v0[3]) * u};
}

Mat4Col ComputePoseNodeWorld(const std::vector<GltfPreviewNode>& nodes, std::size_t idx) noexcept {
    if (idx >= nodes.size()) return Mat4Identity();
    auto localOf = [](const GltfPreviewNode& nd) noexcept -> Mat4Col {
        if (nd.hasMatrix) return nd.matrix;
        return Mat4FromTrs(nd.translation, nd.rotationQuat, nd.scale);
    };
    Mat4Col m = localOf(nodes[idx]);
    int parent = nodes[idx].parentIndex;
    int guard = 0;
    while (parent >= 0 && static_cast<std::size_t>(parent) < nodes.size() && guard++ < 128) {
        m = Mat4Mul(localOf(nodes[static_cast<std::size_t>(parent)]), m);
        parent = nodes[static_cast<std::size_t>(parent)].parentIndex;
    }
    return m;
}

class ImageAssetPreviewProvider final : public IAssetPreviewProvider {
public:
    [[nodiscard]] std::string_view ProviderId() const noexcept override { return "builtin.image"; }

    [[nodiscard]] bool CanHandleExtension(std::string_view ext) const noexcept override {
        return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tga";
    }

    [[nodiscard]] bool InspectAndRenderPreview(
        const std::filesystem::path& absPath,
        std::string_view relativePath,
        AssetPreviewOutput& outPreview,
        std::string* outError) override {
        StudioImageData img{};
        if (!StudioImageLoader::LoadRgbaFromFile(absPath, img, outError)) {
            return false;
        }
        outPreview.summaryTitle = std::string(relativePath);
        outPreview.formatLabel = "RGBA8";
        outPreview.pixelWidth = img.width;
        outPreview.pixelHeight = img.height;
        outPreview.metadataRows = {
            {"Dimensions", std::to_string(img.width) + "x" + std::to_string(img.height)},
            {"Format", "RGBA8"},
            {"Bytes", std::to_string(img.rgba.size())},
        };
        outPreview.previewRgba = std::move(img.rgba);
        return true;
    }
};

class TextDocumentPreviewProvider final : public IAssetPreviewProvider {
public:
    [[nodiscard]] std::string_view ProviderId() const noexcept override { return "builtin.text_doc"; }

    [[nodiscard]] bool CanHandleExtension(std::string_view ext) const noexcept override {
        return ext == ".xaml" || ext == ".rs" || ext == ".cs" || ext == ".agraph" ||
               ext == ".aseq" || ext == ".adata" || ext == ".casset" || ext == ".json" ||
               ext == ".amat" || ext == ".ascene";
    }

    [[nodiscard]] bool InspectAndRenderPreview(
        const std::filesystem::path& absPath,
        std::string_view relativePath,
        AssetPreviewOutput& outPreview,
        std::string* outError) override {
        const std::string text = ReadWholeText(absPath);
        if (text.empty() && !std::filesystem::exists(absPath)) {
            if (outError) *outError = "Asset file does not exist: " + ToUtf8GenericStr(absPath);
            return false;
        }
        std::size_t lineCount = text.empty() ? 0u : 1u;
        for (char c : text) {
            if (c == '\n') ++lineCount;
        }
        outPreview.summaryTitle = std::string(relativePath);
        outPreview.formatLabel = "UTF-8";
        outPreview.pixelWidth = 128u;
        outPreview.pixelHeight = 128u;
        outPreview.metadataRows = {
            {"Path", std::string(relativePath)},
            {"Lines", std::to_string(lineCount)},
            {"Bytes", std::to_string(text.size())},
        };
        outPreview.previewRgba.assign(128u * 128u * 4u, 0u);
        for (std::uint32_t y = 0; y < 128u; ++y) {
            for (std::uint32_t x = 0; x < 128u; ++x) {
                const std::size_t off = (static_cast<std::size_t>(y) * 128u + x) * 4u;
                const bool stripe = (y >= 20u && y <= 108u && (y % 14u) < 4u && x >= 18u && x <= 104u);
                outPreview.previewRgba[off + 0u] = stripe ? 96u : 22u;
                outPreview.previewRgba[off + 1u] = stripe ? 165u : 28u;
                outPreview.previewRgba[off + 2u] = stripe ? 250u : 38u;
                outPreview.previewRgba[off + 3u] = 255u;
            }
        }
        return true;
    }
};

class BinaryMediaPreviewProvider final : public IAssetPreviewProvider {
public:
    [[nodiscard]] std::string_view ProviderId() const noexcept override { return "builtin.media_3d_audio"; }

    [[nodiscard]] bool CanHandleExtension(std::string_view ext) const noexcept override {
        return ext == ".wav" || ext == ".ogg" || ext == ".gltf" || ext == ".glb";
    }

    [[nodiscard]] bool InspectAndRenderPreview(
        const std::filesystem::path& absPath,
        std::string_view relativePath,
        AssetPreviewOutput& outPreview,
        std::string* outError) override {
        std::ifstream in(absPath, std::ios::binary | std::ios::ate);
        if (!in.is_open()) {
            if (outError) *outError = "Cannot open media asset: " + ToUtf8GenericStr(absPath);
            return false;
        }
        const auto fileSize = static_cast<std::size_t>(in.tellg());
        in.seekg(0, std::ios::beg);
        std::vector<std::uint8_t> head(std::min<std::size_t>(fileSize, 4096u), 0u);
        if (!head.empty()) {
            in.read(reinterpret_cast<char*>(head.data()), static_cast<std::streamsize>(head.size()));
        }
        const std::string ext = LowerAscii(ToUtf8GenericStr(absPath.extension()));
        const bool isAudio = (ext == ".wav" || ext == ".ogg");

        outPreview.summaryTitle = std::string(relativePath);
        outPreview.formatLabel = isAudio ? "Audio" : "glTF 2.0";
        outPreview.metadataRows = {
            {"Path", std::string(relativePath)},
            {"Format", outPreview.formatLabel},
            {"Bytes", std::to_string(fileSize)},
        };

        if (!isAudio) {
            GltfPreviewDocument doc{};
            if (GltfPreviewDocument::LoadFromFile(absPath, doc, nullptr)) {
                outPreview.metadataRows.push_back({"Meshes", std::to_string(doc.meshCount)});
                outPreview.metadataRows.push_back({"Nodes", std::to_string(doc.nodeCount)});
                outPreview.metadataRows.push_back({"Materials", std::to_string(doc.materialCount)});
                outPreview.metadataRows.push_back({"Textures", std::to_string(doc.textureCount)});
                outPreview.metadataRows.push_back({"Vertices", std::to_string(doc.vertexCount)});
                outPreview.metadataRows.push_back({"Triangles", std::to_string(doc.triangleCount)});
                outPreview.pixelWidth = 224u;
                outPreview.pixelHeight = 224u;
                const std::string initClip = doc.animNames.empty() ? std::string{} : doc.animNames.front();
                doc.RenderOrbitPreviewRgba(224u, 224u, 32.0f, 22.0f, initClip, 0.0f, outPreview.previewRgba);
                outPreview.gltfDocument = std::move(doc);
                return true;
            }
        }

        outPreview.pixelWidth = 128u;
        outPreview.pixelHeight = 128u;
        if (ext == ".wav" && head.size() >= 28u &&
            head[0] == 'R' && head[1] == 'I' && head[2] == 'F' && head[3] == 'F') {
            const std::uint16_t ch = static_cast<std::uint16_t>(head[22] | (head[23] << 8));
            const std::uint32_t sr = static_cast<std::uint32_t>(
                head[24] | (head[25] << 8) | (head[26] << 16) | (head[27] << 24));
            outPreview.metadataRows.push_back({"Channels", std::to_string(ch)});
            outPreview.metadataRows.push_back({"SampleRate", std::to_string(sr)});
        }

        outPreview.previewRgba.assign(128u * 128u * 4u, 0u);
        for (std::uint32_t y = 0; y < 128u; ++y) {
            for (std::uint32_t x = 0; x < 128u; ++x) {
                const std::size_t off = (static_cast<std::size_t>(y) * 128u + x) * 4u;
                bool accent = false;
                if (isAudio) {
                    const float amp = 28.0f * std::fabs(std::sin(static_cast<float>(x) * 0.18f));
                    accent = std::fabs(static_cast<float>(y) - 64.0f) <= amp;
                } else {
                    const float dx = static_cast<float>(x) - 64.0f;
                    const float dy = static_cast<float>(y) - 64.0f;
                    accent = (dx * dx + dy * dy <= 42.0f * 42.0f);
                }
                outPreview.previewRgba[off + 0u] = accent ? (isAudio ? 56u : 129u) : 18u;
                outPreview.previewRgba[off + 1u] = accent ? (isAudio ? 189u : 140u) : 24u;
                outPreview.previewRgba[off + 2u] = accent ? 248u : 36u;
                outPreview.previewRgba[off + 3u] = 255u;
            }
        }
        return true;
    }
};

} // namespace

float GltfPreviewDocument::LoadImportScale(const std::filesystem::path& gltfAbsPath) noexcept {
    std::filesystem::path imp = gltfAbsPath;
    imp += ".import";
    const std::string text = ReadWholeText(imp);
    if (text.empty()) return 1.0f;
    std::istringstream iss(text);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = LowerAscii(TrimAsciiView(std::string_view(line).substr(0u, eq)));
        if (k == "scale" || k == "import_scale") {
            const std::string v = TrimAsciiView(std::string_view(line).substr(eq + 1u));
            const float f = std::strtof(v.c_str(), nullptr);
            if (std::isfinite(f) && f > 1e-4f) {
                return std::clamp(f, 0.001f, 1000.0f);
            }
        }
    }
    return 1.0f;
}

bool GltfPreviewDocument::SaveImportScale(const std::filesystem::path& gltfAbsPath, float scale) {
    if (!std::isfinite(scale) || scale <= 0.0f) return false;
    const float clamped = std::clamp(scale, 0.001f, 1000.0f);
    std::filesystem::path imp = gltfAbsPath;
    imp += ".import";

    const std::string existing = ReadWholeText(imp);
    std::vector<std::string> preserved;
    if (!existing.empty()) {
        std::istringstream iss(existing);
        std::string line;
        while (std::getline(iss, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            const std::size_t eq = line.find('=');
            if (eq != std::string::npos) {
                const std::string k = LowerAscii(TrimAsciiView(std::string_view(line).substr(0u, eq)));
                if (k == "scale" || k == "import_scale") continue;
            }
            preserved.push_back(line);
        }
    }
    if (preserved.empty()) {
        preserved.push_back("@aero-import version=1");
        preserved.push_back("importer=gltf2_mesh");
    }
    char scBuf[64]{};
    std::snprintf(scBuf, sizeof(scBuf), "scale=%.4f", clamped);
    // Trim redundant trailing zeros after first decimal digit for clean human-readable output (e.g. scale=1.0 or scale=1.5)
    std::string scaleLine(scBuf);
    while (scaleLine.size() > 8u && scaleLine.back() == '0' && scaleLine[scaleLine.size() - 2u] != '.') {
        scaleLine.pop_back();
    }
    preserved.push_back(std::move(scaleLine));

    std::ofstream out(imp, std::ios::binary);
    if (!out.is_open()) return false;
    for (const auto& l : preserved) {
        out << l << "\n";
    }
    return out.good();
}

bool GltfPreviewDocument::LoadFromFile(
    const std::filesystem::path& gltfAbsPath,
    GltfPreviewDocument& outDoc,
    std::string* outError) {
    outDoc = GltfPreviewDocument{};
    outDoc.importScale = LoadImportScale(gltfAbsPath);

    std::vector<std::uint8_t> rawFile;
    if (!ReadWholeBinary(gltfAbsPath, rawFile)) {
        if (outError) *outError = "Failed to open glTF asset: " + ToUtf8GenericStr(gltfAbsPath);
        return false;
    }

    auto readU32Le = [](const std::uint8_t* p) noexcept -> std::uint32_t {
        return static_cast<std::uint32_t>(p[0]) |
               (static_cast<std::uint32_t>(p[1]) << 8u) |
               (static_cast<std::uint32_t>(p[2]) << 16u) |
               (static_cast<std::uint32_t>(p[3]) << 24u);
    };

    const std::string ext = LowerAscii(ToUtf8GenericStr(gltfAbsPath.extension()));
    std::string jsonText;
    std::vector<std::vector<std::uint8_t>> binBuffers;

    if (ext == ".glb" || (rawFile.size() >= 20u && readU32Le(rawFile.data()) == 0x46546C67u)) {
        if (rawFile.size() < 20u || readU32Le(rawFile.data()) != 0x46546C67u) {
            if (outError) *outError = "Invalid GLB header magic";
            return false;
        }
        std::size_t off = 12u;
        while (off + 8u <= rawFile.size()) {
            const std::uint32_t chunkLen = readU32Le(rawFile.data() + off);
            const std::uint32_t chunkType = readU32Le(rawFile.data() + off + 4u);
            off += 8u;
            if (chunkLen > rawFile.size() - off) break;
            if (chunkType == 0x4E4F534Au && jsonText.empty()) {
                jsonText.assign(reinterpret_cast<const char*>(rawFile.data() + off), chunkLen);
                while (!jsonText.empty() && (jsonText.back() == '\0' || jsonText.back() == ' ')) {
                    jsonText.pop_back();
                }
            } else if (chunkType == 0x004E4942u) {
                binBuffers.emplace_back(rawFile.begin() + static_cast<std::ptrdiff_t>(off),
                                        rawFile.begin() + static_cast<std::ptrdiff_t>(off + chunkLen));
            }
            off += chunkLen;
        }
    } else if (ext == ".gltf") {
        jsonText.assign(reinterpret_cast<const char*>(rawFile.data()), rawFile.size());
    } else {
        if (outError) *outError = "Unsupported glTF extension: " + ext;
        return false;
    }

    std::string parseErr;
    const auto parsed = realscript::tooling::Json::parse(jsonText, parseErr);
    if (!parsed.has_value() || !parsed->isObject()) {
        if (outError) *outError = "Failed to parse glTF JSON: " + parseErr;
        return false;
    }
    const auto& root = *parsed;

    // Resolve external / data-URI buffers if needed
    if (const auto* bufs = root.find("buffers"); bufs && bufs->isArray()) {
        const auto& arr = bufs->arrayValue();
        if (binBuffers.size() < arr.size()) {
            binBuffers.resize(arr.size());
        }
        for (std::size_t i = 0u; i < arr.size(); ++i) {
            if (!binBuffers[i].empty() || !arr[i].isObject()) continue;
            const auto* uri = arr[i].find("uri");
            if (!uri || !uri->isString()) continue;
            const std::string& u = uri->stringValue();
            if (u.rfind("data:", 0) == 0) {
                if (const auto b64Pos = u.find(";base64,"); b64Pos != std::string::npos) {
                    (void)DecodeBase64Buffer(std::string_view(u).substr(b64Pos + 8u), binBuffers[i]);
                }
            } else if (!u.empty()) {
                (void)ReadWholeBinary(gltfAbsPath.parent_path() / U8PathLocal(u), binBuffers[i]);
            }
        }
    }

    struct BufViewDesc {
        int buffer = 0;
        std::size_t byteOffset = 0u;
        std::size_t byteLength = 0u;
        std::size_t byteStride = 0u;
    };
    std::vector<BufViewDesc> bufferViews;
    if (const auto* bvs = root.find("bufferViews"); bvs && bvs->isArray()) {
        for (const auto& v : bvs->arrayValue()) {
            BufViewDesc d{};
            if (v.isObject()) {
                if (const auto* b = v.find("buffer"); b && b->isNumber()) d.buffer = static_cast<int>(b->integerValue(0));
                if (const auto* o = v.find("byteOffset"); o && o->isNumber()) d.byteOffset = static_cast<std::size_t>(std::max<std::int64_t>(0, o->integerValue(0)));
                if (const auto* l = v.find("byteLength"); l && l->isNumber()) d.byteLength = static_cast<std::size_t>(std::max<std::int64_t>(0, l->integerValue(0)));
                if (const auto* s = v.find("byteStride"); s && s->isNumber()) d.byteStride = static_cast<std::size_t>(std::max<std::int64_t>(0, s->integerValue(0)));
            }
            bufferViews.push_back(d);
        }
    }

    struct AccessorDesc {
        int bufferView = -1;
        std::size_t byteOffset = 0u;
        int componentType = 5126;
        bool normalized = false;
        std::size_t count = 0u;
        int numComps = 1;
        bool hasMinMax = false;
        float minVals[3]{0.0f, 0.0f, 0.0f};
        float maxVals[3]{0.0f, 0.0f, 0.0f};
    };
    std::vector<AccessorDesc> accessors;
    if (const auto* accs = root.find("accessors"); accs && accs->isArray()) {
        for (const auto& a : accs->arrayValue()) {
            AccessorDesc ad{};
            if (a.isObject()) {
                if (const auto* bv = a.find("bufferView"); bv && bv->isNumber()) ad.bufferView = static_cast<int>(bv->integerValue(-1));
                if (const auto* bo = a.find("byteOffset"); bo && bo->isNumber()) ad.byteOffset = static_cast<std::size_t>(std::max<std::int64_t>(0, bo->integerValue(0)));
                if (const auto* ct = a.find("componentType"); ct && ct->isNumber()) ad.componentType = static_cast<int>(ct->integerValue(5126));
                if (const auto* nm = a.find("normalized"); nm && nm->isBool()) ad.normalized = nm->boolValue();
                if (const auto* cn = a.find("count"); cn && cn->isNumber()) ad.count = static_cast<std::size_t>(std::max<std::int64_t>(0, cn->integerValue(0)));
                if (const auto* tp = a.find("type"); tp && tp->isString()) {
                    const std::string& ts = tp->stringValue();
                    if (ts == "VEC2") ad.numComps = 2;
                    else if (ts == "VEC3") ad.numComps = 3;
                    else if (ts == "VEC4") ad.numComps = 4;
                    else if (ts == "MAT4") ad.numComps = 16;
                    else ad.numComps = 1;
                }
                const auto* mn = a.find("min");
                const auto* mx = a.find("max");
                if (mn && mx && mn->isArray() && mx->isArray() &&
                    mn->arrayValue().size() >= 3u && mx->arrayValue().size() >= 3u) {
                    ad.hasMinMax = true;
                    for (std::size_t k = 0u; k < 3u; ++k) {
                        ad.minVals[k] = static_cast<float>(mn->arrayValue()[k].numberValue(0.0));
                        ad.maxVals[k] = static_cast<float>(mx->arrayValue()[k].numberValue(0.0));
                    }
                }
            }
            accessors.push_back(ad);
        }
    }

    auto compByteSize = [](int ct) noexcept -> std::size_t {
        switch (ct) {
            case 5120: case 5121: return 1u;
            case 5122: case 5123: return 2u;
            case 5125: case 5126: return 4u;
            default: return 0u;
        }
    };

    auto readCompAsFloat = [](const std::uint8_t* ptr, int ct, bool norm) noexcept -> float {
        switch (ct) {
            case 5126: {
                float v = 0.0f;
                std::memcpy(&v, ptr, 4u);
                return std::isfinite(v) ? v : 0.0f;
            }
            case 5125: {
                std::uint32_t v = 0u;
                std::memcpy(&v, ptr, 4u);
                return norm ? static_cast<float>(static_cast<double>(v) / 4294967295.0) : static_cast<float>(v);
            }
            case 5123: {
                std::uint16_t v = 0u;
                std::memcpy(&v, ptr, 2u);
                return norm ? (static_cast<float>(v) / 65535.0f) : static_cast<float>(v);
            }
            case 5122: {
                std::int16_t v = 0;
                std::memcpy(&v, ptr, 2u);
                return norm ? std::max(-1.0f, static_cast<float>(v) / 32767.0f) : static_cast<float>(v);
            }
            case 5121: {
                const std::uint8_t v = *ptr;
                return norm ? (static_cast<float>(v) / 255.0f) : static_cast<float>(v);
            }
            case 5120: {
                const auto v = static_cast<std::int8_t>(*ptr);
                return norm ? std::max(-1.0f, static_cast<float>(v) / 127.0f) : static_cast<float>(v);
            }
            default:
                return 0.0f;
        }
    };

    auto readCompAsU32 = [](const std::uint8_t* ptr, int ct) noexcept -> std::uint32_t {
        switch (ct) {
            case 5125: { std::uint32_t v = 0u; std::memcpy(&v, ptr, 4u); return v; }
            case 5123: { std::uint16_t v = 0u; std::memcpy(&v, ptr, 2u); return v; }
            case 5121: return *ptr;
            case 5122: { std::int16_t v = 0; std::memcpy(&v, ptr, 2u); return v > 0 ? static_cast<std::uint32_t>(v) : 0u; }
            case 5120: { const auto v = static_cast<std::int8_t>(*ptr); return v > 0 ? static_cast<std::uint32_t>(v) : 0u; }
            default: return 0u;
        }
    };

    auto resolveAccessorSlice = [&](int accIdx, const std::uint8_t*& outBase, std::size_t& outStride, AccessorDesc& outAcc) -> bool {
        if (accIdx < 0 || static_cast<std::size_t>(accIdx) >= accessors.size()) return false;
        outAcc = accessors[static_cast<std::size_t>(accIdx)];
        if (outAcc.bufferView < 0 || static_cast<std::size_t>(outAcc.bufferView) >= bufferViews.size() || outAcc.count == 0u) {
            return false;
        }
        const BufViewDesc& bv = bufferViews[static_cast<std::size_t>(outAcc.bufferView)];
        if (bv.buffer < 0 || static_cast<std::size_t>(bv.buffer) >= binBuffers.size()) return false;
        const auto& buf = binBuffers[static_cast<std::size_t>(bv.buffer)];
        const std::size_t elemBytes = compByteSize(outAcc.componentType) * static_cast<std::size_t>(outAcc.numComps);
        if (elemBytes == 0u) return false;
        outStride = bv.byteStride > 0u ? bv.byteStride : elemBytes;
        const std::size_t startOff = bv.byteOffset + outAcc.byteOffset;
        const std::size_t needed = startOff + (outAcc.count - 1u) * outStride + elemBytes;
        if (needed > buf.size()) return false;
        outBase = buf.data() + startOff;
        return true;
    };

    // Materials & Textures
    struct MatColors {
        float base[4]{0.78f, 0.84f, 0.92f, 1.0f};
        float emissive[3]{0.0f, 0.0f, 0.0f};
    };
    std::vector<MatColors> materials;
    if (const auto* mats = root.find("materials"); mats && mats->isArray()) {
        outDoc.materialCount = mats->arrayValue().size();
        for (const auto& m : mats->arrayValue()) {
            MatColors mc{};
            if (m.isObject()) {
                if (const auto* pbr = m.find("pbrMetallicRoughness"); pbr && pbr->isObject()) {
                    if (const auto* bc = pbr->find("baseColorFactor"); bc && bc->isArray() && bc->arrayValue().size() >= 3u) {
                        for (std::size_t k = 0u; k < std::min<std::size_t>(4u, bc->arrayValue().size()); ++k) {
                            mc.base[k] = static_cast<float>(bc->arrayValue()[k].numberValue(1.0));
                        }
                    }
                }
                if (const auto* em = m.find("emissiveFactor"); em && em->isArray() && em->arrayValue().size() >= 3u) {
                    for (std::size_t k = 0u; k < 3u; ++k) {
                        mc.emissive[k] = static_cast<float>(em->arrayValue()[k].numberValue(0.0));
                    }
                }
            }
            materials.push_back(mc);
        }
    }
    if (const auto* texs = root.find("textures"); texs && texs->isArray()) {
        outDoc.textureCount = texs->arrayValue().size();
    } else if (const auto* imgs = root.find("images"); imgs && imgs->isArray()) {
        outDoc.textureCount = imgs->arrayValue().size();
    }

    // Nodes
    if (const auto* nds = root.find("nodes"); nds && nds->isArray()) {
        const auto& arr = nds->arrayValue();
        outDoc.nodeCount = arr.size();
        outDoc.nodes.resize(arr.size());
        for (std::size_t i = 0u; i < arr.size(); ++i) {
            if (!arr[i].isObject()) continue;
            auto& nd = outDoc.nodes[i];
            if (const auto* nm = arr[i].find("name"); nm && nm->isString()) nd.name = nm->stringValue();
            if (const auto* mi = arr[i].find("mesh"); mi && mi->isNumber()) nd.meshIndex = static_cast<int>(mi->integerValue(-1));
            if (const auto* si = arr[i].find("skin"); si && si->isNumber()) nd.skinIndex = static_cast<int>(si->integerValue(-1));
            if (const auto* tr = arr[i].find("translation"); tr && tr->isArray() && tr->arrayValue().size() >= 3u) {
                for (std::size_t k = 0u; k < 3u; ++k) nd.translation[k] = static_cast<float>(tr->arrayValue()[k].numberValue(0.0));
            }
            if (const auto* rt = arr[i].find("rotation"); rt && rt->isArray() && rt->arrayValue().size() >= 4u) {
                for (std::size_t k = 0u; k < 4u; ++k) nd.rotationQuat[k] = static_cast<float>(rt->arrayValue()[k].numberValue(k == 3u ? 1.0 : 0.0));
            }
            if (const auto* sc = arr[i].find("scale"); sc && sc->isArray() && sc->arrayValue().size() >= 3u) {
                for (std::size_t k = 0u; k < 3u; ++k) nd.scale[k] = static_cast<float>(sc->arrayValue()[k].numberValue(1.0));
            }
            if (const auto* mx = arr[i].find("matrix"); mx && mx->isArray() && mx->arrayValue().size() == 16u) {
                nd.hasMatrix = true;
                for (std::size_t k = 0u; k < 16u; ++k) nd.matrix[k] = static_cast<float>(mx->arrayValue()[k].numberValue(0.0));
            }
        }
        for (std::size_t i = 0u; i < arr.size(); ++i) {
            if (!arr[i].isObject()) continue;
            if (const auto* ch = arr[i].find("children"); ch && ch->isArray()) {
                for (const auto& cv : ch->arrayValue()) {
                    if (!cv.isNumber()) continue;
                    const int cIdx = static_cast<int>(cv.integerValue(-1));
                    if (cIdx >= 0 && static_cast<std::size_t>(cIdx) < outDoc.nodes.size()) {
                        outDoc.nodes[static_cast<std::size_t>(cIdx)].parentIndex = static_cast<int>(i);
                    }
                }
            }
        }
    }

    // Skins & Skeleton Joint Names
    if (const auto* sks = root.find("skins"); sks && sks->isArray()) {
        for (const auto& sObj : sks->arrayValue()) {
            if (!sObj.isObject()) continue;
            GltfPreviewSkin skin{};
            if (const auto* jArr = sObj.find("joints"); jArr && jArr->isArray()) {
                for (const auto& jv : jArr->arrayValue()) {
                    if (!jv.isNumber()) continue;
                    const int jNode = static_cast<int>(jv.integerValue(-1));
                    skin.jointNodeIndices.push_back(jNode);
                    if (jNode >= 0 && static_cast<std::size_t>(jNode) < outDoc.nodes.size()) {
                        std::string jName = outDoc.nodes[static_cast<std::size_t>(jNode)].name;
                        if (jName.empty()) jName = "Joint_" + std::to_string(jNode);
                        if (std::find(outDoc.jointNames.begin(), outDoc.jointNames.end(), jName) == outDoc.jointNames.end()) {
                            outDoc.jointNames.push_back(std::move(jName));
                        }
                    }
                }
            }
            if (const auto* ibm = sObj.find("inverseBindMatrices"); ibm && ibm->isNumber()) {
                const std::uint8_t* base = nullptr;
                std::size_t stride = 0u;
                AccessorDesc acc{};
                if (resolveAccessorSlice(static_cast<int>(ibm->integerValue(-1)), base, stride, acc) &&
                    acc.componentType == 5126 && acc.numComps == 16) {
                    skin.inverseBindMatrices.resize(acc.count, Mat4Identity());
                    for (std::size_t i = 0u; i < acc.count; ++i) {
                        std::memcpy(skin.inverseBindMatrices[i].data(), base + i * stride, 64u);
                    }
                }
            }
            if (skin.inverseBindMatrices.size() < skin.jointNodeIndices.size()) {
                skin.inverseBindMatrices.resize(skin.jointNodeIndices.size(), Mat4Identity());
            }
            outDoc.skins.push_back(std::move(skin));
        }
    }
    if (outDoc.jointNames.empty()) {
        for (const auto& nd : outDoc.nodes) {
            if (!nd.name.empty() && nd.meshIndex < 0 &&
                std::find(outDoc.jointNames.begin(), outDoc.jointNames.end(), nd.name) == outDoc.jointNames.end()) {
                outDoc.jointNames.push_back(nd.name);
            }
        }
    }

    // Meshes & Primitives
    std::vector<std::vector<GltfPreviewSubmesh>> decodedMeshes;
    if (const auto* mshs = root.find("meshes"); mshs && mshs->isArray()) {
        const auto& mArr = mshs->arrayValue();
        outDoc.meshCount = mArr.size();
        decodedMeshes.resize(mArr.size());
        for (std::size_t mi = 0u; mi < mArr.size(); ++mi) {
            std::string mName = "Mesh_" + std::to_string(mi);
            if (mArr[mi].isObject()) {
                if (const auto* nm = mArr[mi].find("name"); nm && nm->isString() && !nm->stringValue().empty()) {
                    mName = nm->stringValue();
                }
            }
            outDoc.meshNames.push_back(mName);
            if (!mArr[mi].isObject()) continue;
            const auto* prims = mArr[mi].find("primitives");
            if (!prims || !prims->isArray()) continue;

            for (const auto& pr : prims->arrayValue()) {
                if (!pr.isObject()) continue;
                int mode = 4;
                if (const auto* md = pr.find("mode"); md && md->isNumber()) mode = static_cast<int>(md->integerValue(4));
                if (mode != 4) continue;

                const auto* attrs = pr.find("attributes");
                if (!attrs || !attrs->isObject()) continue;
                const auto* posAttr = attrs->find("POSITION");
                if (!posAttr || !posAttr->isNumber()) continue;

                GltfPreviewSubmesh sm{};
                sm.name = mName;
                if (const auto* matIdx = pr.find("material"); matIdx && matIdx->isNumber()) {
                    const int mid = static_cast<int>(matIdx->integerValue(-1));
                    if (mid >= 0 && static_cast<std::size_t>(mid) < materials.size()) {
                        std::memcpy(sm.baseColor, materials[static_cast<std::size_t>(mid)].base, sizeof(sm.baseColor));
                        std::memcpy(sm.emissive, materials[static_cast<std::size_t>(mid)].emissive, sizeof(sm.emissive));
                    }
                }

                const int posAccIdx = static_cast<int>(posAttr->integerValue(-1));
                const std::uint8_t* posBase = nullptr;
                std::size_t posStride = 0u;
                AccessorDesc posAcc{};
                if (resolveAccessorSlice(posAccIdx, posBase, posStride, posAcc) && posAcc.numComps >= 3) {
                    const std::size_t cs = compByteSize(posAcc.componentType);
                    sm.vertices.resize(posAcc.count);
                    for (std::size_t v = 0u; v < posAcc.count; ++v) {
                        const std::uint8_t* p = posBase + v * posStride;
                        sm.vertices[v].px = readCompAsFloat(p + 0u * cs, posAcc.componentType, posAcc.normalized);
                        sm.vertices[v].py = readCompAsFloat(p + 1u * cs, posAcc.componentType, posAcc.normalized);
                        sm.vertices[v].pz = readCompAsFloat(p + 2u * cs, posAcc.componentType, posAcc.normalized);
                    }
                } else if (posAccIdx >= 0 && static_cast<std::size_t>(posAccIdx) < accessors.size()) {
                    outDoc.vertexCount += accessors[static_cast<std::size_t>(posAccIdx)].count;
                }

                bool hasNormals = false;
                if (const auto* nrmAttr = attrs->find("NORMAL"); nrmAttr && nrmAttr->isNumber() && !sm.vertices.empty()) {
                    const std::uint8_t* nBase = nullptr;
                    std::size_t nStride = 0u;
                    AccessorDesc nAcc{};
                    if (resolveAccessorSlice(static_cast<int>(nrmAttr->integerValue(-1)), nBase, nStride, nAcc) &&
                        nAcc.numComps >= 3) {
                        const std::size_t cs = compByteSize(nAcc.componentType);
                        const std::size_t cnt = std::min(sm.vertices.size(), nAcc.count);
                        for (std::size_t v = 0u; v < cnt; ++v) {
                            const std::uint8_t* p = nBase + v * nStride;
                            sm.vertices[v].nx = readCompAsFloat(p + 0u * cs, nAcc.componentType, nAcc.normalized);
                            sm.vertices[v].ny = readCompAsFloat(p + 1u * cs, nAcc.componentType, nAcc.normalized);
                            sm.vertices[v].nz = readCompAsFloat(p + 2u * cs, nAcc.componentType, nAcc.normalized);
                        }
                        hasNormals = true;
                    }
                }

                const auto* jAttr = attrs->find("JOINTS_0");
                const auto* wAttr = attrs->find("WEIGHTS_0");
                if (jAttr && wAttr && jAttr->isNumber() && wAttr->isNumber() && !sm.vertices.empty()) {
                    const std::uint8_t* jBase = nullptr;
                    const std::uint8_t* wBase = nullptr;
                    std::size_t jStride = 0u, wStride = 0u;
                    AccessorDesc jAcc{}, wAcc{};
                    if (resolveAccessorSlice(static_cast<int>(jAttr->integerValue(-1)), jBase, jStride, jAcc) &&
                        resolveAccessorSlice(static_cast<int>(wAttr->integerValue(-1)), wBase, wStride, wAcc) &&
                        jAcc.numComps >= 4 && wAcc.numComps >= 4) {
                        const std::size_t jCs = compByteSize(jAcc.componentType);
                        const std::size_t wCs = compByteSize(wAcc.componentType);
                        const std::size_t cnt = std::min({sm.vertices.size(), jAcc.count, wAcc.count});
                        for (std::size_t v = 0u; v < cnt; ++v) {
                            const std::uint8_t* jp = jBase + v * jStride;
                            const std::uint8_t* wp = wBase + v * wStride;
                            float wSum = 0.0f;
                            for (std::size_t c = 0u; c < 4u; ++c) {
                                sm.vertices[v].joints[c] = static_cast<std::uint16_t>(readCompAsU32(jp + c * jCs, jAcc.componentType));
                                sm.vertices[v].weights[c] = std::max(0.0f, readCompAsFloat(wp + c * wCs, wAcc.componentType, wAcc.normalized));
                                wSum += sm.vertices[v].weights[c];
                            }
                            if (wSum > 1e-5f) {
                                for (float& w : sm.vertices[v].weights) w /= wSum;
                                sm.vertices[v].skinned = true;
                            }
                        }
                    }
                }

                if (const auto* idxVal = pr.find("indices"); idxVal && idxVal->isNumber()) {
                    const int idxAccIdx = static_cast<int>(idxVal->integerValue(-1));
                    const std::uint8_t* iBase = nullptr;
                    std::size_t iStride = 0u;
                    AccessorDesc iAcc{};
                    if (resolveAccessorSlice(idxAccIdx, iBase, iStride, iAcc)) {
                        sm.indices.resize(iAcc.count);
                        for (std::size_t k = 0u; k < iAcc.count; ++k) {
                            sm.indices[k] = readCompAsU32(iBase + k * iStride, iAcc.componentType);
                        }
                    } else if (idxAccIdx >= 0 && static_cast<std::size_t>(idxAccIdx) < accessors.size()) {
                        outDoc.triangleCount += accessors[static_cast<std::size_t>(idxAccIdx)].count / 3u;
                    }
                } else if (!sm.vertices.empty()) {
                    sm.indices.resize(sm.vertices.size());
                    for (std::size_t k = 0u; k < sm.vertices.size(); ++k) {
                        sm.indices[k] = static_cast<std::uint32_t>(k);
                    }
                }

                if (!hasNormals && !sm.vertices.empty() && sm.indices.size() >= 3u) {
                    for (auto& v : sm.vertices) { v.nx = 0.0f; v.ny = 0.0f; v.nz = 0.0f; }
                    for (std::size_t t = 0u; t + 2u < sm.indices.size(); t += 3u) {
                        const std::uint32_t i0 = sm.indices[t], i1 = sm.indices[t + 1u], i2 = sm.indices[t + 2u];
                        if (i0 >= sm.vertices.size() || i1 >= sm.vertices.size() || i2 >= sm.vertices.size()) continue;
                        const auto& v0 = sm.vertices[i0];
                        const auto& v1 = sm.vertices[i1];
                        const auto& v2 = sm.vertices[i2];
                        const float ax = v1.px - v0.px, ay = v1.py - v0.py, az = v1.pz - v0.pz;
                        const float bx = v2.px - v0.px, by = v2.py - v0.py, bz = v2.pz - v0.pz;
                        const float nx = ay * bz - az * by;
                        const float ny = az * bx - ax * bz;
                        const float nz = ax * by - ay * bx;
                        for (std::uint32_t vi : {i0, i1, i2}) {
                            sm.vertices[vi].nx += nx;
                            sm.vertices[vi].ny += ny;
                            sm.vertices[vi].nz += nz;
                        }
                    }
                    for (auto& v : sm.vertices) {
                        const float len = std::sqrt(v.nx * v.nx + v.ny * v.ny + v.nz * v.nz);
                        if (len > 1e-6f) { v.nx /= len; v.ny /= len; v.nz /= len; }
                        else { v.nx = 0.0f; v.ny = 1.0f; v.nz = 0.0f; }
                    }
                }

                if (!sm.vertices.empty()) {
                    decodedMeshes[mi].push_back(std::move(sm));
                }
            }
        }
    }

    // Instantiate submeshes by scene nodes (or standalone meshes if unreferenced)
    std::vector<bool> meshUsed(decodedMeshes.size(), false);
    for (std::size_t ni = 0u; ni < outDoc.nodes.size(); ++ni) {
        const int mi = outDoc.nodes[ni].meshIndex;
        if (mi < 0 || static_cast<std::size_t>(mi) >= decodedMeshes.size()) continue;
        meshUsed[static_cast<std::size_t>(mi)] = true;
        for (const auto& proto : decodedMeshes[static_cast<std::size_t>(mi)]) {
            GltfPreviewSubmesh inst = proto;
            inst.ownerNodeIndex = static_cast<int>(ni);
            inst.skinIndex = outDoc.nodes[ni].skinIndex;
            outDoc.vertexCount += inst.vertices.size();
            outDoc.triangleCount += inst.indices.size() / 3u;
            outDoc.submeshes.push_back(std::move(inst));
        }
    }
    for (std::size_t mi = 0u; mi < decodedMeshes.size(); ++mi) {
        if (meshUsed[mi]) continue;
        for (auto& proto : decodedMeshes[mi]) {
            outDoc.vertexCount += proto.vertices.size();
            outDoc.triangleCount += proto.indices.size() / 3u;
            outDoc.submeshes.push_back(std::move(proto));
        }
    }

    // Animations
    if (const auto* anims = root.find("animations"); anims && anims->isArray()) {
        const auto& aArr = anims->arrayValue();
        for (std::size_t ai = 0u; ai < aArr.size(); ++ai) {
            GltfPreviewAnimClip clip{};
            clip.name = "Anim_" + std::to_string(ai);
            if (aArr[ai].isObject()) {
                if (const auto* nm = aArr[ai].find("name"); nm && nm->isString() && !nm->stringValue().empty()) {
                    clip.name = nm->stringValue();
                }
                if (const auto* samps = aArr[ai].find("samplers"); samps && samps->isArray()) {
                    for (const auto& sv : samps->arrayValue()) {
                        GltfPreviewAnimSampler samp{};
                        if (sv.isObject()) {
                            if (const auto* ip = sv.find("interpolation"); ip && ip->isString() && ip->stringValue() == "STEP") {
                                samp.step = true;
                            }
                            const auto* inAcc = sv.find("input");
                            const auto* outAcc = sv.find("output");
                            const std::uint8_t *tBase = nullptr, *vBase = nullptr;
                            std::size_t tStride = 0u, vStride = 0u;
                            AccessorDesc tAd{}, vAd{};
                            if (inAcc && outAcc && inAcc->isNumber() && outAcc->isNumber() &&
                                resolveAccessorSlice(static_cast<int>(inAcc->integerValue(-1)), tBase, tStride, tAd) &&
                                resolveAccessorSlice(static_cast<int>(outAcc->integerValue(-1)), vBase, vStride, vAd)) {
                                const std::size_t vCs = compByteSize(vAd.componentType);
                                const bool cubic = (vAd.count >= tAd.count * 3u && tAd.count > 0u);
                                samp.times.resize(tAd.count);
                                samp.values.resize(tAd.count, {0.0f, 0.0f, 0.0f, 1.0f});
                                for (std::size_t k = 0u; k < tAd.count; ++k) {
                                    const float tk = readCompAsFloat(tBase + k * tStride, tAd.componentType, tAd.normalized);
                                    samp.times[k] = tk;
                                    if (tk > clip.durationSec) clip.durationSec = tk;
                                    const std::size_t valIdx = cubic ? (k * 3u + 1u) : std::min(k, vAd.count - 1u);
                                    const std::uint8_t* vp = vBase + valIdx * vStride;
                                    const int cCnt = std::min(4, vAd.numComps);
                                    for (int c = 0; c < cCnt; ++c) {
                                        samp.values[k][static_cast<std::size_t>(c)] =
                                            readCompAsFloat(vp + static_cast<std::size_t>(c) * vCs, vAd.componentType, vAd.normalized);
                                    }
                                }
                            }
                        }
                        clip.samplers.push_back(std::move(samp));
                    }
                }
                if (const auto* chs = aArr[ai].find("channels"); chs && chs->isArray()) {
                    for (const auto& cv : chs->arrayValue()) {
                        if (!cv.isObject()) continue;
                        const auto* sIdx = cv.find("sampler");
                        const auto* tgt = cv.find("target");
                        if (!sIdx || !sIdx->isNumber() || !tgt || !tgt->isObject()) continue;
                        const auto* ndIdx = tgt->find("node");
                        const auto* pathVal = tgt->find("path");
                        if (!ndIdx || !ndIdx->isNumber() || !pathVal || !pathVal->isString()) continue;
                        GltfPreviewAnimChannel ch{};
                        ch.samplerIndex = static_cast<int>(sIdx->integerValue(-1));
                        ch.targetNodeIndex = static_cast<int>(ndIdx->integerValue(-1));
                        const std::string& pStr = pathVal->stringValue();
                        if (pStr == "translation") ch.pathKind = 0;
                        else if (pStr == "rotation") ch.pathKind = 1;
                        else if (pStr == "scale") ch.pathKind = 2;
                        else continue;
                        clip.channels.push_back(ch);
                    }
                }
            }
            outDoc.animNames.push_back(clip.name);
            outDoc.clips.push_back(std::move(clip));
        }
    }

    // Compute accurate rest-pose AABB bounds
    bool hasBounds = false;
    float bMin[3]{1e30f, 1e30f, 1e30f};
    float bMax[3]{-1e30f, -1e30f, -1e30f};
    std::vector<Mat4Col> restWorld(outDoc.nodes.size(), Mat4Identity());
    for (std::size_t ni = 0u; ni < outDoc.nodes.size(); ++ni) {
        restWorld[ni] = ComputePoseNodeWorld(outDoc.nodes, ni);
    }
    for (const auto& sm : outDoc.submeshes) {
        const Mat4Col worldM = (sm.ownerNodeIndex >= 0 && static_cast<std::size_t>(sm.ownerNodeIndex) < restWorld.size() && sm.skinIndex < 0)
            ? restWorld[static_cast<std::size_t>(sm.ownerNodeIndex)]
            : Mat4Identity();
        for (const auto& v : sm.vertices) {
            float wx = v.px, wy = v.py, wz = v.pz;
            if (!v.skinned && sm.skinIndex < 0) {
                TransformPoint3(worldM, v.px, v.py, v.pz, wx, wy, wz);
            }
            if (!std::isfinite(wx) || !std::isfinite(wy) || !std::isfinite(wz)) continue;
            bMin[0] = std::min(bMin[0], wx); bMin[1] = std::min(bMin[1], wy); bMin[2] = std::min(bMin[2], wz);
            bMax[0] = std::max(bMax[0], wx); bMax[1] = std::max(bMax[1], wy); bMax[2] = std::max(bMax[2], wz);
            hasBounds = true;
        }
    }
    if (!hasBounds) {
        for (const auto& acc : accessors) {
            if (!acc.hasMinMax) continue;
            for (int k = 0; k < 3; ++k) {
                bMin[k] = std::min(bMin[k], acc.minVals[k]);
                bMax[k] = std::max(bMax[k], acc.maxVals[k]);
            }
            hasBounds = true;
        }
    }
    if (hasBounds) {
        for (int k = 0; k < 3; ++k) {
            outDoc.rawBoundsMin[k] = bMin[k];
            outDoc.rawBoundsMax[k] = bMax[k];
        }
    }
    if (outDoc.meshCount == 0u && !outDoc.submeshes.empty()) {
        outDoc.meshCount = outDoc.submeshes.size();
    }
    return true;
}

void GltfPreviewDocument::RenderOrbitPreviewRgba(
    std::uint32_t width,
    std::uint32_t height,
    float yawDeg,
    float pitchDeg,
    std::string_view clipName,
    float clipTimeSec,
    std::vector<std::uint8_t>& outRgba) const {
    const std::uint32_t w = std::max<std::uint32_t>(32u, width);
    const std::uint32_t h = std::max<std::uint32_t>(32u, height);
    outRgba.assign(static_cast<std::size_t>(w) * h * 4u, 0u);
    std::vector<float> zBuf(static_cast<std::size_t>(w) * h, 1e30f);

    // Rich dark-slate vertical gradient background
    for (std::uint32_t y = 0u; y < h; ++y) {
        const float v = static_cast<float>(y) / static_cast<float>(std::max<std::uint32_t>(1u, h - 1u));
        const auto r = static_cast<std::uint8_t>(18.0f + (10.0f - 18.0f) * v);
        const auto g = static_cast<std::uint8_t>(25.0f + (14.0f - 25.0f) * v);
        const auto b = static_cast<std::uint8_t>(38.0f + (22.0f - 38.0f) * v);
        for (std::uint32_t x = 0u; x < w; ++x) {
            const std::size_t o = (static_cast<std::size_t>(y) * w + x) * 4u;
            outRgba[o + 0u] = r;
            outRgba[o + 1u] = g;
            outRgba[o + 2u] = b;
            outRgba[o + 3u] = 255u;
        }
    }

    // Evaluate animated node pose
    std::vector<GltfPreviewNode> poseNodes = nodes;
    if (!clips.empty()) {
        int clipIdx = -1;
        if (!clipName.empty()) {
            for (std::size_t i = 0u; i < clips.size(); ++i) {
                if (clips[i].name == clipName) {
                    clipIdx = static_cast<int>(i);
                    break;
                }
            }
        }
        if (clipIdx >= 0) {
            const auto& cl = clips[static_cast<std::size_t>(clipIdx)];
            float evalT = std::max(0.0f, clipTimeSec);
            if (cl.durationSec > 1e-4f) {
                evalT = std::fmod(evalT, cl.durationSec);
            }
            for (const auto& ch : cl.channels) {
                if (ch.samplerIndex < 0 || static_cast<std::size_t>(ch.samplerIndex) >= cl.samplers.size()) continue;
                if (ch.targetNodeIndex < 0 || static_cast<std::size_t>(ch.targetNodeIndex) >= poseNodes.size()) continue;
                auto& nd = poseNodes[static_cast<std::size_t>(ch.targetNodeIndex)];
                nd.hasMatrix = false;
                const auto val = SampleAnimValue(cl.samplers[static_cast<std::size_t>(ch.samplerIndex)], evalT, ch.pathKind == 1);
                if (ch.pathKind == 0) {
                    nd.translation[0] = val[0]; nd.translation[1] = val[1]; nd.translation[2] = val[2];
                } else if (ch.pathKind == 1) {
                    nd.rotationQuat[0] = val[0]; nd.rotationQuat[1] = val[1]; nd.rotationQuat[2] = val[2]; nd.rotationQuat[3] = val[3];
                } else if (ch.pathKind == 2) {
                    nd.scale[0] = val[0]; nd.scale[1] = val[1]; nd.scale[2] = val[2];
                }
            }
        }
    }

    std::vector<Mat4Col> worldMats(poseNodes.size(), Mat4Identity());
    for (std::size_t ni = 0u; ni < poseNodes.size(); ++ni) {
        worldMats[ni] = ComputePoseNodeWorld(poseNodes, ni);
    }

    std::vector<std::vector<Mat4Col>> skinPalettes(skins.size());
    for (std::size_t si = 0u; si < skins.size(); ++si) {
        const auto& sk = skins[si];
        skinPalettes[si].resize(sk.jointNodeIndices.size(), Mat4Identity());
        for (std::size_t j = 0u; j < sk.jointNodeIndices.size(); ++j) {
            const int jNode = sk.jointNodeIndices[j];
            const Mat4Col jWorld = (jNode >= 0 && static_cast<std::size_t>(jNode) < worldMats.size())
                ? worldMats[static_cast<std::size_t>(jNode)]
                : Mat4Identity();
            skinPalettes[si][j] = Mat4Mul(jWorld, sk.inverseBindMatrices[j]);
        }
    }

    const float visScale = std::clamp(importScale, 0.25f, 3.0f);
    const float cx = (rawBoundsMin[0] + rawBoundsMax[0]) * 0.5f * visScale;
    const float cy = (rawBoundsMin[1] + rawBoundsMax[1]) * 0.5f * visScale;
    const float cz = (rawBoundsMin[2] + rawBoundsMax[2]) * 0.5f * visScale;
    const float sx = std::max(0.1f, rawBoundsMax[0] - rawBoundsMin[0]);
    const float sy = std::max(0.1f, rawBoundsMax[1] - rawBoundsMin[1]);
    const float sz = std::max(0.1f, rawBoundsMax[2] - rawBoundsMin[2]);
    const float baseRadius = std::max(0.35f, std::sqrt(sx * sx + sy * sy + sz * sz) * 0.5f);

    constexpr float kDegToRad = 3.14159265f / 180.0f;
    const float yaw = yawDeg * kDegToRad;
    const float pitch = std::clamp(pitchDeg, -80.0f, 80.0f) * kDegToRad;
    const float dist = baseRadius * 2.35f;
    const float camX = cx + dist * std::cos(pitch) * std::sin(yaw);
    const float camY = cy + dist * std::sin(pitch);
    const float camZ = cz + dist * std::cos(pitch) * std::cos(yaw);

    float fwdX = cx - camX, fwdY = cy - camY, fwdZ = cz - camZ;
    const float fwdLen = std::max(1e-5f, std::sqrt(fwdX * fwdX + fwdY * fwdY + fwdZ * fwdZ));
    fwdX /= fwdLen; fwdY /= fwdLen; fwdZ /= fwdLen;

    // Right = normalize(cross(fwd, up=(0,1,0))) = normalize((-fwdZ, 0, fwdX)) -> right-handed camera: cross(fwd, worldUp)
    float rightX = -fwdZ, rightY = 0.0f, rightZ = fwdX;
    const float rLen = std::sqrt(rightX * rightX + rightZ * rightZ);
    if (rLen > 1e-5f) { rightX /= rLen; rightZ /= rLen; }
    else { rightX = 1.0f; rightZ = 0.0f; }
    // Up = cross(right, fwd)
    const float upX = rightY * fwdZ - rightZ * fwdY;
    const float upY = rightZ * fwdX - rightX * fwdZ;
    const float upZ = rightX * fwdY - rightY * fwdX;

    const float focal = static_cast<float>(std::min(w, h)) * 1.15f;
    const float halfW = static_cast<float>(w) * 0.5f;
    const float halfH = static_cast<float>(h) * 0.5f;

    auto projectPt = [&](float wx, float wy, float wz, float& sxOut, float& syOut, float& zOut) noexcept -> bool {
        const float dx = wx - camX, dy = wy - camY, dz = wz - camZ;
        const float vx = dx * rightX + dy * rightY + dz * rightZ;
        const float vy = dx * upX + dy * upY + dz * upZ;
        const float vz = dx * fwdX + dy * fwdY + dz * fwdZ;
        if (vz <= 0.05f) return false;
        sxOut = halfW + (vx / vz) * focal;
        syOut = halfH - (vy / vz) * focal;
        zOut = vz;
        return true;
    };

    auto drawLine2D = [&](float x0f, float y0f, float z0, float x1f, float y1f, float z1,
                          std::uint8_t cr, std::uint8_t cg, std::uint8_t cb, float alpha, float zBias) noexcept {
        int x0 = static_cast<int>(std::lround(x0f));
        int y0 = static_cast<int>(std::lround(y0f));
        const int x1 = static_cast<int>(std::lround(x1f));
        const int y1 = static_cast<int>(std::lround(y1f));
        const int dx = std::abs(x1 - x0);
        const int dy = std::abs(y1 - y0);
        const int stepX = (x0 < x1) ? 1 : -1;
        const int stepY = (y0 < y1) ? 1 : -1;
        const float steps = static_cast<float>(std::max(1, std::max(dx, dy)));
        int err = dx - dy;
        int curStep = 0;
        for (int guard = 0; guard < 2048; ++guard) {
            if (x0 >= 0 && y0 >= 0 && x0 < static_cast<int>(w) && y0 < static_cast<int>(h)) {
                const float u = static_cast<float>(curStep) / steps;
                const float z = z0 + (z1 - z0) * u - zBias;
                const std::size_t pIdx = static_cast<std::size_t>(y0) * w + static_cast<std::size_t>(x0);
                if (z <= zBuf[pIdx]) {
                    const std::size_t o = pIdx * 4u;
                    const float inv = 1.0f - alpha;
                    outRgba[o + 0u] = static_cast<std::uint8_t>(std::clamp(cr * alpha + outRgba[o + 0u] * inv, 0.0f, 255.0f));
                    outRgba[o + 1u] = static_cast<std::uint8_t>(std::clamp(cg * alpha + outRgba[o + 1u] * inv, 0.0f, 255.0f));
                    outRgba[o + 2u] = static_cast<std::uint8_t>(std::clamp(cb * alpha + outRgba[o + 2u] * inv, 0.0f, 255.0f));
                }
            }
            if (x0 == x1 && y0 == y1) break;
            const int e2 = err * 2;
            if (e2 > -dy) { err -= dy; x0 += stepX; }
            if (e2 < dx) { err += dx; y0 += stepY; }
            ++curStep;
        }
    };

    // Reference ground grid at floor Y
    const float floorY = rawBoundsMin[1] * visScale;
    const float gridHalf = baseRadius * 1.25f;
    const float gridStep = gridHalf / 4.0f;
    for (int g = -4; g <= 4; ++g) {
        const float ofs = static_cast<float>(g) * gridStep;
        float x0 = 0.0f, y0 = 0.0f, z0 = 0.0f, x1 = 0.0f, y1 = 0.0f, z1 = 0.0f;
        const std::uint8_t gcR = (g == 0) ? 56u : 38u;
        const std::uint8_t gcG = (g == 0) ? 130u : 56u;
        const std::uint8_t gcB = (g == 0) ? 196u : 82u;
        if (projectPt(cx + ofs, floorY, cz - gridHalf, x0, y0, z0) &&
            projectPt(cx + ofs, floorY, cz + gridHalf, x1, y1, z1)) {
            drawLine2D(x0, y0, z0, x1, y1, z1, gcR, gcG, gcB, 0.65f, -0.02f);
        }
        if (projectPt(cx - gridHalf, floorY, cz + ofs, x0, y0, z0) &&
            projectPt(cx + gridHalf, floorY, cz + ofs, x1, y1, z1)) {
            drawLine2D(x0, y0, z0, x1, y1, z1, gcR, gcG, gcB, 0.65f, -0.02f);
        }
    }

    // Rasterize lit triangles + subtle cyan/slate wireframe accents
    constexpr float kLightDir[3] = {0.48f, 0.74f, 0.47f};
    struct ProjVert {
        float sx = 0.0f, sy = 0.0f, vz = 1.0f;
        float nx = 0.0f, ny = 1.0f, nz = 0.0f;
        bool valid = false;
    };

    for (const auto& sm : submeshes) {
        if (sm.vertices.empty() || sm.indices.size() < 3u) continue;
        const Mat4Col nodeM = (sm.ownerNodeIndex >= 0 && static_cast<std::size_t>(sm.ownerNodeIndex) < worldMats.size())
            ? worldMats[static_cast<std::size_t>(sm.ownerNodeIndex)]
            : Mat4Identity();
        const std::vector<Mat4Col>* skinPal =
            (sm.skinIndex >= 0 && static_cast<std::size_t>(sm.skinIndex) < skinPalettes.size() && !skinPalettes[static_cast<std::size_t>(sm.skinIndex)].empty())
            ? &skinPalettes[static_cast<std::size_t>(sm.skinIndex)]
            : nullptr;

        std::vector<ProjVert> pv(sm.vertices.size());
        for (std::size_t vi = 0u; vi < sm.vertices.size(); ++vi) {
            const auto& sv = sm.vertices[vi];
            float wx = 0.0f, wy = 0.0f, wz = 0.0f;
            float wnx = 0.0f, wny = 1.0f, wnz = 0.0f;
            if (sv.skinned && skinPal != nullptr) {
                for (std::size_t c = 0u; c < 4u; ++c) {
                    const float wt = sv.weights[c];
                    if (wt <= 1e-5f) continue;
                    const std::size_t ji = std::min<std::size_t>(sv.joints[c], skinPal->size() - 1u);
                    float px = 0.0f, py = 0.0f, pz = 0.0f, nx = 0.0f, ny = 0.0f, nz = 0.0f;
                    TransformPoint3((*skinPal)[ji], sv.px, sv.py, sv.pz, px, py, pz);
                    TransformNormal3((*skinPal)[ji], sv.nx, sv.ny, sv.nz, nx, ny, nz);
                    wx += px * wt; wy += py * wt; wz += pz * wt;
                    wnx += nx * wt; wny += ny * wt; wnz += nz * wt;
                }
                const float nl = std::sqrt(wnx * wnx + wny * wny + wnz * wnz);
                if (nl > 1e-6f) { wnx /= nl; wny /= nl; wnz /= nl; }
            } else {
                TransformPoint3(nodeM, sv.px, sv.py, sv.pz, wx, wy, wz);
                TransformNormal3(nodeM, sv.nx, sv.ny, sv.nz, wnx, wny, wnz);
            }
            wx *= visScale; wy *= visScale; wz *= visScale;
            pv[vi].nx = wnx; pv[vi].ny = wny; pv[vi].nz = wnz;
            pv[vi].valid = projectPt(wx, wy, wz, pv[vi].sx, pv[vi].sy, pv[vi].vz);
        }

        for (std::size_t t = 0u; t + 2u < sm.indices.size(); t += 3u) {
            const std::uint32_t i0 = sm.indices[t], i1 = sm.indices[t + 1u], i2 = sm.indices[t + 2u];
            if (i0 >= pv.size() || i1 >= pv.size() || i2 >= pv.size()) continue;
            const ProjVert& a = pv[i0];
            const ProjVert& b = pv[i1];
            const ProjVert& c = pv[i2];
            if (!a.valid || !b.valid || !c.valid) continue;

            const float area = (b.sx - a.sx) * (c.sy - a.sy) - (b.sy - a.sy) * (c.sx - a.sx);
            if (std::fabs(area) < 0.25f) continue;

            const float fnx = (a.nx + b.nx + c.nx) / 3.0f;
            const float fny = (a.ny + b.ny + c.ny) / 3.0f;
            const float fnz = (a.nz + b.nz + c.nz) / 3.0f;
            const float ndl = std::fabs(fnx * kLightDir[0] + fny * kLightDir[1] + fnz * kLightDir[2]);
            const float rim = std::pow(std::clamp(1.0f - std::fabs(fnx * fwdX + fny * fwdY + fnz * fwdZ), 0.0f, 1.0f), 2.2f) * 0.28f;
            const float shade = 0.28f + 0.72f * ndl;

            const auto colR = static_cast<std::uint8_t>(std::clamp((sm.baseColor[0] * shade + sm.emissive[0] + rim * 0.22f) * 255.0f, 0.0f, 255.0f));
            const auto colG = static_cast<std::uint8_t>(std::clamp((sm.baseColor[1] * shade + sm.emissive[1] + rim * 0.74f) * 255.0f, 0.0f, 255.0f));
            const auto colB = static_cast<std::uint8_t>(std::clamp((sm.baseColor[2] * shade + sm.emissive[2] + rim * 0.98f) * 255.0f, 0.0f, 255.0f));

            const int minX = std::max(0, static_cast<int>(std::floor(std::min({a.sx, b.sx, c.sx}))));
            const int maxX = std::min(static_cast<int>(w) - 1, static_cast<int>(std::ceil(std::max({a.sx, b.sx, c.sx}))));
            const int minY = std::max(0, static_cast<int>(std::floor(std::min({a.sy, b.sy, c.sy}))));
            const int maxY = std::min(static_cast<int>(h) - 1, static_cast<int>(std::ceil(std::max({a.sy, b.sy, c.sy}))));
            const float invArea = 1.0f / area;

            for (int py = minY; py <= maxY; ++py) {
                const float fy = static_cast<float>(py) + 0.5f;
                for (int px = minX; px <= maxX; ++px) {
                    const float fx = static_cast<float>(px) + 0.5f;
                    const float w0 = ((c.sx - b.sx) * (fy - b.sy) - (c.sy - b.sy) * (fx - b.sx)) * invArea;
                    const float w1 = ((a.sx - c.sx) * (fy - c.sy) - (a.sy - c.sy) * (fx - c.sx)) * invArea;
                    const float w2 = 1.0f - w0 - w1;
                    if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) continue;
                    const float z = w0 * a.vz + w1 * b.vz + w2 * c.vz;
                    const std::size_t pIdx = static_cast<std::size_t>(py) * w + static_cast<std::size_t>(px);
                    if (z < zBuf[pIdx]) {
                        zBuf[pIdx] = z;
                        const std::size_t o = pIdx * 4u;
                        outRgba[o + 0u] = colR;
                        outRgba[o + 1u] = colG;
                        outRgba[o + 2u] = colB;
                        outRgba[o + 3u] = 255u;
                    }
                }
            }

            // Crisp cyan-slate wireframe accent on visible front faces
            drawLine2D(a.sx, a.sy, a.vz, b.sx, b.sy, b.vz, 56u, 189u, 248u, 0.24f, 0.025f);
            drawLine2D(b.sx, b.sy, b.vz, c.sx, c.sy, c.vz, 56u, 189u, 248u, 0.24f, 0.025f);
            drawLine2D(c.sx, c.sy, c.vz, a.sx, a.sy, a.vz, 56u, 189u, 248u, 0.24f, 0.025f);
        }
    }

    // Overlay skeleton joint markers (highlighting socket bones such as Hand_R / Muzzle)
    for (const auto& sk : skins) {
        for (int jNode : sk.jointNodeIndices) {
            if (jNode < 0 || static_cast<std::size_t>(jNode) >= worldMats.size()) continue;
            const auto& m = worldMats[static_cast<std::size_t>(jNode)];
            float jx = 0.0f, jy = 0.0f, jz = 0.0f;
            if (!projectPt(m[12] * visScale, m[13] * visScale, m[14] * visScale, jx, jy, jz)) continue;
            const std::string& nm = poseNodes[static_cast<std::size_t>(jNode)].name;
            const bool isSocket = (nm.find("Hand") != std::string::npos ||
                                   nm.find("Socket") != std::string::npos ||
                                   nm.find("Muzzle") != std::string::npos ||
                                   nm.find("Head") != std::string::npos);
            const std::uint8_t mr = isSocket ? 251u : 56u;
            const std::uint8_t mg = isSocket ? 191u : 189u;
            const std::uint8_t mb = isSocket ? 36u : 248u;
            const int cxPx = static_cast<int>(std::lround(jx));
            const int cyPx = static_cast<int>(std::lround(jy));
            const int rad = isSocket ? 3 : 2;
            for (int oy = -rad; oy <= rad; ++oy) {
                for (int ox = -rad; ox <= rad; ++ox) {
                    if (std::abs(ox) + std::abs(oy) > rad) continue;
                    const int px = cxPx + ox, py = cyPx + oy;
                    if (px < 0 || py < 0 || px >= static_cast<int>(w) || py >= static_cast<int>(h)) continue;
                    const std::size_t o = (static_cast<std::size_t>(py) * w + static_cast<std::size_t>(px)) * 4u;
                    outRgba[o + 0u] = mr;
                    outRgba[o + 1u] = mg;
                    outRgba[o + 2u] = mb;
                }
            }
        }
    }
}

bool StudioImageLoader::LoadRgbaFromFile(
    const std::filesystem::path& filePath,
    StudioImageData& outImage,
    std::string* outError) {
    outImage = StudioImageData{};
    std::ifstream in(filePath, std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
        if (outError) *outError = "Failed to open image file: " + ToUtf8GenericStr(filePath);
        return false;
    }
    const std::streamoff rawSize = in.tellg();
    if (rawSize <= 0) {
        if (outError) *outError = "Image file is empty or unreadable: " + ToUtf8GenericStr(filePath);
        return false;
    }
    in.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(rawSize));
    if (!in.read(reinterpret_cast<char*>(bytes.data()), rawSize) || in.gcount() != rawSize) {
        if (outError) *outError = "Failed to read image file bytes: " + ToUtf8GenericStr(filePath);
        return false;
    }
    aero::DecodedImage decoded{};
    if (!aero::DecodeImageFromMemory(bytes.data(), bytes.size(), decoded, outError) || !decoded.Valid()) {
        return false;
    }
    outImage.width = decoded.width;
    outImage.height = decoded.height;
    outImage.rgba = std::move(decoded.rgbaPixels);
    return true;
}

AssetPreviewRegistry::AssetPreviewRegistry() {
    RegisterBuiltInProviders();
}

void AssetPreviewRegistry::RegisterBuiltInProviders() {
    providers_.clear();
    RegisterProvider(std::make_unique<ImageAssetPreviewProvider>());
    RegisterProvider(std::make_unique<TextDocumentPreviewProvider>());
    RegisterProvider(std::make_unique<BinaryMediaPreviewProvider>());
}

void AssetPreviewRegistry::RegisterProvider(std::unique_ptr<IAssetPreviewProvider> provider) {
    if (!provider) return;
    providers_.insert(providers_.begin(), std::move(provider));
}

IAssetPreviewProvider* AssetPreviewRegistry::FindProviderForExtension(std::string_view ext) const noexcept {
    const std::string low = LowerAscii(ext);
    for (const auto& p : providers_) {
        if (p && p->CanHandleExtension(low)) {
            return p.get();
        }
    }
    return nullptr;
}

bool AssetPreviewRegistry::InspectAsset(
    const std::filesystem::path& absPath,
    std::string_view relativePath,
    AssetPreviewOutput& outPreview,
    std::string* outError) const {
    outPreview.gltfDocument.reset();
    const std::string ext = LowerAscii(ToUtf8GenericStr(absPath.extension()));
    if (auto* provider = FindProviderForExtension(ext)) {
        return provider->InspectAndRenderPreview(absPath, relativePath, outPreview, outError);
    }
    if (outError) *outError = "No preview provider registered for extension: " + ext;
    return false;
}

} // namespace aero_studio::bridge
