#include "aero_engine/rhi/LightRhi.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#include <GL/gl.h>
#endif

namespace aero_engine {

namespace {

constexpr float kEpsilon = 1e-6f;

[[nodiscard]] inline std::uint8_t FloatToByte(float v) noexcept {
    if (v <= 0.0f) return 0u;
    if (v >= 1.0f) return 255u;
    return static_cast<std::uint8_t>(v * 255.0f + 0.5f);
}

[[nodiscard]] inline float Clamp01(float v) noexcept {
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

#ifdef _WIN32
using PFNGLGENFRAMEBUFFERSPROC = void(APIENTRY*)(GLsizei, GLuint*);
using PFNGLDELETEFRAMEBUFFERSPROC = void(APIENTRY*)(GLsizei, const GLuint*);
using PFNGLBINDFRAMEBUFFERPROC = void(APIENTRY*)(GLenum, GLuint);
using PFNGLFRAMEBUFFERTEXTURE2DPROC = void(APIENTRY*)(GLenum, GLenum, GLenum, GLuint, GLint);
using PFNGLGENRENDERBUFFERSPROC = void(APIENTRY*)(GLsizei, GLuint*);
using PFNGLDELETERENDERBUFFERSPROC = void(APIENTRY*)(GLsizei, const GLuint*);
using PFNGLBINDRENDERBUFFERPROC = void(APIENTRY*)(GLenum, GLuint);
using PFNGLRENDERBUFFERSTORAGEPROC = void(APIENTRY*)(GLenum, GLenum, GLsizei, GLsizei);
using PFNGLFRAMEBUFFERRENDERBUFFERPROC = void(APIENTRY*)(GLenum, GLenum, GLenum, GLuint);
using PFNGLCHECKFRAMEBUFFERSTATUSPROC = GLenum(APIENTRY*)(GLenum);

constexpr GLenum kGlFramebuffer = 0x8D40;
constexpr GLenum kGlRenderbuffer = 0x8D41;
constexpr GLenum kGlColorAttachment0 = 0x8CE0;
constexpr GLenum kGlDepthAttachment = 0x8D00;
constexpr GLenum kGlDepthComponent24 = 0x81A6;
constexpr GLenum kGlFramebufferComplete = 0x8CD5;
constexpr GLenum kGlClampToEdge = 0x812F;

struct GlFboProcs {
    PFNGLGENFRAMEBUFFERSPROC genFramebuffers = nullptr;
    PFNGLDELETEFRAMEBUFFERSPROC deleteFramebuffers = nullptr;
    PFNGLBINDFRAMEBUFFERPROC bindFramebuffer = nullptr;
    PFNGLFRAMEBUFFERTEXTURE2DPROC framebufferTexture2D = nullptr;
    PFNGLGENRENDERBUFFERSPROC genRenderbuffers = nullptr;
    PFNGLDELETERENDERBUFFERSPROC deleteRenderbuffers = nullptr;
    PFNGLBINDRENDERBUFFERPROC bindRenderbuffer = nullptr;
    PFNGLRENDERBUFFERSTORAGEPROC renderbufferStorage = nullptr;
    PFNGLFRAMEBUFFERRENDERBUFFERPROC framebufferRenderbuffer = nullptr;
    PFNGLCHECKFRAMEBUFFERSTATUSPROC checkFramebufferStatus = nullptr;

    [[nodiscard]] bool Valid() const noexcept {
        return genFramebuffers && deleteFramebuffers && bindFramebuffer &&
               framebufferTexture2D && genRenderbuffers && deleteRenderbuffers &&
               bindRenderbuffer && renderbufferStorage && framebufferRenderbuffer &&
               checkFramebufferStatus;
    }
};

GlFboProcs LoadGlFboProcs() noexcept {
    GlFboProcs p{};
    if (wglGetCurrentContext() == nullptr) {
        return p;
    }
    p.genFramebuffers = reinterpret_cast<PFNGLGENFRAMEBUFFERSPROC>(wglGetProcAddress("glGenFramebuffers"));
    p.deleteFramebuffers = reinterpret_cast<PFNGLDELETEFRAMEBUFFERSPROC>(wglGetProcAddress("glDeleteFramebuffers"));
    p.bindFramebuffer = reinterpret_cast<PFNGLBINDFRAMEBUFFERPROC>(wglGetProcAddress("glBindFramebuffer"));
    p.framebufferTexture2D = reinterpret_cast<PFNGLFRAMEBUFFERTEXTURE2DPROC>(wglGetProcAddress("glFramebufferTexture2D"));
    p.genRenderbuffers = reinterpret_cast<PFNGLGENRENDERBUFFERSPROC>(wglGetProcAddress("glGenRenderbuffers"));
    p.deleteRenderbuffers = reinterpret_cast<PFNGLDELETERENDERBUFFERSPROC>(wglGetProcAddress("glDeleteRenderbuffers"));
    p.bindRenderbuffer = reinterpret_cast<PFNGLBINDRENDERBUFFERPROC>(wglGetProcAddress("glBindRenderbuffer"));
    p.renderbufferStorage = reinterpret_cast<PFNGLRENDERBUFFERSTORAGEPROC>(wglGetProcAddress("glRenderbufferStorage"));
    p.framebufferRenderbuffer = reinterpret_cast<PFNGLFRAMEBUFFERRENDERBUFFERPROC>(wglGetProcAddress("glFramebufferRenderbuffer"));
    p.checkFramebufferStatus = reinterpret_cast<PFNGLCHECKFRAMEBUFFERSTATUSPROC>(wglGetProcAddress("glCheckFramebufferStatus"));
    return p;
}
#endif

} // namespace

FloatMat4 FloatMat4::Identity() noexcept {
    return FloatMat4{};
}

FloatMat4 FloatMat4::Perspective(float fovYRadians, float aspect, float zNear, float zFar) noexcept {
    FloatMat4 out{};
    out.m.fill(0.0f);
    const float safeAspect = aspect > 0.001f ? aspect : 1.0f;
    const float f = 1.0f / std::tan(fovYRadians * 0.5f);
    const float invDepth = 1.0f / (zNear - zFar);
    // Row-major mathematical convention: v' = M * v
    out.m[0] = f / safeAspect;
    out.m[5] = f;
    out.m[10] = (zFar + zNear) * invDepth;
    out.m[11] = (2.0f * zFar * zNear) * invDepth;
    out.m[14] = -1.0f;
    return out;
}

FloatMat4 FloatMat4::Orthographic(float halfWidth, float halfHeight, float zNear, float zFar) noexcept {
    FloatMat4 out{};
    out.m.fill(0.0f);
    const float hw = halfWidth > 0.001f ? halfWidth : 1.0f;
    const float hh = halfHeight > 0.001f ? halfHeight : 1.0f;
    const float invDepth = 1.0f / (zFar - zNear);
    out.m[0] = 1.0f / hw;
    out.m[5] = 1.0f / hh;
    out.m[10] = -2.0f * invDepth;
    out.m[11] = -(zFar + zNear) * invDepth;
    out.m[15] = 1.0f;
    return out;
}

FloatMat4 FloatMat4::LookAt(
    float eyeX, float eyeY, float eyeZ,
    float targetX, float targetY, float targetZ,
    float upX, float upY, float upZ) noexcept {
    float fx = targetX - eyeX;
    float fy = targetY - eyeY;
    float fz = targetZ - eyeZ;
    const float flen = std::sqrt(fx * fx + fy * fy + fz * fz);
    if (flen > kEpsilon) {
        fx /= flen; fy /= flen; fz /= flen;
    } else {
        fx = 0.0f; fy = 0.0f; fz = -1.0f;
    }

    // s = normalize(cross(f, up))
    float sx = fy * upZ - fz * upY;
    float sy = fz * upX - fx * upZ;
    float sz = fx * upY - fy * upX;
    const float slen = std::sqrt(sx * sx + sy * sy + sz * sz);
    if (slen > kEpsilon) {
        sx /= slen; sy /= slen; sz /= slen;
    } else {
        sx = 1.0f; sy = 0.0f; sz = 0.0f;
    }

    // u = cross(s, f)
    const float ux = sy * fz - sz * fy;
    const float uy = sz * fx - sx * fz;
    const float uz = sx * fy - sy * fx;

    FloatMat4 out = Identity();
    out.m[0] = sx;  out.m[1] = sy;  out.m[2] = sz;  out.m[3] = -(sx * eyeX + sy * eyeY + sz * eyeZ);
    out.m[4] = ux;  out.m[5] = uy;  out.m[6] = uz;  out.m[7] = -(ux * eyeX + uy * eyeY + uz * eyeZ);
    out.m[8] = -fx; out.m[9] = -fy; out.m[10] = -fz; out.m[11] = (fx * eyeX + fy * eyeY + fz * eyeZ);
    return out;
}

FloatMat4 FloatMat4::Trs(
    float tx, float ty, float tz,
    float qx, float qy, float qz, float qw,
    float sx, float sy, float sz) noexcept {
    const float x2 = qx + qx, y2 = qy + qy, z2 = qz + qz;
    const float xx = qx * x2, xy = qx * y2, xz = qx * z2;
    const float yy = qy * y2, yz = qy * z2, zz = qz * z2;
    const float wx = qw * x2, wy = qw * y2, wz = qw * z2;

    FloatMat4 out = Identity();
    out.m[0] = (1.0f - (yy + zz)) * sx;
    out.m[1] = (xy - wz) * sy;
    out.m[2] = (xz + wy) * sz;
    out.m[3] = tx;

    out.m[4] = (xy + wz) * sx;
    out.m[5] = (1.0f - (xx + zz)) * sy;
    out.m[6] = (yz - wx) * sz;
    out.m[7] = ty;

    out.m[8] = (xz - wy) * sx;
    out.m[9] = (yz + wx) * sy;
    out.m[10] = (1.0f - (xx + yy)) * sz;
    out.m[11] = tz;
    return out;
}

Float4 FloatMat4::TransformVec4(float x, float y, float z, float w) const noexcept {
    return Float4{
        m[0] * x + m[1] * y + m[2] * z + m[3] * w,
        m[4] * x + m[5] * y + m[6] * z + m[7] * w,
        m[8] * x + m[9] * y + m[10] * z + m[11] * w,
        m[12] * x + m[13] * y + m[14] * z + m[15] * w};
}

FloatMat4 FloatMat4::Multiply(const FloatMat4& rhs) const noexcept {
    FloatMat4 out{};
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                sum += m[r * 4 + k] * rhs.m[k * 4 + c];
            }
            out.m[r * 4 + c] = sum;
        }
    }
    return out;
}

