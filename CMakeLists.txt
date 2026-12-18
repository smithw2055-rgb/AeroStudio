cmake_minimum_required(VERSION 3.20)

project(AeroStudio VERSION 0.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(AEROSTUDIO_BUILD_TESTS "Build AeroStudio engine-free CTest suites" ON)

set(REALSCRIPT_BUILD_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../RealScript/build"
    CACHE PATH "Path to prebuilt RealScript build directory")
set(REALSCRIPT_GAMEPACK_BUILD_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../RealScript-GamePack/build"
    CACHE PATH "Path to prebuilt RealScript-GamePack build directory")
set(AEROGUI2_BUILD_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../AeroGUI2/build"
    CACHE PATH "Path to prebuilt AeroGUI2 build directory")
set(AEROENGINE_BUILD_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../AeroEngine/build"
    CACHE PATH "Path to prebuilt AeroEngine build directory (provides AeroEngine::Anim2D and IPC runtime host)")

find_package(RealScript CONFIG REQUIRED HINTS "${REALSCRIPT_BUILD_DIR}")
find_package(RealScriptGamePack CONFIG REQUIRED HINTS "${REALSCRIPT_GAMEPACK_BUILD_DIR}")
find_package(AeroGUI2 CONFIG REQUIRED HINTS "${AEROGUI2_BUILD_DIR}")
find_package(AeroEngine CONFIG REQUIRED HINTS "${AEROENGINE_BUILD_DIR}")

aero_add_package(
    aerogui_pkg_workbench
    PACKAGE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/packages/Aero.UI.Workbench"
    ASSEMBLY_NAME "Aero.UI.Workbench"
    STDLIB_DIR "${AEROGUI2_BUILD_DIR}/../stdlib"
    OUTPUT_DIR "${CMAKE_BINARY_DIR}/packages"
)

function(aerostudio_apply_common_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /utf-8 /W4 /wd4100 /wd4324 /wd4458 /permissive-)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wno-unused-parameter)
    endif()
endfunction()

function(aerostudio_apply_rtti target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /GR)
    else()
        target_compile_options(${target} PRIVATE -frtti)
    endif()
endfunction()

if(MSVC)
    add_link_options(/STACK:8388608)
endif()

