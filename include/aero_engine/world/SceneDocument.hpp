#pragma once

#include "realscript/game/DeterministicMath.h"
#include "realscript/text/AssetGuid.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

#include "aero_engine/rhi/LightRhi.hpp"

namespace aero_engine {

struct FloatVec2 {
    float x = 0.0f;
    float y = 0.0f;
    constexpr bool operator==(const FloatVec2& o) const noexcept { return x == o.x && y == o.y; }
};

struct FloatVec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    constexpr bool operator==(const FloatVec3& o) const noexcept { return x == o.x && y == o.y && z == o.z; }
};

struct FloatColor {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
    constexpr bool operator==(const FloatColor& o) const noexcept {
        return r == o.r && g == o.g && b == o.b && a == o.a;
    }
};

struct FloatTransform3D {
    FloatVec3 position{0.0f, 0.0f, 0.0f};
    FloatVec3 rotationEulerDeg{0.0f, 0.0f, 0.0f};
    FloatVec3 scale{1.0f, 1.0f, 1.0f};

    void ToQuaternion(float& qx, float& qy, float& qz, float& qw) const noexcept;
    [[nodiscard]] FloatMat4 ToMatrix() const noexcept;
    [[nodiscard]] realscript::game::Transform3D ToDeterministic() const noexcept;
    static FloatTransform3D FromDeterministic(const realscript::game::Transform3D& det) noexcept;
};

using ScenePropertyVariant = std::variant<
    std::monostate,
    bool,
    std::int64_t,
    double,
    std::string,
    FloatVec2,
    FloatVec3,
    realscript::text::AssetGuid,
    std::uint64_t>;

struct ScenePropertyValue {
    ScenePropertyVariant data{};

    ScenePropertyValue() = default;
    explicit ScenePropertyValue(bool b) : data(b) {}
    explicit ScenePropertyValue(std::int64_t i) : data(i) {}
    explicit ScenePropertyValue(double d) : data(d) {}
    explicit ScenePropertyValue(std::string s) : data(std::move(s)) {}
    explicit ScenePropertyValue(FloatVec2 v) : data(v) {}
    explicit ScenePropertyValue(FloatVec3 v) : data(v) {}
    explicit ScenePropertyValue(realscript::text::AssetGuid g) : data(g) {}

    [[nodiscard]] static ScenePropertyValue EntityRef(std::uint64_t id) {
        ScenePropertyValue v;
        v.data = id;
        return v;
    }

    [[nodiscard]] std::string SerializeInline() const;
    [[nodiscard]] static bool ParseInline(std::string_view text, ScenePropertyValue& outValue);
    [[nodiscard]] bool operator==(const ScenePropertyValue& o) const noexcept { return data == o.data; }
    [[nodiscard]] bool operator!=(const ScenePropertyValue& o) const noexcept { return !(data == o.data); }
};

enum class CameraProjectionKind : std::uint8_t {
    Perspective3D = 0,
    Orthographic2D = 1,
};

struct CameraComponent {
    CameraProjectionKind projection = CameraProjectionKind::Perspective3D;
    float fovDegrees = 60.0f;
    float orthoHalfHeight = 6.0f;
    float nearPlane = 0.1f;
    float farPlane = 500.0f;
    bool isPrimary = true;
};

struct SpriteRenderer2D {
    realscript::text::AssetGuid textureGuid{};
    std::string texturePath;
    FloatColor color{1.0f, 1.0f, 1.0f, 1.0f};
    FloatVec2 size{1.0f, 1.0f};
    int sortingOrder = 0;
};

struct Tilemap2D {
    int width = 8;
    int height = 4;
    float tileSize = 1.0f;
    FloatColor tileColor{0.22f, 0.65f, 0.45f, 1.0f};
    std::vector<int> cells; // 0 = empty, >0 = solid tile
};

enum class MeshPrimitiveKind : std::uint8_t {
    Cube = 0,
    Sphere = 1,
    Plane = 2,
    ExternalGltf = 3,
};