LightRhiTarget::~LightRhiTarget() noexcept {
    Shutdown();
}

bool LightRhiTarget::Initialize(std::uint32_t width, std::uint32_t height, bool preferOpenGlFbo) {
    Shutdown();
    width_ = std::max<std::uint32_t>(1u, width);
    height_ = std::max<std::uint32_t>(1u, height);
    const std::size_t pixelCount = static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_);
    colorRgba_.assign(pixelCount * 4u, 0u);
    depthBuffer_.assign(pixelCount, 1.0f);
    entityIds_.assign(pixelCount, 0u);

    if (preferOpenGlFbo && TryInitOpenGlFbo()) {
        backend_ = LightRhiBackendKind::OpenGL33;
    } else {
        backend_ = LightRhiBackendKind::Software;
    }
    return true;
}

bool LightRhiTarget::Resize(std::uint32_t width, std::uint32_t height) {
    const std::uint32_t nw = std::max<std::uint32_t>(1u, width);
    const std::uint32_t nh = std::max<std::uint32_t>(1u, height);
    if (nw == width_ && nh == height_ && !colorRgba_.empty()) {
        return true;
    }
    const bool wantGl = (backend_ == LightRhiBackendKind::OpenGL33);
    return Initialize(nw, nh, wantGl);
}

