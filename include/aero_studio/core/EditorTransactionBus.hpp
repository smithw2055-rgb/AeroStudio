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
