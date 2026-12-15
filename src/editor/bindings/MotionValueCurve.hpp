#pragma once

#include "aero_studio/editors/MotionAuthoringController.hpp"

namespace aero_studio::detail {

inline bool IsMotionValueCurve(const MotionTrackView& track) noexcept {
    using namespace aero::motion;
    if (track.valueKind != static_cast<std::uint8_t>(MotionTrackValueKind::Float) &&
        track.valueKind != static_cast<std::uint8_t>(MotionTrackValueKind::SpringFloat)) return false;
    if (track.vertexAnimation) return true;
    switch (static_cast<MotionPropTarget>(track.propTarget)) {
    case MotionPropTarget::X: case MotionPropTarget::Y: case MotionPropTarget::RotationRad:
    case MotionPropTarget::ScaleX: case MotionPropTarget::ScaleY: case MotionPropTarget::SkewX: case MotionPropTarget::SkewY:
    case MotionPropTarget::Opacity: case MotionPropTarget::Width: case MotionPropTarget::Height:
    case MotionPropTarget::BoneLength: case MotionPropTarget::StrokeWidth: case MotionPropTarget::PaintOpacity:
    case MotionPropTarget::TrimStart: case MotionPropTarget::TrimEnd: case MotionPropTarget::TrimOffset:
    case MotionPropTarget::CornerRadius: case MotionPropTarget::EffectRadius: case MotionPropTarget::EffectOpacity:
    case MotionPropTarget::StopOffset: case MotionPropTarget::ConstraintStrength:
        return true;
    default: return false; // Colors, slots, expressions and untyped custom channels stay in the Dope Sheet.
    }
}

} // namespace aero_studio::detail