void LightRhiTarget::Shutdown() noexcept {
    DestroyOpenGlFbo();
    colorRgba_.clear();
    depthBuffer_.clear();
    entityIds_.clear();
    width_ = 0;
    height_ = 0;
    backend_ = LightRhiBackendKind::Software;
}

bool LightRhiTarget::TryInitOpenGlFbo() {
#ifdef _WIN32
    const GlFboProcs procs = LoadGlFboProcs();
    if (!procs.Valid()) {
        return false;
    }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    if (tex == 0) {
        return false;
    }
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, kGlClampToEdge);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, kGlClampToEdge);
    glTexImage2D(
        GL_TEXTURE_2D, 0, GL_RGBA8,
        static_cast<GLsizei>(width_), static_cast<GLsizei>(height_),
        0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

    GLuint rbo = 0;
    procs.genRenderbuffers(1, &rbo);
    procs.bindRenderbuffer(kGlRenderbuffer, rbo);
    procs.renderbufferStorage(
        kGlRenderbuffer, kGlDepthComponent24,
        static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));

    GLuint fbo = 0;
    procs.genFramebuffers(1, &fbo);
    procs.bindFramebuffer(kGlFramebuffer, fbo);
    procs.framebufferTexture2D(kGlFramebuffer, kGlColorAttachment0, GL_TEXTURE_2D, tex, 0);
    procs.framebufferRenderbuffer(kGlFramebuffer, kGlDepthAttachment, kGlRenderbuffer, rbo);

    const GLenum status = procs.checkFramebufferStatus(kGlFramebuffer);
    procs.bindFramebuffer(kGlFramebuffer, 0);
    glBindTexture(GL_TEXTURE_2D, 0);

    if (status != kGlFramebufferComplete) {
        procs.deleteFramebuffers(1, &fbo);
        procs.deleteRenderbuffers(1, &rbo);
        glDeleteTextures(1, &tex);
        return false;
    }

    glFbo_ = fbo;
    glColorTex_ = tex;
    glDepthRbo_ = rbo;
    return true;
