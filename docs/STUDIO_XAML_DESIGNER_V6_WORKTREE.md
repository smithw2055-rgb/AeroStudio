# AeroStudio V6 工作树快照与提交建议

**只读盘点：2026-12-16 22:29（UTC+08:00）** · [V6 状态与验收](STUDIO_XAML_DESIGNER_V6_STATUS.md)

- 分支 `master`，基线 `7c4a8450a95a00bbbfff07095d8d9483121a78b8`，本地 `origin/master` 参照 ahead/behind **0/0**。没有执行网络 fetch，因此只说明盘点时本地的远端跟踪参照。
- **105 个已跟踪文件有未暂存修改，64 个未跟踪文件，暂存区为空，无冲突状态**。64 不含本次新建的状态页与本快照页，包含两页则为 66；原路线图本身是未跟踪草稿。
- 依据：`git status --short --branch --untracked-files=all`、`git diff --cached --name-only`、`git rev-list --left-right --count HEAD...@{upstream}`。不含被忽略的构建缓存。分类依据路径和已知用途，不判定任何未核实的修改归属；同一文件混有不同时期、不同任务的改动很常见。

## 建议后续提交边界（仅建议，未作任何暂存）

1. **源码/交易安全**：先审查 binding、namescope、文档开关和适用的 Canvas/资源/数据安全门禁。对于已存在的动作，优先保留可撤销、拒写或无损的回归。
2. **AeroStudio 可视化能力**：按 Canvas/Path/原生画笔与时间轴、交互与资源、诊断/Locale/Focus 和数据/组件分别拆有独立业务语义的改动及其测试。不要为凑提交数拆散同一源码读写契约及对应回归。
3. **文档与测试注册**：本状态、原草稿的新增链接及已确认相配套的 CTest 登记可合并到相关能力提交或最后的文档提交；不把用户未跟踪的规划稿自动并入任何代码提交。
4. **单独排查已存在的非 V6/混合工作**：Motion、发布工具、原生宿主和 Unified Workbench 规格许多改动本来就在工作树里。不要假定要随 V6 提交，也不要回退；另查每个 diff 的来源、依赖和验证范围。

`CMakeLists.txt`、`SessionCommandsXaml.cpp`、`SessionAuthors.cpp`、`StudioWorkbenchSession.hpp`、`RuntimeSessionBridges.cpp`、`ProjectAotPackager.cpp`、`CodeAndXamlPane.rs`、`XamlInspectorPane.rs` 与 `tests/studio_workbench_e2e_tests.cpp` 等是共享接点：日后审查到 **hunk**，不能仅按这份清单整文件暂存。

## 已跟踪且未暂存

### XAML/语言/壳相关（17）

- `include/aero_studio/editors/XamlDesignDataSynthesizer.hpp`
- `include/aero_studio/editors/XamlDesignerController.hpp`
- `include/aero_studio/editors/XamlLanguageService.hpp`
- `include/aero_studio/editors/XamlTemplateAndResourceService.hpp`
- `include/aero_studio/editors/XamlVsmAndStoryboardCodec.hpp`
- `src/editor/editors/XamlDesignDataSynthesizer.cpp`
- `src/editor/editors/XamlDesignerController.cpp`
- `src/editor/editors/XamlLanguageService.cpp`
- `src/editor/editors/XamlTemplateAndResourceService.cpp`
- `src/editor/editors/XamlVsmAndStoryboardCodec.cpp`
- `ui/Language-ar.xaml`
- `ui/Language-en.xaml`
- `ui/Language-jp.xaml`
- `ui/Language-zh.xaml`
- `ui/StudioShell.rs`
- `ui/shell/XamlHierarchyAndStatesPane.rs`
- `ui/shell/XamlInspectorPane.rs`

### 构建/编辑器接点与共享测试（24）

