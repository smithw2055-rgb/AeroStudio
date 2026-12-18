# XAML Path vertex editing and 9-slice

**Direct Selection (A)** exposes endpoint handles only for a live, fixed-size
`Path` inside a `Canvas`, with `Stretch="None"`, no additional visual
transform or perspective, and unscaled geometry within its layout rectangle.
The supported literal grammar is explicit absolute `M L C Q Z` commands
(lowercase `z` is also allowed), with separated decimal/exponent numbers.
Only endpoint coordinates are edited; Bézier control points, command layout,
attribute quoting, and closure remain unchanged. A click doesn't modify source;
a committed move has one undo step. A selection, document, zoom or mapping
change cancels a drag.

Other paths remain editable in XAML code. In particular, no handles are added
for bindings or object-element geometry, implicit/repeated parameter groups,
relative commands, arcs, fitted paths or paths whose live geometry cannot be
verified.

**9-slice is deferred:** the current AeroGUI2 XAML schema/compiler and Image/Border
renderer have no 9-slice property or nine-region sampling contract. The Scene/
sprite-atlas 9-slice tooling is a distinct feature. AeroStudio does not offer
XAML guide or Inspector authoring for the unsupported attribute; any existing
literal is left untouched in source. Before adding an editor, establish the
runtime property (source pixels, crop/atlas coordinates, clamping policy),
compiler/loader parity, renderer behavior for small destinations and DPI,
and render evidence on both Software and the shipping GPU backend.
