# Unified Workbench executable acceptance

The 217 manifests cover infrastructure, general editor workflows and UI polish.
The ten retired showcase scenarios are not part of this count. Test-only assets
do not replace release acceptance: use the real sibling StarCraft-R project and
its tools/verify_rts_play.py and tools/verify_cooked_rts.py checks for that.

Run from the AeroStudio root. Run one native/window-driven batch at a time.
Set the report output under a run-specific temp directory. Do not modify source
while runtime cases are completing their repository-immutability checks.

```powershell
$run = Join-Path $env:TEMP 'aerostudio-e2e-acceptance'
New-Item -Path $run -ItemType Directory -Force | Out-Null

# Inventory and schema only; these are not passed runtime tests.
.\tests\unified_workbench_e2e\run_e2e.ps1 --ValidateSuite --DryRun --OutReport "$run\inventory.json"

# Release runtime coverage. Use --BuildDriver when required, or point --E2EBuildDir
# at a current isolated Release driver built against the selected --BuildDir.
.\tests\unified_workbench_e2e\run_e2e.ps1 --OutReport "$run\live.json"

# Focused workbench regression: selection, Inspector, preview and debugger.
.\tests\unified_workbench_e2e\run_e2e.ps1 --Ids T1-F06-03,T2-F06-02,T2-F06-03,T3-PAIR-05,T2-F17-03,T3-PAIR-13 --OutReport "$run\regression.json"

# Combine the inventory with live runs/retests in chronological order.
python .\tests\unified_workbench_e2e\runner\merge_coverage.py --inventory "$run\inventory.json" --report "$run\live.json" --report "$run\regression.json" --out "$run\coverage.json"
```

For serial shards, use `--Tier`/`--Milestone` or exact IDs and write separate
reports; pass each report to the merger in execution order. Do not append
schema or dry-run reports as live evidence. The live report is atomically
updated after each case and `complete` is true only after the batch finishes.
Until then, untouched live entries are `pending`. The merged inventory shows
those as `format-only`: the manifest parsed, but it has no runtime attempt.
`blocked` is a missing runtime prerequisite or an invalidated attempt;
`failed` records a failed execution or assertion. A retry records a new
attempt without erasing earlier evidence. `--KeepWorkspacesOnFailure` retains
fixture clones for diagnostics and can use significant disk space.
