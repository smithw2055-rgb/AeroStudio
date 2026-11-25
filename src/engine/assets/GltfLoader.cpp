#include "aero_engine/assets/GltfLoader.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>

namespace aero_engine {

void MeshData::RecomputeBounds() noexcept {
    if (vertices.empty()) {
        boundsMin[0] = boundsMin[1] = boundsMin[2] = -0.5f;
        boundsMax[0] = boundsMax[1] = boundsMax[2] = 0.5f;
        return;
    }
    boundsMin[0] = boundsMax[0] = vertices[0].px;
    boundsMin[1] = boundsMax[1] = vertices[0].py;
    boundsMin[2] = boundsMax[2] = vertices[0].pz;
    for (const auto& v : vertices) {
        boundsMin[0] = std::min(boundsMin[0], v.px);
        boundsMin[1] = std::min(boundsMin[1], v.py);
        boundsMin[2] = std::min(boundsMin[2], v.pz);
        boundsMax[0] = std::max(boundsMax[0], v.px);
        boundsMax[1] = std::max(boundsMax[1], v.py);
        boundsMax[2] = std::max(boundsMax[2], v.pz);
    }
}

FloatMat4 GltfNodeData::LocalTransformMatrix() const noexcept {
    if (hasLocalMatrix) {
        return localMatrix;
    }
    return FloatMat4::Trs(
        translation[0], translation[1], translation[2],
        rotationQuat[0], rotationQuat[1], rotationQuat[2], rotationQuat[3],
        scale[0], scale[1], scale[2]);
}

FloatMat4 GltfSceneAsset::ComputeNodeWorldMatrix(std::size_t nodeIndex) const noexcept {
    if (nodeIndex >= nodes.size()) {
        return FloatMat4::Identity();
    }
    FloatMat4 mat = nodes[nodeIndex].LocalTransformMatrix();
    int parent = nodes[nodeIndex].parentIndex;
    int guard = 0;
    while (parent >= 0 && static_cast<std::size_t>(parent) < nodes.size() && guard++ < 128) {
        mat = nodes[static_cast<std::size_t>(parent)].LocalTransformMatrix().Multiply(mat);
        parent = nodes[static_cast<std::size_t>(parent)].parentIndex;
    }
    return mat;
}

const GltfTextureImage* GltfSceneAsset::ResolveTextureImage(int textureIndex) const noexcept {
    if (textureIndex < 0 || static_cast<std::size_t>(textureIndex) >= textures.size()) {
        return nullptr;
    }
    const int imgIdx = textures[static_cast<std::size_t>(textureIndex)].sourceImageIndex;
    if (imgIdx < 0 || static_cast<std::size_t>(imgIdx) >= images.size()) {
        return nullptr;
    }
    return &images[static_cast<std::size_t>(imgIdx)];
}

namespace {

enum class JsonKind : std::uint8_t { Null, Bool, Number, String, Array, Object };

struct JsonVal {
    JsonKind kind = JsonKind::Null;
    bool boolVal = false;
    double numVal = 0.0;
    std::string strVal;
    std::vector<JsonVal> arrVal;
    std::vector<std::pair<std::string, JsonVal>> objVal;

    [[nodiscard]] const JsonVal* Find(std::string_view key) const noexcept {
        if (kind != JsonKind::Object) return nullptr;
        for (const auto& kv : objVal) {
            if (kv.first == key) return &kv.second;
        }
        return nullptr;
    }

    [[nodiscard]] int AsInt(int fallback = -1) const noexcept {
        return kind == JsonKind::Number ? static_cast<int>(numVal) : fallback;
    }

    [[nodiscard]] float AsFloat(float fallback = 0.0f) const noexcept {
        return kind == JsonKind::Number ? static_cast<float>(numVal) : fallback;
    }
};

class MiniJsonParser {
public:
    explicit MiniJsonParser(std::string_view src) : src_(src) {}

