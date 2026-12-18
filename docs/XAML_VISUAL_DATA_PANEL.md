# Visual design-time Data Panel

Open **Data > Data Panel** on an XAML design document, or use the Data Panel button in the Sample Data Inspector. Each preset has a draft for the current document. Select an object or list to add fields/items, or select a string, number, or boolean to edit its value. Removing a field/item affects the draft until you save. Add types include string, number, boolean, object, list and null; changing an existing node's type requires deleting it and adding another. The panel uses JSON data (not generated .rs classes or an enforced runtime schema).

- **Preview Draft** lets existing supported DataContext bindings/item templates consume the draft on the design artboard. Stop Preview returns to the saved/preset view. It never rewrites XAML, changes Play's DataContext, or saves any files.
- **Save Dataset** publishes only the active document's selected preset under `ui/SampleData/<project-relative-xaml>/<preset>.json`. An existing cache/flat file/shared preset can seed a new private dataset, but is not replaced. An externally changed target or seed is refused; use **Discard / Reload**. An existing JSON tab may also require reload after a panel save.
- Edits preserve untouched JSON bytes, including key order, escapes, and exact numeric spelling. Invalid JSON, duplicate keys, or datasets above 256 KiB, 512 nodes or 24 nesting levels are not editable in the panel. Use the existing source editor for advanced cases. Draft scope is the open XAML document and preset; closing the document or project discards its in-memory drafts.

Automatic drag-generated controls, runtime schema/enum generation, and arbitrary binding expressions are not part of this slice. Use the existing Binding Builder for runtime bindings.
