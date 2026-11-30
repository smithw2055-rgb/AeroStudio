# AeroStudio (v0.2 — Decoupled Self-Hosted UI & RealScript Authoring Workbench)

`AeroStudio` is a hardware-accelerated, engine-agnostic project authoring workbench built on **AeroGUI2** (clean frozen baseline `b5da81f`, native D3D11/OpenGL/Software multi-backend RHI) and **RealScript** (VM, Stencil JIT, LSP, DAP, Extensibility Sandbox, and C++17 AOT).

All 2D/3D game runtime subsystems have been physically decoupled into the standalone sibling repository **`C:/Projects/AeroEngine`** (`aero_engine` `/GR-` zero-RTTI kernel + `aero_runtime_host.exe` Win32 Named Pipe JSON-RPC & DXGI Shared Texture host). `AeroStudio` links **zero** game-engine code and keeps **`AeroGUI2`** completely free of editor-specific invasive mutations.

---

## Modular Workbench Targets

| Layer / Target | Dependencies | Responsibilities |
| :--- | :--- | :--- |
| `aero_studio_foundation` (`AeroStudio::Foundation`) | `RealScript::GameSdk`, `RealScript::Tooling`, `AeroGUI::aerogui_app` | Coalescing `EditorTransactionBus` (Undo/Redo/History Jump), `EditorCommandBus`, `EditorDragDropService`, `KeybindingRegistry`, `AutoSaveService` (document crash-recovery snapshots), `ProjectValidator` & Quick Fixes, GUID `AssetDatabase` 2.0 (CRUD, Reference Viewer, Prefab Isolation, Win32 async watcher), `ProjectManager` (`.aeroproj` v2 with `startupXamlPath` / `runtimeExecutable`, `GitStatusScanner`), `ScriptDebuggerSession` (breakpoints, watch eval, TCP DAP, stdio LSP), `TearOffWindowManager`, and `StudioCursorManager`. |
| `aero_studio_bridge` (`AeroStudio::Bridge`) | `aero_studio_foundation`, `AeroGUI::aerogui_compiler`, `d3d11`, `dxgi` | Engine-decoupling SPI & runtime hosts: `ComponentSchemaRegistry` & `SchemaDocumentModel` (in-process Master Schema DOM, multi-select Mixed `—` state, Prefab overrides, Text-OFPA sharding), `StageBackdropSurface` (blueprint grids & reference image stage), `StandaloneUiPreviewRunner` (live interactive `AeroGUI2` + `RealScript` Play Mode sandbox), `ExternalProcessRuntimeBridge` (Win32 Named Pipe JSON-RPC + zero-copy D3D11 `OpenSharedResource` DXGI shared texture client), and `AssetPreviewRegistry` (PNG/BMP/TGA/PPM/WAV/glTF inspectors). |
| `aero_studio_authoring` (`AeroStudio::Authoring`) | `aero_studio_foundation`, `aero_studio_bridge`, `RealScript::Extensibility`, `RealScript::AotSupport` | `XamlDomEditorOps` (non-invasive `AeroStudio`-local XAML DOM `InsertChildAtIndexInPlace` / `WrapElementsInPlace` keeping `AeroGUI2` frozen), `XamlDesignerController` (grid rails, anchors, smart guides, live visual bounds), `LanguageWorkbenchBridge`, `VisualGraphEditorController` (FSM/BT `.g.rs` & analytical PBR ShaderGraph preview), `TimelineClip` & `SequencerEditorController` (`.aseq` Cubic Bezier / Dope Sheet / Auto-Key), `SpriteSheetSlicer`, `FrameProfilerAndRewind`, sandboxed `EditorPluginRegistry`, and `ProjectAotPackager` (`.aeropak` + standalone `/GR-` C++17 AOT & Mod bundler). |
| `aero_studio_core` (`AeroStudio::EditorCore`) | `aero_studio_foundation`, `aero_studio_bridge`, `aero_studio_authoring` | `StudioWorkbenchSession` self-hosted UI shell (`ui/StudioShell.xaml` + `ui/StudioShell.rs` + `ui/shell/*.rs`), defaulting pure UI projects to the `"ui"` XAML/Script authoring dock layout and `StandaloneUiPreviewRunner`, while seamlessly mounting external engine hosts when configured or attached via `--attach-pipe`. |
| `aero_studio` | `aero_studio_core` + staged `aerogui_stdlib.dll` | Self-hosted desktop workbench & CI CLI (`--project`, `--attach-pipe`, `--headless-smoke`, `--export-aot`, `--export-mod`, `--dap-port`, `--lsp-stdio`). |

---

## Build & Verify

### 1. Build & Test `AeroStudio` (Pure Workbench)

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

## CLI Usage (`aero_studio.exe`)

```powershell
# Open pure UI + RealScript interactive authoring project (uses StandaloneUiPreviewRunner on Play)
./build/Release/aero_studio.exe --project examples/hud_ui_workbench

# Attach AeroStudio to a running external AeroEngine runtime host over Named Pipe + DXGI Shared Texture
./build/Release/aero_studio.exe --project examples/3d_physics_playground --attach-pipe "\\.\pipe\aero_rt_demo"

# Headless workbench smoke test
./build/Release/aero_studio.exe --headless-smoke --project examples/hud_ui_workbench

# Headless C++17 AOT cook + .aeropak archive export
./build/Release/aero_studio.exe --export-aot ./dist/hud_aot --preset release --project examples/hud_ui_workbench

# Headless Workshop Mod bundle export
./build/Release/aero_studio.exe --export-mod ./dist/sample_mod --mod-id workshop.hud_sample --project examples/hud_ui_workbench

# RealScript Language Server over stdio
./build/Release/aero_studio.exe --lsp-stdio --project examples/hud_ui_workbench
```

## Architecture Reference

See [docs/ARCHITECTURE_ENGINE_DECOUPLING.md](docs/ARCHITECTURE_ENGINE_DECOUPLING.md) for the complete workbench/runtime decoupling specification, SPI contracts, Named Pipe JSON-RPC protocol, and cross-process DXGI shared texture pipeline.
