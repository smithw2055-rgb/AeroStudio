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

void StudioWorkbenchSession::RegisterXamlDesignerCommands() {
    auto reg = [this](std::string id, EditorCommandHandler fn) {
        RegisterCommandHandler(std::move(id), std::move(fn));
    };

    // XAML Visual Designer 3.0 (Blend Layout Adorners, Multi-Select Key Object & Surgical Patching)
    reg("xaml_insert_button", [this](const EditorCommandPayload&) { return InsertXamlPaletteControl("Button"); });
    reg("xaml_insert_textblock", [this](const EditorCommandPayload&) { return InsertXamlPaletteControl("TextBlock"); });
    reg("xaml_insert_stackpanel", [this](const EditorCommandPayload&) { return InsertXamlPaletteControl("StackPanel"); });
    reg("xaml_insert_slider", [this](const EditorCommandPayload&) { return InsertXamlPaletteControl("Slider"); });
    reg("xaml_insert_checkbox", [this](const EditorCommandPayload&) { return InsertXamlPaletteControl("CheckBox"); });
    reg("xaml_insert_control", [this](const EditorCommandPayload& payload) {
        return !payload.textPayload.empty() && InsertXamlPaletteControl(payload.textPayload);
    });
    reg("xaml_canvas_click", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        xamlController_.ClearAlignmentGuides();
        const bool ctrlToggle = payload.GetExtraBool("ctrlToggle", false);
        const bool directLeaf = payload.GetExtraBool("directLeaf", false);
        const std::int32_t styleSrcId = static_cast<std::int32_t>(payload.GetExtraInt("styleDropperSourceId", -1));
        std::int32_t hitId = -1;
        SelectionAdornerRect adorner{};
        if (xamlController_.HitTestCanvasPoint(payload.xamlClickX, payload.xamlClickY, hitId, &adorner, directLeaf)) {
            if (styleSrcId >= 0 && styleSrcId != hitId &&
                xamlController_.Dom().GetElement(styleSrcId) != nullptr &&
                xamlController_.Dom().GetElement(hitId) != nullptr) {
                aero::XamlDomDocument working = xamlController_.Dom();
                static constexpr const char* kStyleProps[] = {
                    "Background", "Foreground", "BorderBrush", "BorderThickness",
                    "CornerRadius", "FontSize", "Style"};
                bool changed = false;
                for (const char* prop : kStyleProps) {
                    if (const auto v = working.GetAttributeValue(styleSrcId, prop)) {
                        (void)working.SetAttributeInPlace(hitId, prop, *v, nullptr);
                        changed = true;
                    }
                }
                if (changed && xamlController_.Session().ApplySourcePatchFromDesigner(
                                   working.SourceText(), "Copy XAML Style Attributes")) {
                    transactionBus_.BreakCoalesceChain();
                    xamlController_.SelectElement(hitId);
                    SyncXamlDesignerToUi(true);
                    SyncGameViewportHudToUi();
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                    return true;
                }
            }
            if (ctrlToggle) {
                if (xamlController_.IsElementSelected(hitId) && xamlController_.SelectedElementIds().size() >= 2u &&
                    xamlController_.KeyObjectElementId() != hitId) {
                    xamlController_.PromoteKeyObject(hitId);
                } else {
                    xamlController_.ToggleSelectElement(hitId);
                }
            } else {
                if (xamlController_.SelectedElementId() == hitId && xamlController_.SelectedElementIds().size() == 1u) {
                    return false;
                }
                xamlController_.SelectElement(hitId);
            }
            SyncXamlDesignerSelectionToUi();
            SyncStatusBarToUi();
            return true;
        }
        if (!ctrlToggle && xamlController_.SelectedElementId() >= 0) {
            xamlController_.SelectElement(-1);
            SyncXamlDesignerSelectionToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    auto resolvePayloadXamlElemId = [this](const EditorCommandPayload& payload, std::int32_t fallbackId) -> std::int32_t {
        if (payload.extras.count("elementId") > 0u) {
            return static_cast<std::int32_t>(payload.GetExtraInt("elementId", fallbackId));
        }
        if (payload.entityId > 0u) {
            return static_cast<std::int32_t>(payload.entityId);
        }
        return fallbackId;
    };

    auto resolveActiveTemplateOrRootId = [this](std::int32_t hintElemId) -> std::int32_t {
        const auto& dom = xamlController_.Dom();
        auto findAncTemplate = [&](std::int32_t startId) -> std::int32_t {
            for (std::int32_t cur = startId, d = 0; cur >= 0 && d < 32; ++d) {
                const auto* ce = dom.GetElement(cur);
                if (!ce) break;
                const std::string& ct = ce->localName.empty() ? ce->rawName : ce->localName;
                if (ct == "ControlTemplate") return cur;
                cur = ce->parentId;
            }
            return -1;
        };
        if (xamlController_.IsolatedScopeElementId() >= 0) {
            const std::int32_t tIso = findAncTemplate(xamlController_.IsolatedScopeElementId());
            if (tIso >= 0) return tIso;
        }
        if (hintElemId >= 0) {
            const std::int32_t tHint = findAncTemplate(hintElemId);
            if (tHint >= 0) return tHint;
        }
        return dom.RootElementId();
    };

    auto parseRecSeconds = [](const std::string& raw, float fallback) -> float {
        if (raw.empty()) return fallback;
        std::string s = raw;
        while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == 's' || s.back() == 'S')) {
            s.pop_back();
        }
        if (s.empty()) return fallback;
        char* endPtr = nullptr;
        const float v = std::strtof(s.c_str(), &endPtr);
        if (endPtr == s.c_str() || !std::isfinite(v)) return fallback;
        return std::max(0.0f, v);
    };

    auto getElementNameAttr = [](const aero::XamlDomDocument& dom, std::int32_t elemId) -> std::string {
        if (elemId < 0 || dom.GetElement(elemId) == nullptr) return {};
        if (const auto xn = dom.GetAttributeValue(elemId, "x:Name"); xn && !xn->empty()) {
            return std::string(*xn);
        }
        if (const auto nn = dom.GetAttributeValue(elemId, "Name"); nn && !nn->empty()) {
            return std::string(*nn);
        }
        return {};
    };

    auto ensureElementTargetName = [&getElementNameAttr](aero::XamlDomDocument& dom, std::int32_t elemId) -> std::string {
        std::string existing = getElementNameAttr(dom, elemId);
        if (!existing.empty()) return existing;
        const auto* el = dom.GetElement(elemId);
        if (!el) return {};
        std::string baseTag = el->localName.empty() ? el->rawName : el->localName;
        if (!baseTag.empty()) {
            baseTag[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(baseTag[0])));
        } else {
            baseTag = "elem";
        }
        int suffix = 1;
        while (dom.FindElementByName(baseTag + "_" + std::to_string(suffix)) >= 0) {
            ++suffix;
        }
        const std::string assigned = baseTag + "_" + std::to_string(suffix);
        if (dom.SetAttributeInPlace(elemId, "x:Name", assigned, nullptr)) {
            return assigned;
        }
        return {};
    };

    auto reselectElementByNameAfterPatch = [this](const std::string& targetName) {
        if (targetName.empty()) return;
        const std::int32_t refreshedId = xamlController_.Dom().FindElementByName(targetName);
        if (refreshedId >= 0) {
            xamlController_.SelectElement(refreshedId);
        }
    };

    auto recordAttrDeltaToWorkingDom = [this, resolveActiveTemplateOrRootId, parseRecSeconds, ensureElementTargetName](
        aero::XamlDomDocument& working,
        const EditorCommandPayload& payload,
        std::int32_t elemId,
        std::string_view propPath,
        std::string_view newValue,
        std::string& outTargetName,
        std::string& outUndoLabel,
        std::string& outErr) -> bool {
        const bool explicitVsmOff = (payload.extras.count("vsmRecording") > 0u && !payload.GetExtraBool("vsmRecording", false));
        const bool explicitSbOff = (payload.extras.count("sbRecording") > 0u && !payload.GetExtraBool("sbRecording", false));
        const bool globalRec = xamlStoryboardRecEnabled_ && !explicitVsmOff && !explicitSbOff;
        const bool vsmRec = payload.GetExtraBool("vsmRecording", false) || globalRec;
        const bool sbRec = payload.GetExtraBool("sbRecording", false) || globalRec;
        if (!vsmRec && !sbRec) return false;

        // Guarantee target element has x:Name BEFORE any structural DOM insertion shifts element IDs
        outTargetName = ensureElementTargetName(working, elemId);

        const std::string vsmState = payload.GetExtraString("vsmState", activePreviewVsmState_);
        const std::string vsmGroup = payload.GetExtraString(
            "vsmGroup", activePreviewVsmGroup_.empty() ? "CommonStates" : activePreviewVsmGroup_);
        const float vsmTransSec = std::max(
            0.01f, parseRecSeconds(payload.GetExtraString("vsmTransitionSec", "0.18"), 0.18f));

        // Priority 1: Non-Normal VisualState delta recording (never overwrites base Local attr)
        if (vsmRec && !vsmState.empty() && vsmState != "Normal") {
            const std::int32_t vsmHostId = resolveActiveTemplateOrRootId(elemId);
            if (!XamlVsmAndStoryboardCodec::RecordVisualStateProperty(
                    working, vsmHostId, vsmGroup, vsmState, vsmTransSec,
                    elemId, propPath, newValue, &outErr)) {
                return false;
            }
            activePreviewVsmGroup_ = vsmGroup;
            activePreviewVsmState_ = vsmState;
            outUndoLabel = "Record VSM [" + vsmState + "] " + std::string(propPath);
            return true;
        }

        // Priority 2: Storyboard keyframe recording (e.g., Normal + active Storyboard @ extra.sbTime)
        if (!sbRec && explicitSbOff) return false;
        const std::string sbName = payload.GetExtraString("sbName", "Normal_Transition");
        const float sbTime = parseRecSeconds(payload.GetExtraString("sbTime", "0"), 0.0f);
        if (!XamlVsmAndStoryboardCodec::RecordStoryboardKeyframe(
                working, sbName, elemId, propPath, sbTime, newValue, 0.015f, &outErr)) {
            return false;
        }
        char tBuf[32]{};
        std::snprintf(tBuf, sizeof(tBuf), "%.2fs", static_cast<double>(sbTime));
        outUndoLabel = "Record Keyframe [" + sbName + " @ " + std::string(tBuf) + "] " + std::string(propPath);
        return true;
    };

    reg("xaml_resize_selected", [this, recordAttrDeltaToWorkingDom, reselectElementByNameAfterPatch](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const std::string mergeKey = payload.GetExtraString("mergeKey");
        const bool snap = payload.GetExtraBool("snapToGuides", false);
        const bool altMoveCell = payload.GetExtraBool("altMoveCell", false);
        const float canvasW = static_cast<float>(payload.GetExtraDouble("canvasW", 800.0));
        const float canvasH = static_cast<float>(payload.GetExtraDouble("canvasH", 600.0));
        if (payload.extras.count("gridStep")) {
            xamlController_.SetSnapGridStep(static_cast<float>(payload.GetExtraDouble("gridStep", 1.0)));
        }
        const int phase = payload.extras.count("editPhase")
            ? static_cast<int>(payload.GetExtraInt("editPhase", -1))
            : payload.editPhase;

        // VSM / Storyboard Recording Intercept: compute geometry delta on a scratch controller
        // and write changed layout attributes into VSM/Storyboard without mutating base Local attrs.
        const bool explicitVsmOff = (payload.extras.count("vsmRecording") > 0u && !payload.GetExtraBool("vsmRecording", false));
        const bool explicitSbOff = (payload.extras.count("sbRecording") > 0u && !payload.GetExtraBool("sbRecording", false));
        const bool recActive = payload.GetExtraBool("vsmRecording", false) ||
                               payload.GetExtraBool("sbRecording", false) ||
                               (xamlStoryboardRecEnabled_ && !explicitVsmOff && !explicitSbOff);
        const std::int32_t selId = xamlController_.SelectedElementId();
        if (recActive && selId >= 0 && xamlController_.Dom().GetElement(selId) != nullptr) {
            EditorTransactionBus scratchBus;
            XamlDesignerController scratchCtrl(scratchBus);
            if (scratchCtrl.LoadSource(xamlController_.SourceText(), nullptr)) {
                (void)scratchCtrl.ComputeFallbackVisualBounds(canvasW, canvasH);
                if (payload.extras.count("gridStep")) {
                    scratchCtrl.SetSnapGridStep(static_cast<float>(payload.GetExtraDouble("gridStep", 1.0)));
                }
                scratchCtrl.SelectElement(selId);
                if (scratchCtrl.ResizeOrMoveSelectedElement(
                        payload.xamlResizeDx, payload.xamlResizeDy, payload.xamlHandleIndex,
                        {}, snap, canvasW, canvasH, altMoveCell)) {
                    const auto& beforeDom = xamlController_.Dom();
                    const auto& afterDom = scratchCtrl.Dom();
                    aero::XamlDomDocument working = beforeDom;
                    std::string trackedTargetName;
                    bool recordedAny = false;
                    std::string undoLabel;
                    std::string recErr;
                    for (const char* geomAttr : {"Width", "Height", "Canvas.Left", "Canvas.Top", "Margin", "HorizontalAlignment", "VerticalAlignment"}) {
                        const auto beforeVal = beforeDom.GetAttributeValue(selId, geomAttr);
                        const auto afterVal = afterDom.GetAttributeValue(selId, geomAttr);
                        if (afterVal.has_value() && (!beforeVal.has_value() || *beforeVal != *afterVal)) {
                            std::int32_t curWorkingId = selId;
                            if (!trackedTargetName.empty()) {
                                const std::int32_t foundId = working.FindElementByName(trackedTargetName);
                                if (foundId >= 0) curWorkingId = foundId;
                            }
                            std::string stepTargetName;
                            std::string stepLabel;
                            if (recordAttrDeltaToWorkingDom(
                                    working, payload, curWorkingId, geomAttr, *afterVal,
                                    stepTargetName, stepLabel, recErr)) {
                                recordedAny = true;
                                if (trackedTargetName.empty() && !stepTargetName.empty()) {
                                    trackedTargetName = std::move(stepTargetName);
                                }
                                if (undoLabel.empty()) undoLabel = std::move(stepLabel);
                            }
                        }
                    }
                    if (recordedAny && xamlController_.Session().ApplySourcePatchFromDesigner(
                            working.SourceText(), undoLabel.empty() ? "Record Canvas Geometry" : undoLabel)) {
                        reselectElementByNameAfterPatch(trackedTargetName);
                        transactionBus_.BreakCoalesceChain();
                        xamlController_.ClearAlignmentGuides();
                        SyncXamlDesignerToUi(true);
                        SyncUndoHistoryToUi();
                        SyncStatusBarToUi();
                        return true;
                    }
                    if (!recErr.empty()) {
                        AppendConsoleLog(ConsoleSeverity::Warn, "VSM", recErr);
                    }
                }
            }
            SyncXamlDesignerBoundsAndAdornerToUi();
            return false;
        }

        if (xamlController_.ResizeOrMoveSelectedElement(
                payload.xamlResizeDx, payload.xamlResizeDy, payload.xamlHandleIndex,
                mergeKey, snap, canvasW, canvasH, altMoveCell)) {
            if (mergeKey.empty() || phase == 2) {
                transactionBus_.BreakCoalesceChain();
                xamlController_.ClearAlignmentGuides();
            }
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        SyncXamlDesignerBoundsAndAdornerToUi();
        return false;
    });
    reg("xaml_marquee_select", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        xamlController_.ClearAlignmentGuides();
        const float x0 = payload.xamlClickX;
        const float y0 = payload.xamlClickY;
        const float x1 = static_cast<float>(payload.GetExtraDouble("x1", x0));
        const float y1 = static_cast<float>(payload.GetExtraDouble("y1", y0));
        const bool additive = payload.GetExtraBool("additive", false);
        (void)xamlController_.SelectElementsInRect(x0, y0, x1, y1, additive);
        SyncXamlDesignerSelectionToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("xaml_reorder_flow_slot", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        xamlController_.ClearAlignmentGuides();
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        const auto* el = xamlController_.Dom().GetElement(elemId);
        if (!el || el->parentId < 0) return false;
        const auto slot = xamlController_.ComputeFlowInsertSlot(
            el->parentId, payload.xamlClickX, payload.xamlClickY, elemId);
        if (!slot.has_value()) return false;
        if (xamlController_.ReorderElementToIndex(elemId, slot->domInsertIndex)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        SyncXamlDesignerBoundsAndAdornerToUi();
        return false;
    });
    reg("xaml_refresh_bounds", [this](const EditorCommandPayload&) {
        xamlBoundsDirty_ = true;
        SyncXamlDesignerBoundsAndAdornerToUi();
        return true;
    });
    reg("xaml_code_cursor_sync", [this](const EditorCommandPayload& payload) {
        const int line1 = std::max(1, payload.codeLine + 1);
        const int col1 = std::max(1, payload.codeCol + 1);
        const std::int32_t prevSelId = xamlController_.SelectedElementId();
        const std::size_t prevSelCount = xamlController_.SelectedElementIds().size();
        const std::int32_t selId = xamlController_.SyncSelectionFromCodeCursor(line1, col1);
        if (selId == prevSelId && prevSelCount <= 1u) {
            return false;
        }
        SyncXamlDesignerSelectionToUi();
        SyncStatusBarToUi();
        return selId >= 0;
    });
    reg("xaml_select_element", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, -1);
        if (elemId < 0 || xamlController_.Dom().GetElement(elemId) == nullptr) return false;
        const bool ctrlToggle = payload.GetExtraBool("ctrlToggle", false);
        const bool shiftRange = payload.GetExtraBool("shiftRange", false);
        if (!shiftRange && !ctrlToggle &&
            xamlController_.SelectedElementId() == elemId &&
            xamlController_.SelectedElementIds().size() == 1u) {
            return false;
        }
        if (shiftRange && xamlController_.SelectedElementId() >= 0) {
            const std::int32_t anchorId = xamlController_.KeyObjectElementId() >= 0
                ? xamlController_.KeyObjectElementId()
                : xamlController_.SelectedElementId();
            const std::int32_t lo = std::min(anchorId, elemId);
            const std::int32_t hi = std::max(anchorId, elemId);
            xamlController_.SelectElement(anchorId);
            for (std::int32_t id = lo; id <= hi; ++id) {
                const auto* el = xamlController_.Dom().GetElement(id);
                if (!el || id == anchorId) continue;
                const std::string& t = el->localName.empty() ? el->rawName : el->localName;
                if (t.find('.') != std::string::npos || t == "RowDefinition" || t == "ColumnDefinition" ||
                    t == "Setter" || t == "VisualState" || t == "VisualStateGroup") {
                    continue;
                }
                if (!xamlController_.IsElementSelected(id)) {
                    xamlController_.ToggleSelectElement(id);
                }
            }
            xamlController_.PromoteKeyObject(anchorId);
        } else if (ctrlToggle) {
            if (xamlController_.IsElementSelected(elemId) && xamlController_.SelectedElementIds().size() >= 2u &&
                xamlController_.KeyObjectElementId() != elemId) {
                xamlController_.PromoteKeyObject(elemId);
            } else {
                xamlController_.ToggleSelectElement(elemId);
            }
        } else {
            xamlController_.SelectElement(elemId);
        }
        SyncXamlDesignerSelectionToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("xaml_set_attr", [this, resolvePayloadXamlElemId, recordAttrDeltaToWorkingDom, reselectElementByNameAfterPatch](const EditorCommandPayload& payload) {
        if (payload.propPath.empty()) return false;
        std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0) elemId = xamlController_.Dom().RootElementId();
        if (elemId < 0) return false;

        // VSM & Storyboard Red-Frame Recorder Intercept (`extra.vsmRecording == 1` or `extra.sbRecording == 1`)
        // Priority 1: Non-Normal VisualState delta; Priority 2: Storyboard keyframe upsert at `extra.sbTime`.
        // NEVER overwrites the element's base Local attribute.
        const bool explicitVsmOff = (payload.extras.count("vsmRecording") > 0u && !payload.GetExtraBool("vsmRecording", false));
        const bool explicitSbOff = (payload.extras.count("sbRecording") > 0u && !payload.GetExtraBool("sbRecording", false));
        const bool recActive = payload.GetExtraBool("vsmRecording", false) ||
                               payload.GetExtraBool("sbRecording", false) ||
                               (xamlStoryboardRecEnabled_ && !explicitVsmOff && !explicitSbOff);
        if (recActive) {
            aero::XamlDomDocument working = xamlController_.Dom();
            std::string recordedTargetName;
            std::string undoLabel;
            std::string recErr;
            if (recordAttrDeltaToWorkingDom(
                    working, payload, elemId, payload.propPath, payload.textPayload,
                    recordedTargetName, undoLabel, recErr)) {
                if (xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), undoLabel)) {
                    reselectElementByNameAfterPatch(recordedTargetName);
                    transactionBus_.BreakCoalesceChain();
                    SyncXamlDesignerToUi(true);
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                    return true;
                }
            }
            if (!recErr.empty()) {
                AppendConsoleLog(ConsoleSeverity::Warn, "VSM", recErr);
            }
            return false;
        }

        // Multi-Select Batch Property Write (except unique x:Name / Name)
        const auto& selIds = xamlController_.SelectedElementIds();
        if (selIds.size() > 1u &&
            xamlController_.IsElementSelected(elemId) &&
            payload.propPath != "x:Name" && payload.propPath != "Name") {
            aero::XamlDomDocument working = xamlController_.Dom();
            bool anyChanged = false;
            for (const std::int32_t mid : selIds) {
                if (working.GetElement(mid) != nullptr) {
                    if (working.SetAttributeInPlace(mid, payload.propPath, payload.textPayload, nullptr)) {
                        anyChanged = true;
                    }
                }
            }
            if (anyChanged && xamlController_.Session().ApplySourcePatchFromDesigner(
                                  working.SourceText(), "Batch Set XAML " + payload.propPath)) {
                transactionBus_.BreakCoalesceChain();
                SyncXamlDesignerToUi(true);
                SyncGameViewportHudToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
                return true;
            }
            return false;
        }

        if (xamlController_.Session().SetAttributeFromDesigner(elemId, payload.propPath, payload.textPayload)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_remove_attr", [this](const EditorCommandPayload& payload) {
        if (payload.propPath.empty()) return false;
        std::int32_t elemId = payload.entityId > 0u
            ? static_cast<std::int32_t>(payload.entityId)
            : static_cast<std::int32_t>(payload.GetExtraInt("elementId", xamlController_.SelectedElementId()));
        if (elemId < 0) elemId = xamlController_.SelectedElementId();
        if (elemId < 0) return false;
        if (xamlController_.Session().RemoveAttributeFromDesigner(elemId, payload.propPath)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_delete_selected", [this](const EditorCommandPayload&) {
        const std::int32_t selId = xamlController_.SelectedElementId();
        if (selId < 0 || selId == xamlController_.Dom().RootElementId()) return false;
        if (xamlController_.IsElementLocked(selId)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "XamlDesigner", "Selected XAML element is locked and cannot be deleted.");
            SyncXamlDesignerBoundsAndAdornerToUi();
            return false;
        }
        std::int32_t nextSel = -1;
        if (const auto* el = xamlController_.Dom().GetElement(selId)) {
            nextSel = el->parentId;
        }
        if (xamlController_.Session().RemoveElementFromDesigner(selId)) {
            transactionBus_.BreakCoalesceChain();
            xamlController_.SelectElement(nextSel);
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_align_selected", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const int modeInt = static_cast<int>(payload.GetExtraInt("alignMode", 0));
        const float canvasW = static_cast<float>(payload.GetExtraDouble("canvasW", 800.0));
        const float canvasH = static_cast<float>(payload.GetExtraDouble("canvasH", 600.0));
        const auto mode = static_cast<XamlAlignMode>(std::clamp(modeInt, 0, 5));
        std::string hint;
        const bool ok = xamlController_.AlignSelectedElements(mode, canvasW, canvasH, &hint);
        if (!hint.empty()) {
            AppendConsoleLog(ConsoleSeverity::Warn, "XamlDesigner", hint);
        }
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("xaml_distribute_selected", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const bool horiz = payload.GetExtraBool("horizontal", true);
        std::string hint;
        const bool ok = xamlController_.DistributeSelectedElements(horiz, &hint);
        if (!hint.empty()) {
            AppendConsoleLog(ConsoleSeverity::Warn, "XamlDesigner", hint);
        }
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("xaml_toggle_anchor_chain", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        std::int32_t elemId = payload.entityId > 0u
            ? static_cast<std::int32_t>(payload.entityId)
            : xamlController_.SelectedElementId();
        const int edgeIdx = static_cast<int>(payload.GetExtraInt("edgeIndex", 0));
        const float canvasW = static_cast<float>(payload.GetExtraDouble("canvasW", 800.0));
        const float canvasH = static_cast<float>(payload.GetExtraDouble("canvasH", 600.0));
        if (elemId < 0) return false;
        if (xamlController_.ToggleMarginAnchorChain(elemId, edgeIdx, canvasW, canvasH)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_split_grid_track", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const std::int32_t gridId = static_cast<std::int32_t>(payload.GetExtraInt("gridId", -1));
        const bool isCol = payload.GetExtraBool("isColumn", true);
        const float offsetPx = static_cast<float>(payload.GetExtraDouble("offsetPx", 100.0));
        const float canvasW = static_cast<float>(payload.GetExtraDouble("canvasW", 800.0));
        const float canvasH = static_cast<float>(payload.GetExtraDouble("canvasH", 600.0));
        if (gridId < 0) return false;
        if (xamlController_.SplitGridTrackAt(gridId, isCol, offsetPx, canvasW, canvasH)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_cycle_grid_track", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const std::int32_t gridId = static_cast<std::int32_t>(payload.GetExtraInt("gridId", -1));
        const bool isCol = payload.GetExtraBool("isColumn", true);
        const int trackIdx = static_cast<int>(payload.GetExtraInt("trackIndex", 0));
        const float canvasW = static_cast<float>(payload.GetExtraDouble("canvasW", 800.0));
        const float canvasH = static_cast<float>(payload.GetExtraDouble("canvasH", 600.0));
        if (gridId < 0) return false;
        if (xamlController_.CycleGridTrackMode(gridId, isCol, trackIdx, canvasW, canvasH)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_draw_insert", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const std::string kind = payload.textPayload.empty() ? std::string("Border") : payload.textPayload;
        const float canvasW = static_cast<float>(payload.GetExtraDouble("canvasW", 800.0));
        const float canvasH = static_cast<float>(payload.GetExtraDouble("canvasH", 600.0));
        if (xamlController_.InsertPaletteControlRect(
                payload.xamlClickX, payload.xamlClickY,
                payload.xamlResizeDx, payload.xamlResizeDy,
                kind, -1, SingleChildConflictMode::AutoWrapInGrid, canvasW, canvasH)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_wrap_selected", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const std::string wrapper = payload.textPayload.empty() ? std::string("Grid") : payload.textPayload;
        const float canvasW = static_cast<float>(payload.GetExtraDouble("canvasW", 800.0));
        const float canvasH = static_cast<float>(payload.GetExtraDouble("canvasH", 600.0));
        if (xamlController_.WrapSelectedInContainer(wrapper, canvasW, canvasH)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_toggle_alignment_guides", [this](const EditorCommandPayload&) {
        xamlController_.ClearAlignmentGuides();
        SyncXamlDesignerToUi(false);
        return true;
    });
    reg("xaml_set_grid_snap", [this](const EditorCommandPayload& payload) {
        const float step = static_cast<float>(payload.GetExtraDouble("gridStep", payload.boolVal ? 8.0 : 1.0));
        xamlController_.SetSnapGridStep(step);
        return true;
    });
    reg("xaml_duplicate_selected", [this](const EditorCommandPayload&) {
        RefreshXamlVisualBounds();
        if (xamlController_.DuplicateSelectedElement()) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_reorder_selected", [this](const EditorCommandPayload& payload) {
        const int delta = static_cast<int>(payload.GetExtraInt("delta", 0));
        if (xamlController_.ReorderSelectedElement(delta)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_unwrap_selected", [this](const EditorCommandPayload&) {
        if (xamlController_.UnwrapSelectedContainer()) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_toggle_element_visibility", [this](const EditorCommandPayload& payload) {
        std::int32_t elemId = payload.entityId > 0u
            ? static_cast<std::int32_t>(payload.entityId)
            : static_cast<std::int32_t>(payload.GetExtraInt("elementId", xamlController_.SelectedElementId()));
        if (elemId < 0 || xamlController_.Dom().GetElement(elemId) == nullptr) return false;
        bool ok = false;
        if (payload.GetExtraBool("runtimeVisibility", false)) {
            const auto curVis = xamlController_.Dom().GetAttributeValue(elemId, "Visibility");
            const bool isHidden = curVis.has_value() && (*curVis == "Collapsed" || *curVis == "Hidden");
            ok = isHidden
                ? xamlController_.Session().RemoveAttributeFromDesigner(elemId, "Visibility")
                : xamlController_.Session().SetAttributeFromDesigner(elemId, "Visibility", "Collapsed");
        } else {
            ok = xamlController_.ToggleElementDesignHidden(elemId);
        }
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
        }
        return ok;
    });
    reg("xaml_toggle_element_locked", [this](const EditorCommandPayload& payload) {
        std::int32_t elemId = payload.entityId > 0u
            ? static_cast<std::int32_t>(payload.entityId)
            : static_cast<std::int32_t>(payload.GetExtraInt("elementId", xamlController_.SelectedElementId()));
        if (elemId < 0 || xamlController_.Dom().GetElement(elemId) == nullptr) return false;
        (void)xamlController_.ToggleElementDesignLocked(elemId);
        transactionBus_.BreakCoalesceChain();
        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("xaml_set_artboard_design_size", [this](const EditorCommandPayload& payload) {
        const float w = static_cast<float>(payload.GetExtraDouble("designW", 800.0));
        const float h = static_cast<float>(payload.GetExtraDouble("designH", 450.0));
        const int phase = static_cast<int>(payload.GetExtraInt("editPhase", 2));
        std::string mergeKey = (phase < 2) ? std::string("XamlArtboardEdgeResize") : std::string{};
        if (!xamlController_.SetArtboardDesignSize(w, h, std::move(mergeKey))) {
            return false;
        }
        if (phase >= 2) {
            transactionBus_.BreakCoalesceChain();
        }
        SyncXamlDesignerToUi(phase >= 2);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("xaml_live_edit_source", [this](const EditorCommandPayload& payload) {
        const std::string& nextText = !payload.xamlPayload.empty() ? payload.xamlPayload : payload.textPayload;
        if (nextText.empty() || nextText == xamlController_.SourceText()) {
            return true;
        }
        aero::XamlDomDocument probeDoc;
        std::string parseErr;
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!aero::XamlDomDocument::Parse(nextText, probeDoc, &parseErr)) {
            if (rootObj.valid()) {
                CancelPendingXamlValidation();
                const auto diags = xamlLanguageService_.ValidateXaml(
                    nextText, xamlTemplateService_.ResourceIndex().AllKeys());
                PublishXamlDiagnostics(diags);
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostSetXamlLiveParseStatus",
                    {aero::UnifiedValue{false},
                     aero::UnifiedValue{aero::StringValue{std::string_view{parseErr}}}});
            }
            return false;
        }
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(nextText, "Edit XAML Source", "XamlLiveCodeEdit")) {
            return false;
        }
        lastSyncedXamlSource_ = xamlController_.SourceText();
        xamlBoundsDirty_ = true;
        if (rootObj.valid()) {
            const std::string previewXaml = BuildActiveXamlPreviewMarkup();
            (void)appHost_.InvokeScriptMethod(
                rootObj, "MountLiveXamlPreviewTree",
                {aero::UnifiedValue{aero::StringValue{std::string_view{previewXaml}}}});
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetXamlLiveParseStatus",
                {aero::UnifiedValue{true},
                 aero::UnifiedValue{aero::StringValue{std::string_view{"Valid XAML"}}}});
        }
        SyncXamlDesignerToUi(false);
        SyncGameViewportHudToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("xaml_storyboard_set_playing", [this](const EditorCommandPayload& payload) {
        xamlStoryboardPlaying_ = payload.boolVal || (payload.GetExtraInt("playing", 0) != 0);
        return true;
    });
    reg("xaml_commit_storyboard", [this, getElementNameAttr, reselectElementByNameAfterPatch](const EditorCommandPayload& payload) {
        const std::string sbName = payload.textPayload.empty() ? std::string("Normal_Transition") : payload.textPayload;
        const std::string tracksSpec = payload.GetExtraString("tracksSpec");
        const std::string defaultSplineSpec = payload.GetExtraString("splineSpec", "0.22,1.00,0.36,1.00");
        if (tracksSpec.empty() || xamlController_.Dom().RootElementId() < 0) {
            return false;
        }
        const auto tracks = XamlVsmAndStoryboardCodec::DecodeTracksSpec(tracksSpec, defaultSplineSpec);
        if (tracks.empty()) {
            return false;
        }
        const std::string prevSelName = getElementNameAttr(xamlController_.Dom(), xamlController_.SelectedElementId());
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string sbErr;
        if (!XamlVsmAndStoryboardCodec::UpsertStoryboardInDom(working, sbName, tracks, &sbErr)) {
            if (!sbErr.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Storyboard", sbErr);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Save UI Storyboard '" + sbName + "'")) {
            reselectElementByNameAfterPatch(prevSelName);
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_storyboard_remove_keyframe", [this, resolvePayloadXamlElemId, parseRecSeconds, getElementNameAttr, reselectElementByNameAfterPatch](const EditorCommandPayload& payload) {
        if (payload.propPath.empty()) return false;
        std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0) elemId = xamlController_.Dom().RootElementId();
        if (elemId < 0) return false;
        const std::string targetName = getElementNameAttr(xamlController_.Dom(), elemId);
        const std::string sbName = payload.GetExtraString("sbName", "");
        const float sbTime = parseRecSeconds(payload.GetExtraString("sbTime", "0"), 0.0f);
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string rmErr;
        if (!XamlVsmAndStoryboardCodec::RemoveStoryboardKeyframe(
                working, sbName, elemId, payload.propPath, sbTime, 0.015f, &rmErr)) {
            if (!rmErr.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Storyboard", rmErr);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Remove Keyframe " + payload.propPath)) {
            reselectElementByNameAfterPatch(targetName);
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    // =========================================================================
    // XAML Designer 4.0 — Template Scope, Direct Manipulation, Brushes, VSM,
    //                     MVVM Sample Data & Native XAML Language Service
    // =========================================================================
    reg("xaml_enter_template_scope", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        const auto& dom = xamlController_.Dom();
        if (elemId < 0 && !payload.textPayload.empty()) {
            for (const auto& el : dom.Elements()) {
                const auto xk = dom.GetAttributeValue(el.id, "x:Key");
                if (xk && *xk == payload.textPayload) {
                    elemId = el.id;
                    break;
                }
            }
        }
        // If pointing at a <Style>, drill directly into its <ControlTemplate> child if present
        if (const auto* el = dom.GetElement(elemId)) {
            const std::string tag = el->localName.empty() ? el->rawName : el->localName;
            if (tag == "Style") {
                for (const auto& cand : dom.Elements()) {
                    const std::string cTag = cand.localName.empty() ? cand.rawName : cand.localName;
                    if (cTag != "ControlTemplate") continue;
                    for (std::int32_t p = cand.parentId, d = 0; p >= 0 && d < 6; ++d) {
                        if (p == elemId) {
                            elemId = cand.id;
                            break;
                        }
                        const auto* pe = dom.GetElement(p);
                        p = pe ? pe->parentId : -1;
                    }
                }
            }
        }
        if (!xamlController_.EnterIsolationScope(elemId)) {
            return false;
        }
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_exit_template_scope", [this](const EditorCommandPayload&) {
        xamlController_.ExitIsolationScope();
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_edit_template_copy", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0 || xamlController_.Dom().GetElement(elemId) == nullptr) {
            return false;
        }
        aero::XamlDomDocument working = xamlController_.Dom();
        std::int32_t injectedTemplateId = -1;
        std::string err;
        if (!XamlTemplateAndResourceService::InjectControlTemplateCopy(
                working, elemId, payload.textPayload, &injectedTemplateId, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Template", err);
            return false;
        }
        std::string injectedStyleKey;
        if (injectedTemplateId >= 0) {
            for (std::int32_t p = injectedTemplateId, d = 0; p >= 0 && d < 6; ++d) {
                const auto* pe = working.GetElement(p);
                if (!pe) break;
                if ((pe->localName.empty() ? pe->rawName : pe->localName) == "Style") {
                    if (const auto sk = working.GetAttributeValue(p, "x:Key")) {
                        injectedStyleKey = std::string(*sk);
                    }
                    break;
                }
                p = pe->parentId;
            }
        }
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Edit ControlTemplate Copy")) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();

        // Locate the newly created <ControlTemplate> in the refreshed DOM and enter isolation scope
        std::int32_t targetTemplateId = injectedTemplateId;
        const auto& refreshedDom = xamlController_.Dom();
        if (!injectedStyleKey.empty()) {
            for (const auto& el : refreshedDom.Elements()) {
                if ((el.localName.empty() ? el.rawName : el.localName) != "ControlTemplate") continue;
                for (std::int32_t p = el.parentId, d = 0; p >= 0 && d < 6; ++d) {
                    const auto* pe = refreshedDom.GetElement(p);
                    if (!pe) break;
                    if (const auto sk = refreshedDom.GetAttributeValue(p, "x:Key"); sk && *sk == injectedStyleKey) {
                        targetTemplateId = el.id;
                        break;
                    }
                    p = pe->parentId;
                }
            }
        }
        if (targetTemplateId >= 0 && refreshedDom.GetElement(targetTemplateId) != nullptr) {
            (void)xamlController_.EnterIsolationScope(targetTemplateId);
        }
        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Template", "Generated ControlTemplate copy and entered isolation scope");
        return true;
    });

    reg("xaml_edit_data_template_copy", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0 || xamlController_.Dom().GetElement(elemId) == nullptr) return false;
        aero::XamlDomDocument working = xamlController_.Dom();
        std::int32_t injectedDtId = -1;
        std::string err;
        if (!XamlTemplateAndResourceService::InjectDataTemplateCopy(
                working, elemId, payload.textPayload, &injectedDtId, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "DataTemplate", err);
            return false;
        }
        std::string injectedKey;
        if (injectedDtId >= 0) {
            if (const auto k = working.GetAttributeValue(injectedDtId, "x:Key")) {
                injectedKey = std::string(*k);
            }
        }
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Edit ItemTemplate (DataTemplate) Copy")) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        if (!injectedKey.empty()) {
            for (const auto& el : xamlController_.Dom().Elements()) {
                if ((el.localName.empty() ? el.rawName : el.localName) == "DataTemplate") {
                    if (const auto k = xamlController_.Dom().GetAttributeValue(el.id, "x:Key"); k && *k == injectedKey) {
                        (void)xamlController_.EnterIsolationScope(el.id);
                        break;
                    }
                }
            }
        }
        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_set_items_panel", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0 || payload.textPayload.empty()) return false;
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (!XamlTemplateAndResourceService::SetItemsPanelKind(working, elemId, payload.textPayload, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "ItemsPanel", err);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Set ItemsPanel (" + payload.textPayload + ")")) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_make_user_control", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0 || elemId == xamlController_.Dom().RootElementId()) return false;
        std::string compName = payload.textPayload;
        if (compName.empty()) {
            if (const auto xn = xamlController_.Dom().GetAttributeValue(elemId, "x:Name"); xn && !xn->empty()) {
                compName = std::string(*xn) + "Control";
            } else {
                compName = "CustomHudCard";
            }
        }
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string ucXaml;
        std::string err;
        if (!XamlTemplateAndResourceService::ExtractElementToUserControl(
                working, elemId, compName, ucXaml, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Component", err);
            return false;
        }
        if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const std::filesystem::path compDir = assetDb_.ProjectRoot() / "ui" / "components";
            std::filesystem::create_directories(compDir, ec);
            const std::filesystem::path compFile = compDir / (compName + ".xaml");
            const bool wasWatching = assetDb_.IsWatcherRunning();
            if (wasWatching) assetDb_.StopBackgroundWatcher();
            (void)WriteFileUtf8(compFile, ucXaml);
            (void)assetDb_.ScanWorkspace();
            if (wasWatching) assetDb_.StartBackgroundWatcher();
            SyncAssetBrowserToUi();
        }
        xamlLanguageService_.IngestRawScriptSource("public class " + compName + " : UserControl {}");
        xamlLanguageService_.FinalizeSchema();
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Make Into UserControl '" + compName + "'")) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "Component", "Extracted reusable UserControl ui/components/" + compName + ".xaml");
            return true;
        }
        return false;
    });

    reg("xaml_fix_missing_template_part", [this, resolveActiveTemplateOrRootId](const EditorCommandPayload& payload) {
        if (payload.textPayload.empty()) return false;
        const std::int32_t templateId = resolveActiveTemplateOrRootId(xamlController_.SelectedElementId());
        if (templateId < 0) return false;
        const auto* tplEl = xamlController_.Dom().GetElement(templateId);
        if (!tplEl || (tplEl->localName.empty() ? tplEl->rawName : tplEl->localName) != "ControlTemplate") {
            return false;
        }
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (!XamlTemplateAndResourceService::FixMissingTemplatePart(working, templateId, payload.textPayload, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Template", err);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Insert Missing Template Part " + payload.textPayload)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_reparent_or_reorder", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        std::int32_t newParentId = -1;
        if (payload.extras.count("newParentId") > 0u) {
            newParentId = static_cast<std::int32_t>(payload.GetExtraInt("newParentId", -1));
        } else if (payload.extras.count("parentEntityId") > 0u) {
            newParentId = static_cast<std::int32_t>(payload.GetExtraInt("parentEntityId", -1));
        } else if (payload.parentEntityId > 0u) {
            newParentId = static_cast<std::int32_t>(payload.parentEntityId);
        }
        const int insertIdx = static_cast<int>(payload.GetExtraInt("insertIndex", -1));
        const auto designSz = xamlController_.ResolveArtboardDesignSize(800.0f, 450.0f);
        const float canvasW = static_cast<float>(payload.GetExtraDouble("canvasW", designSz.width));
        const float canvasH = static_cast<float>(payload.GetExtraDouble("canvasH", designSz.height));
        if (elemId < 0 || newParentId < 0) return false;
        if (xamlController_.ReparentOrReorderElement(elemId, newParentId, insertIdx, canvasW, canvasH)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_rename_element", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0) return false;
        if (xamlController_.RenameElementXName(elemId, payload.textPayload)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_resize_grid_track", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const auto designSz = xamlController_.ResolveArtboardDesignSize(800.0f, 450.0f);
        const float canvasW = static_cast<float>(payload.GetExtraDouble("canvasW", designSz.width));
        const float canvasH = static_cast<float>(payload.GetExtraDouble("canvasH", designSz.height));
        std::int32_t gridId = static_cast<std::int32_t>(payload.GetExtraInt("gridId", -1));
        if (gridId < 0) gridId = xamlController_.FindActiveGridContainerId(canvasW, canvasH);
        const bool isCol = payload.GetExtraBool("isColumn", true);
        const int trackIdx = static_cast<int>(payload.GetExtraInt("trackIndex", 0));
        const float newLen = payload.extras.count("newLengthPx") > 0u
            ? static_cast<float>(payload.GetExtraDouble("newLengthPx", 120.0))
            : payload.floatVal;
        if (gridId < 0) return false;
        const bool ok = (!payload.textPayload.empty() && newLen < 0.0f)
            ? xamlController_.SetGridTrackSpec(gridId, isCol, trackIdx, payload.textPayload, canvasW, canvasH)
            : xamlController_.ResizeGridTrack(gridId, isCol, trackIdx, newLen, canvasW, canvasH);
        if (ok) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_add_grid_track", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const auto designSz = xamlController_.ResolveArtboardDesignSize(800.0f, 450.0f);
        std::int32_t gridId = static_cast<std::int32_t>(payload.GetExtraInt("gridId", -1));
        if (gridId < 0) gridId = xamlController_.SelectedElementId();
        if (gridId < 0) gridId = xamlController_.FindActiveGridContainerId(designSz.width, designSz.height);
        const bool isCol = payload.GetExtraBool("isColumn", true);
        const std::string spec = payload.textPayload.empty() ? std::string("1*") : payload.textPayload;
        if (gridId < 0) return false;
        if (xamlController_.AppendGridTrack(gridId, isCol, spec)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_delete_grid_track", [this](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        const auto designSz = xamlController_.ResolveArtboardDesignSize(800.0f, 450.0f);
        std::int32_t gridId = static_cast<std::int32_t>(payload.GetExtraInt("gridId", -1));
        if (gridId < 0) gridId = xamlController_.FindActiveGridContainerId(designSz.width, designSz.height);
        const bool isCol = payload.GetExtraBool("isColumn", true);
        const int trackIdx = static_cast<int>(payload.GetExtraInt("trackIndex", 0));
        if (gridId < 0) return false;
        if (xamlController_.DeleteGridTrack(gridId, isCol, trackIdx)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_set_rotate_transform", [this, resolvePayloadXamlElemId, recordAttrDeltaToWorkingDom, reselectElementByNameAfterPatch](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0) return false;
        const float angleDeg = payload.extras.count("angleDeg") > 0u
            ? static_cast<float>(payload.GetExtraDouble("angleDeg", 0.0))
            : payload.floatVal;
        const float pivotX = static_cast<float>(payload.GetExtraDouble("pivotX", 0.5));
        const float pivotY = static_cast<float>(payload.GetExtraDouble("pivotY", 0.5));

        const bool explicitVsmOff = (payload.extras.count("vsmRecording") > 0u && !payload.GetExtraBool("vsmRecording", false));
        const bool explicitSbOff = (payload.extras.count("sbRecording") > 0u && !payload.GetExtraBool("sbRecording", false));
        const bool recActive = payload.GetExtraBool("vsmRecording", false) ||
                               payload.GetExtraBool("sbRecording", false) ||
                               (xamlStoryboardRecEnabled_ && !explicitVsmOff && !explicitSbOff);
        if (recActive) {
            char angBuf[32]{};
            std::snprintf(angBuf, sizeof(angBuf), "%.1f", static_cast<double>(angleDeg));
            aero::XamlDomDocument working = xamlController_.Dom();
            std::string recordedTargetName;
            std::string undoLabel;
            std::string recErr;
            if (recordAttrDeltaToWorkingDom(
                    working, payload, elemId, "Rotation", angBuf,
                    recordedTargetName, undoLabel, recErr)) {
                if (xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), undoLabel)) {
                    reselectElementByNameAfterPatch(recordedTargetName);
                    transactionBus_.BreakCoalesceChain();
                    SyncXamlDesignerToUi(true);
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                    return true;
                }
            }
            if (!recErr.empty()) {
                AppendConsoleLog(ConsoleSeverity::Warn, "VSM", recErr);
            }
            SyncXamlDesignerBoundsAndAdornerToUi();
            return false;
        }

        if (xamlController_.SetElementRotationAndPivot(elemId, angleDeg, pivotX, pivotY)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        SyncXamlDesignerBoundsAndAdornerToUi();
        return false;
    });

    reg("xaml_set_transform_2d", [this, resolvePayloadXamlElemId, recordAttrDeltaToWorkingDom, reselectElementByNameAfterPatch](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0) return false;
        XamlElementTransform2D xf{};
        (void)xamlController_.GetElementTransform2D(elemId, xf);
        if (payload.extras.count("tx") > 0u) xf.translateX = static_cast<float>(payload.GetExtraDouble("tx", xf.translateX));
        if (payload.extras.count("ty") > 0u) xf.translateY = static_cast<float>(payload.GetExtraDouble("ty", xf.translateY));
        if (payload.extras.count("sx") > 0u) xf.scaleX = static_cast<float>(payload.GetExtraDouble("sx", xf.scaleX));
        if (payload.extras.count("sy") > 0u) xf.scaleY = static_cast<float>(payload.GetExtraDouble("sy", xf.scaleY));
        if (payload.extras.count("kx") > 0u) xf.skewX = static_cast<float>(payload.GetExtraDouble("kx", xf.skewX));
        if (payload.extras.count("ky") > 0u) xf.skewY = static_cast<float>(payload.GetExtraDouble("ky", xf.skewY));
        if (payload.extras.count("angleDeg") > 0u) xf.angleDeg = static_cast<float>(payload.GetExtraDouble("angleDeg", xf.angleDeg));
        if (payload.extras.count("pivotX") > 0u) xf.pivotX = static_cast<float>(payload.GetExtraDouble("pivotX", xf.pivotX));
        if (payload.extras.count("pivotY") > 0u) xf.pivotY = static_cast<float>(payload.GetExtraDouble("pivotY", xf.pivotY));

        const bool explicitVsmOff = (payload.extras.count("vsmRecording") > 0u && !payload.GetExtraBool("vsmRecording", false));
        const bool explicitSbOff = (payload.extras.count("sbRecording") > 0u && !payload.GetExtraBool("sbRecording", false));
        const bool recActive = payload.GetExtraBool("vsmRecording", false) ||
                               payload.GetExtraBool("sbRecording", false) ||
                               (xamlStoryboardRecEnabled_ && !explicitVsmOff && !explicitSbOff);
        if (recActive) {
            aero::XamlDomDocument working = xamlController_.Dom();
            std::string recordedTargetName;
            std::string undoLabel;
            std::string recErr;
            bool recordedAny = false;
            auto recOne = [&](const char* prop, float val) {
                char buf[32]{};
                std::snprintf(buf, sizeof(buf), "%.2f", static_cast<double>(val));
                if (recordAttrDeltaToWorkingDom(working, payload, elemId, prop, buf, recordedTargetName, undoLabel, recErr)) {
                    recordedAny = true;
                }
            };
            if (payload.extras.count("tx") > 0u) recOne("TranslateX", xf.translateX);
            if (payload.extras.count("ty") > 0u) recOne("TranslateY", xf.translateY);
            if (payload.extras.count("sx") > 0u) recOne("ScaleX", xf.scaleX);
            if (payload.extras.count("sy") > 0u) recOne("ScaleY", xf.scaleY);
            if (payload.extras.count("kx") > 0u) recOne("SkewX", xf.skewX);
            if (payload.extras.count("ky") > 0u) recOne("SkewY", xf.skewY);
            if (payload.extras.count("angleDeg") > 0u) recOne("Rotation", xf.angleDeg);
            if (recordedAny && xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), undoLabel)) {
                reselectElementByNameAfterPatch(recordedTargetName);
                transactionBus_.BreakCoalesceChain();
                SyncXamlDesignerToUi(true);
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
                return true;
            }
        }

        const int phase = static_cast<int>(payload.GetExtraInt("editPhase", 2));
        std::string mergeKey = (phase < 2) ? ("XamlTransform2D_" + std::to_string(elemId)) : std::string{};
        if (xamlController_.SetElementTransform2D(elemId, xf, std::move(mergeKey))) {
            if (phase >= 2) transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(phase >= 2);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_update_resource_token", [this](const EditorCommandPayload& payload) {
        const std::string resKey = payload.propPath.empty() ? payload.GetExtraString("resourceKey") : payload.propPath;
        const std::string newVal = payload.textPayload;
        if (resKey.empty() || newVal.empty()) return false;
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (XamlTemplateAndResourceService::UpdateResourceValueInDom(working, resKey, newVal, &err)) {
            if (xamlController_.Session().ApplySourcePatchFromDesigner(
                    working.SourceText(), "Update Design Token '" + resKey + "'")) {
                transactionBus_.BreakCoalesceChain();
                SyncXamlDesignerToUi(true);
                SyncGameViewportHudToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
                return true;
            }
        }
        return false;
    });

    reg("xaml_set_preview_theme", [this](const EditorCommandPayload& payload) {
        activePreviewThemeDictPath_ = payload.textPayload.empty() ? std::string("Default") : payload.textPayload;
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_eyedropper_begin", [this](const EditorCommandPayload&) {
        return CaptureEyedropperSnapshot();
    });

    reg("xaml_eyedropper_hover", [this](const EditorCommandPayload& payload) {
        if (eyedropperRgba_.empty() || eyedropperW_ == 0u || eyedropperH_ == 0u) {
            (void)CaptureEyedropperSnapshot();
        }
        const float winX = static_cast<float>(payload.GetExtraDouble("windowX", -1.0));
        const float winY = static_cast<float>(payload.GetExtraDouble("windowY", -1.0));
        if (winX < 0.0f || winY < 0.0f) {
            return false;
        }
        const std::string hex = SampleEyedropperPixelHex(winX, winY);
        if (hex.empty()) {
            return false;
        }
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj,
                "HostSetEyedropperHoverColor",
                {aero::UnifiedValue{aero::StringValue{std::string_view{hex}}}});
        }
        return true;
    });

    reg("xaml_eyedropper_pick", [this, resolvePayloadXamlElemId, recordAttrDeltaToWorkingDom, reselectElementByNameAfterPatch](const EditorCommandPayload& payload) {
        RefreshXamlVisualBounds();
        std::string sampledHex;
        if (payload.extras.count("windowX") > 0u && payload.extras.count("windowY") > 0u) {
            if (eyedropperRgba_.empty() || eyedropperW_ == 0u || eyedropperH_ == 0u) {
                (void)CaptureEyedropperSnapshot();
            }
            const float winX = static_cast<float>(payload.GetExtraDouble("windowX", -1.0));
            const float winY = static_cast<float>(payload.GetExtraDouble("windowY", -1.0));
            if (winX >= 0.0f && winY >= 0.0f) {
                sampledHex = SampleEyedropperPixelHex(winX, winY);
            }
        }
        if (sampledHex.empty()) {
            if (const auto domSampled = xamlController_.PickElementBrushAtPoint(payload.xamlClickX, payload.xamlClickY);
                domSampled.has_value() && !domSampled->empty()) {
                sampledHex = *domSampled;
            }
        }
        eyedropperRgba_.clear();
        eyedropperW_ = 0u;
        eyedropperH_ = 0u;
        if (sampledHex.empty()) {
            return false;
        }
        std::int32_t targetId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (targetId < 0) targetId = xamlController_.SelectedElementId();
        if (targetId < 0 || xamlController_.Dom().GetElement(targetId) == nullptr) {
            return false;
        }
        const std::string targetProp = payload.propPath.empty() ? std::string("Background") : payload.propPath;
        const bool explicitVsmOff = (payload.extras.count("vsmRecording") > 0u && !payload.GetExtraBool("vsmRecording", false));
        const bool explicitSbOff = (payload.extras.count("sbRecording") > 0u && !payload.GetExtraBool("sbRecording", false));
        const bool recActive = payload.GetExtraBool("vsmRecording", false) ||
                               payload.GetExtraBool("sbRecording", false) ||
                               (xamlStoryboardRecEnabled_ && !explicitVsmOff && !explicitSbOff);
        if (recActive) {
            aero::XamlDomDocument working = xamlController_.Dom();
            std::string recordedTargetName;
            std::string undoLabel;
            std::string recErr;
            if (recordAttrDeltaToWorkingDom(
                    working, payload, targetId, targetProp, sampledHex,
                    recordedTargetName, undoLabel, recErr)) {
                if (xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), undoLabel)) {
                    reselectElementByNameAfterPatch(recordedTargetName);
                    transactionBus_.BreakCoalesceChain();
                    SyncXamlDesignerToUi(true);
                    SyncUndoHistoryToUi();
                    SyncStatusBarToUi();
                    return true;
                }
            }
        }
        if (xamlController_.Session().SetAttributeFromDesigner(targetId, targetProp, sampledHex)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_set_gradient_brush", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0 || xamlController_.Dom().GetElement(elemId) == nullptr) return false;
        const std::string brushProp = payload.propPath.empty() ? std::string("Background") : payload.propPath;
        const bool isRadial = payload.GetExtraBool("isRadial", false);
        const float angleDeg = static_cast<float>(payload.GetExtraDouble("angleDeg", 90.0));
        const auto stops = XamlTemplateAndResourceService::ParseGradientStopsSpec(
            payload.GetExtraString("stopsSpec", "0.00:#FF2563EB;1.00:#FF06B6D4"));
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (!XamlTemplateAndResourceService::SetGradientBrushOnElement(
                working, elemId, brushProp, isRadial, angleDeg, stops, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Brush", err);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Set Gradient Brush " + brushProp)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_extract_resource", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0 || payload.propPath.empty() || payload.textPayload.empty()) return false;
        const bool useDyn = payload.GetExtraBool("useDynamic", true);
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (!XamlTemplateAndResourceService::ExtractAttributeToResource(
                working, elemId, payload.propPath, payload.textPayload, useDyn, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Resources", err);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Extract Resource '" + payload.textPayload + "'")) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_extract_style", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0 || payload.textPayload.empty()) return false;
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (!XamlTemplateAndResourceService::ExtractElementToStyle(
                working, elemId, payload.textPayload, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Resources", err);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Extract Style '" + payload.textPayload + "'")) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_goto_resource", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        std::filesystem::path targetAbs;
        int line1 = std::max(1, payload.codeLine);
        std::int32_t elemId = -1;
        if (!payload.textPayload.empty()) {
            if (const XamlResourceEntry* entry = xamlTemplateService_.ResourceIndex().FindByKey(payload.textPayload)) {
                if (!entry->absPath.empty()) targetAbs = U8Path(entry->absPath);
                line1 = std::max(1, entry->line1Based);
                elemId = entry->elementId;
            }
        }
        if (targetAbs.empty() && !payload.assetPath.empty()) {
            if (const AssetRecord* rec = assetDb_.FindByRelativePath(payload.assetPath)) {
                targetAbs = rec->absolutePath;
            } else {
                std::filesystem::path p = U8Path(payload.assetPath);
                if (!p.is_absolute() && !assetDb_.ProjectRoot().empty()) p = assetDb_.ProjectRoot() / p;
                targetAbs = p;
            }
        }
        std::error_code ec;
        if (!targetAbs.empty() && std::filesystem::exists(targetAbs, ec) &&
            (activeXamlPath_.empty() || !std::filesystem::equivalent(targetAbs, activeXamlPath_, ec))) {
            OpenXamlInTab(targetAbs, true);
        }
        if (elemId >= 0 && xamlController_.Dom().GetElement(elemId) != nullptr) {
            xamlController_.SelectElement(elemId);
            SyncXamlDesignerToUi(false);
        }
        if (rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostActivateDockPane",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostGotoXamlLine",
                {aero::UnifiedValue{static_cast<std::int64_t>(line1)},
                 aero::UnifiedValue{static_cast<std::int64_t>(1)}});
        }
        return true;
    });

    reg("xaml_vsm_add_state", [this, resolveActiveTemplateOrRootId, getElementNameAttr, reselectElementByNameAfterPatch](const EditorCommandPayload& payload) {
        if (payload.textPayload.empty()) return false;
        const std::string grp = payload.GetExtraString("groupName", "CommonStates");
        const float transSec = static_cast<float>(payload.GetExtraDouble("transitionSec", 0.18));
        const std::int32_t hostId = resolveActiveTemplateOrRootId(xamlController_.SelectedElementId());
        if (hostId < 0) return false;
        const std::string prevSelName = getElementNameAttr(xamlController_.Dom(), xamlController_.SelectedElementId());
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (!XamlVsmAndStoryboardCodec::AddVisualState(working, hostId, grp, payload.textPayload, transSec, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "VSM", err);
            return false;
        }
        activePreviewVsmGroup_ = grp;
        activePreviewVsmState_ = payload.textPayload;
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Add VisualState '" + payload.textPayload + "'")) {
            reselectElementByNameAfterPatch(prevSelName);
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_vsm_remove_state", [this, resolveActiveTemplateOrRootId, getElementNameAttr, reselectElementByNameAfterPatch](const EditorCommandPayload& payload) {
        if (payload.textPayload.empty()) return false;
        const std::string grp = payload.GetExtraString("groupName", "CommonStates");
        const std::int32_t hostId = resolveActiveTemplateOrRootId(xamlController_.SelectedElementId());
        if (hostId < 0) return false;
        const std::string prevSelName = getElementNameAttr(xamlController_.Dom(), xamlController_.SelectedElementId());
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (!XamlVsmAndStoryboardCodec::RemoveVisualState(working, hostId, grp, payload.textPayload, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "VSM", err);
            return false;
        }
        if (activePreviewVsmState_ == payload.textPayload) {
            activePreviewVsmState_.clear();
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Remove VisualState '" + payload.textPayload + "'")) {
            reselectElementByNameAfterPatch(prevSelName);
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_vsm_preview_state", [this](const EditorCommandPayload& payload) {
        const std::string grp = payload.GetExtraString("groupName", "CommonStates");
        const std::string st = payload.textPayload;
        if (st.empty() || st == "Base") {
            activePreviewVsmGroup_.clear();
            activePreviewVsmState_.clear();
            activePreviewVsmGroupStates_.clear();
        } else {
            activePreviewVsmGroup_ = grp;
            activePreviewVsmState_ = (st == "Normal") ? std::string{} : st;
            const bool composeOrthogonal = payload.GetExtraBool("composeGroups", true);
            if (!composeOrthogonal) {
                activePreviewVsmGroupStates_.clear();
            }
            bool updatedGroup = false;
            for (auto it = activePreviewVsmGroupStates_.begin(); it != activePreviewVsmGroupStates_.end(); ++it) {
                if (it->first == grp) {
                    if (st == "Normal") {
                        activePreviewVsmGroupStates_.erase(it);
                    } else {
                        it->second = st;
                    }
                    updatedGroup = true;
                    break;
                }
            }
            if (!updatedGroup && st != "Normal") {
                activePreviewVsmGroupStates_.emplace_back(grp, st);
            }
        }
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_upsert_trigger_action", [this, resolvePayloadXamlElemId, resolveActiveTemplateOrRootId](const EditorCommandPayload& payload) {
        std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0) elemId = resolveActiveTemplateOrRootId(-1);
        if (elemId < 0) return false;
        const bool isData = payload.GetExtraBool("isDataTrigger", false);
        const std::string propOrBind = payload.propPath.empty() ? std::string("IsMouseOver") : payload.propPath;
        const std::string matchVal = payload.GetExtraString("matchValue", "True");
        const std::string actionKind = payload.GetExtraString("actionKind", "PlayStoryboard");
        const std::string actionTarget = payload.textPayload.empty() ? std::string("Intro_Transition") : payload.textPayload;
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (!XamlVsmAndStoryboardCodec::UpsertTriggerAction(
                working, elemId, isData, propOrBind, matchVal, actionKind, actionTarget, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Triggers", err);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), "Add XAML Trigger Action")) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_upsert_trigger", [this, resolvePayloadXamlElemId, resolveActiveTemplateOrRootId](const EditorCommandPayload& payload) {
        std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0) elemId = resolveActiveTemplateOrRootId(-1);
        if (elemId < 0) return false;
        const bool isData = payload.GetExtraBool("isDataTrigger", false);
        const std::string propOrBind = payload.propPath.empty() ? std::string("IsMouseOver") : payload.propPath;
        const std::string matchVal = payload.GetExtraString("matchValue", "True");
        const std::string setterProp = payload.GetExtraString("setterProp", "Opacity");
        const std::string setterVal = payload.textPayload.empty() ? std::string("0.9") : payload.textPayload;
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        if (!XamlVsmAndStoryboardCodec::UpsertTrigger(
                working, elemId, isData, propOrBind, matchVal, setterProp, setterVal, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Triggers", err);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), "Upsert XAML Trigger")) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_remove_trigger", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        const int trigIdx = static_cast<int>(payload.GetExtraInt("triggerIndex", -1));
        if (trigIdx < 0) return false;
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        bool removed = XamlVsmAndStoryboardCodec::RemoveTrigger(working, elemId, trigIdx, &err);
        if (!removed && elemId != -1) {
            err.clear();
            removed = XamlVsmAndStoryboardCodec::RemoveTrigger(working, -1, trigIdx, &err);
        }
        if (!removed) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Triggers", err);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), "Remove XAML Trigger")) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_apply_binding", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0 || payload.propPath.empty()) return false;
        const std::string bindPath = !payload.textPayload.empty()
            ? payload.textPayload
            : payload.GetExtraString("path");
        if (bindPath.empty()) return false;
        const std::string markup = XamlDesignDataSynthesizer::FormatBindingMarkupEx(
            bindPath,
            payload.GetExtraString("mode"),
            payload.GetExtraString("fallbackValue"),
            payload.GetExtraString("stringFormat"),
            payload.GetExtraString("elementName"),
            payload.GetExtraString("relativeSource"),
            payload.GetExtraString("converter"),
            payload.GetExtraString("converterParam"),
            payload.GetExtraString("updateSourceTrigger"));
        if (xamlController_.Session().SetAttributeFromDesigner(elemId, payload.propPath, markup)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

    reg("xaml_toggle_sample_data", [this](const EditorCommandPayload& payload) {
        if (payload.extras.count("enabled") > 0u) {
            xamlSampleDataEnabled_ = payload.GetExtraBool("enabled", !xamlSampleDataEnabled_);
        } else {
            xamlSampleDataEnabled_ = payload.boolVal;
        }
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_generate_sample_data", [this](const EditorCommandPayload&) {
        if (assetDb_.ProjectRoot().empty()) return false;
        const std::string docStem = activeXamlPath_.empty()
            ? std::string("HudWorkbench")
            : ToUtf8GenericStr(activeXamlPath_.stem());
        const auto vmCands = XamlDesignDataSynthesizer::DiscoverViewModelBindingsInProject(
            assetDb_.ProjectRoot(), scriptBuffersByPath_);
        const std::string mockJson =
            XamlDesignDataSynthesizer::GenerateDefaultSampleJson(xamlController_.Dom(), vmCands);
        std::filesystem::path savedPath;
        std::string err;
        if (!XamlDesignDataSynthesizer::SaveSampleDataJson(
                assetDb_.ProjectRoot(), docStem, mockJson, &savedPath, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "SampleData", err);
            return false;
        }
        xamlSampleDataEnabled_ = true;
        xamlLiveSampleOverrides_.clear();
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "SampleData", "Generated sample dataset: " + ToUtf8GenericStr(savedPath.filename()));
        return true;
    });

    reg("xaml_open_sample_data_json", [this](const EditorCommandPayload&) {
        if (assetDb_.ProjectRoot().empty()) return false;
        const std::string docStem = activeXamlPath_.empty()
            ? std::string("HudWorkbench")
            : ToUtf8GenericStr(activeXamlPath_.stem());
        std::filesystem::path targetJson =
            XamlDesignDataSynthesizer::ResolveSampleDataJsonPath(assetDb_.ProjectRoot(), docStem);
        std::error_code ec;
        if (!std::filesystem::exists(targetJson, ec) || std::filesystem::file_size(targetJson, ec) == 0u) {
            const auto vmCands = XamlDesignDataSynthesizer::DiscoverViewModelBindingsInProject(
                assetDb_.ProjectRoot(), scriptBuffersByPath_);
            std::string seedJson = XamlDesignDataSynthesizer::GenerateDefaultSampleJson(
                xamlController_.Dom(), vmCands);
            if (!xamlLiveSampleOverrides_.empty()) {
                seedJson = XamlDesignDataSynthesizer::MergeOverridesIntoSampleJson(
                    seedJson, xamlLiveSampleOverrides_);
            }
            std::string err;
            if (!XamlDesignDataSynthesizer::SaveSampleDataJson(
                    assetDb_.ProjectRoot(), docStem, seedJson, &targetJson, &err)) {
                if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "SampleData", err);
                return false;
            }
            AppendConsoleLog(ConsoleSeverity::Info, "SampleData",
                "Created sample dataset: " + ToUtf8GenericStr(targetJson.filename()));
        }
        inspectorShowingAsset_ = false;
        inspectorShowingGraphNode_ = false;
        activeEditorMode_ = EditorContextMode::Script;
        OpenScriptInTab(targetJson, true);
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_set_sample_data_field", [this](const EditorCommandPayload& payload) {
        const std::string key = payload.propPath;
        if (key.empty()) return false;
        const std::string val = payload.textPayload;
        const int phase = payload.extras.count("editPhase") > 0u
            ? static_cast<int>(payload.GetExtraInt("editPhase", 2))
            : (payload.editPhase > 0 ? payload.editPhase : 2);

        xamlSampleDataEnabled_ = true;
        xamlLiveSampleOverrides_[key] = val;

        if (phase >= 2 && !assetDb_.ProjectRoot().empty()) {
            const std::string docStem = activeXamlPath_.empty()
                ? std::string("HudWorkbench")
                : ToUtf8GenericStr(activeXamlPath_.stem());
            const std::string baseJson = XamlDesignDataSynthesizer::LoadSampleDataJson(
                assetDb_.ProjectRoot(), docStem);
            const std::string seedJson = baseJson.empty()
                ? XamlDesignDataSynthesizer::BuildPresetSampleJson(
                      xamlController_.Dom(), cachedXamlVmBindings_, activeDesignDataPreset_, {}, assetDb_.ProjectRoot())
                : baseJson;
            const std::string mergedJson = XamlDesignDataSynthesizer::MergeOverridesIntoSampleJson(
                seedJson, xamlLiveSampleOverrides_);
            (void)XamlDesignDataSynthesizer::SaveSampleDataJson(
                assetDb_.ProjectRoot(), docStem, mergedJson, nullptr, nullptr);
        }

        // Fast live artboard preview re-mount without destroying active Inspector scrubber during phase 1 drag!
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        const std::string previewXaml = BuildActiveXamlPreviewMarkup();
        xamlBoundsDirty_ = true;
        if (rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "MountLiveXamlPreviewTree",
                {aero::UnifiedValue{aero::StringValue{std::string_view{previewXaml}}}});
        }
        SyncXamlDesignerBoundsAndAdornerToUi();
        if (phase >= 2) {
            SyncGameViewportHudToUi();
            SyncDesignDataPresetToUi();
            if (phase >= 3) {
                SyncXamlContextInspectorToUi(false);
            }
            SyncStatusBarToUi();
        }
        return true;
    });

    reg("xaml_reset_sample_data_overrides", [this](const EditorCommandPayload&) {
        xamlLiveSampleOverrides_.clear();
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncGameViewportHudToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_bind_event_handler", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        const std::string eventName = payload.propPath.empty() ? std::string("Click") : payload.propPath;
        std::string handlerName = payload.textPayload;
        if (handlerName.empty() && elemId >= 0) {
            std::string baseName = "Element";
            if (const auto xn = xamlController_.Dom().GetAttributeValue(elemId, "x:Name"); xn && !xn->empty()) {
                baseName = std::string(*xn);
            } else if (const auto* el = xamlController_.Dom().GetElement(elemId)) {
                baseName = el->localName.empty() ? el->rawName : el->localName;
            }
            handlerName = "On" + baseName + eventName;
        }
        if (handlerName.empty()) return false;

        if (elemId >= 0 && xamlController_.Dom().GetElement(elemId) != nullptr) {
            const auto cur = xamlController_.Dom().GetAttributeValue(elemId, eventName);
            if (!cur.has_value() || *cur != handlerName) {
                if (xamlController_.Session().SetAttributeFromDesigner(elemId, eventName, handlerName)) {
                    transactionBus_.BreakCoalesceChain();
                }
            }
        }

        const bool linkOnly = payload.GetExtraBool("linkOnly", false);
        if (linkOnly) {
            SyncXamlDesignerToUi(true);
            return true;
        }

        std::filesystem::path rsPath = ResolvePairedXamlCodeBehindPath();
        if (rsPath.empty() && !assetDb_.ProjectRoot().empty()) {
            const std::string stem = activeXamlPath_.empty() ? std::string("HudController") : (ToUtf8GenericStr(activeXamlPath_.stem()) + "Controller");
            const std::string relRs = "scripts/" + stem + ".rs";
            realscript::text::AssetGuid guid{};
            const bool wasWatching = assetDb_.IsWatcherRunning();
            if (wasWatching) assetDb_.StopBackgroundWatcher();
            const bool created = assetDb_.CreateNewAsset(AssetKind::RealScript, relRs, "component", &guid, nullptr);
            if (wasWatching) assetDb_.StartBackgroundWatcher();
            if (created) {
                rsPath = assetDb_.ProjectRoot() / U8Path(relRs);
                SyncAssetBrowserToUi();
            }
        }
        if (rsPath.empty()) {
            SyncXamlDesignerToUi(true);
            return false;
        }

        const std::string rsKey = ToUtf8GenericStr(rsPath);
        std::string rsCode;
        if (const auto bit = scriptBuffersByPath_.find(rsKey); bit != scriptBuffersByPath_.end()) {
            rsCode = bit->second;
        } else {
            rsCode = ReadFileUtf8(rsPath);
        }

        const auto gen = XamlDesignDataSynthesizer::EnsureEventHandlerInScript(rsCode, eventName, handlerName);
        if (gen.inserted) {
            scriptBuffersByPath_[rsKey] = gen.updatedCode;
            const bool wasWatching = assetDb_.IsWatcherRunning();
            if (wasWatching) assetDb_.StopBackgroundWatcher();
            (void)WriteFileUtf8(rsPath, gen.updatedCode);
            (void)assetDb_.ScanWorkspace();
            if (wasWatching) assetDb_.StartBackgroundWatcher();
            const auto allSources = GatherProjectScriptsAndGraphs();
            lastReloadStats_ = uiPreviewRunner_->HotReloadScripts(allSources);
            if (HasExternalRuntimeConnected()) {
                lastReloadStats_ = externalRuntimeBridge_->HotReloadScripts(allSources);
            }
            xamlLanguageService_.IngestProjectScriptsMap(scriptBuffersByPath_);
        }

        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
        SyncDocumentTabsToUi();
        SyncStatusBarToUi();

        if (companionSplitActive_ && !companionScriptPath_.empty() && companionScriptPath_ == rsPath) {
            activeScriptPath_ = rsPath;
            SyncCompanionScriptSplitToUi(false, {});
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostGotoScriptLine",
                    {aero::UnifiedValue{static_cast<std::int64_t>(std::max(1, gen.line1Based))},
                     aero::UnifiedValue{static_cast<std::int64_t>(1)}});
            }
            return true;
        }

        OpenScriptInTab(rsPath, true);
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostGotoScriptLine",
                {aero::UnifiedValue{static_cast<std::int64_t>(std::max(1, gen.line1Based))},
                 aero::UnifiedValue{static_cast<std::int64_t>(1)}});
        }
        return true;
    });

    // Phase 3: Composition Drill-Down, Live Backdrop, Design Data Presets & Unified Binding/Events
    auto resolveAssetAbsAndKind = [this](std::string_view relOrName, std::filesystem::path& outAbs, DocumentAssetKind& outKind) -> bool {
        if (relOrName.empty()) return false;
        std::string cleaned(relOrName);
        for (char& ch : cleaned) {
            if (ch == '\\') ch = '/';
        }
        while (!cleaned.empty() && cleaned.front() == '/') {
            cleaned.erase(cleaned.begin());
        }
        if (cleaned.empty()) return false;
        const std::filesystem::path cleanedPath = U8Path(cleaned);
        if (const AssetRecord* rec = assetDb_.FindByRelativePath(cleaned)) {
            outAbs = rec->absolutePath;
        } else if (!assetDb_.ProjectRoot().empty()) {
            std::error_code ec;
            const auto p1 = (assetDb_.ProjectRoot() / cleanedPath).lexically_normal();
            if (std::filesystem::exists(p1, ec)) {
                outAbs = p1;
            } else if (!activeXamlPath_.empty()) {
                const auto p2 = (activeXamlPath_.parent_path() / cleanedPath).lexically_normal();
                if (std::filesystem::exists(p2, ec)) outAbs = p2;
            } else if (!activeScenePath_.empty()) {
                const auto p3 = (activeScenePath_.parent_path() / cleanedPath).lexically_normal();
                if (std::filesystem::exists(p3, ec)) outAbs = p3;
            }
            if (outAbs.empty()) {
                const auto pUi = (assetDb_.ProjectRoot() / "ui" / cleanedPath).lexically_normal();
                const auto pAnim = (assetDb_.ProjectRoot() / "animations" / cleanedPath).lexically_normal();
                if (std::filesystem::exists(pUi, ec)) outAbs = pUi;
                else if (std::filesystem::exists(pAnim, ec)) outAbs = pAnim;
            }
        }
        if (outAbs.empty()) return false;
        std::string ext = ToUtf8GenericStr(outAbs.extension());
        for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (ext == ".xaml") outKind = DocumentAssetKind::Xaml;
        else if (ext == ".anim2d" || ext == ".amob" || ext == ".riv") outKind = DocumentAssetKind::Motion;
        else if (ext == ".ascene" || ext == ".aprefab") outKind = DocumentAssetKind::Scene;
        else if (ext == ".aseq") outKind = DocumentAssetKind::Sequencer;
        else if (ext == ".agraph") outKind = DocumentAssetKind::Graph;
        else if (ext == ".rs" || ext == ".cs") outKind = DocumentAssetKind::Script;
        else return false;
        return true;
    };

    auto handleDrillDown = [this, resolvePayloadXamlElemId, resolveAssetAbsAndKind](const EditorCommandPayload& payload) -> bool {
        std::string reqPath = !payload.assetPath.empty() ? payload.assetPath : payload.textPayload;
        if (reqPath.empty()) reqPath = payload.GetExtraString("assetPath");
        if (reqPath.empty()) reqPath = payload.GetExtraString("path");
        std::filesystem::path targetAbs;
        DocumentAssetKind targetKind = DocumentAssetKind::Xaml;
        std::uint64_t hostEntId = payload.entityId;
        std::int32_t hostElemId = static_cast<std::int32_t>(payload.GetExtraInt("elementId", -1));

        if (!reqPath.empty()) {
            if (resolveAssetAbsAndKind(reqPath, targetAbs, targetKind)) {
                if (hostEntId == 0u && activeEditorMode_ == EditorContextMode::Scene) hostEntId = selectedEntityId_;
                if (hostElemId < 0 && activeEditorMode_ == EditorContextMode::Xaml) hostElemId = xamlController_.SelectedElementId();
                return PushDrillDown(targetAbs, targetKind, hostEntId, hostElemId);
            }
            AppendConsoleLog(ConsoleSeverity::Error, "Navigation", "Drill-down target not found: " + reqPath);
            return false;
        }

        if (activeEditorMode_ == EditorContextMode::Scene) {
            const std::uint64_t eid = (hostEntId != 0u) ? hostEntId : selectedEntityId_;
            if (eid == 0u) {
                AppendConsoleLog(ConsoleSeverity::Error, "Navigation", "Drill-down failed: no entity selected in scene");
                return false;
            }
            std::vector<bridge::PropertyCardSchema> cards;
            if (!schemaDoc_.GetNodePropertySchema(eid, cards)) {
                AppendConsoleLog(ConsoleSeverity::Error, "Navigation", "Drill-down failed: entity has no component schema");
                return false;
            }
            for (const auto& c : cards) {
                if (c.cardId == "UiDocumentMount" || c.cardId == "UIHost" || c.cardId == "WorldUI") {
                    for (const auto& f : c.fields) {
                        if ((f.path == "XamlPath" || f.path == "Source") && resolveAssetAbsAndKind(f.currentValue, targetAbs, targetKind)) {
                            return PushDrillDown(targetAbs, targetKind, eid, -1);
                        }
                    }
                } else if (c.cardId == "Animator2D") {
                    for (const auto& f : c.fields) {
                        if (f.path == "ControllerPath" && resolveAssetAbsAndKind(f.currentValue, targetAbs, targetKind)) {
                            return PushDrillDown(targetAbs, targetKind, eid, -1);
                        }
                    }
                } else if (c.cardId == "MotionScene" || c.cardId == "MotionComponent" || c.cardId == "MotionView" || c.cardId == "MotionActor") {
                    for (const auto& f : c.fields) {
                        if ((f.path == "Source" || f.path == "AssetPath") && resolveAssetAbsAndKind(f.currentValue, targetAbs, targetKind)) {
                            return PushDrillDown(targetAbs, targetKind, eid, -1);
                        }
                    }
                }
            }
            AppendConsoleLog(ConsoleSeverity::Error, "Navigation", "Drill-down failed: selected entity has no valid UI or Motion target");
            return false;
        }

        if (activeEditorMode_ == EditorContextMode::Xaml) {
            const std::int32_t elId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
            if (elId < 0) {
                AppendConsoleLog(ConsoleSeverity::Error, "Navigation", "Drill-down failed: no XAML element selected");
                return false;
            }
            if (const auto srcOpt = xamlController_.Dom().GetAttributeValue(elId, "Source"); srcOpt && !srcOpt->empty()) {
                if (resolveAssetAbsAndKind(*srcOpt, targetAbs, targetKind)) {
                    return PushDrillDown(targetAbs, targetKind, 0u, elId);
                }
                AppendConsoleLog(ConsoleSeverity::Error, "Navigation", "Drill-down target not found: " + std::string(*srcOpt));
                return false;
            }
            AppendConsoleLog(ConsoleSeverity::Error, "Navigation", "Drill-down failed: selected XAML element has no Source attribute");
            return false;
        }
        AppendConsoleLog(ConsoleSeverity::Error, "Navigation", "Drill-down is only supported from Scene or XAML editors");
        return false;
    };
    reg("drill_down", handleDrillDown);
    reg("drill_down_asset", handleDrillDown);
    reg("drill_down_entity", handleDrillDown);
    reg("drill_down_xaml_element", handleDrillDown);

    reg("breadcrumb_pop", [this](const EditorCommandPayload&) {
        return PopDrillDown();
    });
    reg("breadcrumb_pop_to", [this](const EditorCommandPayload& payload) {
        std::int64_t idx = payload.GetExtraInt("index", -1);
        if (idx < 0 && !payload.textPayload.empty()) {
            idx = std::strtoll(payload.textPayload.c_str(), nullptr, 10);
        }
        if (idx < 0) return false;
        return PopToBreadcrumb(static_cast<std::size_t>(idx));
    });

    auto handleToggleLiveBackdrop = [this](const EditorCommandPayload& payload) -> bool {
        const bool isMotion = (activeEditorMode_ == EditorContextMode::Motion);
        const bool cur = isMotion ? motionLiveBackdrop_ : xamlLiveBackdropEnabled_;
        bool next = !cur;
        if (payload.extras.count("enabled") > 0u) {
            next = payload.GetExtraBool("enabled", next);
        } else if (payload.extras.count("hasBoolVal") > 0u || payload.boolVal) {
            next = payload.boolVal;
        }
        if (isMotion) {
            motionLiveBackdrop_ = next;
            if (next && lastSceneTearOffRgba_.empty() && !activeScenePath_.empty()) {
                RenderSceneViewportAndPublishTexture();
            }
            SyncMotionStageToUi();
            (void)RenderMotionViewportAndPublishTexture();
        } else {
            xamlLiveBackdropEnabled_ = next;
            RenderSceneViewportAndPublishTexture();
        }
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostSetLiveBackdropState", {aero::UnifiedValue{next}});
        }
        SyncBreadcrumbsToUi();
        SyncStatusBarToUi();
        return true;
    };
    reg("toggle_live_backdrop", handleToggleLiveBackdrop);
    reg("xaml_toggle_live_backdrop", handleToggleLiveBackdrop);
    reg("xaml_toggle_3d_backdrop", handleToggleLiveBackdrop);

    reg("set_design_data_preset", [this](const EditorCommandPayload& payload) {
        const std::string raw = !payload.GetExtraString("preset").empty()
            ? payload.GetExtraString("preset")
            : payload.textPayload;
        if (raw.empty()) return false;
        activeDesignDataPreset_ = XamlDesignDataSynthesizer::NormalizeDesignDataPresetName(raw);
        xamlSampleDataEnabled_ = true;
        xamlLiveSampleOverrides_.clear();
        if (activeEditorMode_ == EditorContextMode::Motion && motionEditor_.IsLoaded()) {
            ApplyMotionDesignDataPreset(activeDesignDataPreset_);
            SyncMotionStateMachineToUi();
            SyncMotionNodeInspectorToUi();
            (void)RenderMotionViewportAndPublishTexture();
        } else if (activeEditorMode_ == EditorContextMode::Xaml) {
            if (!assetDb_.ProjectRoot().empty()) {
                bool invalidDiskJson = false;
                const std::string baseSampleJson = !activeXamlPath_.empty()
                    ? XamlDesignDataSynthesizer::LoadSampleDataJson(assetDb_.ProjectRoot(), ToUtf8GenericStr(activeXamlPath_.stem()))
                    : std::string{};
                (void)XamlDesignDataSynthesizer::BuildPresetSampleJson(
                    xamlController_.Dom(),
                    cachedXamlVmBindings_,
                    activeDesignDataPreset_,
                    baseSampleJson,
                    assetDb_.ProjectRoot(),
                    &invalidDiskJson);
                if (invalidDiskJson) {
                    AppendConsoleLog(
                        ConsoleSeverity::Warn,
                        "DesignData",
                        "Invalid JSON in sampledata/" + activeDesignDataPreset_ + ".json; using synthesized preset fallback");
                }
            }
            xamlBoundsDirty_ = true;
            SyncXamlDesignerToUi(false);
            UpdateUiPreviewRunnerContext();
            SyncGameViewportHudToUi();
        }
        SyncDesignDataPresetToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("entity_bind_ui_prop", [this](const EditorCommandPayload& payload) {
        const std::uint64_t eid = (payload.entityId != 0u) ? payload.entityId : selectedEntityId_;
        if (eid == 0u) return false;
        const std::string fieldPath = payload.propPath.empty() ? std::string("DataContext") : payload.propPath;
        std::string bindExpr = payload.textPayload;
        if (bindExpr.empty()) return false;
        if (bindExpr.front() != '{') {
            bindExpr = XamlDesignDataSynthesizer::FormatBindingMarkup(bindExpr);
        }
        if (!schemaDoc_.ApplyPropertyMutation(eid, "UiDocumentMount", fieldPath, bindExpr)) {
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        SyncInspectorToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("entity_bind_ui_event", [this](const EditorCommandPayload& payload) {
        const std::uint64_t eid = (payload.entityId != 0u) ? payload.entityId : selectedEntityId_;
        if (eid == 0u) return false;
        const std::string evName = payload.propPath.empty() ? std::string("OnInteract") : payload.propPath;
        std::string handlerName = payload.textPayload;
        if (handlerName.empty()) {
            const auto* tn = schemaDoc_.FindTreeNode(eid);
            handlerName = "On" + (tn && !tn->name.empty() ? tn->name : std::string("UiHost")) + evName;
        }
        (void)schemaDoc_.ApplyPropertyMutation(eid, "UiDocumentMount", "EventCallback", handlerName);
        transactionBus_.BreakCoalesceChain();

        std::filesystem::path rsPath = ResolveCompanionScriptForActiveDocument();
        if (!rsPath.empty()) {
            const std::string rsKey = ToUtf8GenericStr(rsPath);
            std::string rsCode = scriptBuffersByPath_.count(rsKey) ? scriptBuffersByPath_[rsKey] : ReadFileUtf8(rsPath);
            const auto gen = XamlDesignDataSynthesizer::EnsureEventHandlerInScript(rsCode, evName, handlerName);
            if (gen.inserted) {
                scriptBuffersByPath_[rsKey] = gen.updatedCode;
                (void)WriteFileUtf8(rsPath, gen.updatedCode);
                lastReloadStats_ = uiPreviewRunner_->HotReloadScripts(GatherProjectScriptsAndGraphs());
            }
            companionSplitActive_ = true;
            companionScriptPath_ = rsPath;
            activeScriptPath_ = rsPath;
            SyncCompanionScriptSplitToUi(false, {});
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostGotoScriptLine",
                    {aero::UnifiedValue{static_cast<std::int64_t>(std::max(1, gen.line1Based))},
                     aero::UnifiedValue{static_cast<std::int64_t>(1)}});
            }
        }
        SyncInspectorToUi();
        SyncStatusBarToUi();
        return true;
    });

    auto handleMotionBindInput = [this](const EditorCommandPayload& payload) -> bool {
        if (!motionEditor_.IsLoaded()) return false;
        const std::int64_t inIdx = payload.GetExtraInt("inputIndex", -1);
        if (inIdx < 0) return false;
        std::string bindExpr = !payload.textPayload.empty() ? payload.textPayload : payload.GetExtraString("path");
        if (bindExpr.empty()) return false;
        if (bindExpr.front() != '{') {
            bindExpr = "{Bind " + bindExpr + "}";
        }
        const std::string motionKeyBase = activeMotionPath_.empty()
            ? std::string("motion")
            : RelativeProjectPath(activeMotionPath_);
        motionInputBindings_[motionKeyBase + "#" + std::to_string(inIdx)] = bindExpr;
        SyncMotionNodeInspectorToUi();
        SyncStatusBarToUi();
        return true;
    };
    reg("motion_bind_input", handleMotionBindInput);
    reg("motion_set_input_binding", handleMotionBindInput);

    reg("motion_bind_event", [this](const EditorCommandPayload& payload) {
        if (!motionEditor_.IsLoaded()) return false;
        const std::string evName = payload.propPath.empty() ? std::string("MotionEvent") : payload.propPath;
        std::string handlerName = payload.textPayload;
        if (handlerName.empty()) {
            const std::string stem = activeMotionPath_.empty() ? std::string("Motion") : ToUtf8GenericStr(activeMotionPath_.stem());
            handlerName = "On" + stem + evName;
        }
        const std::string motionKeyBase = activeMotionPath_.empty()
            ? std::string("motion")
            : RelativeProjectPath(activeMotionPath_);
        motionEventBindings_[motionKeyBase + "#" + evName] = handlerName;

        std::filesystem::path rsPath = ResolveCompanionScriptForActiveDocument();
        if (!rsPath.empty()) {
            const std::string rsKey = ToUtf8GenericStr(rsPath);
            std::string rsCode = scriptBuffersByPath_.count(rsKey) ? scriptBuffersByPath_[rsKey] : ReadFileUtf8(rsPath);
            const auto gen = XamlDesignDataSynthesizer::EnsureEventHandlerInScript(rsCode, evName, handlerName);
            if (gen.inserted) {
                scriptBuffersByPath_[rsKey] = gen.updatedCode;
                (void)WriteFileUtf8(rsPath, gen.updatedCode);
                lastReloadStats_ = uiPreviewRunner_->HotReloadScripts(GatherProjectScriptsAndGraphs());
            }
            companionSplitActive_ = true;
            companionScriptPath_ = rsPath;
            activeScriptPath_ = rsPath;
            SyncCompanionScriptSplitToUi(false, {});
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostGotoScriptLine",
                    {aero::UnifiedValue{static_cast<std::int64_t>(std::max(1, gen.line1Based))},
                     aero::UnifiedValue{static_cast<std::int64_t>(1)}});
            }
        }
        SyncMotionNodeInspectorToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_code_complete", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        const std::string xamlText = !payload.xamlPayload.empty()
            ? payload.xamlPayload
            : (!payload.textPayload.empty() ? payload.textPayload : xamlController_.SourceText());
        const std::size_t line0 = static_cast<std::size_t>(std::max(0, payload.codeLine));
        const std::size_t col0 = static_cast<std::size_t>(std::max(0, payload.codeCol));

        const auto resKeys = xamlTemplateService_.ResourceIndex().AllKeys();
        std::vector<std::string> bindPaths;
        if (!assetDb_.ProjectRoot().empty()) {
            for (const auto& cand : XamlDesignDataSynthesizer::DiscoverViewModelBindingsInProject(
                     assetDb_.ProjectRoot(), scriptBuffersByPath_)) {
                bindPaths.push_back(cand.memberName);
            }
        }
        const auto items = xamlLanguageService_.CompleteXamlAt(xamlText, line0, col0, resKeys, bindPaths);
        (void)appHost_.InvokeScriptMethod(rootObj, "HostBeginXamlCompletions");
        std::set<std::string> seen;
        std::size_t count = 0u;
        for (const auto& it : items) {
            const std::string& token = !it.insertText.empty() ? it.insertText : it.label;
            if (!token.empty() && seen.insert(token).second) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddXamlCompletion",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{token}}}});
                if (++count >= 32u) break;
            }
        }
        (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitXamlCompletions");
        return count > 0u;
    });

    reg("xaml_code_hover", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        const std::string& xamlText = !payload.xamlPayload.empty()
            ? payload.xamlPayload
            : (!payload.textPayload.empty() ? payload.textPayload : xamlController_.SourceText());
        const std::size_t line0 = static_cast<std::size_t>(std::max(0, payload.codeLine));
        const std::size_t col0 = static_cast<std::size_t>(std::max(0, payload.codeCol));
        const auto hov = xamlLanguageService_.HoverXamlAt(
            xamlText, line0, col0, xamlTemplateService_.ResourceIndex());
        std::string hoverLine;
        if (hov.has_value() && !hov->title.empty()) {
            hoverLine = hov->title;
            if (!hov->detail.empty()) hoverLine += " — " + FlattenSingleLine(hov->detail);
        }
        if (hoverLine == lastXamlCodeHoverText_) {
            return false;
        }
        lastXamlCodeHoverText_ = hoverLine;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlCodeHoverText",
            {aero::UnifiedValue{aero::StringValue{std::string_view{hoverLine}}}});
        return true;
    });

    reg("xaml_code_format", [this](const EditorCommandPayload& payload) {
        const std::string xamlText = !payload.xamlPayload.empty()
            ? payload.xamlPayload
            : (!payload.textPayload.empty() ? payload.textPayload : xamlController_.SourceText());
        if (xamlText.empty()) return false;
        const std::string formatted = xamlLanguageService_.FormatXamlDocument(xamlText, 4, 4);
        if (formatted.empty() || formatted == xamlController_.SourceText()) {
            return true;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(formatted, "Format XAML Document")) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            AppendConsoleLog(ConsoleSeverity::Info, "XAML", "Formatted XAML document");
            return true;
        }
        return false;
    });

    reg("xaml_goto_definition", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        const std::string xamlText = !payload.xamlPayload.empty()
            ? payload.xamlPayload
            : (!payload.textPayload.empty() ? payload.textPayload : xamlController_.SourceText());
        const std::size_t line0 = static_cast<std::size_t>(std::max(0, payload.codeLine));
        const std::size_t col0 = static_cast<std::size_t>(std::max(0, payload.codeCol));

        std::vector<XamlScriptSourceRef> projScripts;
        for (const auto& rec : assetDb_.AssetsOfKind(AssetKind::RealScript)) {
            const std::string key = ToUtf8GenericStr(rec.absolutePath);
            std::string code;
            if (const auto bit = scriptBuffersByPath_.find(key); bit != scriptBuffersByPath_.end()) {
                code = bit->second;
            } else {
                code = ReadFileUtf8(rec.absolutePath);
            }
            projScripts.push_back(XamlScriptSourceRef{key, std::move(code)});
        }

        const auto loc = xamlLanguageService_.LocateDefinition(
            xamlText,
            line0,
            col0,
            xamlTemplateService_.ResourceIndex(),
            projScripts,
            ToUtf8GenericStr(activeXamlPath_));
        if (!loc.has_value()) {
            return false;
        }

        const std::filesystem::path targetPath = U8Path(loc->filePath);
        std::string ext = ToUtf8GenericStr(targetPath.extension());
        for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (ext == ".rs" || ext == ".cs") {
            OpenScriptInTab(targetPath, true);
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostGotoScriptLine",
                {aero::UnifiedValue{static_cast<std::int64_t>(std::max(1, loc->line1Based))},
                 aero::UnifiedValue{static_cast<std::int64_t>(std::max(1, loc->col1Based))}});
            return true;
        }

        std::error_code ec;
        if (!targetPath.empty() && std::filesystem::exists(targetPath, ec) &&
            (activeXamlPath_.empty() || !std::filesystem::equivalent(targetPath, activeXamlPath_, ec))) {
            OpenXamlInTab(targetPath, true);
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostGotoXamlLine",
            {aero::UnifiedValue{static_cast<std::int64_t>(std::max(1, loc->line1Based))},
             aero::UnifiedValue{static_cast<std::int64_t>(std::max(1, loc->col1Based))}});
        return true;
    });
    reg("code_goto_line", [this](const EditorCommandPayload& payload) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        const int line1 = std::max(1, payload.codeLine);
        const int col1 = std::max(1, payload.codeCol);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostActivateDockPane",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostGotoScriptLine",
            {aero::UnifiedValue{static_cast<std::int64_t>(line1)},
             aero::UnifiedValue{static_cast<std::int64_t>(col1)}});
        return true;
    });
    reg("center_pane_activated", [this](const EditorCommandPayload& payload) {
        const std::string& pid = payload.textPayload;
        if (pid.empty()) return false;
        if (pid == "document_stage") {
            return true;
        }
        if (pid == "xaml") {
            if (activeEditorMode_ == EditorContextMode::Xaml &&
                !inspectorShowingAsset_ && !inspectorShowingGraphNode_) {
                return false;
            }
            inspectorShowingAsset_ = false;
            inspectorShowingGraphNode_ = false;
            activeEditorMode_ = EditorContextMode::Xaml;
            SyncXamlDesignerToUi(false);
            return true;
        }
        if (pid == "script") {
            inspectorShowingAsset_ = false;
            inspectorShowingGraphNode_ = false;
            activeEditorMode_ = EditorContextMode::Script;
            SyncScriptContextInspectorToUi();
            return true;
        }
        if (pid == "agraph") {
            inspectorShowingAsset_ = false;
            activeEditorMode_ = EditorContextMode::Graph;
            SyncInspectorToUi();
            return true;
        }
        if (pid == "viewport" || pid == "game_viewport") {
            if (inspectorShowingAsset_ && inspectedAssetKind_ != InspectedAssetKind::None) {
                SyncAssetInspectorToUi();
                return true;
            }
            inspectorShowingGraphNode_ = false;
            activeEditorMode_ = EditorContextMode::Scene;
            SyncInspectorToUi();
            return true;
        }
        return false;
    });

    // Multi-Window Tear-Off & AOT Export
    reg("toggle_tearoff_code", [this](const EditorCommandPayload&) {
        const aero::ObjectRef rootObj = appHost_.RootScriptObject();
        if (!rootObj.valid()) return false;
        if (!codePaneTornOff_) {
            aero::UnifiedValue bufVal{};
            std::string code;
            if (appHost_.InvokeScriptMethod(rootObj, "HostGetScriptBuffer", {}, &bufVal)) {
                (void)ReadUnifiedValueString(appHost_, bufVal, code);
            }
            std::string tearErr;
            if (tearOff_.TearOffCodePane("studio_code_tearoff", "AeroStudio — Code (.rs)", "rs", code, 820u, 580u, &tearErr)) {
                codePaneTornOff_ = true;
                (void)appHost_.InvokeScriptMethod(rootObj, "HostSetTearOffState", {aero::UnifiedValue{true}});
                return true;
            }
            return false;
        }
        std::string latestCode;
        if (tearOff_.RedockWindow("studio_code_tearoff", &latestCode)) {
            codePaneTornOff_ = false;
            if (!latestCode.empty()) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostSetScriptBuffer",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{latestCode}}}});
            }
            (void)appHost_.InvokeScriptMethod(rootObj, "HostSetTearOffState", {aero::UnifiedValue{false}});
            return true;
        }
        return false;
    });

    reg("tearoff_pane", [this](const EditorCommandPayload& payload) {
        const std::string paneId = payload.textPayload.empty()
            ? payload.GetExtraString("paneId", "")
            : payload.textPayload;
        return TearOffShellPane(paneId);
    });
    reg("redock_pane", [this](const EditorCommandPayload& payload) {
        const std::string paneId = payload.textPayload.empty()
            ? payload.GetExtraString("paneId", "")
            : payload.textPayload;
        return RedockShellPane(paneId);
    });
    reg("toggle_tearoff_pane", [this](const EditorCommandPayload& payload) {
        std::string paneId = payload.textPayload.empty()
            ? payload.GetExtraString("paneId", "")
            : payload.textPayload;
        if (paneId.empty()) {
            if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)ReadHostStringMember(appHost_, rootObj, "_lastInteractedPaneId", paneId);
            }
        }
        if (paneId.empty()) return false;
        return tearOff_.IsPaneTornOff(paneId) ? RedockShellPane(paneId) : TearOffShellPane(paneId);
    });
    reg("redock_all_panes", [this](const EditorCommandPayload&) {
        RedockAllShellPanes();
        return true;
    });
    commandBus_.RegisterPrefixHandler("tearoff_pane:", [this](std::string_view cmdId, const EditorCommandPayload&) {
        return TearOffShellPane(cmdId.substr(std::string_view("tearoff_pane:").size()));
    });
    commandBus_.RegisterPrefixHandler("redock_pane:", [this](std::string_view cmdId, const EditorCommandPayload&) {
        return RedockShellPane(cmdId.substr(std::string_view("redock_pane:").size()));
    });
    commandBus_.RegisterPrefixHandler("toggle_tearoff_pane:", [this](std::string_view cmdId, const EditorCommandPayload&) {
        const std::string_view paneId = cmdId.substr(std::string_view("toggle_tearoff_pane:").size());
        if (paneId.empty()) return false;
        return tearOff_.IsPaneTornOff(paneId) ? RedockShellPane(paneId) : TearOffShellPane(paneId);
    });

    reg("export_aot", [this](const EditorCommandPayload&) {
        UpdateMouseCursor(true);
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        const std::filesystem::path outDir = assetDb_.ProjectRoot().empty()
            ? (config_.studioRootDir / "build_aot")
            : (assetDb_.ProjectRoot() / "build_aot");
        const realscript::text::AssetGuid entryGuid = ResolveBuildEntryGuid();
        lastAotReport_ = packager_.CookAndExportNativeAot(entryGuid, outDir, "AeroShippableApp");
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        UpdateMouseCursor(false);

        const std::string msg = lastAotReport_.succeeded
            ? ("[AOT Cook OK] reachable=" + std::to_string(lastAotReport_.reachableAssetCount) +
               ", prunedAssets=" + std::to_string(lastAotReport_.prunedDeadAssetCount) +
               ", prunedMIR=" + std::to_string(lastAotReport_.prunedMirFunctions) +
               " -> " + ToUtf8GenericStr(outDir))
            : (lastAotReport_.diagnostics.empty()
                ? std::string("[AOT Cook Failed]")
                : ("[AOT Cook Failed] " + lastAotReport_.diagnostics.front()));
        AppendConsoleLog(lastAotReport_.succeeded ? ConsoleSeverity::Info : ConsoleSeverity::Error, "AOT", msg);
        SyncStatusBarToUi();
        return lastAotReport_.succeeded;
    });

    reg("open_build_publish_modal", [this](const EditorCommandPayload&) {
        SyncBuildPublishStateToUi(true);
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostOpenBuildPublishModal");
            return true;
        }
        return false;
    });

    reg("close_build_publish_modal", [this](const EditorCommandPayload&) {
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostCloseBuildPublishModal");
            return true;
        }
        return false;
    });

    reg("execute_build_publish", [this](const EditorCommandPayload& payload) {
        std::string mode = payload.GetExtraString("mode", "player");
        for (char& ch : mode) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        std::string presetStr = payload.GetExtraString("preset", "release");
        for (char& ch : presetStr) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));

        AotExportPreset preset = AotExportPreset::ReleaseAot;
        if (presetStr == "debug") preset = AotExportPreset::Debug;
        else if (presetStr == "profile") preset = AotExportPreset::Profile;

        std::string outDirRaw = payload.GetExtraString("outDir");
        if (outDirRaw.empty()) outDirRaw = !payload.assetPath.empty() ? payload.assetPath : "build_export";

        std::string defaultExe = projectSettings_.projectName.empty() ? "AeroGame" : projectSettings_.projectName;
        for (char& ch : defaultExe) {
            if (!(std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '-')) ch = '_';
        }
        if (defaultExe.empty()) defaultExe = "AeroGame";
        std::string exeNameRaw = payload.GetExtraString("exeName", defaultExe + ".exe");
        std::string exeStem = ToUtf8GenericStr(U8Path(exeNameRaw).stem());
        if (exeStem.empty()) exeStem = defaultExe;

        const auto bc1Terrain = payload.GetExtraString("d3d11Bc1Terrain", "");
        const bool singleFile = payload.GetExtraBool("singleFile", false);
        const bool buildExe = payload.GetExtraBool("buildExe", false);

        const std::filesystem::path baseRoot = assetDb_.ProjectRoot().empty()
            ? config_.studioRootDir
            : assetDb_.ProjectRoot();
        std::filesystem::path outDirAbs = U8Path(outDirRaw);
        if (!outDirAbs.is_absolute()) {
            outDirAbs = (baseRoot / outDirAbs).lexically_normal();
        }

        UpdateMouseCursor(true);
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();

        const realscript::text::AssetGuid entryGuid = ResolveBuildEntryGuid();
        bool ok = false;
        std::string summaryText;

        if (mode == "aot") {
            lastAotReport_ = packager_.CookAndExportNativeAot(entryGuid, outDirAbs, exeStem, preset, bc1Terrain);
            ok = lastAotReport_.succeeded;
            lastBuildOutputDir_ = outDirAbs;
            lastBuiltExePath_.clear();

            if (ok && buildExe) {
                ShipBuildOptions shipOpts{};
                shipOpts.aeroStudioSourceDir = config_.studioRootDir;
                shipOpts.buildConfig = (preset == AotExportPreset::Debug) ? "Debug" : "Release";
                shipOpts.runSmokeAfterBuild = true;
                shipOpts.runWindowedSmoke = payload.GetExtraBool("runWindowedSmoke", false);
                shipOpts.smokeFrames = static_cast<int>(std::clamp<std::int64_t>(payload.GetExtraInt("smokeFrames", 2), 1, 600));
                const auto shipRep = ProjectAotPackager::BuildShippableExecutable(outDirAbs, shipOpts);
                ok = shipRep.buildSucceeded && shipRep.smokeRunSucceeded;
                lastBuiltExePath_ = shipRep.executablePath;
                if (ok) {
                    summaryText = "[Native AOT Built] " + std::to_string(lastAotReport_.reachableAssetCount) +
                                  " assets, " + std::to_string(lastAotReport_.prunedMirFunctions) +
                                  " MIR pruned -> " + ToUtf8GenericStr(lastBuiltExePath_.filename());
                } else {
                    summaryText = shipRep.error.empty() ? "[Native AOT CMake Build Failed]" : shipRep.error;
                }
            } else if (ok) {
                summaryText = "[Native AOT Cooked] " + std::to_string(lastAotReport_.reachableAssetCount) +
                              " reachable, " + std::to_string(lastAotReport_.prunedDeadAssetCount) +
                              " pruned, " + std::to_string(lastAotReport_.prunedMirFunctions) +
                              " MIR -> " + ToUtf8GenericStr(outDirAbs);
            } else {
                summaryText = lastAotReport_.diagnostics.empty()
                    ? std::string("[Native AOT Cook Failed]")
                    : lastAotReport_.diagnostics.front();
            }
        } else {
            PrebuiltPlayerExportOptions opts{};
            opts.stdlibDllPath = config_.stdlibDllPath;
            const std::string prebuiltPlayerRaw = payload.GetExtraString("prebuiltPlayerExe", "");
            if (!prebuiltPlayerRaw.empty()) {
                std::filesystem::path playerPath = U8Path(prebuiltPlayerRaw);
                if (!playerPath.is_absolute()) {
                    playerPath = (baseRoot / playerPath).lexically_normal();
                }
                opts.prebuiltPlayerExe = std::move(playerPath);
            }
            opts.executableName = exeStem;
            opts.d3d11Bc1Terrain = bc1Terrain;
            opts.singleFileExecutable = singleFile;
            opts.runSmokeAfterExport = payload.GetExtraBool("runSmokeAfterExport", true);
            opts.runWindowedSmoke = payload.GetExtraBool("runWindowedSmoke", false);
            const std::int64_t smokeFrames = payload.GetExtraInt("smokeFrames", 0);
            if (smokeFrames > 0) {
                opts.smokeFrames = static_cast<int>(std::min<std::int64_t>(smokeFrames, 600));
            }
            lastPlayerExportReport_ = packager_.ExportPrebuiltPlayerBundle(entryGuid, outDirAbs, opts);
            ok = lastPlayerExportReport_.succeeded;
            lastBuildOutputDir_ = outDirAbs;
            lastBuiltExePath_ = lastPlayerExportReport_.executablePath;
            if (ok) {
                summaryText = std::string(singleFile ? "[Single-File Bundle OK] " : "[Player Bundle OK] ") +
                              std::to_string(lastPlayerExportReport_.pakEntryCount) + " pak entries (" +
                              std::to_string(lastPlayerExportReport_.reachableAssetCount) + " assets) -> " +
                              ToUtf8GenericStr(lastBuiltExePath_.filename());
            } else {
                summaryText = lastPlayerExportReport_.diagnostics.empty()
                    ? std::string("[Player Bundle Export Failed]")
                    : lastPlayerExportReport_.diagnostics.front();
            }
        }

        if (wasWatching) assetDb_.StartBackgroundWatcher();
        UpdateMouseCursor(false);

        AppendConsoleLog(ok ? ConsoleSeverity::Info : ConsoleSeverity::Error, "BuildPublish", summaryText);
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            const std::string outDirStr = ToUtf8GenericStr(lastBuildOutputDir_);
            const std::string exePathStr = ToUtf8GenericStr(lastBuiltExePath_);
            (void)appHost_.InvokeScriptMethod(
                rootObj,
                "HostSetBuildPublishResult",
                {aero::UnifiedValue{ok},
                 aero::UnifiedValue{aero::StringValue{std::string_view{summaryText}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{outDirStr}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{exePathStr}}}});
        }
        SyncStatusBarToUi();
        return ok;
    });

    reg("open_build_output_dir", [this](const EditorCommandPayload& payload) {
        std::string reqDir = payload.GetExtraString("outDir", payload.assetPath);
        std::filesystem::path dirAbs = reqDir.empty() ? lastBuildOutputDir_ : U8Path(reqDir);
        if (!dirAbs.empty() && !dirAbs.is_absolute()) {
            const std::filesystem::path base = assetDb_.ProjectRoot().empty() ? config_.studioRootDir : assetDb_.ProjectRoot();
            dirAbs = (base / dirAbs).lexically_normal();
        }
        std::error_code ec;
        if (dirAbs.empty() || !std::filesystem::exists(dirAbs, ec)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "BuildPublish", "Build output directory does not exist yet.");
            return false;
        }
        if (config_.headless) {
            AppendConsoleLog(ConsoleSeverity::Info, "BuildPublish", "Verified build output folder (headless): " + ToUtf8GenericStr(dirAbs));
            return true;
        }
#ifdef _WIN32
        std::wstring cmdW = L"explorer.exe \"" + dirAbs.wstring() + L"\"";
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(nullptr, cmdW.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            return true;
        }
        return false;
#else
        return true;
#endif
    });

    reg("launch_built_game", [this](const EditorCommandPayload& payload) {
        std::string reqExe = payload.GetExtraString("exePath", payload.assetPath);
        std::filesystem::path exeAbs = reqExe.empty() ? lastBuiltExePath_ : U8Path(reqExe);
        if (!exeAbs.empty() && !exeAbs.is_absolute()) {
            const std::filesystem::path base = assetDb_.ProjectRoot().empty() ? config_.studioRootDir : assetDb_.ProjectRoot();
            exeAbs = (base / exeAbs).lexically_normal();
        }
        std::error_code ec;
        if (exeAbs.empty() || !std::filesystem::exists(exeAbs, ec) || !std::filesystem::is_regular_file(exeAbs, ec)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "BuildPublish", "Built executable not found: " + ToUtf8GenericStr(exeAbs));
            return false;
        }
        if (config_.headless) {
            AppendConsoleLog(ConsoleSeverity::Info, "BuildPublish", "Verified built executable (headless): " + ToUtf8GenericStr(exeAbs));
            return true;
        }
#ifdef _WIN32
        std::wstring cmdW = L"\"" + exeAbs.wstring() + L"\" --windowed";
        const std::wstring cwdW = exeAbs.parent_path().wstring();
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(
                nullptr,
                cmdW.data(),
                nullptr,
                nullptr,
                FALSE,
                0,
                nullptr,
                cwdW.empty() ? nullptr : cwdW.c_str(),
                &si,
                &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            AppendConsoleLog(ConsoleSeverity::Info, "BuildPublish", "Launched built game: " + ToUtf8GenericStr(exeAbs.filename()));
            return true;
        }
        return false;
#else
        return true;
#endif
    });

    // Cross-Panel Drag & Drop (EditorDragDropService)
    auto parsePayloadKind = [](std::string_view s) -> DragPayloadKind {
        if (s == "entity" || s == "Entity") return DragPayloadKind::Entity;
        if (s == "asset" || s == "Asset") return DragPayloadKind::Asset;
        if (s == "component" || s == "Component") return DragPayloadKind::Component;
        if (s == "dock_tab" || s == "DockTab") return DragPayloadKind::DockTab;
        if (s == "graph_node" || s == "GraphNode") return DragPayloadKind::GraphNode;
        if (s == "xaml_control" || s == "XamlControl") return DragPayloadKind::XamlControl;
        return DragPayloadKind::None;
    };
    auto parseTargetKind = [](std::string_view s) -> DragDropTargetKind {
        if (s == "outliner_entity" || s == "OutlinerEntity") return DragDropTargetKind::OutlinerEntity;
        if (s == "outliner_root" || s == "OutlinerRoot") return DragDropTargetKind::OutlinerRoot;
        if (s == "viewport" || s == "Viewport") return DragDropTargetKind::Viewport;
        if (s == "inspector" || s == "Inspector") return DragDropTargetKind::Inspector;
        if (s == "content_folder" || s == "ContentDrawerFolder") return DragDropTargetKind::ContentDrawerFolder;
        if (s == "dock_zone" || s == "DockZone") return DragDropTargetKind::DockZone;
        if (s == "graph_canvas" || s == "GraphCanvas") return DragDropTargetKind::GraphCanvas;
        if (s == "xaml_canvas" || s == "XamlCanvas") return DragDropTargetKind::XamlCanvas;
        if (s == "SequencerTimeline") return DragDropTargetKind::SequencerTimeline;
        return DragDropTargetKind::Unknown;
    };
    auto pushDragFeedback = [this](bool allowed, const std::string& reason) {
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetDragDropFeedback",
                {aero::UnifiedValue{allowed},
                 aero::UnifiedValue{aero::StringValue{std::string_view{reason}}}});
        }
    };

    reg("dnd_begin", [this, parsePayloadKind, pushDragFeedback](const EditorCommandPayload& payload) {
        DragPayload dp{};
        dp.kind = parsePayloadKind(payload.GetExtraString("kind"));
        if (dp.kind == DragPayloadKind::None) {
            if (!payload.entityIds.empty() || payload.entityId != 0u) dp.kind = DragPayloadKind::Entity;
            else if (!payload.assetPath.empty()) dp.kind = DragPayloadKind::Asset;
        }
        dp.sourcePane = payload.GetExtraString("sourcePane");
        if (!payload.entityIds.empty()) {
            dp.entityIds = payload.entityIds;
        } else if (payload.entityId != 0u) {
            dp.entityIds.push_back(payload.entityId);
        }
        std::string hashSliceFromPath;
        if (!payload.assetPath.empty()) {
            std::string rawAssetStr = payload.assetPath;
            const std::size_t hashPos = rawAssetStr.find('#');
            if (hashPos != std::string::npos) {
                hashSliceFromPath = rawAssetStr.substr(hashPos + 1u);
                rawAssetStr = rawAssetStr.substr(0u, hashPos);
            }
            const std::filesystem::path rawP(rawAssetStr);
            if (rawP.is_absolute()) {
                dp.assetPaths.push_back(ToUtf8GenericStr(rawP));
            } else if (!rawAssetStr.empty()) {
                dp.assetPaths.push_back(realscript::text::AssetGuid::normalizeAssetPath(rawAssetStr));
            }
            if (!rawAssetStr.empty()) {
                if (const auto* rec = assetDb_.FindByRelativePath(rawAssetStr)) {
                    dp.assetGuids.push_back(rec->guid.toString());
                }
            }
        }
        const std::string extraPaths = payload.GetExtraString("assetPaths");
        if (!extraPaths.empty()) {
            std::size_t pos = 0;
            while (pos < extraPaths.size()) {
                const std::size_t sep = extraPaths.find('|', pos);
                const std::string item = extraPaths.substr(pos, sep == std::string::npos ? std::string::npos : sep - pos);
                if (!item.empty()) {
                    const std::string norm = realscript::text::AssetGuid::normalizeAssetPath(item);
                    if (std::find(dp.assetPaths.begin(), dp.assetPaths.end(), norm) == dp.assetPaths.end()) {
                        dp.assetPaths.push_back(norm);
                        if (const auto* rec = assetDb_.FindByRelativePath(norm)) {
                            dp.assetGuids.push_back(rec->guid.toString());
                        }
                    }
                }
                if (sep == std::string::npos) break;
                pos = sep + 1u;
            }
        }
        dp.assetKind = EditorDragDropService::NormalizeAssetKind(payload.GetExtraString("assetKind"));
        if (dp.assetKind.empty() && !hashSliceFromPath.empty()) {
            dp.assetKind = "SpriteSlice";
        }
        if (dp.assetKind.empty() && !dp.assetPaths.empty()) {
            if (const auto* rec = assetDb_.FindByRelativePath(dp.assetPaths.front())) {
                switch (rec->kind) {
                    case AssetKind::Scene: {
                        std::string lowRel = rec->relativePath;
                        for (char& ch : lowRel) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                        dp.assetKind = (lowRel.find("prefab") != std::string::npos) ? "Prefab" : "Scene";
                        break;
                    }
                    case AssetKind::MeshGltf: dp.assetKind = "Gltf"; break;
                    case AssetKind::Material: dp.assetKind = "Material"; break;
                    case AssetKind::TileSet: dp.assetKind = "TileSet"; break;
                    case AssetKind::RealScript: dp.assetKind = "Script"; break;
                    case AssetKind::Texture: dp.assetKind = "Texture"; break;
                    case AssetKind::Audio: dp.assetKind = "Audio"; break;
                    case AssetKind::Sequencer: dp.assetKind = "Sequencer"; break;
                    case AssetKind::Motion: dp.assetKind = "Motion"; break;
                    case AssetKind::Xaml: dp.assetKind = "XAML"; break;
                    default: break;
                }
            } else {
                std::string ext = ToUtf8GenericStr(U8Path(dp.assetPaths.front()).extension());
                for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                if (ext == ".svg" || ext == ".riv" || ext == ".amob") {
                    dp.assetKind = "Motion";
                } else if (ext == ".xaml") {
                    dp.assetKind = "XAML";
                } else if (ext == ".glb" || ext == ".gltf") {
                    dp.assetKind = "Gltf";
                } else if (ext == ".wav" || ext == ".ogg") {
                    dp.assetKind = "Audio";
                } else if (ext == ".aseq") {
                    dp.assetKind = "Sequencer";
                }
            }
        }
        dp.identifier = payload.GetExtraString("sliceName");
        if (dp.identifier.empty()) dp.identifier = payload.componentName;
        if (dp.identifier.empty()) dp.identifier = payload.GetExtraString("identifier");
        if (dp.identifier.empty()) dp.identifier = hashSliceFromPath;
        if (dp.identifier.empty()) dp.identifier = payload.textPayload;
        if (dp.identifier.empty()) dp.identifier = payload.graphNodeKind;
        dp.label = !payload.textPayload.empty() ? payload.textPayload : dp.identifier;
        const bool ok = dragDrop_.BeginDrag(std::move(dp));
        pushDragFeedback(false, ok ? std::string() : std::string("Invalid drag payload"));
        return ok;
    });

    reg("dnd_update", [this, parseTargetKind, pushDragFeedback](const EditorCommandPayload& payload) {
        if (payload.GetExtraBool("hasPointer", false) || payload.pointerX != 0.0f || payload.pointerY != 0.0f) {
            lastDragNormX_ = std::clamp(payload.pointerX, 0.0f, 1.0f);
            lastDragNormY_ = std::clamp(payload.pointerY, 0.0f, 1.0f);
        }
        const DragDropTargetKind targetKind = parseTargetKind(payload.GetExtraString("targetKind"));
        const std::string targetPane = payload.GetExtraString("targetPane");
        const std::uint64_t targetEnt = payload.entityId != 0u ? payload.entityId : payload.parentEntityId;
        std::string targetPath = payload.propPath;
        if (targetPath.empty()) targetPath = payload.assetPath;
        if (targetPath.empty()) targetPath = payload.textPayload;
        const bool allowed = dragDrop_.UpdateTarget(targetKind, targetPane, targetEnt, std::move(targetPath));
        pushDragFeedback(allowed, dragDrop_.State().rejectReason);
        return allowed;
    });

    reg("dnd_cancel", [this, pushDragFeedback](const EditorCommandPayload&) {
        const bool wasEntityDrag = dragDrop_.State().payload.kind == DragPayloadKind::Entity;
        dragDrop_.CancelDrag();
        pushDragFeedback(false, "");
        if (wasEntityDrag) {
            SyncOutlinerToUi();
        }
        return true;
    });

    reg("dnd_commit", [this, parseTargetKind, pushDragFeedback](const EditorCommandPayload& payload) {
        const std::string tkStr = payload.GetExtraString("targetKind");
        if (!tkStr.empty() && dragDrop_.IsActive()) {
            if (payload.GetExtraBool("hasPointer", false) || payload.pointerX != 0.0f || payload.pointerY != 0.0f) {
                lastDragNormX_ = std::clamp(payload.pointerX, 0.0f, 1.0f);
                lastDragNormY_ = std::clamp(payload.pointerY, 0.0f, 1.0f);
            }
            const DragDropTargetKind tk = parseTargetKind(tkStr);
            const std::string tp = payload.GetExtraString("targetPane");
            const std::uint64_t te = payload.entityId != 0u ? payload.entityId : payload.parentEntityId;
            std::string tpath = payload.propPath;
            if (tpath.empty()) tpath = payload.assetPath;
            if (tpath.empty()) tpath = payload.textPayload;
            (void)dragDrop_.UpdateTarget(tk, tp, te, std::move(tpath));
        }

        DragPayload committed{};
        DragSessionState finalState{};
        if (!dragDrop_.CommitDrop(&committed, &finalState)) {
            const std::string reason = dragDrop_.State().rejectReason;
            dragDrop_.CancelDrag();
            pushDragFeedback(false, "");
            if (!reason.empty()) {
                AppendConsoleLog(ConsoleSeverity::Warn, "DragDrop", reason);
            }
            return false;
        }
        pushDragFeedback(false, "");
        if (finalState.targetKind == DragDropTargetKind::SequencerTimeline) {
            if (committed.kind != DragPayloadKind::Entity || committed.entityIds.size() != 1u) return false;
            EditorCommandPayload choose{};
            choose.entityId = committed.entityIds.front();
            return ExecuteCommand("seq_choose_track_for_entity", choose);
        }

        bool ok = false;
        const float dropNormX = (payload.GetExtraBool("hasPointer", false) || payload.pointerX != 0.0f || payload.pointerY != 0.0f)
            ? std::clamp(payload.pointerX, 0.0f, 1.0f)
            : lastDragNormX_;
        const float dropNormY = (payload.GetExtraBool("hasPointer", false) || payload.pointerX != 0.0f || payload.pointerY != 0.0f)
            ? std::clamp(payload.pointerY, 0.0f, 1.0f)
            : lastDragNormY_;

        auto formatVec3Csv = [](const StudioVec3& v) {
            char buf[96]{};
            std::snprintf(buf, sizeof(buf), "%.3f,%.3f,%.3f", v.x, v.y, v.z);
            return std::string(buf);
        };

        auto applyTargetPropMutation = [this](std::uint64_t nodeId,
                                              std::string_view fullPath,
                                              std::string_view val,
                                              std::string_view mergeKey) -> bool {
            if (nodeId == 0u || fullPath.empty()) return false;
            const std::size_t slash = fullPath.find('/');
            const std::string cardId = (slash == std::string::npos) ? "Transform" : std::string(fullPath.substr(0u, slash));
            const std::string propName = (slash == std::string::npos) ? std::string(fullPath) : std::string(fullPath.substr(slash + 1u));
            if (schemaDoc_.FindTreeNode(nodeId) == nullptr) return false;
            (void)schemaDoc_.AddComponentCard(nodeId, cardId);
            return schemaDoc_.ApplyPropertyMutation(nodeId, cardId, propName, val, mergeKey);
        };

        auto nodeHasCard = [this](std::uint64_t nodeId, std::string_view cardId) -> bool {
            const auto* tn = schemaDoc_.FindTreeNode(nodeId);
            if (!tn) return false;
            return std::find(tn->attachedCardIds.begin(), tn->attachedCardIds.end(), cardId) != tn->attachedCardIds.end();
        };

        const bool is2DMode = cameraOrtho2D_ || projectSettings_.defaultRenderMode == "2D";

        auto spawnAssetEntity = [&](const std::string& rawAssetPath,
                                    const std::string& assetKindRaw,
                                    std::uint64_t parentId,
                                    const StudioVec3& worldPos) -> bool {
            std::string assetPath = rawAssetPath;
            std::string sliceFromHash;
            if (const std::size_t hp = assetPath.find('#'); hp != std::string::npos) {
                sliceFromHash = assetPath.substr(hp + 1u);
                assetPath = assetPath.substr(0u, hp);
            }
            std::string normKind = EditorDragDropService::NormalizeAssetKind(assetKindRaw);
            if (normKind.empty() && !sliceFromHash.empty()) normKind = "SpriteSlice";
            const AssetRecord* rec = assetPath.empty() ? nullptr : assetDb_.FindByRelativePath(assetPath);
            std::string scriptType;
            std::string sliceName;
            if (normKind == "SpriteSlice") {
                sliceName = payload.GetExtraString("sliceName");
                if (sliceName.empty()) sliceName = committed.identifier;
                if (sliceName.empty()) sliceName = sliceFromHash;
                if (sliceName.empty()) sliceName = committed.label;
                if (sliceName.empty()) return false;
            } else if (normKind == "Prefab" || normKind == "Scene") {
                if (!rec || rec->kind != AssetKind::Scene) return false;
            } else if (normKind == "Script") {
                scriptType = ResolveScriptTypeForAssetPath(assetPath);
                if (scriptType.empty()) return false;
            } else if (normKind != "Gltf" && normKind != "Texture" && normKind != "Sprite" &&
                       normKind != "Motion" && normKind != "XAML" && normKind != "Audio" &&
                       normKind != "Sequencer") {
                return false;
            }

            std::string stem = (normKind == "SpriteSlice" && !sliceName.empty())
                ? sliceName
                : ToUtf8GenericStr(U8Path(assetPath).stem());
            if (stem.empty()) stem = "Node";
            const std::string name = stem + "_" + std::to_string(schemaDoc_.NodeCount() + 1u);

            const std::string beforeText = schemaDoc_.SerializeToText();
            EditorTransactionBus tempTx;
            bridge::SchemaDocumentModel working(tempTx, schemaRegistry_);
            if (!working.ParseFromText(beforeText, nullptr)) return false;

            const std::uint64_t newId = working.CreateNode(name, parentId);
            if (newId == 0u) return false;
            (void)working.SetPropertyDirectWithoutUndo(newId, "Transform", "Position", formatVec3Csv(worldPos));

            if (normKind == "Prefab" || normKind == "Scene") {
                bool isPrefabAsset = (normKind == "Prefab");
                if (!isPrefabAsset && rec) {
                    std::string lowRel = rec->relativePath;
                    for (char& ch : lowRel) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                    isPrefabAsset = (lowRel.find("prefab") != std::string::npos);
                }
                if (rec) {
                    EditorTransactionBus pfTx;
                    bridge::SchemaDocumentModel pfDoc(pfTx, schemaRegistry_);
                    if (pfDoc.LoadFromFile(rec->absolutePath, nullptr) && !pfDoc.Nodes().empty()) {
                        const auto& pfRoot = pfDoc.Nodes().front();
                        for (auto& nr : working.NodesMutable()) {
                            if (nr.meta.nodeId != newId) continue;
                            for (const auto& cid : pfRoot.cardOrder) {
                                if (std::find(nr.cardOrder.begin(), nr.cardOrder.end(), cid) == nr.cardOrder.end()) {
                                    nr.cardOrder.push_back(cid);
                                }
                                if (const auto scIt = pfRoot.scriptCardEnabled.find(cid); scIt != pfRoot.scriptCardEnabled.end()) {
                                    nr.scriptCardEnabled[cid] = scIt->second;
                                }
                                if (const auto cit = pfRoot.cardProps.find(cid); cit != pfRoot.cardProps.end()) {
                                    for (const auto& [pk, pv] : cit->second) {
                                        if (cid == "Transform" && pk == "Position") continue;
                                        nr.cardProps[cid][pk] = pv;
                                    }
                                }
                            }
                            nr.meta.attachedCardIds = nr.cardOrder;
                            break;
                        }
                    }
                    for (auto& nr : working.NodesMutable()) {
                        if (nr.meta.nodeId != newId) continue;
                        nr.meta.isPrefabInstance = true;
                        nr.meta.prefabPath = rec->relativePath;
                        nr.meta.prefabGuid = rec->guid;
                        break;
                    }
                }
                (void)working.AddComponentCard(newId, "PrefabInstance");
                if (rec) {
                    (void)working.SetPropertyDirectWithoutUndo(newId, "PrefabInstance", "PrefabPath", rec->relativePath);
                }
                for (auto& nr : working.NodesMutable()) {
                    if (nr.meta.nodeId == newId) {
                        nr.prefabOverriddenKeys.clear();
                        break;
                    }
                }
            } else if (normKind == "SpriteSlice") {
                const std::string texRel = rec ? rec->relativePath : assetPath;
                float sizeW = 1.0f;
                float sizeH = 1.0f;
                bool pixelSnap = true;
                if (!texRel.empty()) {
                    std::filesystem::path impPath;
                    if (rec) {
                        impPath = rec->absolutePath;
                    } else if (!assetDb_.ProjectRoot().empty()) {
                        impPath = assetDb_.ProjectRoot() / U8Path(texRel);
                    }
                    if (!impPath.empty()) {
                        impPath += ".import";
                        TextureImportSettings imp{};
                        if (SpriteSheetSlicer::LoadTextureImportSidecar(impPath, imp, nullptr)) {
                            const float ppu = (imp.pixelsPerUnit > 0.0f && std::isfinite(imp.pixelsPerUnit))
                                ? imp.pixelsPerUnit : 100.0f;
                            pixelSnap = (imp.filter == "nearest" || imp.filter == "Nearest");
                            for (const auto& sl : imp.slices) {
                                if (sl.name == sliceName && sl.pxW > 0 && sl.pxH > 0) {
                                    sizeW = static_cast<float>(sl.pxW) / ppu;
                                    sizeH = static_cast<float>(sl.pxH) / ppu;
                                    break;
                                }
                            }
                        }
                    }
                }
                char szBuf[64]{};
                std::snprintf(szBuf, sizeof(szBuf), "%.4f,%.4f", sizeW, sizeH);
                (void)working.AddComponentCard(newId, "Sprite2D");
                if (!texRel.empty()) {
                    (void)working.SetPropertyDirectWithoutUndo(newId, "Sprite2D", "TexturePath", texRel);
                }
                (void)working.SetPropertyDirectWithoutUndo(newId, "Sprite2D", "SliceName", sliceName);
                (void)working.SetPropertyDirectWithoutUndo(newId, "Sprite2D", "Size", szBuf);
                (void)working.SetPropertyDirectWithoutUndo(newId, "Sprite2D", "PixelSnap", pixelSnap ? "true" : "false");
            } else if (normKind == "Gltf") {
                const std::string meshRel = rec ? rec->relativePath : assetPath;
                (void)working.AddComponentCard(newId, "MeshRenderer3D");
                (void)working.SetPropertyDirectWithoutUndo(newId, "MeshRenderer3D", "Primitive", "ExternalGltf");
                (void)working.SetPropertyDirectWithoutUndo(newId, "MeshRenderer3D", "MeshPath", meshRel);
                std::filesystem::path absGltf = rec ? rec->absolutePath : std::filesystem::path{};
                if (absGltf.empty() && !meshRel.empty() && !assetDb_.ProjectRoot().empty()) {
                    absGltf = assetDb_.ProjectRoot() / U8Path(meshRel);
                }
                if (!absGltf.empty()) {
                    bridge::GltfPreviewDocument gDoc{};
                    if (bridge::GltfPreviewDocument::LoadFromFile(absGltf, gDoc, nullptr) && !gDoc.animNames.empty()) {
                        (void)working.AddComponentCard(newId, "Animator3D");
                        (void)working.SetPropertyDirectWithoutUndo(newId, "Animator3D", "ClipName", gDoc.animNames.front());
                        (void)working.SetPropertyDirectWithoutUndo(newId, "Animator3D", "Playing", "true");
                        (void)working.SetPropertyDirectWithoutUndo(newId, "Animator3D", "Loop", "true");
                    }
                }
            } else if (normKind == "XAML") {
                const std::string xamlRel = rec ? rec->relativePath : assetPath;
                (void)working.AddComponentCard(newId, "UiDocumentMount");
                (void)working.SetPropertyDirectWithoutUndo(newId, "UiDocumentMount", "XamlPath", xamlRel);
                (void)working.SetPropertyDirectWithoutUndo(newId, "UiDocumentMount", "WorldSpace", is2DMode ? "false" : "true");
                (void)working.SetPropertyDirectWithoutUndo(newId, "UiDocumentMount", "DepthOcclude", "true");
                (void)working.SetPropertyDirectWithoutUndo(newId, "UiDocumentMount", "Interactable", "true");
            } else if (normKind == "Audio") {
                const std::string clipRel = rec ? rec->relativePath : assetPath;
                (void)working.AddComponentCard(newId, "AudioSource");
                (void)working.SetPropertyDirectWithoutUndo(newId, "AudioSource", "ClipPath", clipRel);
                (void)working.SetPropertyDirectWithoutUndo(newId, "AudioSource", "Spatial3D", is2DMode ? "false" : "true");
                (void)working.SetPropertyDirectWithoutUndo(newId, "AudioSource", "PlayOnStart", "true");
            } else if (normKind == "Sequencer") {
                const std::string seqRel = rec ? rec->relativePath : assetPath;
                (void)working.AddComponentCard(newId, "SequencerPlayer");
                (void)working.SetPropertyDirectWithoutUndo(newId, "SequencerPlayer", "ClipPath", seqRel);
                (void)working.SetPropertyDirectWithoutUndo(newId, "SequencerPlayer", "PlayOnStart", "true");
                (void)working.SetPropertyDirectWithoutUndo(newId, "SequencerPlayer", "Loop", "true");
            } else if (normKind == "Texture" || normKind == "Sprite") {
                (void)working.AddComponentCard(newId, "Sprite2D");
                (void)working.SetPropertyDirectWithoutUndo(
                    newId, "Sprite2D", "TexturePath", rec ? rec->relativePath : assetPath);
            } else if (normKind == "Motion") {
                const std::string mRel = rec ? rec->relativePath : assetPath;
                std::string mLow = mRel;
                for (char& ch : mLow) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                if (mLow.size() >= 7u && mLow.substr(mLow.size() - 7u) == ".anim2d") {
                    (void)working.AddComponentCard(newId, "Sprite2D");
                    (void)working.AddComponentCard(newId, "Animator2D");
                    (void)working.SetPropertyDirectWithoutUndo(newId, "Animator2D", "ControllerPath", mRel);
                    (void)working.SetPropertyDirectWithoutUndo(newId, "Animator2D", "AutoPlay", "true");

                    // Inspect .anim2d for progressive L1 (pure loop) vs L3 (scripted Actor Blueprint) instantiation
                    std::filesystem::path absA2 = U8Path(mRel);
                    if (!absA2.is_absolute() && !assetDb_.ProjectRoot().empty()) {
                        absA2 = (assetDb_.ProjectRoot() / absA2).lexically_normal();
                    }
                    aero_engine::anim2d::Anim2DControllerAsset dropA2{};
                    std::string boundScriptRel;
                    bool hasAsset = aero_engine::anim2d::Anim2DControllerAsset::LoadFromFile(absA2, dropA2, nullptr);
                    if (hasAsset) {
                        if (!dropA2.defaultState.empty()) {
                            (void)working.SetPropertyDirectWithoutUndo(newId, "Animator2D", "InitialState", dropA2.defaultState);
                        }
                        char ppuBuf[32]{};
                        std::snprintf(ppuBuf, sizeof(ppuBuf), "%.4f", std::max(1.0f, dropA2.pixelsPerUnit));
                        (void)working.SetPropertyDirectWithoutUndo(newId, "Animator2D", "PixelsPerUnit", ppuBuf);
                        boundScriptRel = dropA2.controllerScript;
                        if (!dropA2.clips.empty()) {
                            std::uint32_t ci = dropA2.FindClipIndex(dropA2.defaultState);
                            if (ci >= dropA2.clips.size()) ci = 0u;
                            aero_engine::anim2d::Anim2DEvaluatedPose p0{};
                            if (aero_engine::anim2d::Anim2DRuntime::EvaluateClipPose(dropA2, ci, 0.0f, 0, dropA2.clips[ci].name, p0) &&
                                !p0.visuals.empty()) {
                                const auto& v0 = p0.visuals.front();
                                const auto putSprite = [&](std::string_view prop, std::string_view value) {
                                    (void)working.SetPropertyDirectWithoutUndo(newId, "Sprite2D", prop, value);
                                };
                                if (!v0.normalMapPath.empty()) putSprite("NormalMapPath", v0.normalMapPath);
                                if (!v0.emissiveMapPath.empty()) putSprite("EmissiveMapPath", v0.emissiveMapPath);
                                putSprite("FlipX", v0.flipX ? "true" : "false");
                                putSprite("FlipY", v0.flipY ? "true" : "false");
                                putSprite("YSort", dropA2.ySortDefault ? "true" : "false");
                                char pivot[80]{};
                                std::snprintf(pivot, sizeof(pivot), "%.5f,%.5f", v0.pivotX, v0.pivotY);
                                putSprite("Pivot", pivot);
                                if (!v0.baseColorPath.empty()) {
                                    (void)working.SetPropertyDirectWithoutUndo(newId, "Sprite2D", "TexturePath", v0.baseColorPath);
                                }
                                if (!v0.sliceName.empty()) {
                                    (void)working.SetPropertyDirectWithoutUndo(newId, "Sprite2D", "SliceName", v0.sliceName);
                                }
                                if (v0.worldWidth > 1e-4f && v0.worldHeight > 1e-4f) {
                                    char szBuf[64]{};
                                    std::snprintf(szBuf, sizeof(szBuf), "%.4f,%.4f", v0.worldWidth, v0.worldHeight);
                                    (void)working.SetPropertyDirectWithoutUndo(newId, "Sprite2D", "Size", szBuf);
                                }
                            }
                        }
                    }

                    // An asset script may drive a passive prop or resource. A script alone
                    // is not a reason to give the placed object a moving character body.
                    // Preserve existing character blueprint behavior for authored body boxes.
                    const std::string pairedScriptType = boundScriptRel.empty()
                        ? std::string{} : ResolveScriptTypeForAssetPath(boundScriptRel);
                    if (!pairedScriptType.empty()) {
                        if (dropA2.hasBodyBox) {
                            (void)working.AddComponentCard(newId, "CharacterBody2D");
                            (void)working.AddComponentCard(newId, "Collision2D");
                            char size[80]{}, offset[80]{};
                            std::snprintf(size, sizeof(size), "%.5f,%.5f", dropA2.bodyHalfW, dropA2.bodyHalfH);
                            std::snprintf(offset, sizeof(offset), "%.5f,%.5f", dropA2.bodyOffsetX, dropA2.bodyOffsetY);
                            (void)working.SetPropertyDirectWithoutUndo(newId, "Collision2D", "HalfExtents", size);
                            (void)working.SetPropertyDirectWithoutUndo(newId, "Collision2D", "Offset", offset);
                        }
                        for (auto& nr : working.NodesMutable()) {
                            if (nr.meta.nodeId == newId) {
                                nr.cardOrder.push_back(pairedScriptType);
                                nr.meta.attachedCardIds = nr.cardOrder;
                                nr.scriptCardEnabled[pairedScriptType] = true;
                                break;
                            }
                        }
                    }
                } else {
                    (void)working.AddComponentCard(newId, "MotionScene");
                    (void)working.SetPropertyDirectWithoutUndo(newId, "MotionScene", "Source", mRel);
                }
            } else if (normKind == "Script") {
                for (auto& nr : working.NodesMutable()) {
                    if (nr.meta.nodeId == newId) {
                        nr.cardOrder.push_back(scriptType);
                        nr.meta.attachedCardIds = nr.cardOrder;
                        nr.scriptCardEnabled[scriptType] = true;
                        break;
                    }
                }
            }

            const std::string afterText = working.SerializeToText();
            if (!transactionBus_.Commit(std::make_unique<LambdaTextPatchCommand>(
                    "Spawn " + name,
                    beforeText,
                    afterText,
                    [this](const std::string& txt) {
                        (void)schemaDoc_.ParseFromText(txt, nullptr);
                        if (externalRuntimeBridge_ && externalRuntimeBridge_->IsConnected() && !ActiveRuntimeBridge().IsRunning()) {
                            (void)externalRuntimeBridge_->SyncLoadScene(txt, true);
                        }
                    }))) {
                return false;
            }

            transactionBus_.BreakCoalesceChain();
            selectedEntityId_ = newId;
            selectedEntityIds_ = {newId};
            SyncUndoHistoryToUi();
            return true;
        };

        if (committed.kind == DragPayloadKind::Entity) {
            if (finalState.targetKind == DragDropTargetKind::OutlinerRoot ||
                finalState.targetKind == DragDropTargetKind::OutlinerEntity) {
                const std::string dropZone = payload.GetExtraString("dropZone", "inside");
                const std::uint64_t newParent = payload.extras.count("newParentId")
                    ? static_cast<std::uint64_t>(std::max<std::int64_t>(0, payload.GetExtraInt("newParentId", 0)))
                    : ((finalState.targetKind == DragDropTargetKind::OutlinerEntity) ? finalState.targetEntityId : 0u);
                const std::uint64_t insertBeforeId = static_cast<std::uint64_t>(std::max<std::int64_t>(0, payload.GetExtraInt("insertBeforeId", 0)));
                const std::uint64_t insertAfterId = static_cast<std::uint64_t>(std::max<std::int64_t>(0, payload.GetExtraInt("insertAfterId", 0)));
                const bool hasSiblingOrder = (dropZone == "above" || dropZone == "below") &&
                                             (insertBeforeId != 0u || insertAfterId != 0u);
                for (const auto eid : committed.entityIds) {
                    if (hasSiblingOrder) {
                        if (schemaDoc_.MoveNode(eid, newParent, insertBeforeId, insertAfterId)) {
                            ok = true;
                        }
                    } else if (schemaDoc_.ReparentNode(eid, newParent)) {
                        ok = true;
                    }
                }
                if (ok && hasSiblingOrder && !committed.entityIds.empty() && newParent != 0u &&
                    NodeHasCardId(schemaDoc_.FindTreeNode(newParent), "TilemapGrid")) {
                    // Keep TilemapLayer SortingOrder aligned with dragged sibling order under TilemapGrid
                    const auto siblings = CollectGridTilemapLayerIds(schemaDoc_, newParent);
                    const std::uint64_t movedId = committed.entityIds.front();
                    if (NodeHasCardId(schemaDoc_.FindTreeNode(movedId), "TilemapLayer") && siblings.size() > 1u) {
                        for (std::size_t si = 0u; si < siblings.size(); ++si) {
                            if (siblings[si] != movedId) continue;
                            const int prevSort = (si > 0u)
                                ? std::atoi(schemaDoc_.GetPropertyValue(siblings[si - 1u], "TilemapLayer", "SortingOrder").c_str())
                                : 0;
                            const int nextSort = (si + 1u < siblings.size())
                                ? std::atoi(schemaDoc_.GetPropertyValue(siblings[si + 1u], "TilemapLayer", "SortingOrder").c_str())
                                : 0;
                            int targetSort = std::atoi(schemaDoc_.GetPropertyValue(movedId, "TilemapLayer", "SortingOrder").c_str());
                            if (si == 0u && targetSort >= nextSort) {
                                targetSort = nextSort - 1;
                            } else if (si + 1u == siblings.size() && targetSort <= prevSort) {
                                targetSort = prevSort + 1;
                            } else if (si > 0u && si + 1u < siblings.size()) {
                                if (prevSort < nextSort - 1) {
                                    targetSort = (prevSort + nextSort) / 2;
                                } else {
                                    targetSort = prevSort + 1;
                                }
                            }
                            (void)schemaDoc_.ApplyPropertyMutation(
                                movedId, "TilemapLayer", "SortingOrder", std::to_string(targetSort), "reorder_layer_sort");
                            break;
                        }
                    }
                }
                if (ok) {
                    transactionBus_.BreakCoalesceChain();
                    SyncOutlinerToUi();
                    SyncInspectorToUi();
                    SyncSceneViewportOverlaysToUi();
                    RenderSceneViewportAndPublishTexture();
                    SyncStatusBarToUi();
                }
            } else if (finalState.targetKind == DragDropTargetKind::Inspector) {
                const std::uint64_t draggedId = committed.entityIds.front();
                ok = applyTargetPropMutation(
                    selectedEntityId_, finalState.targetPath, std::to_string(draggedId), "dnd_entity_ref");
                if (ok) {
                    transactionBus_.BreakCoalesceChain();
                    SyncOutlinerToUi();
                    SyncInspectorToUi();
                    SyncStatusBarToUi();
                }
            } else if (finalState.targetKind == DragDropTargetKind::ContentDrawerFolder &&
                       !committed.entityIds.empty()) {
                const std::uint64_t srcEntId = committed.entityIds.front();
                if (const auto* tn = schemaDoc_.FindTreeNode(srcEntId)) {
                    selectedEntityId_ = srcEntId;
                    selectedEntityIds_ = {srcEntId};
                    std::string folder = finalState.targetPath;
                    for (char& ch : folder) if (ch == '\\') ch = '/';
                    while (!folder.empty() && folder.front() == '/') folder.erase(folder.begin());
                    while (!folder.empty() && folder.back() == '/') folder.pop_back();
                    const bool isRoot = (folder.empty() || folder == "." || folder == "Assets" || folder == "assets");
                    std::string safeName = tn->name;
                    for (char& c : safeName) {
                        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-') c = '_';
                    }
                    if (safeName.empty()) safeName = "EntityPrefab";
                    const std::string prefabRel = (isRoot ? std::string{} : (folder + "/")) + safeName + ".ascene";
                    ok = ExtractSelectedToPrefab(prefabRel);
                }
            }
        } else if (committed.kind == DragPayloadKind::Asset &&
                   (!committed.assetPaths.empty() ||
                    EditorDragDropService::NormalizeAssetKind(committed.assetKind) == "SpriteSlice")) {
            const std::string firstPath = committed.assetPaths.empty() ? std::string{} : committed.assetPaths.front();
            std::string normKind = EditorDragDropService::NormalizeAssetKind(committed.assetKind);
            if (normKind.empty() && firstPath.find('#') != std::string::npos) {
                normKind = "SpriteSlice";
            }
            StudioVec3 dropWorldPos{};
            if (is2DMode) {
                float wx2d = cameraTarget_.x;
                float wy2d = cameraTarget_.y;
                (void)ViewportNormToWorld2D(dropNormX, dropNormY, wx2d, wy2d);
                dropWorldPos = StudioVec3{wx2d, wy2d, 0.0f};
            } else {
                auto parseVec3Drop = [](std::string_view sv, float dx, float dy, float dz) -> StudioVec3 {
                    float vals[3]{dx, dy, dz};
                    std::size_t idx = 0u, pos = 0u;
                    while (pos <= sv.size() && idx < 3u) {
                        const std::size_t cm = sv.find(',', pos);
                        const std::string tok(cm == std::string_view::npos ? sv.substr(pos) : sv.substr(pos, cm - pos));
                        char* endp = nullptr;
                        const float f = std::strtof(tok.c_str(), &endp);
                        if (endp != tok.c_str() && std::isfinite(f)) vals[idx] = f;
                        ++idx;
                        if (cm == std::string_view::npos) break;
                        pos = cm + 1u;
                    }
                    return StudioVec3{vals[0], vals[1], vals[2]};
                };

                float fx = cameraTarget_.x - cameraPos_.x;
                float fy = cameraTarget_.y - cameraPos_.y;
                float fz = cameraTarget_.z - cameraPos_.z;
                const float fl = std::sqrt(fx * fx + fy * fy + fz * fz);
                if (fl > 1e-4f) { fx /= fl; fy /= fl; fz /= fl; }
                else { fx = 0.0f; fy = -0.3f; fz = -0.9539f; }

                const float upRefX = 0.0f;
                const float upRefY = (std::fabs(fy) > 0.97f) ? 0.0f : 1.0f;
                const float upRefZ = (std::fabs(fy) > 0.97f) ? -1.0f : 0.0f;
                float rx = fy * upRefZ - fz * upRefY;
                float ry = fz * upRefX - fx * upRefZ;
                float rz = fx * upRefY - fy * upRefX;
                const float rl = std::sqrt(rx * rx + ry * ry + rz * rz);
                if (rl > 1e-4f) { rx /= rl; ry /= rl; rz /= rl; }
                else { rx = 1.0f; ry = 0.0f; rz = 0.0f; }

                const float ux = ry * fz - rz * fy;
                const float uy = rz * fx - rx * fz;
                const float uz = rx * fy - ry * fx;

                const float aspect = (sceneViewportW_ > 0u && sceneViewportH_ > 0u)
                    ? (static_cast<float>(sceneViewportW_) / static_cast<float>(sceneViewportH_))
                    : (16.0f / 9.0f);
                const float tanHalfFov = std::tan(std::clamp(cameraFovDeg_, 15.0f, 130.0f) * 0.5f * (3.14159265358979323846f / 180.0f));
                const float ndcX = dropNormX * 2.0f - 1.0f;
                const float ndcY = 1.0f - dropNormY * 2.0f;

                float rdx = fx + rx * (ndcX * aspect * tanHalfFov) + ux * (ndcY * tanHalfFov);
                float rdy = fy + ry * (ndcX * aspect * tanHalfFov) + uy * (ndcY * tanHalfFov);
                float rdz = fz + rz * (ndcX * aspect * tanHalfFov) + uz * (ndcY * tanHalfFov);
                const float rdl = std::sqrt(rdx * rdx + rdy * rdy + rdz * rdz);
                if (rdl > 1e-4f) { rdx /= rdl; rdy /= rdl; rdz /= rdl; }

                float bestT = 1e9f;
                StudioVec3 hitPt{
                    cameraTarget_.x + (dropNormX - 0.5f) * 4.0f,
                    0.0f,
                    cameraTarget_.z + (dropNormY - 0.5f) * 4.0f};
                bool hitAny = false;

                std::vector<bridge::SchemaTreeNode> sceneNodes;
                schemaDoc_.EnumerateTreeNodes(sceneNodes);
                for (const auto& sn : sceneNodes) {
                    if (!sn.active) continue;
                    auto hasC = [&](std::string_view cid) {
                        return std::find(sn.attachedCardIds.begin(), sn.attachedCardIds.end(), cid) != sn.attachedCardIds.end();
                    };
                    if (hasC("CharacterBody3D") || hasC("NavAgent3D")) continue;
                    if (hasC("RigidBody3D") && schemaDoc_.GetPropertyValue(sn.nodeId, "RigidBody3D", "BodyType") == "Dynamic") continue;
                    const StudioVec3 sp = parseVec3Drop(schemaDoc_.GetPropertyValue(sn.nodeId, "Transform", "Position"), 0.0f, 0.0f, 0.0f);
                    const StudioVec3 ss = parseVec3Drop(schemaDoc_.GetPropertyValue(sn.nodeId, "Transform", "Scale"), 1.0f, 1.0f, 1.0f);
                    const float sx = std::max(0.01f, std::fabs(ss.x));
                    const float sy = std::max(0.01f, std::fabs(ss.y));
                    const float sz = std::max(0.01f, std::fabs(ss.z));

                    float bMinX = 0.0f, bMaxX = 0.0f, bMinY = 0.0f, bMaxY = 0.0f, bMinZ = 0.0f, bMaxZ = 0.0f;
                    bool hasBox = false;
                    if (hasC("Collider3D")) {
                        const std::string trig = schemaDoc_.GetPropertyValue(sn.nodeId, "Collider3D", "IsTrigger");
                        if (trig == "true" || trig == "1") continue;
                        const StudioVec3 he = parseVec3Drop(schemaDoc_.GetPropertyValue(sn.nodeId, "Collider3D", "HalfExtents"), 0.5f, 0.5f, 0.5f);
                        const StudioVec3 ofs = parseVec3Drop(schemaDoc_.GetPropertyValue(sn.nodeId, "Collider3D", "Offset"), 0.0f, 0.0f, 0.0f);
                        const bool hasCube = hasC("MeshRenderer3D") &&
                            (schemaDoc_.GetPropertyValue(sn.nodeId, "MeshRenderer3D", "Primitive") == "Cube" ||
                             schemaDoc_.GetPropertyValue(sn.nodeId, "MeshRenderer3D", "Primitive").empty());
                        const float extX = hasCube ? std::max(std::fabs(he.x), 0.5f * sx) : std::fabs(he.x);
                        const float extY = hasCube ? (0.5f * sy) : std::fabs(he.y);
                        const float extZ = hasCube ? std::max(std::fabs(he.z), 0.5f * sz) : std::fabs(he.z);
                        bMinX = sp.x + ofs.x - extX; bMaxX = sp.x + ofs.x + extX;
                        bMinY = sp.y + ofs.y - extY; bMaxY = sp.y + ofs.y + extY;
                        bMinZ = sp.z + ofs.z - extZ; bMaxZ = sp.z + ofs.z + extZ;
                        hasBox = true;
                    } else if (hasC("MeshRenderer3D")) {
                        const std::string prim = schemaDoc_.GetPropertyValue(sn.nodeId, "MeshRenderer3D", "Primitive");
                        if (prim == "Plane") {
                            bMinX = sp.x - 0.5f * sx; bMaxX = sp.x + 0.5f * sx;
                            bMinY = sp.y - 0.05f;     bMaxY = sp.y;
                            bMinZ = sp.z - 0.5f * sz; bMaxZ = sp.z + 0.5f * sz;
                            hasBox = true;
                        } else if (prim == "Cube" || prim.empty()) {
                            bMinX = sp.x - 0.5f * sx; bMaxX = sp.x + 0.5f * sx;
                            bMinY = sp.y - 0.5f * sy; bMaxY = sp.y + 0.5f * sy;
                            bMinZ = sp.z - 0.5f * sz; bMaxZ = sp.z + 0.5f * sz;
                            hasBox = true;
                        }
                    }
                    if (!hasBox) continue;

                    auto slabAxis = [](float ro, float rd, float mn, float mx, float& t0, float& t1) -> bool {
                        if (std::fabs(rd) < 1e-6f) return ro >= mn && ro <= mx;
                        float a = (mn - ro) / rd;
                        float b = (mx - ro) / rd;
                        if (a > b) std::swap(a, b);
                        t0 = std::max(t0, a);
                        t1 = std::min(t1, b);
                        return t0 <= t1;
                    };
                    float t0 = 0.02f, t1 = 180.0f;
                    if (slabAxis(cameraPos_.x, rdx, bMinX, bMaxX, t0, t1) &&
                        slabAxis(cameraPos_.y, rdy, bMinY, bMaxY, t0, t1) &&
                        slabAxis(cameraPos_.z, rdz, bMinZ, bMaxZ, t0, t1)) {
                        if (t0 < bestT) {
                            bestT = t0;
                            hitPt = StudioVec3{
                                cameraPos_.x + rdx * t0,
                                bMaxY,
                                cameraPos_.z + rdz * t0};
                            hitAny = true;
                        }
                    }
                }

                if (std::fabs(rdy) > 1e-4f) {
                    const float tFloor = -cameraPos_.y / rdy;
                    if (tFloor > 0.02f && tFloor < 180.0f && tFloor < bestT) {
                        bestT = tFloor;
                        hitPt = StudioVec3{
                            cameraPos_.x + rdx * tFloor,
                            0.0f,
                            cameraPos_.z + rdz * tFloor};
                        hitAny = true;
                    }
                }
                (void)hitAny;

                float placeOffsetY = 0.0f;
                if (normKind == "Gltf" && !firstPath.empty()) {
                    const AssetRecord* gRec = assetDb_.FindByRelativePath(firstPath);
                    std::filesystem::path gAbs = gRec ? gRec->absolutePath : std::filesystem::path{};
                    if (gAbs.empty() && !assetDb_.ProjectRoot().empty()) {
                        gAbs = assetDb_.ProjectRoot() / U8Path(firstPath);
                    }
                    bridge::GltfPreviewDocument gDoc{};
                    if (!gAbs.empty() && bridge::GltfPreviewDocument::LoadFromFile(gAbs, gDoc, nullptr)) {
                        placeOffsetY = std::max(0.0f, -gDoc.rawBoundsMin[1] * gDoc.importScale);
                    }
                } else if (normKind == "XAML") {
                    placeOffsetY = 0.70f;
                } else if ((normKind == "Prefab" || normKind == "Scene") && !firstPath.empty()) {
                    if (const AssetRecord* pfRec = assetDb_.FindByRelativePath(firstPath)) {
                        EditorTransactionBus pfTx;
                        bridge::SchemaDocumentModel pfDoc(pfTx, schemaRegistry_);
                        if (pfDoc.LoadFromFile(pfRec->absolutePath, nullptr) && !pfDoc.Nodes().empty()) {
                            const auto& pfRoot = pfDoc.Nodes().front();
                            if (std::find(pfRoot.cardOrder.begin(), pfRoot.cardOrder.end(), "Collider3D") != pfRoot.cardOrder.end()) {
                                const StudioVec3 he = parseVec3Drop(pfDoc.GetPropertyValue(pfRoot.meta.nodeId, "Collider3D", "HalfExtents"), 0.5f, 0.5f, 0.5f);
                                const StudioVec3 ofs = parseVec3Drop(pfDoc.GetPropertyValue(pfRoot.meta.nodeId, "Collider3D", "Offset"), 0.0f, 0.0f, 0.0f);
                                placeOffsetY = std::max(0.0f, std::fabs(he.y) - ofs.y);
                            }
                        }
                    }
                }

                dropWorldPos = StudioVec3{
                    std::clamp(hitPt.x, -150.0f, 150.0f),
                    hitPt.y + placeOffsetY,
                    std::clamp(hitPt.z, -150.0f, 150.0f)};
            }

            if (finalState.targetKind == DragDropTargetKind::Viewport) {
                if (normKind == "Motion") {
                    const std::filesystem::path firstFs = U8Path(firstPath);
                    std::string ext = ToUtf8GenericStr(firstFs.extension());
                    for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                    const bool isExternal = firstFs.is_absolute() &&
                                            assetDb_.FindByRelativePath(firstPath) == nullptr;
                    if (ext == ".svg" || ext == ".riv" || isExternal) {
                        ok = ImportExternalMotionFile(firstFs, "Motion", true, nullptr);
                        if (ok) {
                            SyncStatusBarToUi();
                        }
                        return ok;
                    } else if (ext == ".anim2d") {
                        ok = spawnAssetEntity(firstPath, normKind, 0u, dropWorldPos);
                    } else {
                        std::filesystem::path absP = firstFs;
                        if (const auto* rec = assetDb_.FindByRelativePath(firstPath)) {
                            absP = rec->absolutePath;
                        } else if (!absP.is_absolute() && !assetDb_.ProjectRoot().empty()) {
                            absP = assetDb_.ProjectRoot() / absP;
                        }
                        ok = OpenMotionAssetFile(absP, true);
                        if (ok) {
                            SyncStatusBarToUi();
                        }
                        return ok;
                    }
                } else if (normKind == "SpriteSlice" ||
                           (is2DMode && (normKind == "Texture" || normKind == "Sprite"))) {
                    // The 2D canvas is placement, not a texture replacement slot.
                    // Existing sprites remain untouched even when the pointer overlaps one.
                    ok = spawnAssetEntity(firstPath, normKind, 0u, dropWorldPos);
                } else {
                    const std::uint64_t bridgeDropped = ActiveViewportBridge().CommitAssetDrop();
                    if (bridgeDropped != 0u && schemaDoc_.NodeExists(bridgeDropped)) {
                        selectedEntityId_ = bridgeDropped;
                        selectedEntityIds_ = {bridgeDropped};
                        ok = true;
                    } else if (normKind == "Material") {
                        const std::uint64_t hitId = PickViewportEntityAtNorm(dropNormX, dropNormY);
                        if (hitId != 0u && nodeHasCard(hitId, "MeshRenderer3D")) {
                            ok = applyTargetPropMutation(hitId, "MeshRenderer3D/MaterialPath", firstPath, "dnd_mat");
                        } else if (hitId != 0u && (nodeHasCard(hitId, "Sprite2D") || nodeHasCard(hitId, "SpriteRenderer2D"))) {
                            const std::string spC = nodeHasCard(hitId, "Sprite2D") ? "Sprite2D" : "SpriteRenderer2D";
                            ok = applyTargetPropMutation(hitId, spC + "/MaterialPath", firstPath, "dnd_mat");
                        }
                    } else if (normKind == "Script") {
                        const std::uint64_t hitId = PickViewportEntityAtNorm(dropNormX, dropNormY);
                        const std::string scriptType = ResolveScriptTypeForAssetPath(firstPath);
                        if (hitId != 0u && !scriptType.empty()) {
                            ok = AttachScriptComponent(hitId, scriptType);
                        } else {
                            ok = spawnAssetEntity(firstPath, normKind, 0u, dropWorldPos);
                        }
                    } else if (normKind == "Texture" || normKind == "Sprite") {
                        const std::uint64_t hitId = PickViewportEntityAtNorm(dropNormX, dropNormY);
                        if (hitId != 0u &&
                            (nodeHasCard(hitId, "Sprite2D") || nodeHasCard(hitId, "SpriteRenderer2D")) &&
                            !nodeHasCard(hitId, "Tilemap2D") &&
                            !nodeHasCard(hitId, "MeshRenderer3D")) {
                            const std::string spC = nodeHasCard(hitId, "Sprite2D") ? "Sprite2D" : "SpriteRenderer2D";
                            const std::string propP = spC + "/TexturePath";
                            ok = applyTargetPropMutation(hitId, propP, firstPath, "dnd_tex");
                        } else {
                            ok = spawnAssetEntity(firstPath, normKind, 0u, dropWorldPos);
                        }
                    } else {
                        ok = spawnAssetEntity(firstPath, normKind, 0u, dropWorldPos);
                    }
                }
                if (ok) {
                    SyncOutlinerToUi();
                    SyncInspectorToUi();
                    SyncSceneViewportOverlaysToUi();
                    RenderSceneViewportAndPublishTexture();
                    SyncStatusBarToUi();
                }
            } else if (finalState.targetKind == DragDropTargetKind::OutlinerRoot ||
                       finalState.targetKind == DragDropTargetKind::OutlinerEntity) {
                const std::uint64_t targetId =
                    (finalState.targetKind == DragDropTargetKind::OutlinerEntity) ? finalState.targetEntityId : 0u;
                if (targetId != 0u && normKind == "Material") {
                    ok = applyTargetPropMutation(targetId, "MeshRenderer3D/MaterialPath", firstPath, "dnd_mat");
                } else if (targetId != 0u && normKind == "Script") {
                    const std::string scriptType = ResolveScriptTypeForAssetPath(firstPath);
                    if (!scriptType.empty()) {
                        ok = AttachScriptComponent(targetId, scriptType);
                    }
                } else {
                    const StudioVec3 pos = (targetId != 0u)
                        ? StudioVec3{0.0f, 0.0f, 0.0f}
                        : (is2DMode ? StudioVec3{cameraTarget_.x, cameraTarget_.y, 0.0f}
                                    : StudioVec3{cameraTarget_.x, 0.5f, cameraTarget_.z});
                    ok = spawnAssetEntity(firstPath, normKind, targetId, pos);
                }
                if (ok) {
                    SyncOutlinerToUi();
                    SyncInspectorToUi();
                    SyncSceneViewportOverlaysToUi();
                    RenderSceneViewportAndPublishTexture();
                    SyncStatusBarToUi();
                }
            } else if (finalState.targetKind == DragDropTargetKind::Inspector) {
                if (!firstPath.empty() && (finalState.targetPath == "tilemap:tileset" ||
                    finalState.targetPath == "TilemapGrid/TilesetPath" ||
                    finalState.targetPath == "TilemapLayer/TilesetPath" ||
                    finalState.targetPath == "Tilemap2D/TilesetPath")) {
                    EditorCommandPayload tmPl{};
                    tmPl.assetPath = firstPath;
                    tmPl.entityId = finalState.targetEntityId;
                    return ExecuteCommand("tilemap_set_tileset", tmPl);
                }
                if (selectedEntityId_ != 0u && !finalState.targetPath.empty()) {
                    if (normKind == "SpriteSlice") {
                        std::string slName = payload.GetExtraString("sliceName");
                        if (slName.empty()) slName = committed.identifier;
                        if (slName.empty()) slName = committed.label;
                        std::string texPath = firstPath;
                        if (const auto hp = texPath.find('#'); hp != std::string::npos) {
                            if (slName.empty()) slName = texPath.substr(hp + 1u);
                            texPath = texPath.substr(0u, hp);
                        }
                        if (finalState.targetPath.find("Slice") != std::string::npos ||
                            finalState.targetPath.find("slice") != std::string::npos) {
                            ok = applyTargetPropMutation(selectedEntityId_, finalState.targetPath, slName, "dnd_slice_slot");
                            if (!texPath.empty() && (nodeHasCard(selectedEntityId_, "Sprite2D") || nodeHasCard(selectedEntityId_, "SpriteRenderer2D"))) {
                                const std::string spC = nodeHasCard(selectedEntityId_, "Sprite2D") ? "Sprite2D" : "SpriteRenderer2D";
                                (void)applyTargetPropMutation(selectedEntityId_, spC + "/TexturePath", texPath, "dnd_slice_tex");
                            }
                        } else {
                            if (!texPath.empty()) {
                                ok = applyTargetPropMutation(selectedEntityId_, finalState.targetPath, texPath, "dnd_asset_slot");
                            }
                            if (!slName.empty() && (nodeHasCard(selectedEntityId_, "Sprite2D") || nodeHasCard(selectedEntityId_, "SpriteRenderer2D"))) {
                                const std::string spC = nodeHasCard(selectedEntityId_, "Sprite2D") ? "Sprite2D" : "SpriteRenderer2D";
                                ok = applyTargetPropMutation(selectedEntityId_, spC + "/SliceName", slName, "dnd_slice_slot") || ok;
                            }
                        }
                    } else {
                        ok = applyTargetPropMutation(selectedEntityId_, finalState.targetPath, firstPath, "dnd_asset_slot");
                    }
                    if (ok) {
                        transactionBus_.BreakCoalesceChain();
                        SyncInspectorToUi();
                        RenderSceneViewportAndPublishTexture();
                        SyncStatusBarToUi();
                    }
                }
            } else if (finalState.targetKind == DragDropTargetKind::ContentDrawerFolder) {
                std::string folder = finalState.targetPath;
                for (char& ch : folder) if (ch == '\\') ch = '/';
                while (!folder.empty() && folder.front() == '/') folder.erase(folder.begin());
                while (!folder.empty() && folder.back() == '/') folder.pop_back();
                const bool isRoot = (folder.empty() || folder == "." || folder == "Assets" || folder == "assets");

                // External or .riv motion files dropped onto a Content Drawer folder bake to .amob inside that folder
                if (normKind == "Motion") {
                    bool handledAsImport = false;
                    for (const auto& ap : committed.assetPaths) {
                        const std::filesystem::path apFs = U8Path(ap);
                        std::string ext = ToUtf8GenericStr(apFs.extension());
                        for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                        const bool isExtFile = apFs.is_absolute() &&
                                               assetDb_.FindByRelativePath(ap) == nullptr;
                        if (ext == ".svg" || ext == ".riv" || isExtFile) {
                            handledAsImport = true;
                            if (ImportExternalMotionFile(apFs, isRoot ? std::string() : folder, true, nullptr)) {
                                ok = true;
                            }
                        }
                    }
                    if (handledAsImport) {
                        if (ok) {
                            RefreshGitStatus();
                            SyncStatusBarToUi();
                        }
                        return ok;
                    }
                }

                std::vector<std::unique_ptr<IEditorCommand>> batch;
                for (const auto& ap : committed.assetPaths) {
                    const std::string normOld = realscript::text::AssetGuid::normalizeAssetPath(ap);
                    const std::string fileName = ToUtf8GenericStr(U8Path(normOld).filename());
                    const std::string newRel = isRoot ? fileName : (folder + "/" + fileName);
                    if (newRel != normOld) {
                        batch.push_back(MakeAssetMove(normOld, newRel));
                    }
                }
                if (batch.size() == 1u) {
                    ok = transactionBus_.Commit(std::move(batch.front()));
                } else if (!batch.empty()) {
                    ok = transactionBus_.Commit(std::make_unique<BatchCompositeCommand>("Move Assets", std::move(batch)));
                }
                if (ok) {
                    transactionBus_.BreakCoalesceChain();
                    RefreshGitStatus();
                    SyncAssetBrowserToUi();
                    SyncOutlinerToUi();
                    SyncInspectorToUi();
                    SyncStatusBarToUi();
                }
            }
        } else if (committed.kind == DragPayloadKind::XamlControl &&
                   finalState.targetKind == DragDropTargetKind::XamlCanvas) {
            RefreshXamlVisualBounds();
            const std::string ctrlKind = !committed.identifier.empty() ? committed.identifier : committed.label;
            const float localX = static_cast<float>(payload.GetExtraDouble(
                "localX", static_cast<double>(dropNormX) * 420.0));
            const float localY = static_cast<float>(payload.GetExtraDouble(
                "localY", static_cast<double>(dropNormY) * 360.0));
            const std::size_t beforeCount = xamlController_.Dom().ElementCount();
            ok = !ctrlKind.empty() && xamlController_.InsertPaletteControlAt(localX, localY, ctrlKind);
            if (ok) {
                transactionBus_.BreakCoalesceChain();
                if (xamlController_.Dom().ElementCount() > beforeCount) {
                    const auto& els = xamlController_.Dom().Elements();
                    if (!els.empty()) xamlController_.SelectElement(els.back().id);
                }
                SyncXamlDesignerToUi(true);
                SyncGameViewportHudToUi();
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            }
        } else if (committed.kind == DragPayloadKind::GraphNode &&
                   finalState.targetKind == DragDropTargetKind::GraphCanvas) {
            const std::string nodeKind = !committed.identifier.empty() ? committed.identifier : committed.label;
            const float canvasX = static_cast<float>(payload.GetExtraDouble(
                "canvasX", 60.0 + static_cast<double>(dropNormX) * 480.0));
            const float canvasY = static_cast<float>(payload.GetExtraDouble(
                "canvasY", 60.0 + static_cast<double>(dropNormY) * 320.0));
            const std::string addedId = graphEditor_.AddNode(nodeKind, canvasX, canvasY);
            ok = !addedId.empty();
            if (ok) {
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
            }
        }
        return ok;
    });

}

} // namespace aero_studio
