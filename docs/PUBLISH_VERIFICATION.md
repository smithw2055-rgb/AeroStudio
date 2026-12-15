# Windows standalone publish verification

Build & Publish offers two different products. **Player** uses the prebuilt AeroEngine player and compiled bytecode; **Native AOT** generates C++ and requires an AeroEngine package exporting PlayerMain. Selecting Release in Player mode does not turn it into a native AOT build.

* Publishing uses the saved project startup scene, not the currently focused editor tab or unsaved edits. Save the startup scene and its gameplay assets before comparing PIE and standalone.
* A prebuilt package runs a headless smoke by default. Native **Compile Executable** runs a headless smoke after build; generating source without compiling does not prove the game runs.
* The verifier checks the launched player's runtime mode, original logical entry scene, entire mounted pak digest, entry count, frame count and runtime diagnostics. A zero exit code is not enough. Both Studio and AeroEngine must support the same Booted telemetry contract; rebuild mismatched versions rather than disabling the gate. The digest is a reproducibility check, not an authenticity signature.
* Native exports contain `ship.verify` (expected scene, entry count, pak digest) in the export root. Keep it when verifying generated sources. Previously generated exports without a verification contract must be recooked. Generated CMake will not manufacture a placeholder executable if PlayerMain is missing.
* For the separate Windows D3D11 presentation gate, set `runWindowedSmoke: true` and `smokeFrames: 120` in the `execute_build_publish` command's `extras`. With `mode: "aot"`, also set `buildExe: true`. This first checks the headless result, then runs `--windowed-frames 120` and requires 120 successful D3D11 presents. Use an interactive desktop, and compare the emitted timing measurements at the same resolution. A successful headless run is not frame-rate or input evidence.

For a selected artifact, use an explicit SDK build (and optionally an explicit `prebuiltPlayerExe` for Player mode), a fresh export directory and that export's executable. A windowed presentation smoke proves that frames were presented, not that gameplay decisions or every HUD control were correct.