#else
    return false;
#endif
}

void LightRhiTarget::DestroyOpenGlFbo() noexcept {
#ifdef _WIN32
    if (glFbo_ != 0 || glDepthRbo_ != 0 || glColorTex_ != 0) {
        if (wglGetCurrentContext() != nullptr) {
            const GlFboProcs procs = LoadGlFboProcs();
            if (glFbo_ != 0 && procs.deleteFramebuffers) {
                const GLuint f = glFbo_;
                procs.deleteFramebuffers(1, &f);
            }
            if (glDepthRbo_ != 0 && procs.deleteRenderbuffers) {
                const GLuint r = glDepthRbo_;
                procs.deleteRenderbuffers(1, &r);
            }
            if (glColorTex_ != 0) {
                const GLuint t = glColorTex_;
                glDeleteTextures(1, &t);
            }
        }
    }
#endif
    glFbo_ = 0;
    glColorTex_ = 0;
    glDepthRbo_ = 0;
}

void LightRhiTarget::BeginFrame(
    float clearTopR, float clearTopG, float clearTopB,
    float clearBottomR, float clearBottomG, float clearBottomB) {
    drawCalls_ = 0;
    triangles_ = 0;
    if (width_ == 0 || height_ == 0) return;

    std::fill(depthBuffer_.begin(), depthBuffer_.end(), 1.0f);
    std::fill(entityIds_.begin(), entityIds_.end(), 0u);

    for (std::uint32_t y = 0; y < height_; ++y) {
        const float t = height_ > 1u ? static_cast<float>(y) / static_cast<float>(height_ - 1u) : 0.0f;
        const std::uint8_t r = FloatToByte(clearTopR + (clearBottomR - clearTopR) * t);
        const std::uint8_t g = FloatToByte(clearTopG + (clearBottomG - clearTopG) * t);
        const std::uint8_t b = FloatToByte(clearTopB + (clearBottomB - clearTopB) * t);
        std::uint8_t* row = colorRgba_.data() + static_cast<std::size_t>(y) * width_ * 4u;
        for (std::uint32_t x = 0; x < width_; ++x) {
            row[x * 4u + 0u] = r;
            row[x * 4u + 1u] = g;
            row[x * 4u + 2u] = b;
            row[x * 4u + 3u] = 255u;
        }
    }
}

