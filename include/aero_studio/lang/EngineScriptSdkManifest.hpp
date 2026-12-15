#pragma once

#include "realscript/compiler/Compilation.h"
#include "realscript/game/GameBindings.h"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace aero_studio {

struct EngineScriptStubCallbacks {
    std::function<void(int severity, std::string message)> onLog;
    std::function<double()> getDeltaTime;
    std::function<double()> getElapsedTime;
    std::function<bool(std::string_view action)> isActionPressed;
    std::function<bool(std::string_view action)> isActionJustPressed;
    std::function<bool(std::string_view action)> isActionJustReleased;
    std::function<double(std::string_view axis)> getAxis2DX;
    std::function<double(std::string_view axis)> getAxis2DY;
    std::function<double()> getMouseDeltaX;
    std::function<double()> getMouseDeltaY;
};

// Single-source-of-truth RealScript SDK bindings for AeroStudio CLI/LSP, DAP,
// StandaloneUiPreviewRunner, SessionPlayAndDebug, and ProjectAotPackager.
// Kept 1:1 in sync with AeroEngine's RegisterEngineScriptBindings.
inline void RegisterEngineScriptSdkStubs(
    realscript::game::GameApi& api,
    EngineScriptStubCallbacks callbacks = {}) {
    auto logFn = callbacks.onLog;
    auto dtFn = callbacks.getDeltaTime;
    auto elapsedFn = callbacks.getElapsedTime;
    auto pressedFn = callbacks.isActionPressed;
    auto justPressedFn = callbacks.isActionJustPressed;
    auto justReleasedFn = callbacks.isActionJustReleased;
    auto axisXFn = callbacks.getAxis2DX;
    auto axisYFn = callbacks.getAxis2DY;
    auto mouseDxFn = callbacks.getMouseDeltaX;
    auto mouseDyFn = callbacks.getMouseDeltaY;

    // --- Aero.Runtime ---
    api.function("Aero.Runtime", "Log", [logFn](std::string msg) {
        if (logFn) logFn(0, std::move(msg));
    });
    api.function("Aero.Runtime", "LogWarning", [logFn](std::string msg) {
        if (logFn) logFn(1, std::move(msg));
    });
    api.function("Aero.Runtime", "LogError", [logFn](std::string msg) {
        if (logFn) logFn(2, std::move(msg));
    });

    // --- Aero.Engine: Core & Logging ---
    api.function("Aero.Engine", "Log", [logFn](std::string msg) {
        if (logFn) logFn(0, std::move(msg));
    });
    api.function("Aero.Engine", "LogWarning", [logFn](std::string msg) {
        if (logFn) logFn(1, std::move(msg));
    });
    api.function("Aero.Engine", "LogError", [logFn](std::string msg) {
        if (logFn) logFn(2, std::move(msg));
    });
    api.function("Aero.Engine", "GetDeltaTime", [dtFn]() -> double {
        return dtFn ? dtFn() : (1.0 / 60.0);
    });
    api.function("Aero.Engine", "GetElapsedTime", [elapsedFn]() -> double {
        return elapsedFn ? elapsedFn() : 0.0;
    });

    // --- Aero.Engine: Input ---
    api.function("Aero.Engine", "IsActionPressed", [pressedFn](std::string action) -> bool {
        return pressedFn ? pressedFn(action) : false;
    });
    api.function("Aero.Engine", "IsActionJustPressed", [justPressedFn](std::string action) -> bool {
        return justPressedFn ? justPressedFn(action) : false;
    });
    api.function("Aero.Engine", "IsActionJustReleased", [justReleasedFn](std::string action) -> bool {
        return justReleasedFn ? justReleasedFn(action) : false;
    });
    api.function("Aero.Engine", "GetAxis2DX", [axisXFn](std::string axis) -> double {
        return axisXFn ? axisXFn(axis) : 0.0;
    });
    api.function("Aero.Engine", "GetAxis2DY", [axisYFn](std::string axis) -> double {
        return axisYFn ? axisYFn(axis) : 0.0;
    });
    api.function("Aero.Engine", "GetMouseDeltaX", [mouseDxFn]() -> double {
        return mouseDxFn ? mouseDxFn() : 0.0;
    });
    api.function("Aero.Engine", "GetMouseDeltaY", [mouseDyFn]() -> double {
        return mouseDyFn ? mouseDyFn() : 0.0;
    });
    api.function("Aero.Engine", "GetMouseNormX", []() -> double { return 0.5; });
    api.function("Aero.Engine", "GetMouseNormY", []() -> double { return 0.5; });
    api.function("Aero.Engine", "GetMouseWheelDelta", []() -> double { return 0.0; });
    api.function("Aero.Engine", "GetMouseViewportEdgeX", [](int) -> int { return 0; });
    api.function("Aero.Engine", "GetMouseViewportEdgeY", [](int) -> int { return 0; });
    api.function("Aero.Engine", "GetWorldPressNormX", [](int) -> double { return -1.0; });
    api.function("Aero.Engine", "GetWorldPressNormY", [](int) -> double { return -1.0; });
    api.function("Aero.Engine", "IsMouseOverHud", []() -> bool { return false; });
    // Compile-time signature parity with AeroEngine; the UI-only sandbox has no world cursor.
    api.function("Aero.Engine", "SetGameCursor2D", [](std::string, int, int) -> bool { return false; });
    api.function("Aero.Engine", "ScreenToWorld2DX", [](double, double) -> double { return 0.0; });
    api.function("Aero.Engine", "ScreenToWorld2DY", [](double, double) -> double { return 0.0; });
    api.function("Aero.Engine", "GetCameraOrthoHeight", [](std::int64_t) -> double { return 6.0; });
    api.function("Aero.Engine", "SetCameraOrthoHeight", [](std::int64_t, double) -> bool { return true; });

    // --- Aero.Engine: Transform & Entities ---
    api.function("Aero.Engine", "TranslateEntity", [](std::int64_t, double, double, double) -> bool { return true; });
    api.function("Aero.Engine", "SetEntityPosition", [](std::int64_t, double, double, double) -> bool { return true; });
    api.function("Aero.Engine", "GetEntityPositionX", [](std::int64_t) -> double { return 0.0; });
    api.function("Aero.Engine", "GetEntityPositionY", [](std::int64_t) -> double { return 0.0; });
    api.function("Aero.Engine", "GetEntityWorldPositionX", [](std::int64_t) -> double { return 0.0; });
    api.function("Aero.Engine", "GetEntityWorldPositionY", [](std::int64_t) -> double { return 0.0; });
    api.function("Aero.Engine", "GetEntityPositionZ", [](std::int64_t) -> double { return 0.0; });
    api.function("Aero.Engine", "SpawnEntity", [](std::string) -> std::int64_t { return 0; });
    api.function("Aero.Engine", "DestroyEntity", [](std::int64_t) -> bool { return true; });
    api.function("Aero.Engine", "IsEntityAlive", [](std::int64_t) -> bool { return true; });
    api.function("Aero.Engine", "FindEntityByName", [](std::string) -> std::int64_t { return 0; });
    api.function("Aero.Engine", "FindEntityByUniqueName", [](std::string) -> std::int64_t { return 0; });
    api.function("Aero.Engine", "SetEntityActive", [](std::int64_t, bool) -> bool { return true; });
    api.function("Aero.Engine", "IsEntityActive", [](std::int64_t) -> bool { return true; });
    api.function("Aero.Engine", "SetParent", [](std::int64_t, std::int64_t) -> bool { return true; });
    api.function("Aero.Engine", "GetParent", [](std::int64_t) -> std::int64_t { return 0; });
    api.function("Aero.Engine", "AddToGroup", [](std::int64_t, std::string) -> bool { return true; });
    api.function("Aero.Engine", "IsInGroup", [](std::int64_t, std::string) -> bool { return false; });
    api.function("Aero.Engine", "GetGroupCount", [](std::string) -> std::int32_t { return 0; });
    api.function("Aero.Engine", "GetChildByName", [](std::int64_t, std::string) -> std::int64_t { return 0; });
    api.function("Aero.Engine", "EntityHasComponent", [](std::int64_t, std::string) -> bool { return false; });
    api.function("Aero.Engine", "EntityHasProperty", [](std::int64_t, std::string) -> bool { return false; });
    api.function("Aero.Engine", "GetEntityPropertyBool", [](std::int64_t, std::string, bool fallback) -> bool { return fallback; });
    api.function("Aero.Engine", "SetEntityPropertyBool", [](std::int64_t, std::string, bool) -> bool { return false; });
    api.function("Aero.Engine", "GetEntityPropertyInt", [](std::int64_t, std::string, std::int64_t fallback) -> std::int64_t { return fallback; });
    api.function("Aero.Engine", "SetEntityPropertyInt", [](std::int64_t, std::string, std::int64_t) -> bool { return false; });
    api.function("Aero.Engine", "GetEntityPropertyFloat", [](std::int64_t, std::string, double fallback) -> double { return fallback; });
    api.function("Aero.Engine", "SetEntityPropertyFloat", [](std::int64_t, std::string, double) -> bool { return false; });
    api.function("Aero.Engine", "GetEntityPropertyString", [](std::int64_t, std::string, std::string fallback) -> std::string { return fallback; });
    api.function("Aero.Engine", "SetEntityPropertyString", [](std::int64_t, std::string, std::string) -> bool { return false; });
    api.function("Aero.Engine", "FindChild", [](std::int64_t, std::string) -> std::int64_t { return 0; });
    api.function("Aero.Engine", "GetNode", [](std::int64_t, std::string) -> std::int64_t { return 0; });
    api.function("Aero.Engine", "GetChildCount", [](std::int64_t) -> std::int32_t { return 0; });
    api.function("Aero.Engine", "GetChild", [](std::int64_t, std::int32_t) -> std::int64_t { return 0; });

    api.function("Aero.Engine", "SetCollisionDisabled2D", [](std::int64_t, bool) -> bool { return true; });
    api.function("Aero.Engine", "IsCollisionDisabled2D", [](std::int64_t) -> bool { return false; });
    api.function("Aero.Engine", "SetCollisionSize2D", [](std::int64_t, double, double) -> bool { return true; });
    api.function("Aero.Engine", "SetCollisionOffset2D", [](std::int64_t, double, double) -> bool { return true; });
    api.function("Aero.Engine", "SetCollisionLayer2D", [](std::int64_t, std::int32_t) -> bool { return true; });
    api.function("Aero.Engine", "GetEntityRotationX", [](std::int64_t) -> double { return 0.0; });
    api.function("Aero.Engine", "GetEntityRotationY", [](std::int64_t) -> double { return 0.0; });
    api.function("Aero.Engine", "GetEntityRotationZ", [](std::int64_t) -> double { return 0.0; });
    api.function("Aero.Engine", "SetEntityRotation", [](std::int64_t, double, double, double) -> bool { return true; });
    api.function("Aero.Engine", "SetEntityRotationZ", [](std::int64_t, double) -> bool { return true; });
    api.function("Aero.Engine", "SetEntityScale", [](std::int64_t, double, double, double) -> bool { return true; });
    api.function("Aero.Engine", "LookAt3D", [](std::int64_t, double, double, double) -> bool { return true; });

    // --- Aero.Engine: 2D Sprite, Physics, Motion & Queries ---
    api.function("Aero.Engine", "SetSpriteFlip2D", [](std::int64_t, bool, bool) -> bool { return true; });
    api.function("Aero.Engine", "SetSpriteSlice2D", [](std::int64_t, std::string) -> bool { return true; });
    api.function("Aero.Engine", "SetSpriteColor2D", [](std::int64_t, double, double, double, double) -> bool { return true; });
    api.function("Aero.Engine", "SetSpriteTexture2D", [](std::int64_t, std::string) -> bool { return true; });
    api.function("Aero.Engine", "SetSpriteUvRect2D", [](std::int64_t, double, double, double, double) -> bool { return true; });
    api.function("Aero.Engine", "SetSpriteSize2D", [](std::int64_t, double, double) -> bool { return true; });
    api.function("Aero.Engine", "SetSpriteSortingOrder2D", [](std::int64_t, std::int32_t) -> bool { return true; });
    api.function("Aero.Engine", "SetSpriteYSort2D", [](std::int64_t, bool) -> bool { return true; });
    api.function("Aero.Engine", "SetSpriteSecondaryTextures2D", [](std::int64_t, std::string, std::string) -> bool { return true; });
    api.function("Aero.Engine", "SetSpriteMaskTint2D", [](std::int64_t, double, double, double, double) -> bool { return true; });
    api.function("Aero.Engine", "SetSpriteTeamColor2D", [](std::int64_t, double, double, double) -> bool { return true; });
    api.function("Aero.Engine", "SetEntitiesPosition2DBatch", [](std::vector<std::int64_t>, std::vector<double>, std::vector<double>, std::int32_t count) -> std::int32_t { return count; });
    api.function("Aero.Engine", "SetSpritesUvFlip2DBatch", [](std::vector<std::int64_t>, std::vector<double>, std::vector<double>, std::vector<double>, std::vector<double>, std::vector<bool>, std::int32_t count) -> std::int32_t { return count; });
    api.function("Aero.Engine", "SetScriptInstructionBudget", [](std::int64_t) -> bool { return true; });
    api.function("Aero.Engine", "DrawOverlayRect2D", [](double, double, double, double, double, double, double, double, bool, std::int32_t) {});
    api.function("Aero.Engine", "DrawOverlayLine2D", [](double, double, double, double, double, double, double, double, double, std::int32_t) {});
    api.function("Aero.Engine", "DrawOverlayCircle2D", [](double, double, double, double, double, double, double, double, double, std::int32_t) {});
    api.function("Aero.Engine", "SetVelocity2D", [](std::int64_t, double, double) -> bool { return true; });
    api.function("Aero.Engine", "GetVelocity2DX", [](std::int64_t) -> double { return 0.0; });
    api.function("Aero.Engine", "GetVelocity2DY", [](std::int64_t) -> double { return 0.0; });
    api.function("Aero.Engine", "AddImpulse2D", [](std::int64_t, double, double) -> bool { return true; });
    api.function("Aero.Engine", "MoveAndSlide2D", [](std::int64_t, double, double, double) -> bool { return false; });
    api.function("Aero.Engine", "IsOnFloor2D", [](std::int64_t) -> bool { return false; });
    api.function("Aero.Engine", "IsOnWall2D", [](std::int64_t) -> bool { return false; });
    api.function("Aero.Engine", "IsOnCeiling2D", [](std::int64_t) -> bool { return false; });
    api.function("Aero.Engine", "GetFloorNormalX2D", [](std::int64_t) -> double { return 0.0; });
    api.function("Aero.Engine", "GetFloorNormalY2D", [](std::int64_t) -> double { return 1.0; });
    api.function("Aero.Engine", "OverlapBox2DFirst", [](double, double, double, double, std::int64_t) -> std::int64_t { return 0; });
    api.function("Aero.Engine", "Raycast2DHitEntity", [](double, double, double, double, double) -> std::int64_t { return 0; });
    api.function("Aero.Engine", "MotionSetFloat", [](std::int64_t, std::string, double) -> bool { return true; });
    api.function("Aero.Engine", "MotionSetInt", [](std::int64_t, std::string, std::int32_t) -> bool { return true; });
    api.function("Aero.Engine", "MotionSetBool", [](std::int64_t, std::string, bool) -> bool { return true; });
    api.function("Aero.Engine", "MotionFireTrigger", [](std::int64_t, std::string) -> bool { return true; });
    api.function("Aero.Engine", "MotionPlayState", [](std::int64_t, std::string) -> bool { return true; });
    api.function("Aero.Engine", "AnimSetFloat", [](std::int64_t, std::string, double) -> bool { return true; });
    api.function("Aero.Engine", "AttachScript", [](std::int64_t, std::string) -> bool { return true; });
    api.function("Aero.Engine", "SetScriptInt", [](std::int64_t, std::string, std::string, std::int32_t) -> bool { return true; });
    api.function("Aero.Engine", "SetScriptFloat", [](std::int64_t, std::string, std::string, double) -> bool { return true; });
    api.function("Aero.Engine", "AnimSetInt", [](std::int64_t, std::string, std::int32_t) -> bool { return true; });
    api.function("Aero.Engine", "AnimSetBool", [](std::int64_t, std::string, bool) -> bool { return true; });
    api.function("Aero.Engine", "AnimFireTrigger", [](std::int64_t, std::string) -> bool { return true; });
    api.function("Aero.Engine", "AnimPlayState", [](std::int64_t, std::string) -> bool { return true; });
    api.function("Aero.Engine", "AnimGetCurrentState", [](std::int64_t) -> std::string { return {}; });
    api.function("Aero.Engine", "AnimSetDirectionIndex", [](std::int64_t, std::int32_t) -> bool { return true; });
    api.function("Aero.Engine", "AnimSetDirectionAngleDeg", [](std::int64_t, double) -> bool { return true; });
    api.function("Aero.Engine", "AnimSetDirectionVector", [](std::int64_t, double, double) -> bool { return true; });
    api.function("Aero.Engine", "AnimSetSpeed", [](std::int64_t, double) -> bool { return true; });
    api.function("Aero.Engine", "AnimForceFrame", [](std::int64_t, std::string, std::int32_t) -> bool { return true; });
    api.function("Aero.Engine", "AnimSetSkin", [](std::int64_t, std::string) -> bool { return true; });
    api.function("Aero.Engine", "AnimSetSlotTexture", [](std::int64_t, std::string, std::string) -> bool { return true; });
    api.function("Aero.Engine", "AnimSetTrackVisible", [](std::int64_t, std::string, bool) -> bool { return true; });
    api.function("Aero.Engine", "AnimEquip", [](std::int64_t, std::string, std::string, std::string) -> bool { return true; });
    api.function("Aero.Engine", "AnimClearEquip", [](std::int64_t, std::string) -> bool { return true; });
    api.function("Aero.Engine", "AnimSetHitstop", [](std::int64_t, std::int32_t) -> bool { return true; });
    api.function("Aero.Engine", "AnimIsInWindow", [](std::int64_t, std::string, std::string) -> bool { return false; });
    api.function("Aero.Engine", "AnimResetTrigger", [](std::int64_t, std::string) -> bool { return true; });
    api.function("Aero.Engine", "AnimSetLayerWeight", [](std::int64_t, std::int32_t, double) -> bool { return true; });
    api.function("Aero.Engine", "AnimGetRootMotionDeltaX", [](std::int64_t) -> double { return 0.0; });
    api.function("Aero.Engine", "AnimGetRootMotionDeltaY", [](std::int64_t) -> double { return 0.0; });
    api.function("Aero.Engine", "AnimClearRootMotion", [](std::int64_t) -> bool { return true; });
    api.function("Aero.Engine", "GetSocketWorldX", [](std::int64_t, std::string) -> double { return 0.0; });
    api.function("Aero.Engine", "GetSocketWorldY", [](std::int64_t, std::string) -> double { return 0.0; });
    api.function("Aero.Engine", "GetSocketWorldRotDeg", [](std::int64_t, std::string) -> double { return 0.0; });
    api.function("Aero.Engine", "AttachToSocket", [](std::int64_t, std::int64_t, std::string) -> bool { return true; });
    api.function("Aero.Engine", "UnmountFromSocket", [](std::int64_t) -> bool { return true; });
    api.function("Aero.Engine", "SetSpriteMaskTint", [](std::int64_t, double, double, double, double) -> bool { return true; });
    api.function("Aero.Engine", "ParticleEmitBurst", [](std::int64_t, std::int32_t) -> bool { return true; });
    api.function("Aero.Engine", "SetParticleEmitting2D", [](std::int64_t, bool) -> bool { return true; });
    api.function("Aero.Engine", "AddAnimator2D", [](std::int64_t, std::string, std::string, bool, double) -> bool { return true; });
    api.function("Aero.Engine", "InstantiateAnim2D", [](std::string, double, double, double) -> std::int64_t { return 0; });
    api.function("Aero.Engine", "SpawnAtSocket", [](std::int64_t, std::string, std::string) -> std::int64_t { return 0; });
    api.function("Aero.Engine", "AddSpriteRenderer2D", [](std::int64_t, std::string, std::string, double, double, std::int32_t, bool) -> bool { return true; });
    api.function("Aero.Engine", "AddMotionScene", [](std::int64_t, std::string, std::string, bool, double) -> bool { return true; });
    api.function("Aero.Engine", "AddCameraTrauma", [](double) {});

    // --- Aero.Engine: 2D Tilemap, Derived/Override Layers, Grid A* & FlowField ---
    api.function("Aero.Engine", "TilemapGetWidth", [](std::int64_t) -> std::int32_t { return 0; });
    api.function("Aero.Engine", "TilemapGetHeight", [](std::int64_t) -> std::int32_t { return 0; });
    api.function("Aero.Engine", "TilemapGetOriginX", [](std::int64_t) -> double { return 0.0; });
    api.function("Aero.Engine", "TilemapGetOriginY", [](std::int64_t) -> double { return 0.0; });
    api.function("Aero.Engine", "TilemapSetRuntimeBlocked", [](std::int64_t, std::int32_t, std::int32_t, bool) -> bool { return false; });
    api.function("Aero.Engine", "TilemapWorldToCellX", [](std::int64_t, double, double) -> std::int32_t { return 0; });
    api.function("Aero.Engine", "TilemapWorldToCellY", [](std::int64_t, double, double) -> std::int32_t { return 0; });
    api.function("Aero.Engine", "TilemapCellToWorldX", [](std::int64_t, std::int32_t, std::int32_t) -> double { return 0.0; });
    api.function("Aero.Engine", "TilemapCellToWorldY", [](std::int64_t, std::int32_t, std::int32_t) -> double { return 0.0; });
    api.function("Aero.Engine", "TilemapGetTile", [](std::int64_t, std::int32_t, std::int32_t) -> std::int32_t { return 0; });
    api.function("Aero.Engine", "TilemapSetTile", [](std::int64_t, std::int32_t, std::int32_t, std::int32_t) -> bool { return true; });
    api.function("Aero.Engine", "TilemapGetTileElevation", [](std::int64_t, std::int32_t, std::int32_t) -> std::int32_t { return 0; });
    api.function("Aero.Engine", "TilemapSetTileElevation", [](std::int64_t, std::int32_t, std::int32_t, std::int32_t) -> bool { return true; });
    api.function("Aero.Engine", "TilemapIsWalkable", [](std::int64_t, std::int32_t, std::int32_t) -> bool { return true; });
    api.function("Aero.Engine", "TilemapIsWorldPosWalkable", [](std::int64_t, double, double) -> bool { return true; });
    api.function("Aero.Engine", "TilemapIsBuildable", [](std::int64_t, std::int32_t, std::int32_t) -> bool { return true; });
    api.function("Aero.Engine", "TilemapBlocksVision", [](std::int64_t, std::int32_t, std::int32_t) -> bool { return false; });
    api.function("Aero.Engine", "TilemapGetMoveCost", [](std::int64_t, std::int32_t, std::int32_t) -> double { return 1.0; });
    api.function("Aero.Engine", "TilemapCanPlaceFootprint", [](std::int64_t, std::int32_t, std::int32_t, std::int32_t, std::int32_t) -> bool { return true; });
    api.function("Aero.Engine", "FindPathGrid2D", [](std::int64_t, std::int32_t, std::int32_t, std::int32_t, std::int32_t) -> std::int32_t { return 0; });
    api.function("Aero.Engine", "GetPathPointCount2D", []() -> std::int32_t { return 0; });
    api.function("Aero.Engine", "GetPathPointX2D", [](std::int32_t) -> double { return 0.0; });
    api.function("Aero.Engine", "GetPathPointY2D", [](std::int32_t) -> double { return 0.0; });
    api.function("Aero.Engine", "BuildFlowField2D", [](std::int64_t, std::int32_t, std::int32_t) -> bool { return true; });
    api.function("Aero.Engine", "SampleFlowFieldX2D", [](double, double) -> double { return 0.0; });
    api.function("Aero.Engine", "SampleFlowFieldY2D", [](double, double) -> double { return 0.0; });
    api.function("Aero.Engine", "TilemapPaintDynamicMask", [](std::int64_t, std::int32_t, std::int32_t, std::int32_t, std::int32_t) -> bool { return true; });

    // --- Aero.Engine: 3D Physics, Navigation & Animation ---
    api.function("Aero.Engine", "SetVelocity3D", [](std::int64_t, double, double, double) -> bool { return true; });
    api.function("Aero.Engine", "GetVelocity3DX", [](std::int64_t) -> double { return 0.0; });
    api.function("Aero.Engine", "GetVelocity3DY", [](std::int64_t) -> double { return 0.0; });
    api.function("Aero.Engine", "GetVelocity3DZ", [](std::int64_t) -> double { return 0.0; });
    api.function("Aero.Engine", "AddImpulse3D", [](std::int64_t, double, double, double) -> bool { return true; });
    api.function("Aero.Engine", "OverlapSphere3DFirst", [](double, double, double, double, std::int64_t) -> std::int64_t { return 0; });
    api.function("Aero.Engine", "Raycast3DHitEntity", [](double, double, double, double, double, double, double) -> std::int64_t { return 0; });
    api.function("Aero.Engine", "Raycast3DDistance", [](double, double, double, double, double, double, double) -> double { return -1.0; });
    api.function("Aero.Engine", "MoveAndSlide3D", [](std::int64_t, double, double, double, double) -> bool { return false; });
    api.function("Aero.Engine", "IsOnFloor3D", [](std::int64_t) -> bool { return false; });
    api.function("Aero.Engine", "IsOnWall3D", [](std::int64_t) -> bool { return false; });
    api.function("Aero.Engine", "BakeNavMesh3D", [](double, double) -> std::int64_t { return 0; });
    api.function("Aero.Engine", "SetNavAgentTarget3D", [](std::int64_t, double, double, double) -> bool { return true; });
    api.function("Aero.Engine", "PlayAnim3D", [](std::int64_t, std::string, bool) -> bool { return true; });
    api.function("Aero.Engine", "CrossFadeAnim3D", [](std::int64_t, std::string, double, bool) -> bool { return true; });
    api.function("Aero.Engine", "SetLightIntensity3D", [](std::int64_t, double) -> bool { return true; });
    api.function("Aero.Engine", "SetLightColor3D", [](std::int64_t, double, double, double) -> bool { return true; });
    api.function("Aero.Engine", "SetParticleEmitting3D", [](std::int64_t, bool) -> bool { return true; });

    // --- Aero.Engine: Signals, Audio, HUD, Save & Timers ---
    api.function("Aero.Engine", "EmitSignal", [](std::int64_t, std::string) -> bool { return true; });
    api.function("Aero.Engine", "ConnectSignal", [](std::int64_t, std::string, std::string, std::int64_t, std::string, std::string) -> bool { return true; });
    api.function("Aero.Engine", "PlayAudio", [](std::string, double, bool) -> std::int64_t { return 0; });
    api.function("Aero.Engine", "PlayAudio3D", [](std::string, double, double, double, double, double) -> std::int64_t { return 0; });
    api.function("Aero.Engine", "StopAudio", [](std::int64_t) -> bool { return true; });
    api.function("Aero.Engine", "SetBusVolume", [](std::string, double) -> bool { return true; });
    api.function("Aero.Engine", "SetHudText", [](std::string, std::string) -> bool { return true; });
    api.function("Aero.Engine", "GetHudText", [](std::string) -> std::string { return {}; });
    api.function("Aero.Engine", "SetHudVisible", [](std::string, bool) -> bool { return true; });
    api.function("Aero.Engine", "SetHudState", [](std::string) -> bool { return true; });
    api.function("Aero.Engine", "SetHudProgress", [](std::string, double) -> bool { return true; });
    api.function("Aero.Engine", "SetHudImageViewbox", [](std::string, double, double, double, double) -> bool { return true; });
    api.function("Aero.Engine", "SetHudData", [](std::string, std::string) -> bool { return true; });
    api.function("Aero.Engine", "PollHudCommand", []() -> std::string { return {}; });
    api.function("Aero.Engine", "SaveSlot", [](std::string, std::string) -> bool { return true; });
    api.function("Aero.Engine", "LoadSlot", [](std::string) -> std::string { return {}; });
    api.function("Aero.Engine", "GetCurrentEntityId", []() -> std::int64_t { return 0; });
    api.function("Aero.Engine", "ResolveExternalEntityId", [](std::int64_t id) -> std::int64_t { return id; });
    api.function("Aero.Engine", "InstantiatePrefab", [](std::string, double, double, double) -> std::int64_t { return 0; });
    api.function("Aero.Engine", "ScheduleTimer", [](std::int64_t, std::string, double, bool) -> std::int64_t { return 0; });
    api.function("Aero.Engine", "CancelTimer", [](std::int64_t) -> bool { return true; });
}

