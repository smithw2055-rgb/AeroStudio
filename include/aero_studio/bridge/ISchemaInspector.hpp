#pragma once

#include "aero_studio/core/EditorTransactionBus.hpp"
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
#include <vector>

namespace aero_studio::bridge {

enum class FieldKind : std::uint8_t {
    Bool = 0,
    Int = 1,
    Float = 2,
    String = 3,
    Enum = 4,
    Vector2 = 5,
    Vector3 = 6,
    Color = 7,
    ColorHDR = 8,
    AssetRef = 9,
    EntityRef = 10,
    ReadOnlyText = 11,
};

struct CardActionSchema {
    std::string id;
    std::string label;
};

struct PropertyFieldSchema {
    std::string path;
    std::string label;
    FieldKind kind = FieldKind::String;
    std::uint16_t byteOffset = 0u;
    std::uint16_t byteSize = 0u;
    std::string currentValue;
    std::string defaultValue;
    double minVal = -1e9;
    double maxVal = 1e9;
    double step = 0.1;
    std::string unit;
    std::string visibleWhen; // e.g. "Projection==Perspective3D"
    std::vector<std::string> enumOptions;
    std::string assetFilterExt;
    bool isMixed = false;
    bool isPrefabOverride = false;
};

struct PropertyCardSchema {
    std::string cardId;
    std::string title;
    std::string category;
    std::string iconKey;
    bool removable = true;
    std::string customEditorXamlPath; // Tier-2 custom XAML inspector card
    std::string previewChannelUri;    // Tier-3 embedded sub-viewport URI
    std::vector<PropertyFieldSchema> fields;
    std::vector<CardActionSchema> actions;
};

struct ComponentTypeSchema {
    std::string typeId;
    std::uint32_t typeHash = 0u;
    std::string displayName;
    std::string category = "General";
    std::string iconKey = "component";
    bool removable = true;
    std::vector<PropertyFieldSchema> fields;
    std::vector<CardActionSchema> actions;
};

struct SchemaTreeNode {
    std::uint64_t nodeId = 0;
    std::uint64_t parentId = 0;
    std::string name;
    std::string uniqueName;
    std::string primaryType = "Node";
    std::string iconKey = "node";
    bool active = true;
    bool locked = false;
    bool isPrefabInstance = false;
    realscript::text::AssetGuid prefabGuid{};
    std::string prefabPath;
    std::vector<std::string> attachedCardIds;
};

enum class EntityDiffKind : std::uint8_t {
    Added = 0,
    Removed = 1,
    Modified = 2,
};

struct EntityPropertyChange {
    std::string path;
    std::string oldValue;
    std::string newValue;
};

struct EntityDiffEntry {
    std::uint64_t nodeId = 0u;
    std::string entityName;
    EntityDiffKind kind = EntityDiffKind::Modified;
    std::vector<EntityPropertyChange> propertyChanges;
};

struct SceneMergeConflict {
    std::uint64_t nodeId = 0u;
    std::string entityName;
    std::string propertyPath;
    std::string baseValue;
    std::string ourValue;
    std::string theirValue;
};

// Tier-1 Declarative Component & ViewModel Schema Registry (JSON registration protocol).
class ComponentSchemaRegistry {
public:
    ComponentSchemaRegistry();

    void RegisterDefaults();
    void RegisterSchema(ComponentTypeSchema schema);
    std::size_t RegisterSchemasFromJson(std::string_view jsonText, std::string* outError = nullptr);
    void Clear();

    [[nodiscard]] const ComponentTypeSchema* FindSchema(std::string_view typeId) const noexcept;
    [[nodiscard]] std::vector<ComponentTypeSchema> AllSchemas() const;
    [[nodiscard]] std::string ExportToJson() const;

    [[nodiscard]] static bool EvaluateVisibleWhen(
        std::string_view conditionExpr,
        const std::map<std::string, std::string>& cardValues);

private:
    std::unordered_map<std::string, ComponentTypeSchema> byTypeId_;
    std::vector<std::string> order_;
};

class ISchemaDocumentHost {
public:
    virtual ~ISchemaDocumentHost() = default;

    [[nodiscard]] virtual std::string_view GetDocumentKind() const noexcept = 0;
    [[nodiscard]] virtual std::string GetDocumentName() const = 0;
    virtual void EnumerateTreeNodes(std::vector<SchemaTreeNode>& outNodes) const = 0;
    [[nodiscard]] virtual bool GetNodePropertySchema(
        std::uint64_t nodeId,
        std::vector<PropertyCardSchema>& outCards) const = 0;
    [[nodiscard]] virtual bool GetMultiNodePropertySchema(
        const std::vector<std::uint64_t>& nodeIds,
        std::vector<PropertyCardSchema>& outCards) const = 0;

    virtual bool ApplyPropertyMutation(
        std::uint64_t nodeId,
        std::string_view cardId,
        std::string_view propPath,
        std::string_view value,
        std::string_view mergeKey = {}) = 0;
    virtual bool ExecuteCardAction(
        std::uint64_t nodeId,
        std::string_view cardId,
        std::string_view actionId) = 0;