void LightRhiTarget::DrawIndexedTriangles(
    const RhiVertex* vertices,
    std::size_t vertexCount,
    const std::uint32_t* indices,
    std::size_t indexCount,
    const FloatMat4& modelMatrix,
    const FloatMat4& viewProjMatrix,
    const RhiMaterial& material,
    const RhiDirectionalLight& light,
    float cameraPosX,
    float cameraPosY,
    float cameraPosZ,
    std::uint64_t entityId) {
    if (!vertices || !indices || vertexCount == 0 || indexCount < 3 || width_ == 0 || height_ == 0) {
        return;
    }
    ++drawCalls_;

    float ldx = -light.dirX;
    float ldy = -light.dirY;
    float ldz = -light.dirZ;
    const float llen = std::sqrt(ldx * ldx + ldy * ldy + ldz * ldz);
    if (llen > kEpsilon) {
        ldx /= llen; ldy /= llen; ldz /= llen;
    } else {
        ldx = 0.3f; ldy = 0.85f; ldz = 0.4f;
    }

    const FloatMat4 mvp = viewProjMatrix.Multiply(modelMatrix);

    struct ProjectedVert {
        float sx = 0.0f;
        float sy = 0.0f;
        float ndcZ = 0.0f;
        float clipW = 1.0f;
        float r = 1.0f;
        float g = 1.0f;
        float b = 1.0f;
        float a = 1.0f;
        bool valid = false;
    };

    std::vector<ProjectedVert> proj(vertexCount);
    const float fWidth = static_cast<float>(width_);
    const float fHeight = static_cast<float>(height_);

    for (std::size_t i = 0; i < vertexCount; ++i) {
        const RhiVertex& v = vertices[i];
        const Float4 clip = mvp.TransformVec4(v.px, v.py, v.pz, 1.0f);
        if (clip.w <= 0.001f) {
            proj[i].valid = false;
            continue;
        }
        const float invW = 1.0f / clip.w;
        const float ndcX = clip.x * invW;
        const float ndcY = clip.y * invW;
        const float ndcZ = clip.z * invW * 0.5f + 0.5f;

        proj[i].sx = (ndcX * 0.5f + 0.5f) * fWidth;
        proj[i].sy = (0.5f - ndcY * 0.5f) * fHeight;
        proj[i].ndcZ = ndcZ;
        proj[i].clipW = clip.w;
        proj[i].valid = true;

        float baseR = v.r * material.baseColor[0];
        float baseG = v.g * material.baseColor[1];
        float baseB = v.b * material.baseColor[2];
        const float baseA = v.a * material.baseColor[3];

        if (material.unlit) {
            proj[i].r = Clamp01(baseR);
            proj[i].g = Clamp01(baseG);
            proj[i].b = Clamp01(baseB);
            proj[i].a = Clamp01(baseA);
        } else {
            const Float4 worldPos = modelMatrix.TransformVec4(v.px, v.py, v.pz, 1.0f);
            const Float4 worldNrm = modelMatrix.TransformVec4(v.nx, v.ny, v.nz, 0.0f);
            float nx = worldNrm.x, ny = worldNrm.y, nz = worldNrm.z;
            const float nlen = std::sqrt(nx * nx + ny * ny + nz * nz);
            if (nlen > kEpsilon) {
                nx /= nlen; ny /= nlen; nz /= nlen;
            } else {
                nx = 0.0f; ny = 1.0f; nz = 0.0f;
            }

            const float nDotL = std::max(0.0f, nx * ldx + ny * ldy + nz * ldz);
            // View vector for Blinn-Phong / GGX approximation
            float vx = cameraPosX - worldPos.x;
            float vy = cameraPosY - worldPos.y;
            float vz = cameraPosZ - worldPos.z;
            const float vlen = std::sqrt(vx * vx + vy * vy + vz * vz);
            if (vlen > kEpsilon) {
                vx /= vlen; vy /= vlen; vz /= vlen;
            }
            float hx = ldx + vx, hy = ldy + vy, hz = ldz + vz;
            const float hlen = std::sqrt(hx * hx + hy * hy + hz * hz);
            if (hlen > kEpsilon) {
                hx /= hlen; hy /= hlen; hz /= hlen;
            }
            const float nDotH = std::max(0.0f, nx * hx + ny * hy + nz * hz);
            const float shininess = std::max(2.0f, (1.0f - material.roughness) * 96.0f);
            const float spec = nDotL > 0.0f ? std::pow(nDotH, shininess) * (0.15f + 0.85f * (1.0f - material.roughness)) : 0.0f;
            const float hemi = ny * 0.5f + 0.5f;

            const float diffScale = (1.0f - material.metallic * 0.65f) * nDotL * light.intensity;
            const float ambR = light.ambientR * (0.55f + 0.45f * hemi);
            const float ambG = light.ambientG * (0.55f + 0.45f * hemi);
            const float ambB = light.ambientB * (0.55f + 0.45f * hemi);

            proj[i].r = Clamp01(baseR * (ambR + light.colorR * diffScale) + light.colorR * spec);
            proj[i].g = Clamp01(baseG * (ambG + light.colorG * diffScale) + light.colorG * spec);
            proj[i].b = Clamp01(baseB * (ambB + light.colorB * diffScale) + light.colorB * spec);
            proj[i].a = Clamp01(baseA);
        }
    }

    for (std::size_t t = 0; t + 2 < indexCount; t += 3) {
        const std::uint32_t i0 = indices[t];
        const std::uint32_t i1 = indices[t + 1];
        const std::uint32_t i2 = indices[t + 2];
        if (i0 >= vertexCount || i1 >= vertexCount || i2 >= vertexCount) continue;

        const ProjectedVert& v0 = proj[i0];
        const ProjectedVert& v1 = proj[i1];
        const ProjectedVert& v2 = proj[i2];
        if (!v0.valid || !v1.valid || !v2.valid) continue;

        const float area = (v1.sx - v0.sx) * (v2.sy - v0.sy) - (v1.sy - v0.sy) * (v2.sx - v0.sx);
        if (std::fabs(area) < 0.001f) continue;
        // Screen Y points down; CCW in NDC becomes negative signed area in top-down screen space
        if (!material.doubleSided && area > 0.0f) continue;

        const float minXf = std::min({v0.sx, v1.sx, v2.sx});
        const float maxXf = std::max({v0.sx, v1.sx, v2.sx});
        const float minYf = std::min({v0.sy, v1.sy, v2.sy});
        const float maxYf = std::max({v0.sy, v1.sy, v2.sy});

        if (maxXf < 0.0f || minXf >= fWidth || maxYf < 0.0f || minYf >= fHeight) continue;

        const int minX = std::max(0, static_cast<int>(std::floor(minXf)));
        const int maxX = std::min(static_cast<int>(width_) - 1, static_cast<int>(std::ceil(maxXf)));
        const int minY = std::max(0, static_cast<int>(std::floor(minYf)));
        const int maxY = std::min(static_cast<int>(height_) - 1, static_cast<int>(std::ceil(maxYf)));

        const float invArea = 1.0f / area;
        ++triangles_;

        for (int py = minY; py <= maxY; ++py) {
            const float cy = static_cast<float>(py) + 0.5f;
            for (int px = minX; px <= maxX; ++px) {
                const float cx = static_cast<float>(px) + 0.5f;
                const float w0 = ((v1.sx - cx) * (v2.sy - cy) - (v1.sy - cy) * (v2.sx - cx)) * invArea;
                const float w1 = ((v2.sx - cx) * (v0.sy - cy) - (v2.sy - cy) * (v0.sx - cx)) * invArea;
                const float w2 = 1.0f - w0 - w1;

                if (w0 < -0.0001f || w1 < -0.0001f || w2 < -0.0001f) continue;

                const float z = w0 * v0.ndcZ + w1 * v1.ndcZ + w2 * v2.ndcZ;
                if (z < 0.0f || z > 1.0f) continue;

                const std::size_t pixIdx = static_cast<std::size_t>(py) * width_ + static_cast<std::size_t>(px);
                if (z > depthBuffer_[pixIdx]) continue;

                const float r = w0 * v0.r + w1 * v1.r + w2 * v2.r;
                const float g = w0 * v0.g + w1 * v1.g + w2 * v2.g;
                const float b = w0 * v0.b + w1 * v1.b + w2 * v2.b;
                const float a = w0 * v0.a + w1 * v1.a + w2 * v2.a;

                if (material.alphaBlend && a < 0.995f) {
                    if (a <= 0.01f) continue;
                    std::uint8_t* dst = colorRgba_.data() + pixIdx * 4u;
                    const float invA = 1.0f - a;
                    dst[0] = FloatToByte(r * a + (static_cast<float>(dst[0]) / 255.0f) * invA);
                    dst[1] = FloatToByte(g * a + (static_cast<float>(dst[1]) / 255.0f) * invA);
                    dst[2] = FloatToByte(b * a + (static_cast<float>(dst[2]) / 255.0f) * invA);
                    dst[3] = 255u;
                } else {
                    depthBuffer_[pixIdx] = z;
                    std::uint8_t* dst = colorRgba_.data() + pixIdx * 4u;
                    dst[0] = FloatToByte(r);
                    dst[1] = FloatToByte(g);
                    dst[2] = FloatToByte(b);
                    dst[3] = 255u;
                }
                if (entityId != 0) {
                    entityIds_[pixIdx] = entityId;
                }
            }
        }
    }
}

