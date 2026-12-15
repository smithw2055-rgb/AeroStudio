#include "aero_studio/bridge/ISchemaInspector.hpp"
#include "realscript/tooling/Json.h"

#include <algorithm>
#include <optional>
#include <cctype>
#include <fstream>
#include <sstream>

namespace aero_studio::bridge {

namespace {

FieldKind ParseFieldKind(std::string_view s) noexcept {
    if (s == "Bool") return FieldKind::Bool;
    if (s == "Int") return FieldKind::Int;
    if (s == "Float") return FieldKind::Float;
    if (s == "Enum") return FieldKind::Enum;
    if (s == "Vector2") return FieldKind::Vector2;
    if (s == "Vector3") return FieldKind::Vector3;
    if (s == "Color") return FieldKind::Color;
    if (s == "ColorHDR") return FieldKind::ColorHDR;
    if (s == "AssetRef") return FieldKind::AssetRef;
    if (s == "EntityRef") return FieldKind::EntityRef;
    if (s == "ReadOnlyText") return FieldKind::ReadOnlyText;
    return FieldKind::String;
}

const char* FieldKindToString(FieldKind k) noexcept {
    switch (k) {
        case FieldKind::Bool: return "Bool";
        case FieldKind::Int: return "Int";
        case FieldKind::Float: return "Float";
        case FieldKind::String: return "String";
        case FieldKind::Enum: return "Enum";
        case FieldKind::Vector2: return "Vector2";
        case FieldKind::Vector3: return "Vector3";
        case FieldKind::Color: return "Color";
        case FieldKind::ColorHDR: return "ColorHDR";
        case FieldKind::AssetRef: return "AssetRef";
        case FieldKind::EntityRef: return "EntityRef";
        case FieldKind::ReadOnlyText: return "ReadOnlyText";
    }
    return "String";
}

[[nodiscard]] std::string TrimAsciiToken(std::string_view sv) {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' || sv.front() == '\n')) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n')) {
        sv.remove_suffix(1);
    }
    return std::string(sv);
}

// Inspector widgets consume plain values; preserve the typed .ascene spelling.
std::string InspectorScriptOverrideText(std::string_view raw, FieldKind kind) {
    if (raw.size() >= 2u && raw.front() == '"' && raw.back() == '"') {
        std::string error;
        if (const auto parsed = realscript::tooling::Json::parse(std::string(raw), error);
            parsed && parsed->isString()) return parsed->stringValue();
    }
    if (kind != FieldKind::String && kind != FieldKind::AssetRef && kind != FieldKind::Enum &&
        !raw.empty() && raw.back() == ')') {
        for (const std::string_view tag : {"int(", "long(", "float(", "double(", "bool(", "vec2(", "vec3(", "color("}) {
            if (raw.size() > tag.size() && raw.substr(0, tag.size()) == tag) {
                return TrimAsciiToken(raw.substr(tag.size(), raw.size() - tag.size() - 1u));
            }
        }
    }
    return std::string(raw);
}

[[nodiscard]] std::string CanonicalTilemapPropKey(std::string_view rawKey) {
    if (rawKey == "Columns" || rawKey == "columns" || rawKey == "width") return "Width";
    if (rawKey == "Rows" || rawKey == "rows" || rawKey == "height") return "Height";
    if (rawKey == "CellSize" || rawKey == "cellSize" || rawKey == "cell_size" || rawKey == "tile_size") return "TileSize";
    if (rawKey == "cells") return "Cells";
    if (rawKey == "tileset" || rawKey == "tileset_path") return "TilesetPath";
    if (rawKey == "color" || rawKey == "tile_color") return "Color";
    if (rawKey == "autotile" || rawKey == "auto_tile") return "AutoTile";
    if (rawKey == "collision_enabled") return "CollisionEnabled";
    if (rawKey == "one_way_platform" || rawKey == "one_way") return "OneWayPlatform";
    if (rawKey == "collision_layer") return "CollisionLayer";
    if (rawKey == "tileset_cols") return "TilesetCols";
    if (rawKey == "tileset_rows") return "TilesetRows";
    if (rawKey == "layer_kind") return "LayerKind";
    if (rawKey == "sorting_order" || rawKey == "order") return "SortingOrder";
    return std::string(rawKey);
}

void ApplyTilemapDimsCsv(std::map<std::string, std::string>& props, std::string_view dimsCsv) {
    std::vector<std::string> parts;
    std::size_t start = 0u;
    while (start <= dimsCsv.size() && parts.size() < 3u) {
        const std::size_t comma = dimsCsv.find(',', start);
        const std::string part = TrimAsciiToken(
            comma == std::string_view::npos ? dimsCsv.substr(start) : dimsCsv.substr(start, comma - start));
        parts.push_back(part);
        if (comma == std::string_view::npos) break;
        start = comma + 1u;
    }
    if (!parts.empty() && !parts[0].empty()) props["Width"] = parts[0];
    if (parts.size() >= 2u && !parts[1].empty()) props["Height"] = parts[1];
    if (parts.size() >= 3u && !parts[2].empty()) props["TileSize"] = parts[2];
}

[[nodiscard]] std::string ExtractInlineHeaderAttr(std::string_view headerInsideBrackets, std::string_view key) {
    const std::string pat = std::string(key) + "=";
    std::size_t pos = 0u;
    while (pos < headerInsideBrackets.size()) {
        const std::size_t hit = headerInsideBrackets.find(pat, pos);
        if (hit == std::string_view::npos) return {};
        if (hit > 0u && headerInsideBrackets[hit - 1u] != ' ' && headerInsideBrackets[hit - 1u] != '\t') {
            pos = hit + pat.size();
            continue;
        }
        const std::size_t valStart = hit + pat.size();
        if (valStart >= headerInsideBrackets.size()) return {};
        if (headerInsideBrackets[valStart] == '"') {
            const std::size_t endQ = headerInsideBrackets.find('"', valStart + 1u);
            if (endQ == std::string_view::npos) return std::string(headerInsideBrackets.substr(valStart + 1u));
            return std::string(headerInsideBrackets.substr(valStart + 1u, endQ - (valStart + 1u)));
        }
        const std::size_t ws = headerInsideBrackets.find_first_of(" \t]", valStart);
        return std::string(ws == std::string_view::npos
            ? headerInsideBrackets.substr(valStart)
            : headerInsideBrackets.substr(valStart, ws - valStart));
    }
    return {};
}

class SchemaPropertyCommand final : public IEditorCommand {
public:
    SchemaPropertyCommand(
        SchemaDocumentModel& doc,
        std::vector<std::uint64_t> nodeIds,
        std::string cardId,
        std::string propPath,
        std::string nextVal,
        std::string mergeKey)
        : doc_(doc),
          nodeIds_(std::move(nodeIds)),
          cardId_(std::move(cardId)),
          propPath_(std::move(propPath)),
          nextVal_(std::move(nextVal)),
          mergeKey_(std::move(mergeKey)) {}

    bool Execute() override {
        if (!capturedOld_) {
            oldVals_.reserve(nodeIds_.size());
            for (const auto id : nodeIds_) {
                oldVals_.emplace_back(id, doc_.GetPropertyValue(id, cardId_, propPath_));
            }
            capturedOld_ = true;
        }
        bool any = false;
        for (const auto id : nodeIds_) {
            if (doc_.SetPropertyDirectWithoutUndo(id, cardId_, propPath_, nextVal_)) {
                any = true;
            }
        }
        return any;
    }

    void Undo() override {
        for (const auto& [id, prev] : oldVals_) {
            (void)doc_.SetPropertyDirectWithoutUndo(id, cardId_, propPath_, prev);
        }
    }

    [[nodiscard]] std::string Description() const override {
        return "Edit " + cardId_ + "/" + propPath_;
    }

    [[nodiscard]] std::string MergeKey() const override { return mergeKey_; }

    bool TryMergeWith(const IEditorCommand& newerCmd) override {
        if (mergeKey_.empty() || newerCmd.MergeKey() != mergeKey_) return false;
        const auto* other = dynamic_cast<const SchemaPropertyCommand*>(&newerCmd);
        if (!other || other->nodeIds_ != nodeIds_ || other->cardId_ != cardId_ || other->propPath_ != propPath_) {
            return false;
        }
        nextVal_ = other->nextVal_;
        return true;
    }

private:
    SchemaDocumentModel& doc_;
    std::vector<std::uint64_t> nodeIds_;
    std::string cardId_;
    std::string propPath_;
    std::string nextVal_;
    std::string mergeKey_;
    bool capturedOld_ = false;
    std::vector<std::pair<std::uint64_t, std::string>> oldVals_;
};

class CreateNodeIncrementalCommand final : public IEditorCommand {
public:
    CreateNodeIncrementalCommand(SchemaDocumentModel& doc, SchemaDocumentModel::NodeRecord record)
        : doc_(doc), record_(std::move(record)) {}

    bool Execute() override {
        doc_.NodesMutable().push_back(record_);
        doc_.BumpNextNodeId(record_.meta.nodeId + 1u);
        return true;
    }

    void Undo() override {
        auto& nodes = doc_.NodesMutable();
        nodes.erase(
            std::remove_if(nodes.begin(), nodes.end(),
                [this](const SchemaDocumentModel::NodeRecord& n) { return n.meta.nodeId == record_.meta.nodeId; }),
            nodes.end());
    }

    [[nodiscard]] std::string Description() const override { return "Create Node " + record_.meta.name; }

private:
    SchemaDocumentModel& doc_;
    SchemaDocumentModel::NodeRecord record_;
};

class DeleteSubtreeIncrementalCommand final : public IEditorCommand {
public:
    struct IndexedRecord {
        std::size_t originalIndex = 0u;
        SchemaDocumentModel::NodeRecord record{};
    };

    DeleteSubtreeIncrementalCommand(SchemaDocumentModel& doc, std::vector<IndexedRecord> removed)
        : doc_(doc), removed_(std::move(removed)) {}

    bool Execute() override {
        std::set<std::uint64_t> ids;
        for (const auto& item : removed_) ids.insert(item.record.meta.nodeId);
        auto& nodes = doc_.NodesMutable();
        nodes.erase(
            std::remove_if(nodes.begin(), nodes.end(),
                [&ids](const SchemaDocumentModel::NodeRecord& n) { return ids.count(n.meta.nodeId) > 0u; }),
            nodes.end());
        return true;
    }

    void Undo() override {
        auto& nodes = doc_.NodesMutable();
        for (const auto& item : removed_) {
            const std::size_t pos = std::min(item.originalIndex, nodes.size());
            nodes.insert(nodes.begin() + static_cast<std::ptrdiff_t>(pos), item.record);
        }
    }

    [[nodiscard]] std::string Description() const override { return "Delete Node"; }

private:
    SchemaDocumentModel& doc_;
    std::vector<IndexedRecord> removed_;
};

class ReparentIncrementalCommand final : public IEditorCommand {
public:
    ReparentIncrementalCommand(
        SchemaDocumentModel& doc,
        std::uint64_t nodeId,
        std::uint64_t oldParent,
        std::uint64_t newParent)
        : doc_(doc), nodeId_(nodeId), oldParent_(oldParent), newParent_(newParent) {}

    bool Execute() override {
        for (auto& n : doc_.NodesMutable()) {
            if (n.meta.nodeId == nodeId_) { n.meta.parentId = newParent_; return true; }
        }
        return false;
    }

    void Undo() override {
        for (auto& n : doc_.NodesMutable()) {
            if (n.meta.nodeId == nodeId_) { n.meta.parentId = oldParent_; break; }
        }
    }

    [[nodiscard]] std::string Description() const override { return "Reparent Node"; }

private:
    SchemaDocumentModel& doc_;
    std::uint64_t nodeId_ = 0u;
    std::uint64_t oldParent_ = 0u;
    std::uint64_t newParent_ = 0u;
};

class MoveNodeIncrementalCommand final : public IEditorCommand {
public:
    MoveNodeIncrementalCommand(
        SchemaDocumentModel& doc,
        std::uint64_t nodeId,
        std::uint64_t newParentId,
        std::uint64_t insertBeforeId,
        std::uint64_t insertAfterId)
        : doc_(doc),
          nodeId_(nodeId),
          newParentId_(newParentId),
          insertBeforeId_(insertBeforeId),
          insertAfterId_(insertAfterId) {}

    bool Execute() override {
        auto& nodes = doc_.NodesMutable();
        if (!capturedOld_) {
            oldNodes_ = nodes;
            capturedOld_ = true;
        }
        std::size_t srcIdx = nodes.size();
        for (std::size_t i = 0u; i < nodes.size(); ++i) {
            if (nodes[i].meta.nodeId == nodeId_) {
                srcIdx = i;
                break;
            }
        }
        if (srcIdx >= nodes.size()) return false;
        SchemaDocumentModel::NodeRecord moved = std::move(nodes[srcIdx]);
        moved.meta.parentId = newParentId_;
        nodes.erase(nodes.begin() + static_cast<std::ptrdiff_t>(srcIdx));

        std::size_t dstIdx = nodes.size();
        if (insertBeforeId_ != 0u) {
            for (std::size_t i = 0u; i < nodes.size(); ++i) {
                if (nodes[i].meta.nodeId == insertBeforeId_) {
                    dstIdx = i;
                    break;
                }
            }
        } else if (insertAfterId_ != 0u) {
            for (std::size_t i = 0u; i < nodes.size(); ++i) {
                if (nodes[i].meta.nodeId == insertAfterId_) {
                    dstIdx = i + 1u;
                    break;
                }
            }
        }
        nodes.insert(nodes.begin() + static_cast<std::ptrdiff_t>(dstIdx), std::move(moved));
        return true;
    }

    void Undo() override {
        if (capturedOld_) {
            doc_.ReplaceAllNodes(oldNodes_);
        }
    }

    [[nodiscard]] std::string Description() const override { return "Move / Reorder Entity"; }

private:
    SchemaDocumentModel& doc_;
    std::uint64_t nodeId_ = 0u;
    std::uint64_t newParentId_ = 0u;
    std::uint64_t insertBeforeId_ = 0u;
    std::uint64_t insertAfterId_ = 0u;
    bool capturedOld_ = false;
    std::vector<SchemaDocumentModel::NodeRecord> oldNodes_;
};

class CardLifecycleIncrementalCommand final : public IEditorCommand {
public:
    CardLifecycleIncrementalCommand(
        SchemaDocumentModel& doc,
        std::uint64_t nodeId,
        std::string cardId,
        bool isAdd,
        std::map<std::string, std::string> initialOrSavedProps,
        std::optional<bool> scriptEnabled = std::nullopt)
        : doc_(doc),
          nodeId_(nodeId),
          cardId_(std::move(cardId)),
          isAdd_(isAdd),
          props_(std::move(initialOrSavedProps)), scriptEnabled_(scriptEnabled) {}

    bool Execute() override {
        return ApplyState(isAdd_);
    }

    void Undo() override {
        (void)ApplyState(!isAdd_);
    }

    [[nodiscard]] std::string Description() const override {
        return (isAdd_ ? "Add " : "Remove ") + cardId_;
    }

private:
    bool ApplyState(bool present) {
        for (auto& n : doc_.NodesMutable()) {
            if (n.meta.nodeId != nodeId_) continue;
            if (present) {
                if (std::find(n.cardOrder.begin(), n.cardOrder.end(), cardId_) == n.cardOrder.end()) {
                    n.cardOrder.push_back(cardId_);
                }
                n.meta.attachedCardIds = n.cardOrder;
                n.cardProps[cardId_] = props_;
                if (scriptEnabled_) n.scriptCardEnabled[cardId_] = *scriptEnabled_;
            } else {
                const auto it = n.cardProps.find(cardId_);
                if (it != n.cardProps.end()) props_ = it->second;
                n.cardOrder.erase(std::remove(n.cardOrder.begin(), n.cardOrder.end(), cardId_), n.cardOrder.end());
                n.meta.attachedCardIds = n.cardOrder;
                n.cardProps.erase(cardId_);
                n.scriptCardEnabled.erase(cardId_);
            }
            return true;
        }
        return false;
    }

    SchemaDocumentModel& doc_;
    std::uint64_t nodeId_ = 0u;
    std::string cardId_;
    bool isAdd_ = true;
    std::map<std::string, std::string> props_;
    std::optional<bool> scriptEnabled_;
};

class NodeMetaIncrementalCommand final : public IEditorCommand {
public:
    NodeMetaIncrementalCommand(
        SchemaDocumentModel& doc,
        std::uint64_t nodeId,
        SchemaTreeNode beforeMeta,
        SchemaTreeNode afterMeta,
        std::string desc)
        : doc_(doc),
          nodeId_(nodeId),
          before_(std::move(beforeMeta)),
          after_(std::move(afterMeta)),
          desc_(std::move(desc)) {}

