#include "aero_engine/world/SceneDocument.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

namespace aero_engine {

namespace {

constexpr float kDegToRad = 3.14159265358979323846f / 180.0f;
constexpr float kRadToDeg = 180.0f / 3.14159265358979323846f;

[[nodiscard]] std::string_view Trim(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
        s.remove_suffix(1);
    }
    return s;
}

[[nodiscard]] std::string EscapeString(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 2u);
    out.push_back('"');
    for (char c : s) {
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else out.push_back(c);
    }
    out.push_back('"');
    return out;
}

[[nodiscard]] bool UnescapeString(std::string_view s, std::string& out) {
    s = Trim(s);
    if (s.size() < 2u || s.front() != '"' || s.back() != '"') return false;
    out.clear();
    out.reserve(s.size() - 2u);
    for (std::size_t i = 1; i + 1 < s.size(); ++i) {
        const char c = s[i];
        if (c == '\\' && i + 2 < s.size()) {
            const char n = s[++i];
            if (n == 'n') out.push_back('\n');
            else if (n == 'r') out.push_back('\r');
            else out.push_back(n);
        } else {
            out.push_back(c);
        }
    }
    return true;
}

[[nodiscard]] std::string FormatFloat4(double v) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.4f", v);
    return std::string(buf);
}

[[nodiscard]] bool ParseDoubleSv(std::string_view sv, double& out) noexcept {
    sv = Trim(sv);
    if (sv.empty()) return false;
    char buf[96];
    const std::size_t n = std::min<std::size_t>(sv.size(), sizeof(buf) - 1u);
    std::memcpy(buf, sv.data(), n);
    buf[n] = '\0';
    char* endp = nullptr;
    out = std::strtod(buf, &endp);
    return endp != buf;
}

[[nodiscard]] bool ParseU64Sv(std::string_view sv, std::uint64_t& out) noexcept {
    sv = Trim(sv);
    if (sv.empty()) return false;
    const auto res = std::from_chars(sv.data(), sv.data() + sv.size(), out);
    return res.ec == std::errc{};
}

[[nodiscard]] bool ParseI64Sv(std::string_view sv, std::int64_t& out) noexcept {
    sv = Trim(sv);
    if (sv.empty()) return false;
    const auto res = std::from_chars(sv.data(), sv.data() + sv.size(), out);
    return res.ec == std::errc{};
}

[[nodiscard]] std::vector<std::string_view> SplitCsv(std::string_view inner) {
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    while (start <= inner.size()) {
        const std::size_t comma = inner.find(',', start);
        if (comma == std::string_view::npos) {
            parts.push_back(Trim(inner.substr(start)));
            break;
        }
        parts.push_back(Trim(inner.substr(start, comma - start)));
        start = comma + 1u;
    }
    return parts;
}

[[nodiscard]] bool ParseColorCsv(std::string_view val, FloatColor& out) {
    const auto p = SplitCsv(val);
    double r = 1.0, g = 1.0, b = 1.0, a = 1.0;
    if (p.size() >= 4u && ParseDoubleSv(p[0], r) && ParseDoubleSv(p[1], g) && ParseDoubleSv(p[2], b) && ParseDoubleSv(p[3], a)) {
        out = {static_cast<float>(r), static_cast<float>(g), static_cast<float>(b), static_cast<float>(a)};
        return true;
    }
    if (p.size() >= 3u && ParseDoubleSv(p[0], r) && ParseDoubleSv(p[1], g) && ParseDoubleSv(p[2], b)) {
        out = {static_cast<float>(r), static_cast<float>(g), static_cast<float>(b), 1.0f};
        return true;
    }
    return false;
}

void AppendEntityRecordLines(const EntityRecord& e, std::string& out) {
    out += "[entity id=" + std::to_string(e.id) + "]\n";
    out += "name=" + EscapeString(e.name) + "\n";
    if (!e.uniqueName.empty()) {
        out += "unique_name=" + EscapeString(e.uniqueName) + "\n";
    }
    out += "parent=" + std::to_string(e.parentId) + "\n";
    out += std::string("active=") + (e.active ? "true" : "false") + "\n";
    if (e.locked) {
        out += "locked=true\n";
    }
    out += "pos=" + FormatFloat4(e.localTransform.position.x) + "," +
           FormatFloat4(e.localTransform.position.y) + "," +
           FormatFloat4(e.localTransform.position.z) + "\n";
    out += "rot=" + FormatFloat4(e.localTransform.rotationEulerDeg.x) + "," +
           FormatFloat4(e.localTransform.rotationEulerDeg.y) + "," +
           FormatFloat4(e.localTransform.rotationEulerDeg.z) + "\n";
    out += "scale=" + FormatFloat4(e.localTransform.scale.x) + "," +
           FormatFloat4(e.localTransform.scale.y) + "," +
           FormatFloat4(e.localTransform.scale.z) + "\n";

    if (e.camera.has_value()) {
        const auto& c = *e.camera;
        out += "camera.projection=" + std::to_string(static_cast<int>(c.projection)) + "\n";
        out += "camera.fov=" + FormatFloat4(c.fovDegrees) + "\n";
        out += "camera.ortho_half_h=" + FormatFloat4(c.orthoHalfHeight) + "\n";
        out += "camera.near=" + FormatFloat4(c.nearPlane) + "\n";
        out += "camera.far=" + FormatFloat4(c.farPlane) + "\n";
        out += std::string("camera.primary=") + (c.isPrimary ? "true" : "false") + "\n";
    }
    if (e.sprite2D.has_value()) {
        const auto& s = *e.sprite2D;
        out += "sprite2d.tex_guid=" + s.textureGuid.toString() + "\n";
        out += "sprite2d.tex_path=" + EscapeString(s.texturePath) + "\n";
        out += "sprite2d.color=" + FormatFloat4(s.color.r) + "," + FormatFloat4(s.color.g) + "," +
               FormatFloat4(s.color.b) + "," + FormatFloat4(s.color.a) + "\n";
        out += "sprite2d.size=" + FormatFloat4(s.size.x) + "," + FormatFloat4(s.size.y) + "\n";
        out += "sprite2d.order=" + std::to_string(s.sortingOrder) + "\n";
    }
    if (e.tilemap2D.has_value()) {
        const auto& tm = *e.tilemap2D;
        out += "tilemap2d.dims=" + std::to_string(tm.width) + "," + std::to_string(tm.height) + "," + FormatFloat4(tm.tileSize) + "\n";
        out += "tilemap2d.color=" + FormatFloat4(tm.tileColor.r) + "," + FormatFloat4(tm.tileColor.g) + "," +
               FormatFloat4(tm.tileColor.b) + "," + FormatFloat4(tm.tileColor.a) + "\n";
        out += "tilemap2d.cells=";
        for (std::size_t i = 0; i < tm.cells.size(); ++i) {
            if (i > 0) out.push_back(',');
            out += std::to_string(tm.cells[i]);
        }
        out.push_back('\n');
    }
    if (e.mesh3D.has_value()) {
        const auto& m = *e.mesh3D;
        out += "mesh3d.primitive=" + std::to_string(static_cast<int>(m.primitive)) + "\n";
        out += "mesh3d.guid=" + m.meshGuid.toString() + "\n";
        out += "mesh3d.path=" + EscapeString(m.meshPath) + "\n";
        if (!m.materialPath.empty()) {
            out += "mesh3d.material=" + EscapeString(m.materialPath) + "\n";
        }
        out += "mesh3d.albedo=" + FormatFloat4(m.albedo.r) + "," + FormatFloat4(m.albedo.g) + "," +
               FormatFloat4(m.albedo.b) + "," + FormatFloat4(m.albedo.a) + "\n";
        out += "mesh3d.metallic=" + FormatFloat4(m.metallic) + "\n";
        out += "mesh3d.roughness=" + FormatFloat4(m.roughness) + "\n";
        out += std::string("mesh3d.unlit=") + (m.unlit ? "true" : "false") + "\n";
    }
    if (e.dirLight3D.has_value()) {
        const auto& l = *e.dirLight3D;
        out += "light3d.color=" + FormatFloat4(l.color.r) + "," + FormatFloat4(l.color.g) + "," +
               FormatFloat4(l.color.b) + "," + FormatFloat4(l.color.a) + "\n";
        out += "light3d.intensity=" + FormatFloat4(l.intensity) + "\n";
        out += std::string("light3d.shadows=") + (l.castShadows ? "true" : "false") + "\n";
    }
    if (e.pointLight3D.has_value()) {
        const auto& pl = *e.pointLight3D;
        out += "pointlight3d.color=" + FormatFloat4(pl.color.r) + "," + FormatFloat4(pl.color.g) + "," +
               FormatFloat4(pl.color.b) + "," + FormatFloat4(pl.color.a) + "\n";
        out += "pointlight3d.intensity=" + FormatFloat4(pl.intensity) + "\n";
        out += "pointlight3d.range=" + FormatFloat4(pl.range) + "\n";
        out += std::string("pointlight3d.shadows=") + (pl.castShadows ? "true" : "false") + "\n";
    }
    if (e.spotLight3D.has_value()) {
        const auto& sl = *e.spotLight3D;
        out += "spotlight3d.color=" + FormatFloat4(sl.color.r) + "," + FormatFloat4(sl.color.g) + "," +
               FormatFloat4(sl.color.b) + "," + FormatFloat4(sl.color.a) + "\n";
        out += "spotlight3d.intensity=" + FormatFloat4(sl.intensity) + "\n";
        out += "spotlight3d.range=" + FormatFloat4(sl.range) + "\n";
        out += "spotlight3d.inner_cone=" + FormatFloat4(sl.innerConeDeg) + "\n";
        out += "spotlight3d.outer_cone=" + FormatFloat4(sl.outerConeDeg) + "\n";
    }
    if (e.worldEnvironment.has_value()) {
        const auto& env = *e.worldEnvironment;
        out += "worldenv.sky_top=" + FormatFloat4(env.skyTop.r) + "," + FormatFloat4(env.skyTop.g) + "," +
               FormatFloat4(env.skyTop.b) + "," + FormatFloat4(env.skyTop.a) + "\n";
        out += "worldenv.sky_horizon=" + FormatFloat4(env.skyHorizon.r) + "," + FormatFloat4(env.skyHorizon.g) + "," +
               FormatFloat4(env.skyHorizon.b) + "," + FormatFloat4(env.skyHorizon.a) + "\n";
        out += "worldenv.ground=" + FormatFloat4(env.groundColor.r) + "," + FormatFloat4(env.groundColor.g) + "," +
               FormatFloat4(env.groundColor.b) + "," + FormatFloat4(env.groundColor.a) + "\n";
        out += "worldenv.fog_density=" + FormatFloat4(env.fogDensity) + "\n";
        out += "worldenv.fog_color=" + FormatFloat4(env.fogColor.r) + "," + FormatFloat4(env.fogColor.g) + "," +
               FormatFloat4(env.fogColor.b) + "," + FormatFloat4(env.fogColor.a) + "\n";
        out += "worldenv.exposure=" + FormatFloat4(env.exposure) + "\n";
    }
    if (e.collider2D.has_value()) {
        const auto& c = *e.collider2D;
        out += "collider2d.extents=" + FormatFloat4(c.halfExtents.x) + "," + FormatFloat4(c.halfExtents.y) + "\n";
        out += "collider2d.offset=" + FormatFloat4(c.offset.x) + "," + FormatFloat4(c.offset.y) + "\n";
        out += std::string("collider2d.trigger=") + (c.isTrigger ? "true" : "false") + "\n";
        out += "collider2d.layer=" + std::to_string(c.layerMask) + "\n";
    }
    if (e.collider3D.has_value()) {
        const auto& c = *e.collider3D;
        out += "collider3d.extents=" + FormatFloat4(c.halfExtents.x) + "," + FormatFloat4(c.halfExtents.y) + "," + FormatFloat4(c.halfExtents.z) + "\n";
        out += "collider3d.offset=" + FormatFloat4(c.offset.x) + "," + FormatFloat4(c.offset.y) + "," + FormatFloat4(c.offset.z) + "\n";
        out += std::string("collider3d.trigger=") + (c.isTrigger ? "true" : "false") + "\n";
        out += "collider3d.layer=" + std::to_string(c.layerMask) + "\n";
    }
    if (e.rigidBody2D.has_value()) {
        const auto& rb = *e.rigidBody2D;
        out += "rb2d.type=" + std::to_string(rb.bodyType) + "\n";
        out += "rb2d.mass=" + FormatFloat4(rb.mass) + "\n";
        out += "rb2d.gravity_scale=" + FormatFloat4(rb.gravityScale) + "\n";
        out += "rb2d.linear_damping=" + FormatFloat4(rb.linearDamping) + "\n";
        out += "rb2d.restitution=" + FormatFloat4(rb.restitution) + "\n";
        out += "rb2d.friction=" + FormatFloat4(rb.friction) + "\n";
        out += std::string("rb2d.fixed_rotation=") + (rb.fixedRotation ? "true" : "false") + "\n";
    }
    if (e.rigidBody3D.has_value()) {
        const auto& rb = *e.rigidBody3D;
        out += "rb3d.type=" + std::to_string(rb.bodyType) + "\n";
        out += "rb3d.mass=" + FormatFloat4(rb.mass) + "\n";
        out += "rb3d.gravity_scale=" + FormatFloat4(rb.gravityScale) + "\n";
        out += "rb3d.linear_damping=" + FormatFloat4(rb.linearDamping) + "\n";
        out += "rb3d.restitution=" + FormatFloat4(rb.restitution) + "\n";
        out += "rb3d.friction=" + FormatFloat4(rb.friction) + "\n";
        out += std::string("rb3d.freeze_rotation=") + (rb.freezeRotation ? "true" : "false") + "\n";
    }
    if (e.audioSource.has_value()) {
        const auto& as = *e.audioSource;
        out += "audio_src.clip=" + EscapeString(as.clipPath) + "\n";
        out += "audio_src.volume=" + FormatFloat4(as.volume) + "\n";
        out += "audio_src.pitch=" + FormatFloat4(as.pitch) + "\n";
        out += std::string("audio_src.loop=") + (as.loop ? "true" : "false") + "\n";
        out += std::string("audio_src.play_on_start=") + (as.playOnStart ? "true" : "false") + "\n";
        out += std::string("audio_src.spatial3d=") + (as.spatial3D ? "true" : "false") + "\n";
        out += "audio_src.max_dist=" + FormatFloat4(as.maxDistance) + "\n";
    }
    if (e.audioListener.has_value()) {
        const auto& al = *e.audioListener;
        out += std::string("audio_listener.primary=") + (al.primary ? "true" : "false") + "\n";
        out += "audio_listener.master_volume=" + FormatFloat4(al.masterVolume) + "\n";
    }
    if (e.sequencerPlayer.has_value()) {
        const auto& sp = *e.sequencerPlayer;
        out += "sequencer.clip=" + EscapeString(sp.clipPath) + "\n";
        out += std::string("sequencer.play_on_start=") + (sp.playOnStart ? "true" : "false") + "\n";
        out += std::string("sequencer.loop=") + (sp.loop ? "true" : "false") + "\n";
        out += "sequencer.speed=" + FormatFloat4(sp.speed) + "\n";
    }
    for (const auto& sig : e.signals) {
        out += "signal.begin=1\n";
        out += "signal.src_comp=" + EscapeString(sig.sourceComponent) + "\n";
        out += "signal.name=" + EscapeString(sig.signalName) + "\n";
        out += "signal.target_id=" + std::to_string(sig.targetEntityId) + "\n";
        out += "signal.target_comp=" + EscapeString(sig.targetComponent) + "\n";
        out += "signal.target_method=" + EscapeString(sig.targetMethod) + "\n";
    }
    for (const auto& sc : e.scripts) {
        out += "script.begin=" + EscapeString(sc.canonicalTypeName) + "," + (sc.enabled ? "true" : "false") + "\n";
        for (const auto& [k, v] : sc.properties) {
            out += "script.prop." + k + "=" + v.SerializeInline() + "\n";
        }
    }
    if (e.prefabInstance.has_value()) {
        const auto& pf = *e.prefabInstance;
        out += "prefab.guid=" + pf.prefabGuid.toString() + "\n";
        out += "prefab.path=" + EscapeString(pf.prefabPath) + "\n";
        for (const auto& [ovKey, ovVal] : pf.overrides) {
            out += "prefab.override." + ovKey + "=" + ovVal.SerializeInline() + "\n";
        }
    }
}

} // namespace

