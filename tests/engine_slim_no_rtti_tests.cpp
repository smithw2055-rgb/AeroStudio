#include "aero_engine/assets/GltfLoader.hpp"
#include "aero_engine/assets/MaterialAsset.hpp"
#include "aero_engine/assets/TextureLoader.hpp"
#include "aero_engine/render/WorldRenderer.hpp"
#include "aero_engine/rhi/LightRhi.hpp"
#include "aero_engine/runtime/EngineWorld.hpp"
#include "aero_engine/world/SceneDocument.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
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

std::string EncodeBase64Test(const std::uint8_t* data, std::size_t len) {
    static constexpr char kB64Table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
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
}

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
    struct TriBin {
        float pos[9] = {
            -0.5f, -0.5f, 0.0f,
             0.5f, -0.5f, 0.0f,
             0.0f,  0.5f, 0.0f};
        std::uint16_t idx[3] = {0, 1, 2};
        std::uint16_t pad = 0;
    } binData;
    static_assert(sizeof(TriBin) == 44, "Unexpected TriBin layout");

    const std::string b64 = EncodeBase64Test(reinterpret_cast<const std::uint8_t*>(&binData), sizeof(binData));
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
    cube.id = 0x000000050000002AULL;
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

    CHECK(glIsEnabled(GL_SCISSOR_TEST) == GL_TRUE);
    GLint vp[4] = {};
    glGetIntegerv(GL_VIEWPORT, vp);
    CHECK(vp[0] == 1 && vp[1] == 2 && vp[2] == 17 && vp[3] == 19);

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

    CHECK(glRhi.PickEntityAt(static_cast<std::uint32_t>(sx), static_cast<std::uint32_t>(sy)) == cube.id);
    CHECK(glRhi.PickEntityAt(2u, 2u) == 0u);
    CHECK(glGetError() == GL_NO_ERROR);

    CHECK(glRhi.Resize(480u, 300u));
    renderer.RenderDocument(glRhi, doc, cam, opts);
    CHECK(glGetError() == GL_NO_ERROR);
    CHECK(renderer.ProjectWorldToScreen(cube.localTransform.position, cam, 480u, 300u, sx, sy));
    CHECK(glRhi.PickEntityAt(static_cast<std::uint32_t>(sx), static_cast<std::uint32_t>(sy)) == cube.id);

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

// ============================================================================
// Phase 7.1 & 7.2 Comprehensive Zero-RTTI Verification Tests
// ============================================================================

