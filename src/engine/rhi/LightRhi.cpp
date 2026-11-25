#include "aero_engine/rhi/LightRhi.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <vector>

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

[[nodiscard]] std::array<float, 9> ComputeNormalMatrix3x3(const FloatMat4& m) noexcept {
    // Upper-left 3x3 row-major -> compute transpose(inverse(M3)) row-major
    const float a00 = m.m[0], a01 = m.m[1], a02 = m.m[2];
    const float a10 = m.m[4], a11 = m.m[5], a12 = m.m[6];
    const float a20 = m.m[8], a21 = m.m[9], a22 = m.m[10];

    const float c00 = a11 * a22 - a12 * a21;
    const float c01 = -(a10 * a22 - a12 * a20);
    const float c02 = a10 * a21 - a11 * a20;

    const float c10 = -(a01 * a22 - a02 * a21);
    const float c11 = a00 * a22 - a02 * a20;
    const float c12 = -(a00 * a21 - a01 * a20);

    const float c20 = a01 * a12 - a02 * a11;
    const float c21 = -(a00 * a12 - a02 * a10);
    const float c22 = a00 * a11 - a01 * a10;

    const float det = a00 * c00 + a01 * c01 + a02 * c02;
    if (std::fabs(det) < 1e-8f) {
        return {1.0f, 0.0f, 0.0f,
                0.0f, 1.0f, 0.0f,
                0.0f, 0.0f, 1.0f};
    }
    const float invDet = 1.0f / det;
    // Cofactor matrix C is already transpose(adjugate(M3)), so C * invDet = (M3^-1)^T directly!
    return {
        c00 * invDet, c01 * invDet, c02 * invDet,
        c10 * invDet, c11 * invDet, c12 * invDet,
        c20 * invDet, c21 * invDet, c22 * invDet};
}

#ifdef _WIN32
using GlChar = char;
using GlIntptr = std::ptrdiff_t;
using GlSizeiptr = std::ptrdiff_t;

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
using PFNGLDRAWBUFFERSPROC = void(APIENTRY*)(GLsizei, const GLenum*);
using PFNGLCLEARBUFFERUIVPROC = void(APIENTRY*)(GLenum, GLint, const GLuint*);

using PFNGLGENBUFFERSPROC = void(APIENTRY*)(GLsizei, GLuint*);
using PFNGLDELETEBUFFERSPROC = void(APIENTRY*)(GLsizei, const GLuint*);
using PFNGLBINDBUFFERPROC = void(APIENTRY*)(GLenum, GLuint);
using PFNGLBUFFERDATAPROC = void(APIENTRY*)(GLenum, GlSizeiptr, const void*, GLenum);
using PFNGLBUFFERSUBDATAPROC = void(APIENTRY*)(GLenum, GlIntptr, GlSizeiptr, const void*);

using PFNGLGENVERTEXARRAYSPROC = void(APIENTRY*)(GLsizei, GLuint*);
using PFNGLDELETEVERTEXARRAYSPROC = void(APIENTRY*)(GLsizei, const GLuint*);
using PFNGLBINDVERTEXARRAYPROC = void(APIENTRY*)(GLuint);
using PFNGLENABLEVERTEXATTRIBARRAYPROC = void(APIENTRY*)(GLuint);
using PFNGLVERTEXATTRIBPOINTERPROC = void(APIENTRY*)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
using PFNGLVERTEXATTRIBIPOINTERPROC = void(APIENTRY*)(GLuint, GLint, GLenum, GLsizei, const void*);

using PFNGLCREATESHADERPROC = GLuint(APIENTRY*)(GLenum);
using PFNGLDELETESHADERPROC = void(APIENTRY*)(GLuint);
using PFNGLSHADERSOURCEPROC = void(APIENTRY*)(GLuint, GLsizei, const GlChar* const*, const GLint*);
using PFNGLCOMPILESHADERPROC = void(APIENTRY*)(GLuint);
using PFNGLGETSHADERIVPROC = void(APIENTRY*)(GLuint, GLenum, GLint*);
using PFNGLGETSHADERINFOLOGPROC = void(APIENTRY*)(GLuint, GLsizei, GLsizei*, GlChar*);

using PFNGLCREATEPROGRAMPROC = GLuint(APIENTRY*)();
using PFNGLDELETEPROGRAMPROC = void(APIENTRY*)(GLuint);
using PFNGLATTACHSHADERPROC = void(APIENTRY*)(GLuint, GLuint);
using PFNGLLINKPROGRAMPROC = void(APIENTRY*)(GLuint);
using PFNGLGETPROGRAMIVPROC = void(APIENTRY*)(GLuint, GLenum, GLint*);
using PFNGLGETPROGRAMINFOLOGPROC = void(APIENTRY*)(GLuint, GLsizei, GLsizei*, GlChar*);
using PFNGLUSEPROGRAMPROC = void(APIENTRY*)(GLuint);

using PFNGLGETUNIFORMLOCATIONPROC = GLint(APIENTRY*)(GLuint, const GlChar*);
using PFNGLUNIFORM1IPROC = void(APIENTRY*)(GLint, GLint);
using PFNGLUNIFORM2UIPROC = void(APIENTRY*)(GLint, GLuint, GLuint);
using PFNGLUNIFORM3FPROC = void(APIENTRY*)(GLint, GLfloat, GLfloat, GLfloat);
using PFNGLUNIFORM4FPROC = void(APIENTRY*)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
using PFNGLUNIFORMMATRIX3FVPROC = void(APIENTRY*)(GLint, GLsizei, GLboolean, const GLfloat*);
using PFNGLUNIFORMMATRIX4FVPROC = void(APIENTRY*)(GLint, GLsizei, GLboolean, const GLfloat*);

using PFNGLACTIVETEXTUREPROC = void(APIENTRY*)(GLenum);
using PFNGLBLENDFUNCSEPARATEPROC = void(APIENTRY*)(GLenum, GLenum, GLenum, GLenum);

constexpr GLenum kGlFramebuffer = 0x8D40;
constexpr GLenum kGlReadFramebuffer = 0x8CA8;
constexpr GLenum kGlDrawFramebuffer = 0x8CA9;
constexpr GLenum kGlDrawFramebufferBinding = 0x8CA6;
constexpr GLenum kGlReadFramebufferBinding = 0x8CAA;
constexpr GLenum kGlRenderbuffer = 0x8D41;
constexpr GLenum kGlColorAttachment0 = 0x8CE0;
constexpr GLenum kGlColorAttachment1 = 0x8CE1;
constexpr GLenum kGlDepthAttachment = 0x8D00;
constexpr GLenum kGlDepthComponent24 = 0x81A6;
constexpr GLenum kGlFramebufferComplete = 0x8CD5;
constexpr GLenum kGlClampToEdge = 0x812F;
constexpr GLenum kGlRg32ui = 0x823C;
constexpr GLenum kGlRgInteger = 0x8228;
constexpr GLenum kGlColor = 0x1800;

constexpr GLenum kGlVertexShader = 0x8B31;
constexpr GLenum kGlFragmentShader = 0x8B30;
constexpr GLenum kGlCompileStatus = 0x8B81;
constexpr GLenum kGlLinkStatus = 0x8B82;
constexpr GLenum kGlCurrentProgram = 0x8B8D;

constexpr GLenum kGlArrayBuffer = 0x8892;
constexpr GLenum kGlElementArrayBuffer = 0x8893;
constexpr GLenum kGlArrayBufferBinding = 0x8894;
constexpr GLenum kGlStaticDraw = 0x88E4;
constexpr GLenum kGlStreamDraw = 0x88E0;
constexpr GLenum kGlVertexArrayBinding = 0x85B5;
constexpr GLenum kGlTexture0 = 0x84C0;
constexpr GLenum kGlActiveTexture = 0x84E0;
constexpr GLenum kGlTextureBinding2D = 0x8069;
constexpr GLenum kGlBlendSrcRgb = 0x80C9;
constexpr GLenum kGlBlendDstRgb = 0x80C8;
constexpr GLenum kGlBlendSrcAlpha = 0x80CB;
constexpr GLenum kGlBlendDstAlpha = 0x80CA;