void FloatTransform3D::ToQuaternion(float& qx, float& qy, float& qz, float& qw) const noexcept {
    const float cx = std::cos(rotationEulerDeg.x * kDegToRad * 0.5f);
    const float sx = std::sin(rotationEulerDeg.x * kDegToRad * 0.5f);
    const float cy = std::cos(rotationEulerDeg.y * kDegToRad * 0.5f);
    const float sy = std::sin(rotationEulerDeg.y * kDegToRad * 0.5f);
    const float cz = std::cos(rotationEulerDeg.z * kDegToRad * 0.5f);
    const float sz = std::sin(rotationEulerDeg.z * kDegToRad * 0.5f);

    qw = cx * cy * cz + sx * sy * sz;
    qx = sx * cy * cz - cx * sy * sz;
    qy = cx * sy * cz + sx * cy * sz;
    qz = cx * cy * sz - sx * sy * cz;
}

FloatMat4 FloatTransform3D::ToMatrix() const noexcept {
    float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f;
    ToQuaternion(qx, qy, qz, qw);
    return FloatMat4::Trs(
        position.x, position.y, position.z,
        qx, qy, qz, qw,
        scale.x, scale.y, scale.z);
}

realscript::game::Transform3D FloatTransform3D::ToDeterministic() const noexcept {
    using realscript::game::Fixed;
    using realscript::game::Quat;
    using realscript::game::Vec3;

    auto toFix = [](float f) noexcept {
        return Fixed::fromRaw(static_cast<std::int32_t>(std::lround(f * 256.0f)));
    };

    float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f;
    ToQuaternion(qx, qy, qz, qw);

    return realscript::game::Transform3D{
        Vec3{toFix(position.x), toFix(position.y), toFix(position.z)},
        Quat{toFix(qx), toFix(qy), toFix(qz), toFix(qw)},
        Vec3{toFix(scale.x), toFix(scale.y), toFix(scale.z)}};
}

FloatTransform3D FloatTransform3D::FromDeterministic(const realscript::game::Transform3D& det) noexcept {
    FloatTransform3D out{};
    out.position.x = static_cast<float>(det.position.x.raw) / 256.0f;
    out.position.y = static_cast<float>(det.position.y.raw) / 256.0f;
    out.position.z = static_cast<float>(det.position.z.raw) / 256.0f;
    out.scale.x = static_cast<float>(det.scale.x.raw) / 256.0f;
    out.scale.y = static_cast<float>(det.scale.y.raw) / 256.0f;
    out.scale.z = static_cast<float>(det.scale.z.raw) / 256.0f;

    const float qx = static_cast<float>(det.rotation.x.raw) / 256.0f;
    const float qy = static_cast<float>(det.rotation.y.raw) / 256.0f;
    const float qz = static_cast<float>(det.rotation.z.raw) / 256.0f;
    const float qw = static_cast<float>(det.rotation.w.raw) / 256.0f;

    const float sinrCosp = 2.0f * (qw * qx + qy * qz);
    const float cosrCosp = 1.0f - 2.0f * (qx * qx + qy * qy);
    out.rotationEulerDeg.x = std::atan2(sinrCosp, cosrCosp) * kRadToDeg;

    const float sinp = 2.0f * (qw * qy - qz * qx);
    out.rotationEulerDeg.y = (std::fabs(sinp) >= 1.0f ? std::copysign(3.14159265f * 0.5f, sinp) : std::asin(sinp)) * kRadToDeg;

    const float sinyCosp = 2.0f * (qw * qz + qx * qy);
    const float cosyCosp = 1.0f - 2.0f * (qy * qy + qz * qz);
    out.rotationEulerDeg.z = std::atan2(sinyCosp, cosyCosp) * kRadToDeg;
    return out;
}

std::string ScenePropertyValue::SerializeInline() const {
    if (const auto* b = std::get_if<bool>(&data)) {
        return *b ? "bool(true)" : "bool(false)";
    }
    if (const auto* i = std::get_if<std::int64_t>(&data)) {
        return "int(" + std::to_string(*i) + ")";
    }
    if (const auto* d = std::get_if<double>(&data)) {
        return "float(" + FormatFloat4(*d) + ")";
    }
    if (const auto* s = std::get_if<std::string>(&data)) {
        return EscapeString(*s);
    }
    if (const auto* v2 = std::get_if<FloatVec2>(&data)) {
        return "vec2(" + FormatFloat4(v2->x) + "," + FormatFloat4(v2->y) + ")";
    }
    if (const auto* v3 = std::get_if<FloatVec3>(&data)) {
        return "vec3(" + FormatFloat4(v3->x) + "," + FormatFloat4(v3->y) + "," + FormatFloat4(v3->z) + ")";
    }
    if (const auto* g = std::get_if<realscript::text::AssetGuid>(&data)) {
        return "guid(" + g->toString() + ")";
    }
    if (const auto* er = std::get_if<std::uint64_t>(&data)) {
        return "eref(" + std::to_string(*er) + ")";
    }
    return "null";
}