[[nodiscard]] inline realscript::compiler::SourceFile BuildBehaviorSdkSourceFile() {
    realscript::compiler::SourceFile sf;
    sf.path = "__aero_behavior_sdk.rs";
    sf.content =
        "module Aero.Behavior;\n"
        "import Aero.Engine;\n\n"
        "bool __aeSetVel2D(long id, double vx, double vy) { return SetVelocity2D(id, vx, vy); }\n"
        "bool __aeAddImp2D(long id, double ix, double iy) { return AddImpulse2D(id, ix, iy); }\n"
        "bool __aeSlide2D(long id, double vx, double vy, double dt) { return MoveAndSlide2D(id, vx, vy, dt); }\n"
        "bool __aeSetVel3D(long id, double vx, double vy, double vz) { return SetVelocity3D(id, vx, vy, vz); }\n"
        "bool __aeAddImp3D(long id, double ix, double iy, double iz) { return AddImpulse3D(id, ix, iy, iz); }\n"
        "bool __aeSlide3D(long id, double vx, double vy, double vz, double dt) { return MoveAndSlide3D(id, vx, vy, vz, dt); }\n"
        "bool __aePlayAnim3D(long id, string clipName, bool loop) { return PlayAnim3D(id, clipName, loop); }\n"
        "bool __aeCrossFadeAnim3D(long id, string clipName, double fadeSec, bool loop) { return CrossFadeAnim3D(id, clipName, fadeSec, loop); }\n"
        "bool __aeLookAt3D(long id, double tx, double ty, double tz) { return LookAt3D(id, tx, ty, tz); }\n"
        "bool __aeSetParticleEmitting3D(long id, bool emitting) { return SetParticleEmitting3D(id, emitting); }\n\n"
        "public class Behavior {\n"
        "    private long __entityId;\n\n"
        "    public void OnCreate(long ownerEntityId) {\n"
        "        this.__entityId = ResolveExternalEntityId(ownerEntityId);\n"
        "        this.OnAwake();\n"
        "    }\n\n"
        "    public void OnCreate() {\n"
        "        this.__entityId = GetCurrentEntityId();\n"
        "        this.OnAwake();\n"
        "    }\n\n"
        "    public virtual void OnAwake() {}\n\n"
        "    public long GetEntityId() {\n"
        "        if (this.__entityId == 0) {\n"
        "            this.__entityId = GetCurrentEntityId();\n"
        "        }\n"
        "        return this.__entityId;\n"
        "    }\n\n"
        "    public bool Translate(double dx, double dy, double dz) {\n"
        "        return TranslateEntity(this.GetEntityId(), dx, dy, dz);\n"
        "    }\n\n"
        "    public bool Translate2D(double dx, double dy) {\n"
        "        return TranslateEntity(this.GetEntityId(), dx, dy, 0.0);\n"
        "    }\n\n"
        "    public bool SetPosition(double x, double y, double z) {\n"
        "        return SetEntityPosition(this.GetEntityId(), x, y, z);\n"
        "    }\n\n"
        "    public double PosX() { return GetEntityPositionX(this.GetEntityId()); }\n"
        "    public double PosY() { return GetEntityPositionY(this.GetEntityId()); }\n"
        "    public double PosZ() { return GetEntityPositionZ(this.GetEntityId()); }\n"
        "    public double RotationX() { return GetEntityRotationX(this.GetEntityId()); }\n"
        "    public double RotationY() { return GetEntityRotationY(this.GetEntityId()); }\n"
        "    public double RotationZ() { return GetEntityRotationZ(this.GetEntityId()); }\n"
        "    public double Velocity2DX() { return GetVelocity2DX(this.GetEntityId()); }\n"
        "    public double Velocity2DY() { return GetVelocity2DY(this.GetEntityId()); }\n"
        "    public double FloorNormalX2D() { return GetFloorNormalX2D(this.GetEntityId()); }\n"
        "    public double FloorNormalY2D() { return GetFloorNormalY2D(this.GetEntityId()); }\n"
        "    public bool SetFlip2D(bool flipX, bool flipY) { return SetSpriteFlip2D(this.GetEntityId(), flipX, flipY); }\n"
        "    public bool SetSpriteSlice(string sliceName) { return SetSpriteSlice2D(this.GetEntityId(), sliceName); }\n"
        "    public bool SetSpriteColor(double r, double g, double b, double a) { return SetSpriteColor2D(this.GetEntityId(), r, g, b, a); }\n\n"
        "    public bool SetVelocity2D(double vx, double vy) {\n"
        "        return __aeSetVel2D(this.GetEntityId(), vx, vy);\n"
        "    }\n\n"
        "    public bool AddImpulse2D(double ix, double iy) {\n"
        "        return __aeAddImp2D(this.GetEntityId(), ix, iy);\n"
        "    }\n\n"
        "    public bool MoveAndSlide2D(double vx, double vy, double dt) {\n"
        "        return __aeSlide2D(this.GetEntityId(), vx, vy, dt);\n"
        "    }\n\n"
        "    public bool IsOnFloor2D() { return IsOnFloor2D(this.GetEntityId()); }\n"
        "    public bool IsOnWall2D() { return IsOnWall2D(this.GetEntityId()); }\n"
        "    public bool IsOnCeiling2D() { return IsOnCeiling2D(this.GetEntityId()); }\n"
        "    public bool SetMotionFloat(string name, double val) { return MotionSetFloat(this.GetEntityId(), name, val); }\n"
        "    public bool SetMotionInt(string name, int val) { return MotionSetInt(this.GetEntityId(), name, val); }\n"
        "    public bool SetMotionBool(string name, bool val) { return MotionSetBool(this.GetEntityId(), name, val); }\n"
        "    public bool FireMotionTrigger(string name) { return MotionFireTrigger(this.GetEntityId(), name); }\n"
        "    public bool PlayMotionState(string stateOrClipName) { return MotionPlayState(this.GetEntityId(), stateOrClipName); }\n"
        "    public bool AnimSetFloat(string name, double val) { return AnimSetFloat(this.GetEntityId(), name, val); }\n"
        "    public bool AnimSetInt(string name, int val) { return AnimSetInt(this.GetEntityId(), name, val); }\n"
        "    public bool AnimSetBool(string name, bool val) { return AnimSetBool(this.GetEntityId(), name, val); }\n"
        "    public bool AnimFireTrigger(string name) { return AnimFireTrigger(this.GetEntityId(), name); }\n"
        "    public bool AnimPlayState(string stateOrClip) { return AnimPlayState(this.GetEntityId(), stateOrClip); }\n"
        "    public string AnimGetState() { return AnimGetCurrentState(this.GetEntityId()); }\n"
        "    public bool AnimSetDirection(int dir32) { return AnimSetDirectionIndex(this.GetEntityId(), dir32); }\n"
        "    public bool AnimSetDirectionAngle(double deg) { return AnimSetDirectionAngleDeg(this.GetEntityId(), deg); }\n"
        "    public bool AnimSetDirectionVector(double dx, double dy) { return AnimSetDirectionVector(this.GetEntityId(), dx, dy); }\n"
        "    public bool AnimSetSpeed(double speed) { return AnimSetSpeed(this.GetEntityId(), speed); }\n"
        "    public bool AnimForceFrame(string clipName, int frameIdx) { return AnimForceFrame(this.GetEntityId(), clipName, frameIdx); }\n"
        "    public bool AnimSetSkin(string skinName) { return AnimSetSkin(this.GetEntityId(), skinName); }\n"
        "    public bool AnimSetSlotTexture(string slotName, string texPath) { return AnimSetSlotTexture(this.GetEntityId(), slotName, texPath); }\n"
        "    public bool AnimSetTrackVisible(string trackName, bool visible) { return AnimSetTrackVisible(this.GetEntityId(), trackName, visible); }\n"
        "    public bool AnimEquip(string mountName, string assetPath, string sliceName) { return AnimEquip(this.GetEntityId(), mountName, assetPath, sliceName); }\n"
        "    public bool AnimClearEquip(string mountName) { return AnimClearEquip(this.GetEntityId(), mountName); }\n"
        "    public bool AnimSetHitstop(int ticks) { return AnimSetHitstop(this.GetEntityId(), ticks); }\n"
        "    public bool AnimIsInWindow(string kindOrName, string tag) { return AnimIsInWindow(this.GetEntityId(), kindOrName, tag); }\n"
        "    public bool AnimResetTrigger(string name) { return AnimResetTrigger(this.GetEntityId(), name); }\n"
        "    public bool AnimSetLayerWeight(int layerIdx, double weight) { return AnimSetLayerWeight(this.GetEntityId(), layerIdx, weight); }\n"
        "    public double AnimGetRootMotionDeltaX() { return AnimGetRootMotionDeltaX(this.GetEntityId()); }\n"
        "    public double AnimGetRootMotionDeltaY() { return AnimGetRootMotionDeltaY(this.GetEntityId()); }\n"
        "    public bool AnimClearRootMotion() { return AnimClearRootMotion(this.GetEntityId()); }\n"
        "    public double GetSocketX(string socketName) { return GetSocketWorldX(this.GetEntityId(), socketName); }\n"
        "    public double GetSocketY(string socketName) { return GetSocketWorldY(this.GetEntityId(), socketName); }\n"
        "    public double GetSocketRotDeg(string socketName) { return GetSocketWorldRotDeg(this.GetEntityId(), socketName); }\n"
        "    public bool MountToSocket(long parentId, string socketName) { return AttachToSocket(this.GetEntityId(), parentId, socketName); }\n"
        "    public bool UnmountFromSocket() { return UnmountFromSocket(this.GetEntityId()); }\n"
        "    public bool SetTeamTint(double r, double g, double b, double a) { return SetSpriteMaskTint(this.GetEntityId(), r, g, b, a); }\n"
        "    public bool EmitParticles2D(int count) { return ParticleEmitBurst(this.GetEntityId(), count); }\n"
        "    public bool SetParticlesEmitting2D(bool emitting) { return SetParticleEmitting2D(this.GetEntityId(), emitting); }\n"
        "    public bool AttachToSocket(long parentId, string socketName) { return AttachToSocket(this.GetEntityId(), parentId, socketName); }\n"
        "    public long InstantiateActor2D(string anim2dPath, double x, double y, double z) { return InstantiateAnim2D(anim2dPath, x, y, z); }\n"
        "    public long SpawnAtSocket(string socketName, string assetPath) { return SpawnAtSocket(this.GetEntityId(), socketName, assetPath); }\n"
        // Engine dispatches animation callbacks by name; they are not base-class methods.
        "    public bool SetVelocity3D(double vx, double vy, double vz) {\n"
        "        return __aeSetVel3D(this.GetEntityId(), vx, vy, vz);\n"
        "    }\n\n"
        "    public bool AddImpulse3D(double ix, double iy, double iz) {\n"
        "        return __aeAddImp3D(this.GetEntityId(), ix, iy, iz);\n"
        "    }\n\n"
        "    public bool MoveAndSlide3D(double vx, double vy, double vz, double dt) {\n"
        "        return __aeSlide3D(this.GetEntityId(), vx, vy, vz, dt);\n"
        "    }\n\n"
        "    public bool IsOnFloor3D() { return IsOnFloor3D(this.GetEntityId()); }\n"
        "    public bool IsOnWall3D() { return IsOnWall3D(this.GetEntityId()); }\n"
        "    public bool LookAt3D(double tx, double ty, double tz) { return __aeLookAt3D(this.GetEntityId(), tx, ty, tz); }\n"
        "    public bool SetParticleEmitting3D(bool emitting) { return __aeSetParticleEmitting3D(this.GetEntityId(), emitting); }\n"
        "    public bool SetNavTarget3D(double tx, double ty, double tz) { return SetNavAgentTarget3D(this.GetEntityId(), tx, ty, tz); }\n"
        "    public bool PlayAnim3D(string clipName, bool loop) { return __aePlayAnim3D(this.GetEntityId(), clipName, loop); }\n"
        "    public bool CrossFadeAnim3D(string clipName, double fadeSec, bool loop) { return __aeCrossFadeAnim3D(this.GetEntityId(), clipName, fadeSec, loop); }\n\n"
        "    public long Instantiate(string prefabPath, double x, double y, double z) {\n"
        "        return InstantiatePrefab(prefabPath, x, y, z);\n"
        "    }\n\n"
        "    public long StartTimer(string callbackMethod, double delaySec, bool repeat) {\n"
        "        return ScheduleTimer(this.GetEntityId(), callbackMethod, delaySec, repeat);\n"
        "    }\n\n"
        "    public bool StopTimer(long timerId) {\n"
        "        return CancelTimer(timerId);\n"
        "    }\n\n"
        "    public bool InGroup(string groupName) {\n"
        "        return IsInGroup(this.GetEntityId(), groupName);\n"
        "    }\n\n"
        "    public bool Emit(string signalName) {\n"
        "        return EmitSignal(this.GetEntityId(), signalName);\n"
        "    }\n\n"
        "    public long GetNode(string nodePath) { return GetNode(this.GetEntityId(), nodePath); }\n"
        "    public long GetOwnerId() { return this.GetEntityId(); }\n"
        "    public long GetChildByName(string name) { return GetChildByName(this.GetEntityId(), name); }\n"
        "    public bool HasComponent(string name) { return EntityHasComponent(this.GetEntityId(), name); }\n"
        "    public bool HasProperty(string path) { return EntityHasProperty(this.GetEntityId(), path); }\n"
        "    public bool GetPropertyBool(string path, bool fallback) { return GetEntityPropertyBool(this.GetEntityId(), path, fallback); }\n"
        "    public bool SetPropertyBool(string path, bool value) { return SetEntityPropertyBool(this.GetEntityId(), path, value); }\n"
        "    public long GetPropertyInt(string path, long fallback) { return GetEntityPropertyInt(this.GetEntityId(), path, fallback); }\n"
        "    public bool SetPropertyInt(string path, long value) { return SetEntityPropertyInt(this.GetEntityId(), path, value); }\n"
        "    public double GetPropertyFloat(string path, double fallback) { return GetEntityPropertyFloat(this.GetEntityId(), path, fallback); }\n"
        "    public bool SetPropertyFloat(string path, double value) { return SetEntityPropertyFloat(this.GetEntityId(), path, value); }\n"
        "    public string GetPropertyString(string path, string fallback) { return GetEntityPropertyString(this.GetEntityId(), path, fallback); }\n"
        "    public bool SetPropertyString(string path, string value) { return SetEntityPropertyString(this.GetEntityId(), path, value); }\n"
        "    public long FindChild(string childName) { return FindChild(this.GetEntityId(), childName); }\n"
        "    public int GetChildCount() { return GetChildCount(this.GetEntityId()); }\n"
        "    public long GetChild(int index) { return GetChild(this.GetEntityId(), index); }\n"
        "    public bool SetCollisionDisabled(bool disabled) { return SetCollisionDisabled2D(this.GetEntityId(), disabled); }\n\n"
        "    public bool DestroySelf() {\n"
        "        return DestroyEntity(this.GetEntityId());\n"
        "    }\n"
        "}\n";
    return sf;
}