struct MeshRenderer3D {
    MeshPrimitiveKind primitive = MeshPrimitiveKind::Cube;
    realscript::text::AssetGuid meshGuid{};
    std::string meshPath;
    FloatColor albedo{0.82f, 0.86f, 0.92f, 1.0f};
    float metallic = 0.15f;
    float roughness = 0.50f;
    bool unlit = false;
};

struct DirectionalLight3D {
    FloatColor color{1.0f, 0.98f, 0.92f, 1.0f};
    float intensity = 1.2f;
    bool castShadows = true;
};

struct Collider2DData {
    FloatVec2 halfExtents{0.5f, 0.5f};
    FloatVec2 offset{0.0f, 0.0f};
    bool isTrigger = false;
    std::uint32_t layerMask = 1u;
};

struct Collider3DData {
    FloatVec3 halfExtents{0.5f, 0.5f, 0.5f};
    FloatVec3 offset{0.0f, 0.0f, 0.0f};
    bool isTrigger = false;
    std::uint32_t layerMask = 1u;
};

struct ScriptComponentData {
    std::string canonicalTypeName;
    bool enabled = true;
    std::map<std::string, ScenePropertyValue> properties;
};

struct PrefabInstanceData {
    realscript::text::AssetGuid prefabGuid{};
    std::string prefabPath;
    // Key format: "<prefabEntityLocalId>/<Component>/<Property>" (e.g., "1/Transform/Position.X" or "1/Coin/Value")
    std::map<std::string, ScenePropertyValue> overrides;
};

struct EntityRecord {
    std::uint64_t id = 0;
    std::string name = "Entity";
    std::string uniqueName; // Optional Godot-style %UniqueName
    std::uint64_t parentId = 0;
    bool active = true;
    FloatTransform3D localTransform{};

    std::optional<CameraComponent> camera;
    std::optional<SpriteRenderer2D> sprite2D;
    std::optional<Tilemap2D> tilemap2D;
    std::optional<MeshRenderer3D> mesh3D;
    std::optional<DirectionalLight3D> dirLight3D;
    std::optional<Collider2DData> collider2D;
    std::optional<Collider3DData> collider3D;
    std::vector<ScriptComponentData> scripts;
    std::optional<PrefabInstanceData> prefabInstance;
};

struct FlattenedEntity {
    EntityRecord resolved;
    std::uint64_t documentEntityId = 0;    // Click picking maps back to owning entity in active SceneDocument
    std::uint64_t prefabSubEntityId = 0;   // Non-zero when expanded from a nested .ascene prefab
    std::set<std::string> overriddenPaths; // "<Component>/<Property>" paths overridden on this instance
};

class SceneDocument;

struct PrefabResolver {
    using CallbackFn = const SceneDocument* (*)(void* userData, const realscript::text::AssetGuid& guid, std::string_view fallbackPath);
    CallbackFn fn = nullptr;
    void* userData = nullptr;

    constexpr PrefabResolver() noexcept = default;
    constexpr PrefabResolver(std::nullptr_t) noexcept : fn(nullptr), userData(nullptr) {}
    constexpr PrefabResolver(CallbackFn f, void* ud) noexcept : fn(f), userData(ud) {}

    [[nodiscard]] explicit constexpr operator bool() const noexcept { return fn != nullptr; }
    [[nodiscard]] const SceneDocument* operator()(
        const realscript::text::AssetGuid& guid,
        std::string_view fallbackPath) const {
        return fn ? fn(userData, guid, fallbackPath) : nullptr;
    }
};
using PrefabResolverFn = PrefabResolver;

class SceneDocument {
public:
    SceneDocument();

    [[nodiscard]] realscript::text::AssetGuid Guid() const noexcept { return guid_; }
    void SetGuid(realscript::text::AssetGuid g) noexcept { guid_ = g; }

    [[nodiscard]] const std::string& SceneName() const noexcept { return sceneName_; }
    void SetSceneName(std::string name) { sceneName_ = std::move(name); }