bool ScenePropertyValue::ParseInline(std::string_view text, ScenePropertyValue& outValue) {
    text = Trim(text);
    if (text == "null") {
        outValue.data = std::monostate{};
        return true;
    }
    if (!text.empty() && text.front() == '"') {
        std::string s;
        if (!UnescapeString(text, s)) return false;
        outValue.data = std::move(s);
        return true;
    }
    const std::size_t lp = text.find('(');
    if (lp != std::string_view::npos && text.back() == ')') {
        const std::string_view tag = text.substr(0, lp);
        const std::string_view inner = text.substr(lp + 1u, text.size() - lp - 2u);
        if (tag == "bool") {
            outValue.data = (Trim(inner) == "true" || Trim(inner) == "1");
            return true;
        }
        if (tag == "int") {
            std::int64_t iv = 0;
            if (!ParseI64Sv(inner, iv)) return false;
            outValue.data = iv;
            return true;
        }
        if (tag == "float") {
            double dv = 0.0;
            if (!ParseDoubleSv(inner, dv)) return false;
            outValue.data = dv;
            return true;
        }
        if (tag == "vec2") {
            const auto p = SplitCsv(inner);
            double x = 0.0, y = 0.0;
            if (p.size() < 2u || !ParseDoubleSv(p[0], x) || !ParseDoubleSv(p[1], y)) return false;
            outValue.data = FloatVec2{static_cast<float>(x), static_cast<float>(y)};
            return true;
        }
        if (tag == "vec3") {
            const auto p = SplitCsv(inner);
            double x = 0.0, y = 0.0, z = 0.0;
            if (p.size() < 3u || !ParseDoubleSv(p[0], x) || !ParseDoubleSv(p[1], y) || !ParseDoubleSv(p[2], z)) return false;
            outValue.data = FloatVec3{static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
            return true;
        }
        if (tag == "guid") {
            auto g = realscript::text::AssetGuid::parse(Trim(inner));
            if (!g.has_value()) return false;
            outValue.data = *g;
            return true;
        }
        if (tag == "eref") {
            std::uint64_t id = 0;
            if (!ParseU64Sv(inner, id)) return false;
            outValue.data = id;
            return true;
        }
    }
    return false;
}

SceneDocument::SceneDocument() {
    guid_ = realscript::text::AssetGuid::fromCanonicalName("scene", "UntitledScene");
}

void SceneDocument::RebuildIndex() noexcept {
    idToIndex_.clear();
    idToIndex_.reserve(entities_.size());
    for (std::size_t i = 0; i < entities_.size(); ++i) {
        idToIndex_[entities_[i].id] = i;
        if (entities_[i].id >= nextEntityId_) {
            nextEntityId_ = entities_[i].id + 1u;
        }
    }
}

EntityRecord& SceneDocument::CreateEntity(std::string name, std::uint64_t parentId, std::uint64_t explicitId) {
    EntityRecord rec;
    rec.id = explicitId != 0 ? explicitId : nextEntityId_++;
    if (rec.id >= nextEntityId_) {
        nextEntityId_ = rec.id + 1u;
    }
    rec.name = std::move(name);
    rec.parentId = parentId;
    const std::size_t idx = entities_.size();
    entities_.push_back(std::move(rec));
    idToIndex_[entities_[idx].id] = idx;
    return entities_[idx];
}

bool SceneDocument::IsAncestorOf(std::uint64_t candidateAncestor, std::uint64_t node) const noexcept {
    std::uint64_t cur = node;
    int guard = 0;
    while (cur != 0 && guard++ < 4096) {
        if (cur == candidateAncestor) return true;
        const EntityRecord* e = FindEntity(cur);
        if (!e) break;
        cur = e->parentId;
    }
    return false;
}

bool SceneDocument::DestroyEntitySubtree(std::uint64_t entityId) {
    if (FindEntity(entityId) == nullptr) return false;
    std::set<std::uint64_t> toRemove;
    toRemove.insert(entityId);
    bool added = true;
    while (added) {
        added = false;
        for (const auto& e : entities_) {
            if (e.parentId != 0 && toRemove.count(e.parentId) > 0 && toRemove.count(e.id) == 0) {
                toRemove.insert(e.id);
                added = true;
            }
        }
    }
    entities_.erase(
        std::remove_if(entities_.begin(), entities_.end(), [&](const EntityRecord& e) {
            return toRemove.count(e.id) > 0;
        }),
        entities_.end());
    RebuildIndex();
    return true;
}

bool SceneDocument::ReparentEntity(std::uint64_t entityId, std::uint64_t newParentId) {
    if (entityId == newParentId) return false;
    if (newParentId != 0 && (FindEntity(newParentId) == nullptr || IsAncestorOf(entityId, newParentId))) {
        return false;
    }
    EntityRecord* e = FindEntity(entityId);
    if (!e) return false;
    e->parentId = newParentId;
    return true;
}

EntityRecord* SceneDocument::FindEntity(std::uint64_t entityId) noexcept {
    const auto it = idToIndex_.find(entityId);
    return it != idToIndex_.end() ? &entities_[it->second] : nullptr;
}

const EntityRecord* SceneDocument::FindEntity(std::uint64_t entityId) const noexcept {
    const auto it = idToIndex_.find(entityId);
    return it != idToIndex_.end() ? &entities_[it->second] : nullptr;
}

const EntityRecord* SceneDocument::FindByUniqueName(std::string_view uniqueName) const noexcept {
    if (!uniqueName.empty() && uniqueName.front() == '%') {
        uniqueName.remove_prefix(1);
    }
    for (const auto& e : entities_) {
        if (e.uniqueName == uniqueName) return &e;
    }
    return nullptr;
}

bool SceneDocument::AddComponentByName(EntityRecord& entity, std::string_view componentName) {
    if (componentName == "Camera" || componentName == "CameraComponent") {
        if (entity.camera.has_value()) return false;
        entity.camera.emplace();
        return true;
    }
    if (componentName == "SpriteRenderer2D" || componentName == "Sprite2D") {
        if (entity.sprite2D.has_value()) return false;
        entity.sprite2D.emplace();
        return true;
    }
    if (componentName == "Tilemap2D") {
        if (entity.tilemap2D.has_value()) return false;
        entity.tilemap2D.emplace();
        return true;
    }
    if (componentName == "MeshRenderer3D" || componentName == "Mesh3D") {
        if (entity.mesh3D.has_value()) return false;
        entity.mesh3D.emplace();
        return true;
    }
    if (componentName == "DirectionalLight3D") {
        if (entity.dirLight3D.has_value()) return false;
        entity.dirLight3D.emplace();
        return true;
    }
    if (componentName == "PointLight3D") {
        if (entity.pointLight3D.has_value()) return false;
        entity.pointLight3D.emplace();
        return true;
    }
    if (componentName == "SpotLight3D") {
        if (entity.spotLight3D.has_value()) return false;
        entity.spotLight3D.emplace();
        return true;
    }
    if (componentName == "WorldEnvironment") {
        if (entity.worldEnvironment.has_value()) return false;
        entity.worldEnvironment.emplace();
        return true;
    }
    if (componentName == "Collider2D" || componentName == "Collider2DData") {
        if (entity.collider2D.has_value()) return false;
        entity.collider2D.emplace();
        return true;
    }
    if (componentName == "Collider3D" || componentName == "Collider3DData") {
        if (entity.collider3D.has_value()) return false;
        entity.collider3D.emplace();
        return true;
    }
    if (componentName == "RigidBody2D" || componentName == "RigidBody2DData") {
        if (entity.rigidBody2D.has_value()) return false;
        entity.rigidBody2D.emplace();
        return true;
    }
    if (componentName == "RigidBody3D" || componentName == "RigidBody3DData") {
        if (entity.rigidBody3D.has_value()) return false;
        entity.rigidBody3D.emplace();
        return true;
    }
    if (componentName == "AudioSource" || componentName == "AudioSourceData") {
        if (entity.audioSource.has_value()) return false;
        entity.audioSource.emplace();
        return true;
    }
    if (componentName == "AudioListener" || componentName == "AudioListenerData") {
        if (entity.audioListener.has_value()) return false;
        entity.audioListener.emplace();
        return true;
    }
    if (componentName == "SequencerPlayer" || componentName == "SequencerPlayerData") {
        if (entity.sequencerPlayer.has_value()) return false;
        entity.sequencerPlayer.emplace();
        return true;
    }
    return false;
}

bool SceneDocument::RemoveComponentByName(EntityRecord& entity, std::string_view componentName) {
    if (componentName == "Camera" || componentName == "CameraComponent") {
        if (!entity.camera.has_value()) return false;
        entity.camera.reset();
        return true;
    }
    if (componentName == "SpriteRenderer2D" || componentName == "Sprite2D") {
        if (!entity.sprite2D.has_value()) return false;
        entity.sprite2D.reset();
        return true;
    }
    if (componentName == "Tilemap2D") {
        if (!entity.tilemap2D.has_value()) return false;
        entity.tilemap2D.reset();
        return true;
    }
    if (componentName == "MeshRenderer3D" || componentName == "Mesh3D") {
        if (!entity.mesh3D.has_value()) return false;
        entity.mesh3D.reset();
        return true;
    }
    if (componentName == "DirectionalLight3D") {
        if (!entity.dirLight3D.has_value()) return false;
        entity.dirLight3D.reset();
        return true;
    }
    if (componentName == "PointLight3D") {
        if (!entity.pointLight3D.has_value()) return false;
        entity.pointLight3D.reset();
        return true;
    }
    if (componentName == "SpotLight3D") {
        if (!entity.spotLight3D.has_value()) return false;
        entity.spotLight3D.reset();
        return true;
    }
    if (componentName == "WorldEnvironment") {
        if (!entity.worldEnvironment.has_value()) return false;
        entity.worldEnvironment.reset();
        return true;
    }
    if (componentName == "Collider2D" || componentName == "Collider2DData") {
        if (!entity.collider2D.has_value()) return false;
        entity.collider2D.reset();
        return true;
    }
    if (componentName == "Collider3D" || componentName == "Collider3DData") {
        if (!entity.collider3D.has_value()) return false;
        entity.collider3D.reset();
        return true;
    }
    if (componentName == "RigidBody2D" || componentName == "RigidBody2DData") {
        if (!entity.rigidBody2D.has_value()) return false;
        entity.rigidBody2D.reset();
        return true;
    }
    if (componentName == "RigidBody3D" || componentName == "RigidBody3DData") {
        if (!entity.rigidBody3D.has_value()) return false;
        entity.rigidBody3D.reset();
        return true;
    }
    if (componentName == "AudioSource" || componentName == "AudioSourceData") {
        if (!entity.audioSource.has_value()) return false;
        entity.audioSource.reset();
        return true;
    }
    if (componentName == "AudioListener" || componentName == "AudioListenerData") {
        if (!entity.audioListener.has_value()) return false;
        entity.audioListener.reset();
        return true;
    }
    if (componentName == "SequencerPlayer" || componentName == "SequencerPlayerData") {
        if (!entity.sequencerPlayer.has_value()) return false;
        entity.sequencerPlayer.reset();
        return true;
    }
    return false;
}

bool SceneDocument::HasComponentByName(const EntityRecord& entity, std::string_view componentName) noexcept {
    if (componentName == "Camera" || componentName == "CameraComponent") return entity.camera.has_value();
    if (componentName == "SpriteRenderer2D" || componentName == "Sprite2D") return entity.sprite2D.has_value();
    if (componentName == "Tilemap2D") return entity.tilemap2D.has_value();
    if (componentName == "MeshRenderer3D" || componentName == "Mesh3D") return entity.mesh3D.has_value();
    if (componentName == "DirectionalLight3D") return entity.dirLight3D.has_value();
    if (componentName == "PointLight3D") return entity.pointLight3D.has_value();
    if (componentName == "SpotLight3D") return entity.spotLight3D.has_value();
    if (componentName == "WorldEnvironment") return entity.worldEnvironment.has_value();
    if (componentName == "Collider2D" || componentName == "Collider2DData") return entity.collider2D.has_value();
    if (componentName == "Collider3D" || componentName == "Collider3DData") return entity.collider3D.has_value();
    if (componentName == "RigidBody2D" || componentName == "RigidBody2DData") return entity.rigidBody2D.has_value();
    if (componentName == "RigidBody3D" || componentName == "RigidBody3DData") return entity.rigidBody3D.has_value();
    if (componentName == "AudioSource" || componentName == "AudioSourceData") return entity.audioSource.has_value();
    if (componentName == "AudioListener" || componentName == "AudioListenerData") return entity.audioListener.has_value();
    if (componentName == "SequencerPlayer" || componentName == "SequencerPlayerData") return entity.sequencerPlayer.has_value();
    return false;
}

std::vector<std::string_view> SceneDocument::BuiltInComponentNames() {
    return {
        "Camera",
        "SpriteRenderer2D",
        "Tilemap2D",
        "MeshRenderer3D",
        "DirectionalLight3D",
        "PointLight3D",
        "SpotLight3D",
        "WorldEnvironment",
        "Collider2D",
        "Collider3D",
        "RigidBody2D",
        "RigidBody3D",
        "AudioSource",
        "AudioListener",
        "SequencerPlayer",
    };
}

bool SceneDocument::GetEntityProperty(
    const EntityRecord& entity,
    std::string_view componentPropPath,
    ScenePropertyValue& outVal) {
    const std::size_t slash = componentPropPath.find('/');
    if (slash == std::string_view::npos) return false;
    const std::string_view comp = componentPropPath.substr(0, slash);
    const std::string_view prop = componentPropPath.substr(slash + 1u);

    if (comp == "Entity") {
        if (prop == "Name") { outVal = ScenePropertyValue(entity.name); return true; }
        if (prop == "UniqueName") { outVal = ScenePropertyValue(entity.uniqueName); return true; }
        if (prop == "Active") { outVal = ScenePropertyValue(entity.active); return true; }
        if (prop == "Locked") { outVal = ScenePropertyValue(entity.locked); return true; }
        return false;
    }
    if (comp == "Transform") {
        if (prop == "Position") { outVal = ScenePropertyValue(entity.localTransform.position); return true; }
        if (prop == "Position.X") { outVal = ScenePropertyValue(static_cast<double>(entity.localTransform.position.x)); return true; }
        if (prop == "Position.Y") { outVal = ScenePropertyValue(static_cast<double>(entity.localTransform.position.y)); return true; }
        if (prop == "Position.Z") { outVal = ScenePropertyValue(static_cast<double>(entity.localTransform.position.z)); return true; }
        if (prop == "Rotation") { outVal = ScenePropertyValue(entity.localTransform.rotationEulerDeg); return true; }
        if (prop == "Rotation.X") { outVal = ScenePropertyValue(static_cast<double>(entity.localTransform.rotationEulerDeg.x)); return true; }
        if (prop == "Rotation.Y") { outVal = ScenePropertyValue(static_cast<double>(entity.localTransform.rotationEulerDeg.y)); return true; }
        if (prop == "Rotation.Z") { outVal = ScenePropertyValue(static_cast<double>(entity.localTransform.rotationEulerDeg.z)); return true; }
        if (prop == "Scale") { outVal = ScenePropertyValue(entity.localTransform.scale); return true; }
        if (prop == "Scale.X") { outVal = ScenePropertyValue(static_cast<double>(entity.localTransform.scale.x)); return true; }
        if (prop == "Scale.Y") { outVal = ScenePropertyValue(static_cast<double>(entity.localTransform.scale.y)); return true; }
        if (prop == "Scale.Z") { outVal = ScenePropertyValue(static_cast<double>(entity.localTransform.scale.z)); return true; }
        return false;
    }
    if ((comp == "Camera" || comp == "CameraComponent") && entity.camera.has_value()) {
        if (prop == "Projection") { outVal = ScenePropertyValue(static_cast<std::int64_t>(entity.camera->projection)); return true; }
        if (prop == "FovDegrees" || prop == "Fov") { outVal = ScenePropertyValue(static_cast<double>(entity.camera->fovDegrees)); return true; }
        if (prop == "OrthoHalfHeight") { outVal = ScenePropertyValue(static_cast<double>(entity.camera->orthoHalfHeight)); return true; }
        if (prop == "NearPlane" || prop == "Near") { outVal = ScenePropertyValue(static_cast<double>(entity.camera->nearPlane)); return true; }
        if (prop == "FarPlane" || prop == "Far") { outVal = ScenePropertyValue(static_cast<double>(entity.camera->farPlane)); return true; }
        if (prop == "IsPrimary" || prop == "Primary") { outVal = ScenePropertyValue(entity.camera->isPrimary); return true; }
        return false;
    }
    if (comp == "MeshRenderer3D" && entity.mesh3D.has_value()) {
        if (prop == "Primitive") { outVal = ScenePropertyValue(static_cast<std::int64_t>(entity.mesh3D->primitive)); return true; }
        if (prop == "MeshPath") { outVal = ScenePropertyValue(entity.mesh3D->meshPath); return true; }
        if (prop == "MaterialPath") { outVal = ScenePropertyValue(entity.mesh3D->materialPath); return true; }
        if (prop == "Metallic") { outVal = ScenePropertyValue(static_cast<double>(entity.mesh3D->metallic)); return true; }
        if (prop == "Roughness") { outVal = ScenePropertyValue(static_cast<double>(entity.mesh3D->roughness)); return true; }
        if (prop == "ColorR") { outVal = ScenePropertyValue(static_cast<double>(entity.mesh3D->albedo.r)); return true; }
        if (prop == "ColorG") { outVal = ScenePropertyValue(static_cast<double>(entity.mesh3D->albedo.g)); return true; }
        if (prop == "ColorB") { outVal = ScenePropertyValue(static_cast<double>(entity.mesh3D->albedo.b)); return true; }
        if (prop == "ColorA") { outVal = ScenePropertyValue(static_cast<double>(entity.mesh3D->albedo.a)); return true; }
        if (prop == "Unlit") { outVal = ScenePropertyValue(entity.mesh3D->unlit); return true; }
        return false;
    }
    if (comp == "SpriteRenderer2D" && entity.sprite2D.has_value()) {
        if (prop == "TexturePath") { outVal = ScenePropertyValue(entity.sprite2D->texturePath); return true; }
        if (prop == "Size") { outVal = ScenePropertyValue(entity.sprite2D->size); return true; }
        if (prop == "SortingOrder") { outVal = ScenePropertyValue(static_cast<std::int64_t>(entity.sprite2D->sortingOrder)); return true; }
        if (prop == "ColorR") { outVal = ScenePropertyValue(static_cast<double>(entity.sprite2D->color.r)); return true; }
        if (prop == "ColorG") { outVal = ScenePropertyValue(static_cast<double>(entity.sprite2D->color.g)); return true; }
        if (prop == "ColorB") { outVal = ScenePropertyValue(static_cast<double>(entity.sprite2D->color.b)); return true; }
        if (prop == "ColorA") { outVal = ScenePropertyValue(static_cast<double>(entity.sprite2D->color.a)); return true; }
        return false;
    }
    if (comp == "DirectionalLight3D" && entity.dirLight3D.has_value()) {
        if (prop == "ColorR") { outVal = ScenePropertyValue(static_cast<double>(entity.dirLight3D->color.r)); return true; }
        if (prop == "ColorG") { outVal = ScenePropertyValue(static_cast<double>(entity.dirLight3D->color.g)); return true; }
        if (prop == "ColorB") { outVal = ScenePropertyValue(static_cast<double>(entity.dirLight3D->color.b)); return true; }
        if (prop == "Intensity") { outVal = ScenePropertyValue(static_cast<double>(entity.dirLight3D->intensity)); return true; }
        if (prop == "CastShadows") { outVal = ScenePropertyValue(entity.dirLight3D->castShadows); return true; }
        return false;
    }
    if (comp == "PointLight3D" && entity.pointLight3D.has_value()) {
        if (prop == "ColorR") { outVal = ScenePropertyValue(static_cast<double>(entity.pointLight3D->color.r)); return true; }
        if (prop == "ColorG") { outVal = ScenePropertyValue(static_cast<double>(entity.pointLight3D->color.g)); return true; }
        if (prop == "ColorB") { outVal = ScenePropertyValue(static_cast<double>(entity.pointLight3D->color.b)); return true; }
        if (prop == "Intensity") { outVal = ScenePropertyValue(static_cast<double>(entity.pointLight3D->intensity)); return true; }
        if (prop == "Range") { outVal = ScenePropertyValue(static_cast<double>(entity.pointLight3D->range)); return true; }
        if (prop == "CastShadows") { outVal = ScenePropertyValue(entity.pointLight3D->castShadows); return true; }
        return false;
    }
    if (comp == "SpotLight3D" && entity.spotLight3D.has_value()) {
        if (prop == "ColorR") { outVal = ScenePropertyValue(static_cast<double>(entity.spotLight3D->color.r)); return true; }
        if (prop == "ColorG") { outVal = ScenePropertyValue(static_cast<double>(entity.spotLight3D->color.g)); return true; }
        if (prop == "ColorB") { outVal = ScenePropertyValue(static_cast<double>(entity.spotLight3D->color.b)); return true; }
        if (prop == "Intensity") { outVal = ScenePropertyValue(static_cast<double>(entity.spotLight3D->intensity)); return true; }
        if (prop == "Range") { outVal = ScenePropertyValue(static_cast<double>(entity.spotLight3D->range)); return true; }
        if (prop == "InnerConeDeg") { outVal = ScenePropertyValue(static_cast<double>(entity.spotLight3D->innerConeDeg)); return true; }
        if (prop == "OuterConeDeg") { outVal = ScenePropertyValue(static_cast<double>(entity.spotLight3D->outerConeDeg)); return true; }
        return false;
    }
    if (comp == "WorldEnvironment" && entity.worldEnvironment.has_value()) {
        if (prop == "SkyTopR") { outVal = ScenePropertyValue(static_cast<double>(entity.worldEnvironment->skyTop.r)); return true; }
        if (prop == "SkyTopG") { outVal = ScenePropertyValue(static_cast<double>(entity.worldEnvironment->skyTop.g)); return true; }
        if (prop == "SkyTopB") { outVal = ScenePropertyValue(static_cast<double>(entity.worldEnvironment->skyTop.b)); return true; }
        if (prop == "SkyHorizonR") { outVal = ScenePropertyValue(static_cast<double>(entity.worldEnvironment->skyHorizon.r)); return true; }
        if (prop == "SkyHorizonG") { outVal = ScenePropertyValue(static_cast<double>(entity.worldEnvironment->skyHorizon.g)); return true; }
        if (prop == "SkyHorizonB") { outVal = ScenePropertyValue(static_cast<double>(entity.worldEnvironment->skyHorizon.b)); return true; }
        if (prop == "GroundColorR") { outVal = ScenePropertyValue(static_cast<double>(entity.worldEnvironment->groundColor.r)); return true; }
        if (prop == "GroundColorG") { outVal = ScenePropertyValue(static_cast<double>(entity.worldEnvironment->groundColor.g)); return true; }
        if (prop == "GroundColorB") { outVal = ScenePropertyValue(static_cast<double>(entity.worldEnvironment->groundColor.b)); return true; }
        if (prop == "FogDensity") { outVal = ScenePropertyValue(static_cast<double>(entity.worldEnvironment->fogDensity)); return true; }
        if (prop == "FogColorR") { outVal = ScenePropertyValue(static_cast<double>(entity.worldEnvironment->fogColor.r)); return true; }
        if (prop == "FogColorG") { outVal = ScenePropertyValue(static_cast<double>(entity.worldEnvironment->fogColor.g)); return true; }
        if (prop == "FogColorB") { outVal = ScenePropertyValue(static_cast<double>(entity.worldEnvironment->fogColor.b)); return true; }
        if (prop == "Exposure") { outVal = ScenePropertyValue(static_cast<double>(entity.worldEnvironment->exposure)); return true; }
        return false;
    }
    if (comp == "Collider2D" && entity.collider2D.has_value()) {
        if (prop == "HalfExtents") { outVal = ScenePropertyValue(entity.collider2D->halfExtents); return true; }
        if (prop == "Offset") { outVal = ScenePropertyValue(entity.collider2D->offset); return true; }
        if (prop == "IsTrigger") { outVal = ScenePropertyValue(entity.collider2D->isTrigger); return true; }
        if (prop == "LayerMask") { outVal = ScenePropertyValue(static_cast<std::int64_t>(entity.collider2D->layerMask)); return true; }
        return false;
    }
    if (comp == "Collider3D" && entity.collider3D.has_value()) {
        if (prop == "HalfExtents") { outVal = ScenePropertyValue(entity.collider3D->halfExtents); return true; }
        if (prop == "Offset") { outVal = ScenePropertyValue(entity.collider3D->offset); return true; }
        if (prop == "IsTrigger") { outVal = ScenePropertyValue(entity.collider3D->isTrigger); return true; }
        if (prop == "LayerMask") { outVal = ScenePropertyValue(static_cast<std::int64_t>(entity.collider3D->layerMask)); return true; }
        return false;
    }
    if (comp == "RigidBody2D" && entity.rigidBody2D.has_value()) {
        if (prop == "BodyType") { outVal = ScenePropertyValue(static_cast<std::int64_t>(entity.rigidBody2D->bodyType)); return true; }
        if (prop == "Mass") { outVal = ScenePropertyValue(static_cast<double>(entity.rigidBody2D->mass)); return true; }
        if (prop == "GravityScale") { outVal = ScenePropertyValue(static_cast<double>(entity.rigidBody2D->gravityScale)); return true; }
        if (prop == "LinearDamping") { outVal = ScenePropertyValue(static_cast<double>(entity.rigidBody2D->linearDamping)); return true; }
        if (prop == "Restitution") { outVal = ScenePropertyValue(static_cast<double>(entity.rigidBody2D->restitution)); return true; }
        if (prop == "Friction") { outVal = ScenePropertyValue(static_cast<double>(entity.rigidBody2D->friction)); return true; }
        if (prop == "FixedRotation") { outVal = ScenePropertyValue(entity.rigidBody2D->fixedRotation); return true; }
        return false;
    }
    if (comp == "RigidBody3D" && entity.rigidBody3D.has_value()) {
        if (prop == "BodyType") { outVal = ScenePropertyValue(static_cast<std::int64_t>(entity.rigidBody3D->bodyType)); return true; }
        if (prop == "Mass") { outVal = ScenePropertyValue(static_cast<double>(entity.rigidBody3D->mass)); return true; }
        if (prop == "GravityScale") { outVal = ScenePropertyValue(static_cast<double>(entity.rigidBody3D->gravityScale)); return true; }
        if (prop == "LinearDamping") { outVal = ScenePropertyValue(static_cast<double>(entity.rigidBody3D->linearDamping)); return true; }
        if (prop == "Restitution") { outVal = ScenePropertyValue(static_cast<double>(entity.rigidBody3D->restitution)); return true; }
        if (prop == "Friction") { outVal = ScenePropertyValue(static_cast<double>(entity.rigidBody3D->friction)); return true; }
        if (prop == "FreezeRotation") { outVal = ScenePropertyValue(entity.rigidBody3D->freezeRotation); return true; }
        return false;
    }
    if (comp == "AudioSource" && entity.audioSource.has_value()) {
        if (prop == "ClipPath") { outVal = ScenePropertyValue(entity.audioSource->clipPath); return true; }
        if (prop == "Volume") { outVal = ScenePropertyValue(static_cast<double>(entity.audioSource->volume)); return true; }
        if (prop == "Pitch") { outVal = ScenePropertyValue(static_cast<double>(entity.audioSource->pitch)); return true; }
        if (prop == "Loop") { outVal = ScenePropertyValue(entity.audioSource->loop); return true; }
        if (prop == "PlayOnStart") { outVal = ScenePropertyValue(entity.audioSource->playOnStart); return true; }
        if (prop == "Spatial3D") { outVal = ScenePropertyValue(entity.audioSource->spatial3D); return true; }
        if (prop == "MaxDistance") { outVal = ScenePropertyValue(static_cast<double>(entity.audioSource->maxDistance)); return true; }
        return false;
    }
    if (comp == "AudioListener" && entity.audioListener.has_value()) {
        if (prop == "Primary") { outVal = ScenePropertyValue(entity.audioListener->primary); return true; }
        if (prop == "MasterVolume") { outVal = ScenePropertyValue(static_cast<double>(entity.audioListener->masterVolume)); return true; }
        return false;
    }
    if (comp == "SequencerPlayer" && entity.sequencerPlayer.has_value()) {
        if (prop == "ClipPath") { outVal = ScenePropertyValue(entity.sequencerPlayer->clipPath); return true; }
        if (prop == "PlayOnStart") { outVal = ScenePropertyValue(entity.sequencerPlayer->playOnStart); return true; }
        if (prop == "Loop") { outVal = ScenePropertyValue(entity.sequencerPlayer->loop); return true; }
        if (prop == "Speed") { outVal = ScenePropertyValue(static_cast<double>(entity.sequencerPlayer->speed)); return true; }
        return false;
    }
    for (const auto& sc : entity.scripts) {
        if (sc.canonicalTypeName == comp) {
            const auto it = sc.properties.find(std::string(prop));
            if (it != sc.properties.end()) {
                outVal = it->second;
                return true;
            }
        }
    }
    return false;
}

bool SceneDocument::SetEntityProperty(
    EntityRecord& entity,
    std::string_view componentPropPath,
    const ScenePropertyValue& val) {
    const std::size_t slash = componentPropPath.find('/');
    if (slash == std::string_view::npos) return false;
    const std::string_view comp = componentPropPath.substr(0, slash);
    const std::string_view prop = componentPropPath.substr(slash + 1u);

    auto asFloat = [](const ScenePropertyValue& v, float& out) -> bool {
        if (const auto* d = std::get_if<double>(&v.data)) { out = static_cast<float>(*d); return true; }
        if (const auto* i = std::get_if<std::int64_t>(&v.data)) { out = static_cast<float>(*i); return true; }
        return false;
    };
    auto asInt = [](const ScenePropertyValue& v, int& out) -> bool {
        if (const auto* i = std::get_if<std::int64_t>(&v.data)) { out = static_cast<int>(*i); return true; }
        if (const auto* d = std::get_if<double>(&v.data)) { out = static_cast<int>(*d); return true; }
        return false;
    };

    if (comp == "Entity") {
        if (prop == "Name") {
            if (const auto* s = std::get_if<std::string>(&val.data)) { entity.name = *s; return true; }
        }
        if (prop == "UniqueName") {
            if (const auto* s = std::get_if<std::string>(&val.data)) { entity.uniqueName = *s; return true; }
        }
        if (prop == "Active") {
            if (const auto* b = std::get_if<bool>(&val.data)) { entity.active = *b; return true; }
        }
        if (prop == "Locked") {
            if (const auto* b = std::get_if<bool>(&val.data)) { entity.locked = *b; return true; }
        }
        return false;
    }
    if (comp == "Transform") {
        float fv = 0.0f;
        if (prop == "Position") {
            if (const auto* v3 = std::get_if<FloatVec3>(&val.data)) { entity.localTransform.position = *v3; return true; }
        }
        if (prop == "Position.X" && asFloat(val, fv)) { entity.localTransform.position.x = fv; return true; }
        if (prop == "Position.Y" && asFloat(val, fv)) { entity.localTransform.position.y = fv; return true; }
        if (prop == "Position.Z" && asFloat(val, fv)) { entity.localTransform.position.z = fv; return true; }
        if (prop == "Rotation") {
            if (const auto* v3 = std::get_if<FloatVec3>(&val.data)) { entity.localTransform.rotationEulerDeg = *v3; return true; }
        }
        if (prop == "Rotation.X" && asFloat(val, fv)) { entity.localTransform.rotationEulerDeg.x = fv; return true; }
        if (prop == "Rotation.Y" && asFloat(val, fv)) { entity.localTransform.rotationEulerDeg.y = fv; return true; }
        if (prop == "Rotation.Z" && asFloat(val, fv)) { entity.localTransform.rotationEulerDeg.z = fv; return true; }
        if (prop == "Scale") {
            if (const auto* v3 = std::get_if<FloatVec3>(&val.data)) { entity.localTransform.scale = *v3; return true; }
        }
        if (prop == "Scale.X" && asFloat(val, fv)) { entity.localTransform.scale.x = fv; return true; }
        if (prop == "Scale.Y" && asFloat(val, fv)) { entity.localTransform.scale.y = fv; return true; }
        if (prop == "Scale.Z" && asFloat(val, fv)) { entity.localTransform.scale.z = fv; return true; }
        return false;
    }
    if ((comp == "Camera" || comp == "CameraComponent") && entity.camera.has_value()) {
        float fv = 0.0f;
        int iv = 0;
        if (prop == "Projection" && asInt(val, iv)) { entity.camera->projection = static_cast<CameraProjectionKind>(iv); return true; }
        if ((prop == "FovDegrees" || prop == "Fov") && asFloat(val, fv)) { entity.camera->fovDegrees = std::clamp(fv, 10.0f, 150.0f); return true; }
        if (prop == "OrthoHalfHeight" && asFloat(val, fv)) { entity.camera->orthoHalfHeight = std::max(0.1f, fv); return true; }
        if ((prop == "NearPlane" || prop == "Near") && asFloat(val, fv)) { entity.camera->nearPlane = std::max(0.001f, fv); return true; }
        if ((prop == "FarPlane" || prop == "Far") && asFloat(val, fv)) { entity.camera->farPlane = std::max(1.0f, fv); return true; }
        if (prop == "IsPrimary" || prop == "Primary") {
            if (const auto* b = std::get_if<bool>(&val.data)) { entity.camera->isPrimary = *b; return true; }
        }
        return false;
    }
    if (comp == "MeshRenderer3D" && entity.mesh3D.has_value()) {
        float fv = 0.0f;
        int iv = 0;
        if (prop == "Primitive" && asInt(val, iv)) { entity.mesh3D->primitive = static_cast<MeshPrimitiveKind>(iv); return true; }
        if (prop == "MeshPath") {
            if (const auto* s = std::get_if<std::string>(&val.data)) { entity.mesh3D->meshPath = *s; return true; }
        }
        if (prop == "MaterialPath") {
            if (const auto* s = std::get_if<std::string>(&val.data)) { entity.mesh3D->materialPath = *s; return true; }
        }
        if (prop == "Metallic" && asFloat(val, fv)) { entity.mesh3D->metallic = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "Roughness" && asFloat(val, fv)) { entity.mesh3D->roughness = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "ColorR" && asFloat(val, fv)) { entity.mesh3D->albedo.r = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "ColorG" && asFloat(val, fv)) { entity.mesh3D->albedo.g = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "ColorB" && asFloat(val, fv)) { entity.mesh3D->albedo.b = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "ColorA" && asFloat(val, fv)) { entity.mesh3D->albedo.a = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "Unlit") {
            if (const auto* b = std::get_if<bool>(&val.data)) { entity.mesh3D->unlit = *b; return true; }
        }
        return false;
    }
    if (comp == "SpriteRenderer2D" && entity.sprite2D.has_value()) {
        float fv = 0.0f;
        if (prop == "TexturePath") {
            if (const auto* s = std::get_if<std::string>(&val.data)) { entity.sprite2D->texturePath = *s; return true; }
        }
        if (prop == "Size") {
            if (const auto* v2 = std::get_if<FloatVec2>(&val.data)) { entity.sprite2D->size = *v2; return true; }
        }
        if (prop == "SortingOrder") {
            if (const auto* iv = std::get_if<std::int64_t>(&val.data)) { entity.sprite2D->sortingOrder = static_cast<int>(*iv); return true; }
        }
        if (prop == "ColorR" && asFloat(val, fv)) { entity.sprite2D->color.r = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "ColorG" && asFloat(val, fv)) { entity.sprite2D->color.g = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "ColorB" && asFloat(val, fv)) { entity.sprite2D->color.b = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "ColorA" && asFloat(val, fv)) { entity.sprite2D->color.a = std::clamp(fv, 0.0f, 1.0f); return true; }
        return false;
    }
    if (comp == "DirectionalLight3D" && entity.dirLight3D.has_value()) {
        float fv = 0.0f;
        if (prop == "ColorR" && asFloat(val, fv)) { entity.dirLight3D->color.r = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "ColorG" && asFloat(val, fv)) { entity.dirLight3D->color.g = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "ColorB" && asFloat(val, fv)) { entity.dirLight3D->color.b = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "Intensity" && asFloat(val, fv)) { entity.dirLight3D->intensity = std::max(0.0f, fv); return true; }
        if (prop == "CastShadows") {
            if (const auto* b = std::get_if<bool>(&val.data)) { entity.dirLight3D->castShadows = *b; return true; }
        }
        return false;
    }
    if (comp == "PointLight3D" && entity.pointLight3D.has_value()) {
        float fv = 0.0f;
        if (prop == "ColorR" && asFloat(val, fv)) { entity.pointLight3D->color.r = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "ColorG" && asFloat(val, fv)) { entity.pointLight3D->color.g = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "ColorB" && asFloat(val, fv)) { entity.pointLight3D->color.b = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "Intensity" && asFloat(val, fv)) { entity.pointLight3D->intensity = std::max(0.0f, fv); return true; }
        if (prop == "Range" && asFloat(val, fv)) { entity.pointLight3D->range = std::max(0.1f, fv); return true; }
        if (prop == "CastShadows") {
            if (const auto* b = std::get_if<bool>(&val.data)) { entity.pointLight3D->castShadows = *b; return true; }
        }
        return false;
    }
    if (comp == "SpotLight3D" && entity.spotLight3D.has_value()) {
        float fv = 0.0f;
        if (prop == "ColorR" && asFloat(val, fv)) { entity.spotLight3D->color.r = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "ColorG" && asFloat(val, fv)) { entity.spotLight3D->color.g = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "ColorB" && asFloat(val, fv)) { entity.spotLight3D->color.b = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "Intensity" && asFloat(val, fv)) { entity.spotLight3D->intensity = std::max(0.0f, fv); return true; }
        if (prop == "Range" && asFloat(val, fv)) { entity.spotLight3D->range = std::max(0.1f, fv); return true; }
        if (prop == "InnerConeDeg" && asFloat(val, fv)) { entity.spotLight3D->innerConeDeg = std::clamp(fv, 1.0f, 89.0f); return true; }
        if (prop == "OuterConeDeg" && asFloat(val, fv)) { entity.spotLight3D->outerConeDeg = std::clamp(fv, 1.0f, 89.5f); return true; }
        return false;
    }
    if (comp == "WorldEnvironment" && entity.worldEnvironment.has_value()) {
        float fv = 0.0f;
        if (prop == "SkyTopR" && asFloat(val, fv)) { entity.worldEnvironment->skyTop.r = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "SkyTopG" && asFloat(val, fv)) { entity.worldEnvironment->skyTop.g = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "SkyTopB" && asFloat(val, fv)) { entity.worldEnvironment->skyTop.b = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "SkyHorizonR" && asFloat(val, fv)) { entity.worldEnvironment->skyHorizon.r = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "SkyHorizonG" && asFloat(val, fv)) { entity.worldEnvironment->skyHorizon.g = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "SkyHorizonB" && asFloat(val, fv)) { entity.worldEnvironment->skyHorizon.b = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "GroundColorR" && asFloat(val, fv)) { entity.worldEnvironment->groundColor.r = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "GroundColorG" && asFloat(val, fv)) { entity.worldEnvironment->groundColor.g = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "GroundColorB" && asFloat(val, fv)) { entity.worldEnvironment->groundColor.b = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "FogDensity" && asFloat(val, fv)) { entity.worldEnvironment->fogDensity = std::max(0.0f, fv); return true; }
        if (prop == "FogColorR" && asFloat(val, fv)) { entity.worldEnvironment->fogColor.r = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "FogColorG" && asFloat(val, fv)) { entity.worldEnvironment->fogColor.g = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "FogColorB" && asFloat(val, fv)) { entity.worldEnvironment->fogColor.b = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "Exposure" && asFloat(val, fv)) { entity.worldEnvironment->exposure = std::clamp(fv, 0.05f, 16.0f); return true; }
        return false;
    }
    if (comp == "Collider2D" && entity.collider2D.has_value()) {
        int iv = 0;
        if (prop == "HalfExtents") {
            if (const auto* v2 = std::get_if<FloatVec2>(&val.data)) { entity.collider2D->halfExtents = *v2; return true; }
        }
        if (prop == "Offset") {
            if (const auto* v2 = std::get_if<FloatVec2>(&val.data)) { entity.collider2D->offset = *v2; return true; }
        }
        if (prop == "IsTrigger") {
            if (const auto* b = std::get_if<bool>(&val.data)) { entity.collider2D->isTrigger = *b; return true; }
        }
        if (prop == "LayerMask" && asInt(val, iv)) { entity.collider2D->layerMask = static_cast<std::uint32_t>(std::max(0, iv)); return true; }
        return false;
    }
    if (comp == "Collider3D" && entity.collider3D.has_value()) {
        int iv = 0;
        if (prop == "HalfExtents") {
            if (const auto* v3 = std::get_if<FloatVec3>(&val.data)) { entity.collider3D->halfExtents = *v3; return true; }
        }
        if (prop == "Offset") {
            if (const auto* v3 = std::get_if<FloatVec3>(&val.data)) { entity.collider3D->offset = *v3; return true; }
        }
        if (prop == "IsTrigger") {
            if (const auto* b = std::get_if<bool>(&val.data)) { entity.collider3D->isTrigger = *b; return true; }
        }
        if (prop == "LayerMask" && asInt(val, iv)) { entity.collider3D->layerMask = static_cast<std::uint32_t>(std::max(0, iv)); return true; }
        return false;
    }
    if (comp == "RigidBody2D" && entity.rigidBody2D.has_value()) {
        float fv = 0.0f;
        int iv = 0;
        if (prop == "BodyType" && asInt(val, iv)) { entity.rigidBody2D->bodyType = std::clamp(iv, 0, 2); return true; }
        if (prop == "Mass" && asFloat(val, fv)) { entity.rigidBody2D->mass = std::max(0.001f, fv); return true; }
        if (prop == "GravityScale" && asFloat(val, fv)) { entity.rigidBody2D->gravityScale = fv; return true; }
        if (prop == "LinearDamping" && asFloat(val, fv)) { entity.rigidBody2D->linearDamping = std::max(0.0f, fv); return true; }
        if (prop == "Restitution" && asFloat(val, fv)) { entity.rigidBody2D->restitution = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "Friction" && asFloat(val, fv)) { entity.rigidBody2D->friction = std::max(0.0f, fv); return true; }
        if (prop == "FixedRotation") {
            if (const auto* b = std::get_if<bool>(&val.data)) { entity.rigidBody2D->fixedRotation = *b; return true; }
        }
        return false;
    }
    if (comp == "RigidBody3D" && entity.rigidBody3D.has_value()) {
        float fv = 0.0f;
        int iv = 0;
        if (prop == "BodyType" && asInt(val, iv)) { entity.rigidBody3D->bodyType = std::clamp(iv, 0, 2); return true; }
        if (prop == "Mass" && asFloat(val, fv)) { entity.rigidBody3D->mass = std::max(0.001f, fv); return true; }
        if (prop == "GravityScale" && asFloat(val, fv)) { entity.rigidBody3D->gravityScale = fv; return true; }
        if (prop == "LinearDamping" && asFloat(val, fv)) { entity.rigidBody3D->linearDamping = std::max(0.0f, fv); return true; }
        if (prop == "Restitution" && asFloat(val, fv)) { entity.rigidBody3D->restitution = std::clamp(fv, 0.0f, 1.0f); return true; }
        if (prop == "Friction" && asFloat(val, fv)) { entity.rigidBody3D->friction = std::max(0.0f, fv); return true; }
        if (prop == "FreezeRotation") {
            if (const auto* b = std::get_if<bool>(&val.data)) { entity.rigidBody3D->freezeRotation = *b; return true; }
        }
        return false;
    }
    if (comp == "AudioSource" && entity.audioSource.has_value()) {
        float fv = 0.0f;
        if (prop == "ClipPath") {
            if (const auto* s = std::get_if<std::string>(&val.data)) { entity.audioSource->clipPath = *s; return true; }
        }
        if (prop == "Volume" && asFloat(val, fv)) { entity.audioSource->volume = std::clamp(fv, 0.0f, 4.0f); return true; }
        if (prop == "Pitch" && asFloat(val, fv)) { entity.audioSource->pitch = std::clamp(fv, 0.1f, 4.0f); return true; }
        if (prop == "Loop") {
            if (const auto* b = std::get_if<bool>(&val.data)) { entity.audioSource->loop = *b; return true; }
        }
        if (prop == "PlayOnStart") {
            if (const auto* b = std::get_if<bool>(&val.data)) { entity.audioSource->playOnStart = *b; return true; }
        }
        if (prop == "Spatial3D") {
            if (const auto* b = std::get_if<bool>(&val.data)) { entity.audioSource->spatial3D = *b; return true; }
        }
        if (prop == "MaxDistance" && asFloat(val, fv)) { entity.audioSource->maxDistance = std::max(0.5f, fv); return true; }
        return false;
    }
    if (comp == "AudioListener" && entity.audioListener.has_value()) {
        float fv = 0.0f;
        if (prop == "Primary") {
            if (const auto* b = std::get_if<bool>(&val.data)) { entity.audioListener->primary = *b; return true; }
        }
        if (prop == "MasterVolume" && asFloat(val, fv)) { entity.audioListener->masterVolume = std::clamp(fv, 0.0f, 4.0f); return true; }
        return false;
    }
    if (comp == "SequencerPlayer" && entity.sequencerPlayer.has_value()) {
        float fv = 0.0f;
        if (prop == "ClipPath") {
            if (const auto* s = std::get_if<std::string>(&val.data)) { entity.sequencerPlayer->clipPath = *s; return true; }
        }
        if (prop == "PlayOnStart") {
            if (const auto* b = std::get_if<bool>(&val.data)) { entity.sequencerPlayer->playOnStart = *b; return true; }
        }
        if (prop == "Loop") {
            if (const auto* b = std::get_if<bool>(&val.data)) { entity.sequencerPlayer->loop = *b; return true; }
        }
        if (prop == "Speed" && asFloat(val, fv)) { entity.sequencerPlayer->speed = std::clamp(fv, 0.0f, 16.0f); return true; }
        return false;
    }
    for (auto& sc : entity.scripts) {
        if (sc.canonicalTypeName == comp) {
            sc.properties[std::string(prop)] = val;
            return true;
        }
    }
    return false;
}

EntityRecord& SceneDocument::InstantiatePrefab(
    realscript::text::AssetGuid prefabGuid,
    std::string prefabPath,
    std::string instanceName,
    std::uint64_t parentId) {
    EntityRecord& inst = CreateEntity(std::move(instanceName), parentId);
    PrefabInstanceData pf{};
    pf.prefabGuid = prefabGuid;
    pf.prefabPath = std::move(prefabPath);
    inst.prefabInstance = std::move(pf);
    return inst;
}

bool SceneDocument::SetPrefabOverride(
    std::uint64_t instanceEntityId,
    std::uint64_t targetPrefabLocalId,
    std::string_view componentPropPath,
    const ScenePropertyValue& val) {
    EntityRecord* inst = FindEntity(instanceEntityId);
    if (!inst || !inst->prefabInstance.has_value()) return false;
    const std::string key = std::to_string(targetPrefabLocalId) + "/" + std::string(componentPropPath);
    inst->prefabInstance->overrides[key] = val;
    return true;
}

bool SceneDocument::RevertPrefabOverride(
    std::uint64_t instanceEntityId,
    std::uint64_t targetPrefabLocalId,
    std::string_view componentPropPath) {
    EntityRecord* inst = FindEntity(instanceEntityId);
    if (!inst || !inst->prefabInstance.has_value()) return false;
    const std::string key = std::to_string(targetPrefabLocalId) + "/" + std::string(componentPropPath);
    return inst->prefabInstance->overrides.erase(key) > 0u;
}

bool SceneDocument::ApplyOverridesToPrefab(
    std::uint64_t instanceEntityId,
    SceneDocument& targetPrefabDoc) {
    EntityRecord* inst = FindEntity(instanceEntityId);
    if (!inst || !inst->prefabInstance.has_value()) return false;
    bool allApplied = true;
    for (const auto& [fullKey, val] : inst->prefabInstance->overrides) {
        const std::size_t slash = fullKey.find('/');
        if (slash == std::string::npos) continue;
        std::uint64_t targetLocalId = 0;
        if (!ParseU64Sv(std::string_view(fullKey).substr(0, slash), targetLocalId)) continue;
        EntityRecord* pfEntity = targetPrefabDoc.FindEntity(targetLocalId);
        if (!pfEntity || !SetEntityProperty(*pfEntity, std::string_view(fullKey).substr(slash + 1u), val)) {
            allApplied = false;
        }
    }
    inst->prefabInstance->overrides.clear();
    return allApplied;
}

bool SceneDocument::ExtractSubtreeToPrefab(
    std::uint64_t subtreeRootId,
    std::string_view prefabRelativePath,
    SceneDocument& outPrefabDoc) {
    const EntityRecord* rootRec = FindEntity(subtreeRootId);
    if (!rootRec) return false;

    const FloatTransform3D savedWorldSlot = rootRec->localTransform;
    const std::uint64_t savedParentId = rootRec->parentId;
    const std::string savedName = rootRec->name;

    std::vector<EntityRecord> extracted;
    extracted.push_back(*rootRec);
    for (const auto& cand : entities_) {
        if (cand.id != subtreeRootId && IsAncestorOf(subtreeRootId, cand.id)) {
            extracted.push_back(cand);
        }
    }

    outPrefabDoc = SceneDocument{};
    outPrefabDoc.SetSceneName(savedName + "Prefab");
    outPrefabDoc.SetGuid(realscript::text::AssetGuid::fromAssetPath(prefabRelativePath));

    std::unordered_map<std::uint64_t, std::uint64_t> oldToPrefabLocalId;
    std::uint64_t nextLocal = 1;
    for (const auto& src : extracted) {
        oldToPrefabLocalId[src.id] = nextLocal++;
    }

    for (const auto& src : extracted) {
        const std::uint64_t localId = oldToPrefabLocalId[src.id];
        const std::uint64_t localParent = (src.id == subtreeRootId)
            ? 0u
            : (oldToPrefabLocalId.count(src.parentId) ? oldToPrefabLocalId[src.parentId] : 0u);
        EntityRecord& dst = outPrefabDoc.CreateEntity(src.name, localParent, localId);
        dst = src;
        dst.id = localId;
        dst.parentId = localParent;
        if (src.id == subtreeRootId) {
            dst.localTransform.position = {0.0f, 0.0f, 0.0f};
        }
    }

    DestroyEntitySubtree(subtreeRootId);
    EntityRecord& inst = CreateEntity(savedName, savedParentId, subtreeRootId);
    inst.localTransform = savedWorldSlot;
    PrefabInstanceData pf{};
    pf.prefabGuid = outPrefabDoc.Guid();
    pf.prefabPath = std::string(prefabRelativePath);
    inst.prefabInstance = std::move(pf);
    return true;
}

std::vector<FlattenedEntity> SceneDocument::Flatten(const PrefabResolverFn& resolver) const {
    std::vector<FlattenedEntity> result;
    result.reserve(entities_.size() * 2u);
    std::uint64_t synthIdCounter = nextEntityId_ + 100000u;

    std::function<void(const SceneDocument&, std::uint64_t, std::uint64_t, const std::map<std::string, ScenePropertyValue>*, int)> expandDoc;
    expandDoc = [&](const SceneDocument& doc,
                    std::uint64_t hostParentRuntimeId,
                    std::uint64_t rootDocEntityOwner,
                    const std::map<std::string, ScenePropertyValue>* activeOverrides,
                    int depth) {
        if (depth > 8) return;
        std::unordered_map<std::uint64_t, std::uint64_t> localToRuntimeId;
        for (const auto& srcEnt : doc.Entities()) {
            const bool isTopScene = (depth == 0);
            const std::uint64_t runtimeId = isTopScene ? srcEnt.id : synthIdCounter++;
            localToRuntimeId[srcEnt.id] = runtimeId;

            if (srcEnt.prefabInstance.has_value() && resolver) {
                const SceneDocument* childPrefab = resolver(
                    srcEnt.prefabInstance->prefabGuid,
                    srcEnt.prefabInstance->prefabPath);
                if (childPrefab && !childPrefab->Entities().empty()) {
                    FlattenedEntity anchor;
                    anchor.resolved = srcEnt;
                    anchor.resolved.id = runtimeId;
                    anchor.resolved.parentId = srcEnt.parentId == 0
                        ? hostParentRuntimeId
                        : (localToRuntimeId.count(srcEnt.parentId) ? localToRuntimeId[srcEnt.parentId] : hostParentRuntimeId);
                    anchor.documentEntityId = isTopScene ? srcEnt.id : rootDocEntityOwner;
                    anchor.prefabSubEntityId = isTopScene ? 0 : srcEnt.id;
                    result.push_back(anchor);

                    expandDoc(
                        *childPrefab,
                        runtimeId,
                        anchor.documentEntityId,
                        &srcEnt.prefabInstance->overrides,
                        depth + 1);
                    continue;
                }
            }

            FlattenedEntity flat;
            flat.resolved = srcEnt;
            flat.resolved.id = runtimeId;
            if (srcEnt.parentId == 0) {
                flat.resolved.parentId = hostParentRuntimeId;
            } else {
                const auto pIt = localToRuntimeId.find(srcEnt.parentId);
                flat.resolved.parentId = pIt != localToRuntimeId.end() ? pIt->second : hostParentRuntimeId;
            }
            flat.documentEntityId = isTopScene ? srcEnt.id : rootDocEntityOwner;
            flat.prefabSubEntityId = isTopScene ? 0 : srcEnt.id;

            if (activeOverrides != nullptr) {
                const std::string prefix = std::to_string(srcEnt.id) + "/";
                for (const auto& [ovKey, ovVal] : *activeOverrides) {
                    if (ovKey.rfind(prefix, 0) == 0) {
                        const std::string subPath = ovKey.substr(prefix.size());
                        if (SetEntityProperty(flat.resolved, subPath, ovVal)) {
                            flat.overriddenPaths.insert(subPath);
                        }
                    }
                }
            }
            result.push_back(std::move(flat));
        }
    };

    expandDoc(*this, 0, 0, nullptr, 0);
    return result;
}

FloatMat4 SceneDocument::ComputeWorldMatrix(std::uint64_t entityId) const noexcept {
    const EntityRecord* e = FindEntity(entityId);
    if (!e) return FloatMat4::Identity();
    FloatMat4 mat = e->localTransform.ToMatrix();
    std::uint64_t curParent = e->parentId;
    int guard = 0;
    while (curParent != 0 && guard++ < 256) {
        const EntityRecord* p = FindEntity(curParent);
        if (!p) break;
        mat = p->localTransform.ToMatrix().Multiply(mat);
        curParent = p->parentId;
    }
    return mat;
}

std::string SceneDocument::SerializeToText() const {
    std::string out;
    out.reserve(128u + entities_.size() * 240u);
    out += "@aero-scene guid=" + guid_.toString() + " version=1 name=" + EscapeString(sceneName_) + "\n";
    for (const auto& e : entities_) {
        out.push_back('\n');
        AppendEntityRecordLines(e, out);
    }
    return out;
}

bool SceneDocument::ParseFromText(std::string_view text, std::string* outError) {
    entities_.clear();
    idToIndex_.clear();
    nextEntityId_ = 1;

    EntityRecord* cur = nullptr;
    bool sawHeader = false;

    std::size_t lineStart = 0;
    int lineNum = 0;
    while (lineStart <= text.size()) {
        const std::size_t nl = text.find('\n', lineStart);
        std::string_view line = nl == std::string_view::npos
            ? text.substr(lineStart)
            : text.substr(lineStart, nl - lineStart);
        lineStart = nl == std::string_view::npos ? text.size() + 1u : nl + 1u;
        ++lineNum;

        line = Trim(line);
        if (line.empty() || line.front() == '#') continue;

        if (line.rfind("@aero-scene", 0) == 0) {
            sawHeader = true;
            const std::size_t guidPos = line.find("guid=");
            if (guidPos != std::string_view::npos) {
                std::string_view rest = line.substr(guidPos + 5u);
                const std::size_t sp = rest.find(' ');
                const std::string_view gStr = sp == std::string_view::npos ? rest : rest.substr(0, sp);
                if (auto parsedGuid = realscript::text::AssetGuid::parse(gStr)) {
                    guid_ = *parsedGuid;
                }
            }
            const std::size_t namePos = line.find("name=");
            if (namePos != std::string_view::npos) {
                std::string parsedName;
                if (UnescapeString(line.substr(namePos + 5u), parsedName)) {
                    sceneName_ = std::move(parsedName);
                }
            }
            continue;
        }

        if (line.front() == '[' && line.back() == ']') {
            const std::size_t idPos = line.find("id=");
            if (idPos == std::string_view::npos) {
                if (outError) *outError = "Line " + std::to_string(lineNum) + ": malformed [entity] header";
                return false;
            }
            std::uint64_t eid = 0;
            const std::string_view idSv = line.substr(idPos + 3u, line.size() - idPos - 4u);
            if (!ParseU64Sv(idSv, eid) || eid == 0) {
                if (outError) *outError = "Line " + std::to_string(lineNum) + ": invalid entity id";
                return false;
            }
            cur = &CreateEntity("Entity", 0, eid);
            continue;
        }

        if (!cur) continue;
        const std::size_t eq = line.find('=');
        if (eq == std::string_view::npos) continue;
        const std::string_view key = Trim(line.substr(0, eq));
        const std::string_view val = Trim(line.substr(eq + 1u));

        if (key == "name") { (void)UnescapeString(val, cur->name); }
        else if (key == "unique_name") { (void)UnescapeString(val, cur->uniqueName); }
        else if (key == "parent") { (void)ParseU64Sv(val, cur->parentId); }
        else if (key == "active") { cur->active = (val == "true" || val == "1"); }
        else if (key == "locked") { cur->locked = (val == "true" || val == "1"); }
        else if (key == "pos") {
            const auto p = SplitCsv(val);
            double x = 0, y = 0, z = 0;
            if (p.size() >= 3u && ParseDoubleSv(p[0], x) && ParseDoubleSv(p[1], y) && ParseDoubleSv(p[2], z)) {
                cur->localTransform.position = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
            }
        } else if (key == "rot") {
            const auto p = SplitCsv(val);
            double x = 0, y = 0, z = 0;
            if (p.size() >= 3u && ParseDoubleSv(p[0], x) && ParseDoubleSv(p[1], y) && ParseDoubleSv(p[2], z)) {
                cur->localTransform.rotationEulerDeg = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
            }
        } else if (key == "scale") {
            const auto p = SplitCsv(val);
            double x = 1, y = 1, z = 1;
            if (p.size() >= 3u && ParseDoubleSv(p[0], x) && ParseDoubleSv(p[1], y) && ParseDoubleSv(p[2], z)) {
                cur->localTransform.scale = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
            }
        } else if (key.rfind("camera.", 0) == 0) {
            if (!cur->camera.has_value()) cur->camera.emplace();
            double dv = 0;
            std::int64_t iv = 0;
            if (key == "camera.projection" && ParseI64Sv(val, iv)) cur->camera->projection = static_cast<CameraProjectionKind>(iv);
            else if (key == "camera.fov" && ParseDoubleSv(val, dv)) cur->camera->fovDegrees = static_cast<float>(dv);
            else if (key == "camera.ortho_half_h" && ParseDoubleSv(val, dv)) cur->camera->orthoHalfHeight = static_cast<float>(dv);
            else if (key == "camera.near" && ParseDoubleSv(val, dv)) cur->camera->nearPlane = static_cast<float>(dv);
            else if (key == "camera.far" && ParseDoubleSv(val, dv)) cur->camera->farPlane = static_cast<float>(dv);
            else if (key == "camera.primary") cur->camera->isPrimary = (val == "true");
        } else if (key.rfind("sprite2d.", 0) == 0) {
            if (!cur->sprite2D.has_value()) cur->sprite2D.emplace();
            if (key == "sprite2d.tex_guid") { if (auto g = realscript::text::AssetGuid::parse(val)) cur->sprite2D->textureGuid = *g; }
            else if (key == "sprite2d.tex_path") { (void)UnescapeString(val, cur->sprite2D->texturePath); }
            else if (key == "sprite2d.color") { (void)ParseColorCsv(val, cur->sprite2D->color); }
            else if (key == "sprite2d.size") {
                const auto p = SplitCsv(val);
                double w = 1, h = 1;
                if (p.size() >= 2u && ParseDoubleSv(p[0], w) && ParseDoubleSv(p[1], h)) {
                    cur->sprite2D->size = {static_cast<float>(w), static_cast<float>(h)};
                }
            } else if (key == "sprite2d.order") {
                std::int64_t iv = 0;
                if (ParseI64Sv(val, iv)) cur->sprite2D->sortingOrder = static_cast<int>(iv);
            }
        } else if (key.rfind("tilemap2d.", 0) == 0) {
            if (!cur->tilemap2D.has_value()) cur->tilemap2D.emplace();
            if (key == "tilemap2d.dims") {
                const auto p = SplitCsv(val);
                std::int64_t w = 8, h = 4;
                double ts = 1.0;
                if (p.size() >= 3u && ParseI64Sv(p[0], w) && ParseI64Sv(p[1], h) && ParseDoubleSv(p[2], ts)) {
                    cur->tilemap2D->width = static_cast<int>(w);
                    cur->tilemap2D->height = static_cast<int>(h);
                    cur->tilemap2D->tileSize = static_cast<float>(ts);
                }
            } else if (key == "tilemap2d.color") { (void)ParseColorCsv(val, cur->tilemap2D->tileColor); }
            else if (key == "tilemap2d.cells") {
                cur->tilemap2D->cells.clear();
                if (!val.empty()) {
                    for (std::string_view cellSv : SplitCsv(val)) {
                        std::int64_t cv = 0;
                        if (ParseI64Sv(cellSv, cv)) cur->tilemap2D->cells.push_back(static_cast<int>(cv));
                    }
                }
            }
        } else if (key.rfind("mesh3d.", 0) == 0) {
            if (!cur->mesh3D.has_value()) cur->mesh3D.emplace();
            double dv = 0;
            std::int64_t iv = 0;
            if (key == "mesh3d.primitive" && ParseI64Sv(val, iv)) cur->mesh3D->primitive = static_cast<MeshPrimitiveKind>(iv);
            else if (key == "mesh3d.guid") { if (auto g = realscript::text::AssetGuid::parse(val)) cur->mesh3D->meshGuid = *g; }
            else if (key == "mesh3d.path") { (void)UnescapeString(val, cur->mesh3D->meshPath); }
            else if (key == "mesh3d.material") { (void)UnescapeString(val, cur->mesh3D->materialPath); }
            else if (key == "mesh3d.albedo") { (void)ParseColorCsv(val, cur->mesh3D->albedo); }
            else if (key == "mesh3d.metallic" && ParseDoubleSv(val, dv)) cur->mesh3D->metallic = static_cast<float>(dv);
            else if (key == "mesh3d.roughness" && ParseDoubleSv(val, dv)) cur->mesh3D->roughness = static_cast<float>(dv);
            else if (key == "mesh3d.unlit") cur->mesh3D->unlit = (val == "true");
        } else if (key.rfind("light3d.", 0) == 0) {
            if (!cur->dirLight3D.has_value()) cur->dirLight3D.emplace();
            double dv = 0;
            if (key == "light3d.color") { (void)ParseColorCsv(val, cur->dirLight3D->color); }
            else if (key == "light3d.intensity" && ParseDoubleSv(val, dv)) cur->dirLight3D->intensity = static_cast<float>(dv);
            else if (key == "light3d.shadows") cur->dirLight3D->castShadows = (val == "true");
        } else if (key.rfind("pointlight3d.", 0) == 0) {
            if (!cur->pointLight3D.has_value()) cur->pointLight3D.emplace();
            double dv = 0;
            if (key == "pointlight3d.color") { (void)ParseColorCsv(val, cur->pointLight3D->color); }
            else if (key == "pointlight3d.intensity" && ParseDoubleSv(val, dv)) cur->pointLight3D->intensity = static_cast<float>(dv);
            else if (key == "pointlight3d.range" && ParseDoubleSv(val, dv)) cur->pointLight3D->range = static_cast<float>(dv);
            else if (key == "pointlight3d.shadows") cur->pointLight3D->castShadows = (val == "true");
        } else if (key.rfind("spotlight3d.", 0) == 0) {
            if (!cur->spotLight3D.has_value()) cur->spotLight3D.emplace();
            double dv = 0;
            if (key == "spotlight3d.color") { (void)ParseColorCsv(val, cur->spotLight3D->color); }
            else if (key == "spotlight3d.intensity" && ParseDoubleSv(val, dv)) cur->spotLight3D->intensity = static_cast<float>(dv);
            else if (key == "spotlight3d.range" && ParseDoubleSv(val, dv)) cur->spotLight3D->range = static_cast<float>(dv);
            else if (key == "spotlight3d.inner_cone" && ParseDoubleSv(val, dv)) cur->spotLight3D->innerConeDeg = static_cast<float>(dv);
            else if (key == "spotlight3d.outer_cone" && ParseDoubleSv(val, dv)) cur->spotLight3D->outerConeDeg = static_cast<float>(dv);
        } else if (key.rfind("worldenv.", 0) == 0) {
            if (!cur->worldEnvironment.has_value()) cur->worldEnvironment.emplace();
            double dv = 0;
            if (key == "worldenv.sky_top") { (void)ParseColorCsv(val, cur->worldEnvironment->skyTop); }
            else if (key == "worldenv.sky_horizon") { (void)ParseColorCsv(val, cur->worldEnvironment->skyHorizon); }
            else if (key == "worldenv.ground") { (void)ParseColorCsv(val, cur->worldEnvironment->groundColor); }
            else if (key == "worldenv.fog_density" && ParseDoubleSv(val, dv)) cur->worldEnvironment->fogDensity = static_cast<float>(dv);
            else if (key == "worldenv.fog_color") { (void)ParseColorCsv(val, cur->worldEnvironment->fogColor); }
            else if (key == "worldenv.exposure" && ParseDoubleSv(val, dv)) cur->worldEnvironment->exposure = static_cast<float>(dv);
        } else if (key.rfind("collider2d.", 0) == 0) {
            if (!cur->collider2D.has_value()) cur->collider2D.emplace();
            if (key == "collider2d.extents") {
                const auto p = SplitCsv(val);
                double x = 0.5, y = 0.5;
                if (p.size() >= 2u && ParseDoubleSv(p[0], x) && ParseDoubleSv(p[1], y)) {
                    cur->collider2D->halfExtents = {static_cast<float>(x), static_cast<float>(y)};
                }
            } else if (key == "collider2d.offset") {
                const auto p = SplitCsv(val);
                double x = 0, y = 0;
                if (p.size() >= 2u && ParseDoubleSv(p[0], x) && ParseDoubleSv(p[1], y)) {
                    cur->collider2D->offset = {static_cast<float>(x), static_cast<float>(y)};
                }
            } else if (key == "collider2d.trigger") cur->collider2D->isTrigger = (val == "true");
            else if (key == "collider2d.layer") { std::uint64_t u = 1; if (ParseU64Sv(val, u)) cur->collider2D->layerMask = static_cast<std::uint32_t>(u); }
        } else if (key.rfind("collider3d.", 0) == 0) {
            if (!cur->collider3D.has_value()) cur->collider3D.emplace();
            if (key == "collider3d.extents") {
                const auto p = SplitCsv(val);
                double x = 0.5, y = 0.5, z = 0.5;
                if (p.size() >= 3u && ParseDoubleSv(p[0], x) && ParseDoubleSv(p[1], y) && ParseDoubleSv(p[2], z)) {
                    cur->collider3D->halfExtents = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
                }
            } else if (key == "collider3d.offset") {
                const auto p = SplitCsv(val);
                double x = 0, y = 0, z = 0;
                if (p.size() >= 3u && ParseDoubleSv(p[0], x) && ParseDoubleSv(p[1], y) && ParseDoubleSv(p[2], z)) {
                    cur->collider3D->offset = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
                }
            } else if (key == "collider3d.trigger") cur->collider3D->isTrigger = (val == "true");
            else if (key == "collider3d.layer") { std::uint64_t u = 1; if (ParseU64Sv(val, u)) cur->collider3D->layerMask = static_cast<std::uint32_t>(u); }
        } else if (key.rfind("rb2d.", 0) == 0) {
            if (!cur->rigidBody2D.has_value()) cur->rigidBody2D.emplace();
            double dv = 0;
            std::int64_t iv = 0;
            if (key == "rb2d.type" && ParseI64Sv(val, iv)) cur->rigidBody2D->bodyType = static_cast<int>(iv);
            else if (key == "rb2d.mass" && ParseDoubleSv(val, dv)) cur->rigidBody2D->mass = static_cast<float>(dv);
            else if (key == "rb2d.gravity_scale" && ParseDoubleSv(val, dv)) cur->rigidBody2D->gravityScale = static_cast<float>(dv);
            else if (key == "rb2d.linear_damping" && ParseDoubleSv(val, dv)) cur->rigidBody2D->linearDamping = static_cast<float>(dv);
            else if (key == "rb2d.restitution" && ParseDoubleSv(val, dv)) cur->rigidBody2D->restitution = static_cast<float>(dv);
            else if (key == "rb2d.friction" && ParseDoubleSv(val, dv)) cur->rigidBody2D->friction = static_cast<float>(dv);
            else if (key == "rb2d.fixed_rotation") cur->rigidBody2D->fixedRotation = (val == "true");
        } else if (key.rfind("rb3d.", 0) == 0) {
            if (!cur->rigidBody3D.has_value()) cur->rigidBody3D.emplace();
            double dv = 0;
            std::int64_t iv = 0;
            if (key == "rb3d.type" && ParseI64Sv(val, iv)) cur->rigidBody3D->bodyType = static_cast<int>(iv);
            else if (key == "rb3d.mass" && ParseDoubleSv(val, dv)) cur->rigidBody3D->mass = static_cast<float>(dv);
            else if (key == "rb3d.gravity_scale" && ParseDoubleSv(val, dv)) cur->rigidBody3D->gravityScale = static_cast<float>(dv);
            else if (key == "rb3d.linear_damping" && ParseDoubleSv(val, dv)) cur->rigidBody3D->linearDamping = static_cast<float>(dv);
            else if (key == "rb3d.restitution" && ParseDoubleSv(val, dv)) cur->rigidBody3D->restitution = static_cast<float>(dv);
            else if (key == "rb3d.friction" && ParseDoubleSv(val, dv)) cur->rigidBody3D->friction = static_cast<float>(dv);
            else if (key == "rb3d.freeze_rotation") cur->rigidBody3D->freezeRotation = (val == "true");
        } else if (key.rfind("audio_src.", 0) == 0) {
            if (!cur->audioSource.has_value()) cur->audioSource.emplace();
            double dv = 0;
            if (key == "audio_src.clip") { (void)UnescapeString(val, cur->audioSource->clipPath); }
            else if (key == "audio_src.volume" && ParseDoubleSv(val, dv)) cur->audioSource->volume = static_cast<float>(dv);
            else if (key == "audio_src.pitch" && ParseDoubleSv(val, dv)) cur->audioSource->pitch = static_cast<float>(dv);
            else if (key == "audio_src.loop") cur->audioSource->loop = (val == "true");
            else if (key == "audio_src.play_on_start") cur->audioSource->playOnStart = (val == "true");
            else if (key == "audio_src.spatial3d") cur->audioSource->spatial3D = (val == "true");
            else if (key == "audio_src.max_dist" && ParseDoubleSv(val, dv)) cur->audioSource->maxDistance = static_cast<float>(dv);
        } else if (key.rfind("audio_listener.", 0) == 0) {
            if (!cur->audioListener.has_value()) cur->audioListener.emplace();
            double dv = 0;
            if (key == "audio_listener.primary") cur->audioListener->primary = (val == "true");
            else if (key == "audio_listener.master_volume" && ParseDoubleSv(val, dv)) cur->audioListener->masterVolume = static_cast<float>(dv);
        } else if (key.rfind("sequencer.", 0) == 0) {
            if (!cur->sequencerPlayer.has_value()) cur->sequencerPlayer.emplace();
            double dv = 0;
            if (key == "sequencer.clip") { (void)UnescapeString(val, cur->sequencerPlayer->clipPath); }
            else if (key == "sequencer.play_on_start") cur->sequencerPlayer->playOnStart = (val == "true");
            else if (key == "sequencer.loop") cur->sequencerPlayer->loop = (val == "true");
            else if (key == "sequencer.speed" && ParseDoubleSv(val, dv)) cur->sequencerPlayer->speed = static_cast<float>(dv);
        } else if (key == "signal.begin") {
            cur->signals.emplace_back();
        } else if (key.rfind("signal.", 0) == 0 && !cur->signals.empty()) {
            auto& sig = cur->signals.back();
            if (key == "signal.src_comp") { (void)UnescapeString(val, sig.sourceComponent); }
            else if (key == "signal.name") { (void)UnescapeString(val, sig.signalName); }
            else if (key == "signal.target_id") { (void)ParseU64Sv(val, sig.targetEntityId); }
            else if (key == "signal.target_comp") { (void)UnescapeString(val, sig.targetComponent); }
            else if (key == "signal.target_method") { (void)UnescapeString(val, sig.targetMethod); }
        } else if (key == "script.begin") {
            const std::size_t lastComma = val.rfind(',');
            if (lastComma != std::string_view::npos) {
                ScriptComponentData sc;
                (void)UnescapeString(val.substr(0, lastComma), sc.canonicalTypeName);
                sc.enabled = (Trim(val.substr(lastComma + 1u)) == "true");
                cur->scripts.push_back(std::move(sc));
            }
        } else if (key.rfind("script.prop.", 0) == 0 && !cur->scripts.empty()) {
            ScenePropertyValue pv;
            if (ScenePropertyValue::ParseInline(val, pv)) {
                cur->scripts.back().properties[std::string(key.substr(12u))] = std::move(pv);
            }
        } else if (key.rfind("prefab.", 0) == 0) {
            if (!cur->prefabInstance.has_value()) cur->prefabInstance.emplace();
            if (key == "prefab.guid") { if (auto g = realscript::text::AssetGuid::parse(val)) cur->prefabInstance->prefabGuid = *g; }
            else if (key == "prefab.path") { (void)UnescapeString(val, cur->prefabInstance->prefabPath); }
            else if (key.rfind("prefab.override.", 0) == 0) {
                ScenePropertyValue pv;
                if (ScenePropertyValue::ParseInline(val, pv)) {
                    cur->prefabInstance->overrides[std::string(key.substr(16u))] = std::move(pv);
                }
            }
        }
    }

    if (!sawHeader) {
        if (outError) *outError = "Missing @aero-scene header";
        return false;
    }
    RebuildIndex();
    return true;
}

bool SceneDocument::SaveToFile(const std::filesystem::path& path, std::string* outError) const {
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
    }
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) {
        if (outError) *outError = "Cannot open scene file for writing: " + path.string();
        return false;
    }
    const std::string text = SerializeToText();
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    return out.good();
}

