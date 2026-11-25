# AeroStudio & AeroEngine

Self-hosted 2D/3D game engine kernel (`AeroEngine`) and integrated desktop/headless workbench (`AeroStudio`) built on **RealScript**, **RealScript-GamePack**, and **AeroGUI2** (delivering ADR 01–10 and Phases 0–9 end-to-end).

## Architectural Targets

| Target | RTTI | Dependencies | Subsystems |
| :--- | :--- | :--- | :--- |
| `aero_engine` (`AeroStudio::Engine`) | **Disabled (`/GR-` / `-fno-rtti`)** | `RealScript::GameRuntime`, `AeroGUI::aerogui_host`, `opengl32` | Zero-RTTI shippable runtime kernel: `LightRhi` (OpenGL 3.3 Core MRT FBO + deterministic CPU Software rasterizer parity, per-pixel EntityID picking, 2D texture cache, 2048px PCF / 512px SW directional shadow maps, multi-light PBR with up to 8 point lights & 4 spot lights, procedural skybox, exponential fog, ACES filmic tonemapping, custom GLSL 330 material shaders, Lit/Unlit/Wireframe/Normals/EntityIdDebug shading modes), zero-dependency `TextureLoader` (PNG RFC 1951 DEFLATE, BMP, TGA, PPM/PGM, base64 Data URIs), `.amat` `MaterialAsset`, glTF 2.0 (`.gltf`/`.glb` multi-node hierarchies & textures), deterministic `.ascene` & Text-OFPA sharded scene/prefab serializer + subtree prefab extractor, `WorldRenderer` (World/Local/Plane/Center/2D-Sprite gizmos, orientation cube, collider/camera/light wireframes), `DeterministicPhysics` (2D/3D rigid bodies, continuous sub-stepping, impulse & raycast queries, deterministic state hashing), `AudioEngine` (WAV/OGG PCM + procedural clip synthesis, Master/Music/SFX/Voice buses, 3D spatial attenuation/panning, WASAPI/headless mixer), `Sequencer` (`.aseq` Cubic Bezier / Sprite / Hitbox / Script Events), `InputMap`, Signals, and `EngineWorld`. |
| `aero_studio_core` (`AeroStudio::EditorCore`) | Enabled (`/GR`) | `aero_engine`, `RealScript::GameSdk`, `RealScript::Tooling`, `RealScript::Extensibility`, `RealScript::AotSupport`, `AeroGUI::aerogui_app`, `AeroGUI::aerogui_compiler` | Coalescing `EditorTransactionBus` (Undo/Redo + rich `ReparentEntityCommand`, `AttachScriptCommand`/`DetachScriptCommand`, `ToggleBuiltInComponentCommand`, `TilemapPaintCommand`, `MultiEntityPropertyCommand`) & `SelectionSet`, hybrid GUID `AssetDatabase` 2.0 (CRUD, `.amat`/`.aseq`, bidirectional Reference Viewer, safe-delete impact analysis, Prefab Isolation Mode, Win32 `ReadDirectoryChangesW` async watcher, `.aerocache/thumbs/` 64x64 RGBA thumbnails), dual-domain isolated `PieSessionController` (~2ms stateful `HotReload`, `Keep Play Changes`, `[ExecuteInEditMode]` `instructionBudget` sandbox), in-process `LanguageWorkbenchBridge` + `XamlSplitDesignerSession` + three-domain `.agraph` compiler (FSM `.g.rs`, BehaviorTree `.g.rs`, PBR Shader GLSL 330), Phase 8 interactive authoring controllers (`VisualGraphEditorController` FSM/BT/ShaderGraph + PIE live highlight + shader preview sphere, `SequencerEditorController` Dope Sheet/Bezier curve/Auto-Key, `TilemapBrushController` & `SpriteSheetSlicer`, `XamlDesignerController` 2.0 hit-test/8-handle adorner/surgical resize/9-control palette), `ScriptDebuggerSession` (conditional breakpoints, call stack, watch eval, stepping, embedded TCP DAP server, in-process LSP JSON-RPC bridge), `ProjectManager` (`.aeroproj` InputMap + 16x16 PhysicsLayers, `ProjectHubService` 4 project templates, async `GitStatusScanner`), `FrameProfilerAndRewind` (avg/p95/max telemetry + `RSBS` time-travel scrubbing & snapshot diff engine), `TearOffWindowManager` & `StudioCursorManager`, `ProjectAotPackager` (reachability cook, deterministic FNV-1a `.aeropak` VFS archive, MIR dead-code pruning, `Debug`/`Profile`/`ReleaseAot` presets, genuinely buildable standalone `/GR-` C++17 AOT package + `BuildShippableExecutable`, `ModHost` Workshop Mod bundler), and sandboxed self-hosted `EditorPluginRegistry` (`[MenuItem]`, `[CustomEditor]`, `[EditorPane]`). |
| `aero_studio` | Enabled (`/GR`) | `aero_studio_core` + staged `aerogui_stdlib.dll` | Self-hosted desktop workbench (`ui/StudioShell.xaml` + `ui/StudioShell.rs` with 4-language LTR/RTL localization, HiDPI per-monitor scaling, ShadingMode/Gizmos/Orientation Cube, 15 built-in component inspectors, Game Viewport + HUD overlay, integrated `Debugger` DockPane, graphical Profiler stacked bar chart + RSBS Diff, Project Hub & Settings, Quick Open `Ctrl+P`, Command Palette `Ctrl+Shift+P`, dock layout persistence, `Tools -> Plugins`) and headless CI/IDE CLI. |