struct Gl33Procs {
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
    PFNGLDRAWBUFFERSPROC drawBuffers = nullptr;
    PFNGLCLEARBUFFERUIVPROC clearBufferuiv = nullptr;

    PFNGLGENBUFFERSPROC genBuffers = nullptr;
    PFNGLDELETEBUFFERSPROC deleteBuffers = nullptr;
    PFNGLBINDBUFFERPROC bindBuffer = nullptr;
    PFNGLBUFFERDATAPROC bufferData = nullptr;
    PFNGLBUFFERSUBDATAPROC bufferSubData = nullptr;

    PFNGLGENVERTEXARRAYSPROC genVertexArrays = nullptr;
    PFNGLDELETEVERTEXARRAYSPROC deleteVertexArrays = nullptr;
    PFNGLBINDVERTEXARRAYPROC bindVertexArray = nullptr;
    PFNGLENABLEVERTEXATTRIBARRAYPROC enableVertexAttribArray = nullptr;
    PFNGLVERTEXATTRIBPOINTERPROC vertexAttribPointer = nullptr;
    PFNGLVERTEXATTRIBIPOINTERPROC vertexAttribIPointer = nullptr;

    PFNGLCREATESHADERPROC createShader = nullptr;
    PFNGLDELETESHADERPROC deleteShader = nullptr;
    PFNGLSHADERSOURCEPROC shaderSource = nullptr;
    PFNGLCOMPILESHADERPROC compileShader = nullptr;
    PFNGLGETSHADERIVPROC getShaderiv = nullptr;
    PFNGLGETSHADERINFOLOGPROC getShaderInfoLog = nullptr;

    PFNGLCREATEPROGRAMPROC createProgram = nullptr;
    PFNGLDELETEPROGRAMPROC deleteProgram = nullptr;
    PFNGLATTACHSHADERPROC attachShader = nullptr;
    PFNGLLINKPROGRAMPROC linkProgram = nullptr;
    PFNGLGETPROGRAMIVPROC getProgramiv = nullptr;
    PFNGLGETPROGRAMINFOLOGPROC getProgramInfoLog = nullptr;
    PFNGLUSEPROGRAMPROC useProgram = nullptr;

    PFNGLGETUNIFORMLOCATIONPROC getUniformLocation = nullptr;
    PFNGLUNIFORM1IPROC uniform1i = nullptr;
    PFNGLUNIFORM2UIPROC uniform2ui = nullptr;
    PFNGLUNIFORM3FPROC uniform3f = nullptr;
    PFNGLUNIFORM4FPROC uniform4f = nullptr;
    PFNGLUNIFORMMATRIX3FVPROC uniformMatrix3fv = nullptr;
    PFNGLUNIFORMMATRIX4FVPROC uniformMatrix4fv = nullptr;

    PFNGLACTIVETEXTUREPROC activeTexture = nullptr;
    PFNGLBLENDFUNCSEPARATEPROC blendFuncSeparate = nullptr;

    [[nodiscard]] bool Valid() const noexcept {
        return genFramebuffers && deleteFramebuffers && bindFramebuffer &&
               framebufferTexture2D && genRenderbuffers && deleteRenderbuffers &&
               bindRenderbuffer && renderbufferStorage && framebufferRenderbuffer &&
               checkFramebufferStatus && drawBuffers && clearBufferuiv &&
               genBuffers && deleteBuffers && bindBuffer && bufferData && bufferSubData &&
               genVertexArrays && deleteVertexArrays && bindVertexArray &&
               enableVertexAttribArray && vertexAttribPointer && vertexAttribIPointer &&
               createShader && deleteShader && shaderSource && compileShader && getShaderiv &&
               createProgram && deleteProgram && attachShader && linkProgram && getProgramiv &&
               useProgram && getUniformLocation && uniform2ui && uniform3f && uniform4f &&
               uniformMatrix3fv && uniformMatrix4fv && activeTexture && blendFuncSeparate;
    }
};

template <typename Fn>
Fn LoadGlProc(const char* name) noexcept {
    return reinterpret_cast<Fn>(wglGetProcAddress(name));
}

Gl33Procs LoadGl33Procs() noexcept {
    Gl33Procs p{};
    if (wglGetCurrentContext() == nullptr) {
        return p;
    }
    p.genFramebuffers = LoadGlProc<PFNGLGENFRAMEBUFFERSPROC>("glGenFramebuffers");
    p.deleteFramebuffers = LoadGlProc<PFNGLDELETEFRAMEBUFFERSPROC>("glDeleteFramebuffers");
    p.bindFramebuffer = LoadGlProc<PFNGLBINDFRAMEBUFFERPROC>("glBindFramebuffer");
    p.framebufferTexture2D = LoadGlProc<PFNGLFRAMEBUFFERTEXTURE2DPROC>("glFramebufferTexture2D");
    p.genRenderbuffers = LoadGlProc<PFNGLGENRENDERBUFFERSPROC>("glGenRenderbuffers");
    p.deleteRenderbuffers = LoadGlProc<PFNGLDELETERENDERBUFFERSPROC>("glDeleteRenderbuffers");
    p.bindRenderbuffer = LoadGlProc<PFNGLBINDRENDERBUFFERPROC>("glBindRenderbuffer");
    p.renderbufferStorage = LoadGlProc<PFNGLRENDERBUFFERSTORAGEPROC>("glRenderbufferStorage");
    p.framebufferRenderbuffer = LoadGlProc<PFNGLFRAMEBUFFERRENDERBUFFERPROC>("glFramebufferRenderbuffer");
    p.checkFramebufferStatus = LoadGlProc<PFNGLCHECKFRAMEBUFFERSTATUSPROC>("glCheckFramebufferStatus");
    p.drawBuffers = LoadGlProc<PFNGLDRAWBUFFERSPROC>("glDrawBuffers");
    p.clearBufferuiv = LoadGlProc<PFNGLCLEARBUFFERUIVPROC>("glClearBufferuiv");

    p.genBuffers = LoadGlProc<PFNGLGENBUFFERSPROC>("glGenBuffers");
    p.deleteBuffers = LoadGlProc<PFNGLDELETEBUFFERSPROC>("glDeleteBuffers");
    p.bindBuffer = LoadGlProc<PFNGLBINDBUFFERPROC>("glBindBuffer");
    p.bufferData = LoadGlProc<PFNGLBUFFERDATAPROC>("glBufferData");
    p.bufferSubData = LoadGlProc<PFNGLBUFFERSUBDATAPROC>("glBufferSubData");

    p.genVertexArrays = LoadGlProc<PFNGLGENVERTEXARRAYSPROC>("glGenVertexArrays");
    p.deleteVertexArrays = LoadGlProc<PFNGLDELETEVERTEXARRAYSPROC>("glDeleteVertexArrays");
    p.bindVertexArray = LoadGlProc<PFNGLBINDVERTEXARRAYPROC>("glBindVertexArray");
    p.enableVertexAttribArray = LoadGlProc<PFNGLENABLEVERTEXATTRIBARRAYPROC>("glEnableVertexAttribArray");
    p.vertexAttribPointer = LoadGlProc<PFNGLVERTEXATTRIBPOINTERPROC>("glVertexAttribPointer");
    p.vertexAttribIPointer = LoadGlProc<PFNGLVERTEXATTRIBIPOINTERPROC>("glVertexAttribIPointer");

    p.createShader = LoadGlProc<PFNGLCREATESHADERPROC>("glCreateShader");
    p.deleteShader = LoadGlProc<PFNGLDELETESHADERPROC>("glDeleteShader");
    p.shaderSource = LoadGlProc<PFNGLSHADERSOURCEPROC>("glShaderSource");
    p.compileShader = LoadGlProc<PFNGLCOMPILESHADERPROC>("glCompileShader");
    p.getShaderiv = LoadGlProc<PFNGLGETSHADERIVPROC>("glGetShaderiv");
    p.getShaderInfoLog = LoadGlProc<PFNGLGETSHADERINFOLOGPROC>("glGetShaderInfoLog");

    p.createProgram = LoadGlProc<PFNGLCREATEPROGRAMPROC>("glCreateProgram");
    p.deleteProgram = LoadGlProc<PFNGLDELETEPROGRAMPROC>("glDeleteProgram");
    p.attachShader = LoadGlProc<PFNGLATTACHSHADERPROC>("glAttachShader");
    p.linkProgram = LoadGlProc<PFNGLLINKPROGRAMPROC>("glLinkProgram");
    p.getProgramiv = LoadGlProc<PFNGLGETPROGRAMIVPROC>("glGetProgramiv");
    p.getProgramInfoLog = LoadGlProc<PFNGLGETPROGRAMINFOLOGPROC>("glGetProgramInfoLog");
    p.useProgram = LoadGlProc<PFNGLUSEPROGRAMPROC>("glUseProgram");

    p.getUniformLocation = LoadGlProc<PFNGLGETUNIFORMLOCATIONPROC>("glGetUniformLocation");
    p.uniform1i = LoadGlProc<PFNGLUNIFORM1IPROC>("glUniform1i");
    p.uniform2ui = LoadGlProc<PFNGLUNIFORM2UIPROC>("glUniform2ui");
    p.uniform3f = LoadGlProc<PFNGLUNIFORM3FPROC>("glUniform3f");
    p.uniform4f = LoadGlProc<PFNGLUNIFORM4FPROC>("glUniform4f");
    p.uniformMatrix3fv = LoadGlProc<PFNGLUNIFORMMATRIX3FVPROC>("glUniformMatrix3fv");
    p.uniformMatrix4fv = LoadGlProc<PFNGLUNIFORMMATRIX4FVPROC>("glUniformMatrix4fv");

    p.activeTexture = LoadGlProc<PFNGLACTIVETEXTUREPROC>("glActiveTexture");
    p.blendFuncSeparate = LoadGlProc<PFNGLBLENDFUNCSEPARATEPROC>("glBlendFuncSeparate");
    return p;
}