    bool Execute() override {
        for (auto& n : doc_.NodesMutable()) {
            if (n.meta.nodeId == nodeId_) {
                n.meta.name = after_.name;
                n.meta.active = after_.active;
                n.meta.locked = after_.locked;
                return true;
            }
        }
        return false;
    }

    void Undo() override {
        for (auto& n : doc_.NodesMutable()) {
            if (n.meta.nodeId == nodeId_) {
                n.meta.name = before_.name;
                n.meta.active = before_.active;
                n.meta.locked = before_.locked;
                break;
            }
        }
    }

    [[nodiscard]] std::string Description() const override { return desc_; }

private:
    SchemaDocumentModel& doc_;
    std::uint64_t nodeId_ = 0u;
    SchemaTreeNode before_{};
    SchemaTreeNode after_{};
    std::string desc_;
};

} // namespace

ComponentSchemaRegistry::ComponentSchemaRegistry() {
    RegisterDefaults();
}

void ComponentSchemaRegistry::Clear() {
    byTypeId_.clear();
    order_.clear();
}

void ComponentSchemaRegistry::RegisterDefaults() {
    Clear();

    // Default workbench ViewModel / Sample Data & Spatial Transform schemas
    ComponentTypeSchema vm{};
    vm.typeId = "ViewModelSampleData";
    vm.displayName = "ViewModel Sample Data";
    vm.category = "UI DataContext";
    vm.iconKey = "dataclass";
    vm.removable = false;
    vm.fields = {
        {"Title", "Title", FieldKind::String, 0u, 0u, "AeroStudio HUD", "AeroStudio HUD"},
        {"Subtitle", "Subtitle", FieldKind::String, 0u, 0u, "Hardware Accelerated UI", "Hardware Accelerated UI"},
        {"AccentColor", "Accent Color", FieldKind::Color, 0u, 0u, "#FF38BDF8", "#FF38BDF8"},
        {"Progress", "Progress", FieldKind::Float, 0u, 0u, "0.75", "0.75", 0.0, 1.0, 0.01},
        {"IsInteractive", "Interactive", FieldKind::Bool, 0u, 0u, "true", "true"},
    };
    RegisterSchema(std::move(vm));

    ComponentTypeSchema tr{};
    tr.typeId = "Transform";
    tr.displayName = "Transform";
    tr.category = "Spatial";
    tr.iconKey = "transform";
    tr.removable = false;
    tr.actions = {{"ResetTransform", "Reset Transform"}};
    tr.fields = {
        {"Position", "Position", FieldKind::Vector3, 0u, 12u, "0,0,0", "0,0,0", -1e6, 1e6, 0.1, "m"},
        {"Rotation", "Rotation", FieldKind::Vector3, 12u, 12u, "0,0,0", "0,0,0", -360.0, 360.0, 1.0, "deg"},
        {"Scale", "Scale", FieldKind::Vector3, 24u, 12u, "1,1,1", "1,1,1", 0.001, 1e4, 0.05},
    };
    RegisterSchema(std::move(tr));

    ComponentTypeSchema uiHost{};
    uiHost.typeId = "UiDocumentMount";
    uiHost.displayName = "WorldSpaceUI Host";
    uiHost.category = "UI";
    uiHost.iconKey = "xaml";
    uiHost.removable = true;
    uiHost.fields = {
        {"XamlPath", "XAML View", FieldKind::AssetRef, 0u, 0u, "ui/MainHud.xaml", "ui/MainHud.xaml", 0, 0, 0, {}, {}, {}, ".xaml"},
        {"ControllerClass", "Script Class", FieldKind::String, 0u, 0u, "", ""},
        {"WorldSpace", "World Space 3D", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"WorldSize", "World Size", FieldKind::Vector2, 0u, 8u, "2.0,1.125", "2.0,1.125", 0.05, 100.0, 0.05, "m"},
        {"PixelsPerUnit", "Pixels / Unit", FieldKind::Float, 0u, 4u, "400", "400", 10.0, 4096.0, 10.0},
        {"DepthOcclude", "Depth Occlude", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"Interactable", "Interactable", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"DataContext", "Data Binding", FieldKind::String, 0u, 0u, "", ""},
        {"EventCallback", "Event Callback", FieldKind::String, 0u, 0u, "", ""},
    };
    uiHost.actions = {
        {"EditXaml", "Edit .xaml \xE2\x86\x97"},
    };
    RegisterSchema(std::move(uiHost));

    ComponentTypeSchema cam{};
    cam.typeId = "CameraComponent";
    cam.displayName = "Camera";
    cam.category = "Rendering";
    cam.iconKey = "camera";
    cam.removable = true;
    cam.actions = {{"AlignWithView", "Align With Viewport Camera"}};
    cam.fields = {
        {"Projection", "Projection", FieldKind::Enum, 0u, 4u, "Perspective3D", "Perspective3D", 0, 1, 1, {}, {}, {"Perspective3D", "Orthographic2D"}},
        {"FovDegrees", "FOV", FieldKind::Float, 0u, 4u, "60", "60", 10.0, 140.0, 1.0, "deg", "Projection==Perspective3D"},
        {"OrthoHalfHeight", "Ortho Size", FieldKind::Float, 0u, 4u, "6", "6", 0.1, 200.0, 0.5, "", "Projection==Orthographic2D"},
        {"NearPlane", "Near Plane", FieldKind::Float, 0u, 4u, "0.1", "0.1", 0.001, 100.0, 0.05, "m"},
        {"FarPlane", "Far Plane", FieldKind::Float, 0u, 4u, "500", "500", 1.0, 10000.0, 10.0, "m"},
        {"IsPrimary", "Primary Camera", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"FollowTargetId", "Follow Target", FieldKind::EntityRef, 0u, 8u, "0", "0"},
        {"ArmLength", "Spring Arm Length", FieldKind::Float, 0u, 4u, "5.5", "5.5", 0.0, 100.0, 0.25, "m", "Projection==Perspective3D"},
        {"SocketOffset", "Socket Offset", FieldKind::Vector3, 0u, 12u, "0,1.6,0", "0,1.6,0", -100.0, 100.0, 0.1, "m", "Projection==Perspective3D"},
        {"SpringCollision", "Spring Collision", FieldKind::Bool, 0u, 1u, "true", "true", 0, 1, 1, {}, "Projection==Perspective3D"},
        {"PositionSmoothing", "Position Smoothing", FieldKind::Float, 0u, 4u, "0.0", "0.0", 0.0, 100.0, 0.5},
        {"DeadzoneExtents", "Deadzone Extents", FieldKind::Vector2, 0u, 8u, "0,0", "0,0", 0.0, 50.0, 0.05, "m", "Projection==Orthographic2D"},
        {"UseWorldLimits", "Use World Limits", FieldKind::Bool, 0u, 1u, "false", "false", 0, 1, 1, {}, "Projection==Orthographic2D"},
        {"LimitMin", "Limit Min", FieldKind::Vector2, 0u, 8u, "-100,-100", "-100,-100", -1e5, 1e5, 0.5, "m", "UseWorldLimits==true"},
        {"LimitMax", "Limit Max", FieldKind::Vector2, 0u, 8u, "100,100", "100,100", -1e5, 1e5, 0.5, "m", "UseWorldLimits==true"},
        {"Trauma", "Camera Trauma", FieldKind::Float, 0u, 4u, "0.0", "0.0", 0.0, 1.0, 0.05},
    };
    RegisterSchema(std::move(cam));

    ComponentTypeSchema mesh3d{};
    mesh3d.typeId = "MeshRenderer3D";
    mesh3d.displayName = "Mesh Renderer 3D";
    mesh3d.category = "Rendering";
    mesh3d.iconKey = "mesh_cube";
    mesh3d.removable = true;
    mesh3d.fields = {
        {"Primitive", "Primitive", FieldKind::Enum, 0u, 4u, "Cube", "Cube", 0, 3, 1, {}, {}, {"Cube", "Sphere", "Plane", "ExternalGltf"}},
        {"MeshPath", "Mesh Asset", FieldKind::AssetRef, 0u, 0u, "", "", 0, 0, 0, {}, "Primitive==ExternalGltf", {}, ".gltf,.glb"},
        {"MaterialPath", "Material", FieldKind::AssetRef, 0u, 0u, "", "", 0, 0, 0, {}, {}, {}, ".amat"},
        {"Albedo", "Base Color", FieldKind::Color, 0u, 16u, "#FFD9E0EB", "#FFD9E0EB"},
        {"Metallic", "Metallic", FieldKind::Float, 0u, 4u, "0.15", "0.15", 0.0, 1.0, 0.02},
        {"Roughness", "Roughness", FieldKind::Float, 0u, 4u, "0.5", "0.5", 0.04, 1.0, 0.02},
        {"Unlit", "Unlit", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"StylizedToon", "Stylized Toon", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"ToonSteps", "Toon Bands", FieldKind::Float, 0u, 4u, "3.0", "3.0", 2.0, 8.0, 1.0, {}, "StylizedToon==true"},
        {"RimStrength", "Rim Light", FieldKind::Float, 0u, 4u, "0.30", "0.30", 0.0, 2.0, 0.05, {}, "StylizedToon==true"},
    };
    RegisterSchema(std::move(mesh3d));

    ComponentTypeSchema dirL{};
    dirL.typeId = "DirectionalLight3D";
    dirL.displayName = "Directional Light";
    dirL.category = "Lighting";
    dirL.iconKey = "light_sun";
    dirL.removable = true;
    dirL.fields = {
        {"Color", "Color", FieldKind::ColorHDR, 0u, 16u, "#FFFFFAF0", "#FFFFFAF0"},
        {"Intensity", "Intensity", FieldKind::Float, 0u, 4u, "1.2", "1.2", 0.0, 20.0, 0.05, "lx"},
        {"CastShadows", "Cast Shadows", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"CsmCascades", "CSM Cascades", FieldKind::Int, 0u, 4u, "2", "2", 1, 2, 1, {}, "CastShadows==true"},
        {"ShadowOrthoExtent", "Shadow Extent", FieldKind::Float, 0u, 4u, "18.0", "18.0", 4.0, 200.0, 1.0, "m", "CastShadows==true"},
    };
    RegisterSchema(std::move(dirL));

    ComponentTypeSchema ptL{};
    ptL.typeId = "PointLight3D";
    ptL.displayName = "Point Light";
    ptL.category = "Lighting";
    ptL.iconKey = "light_point";
    ptL.removable = true;
    ptL.fields = {
        {"Color", "Color", FieldKind::ColorHDR, 0u, 16u, "#FFFFF2D9", "#FFFFF2D9"},
        {"Intensity", "Intensity", FieldKind::Float, 0u, 4u, "2.0", "2.0", 0.0, 50.0, 0.1, "lm"},
        {"Range", "Range", FieldKind::Float, 0u, 4u, "12.0", "12.0", 0.1, 200.0, 0.5, "m"},
        {"CastShadows", "Cast Shadows", FieldKind::Bool, 0u, 1u, "false", "false"},
    };
    RegisterSchema(std::move(ptL));

    ComponentTypeSchema spL{};
    spL.typeId = "SpotLight3D";
    spL.displayName = "Spot Light";
    spL.category = "Lighting";
    spL.iconKey = "light_spot";
    spL.removable = true;
    spL.fields = {
        {"Color", "Color", FieldKind::ColorHDR, 0u, 16u, "#FFF8EBFF", "#FFF8EBFF"},
        {"Intensity", "Intensity", FieldKind::Float, 0u, 4u, "3.0", "3.0", 0.0, 50.0, 0.1, "lm"},
        {"Range", "Range", FieldKind::Float, 0u, 4u, "16.0", "16.0", 0.1, 200.0, 0.5, "m"},
        {"InnerConeDeg", "Inner Angle", FieldKind::Float, 0u, 4u, "20.0", "20.0", 1.0, 89.0, 1.0, "deg"},
        {"OuterConeDeg", "Outer Angle", FieldKind::Float, 0u, 4u, "35.0", "35.0", 1.0, 89.5, 1.0, "deg"},
    };
    RegisterSchema(std::move(spL));

    ComponentTypeSchema sp2d{};
    sp2d.typeId = "Sprite2D";
    sp2d.displayName = "Sprite 2D";
    sp2d.category = "2D";
    sp2d.iconKey = "sprite";
    sp2d.removable = true;
    sp2d.fields = {
        {"TexturePath", "Sprite", FieldKind::AssetRef, 0u, 0u, "", "", 0, 0, 0, {}, {}, {}, ".png,.tga,.bmp,.jpg,.jpeg"},
        {"NormalMapPath", "Normal / Mask Map", FieldKind::AssetRef, 0u, 0u, "", "", 0, 0, 0, {}, {}, {}, ".png,.tga,.bmp,.jpg,.jpeg"},
        {"EmissiveMapPath", "Emissive / Spec Map", FieldKind::AssetRef, 0u, 0u, "", "", 0, 0, 0, {}, {}, {}, ".png,.tga,.bmp,.jpg,.jpeg"},
        {"SliceName", "Atlas Slice", FieldKind::String, 0u, 0u, "", ""},
        {"Color", "Tint", FieldKind::Color, 0u, 16u, "#FFFFFFFF", "#FFFFFFFF"},
        {"MaskTint", "Mask Tint", FieldKind::Color, 0u, 16u, "#00000000", "#00000000"},
        {"Size", "Size", FieldKind::Vector2, 0u, 8u, "1,1", "1,1", 0.01, 512.0, 0.1},
        {"Pivot", "Pivot", FieldKind::Vector2, 0u, 8u, "0.5,0.5", "0.5,0.5", 0.0, 1.0, 0.05},
        {"UvRect", "UV Rect", FieldKind::String, 0u, 0u, "0,0,1,1", "0,0,1,1"},
        {"NineSliceBorders", "9-Slice Borders", FieldKind::String, 0u, 0u, "0,0,0,0", "0,0,0,0"},
        {"PixelSnap", "Pixel Snap", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"FlipX", "Flip X", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"FlipY", "Flip Y", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"YSort", "Y-Sort", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"BillboardMode", "HD-2D Billboard", FieldKind::Enum, 0u, 4u, "None", "None", 0, 2, 1, {}, {}, {"None", "YAxisBillboard", "CameraBillboard"}},
        {"SortingOrder", "Order in Layer", FieldKind::Int, 0u, 4u, "0", "0", -1000, 1000, 1},
    };
    RegisterSchema(std::move(sp2d));

    ComponentTypeSchema tm{};
    tm.typeId = "Tilemap2D";
    tm.displayName = "Tilemap 2D";
    tm.category = "2D";
    tm.iconKey = "tilemap";
    tm.removable = true;
    tm.fields = {
        {"TilesetPath", "Tileset", FieldKind::AssetRef, 0u, 0u, "", "", 0, 0, 0, {}, {}, {}, ".png,.jpg,.jpeg,.tga"},
        {"Width", "Grid Width", FieldKind::Int, 0u, 4u, "8", "8", 1, 512, 1},
        {"Height", "Grid Height", FieldKind::Int, 0u, 4u, "4", "4", 1, 512, 1},
        {"TileSize", "Tile Size", FieldKind::Float, 0u, 4u, "1.0", "1.0", 0.1, 64.0, 0.1, "m"},
        {"TilesetCols", "Tileset Columns", FieldKind::Int, 0u, 4u, "4", "4", 1, 128, 1},
        {"TilesetRows", "Tileset Rows", FieldKind::Int, 0u, 4u, "4", "4", 1, 128, 1},
        {"AutoTile", "AutoTile Bitmask", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"CollisionEnabled", "Bake Colliders", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"OneWayPlatform", "One-Way Platform", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"CollisionLayer", "Collision Layer", FieldKind::Int, 0u, 4u, "0", "0", 0, 15, 1},
        {"Color", "Tint Color", FieldKind::Color, 0u, 16u, "#FFFFFFFF", "#FFFFFFFF"},
        {"Cells", "Cell Data", FieldKind::String, 0u, 0u, "1", "1"},
    };
    RegisterSchema(std::move(tm));

    ComponentTypeSchema tmGrid{};
    tmGrid.typeId = "TilemapGrid";
    tmGrid.displayName = "Tilemap Grid";
    tmGrid.category = "2D";
    tmGrid.iconKey = "tilemap";
    tmGrid.removable = true;
    tmGrid.fields = {
        {"Width", "Grid Width", FieldKind::Int, 0u, 4u, "8", "8", 0, 4096, 1},
        {"Height", "Grid Height", FieldKind::Int, 0u, 4u, "4", "4", 0, 4096, 1},
        {"TileSize", "Tile Size", FieldKind::Float, 0u, 4u, "1.0", "1.0", 0.05, 64.0, 0.1, "m"},
        {"CellSizeX", "Cell Width", FieldKind::Float, 0u, 4u, "0.0", "0.0", 0.0, 64.0, 0.1, "m"},
        {"CellSizeY", "Cell Height", FieldKind::Float, 0u, 4u, "0.0", "0.0", 0.0, 64.0, 0.1, "m"},
        {"GridShape", "Grid Shape", FieldKind::Enum, 0u, 4u, "Rectangle", "Rectangle", 0, 4, 1, {}, {}, {"Rectangle", "IsometricDiamond", "IsometricStaggered", "HexPointy", "HexFlat"}},
        {"YSort", "Y-Sort Entities", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"TileSetPath", "TileSet Asset (.atileset)", FieldKind::AssetRef, 0u, 0u, "", "", 0, 0, 0, {}, {}, {}, ".atileset"},
        {"TilesetPath", "Default Tileset", FieldKind::AssetRef, 0u, 0u, "", "", 0, 0, 0, {}, {}, {}, ".png,.jpg,.jpeg,.tga,.atileset"},
        {"TilesetCols", "Tileset Columns", FieldKind::Int, 0u, 4u, "4", "4", 1, 128, 1},
        {"TilesetRows", "Tileset Rows", FieldKind::Int, 0u, 4u, "4", "4", 1, 128, 1},
    };
    RegisterSchema(std::move(tmGrid));

    ComponentTypeSchema tmLayer{};
    tmLayer.typeId = "TilemapLayer";
    tmLayer.displayName = "Tilemap Layer";
    tmLayer.category = "2D";
    tmLayer.iconKey = "layers";
    tmLayer.removable = true;
    tmLayer.fields = {
        {"LayerKind", "Layer Kind", FieldKind::Enum, 0u, 4u, "Visual", "Visual", 0, 5, 1, {}, {}, {"Visual", "Collision", "OneWayPlatform", "Navigation", "FogOfWar", "BuildGrid"}},
        {"LayerMode", "Layer Mode", FieldKind::Enum, 0u, 4u, "Manual", "Manual", 0, 2, 1, {}, {}, {"Manual", "Derived", "Override"}},
        {"SortingOrder", "Order in Layer", FieldKind::Int, 0u, 4u, "0", "0", -1000, 1000, 1},
        {"TileSetPath", "TileSet Override (.atileset)", FieldKind::AssetRef, 0u, 0u, "", "", 0, 0, 0, {}, {}, {}, ".atileset"},
        {"TilesetPath", "Tileset Override", FieldKind::AssetRef, 0u, 0u, "", "", 0, 0, 0, {}, {}, {}, ".png,.jpg,.jpeg,.tga,.atileset"},
        {"TilesetCols", "Tileset Columns", FieldKind::Int, 0u, 4u, "0", "0", 0, 128, 1},
        {"TilesetRows", "Tileset Rows", FieldKind::Int, 0u, 4u, "0", "0", 0, 128, 1},
        {"Width", "Width Override", FieldKind::Int, 0u, 4u, "0", "0", 0, 4096, 1},
        {"Height", "Height Override", FieldKind::Int, 0u, 4u, "0", "0", 0, 4096, 1},
        {"TileSize", "TileSize Override", FieldKind::Float, 0u, 4u, "0.0", "0.0", 0.0, 64.0, 0.1, "m"},
        {"ElevationStepY", "Elevation Step Y", FieldKind::Float, 0u, 4u, "0.35", "0.35", 0.0, 16.0, 0.05, "m"},
        {"YSort", "Y-Sort Cells", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"TerrainSetId", "Terrain Set ID", FieldKind::Int, 0u, 4u, "1", "1", 0, 256, 1},
        {"AutoTile", "AutoTile Bitmask", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"CollisionEnabled", "Bake Colliders", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"OneWayPlatform", "One-Way Platform", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"CollisionLayer", "Collision Layer", FieldKind::Int, 0u, 4u, "1", "1", 0, 65535, 1},
        {"Color", "Tint Color", FieldKind::Color, 0u, 16u, "#FFFFFFFF", "#FFFFFFFF"},
        {"Cells", "Cell Data", FieldKind::String, 0u, 0u, "", ""},
    };
    RegisterSchema(std::move(tmLayer));

    ComponentTypeSchema col2d{};
    col2d.typeId = "Collision2D";
    col2d.displayName = "Collision 2D";
    col2d.category = "Physics";
    col2d.iconKey = "collider_2d";
    col2d.removable = true;
    col2d.fields = {
        {"Shape", "Shape", FieldKind::Enum, 0u, 4u, "Box", "Box", 0, 2, 1, {}, {}, {"Box", "Circle", "Capsule"}},
        {"Role", "Role", FieldKind::Enum, 0u, 4u, "Body", "Body", 0, 3, 1, {}, {}, {"Body", "Hitbox", "Hurtbox", "Trigger"}},
        {"HalfExtents", "Half Extents", FieldKind::Vector2, 0u, 8u, "0.5,0.5", "0.5,0.5", 0.01, 500.0, 0.05, "m"},
        {"Radius", "Radius", FieldKind::Float, 0u, 4u, "0.5", "0.5", 0.01, 500.0, 0.05, "m", "Shape!=Box"},
        {"Offset", "Offset", FieldKind::Vector2, 0u, 8u, "0,0", "0,0", -500.0, 500.0, 0.05, "m"},
        {"IsTrigger", "Is Trigger", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"Disabled", "Disabled", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"OneWayCollision", "One-Way Collision", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"LayerMask", "Layer Mask", FieldKind::Int, 0u, 4u, "1", "1", 0, 65535, 1},
    };
    RegisterSchema(std::move(col2d));

    ComponentTypeSchema rb2d{};
    rb2d.typeId = "RigidBody2D";
    rb2d.displayName = "RigidBody 2D";
    rb2d.category = "Physics";
    rb2d.iconKey = "physics_2d";
    rb2d.removable = true;
    rb2d.fields = {
        {"BodyType", "Body Type", FieldKind::Enum, 0u, 4u, "Dynamic", "Dynamic", 0, 2, 1, {}, {}, {"Static", "Dynamic", "Kinematic"}},
        {"Mass", "Mass", FieldKind::Float, 0u, 4u, "1.0", "1.0", 0.01, 10000.0, 0.1, "kg"},
        {"GravityScale", "Gravity Scale", FieldKind::Float, 0u, 4u, "1.0", "1.0", -10.0, 10.0, 0.1},
        {"LinearDamping", "Linear Damping", FieldKind::Float, 0u, 4u, "0.05", "0.05", 0.0, 50.0, 0.01},
        {"Restitution", "Restitution", FieldKind::Float, 0u, 4u, "0.0", "0.0", 0.0, 1.0, 0.05},
        {"Friction", "Friction", FieldKind::Float, 0u, 4u, "0.4", "0.4", 0.0, 2.0, 0.05},
        {"FixedRotation", "Fixed Rotation", FieldKind::Bool, 0u, 1u, "false", "false"},
    };
    RegisterSchema(std::move(rb2d));

    ComponentTypeSchema cb2d{};
    cb2d.typeId = "CharacterBody2D";
    cb2d.displayName = "CharacterBody 2D";
    cb2d.category = "Physics";
    cb2d.iconKey = "physics_2d";
    cb2d.removable = true;
    cb2d.fields = {
        {"MaxSlopeAngle", "Max Slope Angle", FieldKind::Float, 0u, 4u, "46.0", "46.0", 5.0, 85.0, 1.0, "deg"},
        {"FloorSnapLength", "Floor Snap", FieldKind::Float, 0u, 4u, "0.15", "0.15", 0.0, 2.0, 0.02, "m"},
        {"CoyoteTime", "Coyote Time", FieldKind::Float, 0u, 4u, "0.10", "0.10", 0.0, 1.0, 0.01, "s"},
        {"OneWayCollision", "One-Way Platforms", FieldKind::Bool, 0u, 1u, "true", "true"},
    };
    RegisterSchema(std::move(cb2d));

    ComponentTypeSchema pl2d{};
    pl2d.typeId = "PointLight2D";
    pl2d.displayName = "Point Light 2D";
    pl2d.category = "2D";
    pl2d.iconKey = "light_point";
    pl2d.removable = true;
    pl2d.fields = {
        {"Color", "Light Color", FieldKind::ColorHDR, 0u, 16u, "#FFFFEBC0", "#FFFFEBC0"},
        {"Intensity", "Intensity", FieldKind::Float, 0u, 4u, "1.5", "1.5", 0.0, 20.0, 0.05},
        {"Radius", "Radius", FieldKind::Float, 0u, 4u, "6.0", "6.0", 0.1, 100.0, 0.25, "m"},
        {"HeightZ", "Normal Height Z", FieldKind::Float, 0u, 4u, "1.2", "1.2", 0.05, 20.0, 0.1, "m"},
    };
    RegisterSchema(std::move(pl2d));

    ComponentTypeSchema pe2d{};
    pe2d.typeId = "ParticleEmitter2D";
    pe2d.displayName = "Particle Emitter 2D";
    pe2d.category = "2D";
    pe2d.iconKey = "sparkle";
    pe2d.removable = true;
    pe2d.fields = {
        {"StartColor", "Start Color", FieldKind::Color, 0u, 16u, "#FFFFD959", "#FFFFD959"},
        {"EndColor", "End Color", FieldKind::Color, 0u, 16u, "#00FF4019", "#00FF4019"},
        {"EmissionRate", "Emission Rate", FieldKind::Float, 0u, 4u, "24.0", "24.0", 0.0, 2000.0, 1.0, "/s"},
        {"Lifetime", "Lifetime", FieldKind::Float, 0u, 4u, "1.0", "1.0", 0.05, 30.0, 0.05, "s"},
        {"Speed", "Initial Speed", FieldKind::Float, 0u, 4u, "3.0", "3.0", 0.0, 100.0, 0.1, "m/s"},
        {"SpreadDeg", "Spread Angle", FieldKind::Float, 0u, 4u, "180.0", "180.0", 0.0, 360.0, 1.0, "deg"},
        {"StartSize", "Start Size", FieldKind::Float, 0u, 4u, "0.18", "0.18", 0.01, 20.0, 0.02, "m"},
        {"EndSize", "End Size", FieldKind::Float, 0u, 4u, "0.04", "0.04", 0.0, 20.0, 0.02, "m"},
        {"GravityY", "Gravity Y", FieldKind::Float, 0u, 4u, "0.0", "0.0", -100.0, 100.0, 0.1, "m/s2"},
        {"Emitting", "Emitting", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"TexturePath", "Sprite Texture", FieldKind::AssetRef, 0u, 0u, "", "", 0, 0, 0, {}, {}, {}, ".png,.jpg"},
        {"SliceNamesCsv", "Slice Names (CSV)", FieldKind::String, 0u, 0u, "", ""},
        {"FrameFps", "Frame FPS", FieldKind::Float, 0u, 4u, "12.0", "12.0", 0.1, 120.0, 0.5, "fps"},
        {"BlendMode", "Blend Mode (0=Alpha,1=Add)", FieldKind::Int, 0u, 4u, "0", "0", 0.0, 1.0, 1.0},
        {"SortingOrder", "Sorting Order", FieldKind::Int, 0u, 4u, "20", "20", -1000.0, 1000.0, 1.0},
        {"IntervalJitter", "Interval Jitter", FieldKind::Float, 0u, 4u, "0.0", "0.0", 0.0, 1.0, 0.05},
        {"BurstCount", "Burst Count", FieldKind::Int, 0u, 4u, "0", "0", 0.0, 256.0, 1.0},
    };
    RegisterSchema(std::move(pe2d));

    ComponentTypeSchema rb3d{};
    rb3d.typeId = "RigidBody3D";
    rb3d.displayName = "RigidBody 3D";
    rb3d.category = "Physics";
    rb3d.iconKey = "physics_3d";
    rb3d.removable = true;
    rb3d.fields = {
        {"BodyType", "Body Type", FieldKind::Enum, 0u, 4u, "Dynamic", "Dynamic", 0, 2, 1, {}, {}, {"Static", "Dynamic", "Kinematic"}},
        {"Mass", "Mass", FieldKind::Float, 0u, 4u, "1.0", "1.0", 0.01, 10000.0, 0.1, "kg"},
        {"GravityScale", "Gravity Scale", FieldKind::Float, 0u, 4u, "1.0", "1.0", -10.0, 10.0, 0.1},
        {"LinearDamping", "Linear Damping", FieldKind::Float, 0u, 4u, "0.05", "0.05", 0.0, 50.0, 0.01},
        {"Restitution", "Restitution", FieldKind::Float, 0u, 4u, "0.2", "0.2", 0.0, 1.0, 0.05},
        {"Friction", "Friction", FieldKind::Float, 0u, 4u, "0.5", "0.5", 0.0, 10.0, 0.05},
        {"FreezeRotation", "Freeze Rotation", FieldKind::Bool, 0u, 1u, "false", "false"},
    };
    RegisterSchema(std::move(rb3d));

    ComponentTypeSchema col3d{};
    col3d.typeId = "Collider3D";
    col3d.displayName = "Collider 3D";
    col3d.category = "Physics";
    col3d.iconKey = "collider";
    col3d.removable = true;
    col3d.fields = {
        {"Shape", "Shape", FieldKind::Enum, 0u, 4u, "Box", "Box", 0, 2, 1, {}, {}, {"Box", "Sphere", "Capsule"}},
        {"HalfExtents", "Half Extents", FieldKind::Vector3, 0u, 12u, "0.5,0.5,0.5", "0.5,0.5,0.5", 0.01, 500.0, 0.05, "m"},
        {"Offset", "Offset", FieldKind::Vector3, 0u, 12u, "0,0,0", "0,0,0", -500.0, 500.0, 0.05, "m"},
        {"IsTrigger", "Is Trigger", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"LayerMask", "Layer Mask", FieldKind::Int, 0u, 4u, "1", "1", 0, 65535, 1},
    };
    RegisterSchema(std::move(col3d));

    ComponentTypeSchema aud{};
    aud.typeId = "AudioSource";
    aud.displayName = "Audio Source";
    aud.category = "Audio";
    aud.iconKey = "audio";
    aud.removable = true;
    aud.fields = {
        {"ClipPath", "Audio Clip", FieldKind::AssetRef, 0u, 0u, "", "", 0, 0, 0, {}, {}, {}, ".wav,.ogg"},
        {"Volume", "Volume", FieldKind::Float, 0u, 4u, "1.0", "1.0", 0.0, 2.0, 0.05},
        {"Pitch", "Pitch", FieldKind::Float, 0u, 4u, "1.0", "1.0", 0.1, 4.0, 0.05},
        {"Loop", "Loop", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"PlayOnStart", "Play On Start", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"Spatial3D", "Spatial 3D", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"MaxDistance", "Max Distance", FieldKind::Float, 0u, 4u, "25.0", "25.0", 0.5, 500.0, 0.5, "m"},
    };
    RegisterSchema(std::move(aud));

    ComponentTypeSchema audLis{};
    audLis.typeId = "AudioListener";
    audLis.displayName = "Audio Listener";
    audLis.category = "Audio";
    audLis.iconKey = "audio";
    audLis.removable = true;
    audLis.fields = {
        {"Primary", "Primary Listener", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"MasterVolume", "Master Volume", FieldKind::Float, 0u, 4u, "1.0", "1.0", 0.0, 2.0, 0.05},
    };
    RegisterSchema(std::move(audLis));

    ComponentTypeSchema mot{};
    mot.typeId = "MotionScene";
    mot.displayName = "Motion Component";
    mot.category = "Animation";
    mot.iconKey = "autokey";
    mot.removable = true;
    mot.fields = {
        {"Source", "Motion Asset", FieldKind::AssetRef, 0u, 0u, "", "", 0, 0, 0, {}, {}, {}, ".amob,.riv"},
        {"StateMachine", "State Machine", FieldKind::String, 0u, 0u, "", ""},
        {"AutoPlay", "Auto Play", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"Speed", "Speed", FieldKind::Float, 0u, 4u, "1.0", "1.0", 0.0, 10.0, 0.05},
        {"WorldSpace3D", "HD-2D 3D Space", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"SyncHitboxes", "Sync Hitboxes", FieldKind::Bool, 0u, 1u, "true", "true"},
    };
    mot.actions = {
        {"EditMotion", "Edit Motion \xE2\x86\x97"},
    };
    RegisterSchema(std::move(mot));

    ComponentTypeSchema anim2d{};
    anim2d.typeId = "Animator2D";
    anim2d.displayName = "Animator 2D";
    anim2d.category = "Animation";
    anim2d.iconKey = "autokey";
    anim2d.removable = true;
    anim2d.fields = {
        {"ControllerPath", "Controller Asset", FieldKind::AssetRef, 0u, 0u, "", "", 0, 0, 0, {}, {}, {}, ".anim2d"},
        {"InitialState", "Initial State", FieldKind::String, 0u, 0u, "", ""},
        {"PreviewClip", "Preview Clip (Scene)", FieldKind::String, 0u, 0u, "", ""},
        {"PreviewTime", "Preview Time (s)", FieldKind::Float, 0u, 4u, "0.0", "0.0", 0.0, 5.0, 0.02},
        {"AutoPlay", "Auto Play", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"Speed", "Speed", FieldKind::Float, 0u, 4u, "1.0", "1.0", 0.0, 10.0, 0.05},
        {"DirectionIndex", "Direction (0..31)", FieldKind::Int, 0u, 4u, "16", "16", 0.0, 31.0, 1.0},
        {"SyncSpriteRenderer", "Sync Sprite", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"SyncHitboxes", "Sync Hitboxes", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"PixelsPerUnit", "Pixels Per Unit", FieldKind::Float, 0u, 4u, "100.0", "100.0", 1.0, 1000.0, 1.0},
    };
    anim2d.actions = {
        {"EditAnim2D", "Edit 2D Animator \xE2\x86\x97"},
    };
    RegisterSchema(std::move(anim2d));

    ComponentTypeSchema sock{};
    sock.typeId = "Socket2D";
    sock.displayName = "Socket 2D";
    sock.category = "Animation";
    sock.iconKey = "autokey";
    sock.removable = true;
    sock.fields = {
        {"SocketName", "Socket Name", FieldKind::String, 0u, 0u, "", ""},
        {"SortingOrderOffset", "Order Offset", FieldKind::Int, 0u, 4u, "0", "0", -100.0, 100.0, 1.0},
        {"SyncRotation", "Sync Rotation", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"SyncFlip", "Sync Flip", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"InheritVisibility", "Inherit Visibility", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"InheritMaskTint", "Inherit Mask Tint", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"TriggerEvent", "Trigger Event", FieldKind::String, 0u, 0u, "", ""},
    };
    RegisterSchema(std::move(sock));

    ComponentTypeSchema seqPl{};
    seqPl.typeId = "SequencerPlayer";
    seqPl.displayName = "Sequencer Player";
    seqPl.category = "Animation";
    seqPl.iconKey = "autokey";
    seqPl.removable = true;
    seqPl.fields = {
        {"ClipPath", "Timeline Clip", FieldKind::AssetRef, 0u, 0u, "", "", 0, 0, 0, {}, {}, {}, ".aseq"},
        {"PlayOnStart", "Play On Start", FieldKind::Bool, 0u, 1u, "false", "false"},
        {"Loop", "Loop", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"Speed", "Playback Speed", FieldKind::Float, 0u, 4u, "1.0", "1.0", 0.0, 16.0, 0.05, "x"},
    };
    RegisterSchema(std::move(seqPl));

    ComponentTypeSchema anim3d{};
    anim3d.typeId = "Animator3D";
    anim3d.displayName = "Animator 3D";
    anim3d.category = "Animation";
    anim3d.iconKey = "autokey";
    anim3d.removable = true;
    anim3d.fields = {
        {"ClipName", "Animation Clip", FieldKind::String, 0u, 0u, "", ""},
        {"Speed", "Playback Speed", FieldKind::Float, 0u, 4u, "1.0", "1.0", 0.0, 10.0, 0.05, "x"},
        {"Playing", "Playing", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"Loop", "Loop", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"BlendDuration", "CrossFade Time", FieldKind::Float, 0u, 4u, "0.20", "0.20", 0.0, 5.0, 0.02, "s"},
        {"AttachBoneName", "Socket Bone", FieldKind::String, 0u, 0u, "", ""},
        {"AttachChildEntityId", "Socket Target", FieldKind::EntityRef, 0u, 8u, "0", "0"},
    };
    RegisterSchema(std::move(anim3d));

    ComponentTypeSchema cb3d{};
    cb3d.typeId = "CharacterBody3D";
    cb3d.displayName = "CharacterBody 3D";
    cb3d.category = "Physics";
    cb3d.iconKey = "physics_3d";
    cb3d.removable = true;
    cb3d.fields = {
        {"Radius", "Capsule Radius", FieldKind::Float, 0u, 4u, "0.40", "0.40", 0.05, 10.0, 0.05, "m"},
        {"Height", "Capsule Height", FieldKind::Float, 0u, 4u, "1.80", "1.80", 0.20, 20.0, 0.05, "m"},
        {"MaxSlopeAngle", "Max Slope Angle", FieldKind::Float, 0u, 4u, "46.0", "46.0", 5.0, 85.0, 1.0, "deg"},
        {"StepHeight", "Stair Step Height", FieldKind::Float, 0u, 4u, "0.35", "0.35", 0.0, 2.0, 0.02, "m"},
        {"FloorSnapLength", "Floor Snap", FieldKind::Float, 0u, 4u, "0.20", "0.20", 0.0, 2.0, 0.02, "m"},
        {"CoyoteTime", "Coyote Time", FieldKind::Float, 0u, 4u, "0.10", "0.10", 0.0, 1.0, 0.01, "s"},
    };
    RegisterSchema(std::move(cb3d));

    ComponentTypeSchema nav3d{};
    nav3d.typeId = "NavAgent3D";
    nav3d.displayName = "NavAgent 3D";
    nav3d.category = "Navigation";
    nav3d.iconKey = "compass";
    nav3d.removable = true;
    nav3d.actions = {
        {"BakeNavMesh", "Bake 3D NavMesh"},
    };
    nav3d.fields = {
        {"TargetPosition", "Target Position", FieldKind::Vector3, 0u, 12u, "0,0,0", "0,0,0", -1e6, 1e6, 0.25, "m"},
        {"MoveSpeed", "Move Speed", FieldKind::Float, 0u, 4u, "4.5", "4.5", 0.0, 100.0, 0.1, "m/s"},
        {"Acceleration", "Acceleration", FieldKind::Float, 0u, 4u, "16.0", "16.0", 0.1, 200.0, 0.5, "m/s2"},
        {"StoppingDistance", "Stop Distance", FieldKind::Float, 0u, 4u, "0.25", "0.25", 0.01, 20.0, 0.05, "m"},
        {"AvoidanceRadius", "RVO Radius", FieldKind::Float, 0u, 4u, "0.50", "0.50", 0.05, 10.0, 0.05, "m"},
        {"AutoRepath", "Auto Repath", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"Enabled", "Enabled", FieldKind::Bool, 0u, 1u, "true", "true"},
    };
    RegisterSchema(std::move(nav3d));

    ComponentTypeSchema pe3d{};
    pe3d.typeId = "ParticleEmitter3D";
    pe3d.displayName = "Particle Emitter 3D";
    pe3d.category = "Rendering";
    pe3d.iconKey = "sparkle";
    pe3d.removable = true;
    pe3d.fields = {
        {"StartColor", "Start Color", FieldKind::Color, 0u, 16u, "#FF38BDF8", "#FF38BDF8"},
        {"EndColor", "End Color", FieldKind::Color, 0u, 16u, "#001E40AF", "#001E40AF"},
        {"EmissionRate", "Emission Rate", FieldKind::Float, 0u, 4u, "32.0", "32.0", 0.0, 2000.0, 1.0, "/s"},
        {"Lifetime", "Lifetime", FieldKind::Float, 0u, 4u, "0.8", "0.8", 0.05, 30.0, 0.05, "s"},
        {"Speed", "Initial Speed", FieldKind::Float, 0u, 4u, "4.0", "4.0", 0.0, 100.0, 0.1, "m/s"},
        {"SpreadDeg", "Spread Angle", FieldKind::Float, 0u, 4u, "35.0", "35.0", 0.0, 360.0, 1.0, "deg"},
        {"StartSize", "Start Size", FieldKind::Float, 0u, 4u, "0.20", "0.20", 0.01, 20.0, 0.02, "m"},
        {"EndSize", "End Size", FieldKind::Float, 0u, 4u, "0.03", "0.03", 0.0, 20.0, 0.02, "m"},
        {"GravityY", "Gravity Y", FieldKind::Float, 0u, 4u, "-2.0", "-2.0", -100.0, 100.0, 0.1, "m/s2"},
        {"WorldSpace", "World Space", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"Emitting", "Emitting", FieldKind::Bool, 0u, 1u, "true", "true"},
    };
    RegisterSchema(std::move(pe3d));

    ComponentTypeSchema wenv{};
    wenv.typeId = "WorldEnvironment";
    wenv.displayName = "World Environment";
    wenv.category = "Lighting";
    wenv.iconKey = "globe";
    wenv.removable = true;
    wenv.fields = {
        {"SkyTop", "Sky Top", FieldKind::Color, 0u, 16u, "#FF142442", "#FF142442"},
        {"SkyHorizon", "Sky Horizon", FieldKind::Color, 0u, 16u, "#FF384D6B", "#FF384D6B"},
        {"GroundColor", "Ground Bounce", FieldKind::Color, 0u, 16u, "#FF1A1C21", "#FF1A1C21"},
        {"FogDensity", "Fog Density", FieldKind::Float, 0u, 4u, "0.0", "0.0", 0.0, 1.0, 0.005},
        {"FogColor", "Fog Color", FieldKind::Color, 0u, 16u, "#FF334561", "#FF334561"},
        {"Exposure", "Exposure", FieldKind::Float, 0u, 4u, "1.0", "1.0", 0.05, 16.0, 0.05, "EV"},
        {"IblIntensity", "IBL Reflections", FieldKind::Float, 0u, 4u, "1.0", "1.0", 0.0, 8.0, 0.05},
        {"EnableBloom", "HDR Bloom", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"BloomThreshold", "Bloom Threshold", FieldKind::Float, 0u, 4u, "1.05", "1.05", 0.1, 10.0, 0.05, {}, "EnableBloom==true"},
        {"BloomIntensity", "Bloom Intensity", FieldKind::Float, 0u, 4u, "0.28", "0.28", 0.0, 4.0, 0.02, {}, "EnableBloom==true"},
        {"EnableSsao", "Screen-Space AO", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"SsaoIntensity", "SSAO Strength", FieldKind::Float, 0u, 4u, "0.45", "0.45", 0.0, 2.0, 0.05, {}, "EnableSsao==true"},
        {"EnableFxaa", "FXAA Anti-Alias", FieldKind::Bool, 0u, 1u, "true", "true"},
        {"EnableTonemapping", "HDR Filmic Post-Processing", FieldKind::Bool, 0u, 1u, "true", "true"},
    };
    RegisterSchema(std::move(wenv));
}

