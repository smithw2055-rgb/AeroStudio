#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace aero_studio {

struct StudioVec2 {
    float x = 0.0f;
    float y = 0.0f;
    constexpr bool operator==(const StudioVec2& o) const noexcept { return x == o.x && y == o.y; }
};

struct StudioVec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    constexpr bool operator==(const StudioVec3& o) const noexcept { return x == o.x && y == o.y && z == o.z; }
};

struct StudioColor {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
    constexpr bool operator==(const StudioColor& o) const noexcept {
        return r == o.r && g == o.g && b == o.b && a == o.a;
    }
};

struct StudioMat4 {
    std::array<float, 16> m{
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f};

    [[nodiscard]] static constexpr StudioMat4 Identity() noexcept { return StudioMat4{}; }

    [[nodiscard]] std::array<float, 4> TransformVec4(float x, float y, float z, float w) const noexcept {
        return {
            m[0] * x + m[4] * y + m[8] * z + m[12] * w,
            m[1] * x + m[5] * y + m[9] * z + m[13] * w,
            m[2] * x + m[6] * y + m[10] * z + m[14] * w,
            m[3] * x + m[7] * y + m[11] * z + m[15] * w};
    }

    [[nodiscard]] StudioMat4 Multiply(const StudioMat4& rhs) const noexcept {
        StudioMat4 out{};
        for (int col = 0; col < 4; ++col) {
            for (int row = 0; row < 4; ++row) {
                float sum = 0.0f;
                for (int k = 0; k < 4; ++k) {
                    sum += m[static_cast<std::size_t>(k * 4 + row)] *
                           rhs.m[static_cast<std::size_t>(col * 4 + k)];
                }
                out.m[static_cast<std::size_t>(col * 4 + row)] = sum;
            }
        }
        return out;
    }
};

struct StudioTransform3D {
    StudioVec3 position{0.0f, 0.0f, 0.0f};
    StudioVec3 rotationEulerDeg{0.0f, 0.0f, 0.0f};
    StudioVec3 scale{1.0f, 1.0f, 1.0f};
};

enum class StudioGizmoMode : std::uint8_t {
    Translate = 0,
    Rotate = 1,
    Scale = 2,
};

enum class StudioGizmoAxis : std::uint8_t {
    None = 0,
    X = 1,
    Y = 2,
    Z = 3,
    XY = 4,
    XZ = 5,
    YZ = 6,
    Center = 7,
    CornerTL = 8,
    CornerTR = 9,
    CornerBL = 10,
    CornerBR = 11,
};

enum class StudioOrientationFace : std::uint8_t {
    None = 0,
    PosX = 1,
    NegX = 2,
    PosY = 3,
    NegY = 4,
    PosZ = 5,
    NegZ = 6,
};

enum class StudioShadingMode : std::uint8_t {
    Lit = 0,
    Unlit = 1,
    Wireframe = 2,
    Normals = 3,
    EntityIdDebug = 4,
};

enum class StudioGizmoCommandKind : std::uint8_t {
    Line3D = 0,
    WireBox = 1,
    WireSphere = 2,
    WireCircle = 3,
    HandlePoint3D = 4,
    Line2D = 5,
};

struct StudioGizmoCommand {
    StudioGizmoCommandKind kind = StudioGizmoCommandKind::Line3D;
    StudioVec3 p0{};
    StudioVec3 p1{};
    StudioVec3 axisV{0.0f, 1.0f, 0.0f};
    StudioMat4 transform = StudioMat4::Identity();
    float radius = 0.5f;
    int segments = 16;
    StudioColor color{1.0f, 0.9f, 0.2f, 1.0f};
    bool depthTest = true;
    std::uint64_t pickId = 0;
};

// Pure engine-free POD gizmo command list for AeroStudio plugins & hybrid viewport vector overlays.
struct StudioGizmoDrawList {
    std::vector<StudioGizmoCommand> commands;

    void Clear() noexcept { commands.clear(); }
    [[nodiscard]] bool Empty() const noexcept { return commands.empty(); }

    void AddLine3D(
        const StudioVec3& a,
        const StudioVec3& b,
        const StudioColor& col,
        bool depthTest = true,
        std::uint64_t pickId = 0) {
        StudioGizmoCommand cmd{};
        cmd.kind = StudioGizmoCommandKind::Line3D;
        cmd.p0 = a;
        cmd.p1 = b;
        cmd.color = col;
        cmd.depthTest = depthTest;
        cmd.pickId = pickId;
        commands.push_back(cmd);
    }

    void AddLine2D(
        float normX0,
        float normY0,
        float normX1,
        float normY1,
        const StudioColor& col,
        std::uint64_t pickId = 0) {
        StudioGizmoCommand cmd{};
        cmd.kind = StudioGizmoCommandKind::Line2D;
        cmd.p0 = {normX0, normY0, 0.0f};
        cmd.p1 = {normX1, normY1, 0.0f};
        cmd.color = col;
        cmd.depthTest = false;
        cmd.pickId = pickId;
        commands.push_back(cmd);
    }

    void AddWireBox(
        const StudioMat4& worldMat,
        const StudioVec3& center,
        const StudioVec3& halfExtents,
        const StudioColor& col,
        bool depthTest = true,
        std::uint64_t pickId = 0) {
        StudioGizmoCommand cmd{};
        cmd.kind = StudioGizmoCommandKind::WireBox;
        cmd.transform = worldMat;
        cmd.p0 = center;
        cmd.p1 = halfExtents;
        cmd.color = col;
        cmd.depthTest = depthTest;
        cmd.pickId = pickId;
        commands.push_back(cmd);
    }

    void AddWireSphere(
        const StudioVec3& center,
        float radius,
        const StudioColor& col,
        int segments = 16,
        bool depthTest = true,
        std::uint64_t pickId = 0) {
        StudioGizmoCommand cmd{};
        cmd.kind = StudioGizmoCommandKind::WireSphere;
        cmd.p0 = center;
        cmd.radius = radius;
        cmd.segments = segments > 3 ? segments : 16;
        cmd.color = col;
        cmd.depthTest = depthTest;
        cmd.pickId = pickId;
        commands.push_back(cmd);
    }

    void AddWireCircle(
        const StudioVec3& center,
        const StudioVec3& axisU,
        const StudioVec3& axisV,
        float radius,
        const StudioColor& col,
        int segments = 16,
        bool depthTest = true,
        std::uint64_t pickId = 0) {
        StudioGizmoCommand cmd{};
        cmd.kind = StudioGizmoCommandKind::WireCircle;
        cmd.p0 = center;
        cmd.p1 = axisU;
        cmd.axisV = axisV;
        cmd.radius = radius;
        cmd.segments = segments > 3 ? segments : 16;
        cmd.color = col;
        cmd.depthTest = depthTest;
        cmd.pickId = pickId;
        commands.push_back(cmd);
    }

    void AddHandlePoint(
        const StudioVec3& center,
        float worldHalfSize,
        const StudioColor& col,
        bool depthTest = false,
        std::uint64_t pickId = 0) {
        StudioGizmoCommand cmd{};
        cmd.kind = StudioGizmoCommandKind::HandlePoint3D;
        cmd.p0 = center;
        cmd.radius = worldHalfSize;
        cmd.color = col;
        cmd.depthTest = depthTest;
        cmd.pickId = pickId;
        commands.push_back(cmd);
    }
};

} // namespace aero_studio