## Build & Verify (9 CTest Suites)

```powershell
cmake -S . -B build `
  -DREALSCRIPT_BUILD_DIR=C:/Projects/RealScript/build `
  -DREALSCRIPT_GAMEPACK_BUILD_DIR=C:/Projects/RealScript-GamePack/build `
  -DAEROGUI2_BUILD_DIR=C:/Projects/AeroGUI2/build
cmake --build build --config Release --parallel 8
ctest --test-dir build -C Release --output-on-failure -V
```

### CTest Suites

1. `engine_slim_no_rtti_tests` — Strict `/GR-` zero-RTTI verification of `.ascene` 2k cold parse, glTF 2.0, PNG/TGA/BMP `TextureLoader`, `.amat` materials, OpenGL 3.3 Core & Software RHI parity (textures, shadow maps, multi-lights, custom GLSL shaders, gizmos, hit-testing).
2. `scene_prefab_undo_tests` — Nested `.ascene` prefabs, property overrides, Text-OFPA sharding, `EditorTransactionBus`, and `AssetDatabase`.
3. `pie_hotreload_and_tooling_tests` — Dual-domain PIE isolation, stateful sub-50ms `HotReload`, `[ExecuteInEditMode]` budget trapping, `LanguageService`, XAML DOM, and `.agraph` compilation.
4. `studio_e2e_headless_tests` — Full self-hosted UI E2E workbench tests across `examples/3d_physics_playground` and `examples/2d_platformer` (HiDPI, localization/RTL, shading modes, gizmos, orientation cube, outliner, 15-component inspector, prefab apply/revert, Game Viewport PIE input, Content Drawer safe-delete/refs/VCS, Debugger, Profiler stacked chart & RSBS diff, Project Hub/Text-OFPA, Editor Plugins sandbox, Quick Open / Command Palette, dock layout persistence).
5. `phase2_to_phase4_systems_tests` — Subtree prefab extraction, Prefab Isolation Mode, Win32 async file watcher, BehaviorTree & PBR Shader `.agraph` compilers, `Sequencer`, multi-window tear-off, `RSBS` time-travel rewind, C++17 AOT cook, and Workshop Mod bundling.
6. `engine_runtime_physics_audio_tests` — Strict `/GR-` zero-RTTI verification of 2D/3D deterministic physics, spatial audio, `InputMap`, `EngineWorld` script bindings, and `.ascene` component auto-wiring.
7. `phase6_to_phase9_services_tests` — Rich undo commands & `SelectionSet`, `AssetDatabase` 2.0 CRUD/references/thumbnails, `ScriptDebuggerSession` (breakpoints, watch eval, stepping, TCP DAP, LSP JSON-RPC), `ProjectManager` (`.aeroproj`, templates, Git/FS status), profiler aggregates & `RSBS` snapshot diff, `.aeropak` integrity/tamper detection, and `EditorPluginRegistry`.
8. `phase8_authoring_controllers_tests` — Phase 8 & 7.3 interactive authoring controllers: `VisualGraphEditorController` (FSM/BT/ShaderGraph undoable editing, PIE live debug highlighting, live shader preview sphere), `SequencerEditorController` (Dope Sheet, Cubic Bezier curve sampler, Auto-Key, `.aseq`), `TilemapBrushController` & `SpriteSheetSlicer` (Brush/Eraser/RectFill/FloodFill/Eyedropper + `.import`), and `XamlDesignerController` 2.0 (live `AeroAppHost` bounds hit-testing, 8-handle adorner, surgical lossless resize, 9-control palette).
9. `phase9_shippable_build_and_plugins_tests` — Multi-preset (`Debug`/`Profile`/`ReleaseAot`) AOT cook & `.aeropak` asset verification on `examples/3d_physics_playground`, real standalone `/GR-` CMake configure/compile/link/smoke-run verification via `BuildShippableExecutable`, live sample `[MenuItem]`/`[CustomEditor]` plugin execution & budget trapping, and `aero_studio.exe` production CLI modes (`--export-aot`, `--export-mod`, `--dap-port`, `--lsp-stdio`).

## Production CLI Modes (`aero_studio.exe`)

```powershell
# Launch desktop workbench (with optional HiDPI, localization, RHI backend, and VS Code DAP server)
./build/Release/aero_studio.exe --project examples/3d_physics_playground --lang en --rhi-backend auto --dap-port 4711

