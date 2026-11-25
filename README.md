# AeroStudio & AeroEngine

Self-hosted 2D/3D standard game engine kernel (`AeroEngine`) and integrated workbench (`AeroStudio`) built on top of **RealScript**, **RealScript-GamePack**, and **AeroGUI2** (delivering ADR 01–10 and Phase 0–4 end-to-end).

## Architectural Targets

| Target | RTTI | Dependencies | Subsystems |
| :--- | :--- | :--- | :--- |
| `aero_engine` (`AeroStudio::Engine`) | **Disabled (`/GR-` / `-fno-rtti`)** | `RealScript::GameRuntime`, `AeroGUI::aerogui_host`, `opengl32` | `LightRhi` (OpenGL 3.3+ zero-copy FBO + deterministic CPU software RHI & per-pixel EntityID picking), zero-dependency glTF 2.0 (`.gltf`/`.glb`) loader, deterministic `.ascene` & Text-OFPA sharded scene/prefab serializer + subtree prefab extractor, multi-track `Sequencer` (`.aseq` Cubic Bezier / Sprite / Hitbox / Script Events), `WorldRenderer`, and `EngineWorld`. |
| `aero_studio_core` (`AeroStudio::EditorCore`) | Enabled (`/GR`) | `aero_engine`, `RealScript::GameSdk`, `RealScript::Tooling`, `RealScript::Extensibility`, `RealScript::AotSupport`, `AeroGUI::aerogui_app`, `AeroGUI::aerogui_compiler` | Coalescing `EditorTransactionBus` (Undo/Redo), hybrid GUID `AssetDatabase` + Prefab Isolation Mode + Win32 `ReadDirectoryChangesW` async watcher + `.aerocache` thumbnails, dual-domain isolated `PieSessionController` (~1.1ms stateful `HotReload`, `Keep Play Changes`, `[ExecuteInEditMode]` `instructionBudget` sandbox), in-process `LanguageService`, lossless bidirectional `XamlSplitDesignerSession`, three-domain `.agraph` compiler (FSM `.g.rs`, BehaviorTree `.g.rs`, PBR Shader GLSL 330), `TearOffWindowManager`, `FrameProfilerAndRewind` (`RSBS` time-travel scrubbing), and `ProjectAotPackager` (reachability cook + MIR dead-code pruning + C++17 AOT + `ModHost` Workshop Mod bundle). |
| `aero_studio` | Enabled (`/GR`) | `aero_studio_core` + staged `aerogui_stdlib.dll` | Self-hosted desktop & headless workbench (`ui/StudioShell.xaml` + `ui/StudioShell.rs`). |

## Build & Verify (5 CTest Suites)

```powershell
cmake -S . -B build
cmake --build build --config Release --parallel 8
ctest --test-dir build -C Release --output-on-failure -V

# Headless smoke verification on bundled 2D & 3D sample projects
./build/Release/aero_studio.exe --headless-smoke --project examples/3d_physics_playground
./build/Release/aero_studio.exe --headless-smoke --project examples/2d_platformer
```