    virtual std::uint64_t CreateNode(std::string_view name, std::uint64_t parentId = 0) = 0;
    virtual bool DeleteNode(std::uint64_t nodeId) = 0;
    virtual bool ReparentNode(std::uint64_t nodeId, std::uint64_t newParentId) = 0;
    virtual bool AddComponentCard(std::uint64_t nodeId, std::string_view typeId) = 0;
    virtual bool RemoveComponentCard(std::uint64_t nodeId, std::string_view typeId) = 0;

    [[nodiscard]] virtual std::string SerializeToText() const = 0;
    virtual bool ParseFromText(std::string_view text, std::string* outError = nullptr) = 0;
};

// Master in-process Schema Document DOM (owns hierarchy, ViewModel sample data, .ascene / .casset nodes,
// Prefab overrides, and Undo/Redo commands via EditorTransactionBus, with optional live slave-world patch hook).
class SchemaDocumentModel final : public ISchemaDocumentHost {
public:
    using LivePatchHook = std::function<void(std::uint64_t nodeId, std::string_view fullPath, std::string_view value)>;
    using CardActionHook = std::function<bool(std::uint64_t nodeId, std::string_view cardId, std::string_view actionId)>;

    SchemaDocumentModel(EditorTransactionBus& txBus, ComponentSchemaRegistry& registry);

    void SetLivePatchHook(LivePatchHook hook) { livePatchHook_ = std::move(hook); }
    using PreviewProperties = std::map<std::uint64_t, std::map<std::string, std::string, std::less<>>>;
    const PreviewProperties* SetRenderPreviewProperties(const PreviewProperties* properties) noexcept {
        const auto* previous = renderPreviewProperties_;
        renderPreviewProperties_ = properties;
        return previous;
    }
    void SendPreviewProperty(std::uint64_t nodeId, std::string_view fullPath, std::string_view value) const {
        if (livePatchHook_) livePatchHook_(nodeId, fullPath, value);
    }
    void SetCardActionHook(CardActionHook hook) { cardActionHook_ = std::move(hook); }
    [[nodiscard]] ComponentSchemaRegistry& Registry() noexcept { return registry_; }
    [[nodiscard]] const ComponentSchemaRegistry& Registry() const noexcept { return registry_; }

    void SetDocumentKind(std::string kind) { docKind_ = std::move(kind); }
    void SetDocumentName(std::string name) { docName_ = std::move(name); ++contentRevision_; }
    void SetDocumentGuid(realscript::text::AssetGuid guid) noexcept { guid_ = guid; ++contentRevision_; }
    [[nodiscard]] realscript::text::AssetGuid Guid() const noexcept { return guid_; }

    [[nodiscard]] std::string_view GetDocumentKind() const noexcept override { return docKind_; }
    [[nodiscard]] std::string GetDocumentName() const override { return docName_; }
    void EnumerateTreeNodes(std::vector<SchemaTreeNode>& outNodes) const override;
    [[nodiscard]] bool GetNodePropertySchema(
        std::uint64_t nodeId,
        std::vector<PropertyCardSchema>& outCards) const override;
    [[nodiscard]] bool GetMultiNodePropertySchema(
        const std::vector<std::uint64_t>& nodeIds,
        std::vector<PropertyCardSchema>& outCards) const override;

    bool ApplyPropertyMutation(
        std::uint64_t nodeId,
        std::string_view cardId,
        std::string_view propPath,
        std::string_view value,
        std::string_view mergeKey = {}) override;
    bool ApplyMultiPropertyMutation(
        const std::vector<std::uint64_t>& nodeIds,
        std::string_view cardId,
        std::string_view propPath,
        std::string_view value,
        std::string_view mergeKey = {});
    bool ExecuteCardAction(
        std::uint64_t nodeId,
        std::string_view cardId,
        std::string_view actionId) override;

    std::uint64_t CreateNode(std::string_view name, std::uint64_t parentId = 0) override;
    static constexpr std::string_view SceneRootUniqueName = "__aero_scene_root";
    [[nodiscard]] std::uint64_t SceneRootId() const noexcept;
    std::uint64_t EnsureSceneRoot();
    bool AddScriptCard(std::uint64_t nodeId, std::string_view typeId);
    bool DeleteNode(std::uint64_t nodeId) override;
    bool ReparentNode(std::uint64_t nodeId, std::uint64_t newParentId) override;
    bool MoveNode(
        std::uint64_t nodeId,
        std::uint64_t newParentId,
        std::uint64_t insertBeforeId = 0u,
        std::uint64_t insertAfterId = 0u);
    bool AddComponentCard(std::uint64_t nodeId, std::string_view typeId) override;
    bool RemoveComponentCard(std::uint64_t nodeId, std::string_view typeId) override;

