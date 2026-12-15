#include "SessionInternal.hpp"
#include "TilemapReplayUiScope.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#include <shobjidl.h>
#ifdef GetObject
#undef GetObject
#endif
#ifdef DrawText
#undef DrawText
#endif
#ifdef PlaySound
#undef PlaySound
#endif
#endif

namespace aero_studio {

using namespace detail;

bool StudioWorkbenchSession::HandleTilemapPaintCellCommand(std::string_view inlineArgs, const EditorCommandPayload& payload) {
    if (IsTilemapEditingLocked()) return false;
    const std::uint64_t eid = payload.entityId != 0u ? payload.entityId : selectedEntityId_;
    if (eid == 0u) return false;
    int tx = static_cast<int>(payload.GetExtraInt("tx", payload.GetExtraInt("x", payload.codeCol)));
    int ty = static_cast<int>(payload.GetExtraInt("ty", payload.GetExtraInt("y", payload.codeLine)));
    int layerIdx = payload.extras.count("layerIdx")
        ? static_cast<int>(payload.GetExtraInt("layerIdx", tilemapActiveLayer_))
        : tilemapActiveLayer_;
    int mode = payload.extras.count("mode")
        ? static_cast<int>(payload.GetExtraInt("mode", tilemapBrushMode_))
        : tilemapBrushMode_;
    if (payload.extras.count("tileId")) {
        const int tid = static_cast<int>(payload.GetExtraInt("tileId", tilemapActiveTileId_));
        if (tid <= 0) {
            mode = 1; // Eraser
        } else {
            tilemapActiveTileId_ = tid;
            tilemapStampCols_ = 1;
            tilemapStampRows_ = 1;
            tilemapStampCsv_ = std::to_string(tid);
            if (mode == 1) mode = 0;
        }
    }
    const std::string spec = !inlineArgs.empty() ? std::string(inlineArgs) : payload.textPayload;
    if (!spec.empty()) {
        int vals[4] = {tx, ty, -999, layerIdx};
        int vi = 0;
        std::size_t pos = 0u;
        while (pos <= spec.size() && vi < 4) {
            const std::size_t cm = spec.find(',', pos);
            const std::string tok = (cm == std::string::npos) ? spec.substr(pos) : spec.substr(pos, cm - pos);
            if (!tok.empty()) vals[vi++] = std::atoi(tok.c_str());
            if (cm == std::string::npos) break;
            pos = cm + 1u;
        }
        if (vi >= 2) {
            tx = vals[0];
            ty = vals[1];
            if (vi >= 3 && vals[2] != -999) {
                if (vals[2] <= 0) {
                    mode = 1;
                } else {
                    tilemapActiveTileId_ = vals[2];
                    tilemapStampCols_ = 1;
                    tilemapStampRows_ = 1;
                    tilemapStampCsv_ = std::to_string(vals[2]);
                    mode = 0;
                }
            }
            if (vi >= 4) layerIdx = vals[3];
        }
    }
    return PaintTilemapCellsAtGrid(eid, layerIdx, tx, ty, mode, true);
}

void StudioWorkbenchSession::RegisterGraphAndTilemapCommands() {
    auto reg = [this](std::string id, EditorCommandHandler fn) {
        RegisterCommandHandler(std::move(id), std::move(fn));
    };
    auto createTilemapLayerEntity = [this](std::uint64_t preferredGridOrLayerId, std::string_view layerKindStr, std::string_view explicitName) -> bool {
        return CreateTilemapLayerEntity(preferredGridOrLayerId, layerKindStr, explicitName);
    };
    const auto bindTilemapAtlas = [this](const std::vector<std::uint64_t>& nodes, std::string_view requestedCard, std::string path) {
        return BindTilemapAtlas(nodes, requestedCard, std::move(path));
    };

    // Visual Graph Editor
    reg("graph_add_node", [this](const EditorCommandPayload& payload) {
        std::string kindOrTitle = payload.graphNodeKind.empty() ? payload.textPayload : payload.graphNodeKind;
        if (kindOrTitle.empty()) {
            if (graphEditor_.Domain() == VisualGraphDomain::BehaviorTree) kindOrTitle = "Action";
            else if (graphEditor_.Domain() == VisualGraphDomain::ShaderGraph) kindOrTitle = "ColorConst";
            else kindOrTitle = "State";
        }
        const auto existingNodes = graphEditor_.BuildViewNodes();
        const std::size_t idx = existingNodes.size();
        float nx = 60.0f + static_cast<float>(idx % 4u) * 210.0f;
        float ny = 60.0f + static_cast<float>(idx / 4u) * 125.0f;
        if (payload.GetExtraBool("hasCanvasPos", false)) {
            nx = static_cast<float>(payload.GetExtraDouble("canvasX", static_cast<double>(payload.pointerX)));
            ny = static_cast<float>(payload.GetExtraDouble("canvasY", static_cast<double>(payload.pointerY)));
        }
        const std::string addedId = graphEditor_.AddNode(kindOrTitle, nx, ny);
        if (!addedId.empty()) {
            if (payload.GetExtraBool("autoConnect", false) && !payload.graphFromNode.empty()) {
                const bool dragIsOut = payload.GetExtraBool("dragIsOut", true);
                const std::string& dragNode = payload.graphFromNode;
                const std::string& dragPin = payload.graphFromPin;
                const auto updatedNodes = graphEditor_.BuildViewNodes();
                for (const auto& vn : updatedNodes) {
                    if (vn.id != addedId) continue;
                    if (dragIsOut && !vn.inputs.empty()) {
                        (void)graphEditor_.ConnectPins(dragNode, dragPin, addedId, vn.inputs.front(), "");
                    } else if (!dragIsOut && !vn.outputs.empty()) {
                        (void)graphEditor_.ConnectPins(addedId, vn.outputs.front(), dragNode, dragPin, "");
                    }
                    break;
                }
            }
            transactionBus_.BreakCoalesceChain();
            selectedGraphNodeId_ = addedId;
            selectedGraphNodeIds_ = {addedId};
            if (!inspectorLocked_) {
                inspectorShowingGraphNode_ = true;
                inspectorShowingAsset_ = false;
            }
            SyncVisualGraphToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Graph", "Added node '" + addedId + "' (" + kindOrTitle + ")");
            return true;
        }
        return false;
    });

    reg("graph_connect", [this](const EditorCommandPayload& payload) {
        std::string fromNode = payload.graphFromNode;
        std::string toNode = payload.graphToNode;
        std::string fromPin = payload.graphFromPin;
        std::string toPin = payload.graphToPin;
        const auto viewNodes = graphEditor_.BuildViewNodes();
        if (fromNode.empty() || toNode.empty()) {
            if (selectedGraphNodeIds_.size() >= 2u) {
                fromNode = selectedGraphNodeIds_[0];
                toNode = selectedGraphNodeIds_[1];
            } else if (viewNodes.size() >= 2u) {
                fromNode = viewNodes[viewNodes.size() - 2u].id;
                toNode = viewNodes[viewNodes.size() - 1u].id;
            }
        }
        if (fromNode.empty() || toNode.empty()) return false;
        if (fromPin.empty() || toPin.empty()) {
            for (const auto& vn : viewNodes) {
                if (vn.id == fromNode && fromPin.empty() && !vn.outputs.empty()) fromPin = vn.outputs.front();
                if (vn.id == toNode && toPin.empty() && !vn.inputs.empty()) toPin = vn.inputs.front();
            }
        }
        if (graphEditor_.ConnectPins(fromNode, fromPin, toNode, toPin, payload.graphLinkLabel)) {
            transactionBus_.BreakCoalesceChain();
            SyncVisualGraphToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Graph", "Connected " + fromNode + " -> " + toNode);
            return true;
        }
        return false;
    });

    reg("graph_disconnect", [this](const EditorCommandPayload& payload) {
        const std::string fromNode = payload.graphFromNode;
        const std::string toNode = payload.graphToNode;
        const std::string pinOrLabel = payload.graphToPin.empty() ? payload.graphLinkLabel : payload.graphToPin;
        if (fromNode.empty() || toNode.empty()) return false;
        if (graphEditor_.DisconnectLink(fromNode, toNode, pinOrLabel)) {
            transactionBus_.BreakCoalesceChain();
            SyncVisualGraphToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Graph", "Disconnected " + fromNode + " -> " + toNode);
            return true;
        }
        return false;
    });

    reg("graph_disconnect_pin", [this](const EditorCommandPayload& payload) {
        const std::string nodeId = payload.graphNodeId;
        const std::string pinName = payload.textPayload;
        const bool isOut = payload.GetExtraBool("isOutput", true);
        if (nodeId.empty()) return false;
        const auto links = graphEditor_.BuildViewLinks();
        bool anyRemoved = false;
        for (const auto& l : links) {
            if (isOut) {
                if (l.fromNodeId == nodeId && (pinName.empty() || l.fromPin == pinName)) {
                    if (graphEditor_.DisconnectLink(l.fromNodeId, l.toNodeId, l.toPin)) {
                        anyRemoved = true;
                    }
                }
            } else {
                if (l.toNodeId == nodeId && (pinName.empty() || l.toPin == pinName)) {
                    if (graphEditor_.DisconnectLink(l.fromNodeId, l.toNodeId, l.toPin)) {
                        anyRemoved = true;
                    }
                }
            }
        }
        if (anyRemoved) {
            transactionBus_.BreakCoalesceChain();
            SyncVisualGraphToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return anyRemoved;
    });

    reg("graph_select_nodes", [this](const EditorCommandPayload& payload) {
        std::vector<std::string> nextIds;
        const std::string csv = payload.GetExtraString("selectedIds");
        if (!csv.empty()) {
            std::size_t pos = 0u;
            while (pos < csv.size()) {
                const std::size_t cm = csv.find(',', pos);
                const std::string item = csv.substr(pos, cm == std::string::npos ? std::string::npos : cm - pos);
                if (!item.empty() && graphEditor_.HasNode(item) &&
                    std::find(nextIds.begin(), nextIds.end(), item) == nextIds.end()) {
                    nextIds.push_back(item);
                }
                if (cm == std::string::npos) break;
                pos = cm + 1u;
            }
        }
        std::string primary = !payload.graphNodeId.empty() ? payload.graphNodeId : payload.textPayload;
        if (!primary.empty() && graphEditor_.HasNode(primary)) {
            if (std::find(nextIds.begin(), nextIds.end(), primary) == nextIds.end()) {
                nextIds.insert(nextIds.begin(), primary);
            }
        } else {
            primary = nextIds.empty() ? std::string{} : nextIds.front();
        }
        selectedGraphNodeIds_ = std::move(nextIds);
        selectedGraphNodeId_ = std::move(primary);
        if (!inspectorLocked_) {
            if (!selectedGraphNodeId_.empty()) {
                inspectorShowingGraphNode_ = true;
                inspectorShowingAsset_ = false;
            } else {
                inspectorShowingGraphNode_ = false;
            }
        }
        SyncVisualGraphToUi();
        SyncInspectorToUi();
        return true;
    });

    reg("graph_move_nodes", [this](const EditorCommandPayload& payload) {
        std::vector<std::pair<std::string, std::pair<float, float>>> moves;
        const std::string spec = payload.GetExtraString("nodeMoves");
        if (!spec.empty()) {
            std::size_t pos = 0u;
            while (pos < spec.size()) {
                const std::size_t semi = spec.find(';', pos);
                const std::string entry = spec.substr(pos, semi == std::string::npos ? std::string::npos : semi - pos);
                const std::size_t colon = entry.find(':');
                const std::size_t comma = (colon == std::string::npos) ? std::string::npos : entry.find(',', colon + 1u);
                if (colon != std::string::npos && comma != std::string::npos) {
                    const std::string nid = entry.substr(0u, colon);
                    const float nx = static_cast<float>(std::atof(entry.substr(colon + 1u, comma - colon - 1u).c_str()));
                    const float ny = static_cast<float>(std::atof(entry.substr(comma + 1u).c_str()));
                    if (!nid.empty() && std::isfinite(nx) && std::isfinite(ny)) {
                        moves.emplace_back(nid, std::make_pair(nx, ny));
                    }
                }
                if (semi == std::string::npos) break;
                pos = semi + 1u;
            }
        } else if (!payload.graphNodeId.empty()) {
            moves.emplace_back(payload.graphNodeId, std::make_pair(payload.pointerX, payload.pointerY));
        }
        if (moves.empty()) return false;
        const std::string mergeKey = payload.GetExtraString("mergeKey", "VisualGraph.MoveNodes");
        const bool ok = graphEditor_.MoveNodes(moves, mergeKey);
        if (ok) {
            const int phase = payload.extras.count("editPhase")
                ? static_cast<int>(payload.GetExtraInt("editPhase", 2))
                : payload.editPhase;
            if (mergeKey.empty() || phase == 2 || payload.GetExtraBool("commit", false)) {
                transactionBus_.BreakCoalesceChain();
                SyncVisualGraphToUi();
                SyncInspectorToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            }
        }
        return ok;
    });

    reg("graph_set_node_prop", [this](const EditorCommandPayload& payload) {
        const std::string nodeId = !payload.graphNodeId.empty() ? payload.graphNodeId : selectedGraphNodeId_;
        std::string key = payload.propPath;
        if (key.rfind("GraphNode/", 0) == 0) key = key.substr(10u);
        if (key.empty()) key = payload.GetExtraString("key");
        if (nodeId.empty() || key.empty()) return false;
        const std::string valStr = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("value", std::to_string(payload.floatVal));
        const std::string mergeKey = payload.GetExtraString("mergeKey");
        const bool ok = graphEditor_.SetNodeProperty(nodeId, key, valStr, mergeKey);
        if (ok) {
            if (mergeKey.empty()) transactionBus_.BreakCoalesceChain();
            SyncVisualGraphToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });

    auto removeGraphNodesHandler = [this](const EditorCommandPayload& payload) {
        std::vector<std::string> targets;
        const std::string csv = payload.GetExtraString("nodeIds");
        if (!csv.empty()) {
            std::size_t pos = 0u;
            while (pos < csv.size()) {
                const std::size_t cm = csv.find(',', pos);
                const std::string item = csv.substr(pos, cm == std::string::npos ? std::string::npos : cm - pos);
                if (!item.empty()) targets.push_back(item);
                if (cm == std::string::npos) break;
                pos = cm + 1u;
            }
        }
        if (targets.empty() && !payload.graphNodeId.empty()) {
            targets.push_back(payload.graphNodeId);
        }
        if (targets.empty() && !selectedGraphNodeIds_.empty()) {
            targets = selectedGraphNodeIds_;
        }
        if (targets.empty() && !selectedGraphNodeId_.empty()) {
            targets.push_back(selectedGraphNodeId_);
        }
        if (targets.empty()) {
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                aero::UnifiedValue v{};
                std::int64_t selIdx = -1;
                if (appHost_.ReadScriptMember(rootObj, "StateMachineGraph.SelectedNodeIndex", v) && v.tryGetInt64(selIdx)) {
                    const auto viewNodes = graphEditor_.BuildViewNodes();
                    if (selIdx >= 0 && static_cast<std::size_t>(selIdx) < viewNodes.size()) {
                        targets.push_back(viewNodes[static_cast<std::size_t>(selIdx)].id);
                    }
                }
            }
        }
        if (targets.empty()) {
            const auto viewNodes = graphEditor_.BuildViewNodes();
            if (!viewNodes.empty()) targets.push_back(viewNodes.back().id);
        }
        if (targets.empty()) return false;
        const bool ok = (targets.size() == 1u)
            ? graphEditor_.RemoveNode(targets.front())
            : graphEditor_.RemoveNodes(targets);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            for (const auto& rem : targets) {
                selectedGraphNodeIds_.erase(
                    std::remove(selectedGraphNodeIds_.begin(), selectedGraphNodeIds_.end(), rem),
                    selectedGraphNodeIds_.end());
                if (selectedGraphNodeId_ == rem) selectedGraphNodeId_.clear();
            }
            if (selectedGraphNodeId_.empty() && !selectedGraphNodeIds_.empty()) {
                selectedGraphNodeId_ = selectedGraphNodeIds_.front();
            }
            if (selectedGraphNodeId_.empty()) {
                inspectorShowingGraphNode_ = false;
            }
            SyncVisualGraphToUi();
            SyncInspectorToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Graph", "Removed " + std::to_string(targets.size()) + " graph node(s)");
            return true;
        }
        return false;
    };
    reg("graph_remove_node", removeGraphNodesHandler);
    reg("graph_remove_nodes", removeGraphNodesHandler);

    reg("graph_duplicate_nodes", [this](const EditorCommandPayload&) {
        std::vector<std::string> srcIds = selectedGraphNodeIds_;
        if (srcIds.empty() && !selectedGraphNodeId_.empty()) {
            srcIds.push_back(selectedGraphNodeId_);
        }
        if (srcIds.empty()) return false;
        const auto viewNodes = graphEditor_.BuildViewNodes();
        std::vector<std::string> newIds;
        for (const auto& sid : srcIds) {
            for (const auto& vn : viewNodes) {
                if (vn.id == sid) {
                    const std::string dupId = graphEditor_.AddNode(vn.title, vn.x + 36.0f, vn.y + 36.0f);
                    if (!dupId.empty()) newIds.push_back(dupId);
                    break;
                }
            }
        }
        if (newIds.empty()) return false;
        transactionBus_.BreakCoalesceChain();
        selectedGraphNodeIds_ = newIds;
        selectedGraphNodeId_ = newIds.front();
        if (!inspectorLocked_) {
            inspectorShowingGraphNode_ = true;
            inspectorShowingAsset_ = false;
        }
        SyncVisualGraphToUi();
        SyncInspectorToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("graph_save_compile", [this](const EditorCommandPayload&) {
        std::string saveErr;
        const bool saved = SaveActiveGraph(&saveErr);

        std::string compiledCode;
        bool isGlsl = false;
        std::string compileErr;
        const bool compiled = graphEditor_.CompileOutput(compiledCode, isGlsl, &compileErr);
        if (compiled) {
            lastCompiledGraphCode_ = compiledCode;
            lastCompiledGraphIsGlsl_ = isGlsl;
            if (isGlsl) {
                RenderShaderPreviewAndPublishTexture();
            } else {
                const auto allSources = GatherProjectScriptsAndGraphs();
                if (!allSources.empty()) {
                    lastReloadStats_ = uiPreviewRunner_->HotReloadScripts(allSources);
                    if (HasExternalRuntimeConnected()) {
                        lastReloadStats_ = externalRuntimeBridge_->HotReloadScripts(allSources);
                    }
                    ++scriptSchemaGenCounter_;
                    RegisterScriptTypesIntoSchemaRegistry();
                    RefreshDebugProgramBinding();
                }
            }
            AppendConsoleLog(
                ConsoleSeverity::Info,
                "Graph",
                std::string(isGlsl ? "Saved & compiled GLSL ShaderGraph (" : "Saved & compiled .agraph -> .g.rs (") +
                    std::to_string(compiledCode.size()) + " bytes)");
        } else {
            AppendConsoleLog(ConsoleSeverity::Error, "Graph", compileErr.empty() ? "Graph compile failed" : compileErr);
        }
        if (!saved && !saveErr.empty()) {
            AppendConsoleLog(ConsoleSeverity::Error, "Graph", saveErr);
        }
        RefreshGitStatus();
        SyncAssetBrowserToUi();
        SyncVisualGraphToUi();
        SyncStatusBarToUi();
        return saved && compiled;
    });

    // Tilemap Tool Strip & Brushes Drawer Commands
    reg("tilemap_mode_off", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = false;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_brush", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 0;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_eraser", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 1;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_rect", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 2;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_flood", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 3;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_eyedropper", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 4;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_line", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 5;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_terrain", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 6;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_scatter", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 7;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_doodad", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 8;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_elevation", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 9;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_mode_pick", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 11;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    const auto terrainProbeMode = [this](int mode) {
        const auto layer = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        const auto info = ReadTilemapDocInfo(schemaDoc_, layer);
        if (IsTilemapEditingLocked() || !info.isLayerEntity || info.gridShape != 0 ||
            info.layerMode == 1 || info.layerKind != (mode == 14 ? 5 : 3)) return false;
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = mode;
        terrainProbeLayer_ = layer;
        terrainProbeX_ = terrainProbeY_ = terrainProbeEndX_ = terrainProbeEndY_ = -1;
        terrainProbePath_.clear();
        SyncSceneViewportOverlaysToUi();
        return true;
    };
    reg("tilemap_mode_subgrid", [terrainProbeMode](const EditorCommandPayload&) { return terrainProbeMode(12); });
    reg("tilemap_mode_path", [terrainProbeMode](const EditorCommandPayload&) { return terrainProbeMode(13); });
    reg("tilemap_mode_footprint", [terrainProbeMode](const EditorCommandPayload&) { return terrainProbeMode(14); });
    reg("tilemap_select_cell", [this](const EditorCommandPayload& payload) {
        if (selectedEntityId_ == 0u) return false;
        tilemapEditCellTx_ = static_cast<int>(payload.GetExtraInt("tx", tilemapEditCellTx_));
        tilemapEditCellTy_ = static_cast<int>(payload.GetExtraInt("ty", tilemapEditCellTy_));
        tilemapHasEditCell_ = true;
        tilemapPolyDragVertex_ = -1;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_clear_selected_cell", [this](const EditorCommandPayload&) {
        tilemapHasEditCell_ = false;
        tilemapPolyDragVertex_ = -1;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_edit_selected_cell", [this](const EditorCommandPayload& payload) {
        const std::string op = payload.GetExtraString("op", payload.textPayload);
        return ApplySelectedTilemapCellEdit(op, payload);
    });
    reg("tilemap_mode_poly", [this](const EditorCommandPayload&) {
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 10;
        tilemapNavShape_ = 5;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_set_nav_shape", [this](const EditorCommandPayload& payload) {
        tilemapNavShape_ = std::clamp(static_cast<int>(payload.GetExtraInt("navShape", 0)), 0, 5);
        if (payload.extras.count("invert")) {
            tilemapNavInvert_ = payload.GetExtraBool("invert", tilemapNavInvert_);
        }
        tilemapBrushEnabled_ = true;
        if (tilemapNavShape_ == 5) {
            tilemapBrushMode_ = 11;
        } else if (tilemapBrushMode_ == 10 || tilemapBrushMode_ == 1 || tilemapBrushMode_ == 4) {
            tilemapBrushMode_ = 0;
        }
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_toggle_nav_invert", [this](const EditorCommandPayload& payload) {
        tilemapNavInvert_ = payload.extras.count("invert")
            ? payload.GetExtraBool("invert", !tilemapNavInvert_)
            : !tilemapNavInvert_;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_edit_nav_override", [this](const EditorCommandPayload&) {
        if (selectedEntityId_ == 0u) return false;
        std::uint64_t targetLayerId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        if (targetLayerId == 0u) targetLayerId = selectedEntityId_;
        const TilemapDocInfo curInfo = ReadTilemapDocInfo(schemaDoc_, targetLayerId);
        if (!curInfo.present) return false;
        const std::uint64_t gridId = curInfo.isGridEntity ? targetLayerId : curInfo.gridEntityId;
        if (gridId == 0u) return false;

        const int targetKind = (curInfo.isLayerEntity && curInfo.layerKind > 0) ? curInfo.layerKind : 3;
        std::uint64_t existingOvId = 0u;
        const auto siblingIds = CollectGridTilemapLayerIds(schemaDoc_, gridId);
        for (const auto lid : siblingIds) {
            const TilemapDocInfo li = ReadTilemapDocInfo(schemaDoc_, lid);
            if (li.layerKind == targetKind && li.layerMode == 2) {
                existingOvId = lid;
                break;
            }
        }

        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;

        // Ensure the Derived Navigation layer is visible so user sees merged result
        if (curInfo.isLayerEntity && curInfo.layerMode == 1) {
            for (auto& nr : working.NodesMutable()) {
                if (nr.meta.nodeId == targetLayerId) {
                    nr.meta.active = true;
                    break;
                }
            }
        }

        std::uint64_t ovId = existingOvId;
        if (ovId == 0u) {
            const std::string ovName = (targetKind == 3)
                ? "NavWalkabilityOverride"
                : ((targetKind == 1) ? "CollisionOverride" : "BuildGridOverride");
            ovId = working.CreateNode(ovName, gridId);
            if (ovId == 0u) return false;
            (void)working.AddComponentCard(ovId, "TilemapLayer");
            static constexpr const char* kKindNames[6] = {"Visual", "Collision", "OneWayPlatform", "Navigation", "FogOfWar", "BuildGrid"};
            (void)working.SetPropertyDirectWithoutUndo(ovId, "TilemapLayer", "LayerKind", kKindNames[std::clamp(targetKind, 0, 5)]);
            (void)working.SetPropertyDirectWithoutUndo(ovId, "TilemapLayer", "LayerMode", "Override");
            (void)working.SetPropertyDirectWithoutUndo(ovId, "TilemapLayer", "SortingOrder", std::to_string(curInfo.sortingOrder + 1));
            (void)working.SetPropertyDirectWithoutUndo(ovId, "TilemapLayer", "CollisionEnabled", "false");
            (void)working.SetPropertyDirectWithoutUndo(ovId, "TilemapLayer", "OneWayPlatform", "false");
            (void)working.SetPropertyDirectWithoutUndo(ovId, "TilemapLayer", "Color",
                targetKind == 3 ? "0.2000,0.8500,0.4500,0.3500" : "0.9600,0.6800,0.1600,0.4000");
        } else {
            for (auto& nr : working.NodesMutable()) {
                if (nr.meta.nodeId == ovId) {
                    nr.meta.active = true;
                    nr.meta.locked = false;
                    break;
                }
            }
        }

        const std::string after = working.SerializeToText();
        if (after != before) {
            if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Edit Navigation Override Layer",
                    before,
                    after,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }))) {
                return false;
            }
            transactionBus_.BreakCoalesceChain();
        }
        selectedEntityId_ = ovId;
        selectedEntityIds_ = {ovId};
        tilemapBrushEnabled_ = true;
        if (tilemapBrushMode_ == 1 || tilemapBrushMode_ == 4) tilemapBrushMode_ = 11;
        if (tilemapActiveTileId_ <= 0 || tilemapActiveTileId_ > 2) tilemapActiveTileId_ = 2;
        tilemapStampCols_ = 1;
        tilemapStampRows_ = 1;
        tilemapStampCsv_ = std::to_string(tilemapActiveTileId_);
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("tilemap_convert_nav_manual", [this](const EditorCommandPayload&) {
        if (selectedEntityId_ == 0u) return false;
        const std::uint64_t targetId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        const std::uint64_t effId = (targetId != 0u) ? targetId : selectedEntityId_;
        const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, effId);
        if (!info.present || !info.isLayerEntity) return false;

        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;
        (void)working.SetPropertyDirectWithoutUndo(effId, "TilemapLayer", "LayerMode", "Manual");
        for (auto& nr : working.NodesMutable()) {
            if (nr.meta.nodeId == effId) {
                nr.meta.locked = false;
                break;
            }
        }
        const std::string after = working.SerializeToText();
        if (after != before) {
            if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Convert TilemapLayer to Manual",
                    before,
                    after,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }))) {
                return false;
            }
            transactionBus_.BreakCoalesceChain();
        }
        tilemapBrushEnabled_ = true;
        if (tilemapActiveTileId_ <= 0 || tilemapActiveTileId_ > 2) tilemapActiveTileId_ = 1;
        tilemapStampCols_ = 1;
        tilemapStampRows_ = 1;
        tilemapStampCsv_ = std::to_string(tilemapActiveTileId_);
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("tilemap_set_cell_polygon", [this](const EditorCommandPayload& payload) {
        if (selectedEntityId_ == 0u) return false;
        std::uint64_t effId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        if (effId == 0u) effId = selectedEntityId_;
        TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, effId);
        if (!info.present || !info.isLayerEntity) return false;
        const bool convertedToManual = (info.layerMode == 1);
        const int ptx = payload.extras.count("tx")
            ? static_cast<int>(payload.GetExtraInt("tx", tilemapEditCellTx_))
            : tilemapEditCellTx_;
        const int pty = payload.extras.count("ty")
            ? static_cast<int>(payload.GetExtraInt("ty", tilemapEditCellTy_))
            : tilemapEditCellTy_;
        tilemapEditCellTx_ = ptx;
        tilemapEditCellTy_ = pty;
        tilemapHasEditCell_ = true;

        const bool invert = payload.extras.count("invert")
            ? payload.GetExtraBool("invert", false)
            : (payload.GetExtraString("mode", "walk") == "block");
        const std::string csv = payload.GetExtraString("polyCsv", payload.textPayload);
        std::vector<float> verts;
        std::size_t pos = 0u;
        while (pos <= csv.size()) {
            const std::size_t cm = csv.find(',', pos);
            const std::string tok = (cm == std::string::npos) ? csv.substr(pos) : csv.substr(pos, cm - pos);
            if (!tok.empty()) verts.push_back(std::clamp(std::strtof(tok.c_str(), nullptr), 0.0f, 1.0f));
            if (cm == std::string::npos) break;
            pos = cm + 1u;
        }
        if (verts.size() < 6u || (verts.size() % 2u) != 0u) return false;

        NavCellPolyData p{};
        p.tx = ptx;
        p.ty = pty;
        p.invert = invert;
        p.normVerts = std::move(verts);
        const std::string polyVal = FormatNavPolyValue(p);
        const std::string polyKey = NavPolyPropKey(ptx, pty);

        BeginTilemapChunkStroke();
        auto* deltas = &tilemapStrokeDeltas_;
        if (convertedToManual) {
            (void)RecordTilemapStrokeProp(
                schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
                deltas, effId, "TilemapLayer", "LayerMode", "Manual");
        }
        const int cx = FloorDiv16(ptx), cy = FloorDiv16(pty);
        const std::string chunkKey = "Chunk." + std::to_string(cx) + "." + std::to_string(cy);
        TileChunk16Data ch{};
        ch.cx = cx; ch.cy = cy;
        const std::string rawCh = schemaDoc_.GetPropertyValue(effId, "TilemapLayer", chunkKey);
        if (!rawCh.empty()) (void)ParseTilemapChunkValue(rawCh, ch);
        const std::size_t ci = static_cast<std::size_t>(FloorMod16(pty) * 16 + FloorMod16(ptx));
        const int writeTid = (info.layerMode == 2 && invert) ? 2 : 1;
        ch.tileIds[ci] = writeTid;
        ch.flags[ci] = TileCellFlagBits::PackWithNav(false, false, 0u, 0, 0, 5, invert);

        (void)RecordTilemapStrokeProp(
            schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
            deltas, effId, "TilemapLayer", chunkKey, FormatTilemapChunkValue(ch));
        (void)RecordTilemapStrokeProp(
            schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
            deltas, effId, "TilemapLayer", polyKey, polyVal);
        ReevaluateDerivedTilemapLayers(effId);
        CommitTilemapChunkStroke("Edit Nav Cell Polygon", convertedToManual);
        lastSoftwareSceneHash_ = 0u;
        SyncSceneViewportOverlaysToUi();
        SyncHardwareGizmosToUi();
        RenderSceneViewportAndPublishTexture();
        return true;
    });
    reg("tilemap_clear_cell_polygon", [this](const EditorCommandPayload& payload) {
        if (selectedEntityId_ == 0u) return false;
        std::uint64_t effId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        if (effId == 0u) effId = selectedEntityId_;
        const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, effId);
        if (!info.present || !info.isLayerEntity) return false;
        const bool convertedToManual = (info.layerMode == 1);
        const int ptx = payload.extras.count("tx")
            ? static_cast<int>(payload.GetExtraInt("tx", tilemapEditCellTx_))
            : tilemapEditCellTx_;
        const int pty = payload.extras.count("ty")
            ? static_cast<int>(payload.GetExtraInt("ty", tilemapEditCellTy_))
            : tilemapEditCellTy_;

        BeginTilemapChunkStroke();
        auto* deltas = &tilemapStrokeDeltas_;
        if (convertedToManual) {
            (void)RecordTilemapStrokeProp(
                schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
                deltas, effId, "TilemapLayer", "LayerMode", "Manual");
        }
        const int cx = FloorDiv16(ptx), cy = FloorDiv16(pty);
        const std::string chunkKey = "Chunk." + std::to_string(cx) + "." + std::to_string(cy);
        TileChunk16Data ch{};
        ch.cx = cx; ch.cy = cy;
        const std::string rawCh = schemaDoc_.GetPropertyValue(effId, "TilemapLayer", chunkKey);
        if (!rawCh.empty()) (void)ParseTilemapChunkValue(rawCh, ch);
        const std::size_t ci = static_cast<std::size_t>(FloorMod16(pty) * 16 + FloorMod16(ptx));
        if (info.layerMode == 2) {
            ch.tileIds[ci] = 0;
            ch.flags[ci] = 0u;
        } else {
            ch.flags[ci] = TileCellFlagBits::PackWithNav(false, false, 0u, 0, 0, 0, false);
        }
        (void)RecordTilemapStrokeProp(
            schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
            deltas, effId, "TilemapLayer", chunkKey, FormatTilemapChunkValue(ch));
        (void)RecordTilemapStrokeProp(
            schemaDoc_, externalRuntimeBridge_.get(), ActiveRuntimeBridge().IsRunning(),
            deltas, effId, "TilemapLayer", NavPolyPropKey(ptx, pty), "");
        ReevaluateDerivedTilemapLayers(effId);
        CommitTilemapChunkStroke("Clear Nav Cell Polygon", convertedToManual);
        lastSoftwareSceneHash_ = 0u;
        SyncSceneViewportOverlaysToUi();
        SyncHardwareGizmosToUi();
        RenderSceneViewportAndPublishTexture();
        return true;
    });
    reg("tilemap_rotate_90", [this](const EditorCommandPayload&) {
        tilemapPlaceRot90_ = (tilemapPlaceRot90_ + 1) & 3;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_flip_h", [this](const EditorCommandPayload&) {
        tilemapPlaceFlipH_ = !tilemapPlaceFlipH_;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_flip_v", [this](const EditorCommandPayload&) {
        tilemapPlaceFlipV_ = !tilemapPlaceFlipV_;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_elev_up", [this](const EditorCommandPayload&) {
        tilemapPlaceElevation_ = std::clamp(tilemapPlaceElevation_ + 1, -32, 32);
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_elev_down", [this](const EditorCommandPayload&) {
        tilemapPlaceElevation_ = std::clamp(tilemapPlaceElevation_ - 1, -32, 32);
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_toggle_dim_layers", [this](const EditorCommandPayload&) {
        tilemapDimInactiveLayers_ = !tilemapDimInactiveLayers_;
        if (HasExternalRuntimeConnected()) {
            (void)externalRuntimeBridge_->SetTilemapRenderOptions(tilemapDimInactiveLayers_,
                tilemapDebugOverlayMode_ <= 4 ? tilemapDebugOverlayMode_ : 0);
        }
        SyncTilemapPaletteToUi();
        RenderSceneViewportAndPublishTexture();
        return true;
    });
    reg("tilemap_cycle_debug_overlay", [this](const EditorCommandPayload& payload) {
        if (payload.extras.count("mode")) {
            tilemapDebugOverlayMode_ = std::clamp(static_cast<int>(payload.GetExtraInt("mode", 0)), 0, 8);
        } else {
            tilemapDebugOverlayMode_ = (tilemapDebugOverlayMode_ + 1) % 9;
        }
        if (HasExternalRuntimeConnected()) {
            (void)externalRuntimeBridge_->SetTilemapRenderOptions(tilemapDimInactiveLayers_,
                tilemapDebugOverlayMode_ <= 4 ? tilemapDebugOverlayMode_ : 0);
        }
        SyncTilemapPaletteToUi();
        SyncHardwareGizmosToUi();
        RenderSceneViewportAndPublishTexture();
        return true;
    });
    reg("tilemap_set_source", [this](const EditorCommandPayload& payload) {
        tilemapActiveSourceId_ = std::max(0, static_cast<int>(payload.GetExtraInt("sourceId", static_cast<std::int64_t>(std::lround(payload.floatVal)))));
        SyncTilemapPaletteToUi();
        return true;
    });
    reg("tilemap_set_terrain", [this](const EditorCommandPayload& payload) {
        tilemapActiveTerrainId_ = std::max(0, static_cast<int>(payload.GetExtraInt("terrainId", static_cast<std::int64_t>(std::lround(payload.floatVal)))));
        if (payload.extras.count("terrainSetId")) {
            tilemapActiveTerrainSetId_ = std::max(1, static_cast<int>(payload.GetExtraInt("terrainSetId", 1)));
        }
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 6;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_set_doodad", [this](const EditorCommandPayload& payload) {
        tilemapActiveDoodadId_ = std::max(1, static_cast<int>(payload.GetExtraInt("doodadId", static_cast<std::int64_t>(std::lround(payload.floatVal)))));
        tilemapBrushEnabled_ = true;
        tilemapBrushMode_ = 8;
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_set_search", [this](const EditorCommandPayload& payload) {
        tilemapSearchFilter_ = payload.textPayload;
        SyncTilemapPaletteToUi();
        return true;
    });
    reg("tilemap_set_tag_filter", [this](const EditorCommandPayload& payload) {
        tilemapTagFilter_ = payload.textPayload;
        SyncTilemapPaletteToUi();
        return true;
    });
    reg("tilemap_minimap_pan", [this](const EditorCommandPayload& payload) {
        const float wx = static_cast<float>(payload.GetExtraDouble("worldX", cameraTarget_.x));
        const float wy = static_cast<float>(payload.GetExtraDouble("worldY", cameraTarget_.y));
        const float dx = wx - cameraTarget_.x;
        const float dy = wy - cameraTarget_.y;
        cameraTarget_.x = wx;
        cameraTarget_.y = wy;
        cameraPos_.x += dx;
        cameraPos_.y += dy;
        SyncEditorCameraToExternalHost();
        SyncHardwareGizmosToUi();
        RenderSceneViewportAndPublishTexture();
        return true;
    });
    reg("tilemap_tile_1", [this](const EditorCommandPayload&) {
        tilemapActiveTileId_ = 1;
        tilemapStampCols_ = 1;
        tilemapStampRows_ = 1;
        tilemapStampCsv_ = "1";
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_tile_2", [this](const EditorCommandPayload&) {
        tilemapActiveTileId_ = 2;
        tilemapStampCols_ = 1;
        tilemapStampRows_ = 1;
        tilemapStampCsv_ = "2";
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_set_tile", [this](const EditorCommandPayload& payload) {
        tilemapActiveTileId_ = std::max(1, static_cast<int>(payload.GetExtraInt("activeTileId", 1)));
        if (tilemapBrushMode_ == 1 || tilemapBrushMode_ == 4) {
            tilemapBrushMode_ = 0;
        }
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_set_stamp", [this](const EditorCommandPayload& payload) {
        tilemapStampCols_ = std::max(1, static_cast<int>(payload.GetExtraInt("stampCols", 1)));
        tilemapStampRows_ = std::max(1, static_cast<int>(payload.GetExtraInt("stampRows", 1)));
        tilemapActiveTileId_ = std::max(1, static_cast<int>(payload.GetExtraInt("activeTileId", 1)));
        const std::string csv = payload.GetExtraString("tileIds", "1");
        if (!csv.empty()) tilemapStampCsv_ = csv;
        tilemapBrushEnabled_ = true;
        if (tilemapBrushMode_ == 1 || tilemapBrushMode_ == 4) {
            tilemapBrushMode_ = 0;
        }
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_inspect_tile", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Scene) return false;
        std::uint64_t effTmId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        if (effTmId == 0u && selectedEntityId_ != 0u && ReadTilemapDocInfo(schemaDoc_, selectedEntityId_).present) {
            effTmId = selectedEntityId_;
        }
        if (effTmId == 0u) {
            effTmId = FindPrimaryTilemapEntityId(schemaDoc_);
            if (effTmId == 0u) return false;
            selectedEntityId_ = effTmId;
            selectedEntityIds_ = {effTmId};
        } else if (selectedEntityId_ == 0u) {
            selectedEntityId_ = effTmId;
            selectedEntityIds_ = {effTmId};
        }
        const int tid = static_cast<int>(payload.GetExtraInt("activeTileId", static_cast<std::int64_t>(tilemapActiveTileId_)));
        if (tid <= 0) {
            inspectorShowingTile_ = false;
            SyncInspectorToUi();
            return true;
        }
        inspectedTileId_ = tid;
        inspectedTileStampCols_ = std::max(1, static_cast<int>(payload.GetExtraInt("stampCols", 1)));
        inspectedTileStampRows_ = std::max(1, static_cast<int>(payload.GetExtraInt("stampRows", 1)));
        inspectedTileIds_.clear();
        std::string csv = payload.GetExtraString("tileIds", "");
        if (!csv.empty()) {
            std::size_t pos = 0u;
            while (pos <= csv.size()) {
                const std::size_t cm = csv.find(',', pos);
                const std::string tok = (cm == std::string::npos) ? csv.substr(pos) : csv.substr(pos, cm - pos);
                if (!tok.empty()) {
                    const int v = std::atoi(tok.c_str());
                    if (v > 0 && std::find(inspectedTileIds_.begin(), inspectedTileIds_.end(), v) == inspectedTileIds_.end()) {
                        inspectedTileIds_.push_back(v);
                    }
                }
                if (cm == std::string::npos) break;
                pos = cm + 1u;
            }
        }
        if (inspectedTileIds_.empty()) inspectedTileIds_.push_back(tid);
        inspectorShowingAsset_ = false;
        inspectorShowingGraphNode_ = false;
        inspectorShowingTile_ = true;
        SyncInspectorToUi();
        return true;
    });
    reg("tilemap_inspect_back", [this](const EditorCommandPayload&) {
        inspectorShowingTile_ = false;
        if (inspectorShowingAsset_ && inspectedAssetKind_ == InspectedAssetKind::TileSet) {
            ShowEntityInspectorMode();
            return true;
        }
        SyncInspectorToUi();
        return true;
    });
    reg("tilemap_tile_set_prop", [this](const EditorCommandPayload& payload) {
        if (!inspectorShowingTile_ && tilemapActiveTileId_ > 0) {
            inspectorShowingTile_ = true;
            inspectedTileId_ = tilemapActiveTileId_;
            inspectedTileIds_.assign(1u, inspectedTileId_);
        }
        std::string prop = payload.propPath;
        if (prop.rfind("Tile/", 0) == 0) prop = prop.substr(5u);
        if (prop.empty()) prop = payload.GetExtraString("prop", "");
        return MutateInspectedTilesMetadata(prop, payload);
    });
    reg("tilemap_set_layer", [this](const EditorCommandPayload& payload) {
        const std::uint64_t explicitEntityId = static_cast<std::uint64_t>(std::max<std::int64_t>(0, payload.GetExtraInt("layerEntityId", 0)));
        if (explicitEntityId != 0u && NodeHasCardId(schemaDoc_.FindTreeNode(explicitEntityId), "TilemapLayer")) {
            SelectEntity(explicitEntityId);
            return true;
        }
        const std::uint64_t selGridId = (selectedEntityId_ != 0u)
            ? (NodeHasCardId(schemaDoc_.FindTreeNode(selectedEntityId_), "TilemapGrid")
                ? selectedEntityId_
                : FindAncestorTilemapGridId(schemaDoc_, selectedEntityId_))
            : 0u;
        if (selGridId != 0u) {
            const std::int64_t rawTok = payload.GetExtraInt("layerIdx", 0);
            if (rawTok > 0 && NodeHasCardId(schemaDoc_.FindTreeNode(static_cast<std::uint64_t>(rawTok)), "TilemapLayer")) {
                SelectEntity(static_cast<std::uint64_t>(rawTok));
                return true;
            }
            const auto layers = CollectGridTilemapLayerIds(schemaDoc_, selGridId);
            if (!layers.empty() && rawTok >= 0 && static_cast<std::size_t>(rawTok) < layers.size()) {
                SelectEntity(layers[static_cast<std::size_t>(rawTok)]);
                return true;
            }
        }
        tilemapActiveLayer_ = std::max(0, static_cast<int>(payload.GetExtraInt("layerIdx", 0)));
        SyncSceneViewportOverlaysToUi();
        return true;
    });
    reg("tilemap_toggle_autotile", [this](const EditorCommandPayload& payload) {
        if (selectedEntityId_ == 0u) return false;
        const std::uint64_t targetId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        const std::uint64_t effId = (targetId != 0u) ? targetId : selectedEntityId_;
        const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, effId);
        if (!info.present || info.isGridEntity) return false;
        const bool nextAuto = payload.extras.count("enabled")
            ? payload.GetExtraBool("enabled", !info.autoTile)
            : !info.autoTile;
        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;
        const std::string compName = info.isLayerEntity ? "TilemapLayer" : "Tilemap2D";
        (void)working.SetPropertyDirectWithoutUndo(effId, compName, "AutoTile", nextAuto ? "true" : "false");
        if (nextAuto) {
            const int effLayer = info.isLayerEntity ? 0 : tilemapActiveLayer_;
            std::vector<int> grid = ReadTilemapLayerCells(working, effId, effLayer, info.width * info.height);
            RecomputeTilemapAutoTilesRect(grid, info.width, info.height, 0, 0, info.width - 1, info.height - 1, 1);
            const std::string propName = (info.isLayerEntity || effLayer <= 0) ? "Cells" : ("Layer" + std::to_string(effLayer) + "Cells");
            (void)working.SetPropertyDirectWithoutUndo(effId, compName, propName, EncodeTilemapRle64(grid));
        }
        const std::string after = working.SerializeToText();
        if (after != before) {
            if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    nextAuto ? "Enable Tilemap AutoTile" : "Disable Tilemap AutoTile",
                    before,
                    after,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }))) {
                return false;
            }
            transactionBus_.BreakCoalesceChain();
        }
        (void)InvokeShellMethod(appHost_, "HostSetTilemapAutoTile", {aero::UnifiedValue{nextAuto}});
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("tilemap_add_layer", [this, createTilemapLayerEntity](const EditorCommandPayload& payload) {
        if (selectedEntityId_ == 0u) return false;
        const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, selectedEntityId_);
        if (!info.present) return false;
        if (info.isGridEntity || info.isLayerEntity) {
            const std::string kindStr = payload.GetExtraString("layerKind", "Visual");
            return createTilemapLayerEntity(selectedEntityId_, kindStr, payload.textPayload);
        }
        if (info.layerCount >= 8) return false;
        const int newIdx = info.layerCount;
        const int nextCount = info.layerCount + 1;
        const std::string layerName = !payload.textPayload.empty()
            ? payload.textPayload
            : ("Layer " + std::to_string(newIdx));

        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;
        (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "LayerCount", std::to_string(nextCount));
        (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(newIdx) + "Name", layerName);
        (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(newIdx) + "Visible", "true");
        const std::vector<int> emptyCells(static_cast<std::size_t>(info.width * info.height), 0);
        (void)working.SetPropertyDirectWithoutUndo(
            selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(newIdx) + "Cells", EncodeTilemapRle64(emptyCells));
        const std::string after = working.SerializeToText();

        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Add Tilemap Layer",
                before,
                after,
                [this](const std::string& txt) {
                    (void)schemaDoc_.ParseFromText(txt, nullptr);
                    if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                    }
                }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        tilemapActiveLayer_ = newIdx;
        tilemapLayerVisibleByIdx_[newIdx] = true;
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("tilemap_add_nav_layer", [this](const EditorCommandPayload&) {
        EditorCommandPayload p{};
        p.textPayload = "Nav_Walkable";
        p.extras["layerKind"] = "Navigation";
        return ExecuteCommand("tilemap_add_layer", p);
    });
    reg("tilemap_mark_nav_layer", [this](const EditorCommandPayload& payload) {
        if (selectedEntityId_ == 0u) return false;
        const std::uint64_t explicitEid = static_cast<std::uint64_t>(std::max<std::int64_t>(0, payload.GetExtraInt("layerEntityId", payload.GetExtraInt("layerIdx", 0))));
        const std::uint64_t layerTargetId = (explicitEid != 0u && NodeHasCardId(schemaDoc_.FindTreeNode(explicitEid), "TilemapLayer"))
            ? explicitEid
            : ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        const TilemapDocInfo targetInfo = (layerTargetId != 0u) ? ReadTilemapDocInfo(schemaDoc_, layerTargetId) : TilemapDocInfo{};
        if (targetInfo.present && targetInfo.isLayerEntity) {
            const bool isNav = (targetInfo.layerKind == 3);
            const std::string nextKind = isNav ? "Visual" : "Navigation";
            const std::string before = schemaDoc_.SerializeToText();
            EditorTransactionBus tempTx;
            bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
            if (!working.ParseFromText(before, nullptr)) return false;
            (void)working.SetPropertyDirectWithoutUndo(layerTargetId, "TilemapLayer", "LayerKind", nextKind);
            if (!isNav) {
                (void)working.SetPropertyDirectWithoutUndo(layerTargetId, "TilemapLayer", "CollisionEnabled", "false");
                (void)working.SetPropertyDirectWithoutUndo(layerTargetId, "TilemapLayer", "SortingOrder", "100");
            }
            const std::string after = working.SerializeToText();
            if (after != before && transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Toggle Tilemap Nav Layer", before, after,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }))) {
                transactionBus_.BreakCoalesceChain();
            }
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncSceneViewportOverlaysToUi();
            RenderSceneViewportAndPublishTexture();
            SyncUndoHistoryToUi();
            SyncAutoSaveToUi();
            SyncStatusBarToUi();
            return true;
        }
        const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, selectedEntityId_);
        if (!info.present || !info.isLegacyTilemap2D) return false;
        const int li = std::clamp(static_cast<int>(payload.GetExtraInt("layerIdx", tilemapActiveLayer_)), 0, std::max(0, info.layerCount - 1));
        std::string curName = schemaDoc_.GetPropertyValue(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "Name");
        if (curName.empty()) curName = "Layer " + std::to_string(li);
        std::string low = curName;
        for (char& ch : low) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        const bool isNav = (low.find("nav") != std::string::npos || low.find("walk") != std::string::npos ||
                            low.find("path") != std::string::npos || low.find("block") != std::string::npos ||
                            low.find("collision") != std::string::npos);
        const std::string nextName = isNav ? ("Layer " + std::to_string(li)) : "Nav_Walkable";
        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;
        (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "Name", nextName);
        if (!isNav) {
            (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "SortingOrder", "100");
        }
        const std::string after = working.SerializeToText();
        if (after != before) {
            if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Toggle Tilemap Nav Layer",
                    before,
                    after,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }))) {
                return false;
            }
            transactionBus_.BreakCoalesceChain();
        }
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("tilemap_layer_sort_delta", [this](const EditorCommandPayload& payload) {
        if (selectedEntityId_ == 0u) return false;
        const int delta = static_cast<int>(payload.GetExtraInt("sortDelta", 1));
        const std::uint64_t explicitEid = static_cast<std::uint64_t>(std::max<std::int64_t>(0, payload.GetExtraInt("layerEntityId", payload.GetExtraInt("layerIdx", 0))));
        const std::uint64_t layerTargetId = (explicitEid != 0u && NodeHasCardId(schemaDoc_.FindTreeNode(explicitEid), "TilemapLayer"))
            ? explicitEid
            : ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        const TilemapDocInfo targetInfo = (layerTargetId != 0u) ? ReadTilemapDocInfo(schemaDoc_, layerTargetId) : TilemapDocInfo{};
        if (targetInfo.present && targetInfo.isLayerEntity) {
            const int nextSort = std::clamp(targetInfo.sortingOrder + delta, -500, 500);
            if (!schemaDoc_.ApplyPropertyMutation(layerTargetId, "TilemapLayer", "SortingOrder", std::to_string(nextSort))) {
                return false;
            }
            transactionBus_.BreakCoalesceChain();
            SyncInspectorToUi();
            SyncSceneViewportOverlaysToUi();
            RenderSceneViewportAndPublishTexture();
            SyncUndoHistoryToUi();
            SyncAutoSaveToUi();
            SyncStatusBarToUi();
            return true;
        }
        const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, selectedEntityId_);
        if (!info.present || !info.isLegacyTilemap2D) return false;
        const int li = std::clamp(static_cast<int>(payload.GetExtraInt("layerIdx", tilemapActiveLayer_)), 0, std::max(0, info.layerCount - 1));
        std::string sortProp = schemaDoc_.GetPropertyValue(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "SortingOrder");
        if (sortProp.empty() && li == 0) {
            sortProp = schemaDoc_.GetPropertyValue(selectedEntityId_, "Tilemap2D", "SortingOrder");
        }
        const int curSort = !sortProp.empty() ? std::atoi(sortProp.c_str()) : li;
        const int nextSort = std::clamp(curSort + delta, -500, 500);
        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;
        (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "SortingOrder", std::to_string(nextSort));
        if (li == 0) {
            (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "SortingOrder", std::to_string(nextSort));
        }
        const std::string after = working.SerializeToText();
        if (after != before) {
            if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Change Tilemap Layer Order",
                    before,
                    after,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }))) {
                return false;
            }
            transactionBus_.BreakCoalesceChain();
        }
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("unlock_selected_tilemap", [this](const EditorCommandPayload&) {
        if (selectedEntityId_ == 0u) return false;
        const std::uint64_t targetId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        const std::uint64_t effId = (targetId != 0u) ? targetId : selectedEntityId_;
        if (!IsNodeOrAncestorLocked(schemaDoc_, effId)) return false;
        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;
        std::uint64_t cur = effId;
        int guard = 0;
        while (cur != 0u && guard++ < 64) {
            std::uint64_t nextParent = 0u;
            for (auto& nr : working.NodesMutable()) {
                if (nr.meta.nodeId == cur) {
                    nr.meta.locked = false;
                    nextParent = nr.meta.parentId;
                    break;
                }
            }
            cur = nextParent;
        }
        const std::string after = working.SerializeToText();
        if (after != before) {
            if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Unlock Tilemap Entity",
                    before,
                    after,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }))) {
                return false;
            }
            transactionBus_.BreakCoalesceChain();
        }
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncStatusBarToUi();
        return true;
    });
    reg("tilemap_remove_layer", [this](const EditorCommandPayload& payload) {
        if (selectedEntityId_ == 0u) return false;
        const std::uint64_t explicitEid = static_cast<std::uint64_t>(std::max<std::int64_t>(0, payload.GetExtraInt("layerEntityId", payload.GetExtraInt("layerIdx", 0))));
        const std::uint64_t layerTargetId = (explicitEid != 0u && NodeHasCardId(schemaDoc_.FindTreeNode(explicitEid), "TilemapLayer"))
            ? explicitEid
            : ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
        const TilemapDocInfo targetInfo = (layerTargetId != 0u) ? ReadTilemapDocInfo(schemaDoc_, layerTargetId) : TilemapDocInfo{};
        if (targetInfo.present && targetInfo.isLayerEntity) {
            const std::uint64_t parentGridId = targetInfo.gridEntityId;
            if (!schemaDoc_.DeleteNode(layerTargetId)) return false;
            transactionBus_.BreakCoalesceChain();
            std::uint64_t nextSel = parentGridId;
            if (parentGridId != 0u) {
                const auto rem = CollectGridTilemapLayerIds(schemaDoc_, parentGridId);
                if (!rem.empty()) nextSel = rem.front();
            }
            selectedEntityId_ = nextSel;
            selectedEntityIds_.clear();
            if (nextSel != 0u) selectedEntityIds_.push_back(nextSel);
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncSceneViewportOverlaysToUi();
            RenderSceneViewportAndPublishTexture();
            SyncUndoHistoryToUi();
            SyncAutoSaveToUi();
            SyncStatusBarToUi();
            return true;
        }
        const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, selectedEntityId_);
        if (!info.present || !info.isLegacyTilemap2D || info.layerCount <= 1) return false;
        const int remIdx = payload.extras.count("layerIdx")
            ? static_cast<int>(payload.GetExtraInt("layerIdx", tilemapActiveLayer_))
            : tilemapActiveLayer_;
        if (remIdx < 0 || remIdx >= info.layerCount) return false;

        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;

        const int totalCells = info.width * info.height;
        for (int li = remIdx; li + 1 < info.layerCount; ++li) {
            const std::vector<int> nextCells = ReadTilemapLayerCells(working, selectedEntityId_, li + 1, totalCells);
            const std::string dstCellProp = (li == 0) ? "Cells" : ("Layer" + std::to_string(li) + "Cells");
            (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", dstCellProp, EncodeTilemapRle64(nextCells));
            std::string nextNm = working.GetPropertyValue(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li + 1) + "Name");
            if (nextNm.empty()) nextNm = "Layer " + std::to_string(li);
            std::string nextVis = working.GetPropertyValue(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li + 1) + "Visible");
            if (nextVis.empty()) nextVis = "true";
            (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "Name", nextNm);
            (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "Visible", nextVis);
        }
        const int lastOld = info.layerCount - 1;
        for (auto& nr : working.NodesMutable()) {
            if (nr.meta.nodeId == selectedEntityId_) {
                nr.cardProps["Tilemap2D"].erase("Layer" + std::to_string(lastOld) + "Cells");
                nr.cardProps["Tilemap2D"].erase("Layer" + std::to_string(lastOld) + "Name");
                nr.cardProps["Tilemap2D"].erase("Layer" + std::to_string(lastOld) + "Visible");
                break;
            }
        }
        (void)working.SetPropertyDirectWithoutUndo(selectedEntityId_, "Tilemap2D", "LayerCount", std::to_string(info.layerCount - 1));
        const std::string after = working.SerializeToText();

        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Remove Tilemap Layer",
                before,
                after,
                [this](const std::string& txt) {
                    (void)schemaDoc_.ParseFromText(txt, nullptr);
                    if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                    }
                }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        tilemapActiveLayer_ = std::clamp(tilemapActiveLayer_, 0, std::max(0, info.layerCount - 2));
        tilemapLayerVisibleByIdx_.clear();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("tilemap_toggle_layer_visible", [this](const EditorCommandPayload& payload) {
        const std::uint64_t explicitEid = static_cast<std::uint64_t>(std::max<std::int64_t>(0, payload.GetExtraInt("layerEntityId", payload.GetExtraInt("layerIdx", 0))));
        if (explicitEid != 0u && NodeHasCardId(schemaDoc_.FindTreeNode(explicitEid), "TilemapLayer")) {
            const auto* ltn = schemaDoc_.FindTreeNode(explicitEid);
            const bool nextActive = !ltn->active;
            (void)schemaDoc_.SetNodeActive(explicitEid, nextActive);
            if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                (void)externalRuntimeBridge_->SyncPatchProperty(explicitEid, "Entity/Active", nextActive ? "true" : "false");
            }
            transactionBus_.BreakCoalesceChain();
            SyncOutlinerToUi();
            SyncInspectorToUi();
            SyncSceneViewportOverlaysToUi();
            RenderSceneViewportAndPublishTexture();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        if (selectedEntityId_ != 0u) {
            const TilemapDocInfo selInfo = ReadTilemapDocInfo(schemaDoc_, selectedEntityId_);
            if (selInfo.isLayerEntity || selInfo.isGridEntity) {
                const std::uint64_t targetLayer = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
                if (const auto* ltn = schemaDoc_.FindTreeNode(targetLayer)) {
                    const bool nextActive = !ltn->active;
                    (void)schemaDoc_.SetNodeActive(targetLayer, nextActive);
                    if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncPatchProperty(targetLayer, "Entity/Active", nextActive ? "true" : "false");
                    }
                    transactionBus_.BreakCoalesceChain();
                    SyncOutlinerToUi();
                    SyncInspectorToUi();
                    SyncSceneViewportOverlaysToUi();
                    RenderSceneViewportAndPublishTexture();
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                    return true;
                }
            }
        }
        const int lIdx = payload.extras.count("layerIdx")
            ? std::max(0, static_cast<int>(payload.GetExtraInt("layerIdx", tilemapActiveLayer_)))
            : tilemapActiveLayer_;
        bool curVis = true;
        if (selectedEntityId_ != 0u) {
            const std::string vp = schemaDoc_.GetPropertyValue(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(lIdx) + "Visible");
            if (!vp.empty()) curVis = (vp == "true" || vp == "1" || vp == "True");
            else if (const auto it = tilemapLayerVisibleByIdx_.find(lIdx); it != tilemapLayerVisibleByIdx_.end()) curVis = it->second;
            else if (lIdx == 0) curVis = tilemapLayerVisible_;
        } else if (const auto it = tilemapLayerVisibleByIdx_.find(lIdx); it != tilemapLayerVisibleByIdx_.end()) {
            curVis = it->second;
        } else if (lIdx == 0) {
            curVis = tilemapLayerVisible_;
        }
        const bool nextVis = !curVis;
        tilemapLayerVisibleByIdx_[lIdx] = nextVis;
        if (lIdx == 0) tilemapLayerVisible_ = nextVis;

        if (selectedEntityId_ != 0u && ReadTilemapDocInfo(schemaDoc_, selectedEntityId_).isLegacyTilemap2D) {
            (void)schemaDoc_.ApplyPropertyMutation(
                selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(lIdx) + "Visible", nextVis ? "true" : "false");
            transactionBus_.BreakCoalesceChain();
            SyncUndoHistoryToUi();
        }
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        return true;
    });
    reg("tilemap_set_tileset", [this, bindTilemapAtlas](const EditorCommandPayload& payload) {
        const auto target = payload.entityId != 0u ? payload.entityId : selectedEntityId_;
        if (target == 0u) return false;
        return bindTilemapAtlas({target}, {}, !payload.assetPath.empty() ? payload.assetPath : payload.textPayload);
    });
    reg("convert_tilemap2d_to_grid", [this](const EditorCommandPayload&) {
        if (selectedEntityId_ == 0u) return false;
        const TilemapDocInfo info = ReadTilemapDocInfo(schemaDoc_, selectedEntityId_);
        if (!info.present || !info.isLegacyTilemap2D) return false;
        const auto* tn = schemaDoc_.FindTreeNode(selectedEntityId_);
        if (!tn) return false;

        const std::string before = schemaDoc_.SerializeToText();
        EditorTransactionBus tempTx;
        bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
        if (!working.ParseFromText(before, nullptr)) return false;

        const std::string gridName = tn->name + "_Grid";
        const std::uint64_t gridId = working.CreateNode(gridName, tn->parentId);
        if (gridId == 0u) return false;
        (void)working.SetPropertyDirectWithoutUndo(gridId, "Transform", "Position",
            working.GetPropertyValue(selectedEntityId_, "Transform", "Position"));
        (void)working.SetPropertyDirectWithoutUndo(gridId, "Transform", "Rotation",
            working.GetPropertyValue(selectedEntityId_, "Transform", "Rotation"));
        (void)working.SetPropertyDirectWithoutUndo(gridId, "Transform", "Scale",
            working.GetPropertyValue(selectedEntityId_, "Transform", "Scale"));
        (void)working.AddComponentCard(gridId, "TilemapGrid");
        (void)working.SetPropertyDirectWithoutUndo(gridId, "TilemapGrid", "Width", std::to_string(info.width));
        (void)working.SetPropertyDirectWithoutUndo(gridId, "TilemapGrid", "Height", std::to_string(info.height));
        (void)working.SetPropertyDirectWithoutUndo(gridId, "TilemapGrid", "TileSize", std::to_string(info.tileSize));
        (void)working.SetPropertyDirectWithoutUndo(gridId, "TilemapGrid", "TilesetPath", info.tilesetPath);
        (void)working.SetPropertyDirectWithoutUndo(gridId, "TilemapGrid", "TilesetCols", std::to_string(info.tilesetCols));
        (void)working.SetPropertyDirectWithoutUndo(gridId, "TilemapGrid", "TilesetRows", std::to_string(info.tilesetRows));

        std::uint64_t firstLayerId = 0u;
        const std::string colEnabledStr = working.GetPropertyValue(selectedEntityId_, "Tilemap2D", "CollisionEnabled");
        const std::string oneWayStr = working.GetPropertyValue(selectedEntityId_, "Tilemap2D", "OneWayPlatform");
        const std::string colLayerStr = working.GetPropertyValue(selectedEntityId_, "Tilemap2D", "CollisionLayer");
        const std::string colorStr = working.GetPropertyValue(selectedEntityId_, "Tilemap2D", "Color");

        for (int li = 0; li < info.layerCount; ++li) {
            std::string lName = working.GetPropertyValue(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "Name");
            if (lName.empty()) lName = (info.layerCount == 1) ? tn->name : ("Layer " + std::to_string(li));
            const std::string sortProp = working.GetPropertyValue(selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "SortingOrder");
            const int sortOrd = !sortProp.empty() ? std::atoi(sortProp.c_str()) : li;
            const std::vector<int> lCells = ReadTilemapLayerCells(working, selectedEntityId_, li, info.width * info.height);
            const bool isOneWay = (oneWayStr == "true" || oneWayStr == "1");
            const bool isCol = (colEnabledStr.empty() || colEnabledStr == "true" || colEnabledStr == "1") && li == 0;
            const std::string lkStr = isOneWay ? "OneWayPlatform" : (isCol ? "Collision" : "Visual");

            const std::uint64_t lid = working.CreateNode(lName, gridId);
            if (lid == 0u) continue;
            if (firstLayerId == 0u) firstLayerId = lid;
            (void)working.AddComponentCard(lid, "TilemapLayer");
            (void)working.SetPropertyDirectWithoutUndo(lid, "TilemapLayer", "LayerKind", lkStr);
            (void)working.SetPropertyDirectWithoutUndo(lid, "TilemapLayer", "SortingOrder", std::to_string(sortOrd));
            (void)working.SetPropertyDirectWithoutUndo(lid, "TilemapLayer", "AutoTile", info.autoTile ? "true" : "false");
            (void)working.SetPropertyDirectWithoutUndo(lid, "TilemapLayer", "CollisionEnabled", isCol ? "true" : "false");
            (void)working.SetPropertyDirectWithoutUndo(lid, "TilemapLayer", "OneWayPlatform", isOneWay ? "true" : "false");
            if (!colLayerStr.empty()) (void)working.SetPropertyDirectWithoutUndo(lid, "TilemapLayer", "CollisionLayer", colLayerStr);
            if (!colorStr.empty()) (void)working.SetPropertyDirectWithoutUndo(lid, "TilemapLayer", "Color", colorStr);
            (void)working.SetPropertyDirectWithoutUndo(lid, "TilemapLayer", "Cells", EncodeTilemapRle64(lCells));
        }
        (void)working.DeleteNode(selectedEntityId_);
        const std::string after = working.SerializeToText();
        if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                "Convert Tilemap2D to TilemapGrid + Layers", before, after,
                [this](const std::string& txt) {
                    (void)schemaDoc_.ParseFromText(txt, nullptr);
                    if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                        (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                    }
                }))) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        const std::uint64_t nextSel = (firstLayerId != 0u) ? firstLayerId : gridId;
        selectedEntityId_ = nextSel;
        selectedEntityIds_ = {nextSel};
        SyncOutlinerToUi();
        SyncInspectorToUi();
        SyncSceneViewportOverlaysToUi();
        RenderSceneViewportAndPublishTexture();
        SyncUndoHistoryToUi();
        SyncAutoSaveToUi();
        SyncStatusBarToUi();
        return true;
    });
    auto handlePaintCellCmd = [this](std::string_view inlineArgs, const EditorCommandPayload& payload) -> bool {
        return HandleTilemapPaintCellCommand(inlineArgs, payload);
    };
    reg("tilemap_paint_cell", [handlePaintCellCmd](const EditorCommandPayload& payload) {
        return handlePaintCellCmd("", payload);
    });

}

} // namespace aero_studio