- `CMakeLists.txt`
- `apps/aero_studio/main.cpp`
- `include/aero_studio/bindings/StudioWorkbenchSession.hpp`
- `include/aero_studio/bridge/IRuntimeSessionBridge.hpp`
- `src/editor/bindings/SessionAssets.cpp`
- `src/editor/bindings/SessionAuthors.cpp`
- `src/editor/bindings/SessionCommands.cpp`
- `src/editor/bindings/SessionCommandsInspectors.cpp`
- `src/editor/bindings/SessionCommandsXaml.cpp`
- `src/editor/bindings/SessionLifecycle.cpp`
- `src/editor/bindings/SessionOutlinerInspector.cpp`
- `src/editor/bindings/SessionSafetyNet.cpp`
- `src/editor/bindings/SessionViewport.cpp`
- `src/editor/bridge/RuntimeSessionBridges.cpp`
- `src/editor/lang/LanguageWorkbenchBridge.cpp`
- `src/editor/publish/ProjectAotPackager.cpp`
- `tests/authoring_controllers_tests.cpp`
- `tests/bridge_spi_and_ipc_host_tests.cpp`
- `tests/foundation_and_schema_dom_tests.cpp`
- `tests/studio_workbench_e2e_tests.cpp`
- `ui/shell/ContentDrawerPane.rs`
- `ui/shell/ContextInspectors.rs`
- `ui/shell/DocumentStagePane.rs`
- `ui/shell/ViewportPane.rs`

### 其他或暂不归入 V6（64）