void ComponentSchemaRegistry::RegisterSchema(ComponentTypeSchema schema) {
    if (schema.typeId.empty()) return;
    if (byTypeId_.find(schema.typeId) == byTypeId_.end()) {
        order_.push_back(schema.typeId);
    }
    byTypeId_[schema.typeId] = std::move(schema);
}

std::size_t ComponentSchemaRegistry::RegisterSchemasFromJson(std::string_view jsonText, std::string* outError) {
    std::string err;
    const auto parsed = realscript::tooling::Json::parse(std::string(jsonText), err);
    if (!parsed.has_value()) {
        if (outError) *outError = err;
        return 0u;
    }

    auto parseOne = [&](const realscript::tooling::Json& item) -> bool {
        if (!item.isObject()) return false;
        ComponentTypeSchema sc{};
        if (const auto* v = item.find("typeId"); v && v->isString()) sc.typeId = v->stringValue();
        if (sc.typeId.empty()) return false;
        if (const auto* v = item.find("typeHash"); v && v->isNumber()) sc.typeHash = static_cast<std::uint32_t>(v->integerValue(0));
        if (const auto* v = item.find("displayName"); v && v->isString()) sc.displayName = v->stringValue();
        else sc.displayName = sc.typeId;
        if (const auto* v = item.find("category"); v && v->isString()) sc.category = v->stringValue();
        if (const auto* v = item.find("icon"); v && v->isString()) sc.iconKey = v->stringValue();
        if (const auto* v = item.find("removable"); v && v->isBool()) sc.removable = v->boolValue();

        if (const auto* acts = item.find("actions"); acts && acts->isArray()) {
            for (const auto& a : acts->arrayValue()) {
                if (!a.isObject()) continue;
                CardActionSchema act{};
                if (const auto* id = a.find("id"); id && id->isString()) act.id = id->stringValue();
                if (const auto* lb = a.find("label"); lb && lb->isString()) act.label = lb->stringValue();
                if (!act.id.empty()) sc.actions.push_back(std::move(act));
            }
        }
        if (const auto* flds = item.find("fields"); flds && flds->isArray()) {
            for (const auto& f : flds->arrayValue()) {
                if (!f.isObject()) continue;
                PropertyFieldSchema fs{};
                if (const auto* v = f.find("path"); v && v->isString()) fs.path = v->stringValue();
                if (fs.path.empty()) continue;
                if (const auto* v = f.find("label"); v && v->isString()) fs.label = v->stringValue();
                else fs.label = fs.path;
                if (const auto* v = f.find("kind"); v && v->isString()) fs.kind = ParseFieldKind(v->stringValue());
                if (const auto* v = f.find("byteOffset"); v && v->isNumber()) fs.byteOffset = static_cast<std::uint16_t>(v->integerValue(0));
                if (const auto* v = f.find("byteSize"); v && v->isNumber()) fs.byteSize = static_cast<std::uint16_t>(v->integerValue(0));
                if (const auto* v = f.find("default"); v && v->isString()) {
                    fs.defaultValue = v->stringValue();
                    fs.currentValue = fs.defaultValue;
                }
                if (const auto* v = f.find("min"); v && v->isNumber()) fs.minVal = v->numberValue();
                if (const auto* v = f.find("max"); v && v->isNumber()) fs.maxVal = v->numberValue();
                if (const auto* v = f.find("step"); v && v->isNumber()) fs.step = v->numberValue();
                if (const auto* v = f.find("unit"); v && v->isString()) fs.unit = v->stringValue();
                if (const auto* v = f.find("visibleWhen"); v && v->isString()) fs.visibleWhen = v->stringValue();
                if (const auto* v = f.find("filterExt"); v && v->isString()) fs.assetFilterExt = v->stringValue();
                if (const auto* opts = f.find("options"); opts && opts->isArray()) {
                    for (const auto& o : opts->arrayValue()) {
                        if (o.isString()) fs.enumOptions.push_back(o.stringValue());
                    }
                } else if (const auto* eOpts = f.find("enumOptions"); eOpts && eOpts->isArray()) {
                    for (const auto& o : eOpts->arrayValue()) {
                        if (o.isString()) fs.enumOptions.push_back(o.stringValue());
                    }
                }
                sc.fields.push_back(std::move(fs));
            }
        }
        RegisterSchema(std::move(sc));
        return true;
    };

    std::size_t count = 0u;
    if (parsed->isArray()) {
        for (const auto& el : parsed->arrayValue()) {
            if (parseOne(el)) ++count;
        }
    } else if (parsed->isObject()) {
        if (const auto* arr = parsed->find("schemas"); arr && arr->isArray()) {
            for (const auto& el : arr->arrayValue()) {
                if (parseOne(el)) ++count;
            }
        } else if (parseOne(*parsed)) {
            ++count;
        }
    }
    return count;
}