# Headless workbench smoke test on bundled 3D & 2D showcase projects
./build/Release/aero_studio.exe --headless-smoke --project examples/3d_physics_playground
./build/Release/aero_studio.exe --headless-smoke --project examples/2d_platformer

# Headless CI one-click C++17 AOT cook + .aeropak packaging (presets: debug | profile | release)
./build/Release/aero_studio.exe --export-aot ./dist/playground_ship --preset release --project examples/3d_physics_playground

# Headless Workshop Mod bundle export (validated via RealScript ModHost)
./build/Release/aero_studio.exe --export-mod ./dist/sample_mod --mod-id workshop.playground_sample --project examples/3d_physics_playground

# Run RealScript Language Server over stdio (with Aero.Engine ambient stubs preloaded for VS Code)
./build/Release/aero_studio.exe --lsp-stdio --project examples/3d_physics_playground
```

## Bundled Sample Projects

- **`examples/3d_physics_playground/`**: 3D PBR playground with `project.aeroproj`, `scenes/Playground3D.ascene`, `prefabs/CratePrefab.ascene`, `materials/HeroMetal.amat`, `animations/HeroHover.aseq`, `graphs/EnemyPatrol.agraph`, `scripts/CrateMover.rs`, `scripts/z_StudioSamplePlugin.rs` (`[MenuItem]` & `[CustomEditor]`), and `ui/DebugHud.xaml`.
- **`examples/2d_platformer/`**: 2D orthographic tilemap & sprite platformer with `project.aeroproj`, `scenes/Level1.ascene`, `prefabs/Coin.ascene`, `animations/CoinSpin.aseq`, `scripts/Player2D.rs`, and `ui/HudOverlay.xaml`.
