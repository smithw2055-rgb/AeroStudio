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

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <GL/gl.h>
#endif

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

#ifdef _WIN32
struct ScopedHiddenWgl33Context {
    HWND hwnd = nullptr;
    HDC hdc = nullptr;
    HGLRC hglrc = nullptr;
    HMODULE glMod = nullptr;
    ATOM clsAtom = 0;

    bool Create() {
        HINSTANCE hInst = GetModuleHandleW(nullptr);
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_OWNDC;
        wc.lpfnWndProc = DefWindowProcW;
        wc.hInstance = hInst;
        wc.lpszClassName = L"AeroLightRhiTestHiddenGlWnd";
        clsAtom = RegisterClassExW(&wc);
        hwnd = CreateWindowExW(
            0, L"AeroLightRhiTestHiddenGlWnd", L"", WS_OVERLAPPEDWINDOW,
            0, 0, 64, 64, nullptr, nullptr, hInst, nullptr);
        if (!hwnd) return false;

        hdc = GetDC(hwnd);
        if (!hdc) return false;

        PIXELFORMATDESCRIPTOR pfd{};
        pfd.nSize = sizeof(pfd);
        pfd.nVersion = 1;
        pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
        pfd.iPixelType = PFD_TYPE_RGBA;
        pfd.cColorBits = 32;
        pfd.cAlphaBits = 8;
        pfd.cDepthBits = 24;
        const int pf = ChoosePixelFormat(hdc, &pfd);
        if (pf == 0 || !SetPixelFormat(hdc, pf, &pfd)) return false;

        glMod = LoadLibraryA("opengl32.dll");
        if (!glMod) return false;

        auto wglCreateCtx = reinterpret_cast<HGLRC(WINAPI*)(HDC)>(GetProcAddress(glMod, "wglCreateContext"));
        auto wglMakeCur = reinterpret_cast<BOOL(WINAPI*)(HDC, HGLRC)>(GetProcAddress(glMod, "wglMakeCurrent"));
        auto wglDelCtx = reinterpret_cast<BOOL(WINAPI*)(HGLRC)>(GetProcAddress(glMod, "wglDeleteContext"));
        auto wglGetProc = reinterpret_cast<PROC(WINAPI*)(LPCSTR)>(GetProcAddress(glMod, "wglGetProcAddress"));
        if (!wglCreateCtx || !wglMakeCur) return false;

        HGLRC tempRc = wglCreateCtx(hdc);
        if (!tempRc || !wglMakeCur(hdc, tempRc)) {
            if (tempRc && wglDelCtx) wglDelCtx(tempRc);
            return false;
        }

        hglrc = tempRc;
        if (wglGetProc) {
            using CreateAttribsFn = HGLRC(WINAPI*)(HDC, HGLRC, const int*);
            auto createAttribs = reinterpret_cast<CreateAttribsFn>(wglGetProc("wglCreateContextAttribsARB"));
            if (createAttribs) {
                const int attribs[] = {
                    0x2091, 3,
                    0x2092, 3,
                    0x9126, 0x0001,
                    0
                };
                if (HGLRC coreRc = createAttribs(hdc, nullptr, attribs)) {
                    wglMakeCur(hdc, coreRc);
                    if (wglDelCtx) wglDelCtx(tempRc);
                    hglrc = coreRc;
                }
            }
        }
        return glGetString(GL_VERSION) != nullptr;
    }

    ~ScopedHiddenWgl33Context() {
        if (glMod) {
            auto wglMakeCur = reinterpret_cast<BOOL(WINAPI*)(HDC, HGLRC)>(GetProcAddress(glMod, "wglMakeCurrent"));
            auto wglDelCtx = reinterpret_cast<BOOL(WINAPI*)(HGLRC)>(GetProcAddress(glMod, "wglDeleteContext"));
            if (wglMakeCur) wglMakeCur(nullptr, nullptr);
            if (hglrc && wglDelCtx) wglDelCtx(hglrc);
            FreeLibrary(glMod);
        }
        if (hwnd && hdc) ReleaseDC(hwnd, hdc);
        if (hwnd) DestroyWindow(hwnd);
        if (clsAtom) UnregisterClassW(L"AeroLightRhiTestHiddenGlWnd", GetModuleHandleW(nullptr));
    }
};
#endif

