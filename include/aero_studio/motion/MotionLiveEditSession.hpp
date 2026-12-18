#pragma once

#include "aero_studio/motion/motion_editor_c_api.h"
#include "aero/motion/UnifiedMotionRuntime.hpp"
#include "aero/visual/VisualTree.hpp"

namespace aero::motion {

// Attaches an editor session directly to a live UnifiedMotionRuntime instance so
// MotionEditor_* LivePatch / Scrub / Probe calls operate on the live runtime in-process
// without adding any editor state to AeroGUI2 core structs.
[[nodiscard]] bool AttachMotionEditorToRuntime(
    motion_editor_session_t session,
    UnifiedMotionRuntime* runtime,
    MotionInstanceHandle handle) noexcept;

// Extension slots are shared by all visual extensions. Return an invalid handle
// unless the current node and instance generations both belong to Motion.
[[nodiscard]] MotionInstanceHandle ResolveMotionEditorInstance(
    const VisualWorld& world, VisualNodeId nodeId) noexcept;

// Convenience helper: attaches directly to a Motion scene node inside a live VisualWorld.
[[nodiscard]] bool AttachMotionEditorToVisualNode(
    motion_editor_session_t session,
    VisualWorld* world,
    VisualNodeId motionNodeId) noexcept;

// Detaches from any external runtime/VisualWorld back to standalone preview mode.
void DetachMotionEditor(motion_editor_session_t session) noexcept;

} // namespace aero::motion
