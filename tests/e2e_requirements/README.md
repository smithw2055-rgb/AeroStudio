# AeroStudio Requirements-Driven E2E Test Harness

This directory contains the completely isolated, opaque-box, requirement-driven End-to-End (E2E) test harness for AeroStudio. It never modifies `c:\Projects\AeroStudio\CMakeLists.txt`, `c:\Projects\AeroStudio\build\`, `src/`, `include/`, `apps/`, `ui/`, or `examples/`.

---

## Directory Layout

```text
tests/e2e_requirements/
├── run_e2e.ps1                         # PowerShell 5.1+ entrypoint (accepts --Flag and -Flag)
├── runner/
│   ├── e2e_runner.py                   # Discovery, filtering, isolated execution, report writer
│   ├── schema.py                       # Strict *.e2e.json manifest validator (--ValidateSuite)
│   ├── workspace.py                    # Isolated %TEMP%/aerostudio_e2e/<run_id>/<test_id>/ws cloner
│   └── assertions.py                   # Exit code, stdout/stderr, JSON, XML/UTF-8, file, driver state assertions
├── cpp_driver/
│   ├── CMakeLists.txt                  # Standalone CMake project building ONLY into c:\Projects\AeroStudio\build_e2e\
│   ├── aero_e2e_driver.cpp             # Action-scripted headless StudioWorkbenchSession driver
│   └── aero_engine_rtti_probe.cpp      # /GR- zero-RTTI compile + link probe against aero_engine.lib
├── fixtures/
│   ├── minimal_3d_project/             # Minimal .aeroproj, .ascene, .amat, .aseq, .agraph
│   ├── minimal_2d_project/             # Minimal 2D .aeroproj, .ascene, .aseq
│   ├── broken_links_project/           # Intentionally broken refs for ProjectValidator tests
│   └── plugins/
│       ├── valid_sample_plugin/        # Valid plugin.json + main.rs
│       ├── malformed_plugin/           # Invalid plugin.json for negative tests
│       ├── sandbox_escape_plugin/      # Narrow permissions + path traversal attempt
│       └── budget_trap_plugin/         # Small instruction budget + infinite loop
├── tier1/                              # Core functional tests (>=5 per feature area)
│   ├── infra/
│   ├── core_ux/
│   ├── authoring_safety/
│   ├── plugins_sandbox/
│   └── integration/
├── tier2/                              # Boundary, corner, negative/invalid input tests
│   ├── core_ux/
│   ├── authoring_safety/
│   ├── plugins_sandbox/
│   └── integration/
├── tier3/                              # Pairwise combinatorial tests
│   └── integration/
└── tier4/                              # Realistic end-to-end application workflows
    └── integration/
```

---

## Runner CLI (`run_e2e.ps1`)

Both `--Flag` (POSIX style) and `-Flag` (PowerShell style) are accepted on PowerShell 5.1+:

```powershell
# Validate all manifests (exits 0 even if M2-M5 folders are empty or build/Release is absent)
& tests/e2e_requirements/run_e2e.ps1 --ValidateSuite --DryRun --OutReport build_e2e/validate_report.json

# Build standalone cpp_driver into build_e2e/ and run baseline infra smoke tests
& tests/e2e_requirements/run_e2e.ps1 --BuildDriver --Tier 1 --Suite infra --OutReport build_e2e/smoke_report.json

