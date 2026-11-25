#pragma once

#include "aero_engine/world/SceneDocument.hpp"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio {

// Deterministic multi-entity selection set with primary focus, toggle, and range selection.
class SelectionSet {
public:
    void SelectSingle(std::uint64_t entityId);
    void Add(std::uint64_t entityId);
    bool Remove(std::uint64_t entityId);
    bool Toggle(std::uint64_t entityId);
    void SelectRange(
        std::uint64_t anchorId,
        std::uint64_t targetId,
        const std::vector<std::uint64_t>& visibleOrder,
        bool additive = false);
    void SetPrimary(std::uint64_t entityId);
    void Clear() noexcept;

    [[nodiscard]] std::uint64_t Primary() const noexcept { return primaryId_; }
    [[nodiscard]] bool Contains(std::uint64_t entityId) const noexcept;
    [[nodiscard]] bool Empty() const noexcept { return selectedIds_.empty(); }
    [[nodiscard]] std::size_t Count() const noexcept { return selectedIds_.size(); }

    // Deterministic iteration in selection order, plus sorted ascending view
    [[nodiscard]] const std::vector<std::uint64_t>& Ids() const noexcept { return selectedIds_; }
    [[nodiscard]] std::vector<std::uint64_t> SortedIds() const;

    [[nodiscard]] std::vector<std::uint64_t>::const_iterator begin() const noexcept { return selectedIds_.begin(); }
    [[nodiscard]] std::vector<std::uint64_t>::const_iterator end() const noexcept { return selectedIds_.end(); }

private:
    std::vector<std::uint64_t> selectedIds_;
    std::uint64_t primaryId_ = 0;
};

class IEditorCommand {
public:
    virtual ~IEditorCommand() = default;
    virtual bool Execute() = 0;
    virtual void Undo() = 0;
    [[nodiscard]] virtual std::string Description() const = 0;
    [[nodiscard]] virtual std::string MergeKey() const { return {}; }
    virtual bool TryMergeWith(const IEditorCommand& newerCmd) {
        (void)newerCmd;
        return false;
    }
};

class SetScenePropertyCommand final : public IEditorCommand {
public:
    SetScenePropertyCommand(
        aero_engine::SceneDocument& doc,
        std::uint64_t entityId,
        std::uint64_t prefabSubEntityId,
        std::string componentPropPath,
        aero_engine::ScenePropertyValue newValue,
        std::string mergeKey = {});

    bool Execute() override;
    void Undo() override;
    [[nodiscard]] std::string Description() const override;
    [[nodiscard]] std::string MergeKey() const override { return mergeKey_; }
    bool TryMergeWith(const IEditorCommand& newerCmd) override;

private:
    aero_engine::SceneDocument& doc_;
    std::uint64_t entityId_ = 0;
    std::uint64_t prefabSubEntityId_ = 0;
    std::string path_;
    aero_engine::ScenePropertyValue oldValue_{};
    aero_engine::ScenePropertyValue newValue_{};
    bool hadPrevOverride_ = false;
    bool capturedOld_ = false;
    std::string mergeKey_;
};

class CreateEntityCommand final : public IEditorCommand {
public:
    CreateEntityCommand(
        aero_engine::SceneDocument& doc,
        std::string name,
        std::uint64_t parentId = 0,
        std::optional<aero_engine::EntityRecord> templateRecord = std::nullopt);

    bool Execute() override;
    void Undo() override;
    [[nodiscard]] std::string Description() const override { return "Create Entity " + name_; }
    [[nodiscard]] std::uint64_t CreatedEntityId() const noexcept { return createdId_; }

private:
    aero_engine::SceneDocument& doc_;
    std::string name_;
    std::uint64_t parentId_ = 0;
    std::uint64_t createdId_ = 0;
    std::optional<aero_engine::EntityRecord> templateRecord_;
    aero_engine::EntityRecord snapshot_{};
    bool hasSnapshot_ = false;
};

class DeleteEntityCommand final : public IEditorCommand {
public:
    DeleteEntityCommand(aero_engine::SceneDocument& doc, std::uint64_t entityId);

    bool Execute() override;
    void Undo() override;
    [[nodiscard]] std::string Description() const override { return "Delete Entity"; }

private:
    aero_engine::SceneDocument& doc_;
    std::uint64_t rootEntityId_ = 0;
    std::vector<aero_engine::EntityRecord> fullSceneBefore_;
};

class ReparentEntityCommand final : public IEditorCommand {
public:
    ReparentEntityCommand(
        aero_engine::SceneDocument& doc,
        std::uint64_t entityId,
        std::uint64_t newParentId);