struct GlSavedState {
    GLint drawFbo = 0;
    GLint readFbo = 0;
    GLint viewport[4] = {0, 0, 0, 0};
    GLboolean scissorEnabled = GL_FALSE;
    GLint scissorBox[4] = {0, 0, 0, 0};
    GLboolean depthTest = GL_FALSE;
    GLboolean depthMask = GL_TRUE;
    GLint depthFunc = GL_LESS;
    GLboolean cullFace = GL_FALSE;
    GLint cullFaceMode = GL_BACK;
    GLint frontFace = GL_CCW;
    GLboolean blend = GL_FALSE;
    GLint blendSrcRgb = GL_ONE;
    GLint blendDstRgb = GL_ZERO;
    GLint blendSrcAlpha = GL_ONE;
    GLint blendDstAlpha = GL_ZERO;
    GLint program = 0;
    GLint vao = 0;
    GLint arrayBuffer = 0;
    GLint activeTexture = kGlTexture0;
    GLint texture2d = 0;
    GLint packAlignment = 4;
    GLint readBuffer = GL_BACK;
    bool valid = false;

    void Capture(const Gl33Procs& p) noexcept {
        if (wglGetCurrentContext() == nullptr) {
            valid = false;
            return;
        }
        glGetIntegerv(kGlDrawFramebufferBinding, &drawFbo);
        glGetIntegerv(kGlReadFramebufferBinding, &readFbo);
        glGetIntegerv(GL_VIEWPORT, viewport);
        scissorEnabled = glIsEnabled(GL_SCISSOR_TEST);
        glGetIntegerv(GL_SCISSOR_BOX, scissorBox);
        depthTest = glIsEnabled(GL_DEPTH_TEST);
        glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
        glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
        cullFace = glIsEnabled(GL_CULL_FACE);
        glGetIntegerv(GL_CULL_FACE_MODE, &cullFaceMode);
        glGetIntegerv(GL_FRONT_FACE, &frontFace);
        blend = glIsEnabled(GL_BLEND);
        glGetIntegerv(kGlBlendSrcRgb, &blendSrcRgb);
        glGetIntegerv(kGlBlendDstRgb, &blendDstRgb);
        glGetIntegerv(kGlBlendSrcAlpha, &blendSrcAlpha);
        glGetIntegerv(kGlBlendDstAlpha, &blendDstAlpha);
        glGetIntegerv(kGlCurrentProgram, &program);
        glGetIntegerv(kGlVertexArrayBinding, &vao);
        glGetIntegerv(kGlArrayBufferBinding, &arrayBuffer);
        glGetIntegerv(kGlActiveTexture, &activeTexture);
        glGetIntegerv(kGlTextureBinding2D, &texture2d);
        glGetIntegerv(GL_PACK_ALIGNMENT, &packAlignment);
        glGetIntegerv(GL_READ_BUFFER, &readBuffer);
        (void)p;
        valid = true;
    }

    void Restore(const Gl33Procs& p) noexcept {
        if (!valid || wglGetCurrentContext() == nullptr) {
            valid = false;
            return;
        }
        if (p.bindVertexArray) p.bindVertexArray(static_cast<GLuint>(vao));
        if (p.bindBuffer) p.bindBuffer(kGlArrayBuffer, static_cast<GLuint>(arrayBuffer));
        if (p.useProgram) p.useProgram(static_cast<GLuint>(program));
        if (p.activeTexture) p.activeTexture(static_cast<GLenum>(activeTexture));
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture2d));

        if (p.bindFramebuffer) {
            p.bindFramebuffer(kGlDrawFramebuffer, static_cast<GLuint>(drawFbo));
            p.bindFramebuffer(kGlReadFramebuffer, static_cast<GLuint>(readFbo));
        }
        glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        if (scissorEnabled) glEnable(GL_SCISSOR_TEST); else glDisable(GL_SCISSOR_TEST);
        glScissor(scissorBox[0], scissorBox[1], scissorBox[2], scissorBox[3]);

        if (depthTest) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
        glDepthMask(depthMask);
        glDepthFunc(static_cast<GLenum>(depthFunc));

        if (cullFace) glEnable(GL_CULL_FACE); else glDisable(GL_CULL_FACE);
        glCullFace(static_cast<GLenum>(cullFaceMode));
        glFrontFace(static_cast<GLenum>(frontFace));

        if (blend) glEnable(GL_BLEND); else glDisable(GL_BLEND);
        if (p.blendFuncSeparate) {
            p.blendFuncSeparate(
                static_cast<GLenum>(blendSrcRgb),
                static_cast<GLenum>(blendDstRgb),
                static_cast<GLenum>(blendSrcAlpha),
                static_cast<GLenum>(blendDstAlpha));
        }
        glPixelStorei(GL_PACK_ALIGNMENT, packAlignment);
        if (readFbo == 0 && (readBuffer == GL_BACK || readBuffer == GL_FRONT || readBuffer == GL_NONE)) {
            glReadBuffer(static_cast<GLenum>(readBuffer));
        }
        valid = false;
    }
};

class ScopedGlStateGuard {
public:
    explicit ScopedGlStateGuard(const Gl33Procs& p) noexcept : procs_(p) {
        saved_.Capture(procs_);
    }
    ~ScopedGlStateGuard() noexcept {
        saved_.Restore(procs_);
    }
    ScopedGlStateGuard(const ScopedGlStateGuard&) = delete;
    ScopedGlStateGuard& operator=(const ScopedGlStateGuard&) = delete;

private:
    const Gl33Procs& procs_;
    GlSavedState saved_{};
};