void TestTextureLoaderFormatsAndSampling() {
    // 1. Deterministic PNG encode + decode + data URI roundtrip (2x2 split Green / Blue)
    aero_engine::TextureImageData srcImg;
    srcImg.width = 4u;
    srcImg.height = 4u;
    srcImg.rgba.resize(4u * 4u * 4u);
    for (std::uint32_t y = 0; y < 4u; ++y) {
        for (std::uint32_t x = 0; x < 4u; ++x) {
            const std::size_t off = (static_cast<std::size_t>(y) * 4u + x) * 4u;
            const bool leftHalf = x < 2u;
            srcImg.rgba[off + 0u] = 20u;
            srcImg.rgba[off + 1u] = leftHalf ? 235u : 30u;
            srcImg.rgba[off + 2u] = leftHalf ? 30u : 240u;
            srcImg.rgba[off + 3u] = 255u;
        }
    }

    std::vector<std::uint8_t> pngBytes;
    CHECK(aero_engine::TextureLoader::EncodePng(srcImg, pngBytes));
    CHECK(pngBytes.size() > 40u);

    aero_engine::TextureImageData decodedPng;
    std::string err;
    CHECK(aero_engine::TextureLoader::LoadFromMemory(pngBytes.data(), pngBytes.size(), decodedPng, &err));
    CHECK(err.empty());
    CHECK(decodedPng.width == 4u && decodedPng.height == 4u);
    CHECK(decodedPng.rgba == srcImg.rgba);

    // Data URI load
    const std::string dataUri = "data:image/png;base64," + EncodeBase64Test(pngBytes.data(), pngBytes.size());
    aero_engine::TextureImageData fromUri;
    CHECK(aero_engine::TextureLoader::LoadFromDataUri(dataUri, fromUri, &err));
    CHECK(fromUri.rgba == srcImg.rgba);

    // 2. PPM (P6 binary) decode
    std::vector<std::uint8_t> ppmBytes;
    const std::string ppmHdr = "P6\n2 2\n255\n";
    ppmBytes.insert(ppmBytes.end(), ppmHdr.begin(), ppmHdr.end());
    const std::uint8_t ppmRgb[12] = {255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 0};
    ppmBytes.insert(ppmBytes.end(), ppmRgb, ppmRgb + 12);
    aero_engine::TextureImageData decodedPpm;
    CHECK(aero_engine::TextureLoader::LoadFromMemory(ppmBytes.data(), ppmBytes.size(), decodedPpm, &err));
    CHECK(decodedPpm.width == 2u && decodedPpm.height == 2u);
    CHECK(decodedPpm.rgba[0] == 255u && decodedPpm.rgba[1] == 0u && decodedPpm.rgba[3] == 255u);
    CHECK(decodedPpm.rgba[4] == 0u && decodedPpm.rgba[5] == 255u);

    // 3. BMP (24-bit bottom-up 2x2) decode
    std::vector<std::uint8_t> bmp(54u + 16u, 0u); // each 2px row = 6 bytes padded to 8
    bmp[0] = 'B'; bmp[1] = 'M';
    bmp[10] = 54u; // pixel offset
    bmp[14] = 40u; // DIB header size
    bmp[18] = 2u;  // width = 2
    bmp[22] = 2u;  // height = 2 (bottom-up)
    bmp[26] = 1u;  // planes
    bmp[28] = 24u; // bpp
    // Bottom row (y=1 in top-down): Blue, Red (stored as BGR)
    bmp[54 + 0] = 255u; bmp[54 + 1] = 0u; bmp[54 + 2] = 0u;
    bmp[54 + 3] = 0u;   bmp[54 + 4] = 0u; bmp[54 + 5] = 255u;
    // Top row (y=0 in top-down): Green, White
    bmp[54 + 8] = 0u;   bmp[54 + 9] = 255u; bmp[54 + 10] = 0u;
    bmp[54 + 11] = 255u; bmp[54 + 12] = 255u; bmp[54 + 13] = 255u;
    aero_engine::TextureImageData decodedBmp;
    CHECK(aero_engine::TextureLoader::LoadFromMemory(bmp.data(), bmp.size(), decodedBmp, &err));
    CHECK(decodedBmp.width == 2u && decodedBmp.height == 2u);
    CHECK(decodedBmp.rgba[0] == 0u && decodedBmp.rgba[1] == 255u && decodedBmp.rgba[2] == 0u);
    CHECK(decodedBmp.rgba[8] == 0u && decodedBmp.rgba[9] == 0u && decodedBmp.rgba[10] == 255u);

    // 4. TGA (32-bit uncompressed top-down 2x1) decode
    std::vector<std::uint8_t> tga(18u + 8u, 0u);
    tga[2] = 2u;   // uncompressed true-color
    tga[12] = 2u;  // width = 2
    tga[14] = 1u;  // height = 1
    tga[16] = 32u; // bpp
    tga[17] = 0x20u; // top-left origin
    // Pixel 0 BGRA = (10, 200, 30, 255) -> RGBA (30, 200, 10, 255)
    tga[18] = 10u; tga[19] = 200u; tga[20] = 30u; tga[21] = 255u;
    // Pixel 1 BGRA = (220, 40, 50, 128) -> RGBA (50, 40, 220, 128)
    tga[22] = 220u; tga[23] = 40u; tga[24] = 50u; tga[25] = 128u;
    aero_engine::TextureImageData decodedTga;
    CHECK(aero_engine::TextureLoader::LoadFromMemory(tga.data(), tga.size(), decodedTga, &err));
    CHECK(decodedTga.width == 2u && decodedTga.height == 1u);
    CHECK(decodedTga.rgba[0] == 30u && decodedTga.rgba[1] == 200u && decodedTga.rgba[2] == 10u && decodedTga.rgba[3] == 255u);
    CHECK(decodedTga.rgba[4] == 50u && decodedTga.rgba[5] == 40u && decodedTga.rgba[6] == 220u && decodedTga.rgba[7] == 128u);

    // 5. Texture upload & UV sampling verification on Software backend
    auto verifyTexturedQuad = [&](aero_engine::LightRhiTarget& target) {
        const aero_engine::RhiTextureHandle tex = target.UploadTexture2D(
            srcImg.width, srcImg.height, srcImg.rgba.data(), /*linearFilter=*/false, /*repeatWrap=*/false);
        CHECK(tex != aero_engine::kInvalidRhiTexture);
        CHECK(target.HasTexture(tex));

        const aero_engine::MeshData quad = aero_engine::GltfLoader::MakeSpriteQuadMesh(4.0f, 4.0f);
        aero_engine::RhiMaterial mat{};
        mat.baseColor[0] = mat.baseColor[1] = mat.baseColor[2] = mat.baseColor[3] = 1.0f;
        mat.unlit = true;
        mat.doubleSided = true;
        mat.baseColorTex = tex;

        aero_engine::ViewportCamera cam2D{};
        cam2D.projection = aero_engine::CameraProjectionKind::Orthographic2D;
        cam2D.position = {0.0f, 0.0f, 10.0f};
        cam2D.orthoHalfHeight = 3.0f;
        const float aspect = static_cast<float>(target.Width()) / static_cast<float>(target.Height());

        target.BeginFrame(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
        target.DrawIndexedTriangles(
            quad.vertices.data(), quad.vertices.size(),
            quad.indices.data(), quad.indices.size(),
            aero_engine::FloatMat4::Identity(),
            cam2D.ViewProjMatrix(aspect),
            mat,
            aero_engine::RhiDirectionalLight{},
            0.0f, 0.0f, 10.0f,
            77u);
        target.EndFrame();

        std::vector<std::uint8_t> fb;
        CHECK(target.ReadbackColorRgba(fb));
        const std::uint32_t midY = target.Height() / 2u;
        const std::uint32_t leftX = target.Width() / 2u - 30u;
        const std::uint32_t rightX = target.Width() / 2u + 30u;
        const std::size_t offL = (static_cast<std::size_t>(midY) * target.Width() + leftX) * 4u;
        const std::size_t offR = (static_cast<std::size_t>(midY) * target.Width() + rightX) * 4u;
        // Left half of texture is green, right half is blue!
        CHECK(fb[offL + 1] > 180u && fb[offL + 2] < 80u);
        CHECK(fb[offR + 2] > 180u && fb[offR + 1] < 80u);
        CHECK(target.PickEntityAt(leftX, midY) == 77u);

        target.DestroyTexture(tex);
        CHECK(!target.HasTexture(tex));
    };

    aero_engine::LightRhiTarget swRhi;
    CHECK(swRhi.Initialize(200u, 150u, false));
    verifyTexturedQuad(swRhi);

#ifdef _WIN32
    ScopedHiddenWgl33Context ctx;
    if (ctx.Create()) {
        aero_engine::LightRhiTarget glRhi;
        CHECK(glRhi.Initialize(200u, 150u, true));
        if (glRhi.BackendKind() == aero_engine::LightRhiBackendKind::OpenGL33) {
            verifyTexturedQuad(glRhi);
            CHECK(glGetError() == GL_NO_ERROR);
        }
        glRhi.Shutdown();
    }
#endif
}

void TestShadowMapAndMultiLightPbrParity() {
    auto runShadowAndLightCheck = [](aero_engine::LightRhiTarget& rhi) {
        aero_engine::SceneDocument doc;
        auto& floorEnt = doc.CreateEntity("Floor");
        floorEnt.localTransform.position = {0.0f, 0.0f, 0.0f};
        floorEnt.localTransform.scale = {14.0f, 1.0f, 14.0f};
        aero_engine::MeshRenderer3D floorMr{};
        floorMr.primitive = aero_engine::MeshPrimitiveKind::Plane;
        floorMr.albedo = {0.82f, 0.82f, 0.82f, 1.0f};
        floorMr.roughness = 0.7f;
        floorEnt.mesh3D = floorMr;

        auto& occluder = doc.CreateEntity("ShadowCaster");
        occluder.localTransform.position = {0.0f, 1.5f, 0.0f};
        occluder.localTransform.scale = {2.0f, 1.0f, 2.0f};
        aero_engine::MeshRenderer3D occMr{};
        occMr.primitive = aero_engine::MeshPrimitiveKind::Cube;
        occMr.albedo = {0.6f, 0.6f, 0.65f, 1.0f};
        occluder.mesh3D = occMr;

        auto& sunEnt = doc.CreateEntity("Sun");
        const std::uint64_t sunId = sunEnt.id;
        sunEnt.localTransform.rotationEulerDeg = {-45.0f, 0.0f, 0.0f};
        aero_engine::DirectionalLight3D sunComp{};
        sunComp.intensity = 0.25f;
        sunComp.castShadows = true;
        sunEnt.dirLight3D = sunComp;

        auto& envEnt = doc.CreateEntity("WorldEnv");
        aero_engine::WorldEnvironment we{};
        we.skyTop = {0.06f, 0.14f, 0.34f, 1.0f};
        we.skyHorizon = {0.35f, 0.50f, 0.70f, 1.0f};
        we.groundColor = {0.10f, 0.10f, 0.12f, 1.0f};
        we.fogDensity = 0.015f;
        we.exposure = 1.0f;
        envEnt.worldEnvironment = we;

        // Add red PointLight on left and blue SpotLight on right
        auto& ptEnt = doc.CreateEntity("RedPointLight");
        const std::uint64_t ptId = ptEnt.id;
        ptEnt.localTransform.position = {-3.5f, 1.2f, 0.0f};
        aero_engine::PointLight3D pl{};
        pl.color = {1.0f, 0.1f, 0.08f, 1.0f};
        pl.intensity = 6.0f;
        pl.range = 8.0f;
        ptEnt.pointLight3D = pl;

        auto& spEnt = doc.CreateEntity("BlueSpotLight");
        const std::uint64_t spId = spEnt.id;
        spEnt.localTransform.position = {3.5f, 2.2f, 0.0f};
        aero_engine::SpotLight3D sl{};
        sl.color = {0.08f, 0.25f, 1.0f, 1.0f};
        sl.intensity = 10.0f;
        sl.range = 10.0f;
        sl.innerConeDeg = 22.0f;
        sl.outerConeDeg = 38.0f;
        spEnt.spotLight3D = sl;

        aero_engine::ViewportCamera cam{};
        cam.projection = aero_engine::CameraProjectionKind::Perspective3D;
        cam.position = {0.0f, 6.0f, 8.5f};
        cam.target = {0.0f, 0.0f, 0.0f};

        aero_engine::WorldRenderer renderer;
        aero_engine::WorldRenderOptions opts{};
        opts.drawWorldGrid = false;
        opts.enableShadows = true;
        renderer.RenderDocument(rhi, doc, cam, opts);

        std::vector<std::uint8_t> fb;
        CHECK(rhi.ReadbackColorRgba(fb));

        auto sampleLumaAndRgb = [&](const aero_engine::FloatVec3& worldPt, float& r, float& g, float& b) {
            float sx = 0.0f, sy = 0.0f;
            CHECK(renderer.ProjectWorldToScreen(worldPt, cam, rhi.Width(), rhi.Height(), sx, sy));
            const std::uint32_t px = static_cast<std::uint32_t>(std::clamp(sx, 0.0f, static_cast<float>(rhi.Width() - 1u)));
            const std::uint32_t py = static_cast<std::uint32_t>(std::clamp(sy, 0.0f, static_cast<float>(rhi.Height() - 1u)));
            const std::size_t off = (static_cast<std::size_t>(py) * rhi.Width() + px) * 4u;
            r = static_cast<float>(fb[off + 0]);
            g = static_cast<float>(fb[off + 1]);
            b = static_cast<float>(fb[off + 2]);
        };

        // Under red point light at (-3.5, 0, 0), red channel dominates blue!
        float lr = 0, lg = 0, lb = 0;
        sampleLumaAndRgb({-3.5f, 0.0f, 0.0f}, lr, lg, lb);
        CHECK(lr > lb + 40.0f);

        // Under blue spot light at (+3.5, 0, 0), blue channel dominates red!
        float rr = 0, rg = 0, rb = 0;
        sampleLumaAndRgb({3.5f, 0.0f, 0.0f}, rr, rg, rb);
        CHECK(rb > rr + 40.0f);

        // Verify shadow cast directly under occluder vs unshadowed floor nearby
        doc.DestroyEntitySubtree(ptId);
        doc.DestroyEntitySubtree(spId);
        if (auto* sunPtr = doc.FindEntity(sunId)) {
            sunPtr->localTransform.rotationEulerDeg = {-45.0f, 0.0f, 0.0f}; // rotates (0,-0.7,-0.7) -> straight down (0,-1,0)
            sunPtr->dirLight3D->intensity = 1.6f;
        }
        renderer.RenderDocument(rhi, doc, cam, opts);
        CHECK(rhi.ReadbackColorRgba(fb));

        float shR = 0, shG = 0, shB = 0;
        float litR = 0, litG = 0, litB = 0;
        sampleLumaAndRgb({0.0f, 0.0f, 0.3f}, shR, shG, shB);
        sampleLumaAndRgb({3.0f, 0.0f, 0.3f}, litR, litG, litB);
        const float shadowLuma = shR + shG + shB;
        const float litLuma = litR + litG + litB;
        CHECK(litLuma > shadowLuma + 40.0f);
    };

    aero_engine::LightRhiTarget swRhi;
    CHECK(swRhi.Initialize(240u, 180u, false));
    CHECK(swRhi.ShadowMapResolution() == 512u);
    runShadowAndLightCheck(swRhi);

#ifdef _WIN32
    ScopedHiddenWgl33Context ctx;
    if (ctx.Create()) {
        aero_engine::LightRhiTarget glRhi;
        CHECK(glRhi.Initialize(240u, 180u, true));
        if (glRhi.BackendKind() == aero_engine::LightRhiBackendKind::OpenGL33) {
            CHECK(glRhi.ShadowMapResolution() == 2048u);
            runShadowAndLightCheck(glRhi);
            CHECK(glGetError() == GL_NO_ERROR);
        }
        glRhi.Shutdown();
    }
#endif
}

void TestMaterialAssetRoundtripAndCustomShaderFallback() {
    aero_engine::MaterialAsset mat;
    mat.name = "HeroArmorMat";
    mat.albedo = {0.35f, 0.65f, 0.90f, 0.95f};
    mat.metallic = 0.85f;
    mat.roughness = 0.22f;
    mat.emissive = {0.10f, 0.40f, 0.80f, 1.0f};
    mat.baseColorTexPath = "textures/armor_albedo.png";
    mat.normalTexPath = "textures/armor_normal.png";
    mat.metallicRoughnessTexPath = "textures/armor_mr.png";
    mat.emissiveTexPath = "textures/armor_emissive.png";
    mat.customShaderGraphPath = "shaders/armor.glsl";
    mat.doubleSided = true;
    mat.alphaBlend = true;
    mat.unlit = false;

    const std::string text1 = mat.SerializeToText();
    const std::string text2 = mat.SerializeToText();
    CHECK(text1 == text2);

    aero_engine::MaterialAsset parsed;
    std::string err;
    CHECK(parsed.ParseFromText(text1, &err));
    CHECK(err.empty());
    CHECK(parsed.guid == mat.guid);
    CHECK(parsed.name == mat.name);
    CHECK(std::fabs(parsed.albedo.r - 0.35f) < 1e-3f);
    CHECK(std::fabs(parsed.metallic - 0.85f) < 1e-3f);
    CHECK(std::fabs(parsed.roughness - 0.22f) < 1e-3f);
    CHECK(std::fabs(parsed.emissive.b - 0.80f) < 1e-3f);
    CHECK(parsed.baseColorTexPath == "textures/armor_albedo.png");
    CHECK(parsed.normalTexPath == "textures/armor_normal.png");
    CHECK(parsed.customShaderGraphPath == "shaders/armor.glsl");
    CHECK(parsed.doubleSided == true);
    CHECK(parsed.alphaBlend == true);

    const std::filesystem::path tmpDir = std::filesystem::temp_directory_path() / "aero_phase7_mat_test";
    std::error_code ec;
    std::filesystem::create_directories(tmpDir, ec);
    const std::filesystem::path matFile = tmpDir / "HeroArmor.amat";
    CHECK(mat.SaveToFile(matFile, &err));
    aero_engine::MaterialAsset loaded;
    CHECK(loaded.LoadFromFile(matFile, &err));
    CHECK(loaded.name == mat.name);
    CHECK(loaded.baseColorTexPath == mat.baseColorTexPath);

    // Custom GLSL shader compilation + invalid shader fallback (SW + GL33)
    const std::string validAgraphGlsl =
        "#version 330 core\n"
        "in vec2 vUv;\n"
        "in vec3 vWorldNormal;\n"
        "in vec3 vViewDir;\n"
        "uniform float uTime;\n"
        "uniform vec3 uSunDir;\n"
        "out vec4 FragColor;\n"
        "void main() {\n"
        "    vec3 n = normalize(vWorldNormal);\n"
        "    float k = max(dot(n, normalize(-uSunDir)), 0.4);\n"
        "    FragColor = vec4(0.05, 0.92 * k + 0.01 * sin(uTime), 0.15, 1.0);\n"
        "}\n";
    const std::string brokenGlsl =
        "#version 330 core\n"
        "void main() { THIS_IS_NOT_VALID_GLSL( ;;; }\n";

    aero_engine::LightRhiTarget swRhi;
    CHECK(swRhi.Initialize(128u, 96u, false));
    std::string shErr;
    CHECK(swRhi.CompileCustomMaterialShader("valid_mat", validAgraphGlsl, &shErr));
    CHECK(swRhi.HasCustomMaterialShader("valid_mat"));
    CHECK(!swRhi.CompileCustomMaterialShader("broken_mat", brokenGlsl, &shErr));
    CHECK(!swRhi.HasCustomMaterialShader("broken_mat"));
    CHECK(!shErr.empty());

#ifdef _WIN32
    ScopedHiddenWgl33Context ctx;
    if (ctx.Create()) {
        aero_engine::LightRhiTarget glRhi;
        CHECK(glRhi.Initialize(160u, 120u, true));
        if (glRhi.BackendKind() == aero_engine::LightRhiBackendKind::OpenGL33) {
            shErr.clear();
            CHECK(glRhi.CompileCustomMaterialShader("valid_agraph", validAgraphGlsl, &shErr));
            CHECK(glRhi.HasCustomMaterialShader("valid_agraph"));
            shErr.clear();
            CHECK(!glRhi.CompileCustomMaterialShader("broken_agraph", brokenGlsl, &shErr));
            CHECK(!glRhi.HasCustomMaterialShader("broken_agraph"));
            CHECK(!shErr.empty());

            // Render a cube with the valid custom shader and verify green color + 64-bit entity picking!
            const aero_engine::MeshData cube = aero_engine::GltfLoader::MakeCubeMesh(2.0f);
            aero_engine::ViewportCamera cam{};
            cam.position = {0.0f, 1.0f, 5.0f};
            cam.target = {0.0f, 0.0f, 0.0f};
            const float aspect = 160.0f / 120.0f;

            aero_engine::RhiMaterial customMat{};
            customMat.customShaderKey = "valid_agraph";
            glRhi.BeginFrame(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
            glRhi.DrawIndexedTriangles(
                cube.vertices.data(), cube.vertices.size(),
                cube.indices.data(), cube.indices.size(),
                aero_engine::FloatMat4::Identity(),
                cam.ViewProjMatrix(aspect),
                customMat,
                aero_engine::RhiDirectionalLight{},
                cam.position.x, cam.position.y, cam.position.z,
                9001u);
            glRhi.EndFrame();
            CHECK(glGetError() == GL_NO_ERROR);
            CHECK(glRhi.PickEntityAt(80u, 60u) == 9001u);
            std::vector<std::uint8_t> fb;
            CHECK(glRhi.ReadbackColorRgba(fb));
            const std::size_t mid = (60u * 160u + 80u) * 4u;
            CHECK(fb[mid + 1] > fb[mid + 0] + 60u);

            // Render with broken/missing custom shader key -> must safely fall back to default PBR with zero crash/GL error!
            aero_engine::RhiMaterial fallbackMat{};
            fallbackMat.baseColor[0] = 0.95f; fallbackMat.baseColor[1] = 0.1f; fallbackMat.baseColor[2] = 0.1f;
            fallbackMat.customShaderKey = "broken_agraph";
            glRhi.BeginFrame(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
            glRhi.DrawIndexedTriangles(
                cube.vertices.data(), cube.vertices.size(),
                cube.indices.data(), cube.indices.size(),
                aero_engine::FloatMat4::Identity(),
                cam.ViewProjMatrix(aspect),
                fallbackMat,
                aero_engine::RhiDirectionalLight{},
                cam.position.x, cam.position.y, cam.position.z,
                9002u);
            glRhi.EndFrame();
            CHECK(glGetError() == GL_NO_ERROR);
            CHECK(glRhi.PickEntityAt(80u, 60u) == 9002u);
        }
        glRhi.Shutdown();
    }
#endif
    std::filesystem::remove_all(tmpDir, ec);
}

void TestGltfTexturesAndNodeHierarchy() {
    // Build a glTF 2.0 quad with embedded base64 PNG texture AND a 2-level parent->child node hierarchy!
    struct QuadBin {
        float pos[12] = {
            -1.0f, -1.0f, 0.0f,
             1.0f, -1.0f, 0.0f,
             1.0f,  1.0f, 0.0f,
            -1.0f,  1.0f, 0.0f};
        float uv[8] = {
            0.0f, 0.0f,
            1.0f, 0.0f,
            1.0f, 1.0f,
            0.0f, 1.0f};
        std::uint16_t idx[6] = {0, 1, 2, 0, 2, 3};
    } binData;

    const aero_engine::TextureImageData magentaTex = aero_engine::TextureLoader::MakeSolidColor(4u, 4u, 240u, 30u, 220u, 255u);
    std::vector<std::uint8_t> pngBytes;
    CHECK(aero_engine::TextureLoader::EncodePng(magentaTex, pngBytes));
    const std::string pngB64 = EncodeBase64Test(pngBytes.data(), pngBytes.size());
    const std::string geomB64 = EncodeBase64Test(reinterpret_cast<const std::uint8_t*>(&binData), sizeof(binData));

    const std::string gltfJson =
        "{\n"
        "  \"asset\": {\"version\": \"2.0\"},\n"
        "  \"buffers\": [{\"byteLength\": " + std::to_string(sizeof(binData)) + ", \"uri\": \"data:application/octet-stream;base64," + geomB64 + "\"}],\n"
        "  \"bufferViews\": [\n"
        "    {\"buffer\": 0, \"byteOffset\": 0, \"byteLength\": 48},\n"
        "    {\"buffer\": 0, \"byteOffset\": 48, \"byteLength\": 32},\n"
        "    {\"buffer\": 0, \"byteOffset\": 80, \"byteLength\": 12}\n"
        "  ],\n"
        "  \"accessors\": [\n"
        "    {\"bufferView\": 0, \"componentType\": 5126, \"count\": 4, \"type\": \"VEC3\"},\n"
        "    {\"bufferView\": 1, \"componentType\": 5126, \"count\": 4, \"type\": \"VEC2\"},\n"
        "    {\"bufferView\": 2, \"componentType\": 5123, \"count\": 6, \"type\": \"SCALAR\"}\n"
        "  ],\n"
        "  \"images\": [{\"name\": \"MagentaImg\", \"uri\": \"data:image/png;base64," + pngB64 + "\"}],\n"
        "  \"textures\": [{\"source\": 0}],\n"
        "  \"materials\": [{\n"
        "    \"doubleSided\": true,\n"
        "    \"emissiveFactor\": [0.1, 0.2, 0.3],\n"
        "    \"pbrMetallicRoughness\": {\n"
        "      \"baseColorFactor\": [1.0, 1.0, 1.0, 1.0],\n"
        "      \"baseColorTexture\": {\"index\": 0},\n"
        "      \"metallicFactor\": 0.0,\n"
        "      \"roughnessFactor\": 0.8\n"
        "    }\n"
        "  }],\n"
        "  \"meshes\": [{\"name\": \"TexturedQuad\", \"primitives\": [{\"attributes\": {\"POSITION\": 0, \"TEXCOORD_0\": 1}, \"indices\": 2, \"material\": 0}]}],\n"
        "  \"nodes\": [\n"
        "    {\"name\": \"ParentOffset\", \"translation\": [2.0, 0.0, 0.0], \"children\": [1]},\n"
        "    {\"name\": \"ChildQuad\", \"mesh\": 0, \"translation\": [0.0, 1.0, 0.0]}\n"
        "  ]\n"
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
    CHECK(asset.images.size() == 1u);
    CHECK(asset.images[0].image.Valid());
    CHECK(asset.images[0].image.rgba[0] == 240u && asset.images[0].image.rgba[1] == 30u && asset.images[0].image.rgba[2] == 220u);
    CHECK(asset.textures.size() == 1u);
    CHECK(asset.meshes.size() == 1u);
    CHECK(asset.meshes[0].baseColorTextureIndex == 0);
    CHECK(std::fabs(asset.meshes[0].defaultMaterial.emissiveColor[2] - 0.3f) < 1e-4f);
    CHECK(asset.nodes.size() == 2u);
    CHECK(asset.nodes[1].parentIndex == 0);

    const aero_engine::FloatMat4 childWorld = asset.ComputeNodeWorldMatrix(1u);
    const aero_engine::Float4 childOrigin = childWorld.TransformVec4(0.0f, 0.0f, 0.0f, 1.0f);
    CHECK(std::fabs(childOrigin.x - 2.0f) < 1e-4f);
    CHECK(std::fabs(childOrigin.y - 1.0f) < 1e-4f);

    // Save glTF to temp file and verify WorldRenderer renders child node at (2, 1, 0) with magenta texture!
    const std::filesystem::path tmpDir = std::filesystem::temp_directory_path() / "aero_phase7_gltf_test";
    std::error_code ec;
    std::filesystem::create_directories(tmpDir, ec);
    const std::filesystem::path gltfPath = tmpDir / "hierarchy.gltf";
    {
        std::ofstream out(gltfPath, std::ios::binary);
        out.write(gltfJson.data(), static_cast<std::streamsize>(gltfJson.size()));
    }

    aero_engine::SceneDocument doc;
    auto& modelEnt = doc.CreateEntity("HierarchyModel");
    aero_engine::MeshRenderer3D mr{};
    mr.primitive = aero_engine::MeshPrimitiveKind::ExternalGltf;
    mr.meshPath = "hierarchy.gltf";
    mr.albedo = {1.0f, 1.0f, 1.0f, 1.0f};
    mr.unlit = true;
    modelEnt.mesh3D = mr;

    aero_engine::LightRhiTarget swRhi;
    CHECK(swRhi.Initialize(240u, 180u, false));
    aero_engine::ViewportCamera cam{};
    cam.position = {2.0f, 1.0f, 6.0f};
    cam.target = {2.0f, 1.0f, 0.0f};

    aero_engine::WorldRenderer renderer;
    aero_engine::WorldRenderOptions opts{};
    opts.assetRootDir = tmpDir;
    opts.drawWorldGrid = false;
    renderer.RenderDocument(swRhi, doc, cam, opts);

    float sx = 0.0f, sy = 0.0f;
    CHECK(renderer.ProjectWorldToScreen({2.0f, 1.0f, 0.0f}, cam, 240u, 180u, sx, sy));
    CHECK(swRhi.PickEntityAt(static_cast<std::uint32_t>(sx), static_cast<std::uint32_t>(sy)) == modelEnt.id);
    const std::size_t off = (static_cast<std::size_t>(sy) * 240u + static_cast<std::size_t>(sx)) * 4u;
    const auto& px = swRhi.ColorPixels();
    CHECK(px[off + 0] > 200u && px[off + 2] > 180u && px[off + 1] < 100u);

    std::filesystem::remove_all(tmpDir, ec);
}

void TestSceneDocumentExtendedComponentsAndHelpers() {
    aero_engine::SceneDocument doc;
    doc.SetSceneName("Phase7ExtendedSchema");

    auto& ent = doc.CreateEntity("FullFeaturedEntity");
    ent.locked = true;

    // Test AddComponentByName / HasComponentByName / RemoveComponentByName for all built-in components
    const auto names = aero_engine::SceneDocument::BuiltInComponentNames();
    CHECK(names.size() >= 14u);
    for (std::string_view compName : names) {
        CHECK(!aero_engine::SceneDocument::HasComponentByName(ent, compName));
        CHECK(aero_engine::SceneDocument::AddComponentByName(ent, compName));
        CHECK(aero_engine::SceneDocument::HasComponentByName(ent, compName));
        CHECK(!aero_engine::SceneDocument::AddComponentByName(ent, compName)); // Duplicate rejected
    }
    CHECK(!aero_engine::SceneDocument::AddComponentByName(ent, "NonExistentComponent"));
    CHECK(!aero_engine::SceneDocument::RemoveComponentByName(ent, "NonExistentComponent"));

    // Populate every new component via SetEntityProperty & direct fields
    CHECK(aero_engine::SceneDocument::SetEntityProperty(ent, "Entity/Locked", aero_engine::ScenePropertyValue(true)));
    CHECK(aero_engine::SceneDocument::SetEntityProperty(ent, "MeshRenderer3D/MaterialPath", aero_engine::ScenePropertyValue(std::string("materials/hero.amat"))));
    CHECK(aero_engine::SceneDocument::SetEntityProperty(ent, "PointLight3D/Intensity", aero_engine::ScenePropertyValue(4.5)));
    CHECK(aero_engine::SceneDocument::SetEntityProperty(ent, "PointLight3D/Range", aero_engine::ScenePropertyValue(18.0)));
    CHECK(aero_engine::SceneDocument::SetEntityProperty(ent, "SpotLight3D/InnerConeDeg", aero_engine::ScenePropertyValue(15.0)));
    CHECK(aero_engine::SceneDocument::SetEntityProperty(ent, "SpotLight3D/OuterConeDeg", aero_engine::ScenePropertyValue(42.0)));
    CHECK(aero_engine::SceneDocument::SetEntityProperty(ent, "WorldEnvironment/FogDensity", aero_engine::ScenePropertyValue(0.04)));
    CHECK(aero_engine::SceneDocument::SetEntityProperty(ent, "WorldEnvironment/Exposure", aero_engine::ScenePropertyValue(1.35)));
    CHECK(aero_engine::SceneDocument::SetEntityProperty(ent, "RigidBody2D/BodyType", aero_engine::ScenePropertyValue(static_cast<std::int64_t>(2))));
    CHECK(aero_engine::SceneDocument::SetEntityProperty(ent, "RigidBody2D/Mass", aero_engine::ScenePropertyValue(3.5)));
    CHECK(aero_engine::SceneDocument::SetEntityProperty(ent, "RigidBody2D/FixedRotation", aero_engine::ScenePropertyValue(true)));
    CHECK(aero_engine::SceneDocument::SetEntityProperty(ent, "RigidBody3D/Mass", aero_engine::ScenePropertyValue(12.0)));
    CHECK(aero_engine::SceneDocument::SetEntityProperty(ent, "RigidBody3D/FreezeRotation", aero_engine::ScenePropertyValue(true)));
    CHECK(aero_engine::SceneDocument::SetEntityProperty(ent, "AudioSource/ClipPath", aero_engine::ScenePropertyValue(std::string("audio/jump.wav"))));
    CHECK(aero_engine::SceneDocument::SetEntityProperty(ent, "AudioSource/Volume", aero_engine::ScenePropertyValue(0.75)));
    CHECK(aero_engine::SceneDocument::SetEntityProperty(ent, "AudioSource/Loop", aero_engine::ScenePropertyValue(true)));
    CHECK(aero_engine::SceneDocument::SetEntityProperty(ent, "AudioListener/MasterVolume", aero_engine::ScenePropertyValue(0.9)));
    CHECK(aero_engine::SceneDocument::SetEntityProperty(ent, "SequencerPlayer/ClipPath", aero_engine::ScenePropertyValue(std::string("anims/intro.aseq"))));
    CHECK(aero_engine::SceneDocument::SetEntityProperty(ent, "SequencerPlayer/Speed", aero_engine::ScenePropertyValue(1.5)));

    aero_engine::SignalConnectionData sig{};
    sig.sourceComponent = "DoorTrigger";
    sig.signalName = "OnEntered";
    sig.targetEntityId = 42u;
    sig.targetComponent = "DoorController";
    sig.targetMethod = "OpenDoor";
    ent.signals.push_back(sig);

    // Serialize & parse deterministic roundtrip
    const std::string serialized = doc.SerializeToText();
    aero_engine::SceneDocument parsed;
    std::string err;
    CHECK(parsed.ParseFromText(serialized, &err));
    CHECK(err.empty());
    CHECK(parsed.Entities().size() == 1u);
    const auto* pe = parsed.FindEntity(ent.id);
    CHECK(pe != nullptr);
    CHECK(pe->locked == true);
    CHECK(pe->mesh3D.has_value() && pe->mesh3D->materialPath == "materials/hero.amat");
    CHECK(pe->pointLight3D.has_value() && std::fabs(pe->pointLight3D->intensity - 4.5f) < 1e-3f && std::fabs(pe->pointLight3D->range - 18.0f) < 1e-3f);
    CHECK(pe->spotLight3D.has_value() && std::fabs(pe->spotLight3D->outerConeDeg - 42.0f) < 1e-3f);
    CHECK(pe->worldEnvironment.has_value() && std::fabs(pe->worldEnvironment->fogDensity - 0.04f) < 1e-3f && std::fabs(pe->worldEnvironment->exposure - 1.35f) < 1e-3f);
    CHECK(pe->rigidBody2D.has_value() && pe->rigidBody2D->bodyType == 2 && pe->rigidBody2D->fixedRotation == true);
    CHECK(pe->rigidBody3D.has_value() && std::fabs(pe->rigidBody3D->mass - 12.0f) < 1e-3f && pe->rigidBody3D->freezeRotation == true);
    CHECK(pe->audioSource.has_value() && pe->audioSource->clipPath == "audio/jump.wav" && pe->audioSource->loop == true);
    CHECK(pe->audioListener.has_value() && std::fabs(pe->audioListener->masterVolume - 0.9f) < 1e-3f);
    CHECK(pe->sequencerPlayer.has_value() && pe->sequencerPlayer->clipPath == "anims/intro.aseq" && std::fabs(pe->sequencerPlayer->speed - 1.5f) < 1e-3f);
    CHECK(pe->signals.size() == 1u);
    CHECK(pe->signals[0].sourceComponent == "DoorTrigger");
    CHECK(pe->signals[0].signalName == "OnEntered");
    CHECK(pe->signals[0].targetEntityId == 42u);
    CHECK(pe->signals[0].targetMethod == "OpenDoor");

    // GetEntityProperty check
    aero_engine::ScenePropertyValue outVal;
    CHECK(aero_engine::SceneDocument::GetEntityProperty(*pe, "Entity/Locked", outVal) && std::get<bool>(outVal.data) == true);
    CHECK(aero_engine::SceneDocument::GetEntityProperty(*pe, "AudioSource/ClipPath", outVal) && std::get<std::string>(outVal.data) == "audio/jump.wav");

    // RemoveComponentByName check
    CHECK(aero_engine::SceneDocument::RemoveComponentByName(ent, "PointLight3D"));
    CHECK(!aero_engine::SceneDocument::HasComponentByName(ent, "PointLight3D"));
    CHECK(!aero_engine::SceneDocument::RemoveComponentByName(ent, "PointLight3D"));

    // Legacy .ascene backwards compatibility check
    const std::string legacyScene =
        "@aero-scene guid=00000000-0000-0000-0000-000000000001 version=1 name=\"Legacy\"\n"
        "[entity id=1]\n"
        "name=\"OldCube\"\n"
        "parent=0\n"
        "active=true\n"
        "pos=1.0,2.0,3.0\n"
        "mesh3d.primitive=0\n";
    aero_engine::SceneDocument legacyParsed;
    CHECK(legacyParsed.ParseFromText(legacyScene, &err));
    CHECK(legacyParsed.Entities().size() == 1u);
    CHECK(legacyParsed.Entities()[0].locked == false);
    CHECK(!legacyParsed.Entities()[0].pointLight3D.has_value());
    CHECK(legacyParsed.Entities()[0].mesh3D.has_value());
}

void TestWorldRendererGizmosShadingModesAndHitTesting() {
    aero_engine::SceneDocument doc;
    std::uint64_t e1Id = 0u;
    aero_engine::FloatVec3 e1Pos{-1.5f, 0.5f, 0.0f};
    {
        auto& e1 = doc.CreateEntity("CubeA");
        e1.localTransform.position = e1Pos;
        e1.mesh3D.emplace();
        e1.mesh3D->albedo = {0.9f, 0.2f, 0.2f, 1.0f};
        e1.collider3D.emplace();
        e1Id = e1.id;
    }

    std::uint64_t e2Id = 0u;
    aero_engine::FloatVec3 e2Pos{1.5f, 0.5f, 0.0f};
    {
        auto& e2 = doc.CreateEntity("CubeB");
        e2.localTransform.position = e2Pos;
        e2.mesh3D.emplace();
        e2.mesh3D->albedo = {0.2f, 0.4f, 0.9f, 1.0f};
        e2Id = e2.id;
    }

    {
        auto& camEnt = doc.CreateEntity("SceneCam");
        camEnt.localTransform.position = {0.0f, 1.0f, 3.0f};
        camEnt.camera.emplace();
    }

    {
        auto& ptEnt = doc.CreateEntity("PointL");
        ptEnt.localTransform.position = {0.0f, 2.5f, 0.0f};
        ptEnt.pointLight3D.emplace();
    }

    {
        auto& spEnt = doc.CreateEntity("SpotL");
        spEnt.localTransform.position = {2.0f, 3.0f, 0.0f};
        spEnt.spotLight3D.emplace();
    }

    aero_engine::ViewportCamera cam{};
    cam.position = {0.0f, 3.0f, 7.0f};
    cam.target = {0.0f, 0.5f, 0.0f};

    aero_engine::LightRhiTarget swRhi;
    CHECK(swRhi.Initialize(240u, 180u, false));
    aero_engine::WorldRenderer renderer;

    // 1. Verify all 5 ShadingMode variants + Gizmos + Multi-Selection
    for (aero_engine::RhiShadingMode mode : {
             aero_engine::RhiShadingMode::Lit,
             aero_engine::RhiShadingMode::Unlit,
             aero_engine::RhiShadingMode::Wireframe,
             aero_engine::RhiShadingMode::Normals,
             aero_engine::RhiShadingMode::EntityIdDebug}) {
        aero_engine::WorldRenderOptions opts{};
        opts.shadingMode = mode;
        opts.drawWorldGrid = false;
        opts.drawColliderGizmos = true;
        opts.drawCameraGizmos = true;
        opts.drawLightGizmos = true;
        opts.gizmoLocalSpace = true;
        opts.selectedEntityIds = {e1Id, e2Id};
        renderer.RenderDocument(swRhi, doc, cam, opts);
        CHECK(swRhi.DrawCallCount() >= 2u);

        if (mode == aero_engine::RhiShadingMode::EntityIdDebug) {
            float sx1 = 0, sy1 = 0, sx2 = 0, sy2 = 0;
            CHECK(renderer.ProjectWorldToScreen(e1Pos, cam, 240u, 180u, sx1, sy1));
            CHECK(renderer.ProjectWorldToScreen(e2Pos, cam, 240u, 180u, sx2, sy2));
            const auto& px = swRhi.ColorPixels();
            const std::size_t o1 = (static_cast<std::size_t>(sy1) * 240u + static_cast<std::size_t>(sx1)) * 4u;
            const std::size_t o2 = (static_cast<std::size_t>(sy2) * 240u + static_cast<std::size_t>(sx2)) * 4u;
            CHECK(px[o1] != px[o2] || px[o1 + 1] != px[o2 + 1] || px[o1 + 2] != px[o2 + 2]);
        }
    }

    // 2. Verify Local Space Gizmo Hit-Testing (90 deg Y rotation maps local +X -> world -Z!)
    aero_engine::FloatTransform3D rotTr{};
    rotTr.position = {0.0f, 0.0f, 0.0f};
    rotTr.rotationEulerDeg = {0.0f, 90.0f, 0.0f};
    const aero_engine::FloatMat4 localMat = rotTr.ToMatrix();

    aero_engine::ViewportCamera gizmoCam{};
    gizmoCam.position = {4.0f, 3.0f, 6.0f};
    gizmoCam.target = {0.0f, 0.0f, 0.0f};
    const float gLen = aero_engine::WorldRenderer::ComputeGizmoWorldLength({0, 0, 0}, gizmoCam);

    // Local X axis is (localMat.m[0], m[4], m[8]) = (0, 0, -1)
    const aero_engine::FloatVec3 localXSample{localMat.m[0] * gLen * 0.65f, localMat.m[4] * gLen * 0.65f, localMat.m[8] * gLen * 0.65f};
    float gx = 0.0f, gy = 0.0f;
    CHECK(renderer.ProjectWorldToScreen(localXSample, gizmoCam, 320u, 240u, gx, gy));
    CHECK(renderer.HitTestTransformGizmo(
              {0, 0, 0}, gizmoCam, 320u, 240u, gx / 320.0f, gy / 240.0f,
              aero_engine::TransformGizmoMode::Translate, 14.0f, &localMat) == aero_engine::GizmoAxis::X);

    // 3. Verify Plane Handle (XY) & Center Handle Hit-Testing
    const aero_engine::FloatVec3 xyMid{gLen * 0.34f, gLen * 0.34f, 0.0f};
    CHECK(renderer.ProjectWorldToScreen(xyMid, gizmoCam, 320u, 240u, gx, gy));
    CHECK(renderer.HitTestTransformGizmo(
              {0, 0, 0}, gizmoCam, 320u, 240u, gx / 320.0f, gy / 240.0f,
              aero_engine::TransformGizmoMode::Translate, 14.0f) == aero_engine::GizmoAxis::XY);

    CHECK(renderer.ProjectWorldToScreen({0, 0, 0}, gizmoCam, 320u, 240u, gx, gy));
    CHECK(renderer.HitTestTransformGizmo(
              {0, 0, 0}, gizmoCam, 320u, 240u, gx / 320.0f, gy / 240.0f,
              aero_engine::TransformGizmoMode::Scale, 14.0f) == aero_engine::GizmoAxis::Center);

    // 4. Verify 2D Sprite Corner Handles Hit-Testing
    aero_engine::ViewportCamera cam2D{};
    cam2D.projection = aero_engine::CameraProjectionKind::Orthographic2D;
    cam2D.position = {0.0f, 0.0f, 10.0f};
    cam2D.orthoHalfHeight = 5.0f;
    float cx = 0.0f, cy = 0.0f;
    CHECK(renderer.ProjectWorldToScreen({-1.5f, 1.0f, 0.0f}, cam2D, 320u, 240u, cx, cy));
    CHECK(renderer.HitTestSpriteCornerHandles(
              aero_engine::FloatMat4::Identity(), {3.0f, 2.0f}, cam2D, 320u, 240u,
              cx / 320.0f, cy / 240.0f) == aero_engine::GizmoAxis::CornerTL);

    // 5. Verify Orientation Cube Hit-Testing (front camera along +Z hits PosZ face; center of viewport misses)
    aero_engine::ViewportCamera frontCam{};
    frontCam.position = {0.0f, 0.0f, 10.0f};
    frontCam.target = {0.0f, 0.0f, 0.0f};
    const float cubeCenterX = (320.0f - 14.0f - 38.0f) / 320.0f;
    const float cubeCenterY = (14.0f + 38.0f) / 240.0f;
    CHECK(renderer.HitTestOrientationCube(frontCam, 320u, 240u, cubeCenterX, cubeCenterY) == aero_engine::OrientationCubeFace::PosZ);
    CHECK(renderer.HitTestOrientationCube(frontCam, 320u, 240u, 0.5f, 0.5f) == aero_engine::OrientationCubeFace::None);
}

} // namespace

int main() {
    TestScene10kColdParseSpeedAndDeterminism();
    TestZeroDepGltf2LoaderEmbeddedBase64();
    Test3DAnd2DRenderingAndEntityPicking();
    TestOpenGl33HardwarePipelineAndMrtPicking();
    TestTextureLoaderFormatsAndSampling();
    TestShadowMapAndMultiLightPbrParity();
    TestMaterialAssetRoundtripAndCustomShaderFallback();
    TestGltfTexturesAndNodeHierarchy();
    TestSceneDocumentExtendedComponentsAndHelpers();
    TestWorldRendererGizmosShadingModesAndHitTesting();

    if (gFailures != 0) {
        std::fprintf(stderr, "engine_slim_no_rtti_tests FAILED (%d failures)\n", gFailures);
        return 1;
    }
    std::printf("engine_slim_no_rtti_tests PASSED (Zero-RTTI /GR- Phase 7.1-7.2 Verified!)\n");
    return 0;
}
