# AeroStudio (v0.2 — Decoupled Self-Hosted UI & RealScript Authoring Workbench)

`AeroStudio` is a hardware-accelerated, engine-agnostic project authoring workbench built on **AeroGUI2** (Motion extension enabled, native D3D11/OpenGL/Software multi-backend RHI) and **RealScript** (VM, Stencil JIT, LSP, DAP, Extensibility Sandbox, and C++17 AOT).

All 2D/3D game runtime execution subsystems live in the standalone sibling repository **`C:/Projects/AeroEngine`** (`aero_engine` `/GR-` zero-RTTI kernel + `aero_runtime_host.exe` Win32 Named Pipe JSON-RPC & DXGI Shared Texture host). `AeroStudio` executes game worlds out-of-process over IPC and only links the shared **`AeroEngine::Anim2D`** asset/codec library (plus packager/navigation header helpers), while keeping **`AeroGUI2`** free of editor-specific invasive mutations.

---

## Modular Workbench Targets

| Layer / Target | Dependencies | Responsibilities |
| :--- | :--- | :--- |
| `aero_studio_foundation` (`AeroStudio::Foundation`) | `RealScript::GameSdk`, `RealScript::Tooling`, `RealScript::Extensibility`, `RealScript::AotSupport`, `AeroGUI::aerogui_app`, `AeroGUI::aerogui_motion`, `AeroGUI::aerogui_compiler`, `AeroEngine::Anim2D` | Coalescing `EditorTransactionBus` (Undo/Redo/History Jump), `EditorCommandBus`, `EditorDragDropService`, `KeybindingRegistry`, `AutoSaveService` (document crash-recovery snapshots), `ProjectValidator` & Quick Fixes, GUID `AssetDatabase` 2.0 (CRUD, Reference Viewer, Prefab Isolation, Win32 async watcher), `ProjectManager` (`.aeroproj` v2 with `startupXamlPath` / `runtimeExecutable`, `GitStatusScanner`), `ScriptDebuggerSession` (breakpoints, watch eval, TCP DAP, stdio LSP), `TearOffWindowManager`, and `StudioCursorManager`. |
| `aero_studio_bridge` (`AeroStudio::Bridge`) | `aero_studio_foundation`, `AeroGUI::aerogui_compiler`, `d3d11`, `dxgi` | Engine-decoupling SPI & runtime hosts: `ComponentSchemaRegistry` & `SchemaDocumentModel` (in-process Master Schema DOM, multi-select Mixed `—` state, Prefab overrides, Text-OFPA sharding), `StageBackdropSurface` (blueprint grids & reference image stage), `StandaloneUiPreviewRunner` (live interactive `AeroGUI2` + `RealScript` Play Mode sandbox), `ExternalProcessRuntimeBridge` (Win32 Named Pipe JSON-RPC + zero-copy D3D11 `OpenSharedResource` DXGI shared texture client), and `AssetPreviewRegistry` (PNG/BMP/TGA/PPM/WAV/glTF inspectors). |
| `aero_studio_authoring` (`AeroStudio::Authoring`) | `aero_studio_foundation`, `aero_studio_bridge`, `AeroGUI::aerogui_compiler`, `AeroEngine::Anim2D`, `RealScript::Extensibility`, `RealScript::AotSupport` | `XamlDomEditorOps` (non-invasive `AeroStudio`-local XAML DOM `InsertChildAtIndexInPlace` / `WrapElementsInPlace` keeping `AeroGUI2` frozen), `XamlDesignerController` (grid rails, anchors, smart guides, live visual bounds), `LanguageWorkbenchBridge`, `VisualGraphEditorController` (FSM/BT `.g.rs` & analytical PBR ShaderGraph preview), `TimelineClip` & `SequencerEditorController` (`.aseq` Cubic Bezier / Dope Sheet / Auto-Key), `MotionAuthoringController` / `Anim2DAuthoringController` / `MotionVectorExport` / `MotionBundlePublisher`, `TileSetDocument`, `SpriteSheetSlicer`, `FrameProfilerAndRewind`, sandboxed `EditorPluginRegistry`, and `ProjectAotPackager` (`.aeropak` + standalone `/GR-` C++17 AOT & Mod bundler). |
| `aero_studio_core` (`AeroStudio::EditorCore`) | `aero_studio_foundation`, `aero_studio_bridge`, `aero_studio_authoring` | `StudioWorkbenchSession` self-hosted UI shell (`ui/StudioShell.xaml` + `ui/StudioShell.rs` + `ui/shell/*.rs`), defaulting pure UI projects to the `"ui"` XAML/Script authoring dock layout and `StandaloneUiPreviewRunner`, while seamlessly mounting external engine hosts when configured or attached via `--attach-pipe`. |
| `aero_studio` | `aero_studio_core` + staged `aerogui_stdlib.dll` | Self-hosted desktop workbench & CI CLI (`--project`, `--attach-pipe`, `--headless-smoke`, `--export-player`, `--export-aot`, `--export-mod`, `--dap-port`, `--lsp-stdio`). |

