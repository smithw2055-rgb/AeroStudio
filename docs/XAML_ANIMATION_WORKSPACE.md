# XAML animation workspace

- **Design** edits the base page. **Animate** puts **Outline** and **States & Clips** in the same left dock. Switching between these two views does not exit animation or change the recording target.
- The Timeline target picker also works while the timeline is maximized. It distinguishes **Base layout**, named visual-state groups, and storyboards in the current XAML scope.
- **Keyframes** is the time editor. Wheel scrolls rows, Ctrl+wheel zooms time, and Shift+wheel or middle drag pans. **Fit** fits the active state/clip, not a fixed three-second range. Drag the column separator for more label space. Full authored property paths are on hover.
- **Easing** auditions interpolation and sets the default for new tracks. **Edit Key Easing…** edits the selected authored key itself. The XAML editor does not present this interpolation graph as a property value curve.
- Dragging, adding or deleting keys or tracks first changes a draft. The enabled **Apply** button writes the scoped changes in one Undo step; **Cancel** reloads the authored tracks without modifying the file. Escape cancels the current captured gesture. Save the XAML separately when ready.
- Stage **Fit** follows the actual available canvas when the workspace changes size. Manual zoom or pan exits Fit; use the Stage Fit button to re-enable it.

The vector/Motion editor uses the same **Keyframes** terminology. Its separate **Value Curves** view represents property values over time, and **Easing** is a separate interpolation editor.
