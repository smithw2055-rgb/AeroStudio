#pragma once

namespace aero_studio {
class StudioWorkbenchSession;

namespace detail {
// Only an explicit Undo/Redo command opens this scope. A cell-only tilemap
// delta can then report that no document structure or other pane changed.
class TilemapReplayUiScope final {
public:
    explicit TilemapReplayUiScope(const StudioWorkbenchSession* owner) noexcept
        : owner_(owner), previous_(current_) { current_ = this; }
    ~TilemapReplayUiScope() noexcept { current_ = previous_; }
    TilemapReplayUiScope(const TilemapReplayUiScope&) = delete;
    TilemapReplayUiScope& operator=(const TilemapReplayUiScope&) = delete;

    [[nodiscard]] bool CellsOnly() const noexcept { return cellsOnly_; }
    static void NoteCellsOnly(const StudioWorkbenchSession* owner) noexcept {
        if (current_ && current_->owner_ == owner) current_->cellsOnly_ = true;
    }
private:
    inline static thread_local TilemapReplayUiScope* current_ = nullptr;
    const StudioWorkbenchSession* owner_;
    TilemapReplayUiScope* previous_;
    bool cellsOnly_ = false;
};
} // namespace detail
} // namespace aero_studio