---

## Build & Verify

### 1. Build & Test `AeroStudio` (Pure Workbench)

Use a matching AeroGUI2 build with both `aerogui_motion` and `aerogui_pkg_motion` built. Motion XAML uses `xmlns:motion="clr-namespace:Aero.UI.Motion;assembly=Aero.UI.Motion"` and `<motion:MotionView .../>`. The asset index still reads legacy unprefixed MotionView references; it does not migrate their XAML automatically.

```powershell
cmake -S . -B build `
  -DREALSCRIPT_BUILD_DIR=C:/Projects/RealScript/build `
  -DREALSCRIPT_GAMEPACK_BUILD_DIR=C:/Projects/RealScript-GamePack/build `
  -DAEROGUI2_BUILD_DIR=C:/Projects/AeroGUI2/build `
  -DAEROENGINE_BUILD_DIR=C:/Projects/AeroEngine/build
cmake --build build --config Release --parallel 8
ctest --test-dir build -C Release --output-on-failure -j 4
```

### 2. Build & Test Standalone `AeroEngine` (Sibling Repository)

```powershell
cmake -S C:/Projects/AeroEngine -B C:/Projects/AeroEngine/build `
  -DREALSCRIPT_BUILD_DIR=C:/Projects/RealScript/build `
  -DREALSCRIPT_GAMEPACK_BUILD_DIR=C:/Projects/RealScript-GamePack/build `
  -DAEROGUI2_BUILD_DIR=C:/Projects/AeroGUI2/build
cmake --build C:/Projects/AeroEngine/build --config Release --parallel 8
ctest --test-dir C:/Projects/AeroEngine/build -C Release --output-on-failure -j 4
```

---

## CLI Usage (Windows)

AeroStudio ships without sample games. A sibling StarCraft-R checkout is
optional. Without one, start the GUI to use Project Hub, or pass --project.
The real integration target is the existing starcraft_project (Byways and
Scorched Earth), not a cloned fixture.

~~~powershell
$project = '..\StarCraft-R\starcraft_project'
$studio = '.\build\Release\aero_studio.exe'
& $studio --project $project
& $studio --headless-smoke --project $project
& $studio --project $project --export-aot .\dist\rts --preset release
& $studio --project $project --lsp-stdio
~~~

Both Player and Native AOT include the entry scene. By default every
.ascene under scenes/ is also a cook root, including levels opened via code.
Use a nonempty project manifest array such as
~~~json
{"buildRoots":["scenes/Level2.ascene","textures/runtime-selected.png"]}
~~~
to replace that default set with explicit additional roots. Missing roots,
unreadable required payloads and invalid graph inputs fail export. The
[Windows publish checks](docs/PUBLISH_VERIFICATION.md) distinguish a
successful cook from a verified executable. Internal test data is not a
user-facing sample catalog and is never selected as the default project.

### Optional D3D11 terrain publishing (Windows)

Use a matching AeroEngine Player build. **Build & Publish** accepts one
optional **BC1 Terrain PNG** path (project relative, forward slashes) in
either Player or Native AOT mode. Leave it blank for portable PNG. The
field resets on reopening the dialog; it never changes project settings.
CLI equivalents, using separate output directories:

~~~powershell
$atlas = 'textures/terrain/scorched_exactmono128/Scorched_exactmono_128.png'
& $studio --project $project --export-player .\dist\portable
& $studio --project $project --export-player .\dist\bc1 --program-name AeroGame --d3d11-bc1 $atlas
& $studio --project $project --export-aot .\dist\bc1-aot --preset release --d3d11-bc1 $atlas
~~~

Player export runs the startup smoke check, not a visual test of every
scene. An AOT cook emits a build recipe, not a verified binary. The BC1
option requires a reachable, unshared TilemapGrid PNG under textures/terrain/
and a same-stem .dds. It does **not** encode arbitrary PNGs. Use an opaque,
single-level legacy DXT1 DDS, 4-aligned up to 16384 on either axis. The
publisher validates the header, block count, opacity and every decoded RGBA
texel against the PNG. Missing, stale or incompatible input fails the build.
Choose a clean output folder. Only the DDS bytes are shipped under the
original .png virtual key and GUID (also in AOT loose staging); there is no
second .dds entry. The authored scene and editor PNG remain unchanged.
Native BC1 sampling may round differently from the CPU reference.

## Documentation References

- [Windows standalone publish verification](docs/PUBLISH_VERIFICATION.md)
- [Vector & skeletal animation workbench guide](docs/VECTOR_ANIMATION_WORKBENCH.md)
- [Windows workbench release checks](docs/WINDOWS_WORKBENCH_RELEASE_CHECKS.md)