const ComponentTypeSchema* ComponentSchemaRegistry::FindSchema(std::string_view typeId) const noexcept {
    std::string canonical(typeId);
    if (canonical == "SpriteRenderer2D") canonical = "Sprite2D";
    else if (canonical == "Collider2D" || canonical == "BoxCollider2D") canonical = "Collision2D";
    else if (canonical == "SocketMount") canonical = "Socket2D";
    const auto it = byTypeId_.find(canonical);
    return it != byTypeId_.end() ? &it->second : nullptr;
}

std::vector<ComponentTypeSchema> ComponentSchemaRegistry::AllSchemas() const {
    std::vector<ComponentTypeSchema> out;
    out.reserve(order_.size());
    for (const auto& k : order_) {
        const auto it = byTypeId_.find(k);
        if (it != byTypeId_.end()) out.push_back(it->second);
    }
    return out;
}

std::string ComponentSchemaRegistry::ExportToJson() const {
    using realscript::tooling::Json;
    Json::Array arr;
    for (const auto& sc : AllSchemas()) {
        Json::Array fieldsArr;
        for (const auto& f : sc.fields) {
            Json::Object fo{
                {"path", f.path},
                {"label", f.label},
                {"kind", FieldKindToString(f.kind)},
                {"default", f.defaultValue},
            };
            if (!f.visibleWhen.empty()) fo["visibleWhen"] = f.visibleWhen;
            if (!f.assetFilterExt.empty()) fo["filterExt"] = f.assetFilterExt;
            if (!f.enumOptions.empty()) {
                Json::Array opts;
                for (const auto& o : f.enumOptions) opts.emplace_back(o);
                fo["options"] = Json(std::move(opts));
            }
            fieldsArr.emplace_back(std::move(fo));
        }
        Json::Object scObj{
            {"typeId", sc.typeId},
            {"displayName", sc.displayName},
            {"category", sc.category},
            {"icon", sc.iconKey},
            {"removable", sc.removable},
            {"fields", Json(std::move(fieldsArr))},
        };
        if (!sc.actions.empty()) {
            Json::Array actsArr;
            for (const auto& a : sc.actions) {
                actsArr.emplace_back(Json::Object{{"id", a.id}, {"label", a.label}});
            }
            scObj["actions"] = Json(std::move(actsArr));
        }
        arr.emplace_back(std::move(scObj));
    }
    return Json(std::move(arr)).dump();
}