    bool SetNodeName(std::uint64_t nodeId, std::string_view newName);
    bool SetNodeActive(std::uint64_t nodeId, bool active);
    bool SetNodeLocked(std::uint64_t nodeId, bool locked);
    [[nodiscard]] bool NodeExists(std::uint64_t nodeId) const noexcept;
    [[nodiscard]] const SchemaTreeNode* FindTreeNode(std::uint64_t nodeId) const noexcept;
    [[nodiscard]] std::uint64_t FindNodeByName(std::string_view name) const noexcept;
    [[nodiscard]] std::size_t NodeCount() const noexcept { return nodes_.size(); }
    [[nodiscard]] std::string GetPropertyValue(
        std::uint64_t nodeId,
        std::string_view cardId,
        std::string_view propPath) const;
    bool SetPropertyDirectWithoutUndo(
        std::uint64_t nodeId,
        std::string_view cardId,
        std::string_view propPath,
        std::string_view value);
    bool RewriteAssetPaths(std::string_view oldRelPath, std::string_view newRelPath);

    bool LoadFromFile(const std::filesystem::path& path, std::string* outError = nullptr);
    bool SaveToFile(const std::filesystem::path& path, std::string* outError = nullptr) const;
    bool SaveShardedDirectory(const std::filesystem::path& dirPath, std::string* outError = nullptr) const;
    bool LoadShardedDirectory(const std::filesystem::path& dirPath, std::string* outError = nullptr);

    // M4.4 Text-OFPA Collaboration, Per-Entity Baseline Tracking, Structured Diff & 3-Way Merge
    void CaptureCollaborationBaseline() const;
    [[nodiscard]] bool IsNodeModifiedSinceBaseline(std::uint64_t nodeId) const;
    void SetShardLockOwner(std::uint64_t nodeId, std::string owner, const std::filesystem::path& ofpaDir = {});
    [[nodiscard]] std::string GetShardLockOwner(std::uint64_t nodeId) const;
    [[nodiscard]] std::vector<EntityDiffEntry> ComputeDiffAgainst(const SchemaDocumentModel& baselineDoc) const;
    [[nodiscard]] std::vector<EntityDiffEntry> ComputeDiffAgainstBaseline() const;
    [[nodiscard]] static std::string FormatDiffSummaryText(const std::vector<EntityDiffEntry>& diffs);
    static bool ThreeWayMerge(
        const SchemaDocumentModel& baseDoc,
        const SchemaDocumentModel& ourDoc,
        const SchemaDocumentModel& theirDoc,
        SchemaDocumentModel& outMergedDoc,
        std::vector<SceneMergeConflict>& outConflicts);

    [[nodiscard]] std::string SerializeToText() const override;
    bool ParseFromText(std::string_view text, std::string* outError = nullptr) override;

    struct NodeRecord {
        SchemaTreeNode meta{};
        std::vector<std::string> cardOrder;
        std::map<std::string, std::map<std::string, std::string>> cardProps;
        std::set<std::string> prefabOverriddenKeys; // "<cardId>/<propPath>"
        std::map<std::string, std::string> prefabInlineOverrides;
        std::map<std::string, bool> scriptCardEnabled;
        std::vector<std::string> passthroughLines;
    };

    [[nodiscard]] const std::vector<NodeRecord>& Nodes() const noexcept { return nodes_; }
    [[nodiscard]] std::vector<NodeRecord>& NodesMutable() noexcept { ++contentRevision_; return nodes_; }
    // Authored content invalidation; renderer-only preview overrides do not participate.
    [[nodiscard]] std::uint64_t ContentRevision() const noexcept { return contentRevision_; }
    void ReplaceAllNodes(std::vector<NodeRecord> nextNodes);
    void BumpNextNodeId(std::uint64_t candidateNextId) noexcept {
        if (candidateNextId > nextNodeId_) nextNodeId_ = candidateNextId;
    }

private:
    [[nodiscard]] NodeRecord* FindMutable(std::uint64_t nodeId) noexcept;
    [[nodiscard]] const NodeRecord* FindConst(std::uint64_t nodeId) const noexcept;
    [[nodiscard]] bool IsAncestor(std::uint64_t ancestorId, std::uint64_t childId) const noexcept;
    [[nodiscard]] static std::string SerializeNodeRecordToText(const NodeRecord& n);

    EditorTransactionBus& txBus_;
    ComponentSchemaRegistry& registry_;
    LivePatchHook livePatchHook_;
    const PreviewProperties* renderPreviewProperties_ = nullptr;
    CardActionHook cardActionHook_;

    realscript::text::AssetGuid guid_{};
    std::string docKind_ = "AeroSchemaDOM";
    std::string docName_ = "MainStage";
    std::uint64_t nextNodeId_ = 1u;
    std::uint64_t contentRevision_ = 0u;
    std::vector<NodeRecord> nodes_;
    mutable std::string baselineSnapshotText_;
    mutable std::unordered_map<std::uint64_t, std::string> baselineNodeTexts_;
    std::unordered_map<std::uint64_t, std::string> shardLockOwners_;
};

} // namespace aero_studio::bridge
