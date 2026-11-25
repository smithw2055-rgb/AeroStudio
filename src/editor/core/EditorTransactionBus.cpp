#include "aero_studio/core/EditorTransactionBus.hpp"

#include <algorithm>
#include <utility>

namespace aero_studio {

// ============================================================================
// SelectionSet
// ============================================================================
void SelectionSet::SelectSingle(std::uint64_t entityId) {
    selectedIds_.clear();
    primaryId_ = 0;
    if (entityId != 0) {
        selectedIds_.push_back(entityId);
        primaryId_ = entityId;
    }
}

void SelectionSet::Add(std::uint64_t entityId) {
    if (entityId == 0) return;
    if (!Contains(entityId)) {
        selectedIds_.push_back(entityId);
    }
    primaryId_ = entityId;
}

bool SelectionSet::Remove(std::uint64_t entityId) {
    const auto it = std::find(selectedIds_.begin(), selectedIds_.end(), entityId);
    if (it == selectedIds_.end()) return false;
    selectedIds_.erase(it);
    if (primaryId_ == entityId) {
        primaryId_ = selectedIds_.empty() ? 0 : selectedIds_.back();
    }
    return true;
}

bool SelectionSet::Toggle(std::uint64_t entityId) {
    if (entityId == 0) return false;
    if (Contains(entityId)) {
        Remove(entityId);
        return false;
    }
    Add(entityId);
    return true;
}

void SelectionSet::SelectRange(
    std::uint64_t anchorId,
    std::uint64_t targetId,
    const std::vector<std::uint64_t>& visibleOrder,
    bool additive) {
    if (targetId == 0) return;

    const auto itA = std::find(visibleOrder.begin(), visibleOrder.end(), anchorId);
    const auto itB = std::find(visibleOrder.begin(), visibleOrder.end(), targetId);
    if (anchorId == 0 || itA == visibleOrder.end() || itB == visibleOrder.end()) {
        if (additive) {
            Add(targetId);
        } else {
            SelectSingle(targetId);
        }
        return;
    }

    if (!additive) {
        selectedIds_.clear();
    }
    const auto first = std::min(itA, itB);
    const auto last = std::max(itA, itB);
    for (auto it = first; it <= last; ++it) {
        if (*it != 0 && !Contains(*it)) {
            selectedIds_.push_back(*it);
        }
    }
    primaryId_ = targetId;
}

void SelectionSet::SetPrimary(std::uint64_t entityId) {
    if (entityId == 0) {
        primaryId_ = 0;
        return;
    }
    if (!Contains(entityId)) {
        selectedIds_.push_back(entityId);
    }
    primaryId_ = entityId;
}

void SelectionSet::Clear() noexcept {
    selectedIds_.clear();
    primaryId_ = 0;
}

bool SelectionSet::Contains(std::uint64_t entityId) const noexcept {
    return std::find(selectedIds_.begin(), selectedIds_.end(), entityId) != selectedIds_.end();
}

std::vector<std::uint64_t> SelectionSet::SortedIds() const {
    std::vector<std::uint64_t> sorted = selectedIds_;
    std::sort(sorted.begin(), sorted.end());
    return sorted;
}

// ============================================================================
// SetScenePropertyCommand
// ============================================================================
SetScenePropertyCommand::SetScenePropertyCommand(
    aero_engine::SceneDocument& doc,
    std::uint64_t entityId,
    std::uint64_t prefabSubEntityId,
    std::string componentPropPath,
    aero_engine::ScenePropertyValue newValue,
    std::string mergeKey)
    : doc_(doc),
      entityId_(entityId),
      prefabSubEntityId_(prefabSubEntityId),
      path_(std::move(componentPropPath)),
      newValue_(std::move(newValue)),
      mergeKey_(std::move(mergeKey)) {}

bool SetScenePropertyCommand::Execute() {
    aero_engine::EntityRecord* ent = doc_.FindEntity(entityId_);
    if (!ent) return false;

    if (prefabSubEntityId_ != 0 && ent->prefabInstance.has_value()) {
        const std::string ovKey = std::to_string(prefabSubEntityId_) + "/" + path_;
        if (!capturedOld_) {
            const auto it = ent->prefabInstance->overrides.find(ovKey);
            if (it != ent->prefabInstance->overrides.end()) {
                hadPrevOverride_ = true;
                oldValue_ = it->second;
            } else {
                hadPrevOverride_ = false;
            }
            capturedOld_ = true;
        }
        return doc_.SetPrefabOverride(entityId_, prefabSubEntityId_, path_, newValue_);
    }

    if (!capturedOld_) {
        (void)aero_engine::SceneDocument::GetEntityProperty(*ent, path_, oldValue_);
        capturedOld_ = true;
    }
    return aero_engine::SceneDocument::SetEntityProperty(*ent, path_, newValue_);
}

void SetScenePropertyCommand::Undo() {
    aero_engine::EntityRecord* ent = doc_.FindEntity(entityId_);
    if (!ent || !capturedOld_) return;

    if (prefabSubEntityId_ != 0 && ent->prefabInstance.has_value()) {
        if (hadPrevOverride_) {
            (void)doc_.SetPrefabOverride(entityId_, prefabSubEntityId_, path_, oldValue_);
        } else {
            (void)doc_.RevertPrefabOverride(entityId_, prefabSubEntityId_, path_);
        }
        return;
    }

    (void)aero_engine::SceneDocument::SetEntityProperty(*ent, path_, oldValue_);
}

std::string SetScenePropertyCommand::Description() const {
    return "Set " + path_;
}

bool SetScenePropertyCommand::TryMergeWith(const IEditorCommand& newerCmd) {
    if (mergeKey_.empty() || newerCmd.MergeKey() != mergeKey_) {
        return false;
    }
    const auto* other = dynamic_cast<const SetScenePropertyCommand*>(&newerCmd);
    if (!other || other->entityId_ != entityId_ || other->prefabSubEntityId_ != prefabSubEntityId_ || other->path_ != path_) {
        return false;
    }
    newValue_ = other->newValue_;
    return true;
}

// ============================================================================
// CreateEntityCommand & DeleteEntityCommand
// ============================================================================
CreateEntityCommand::CreateEntityCommand(
    aero_engine::SceneDocument& doc,
    std::string name,
    std::uint64_t parentId,
    std::optional<aero_engine::EntityRecord> templateRecord)
    : doc_(doc), name_(std::move(name)), parentId_(parentId), templateRecord_(std::move(templateRecord)) {}

bool CreateEntityCommand::Execute() {
    if (hasSnapshot_) {
        auto& rec = doc_.CreateEntity(snapshot_.name, snapshot_.parentId, snapshot_.id);
        rec = snapshot_;
        createdId_ = rec.id;
        return true;
    }
    auto& rec = doc_.CreateEntity(name_, parentId_);
    createdId_ = rec.id;
    if (templateRecord_.has_value()) {
        rec = *templateRecord_;
        rec.id = createdId_;
        rec.name = name_;
        rec.parentId = parentId_;
        if (!rec.uniqueName.empty() && doc_.FindByUniqueName(rec.uniqueName) != &rec) {
            rec.uniqueName.clear();
        }
    }
    snapshot_ = rec;
    hasSnapshot_ = true;
    return true;
}

void CreateEntityCommand::Undo() {
    if (createdId_ != 0) {
        if (const auto* rec = doc_.FindEntity(createdId_)) {
            snapshot_ = *rec;
        }
        (void)doc_.DestroyEntitySubtree(createdId_);
    }
}

DeleteEntityCommand::DeleteEntityCommand(aero_engine::SceneDocument& doc, std::uint64_t entityId)
    : doc_(doc), rootEntityId_(entityId) {}

bool DeleteEntityCommand::Execute() {
    if (doc_.FindEntity(rootEntityId_) == nullptr) return false;
    fullSceneBefore_ = doc_.Entities();
    return doc_.DestroyEntitySubtree(rootEntityId_);
}

void DeleteEntityCommand::Undo() {
    if (fullSceneBefore_.empty()) return;
    doc_.EntitiesMutable().clear();
    for (const auto& rec : fullSceneBefore_) {
        auto& restored = doc_.CreateEntity(rec.name, rec.parentId, rec.id);
        restored = rec;
    }
}

// ============================================================================
// ReparentEntityCommand
// ============================================================================
ReparentEntityCommand::ReparentEntityCommand(
    aero_engine::SceneDocument& doc,
    std::uint64_t entityId,
    std::uint64_t newParentId)
    : doc_(doc), entityId_(entityId), newParentId_(newParentId) {}

bool ReparentEntityCommand::Execute() {
    const aero_engine::EntityRecord* ent = doc_.FindEntity(entityId_);
    if (!ent) return false;
    const std::uint64_t prevParent = ent->parentId;
    if (!doc_.ReparentEntity(entityId_, newParentId_)) {
        return false;
    }
    if (!capturedOld_) {
        oldParentId_ = prevParent;
        capturedOld_ = true;
    }
    return true;
}

void ReparentEntityCommand::Undo() {
    if (!capturedOld_) return;
    (void)doc_.ReparentEntity(entityId_, oldParentId_);
}

// ============================================================================
// AttachScriptCommand & DetachScriptCommand
// ============================================================================
AttachScriptCommand::AttachScriptCommand(
    aero_engine::SceneDocument& doc,
    std::uint64_t entityId,
    aero_engine::ScriptComponentData scriptData)
    : doc_(doc), entityId_(entityId), scriptData_(std::move(scriptData)) {}

AttachScriptCommand::AttachScriptCommand(
    aero_engine::SceneDocument& doc,
    std::uint64_t entityId,
    std::string canonicalTypeName)
    : doc_(doc), entityId_(entityId) {
    scriptData_.canonicalTypeName = std::move(canonicalTypeName);
    scriptData_.enabled = true;
}

bool AttachScriptCommand::Execute() {
    if (scriptData_.canonicalTypeName.empty()) return false;
    aero_engine::EntityRecord* ent = doc_.FindEntity(entityId_);
    if (!ent) return false;
    for (const auto& existing : ent->scripts) {
        if (existing.canonicalTypeName == scriptData_.canonicalTypeName) {
            return false;
        }
    }
    ent->scripts.push_back(scriptData_);
    attached_ = true;
    return true;
}

void AttachScriptCommand::Undo() {
    if (!attached_) return;
    aero_engine::EntityRecord* ent = doc_.FindEntity(entityId_);
    if (!ent) return;
    for (auto it = ent->scripts.rbegin(); it != ent->scripts.rend(); ++it) {
        if (it->canonicalTypeName == scriptData_.canonicalTypeName) {
            scriptData_ = *it;
            ent->scripts.erase(std::next(it).base());
            attached_ = false;
            return;
        }
    }
}

DetachScriptCommand::DetachScriptCommand(
    aero_engine::SceneDocument& doc,
    std::uint64_t entityId,
    std::string canonicalTypeName)
    : doc_(doc), entityId_(entityId), canonicalTypeName_(std::move(canonicalTypeName)) {}

bool DetachScriptCommand::Execute() {
    aero_engine::EntityRecord* ent = doc_.FindEntity(entityId_);
    if (!ent) return false;
    for (std::size_t i = 0; i < ent->scripts.size(); ++i) {
        if (ent->scripts[i].canonicalTypeName == canonicalTypeName_) {
            removedScript_ = ent->scripts[i];
            removedIndex_ = i;
            capturedRemoved_ = true;
            ent->scripts.erase(ent->scripts.begin() + static_cast<std::ptrdiff_t>(i));
            return true;
        }
    }
    return false;
}

void DetachScriptCommand::Undo() {
    if (!capturedRemoved_) return;
    aero_engine::EntityRecord* ent = doc_.FindEntity(entityId_);
    if (!ent) return;
    for (const auto& existing : ent->scripts) {
        if (existing.canonicalTypeName == removedScript_.canonicalTypeName) {
            return;
        }
    }
    const std::size_t insertPos = std::min(removedIndex_, ent->scripts.size());
    ent->scripts.insert(ent->scripts.begin() + static_cast<std::ptrdiff_t>(insertPos), removedScript_);
}

// ============================================================================
// TilemapPaintCommand
// ============================================================================
TilemapPaintCommand::TilemapPaintCommand(
    aero_engine::SceneDocument& doc,
    std::uint64_t entityId,
    std::vector<TileCellDelta> cellDeltas,
    std::string mergeKey)
    : doc_(doc),
      entityId_(entityId),
      deltas_(std::move(cellDeltas)),
      mergeKey_(std::move(mergeKey)) {}

std::unique_ptr<TilemapPaintCommand> TilemapPaintCommand::FromTargetCells(
    aero_engine::SceneDocument& doc,
    std::uint64_t entityId,
    const std::vector<TileCellDelta>& targetCells,
    std::string mergeKey) {
    return std::make_unique<TilemapPaintCommand>(doc, entityId, targetCells, std::move(mergeKey));
}

bool TilemapPaintCommand::Execute() {
    aero_engine::EntityRecord* ent = doc_.FindEntity(entityId_);
    if (!ent || !ent->tilemap2D.has_value() || deltas_.empty()) return false;

    auto& tm = *ent->tilemap2D;
    if (tm.width <= 0 || tm.height <= 0) return false;
    const std::size_t requiredCells = static_cast<std::size_t>(tm.width) * static_cast<std::size_t>(tm.height);
    if (tm.cells.size() < requiredCells) {
        tm.cells.resize(requiredCells, 0);
    }

    bool appliedAny = false;
    for (auto& d : deltas_) {
        if (d.x < 0 || d.y < 0 || d.x >= tm.width || d.y >= tm.height) continue;
        const std::size_t idx = static_cast<std::size_t>(d.y) * static_cast<std::size_t>(tm.width) +
                                static_cast<std::size_t>(d.x);
        if (!capturedOld_) {
            d.oldTile = tm.cells[idx];
        }
        tm.cells[idx] = d.newTile;
        appliedAny = true;
    }
    capturedOld_ = true;
    return appliedAny;
}

void TilemapPaintCommand::Undo() {
    aero_engine::EntityRecord* ent = doc_.FindEntity(entityId_);
    if (!ent || !ent->tilemap2D.has_value() || !capturedOld_) return;
    auto& tm = *ent->tilemap2D;
    if (tm.width <= 0 || tm.height <= 0) return;

    for (auto it = deltas_.rbegin(); it != deltas_.rend(); ++it) {
        if (it->x < 0 || it->y < 0 || it->x >= tm.width || it->y >= tm.height) continue;
        const std::size_t idx = static_cast<std::size_t>(it->y) * static_cast<std::size_t>(tm.width) +
                                static_cast<std::size_t>(it->x);
        if (idx < tm.cells.size()) {
            tm.cells[idx] = it->oldTile;
        }
    }
}

bool TilemapPaintCommand::TryMergeWith(const IEditorCommand& newerCmd) {
    if (mergeKey_.empty() || newerCmd.MergeKey() != mergeKey_) return false;
    const auto* other = dynamic_cast<const TilemapPaintCommand*>(&newerCmd);
    if (!other || other->entityId_ != entityId_) return false;

    for (const auto& incoming : other->deltas_) {
        auto it = std::find_if(deltas_.begin(), deltas_.end(), [&](const TileCellDelta& existing) {
            return existing.x == incoming.x && existing.y == incoming.y;
        });
        if (it != deltas_.end()) {
            // Preserve original oldTile from start of brush stroke!
            it->newTile = incoming.newTile;
        } else {
            deltas_.push_back(incoming);
        }
    }
    return true;
}

// ============================================================================
// MultiEntityPropertyCommand
// ============================================================================
MultiEntityPropertyCommand::MultiEntityPropertyCommand(
    aero_engine::SceneDocument& doc,
    std::vector<std::uint64_t> entityIds,
    std::string componentPropPath,
    aero_engine::ScenePropertyValue newValue,
    std::string mergeKey)
    : doc_(doc),
      entityIds_(std::move(entityIds)),
      path_(std::move(componentPropPath)),
      newValue_(std::move(newValue)),
      mergeKey_(std::move(mergeKey)) {}

bool MultiEntityPropertyCommand::Execute() {
    if (entityIds_.empty()) return false;

    if (!capturedOld_) {
        entries_.clear();
        entries_.reserve(entityIds_.size());
        for (const std::uint64_t id : entityIds_) {
            aero_engine::EntityRecord* ent = doc_.FindEntity(id);
            if (!ent) continue;
            Entry entry{};
            entry.entityId = id;
            entry.captured = aero_engine::SceneDocument::GetEntityProperty(*ent, path_, entry.oldValue);
            entries_.push_back(std::move(entry));
        }
        capturedOld_ = true;
    }

    bool appliedAny = false;
    for (const auto& entry : entries_) {
        if (aero_engine::EntityRecord* ent = doc_.FindEntity(entry.entityId)) {
            if (aero_engine::SceneDocument::SetEntityProperty(*ent, path_, newValue_)) {
                appliedAny = true;
            }
        }
    }
    return appliedAny;
}

void MultiEntityPropertyCommand::Undo() {
    if (!capturedOld_) return;
    for (const auto& entry : entries_) {
        if (!entry.captured) continue;
        if (aero_engine::EntityRecord* ent = doc_.FindEntity(entry.entityId)) {
            (void)aero_engine::SceneDocument::SetEntityProperty(*ent, path_, entry.oldValue);
        }
    }
}

std::string MultiEntityPropertyCommand::Description() const {
    return "Set " + path_ + " (" + std::to_string(entityIds_.size()) + " entities)";
}

bool MultiEntityPropertyCommand::TryMergeWith(const IEditorCommand& newerCmd) {
    if (mergeKey_.empty() || newerCmd.MergeKey() != mergeKey_) return false;
    const auto* other = dynamic_cast<const MultiEntityPropertyCommand*>(&newerCmd);
    if (!other || other->path_ != path_ || other->entityIds_ != entityIds_) return false;
    newValue_ = other->newValue_;
    return true;
}

// ============================================================================
// ToggleBuiltInComponentCommand
// ============================================================================
ToggleBuiltInComponentCommand::ToggleBuiltInComponentCommand(
    aero_engine::SceneDocument& doc,
    std::uint64_t entityId,
    BuiltInComponentKind kind,
    bool addComponent)
    : doc_(doc), entityId_(entityId), kind_(kind), addComponent_(addComponent) {}

const char* ToggleBuiltInComponentCommand::KindName(BuiltInComponentKind kind) noexcept {
    switch (kind) {
    case BuiltInComponentKind::Camera: return "Camera";
    case BuiltInComponentKind::Sprite2D: return "Sprite2D";
    case BuiltInComponentKind::Tilemap2D: return "Tilemap2D";
    case BuiltInComponentKind::Mesh3D: return "Mesh3D";
    case BuiltInComponentKind::DirLight3D: return "DirLight3D";
    case BuiltInComponentKind::Collider2D: return "Collider2D";
    case BuiltInComponentKind::Collider3D: return "Collider3D";
    }
    return "Component";
}

std::string ToggleBuiltInComponentCommand::Description() const {
    return std::string(addComponent_ ? "Add " : "Remove ") + KindName(kind_);
}

bool ToggleBuiltInComponentCommand::Execute() {
    aero_engine::EntityRecord* ent = doc_.FindEntity(entityId_);
    if (!ent) return false;

    auto applyToggle = [&](auto& field, auto& snapshotField) -> bool {
        if (addComponent_) {
            if (field.has_value()) return false;
            if (hasSnapshot_ || hasCustomInitial_) {
                field = snapshotField;
            } else {
                field.emplace();
            }
            snapshotField = field;
            hasSnapshot_ = true;
            return true;
        }
        if (!field.has_value()) return false;
        snapshotField = field;
        hasSnapshot_ = true;
        field.reset();
        return true;
    };

    switch (kind_) {
    case BuiltInComponentKind::Camera: return applyToggle(ent->camera, cameraSnapshot_);
    case BuiltInComponentKind::Sprite2D: return applyToggle(ent->sprite2D, spriteSnapshot_);
    case BuiltInComponentKind::Tilemap2D: return applyToggle(ent->tilemap2D, tilemapSnapshot_);
    case BuiltInComponentKind::Mesh3D: return applyToggle(ent->mesh3D, meshSnapshot_);
    case BuiltInComponentKind::DirLight3D: return applyToggle(ent->dirLight3D, lightSnapshot_);
    case BuiltInComponentKind::Collider2D: return applyToggle(ent->collider2D, col2dSnapshot_);
    case BuiltInComponentKind::Collider3D: return applyToggle(ent->collider3D, col3dSnapshot_);
    }
    return false;
}

void ToggleBuiltInComponentCommand::Undo() {
    aero_engine::EntityRecord* ent = doc_.FindEntity(entityId_);
    if (!ent || !hasSnapshot_) return;

    auto revertToggle = [&](auto& field, auto& snapshotField) {
        if (addComponent_) {
            if (field.has_value()) {
                snapshotField = field;
            }
            field.reset();
        } else {
            field = snapshotField;
        }
    };

    switch (kind_) {
    case BuiltInComponentKind::Camera: revertToggle(ent->camera, cameraSnapshot_); break;
    case BuiltInComponentKind::Sprite2D: revertToggle(ent->sprite2D, spriteSnapshot_); break;
    case BuiltInComponentKind::Tilemap2D: revertToggle(ent->tilemap2D, tilemapSnapshot_); break;
    case BuiltInComponentKind::Mesh3D: revertToggle(ent->mesh3D, meshSnapshot_); break;
    case BuiltInComponentKind::DirLight3D: revertToggle(ent->dirLight3D, lightSnapshot_); break;
    case BuiltInComponentKind::Collider2D: revertToggle(ent->collider2D, col2dSnapshot_); break;
    case BuiltInComponentKind::Collider3D: revertToggle(ent->collider3D, col3dSnapshot_); break;
    }
}

// ============================================================================
// BatchCompositeCommand & LambdaTextPatchCommand
// ============================================================================
BatchCompositeCommand::BatchCompositeCommand(
    std::string description,
    std::vector<std::unique_ptr<IEditorCommand>> commands)
    : description_(std::move(description)), commands_(std::move(commands)) {}

bool BatchCompositeCommand::Execute() {
    std::size_t executed = 0;
    for (auto& cmd : commands_) {
        if (!cmd || !cmd->Execute()) {
            for (std::size_t i = executed; i > 0; --i) {
                commands_[i - 1]->Undo();
            }
            return false;
        }
        ++executed;
    }
    return true;
}

void BatchCompositeCommand::Undo() {
    for (auto it = commands_.rbegin(); it != commands_.rend(); ++it) {
        if (*it) (*it)->Undo();
    }
}

LambdaTextPatchCommand::LambdaTextPatchCommand(
    std::string description,
    std::string beforeText,
    std::string afterText,
    std::function<void(const std::string&)> applyFn,
    std::string mergeKey)
    : description_(std::move(description)),
      beforeText_(std::move(beforeText)),
      afterText_(std::move(afterText)),
      applyFn_(std::move(applyFn)),
      mergeKey_(std::move(mergeKey)) {}

bool LambdaTextPatchCommand::Execute() {
    if (!applyFn_) return false;
    applyFn_(afterText_);
    return true;
}

void LambdaTextPatchCommand::Undo() {
    if (applyFn_) {
        applyFn_(beforeText_);
    }
}

bool LambdaTextPatchCommand::TryMergeWith(const IEditorCommand& newerCmd) {
    if (mergeKey_.empty() || newerCmd.MergeKey() != mergeKey_) return false;
    const auto* other = dynamic_cast<const LambdaTextPatchCommand*>(&newerCmd);
    if (!other) return false;
    afterText_ = other->afterText_;
    return true;
}

// ============================================================================
// EditorTransactionBus
// ============================================================================
EditorTransactionBus::EditorTransactionBus(std::chrono::milliseconds coalesceWindow)
    : coalesceWindow_(coalesceWindow) {}

bool EditorTransactionBus::Commit(std::unique_ptr<IEditorCommand> command) {
    if (!command || !command->Execute()) {
        return false;
    }

    const auto now = std::chrono::steady_clock::now();
    redoStack_.clear();
    ++revision_;

    if (allowMergeNext_ && !undoStack_.empty() && !command->MergeKey().empty()) {
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastCommitTime_);
        if (elapsed <= coalesceWindow_ && undoStack_.back()->TryMergeWith(*command)) {
            lastCommitTime_ = now;
            return true;
        }
    }

    undoStack_.push_back(std::move(command));
    lastCommitTime_ = now;
    allowMergeNext_ = true;
    return true;
}

bool EditorTransactionBus::Undo() {
    if (undoStack_.empty()) return false;
    auto cmd = std::move(undoStack_.back());
    undoStack_.pop_back();
    cmd->Undo();
    redoStack_.push_back(std::move(cmd));
    allowMergeNext_ = false;
    ++revision_;
    return true;
}

bool EditorTransactionBus::Redo() {
    if (redoStack_.empty()) return false;
    auto cmd = std::move(redoStack_.back());
    redoStack_.pop_back();
    if (!cmd->Execute()) {
        return false;
    }
    undoStack_.push_back(std::move(cmd));
    allowMergeNext_ = false;
    ++revision_;
    return true;
}

void EditorTransactionBus::Clear() {
    undoStack_.clear();
    redoStack_.clear();
    allowMergeNext_ = false;
    ++revision_;
}

std::string EditorTransactionBus::TopUndoDescription() const {
    return undoStack_.empty() ? std::string{} : undoStack_.back()->Description();
}

} // namespace aero_studio