    bool Execute() override;
    void Undo() override;
    [[nodiscard]] std::string Description() const override { return "Reparent Entity"; }

private:
    aero_engine::SceneDocument& doc_;
    std::uint64_t entityId_ = 0;
    std::uint64_t oldParentId_ = 0;
    std::uint64_t newParentId_ = 0;
    bool capturedOld_ = false;
};

class AttachScriptCommand final : public IEditorCommand {
public:
    AttachScriptCommand(
        aero_engine::SceneDocument& doc,
        std::uint64_t entityId,
        aero_engine::ScriptComponentData scriptData);
    AttachScriptCommand(
        aero_engine::SceneDocument& doc,
        std::uint64_t entityId,
        std::string canonicalTypeName);

    bool Execute() override;
    void Undo() override;
    [[nodiscard]] std::string Description() const override { return "Attach Script " + scriptData_.canonicalTypeName; }

private:
    aero_engine::SceneDocument& doc_;
    std::uint64_t entityId_ = 0;
    aero_engine::ScriptComponentData scriptData_{};
    bool attached_ = false;
};

class DetachScriptCommand final : public IEditorCommand {
public:
    DetachScriptCommand(
        aero_engine::SceneDocument& doc,
        std::uint64_t entityId,
        std::string canonicalTypeName);

    bool Execute() override;
    void Undo() override;
    [[nodiscard]] std::string Description() const override { return "Detach Script " + canonicalTypeName_; }

private:
    aero_engine::SceneDocument& doc_;
    std::uint64_t entityId_ = 0;
    std::string canonicalTypeName_;
    aero_engine::ScriptComponentData removedScript_{};
    std::size_t removedIndex_ = 0;
    bool capturedRemoved_ = false;
};

struct TileCellDelta {
    int x = 0;
    int y = 0;
    int oldTile = 0;
    int newTile = 0;
};

class TilemapPaintCommand final : public IEditorCommand {
public:
    TilemapPaintCommand(
        aero_engine::SceneDocument& doc,
        std::uint64_t entityId,
        std::vector<TileCellDelta> cellDeltas,
        std::string mergeKey = {});

    // Convenience helper to paint (x, y, newTile) while automatically capturing oldTile on Execute().
    [[nodiscard]] static std::unique_ptr<TilemapPaintCommand> FromTargetCells(
        aero_engine::SceneDocument& doc,
        std::uint64_t entityId,
        const std::vector<TileCellDelta>& targetCells,
        std::string mergeKey = {});

    bool Execute() override;
    void Undo() override;
    [[nodiscard]] std::string Description() const override { return "Paint Tilemap"; }
    [[nodiscard]] std::string MergeKey() const override { return mergeKey_; }
    bool TryMergeWith(const IEditorCommand& newerCmd) override;
    [[nodiscard]] const std::vector<TileCellDelta>& Deltas() const noexcept { return deltas_; }

private:
    aero_engine::SceneDocument& doc_;
    std::uint64_t entityId_ = 0;
    std::vector<TileCellDelta> deltas_;
    bool capturedOld_ = false;
    std::string mergeKey_;
};

class MultiEntityPropertyCommand final : public IEditorCommand {
public:
    MultiEntityPropertyCommand(
        aero_engine::SceneDocument& doc,
        std::vector<std::uint64_t> entityIds,
        std::string componentPropPath,
        aero_engine::ScenePropertyValue newValue,
        std::string mergeKey = {});

    bool Execute() override;
    void Undo() override;
    [[nodiscard]] std::string Description() const override;
    [[nodiscard]] std::string MergeKey() const override { return mergeKey_; }
    bool TryMergeWith(const IEditorCommand& newerCmd) override;

private:
    struct Entry {
        std::uint64_t entityId = 0;
        aero_engine::ScenePropertyValue oldValue{};
        bool captured = false;
    };

    aero_engine::SceneDocument& doc_;
    std::vector<std::uint64_t> entityIds_;
    std::vector<Entry> entries_;
    std::string path_;
    aero_engine::ScenePropertyValue newValue_{};
    bool capturedOld_ = false;
    std::string mergeKey_;
};

enum class BuiltInComponentKind : std::uint8_t {
    Camera = 0,
    Sprite2D = 1,
    Tilemap2D = 2,
    Mesh3D = 3,
    DirLight3D = 4,
    Collider2D = 5,
    Collider3D = 6,
};

class ToggleBuiltInComponentCommand final : public IEditorCommand {
public:
    ToggleBuiltInComponentCommand(
        aero_engine::SceneDocument& doc,
        std::uint64_t entityId,
        BuiltInComponentKind kind,
        bool addComponent);