# Run filtered tests and keep temp workspaces on failure
& tests/e2e_requirements/run_e2e.ps1 -Tier 1,2 -Suite core_ux -Filter T1-CORE -KeepWorkspacesOnFailure
```

| Flag | Default | Description |
|---|---|---|
| `--Tier <1\|2\|3\|4\|all>` | `all` | Comma-separated tiers to run |
| `--Suite <suites\|all>` | `all` | Comma-separated suites (`infra`, `core_ux`, `authoring_safety`, `plugins_sandbox`, `integration`, `all`) |
| `--BuildDir <path>` | `c:\Projects\AeroStudio\build\Release` | Prebuilt AeroStudio Release binaries |
| `--StudioRoot <path>` | `c:\Projects\AeroStudio` | AeroStudio repository root |
| `--E2EBuildDir <path>` | `c:\Projects\AeroStudio\build_e2e\Release` | Standalone `cpp_driver` Release binaries |
| `--CMakeBinDir <path>` | VS18 CMake bin dir | Directory containing `cmake.exe` |
| `--BuildDriver` | off | Configures & builds `cpp_driver/` into `c:\Projects\AeroStudio\build_e2e\` (Release) |
| `--DryRun` | off | Validates manifests and prints execution plan without executing tests |
| `--ValidateSuite` | off | Strict schema, unique ID, directory alignment, and fixture existence check |
| `--Filter <pattern>` | empty | Case-insensitive substring or glob against ID, title, feature area, or path |
| `--KeepWorkspacesOnFailure` | off | Preserves `%TEMP%/aerostudio_e2e/...` clone when a test fails |
| `--OutReport <path>` | empty | Writes structured JSON execution report |

Exit codes: `0` = all selected tests passed/valid; `1` = one or more test failures; `2` = CLI/schema/harness error.

---

## Declarative Test Schema (`*.e2e.json`)

Every test file must live under `tier<N>/<suite>/` matching its `"tier"` and `"suite"` fields, with a globally unique `"id"`.

```json
{
  "schema_version": 1,
  "id": "T1-CORE-001",
  "title": "Descriptive test title",
  "tier": 1,
  "suite": "core_ux",
  "feature_area": "Feature Area Name",
  "requirement_refs": ["ORIGINAL_REQUEST.md#R2", "PROJECT.md#9"],
  "kind": "cli_process",
  "requires_driver": false,
  "pending_feature": false,
  "timeout_sec": 30,
  "workspace": {
    "clone_from": "fixtures/minimal_3d_project",
    "overlay_dir": null,
    "extra_files": {}
  },
  "steps": [
    {
      "name": "step_name",
      "type": "exec",
      "executable": "${BUILD_DIR}/aero_studio.exe",
      "args": ["--headless-smoke", "--project", "${WORKSPACE}"],
      "expected_exit_code": 0,
      "assert_stdout_contains": ["Headless smoke OK"]
    }
  ],
  "assertions": [
    { "type": "file_not_modified_in_repo", "paths": ["fixtures/minimal_3d_project"] }
  ]
}
```

### Supported Placeholders
`${WORKSPACE}`, `${STUDIO_ROOT}`, `${BUILD_DIR}`, `${E2E_BUILD_DIR}`, `${CMAKE_BIN_DIR}`, `${FIXTURES_DIR}`, `${TEST_DIR}`, `${TEMP_DIR}`

### Supported Step Types (`steps[].type`)
1. `exec`: Launches `"executable"` with `"args"`, `"cwd"`, `"env"`, `"stdin"`, `"timeout_sec"`, `"expected_exit_code"` / `"expected_exit_codes"`, and stdout/stderr shorthand or `"assertions"`.
2. `headless_session`: Invokes `${E2E_BUILD_DIR}/aero_e2e_driver.exe` with `"actions"`, optional `"lang"`, `"rhi_backend"`, `"width"`, `"height"`, `"dpi_scale"`, and `"assertions"` (including `state_equals` / `state_contains`).
3. `python_check`: Runs inline `"code"` or `"script"` `.py` file under `sys.executable` with `AERO_WORKSPACE`, `AERO_STUDIO_ROOT`, `AERO_BUILD_DIR`, `AERO_E2E_BUILD_DIR`, `AERO_FIXTURES_DIR`.
4. `file_assert`: Evaluates `"assertions"` directly against files in `${WORKSPACE}`.

### Supported Assertion Types
- `stdout_contains`, `stdout_not_contains`, `stdout_regex`, `stderr_contains`, `stderr_not_contains`
- `file_exists`, `file_not_exists`, `bytes_min_size` (`min_bytes`), `text_contains`, `text_not_contains`
- `json_match` (`path`, optional `json_path`, plus `equals` / `contains` / `exists` / `min_length`)
- `xml_utf8_valid` (`path` or `paths`)
- `state_equals`, `state_contains` (`json_path`, `expected` / `equals` / `value` / `contains`)
- `file_not_modified_in_repo` (`paths`)

---

## `aero_e2e_driver.exe` Action Contract (M2–M5)

CLI flags: `--studio-root <dir> --project <dir> --actions <json> --out-state <json> [--lang <en|zh|jp|ar>] [--rhi-backend <auto|gl|sw>] [--width <px>] [--height <px>] [--dpi-scale <float>]`

Supported actions in `--actions`:
- `step_frames`: `{ "action": "step_frames", "count": 5, "dt": 0.016 }`
- `execute_command`: `{ "action": "execute_command", "command": "...", "expect_ok": true }`
- `set_language`: `{ "action": "set_language", "lang": "ar" }`
- `select_entity`: `{ "action": "select_entity", "entity_id": 2 }`
- `toggle_entity_selection`: `{ "action": "toggle_entity_selection", "entity_id": 2 }`
- `set_selected_entities`: `{ "action": "set_selected_entities", "entity_ids": [1, 2] }`
- `translate_selected`: `{ "action": "translate_selected", "dx": 1.0, "dy": 0.0, "dz": 0.0 }`
- `save_scene`: `{ "action": "save_scene" }`
- `save_dock_layout`: `{ "action": "save_dock_layout", "path": "..." }`
- `restore_dock_layout`: `{ "action": "restore_dock_layout", "path": "..." }`
- `inject_resize`: `{ "action": "inject_resize", "width": 1920, "height": 1080 }`
- `inject_pointer_move`: `{ "action": "inject_pointer_move", "x": 100, "y": 100, "modifiers": ["Ctrl"] }` (or `"element": "SceneViewport", "norm_x": 0.5, "norm_y": 0.5`)
- `inject_pointer_button`: `{ "action": "inject_pointer_button", "x": 100, "y": 100, "button": "left|right|middle", "down": true, "modifiers": 0 }` (also supports `"element"` + `"norm_x"`/`"norm_y"`)
- `inject_mouse_wheel`: `{ "action": "inject_mouse_wheel", "x": 100, "y": 100, "dx": 0, "dy": 1.0, "modifiers": 0 }` (also supports `"element"` + `"norm_x"`/`"norm_y"`)
- `inject_key`: `{ "action": "inject_key", "key": "W|Space|F2|...", "down": true, "modifiers": ["Shift"] }`
- `invoke_script`: `{ "action": "invoke_script", "target": "root", "method": "LocText", "args": ["BtnPlay", ""], "save_as": "var_name" }`
- `read_member`: `{ "action": "read_member", "target": "LayoutRoot", "member": "FlowDirection", "save_as": "flow_dir" }`
- `render_rgba_stats`: `{ "action": "render_rgba_stats", "width": 1440, "height": 860, "save_as": "rgba_stats" }`
- `rescan_plugins`: `{ "action": "rescan_plugins" }`
- `run_plugin_menu`: `{ "action": "run_plugin_menu", "menu_path": "Tools/E2E Valid Action", "expect_ok": true }`
- `active_scene_summary`: `{ "action": "active_scene_summary", "save_as": "scene" }`
- `console_entries`: `{ "action": "console_entries", "save_as": "console" }`

Output JSON (`--out-state`) contains top-level keys: `ok`, `language`, `flow_direction`, `window_width`, `window_height`, `viewport_rhi_width`, `viewport_rhi_height`, `viewport_draw_calls`, `selected_entity_ids`, `active_scene`, `console_entries`, `plugins`, `last_plugin_result`, `variables`, and `action_results`.
