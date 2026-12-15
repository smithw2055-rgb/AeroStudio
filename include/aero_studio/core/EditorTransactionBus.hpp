#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio {

class AssetDatabase;

// Deterministic multi-object selection set with primary focus, toggle, and range selection.
class SelectionSet {
public:
    void SelectSingle(std::uint64_t nodeId);
    void Add(std::uint64_t nodeId);
    bool Remove(std::uint64_t nodeId);
    bool Toggle(std::uint64_t nodeId);
    void SelectRange(
        std::uint64_t anchorId,
        std::uint64_t targetId,
        const std::vector<std::uint64_t>& visibleOrder,
        bool additive = false);
    void SetPrimary(std::uint64_t nodeId);
    void Clear() noexcept;

    [[nodiscard]] std::uint64_t Primary() const noexcept { return primaryId_; }
    [[nodiscard]] bool Contains(std::uint64_t nodeId) const noexcept;
    [[nodiscard]] bool Empty() const noexcept { return selectedIds_.empty(); }
    [[nodiscard]] std::size_t Count() const noexcept { return selectedIds_.size(); }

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
    // Filesystem commands can fail (for example if an old path was reclaimed).
    virtual bool TryUndo() { Undo(); return true; }
    [[nodiscard]] virtual std::string Description() const = 0;
    [[nodiscard]] virtual std::string MergeKey() const { return {}; }
    virtual bool TryMergeWith(const IEditorCommand& newerCmd) {
        (void)newerCmd;
        return false;
    }
};

class BatchCompositeCommand final : public IEditorCommand {
public:
    explicit BatchCompositeCommand(
        std::string description,
        std::vector<std::unique_ptr<IEditorCommand>> commands,
        bool alreadyExecutedOnce = false);

    bool Execute() override;
    bool TryUndo() override;
    void Undo() override;
    [[nodiscard]] std::string Description() const override { return description_; }
    [[nodiscard]] std::size_t CommandCount() const noexcept { return commands_.size(); }

private:
    std::string description_;
    std::vector<std::unique_ptr<IEditorCommand>> commands_;
    bool alreadyExecutedOnce_ = false;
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

class MoveAssetCommand final : public IEditorCommand {
public:
    using PathRewriteCallback = std::function<void(std::string_view fromRel, std::string_view toRel)>;

    MoveAssetCommand(
        AssetDatabase& assetDb,
        std::string oldRelPath,
        std::string newRelPath,
        PathRewriteCallback onMovedCallback = {});

    bool Execute() override;
    bool TryUndo() override;
    void Undo() override;
    [[nodiscard]] std::string Description() const override { return "Move Asset " + oldRelPath_ + " -> " + newRelPath_; }

private:
    bool PerformMove(const std::string& fromRel, const std::string& toRel);

    AssetDatabase& assetDb_;
    std::string oldRelPath_;
    std::string newRelPath_;
    PathRewriteCallback onMovedCallback_;
};

struct UndoHistoryEntry {
    std::size_t index = 0;
    std::uint64_t commandId = 0;
    std::string description;
    std::string mergeKey;
    std::uint64_t revision = 0;
    std::int64_t timestampEpochMs = 0;
    bool isUndone = false;
    bool isCurrent = false;
};

class EditorTransactionBus {
public:
    explicit EditorTransactionBus(std::chrono::milliseconds coalesceWindow = std::chrono::milliseconds(2000));

    bool Commit(std::unique_ptr<IEditorCommand> command);
    bool Undo();
    bool Redo();
    void Clear();

    void BreakCoalesceChain() noexcept { allowMergeNext_ = false; }

    [[nodiscard]] bool CanUndo() const noexcept { return !undoStack_.empty(); }
    [[nodiscard]] bool CanRedo() const noexcept { return !redoStack_.empty(); }
    [[nodiscard]] std::size_t UndoCount() const noexcept { return undoStack_.size(); }
    [[nodiscard]] std::size_t RedoCount() const noexcept { return redoStack_.size(); }
    [[nodiscard]] std::string TopUndoDescription() const;
    [[nodiscard]] std::uint64_t Revision() const noexcept { return revision_; }

    [[nodiscard]] std::vector<UndoHistoryEntry> HistoryEntries() const;
    [[nodiscard]] std::size_t CurrentHistoryCount() const noexcept { return undoStack_.size(); }
    [[nodiscard]] std::size_t TotalHistoryCount() const noexcept { return undoStack_.size() + redoStack_.size(); }
    [[nodiscard]] std::uint64_t CurrentTopCommandId() const noexcept;
    bool JumpToHistoryCount(std::size_t targetUndoCount);
    bool JumpToHistoryIndex(int targetIndex);

private:
    struct HistoryEntry {
        std::unique_ptr<IEditorCommand> command;
        std::uint64_t commandId = 0;
        std::uint64_t revision = 0;
        std::int64_t timestampEpochMs = 0;
    };

    std::chrono::milliseconds coalesceWindow_;
    std::vector<HistoryEntry> undoStack_;
    std::vector<HistoryEntry> redoStack_;
    std::chrono::steady_clock::time_point lastCommitTime_{};
    bool allowMergeNext_ = false;
    std::uint64_t revision_ = 0;
    std::uint64_t nextCommandId_ = 1;
};

} // namespace aero_studio
