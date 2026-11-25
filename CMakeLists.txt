cmake_minimum_required(VERSION 3.20)

project(AeroStudio VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(AEROSTUDIO_BUILD_TESTS "Build AeroEngine & AeroStudio test suites" ON)

set(REALSCRIPT_BUILD_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../RealScript/build"
    CACHE PATH "Path to prebuilt RealScript build directory")
set(REALSCRIPT_GAMEPACK_BUILD_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../RealScript-GamePack/build"
    CACHE PATH "Path to prebuilt RealScript-GamePack build directory")
set(AEROGUI2_BUILD_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../AeroGUI2/build"
    CACHE PATH "Path to prebuilt AeroGUI2 build directory")

find_package(RealScript CONFIG REQUIRED HINTS "${REALSCRIPT_BUILD_DIR}")
find_package(RealScriptGamePack CONFIG REQUIRED HINTS "${REALSCRIPT_GAMEPACK_BUILD_DIR}")
find_package(AeroGUI2 CONFIG REQUIRED HINTS "${AEROGUI2_BUILD_DIR}")

function(aerostudio_apply_common_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /utf-8 /W4 /wd4100 /wd4324 /wd4458 /permissive-)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wno-unused-parameter)
    endif()
endfunction()

function(aerostudio_apply_no_rtti target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /GR-)
    else()
        target_compile_options(${target} PRIVATE -fno-rtti)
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
# Target 1: aero_engine (Zero-RTTI Shippable 2D/3D Engine Kernel)
# Links ONLY RealScript::GameRuntime + AeroGUI::aerogui_host (zero compiler/editor deps)
# ============================================================================
add_library(aero_engine STATIC
    src/engine/rhi/LightRhi.cpp
    src/engine/assets/GltfLoader.cpp
    src/engine/assets/TextureLoader.cpp
    src/engine/assets/MaterialAsset.cpp
    src/engine/world/SceneDocument.cpp
    src/engine/render/WorldRenderer.cpp
    src/engine/physics/DeterministicPhysics.cpp
    src/engine/audio/AudioEngine.cpp
    src/engine/runtime/EngineWorld.cpp
    src/engine/anim/Sequencer.cpp
)
add_library(AeroStudio::Engine ALIAS aero_engine)
target_include_directories(aero_engine
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_link_libraries(aero_engine
    PUBLIC
        RealScript::GameRuntime
        AeroGUI::aerogui_host
)
if(WIN32)
    target_link_libraries(aero_engine PUBLIC opengl32 gdi32 user32)
endif()
target_compile_definitions(aero_engine PUBLIC AERO_ENGINE_KERNEL=1)
aerostudio_apply_common_warnings(aero_engine)
aerostudio_apply_no_rtti(aero_engine)

# ============================================================================
# Target 2: aero_studio_core (Self-Hosted IDE Services, PIE, Undo, Language, Assets)
# ============================================================================
add_library(aero_studio_core STATIC
    src/editor/core/EditorTransactionBus.cpp
    src/editor/assets/AssetDatabase.cpp
    src/editor/pie/PieSessionController.cpp
    src/editor/lang/LanguageWorkbenchBridge.cpp
    src/editor/window/TearOffWindowManager.cpp
    src/editor/window/StudioCursorManager.cpp
    src/editor/profiler/FrameProfilerAndRewind.cpp
    src/editor/publish/ProjectAotPackager.cpp
    src/editor/debug/ScriptDebuggerSession.cpp
    src/editor/project/ProjectManager.cpp
    src/editor/plugins/EditorPluginRegistry.cpp
    src/editor/editors/VisualGraphEditorController.cpp
    src/editor/editors/SequencerEditorController.cpp
    src/editor/editors/TilemapAndSpriteTool.cpp
    src/editor/editors/XamlDesignerController.cpp
    src/editor/bindings/StudioWorkbenchSession.cpp
)
add_library(AeroStudio::EditorCore ALIAS aero_studio_core)
target_include_directories(aero_studio_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_link_libraries(aero_studio_core
    PUBLIC
        aero_engine
        RealScript::GameSdk
        RealScript::Tooling
        RealScript::Extensibility
        RealScript::AotSupport
        AeroGUI::aerogui_app
        AeroGUI::aerogui_compiler
)
target_compile_definitions(aero_studio_core PUBLIC
    AEROSTUDIO_ROOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    AEROGUI_STDLIB_DIR="${AEROGUI2_BUILD_DIR}/../stdlib"
    AEROGUI_STDLIB_DLL_PATH="$<TARGET_FILE:AeroGUI::aerogui_stdlib>"
)
aerostudio_apply_common_warnings(aero_studio_core)
aerostudio_apply_rtti(aero_studio_core)

# ============================================================================
# Target 3: aero_studio (Self-Hosted Desktop Workbench Executable)
# ============================================================================
add_executable(aero_studio
    apps/aero_studio/main.cpp
)
if(WIN32 AND MSVC)
    target_sources(aero_studio PRIVATE apps/aero_studio/aero_studio.manifest)
endif()
target_link_libraries(aero_studio PRIVATE aero_studio_core)
aerostudio_apply_common_warnings(aero_studio)
aerostudio_apply_rtti(aero_studio)

add_custom_command(TARGET aero_studio POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
        "$<TARGET_FILE:AeroGUI::aerogui_stdlib>"
        "$<TARGET_FILE_DIR:aero_studio>"
    COMMENT "Staging aerogui_stdlib.dll next to aero_studio"
)

# ============================================================================
# Test Suites (CTest)
# ============================================================================
if(AEROSTUDIO_BUILD_TESTS)
    enable_testing()

    # 1. Strict /GR- Zero-RTTI Engine Slim Test (links ONLY aero_engine!)
    add_executable(engine_slim_no_rtti_tests
        tests/engine_slim_no_rtti_tests.cpp
    )
    target_link_libraries(engine_slim_no_rtti_tests PRIVATE aero_engine)
    target_compile_definitions(engine_slim_no_rtti_tests PRIVATE
        AEROSTUDIO_ROOT_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    )
    aerostudio_apply_common_warnings(engine_slim_no_rtti_tests)
    aerostudio_apply_no_rtti(engine_slim_no_rtti_tests)
    add_test(NAME engine_slim_no_rtti_tests COMMAND engine_slim_no_rtti_tests)

    # 2. SceneDocument, Nested Prefabs, Text-OFPA, Undo Bus & AssetDatabase Tests
    add_executable(scene_prefab_undo_tests
        tests/scene_prefab_undo_tests.cpp
    )
    target_link_libraries(scene_prefab_undo_tests PRIVATE aero_studio_core)
    aerostudio_apply_common_warnings(scene_prefab_undo_tests)
    aerostudio_apply_rtti(scene_prefab_undo_tests)
    add_test(NAME scene_prefab_undo_tests COMMAND scene_prefab_undo_tests)

    # 3. Dual-Domain PIE, 50ms HotReload, InstructionBudget, LanguageService, XamlDom & NodeGraph Tests
    add_executable(pie_hotreload_and_tooling_tests
        tests/pie_hotreload_and_tooling_tests.cpp
    )
    target_link_libraries(pie_hotreload_and_tooling_tests PRIVATE aero_studio_core)
    aerostudio_apply_common_warnings(pie_hotreload_and_tooling_tests)
    aerostudio_apply_rtti(pie_hotreload_and_tooling_tests)
    add_test(NAME pie_hotreload_and_tooling_tests COMMAND pie_hotreload_and_tooling_tests)

    # 4. Full Self-Hosted AeroStudio UI End-to-End Headless Workbench Verification
    add_executable(studio_e2e_headless_tests
        tests/studio_e2e_headless_tests.cpp
    )
    target_link_libraries(studio_e2e_headless_tests PRIVATE aero_studio_core)
    aerostudio_apply_common_warnings(studio_e2e_headless_tests)
    aerostudio_apply_rtti(studio_e2e_headless_tests)
    add_custom_command(TARGET studio_e2e_headless_tests POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_FILE:AeroGUI::aerogui_stdlib>"
            "$<TARGET_FILE_DIR:studio_e2e_headless_tests>"
    )
    add_test(NAME studio_e2e_headless_tests COMMAND studio_e2e_headless_tests)

    # 5. Phase 2-4 Advanced Subsystems Verification (Prefab Extract/Isolation, Async Watcher,
    #    BT & PBR GLSL Graphs, Sequencer, Multi-Window TearOff, RSBS Time-Travel Profiler, C++17 AOT & Mod Packager)
    add_executable(phase2_to_phase4_systems_tests
        tests/phase2_to_phase4_systems_tests.cpp
    )
    target_link_libraries(phase2_to_phase4_systems_tests PRIVATE aero_studio_core)
    aerostudio_apply_common_warnings(phase2_to_phase4_systems_tests)
    aerostudio_apply_rtti(phase2_to_phase4_systems_tests)
    add_custom_command(TARGET phase2_to_phase4_systems_tests POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_FILE:AeroGUI::aerogui_stdlib>"
            "$<TARGET_FILE_DIR:phase2_to_phase4_systems_tests>"
    )
    add_test(NAME phase2_to_phase4_systems_tests COMMAND phase2_to_phase4_systems_tests)

    # 6. Strict /GR- Zero-RTTI Physics, Audio, InputMap & EngineWorld Script Bindings Tests (links ONLY aero_engine!)
    add_executable(engine_runtime_physics_audio_tests
        tests/engine_runtime_physics_audio_tests.cpp
    )
    target_link_libraries(engine_runtime_physics_audio_tests PRIVATE aero_engine)
    aerostudio_apply_common_warnings(engine_runtime_physics_audio_tests)
    aerostudio_apply_no_rtti(engine_runtime_physics_audio_tests)
    add_test(NAME engine_runtime_physics_audio_tests COMMAND engine_runtime_physics_audio_tests)

    # 7. Phase 6-9 Editor Core Services Verification (Rich Undo/SelectionSet, AssetDatabase 2.0,
    #    ScriptDebuggerSession + DAP/LSP, ProjectManager + Git/OFPA, RSBS Snapshot Diff,
    #    .aeropak + Shippable /GR- AOT Packager, Self-Hosted EditorPluginRegistry)
    add_executable(phase6_to_phase9_services_tests
        tests/phase6_to_phase9_services_tests.cpp
    )
    target_link_libraries(phase6_to_phase9_services_tests PRIVATE aero_studio_core)
    aerostudio_apply_common_warnings(phase6_to_phase9_services_tests)
    aerostudio_apply_rtti(phase6_to_phase9_services_tests)
    add_test(NAME phase6_to_phase9_services_tests COMMAND phase6_to_phase9_services_tests)

    # 8. Phase 8 & 7.3 Interactive Authoring Controllers Verification
    #    (VisualGraphEditorController FSM/BT/ShaderGraph + PIE debug + Shader Preview,
    #     SequencerEditorController DopeSheet/Bezier/Auto-Key, TilemapBrush + SpriteSheetSlicer,
    #     XamlDesignerController 2.0 hit-test/adorner/resize/palette)
    add_executable(phase8_authoring_controllers_tests
        tests/phase8_authoring_controllers_tests.cpp
    )
    target_link_libraries(phase8_authoring_controllers_tests PRIVATE aero_studio_core)
    aerostudio_apply_common_warnings(phase8_authoring_controllers_tests)
    aerostudio_apply_rtti(phase8_authoring_controllers_tests)
    add_custom_command(TARGET phase8_authoring_controllers_tests POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "$<TARGET_FILE:AeroGUI::aerogui_stdlib>"
            "$<TARGET_FILE_DIR:phase8_authoring_controllers_tests>"
    )
    add_test(NAME phase8_authoring_controllers_tests COMMAND phase8_authoring_controllers_tests)

    # 9. Phase 9.3 Shippable Standalone /GR- Executable Packaging, Sample Plugins & CLI Modes Verification
    add_executable(phase9_shippable_build_and_plugins_tests
        tests/phase9_shippable_build_and_plugins_tests.cpp
    )
    target_link_libraries(phase9_shippable_build_and_plugins_tests PRIVATE aero_studio_core)
    target_compile_definitions(phase9_shippable_build_and_plugins_tests PRIVATE
        AEROSTUDIO_BUILD_DIR="${CMAKE_BINARY_DIR}"
        REALSCRIPT_BUILD_DIR="${REALSCRIPT_BUILD_DIR}"
        REALSCRIPT_GAMEPACK_BUILD_DIR="${REALSCRIPT_GAMEPACK_BUILD_DIR}"
        AEROGUI2_BUILD_DIR="${AEROGUI2_BUILD_DIR}"
        AEROSTUDIO_CLI_EXE="$<TARGET_FILE:aero_studio>"
        AEROSTUDIO_CMAKE_EXE="${CMAKE_COMMAND}"
    )
    add_dependencies(phase9_shippable_build_and_plugins_tests aero_studio aero_engine)
    aerostudio_apply_common_warnings(phase9_shippable_build_and_plugins_tests)
    aerostudio_apply_rtti(phase9_shippable_build_and_plugins_tests)
    add_test(NAME phase9_shippable_build_and_plugins_tests COMMAND phase9_shippable_build_and_plugins_tests)
endif()