GLuint CompileGlShader(const Gl33Procs& p, GLenum stage, const char* src) noexcept {
    const GLuint sh = p.createShader(stage);
    if (sh == 0) return 0;
    p.shaderSource(sh, 1, &src, nullptr);
    p.compileShader(sh);
    GLint ok = 0;
    p.getShaderiv(sh, kGlCompileStatus, &ok);
    if (ok == 0) {
        p.deleteShader(sh);
        return 0;
    }
    return sh;
}

GLuint LinkGlProgram(const Gl33Procs& p, const char* vsSrc, const char* fsSrc) noexcept {
    const GLuint vs = CompileGlShader(p, kGlVertexShader, vsSrc);
    if (vs == 0) return 0;
    const GLuint fs = CompileGlShader(p, kGlFragmentShader, fsSrc);
    if (fs == 0) {
        p.deleteShader(vs);
        return 0;
    }
    const GLuint prog = p.createProgram();
    if (prog == 0) {
        p.deleteShader(vs);
        p.deleteShader(fs);
        return 0;
    }
    p.attachShader(prog, vs);
    p.attachShader(prog, fs);
    p.linkProgram(prog);
    p.deleteShader(vs);
    p.deleteShader(fs);

    GLint ok = 0;
    p.getProgramiv(prog, kGlLinkStatus, &ok);
    if (ok == 0) {
        p.deleteProgram(prog);
        return 0;
    }
    return prog;
}

struct CachedGlMesh {
    std::uintptr_t verticesPtr = 0;
    std::size_t vertexCount = 0;
    std::uintptr_t indicesPtr = 0;
    std::size_t indexCount = 0;
    float checksum = 0.0f;
    GLuint vao = 0;
    GLuint vbo = 0;
    GLuint ebo = 0;
};

struct GlLineVertex {
    float px = 0.0f;
    float py = 0.0f;
    float pz = 0.0f;
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
    std::uint32_t idLo = 0;
    std::uint32_t idHi = 0;
};

constexpr const char* kSkyVs = R"GLSL(#version 330 core
out vec2 vUv;
void main() {
    vec2 pos = vec2(float((gl_VertexID & 1) << 2) - 1.0, float((gl_VertexID & 2) << 1) - 1.0);
    vUv = pos * 0.5 + 0.5;
    gl_Position = vec4(pos, 0.9999, 1.0);
}
)GLSL";

constexpr const char* kSkyFs = R"GLSL(#version 330 core
in vec2 vUv;
uniform vec3 uTopColor;
uniform vec3 uBottomColor;
layout(location = 0) out vec4 oColor;
layout(location = 1) out uvec2 oEntityId;
void main() {
    float t = clamp(1.0 - vUv.y, 0.0, 1.0);
    oColor = vec4(mix(uTopColor, uBottomColor, t), 1.0);
    oEntityId = uvec2(0u, 0u);
}
)GLSL";

constexpr const char* kMeshVs = R"GLSL(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;
layout(location = 3) in vec4 aColor;

uniform mat4 uModel;
uniform mat4 uViewProj;
uniform mat3 uNormalMat;

out vec3 vWorldPos;
out vec3 vWorldNormal;
out vec2 vUv;
out vec4 vColor;

void main() {
    vec4 wp = uModel * vec4(aPos, 1.0);
    vWorldPos = wp.xyz;
    vWorldNormal = normalize(uNormalMat * aNormal);
    vUv = aUv;
    vColor = aColor;
    gl_Position = uViewProj * wp;
}
)GLSL";

constexpr const char* kMeshFs = R"GLSL(#version 330 core
in vec3 vWorldPos;
in vec3 vWorldNormal;
in vec2 vUv;
in vec4 vColor;

uniform vec4 uBaseColor;
uniform vec4 uMatParams; // x=metallic, y=roughness, z=unlit, w=alphaBlend
uniform vec3 uLightDir;  // normalized toward light
uniform vec4 uLightColorInt;
uniform vec3 uAmbient;
uniform vec3 uCameraPos;
uniform uvec2 uEntityId;

layout(location = 0) out vec4 oColor;
layout(location = 1) out uvec2 oEntityId;

const float PI = 3.14159265359;

float DistributionGgx(vec3 N, vec3 H, float roughness) {
    float a = roughness * roughness;
    float a2 = a * a;
    float NdotH = max(dot(N, H), 0.0);
    float denom = (NdotH * NdotH * (a2 - 1.0) + 1.0);
    return a2 / max(PI * denom * denom, 0.0001);
}

float GeometrySchlickGgx(float NdotV, float roughness) {
    float r = roughness + 1.0;
    float k = (r * r) * 0.125;
    return NdotV / max(NdotV * (1.0 - k) + k, 0.0001);
}

void main() {
    vec4 baseCol = clamp(vColor * uBaseColor, 0.0, 1.0);
    if (uMatParams.w > 0.5 && baseCol.a <= 0.01) {
        discard;
    }
    if (uMatParams.z > 0.5) {
        oColor = baseCol;
        oEntityId = uEntityId;
        return;
    }

    vec3 N = normalize(vWorldNormal);
    vec3 V = normalize(uCameraPos - vWorldPos);
    vec3 L = normalize(uLightDir);
    vec3 H = normalize(V + L);

    float metallic = clamp(uMatParams.x, 0.0, 1.0);
    float roughness = clamp(uMatParams.y, 0.06, 1.0);

    vec3 F0 = mix(vec3(0.04), baseCol.rgb, metallic);
    vec3 F = F0 + (1.0 - F0) * pow(clamp(1.0 - max(dot(H, V), 0.0), 0.0, 1.0), 5.0);

    float NDF = DistributionGgx(N, H, roughness);
    float NdotV = max(dot(N, V), 0.001);
    float NdotL = max(dot(N, L), 0.0);
    float G = GeometrySchlickGgx(NdotV, roughness) * GeometrySchlickGgx(NdotL, roughness);

    vec3 spec = (NDF * G * F) / max(4.0 * NdotV * NdotL, 0.001);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    vec3 radiance = uLightColorInt.rgb * uLightColorInt.w;

    float hemi = clamp(N.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 ambient = uAmbient * (0.65 + 0.45 * hemi) * baseCol.rgb;
    vec3 Lo = (kD * baseCol.rgb + spec * 0.85) * radiance * NdotL;
    vec3 litColor = clamp(ambient + Lo, 0.0, 1.0);

    oColor = vec4(litColor, baseCol.a);
    oEntityId = uEntityId;
}
)GLSL";

constexpr const char* kLineVs = R"GLSL(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aColor;
layout(location = 2) in uvec2 aId;

uniform mat4 uViewProj;

out vec4 vColor;
flat out uvec2 vId;

void main() {
    vColor = aColor;
    vId = aId;
    gl_Position = uViewProj * vec4(aPos, 1.0);
}
)GLSL";

constexpr const char* kLineFs = R"GLSL(#version 330 core
in vec4 vColor;
flat in uvec2 vId;
layout(location = 0) out vec4 oColor;
layout(location = 1) out uvec2 oEntityId;
void main() {
    if (vColor.a <= 0.005) discard;
    oColor = vColor;
    oEntityId = vId;
}
)GLSL";
#endif

} // namespace

struct LightRhiTarget::GlPipelineState {
#ifdef _WIN32
    Gl33Procs procs{};
    GlSavedState frameSavedState{};

    GLuint skyProgram = 0;
    GLint skyTopLoc = -1;
    GLint skyBottomLoc = -1;
    GLuint skyVao = 0;

    GLuint meshProgram = 0;
    GLint meshModelLoc = -1;
    GLint meshViewProjLoc = -1;
    GLint meshNormalMatLoc = -1;
    GLint meshBaseColorLoc = -1;
    GLint meshMatParamsLoc = -1;
    GLint meshLightDirLoc = -1;
    GLint meshLightColorIntLoc = -1;
    GLint meshAmbientLoc = -1;
    GLint meshCameraPosLoc = -1;
    GLint meshEntityIdLoc = -1;