- `README.md`
- `docs/PUBLISH_VERIFICATION.md`
- `include/aero_studio/lang/LanguageWorkbenchBridge.hpp`
- `include/aero_studio/motion/MotionLiveEditSession.hpp`
- `src/editor/assets/AssetDatabase.cpp`
- `src/editor/bindings/MotionSvgImport.inl`
- `src/editor/bindings/MotionSvgStyle.inl`
- `src/editor/core/ProjectValidator.cpp`
- `src/editor/editors/MotionAuthoringController.cpp`
- `src/editor/motion/MotionEditorCApi.cpp`
- `src/editor/motion/MotionVectorExport.cpp`
- `tests/MotionAdvancedAuthoringTest.inl`
- `tests/MotionEditableTextTest.inl`
- `tests/MotionNestedMasksRemapTest.inl`
- `tests/MotionShapeListenerE2E.inl`
- `tests/MotionSolidMaskTest.inl`
- `tests/MotionSvgPaintedMasksTest.inl`
- `tests/MotionVectorPickingParityTest.inl`
- `tests/Run-MotionDelivery.ps1`
- `tests/Run-MotionVerification.ps1`
- `tests/motion_delivery/MainWindow.rs`
- `tests/motion_delivery/MainWindow.xaml`
- `tests/motion_editor_live_patch_tests.cpp`
- `tests/unified_workbench_e2e/cpp_driver/CMakeLists.txt`
- `tests/unified_workbench_e2e/cpp_driver/unified_e2e_driver.cpp`
- `tests/unified_workbench_e2e/fixtures/game_3d_composition/ui/HudWorkbench.xaml`
- `tests/unified_workbench_e2e/fixtures/ui_motion_composition/ui/Hud.xaml`
- `tests/unified_workbench_e2e/runner/e2e_runner.py`
- `tests/unified_workbench_e2e/specs/tier1/F01/T1-F01-01.e2e.json`
- `tests/unified_workbench_e2e/specs/tier1/F02/T1-F02-01.e2e.json`
- `tests/unified_workbench_e2e/specs/tier1/F02/T1-F02-03.e2e.json`
- `tests/unified_workbench_e2e/specs/tier1/F02/T1-F02-04.e2e.json`
- `tests/unified_workbench_e2e/specs/tier1/F03/T1-F03-02.e2e.json`
- `tests/unified_workbench_e2e/specs/tier1/F04/T1-F04-02.e2e.json`
- `tests/unified_workbench_e2e/specs/tier1/F04/T1-F04-03.e2e.json`
- `tests/unified_workbench_e2e/specs/tier1/F04/T1-F04-05.e2e.json`
- `tests/unified_workbench_e2e/specs/tier1/F05/T1-F05-05.e2e.json`
- `tests/unified_workbench_e2e/specs/tier1/F06/T1-F06-02.e2e.json`
- `tests/unified_workbench_e2e/specs/tier1/F07/T1-F07-02_xaml_design_split_code_modes.e2e.json`
- `tests/unified_workbench_e2e/specs/tier1/F08/T1-F08-03_amob_rig_node_select_patch_and_undo.e2e.json`
- `tests/unified_workbench_e2e/specs/tier1/F08/T1-F08-05_amob_hitbox_overlay_toggle.e2e.json`
- `tests/unified_workbench_e2e/specs/tier1/F09/T1-F09-05_rapid_six_format_switch_preserves_5_slots.e2e.json`
- `tests/unified_workbench_e2e/specs/tier1/F10/T1-F10-03_breadcrumb_pop_to_root_scene.e2e.json`
- `tests/unified_workbench_e2e/specs/tier1/F10/T1-F10-04_breadcrumb_stepwise_pop_roundtrip.e2e.json`
- `tests/unified_workbench_e2e/specs/tier1/F13/T1-F13-04_validator_locate_selects_offending_entity.e2e.json`
- `tests/unified_workbench_e2e/specs/tier1/F15/T1-F15-01_design_data_preset_switcher.e2e.json`
- `tests/unified_workbench_e2e/specs/tier1/F17/T1-F17-05_popout_game_view_and_redock.e2e.json`
- `tests/unified_workbench_e2e/specs/tier2/F02/T2-F02-03.e2e.json`
- `tests/unified_workbench_e2e/specs/tier2/F02/T2-F02-04.e2e.json`
- `tests/unified_workbench_e2e/specs/tier2/F02/T2-F02-05.e2e.json`
- `tests/unified_workbench_e2e/specs/tier2/F04/T2-F04-03.e2e.json`
- `tests/unified_workbench_e2e/specs/tier2/F04/T2-F04-04.e2e.json`
- `tests/unified_workbench_e2e/specs/tier2/F04/T2-F04-05.e2e.json`
- `tests/unified_workbench_e2e/specs/tier2/F05/T2-F05-05.e2e.json`
- `tests/unified_workbench_e2e/specs/tier2/F06/T2-F06-03.e2e.json`
- `tests/unified_workbench_e2e/specs/tier2/F06/T2-F06-05.e2e.json`
- `tests/unified_workbench_e2e/specs/tier2/F11/T2-F11-04_event_bind_on_corrupt_rs_does_not_truncate_or_crash.e2e.json`
- `tests/unified_workbench_e2e/specs/tier2/F17/T2-F17-05_popout_redock_stop_no_dangling_window.e2e.json`
- `tests/unified_workbench_e2e/specs/tier2/F18/T2-F18-03_ui_only_gates_3d_creation_commands.e2e.json`
- `tests/unified_workbench_e2e/specs/tier3/T3-PAIR-19_script_hierarchy_goto_line_and_hotreload_refresh.e2e.json`
- `tests/unified_workbench_e2e/specs/tier4/T4-SCEN-02_hud_ui_workbench_full_authoring_loop.e2e.json`
- `ui/shell/Anim2DAuthoringPane.rs`
- `ui/shell/CodeAndXamlPane.rs`
- `ui/shell/MotionAndAnimationDeckPane.rs`

## 未跟踪

### 文档和用户原始草稿（5）

- `docs/STUDIO_XAML_DESIGNER_V6_NOESIS_AUDIT_AND_PLAN.md`
- `docs/XAML_COMPONENT_PROPERTIES.md`
- `docs/XAML_LOCALE_PREVIEW.md`
- `docs/XAML_PATH_AUTHORING_LIMITS.md`
- `docs/XAML_VISUAL_DATA_PANEL.md`