[[nodiscard]] inline std::vector<realscript::compiler::SourceFile> BuildEngineAmbientStubSources(
    const realscript::game::GameApi& api) {
    std::vector<realscript::compiler::SourceFile> out = api.generatedSources();
    bool hasBehavior = false;
    for (const auto& sf : out) {
        if (sf.content.find("module Aero.Behavior;") != std::string::npos) {
            hasBehavior = true;
            break;
        }
    }
    if (!hasBehavior) {
        auto beh = BuildBehaviorSdkSourceFile();
        beh.path = "__aero_behavior_sdk.rscript";
        out.push_back(std::move(beh));
    }
    return out;
}

[[nodiscard]] inline std::string BuildEngineAmbientStubText(const realscript::game::GameApi& api) {
    std::string out;
    for (const auto& sf : api.generatedSources()) {
        out += sf.content;
        out.push_back('\n');
    }
    if (out.find("module Aero.Behavior;") == std::string::npos) {
        out += BuildBehaviorSdkSourceFile().content;
        out.push_back('\n');
    }
    return out;
}

inline void PrependBehaviorSdkIfMissing(std::vector<realscript::compiler::SourceFile>& sources) {
    for (const auto& sf : sources) {
        if (sf.path == "__aero_behavior_sdk.rs" ||
            sf.path == "__aero_behavior_sdk.rscript" ||
            sf.content.find("module Aero.Behavior;") != std::string::npos) {
            return;
        }
    }
    sources.insert(sources.begin(), BuildBehaviorSdkSourceFile());
}

} // namespace aero_studio