    GLuint dynMeshVao = 0;
    GLuint dynMeshVbo = 0;
    GLuint dynMeshEbo = 0;
    std::vector<CachedGlMesh> meshCache;

    GLuint lineProgram = 0;
    GLint lineViewProjLoc = -1;
    GLuint lineVao = 0;
    GLuint lineVbo = 0;
    std::size_t lineVboCapacityBytes = 0;

    bool hasLineViewProj = false;
    FloatMat4 lineViewProj{};
    std::vector<GlLineVertex> depthLines;
    std::vector<GlLineVertex> overlayLines;
#else
    int unused = 0;
#endif
};

LightRhiTarget::LightRhiTarget() = default;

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

    float sx = fy * upZ - fz * upY;
    float sy = fz * upX - fx * upZ;
    float sz = fx * upY - fy * upX;
    const float slen = std::sqrt(sx * sx + sy * sy + sz * sz);
    if (slen > kEpsilon) {
        sx /= slen; sy /= slen; sz /= slen;
    } else {
        sx = 1.0f; sy = 0.0f; sz = 0.0f;
    }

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

const char* LightRhiTarget::BackendName() const noexcept {
    return backend_ == LightRhiBackendKind::OpenGL33 ? "OpenGL 3.3" : "Software";
}

bool LightRhiTarget::Initialize(std::uint32_t width, std::uint32_t height, bool preferOpenGlFbo) {
    Shutdown();
    width_ = std::max<std::uint32_t>(1u, width);
    height_ = std::max<std::uint32_t>(1u, height);

    if (preferOpenGlFbo && TryInitOpenGlFbo()) {
        backend_ = LightRhiBackendKind::OpenGL33;
        return true;
    }

    backend_ = LightRhiBackendKind::Software;
    const std::size_t pixelCount = static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_);
    colorRgba_.assign(pixelCount * 4u, 0u);
    depthBuffer_.assign(pixelCount, 1.0f);
    entityIds_.assign(pixelCount, 0u);
    return true;
}

bool LightRhiTarget::Resize(std::uint32_t width, std::uint32_t height) {
    const std::uint32_t nw = std::max<std::uint32_t>(1u, width);
    const std::uint32_t nh = std::max<std::uint32_t>(1u, height);
    if (backend_ == LightRhiBackendKind::OpenGL33 && nw == width_ && nh == height_ && glFbo_ != 0u) {
        return true;
    }
    if (backend_ == LightRhiBackendKind::Software && nw == width_ && nh == height_ && !colorRgba_.empty()) {
        return true;
    }
    if (backend_ == LightRhiBackendKind::OpenGL33 && gl_ && glFbo_ != 0u) {
        if (TryResizeOpenGlAttachments(nw, nh)) {
            width_ = nw;
            height_ = nh;
            return true;
        }
        return false;
    }
    return Initialize(nw, nh, false);
}

void LightRhiTarget::Shutdown() noexcept {
    DestroyOpenGlFbo();
    colorRgba_.clear();
    depthBuffer_.clear();
    entityIds_.clear();
    width_ = 0;
    height_ = 0;
    drawCalls_ = 0;
    triangles_ = 0;
    backend_ = LightRhiBackendKind::Software;
}

bool LightRhiTarget::TryInitOpenGlFbo() {
#ifdef _WIN32
    if (wglGetCurrentContext() == nullptr || glGetString(GL_VERSION) == nullptr) {
        return false;
    }
    const Gl33Procs procs = LoadGl33Procs();
    if (!procs.Valid()) {
        return false;
    }

    auto state = std::make_unique<GlPipelineState>();
    state->procs = procs;
    ScopedGlStateGuard guard(state->procs);

    // 1. Compile all three GLSL 330 Core shaders
    state->skyProgram = LinkGlProgram(procs, kSkyVs, kSkyFs);
    state->meshProgram = LinkGlProgram(procs, kMeshVs, kMeshFs);
    state->lineProgram = LinkGlProgram(procs, kLineVs, kLineFs);
    if (state->skyProgram == 0 || state->meshProgram == 0 || state->lineProgram == 0) {
        if (state->skyProgram) procs.deleteProgram(state->skyProgram);
        if (state->meshProgram) procs.deleteProgram(state->meshProgram);
        if (state->lineProgram) procs.deleteProgram(state->lineProgram);
        return false;
    }

    state->skyTopLoc = procs.getUniformLocation(state->skyProgram, "uTopColor");
    state->skyBottomLoc = procs.getUniformLocation(state->skyProgram, "uBottomColor");

    state->meshModelLoc = procs.getUniformLocation(state->meshProgram, "uModel");
    state->meshViewProjLoc = procs.getUniformLocation(state->meshProgram, "uViewProj");
    state->meshNormalMatLoc = procs.getUniformLocation(state->meshProgram, "uNormalMat");
    state->meshBaseColorLoc = procs.getUniformLocation(state->meshProgram, "uBaseColor");
    state->meshMatParamsLoc = procs.getUniformLocation(state->meshProgram, "uMatParams");
    state->meshLightDirLoc = procs.getUniformLocation(state->meshProgram, "uLightDir");
    state->meshLightColorIntLoc = procs.getUniformLocation(state->meshProgram, "uLightColorInt");
    state->meshAmbientLoc = procs.getUniformLocation(state->meshProgram, "uAmbient");
    state->meshCameraPosLoc = procs.getUniformLocation(state->meshProgram, "uCameraPos");
    state->meshEntityIdLoc = procs.getUniformLocation(state->meshProgram, "uEntityId");

    state->lineViewProjLoc = procs.getUniformLocation(state->lineProgram, "uViewProj");

    // 2. Allocate VAOs/VBOs/EBOs
    procs.genVertexArrays(1, &state->skyVao);
    procs.genVertexArrays(1, &state->dynMeshVao);
    procs.genBuffers(1, &state->dynMeshVbo);
    procs.genBuffers(1, &state->dynMeshEbo);
    procs.bindVertexArray(state->dynMeshVao);
    procs.bindBuffer(kGlArrayBuffer, state->dynMeshVbo);
    procs.bindBuffer(kGlElementArrayBuffer, state->dynMeshEbo);
    const GLsizei meshStride = static_cast<GLsizei>(sizeof(RhiVertex));
    procs.enableVertexAttribArray(0);
    procs.vertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, meshStride, reinterpret_cast<const void*>(offsetof(RhiVertex, px)));
    procs.enableVertexAttribArray(1);
    procs.vertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, meshStride, reinterpret_cast<const void*>(offsetof(RhiVertex, nx)));
    procs.enableVertexAttribArray(2);
    procs.vertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, meshStride, reinterpret_cast<const void*>(offsetof(RhiVertex, u)));
    procs.enableVertexAttribArray(3);
    procs.vertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, meshStride, reinterpret_cast<const void*>(offsetof(RhiVertex, r)));

    procs.genVertexArrays(1, &state->lineVao);
    procs.genBuffers(1, &state->lineVbo);
    procs.bindVertexArray(state->lineVao);
    procs.bindBuffer(kGlArrayBuffer, state->lineVbo);
    const GLsizei lineStride = static_cast<GLsizei>(sizeof(GlLineVertex));
    procs.enableVertexAttribArray(0);
    procs.vertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, lineStride, reinterpret_cast<const void*>(offsetof(GlLineVertex, px)));
    procs.enableVertexAttribArray(1);
    procs.vertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, lineStride, reinterpret_cast<const void*>(offsetof(GlLineVertex, r)));
    procs.enableVertexAttribArray(2);
    procs.vertexAttribIPointer(2, 2, GL_UNSIGNED_INT, lineStride, reinterpret_cast<const void*>(offsetof(GlLineVertex, idLo)));

    // 3. Create MRT FBO: Color0 (RGBA8) + Color1 (RG32UI EntityID) + Depth24 RBO
    GLuint colorTex = 0;
    glGenTextures(1, &colorTex);
    glBindTexture(GL_TEXTURE_2D, colorTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, kGlClampToEdge);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, kGlClampToEdge);
    glTexImage2D(
        GL_TEXTURE_2D, 0, GL_RGBA8,
        static_cast<GLsizei>(width_), static_cast<GLsizei>(height_),
        0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

    GLuint pickTex = 0;
    glGenTextures(1, &pickTex);
    glBindTexture(GL_TEXTURE_2D, pickTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, kGlClampToEdge);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, kGlClampToEdge);
    glTexImage2D(
        GL_TEXTURE_2D, 0, kGlRg32ui,
        static_cast<GLsizei>(width_), static_cast<GLsizei>(height_),
        0, kGlRgInteger, GL_UNSIGNED_INT, nullptr);

    GLuint rbo = 0;
    procs.genRenderbuffers(1, &rbo);
    procs.bindRenderbuffer(kGlRenderbuffer, rbo);
    procs.renderbufferStorage(
        kGlRenderbuffer, kGlDepthComponent24,
        static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));

    GLuint fbo = 0;
    procs.genFramebuffers(1, &fbo);
    procs.bindFramebuffer(kGlFramebuffer, fbo);
    procs.framebufferTexture2D(kGlFramebuffer, kGlColorAttachment0, GL_TEXTURE_2D, colorTex, 0);
    procs.framebufferTexture2D(kGlFramebuffer, kGlColorAttachment1, GL_TEXTURE_2D, pickTex, 0);
    procs.framebufferRenderbuffer(kGlFramebuffer, kGlDepthAttachment, kGlRenderbuffer, rbo);

    const GLenum bufs[2] = {kGlColorAttachment0, kGlColorAttachment1};
    procs.drawBuffers(2, bufs);
    const GLenum status = procs.checkFramebufferStatus(kGlFramebuffer);

    if (colorTex == 0 || pickTex == 0 || rbo == 0 || fbo == 0 || status != kGlFramebufferComplete) {
        if (fbo) procs.deleteFramebuffers(1, &fbo);
        if (rbo) procs.deleteRenderbuffers(1, &rbo);
        if (colorTex) glDeleteTextures(1, &colorTex);
        if (pickTex) glDeleteTextures(1, &pickTex);
        procs.deleteVertexArrays(1, &state->skyVao);
        procs.deleteVertexArrays(1, &state->dynMeshVao);
        procs.deleteBuffers(1, &state->dynMeshVbo);
        procs.deleteBuffers(1, &state->dynMeshEbo);
        procs.deleteVertexArrays(1, &state->lineVao);
        procs.deleteBuffers(1, &state->lineVbo);
        procs.deleteProgram(state->skyProgram);
        procs.deleteProgram(state->meshProgram);
        procs.deleteProgram(state->lineProgram);
        return false;
    }

    glFbo_ = fbo;
    glColorTex_ = colorTex;
    glPickTex_ = pickTex;
    glDepthRbo_ = rbo;
    gl_ = std::move(state);
    return true;