bool ComponentSchemaRegistry::EvaluateVisibleWhen(
    std::string_view conditionExpr,
    const std::map<std::string, std::string>& cardValues) {
    if (conditionExpr.empty()) return true;
    const auto eqPos = conditionExpr.find("==");
    if (eqPos != std::string_view::npos) {
        const std::string key(conditionExpr.substr(0, eqPos));
        const std::string expected(conditionExpr.substr(eqPos + 2u));
        const auto it = cardValues.find(key);
        return it != cardValues.end() && it->second == expected;
    }
    const auto neqPos = conditionExpr.find("!=");
    if (neqPos != std::string_view::npos) {
        const std::string key(conditionExpr.substr(0, neqPos));
        const std::string expected(conditionExpr.substr(neqPos + 2u));
        const auto it = cardValues.find(key);
        return it == cardValues.end() || it->second != expected;
    }
    return true;
}

SchemaDocumentModel::SchemaDocumentModel(EditorTransactionBus& txBus, ComponentSchemaRegistry& registry)
    : txBus_(txBus), registry_(registry) {
    NodeRecord root{};
    root.meta.nodeId = nextNodeId_++;
    root.meta.name = "UiRootStage";
    root.meta.primaryType = "ViewModel";
    root.cardOrder = {"Transform", "ViewModelSampleData"};
    for (const auto& cid : root.cardOrder) {
        if (const auto* sc = registry_.FindSchema(cid)) {
            for (const auto& f : sc->fields) {
                root.cardProps[cid][f.path] = f.defaultValue;
            }
        }
    }
    nodes_.push_back(std::move(root));
}

SchemaDocumentModel::NodeRecord* SchemaDocumentModel::FindMutable(std::uint64_t nodeId) noexcept {
    for (auto& n : nodes_) {
        if (n.meta.nodeId == nodeId) {
            ++contentRevision_;
            return &n;
        }
    }
    return nullptr;
}

const SchemaDocumentModel::NodeRecord* SchemaDocumentModel::FindConst(std::uint64_t nodeId) const noexcept {
    for (const auto& n : nodes_) {
        if (n.meta.nodeId == nodeId) return &n;
    }
    return nullptr;
}

bool SchemaDocumentModel::NodeExists(std::uint64_t nodeId) const noexcept {
    return FindConst(nodeId) != nullptr;
}

const SchemaTreeNode* SchemaDocumentModel::FindTreeNode(std::uint64_t nodeId) const noexcept {
    const auto* n = FindConst(nodeId);
    return n ? &n->meta : nullptr;
}

std::uint64_t SchemaDocumentModel::FindNodeByName(std::string_view name) const noexcept {
    for (const auto& n : nodes_) {
        if (n.meta.name == name || (!n.meta.uniqueName.empty() && n.meta.uniqueName == name)) {
            return n.meta.nodeId;
        }
    }
    return 0u;
}

void SchemaDocumentModel::EnumerateTreeNodes(std::vector<SchemaTreeNode>& outNodes) const {
    outNodes.clear();
    outNodes.reserve(nodes_.size());
    for (const auto& n : nodes_) {
        SchemaTreeNode copy = n.meta;
        copy.attachedCardIds = n.cardOrder;
        outNodes.push_back(std::move(copy));
    }
}

bool SchemaDocumentModel::GetNodePropertySchema(
    std::uint64_t nodeId,
    std::vector<PropertyCardSchema>& outCards) const {
    outCards.clear();
    const auto* rec = FindConst(nodeId);
    if (!rec) return false;

    for (const auto& cardId : rec->cardOrder) {
        PropertyCardSchema card{};
        card.cardId = cardId;
        const auto cardIt = rec->cardProps.find(cardId);
        const std::map<std::string, std::string> emptyMap;
        const auto& valMap = (cardIt != rec->cardProps.end()) ? cardIt->second : emptyMap;

        if (const auto* schema = registry_.FindSchema(cardId)) {
            card.title = schema->displayName;
            card.category = schema->category;
            card.iconKey = schema->iconKey;
            card.removable = schema->removable;
            card.actions = schema->actions;
            for (const auto& f : schema->fields) {
                if (!ComponentSchemaRegistry::EvaluateVisibleWhen(f.visibleWhen, valMap)) {
                    continue;
                }
                PropertyFieldSchema inst = f;
                if (const auto vit = valMap.find(f.path); vit != valMap.end()) {
                    inst.currentValue = schema->category == "Scripts"
                        ? InspectorScriptOverrideText(vit->second, f.kind) : vit->second;
                } else {
                    inst.currentValue = f.defaultValue;
                }
                inst.isPrefabOverride =
                    rec->prefabOverriddenKeys.find(cardId + "/" + f.path) != rec->prefabOverriddenKeys.end();
                card.fields.push_back(std::move(inst));
            }
        } else if (rec->scriptCardEnabled.count(cardId) != 0u) {
            // Preserve overrides from uncompiled classes without guessing their visibility.
            card.title = cardId;
            card.category = "Scripts";
            card.iconKey = "script";
            card.removable = true;
        } else {
            card.title = cardId;
            card.category = "Custom";
            card.removable = true;
            for (const auto& [k, v] : valMap) {
                PropertyFieldSchema fs{};
                fs.path = k;
                fs.label = k;
                fs.kind = FieldKind::String;
                fs.currentValue = v;
                fs.isPrefabOverride =
                    rec->prefabOverriddenKeys.find(cardId + "/" + k) != rec->prefabOverriddenKeys.end();
                card.fields.push_back(std::move(fs));
            }
        }
        outCards.push_back(std::move(card));
    }
    return true;
}

bool SchemaDocumentModel::GetMultiNodePropertySchema(
    const std::vector<std::uint64_t>& nodeIds,
    std::vector<PropertyCardSchema>& outCards) const {
    outCards.clear();
    if (nodeIds.empty()) return false;
    if (nodeIds.size() == 1u) {
        return GetNodePropertySchema(nodeIds.front(), outCards);
    }
    if (!GetNodePropertySchema(nodeIds.front(), outCards)) {
        return false;
    }

    // Intersect common cards & compute Mixed ("—") status across selected nodes
    std::vector<PropertyCardSchema> common;
    for (auto& card : outCards) {
        bool sharedByAll = true;
        for (std::size_t i = 1u; i < nodeIds.size(); ++i) {
            const auto* other = FindConst(nodeIds[i]);
            if (!other || std::find(other->cardOrder.begin(), other->cardOrder.end(), card.cardId) == other->cardOrder.end()) {
                sharedByAll = false;
                break;
            }
        }
        if (!sharedByAll) continue;

        for (auto& f : card.fields) {
            for (std::size_t i = 1u; i < nodeIds.size(); ++i) {
                const std::string otherVal = GetPropertyValue(nodeIds[i], card.cardId, f.path);
                if (otherVal != f.currentValue) {
                    f.isMixed = true;
                    break;
                }
            }
        }
        common.push_back(std::move(card));
    }
    outCards = std::move(common);
    return true;
}

std::string SchemaDocumentModel::GetPropertyValue(
    std::uint64_t nodeId,
    std::string_view cardId,
    std::string_view propPath) const {
    const auto* rec = FindConst(nodeId);
    if (!rec) return {};
    if (renderPreviewProperties_) {
        if (const auto node = renderPreviewProperties_->find(nodeId); node != renderPreviewProperties_->end()) {
            std::string fullPath(cardId);
            fullPath += '/';
            fullPath += propPath;
            if (const auto property = node->second.find(fullPath); property != node->second.end()) {
                return property->second;
            }
        }
    }
    if (cardId == "SequencerPlayer" && propPath == "Playing") {
        return GetPropertyValue(nodeId, "SequencerPlayer", "PlayOnStart");
    }
    if (cardId == "UiDocumentMount" && propPath == "Mode") {
        const std::string ws = GetPropertyValue(nodeId, "UiDocumentMount", "WorldSpace");
        return (ws == "true" || ws == "1") ? "WorldSpace3DQuad" : "ScreenOverlay";
    }
    if (cardId == "Tilemap2D" || cardId == "TilemapGrid" || cardId == "TilemapLayer") {
        if (cardId == "Tilemap2D" && propPath == "dims") {
            const std::string w = GetPropertyValue(nodeId, "Tilemap2D", "Width");
            const std::string h = GetPropertyValue(nodeId, "Tilemap2D", "Height");
            const std::string ts = GetPropertyValue(nodeId, "Tilemap2D", "TileSize");
            return (w.empty() ? "8" : w) + "," + (h.empty() ? "4" : h) + "," + (ts.empty() ? "1.0" : ts);
        }
        const std::string canonKey = CanonicalTilemapPropKey(propPath);
        if (canonKey != propPath) {
            return GetPropertyValue(nodeId, cardId, canonKey);
        }
    }
    const auto cit = rec->cardProps.find(std::string(cardId));
    if (cit != rec->cardProps.end()) {
        const auto pit = cit->second.find(std::string(propPath));
        if (pit != cit->second.end()) return pit->second;

        if (propPath.size() > 2u && propPath[propPath.size() - 2u] == '.') {
            const char axis = propPath.back();
            const int compIdx = (axis == 'X' || axis == 'x') ? 0 : ((axis == 'Y' || axis == 'y') ? 1 : ((axis == 'Z' || axis == 'z') ? 2 : -1));
            if (compIdx >= 0) {
                const std::string baseKey(propPath.substr(0, propPath.size() - 2u));
                const auto bit = cit->second.find(baseKey);
                if (bit != cit->second.end()) {
                    std::size_t start = 0u;
                    for (int cur = 0; cur <= compIdx && start <= bit->second.size(); ++cur) {
                        const std::size_t comma = bit->second.find(',', start);
                        const std::string_view part = comma == std::string::npos
                            ? std::string_view(bit->second).substr(start)
                            : std::string_view(bit->second).substr(start, comma - start);
                        if (cur == compIdx) {
                            std::string out(part);
                            while (!out.empty() && (out.front() == ' ' || out.front() == '\t')) out.erase(out.begin());
                            while (!out.empty() && (out.back() == ' ' || out.back() == '\t')) out.pop_back();
                            return out;
                        }
                        if (comma == std::string::npos) break;
                        start = comma + 1u;
                    }
                }
            }
        }
    }
    if (const auto* sc = registry_.FindSchema(cardId)) {
        for (const auto& f : sc->fields) {
            if (f.path == propPath) return f.defaultValue;
        }
    }
    return {};
}

bool SchemaDocumentModel::SetPropertyDirectWithoutUndo(
    std::uint64_t nodeId,
    std::string_view cardId,
    std::string_view propPath,
    std::string_view value) {
    auto* rec = FindMutable(nodeId);
    if (!rec) return false;
    if (rec->meta.uniqueName == SceneRootUniqueName && (cardId == "Entity" || cardId == "Transform")) return false;
    const std::string cKey(cardId);
    std::string pKey(propPath);
    std::string valOwned(value);
    if (cKey == "SequencerPlayer" && pKey == "Playing") {
        pKey = "PlayOnStart";
    } else if (cKey == "UiDocumentMount" && pKey == "Mode") {
        pKey = "WorldSpace";
        valOwned = (value == "WorldSpace3DQuad" || value == "true" || value == "1") ? "true" : "false";
        value = valOwned;
    }
    if (std::find(rec->cardOrder.begin(), rec->cardOrder.end(), cKey) == rec->cardOrder.end()) {
        rec->cardOrder.push_back(cKey);
        rec->meta.attachedCardIds = rec->cardOrder;
    }
    if (cKey == "Tilemap2D" || cKey == "TilemapGrid" || cKey == "TilemapLayer") {
        if (cKey == "Tilemap2D" && pKey == "dims") {
            ApplyTilemapDimsCsv(rec->cardProps[cKey], value);
            if (rec->meta.isPrefabInstance) {
                rec->prefabOverriddenKeys.insert("Tilemap2D/Width");
                rec->prefabOverriddenKeys.insert("Tilemap2D/Height");
                rec->prefabOverriddenKeys.insert("Tilemap2D/TileSize");
            }
            if (livePatchHook_) {
                if (rec->cardProps[cKey].count("Width")) livePatchHook_(nodeId, "Tilemap2D/Width", rec->cardProps[cKey]["Width"]);
                if (rec->cardProps[cKey].count("Height")) livePatchHook_(nodeId, "Tilemap2D/Height", rec->cardProps[cKey]["Height"]);
                if (rec->cardProps[cKey].count("TileSize")) livePatchHook_(nodeId, "Tilemap2D/TileSize", rec->cardProps[cKey]["TileSize"]);
            }
            return true;
        }
        pKey = CanonicalTilemapPropKey(pKey);
    }
    if (cKey == "Transform" && pKey.size() > 2u && pKey[pKey.size() - 2u] == '.') {
        const char axis = pKey.back();
        const int compIdx = (axis == 'X' || axis == 'x') ? 0 : ((axis == 'Y' || axis == 'y') ? 1 : ((axis == 'Z' || axis == 'z') ? 2 : -1));
        const std::string baseKey = pKey.substr(0, pKey.size() - 2u);
        if (compIdx >= 0 && (baseKey == "Position" || baseKey == "Rotation" || baseKey == "Scale")) {
            const std::string defCsv = (baseKey == "Scale") ? "1,1,1" : "0,0,0";
            const auto existingIt = rec->cardProps[cKey].find(baseKey);
            const std::string curCsv = existingIt != rec->cardProps[cKey].end() ? existingIt->second : defCsv;
            std::string parts[3] = {
                baseKey == "Scale" ? "1" : "0",
                baseKey == "Scale" ? "1" : "0",
                baseKey == "Scale" ? "1" : "0"};
            std::size_t start = 0u;
            for (int i = 0; i < 3 && start <= curCsv.size(); ++i) {
                const std::size_t comma = curCsv.find(',', start);
                parts[i] = comma == std::string::npos ? curCsv.substr(start) : curCsv.substr(start, comma - start);
                if (comma == std::string::npos) break;
                start = comma + 1u;
            }
            parts[compIdx] = std::string(value);
            const std::string merged = parts[0] + "," + parts[1] + "," + parts[2];
            rec->cardProps[cKey][baseKey] = merged;
            if (rec->meta.isPrefabInstance) {
                rec->prefabOverriddenKeys.insert(cKey + "/" + baseKey);
            }
            if (livePatchHook_) {
                livePatchHook_(nodeId, cKey + "/" + pKey, value);
            }
            return true;
        }
    }
    rec->cardProps[cKey][pKey] = std::string(value);
    if (rec->meta.isPrefabInstance) {
        rec->prefabOverriddenKeys.insert(cKey + "/" + pKey);
    }
    if (livePatchHook_) {
        livePatchHook_(nodeId, cKey + "/" + pKey, value);
    }
    return true;
}

bool SchemaDocumentModel::ApplyPropertyMutation(
    std::uint64_t nodeId,
    std::string_view cardId,
    std::string_view propPath,
    std::string_view value,
    std::string_view mergeKey) {
    return ApplyMultiPropertyMutation({nodeId}, cardId, propPath, value, mergeKey);
}

bool SchemaDocumentModel::ApplyMultiPropertyMutation(
    const std::vector<std::uint64_t>& nodeIds,
    std::string_view cardId,
    std::string_view propPath,
    std::string_view value,
    std::string_view mergeKey) {
    if (nodeIds.empty()) return false;
    return txBus_.Commit(std::make_unique<SchemaPropertyCommand>(
        *this,
        nodeIds,
        std::string(cardId),
        std::string(propPath),
        std::string(value),
        std::string(mergeKey)));
}

