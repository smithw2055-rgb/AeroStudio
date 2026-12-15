# Windows workbench release checks

Run against one frozen Release build of Studio, its `Aero.UI.Workbench`
package, Engine host/Player and their dependencies. Do not swap files mid-run.
Use a short per-run TEMP path for Native AOT tests on Windows. A very deep
path can make MSBuild FileTracker fail to create nested .tlog files even
though the code compiles successfully under a shorter path.
Use a saved Byways project copied into a temporary directory and a matching
bytecode PAK. Do not use the only copy of a sample or an existing publish
directory as the output.

## Studio end-to-end

```powershell
.\tests\unified_workbench_e2e\run_e2e.ps1 --ValidateSuite --OutReport inventory.json
.\tests\unified_workbench_e2e\run_e2e.ps1 --Ids 'T3-PAIR-13,T2-F06-01,T2-F06-02,T2-F06-03' --OutReport critical.json
.\tests\unified_workbench_e2e\run_e2e.ps1 --Tier all --OutReport workbench-live.json
```

Use `--StudioRoot`, `--BuildDir` and `--E2EBuildDir` to point at the pinned
source, Release tools and stand-alone driver. `--ValidateSuite` and `--DryRun`
do not run the product. Keep pass, failure, blocked and format-only separate.
For debugger regressions, exercise the real `Hud.rs` button repeatedly:
validate the line, the current frame and Watch before continuing, then stop
while paused to check cleanup. Do not treat a visible editor breakpoint
marker as proof that the script stopped.

## Runtime and responsiveness

```powershell
.\build\Release\studio_workbench_e2e_tests.exe PlaySceneLatencySoftware split C:\Temp\Byways-test-copy
.\build\Release\studio_workbench_e2e_tests.exe PlaySceneLatencyD3D11 split C:\Temp\Byways-test-copy
.\build\Release\studio_workbench_e2e_tests.exe InspectorIncremental C:\Temp\Byways-test-copy
```

Run the D3D11 case on an interactive Windows desktop and check the reported
UI/render transport. For Outliner, compare hierarchy RPC counts and response
bytes for unchanged vs. changed rows, not just a single frame's latency.
A matching hierarchy revision omits all node rows; changed trees, reconnects,
and legacy or forced refreshes still fetch a full snapshot, not per-row deltas.
For lifecycle, sample Studio and the host separately at cold start, first
Play, settled Stop, and the next Play on the same project, backend, size and
number of iterations. Record process Private Bytes separately from WDDM
dedicated/shared/committed usage. Use a cleanly exited host and no overlapping
GPU benchmarks. A high but flat value after Stop is retention, not proof of
a leak; compare the next Play time before deciding which cache to discard.

## Packaged Player

Use the `engine_cooked_checkpoint_parity` CTest gate in AeroEngine for
paused host ↔ Bytecode Player parity with and without a camera input. This
checks normalized entity transforms and exported authored fields, not full
VM state. The [publish verification](PUBLISH_VERIFICATION.md) has separate
checks for a packaged executable and actual D3D11 presents. When testing
opt-in resource staging or background PNG decode, also exercise the default
path, use a cold cache and a warm cache separately, and allow for intentionally
late textures in initial frames. Compare captures after textures settle.