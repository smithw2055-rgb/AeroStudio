# AeroStudio & AeroEngine

Self-hosted 2D/3D standard game engine kernel (`AeroEngine`) and integrated workbench (`AeroStudio`) built on top of **RealScript**, **RealScript-GamePack**, and **AeroGUI2**.

## Architectural Targets

| Target | RTTI | Dependencies | Purpose |
| :--- | :--- | :--- | :--- |
| `aero_engine` (`AeroStudio::Engine`) | **Disabled (`/GR-` / `-fno-rtti`)** | `RealScript::GameRuntime`, `AeroGUI::aerogui_host`, `opengl32` | Shippable zero-RTTI 2D/3D engine kernel: `LightRhi` (OpenGL 3.3+ zero-copy FBO + deterministic CPU software RHI & per-pixel EntityID picking), zero-dependency glTF 2.0 (`.gltf`/`.glb`) loader, deterministic `.ascene` & Text-OFPA sharded scene/prefab serializer, `WorldRenderer`, and `EngineWorld`. |
| `aero_studio_core` (`AeroStudio::EditorCore`) | Enabled (`/GR`) | `aero_engine`, `RealScript::GameSdk`, `RealScript::Tooling`, `AeroGUI::aerogui_app`, `AeroGUI::aerogui_compiler` | Coalescing `EditorTransactionBus` (Undo/Redo), hybrid GUID `AssetDatabase` + reverse reference impact analyzer, dual-domain isolated `PieSessionController` (~1.1ms stateful `HotReload`, `Keep Play Changes`, `[ExecuteInEditMode]` `instructionBudget` sandbox), in-process `LanguageService`, lossless bidirectional `XamlSplitDesignerSession`, and `.agraph` -> `.g.rs` state machine compiler. |
| `aero_studio` | Enabled (`/GR`) | `aero_studio_core` + staged `aerogui_stdlib.dll` | Self-hosted desktop & headless workbench (`ui/StudioShell.xaml` + `ui/StudioShell.rs`). |

## Build & Verify

```powershell
cmake -S . -B build
cmake --build build --config Release --parallel 8
ctest --test-dir build -C Release --output-on-failure -V

# Headless smoke verification on bundled 2D & 3D sample projects
./build/Release/aero_studio.exe --headless-smoke --project examples/3d_physics_playground
./build/Release/aero_studio.exe --headless-smoke --project examples/2d_platformer
```