bool SchemaDocumentModel::ExecuteCardAction(
    std::uint64_t nodeId,
    std::string_view cardId,
    std::string_view actionId) {
    if (cardActionHook_ && cardActionHook_(nodeId, cardId, actionId)) {
        return true;
    }
    if (cardId == "Transform" && (actionId == "ResetTransform" || actionId == "Reset")) {
        std::vector<std::unique_ptr<IEditorCommand>> cmds;
        cmds.push_back(std::make_unique<SchemaPropertyCommand>(*this, std::vector<std::uint64_t>{nodeId}, "Transform", "Position", "0,0,0", ""));
        cmds.push_back(std::make_unique<SchemaPropertyCommand>(*this, std::vector<std::uint64_t>{nodeId}, "Transform", "Rotation", "0,0,0", ""));
        cmds.push_back(std::make_unique<SchemaPropertyCommand>(*this, std::vector<std::uint64_t>{nodeId}, "Transform", "Scale", "1,1,1", ""));
        return txBus_.Commit(std::make_unique<BatchCompositeCommand>("Reset Transform", std::move(cmds)));
    }
    if (actionId == "Remove") {
        return RemoveComponentCard(nodeId, cardId);
    }
    if (actionId == "Reset") {
        const auto* sc = registry_.FindSchema(cardId);
        if (!sc) return false;
        std::vector<std::unique_ptr<IEditorCommand>> cmds;
        for (const auto& f : sc->fields) {
            cmds.push_back(std::make_unique<SchemaPropertyCommand>(
                *this, std::vector<std::uint64_t>{nodeId}, std::string(cardId), f.path, f.defaultValue, ""));
        }
        return !cmds.empty() && txBus_.Commit(std::make_unique<BatchCompositeCommand>(
            "Reset " + std::string(cardId), std::move(cmds)));
    }
    return false;
}

void SchemaDocumentModel::ReplaceAllNodes(std::vector<NodeRecord> nextNodes) {
    ++contentRevision_;
    nodes_ = std::move(nextNodes);
    for (auto& n : nodes_) {
        n.meta.attachedCardIds = n.cardOrder;
        if (n.meta.nodeId >= nextNodeId_) {
            nextNodeId_ = n.meta.nodeId + 1u;
        }
    }
}

std::uint64_t SchemaDocumentModel::SceneRootId() const noexcept {
    for (const auto& n : nodes_) {
        if (n.meta.parentId == 0u && n.meta.uniqueName == SceneRootUniqueName) return n.meta.nodeId;
    }
    return 0u;
}

std::uint64_t SchemaDocumentModel::EnsureSceneRoot() {
    if (const auto id = SceneRootId(); id != 0u) return id;
    for (const auto& n : nodes_) {
        if (n.meta.uniqueName == SceneRootUniqueName) return 0u;
    }
    NodeRecord root{};
    const auto id = nextNodeId_;
    root.meta.nodeId = id;
    root.meta.name = "Scene";
    root.meta.uniqueName = SceneRootUniqueName;
    root.cardOrder = {"Transform"};
    root.meta.attachedCardIds = root.cardOrder;
    root.cardProps["Transform"] = {{"Position", "0,0,0"}, {"Rotation", "0,0,0"}, {"Scale", "1,1,1"}};
    return txBus_.Commit(std::make_unique<CreateNodeIncrementalCommand>(*this, std::move(root))) ? id : 0u;
}

std::uint64_t SchemaDocumentModel::CreateNode(std::string_view name, std::uint64_t parentId) {
    if (parentId != 0u && !NodeExists(parentId)) return 0u;
    NodeRecord nr{};
    nr.meta.nodeId = nextNodeId_++;
    nr.meta.parentId = parentId;
    nr.meta.name = name.empty() ? "Node" : std::string(name);
    nr.cardOrder = {"Transform"};
    nr.meta.attachedCardIds = nr.cardOrder;
    nr.cardProps["Transform"]["Position"] = "0,0,0";
    nr.cardProps["Transform"]["Rotation"] = "0,0,0";
    nr.cardProps["Transform"]["Scale"] = "1,1,1";
    const std::uint64_t createdId = nr.meta.nodeId;
    if (!txBus_.Commit(std::make_unique<CreateNodeIncrementalCommand>(*this, std::move(nr)))) {
        return 0u;
    }
    return createdId;
}

bool SchemaDocumentModel::DeleteNode(std::uint64_t nodeId) {
    if (!NodeExists(nodeId) || nodeId == SceneRootId()) return false;
    std::set<std::uint64_t> toDelete{nodeId};
    bool grew = true;
    while (grew) {
        grew = false;
        for (const auto& n : nodes_) {
            if (toDelete.count(n.meta.parentId) > 0 && toDelete.insert(n.meta.nodeId).second) {
                grew = true;
            }
        }
    }
    std::vector<DeleteSubtreeIncrementalCommand::IndexedRecord> removed;
    for (std::size_t i = 0u; i < nodes_.size(); ++i) {
        if (toDelete.count(nodes_[i].meta.nodeId) > 0u) {
            removed.push_back({i, nodes_[i]});
        }
    }
    return txBus_.Commit(std::make_unique<DeleteSubtreeIncrementalCommand>(*this, std::move(removed)));
}

bool SchemaDocumentModel::IsAncestor(std::uint64_t ancestorId, std::uint64_t childId) const noexcept {
    std::uint64_t cur = childId;
    int guard = 0;
    while (cur != 0u && guard++ < 1024) {
        if (cur == ancestorId) return true;
        const auto* rec = FindConst(cur);
        cur = rec ? rec->meta.parentId : 0u;
    }
    return false;
}

bool SchemaDocumentModel::ReparentNode(std::uint64_t nodeId, std::uint64_t newParentId) {
    const auto sceneRootId = SceneRootId();
    if (nodeId == 0u || nodeId == sceneRootId) return false;
    if (nodeId == newParentId) return false;
    if (newParentId != 0u && (!NodeExists(newParentId) || IsAncestor(nodeId, newParentId))) return false;
    const auto* cur = FindConst(nodeId);
    if (!cur) return false;
    return txBus_.Commit(std::make_unique<ReparentIncrementalCommand>(
        *this, nodeId, cur->meta.parentId, newParentId));
}

bool SchemaDocumentModel::MoveNode(
    std::uint64_t nodeId,
    std::uint64_t newParentId,
    std::uint64_t insertBeforeId,
    std::uint64_t insertAfterId) {
    const auto sceneRootId = SceneRootId();
    if (nodeId == 0u || nodeId == sceneRootId) return false;
    if (nodeId == newParentId) return false;
    if (nodeId == insertBeforeId || nodeId == insertAfterId) return false;
    if (newParentId != 0u && (!NodeExists(newParentId) || IsAncestor(nodeId, newParentId))) return false;
    if (!FindConst(nodeId)) return false;
    return txBus_.Commit(std::make_unique<MoveNodeIncrementalCommand>(
        *this, nodeId, newParentId, insertBeforeId, insertAfterId));
}

bool SchemaDocumentModel::AddComponentCard(std::uint64_t nodeId, std::string_view typeId) {
    const auto* cur = FindConst(nodeId);
    if (!cur || typeId.empty()) return false;
    const std::string key(typeId);
    if (std::find(cur->cardOrder.begin(), cur->cardOrder.end(), key) != cur->cardOrder.end()) return false;
    std::map<std::string, std::string> defaults;
    if (const auto* sc = registry_.FindSchema(key)) {
        for (const auto& f : sc->fields) {
            defaults[f.path] = f.defaultValue;
        }
    }
    return txBus_.Commit(std::make_unique<CardLifecycleIncrementalCommand>(
        *this, nodeId, key, /*isAdd=*/true, std::move(defaults)));
}

bool SchemaDocumentModel::AddScriptCard(std::uint64_t nodeId, std::string_view typeId) {
    const auto* cur = FindConst(nodeId);
    const auto* schema = registry_.FindSchema(typeId);
    if (!cur || !schema || typeId.empty()) return false;
    const std::string key(typeId);
    if (std::find(cur->cardOrder.begin(), cur->cardOrder.end(), key) != cur->cardOrder.end()) return false;
    // No serialized overrides on first attachment: retain the RealScript field initializers.
    return txBus_.Commit(std::make_unique<CardLifecycleIncrementalCommand>(
        *this, nodeId, key, true, std::map<std::string, std::string>{}, true));
}

bool SchemaDocumentModel::RemoveComponentCard(std::uint64_t nodeId, std::string_view typeId) {
    const auto* cur = FindConst(nodeId);
    if (!cur || typeId.empty()) return false;
    if (const auto* sc = registry_.FindSchema(typeId); sc && !sc->removable) return false;
    const std::string key(typeId);
    if (std::find(cur->cardOrder.begin(), cur->cardOrder.end(), key) == cur->cardOrder.end()) return false;
    std::map<std::string, std::string> saved;
    if (const auto it = cur->cardProps.find(key); it != cur->cardProps.end()) {
        saved = it->second;
    }
    std::optional<bool> scriptEnabled;
    if (const auto it = cur->scriptCardEnabled.find(key); it != cur->scriptCardEnabled.end()) scriptEnabled = it->second;
    return txBus_.Commit(std::make_unique<CardLifecycleIncrementalCommand>(
        *this, nodeId, key, /*isAdd=*/false, std::move(saved), scriptEnabled));
}

bool SchemaDocumentModel::SetNodeName(std::uint64_t nodeId, std::string_view newName) {
    if (nodeId == SceneRootId()) return false;
    const auto* cur = FindConst(nodeId);
    if (newName.empty() || !cur) return false;
    SchemaTreeNode next = cur->meta;
    next.name = std::string(newName);
    return txBus_.Commit(std::make_unique<NodeMetaIncrementalCommand>(*this, nodeId, cur->meta, std::move(next), "Rename Node"));
}

bool SchemaDocumentModel::SetNodeActive(std::uint64_t nodeId, bool active) {
    if (nodeId == SceneRootId()) return false;
    const auto* cur = FindConst(nodeId);
    if (!cur) return false;
    SchemaTreeNode next = cur->meta;
    next.active = active;
    return txBus_.Commit(std::make_unique<NodeMetaIncrementalCommand>(*this, nodeId, cur->meta, std::move(next), "Toggle Node Active"));
}

bool SchemaDocumentModel::SetNodeLocked(std::uint64_t nodeId, bool locked) {
    if (nodeId == SceneRootId()) return false;
    const auto* cur = FindConst(nodeId);
    if (!cur) return false;
    SchemaTreeNode next = cur->meta;
    next.locked = locked;
    return txBus_.Commit(std::make_unique<NodeMetaIncrementalCommand>(*this, nodeId, cur->meta, std::move(next), "Toggle Node Lock"));
}

bool SchemaDocumentModel::RewriteAssetPaths(std::string_view oldRelPath, std::string_view newRelPath) {
    const std::string normOld = realscript::text::AssetGuid::normalizeAssetPath(oldRelPath);
    const std::string normNew = realscript::text::AssetGuid::normalizeAssetPath(newRelPath);
    if (normOld.empty() || normNew.empty() || normOld == normNew) return false;
    bool changed = false;
    for (auto& n : nodes_) {
        if (!n.meta.prefabPath.empty() && realscript::text::AssetGuid::normalizeAssetPath(n.meta.prefabPath) == normOld) {
            n.meta.prefabPath = normNew;
            changed = true;
        }
        for (auto& [cid, fmap] : n.cardProps) {
            (void)cid;
            for (auto& [fk, fv] : fmap) {
                (void)fk;
                if (!fv.empty() && realscript::text::AssetGuid::normalizeAssetPath(fv) == normOld) {
                    fv = normNew;
                    changed = true;
                }
            }
        }
    }
    return changed;
}

std::string SchemaDocumentModel::SerializeNodeRecordToText(const NodeRecord& n) {
    std::ostringstream out;
    out << "[entity id=" << n.meta.nodeId << "]\n"
        << "name=\"" << n.meta.name << "\"\n";
    if (!n.meta.uniqueName.empty()) {
        out << "unique_name=\"" << n.meta.uniqueName << "\"\n";
    }
    out << "parent=" << n.meta.parentId << "\n"
        << "active=" << (n.meta.active ? "true" : "false") << "\n"
        << "locked=" << (n.meta.locked ? "true" : "false") << "\n";
    if (n.meta.isPrefabInstance) {
        if (n.meta.prefabGuid.valid()) {
            out << "prefab.guid=" << n.meta.prefabGuid.toString() << "\n";
        }
        out << "prefab.path=\"" << n.meta.prefabPath << "\"\n";
        for (const auto& [ovk, ovv] : n.prefabInlineOverrides) {
            out << "prefab.override." << ovk << "=" << ovv << "\n";
        }
    }
    for (const auto& cid : n.cardOrder) {
        const auto scIt = n.scriptCardEnabled.find(cid);
        if (scIt != n.scriptCardEnabled.end()) {
            out << "script.begin=\"" << cid << "\"," << (scIt->second ? "true" : "false") << "\n";
            if (const auto cit = n.cardProps.find(cid); cit != n.cardProps.end()) {
                for (const auto& [pk, pv] : cit->second) {
                    out << "script.prop." << pk << "=" << pv << "\n";
                }
            }
            continue;
        }
        out << "card.add=\"" << cid << "\"\n";
        if (const auto cit = n.cardProps.find(cid); cit != n.cardProps.end()) {
            for (const auto& [pk, pv] : cit->second) {
                if ((cid == "Tilemap2D" || cid == "TilemapLayer") && (pk == "Cells" || pk == "cells") && pv.rfind("rle64:", 0) == 0) {
                    out << "blob." << cid << ".Cells=\"" << pv << "\"\n";
                } else if (cid == "TilemapLayer" && pk.rfind("Chunk.", 0) == 0) {
                    if (!pv.empty()) out << "chunk.TilemapLayer=\"" << pv << "\"\n";
                } else if (cid == "TilemapLayer" && pk.rfind("NavPoly.", 0) == 0) {
                    if (!pv.empty()) out << "navpoly.TilemapLayer=\"" << pv << "\"\n";
                } else {
                    out << "prop." << cid << "." << pk << "=\"" << pv << "\"\n";
                }
            }
        }
    }
    for (const auto& rawLine : n.passthroughLines) {
        out << rawLine << "\n";
    }
    for (const auto& ov : n.prefabOverriddenKeys) {
        out << "override.key=\"" << ov << "\"\n";
    }
    return out.str();
}

std::string SchemaDocumentModel::SerializeToText() const {
    std::ostringstream out;
    out << "@aero-scene guid=" << guid_.toString() << " version=2 name=\"" << docName_ << "\"\n\n";
    for (const auto& n : nodes_) {
        out << SerializeNodeRecordToText(n) << "\n";
    }
    return out.str();
}