    bool Execute() override;
    void Undo() override;
    [[nodiscard]] std::string Description() const override;

    void SetInitialCamera(aero_engine::CameraComponent value) { cameraSnapshot_ = std::move(value); hasCustomInitial_ = true; }
    void SetInitialSprite2D(aero_engine::SpriteRenderer2D value) { spriteSnapshot_ = std::move(value); hasCustomInitial_ = true; }
    void SetInitialTilemap2D(aero_engine::Tilemap2D value) { tilemapSnapshot_ = std::move(value); hasCustomInitial_ = true; }
    void SetInitialMesh3D(aero_engine::MeshRenderer3D value) { meshSnapshot_ = std::move(value); hasCustomInitial_ = true; }
    void SetInitialDirLight3D(aero_engine::DirectionalLight3D value) { lightSnapshot_ = std::move(value); hasCustomInitial_ = true; }
    void SetInitialCollider2D(aero_engine::Collider2DData value) { col2dSnapshot_ = std::move(value); hasCustomInitial_ = true; }
    void SetInitialCollider3D(aero_engine::Collider3DData value) { col3dSnapshot_ = std::move(value); hasCustomInitial_ = true; }

private:
    [[nodiscard]] static const char* KindName(BuiltInComponentKind kind) noexcept;

    aero_engine::SceneDocument& doc_;
    std::uint64_t entityId_ = 0;
    BuiltInComponentKind kind_ = BuiltInComponentKind::Mesh3D;
    bool addComponent_ = true;
    bool hasCustomInitial_ = false;
    bool hasSnapshot_ = false;

    std::optional<aero_engine::CameraComponent> cameraSnapshot_;
    std::optional<aero_engine::SpriteRenderer2D> spriteSnapshot_;
    std::optional<aero_engine::Tilemap2D> tilemapSnapshot_;
    std::optional<aero_engine::MeshRenderer3D> meshSnapshot_;
    std::optional<aero_engine::DirectionalLight3D> lightSnapshot_;
    std::optional<aero_engine::Collider2DData> col2dSnapshot_;
    std::optional<aero_engine::Collider3DData> col3dSnapshot_;
};

class BatchCompositeCommand final : public IEditorCommand {
public:
    explicit BatchCompositeCommand(
        std::string description,
        std::vector<std::unique_ptr<IEditorCommand>> commands);

    bool Execute() override;
    void Undo() override;
    [[nodiscard]] std::string Description() const override { return description_; }

private:
    std::string description_;
    std::vector<std::unique_ptr<IEditorCommand>> commands_;
};

class LambdaTextPatchCommand final : public IEditorCommand {
public:
    LambdaTextPatchCommand(
        std::string description,
        std::string beforeText,
        std::string afterText,
        std::function<void(const std::string&)> applyFn,
        std::string mergeKey = {});

    bool Execute() override;
    void Undo() override;
    [[nodiscard]] std::string Description() const override { return description_; }
    [[nodiscard]] std::string MergeKey() const override { return mergeKey_; }
    bool TryMergeWith(const IEditorCommand& newerCmd) override;

private:
    std::string description_;
    std::string beforeText_;
    std::string afterText_;
    std::function<void(const std::string&)> applyFn_;
    std::string mergeKey_;
};

class EditorTransactionBus {
public:
    explicit EditorTransactionBus(std::chrono::milliseconds coalesceWindow = std::chrono::milliseconds(500));

    bool Commit(std::unique_ptr<IEditorCommand> command);
    bool Undo();
    bool Redo();
    void Clear();

    // Ends the active coalescing streak (e.g. on mouse button release after scrubbing)
    void BreakCoalesceChain() noexcept { allowMergeNext_ = false; }

    [[nodiscard]] bool CanUndo() const noexcept { return !undoStack_.empty(); }
    [[nodiscard]] bool CanRedo() const noexcept { return !redoStack_.empty(); }
    [[nodiscard]] std::size_t UndoCount() const noexcept { return undoStack_.size(); }
    [[nodiscard]] std::size_t RedoCount() const noexcept { return redoStack_.size(); }
    [[nodiscard]] std::string TopUndoDescription() const;
    [[nodiscard]] std::uint64_t Revision() const noexcept { return revision_; }

private:
    std::chrono::milliseconds coalesceWindow_;
    std::vector<std::unique_ptr<IEditorCommand>> undoStack_;
    std::vector<std::unique_ptr<IEditorCommand>> redoStack_;
    std::chrono::steady_clock::time_point lastCommitTime_{};
    bool allowMergeNext_ = false;
    std::uint64_t revision_ = 0;
};

} // namespace aero_studio