#else
    return false;
#endif
}

bool LightRhiTarget::TryResizeOpenGlAttachments(std::uint32_t newWidth, std::uint32_t newHeight) {
#ifdef _WIN32
    if (!gl_ || wglGetCurrentContext() == nullptr) {
        return false;
    }
    ScopedGlStateGuard guard(gl_->procs);
    glBindTexture(GL_TEXTURE_2D, glColorTex_);
    glTexImage2D(
        GL_TEXTURE_2D, 0, GL_RGBA8,
        static_cast<GLsizei>(newWidth), static_cast<GLsizei>(newHeight),
        0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

    glBindTexture(GL_TEXTURE_2D, glPickTex_);
    glTexImage2D(
        GL_TEXTURE_2D, 0, kGlRg32ui,
        static_cast<GLsizei>(newWidth), static_cast<GLsizei>(newHeight),
        0, kGlRgInteger, GL_UNSIGNED_INT, nullptr);

    gl_->procs.bindRenderbuffer(kGlRenderbuffer, glDepthRbo_);
    gl_->procs.renderbufferStorage(
        kGlRenderbuffer, kGlDepthComponent24,
        static_cast<GLsizei>(newWidth), static_cast<GLsizei>(newHeight));

    gl_->procs.bindFramebuffer(kGlFramebuffer, glFbo_);
    return gl_->procs.checkFramebufferStatus(kGlFramebuffer) == kGlFramebufferComplete;
#else
    (void)newWidth;
    (void)newHeight;
    return false;
#endif
}

void LightRhiTarget::DestroyOpenGlFbo() noexcept {
#ifdef _WIN32
    const bool hasCtx = (wglGetCurrentContext() != nullptr);
    if (gl_) {
        if (hasCtx) {
            if (gl_->frameSavedState.valid) {
                gl_->frameSavedState.Restore(gl_->procs);
            }
            const Gl33Procs& p = gl_->procs;
            for (const auto& cm : gl_->meshCache) {
                if (cm.vao && p.deleteVertexArrays) p.deleteVertexArrays(1, &cm.vao);
                if (cm.vbo && p.deleteBuffers) p.deleteBuffers(1, &cm.vbo);
                if (cm.ebo && p.deleteBuffers) p.deleteBuffers(1, &cm.ebo);
            }
            if (gl_->skyVao && p.deleteVertexArrays) p.deleteVertexArrays(1, &gl_->skyVao);
            if (gl_->dynMeshVao && p.deleteVertexArrays) p.deleteVertexArrays(1, &gl_->dynMeshVao);
            if (gl_->dynMeshVbo && p.deleteBuffers) p.deleteBuffers(1, &gl_->dynMeshVbo);
            if (gl_->dynMeshEbo && p.deleteBuffers) p.deleteBuffers(1, &gl_->dynMeshEbo);
            if (gl_->lineVao && p.deleteVertexArrays) p.deleteVertexArrays(1, &gl_->lineVao);
            if (gl_->lineVbo && p.deleteBuffers) p.deleteBuffers(1, &gl_->lineVbo);
            if (gl_->skyProgram && p.deleteProgram) p.deleteProgram(gl_->skyProgram);
            if (gl_->meshProgram && p.deleteProgram) p.deleteProgram(gl_->meshProgram);
            if (gl_->lineProgram && p.deleteProgram) p.deleteProgram(gl_->lineProgram);
        }
        gl_.reset();
    }
    if (hasCtx) {
        const Gl33Procs p = LoadGl33Procs();
        if (glFbo_ != 0 && p.deleteFramebuffers) {
            const GLuint f = glFbo_;
            p.deleteFramebuffers(1, &f);
        }
        if (glDepthRbo_ != 0 && p.deleteRenderbuffers) {
            const GLuint r = glDepthRbo_;
            p.deleteRenderbuffers(1, &r);
        }
        if (glColorTex_ != 0) {
            const GLuint t = glColorTex_;
            glDeleteTextures(1, &t);
        }
        if (glPickTex_ != 0) {
            const GLuint pt = glPickTex_;
            glDeleteTextures(1, &pt);
        }
    }
#endif
    glFbo_ = 0;
    glColorTex_ = 0;
    glPickTex_ = 0;
    glDepthRbo_ = 0;
}

void LightRhiTarget::BeginFrame(
    float clearTopR, float clearTopG, float clearTopB,
    float clearBottomR, float clearBottomG, float clearBottomB) {
    drawCalls_ = 0;
    triangles_ = 0;
    if (width_ == 0 || height_ == 0) return;

    if (backend_ == LightRhiBackendKind::OpenGL33) {
        BeginGlFrame(clearTopR, clearTopG, clearTopB, clearBottomR, clearBottomG, clearBottomB);
        return;
    }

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

void LightRhiTarget::BeginGlFrame(
    float clearTopR, float clearTopG, float clearTopB,
    float clearBottomR, float clearBottomG, float clearBottomB) {
#ifdef _WIN32
    if (!gl_ || wglGetCurrentContext() == nullptr) return;
    const Gl33Procs& p = gl_->procs;
    if (!gl_->frameSavedState.valid) {
        gl_->frameSavedState.Capture(p);
    }
    gl_->depthLines.clear();
    gl_->overlayLines.clear();
    gl_->hasLineViewProj = false;

    p.bindFramebuffer(kGlFramebuffer, glFbo_);
    glViewport(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));
    glDisable(GL_SCISSOR_TEST);

    const GLenum drawBufs[2] = {kGlColorAttachment0, kGlColorAttachment1};
    p.drawBuffers(2, drawBufs);

    glDepthMask(GL_TRUE);
    glClearDepth(1.0);
    glClear(GL_DEPTH_BUFFER_BIT);
    const GLuint zeroPick[4] = {0u, 0u, 0u, 0u};
    p.clearBufferuiv(kGlColor, 1, zeroPick);

    // Draw background sky gradient fullscreen triangle with depth disabled
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);

    p.useProgram(gl_->skyProgram);
    p.uniform3f(gl_->skyTopLoc, clearTopR, clearTopG, clearTopB);
    p.uniform3f(gl_->skyBottomLoc, clearBottomR, clearBottomG, clearBottomB);
    p.bindVertexArray(gl_->skyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // Restore standard 3D depth state for subsequent DrawIndexedTriangles calls
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
#else
    (void)clearTopR; (void)clearTopG; (void)clearTopB;
    (void)clearBottomR; (void)clearBottomG; (void)clearBottomB;
#endif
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

    if (backend_ == LightRhiBackendKind::OpenGL33) {
        DrawGlIndexedTriangles(
            vertices, vertexCount, indices, indexCount,
            modelMatrix, viewProjMatrix, material, light,
            cameraPosX, cameraPosY, cameraPosZ, entityId);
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

void LightRhiTarget::DrawGlIndexedTriangles(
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
#ifdef _WIN32
    if (!gl_ || wglGetCurrentContext() == nullptr) return;
    const Gl33Procs& p = gl_->procs;
    ++drawCalls_;
    triangles_ += static_cast<std::uint32_t>(indexCount / 3u);

    float ldx = -light.dirX;
    float ldy = -light.dirY;
    float ldz = -light.dirZ;
    const float llen = std::sqrt(ldx * ldx + ldy * ldy + ldz * ldz);
    if (llen > kEpsilon) {
        ldx /= llen; ldy /= llen; ldz /= llen;
    } else {
        ldx = 0.3f; ldy = 0.85f; ldz = 0.4f;
    }

    p.useProgram(gl_->meshProgram);
    const std::array<float, 9> normalMat = ComputeNormalMatrix3x3(modelMatrix);
    p.uniformMatrix4fv(gl_->meshModelLoc, 1, GL_TRUE, modelMatrix.m.data());
    p.uniformMatrix4fv(gl_->meshViewProjLoc, 1, GL_TRUE, viewProjMatrix.m.data());
    p.uniformMatrix3fv(gl_->meshNormalMatLoc, 1, GL_TRUE, normalMat.data());

    p.uniform4f(gl_->meshBaseColorLoc,
        material.baseColor[0], material.baseColor[1], material.baseColor[2], material.baseColor[3]);
    p.uniform4f(gl_->meshMatParamsLoc,
        material.metallic,
        material.roughness,
        material.unlit ? 1.0f : 0.0f,
        material.alphaBlend ? 1.0f : 0.0f);
    p.uniform3f(gl_->meshLightDirLoc, ldx, ldy, ldz);
    p.uniform4f(gl_->meshLightColorIntLoc, light.colorR, light.colorG, light.colorB, light.intensity);
    p.uniform3f(gl_->meshAmbientLoc, light.ambientR, light.ambientG, light.ambientB);
    p.uniform3f(gl_->meshCameraPosLoc, cameraPosX, cameraPosY, cameraPosZ);

    const GLuint idLo = static_cast<GLuint>(entityId & 0xFFFFFFFFull);
    const GLuint idHi = static_cast<GLuint>((entityId >> 32u) & 0xFFFFFFFFull);
    p.uniform2ui(gl_->meshEntityIdLoc, idLo, idHi);

    // Never overwrite existing pick IDs if a helper/sky geometry has entityId == 0
    if (entityId != 0u) {
        const GLenum bufs[2] = {kGlColorAttachment0, kGlColorAttachment1};
        p.drawBuffers(2, bufs);
    } else {
        const GLenum bufs[1] = {kGlColorAttachment0};
        p.drawBuffers(1, bufs);
    }

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    if (material.doubleSided) {
        glDisable(GL_CULL_FACE);
    } else {
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glFrontFace(GL_CCW);
    }
    if (material.alphaBlend) {
        glEnable(GL_BLEND);
        p.blendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
    } else {
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
    }

    // Lookup or populate cached static VAO/VBO/EBO; fall back to streaming buffers if cache is full
    const std::uintptr_t vPtr = reinterpret_cast<std::uintptr_t>(vertices);
    const std::uintptr_t iPtr = reinterpret_cast<std::uintptr_t>(indices);
    const float checksum = vertices[0].px + vertices[vertexCount - 1].pz * 13.0f + static_cast<float>(indices[0]);
    GLuint targetVao = 0;
    for (const auto& cm : gl_->meshCache) {
        if (cm.verticesPtr == vPtr && cm.vertexCount == vertexCount &&
            cm.indicesPtr == iPtr && cm.indexCount == indexCount &&
            cm.checksum == checksum) {
            targetVao = cm.vao;
            break;
        }
    }

    if (targetVao != 0u) {
        p.bindVertexArray(targetVao);
    } else if (gl_->meshCache.size() < 256u) {
        CachedGlMesh cm{};
        cm.verticesPtr = vPtr;
        cm.vertexCount = vertexCount;
        cm.indicesPtr = iPtr;
        cm.indexCount = indexCount;
        cm.checksum = checksum;
        p.genVertexArrays(1, &cm.vao);
        p.genBuffers(1, &cm.vbo);
        p.genBuffers(1, &cm.ebo);
        p.bindVertexArray(cm.vao);
        p.bindBuffer(kGlArrayBuffer, cm.vbo);
        p.bufferData(kGlArrayBuffer, static_cast<GlSizeiptr>(vertexCount * sizeof(RhiVertex)), vertices, kGlStaticDraw);
        p.bindBuffer(kGlElementArrayBuffer, cm.ebo);
        p.bufferData(kGlElementArrayBuffer, static_cast<GlSizeiptr>(indexCount * sizeof(std::uint32_t)), indices, kGlStaticDraw);
        const GLsizei meshStride = static_cast<GLsizei>(sizeof(RhiVertex));
        p.enableVertexAttribArray(0);
        p.vertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, meshStride, reinterpret_cast<const void*>(offsetof(RhiVertex, px)));
        p.enableVertexAttribArray(1);
        p.vertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, meshStride, reinterpret_cast<const void*>(offsetof(RhiVertex, nx)));
        p.enableVertexAttribArray(2);
        p.vertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, meshStride, reinterpret_cast<const void*>(offsetof(RhiVertex, u)));
        p.enableVertexAttribArray(3);
        p.vertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, meshStride, reinterpret_cast<const void*>(offsetof(RhiVertex, r)));
        gl_->meshCache.push_back(cm);
    } else {
        p.bindVertexArray(gl_->dynMeshVao);
        p.bindBuffer(kGlArrayBuffer, gl_->dynMeshVbo);
        p.bufferData(kGlArrayBuffer, static_cast<GlSizeiptr>(vertexCount * sizeof(RhiVertex)), vertices, kGlStreamDraw);
        p.bindBuffer(kGlElementArrayBuffer, gl_->dynMeshEbo);
        p.bufferData(kGlElementArrayBuffer, static_cast<GlSizeiptr>(indexCount * sizeof(std::uint32_t)), indices, kGlStreamDraw);
    }

    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(indexCount), GL_UNSIGNED_INT, nullptr);