void LightRhiTarget::DrawLine3D(
    float x0, float y0, float z0,
    float x1, float y1, float z1,
    const FloatMat4& viewProjMatrix,
    float r, float g, float b, float a,
    bool depthTest,
    std::uint64_t entityId) {
    if (width_ == 0 || height_ == 0 || a <= 0.005f) return;

    const Float4 c0 = viewProjMatrix.TransformVec4(x0, y0, z0, 1.0f);
    const Float4 c1 = viewProjMatrix.TransformVec4(x1, y1, z1, 1.0f);
    if (c0.w <= 0.05f || c1.w <= 0.05f) return;

    const float fWidth = static_cast<float>(width_);
    const float fHeight = static_cast<float>(height_);

    const float sx0 = ((c0.x / c0.w) * 0.5f + 0.5f) * fWidth;
    const float sy0 = (0.5f - (c0.y / c0.w) * 0.5f) * fHeight;
    const float sz0 = (c0.z / c0.w) * 0.5f + 0.5f;

    const float sx1 = ((c1.x / c1.w) * 0.5f + 0.5f) * fWidth;
    const float sy1 = (0.5f - (c1.y / c1.w) * 0.5f) * fHeight;
    const float sz1 = (c1.z / c1.w) * 0.5f + 0.5f;

    const float dx = sx1 - sx0;
    const float dy = sy1 - sy0;
    const int steps = std::min(4096, std::max(1, static_cast<int>(std::ceil(std::max(std::fabs(dx), std::fabs(dy))))));

    const float invA = 1.0f - Clamp01(a);
    const float srcA = Clamp01(a);

    for (int i = 0; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        const int px = static_cast<int>(sx0 + dx * t);
        const int py = static_cast<int>(sy0 + dy * t);
        if (px < 0 || px >= static_cast<int>(width_) || py < 0 || py >= static_cast<int>(height_)) {
            continue;
        }
        const float z = sz0 + (sz1 - sz0) * t;
        if (depthTest && (z < 0.0f || z > 1.0f)) continue;

        const std::size_t idx = static_cast<std::size_t>(py) * width_ + static_cast<std::size_t>(px);
        if (depthTest && z > depthBuffer_[idx] + 0.0005f) continue;
        if (!depthTest) {
            depthBuffer_[idx] = std::min(depthBuffer_[idx], std::max(0.0f, z));
        }

        std::uint8_t* dst = colorRgba_.data() + idx * 4u;
        dst[0] = FloatToByte(r * srcA + (static_cast<float>(dst[0]) / 255.0f) * invA);
        dst[1] = FloatToByte(g * srcA + (static_cast<float>(dst[1]) / 255.0f) * invA);
        dst[2] = FloatToByte(b * srcA + (static_cast<float>(dst[2]) / 255.0f) * invA);
        dst[3] = 255u;
        if (entityId != 0) {
            entityIds_[idx] = entityId;
        }
    }
}