### XAML 相关补充源码与回归（56，时间与归属可能混合）

- `src/editor/bindings/SessionXamlFocusGraphViewport.inl`
- `src/editor/bindings/SessionXamlLiveTreeCommands.inl`
- `src/editor/bindings/SessionXamlTimingCommands.inl`
- `src/editor/bindings/XamlDocumentSafety.hpp`
- `src/editor/bindings/XamlInspectorGradient.hpp`
- `src/editor/bindings/XamlInteractivityAuthoring.hpp`
- `src/editor/bindings/XamlLocalePreview.hpp`
- `src/editor/bindings/XamlNativeDrawingTools.hpp`
- `src/editor/bindings/XamlPathVertexEdit.hpp`
- `src/editor/bindings/XamlVfxAuthoring.hpp`
- `src/editor/bridge/StandaloneLiveXaml.inl`
- `src/editor/bridge/StandaloneXamlFocusGraph.inl`
- `src/editor/editors/XamlComponentPropertySource.hpp`
- `src/editor/editors/XamlDatasetText.hpp`
- `src/editor/editors/XamlNameScope.hpp`
- `src/editor/editors/XamlProjectComponents.hpp`
- `src/editor/editors/XamlTemplateProject.hpp`
- `src/editor/editors/XamlTimingAuthoring.hpp`
- `src/editor/editors/XamlTimingAuthoring.inl`
- `tests/xaml_binding_safety_tests.inl`
- `tests/xaml_canvas_a1_tests.inl`
- `tests/xaml_canvas_integrity_tests.inl`
- `tests/xaml_canvas_safety_tests.inl`
- `tests/xaml_component_properties_tests.inl`
- `tests/xaml_document_safety_tests.inl`
- `tests/xaml_focus_graph_tests.inl`
- `tests/xaml_focus_navigation_tests.inl`
- `tests/xaml_interactivity_tests.inl`
- `tests/xaml_live_tree_tests.inl`
- `tests/xaml_locale_preview_tests.inl`
- `tests/xaml_native_drawing_tools_tests.inl`
- `tests/xaml_path_vertex_editing_tests.inl`
- `tests/xaml_render_diagnostics_tests.inl`
- `tests/xaml_resource_mutation_tests.inl`
- `tests/xaml_round_trip_tests.inl`
- `tests/xaml_sample_data_safety_tests.inl`
- `tests/xaml_scoped_rename_tests.inl`
- `tests/xaml_scoped_resource_application_tests.inl`
- `tests/xaml_state_transitions_tests.inl`
- `tests/xaml_storyboard_viewport_tests.inl`
- `tests/xaml_transition_authoring_tests.inl`
- `tests/xaml_visual_data_panel_tests.inl`
- `tests/xaml_visual_effects_tests.inl`
- `ui/shell/XamlComponentProperties.rs`
- `ui/shell/XamlDataPanel.rs`
- `ui/shell/XamlFocusGraph.rs`
- `ui/shell/XamlInspectorGradient.rs`
- `ui/shell/XamlInteractivityAuthoring.rs`
- `ui/shell/XamlLiveTree.rs`
- `ui/shell/XamlLocalePreview.rs`
- `ui/shell/XamlNativeDrawingTools.rs`
- `ui/shell/XamlPathVertexEditing.rs`
- `ui/shell/XamlRenderDiagnostics.rs`
- `ui/shell/XamlScopedResources.rs`
- `ui/shell/XamlTransitionAndKeyAuthoring.rs`
- `ui/shell/XamlVfxAuthoring.rs`

- `tests/xaml_inspector_gradient_safety_tests.inl`
### 其他未跟踪文件（2）

- `src/editor/core/MotionXaml.hpp`
- `tests/Run-PublishedHudInput.ps1`