#else
    (void)vertices; (void)vertexCount; (void)indices; (void)indexCount;
    (void)modelMatrix; (void)viewProjMatrix; (void)material; (void)light;
    (void)cameraPosX; (void)cameraPosY; (void)cameraPosZ; (void)entityId;
#endif
}

void LightRhiTarget::DrawLine3D(
    float x0, float y0, float z0,
    float x1, float y1, float z1,
    const FloatMat4& viewProjMatrix,
    float r, float g, float b, float a,
    bool depthTest,
    std::uint64_t entityId) {
    if (width_ == 0 || height_ == 0 || a <= 0.005f) return;

    if (backend_ == LightRhiBackendKind::OpenGL33) {
#ifdef _WIN32
        if (!gl_) return;
        if (gl_->hasLineViewProj &&
            std::memcmp(gl_->lineViewProj.m.data(), viewProjMatrix.m.data(), sizeof(viewProjMatrix.m)) != 0) {
            FlushGlLineBatches();
        }
        gl_->lineViewProj = viewProjMatrix;
        gl_->hasLineViewProj = true;

        const std::uint32_t idLo = static_cast<std::uint32_t>(entityId & 0xFFFFFFFFull);
        const std::uint32_t idHi = static_cast<std::uint32_t>((entityId >> 32u) & 0xFFFFFFFFull);
        auto& dst = depthTest ? gl_->depthLines : gl_->overlayLines;
        dst.push_back(GlLineVertex{x0, y0, z0, r, g, b, a, idLo, idHi});
        dst.push_back(GlLineVertex{x1, y1, z1, r, g, b, a, idLo, idHi});
#else
        (void)x0; (void)y0; (void)z0; (void)x1; (void)y1; (void)z1;
        (void)viewProjMatrix; (void)r; (void)g; (void)b; (void)a;
        (void)depthTest; (void)entityId;
#endif
        return;
    }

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

void LightRhiTarget::FlushGlLineBatches() {
#ifdef _WIN32
    if (!gl_ || wglGetCurrentContext() == nullptr || !gl_->hasLineViewProj) {
        return;
    }
    if (gl_->depthLines.empty() && gl_->overlayLines.empty()) {
        return;
    }
    const Gl33Procs& p = gl_->procs;
    p.useProgram(gl_->lineProgram);
    p.uniformMatrix4fv(gl_->lineViewProjLoc, 1, GL_TRUE, gl_->lineViewProj.m.data());
    p.bindVertexArray(gl_->lineVao);
    p.bindBuffer(kGlArrayBuffer, gl_->lineVbo);

    glEnable(GL_BLEND);
    p.blendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);

    auto emitBatch = [&](const std::vector<GlLineVertex>& verts, bool withDepth) {
        if (verts.empty()) return;
        if (withDepth) {
            glEnable(GL_DEPTH_TEST);
            glDepthFunc(GL_LEQUAL);
        } else {
            glDisable(GL_DEPTH_TEST);
        }
        const std::size_t bytes = verts.size() * sizeof(GlLineVertex);
        if (bytes > gl_->lineVboCapacityBytes) {
            p.bufferData(kGlArrayBuffer, static_cast<GlSizeiptr>(bytes), verts.data(), kGlStreamDraw);
            gl_->lineVboCapacityBytes = bytes;
        } else {
            p.bufferSubData(kGlArrayBuffer, 0, static_cast<GlSizeiptr>(bytes), verts.data());
        }

        // Group contiguous line segments by (id != 0) so id==0 lines never overwrite Color1 pick buffer
        std::size_t idx = 0;
        while (idx + 1 < verts.size()) {
            const bool wantPick = (verts[idx].idLo != 0u || verts[idx].idHi != 0u);
            std::size_t end = idx + 2u;
            while (end + 1 < verts.size()) {
                const bool segPick = (verts[end].idLo != 0u || verts[end].idHi != 0u);
                if (segPick != wantPick) break;
                end += 2u;
            }
            if (wantPick) {
                const GLenum bufs[2] = {kGlColorAttachment0, kGlColorAttachment1};
                p.drawBuffers(2, bufs);
            } else {
                const GLenum bufs[1] = {kGlColorAttachment0};
                p.drawBuffers(1, bufs);
            }
            glDrawArrays(GL_LINES, static_cast<GLint>(idx), static_cast<GLsizei>(end - idx));
            ++drawCalls_;
            idx = end;
        }
    };

    emitBatch(gl_->depthLines, true);
    emitBatch(gl_->overlayLines, false);

    gl_->depthLines.clear();
    gl_->overlayLines.clear();
#endif
}