# ============================================================================
# Layer 1: aero_studio_foundation
# Engine-free IDE Infrastructure (TransactionBus, CommandBus, AssetDatabase,
# AutoSave, ProjectValidator, ProjectManager, Debugger DAP/LSP, Window/Cursor)
# ============================================================================
add_library(aero_studio_foundation STATIC
    src/editor/core/AutoSaveService.cpp
    src/editor/core/EditorCommandBus.cpp
    src/editor/core/EditorDragDropService.cpp
    src/editor/core/EditorTransactionBus.cpp
    src/editor/core/KeybindingRegistry.cpp
    src/editor/core/ProjectValidator.cpp
    src/editor/assets/AssetDatabase.cpp
    src/editor/project/ProjectManager.cpp
    src/editor/debug/ScriptDebuggerSession.cpp
    src/editor/window/TearOffWindowManager.cpp
    src/editor/window/StudioCursorManager.cpp
)
add_library(AeroStudio::Foundation ALIAS aero_studio_foundation)
target_include_directories(aero_studio_foundation
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_link_libraries(aero_studio_foundation
    PUBLIC
        RealScript::GameSdk
        RealScript::Tooling
        RealScript::Extensibility
        RealScript::AotSupport
        AeroGUI::aerogui_app
        AeroGUI::aerogui_motion
        AeroGUI::aerogui_compiler
        AeroEngine::Anim2D
)
if(WIN32)
    target_link_libraries(aero_studio_foundation PUBLIC ws2_32 gdi32 user32)
endif()
target_compile_definitions(aero_studio_foundation PUBLIC
    AEROSTUDIO_ROOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    AEROSTUDIO_PACKAGES_DIR="${CMAKE_BINARY_DIR}/packages"
    AEROGUI_PACKAGES_DIR="${AEROGUI2_BUILD_DIR}/packages"
    AEROGUI_STDLIB_DIR="${AEROGUI2_BUILD_DIR}/../stdlib"
    AEROGUI_STDLIB_DLL_PATH="$<TARGET_FILE:AeroGUI::aerogui_stdlib>"
)
aerostudio_apply_common_warnings(aero_studio_foundation)
aerostudio_apply_rtti(aero_studio_foundation)

# ============================================================================
# Layer 2: aero_studio_bridge
# Decoupled SPI Contracts & Hosts (SchemaDocumentModel, StageBackdropSurface,
# StandaloneUiPreviewRunner, ExternalProcessRuntimeBridge Named Pipe + DXGI,
# AssetPreviewRegistry)
# ============================================================================
add_library(aero_studio_bridge STATIC
    src/editor/bridge/ViewportSurfaceBridges.cpp
    src/editor/bridge/SchemaDocumentHost.cpp
    src/editor/bridge/RuntimeSessionBridges.cpp
    src/editor/bridge/AssetPreviewRegistry.cpp
)
add_library(AeroStudio::Bridge ALIAS aero_studio_bridge)
target_link_libraries(aero_studio_bridge
    PUBLIC
        aero_studio_foundation
        AeroGUI::aerogui_compiler
)
if(WIN32)
    target_link_libraries(aero_studio_bridge PUBLIC d3d11 dxgi opengl32)
endif()
target_compile_definitions(aero_studio_bridge PUBLIC
    AEROSTUDIO_ROOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    AEROGUI_STDLIB_DIR="${AEROGUI2_BUILD_DIR}/../stdlib"
    AEROGUI_STDLIB_DLL_PATH="$<TARGET_FILE:AeroGUI::aerogui_stdlib>"
)
aerostudio_apply_common_warnings(aero_studio_bridge)
aerostudio_apply_rtti(aero_studio_bridge)

# ============================================================================
# Layer 3: aero_studio_authoring
# Domain Authoring Controllers (XAML DOM Editor Ops, XamlDesignerController,
# LanguageWorkbenchBridge, VisualGraph FSM/BT/Shader, Sequencer + TimelineClip,
# SpriteSheetSlicer, Profiler & Rewind, Sandboxed EditorPluginRegistry, AOT Packager)
# ============================================================================
add_library(aero_studio_authoring STATIC
    src/editor/lang/LanguageWorkbenchBridge.cpp
    src/editor/lang/XamlDomEditorOps.cpp
    src/editor/editors/XamlDesignerController.cpp
    src/editor/editors/XamlLanguageService.cpp
    src/editor/editors/XamlTemplateAndResourceService.cpp
    src/editor/editors/XamlVsmAndStoryboardCodec.cpp
    src/editor/editors/XamlDesignDataSynthesizer.cpp
    src/editor/editors/TimelineClip.cpp
    src/editor/editors/SequencerEditorController.cpp
    src/editor/motion/RiveToMotionCompiler.cpp
    src/editor/motion/MotionVectorExport.cpp
    src/editor/motion/MotionEditorCApi.cpp
    src/editor/motion/Anim2DAuthoringBridge.cpp
    src/editor/motion/Anim2DAuthoringController.cpp
    src/editor/editors/MotionAuthoringController.cpp
    src/editor/editors/SpriteSheetSlicer.cpp
    src/editor/editors/TileSetDocument.cpp
    src/editor/editors/VisualGraphEditorController.cpp
    src/editor/profiler/FrameProfilerAndRewind.cpp
    src/editor/plugins/EditorPluginRegistry.cpp
    src/editor/publish/MotionBundlePublisher.cpp
    src/editor/publish/ProjectAotPackager.cpp
)
add_library(AeroStudio::Authoring ALIAS aero_studio_authoring)
set_property(SOURCE src/editor/publish/ProjectAotPackager.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    AEROSTUDIO_RS_PACKAGE_DIR="${RealScript_DIR}"
    AEROSTUDIO_GP_PACKAGE_DIR="${RealScriptGamePack_DIR}"
    AEROSTUDIO_GUI_PACKAGE_DIR="${AeroGUI2_DIR}")
target_compile_definitions(aero_studio_authoring PRIVATE AEROSTUDIO_ENGINE_PACKAGE_DIR="${AeroEngine_DIR}")
target_link_libraries(aero_studio_authoring
    PUBLIC
        aero_studio_foundation
        aero_studio_bridge
        AeroGUI::aerogui_compiler
        AeroEngine::Anim2D
        RealScript::Extensibility
        RealScript::AotSupport
)
if(WIN32)
    target_link_libraries(aero_studio_authoring PRIVATE windowscodecs ole32)
endif()
aerostudio_apply_common_warnings(aero_studio_authoring)
aerostudio_apply_rtti(aero_studio_authoring)

# ============================================================================
# Layer 4: aero_studio_core
# Self-Hosted Workbench Session & UI Shell Bindings (Out-of-process Game Runtime)
# ============================================================================
add_library(aero_studio_core STATIC
    src/editor/bindings/SessionAssets.cpp
    src/editor/bindings/SessionAuthors.cpp
    src/editor/bindings/SessionCommands.cpp
    src/editor/bindings/SessionCommandsMotion.cpp
    src/editor/bindings/SessionCommandsGraphTilemap.cpp
    src/editor/bindings/SessionCommandsXaml.cpp
    src/editor/bindings/SessionCommandsInspectors.cpp
    src/editor/bindings/SessionLifecycle.cpp
    src/editor/bindings/SessionOutlinerInspector.cpp
    src/editor/bindings/SessionPlayAndDebug.cpp
    src/editor/bindings/SessionPlugins.cpp
    src/editor/bindings/SessionSafetyNet.cpp
    src/editor/bindings/SessionViewport.cpp
)
add_library(AeroStudio::EditorCore ALIAS aero_studio_core)
# Prefer the matching Engine SDK for external Play in out-of-tree builds.
set_property(SOURCE src/editor/bindings/SessionLifecycle.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    AEROSTUDIO_ENGINE_PACKAGE_DIR="${AeroEngine_DIR}"
    AEROSTUDIO_ENGINE_CONFIG="$<CONFIG>"
)
target_link_libraries(aero_studio_core
    PUBLIC
        aero_studio_foundation
        aero_studio_bridge
        aero_studio_authoring
)
if(WIN32)
    target_link_libraries(aero_studio_core PUBLIC ole32 shell32 uuid winmm)
endif()
aerostudio_apply_common_warnings(aero_studio_core)
aerostudio_apply_rtti(aero_studio_core)

# ============================================================================
# Target 5: aero_studio (Self-Hosted Desktop & Headless Workbench Executable)
# ============================================================================
add_executable(aero_studio
    apps/aero_studio/main.cpp
)
if(WIN32 AND MSVC)
    target_sources(aero_studio PRIVATE apps/aero_studio/aero_studio.manifest)
endif()
target_link_libraries(aero_studio PRIVATE aero_studio_core)
add_dependencies(aero_studio aerogui_pkg_workbench)
aerostudio_apply_common_warnings(aero_studio)
aerostudio_apply_rtti(aero_studio)

add_custom_command(TARGET aero_studio POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "$<TARGET_FILE:AeroGUI::aerogui_stdlib>"
        "$<TARGET_FILE_DIR:aero_studio>"
    COMMAND "${CMAKE_COMMAND}" -E make_directory
        "$<TARGET_FILE_DIR:aero_studio>/packages"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "${CMAKE_BINARY_DIR}/packages/Aero.UI.Workbench.aeropkg"
        "$<TARGET_FILE_DIR:aero_studio>/packages/Aero.UI.Workbench.aeropkg"
    COMMENT "Staging aerogui_stdlib.dll and Aero.UI.Workbench.aeropkg next to aero_studio"
)

# ============================================================================
# Engine-Free Modular CTest Suites
# ============================================================================
if(AEROSTUDIO_BUILD_TESTS)
    enable_testing()

    function(aerostudio_add_test_suite suite_name suite_src)
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${suite_src}")
            add_executable(${suite_name} ${suite_src})
            target_link_libraries(${suite_name} PRIVATE aero_studio_core)
            target_compile_definitions(${suite_name} PRIVATE
                AEROSTUDIO_BUILD_DIR="${CMAKE_BINARY_DIR}"
                REALSCRIPT_BUILD_DIR="${REALSCRIPT_BUILD_DIR}"
                REALSCRIPT_GAMEPACK_BUILD_DIR="${REALSCRIPT_GAMEPACK_BUILD_DIR}"
                AEROGUI2_BUILD_DIR="${AEROGUI2_BUILD_DIR}"
                AEROENGINE_BUILD_DIR="${AEROENGINE_BUILD_DIR}"
                AEROSTUDIO_CLI_EXE="$<TARGET_FILE:aero_studio>"
                AEROSTUDIO_CMAKE_EXE="${CMAKE_COMMAND}"
                AERO_STDLIB_DIR="${AEROGUI2_BUILD_DIR}/../stdlib"
                AERO_STDLIB_DLL_PATH="$<TARGET_FILE:AeroGUI::aerogui_stdlib>"
            )
            add_dependencies(${suite_name} aero_studio aerogui_pkg_workbench)
            aerostudio_apply_common_warnings(${suite_name})
            aerostudio_apply_rtti(${suite_name})
            add_custom_command(TARGET ${suite_name} POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "$<TARGET_FILE:AeroGUI::aerogui_stdlib>"
                    "$<TARGET_FILE_DIR:${suite_name}>"
            )
            if(ARGN)
                foreach(filter IN LISTS ARGN)
                    set(test_name "${suite_name}.${filter}")
                    add_test(NAME "${test_name}" COMMAND ${suite_name} "${filter}")
                    # Each case opens its own editor fixture. Avoid simultaneous workbench
                    # runs competing for memory or sharing desktop/runtime test state.
                    set_tests_properties("${test_name}" PROPERTIES
                        LABELS "studio_workbench_e2e"
                        RUN_SERIAL TRUE
                        TIMEOUT 300
                    )
                endforeach()
            else()
                add_test(NAME ${suite_name} COMMAND ${suite_name})
            endif()
        endif()
    endfunction()

    aerostudio_add_test_suite(foundation_and_schema_dom_tests tests/foundation_and_schema_dom_tests.cpp)
    aerostudio_add_test_suite(editorkit_workbench_tests       tests/editorkit_workbench_tests.cpp)
    aerostudio_add_test_suite(bridge_spi_and_ipc_host_tests   tests/bridge_spi_and_ipc_host_tests.cpp)
    add_test(NAME bridge_spi_and_ipc_host_tests.MotionPackageLive COMMAND bridge_spi_and_ipc_host_tests MotionPackageLive)
    add_test(NAME bridge_spi_and_ipc_host_tests.UserControlKeyboard COMMAND bridge_spi_and_ipc_host_tests UserControlKeyboard)
    add_test(NAME bridge_spi_and_ipc_host_tests.PreviewDpi COMMAND bridge_spi_and_ipc_host_tests PreviewDpi)
    add_test(NAME bridge_spi_and_ipc_host_tests.ClassedPagePreview COMMAND bridge_spi_and_ipc_host_tests ClassedPagePreview)
    aerostudio_add_test_suite(authoring_controllers_tests     tests/authoring_controllers_tests.cpp)
    add_test(NAME studio_workbench_e2e_tests.XamlTimelineTrackStageTarget COMMAND studio_workbench_e2e_tests XamlTimelineTrackStageTarget)
    add_test(NAME authoring_controllers_tests.XamlProjectedViewbox COMMAND authoring_controllers_tests --xaml-project-viewbox)
    add_test(NAME authoring_controllers_tests.XamlValueCurveSampling COMMAND authoring_controllers_tests --xaml-value-curve)
    add_test(NAME authoring_controllers_tests.XamlIndexedGradientPreview COMMAND authoring_controllers_tests --xaml-preview-gradient)
    add_test(NAME authoring_controllers_tests.XamlTemplateAndStoryboardRoundTrip COMMAND authoring_controllers_tests --xaml-round-trip)
    add_test(NAME studio_workbench_e2e_tests.XamlTimelineDraftAndTracks
             COMMAND studio_workbench_e2e_tests XamlTimelineDraftAndTracks)
    add_test(NAME studio_workbench_e2e_tests.XamlValueCurvesThroughShell
             COMMAND studio_workbench_e2e_tests XamlValueCurvesThroughShell)
    add_test(NAME studio_workbench_e2e_tests.Xaml3DMoveThroughShell COMMAND studio_workbench_e2e_tests Xaml3DMoveThroughShell)
    aerostudio_add_test_suite(debugger_aot_and_plugins_tests  tests/debugger_aot_and_plugins_tests.cpp)
    # Keep the no-argument executable as a manual aggregate; CTest reports
    # all correctness cases independently. Native latency benchmarks are opt-in.
    aerostudio_add_test_suite(studio_workbench_e2e_tests tests/studio_workbench_e2e_tests.cpp
        Anim2DAssetMove OutlinerSelection VisibleThumbnails AssetBrowser
        DesignerDragBinding DesignerDocuments XamlDocumentSafety XamlStateTransitions XamlTransitionAuthoring XamlStoryboardViewport XamlTransform3DAnimation XamlCanvasIntegrity XamlCanvasA1 XamlNativeDrawingTools XamlInspectorGradientSafety XamlScopedResourceApplication XamlRenderDiagnostics XamlLiveTree XamlPreviewPointerThroughShell XamlFocusGraph XamlInteractivity XamlDragDropAuthoring XamlVisualEffects XamlSampleDataSafety XamlVisualDataPanel XamlLocalePreview XamlComponentProperties XamlPathVertexEditing DesignerSequencer ScriptInspectorVisibility M0 M1 M2 M3 M4 M5
        XamlAnimationAuthoringTargets XamlItemTemplatePreview XamlInventoryDesignEquipment
        MotionPlayback Anim2DPhase4 Anim2DKeyframes MotionDesigner TM TilemapPolygonDrag CLI
        SceneOpenCamera MotionVectorTransforms MotionVectorSkinning ProjectSwitchOverlay
        MotionVectorPointEdit MotionVectorAppearance
        MotionVectorMask MotionVectorEvaluatedPicking MotionVectorPenEdit
        MotionShapeListeners StudioShapeListenerPreview MotionVectorPickingParity
        MotionArtboardAndPaintStack MotionSvgImportAndTimeline
        MotionNestedMasksRemap
        MotionStudioDeliveryFixture
        MotionPublishedBundle
        MotionSolidMask
        MotionSvgPaintedMasks MotionEditableTextPersistence
        MotionMultiTrackCurveKeys
        MotionAdvancedImport
    )

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/motion_editor_c99_test.c")
        add_executable(motion_editor_c99_test tests/motion_editor_c99_test.c)
        target_link_libraries(motion_editor_c99_test PRIVATE aero_studio_authoring)
        target_compile_definitions(motion_editor_c99_test PRIVATE
            AERO_SAMPLES_DIR="${AEROGUI2_BUILD_DIR}/../Samples"
        )
        if(MSVC)
            target_compile_options(motion_editor_c99_test PRIVATE /TC /std:c11 /W4 /WX /utf-8)
        else()
            set_target_properties(motion_editor_c99_test PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)
        endif()
        add_test(NAME motion_editor_c99_test COMMAND motion_editor_c99_test)
    endif()

    add_executable(motion_bundle_publisher_tests tests/motion_bundle_publisher_tests.cpp)
    target_link_libraries(motion_bundle_publisher_tests PRIVATE aero_studio_authoring)
    aerostudio_apply_common_warnings(motion_bundle_publisher_tests)
    aerostudio_apply_rtti(motion_bundle_publisher_tests)
    add_test(NAME motion_bundle_publisher_tests COMMAND motion_bundle_publisher_tests)

    add_executable(motion_vector_export_tests tests/motion_vector_export_tests.cpp)
    target_link_libraries(motion_vector_export_tests PRIVATE aero_studio_authoring)
    aerostudio_apply_common_warnings(motion_vector_export_tests)
    aerostudio_apply_rtti(motion_vector_export_tests)
    add_test(NAME motion_vector_export_tests COMMAND motion_vector_export_tests)

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/motion_editor_live_patch_tests.cpp")
        add_executable(motion_editor_live_patch_tests tests/motion_editor_live_patch_tests.cpp)
        target_link_libraries(motion_editor_live_patch_tests PRIVATE aero_studio_authoring)
        target_compile_definitions(motion_editor_live_patch_tests PRIVATE
            AERO_SAMPLES_DIR="${AEROGUI2_BUILD_DIR}/../Samples"
        )
        aerostudio_apply_common_warnings(motion_editor_live_patch_tests)
        aerostudio_apply_rtti(motion_editor_live_patch_tests)
        add_test(NAME motion_editor_live_patch_tests COMMAND motion_editor_live_patch_tests)
    endif()
endif()
