#include "aero_studio/core/EditorTransactionBus.hpp"

namespace aero_studio {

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