    bool Parse(JsonVal& out) {
        SkipWs();
        if (!ParseValue(out)) return false;
        SkipWs();
        return pos_ == src_.size();
    }

private:
    void SkipWs() noexcept {
        while (pos_ < src_.size()) {
            const char c = src_[pos_];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    bool ParseStringRaw(std::string& out) {
        if (pos_ >= src_.size() || src_[pos_] != '"') return false;
        ++pos_;
        out.clear();
        while (pos_ < src_.size()) {
            const char c = src_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= src_.size()) return false;
                const char esc = src_[pos_++];
                switch (esc) {
                    case '"': out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/': out.push_back('/'); break;
                    case 'b': out.push_back('\b'); break;
                    case 'f': out.push_back('\f'); break;
                    case 'n': out.push_back('\n'); break;
                    case 'r': out.push_back('\r'); break;
                    case 't': out.push_back('\t'); break;
                    case 'u':
                        if (pos_ + 4 > src_.size()) return false;
                        pos_ += 4;
                        out.push_back('?');
                        break;
                    default: out.push_back(esc); break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool ParseValue(JsonVal& out) {
        SkipWs();
        if (pos_ >= src_.size()) return false;
        const char c = src_[pos_];
        if (c == '"') {
            out.kind = JsonKind::String;
            return ParseStringRaw(out.strVal);
        }
        if (c == '{') {
            out.kind = JsonKind::Object;
            ++pos_;
            SkipWs();
            if (pos_ < src_.size() && src_[pos_] == '}') {
                ++pos_;
                return true;
            }
            while (pos_ < src_.size()) {
                std::string key;
                SkipWs();
                if (!ParseStringRaw(key)) return false;
                SkipWs();
                if (pos_ >= src_.size() || src_[pos_] != ':') return false;
                ++pos_;
                JsonVal val;
                if (!ParseValue(val)) return false;
                out.objVal.emplace_back(std::move(key), std::move(val));
                SkipWs();
                if (pos_ < src_.size() && src_[pos_] == ',') {
                    ++pos_;
                    continue;
                }
                if (pos_ < src_.size() && src_[pos_] == '}') {
                    ++pos_;
                    return true;
                }
                return false;
            }
            return false;
        }
        if (c == '[') {
            out.kind = JsonKind::Array;
            ++pos_;
            SkipWs();
            if (pos_ < src_.size() && src_[pos_] == ']') {
                ++pos_;
                return true;
            }
            while (pos_ < src_.size()) {
                JsonVal item;
                if (!ParseValue(item)) return false;
                out.arrVal.push_back(std::move(item));
                SkipWs();
                if (pos_ < src_.size() && src_[pos_] == ',') {
                    ++pos_;
                    continue;
                }
                if (pos_ < src_.size() && src_[pos_] == ']') {
                    ++pos_;
                    return true;
                }
                return false;
            }
            return false;
        }
        if (src_.substr(pos_, 4) == "true") {
            out.kind = JsonKind::Bool;
            out.boolVal = true;
            pos_ += 4;
            return true;
        }
        if (src_.substr(pos_, 5) == "false") {
            out.kind = JsonKind::Bool;
            out.boolVal = false;
            pos_ += 5;
            return true;
        }
        if (src_.substr(pos_, 4) == "null") {
            out.kind = JsonKind::Null;
            pos_ += 4;
            return true;
        }
        if (c == '-' || (c >= '0' && c <= '9')) {
            const char* begin = src_.data() + pos_;
            char* endPtr = nullptr;
            const double num = std::strtod(begin, &endPtr);
            if (endPtr == begin) return false;
            pos_ += static_cast<std::size_t>(endPtr - begin);
            out.kind = JsonKind::Number;
            out.numVal = num;
            return true;
        }
        return false;
    }

    std::string_view src_;
    std::size_t pos_ = 0;
};

struct ParsedGltfMaterial {
    RhiMaterial rhiMat{};
    int baseColorTexIdx = -1;
    int normalTexIdx = -1;
    int metallicRoughnessTexIdx = -1;
    int emissiveTexIdx = -1;
};

[[nodiscard]] bool ReadFileBytes(const std::filesystem::path& path, std::vector<std::uint8_t>& out) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in.is_open()) return false;
    const auto sz = in.tellg();
    if (sz < 0) return false;
    out.resize(static_cast<std::size_t>(sz));
    in.seekg(0, std::ios::beg);
    if (!out.empty()) {
        in.read(reinterpret_cast<char*>(out.data()), sz);
    }
    return in.good() || in.eof();
}

} // namespace

bool GltfLoader::LoadFromFile(
    const std::filesystem::path& path,
    GltfSceneAsset& outAsset,
    std::string* outError) {
    std::vector<std::uint8_t> bytes;
    if (!ReadFileBytes(path, bytes)) {
        if (outError) *outError = "Failed to open glTF file: " + path.string();
        return false;
    }
    return LoadFromMemory(bytes.data(), bytes.size(), path.parent_path(), outAsset, outError);
}

bool GltfLoader::LoadFromMemory(
    const std::uint8_t* bytes,
    std::size_t size,
    const std::filesystem::path& baseDir,
    GltfSceneAsset& outAsset,
    std::string* outError) {
    outAsset = GltfSceneAsset{};
    if (!bytes || size < 4u) {
        if (outError) *outError = "glTF buffer is empty";
        return false;
    }

    std::string_view jsonText;
    std::vector<std::uint8_t> glbBinChunk;

    std::uint32_t magic = 0;
    std::memcpy(&magic, bytes, 4u);
    if (magic == 0x46546C67u) {
        if (size < 20u) {
            if (outError) *outError = "Truncated GLB header";
            return false;
        }
        std::uint32_t version = 0;
        std::memcpy(&version, bytes + 4u, 4u);
        if (version != 2u) {
            if (outError) *outError = "Unsupported GLB version (expected 2)";
            return false;
        }
        std::size_t offset = 12u;
        while (offset + 8u <= size) {
            std::uint32_t chunkLen = 0, chunkType = 0;
            std::memcpy(&chunkLen, bytes + offset, 4u);
            std::memcpy(&chunkType, bytes + offset + 4u, 4u);
            offset += 8u;
            if (offset + chunkLen > size) {
                if (outError) *outError = "Truncated GLB chunk";
                return false;
            }
            if (chunkType == 0x4E4F534Au) {
                jsonText = std::string_view(reinterpret_cast<const char*>(bytes + offset), chunkLen);
            } else if (chunkType == 0x004E4942u) {
                glbBinChunk.assign(bytes + offset, bytes + offset + chunkLen);
            }
            offset += chunkLen;
        }
    } else {
        jsonText = std::string_view(reinterpret_cast<const char*>(bytes), size);
    }

    JsonVal root;
    MiniJsonParser parser(jsonText);
    if (!parser.Parse(root) || root.kind != JsonKind::Object) {
        if (outError) *outError = "Invalid glTF 2.0 JSON structure";
        return false;
    }

    // Resolve buffers
    std::vector<std::vector<std::uint8_t>> buffers;
    if (const JsonVal* bufsNode = root.Find("buffers"); bufsNode && bufsNode->kind == JsonKind::Array) {
        buffers.resize(bufsNode->arrVal.size());
        for (std::size_t i = 0; i < bufsNode->arrVal.size(); ++i) {
            const JsonVal& b = bufsNode->arrVal[i];
            if (const JsonVal* uriNode = b.Find("uri"); uriNode && uriNode->kind == JsonKind::String) {
                const std::string_view uri = uriNode->strVal;
                const std::size_t commaPos = uri.find(";base64,");
                if (uri.substr(0, 5) == "data:" && commaPos != std::string_view::npos) {
                    buffers[i] = TextureLoader::DecodeBase64(uri.substr(commaPos + 8u));
                } else {
                    if (!ReadFileBytes(baseDir / std::string(uri), buffers[i])) {
                        if (outError) *outError = "Failed to read external glTF buffer: " + std::string(uri);
                        return false;
                    }
                }
            } else if (i == 0 && !glbBinChunk.empty()) {
                buffers[0] = std::move(glbBinChunk);
            }
        }
    }

    const JsonVal* viewsNode = root.Find("bufferViews");
    const JsonVal* accsNode = root.Find("accessors");

    // Parse images (embedded data URI, bufferView, or external relative file)
    if (const JsonVal* imgsNode = root.Find("images"); imgsNode && imgsNode->kind == JsonKind::Array) {
        outAsset.images.resize(imgsNode->arrVal.size());
        for (std::size_t i = 0; i < imgsNode->arrVal.size(); ++i) {
            const JsonVal& im = imgsNode->arrVal[i];
            GltfTextureImage texImg{};
            if (const JsonVal* nm = im.Find("name"); nm && nm->kind == JsonKind::String) {
                texImg.name = nm->strVal;
            }
            if (const JsonVal* uriNode = im.Find("uri"); uriNode && uriNode->kind == JsonKind::String) {
                texImg.uri = uriNode->strVal;
                const std::string_view uriSv = texImg.uri;
                if (uriSv.substr(0, 5) == "data:") {
                    (void)TextureLoader::LoadFromDataUri(uriSv, texImg.image, nullptr);
                } else if (!uriSv.empty()) {
                    const std::filesystem::path imgPath = baseDir.empty()
                        ? std::filesystem::path(texImg.uri)
                        : (baseDir / texImg.uri);
                    (void)TextureLoader::LoadFromFile(imgPath, texImg.image, nullptr);
                }
            } else if (const JsonVal* bvNode = im.Find("bufferView"); bvNode && viewsNode && viewsNode->kind == JsonKind::Array) {
                const int bvIdx = bvNode->AsInt(-1);
                if (bvIdx >= 0 && static_cast<std::size_t>(bvIdx) < viewsNode->arrVal.size()) {
                    const JsonVal& bv = viewsNode->arrVal[static_cast<std::size_t>(bvIdx)];
                    const int bufIdx = bv.Find("buffer") ? bv.Find("buffer")->AsInt(-1) : -1;
                    const std::size_t byteOffset = static_cast<std::size_t>(bv.Find("byteOffset") ? bv.Find("byteOffset")->AsInt(0) : 0);
                    const std::size_t byteLength = static_cast<std::size_t>(bv.Find("byteLength") ? bv.Find("byteLength")->AsInt(0) : 0);
                    if (bufIdx >= 0 && static_cast<std::size_t>(bufIdx) < buffers.size()) {
                        const auto& buf = buffers[static_cast<std::size_t>(bufIdx)];
                        if (byteLength > 0u && byteOffset + byteLength <= buf.size()) {
                            (void)TextureLoader::LoadFromMemory(buf.data() + byteOffset, byteLength, texImg.image, nullptr);
                        }
                    }
                }
            }
            outAsset.images[i] = std::move(texImg);
        }
    }

    // Parse textures
    if (const JsonVal* texsNode = root.Find("textures"); texsNode && texsNode->kind == JsonKind::Array) {
        outAsset.textures.resize(texsNode->arrVal.size());
        for (std::size_t i = 0; i < texsNode->arrVal.size(); ++i) {
            const JsonVal& tx = texsNode->arrVal[i];
            GltfTextureRef ref{};
            if (const JsonVal* src = tx.Find("source")) ref.sourceImageIndex = src->AsInt(-1);
            if (const JsonVal* smp = tx.Find("sampler")) ref.samplerIndex = smp->AsInt(-1);
            outAsset.textures[i] = ref;
        }
    }

    // Parse materials
    std::vector<ParsedGltfMaterial> materials;
    if (const JsonVal* matsNode = root.Find("materials"); matsNode && matsNode->kind == JsonKind::Array) {
        materials.resize(matsNode->arrVal.size());
        for (std::size_t i = 0; i < matsNode->arrVal.size(); ++i) {
            const JsonVal& m = matsNode->arrVal[i];
            ParsedGltfMaterial pm{};
            if (const JsonVal* pbr = m.Find("pbrMetallicRoughness"); pbr && pbr->kind == JsonKind::Object) {
                if (const JsonVal* bcf = pbr->Find("baseColorFactor"); bcf && bcf->kind == JsonKind::Array && bcf->arrVal.size() >= 4u) {
                    for (int k = 0; k < 4; ++k) pm.rhiMat.baseColor[k] = bcf->arrVal[static_cast<std::size_t>(k)].AsFloat(1.0f);
                }
                if (const JsonVal* mf = pbr->Find("metallicFactor")) pm.rhiMat.metallic = mf->AsFloat(0.1f);
                if (const JsonVal* rf = pbr->Find("roughnessFactor")) pm.rhiMat.roughness = rf->AsFloat(0.6f);
                if (const JsonVal* bct = pbr->Find("baseColorTexture"); bct && bct->kind == JsonKind::Object) {
                    if (const JsonVal* idx = bct->Find("index")) pm.baseColorTexIdx = idx->AsInt(-1);
                }
                if (const JsonVal* mrt = pbr->Find("metallicRoughnessTexture"); mrt && mrt->kind == JsonKind::Object) {
                    if (const JsonVal* idx = mrt->Find("index")) pm.metallicRoughnessTexIdx = idx->AsInt(-1);
                }
            }
            if (const JsonVal* nt = m.Find("normalTexture"); nt && nt->kind == JsonKind::Object) {
                if (const JsonVal* idx = nt->Find("index")) pm.normalTexIdx = idx->AsInt(-1);
            }
            if (const JsonVal* et = m.Find("emissiveTexture"); et && et->kind == JsonKind::Object) {
                if (const JsonVal* idx = et->Find("index")) pm.emissiveTexIdx = idx->AsInt(-1);
            }
            if (const JsonVal* ef = m.Find("emissiveFactor"); ef && ef->kind == JsonKind::Array && ef->arrVal.size() >= 3u) {
                for (int k = 0; k < 3; ++k) pm.rhiMat.emissiveColor[k] = ef->arrVal[static_cast<std::size_t>(k)].AsFloat(0.0f);
            }
            if (const JsonVal* am = m.Find("alphaMode"); am && am->kind == JsonKind::String) {
                if (am->strVal == "BLEND") pm.rhiMat.alphaBlend = true;
            }
            if (const JsonVal* ds = m.Find("doubleSided"); ds && ds->kind == JsonKind::Bool) {
                pm.rhiMat.doubleSided = ds->boolVal;
            }
            materials[i] = std::move(pm);
        }
    }

    auto getAccessorSpan = [&](int accIdx, const std::uint8_t*& outPtr, std::size_t& outStride, std::size_t& outCount, int& outCompType, int* outNumComps = nullptr) -> bool {
        if (!viewsNode || !accsNode || accIdx < 0 || static_cast<std::size_t>(accIdx) >= accsNode->arrVal.size()) {
            return false;
        }
        const JsonVal& acc = accsNode->arrVal[static_cast<std::size_t>(accIdx)];
        const int viewIdx = acc.Find("bufferView") ? acc.Find("bufferView")->AsInt(-1) : -1;
        if (viewIdx < 0 || static_cast<std::size_t>(viewIdx) >= viewsNode->arrVal.size()) return false;
        const JsonVal& view = viewsNode->arrVal[static_cast<std::size_t>(viewIdx)];
        const int bufIdx = view.Find("buffer") ? view.Find("buffer")->AsInt(-1) : -1;
        if (bufIdx < 0 || static_cast<std::size_t>(bufIdx) >= buffers.size()) return false;

        const std::size_t viewOffset = static_cast<std::size_t>(view.Find("byteOffset") ? view.Find("byteOffset")->AsInt(0) : 0);
        const std::size_t accOffset = static_cast<std::size_t>(acc.Find("byteOffset") ? acc.Find("byteOffset")->AsInt(0) : 0);
        outCount = static_cast<std::size_t>(acc.Find("count") ? acc.Find("count")->AsInt(0) : 0);
        outCompType = acc.Find("componentType") ? acc.Find("componentType")->AsInt(0) : 0;

        const std::string typeStr = acc.Find("type") ? acc.Find("type")->strVal : "SCALAR";
        std::size_t compBytes = 4u;
        if (outCompType == 5121 || outCompType == 5120) compBytes = 1u;
        else if (outCompType == 5123 || outCompType == 5122) compBytes = 2u;
        std::size_t numComps = 1u;
        if (typeStr == "VEC2") numComps = 2u;
        else if (typeStr == "VEC3") numComps = 3u;
        else if (typeStr == "VEC4") numComps = 4u;
        if (outNumComps) *outNumComps = static_cast<int>(numComps);
        const std::size_t elemSize = compBytes * numComps;

        outStride = static_cast<std::size_t>(view.Find("byteStride") ? view.Find("byteStride")->AsInt(0) : 0);
        if (outStride == 0) outStride = elemSize;

        const auto& buf = buffers[static_cast<std::size_t>(bufIdx)];
        const std::size_t start = viewOffset + accOffset;
        if (outCount == 0 || start + (outCount - 1u) * outStride + elemSize > buf.size()) return false;
        outPtr = buf.data() + start;
        return true;
    };

    // Parse meshes
    if (const JsonVal* meshesNode = root.Find("meshes"); meshesNode && meshesNode->kind == JsonKind::Array) {
        for (const auto& m : meshesNode->arrVal) {
            MeshData mesh;
            if (const JsonVal* n = m.Find("name"); n && n->kind == JsonKind::String) {
                mesh.name = n->strVal;
            }
            const JsonVal* prims = m.Find("primitives");
            if (!prims || prims->kind != JsonKind::Array) continue;

            for (const auto& prim : prims->arrVal) {
                const JsonVal* attrs = prim.Find("attributes");
                if (!attrs || attrs->kind != JsonKind::Object) continue;
                const int posAcc = attrs->Find("POSITION") ? attrs->Find("POSITION")->AsInt(-1) : -1;
                const int nrmAcc = attrs->Find("NORMAL") ? attrs->Find("NORMAL")->AsInt(-1) : -1;
                const int uvAcc = attrs->Find("TEXCOORD_0") ? attrs->Find("TEXCOORD_0")->AsInt(-1) : -1;
                const int colAcc = attrs->Find("COLOR_0") ? attrs->Find("COLOR_0")->AsInt(-1) : -1;
                const int idxAcc = prim.Find("indices") ? prim.Find("indices")->AsInt(-1) : -1;
                const int matIdx = prim.Find("material") ? prim.Find("material")->AsInt(-1) : -1;

                if (matIdx >= 0 && static_cast<std::size_t>(matIdx) < materials.size()) {
                    const auto& pm = materials[static_cast<std::size_t>(matIdx)];
                    mesh.defaultMaterial = pm.rhiMat;
                    mesh.baseColorTextureIndex = pm.baseColorTexIdx;
                    mesh.normalTextureIndex = pm.normalTexIdx;
                    mesh.metallicRoughnessTextureIndex = pm.metallicRoughnessTexIdx;
                    mesh.emissiveTextureIndex = pm.emissiveTexIdx;
                }

                const std::uint8_t* posPtr = nullptr;
                std::size_t posStride = 0, vCount = 0;
                int posComp = 0;
                if (!getAccessorSpan(posAcc, posPtr, posStride, vCount, posComp) || posComp != 5126) {
                    continue;
                }

                const std::uint8_t* nrmPtr = nullptr;
                std::size_t nrmStride = 0, nrmCount = 0;
                int nrmComp = 0;
                const bool hasNrm = getAccessorSpan(nrmAcc, nrmPtr, nrmStride, nrmCount, nrmComp) && nrmComp == 5126 && nrmCount == vCount;

                const std::uint8_t* uvPtr = nullptr;
                std::size_t uvStride = 0, uvCount = 0;
                int uvComp = 0;
                const bool hasUv = getAccessorSpan(uvAcc, uvPtr, uvStride, uvCount, uvComp) && uvComp == 5126 && uvCount == vCount;

                const std::uint8_t* colPtr = nullptr;
                std::size_t colStride = 0, colCount = 0;
                int colComp = 0, colNumComps = 0;
                const bool hasCol = getAccessorSpan(colAcc, colPtr, colStride, colCount, colComp, &colNumComps) &&
                                    colComp == 5126 && colCount == vCount && (colNumComps == 3 || colNumComps == 4);

                const std::uint32_t baseVertex = static_cast<std::uint32_t>(mesh.vertices.size());
                mesh.vertices.resize(baseVertex + vCount);
                for (std::size_t vi = 0; vi < vCount; ++vi) {
                    RhiVertex rv{};
                    float p[3];
                    std::memcpy(p, posPtr + vi * posStride, 12u);
                    rv.px = p[0]; rv.py = p[1]; rv.pz = p[2];
                    if (hasNrm) {
                        float n[3];
                        std::memcpy(n, nrmPtr + vi * nrmStride, 12u);
                        rv.nx = n[0]; rv.ny = n[1]; rv.nz = n[2];
                    }
                    if (hasUv) {
                        float t[2];
                        std::memcpy(t, uvPtr + vi * uvStride, 8u);
                        rv.u = t[0]; rv.v = t[1];
                    }
                    if (hasCol) {
                        float c[4] = {1.0f, 1.0f, 1.0f, 1.0f};
                        std::memcpy(c, colPtr + vi * colStride, static_cast<std::size_t>(colNumComps) * 4u);
                        rv.r = c[0]; rv.g = c[1]; rv.b = c[2]; rv.a = c[3];
                    }
                    mesh.vertices[baseVertex + vi] = rv;
                }

                const std::uint8_t* idxPtr = nullptr;
                std::size_t idxStride = 0, idxCount = 0;
                int idxComp = 0;
                if (getAccessorSpan(idxAcc, idxPtr, idxStride, idxCount, idxComp)) {
                    for (std::size_t ii = 0; ii < idxCount; ++ii) {
                        std::uint32_t idxVal = 0;
                        if (idxComp == 5121) {
                            idxVal = *(idxPtr + ii * idxStride);
                        } else if (idxComp == 5123) {
                            std::uint16_t u16 = 0;
                            std::memcpy(&u16, idxPtr + ii * idxStride, 2u);
                            idxVal = u16;
                        } else if (idxComp == 5125) {
                            std::memcpy(&idxVal, idxPtr + ii * idxStride, 4u);
                        }
                        mesh.indices.push_back(baseVertex + idxVal);
                    }
                } else {
                    for (std::size_t ii = 0; ii < vCount; ++ii) {
                        mesh.indices.push_back(baseVertex + static_cast<std::uint32_t>(ii));
                    }
                }

                if (!hasNrm) {
                    for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
                        RhiVertex& a = mesh.vertices[mesh.indices[t]];
                        RhiVertex& b = mesh.vertices[mesh.indices[t + 1]];
                        RhiVertex& c = mesh.vertices[mesh.indices[t + 2]];
                        const float ux = b.px - a.px, uy = b.py - a.py, uz = b.pz - a.pz;
                        const float vx = c.px - a.px, vy = c.py - a.py, vz = c.pz - a.pz;
                        float nx = uy * vz - uz * vy;
                        float ny = uz * vx - ux * vz;
                        float nz = ux * vy - uy * vx;
                        const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
                        if (len > 1e-6f) { nx /= len; ny /= len; nz /= len; }
                        a.nx = b.nx = c.nx = nx;
                        a.ny = b.ny = c.ny = ny;
                        a.nz = b.nz = c.nz = nz;
                    }
                }
            }
            mesh.RecomputeBounds();
            outAsset.meshes.push_back(std::move(mesh));
        }
    }