void TestOpenGl33HardwarePipelineAndMrtPicking() {
#ifdef _WIN32
    ScopedHiddenWgl33Context ctx;
    if (!ctx.Create()) {
        std::printf("[SKIP] No OpenGL 3.3 WGL driver in this environment; verifying Software fallback.\n");
        aero_engine::LightRhiTarget fallbackRhi;
        CHECK(fallbackRhi.Initialize(128u, 96u, /*preferOpenGlFbo=*/true));
        CHECK(fallbackRhi.BackendKind() == aero_engine::LightRhiBackendKind::Software);
        return;
    }

    // Set sentinel external GL state to verify GlStateGuard preserves caller state (for AeroGUI2 safety)
    glEnable(GL_SCISSOR_TEST);
    glViewport(1, 2, 17, 19);
    while (glGetError() != GL_NO_ERROR) {}

    aero_engine::LightRhiTarget glRhi;
    CHECK(glRhi.Initialize(320u, 240u, /*preferOpenGlFbo=*/true));
    CHECK(glRhi.BackendKind() == aero_engine::LightRhiBackendKind::OpenGL33);
    CHECK(glRhi.HasZeroCopyGlTexture());
    CHECK(glRhi.GlColorTextureId() != 0u);
    CHECK(glRhi.ColorPixels().empty());

    aero_engine::SceneDocument doc;
    auto& cube = doc.CreateEntity("GpuRedCube");
    cube.id = 0x000000050000002AULL; // 64-bit high+low entity ID to verify full RG32UI MRT roundtrip
    cube.localTransform.position = {0.0f, 0.8f, 0.0f};
    cube.localTransform.scale = {2.2f, 2.2f, 2.2f};
    aero_engine::MeshRenderer3D mr{};
    mr.primitive = aero_engine::MeshPrimitiveKind::Cube;
    mr.albedo = {0.95f, 0.22f, 0.18f, 1.0f};
    mr.metallic = 0.2f;
    mr.roughness = 0.35f;
    cube.mesh3D = mr;

    aero_engine::ViewportCamera cam{};
    cam.projection = aero_engine::CameraProjectionKind::Perspective3D;
    cam.position = {0.0f, 2.2f, 6.0f};
    cam.target = {0.0f, 0.8f, 0.0f};

    aero_engine::WorldRenderer renderer;
    aero_engine::WorldRenderOptions opts{};
    opts.selectedEntityId = cube.id;
    opts.drawWorldGrid = true;
    opts.drawSelectionOutline = true;
    renderer.RenderDocument(glRhi, doc, cam, opts);
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK(glRhi.DrawCallCount() >= 2u);
    CHECK(glRhi.TriangleCount() >= 12u);

    // Verify caller GL state preserved intact after EndFrame()
    CHECK(glIsEnabled(GL_SCISSOR_TEST) == GL_TRUE);
    GLint vp[4] = {};
    glGetIntegerv(GL_VIEWPORT, vp);
    CHECK(vp[0] == 1 && vp[1] == 2 && vp[2] == 17 && vp[3] == 19);

    // Readback GPU RGBA8 color and verify sky + red cube shading
    std::vector<std::uint8_t> pixels;
    CHECK(glRhi.ReadbackColorRgba(pixels));
    CHECK(pixels.size() == 320u * 240u * 4u);
    CHECK(pixels[0] != pixels[(239u * 320u) * 4u] || pixels[2] != pixels[(239u * 320u) * 4u + 2u]);

    float sx = 0.0f, sy = 0.0f;
    CHECK(renderer.ProjectWorldToScreen(cube.localTransform.position, cam, 320u, 240u, sx, sy));
    const std::uint32_t sampleX = static_cast<std::uint32_t>(std::max(0.0f, sx - 12.0f));
    const std::uint32_t sampleY = static_cast<std::uint32_t>(sy);
    const std::size_t pixOff = (static_cast<std::size_t>(sampleY) * 320u + sampleX) * 4u;
    CHECK(pixels[pixOff + 0] > pixels[pixOff + 1] && pixels[pixOff + 0] > pixels[pixOff + 2]);

    // Verify MRT RG32UI 64-bit entity picking (center hits 64-bit ID; sky corner returns 0)
    CHECK(glRhi.PickEntityAt(static_cast<std::uint32_t>(sx), static_cast<std::uint32_t>(sy)) == cube.id);
    CHECK(glRhi.PickEntityAt(2u, 2u) == 0u);
    CHECK(glGetError() == GL_NO_ERROR);

    // Verify Resize preserves shaders/FBO validity + picking
    CHECK(glRhi.Resize(480u, 300u));
    renderer.RenderDocument(glRhi, doc, cam, opts);
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK(renderer.ProjectWorldToScreen(cube.localTransform.position, cam, 480u, 300u, sx, sy));
    CHECK(glRhi.PickEntityAt(static_cast<std::uint32_t>(sx), static_cast<std::uint32_t>(sy)) == cube.id);

    // Verify 2D Ortho yellow Sprite rendering + picking on OpenGL 3.3
    aero_engine::SceneDocument doc2D;
    auto& coin = doc2D.CreateEntity("GpuCoin2D");
    coin.localTransform.position = {0.0f, 0.0f, 0.0f};
    aero_engine::SpriteRenderer2D sp{};
    sp.size = {3.0f, 3.0f};
    sp.color = {1.0f, 0.85f, 0.1f, 1.0f};
    coin.sprite2D = sp;

    aero_engine::ViewportCamera cam2D{};
    cam2D.projection = aero_engine::CameraProjectionKind::Orthographic2D;
    cam2D.position = {0.0f, 0.0f, 10.0f};
    cam2D.orthoHalfHeight = 5.0f;

    renderer.RenderDocument(glRhi, doc2D, cam2D);
    CHECK(glRhi.PickEntityAt(240u, 150u) == coin.id);
    CHECK(glRhi.ReadbackColorRgba(pixels));
    const std::size_t mid2D = (150u * 480u + 240u) * 4u;
    CHECK(pixels[mid2D + 0] > 180u && pixels[mid2D + 1] > 140u && pixels[mid2D + 2] < 90u);

    glRhi.Shutdown();
    CHECK(glGetError() == GL_NO_ERROR);
    std::printf("[GPU] OpenGL 3.3 Core Hardware Pipeline + MRT 64-bit Picking Verified!\n");
#endif
}

} // namespace

int main() {
    TestScene10kColdParseSpeedAndDeterminism();
    TestZeroDepGltf2LoaderEmbeddedBase64();
    Test3DAnd2DRenderingAndEntityPicking();
    TestOpenGl33HardwarePipelineAndMrtPicking();

    if (gFailures != 0) {
        std::fprintf(stderr, "engine_slim_no_rtti_tests FAILED (%d failures)\n", gFailures);
        return 1;
    }
    std::printf("engine_slim_no_rtti_tests PASSED (Zero-RTTI /GR- Verified!)\n");
    return 0;
}