bool SchemaDocumentModel::ParseFromText(std::string_view text, std::string* outError) {
    if (text.empty()) {
        if (outError) *outError = "Empty schema/scene document";
        return false;
    }

    ++contentRevision_;
    std::vector<NodeRecord> parsedNodes;
    NodeRecord* cur = nullptr;
    std::uint64_t maxId = 0u;

    auto unquote = [](std::string_view s) -> std::string {
        while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
        while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
        if (s.size() >= 2u && s.front() == '"' && s.back() == '"') {
            return std::string(s.substr(1u, s.size() - 2u));
        }
        return std::string(s);
    };

    std::istringstream iss{std::string(text)};
    std::string line;
    bool sawHeaderOrEntity = false;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line.front() == '#') continue;

        if (line.rfind("@aero-scene", 0) == 0 || line.rfind("@aero-schema", 0) == 0 || line.rfind("ascene ", 0) == 0) {
            sawHeaderOrEntity = true;
            if (const auto gp = line.find("guid="); gp != std::string::npos) {
                std::string_view gRest = std::string_view(line).substr(gp + 5u);
                if (!gRest.empty() && gRest.front() == '"') gRest.remove_prefix(1);
                if (gRest.size() >= 36u) {
                    if (const auto g = realscript::text::AssetGuid::parse(gRest.substr(0, 36u))) {
                        guid_ = *g;
                    }
                }
            }
            if (const auto np = line.find("name=\""); np != std::string::npos) {
                const auto e = line.find('"', np + 6u);
                if (e != std::string::npos) docName_ = line.substr(np + 6u, e - (np + 6u));
            }
            continue;
        }

        if (line.front() == '[' && line.rfind("[entity", 0) == 0) {
            sawHeaderOrEntity = true;
            NodeRecord nr{};
            nr.cardOrder = {"Transform"};
            nr.cardProps["Transform"]["Position"] = "0,0,0";
            nr.cardProps["Transform"]["Rotation"] = "0,0,0";
            nr.cardProps["Transform"]["Scale"] = "1,1,1";
            const std::size_t closeBr = line.rfind(']');
            const std::string_view hdrInner = (closeBr != std::string::npos && closeBr > 7u)
                ? std::string_view(line).substr(7u, closeBr - 7u)
                : std::string_view(line).substr(7u);
            const std::string idTok = ExtractInlineHeaderAttr(hdrInner, "id");
            if (!idTok.empty()) {
                nr.meta.nodeId = std::strtoull(idTok.c_str(), nullptr, 10);
            }
            if (nr.meta.nodeId == 0u) nr.meta.nodeId = ++maxId;
            maxId = std::max(maxId, nr.meta.nodeId);
            const std::string parentTok = ExtractInlineHeaderAttr(hdrInner, "parent");
            if (!parentTok.empty()) {
                nr.meta.parentId = std::strtoull(parentTok.c_str(), nullptr, 10);
            }
            const std::string nameTok = ExtractInlineHeaderAttr(hdrInner, "name");
            if (!nameTok.empty()) {
                nr.meta.name = nameTok;
            }
            const std::string unameTok = ExtractInlineHeaderAttr(hdrInner, "unique_name");
            if (!unameTok.empty()) {
                nr.meta.uniqueName = unameTok;
            }
            const std::string activeTok = ExtractInlineHeaderAttr(hdrInner, "active");
            if (!activeTok.empty()) {
                nr.meta.active = (activeTok == "true" || activeTok == "1");
            }
            const std::string lockedTok = ExtractInlineHeaderAttr(hdrInner, "locked");
            if (!lockedTok.empty()) {
                nr.meta.locked = (lockedTok == "true" || lockedTok == "1");
            }
            parsedNodes.push_back(std::move(nr));
            cur = &parsedNodes.back();
            continue;
        }

        if (!cur) continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string_view key = std::string_view(line).substr(0, eq);
        const std::string val = unquote(std::string_view(line).substr(eq + 1u));

        auto ensureCard = [&](const std::string& cid) {
            if (std::find(cur->cardOrder.begin(), cur->cardOrder.end(), cid) == cur->cardOrder.end()) {
                cur->cardOrder.push_back(cid);
            }
        };

        if (key == "name") cur->meta.name = val;
        else if (key == "unique_name") cur->meta.uniqueName = val;
        else if (key == "parent") cur->meta.parentId = std::strtoull(val.c_str(), nullptr, 10);
        else if (key == "active") cur->meta.active = (val == "true" || val == "1");
        else if (key == "locked") cur->meta.locked = (val == "true" || val == "1");
        else if (key == "pos" || key == "transform.pos") cur->cardProps["Transform"]["Position"] = val;
        else if (key == "rot" || key == "transform.rot") cur->cardProps["Transform"]["Rotation"] = val;
        else if (key == "scale" || key == "transform.scale") cur->cardProps["Transform"]["Scale"] = val;
        else if (key == "prefab.guid") {
            if (const auto g = realscript::text::AssetGuid::parse(val)) {
                cur->meta.prefabGuid = *g;
            }
        } else if (key == "prefab.path") {
            cur->meta.isPrefabInstance = !val.empty();
            cur->meta.prefabPath = val;
        } else if (key.rfind("prefab.override.", 0) == 0) {
            cur->prefabInlineOverrides[std::string(key.substr(16u))] = std::string(std::string_view(line).substr(eq + 1u));
        } else if (key == "card.add") {
            std::string cid = val;
            if (cid == "SpriteRenderer2D") cid = "Sprite2D";
            else if (cid == "Collider2D" || cid == "BoxCollider2D") cid = "Collision2D";
            else if (cid == "SocketMount") cid = "Socket2D";
            ensureCard(cid);
        } else if (key == "override.key") {
            cur->prefabOverriddenKeys.insert(val);
        } else if (key == "chunk.TilemapLayer") {
            ensureCard("TilemapLayer");
            const std::size_t p1 = val.find('|');
            if (p1 != std::string::npos) {
                const std::string coordStr = val.substr(0u, p1);
                const std::size_t cm = coordStr.find(',');
                if (cm != std::string::npos) {
                    const int cx = std::atoi(coordStr.substr(0u, cm).c_str());
                    const int cy = std::atoi(coordStr.substr(cm + 1u).c_str());
                    cur->cardProps["TilemapLayer"]["Chunk." + std::to_string(cx) + "." + std::to_string(cy)] = val;
                }
            }
        } else if (key == "navpoly.TilemapLayer") {
            ensureCard("TilemapLayer");
            const std::size_t p1 = val.find('|');
            if (p1 != std::string::npos) {
                const std::string coordStr = val.substr(0u, p1);
                const std::size_t cm = coordStr.find(',');
                if (cm != std::string::npos) {
                    const int ptx = std::atoi(coordStr.substr(0u, cm).c_str());
                    const int pty = std::atoi(coordStr.substr(cm + 1u).c_str());
                    cur->cardProps["TilemapLayer"]["NavPoly." + std::to_string(ptx) + "." + std::to_string(pty)] = val;
                }
            }
        } else if (key.rfind("blob.", 0) == 0) {
            const auto rest = key.substr(5u);
            const auto dot = rest.find('.');
            if (dot != std::string_view::npos) {
                const std::string cid(rest.substr(0, dot));
                std::string pk(rest.substr(dot + 1u));
                ensureCard(cid);
                if (cid == "Tilemap2D" || cid == "TilemapGrid" || cid == "TilemapLayer") {
                    pk = CanonicalTilemapPropKey(pk);
                }
                cur->cardProps[cid][pk] = val;
            }
        } else if (key.rfind("prop.", 0) == 0) {
            const auto rest = key.substr(5u);
            const auto dot = rest.find('.');
            if (dot != std::string_view::npos) {
                std::string cid(rest.substr(0, dot));
                if (cid == "BoxCollider2D" || cid == "Collider2D") cid = "Collision2D";
                else if (cid == "BoxCollider3D") cid = "Collider3D";
                else if (cid == "SpriteRenderer2D") cid = "Sprite2D";
                else if (cid == "SocketMount") cid = "Socket2D";
                std::string pk(rest.substr(dot + 1u));
                ensureCard(cid);
                std::string normVal = val;
                if (cid == "MotionScene" && pk == "AssetPath") {
                    pk = "Source";
                } else if (cid == "SequencerPlayer" && pk == "Playing") {
                    pk = "PlayOnStart";
                } else if (cid == "UiDocumentMount" && pk == "Mode") {
                    pk = "WorldSpace";
                    normVal = (val == "WorldSpace3DQuad" || val == "true" || val == "1") ? "true" : "false";
                } else if (cid == "Tilemap2D" || cid == "TilemapGrid" || cid == "TilemapLayer") {
                    if (cid == "Tilemap2D" && pk == "dims") {
                        ApplyTilemapDimsCsv(cur->cardProps[cid], val);
                        continue;
                    }
                    pk = CanonicalTilemapPropKey(pk);
                }
                cur->cardProps[cid][pk] = normVal;
            }
        } else if (key.rfind("mesh3d.", 0) == 0) {
            ensureCard("MeshRenderer3D");
            std::string pk(key.substr(7u));
            std::string normVal = val;
            if (pk == "path") pk = "MeshPath";
            else if (pk == "material") pk = "MaterialPath";
            else if (pk == "primitive") {
                pk = "Primitive";
                if (val == "0") normVal = "Cube";
                else if (val == "1") normVal = "Sphere";
                else if (val == "2") normVal = "Plane";
                else if (val == "3") normVal = "ExternalGltf";
            }
            cur->cardProps["MeshRenderer3D"][pk] = normVal;
        } else if (key.rfind("camera.", 0) == 0) {
            ensureCard("CameraComponent");
            std::string pk(key.substr(7u));
            std::string normVal = val;
            if (pk == "projection") {
                pk = "Projection";
                if (val == "0") normVal = "Perspective3D";
                else if (val == "1") normVal = "Orthographic2D";
            } else if (pk == "primary") pk = "IsPrimary";
            else if (pk == "fov") pk = "FovDegrees";
            else if (pk == "ortho_size") pk = "OrthoHalfHeight";
            else if (pk == "near") pk = "NearPlane";
            else if (pk == "far") pk = "FarPlane";
            cur->cardProps["CameraComponent"][pk] = normVal;
        } else if (key.rfind("light3d.", 0) == 0) {
            ensureCard("DirectionalLight3D");
            cur->cardProps["DirectionalLight3D"][std::string(key.substr(8u))] = val;
        } else if (key.rfind("sprite2d.", 0) == 0) {
            ensureCard("Sprite2D");
            std::string pk(key.substr(9u));
            if (pk == "tex_path" || pk == "texture") pk = "TexturePath";
            else if (pk == "slice" || pk == "slice_name") pk = "SliceName";
            else if (pk == "pixel_snap") pk = "PixelSnap";
            else if (pk == "nine_slice") pk = "NineSliceBorders";
            else if (pk == "uv_rect") pk = "UvRect";
            cur->cardProps["Sprite2D"][pk] = val;
        } else if (key.rfind("tilemap2d.", 0) == 0) {
            ensureCard("Tilemap2D");
            const std::string_view rawPk = key.substr(10u);
            if (rawPk == "layer") {
                cur->passthroughLines.push_back(line);
            } else if (rawPk == "dims") {
                ApplyTilemapDimsCsv(cur->cardProps["Tilemap2D"], val);
            } else {
                cur->cardProps["Tilemap2D"][CanonicalTilemapPropKey(rawPk)] = val;
            }
        } else if (key.rfind("collider2d.", 0) == 0) {
            ensureCard("Collision2D");
            std::string pk(key.substr(11u));
            if (pk == "half_extents" || pk == "extents") pk = "HalfExtents";
            else if (pk == "offset") pk = "Offset";
            else if (pk == "is_trigger" || pk == "trigger") pk = "IsTrigger";
            else if (pk == "layer_mask" || pk == "layer") pk = "LayerMask";
            cur->cardProps["Collision2D"][pk] = val;
        } else if (key.rfind("collider3d.", 0) == 0) {
            ensureCard("Collider3D");
            std::string pk(key.substr(11u));
            if (pk == "shape") pk = "Shape";
            else if (pk == "half_extents") pk = "HalfExtents";
            else if (pk == "offset") pk = "Offset";
            else if (pk == "is_trigger") pk = "IsTrigger";
            else if (pk == "layer_mask") pk = "LayerMask";
            cur->cardProps["Collider3D"][pk] = val;
        } else if (key.rfind("ui.", 0) == 0) {
            ensureCard("UiDocumentMount");
            std::string pk(key.substr(3u));
            std::string normVal = val;
            if (pk == "Mode") {
                pk = "WorldSpace";
                normVal = (val == "WorldSpace3DQuad" || val == "true" || val == "1") ? "true" : "false";
            }
            cur->cardProps["UiDocumentMount"][pk] = normVal;
        } else if (key == "signal.begin" || key.rfind("signal.", 0) == 0) {
            cur->passthroughLines.push_back(line);
        } else if (key.rfind("motion.", 0) == 0) {
            ensureCard("MotionScene");
            std::string pk(key.substr(7u));
            if (pk == "AssetPath") pk = "Source";
            cur->cardProps["MotionScene"][pk] = val;
        } else if (key == "script.begin") {
            std::string_view rawRhs = std::string_view(line).substr(eq + 1u);
            while (!rawRhs.empty() && (rawRhs.front() == ' ' || rawRhs.front() == '\t')) rawRhs.remove_prefix(1);
            while (!rawRhs.empty() && (rawRhs.back() == ' ' || rawRhs.back() == '\t')) rawRhs.remove_suffix(1);
            std::string scType;
            bool scEnabled = true;
            if (!rawRhs.empty() && rawRhs.front() == '"') {
                const std::size_t endQ = rawRhs.find('"', 1u);
                if (endQ != std::string_view::npos) {
                    scType = std::string(rawRhs.substr(1u, endQ - 1u));
                    const std::string_view tail = rawRhs.substr(endQ + 1u);
                    const std::size_t comma = tail.find(',');
                    if (comma != std::string_view::npos) {
                        const std::string enStr = unquote(tail.substr(comma + 1u));
                        scEnabled = (enStr != "false" && enStr != "0");
                    }
                } else {
                    scType = std::string(rawRhs.substr(1u));
                }
            } else {
                const std::size_t comma = rawRhs.find(',');
                scType = unquote(comma != std::string_view::npos ? rawRhs.substr(0u, comma) : rawRhs);
                if (comma != std::string_view::npos) {
                    const std::string enStr = unquote(rawRhs.substr(comma + 1u));
                    scEnabled = (enStr != "false" && enStr != "0");
                }
            }
            scType.erase(std::remove(scType.begin(), scType.end(), '"'), scType.end());
            scType = TrimAsciiToken(scType);
            if (!scType.empty()) {
                ensureCard(scType);
                cur->scriptCardEnabled[scType] = scEnabled;
            }
        } else if (key.rfind("script.prop.", 0) == 0 && !cur->cardOrder.empty()) {
            const std::string& lastCard = cur->cardOrder.back();
            if (cur->scriptCardEnabled.find(lastCard) != cur->scriptCardEnabled.end()) {
                cur->cardProps[lastCard][std::string(key.substr(12u))] = std::string(std::string_view(line).substr(eq + 1u));
            }
        }
    }

    if (!sawHeaderOrEntity) {
        if (outError) *outError = "Unrecognized schema/scene document header";
        return false;
    }

    for (auto& n : parsedNodes) {
        n.meta.attachedCardIds = n.cardOrder;
    }
    nodes_ = std::move(parsedNodes);
    nextNodeId_ = maxId + 1u;
    return true;
}

bool SchemaDocumentModel::LoadFromFile(const std::filesystem::path& path, std::string* outError) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        if (outError) *outError = "Failed to open schema document: " + path.string();
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    if (!ParseFromText(ss.str(), outError)) return false;
    CaptureCollaborationBaseline();
    return true;
}

bool SchemaDocumentModel::SaveToFile(const std::filesystem::path& path, std::string* outError) const {
    std::error_code ec;
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) {
        if (outError) *outError = "Failed to write schema document: " + path.string();
        return false;
    }
    const std::string text = SerializeToText();
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out.good()) return false;
    CaptureCollaborationBaseline();
    return true;
}

bool SchemaDocumentModel::SaveShardedDirectory(const std::filesystem::path& dirPath, std::string* outError) const {
    std::error_code ec;
    const auto entsDir = dirPath / "entities";
    std::filesystem::create_directories(entsDir, ec);

    std::set<std::string> activeShardNames;
    std::ostringstream manifest;
    manifest << "@aero-scene guid=" << guid_.toString()
             << " version=2 sharded=true name=\"" << docName_ << "\"\n";

    for (const auto& n : nodes_) {
        char fname[64];
        std::snprintf(fname, sizeof(fname), "%08llu.aent", static_cast<unsigned long long>(n.meta.nodeId));
        activeShardNames.insert(fname);
        manifest << "shard=\"entities/" << fname << "\"\n";

        const std::string shardContent =
            "@aero-scene guid=" + guid_.toString() + " version=2 name=\"" + docName_ + "\"\n\n" +
            SerializeNodeRecordToText(n);
        const auto shardPath = entsDir / fname;

        // Only rewrite shard on disk when content changed (preserves clean mtime/Git state for untouched entities!)
        bool unchanged = false;
        {
            std::ifstream existing(shardPath, std::ios::binary);
            if (existing.is_open()) {
                std::ostringstream ess;
                ess << existing.rdbuf();
                if (ess.str() == shardContent) {
                    unchanged = true;
                }
            }
        }
        if (!unchanged) {
            std::ofstream out(shardPath, std::ios::binary);
            if (!out.is_open()) {
                if (outError) *outError = "Failed to write entity shard: " + shardPath.string();
                return false;
            }
            out.write(shardContent.data(), static_cast<std::streamsize>(shardContent.size()));
            if (!out.good()) return false;
        }
    }

    // Prune deleted entity shards (and their .lock sidecars unless locked)
    for (const auto& entry : std::filesystem::directory_iterator(entsDir, ec)) {
        if (!entry.is_regular_file()) continue;
        const std::string fn = entry.path().filename().string();
        if (entry.path().extension() == ".aent" && activeShardNames.count(fn) == 0u) {
            std::filesystem::remove(entry.path(), ec);
            std::filesystem::remove(entry.path().string() + ".lock", ec);
        }
    }

    std::ofstream manOut(dirPath / "scene.ascene", std::ios::binary);
    if (!manOut.is_open()) {
        if (outError) *outError = "Failed to write OFPA manifest: " + (dirPath / "scene.ascene").string();
        return false;
    }
    const std::string manStr = manifest.str();
    manOut.write(manStr.data(), static_cast<std::streamsize>(manStr.size()));
    if (!manOut.good()) return false;

    CaptureCollaborationBaseline();
    return true;
}

