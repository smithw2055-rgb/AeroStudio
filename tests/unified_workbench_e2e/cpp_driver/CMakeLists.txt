cmake_minimum_required(VERSION 3.20)
project(AeroStudioUnifiedE2E LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

get_filename_component(_DEFAULT_STUDIO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
set(AEROSTUDIO_ROOT_DIR "${_DEFAULT_STUDIO_ROOT}" CACHE PATH "AeroStudio repository root")
set(AEROSTUDIO_BUILD_DIR "${AEROSTUDIO_ROOT_DIR}/build" CACHE PATH "AeroStudio CMake build directory")

set(_CACHE_FILE "${AEROSTUDIO_BUILD_DIR}/CMakeCache.txt")
function(_aerostudio_read_cache_var var_name out_var)
    if(DEFINED ${var_name} AND NOT "${${var_name}}" STREQUAL "")
        set(${out_var} "${${var_name}}" PARENT_SCOPE)
        return()
    endif()
    if(EXISTS "${_CACHE_FILE}")
        file(STRINGS "${_CACHE_FILE}" _lines REGEX "^${var_name}:(PATH|STRING|UNINITIALIZED)=")
        foreach(_line IN LISTS _lines)
            if(_line MATCHES "^${var_name}:[^=]+=(.+)$")
                set(${out_var} "${CMAKE_MATCH_1}" PARENT_SCOPE)
                return()
            endif()
        endforeach()
    endif()
    set(${out_var} "" PARENT_SCOPE)
endfunction()

_aerostudio_read_cache_var(RealScript_DIR _REALSCRIPT_HINT)
if(NOT _REALSCRIPT_HINT)
    _aerostudio_read_cache_var(REALSCRIPT_BUILD_DIR _REALSCRIPT_HINT)
endif()
_aerostudio_read_cache_var(RealScriptGamePack_DIR _GAMEPACK_HINT)
if(NOT _GAMEPACK_HINT)
    _aerostudio_read_cache_var(REALSCRIPT_GAMEPACK_BUILD_DIR _GAMEPACK_HINT)
endif()
_aerostudio_read_cache_var(AeroGUI2_DIR _AEROGUI2_HINT)
if(NOT _AEROGUI2_HINT)
    _aerostudio_read_cache_var(AEROGUI2_BUILD_DIR _AEROGUI2_HINT)
endif()

_aerostudio_read_cache_var(AeroEngine_DIR _AEROENGINE_HINT)
if(NOT _AEROENGINE_HINT)
    _aerostudio_read_cache_var(AEROENGINE_BUILD_DIR _AEROENGINE_HINT)
endif()
if(NOT _AEROENGINE_HINT)
    set(_AEROENGINE_HINT "${AEROSTUDIO_ROOT_DIR}/../AeroEngine/build")
endif()

find_package(RealScript CONFIG REQUIRED HINTS "${_REALSCRIPT_HINT}")
find_package(RealScriptGamePack CONFIG REQUIRED HINTS "${_GAMEPACK_HINT}")
find_package(AeroGUI2 CONFIG REQUIRED HINTS "${_AEROGUI2_HINT}")
find_package(AeroEngine CONFIG REQUIRED HINTS "${_AEROENGINE_HINT}")

set(AEROSTUDIO_LIB_CONFIG "Release" CACHE STRING "Configuration subdir for prebuilt AeroStudio static libraries")
set(_AEROSTUDIO_LIB_DIR "${AEROSTUDIO_BUILD_DIR}/${AEROSTUDIO_LIB_CONFIG}")
if(NOT EXISTS "${_AEROSTUDIO_LIB_DIR}/aero_studio_core.lib")
    message(FATAL_ERROR "Expected prebuilt studio libraries under ${_AEROSTUDIO_LIB_DIR}")
endif()

set(_AEROGUI2_DIR_NORM "${_AEROGUI2_HINT}")
if(NOT _AEROGUI2_DIR_NORM)
    set(_AEROGUI2_DIR_NORM "${AeroGUI2_DIR}")
endif()

# Package compiler output is authoritative; the executable-side copy can be older.
set(_WORKBENCH_AEROPKG "${AEROSTUDIO_BUILD_DIR}/packages/Aero.UI.Workbench.aeropkg")
if(NOT EXISTS "${_WORKBENCH_AEROPKG}")
    set(_WORKBENCH_AEROPKG "${_AEROSTUDIO_LIB_DIR}/packages/Aero.UI.Workbench.aeropkg")
endif()

add_executable(unified_e2e_driver unified_e2e_driver.cpp)

target_include_directories(unified_e2e_driver PRIVATE
    "${AEROSTUDIO_ROOT_DIR}/include"
)

if(MSVC)
    target_compile_options(unified_e2e_driver PRIVATE
        /utf-8
        /W4
        /wd4100
        /wd4324
        /wd4458
        /permissive-
        /GR
    )
    target_link_options(unified_e2e_driver PRIVATE /STACK:8388608)
endif()

target_compile_definitions(unified_e2e_driver PRIVATE
    _CRT_SECURE_NO_WARNINGS
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    AEROSTUDIO_ROOT_DIR="${AEROSTUDIO_ROOT_DIR}"
    AEROSTUDIO_PACKAGES_DIR="${AEROSTUDIO_BUILD_DIR}/packages"
    AEROGUI_PACKAGES_DIR="${_AEROGUI2_DIR_NORM}/packages"
    AEROGUI_STDLIB_DIR="${_AEROGUI2_DIR_NORM}/../stdlib"
    AEROGUI_STDLIB_DLL_PATH="$<TARGET_FILE:AeroGUI::aerogui_stdlib>"
)

target_link_libraries(unified_e2e_driver PRIVATE
    "${_AEROSTUDIO_LIB_DIR}/aero_studio_core.lib"
    "${_AEROSTUDIO_LIB_DIR}/aero_studio_authoring.lib"
    "${_AEROSTUDIO_LIB_DIR}/aero_studio_bridge.lib"
    "${_AEROSTUDIO_LIB_DIR}/aero_studio_foundation.lib"
    AeroEngine::Anim2D
    RealScript::GameSdk
    RealScript::Tooling
    RealScript::Extensibility
    RealScript::AotSupport
    AeroGUI::aerogui_app
    AeroGUI::aerogui_motion
    AeroGUI::aerogui_compiler
)

if(WIN32)
    target_link_libraries(unified_e2e_driver PRIVATE
        ws2_32
        gdi32
        user32
        d3d11
        dxgi
        opengl32
        windowscodecs
        ole32
        shell32
        uuid
        winmm
    )
endif()

add_custom_target(unified_e2e_stage_workbench
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:unified_e2e_driver>"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "$<TARGET_FILE:AeroGUI::aerogui_stdlib>"
        "$<TARGET_FILE_DIR:unified_e2e_driver>"
    COMMAND ${CMAKE_COMMAND} -E make_directory
        "$<TARGET_FILE_DIR:unified_e2e_driver>/packages"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${_WORKBENCH_AEROPKG}"
        "$<TARGET_FILE_DIR:unified_e2e_driver>/packages/Aero.UI.Workbench.aeropkg"
    COMMAND ${CMAKE_COMMAND} -E touch
        "$<TARGET_FILE_DIR:unified_e2e_driver>/unified_e2e_driver.stage"
    COMMENT "Staging aerogui_stdlib.dll and Aero.UI.Workbench.aeropkg for unified_e2e_driver"
)
add_dependencies(unified_e2e_driver unified_e2e_stage_workbench)