    // Parse nodes + hierarchy
    if (const JsonVal* nodesNode = root.Find("nodes"); nodesNode && nodesNode->kind == JsonKind::Array) {
        outAsset.nodes.resize(nodesNode->arrVal.size());
        for (std::size_t i = 0; i < nodesNode->arrVal.size(); ++i) {
            const JsonVal& n = nodesNode->arrVal[i];
            GltfNodeData nd{};
            if (const JsonVal* nm = n.Find("name"); nm && nm->kind == JsonKind::String) nd.name = nm->strVal;
            if (const JsonVal* mi = n.Find("mesh")) nd.meshIndex = mi->AsInt(-1);
            if (const JsonVal* matNode = n.Find("matrix"); matNode && matNode->kind == JsonKind::Array && matNode->arrVal.size() >= 16u) {
                // glTF 2.0 stores matrices in column-major order; transpose to our row-major FloatMat4
                nd.hasLocalMatrix = true;
                for (int col = 0; col < 4; ++col) {
                    for (int row = 0; row < 4; ++row) {
                        nd.localMatrix.m[static_cast<std::size_t>(row * 4 + col)] =
                            matNode->arrVal[static_cast<std::size_t>(col * 4 + row)].AsFloat(row == col ? 1.0f : 0.0f);
                    }
                }
                nd.translation[0] = nd.localMatrix.m[3];
                nd.translation[1] = nd.localMatrix.m[7];
                nd.translation[2] = nd.localMatrix.m[11];
            } else {
                if (const JsonVal* tr = n.Find("translation"); tr && tr->kind == JsonKind::Array && tr->arrVal.size() >= 3u) {
                    for (int k = 0; k < 3; ++k) nd.translation[k] = tr->arrVal[static_cast<std::size_t>(k)].AsFloat(0.0f);
                }
                if (const JsonVal* rot = n.Find("rotation"); rot && rot->kind == JsonKind::Array && rot->arrVal.size() >= 4u) {
                    for (int k = 0; k < 4; ++k) nd.rotationQuat[k] = rot->arrVal[static_cast<std::size_t>(k)].AsFloat(k == 3 ? 1.0f : 0.0f);
                }
                if (const JsonVal* sc = n.Find("scale"); sc && sc->kind == JsonKind::Array && sc->arrVal.size() >= 3u) {
                    for (int k = 0; k < 3; ++k) nd.scale[k] = sc->arrVal[static_cast<std::size_t>(k)].AsFloat(1.0f);
                }
            }
            outAsset.nodes[i] = std::move(nd);
        }
        for (std::size_t i = 0; i < nodesNode->arrVal.size(); ++i) {
            if (const JsonVal* ch = nodesNode->arrVal[i].Find("children"); ch && ch->kind == JsonKind::Array) {
                for (const auto& c : ch->arrVal) {
                    const int cIdx = c.AsInt(-1);
                    if (cIdx >= 0 && static_cast<std::size_t>(cIdx) < outAsset.nodes.size()) {
                        outAsset.nodes[static_cast<std::size_t>(cIdx)].parentIndex = static_cast<int>(i);
                    }
                }
            }
        }
    }

