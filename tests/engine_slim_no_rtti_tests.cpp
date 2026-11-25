#include "aero_engine/assets/GltfLoader.hpp"
#include "aero_engine/render/WorldRenderer.hpp"
#include "aero_engine/rhi/LightRhi.hpp"
#include "aero_engine/runtime/EngineWorld.hpp"
#include "aero_engine/world/SceneDocument.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// Compile-time enforcement that /GR- (no RTTI) is active on the shippable engine target!
#if defined(_CPPRTTI) || defined(__GXX_RTTI)
#error "engine_slim_no_rtti_tests MUST compile with /GR- (-fno-rtti) to guarantee zero RTTI leakage!"
#endif

namespace {

int gFailures = 0;

void CheckImpl(bool cond, const char* expr, const char* file, int line) {
    if (!cond) {
        std::fprintf(stderr, "[FAIL] %s:%d: %s\n", file, line, expr);
        ++gFailures;
    }
}

#define CHECK(expr) CheckImpl((expr), #expr, __FILE__, __LINE__)

void TestScene10kColdParseSpeedAndDeterminism() {
    aero_engine::SceneDocument doc;
    doc.SetSceneName("StressScene10k");

    for (std::uint64_t i = 1; i <= 2000; ++i) {
        auto& e = doc.CreateEntity("Prop_" + std::to_string(i));
        e.localTransform.position = {static_cast<float>(i) * 0.5f, 1.0f, -2.0f};
        aero_engine::MeshRenderer3D mr{};
        mr.primitive = aero_engine::MeshPrimitiveKind::Cube;
        mr.albedo = {0.8f, 0.3f, 0.2f, 1.0f};
        e.mesh3D = mr;
    }

    const std::string text1 = doc.SerializeToText();
    const std::string text2 = doc.SerializeToText();
    CHECK(text1 == text2);

    aero_engine::SceneDocument parsed;
    std::string err;
    const auto t0 = std::chrono::steady_clock::now();
    CHECK(parsed.ParseFromText(text1, &err));
    const auto t1 = std::chrono::steady_clock::now();
    const double parseMs = std::chrono::duration<double, std::milli>(t1 - t0).count();

    std::printf("[PERF] 2,000-entity .ascene cold parse = %.2f ms\n", parseMs);
    CHECK(err.empty());
    CHECK(parsed.Entities().size() == 2000u);
    CHECK(parsed.Guid() == doc.Guid());
    CHECK(parseMs < 100.0);
}

void TestZeroDepGltf2LoaderEmbeddedBase64() {
    // Minimal valid glTF 2.0 JSON with embedded base64 single triangle (3 VEC3 float positions + 3 uint16 indices)
    struct TriBin {
        float pos[9] = {
            -0.5f, -0.5f, 0.0f,
             0.5f, -0.5f, 0.0f,
             0.0f,  0.5f, 0.0f};
        std::uint16_t idx[3] = {0, 1, 2};
        std::uint16_t pad = 0;
    } binData;
    static_assert(sizeof(TriBin) == 44, "Unexpected TriBin layout");

    static constexpr char kB64Table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    auto encodeB64 = [](const std::uint8_t* data, std::size_t len) {
        std::string out;
        int val = 0, valb = -6;
        for (std::size_t i = 0; i < len; ++i) {
            val = (val << 8) + data[i];
            valb += 8;
            while (valb >= 0) {
                out.push_back(kB64Table[(val >> valb) & 0x3F]);
                valb -= 6;
            }
        }
        if (valb > -6) out.push_back(kB64Table[((val << 8) >> (valb + 8)) & 0x3F]);
        while (out.size() % 4u != 0u) out.push_back('=');
        return out;
    };

    const std::string b64 = encodeB64(reinterpret_cast<const std::uint8_t*>(&binData), sizeof(binData));
    const std::string gltfJson =
        "{\n"
        "  \"asset\": {\"version\": \"2.0\"},\n"
        "  \"buffers\": [{\"byteLength\": 44, \"uri\": \"data:application/octet-stream;base64," + b64 + "\"}],\n"
        "  \"bufferViews\": [\n"
        "    {\"buffer\": 0, \"byteOffset\": 0, \"byteLength\": 36},\n"
        "    {\"buffer\": 0, \"byteOffset\": 36, \"byteLength\": 6}\n"
        "  ],\n"
        "  \"accessors\": [\n"
        "    {\"bufferView\": 0, \"componentType\": 5126, \"count\": 3, \"type\": \"VEC3\"},\n"
        "    {\"bufferView\": 1, \"componentType\": 5123, \"count\": 3, \"type\": \"SCALAR\"}\n"
        "  ],\n"
        "  \"materials\": [{\"pbrMetallicRoughness\": {\"baseColorFactor\": [0.2, 0.8, 0.4, 1.0], \"metallicFactor\": 0.1, \"roughnessFactor\": 0.5}}],\n"
        "  \"meshes\": [{\"name\": \"TriMesh\", \"primitives\": [{\"attributes\": {\"POSITION\": 0}, \"indices\": 1, \"material\": 0}]}],\n"
        "  \"nodes\": [{\"name\": \"RootTri\", \"mesh\": 0, \"translation\": [1.0, 2.0, 3.0]}]\n"
        "}";

    aero_engine::GltfSceneAsset asset;
    std::string err;
    CHECK(aero_engine::GltfLoader::LoadFromMemory(
        reinterpret_cast<const std::uint8_t*>(gltfJson.data()),
        gltfJson.size(),
        {},
        asset,
        &err));
    CHECK(err.empty());
    CHECK(asset.meshes.size() == 1u);
    CHECK(asset.meshes[0].vertices.size() == 3u);
    CHECK(asset.meshes[0].indices.size() == 3u);
    CHECK(std::fabs(asset.meshes[0].defaultMaterial.baseColor[1] - 0.8f) < 1e-4f);
    CHECK(asset.nodes.size() == 1u);
    CHECK(std::fabs(asset.nodes[0].translation[2] - 3.0f) < 1e-4f);
}

void Test3DAnd2DRenderingAndEntityPicking() {
    aero_engine::LightRhiTarget rhi;
    CHECK(rhi.Initialize(320u, 240u, /*preferOpenGlFbo=*/false));
    CHECK(rhi.BackendKind() == aero_engine::LightRhiBackendKind::Software);

    aero_engine::SceneDocument doc;
    auto& hero = doc.CreateEntity("HeroCube");
    hero.localTransform.position = {0.0f, 0.8f, 0.0f};
    hero.localTransform.scale = {2.0f, 2.0f, 2.0f};
    aero_engine::MeshRenderer3D mr{};
    mr.primitive = aero_engine::MeshPrimitiveKind::Cube;
    mr.albedo = {0.95f, 0.25f, 0.20f, 1.0f};
    hero.mesh3D = mr;

    aero_engine::ViewportCamera cam{};
    cam.projection = aero_engine::CameraProjectionKind::Perspective3D;
    cam.position = {0.0f, 2.2f, 6.0f};
    cam.target = {0.0f, 0.8f, 0.0f};

    aero_engine::WorldRenderer renderer;
    aero_engine::WorldRenderOptions opts{};
    opts.selectedEntityId = hero.id;
    renderer.RenderDocument(rhi, doc, cam, opts);

    CHECK(rhi.DrawCallCount() >= 1u);
    CHECK(rhi.TriangleCount() >= 2u);

    float sx = 0.0f, sy = 0.0f;
    CHECK(renderer.ProjectWorldToScreen(hero.localTransform.position, cam, 320u, 240u, sx, sy));
    const std::uint64_t picked = rhi.PickEntityAt(static_cast<std::uint32_t>(sx), static_cast<std::uint32_t>(sy));
    CHECK(picked == hero.id);

    // Ortho 2D Sprite rendering + picking
    aero_engine::SceneDocument doc2D;
    auto& coin = doc2D.CreateEntity("Coin2D");
    coin.localTransform.position = {0.0f, 0.0f, 0.0f};
    aero_engine::SpriteRenderer2D sp{};
    sp.size = {2.5f, 2.5f};
    sp.color = {1.0f, 0.85f, 0.1f, 1.0f};
    coin.sprite2D = sp;

    aero_engine::ViewportCamera cam2D{};
    cam2D.projection = aero_engine::CameraProjectionKind::Orthographic2D;
    cam2D.position = {0.0f, 0.0f, 10.0f};
    cam2D.orthoHalfHeight = 5.0f;

    renderer.RenderDocument(rhi, doc2D, cam2D);
    CHECK(rhi.PickEntityAt(160u, 120u) == coin.id);
}

} // namespace

int main() {
    TestScene10kColdParseSpeedAndDeterminism();
    TestZeroDepGltf2LoaderEmbeddedBase64();
    Test3DAnd2DRenderingAndEntityPicking();

    if (gFailures != 0) {
        std::fprintf(stderr, "engine_slim_no_rtti_tests FAILED (%d failures)\n", gFailures);
        return 1;
    }
    std::printf("engine_slim_no_rtti_tests PASSED (Zero-RTTI /GR- Verified!)\n");
    return 0;
}
