# Windows standalone publish verification

Build & Publish offers two different products. **Player** uses the prebuilt AeroEngine player and compiled bytecode; **Native AOT** generates C++ and requires an AeroEngine package exporting PlayerMain. Selecting Release in Player mode does not turn it into a native AOT build.

* Publishing uses the saved project startup scene, not the currently focused editor tab or unsaved edits. Save the startup scene and its gameplay assets before comparing PIE and standalone.
* A prebuilt package runs a headless smoke by default. Native **Compile Executable** runs a headless smoke after build; generating source without compiling does not prove the game runs.
* The verifier checks the launched player's runtime mode, original logical entry scene, entire mounted pak digest, entry count, frame count and runtime diagnostics. A zero exit code is not enough. Both Studio and AeroEngine must support the same Booted telemetry contract; rebuild mismatched versions rather than disabling the gate. The digest is a reproducibility check, not an authenticity signature.
* Native exports contain `ship.verify` (expected scene, entry count, pak digest) in the export root. Keep it when verifying generated sources. Previously generated exports without a verification contract must be recooked. Generated CMake will not manufacture a placeholder executable if PlayerMain is missing.
* For the separate Windows D3D11 presentation gate, set `runWindowedSmoke: true` and `smokeFrames: 120` in the `execute_build_publish` command's `extras`. With `mode: "aot"`, also set `buildExe: true`. This first checks the headless result, then runs `--windowed-frames 120` and requires 120 successful D3D11 presents. Use an interactive desktop, and compare the emitted timing measurements at the same resolution. A successful headless run is not frame-rate or input evidence.

For a selected artifact, use an explicit SDK build (and optionally an explicit `prebuiltPlayerExe` for Player mode), a fresh export directory and that export's executable. A windowed presentation smoke proves that frames were presented, not that gameplay decisions or every HUD control were correct.

## Startup UserControl and button event

Run `bridge_spi_and_ipc_host_tests.exe UserControlEvent` for the fast Live and compiled-image check. To include publishing, run this opt-in Windows test from the Studio build's Release directory:

```powershell
.\bridge_spi_and_ipc_host_tests.exe PublishedUserControlEvent
```

The test creates a disposable scene with the same `Shop.Inventory` XAML and RealScript. It verifies the prebuilt Player launch, builds and verifies the native executable, and checks the mounted package contents separately. For **each** staged package it reads `ui/hud.arbc` without supplying a root class hint, injects a pointer press and release on `Equip` in a headless HUD host, and requires `OnEquip` to change `Hits` from 0 to 1. This is not a Win32 window-input or controller test. Native AOT applies to the game runtime; the HUD is still an ARBC program in both modes.

Pass an AeroEngine build directory after `PublishedUserControlEvent` to select both its CMake package for native linking and its `Release/aero_player.exe` (or single-config `aero_player.exe`). A missing explicit player fails the check instead of silently using another SDK. Rebuild PlayerMain against matching AeroGUI2 headers and libraries after ABI changes. A stale PlayerMain can crash even after producing a correct frame; do not treat a screenshot as a verified launch.

For a manual Win32 input check, append `--keep-fixture` as the final argument. The test prints both executable paths and retains the disposable project and builds under the Studio build directory's `temp` folder. Launch each printed executable separately with `--windowed`. The label below **Equip** should read **Hits: 0** at startup, **Hits: 1** after one click, and **Hits: 2** after a second click. A hover color change alone is not evidence of handler execution. The automated host checks also verify the label after the first click; they do not drive these windows.

### Keyboard traversal in the published Player

Use `--keyboard-fixture` **instead of** `--keep-fixture` to retain a three-button variant. The default test and the mouse-only `--keep-fixture` remain unchanged.

```powershell
.\bridge_spi_and_ipc_host_tests.exe PublishedUserControlEvent C:\Projects\AeroEngine\build\hud-input-motion --keyboard-fixture
```

Replace the SDK path with the build under test. Each staged HUD must pass the pointer assertion and injected key checks in a **headless** host. This checks the packaged controls and handlers, not the Win32 message path.

For window verification, launch each printed executable separately with `--windowed`. Start at **Hits: 0** without clicking a control. In the actual game window (HWND), verify each step:

| Input | Activated button | Expected Hits |
| --- | --- | ---: |
| Tab, Enter | Equip (+1) | 1 |
| Tab, Space | Use (+10) | 11 |
| Shift+Tab, Enter | Equip (+1) | 12 |
| Shift+Tab, Space | Drop (+100), wrapping backward | 112 |
| Click Equip | Equip (+1) | 113 |

Check the visible count after each activation and close the window before testing the next export. An ARBC-only test, a focus highlight, a successful present, or testing only one executable is not evidence that both Player window procedures routed the keys. These keyboard checks do not verify a physical controller.

### Headless Windows Player input gate (test SDK only)

`bridge_spi_and_ipc_host_tests.exe UserControlKeyboard` is the quick navigation check.
It covers the compiled HUD and Studio Live through the input bridge, including
backward Tab traversal, wraparound, and the click-handler label. It does not
launch or inject input into desktop windows.

For the full check, use an isolated AeroEngine Windows test build configured with
`-DAEROENGINE_BUILD_TESTS=ON -DAEROENGINE_HUD_INPUT_PROBE=ON`. Rebuild
`aero_player` in Release, then run the following from the Studio root with a
matching Release build of `bridge_spi_and_ipc_host_tests`:

```powershell
.\tests\Run-PublishedHudInput.ps1 -StudioBuild .\build\motion-abi -EngineBuild ..\AeroEngine\build\hud-input-motion
```

This exports and retains a new keyboard fixture, then runs **both** generated
executables headless. The gate checks each executable's mode and original pak
digest, then verifies ten frames per input sequence, including duplicate keydown suppression,
no HUD key leakage to gameplay, the label transitions in the table above, and
new HUD rasters on changed labels. It uses the same Win32 key-message decoder
and HUD pointer dispatch as the window, with synthetic message parameters and
modifiers. The second run feeds synthetic XInput snapshots (D-pad/A) through
the same gamepad edge filter and HUD router. Initial held buttons, held repeats
and reconnection must not click; new presses yield 0 -> 1 -> 11 -> 12.
It does not test OS focus, GetKeyState, window presentation, or a
physical controller. Use the manual check above for desktop input. The probe
is off by default; do not ship an instrumented test build.

Manual Windows controller check: focus the game window (or click the background
inside the Studio Game/Live viewport). Press D-pad Down, A, Down, A, Up, A:
the three-button fixture should show 1, 11, 12 in sequence. Hold A, switch to
another app, return, disconnect and reconnect while held; there must be no extra
activation until release and a new press. This is HUD navigation only: it does
not map sticks, B, or movement actions to gameplay.