bool SceneDocument::LoadFromFile(const std::filesystem::path& path, std::string* outError) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        if (outError) *outError = "Cannot open scene file: " + path.string();
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return ParseFromText(ss.str(), outError);
}

bool SceneDocument::SaveShardedDirectory(const std::filesystem::path& dirPath, std::string* outError) const {
    std::error_code ec;
    const std::filesystem::path entDir = dirPath / "entities";
    std::filesystem::create_directories(entDir, ec);
    for (const auto& entry : std::filesystem::directory_iterator(entDir, ec)) {
        if (entry.is_regular_file() && entry.path().extension() == ".aent") {
            std::filesystem::remove(entry.path(), ec);
        }
    }

    std::ofstream manifest(dirPath / "scene.ascene", std::ios::binary);
    if (!manifest.is_open()) {
        if (outError) *outError = "Cannot write sharded scene manifest";
        return false;
    }
    manifest << "@aero-scene guid=" << guid_.toString() << " version=1 sharded=true name=" << EscapeString(sceneName_) << "\n";

    for (const auto& root : entities_) {
        if (root.parentId != 0) continue;
        char fname[64];
        std::snprintf(fname, sizeof(fname), "%08llu.aent", static_cast<unsigned long long>(root.id));
        manifest << "shard=" << EscapeString(std::string("entities/") + fname) << "\n";

        std::string shardText = "@aero-scene guid=" + guid_.toString() + " version=1 name=" + EscapeString(sceneName_) + "\n\n";
        AppendEntityRecordLines(root, shardText);
        for (const auto& desc : entities_) {
            if (desc.id != root.id && IsAncestorOf(root.id, desc.id)) {
                shardText.push_back('\n');
                AppendEntityRecordLines(desc, shardText);
            }
        }
        std::ofstream shardOut(entDir / fname, std::ios::binary);
        if (!shardOut.is_open()) {
            if (outError) *outError = "Cannot write entity shard: " + std::string(fname);
            return false;
        }
        shardOut.write(shardText.data(), static_cast<std::streamsize>(shardText.size()));
    }
    return true;
}