    return !outAsset.meshes.empty();
}

MeshData GltfLoader::MakeCubeMesh(float extent) {
    const float h = extent * 0.5f;
    MeshData m;
    m.name = "Cube";
    auto addFace = [&](float nx, float ny, float nz,
                       float p0x, float p0y, float p0z,
                       float p1x, float p1y, float p1z,
                       float p2x, float p2y, float p2z,
                       float p3x, float p3y, float p3z) {
        const std::uint32_t base = static_cast<std::uint32_t>(m.vertices.size());
        m.vertices.push_back(RhiVertex{p0x, p0y, p0z, nx, ny, nz, 0.0f, 0.0f});
        m.vertices.push_back(RhiVertex{p1x, p1y, p1z, nx, ny, nz, 1.0f, 0.0f});
        m.vertices.push_back(RhiVertex{p2x, p2y, p2z, nx, ny, nz, 1.0f, 1.0f});
        m.vertices.push_back(RhiVertex{p3x, p3y, p3z, nx, ny, nz, 0.0f, 1.0f});
        m.indices.insert(m.indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    };
    addFace(0, 0, 1,  -h, -h,  h,   h, -h,  h,   h,  h,  h,  -h,  h,  h);
    addFace(0, 0, -1,  h, -h, -h,  -h, -h, -h,  -h,  h, -h,   h,  h, -h);
    addFace(0, 1, 0,  -h,  h,  h,   h,  h,  h,   h,  h, -h,  -h,  h, -h);
    addFace(0, -1, 0, -h, -h, -h,   h, -h, -h,   h, -h,  h,  -h, -h,  h);
    addFace(1, 0, 0,   h, -h,  h,   h, -h, -h,   h,  h, -h,   h,  h,  h);
    addFace(-1, 0, 0, -h, -h, -h,  -h, -h,  h,  -h,  h,  h,  -h,  h, -h);
    m.RecomputeBounds();
    return m;
}

MeshData GltfLoader::MakeSphereMesh(float radius, int rings, int sectors) {
    MeshData m;
    m.name = "Sphere";
    constexpr float kPi = 3.1415926535f;
    rings = std::max(4, rings);
    sectors = std::max(6, sectors);
    for (int r = 0; r <= rings; ++r) {
        const float v = static_cast<float>(r) / static_cast<float>(rings);
        const float phi = v * kPi;
        const float sinPhi = std::sin(phi);
        const float cosPhi = std::cos(phi);
        for (int s = 0; s <= sectors; ++s) {
            const float u = static_cast<float>(s) / static_cast<float>(sectors);
            const float theta = u * 2.0f * kPi;
            const float nx = sinPhi * std::cos(theta);
            const float ny = cosPhi;
            const float nz = sinPhi * std::sin(theta);
            m.vertices.push_back(RhiVertex{nx * radius, ny * radius, nz * radius, nx, ny, nz, u, v});
        }
    }
    const int stride = sectors + 1;
    for (int r = 0; r < rings; ++r) {
        for (int s = 0; s < sectors; ++s) {
            const std::uint32_t i0 = static_cast<std::uint32_t>(r * stride + s);
            const std::uint32_t i1 = i0 + 1u;
            const std::uint32_t i2 = static_cast<std::uint32_t>((r + 1) * stride + s);
            const std::uint32_t i3 = i2 + 1u;
            m.indices.insert(m.indices.end(), {i0, i2, i1, i1, i2, i3});
        }
    }
    m.RecomputeBounds();
    return m;
}

MeshData GltfLoader::MakePlaneMesh(float size) {
    const float h = size * 0.5f;
    MeshData m;
    m.name = "Plane";
    m.vertices = {
        RhiVertex{-h, 0.0f,  h, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f},
        RhiVertex{ h, 0.0f,  h, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f},
        RhiVertex{ h, 0.0f, -h, 0.0f, 1.0f, 0.0f, 1.0f, 0.0f},
        RhiVertex{-h, 0.0f, -h, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f},
    };
    m.indices = {0, 1, 2, 0, 2, 3};
    m.RecomputeBounds();
    return m;
}

MeshData GltfLoader::MakeSpriteQuadMesh(float width, float height) {
    const float hw = width * 0.5f;
    const float hh = height * 0.5f;
    MeshData m;
    m.name = "SpriteQuad";
    m.defaultMaterial.unlit = true;
    m.defaultMaterial.alphaBlend = true;
    m.defaultMaterial.doubleSided = true;
    m.vertices = {
        RhiVertex{-hw, -hh, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f},
        RhiVertex{ hw, -hh, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f},
        RhiVertex{ hw,  hh, 0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f},
        RhiVertex{-hw,  hh, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f},
    };
    m.indices = {0, 1, 2, 0, 2, 3};
    m.RecomputeBounds();
    return m;
}

} // namespace aero_engine