void LightRhiTarget::EndFrame() {
    if (backend_ == LightRhiBackendKind::OpenGL33) {
        EndGlFrame();
    }
}

void LightRhiTarget::EndGlFrame() {
#ifdef _WIN32
    if (!gl_ || wglGetCurrentContext() == nullptr) return;
    FlushGlLineBatches();
    if (gl_->frameSavedState.valid) {
        gl_->frameSavedState.Restore(gl_->procs);
    }
#endif
}

bool LightRhiTarget::ReadbackColorRgba(std::vector<std::uint8_t>& outRgba) const {
    if (width_ == 0 || height_ == 0) {
        outRgba.clear();
        return false;
    }
    if (backend_ == LightRhiBackendKind::Software) {
        outRgba = colorRgba_;
        return !outRgba.empty();
    }
#ifdef _WIN32
    if (!gl_ || glFbo_ == 0u || wglGetCurrentContext() == nullptr) {
        return false;
    }
    ScopedGlStateGuard guard(gl_->procs);
    gl_->procs.bindFramebuffer(kGlReadFramebuffer, glFbo_);
    glReadBuffer(kGlColorAttachment0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);

    const std::size_t rowBytes = static_cast<std::size_t>(width_) * 4u;
    std::vector<std::uint8_t> bottomUp(rowBytes * static_cast<std::size_t>(height_));
    glReadPixels(
        0, 0,
        static_cast<GLsizei>(width_), static_cast<GLsizei>(height_),
        GL_RGBA, GL_UNSIGNED_BYTE, bottomUp.data());

    outRgba.resize(bottomUp.size());
    for (std::uint32_t y = 0; y < height_; ++y) {
        std::memcpy(
            outRgba.data() + static_cast<std::size_t>(height_ - 1u - y) * rowBytes,
            bottomUp.data() + static_cast<std::size_t>(y) * rowBytes,
            rowBytes);
    }
    return true;
#else
    return false;
#endif
}

std::uint64_t LightRhiTarget::PickEntityAt(std::uint32_t x, std::uint32_t y) const noexcept {
    if (x >= width_ || y >= height_) {
        return 0;
    }
    if (backend_ == LightRhiBackendKind::OpenGL33) {
        return PickEntityAtGl(x, y);
    }
    if (entityIds_.empty()) {
        return 0;
    }
    return entityIds_[static_cast<std::size_t>(y) * width_ + static_cast<std::size_t>(x)];
}

std::uint64_t LightRhiTarget::PickEntityAtGl(std::uint32_t x, std::uint32_t y) const noexcept {
#ifdef _WIN32
    if (!gl_ || glFbo_ == 0u || wglGetCurrentContext() == nullptr) {
        return 0u;
    }
    ScopedGlStateGuard guard(gl_->procs);
    gl_->procs.bindFramebuffer(kGlReadFramebuffer, glFbo_);
    glReadBuffer(kGlColorAttachment1);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);

    GLuint pair[2] = {0u, 0u};
    const GLint glY = static_cast<GLint>(height_ - 1u - y);
    glReadPixels(
        static_cast<GLint>(x), glY, 1, 1,
        kGlRgInteger, GL_UNSIGNED_INT, pair);
    return (static_cast<std::uint64_t>(pair[1]) << 32u) | static_cast<std::uint64_t>(pair[0]);
#else
    (void)x; (void)y;
    return 0u;
#endif
}

} // namespace aero_engine