void LightRhiTarget::EndFrame() {
    if (backend_ == LightRhiBackendKind::OpenGL33 && glColorTex_ != 0u) {
        UploadSoftwareBufferToGlTexture();
    }
}

void LightRhiTarget::UploadSoftwareBufferToGlTexture() {
#ifdef _WIN32
    if (glColorTex_ == 0u || wglGetCurrentContext() == nullptr || colorRgba_.empty()) {
        return;
    }
    // Flip top-down software buffer into bottom-up OpenGL FBO texture so flipY=true in AeroGUI2 matches native GL FBOs
    std::vector<std::uint8_t> flipped(colorRgba_.size());
    const std::size_t rowBytes = static_cast<std::size_t>(width_) * 4u;
    for (std::uint32_t y = 0; y < height_; ++y) {
        std::memcpy(
            flipped.data() + static_cast<std::size_t>(height_ - 1u - y) * rowBytes,
            colorRgba_.data() + static_cast<std::size_t>(y) * rowBytes,
            rowBytes);
    }
    glBindTexture(GL_TEXTURE_2D, glColorTex_);
    glTexSubImage2D(
        GL_TEXTURE_2D, 0, 0, 0,
        static_cast<GLsizei>(width_), static_cast<GLsizei>(height_),
        GL_RGBA, GL_UNSIGNED_BYTE, flipped.data());
    glBindTexture(GL_TEXTURE_2D, 0);
#endif
}

std::uint64_t LightRhiTarget::PickEntityAt(std::uint32_t x, std::uint32_t y) const noexcept {
    if (x >= width_ || y >= height_ || entityIds_.empty()) {
        return 0;
    }
    return entityIds_[static_cast<std::size_t>(y) * width_ + static_cast<std::size_t>(x)];
}

} // namespace aero_engine