bool SceneDocument::LoadShardedDirectory(const std::filesystem::path& dirPath, std::string* outError) {
    std::ifstream manifestIn(dirPath / "scene.ascene", std::ios::binary);
    if (!manifestIn.is_open()) {
        if (outError) *outError = "Missing sharded scene manifest: " + (dirPath / "scene.ascene").string();
        return false;
    }
    std::ostringstream ss;
    ss << manifestIn.rdbuf();
    const std::string manifestText = ss.str();

    entities_.clear();
    idToIndex_.clear();
    nextEntityId_ = 1;

    std::vector<std::string> shardRelPaths;
    std::size_t pos = 0;
    while (pos <= manifestText.size()) {
        const std::size_t nl = manifestText.find('\n', pos);
        std::string_view line = nl == std::string::npos
            ? std::string_view(manifestText).substr(pos)
            : std::string_view(manifestText).substr(pos, nl - pos);
        pos = nl == std::string::npos ? manifestText.size() + 1u : nl + 1u;
        line = Trim(line);
        if (line.rfind("@aero-scene", 0) == 0) {
            const std::size_t gp = line.find("guid=");
            if (gp != std::string_view::npos) {
                std::string_view r = line.substr(gp + 5u);
                const std::size_t sp = r.find(' ');
                if (auto g = realscript::text::AssetGuid::parse(sp == std::string_view::npos ? r : r.substr(0, sp))) {
                    guid_ = *g;
                }
            }
            const std::size_t np = line.find("name=");
            if (np != std::string_view::npos) {
                (void)UnescapeString(line.substr(np + 5u), sceneName_);
            }
        } else if (line.rfind("shard=", 0) == 0) {
            std::string rel;
            if (UnescapeString(line.substr(6u), rel)) {
                shardRelPaths.push_back(std::move(rel));
            }
        }
    }

    for (const auto& rel : shardRelPaths) {
        SceneDocument subDoc;
        if (!subDoc.LoadFromFile(dirPath / rel, outError)) {
            return false;
        }
        for (auto& e : subDoc.EntitiesMutable()) {
            entities_.push_back(std::move(e));
        }
    }
    RebuildIndex();
    return true;
}

} // namespace aero_engine