bool SchemaDocumentModel::LoadShardedDirectory(const std::filesystem::path& dirPath, std::string* outError) {
    std::ifstream manifestIn(dirPath / "scene.ascene", std::ios::binary);
    if (!manifestIn.is_open()) {
        if (outError) *outError = "Failed to open OFPA manifest: " + (dirPath / "scene.ascene").string();
        return false;
    }
    std::ostringstream mss;
    mss << manifestIn.rdbuf();
    const std::string manifestText = mss.str();

    if (manifestText.find("sharded=true") == std::string::npos) {
        return LoadFromFile(dirPath / "scene.ascene", outError);
    }

    std::vector<std::filesystem::path> shardFiles;
    std::set<std::string> seenFilenames;
    realscript::text::AssetGuid parsedGuid = guid_;
    std::string parsedName = docName_;

    std::istringstream iss(manifestText);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("@aero-scene", 0) == 0) {
            if (const auto gp = line.find("guid="); gp != std::string::npos && gp + 41u <= line.size()) {
                if (const auto g = realscript::text::AssetGuid::parse(std::string_view(line).substr(gp + 5u, 36u))) {
                    parsedGuid = *g;
                }
            }
            if (const auto np = line.find("name=\""); np != std::string::npos) {
                const auto endQ = line.find('"', np + 6u);
                if (endQ != std::string::npos) {
                    parsedName = line.substr(np + 6u, endQ - (np + 6u));
                }
            }
        } else if (line.rfind("shard=", 0) == 0) {
            std::string rel = line.substr(6u);
            if (rel.size() >= 2u && rel.front() == '"' && rel.back() == '"') {
                rel = rel.substr(1u, rel.size() - 2u);
            }
            const auto sp = dirPath / rel;
            std::error_code ec;
            if (std::filesystem::exists(sp, ec)) {
                shardFiles.push_back(sp);
                seenFilenames.insert(sp.filename().string());
            }
        }
    }

    // Auto-discover any newly added teammate .aent files in entities/ not yet listed in scene.ascene!
    std::error_code ec;
    const auto entsDir = dirPath / "entities";
    if (std::filesystem::exists(entsDir, ec)) {
        std::vector<std::filesystem::path> extraShards;
        for (const auto& entry : std::filesystem::directory_iterator(entsDir, ec)) {
            if (!entry.is_regular_file()) continue;
            if (entry.path().extension() == ".aent") {
                const std::string fn = entry.path().filename().string();
                if (seenFilenames.insert(fn).second) {
                    extraShards.push_back(entry.path());
                }
            }
        }
        std::sort(extraShards.begin(), extraShards.end());
        for (auto& p : extraShards) shardFiles.push_back(std::move(p));
    }

    std::ostringstream combined;
    combined << "@aero-scene guid=" << parsedGuid.toString() << " version=2 name=\"" << parsedName << "\"\n\n";
    shardLockOwners_.clear();

    for (const auto& sp : shardFiles) {
        std::ifstream sin(sp, std::ios::binary);
        if (!sin.is_open()) continue;
        std::string sline;
        while (std::getline(sin, sline)) {
            if (!sline.empty() && sline.back() == '\r') sline.pop_back();
            if (sline.rfind("@aero-scene", 0) == 0 || sline.rfind("@aero-schema", 0) == 0) continue;
            combined << sline << "\n";
        }
        combined << "\n";

        // Load optional .aent.lock sidecar
        const std::filesystem::path lockPath(sp.string() + ".lock");
        if (std::filesystem::exists(lockPath, ec)) {
            std::ifstream lin(lockPath, std::ios::binary);
            std::string ownerLine;
            if (std::getline(lin, ownerLine)) {
                if (!ownerLine.empty() && ownerLine.back() == '\r') ownerLine.pop_back();
                if (ownerLine.rfind("owner=", 0) == 0) ownerLine = ownerLine.substr(6u);
                const std::string stem = sp.stem().string();
                const std::uint64_t nid = std::strtoull(stem.c_str(), nullptr, 10);
                if (nid != 0u && !ownerLine.empty()) {
                    shardLockOwners_[nid] = ownerLine;
                }
            }
        }
    }

    if (!ParseFromText(combined.str(), outError)) return false;
    guid_ = parsedGuid;
    docName_ = parsedName;
    CaptureCollaborationBaseline();
    return true;
}

void SchemaDocumentModel::CaptureCollaborationBaseline() const {
    baselineSnapshotText_ = SerializeToText();
    baselineNodeTexts_.clear();
    for (const auto& n : nodes_) {
        baselineNodeTexts_[n.meta.nodeId] = SerializeNodeRecordToText(n);
    }
}

bool SchemaDocumentModel::IsNodeModifiedSinceBaseline(std::uint64_t nodeId) const {
    const NodeRecord* cur = FindConst(nodeId);
    if (!cur) return false;
    if (baselineNodeTexts_.empty()) return false;
    const auto it = baselineNodeTexts_.find(nodeId);
    if (it == baselineNodeTexts_.end()) return true; // Newly added since baseline!
    return it->second != SerializeNodeRecordToText(*cur);
}

void SchemaDocumentModel::SetShardLockOwner(
    std::uint64_t nodeId,
    std::string owner,
    const std::filesystem::path& ofpaDir) {
    if (nodeId == 0u) return;
    if (owner.empty()) {
        shardLockOwners_.erase(nodeId);
    } else {
        shardLockOwners_[nodeId] = owner;
    }
    if (!ofpaDir.empty()) {
        std::error_code ec;
        const auto entsDir = ofpaDir / "entities";
        std::filesystem::create_directories(entsDir, ec);
        char fname[64];
        std::snprintf(fname, sizeof(fname), "%08llu.aent.lock", static_cast<unsigned long long>(nodeId));
        const auto lockPath = entsDir / fname;
        if (owner.empty()) {
            std::filesystem::remove(lockPath, ec);
        } else {
            std::ofstream out(lockPath, std::ios::binary);
            if (out.is_open()) {
                out << "owner=" << owner << "\n";
            }
        }
    }
}

std::string SchemaDocumentModel::GetShardLockOwner(std::uint64_t nodeId) const {
    const auto it = shardLockOwners_.find(nodeId);
    return it != shardLockOwners_.end() ? it->second : std::string{};
}

namespace {

std::map<std::string, std::string> FlattenNodeKeyValues(const SchemaDocumentModel::NodeRecord& n) {
    std::map<std::string, std::string> kv;
    kv["Meta.Name"] = n.meta.name;
    kv["Meta.UniqueName"] = n.meta.uniqueName;
    kv["Meta.ParentId"] = std::to_string(n.meta.parentId);
    kv["Meta.Active"] = n.meta.active ? "true" : "false";
    kv["Meta.Locked"] = n.meta.locked ? "true" : "false";
    for (const auto& cid : n.cardOrder) {
        kv["Card." + cid] = "present";
        if (const auto scIt = n.scriptCardEnabled.find(cid); scIt != n.scriptCardEnabled.end()) {
            kv["ScriptEnabled." + cid] = scIt->second ? "true" : "false";
        }
        if (const auto cit = n.cardProps.find(cid); cit != n.cardProps.end()) {
            for (const auto& [pk, pv] : cit->second) {
                kv[cid + "." + pk] = pv;
            }
        }
    }
    return kv;
}

} // namespace

std::vector<EntityDiffEntry> SchemaDocumentModel::ComputeDiffAgainst(const SchemaDocumentModel& baselineDoc) const {
    std::vector<EntityDiffEntry> out;
    std::unordered_map<std::uint64_t, const NodeRecord*> baseById;
    std::unordered_map<std::uint64_t, const NodeRecord*> curById;
    for (const auto& n : baselineDoc.nodes_) baseById[n.meta.nodeId] = &n;
    for (const auto& n : nodes_) curById[n.meta.nodeId] = &n;

    for (const auto& n : nodes_) {
        const auto bit = baseById.find(n.meta.nodeId);
        if (bit == baseById.end()) {
            EntityDiffEntry e{};
            e.nodeId = n.meta.nodeId;
            e.entityName = n.meta.name;
            e.kind = EntityDiffKind::Added;
            out.push_back(std::move(e));
            continue;
        }
        const auto baseKv = FlattenNodeKeyValues(*bit->second);
        const auto curKv = FlattenNodeKeyValues(n);
        if (baseKv == curKv) continue;

        EntityDiffEntry e{};
        e.nodeId = n.meta.nodeId;
        e.entityName = n.meta.name;
        e.kind = EntityDiffKind::Modified;
        for (const auto& [k, cv] : curKv) {
            const auto oit = baseKv.find(k);
            if (oit == baseKv.end()) {
                e.propertyChanges.push_back(EntityPropertyChange{k, "<none>", cv});
            } else if (oit->second != cv) {
                e.propertyChanges.push_back(EntityPropertyChange{k, oit->second, cv});
            }
        }
        for (const auto& [k, ov] : baseKv) {
            if (curKv.find(k) == curKv.end()) {
                e.propertyChanges.push_back(EntityPropertyChange{k, ov, "<removed>"});
            }
        }
        if (!e.propertyChanges.empty()) {
            out.push_back(std::move(e));
        }
    }

    for (const auto& bn : baselineDoc.nodes_) {
        if (curById.find(bn.meta.nodeId) == curById.end()) {
            EntityDiffEntry e{};
            e.nodeId = bn.meta.nodeId;
            e.entityName = bn.meta.name;
            e.kind = EntityDiffKind::Removed;
            out.push_back(std::move(e));
        }
    }
    return out;
}

std::vector<EntityDiffEntry> SchemaDocumentModel::ComputeDiffAgainstBaseline() const {
    if (baselineSnapshotText_.empty()) return {};
    EditorTransactionBus dummyBus;
    SchemaDocumentModel baseDoc(dummyBus, registry_);
    if (!baseDoc.ParseFromText(baselineSnapshotText_, nullptr)) return {};
    return ComputeDiffAgainst(baseDoc);
}

std::string SchemaDocumentModel::FormatDiffSummaryText(const std::vector<EntityDiffEntry>& diffs) {
    if (diffs.empty()) return "Scene matches baseline (0 entity changes).";
    std::ostringstream oss;
    oss << diffs.size() << " entity change(s): ";
    for (std::size_t i = 0u; i < diffs.size(); ++i) {
        if (i > 0u) oss << " | ";
        const auto& d = diffs[i];
        if (d.kind == EntityDiffKind::Added) {
            oss << "+ " << d.entityName << " (#" << d.nodeId << ")";
        } else if (d.kind == EntityDiffKind::Removed) {
            oss << "- " << d.entityName << " (#" << d.nodeId << ")";
        } else {
            oss << "~ " << d.entityName << " (#" << d.nodeId << ": ";
            for (std::size_t k = 0u; k < d.propertyChanges.size() && k < 3u; ++k) {
                if (k > 0u) oss << ", ";
                const auto& pc = d.propertyChanges[k];
                oss << pc.path << " " << pc.oldValue << "->" << pc.newValue;
            }
            if (d.propertyChanges.size() > 3u) {
                oss << " +" << (d.propertyChanges.size() - 3u) << " more";
            }
            oss << ")";
        }
    }
    return oss.str();
}

bool SchemaDocumentModel::ThreeWayMerge(
    const SchemaDocumentModel& baseDoc,
    const SchemaDocumentModel& ourDoc,
    const SchemaDocumentModel& theirDoc,
    SchemaDocumentModel& outMergedDoc,
    std::vector<SceneMergeConflict>& outConflicts) {
    outConflicts.clear();
    outMergedDoc.ParseFromText(ourDoc.SerializeToText(), nullptr);

    std::unordered_map<std::uint64_t, const NodeRecord*> baseById;
    std::unordered_map<std::uint64_t, const NodeRecord*> ourById;
    std::unordered_map<std::uint64_t, const NodeRecord*> theirById;
    for (const auto& n : baseDoc.nodes_) baseById[n.meta.nodeId] = &n;
    for (const auto& n : ourDoc.nodes_) ourById[n.meta.nodeId] = &n;
    for (const auto& n : theirDoc.nodes_) theirById[n.meta.nodeId] = &n;

    // 1. Entities deleted in theirs (and untouched in ours) -> remove; modified in ours -> conflict
    for (const auto& bn : baseDoc.nodes_) {
        const std::uint64_t id = bn.meta.nodeId;
        const bool inOurs = ourById.count(id) > 0u;
        const bool inTheirs = theirById.count(id) > 0u;
        if (inOurs && !inTheirs) {
            if (SerializeNodeRecordToText(*ourById[id]) == SerializeNodeRecordToText(bn)) {
                auto& mn = outMergedDoc.NodesMutable();
                mn.erase(std::remove_if(mn.begin(), mn.end(), [id](const NodeRecord& r) { return r.meta.nodeId == id; }), mn.end());
            } else {
                outConflicts.push_back(SceneMergeConflict{id, bn.meta.name, "<EntityDeleted>", "present", "modified", "deleted"});
            }
        }
    }

    // 2. Entities added in theirs (not in base) -> append or check ID collision
    for (const auto& tn : theirDoc.nodes_) {
        const std::uint64_t id = tn.meta.nodeId;
        if (baseById.count(id) == 0u) {
            if (ourById.count(id) == 0u) {
                outMergedDoc.NodesMutable().push_back(tn);
                outMergedDoc.BumpNextNodeId(id + 1u);
            } else if (SerializeNodeRecordToText(*ourById[id]) != SerializeNodeRecordToText(tn)) {
                outConflicts.push_back(SceneMergeConflict{id, tn.meta.name, "<EntityIdCollision>", "<none>", ourById[id]->meta.name, tn.meta.name});
            }
            continue;
        }

        // 3. Entities present in base, ours, and theirs -> property-level 3-way merge!
        if (ourById.count(id) == 0u) {
            if (SerializeNodeRecordToText(tn) != SerializeNodeRecordToText(*baseById[id])) {
                outConflicts.push_back(SceneMergeConflict{id, tn.meta.name, "<EntityDeleted>", "present", "deleted", "modified"});
            }
            continue;
        }

        const NodeRecord& bRec = *baseById[id];
        const NodeRecord& oRec = *ourById[id];
        NodeRecord* mRec = outMergedDoc.FindMutable(id);
        if (!mRec) continue;

        auto mergeScalar = [&](const char* pathLabel, const std::string& bVal, const std::string& oVal, const std::string& tVal, auto&& applyFn) {
            if (tVal == bVal || tVal == oVal) return;
            if (oVal == bVal) {
                applyFn(tVal);
            } else {
                outConflicts.push_back(SceneMergeConflict{id, oRec.meta.name, pathLabel, bVal, oVal, tVal});
            }
        };

        mergeScalar("Meta.Name", bRec.meta.name, oRec.meta.name, tn.meta.name, [&](const std::string& v) { mRec->meta.name = v; });
        mergeScalar("Meta.ParentId", std::to_string(bRec.meta.parentId), std::to_string(oRec.meta.parentId), std::to_string(tn.meta.parentId),
            [&](const std::string& v) { mRec->meta.parentId = std::strtoull(v.c_str(), nullptr, 10); });
        mergeScalar("Meta.Active", bRec.meta.active ? "true" : "false", oRec.meta.active ? "true" : "false", tn.meta.active ? "true" : "false",
            [&](const std::string& v) { mRec->meta.active = (v == "true"); });

        // Merge newly added cards & properties from theirs
        for (const auto& cid : tn.cardOrder) {
            const bool inBaseCard = std::find(bRec.cardOrder.begin(), bRec.cardOrder.end(), cid) != bRec.cardOrder.end();
            const bool inOurCard = std::find(oRec.cardOrder.begin(), oRec.cardOrder.end(), cid) != oRec.cardOrder.end();
            if (!inBaseCard && !inOurCard) {
                mRec->cardOrder.push_back(cid);
                mRec->meta.attachedCardIds.push_back(cid);
                if (const auto tProps = tn.cardProps.find(cid); tProps != tn.cardProps.end()) {
                    mRec->cardProps[cid] = tProps->second;
                }
                if (const auto tSc = tn.scriptCardEnabled.find(cid); tSc != tn.scriptCardEnabled.end()) {
                    mRec->scriptCardEnabled[cid] = tSc->second;
                }
                continue;
            }
            if (!inOurCard) continue;

            const auto tCardIt = tn.cardProps.find(cid);
            if (tCardIt == tn.cardProps.end()) continue;
            const auto bCardIt = bRec.cardProps.find(cid);
            const auto oCardIt = oRec.cardProps.find(cid);
            for (const auto& [pk, tVal] : tCardIt->second) {
                const std::string bVal = (bCardIt != bRec.cardProps.end() && bCardIt->second.count(pk)) ? bCardIt->second.at(pk) : std::string{};
                const std::string oVal = (oCardIt != oRec.cardProps.end() && oCardIt->second.count(pk)) ? oCardIt->second.at(pk) : std::string{};
                if (tVal == bVal || tVal == oVal) continue;
                if (oVal == bVal) {
                    mRec->cardProps[cid][pk] = tVal;
                } else {
                    outConflicts.push_back(SceneMergeConflict{id, oRec.meta.name, cid + "." + pk, bVal, oVal, tVal});
                }
            }
        }
    }

    return outConflicts.empty();
}

} // namespace aero_studio::bridge