    EntityRecord& CreateEntity(std::string name, std::uint64_t parentId = 0, std::uint64_t explicitId = 0);
    bool DestroyEntitySubtree(std::uint64_t entityId);
    bool ReparentEntity(std::uint64_t entityId, std::uint64_t newParentId);

    [[nodiscard]] EntityRecord* FindEntity(std::uint64_t entityId) noexcept;
    [[nodiscard]] const EntityRecord* FindEntity(std::uint64_t entityId) const noexcept;
    [[nodiscard]] const EntityRecord* FindByUniqueName(std::string_view uniqueName) const noexcept;

    [[nodiscard]] const std::vector<EntityRecord>& Entities() const noexcept { return entities_; }
    [[nodiscard]] std::vector<EntityRecord>& EntitiesMutable() noexcept { return entities_; }

    // Unified "<Component>/<Property>" path reflection for Undo/Redo, Inspector, Prefab Overrides & PlayPatchLog
    [[nodiscard]] static bool GetEntityProperty(
        const EntityRecord& entity,
        std::string_view componentPropPath,
        ScenePropertyValue& outVal);
    static bool SetEntityProperty(
        EntityRecord& entity,
        std::string_view componentPropPath,
        const ScenePropertyValue& val);

    // Nested .ascene Prefab Instancing & Override Management
    EntityRecord& InstantiatePrefab(
        realscript::text::AssetGuid prefabGuid,
        std::string prefabPath,
        std::string instanceName,
        std::uint64_t parentId = 0);
    bool SetPrefabOverride(
        std::uint64_t instanceEntityId,
        std::uint64_t targetPrefabLocalId,
        std::string_view componentPropPath,
        const ScenePropertyValue& val);
    bool RevertPrefabOverride(
        std::uint64_t instanceEntityId,
        std::uint64_t targetPrefabLocalId,
        std::string_view componentPropPath);
    bool ApplyOverridesToPrefab(
        std::uint64_t instanceEntityId,
        SceneDocument& targetPrefabDoc);

    // Extracts an entity subtree from this scene into a standalone reusable .ascene Prefab document
    // and replaces the subtree in-place with a PrefabInstance pointing to the new Prefab!
    bool ExtractSubtreeToPrefab(
        std::uint64_t subtreeRootId,
        std::string_view prefabRelativePath,
        SceneDocument& outPrefabDoc);

    [[nodiscard]] std::vector<FlattenedEntity> Flatten(const PrefabResolverFn& resolver = nullptr) const;
    [[nodiscard]] FloatMat4 ComputeWorldMatrix(std::uint64_t entityId) const noexcept;

    // Deterministic 1-property-per-line .ascene format (<15ms for 10,000 entities)
    [[nodiscard]] std::string SerializeToText() const;
    [[nodiscard]] bool ParseFromText(std::string_view text, std::string* outError = nullptr);

    [[nodiscard]] bool SaveToFile(const std::filesystem::path& path, std::string* outError = nullptr) const;
    [[nodiscard]] bool LoadFromFile(const std::filesystem::path& path, std::string* outError = nullptr);

    // Text-OFPA sharded directory mode (manifest scene.ascene + entities/<id>.aent)
    [[nodiscard]] bool SaveShardedDirectory(const std::filesystem::path& dirPath, std::string* outError = nullptr) const;
    [[nodiscard]] bool LoadShardedDirectory(const std::filesystem::path& dirPath, std::string* outError = nullptr);

private:
    void RebuildIndex() noexcept;
    [[nodiscard]] bool IsAncestorOf(std::uint64_t candidateAncestor, std::uint64_t node) const noexcept;

    realscript::text::AssetGuid guid_{};
    std::string sceneName_ = "UntitledScene";
    std::uint64_t nextEntityId_ = 1;
    std::vector<EntityRecord> entities_;
    std::unordered_map<std::uint64_t, std::size_t> idToIndex_;
};

} // namespace aero_engine
