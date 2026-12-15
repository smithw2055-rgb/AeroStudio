#include "aero_studio/core/EditorTransactionBus.hpp"
#include "aero_studio/assets/AssetDatabase.hpp"

#include <algorithm>
#include <utility>

namespace aero_studio {

void SelectionSet::SelectSingle(std::uint64_t nodeId) {
    selectedIds_.clear();
    primaryId_ = 0;
    if (nodeId != 0) {
        selectedIds_.push_back(nodeId);
        primaryId_ = nodeId;
    }
}

void SelectionSet::Add(std::uint64_t nodeId) {
    if (nodeId == 0) return;
    if (!Contains(nodeId)) {
        selectedIds_.push_back(nodeId);
    }
    primaryId_ = nodeId;
}

bool SelectionSet::Remove(std::uint64_t nodeId) {
    const auto it = std::find(selectedIds_.begin(), selectedIds_.end(), nodeId);
    if (it == selectedIds_.end()) return false;
    selectedIds_.erase(it);
    if (primaryId_ == nodeId) {
        primaryId_ = selectedIds_.empty() ? 0 : selectedIds_.back();
    }
    return true;
}

bool SelectionSet::Toggle(std::uint64_t nodeId) {
    if (nodeId == 0) return false;
    if (Contains(nodeId)) {
        Remove(nodeId);
        return false;
    }
    Add(nodeId);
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

void SelectionSet::SetPrimary(std::uint64_t nodeId) {
    if (nodeId == 0) {
        primaryId_ = 0;
        return;
    }
    if (!Contains(nodeId)) {
        selectedIds_.push_back(nodeId);
    }
    primaryId_ = nodeId;
}

void SelectionSet::Clear() noexcept {
    selectedIds_.clear();
    primaryId_ = 0;
}

bool SelectionSet::Contains(std::uint64_t nodeId) const noexcept {
    return std::find(selectedIds_.begin(), selectedIds_.end(), nodeId) != selectedIds_.end();
}

std::vector<std::uint64_t> SelectionSet::SortedIds() const {
    std::vector<std::uint64_t> sorted = selectedIds_;
    std::sort(sorted.begin(), sorted.end());
    return sorted;
}

BatchCompositeCommand::BatchCompositeCommand(
    std::string description,
    std::vector<std::unique_ptr<IEditorCommand>> commands,
    bool alreadyExecutedOnce)
    : description_(std::move(description)),
      commands_(std::move(commands)),
      alreadyExecutedOnce_(alreadyExecutedOnce) {}

bool BatchCompositeCommand::Execute() {
    if (alreadyExecutedOnce_) {
        alreadyExecutedOnce_ = false;
        return true;
    }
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

void BatchCompositeCommand::Undo() { (void)TryUndo(); }

bool BatchCompositeCommand::TryUndo() {
    alreadyExecutedOnce_ = false;
    for (std::size_t i = commands_.size(); i > 0; --i) {
        if (commands_[i - 1] && !commands_[i - 1]->TryUndo()) {
            for (std::size_t j = i; j < commands_.size(); ++j) {
                if (commands_[j] && !commands_[j]->Execute()) return false;
            }
            return false;
        }
    }
    return true;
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
    const auto epochMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    redoStack_.clear();
    ++revision_;

    if (allowMergeNext_ && !undoStack_.empty() && !command->MergeKey().empty()) {
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastCommitTime_);
        if (elapsed <= coalesceWindow_ && undoStack_.back().command &&
            undoStack_.back().command->TryMergeWith(*command)) {
            undoStack_.back().revision = revision_;
            undoStack_.back().timestampEpochMs = epochMs;
            lastCommitTime_ = now;
            return true;
        }
    }

    HistoryEntry entry{};
    entry.command = std::move(command);
    entry.commandId = nextCommandId_++;
    entry.revision = revision_;
    entry.timestampEpochMs = epochMs;
    undoStack_.push_back(std::move(entry));
    lastCommitTime_ = now;
    allowMergeNext_ = true;
    return true;
}

bool EditorTransactionBus::Undo() {
    if (undoStack_.empty()) return false;
    HistoryEntry entry = std::move(undoStack_.back());
    undoStack_.pop_back();
    if (!entry.command || !entry.command->TryUndo()) {
        undoStack_.push_back(std::move(entry));
        allowMergeNext_ = false;
        return false;
    }
    redoStack_.push_back(std::move(entry));
    allowMergeNext_ = false;
    ++revision_;
    return true;
}

bool EditorTransactionBus::Redo() {
    if (redoStack_.empty()) return false;
    HistoryEntry entry = std::move(redoStack_.back());
    redoStack_.pop_back();
    if (!entry.command || !entry.command->Execute()) {
        redoStack_.push_back(std::move(entry));
        allowMergeNext_ = false;
        return false;
    }
    undoStack_.push_back(std::move(entry));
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
    return (undoStack_.empty() || !undoStack_.back().command)
        ? std::string{}
        : undoStack_.back().command->Description();
}

std::uint64_t EditorTransactionBus::CurrentTopCommandId() const noexcept {
    return undoStack_.empty() ? 0u : undoStack_.back().commandId;
}

std::vector<UndoHistoryEntry> EditorTransactionBus::HistoryEntries() const {
    std::vector<UndoHistoryEntry> out;
    out.reserve(undoStack_.size() + redoStack_.size());
    const std::size_t uCount = undoStack_.size();
    for (std::size_t i = 0; i < uCount; ++i) {
        const auto& e = undoStack_[i];
        UndoHistoryEntry dto{};
        dto.index = out.size();
        dto.commandId = e.commandId;
        dto.description = e.command ? e.command->Description() : std::string{};
        dto.mergeKey = e.command ? e.command->MergeKey() : std::string{};
        dto.revision = e.revision;
        dto.timestampEpochMs = e.timestampEpochMs;
        dto.isUndone = false;
        dto.isCurrent = (i + 1u == uCount);
        out.push_back(std::move(dto));
    }
    for (std::size_t r = redoStack_.size(); r > 0u; --r) {
        const auto& e = redoStack_[r - 1u];
        UndoHistoryEntry dto{};
        dto.index = out.size();
        dto.commandId = e.commandId;
        dto.description = e.command ? e.command->Description() : std::string{};
        dto.mergeKey = e.command ? e.command->MergeKey() : std::string{};
        dto.revision = e.revision;
        dto.timestampEpochMs = e.timestampEpochMs;
        dto.isUndone = true;
        dto.isCurrent = false;
        out.push_back(std::move(dto));
    }
    return out;
}

bool EditorTransactionBus::JumpToHistoryCount(std::size_t targetUndoCount) {
    if (targetUndoCount > TotalHistoryCount()) {
        return false;
    }
    BreakCoalesceChain();
    if (targetUndoCount == undoStack_.size()) {
        return true;
    }
    while (undoStack_.size() > targetUndoCount) {
        if (!Undo()) return false;
    }
    while (undoStack_.size() < targetUndoCount) {
        if (!Redo()) return false;
    }
    return true;
}

bool EditorTransactionBus::JumpToHistoryIndex(int targetIndex) {
    if (targetIndex < 0) {
        return JumpToHistoryCount(0u);
    }
    return JumpToHistoryCount(static_cast<std::size_t>(targetIndex) + 1u);
}

MoveAssetCommand::MoveAssetCommand(
    AssetDatabase& assetDb,
    std::string oldRelPath,
    std::string newRelPath,
    PathRewriteCallback onMovedCallback)
    : assetDb_(assetDb),
      oldRelPath_(std::move(oldRelPath)),
      newRelPath_(std::move(newRelPath)),
      onMovedCallback_(std::move(onMovedCallback)) {}

bool MoveAssetCommand::PerformMove(const std::string& fromRel, const std::string& toRel) {
    const bool wasWatching = assetDb_.IsWatcherRunning();
    if (wasWatching) assetDb_.StopBackgroundWatcher();
    bool moved = assetDb_.MoveAsset(fromRel, toRel, nullptr);
    if (moved && !assetDb_.UpdateAssetPathReferences(fromRel, toRel, nullptr)) {
        (void)assetDb_.MoveAsset(toRel, fromRel, nullptr);
        moved = false;
    }
    if (moved && onMovedCallback_) onMovedCallback_(fromRel, toRel);
    if (wasWatching) assetDb_.StartBackgroundWatcher();
    return moved;
}

bool MoveAssetCommand::Execute() {
    return PerformMove(oldRelPath_, newRelPath_);
}

void MoveAssetCommand::Undo() {
    (void)TryUndo();
}

bool MoveAssetCommand::TryUndo() {
    return PerformMove(newRelPath_, oldRelPath_);
}

} // namespace aero_studio
