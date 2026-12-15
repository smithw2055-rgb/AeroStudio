#pragma once

#include "aero_studio/motion/motion_editor_c_api.h"

#include <cmath>
#include <optional>
#include <vector>

namespace aero_studio {

// Uncommitted contour, in artboard coordinates. Pointer gestures change
// only this draft; a finished contour is a single asset transaction.
class MotionPenDraft {
public:
    using Anchor = motion_editor_path_anchor_t;
    enum class Press { Ignore, Place, Close };

    void Clear() noexcept {
        anchors_.clear();
        hover_.reset();
        dragging_ = false;
    }

    bool Pop() noexcept {
        if (anchors_.empty()) return false;
        anchors_.pop_back();
        hover_.reset();
        dragging_ = false;
        return true;
    }

    Press Down(float x, float y, float closeRadius, float duplicateRadius) {
        if (dragging_ || !ValidPoint(x, y)) return Press::Ignore;
        if (NearStart(x, y, closeRadius)) return Press::Close;
        if ((!anchors_.empty() && Near(anchors_.back(), x, y, duplicateRadius)) ||
            anchors_.size() >= 4096u) return Press::Ignore;
        anchors_.push_back({x, y, 0.0f, 0.0f});
        hover_.reset();
        dragging_ = true;
        return Press::Place;
    }

    bool Move(float x, float y, float handleThreshold) {
        if (anchors_.empty() || !ValidPoint(x, y)) return false;
        if (dragging_) {
            auto& a = anchors_.back();
            const bool corner = Near(a, x, y, handleThreshold);
            const float hx = corner ? 0.0f : x - a.x;
            const float hy = corner ? 0.0f : y - a.y;
            if (a.handle_x == hx && a.handle_y == hy) return false;
            a.handle_x = hx;
            a.handle_y = hy;
            return true;
        }
        if (hover_ && hover_->x == x && hover_->y == y) return false;
        hover_ = Anchor{x, y, 0.0f, 0.0f};
        return true;
    }

    bool Up(float x, float y, float handleThreshold) {
        if (!dragging_) return false;
        (void)Move(x, y, handleThreshold);
        dragging_ = false;
        return true;
    }

    bool NearStart(float x, float y, float radius) const noexcept {
        return anchors_.size() >= 3u && Near(anchors_.front(), x, y, radius);
    }

    const std::vector<Anchor>& Anchors() const noexcept { return anchors_; }
    const std::optional<Anchor>& Hover() const noexcept { return hover_; }
    bool IsDragging() const noexcept { return dragging_; }

private:
    static bool ValidPoint(float x, float y) noexcept {
        return std::isfinite(x) && std::isfinite(y) && std::fabs(x) < 1.0e7f && std::fabs(y) < 1.0e7f;
    }
    static bool Near(const Anchor& a, float x, float y, float radius) noexcept {
        const float dx = a.x - x;
        const float dy = a.y - y;
        return dx * dx + dy * dy <= radius * radius;
    }

    std::vector<Anchor> anchors_;
    std::optional<Anchor> hover_;
    bool dragging_ = false;
};

} // namespace aero_studio
