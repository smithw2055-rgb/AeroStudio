#include "SessionInternal.hpp"
#include <charconv>
#include "XamlTimelineDraftIdentity.hpp"
#include "XamlValueCurve.hpp"
#include "XamlVfxAuthoring.hpp"
#include "XamlTransform3DAuthoring.hpp"
#include "XamlTransform3DGizmo.hpp"
#include "XamlInteractivityAuthoring.hpp"
#include "XamlDragDropAuthoring.hpp"
#include "XamlPathVertexEdit.hpp"
#include "XamlDatasetBinding.hpp"
#include "XamlNativeDrawingTools.hpp"
#include "XamlInspectorGradient.hpp"
#include "XamlLocalePreview.hpp"
#include "XamlDocumentSafety.hpp"
#include "../editors/XamlNameScope.hpp"
#include "../editors/XamlComponentPropertySource.hpp"
#include "../editors/XamlTimingAuthoring.hpp"
#include "XamlTransform3DAnimation.hpp"
#include "../editors/XamlTemplateProject.hpp"
#include "TilemapReplayUiScope.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <functional>
#include <limits>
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

namespace {

// XAML tabs share a controller and a global history. Replaying a template
// edit must be allowed to fail if its original buffer has been replaced.
class TemplatePatch final : public IEditorCommand {
public:
    TemplatePatch(std::string label, std::function<bool(bool)> apply)
        : label_(std::move(label)), apply_(std::move(apply)) {}

    bool Execute() override { return apply_(true); }
    bool TryUndo() override { return apply_(false); }
    void Undo() override { (void)TryUndo(); }
    std::string Description() const override { return label_; }

private:
    std::string label_;
    std::function<bool(bool)> apply_;
};

// Exclusive creation protects both a first extraction and a redo after
// another process has reclaimed the path. Never truncate an existing file.
bool CreateComponentFile(const std::filesystem::path& path, std::string_view bytes) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) return false;
#ifdef _WIN32
    std::FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"wbx") != 0) return false;
#else
    std::FILE* f = std::fopen(path.c_str(), "wbx");
#endif
    if (!f) return false;
    const bool written = std::fwrite(bytes.data(), 1u, bytes.size(), f) == bytes.size();
    const bool closed = std::fclose(f) == 0;
    if (written && closed) return true;
    std::filesystem::remove(path, ec);
    return false;
}

// Inserting a frame can shift IDs without moving its enclosing namescope.
std::int32_t FindRecordedTarget(const aero::XamlDomDocument& dom, std::string_view name, std::int32_t scope) {
    if (name.empty() || scope < 0) return -1;
    std::int32_t result = -1;
    for (const auto& node : dom.Elements()) {
        const auto candidate = dom.GetAttributeValue(node.id, "x:Name").value_or(dom.GetAttributeValue(node.id, "Name").value_or(""));
        if (candidate != name || xaml_ops::NameScopeOf(dom, node.id) != scope) continue;
        if (result >= 0) return -1;
        result = node.id;
    }
    return result;
}

} // namespace

void StudioWorkbenchSession::RegisterXamlDesignerCommands() {
    auto reg = [this](std::string id, EditorCommandHandler fn) {
        RegisterCommandHandler(std::move(id), std::move(fn));
    };

    // These flags belong to the editor panes, never to the XAML document or undo bus.
    reg("xaml_set_render_diagnostics", [this](const EditorCommandPayload& p) {
        xamlDiagnosticsHudOn_ = p.GetExtraBool("hud", false);
        xamlDiagnosticsBoundsOn_ = p.GetExtraBool("bounds", false);
        xamlDiagnosticsSafeOn_ = p.GetExtraBool("safe", false);
        SyncXamlRenderDiagnosticsToUi(true, true);
        SyncXamlRenderDiagnosticsToUi(false, true);
        return true;
    });

    // XAML Visual Designer 3.0 (Blend Layout Adorners, Multi-Select Key Object & Surgical Patching)
    reg("xaml_insert_button", [this](const EditorCommandPayload&) { return InsertXamlPaletteControl("Button"); });
    reg("xaml_insert_textblock", [this](const EditorCommandPayload&) { return InsertXamlPaletteControl("TextBlock"); });
    reg("xaml_insert_stackpanel", [this](const EditorCommandPayload&) { return InsertXamlPaletteControl("StackPanel"); });
    reg("xaml_insert_slider", [this](const EditorCommandPayload&) { return InsertXamlPaletteControl("Slider"); });
    reg("xaml_insert_checkbox", [this](const EditorCommandPayload&) { return InsertXamlPaletteControl("CheckBox"); });
    reg("xaml_insert_control", [this](const EditorCommandPayload& payload) {
        return !payload.textPayload.empty() && InsertXamlPaletteControl(payload.textPayload);
    });
    const auto drawingEditAllowed = [this](const EditorCommandPayload& payload) {
        return activeEditorMode_ == EditorContextMode::Xaml && !xamlInlinePreviewActive_ &&
            !xamlStoryboardRecEnabled_ && activePreviewVsmGroup_.empty() && !ActiveRuntimeBridge().IsRunning() &&
            !(externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay()) &&
            !payload.GetExtraBool("recording", false) && RefreshXamlVisualBounds();
    };
    const auto drawingRefusal = [this](std::string message) {
        AppendConsoleLog(ConsoleSeverity::Warn, "Drawing Tools", message);
        if (const auto root = appHost_.RootScriptObject(); root.valid()) {
            (void)appHost_.InvokeScriptMethod(root, "HostShowToast", {
                aero::UnifiedValue{aero::StringValue{std::string_view{"warning"}}},
                aero::UnifiedValue{aero::StringValue{message}}});
        }
        return false;
    };
    const auto syncDrawing = [this] {
        transactionBus_.BreakCoalesceChain();
        SyncXamlDesignerToUi(true);
        SyncGameViewportHudToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
    };
    reg("xaml_pen_add_path", [this, drawingEditAllowed, drawingRefusal, syncDrawing](const EditorCommandPayload& p) {
        if (!drawingEditAllowed(p)) return drawingRefusal("Stop Preview or recording before using the Pen.");
        const auto& dom = xamlController_.Dom();
        const auto identity = XamlResourceGraphIndex::DocumentIdentity(activeXamlPath_, dom.SourceText());
        std::optional<std::array<double, 2>> startPt;
        if (!p.textPayload.empty()) {
            const auto firstSep = p.textPayload.find(';');
            if (const auto firstAn = xaml_drawing::ParsePenAnchor(std::string_view(p.textPayload).substr(0, firstSep))) {
                startPt = firstAn->pos;
            }
        }
        const auto target = xaml_drawing::PenTargetAt(xamlController_, appHost_, xamlCanvasHostNodeId_, identity, startPt);
        const std::string reqToken = p.GetExtraString("drawingToken");
        const std::string docPrefix = identity + ":view:";
        const bool sameDocumentToken = !reqToken.empty() && reqToken.rfind(docPrefix, 0) == 0;
        if (!target || (!sameDocumentToken && target->token != reqToken))
            return drawingRefusal("Pen target changed or is not an unlocked, untransformed container.");
        const auto markup = xaml_drawing::PenMarkup(p.textPayload, target->local, p.GetExtraBool("close", false), target->isCanvas);
        if (!markup)
            return drawingRefusal("Draw a path inside the target container with distinct points and a nonzero span on both axes.");
        aero::XamlDomDocument working = dom;
        const auto targetCanvasId = target->elemId >= 0 ? target->elemId : working.RootElementId();
        if (!working.InsertChildInPlace(targetCanvasId, *markup) ||
            !xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), "Draw XAML Path"))
            return drawingRefusal("The Path could not be inserted.");
        if (const auto* parent = xamlController_.Dom().GetElement(targetCanvasId); parent && !parent->children.empty()) {
            xamlController_.SelectElement(parent->children.back());
        }
        syncDrawing();
        return true;
    });
    reg("xaml_edit_gradient_stop", [this, drawingEditAllowed, drawingRefusal, syncDrawing](const EditorCommandPayload& p) {
        if (!drawingEditAllowed(p)) return drawingRefusal("Stop Preview or recording before editing gradient stops.");
        const auto& dom = xamlController_.Dom();
        const auto identity = XamlResourceGraphIndex::DocumentIdentity(activeXamlPath_, dom.SourceText());
        const auto selected = xamlController_.SelectedElementId();
        const auto gradient = xaml_drawing::InspectGradient(xamlController_, appHost_, xamlCanvasHostNodeId_, identity, selected);
        if (!gradient || gradient->map.token != p.GetExtraString("drawingToken") || selected != p.GetExtraInt("elementId", -1))
            return drawingRefusal("Select a Border, Rectangle, or Ellipse with a literal, untransformed LinearGradientBrush.");
        const auto action = p.GetExtraString("action");
        const auto patch = xaml_drawing::StopPatch(*gradient, action, p.GetExtraInt("stopIndex", -1),
            p.GetExtraDouble("x", std::numeric_limits<double>::quiet_NaN()),
            p.GetExtraDouble("y", std::numeric_limits<double>::quiet_NaN()));
        if (!patch) {
            if (action == "move" || action == "move_start" || action == "move_end") return false;
            return drawingRefusal("Use the gradient axis to add distinct stops; keep at least two and preserve named stops.");
        }
        const auto& src = dom.SourceText();
        if (patch->replaceStart > src.size() || patch->replaceLength > src.size() - patch->replaceStart) return false;
        auto next = src;
        next.replace(patch->replaceStart, patch->replaceLength, patch->replacementText);
        const char* undoLabel =
            action == "move" ? "Move Gradient Stop" :
            action == "move_start" ? "Move Gradient Start" :
            action == "move_end" ? "Move Gradient End" :
            action == "remove" ? "Remove Gradient Stop" : "Add Gradient Stop";
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(next, undoLabel)) return false;
        syncDrawing();
        return true;
    });
    reg("xaml_create_canvas_gradient", [this, drawingEditAllowed, drawingRefusal, syncDrawing](const EditorCommandPayload& p) {
        if (!drawingEditAllowed(p)) return drawingRefusal("Stop Preview or recording before creating a gradient.");
        const auto& dom = xamlController_.Dom();
        const auto identity = XamlResourceGraphIndex::DocumentIdentity(activeXamlPath_, dom.SourceText());
        const auto selected = xamlController_.SelectedElementId();
        const auto target = xaml_drawing::InspectGradientCreateTarget(xamlController_, appHost_, xamlCanvasHostNodeId_, identity, selected);
        if (!target || target->map.token != p.GetExtraString("drawingToken") || selected != p.GetExtraInt("elementId", -1))
            return drawingRefusal("Select a solid-filled Border, Rectangle, or Ellipse to drag a new LinearGradientBrush.");
        const auto updated = xaml_drawing::CreateLinearGradientMarkup(dom, *target,
            p.GetExtraDouble("x0", std::numeric_limits<double>::quiet_NaN()),
            p.GetExtraDouble("y0", std::numeric_limits<double>::quiet_NaN()),
            p.GetExtraDouble("x1", std::numeric_limits<double>::quiet_NaN()),
            p.GetExtraDouble("y1", std::numeric_limits<double>::quiet_NaN()));
        if (!updated) return drawingRefusal("Drag at least 8px across the element to create a linear gradient.");
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(*updated, "Create Linear Gradient")) return false;
        syncDrawing();
        return true;
    });
    reg("xaml_move_path_vertex", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ ||
            xamlStoryboardRecEnabled_ || !activePreviewVsmGroup_.empty() || !RefreshXamlVisualBounds()) return false;
        const auto id = payload.GetExtraInt("elementId", -1);
        if (id < 0 || id != xamlController_.SelectedElementId()) return false;
        const auto path = path_vertex::Inspect(xamlController_, appHost_, xamlCanvasHostNodeId_,
            ToUtf8GenericStr(activeXamlPath_), static_cast<std::int32_t>(id));
        if (!path || path->token != payload.GetExtraString("pathToken")) return false;
        const auto controlIndex = payload.GetExtraInt("controlIndex", -1);
        const auto index = payload.GetExtraInt("vertexIndex", -1);
        if (controlIndex >= 0) {
            if (controlIndex >= static_cast<std::int64_t>(path->handles.size())) return false;
        } else {
            if (index < 0 || index >= static_cast<std::int64_t>(path->points.size())) return false;
        }
        const auto invalid = std::numeric_limits<std::int64_t>::max();
        const auto dx = path_vertex::PointerDelta(payload.GetExtraInt("dxMantissa", invalid), payload.GetExtraInt("dxExponent", invalid));
        const auto dy = path_vertex::PointerDelta(payload.GetExtraInt("dyMantissa", invalid), payload.GetExtraInt("dyExponent", invalid));
        if (dx == 0.0 && dy == 0.0) return true;
        const auto moved = controlIndex >= 0
            ? path_vertex::MoveControlHandle(*path, static_cast<std::size_t>(controlIndex), dx, dy)
            : path_vertex::Move(*path, static_cast<std::size_t>(index), dx, dy);
        if (!moved) {
            AppendConsoleLog(ConsoleSeverity::Warn, "XAML", "Path vertex or Bézier handle must remain within a non-degenerate, unscaled Path.");
            return false;
        }
        if (*moved == path->attr->rawValueLiteral) return true;
        const auto& source = xamlController_.SourceText();
        const auto span = path->attr->valueInnerSpan;
        if (span.startOffset > source.size() || span.Length() > source.size() - span.startOffset ||
            source.compare(span.startOffset, span.Length(), path->attr->rawValueLiteral) != 0) return false;
        auto updated = source;
        updated.replace(span.startOffset, span.Length(), *moved);
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(updated, controlIndex >= 0 ? "Move Path Handle" : "Move Path Vertex")) return false;
        transactionBus_.BreakCoalesceChain();
        SyncXamlDesignerToUi(true);
        SyncGameViewportHudToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("xaml_edit_path_geometry", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ ||
            xamlStoryboardRecEnabled_ || !activePreviewVsmGroup_.empty() || !RefreshXamlVisualBounds()) return false;
        const auto id = static_cast<std::int32_t>(payload.GetExtraInt("elementId", xamlController_.SelectedElementId()));
        if (id < 0 || id != xamlController_.SelectedElementId()) return false;
        const std::string op = payload.GetExtraString("operation");
        if (op == "make_editable") {
            aero::XamlDomDocument working = xamlController_.Dom();
            const auto* el = working.GetElement(id);
            const auto* bounds = xamlController_.FindElementBounds(id);
            if (!el || el->localName != "Path" || !bounds || bounds->width < 4.0f || bounds->height < 4.0f) return false;
            const auto dataStr = working.GetAttributeValue(id, "Data").value_or("");
            const auto rawBounds = aero::MeasureSvgPathBounds(dataStr);
            const float targetW = std::max(std::ceil(bounds->width), std::isfinite(rawBounds.x + rawBounds.width) ? std::ceil(rawBounds.x + rawBounds.width + 2.0f) : bounds->width);
            const float targetH = std::max(std::ceil(bounds->height), std::isfinite(rawBounds.y + rawBounds.height) ? std::ceil(rawBounds.y + rawBounds.height + 2.0f) : bounds->height);
            (void)working.SetAttributeInPlace(id, "Stretch", "None");
            (void)working.SetAttributeInPlace(id, "Width", xaml_drawing::NumberText(targetW));
            (void)working.SetAttributeInPlace(id, "Height", xaml_drawing::NumberText(targetH));
            if (!xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), "Make Path Editable")) return false;
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        const auto path = path_vertex::Inspect(xamlController_, appHost_, xamlCanvasHostNodeId_,
            ToUtf8GenericStr(activeXamlPath_), id);
        if (!path) return false;
        const std::string reqTok = payload.GetExtraString("pathToken");
        if (!reqTok.empty() && reqTok != path->token) return false;
        std::optional<std::string> nextData;
        const char* undoLabel = "Edit Path";
        if (op == "insert_vertex") {
            const auto segIdx = payload.GetExtraInt("segmentIndex", -1);
            const double t = payload.GetExtraDouble("t", 0.5);
            if (segIdx < 1) return false;
            nextData = path_vertex::InsertVertexOnSegment(*path, static_cast<std::size_t>(segIdx), t);
            undoLabel = "Insert Path Vertex";
        } else if (op == "delete_vertex") {
            const auto vIdx = payload.GetExtraInt("vertexIndex", -1);
            if (vIdx < 0) return false;
            nextData = path_vertex::DeleteVertex(*path, static_cast<std::size_t>(vIdx));
            undoLabel = "Delete Path Vertex";
        } else if (op == "toggle_smooth") {
            const auto vIdx = payload.GetExtraInt("vertexIndex", -1);
            if (vIdx < 0) return false;
            nextData = path_vertex::ToggleSmoothVertex(*path, static_cast<std::size_t>(vIdx));
            undoLabel = "Toggle Path Curve/Corner";
        } else if (op == "toggle_close") {
            nextData = path_vertex::ToggleClosePath(*path);
            undoLabel = "Toggle Path Closure";
        } else {
            return false;
        }
        if (!nextData || *nextData == path->attr->rawValueLiteral) return false;
        const auto& source = xamlController_.SourceText();
        const auto span = path->attr->valueInnerSpan;
        if (span.startOffset > source.size() || span.Length() > source.size() - span.startOffset ||
            source.compare(span.startOffset, span.Length(), path->attr->rawValueLiteral) != 0) return false;
        auto updated = source;
        updated.replace(span.startOffset, span.Length(), *nextData);
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(updated, undoLabel)) return false;
        transactionBus_.BreakCoalesceChain();
        SyncXamlDesignerToUi(true);
        SyncGameViewportHudToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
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
        auto id = xamlController_.IsolatedScopeElementId();
        if (id < 0) id = hintElemId;
        return id < 0 ? dom.RootElementId() : xaml_ops::NameScopeOf(dom, id);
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

    auto reselectElementByNameAfterPatch = [this](const std::string& targetName, std::int32_t scope) {
        auto id = FindRecordedTarget(xamlController_.Dom(), targetName, scope);
        if (id >= 0) xamlController_.SelectElement(id);
    };

    auto recordAttrDeltaToWorkingDom = [this, parseRecSeconds, ensureElementTargetName, resolveActiveTemplateOrRootId](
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

        const auto editTarget = payload.GetExtraString("authoringTarget");
        if (editTarget == "VisualState" &&
            (activePreviewVsmGroup_ != vsmGroup ||
             (activePreviewVsmState_.empty() ? "Normal" : activePreviewVsmState_) != vsmState)) {
            outErr = "The active visual state changed. Select the state again before editing.";
            return false;
        }
        // Explicit Visual States include an authored Normal. Older callers still
        // use Normal as the default route to resource Storyboard recording.
        if (vsmRec && !vsmState.empty() &&
            (editTarget == "VisualState" || (editTarget.empty() && vsmState != "Normal"))) {
            const std::int32_t vsmHostId = xaml_ops::NameScopeOf(working, elemId);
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
        const std::string sbName = payload.GetExtraString("sbName",
            xamlAuthoringResourceStoryboard_.empty() ? "Normal_Transition" : xamlAuthoringResourceStoryboard_);
        if (editTarget == "Storyboard" && (xamlAuthoringResourceStoryboard_.empty() ||
            xamlAuthoringResourceStoryboard_ != sbName ||
            xaml_ops::NameScopeOf(working, elemId) != resolveActiveTemplateOrRootId(xamlController_.SelectedElementId()))) {
            outErr = "The active resource storyboard changed. Select the storyboard again before editing.";
            return false;
        }
        const float sbTime = parseRecSeconds(payload.GetExtraString("sbTime", "0"), 0.0f);
        if (!XamlVsmAndStoryboardCodec::RecordStoryboardKeyframe(
                working, sbName, elemId, propPath, sbTime, newValue, 0.015f, &outErr,
                 editTarget == "Storyboard" || payload.GetExtraBool("resourceOnly"))) {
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
                    const auto recordScope = xaml_ops::NameScopeOf(working, selId);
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
                                const std::int32_t foundId = FindRecordedTarget(working, trackedTargetName, recordScope);
                                if (foundId < 0) return false;
                                curWorkingId = foundId;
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
                    if (recordedAny && recErr.empty() && xamlController_.Session().ApplySourcePatchFromDesigner(
                            working.SourceText(), undoLabel.empty() ? "Record Canvas Geometry" : undoLabel)) {
                        reselectElementByNameAfterPatch(trackedTargetName, recordScope);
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
        if (const auto* target = xamlController_.Dom().GetElement(elemId);
            target && payload.propPath == "NineSlice" &&
            (target->localName == "Image" || target->localName == "Border")) {
            AppendConsoleLog(ConsoleSeverity::Warn, "XAML", "Image/Border NineSlice has no renderer support; existing XAML was left unchanged.");
            return false;
        }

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
            const auto recordScope = xaml_ops::NameScopeOf(working, elemId);
            std::string recordedTargetName;
            std::string undoLabel;
            std::string recErr;
            if (recordAttrDeltaToWorkingDom(
                    working, payload, elemId, payload.propPath, payload.textPayload,
                    recordedTargetName, undoLabel, recErr)) {
                if (xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), undoLabel)) {
                    reselectElementByNameAfterPatch(recordedTargetName, recordScope);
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
    reg("xaml_set_alignment_pair", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlStoryboardRecEnabled_ ||
            !activePreviewVsmGroup_.empty() || xamlInlinePreviewActive_ || ActiveRuntimeBridge().IsRunning() ||
            (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay())) return false;
        const auto h = payload.GetExtraString("horizontal");
        const auto v = payload.GetExtraString("vertical");
        if ((h != "Left" && h != "Center" && h != "Right" && h != "Stretch") ||
            (v != "Top" && v != "Center" && v != "Bottom" && v != "Stretch")) return false;
        const auto id = resolvePayloadXamlElemId(payload, -1);
        if (id < 0 || id != xamlController_.SelectedElementId()) return false;
        auto working = xamlController_.Dom();
        const auto& selected = xamlController_.SelectedElementIds();
        for (const auto target : selected) {
            const auto* node = working.GetElement(target);
            if (!node) return false;
            for (auto* owner = node; owner; owner = working.GetElement(owner->parentId)) {
                if (xamlController_.IsElementLocked(owner->id)) return false;
            }
            for (const auto prop : {"HorizontalAlignment", "VerticalAlignment"}) {
                const auto value = working.GetAttributeValue(target, prop).value_or("");
                const auto nonSpace = value.find_first_not_of(" \\t\\r\\n");
                if ((nonSpace != std::string_view::npos && value[nonSpace] == '{') ||
                    XamlDesignDataSynthesizer::HasPropertyElement(working, target, prop)) {
                    const std::string message = "Alignment uses an authored expression. Change it with its property marker or in XAML.";
                    if (const auto root = appHost_.RootScriptObject(); root.valid())
                        (void)appHost_.InvokeScriptMethod(root, "HostShowToast",
                            {aero::UnifiedValue{aero::StringValue{std::string_view{"warning"}}},
                             aero::UnifiedValue{aero::StringValue{std::string_view{message}}}});
                    return false;
                }
            }
            if (!working.SetAttributeInPlace(target, "HorizontalAlignment", h, nullptr) ||
                !working.SetAttributeInPlace(target, "VerticalAlignment", v, nullptr)) return false;
        }
        if (working.SourceText() == xamlController_.SourceText()) return true;
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), "Align XAML selection")) return false;
        transactionBus_.BreakCoalesceChain();
        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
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
        if (!xamlController_.DeleteSelectedElements()) {
            AppendConsoleLog(ConsoleSeverity::Warn, "XamlDesigner", "No unlocked XAML elements can be deleted.");
            SyncXamlDesignerBoundsAndAdornerToUi();
            return false;
        }
        transactionBus_.BreakCoalesceChain();
        SyncXamlDesignerToUi(true);
        SyncGameViewportHudToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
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
        const std::string kind = payload.textPayload.empty() ? std::string("Rectangle") : payload.textPayload;
        const float canvasW = static_cast<float>(payload.GetExtraDouble("canvasW", 800.0));
        const float canvasH = static_cast<float>(payload.GetExtraDouble("canvasH", 600.0));
        if (xamlController_.InsertPaletteControlRect(
                payload.xamlClickX, payload.xamlClickY,
                payload.xamlResizeDx, payload.xamlResizeDy,
                kind, -1, SingleChildConflictMode::AutoWrapInGrid, canvasW, canvasH,
                payload.GetExtraBool("lineRising", false))) {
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
    reg("xaml_duplicate_selected", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const bool canvasDrag = payload.GetExtraBool("canvasDrag", false);
        std::optional<XamlCanvasCloneOffset> offset;
        if (canvasDrag) {
            if (resolvePayloadXamlElemId(payload, -1) != xamlController_.SelectedElementId() ||
                xamlStoryboardRecEnabled_) return false;
            offset = XamlCanvasCloneOffset{payload.xamlResizeDx, payload.xamlResizeDy};
        }
        RefreshXamlVisualBounds();
        if (xamlController_.DuplicateSelectedElement(offset)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        if (canvasDrag) {
            const std::string message = "Cannot place this copy. One unlocked Canvas child and editable position are required.";
            AppendConsoleLog(ConsoleSeverity::Warn, "XamlDesigner", message);
            if (const auto rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(rootObj, "HostShowToast",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"warning"}}},
                     aero::UnifiedValue{aero::StringValue{message}}});
            }
            SyncXamlDesignerBoundsAndAdornerToUi();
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
    reg("xaml_reload_from_disk", [this](const EditorCommandPayload& payload) {
        if (activeXamlPath_.empty() || payload.assetPath != activeDocumentRelPath_ ||
            activeEditorMode_ != EditorContextMode::Xaml) return false;
        const auto saved = xamlSavedBuffersByPath_.find(ToUtf8GenericStr(activeXamlPath_));
        if (saved == xamlSavedBuffersByPath_.end()) return false;
        const std::string& current = xamlController_.SourceText();
        if (!SourceTextMatchesSaved(payload.xamlPayload, current)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "XAML", "Finish source edits before reloading from disk.");
            return false;
        }
        // Never make the undo stack straddle a replacement asset with a different GUID.
        std::string disk;
        if (!ReadXamlSnapshot(activeXamlPath_, disk) || disk.empty() ||
            XamlAssetHeader(disk) != XamlAssetHeader(saved->second)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "XAML", "File missing or asset identity changed. Copy your edits and reopen.");
            return false;
        }
        if (current != disk && !xamlController_.Session().ApplySourcePatchFromDesigner(disk, "Reload XAML from Disk")) {
            AppendConsoleLog(ConsoleSeverity::Error, "XAML", "Cannot parse disk version. Kept local XAML.");
            return false;
        }
        // Keep the external baseline even on undo; reverting this command
        // restores the user's local edits as dirty without writing to disk.
        saved->second = disk;
        transactionBus_.BreakCoalesceChain();
        SyncProjectLanguageContext();
        UpdateUiPreviewRunnerContext();
        SyncXamlDesignerToUi(true);
        SyncDocumentTabsToUi();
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
#include "SessionXamlTransform3DAnimation.inl"

    reg("xaml_storyboard_set_playing", [this](const EditorCommandPayload& payload) {
        xamlStoryboardPlaying_ = payload.boolVal || (payload.GetExtraInt("playing", 0) != 0);
        return true;
    });
    // Query the exact authored scalar at the playhead. No XAML write or
    // preview tree changes here; the Shell applies only its current request.
    reg("xaml_value_curve_sample", [this, resolveActiveTemplateOrRootId](const EditorCommandPayload& p) {
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ ||
            ActiveRuntimeBridge().IsRunning() || (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay()))
            return false;
        const auto root = appHost_.RootScriptObject();
        aero::UnifiedValue draft{}, parse{};
        bool dirty = false, valid = true;
        if (!root.valid() ||
            (appHost_.ReadScriptMember(root, "_timingTrackDraftDirty", draft) && draft.tryGetBool(dirty) && dirty) ||
            (appHost_.ReadScriptMember(root, "_xamlLiveParseOk", parse) && parse.tryGetBool(valid) && !valid))
            return false;
        const auto& dom = xamlController_.Dom();
        const auto scope = resolveActiveTemplateOrRootId(xamlController_.SelectedElementId());
        const auto board = static_cast<std::int32_t>(p.GetExtraInt("boardId", -1));
        const auto state = static_cast<std::int32_t>(p.GetExtraInt("stateId", -1));
        const auto track = static_cast<std::int32_t>(p.GetExtraInt("trackId", -1));
        const auto token = p.GetExtraString("curveToken");
        if (scope < 0 || token != xaml_timeline_draft::Token(
                ToUtf8GenericStr(activeXamlPath_), dom.SourceText(), scope, board, state) ||
            !xaml_value_curve::ActiveBoard(dom, scope, board, state, xamlAuthoringResourceStoryboard_,
                activePreviewVsmGroup_, activePreviewVsmState_.empty() ? "Normal" : activePreviewVsmState_))
            return false;
        float seconds = 0.0f;
        if (!xaml_value_curve::Number(p.GetExtraString("seconds"), seconds) || seconds < 0.0f) return false;
        const auto curve = xaml_value_curve::Inspect(dom, scope, board, track);
        const auto sample = xaml_value_curve::Sample(curve, seconds);
        if (!sample) return false;
        return appHost_.InvokeScriptMethod(root, "HostXamlValueCurveSample",
            {aero::StringValue{std::string_view{token}}, aero::UnifiedValue{static_cast<std::int64_t>(track)},
                aero::FloatValue{seconds}, aero::FloatValue{*sample}});
    });
    // Clicking an authored timeline label is a Stage selection, not a clip,
    // template or playhead change. Never infer its target from the Shell label.
    reg("xaml_timeline_select_stage_target", [this, resolveActiveTemplateOrRootId,
            getElementNameAttr](const EditorCommandPayload& p) {
        const auto root = appHost_.RootScriptObject();
        const auto refuse = [&](std::string_view why) {
            if (root.valid()) (void)appHost_.InvokeScriptMethod(root, "HostShowToast",
                {aero::StringValue{std::string_view{"warning"}}, aero::StringValue{why}});
            return false;
        };
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ ||
            ActiveRuntimeBridge().IsRunning() || (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay()))
            return false;
        const auto& dom = xamlController_.Dom();
        const auto scope = resolveActiveTemplateOrRootId(xamlController_.SelectedElementId());
        const auto board = static_cast<std::int32_t>(p.GetExtraInt("boardId", -1));
        const auto state = static_cast<std::int32_t>(p.GetExtraInt("stateId", -1));
        const auto track = static_cast<std::int32_t>(p.GetExtraInt("trackId", -1));
        if (scope < 0 || p.GetExtraString("targetToken") != xaml_timeline_draft::Token(
                ToUtf8GenericStr(activeXamlPath_), dom.SourceText(), scope, board, state))
            return refuse("The timeline target changed. Select the track again.");
        bool active = xaml_value_curve::ActiveBoard(dom, scope, board, state, xamlAuthoringResourceStoryboard_,
            activePreviewVsmGroup_, activePreviewVsmState_.empty() ? "Normal" : activePreviewVsmState_);
        if (!active && state < 0 && xamlAuthoringResourceStoryboard_.empty() && activePreviewVsmGroup_.empty()) {
            // Base can show an existing resource worksheet without arming it.
            // Match the published fallback in SyncXamlContextInspectorToUi.
            std::int32_t fallbackBoard = -1;
            for (const auto& b : XamlVsmAndStoryboardCodec::ParseStoryboardsFromDom(dom)) {
                if (!b.resourceStoryboard || b.scopeElementId != scope) continue;
                if (fallbackBoard < 0 || b.name == "Normal_Transition") fallbackBoard = b.elementId;
            }
            active = fallbackBoard >= 0 && board == fallbackBoard;
        }
        const auto* authored = dom.GetElement(track);
        if (!active || !authored || authored->parentId != board)
            return refuse("Select an authored track in the active animation.");
        const auto named = dom.GetAttributeValue(track, "Storyboard.TargetName");
        const auto plain = dom.GetAttributeValue(track, "TargetName");
        if (named && plain && *named != *plain)
            return refuse("This track has conflicting target names in XAML.");
        const auto name = named.value_or(plain.value_or(std::string_view{}));
        if (name.empty() || name.front() == '{')
            return refuse("This track does not name a Stage element explicitly.");
        std::int32_t target = -1;
        for (const auto& node : dom.Elements()) {
            if (getElementNameAttr(dom, node.id) != name || xaml_ops::NameScopeOf(dom, node.id) != scope) continue;
            if (target >= 0) return refuse("The target name is ambiguous in this XAML scope.");
            target = node.id;
        }
        if (target < 0) return refuse("The named target is not in this XAML scope.");

        // Bounds must belong to a genuinely mounted, uniquely named Stage
        // visual. Designer structural or unsized fallback rects aren't proof.
        (void)RefreshXamlVisualBounds();
        const auto* bounds = xamlController_.FindElementBounds(target);
        const auto& world = appHost_.World();
        const auto* host = world.GetNode(xamlCanvasHostNodeId_);
        if (!host || !bounds || !bounds->visualNodeId.IsValid() || !bounds->canvas ||
            bounds->canvas->bounds.width <= 0.f || bounds->canvas->bounds.height <= 0.f)
            return refuse("This target is not visible in the current Stage preview.");
        auto queue = host->children;
        aero::VisualNodeId exact{};
        for (std::size_t i = 0; i < queue.size(); ++i) {
            const auto* visual = world.GetNode(queue[i]);
            if (!visual) continue;
            std::string owner;
            if (visual->hasScriptOwner && visual->scriptOwner.valid() &&
                ReadHostStringMember(appHost_, visual->scriptOwner, "Name", owner) && owner == name) {
                if (exact.IsValid() && exact != visual->id)
                    return refuse("There is more than one instance of the target on Stage. Isolate its template first.");
                exact = visual->id;
            }
            queue.insert(queue.end(), visual->children.begin(), visual->children.end());
        }
        if (exact != bounds->visualNodeId)
            return refuse("This target cannot be resolved on the current Stage.");
        xamlController_.SelectElement(target);
        SyncXamlDesignerSelectionToUi();
        SyncStatusBarToUi();
        return true;
    });
    reg("xaml_commit_storyboard", [this, resolveActiveTemplateOrRootId, getElementNameAttr, reselectElementByNameAfterPatch](const EditorCommandPayload& payload) {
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
        const auto hostId = resolveActiveTemplateOrRootId(xamlController_.SelectedElementId());
        if (!XamlVsmAndStoryboardCodec::UpsertStoryboardInDom(working, sbName, tracks, &sbErr, hostId)) {
            if (!sbErr.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Storyboard", sbErr);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Save UI Storyboard '" + sbName + "'")) {
            reselectElementByNameAfterPatch(prevSelName, hostId);
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });
    reg("xaml_apply_timeline_draft", [this, resolveActiveTemplateOrRootId, getElementNameAttr, reselectElementByNameAfterPatch](const EditorCommandPayload& p) {
        const auto report = [this](bool ok, std::string_view message) {
            (void)InvokeShellMethod(appHost_, "HostTimelineDraftResult", {aero::UnifiedValue{ok}, aero::StringValue{message}});
            if (!ok) AppendConsoleLog(ConsoleSeverity::Warn, "Storyboard", std::string(message));
            return ok;
        };
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ ||
            ActiveRuntimeBridge().IsRunning() || (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay()))
            return report(false, "Stop runtime preview before applying timeline changes.");
        const auto& dom = xamlController_.Dom();
        const auto scope = resolveActiveTemplateOrRootId(xamlController_.SelectedElementId());
        const auto board = static_cast<std::int32_t>(p.GetExtraInt("boardId", -1));
        const auto state = static_cast<std::int32_t>(p.GetExtraInt("stateId", -1));
        if (scope < 0 || p.GetExtraString("draftToken") !=
            xaml_timeline_draft::Token(ToUtf8GenericStr(activeXamlPath_), dom.SourceText(), scope, board, state))
            return report(false, "The source or its scope changed. Cancel the old draft before trying again.");

        auto tracks = XamlVsmAndStoryboardCodec::DecodeTracksSpec(
            p.GetExtraString("tracksSpec"), p.GetExtraString("splineSpec", "0.22,1.00,0.36,1.00"));
        const auto splitIds = [](const std::string& csv) {
            std::vector<std::string> values;
            for (std::size_t first = 0; first < csv.size();) {
                const auto comma = csv.find(',', first);
                values.push_back(csv.substr(first, comma - first));
                if (comma == std::string::npos) break;
                first = comma + 1;
            }
            return values;
        };
        const auto trackIds = splitIds(p.GetExtraString("trackIds"));
        if (tracks.size() != trackIds.size()) return report(false, "Invalid timeline track payload.");
        const auto parseId = [](std::string_view v, std::int32_t& out) {
            const auto result = std::from_chars(v.data(), v.data() + v.size(), out);
            return result.ec == std::errc{} && result.ptr == v.data() + v.size() && out >= -1;
        };
        for (std::size_t i = 0; i < tracks.size(); ++i) {
            if (!parseId(trackIds[i], tracks[i].elementId)) return report(false, "A changed timeline track could not be identified.");
        }
        std::vector<std::int32_t> removals;
        for (const auto& raw : splitIds(p.GetExtraString("removedIds"))) {
            std::int32_t id = -1;
            if (!parseId(raw, id) || id < 0) return report(false, "A removed timeline track could not be identified.");
            removals.push_back(id);
        }
        auto working = dom;
        std::string error;
        if (!XamlVsmAndStoryboardCodec::CommitTimelineDraft(
            working, board, state, p.textPayload, scope, tracks, removals, &error))
            return report(false, error.empty() ? "Timeline changes could not be applied." : std::string_view{error});
        if (working.SourceText() == dom.SourceText()) return report(true, "Timeline already matches XAML.");
        const auto selected = getElementNameAttr(dom, xamlController_.SelectedElementId());
        const std::string label = removals.empty() ? "Edit XAML keyframes" : "Remove XAML animation track";
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), label))
            return report(false, "The source changed before the timeline draft could be saved.");
        reselectElementByNameAfterPatch(selected, scope);
        transactionBus_.BreakCoalesceChain();
        report(true, "Timeline changes applied to XAML.");
        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_discard_timeline_draft", [this](const EditorCommandPayload&) {
        SyncXamlDesignerToUi(false);
        return true;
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
        const auto recordScope = xaml_ops::NameScopeOf(working, elemId);
        std::string rmErr;
        if (!XamlVsmAndStoryboardCodec::RemoveStoryboardKeyframe(
                working, sbName, elemId, payload.propPath, sbTime, 0.015f, &rmErr, payload.GetExtraBool("resourceOnly"))) {
            if (!rmErr.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Storyboard", rmErr);
            return false;
        }
        if (xamlController_.Session().ApplySourcePatchFromDesigner(
                working.SourceText(), "Remove Keyframe " + payload.propPath)) {
            reselectElementByNameAfterPatch(targetName, recordScope);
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
        const auto previous = xamlController_.IsolatedScopeElementId();
        if (!xamlController_.EnterIsolationScope(elemId)) {
            return false;
        }
        if (previous != elemId) {
            xamlAuthoringResourceStoryboard_.clear();
            xamlStoryboardRecEnabled_ = false;
            xamlStoryboardPlaying_ = false;
            if (const auto root = appHost_.RootScriptObject(); root.valid())
                (void)appHost_.InvokeScriptMethod(root, "HostResetXamlAnimationAuthoring");
            activePreviewVsmGroup_.clear();
            activePreviewVsmState_.clear();
            activePreviewVsmGroupStates_.clear();
        }
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        return true;
    });

    const auto reportTemplate = [this](std::string message) {
        AppendConsoleLog(ConsoleSeverity::Warn, "Template", message);
        if (const auto root = appHost_.RootScriptObject(); root.valid())
            (void)appHost_.InvokeScriptMethod(root, "HostShowToast",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"warning"}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{message}}}});
        return false;
    };
    const auto templateNavigationBlocked = [this] {
        return xamlInlinePreviewActive_ || ActiveRuntimeBridge().IsRunning() ||
            (!activeXamlPath_.empty() && (activeEditorMode_ != EditorContextMode::Xaml ||
             xamlStoryboardRecEnabled_ || !activePreviewVsmGroup_.empty())) ||
            (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay());
    };
    reg("xaml_open_template_original", [this, resolvePayloadXamlElemId, reportTemplate, templateNavigationBlocked,
                                        getElementNameAttr](const EditorCommandPayload& payload) {
        if (templateNavigationBlocked()) return reportTemplate("Return to Base and stop Preview before opening a template.");
        const auto& dom = xamlController_.Dom();
        const auto id = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        const auto* owner = dom.GetElement(id);
        if (!owner) return reportTemplate("Select the control that uses the template first.");
        const xaml_ops::TemplateProject project{
            assetDb_.ProjectRoot(), activeXamlPath_, xamlBuffersByPath_, xamlTemplateService_.ResourceIndex()};
        std::string error;
        const bool preferItem = payload.GetExtraBool("itemTemplate");
        auto site = project.Locate(dom, id, preferItem, &error);
        if (!site && preferItem && payload.GetExtraBool("autoTemplate") && error == "No authored template found for this control.")
            site = project.Locate(dom, id, false, &error);
        if (!site) return reportTemplate(error + " Use Edit a Copy only when you want a separate instance resource.");
        const auto oldIsolation = xamlController_.IsolatedScopeElementId();
        if (site->document == activeXamlPath_ && oldIsolation == site->templateId) return true;

        XamlTemplateReturn frame;
        frame.callerFile = activeXamlPath_;
        frame.destinationFile = site->document;
        frame.callerSelection = xaml_drag_drop::ChildPath(dom, id);
        frame.callerSourceTag = owner->rawName;
        frame.callerName = getElementNameAttr(dom, id);
        frame.callerIdentity = XamlResourceGraphIndex::DocumentIdentity(frame.callerFile, dom.SourceText());
        frame.hasCallerIsolation = oldIsolation >= 0;
        if (frame.hasCallerIsolation) frame.callerIsolation = xaml_drag_drop::ChildPath(dom, oldIsolation);
        if (site->document != activeXamlPath_) OpenXamlInTab(site->document, true);
        // OpenXamlInTab can refresh a clean tab from disk. An ID resolved in the
        // previous version is never interpreted against a newer dictionary.
        if (xamlController_.SourceText() != site->documentSource || !xamlController_.EnterIsolationScope(site->templateId)) {
            if (activeXamlPath_ != frame.callerFile) OpenXamlInTab(frame.callerFile, true);
            return reportTemplate("The template file changed while navigating. Select the control and try again.");
        }
        frame.destinationScope = xaml_drag_drop::ChildPath(xamlController_.Dom(), site->templateId);
        if (xamlTemplateReturns_.size() >= 32u) xamlTemplateReturns_.erase(xamlTemplateReturns_.begin());
        xamlTemplateReturns_.push_back(std::move(frame));
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_exit_template_scope", [this, getElementNameAttr](const EditorCommandPayload&) {
        const auto exitedScope = xamlController_.IsolatedScopeElementId();
        xamlController_.ExitIsolationScope();
        if (exitedScope >= 0 && !xamlTemplateReturns_.empty() && xamlTemplateReturns_.back().destinationFile == activeXamlPath_ &&
            xaml_drag_drop::ChildPath(xamlController_.Dom(), exitedScope) == xamlTemplateReturns_.back().destinationScope) {
            auto frame = std::move(xamlTemplateReturns_.back());
            xamlTemplateReturns_.pop_back();
            if (activeXamlPath_ != frame.callerFile) OpenXamlInTab(frame.callerFile, true);
            const auto& doc = xamlController_.Dom();
            const auto id = xaml_drag_drop::ResolveChildPath(doc, frame.callerSelection);
            const auto* owner = doc.GetElement(id);
            if (owner && owner->rawName == frame.callerSourceTag &&
                (XamlResourceGraphIndex::DocumentIdentity(frame.callerFile, doc.SourceText()) == frame.callerIdentity ||
                 (!frame.callerName.empty() && getElementNameAttr(doc, id) == frame.callerName))) {
                if (frame.hasCallerIsolation) {
                    const auto scope = xaml_drag_drop::ResolveChildPath(doc, frame.callerIsolation);
                    if (scope >= 0 && xaml_ops::NameScopeOf(doc, id) == scope) (void)xamlController_.EnterIsolationScope(scope);
                }
                xamlController_.SelectElement(id);
            }
        }
        xamlAuthoringResourceStoryboard_.clear();
        xamlStoryboardRecEnabled_ = false;
        xamlStoryboardPlaying_ = false;
        if (const auto root = appHost_.RootScriptObject(); root.valid())
            (void)appHost_.InvokeScriptMethod(root, "HostResetXamlAnimationAuthoring");
        activePreviewVsmGroup_.clear();
        activePreviewVsmState_.clear();
        activePreviewVsmGroupStates_.clear();
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        return true;
    });

    auto editTemplate = [this, resolvePayloadXamlElemId, reportTemplate, templateNavigationBlocked](const EditorCommandPayload& payload, bool item) {
        if (templateNavigationBlocked()) return reportTemplate("Return to Base and stop Preview before creating or copying a template.");
        const auto elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        const auto& dom = xamlController_.Dom();
        for (auto* target = dom.GetElement(elemId); target; target = dom.GetElement(target->parentId)) {
            if (xamlController_.IsElementLocked(target->id)) return reportTemplate("Unlock the control before changing its template.");
        }
        auto working = xamlController_.Dom();
        using Service = XamlTemplateAndResourceService;
        const xaml_ops::TemplateProject project{
            assetDb_.ProjectRoot(), activeXamlPath_, xamlBuffersByPath_, xamlTemplateService_.ResourceIndex()};
        const auto mode = payload.GetExtraBool("createNew", false) ? Service::TemplateEdit::Create : Service::TemplateEdit::Copy;
        std::int32_t templateId = -1;
        std::string err;
        if (!project.Edit(working, elemId, item, payload.textPayload, &templateId, &err, mode)) {
            return reportTemplate(err);
        }
        const std::string verb = mode == Service::TemplateEdit::Create ? "Create " : "Copy ";
        auto apply = [this, file = activeXamlPath_, elemId, templateId,
                      before = xamlController_.SourceText(), after = working.SourceText()](bool forward) {
            const auto& expected = forward ? before : after;
            const auto& text = forward ? after : before;
            if (file != activeXamlPath_) {
                auto buffer = xamlBuffersByPath_.find(ToUtf8GenericStr(file));
                if (buffer == xamlBuffersByPath_.end() || buffer->second != expected ||
                    std::find(openXamlTabs_.begin(), openXamlTabs_.end(), file) == openXamlTabs_.end()) return false;
                buffer->second = text;
                SyncDocumentTabsToUi();
                return true;
            }
            if (xamlController_.SourceText() != expected || !xamlController_.LoadSource(text)) return false;
            // Reload remaps IDs, including the lock map. Use the exact inserted
            // node, never a global key or name search.
            if (forward) (void)xamlController_.EnterIsolationScope(templateId);
            else xamlController_.SelectElement(elemId);
            return true;
        };
        if (!transactionBus_.Commit(std::make_unique<TemplatePatch>(
                verb + (item ? "ItemTemplate" : "ControlTemplate"), std::move(apply)))) return false;
        transactionBus_.BreakCoalesceChain();
        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    };
    reg("xaml_edit_template_copy", [editTemplate](const EditorCommandPayload& payload) { return editTemplate(payload, false); });
    reg("xaml_edit_data_template_copy", [editTemplate](const EditorCommandPayload& payload) { return editTemplate(payload, true); });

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

    reg("xaml_open_component_defaults", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Xaml || activeXamlPath_.empty() ||
            payload.GetExtraString("componentDocument") != ToUtf8GenericStr(activeXamlPath_)) return false;
        const auto id = resolvePayloadXamlElemId(payload, -1);
        if (id < 0 || id != xamlController_.SelectedElementId() || xamlController_.SelectedElementIds().size() != 1)
            return false;
        const auto context = xaml_components::GetPropertyContext(assetDb_.ProjectRoot(), xamlController_.Dom(), id);
        if (context.scriptRel.empty()) return false;
        EditorCommandPayload open{};
        open.assetPath = context.scriptRel;
        return ExecuteCommand("open_asset", open);
    });

    reg("xaml_expose_component_property", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Xaml || activeXamlPath_.empty() ||
            ActiveRuntimeBridge().IsRunning() ||
            payload.GetExtraString("componentDocument") != ToUtf8GenericStr(activeXamlPath_)) return false;
        const auto id = resolvePayloadXamlElemId(payload, -1);
        if (id < 0 || id != xamlController_.SelectedElementId() || xamlController_.SelectedElementIds().size() != 1)
            return false;
        std::string err;
        if (!xaml_components::ExposePropertyInScript(
                assetDb_.ProjectRoot(), xamlController_.Dom(), id,
                payload.propPath, payload.GetExtraString("propType", "string"), payload.textPayload, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "XAML", err);
            return false;
        }
        SyncXamlDesignerToUi(false);
        AppendConsoleLog(ConsoleSeverity::Info, "XAML", "Exposed component property '" + payload.propPath + "' in .rs");
        return true;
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
        if (activeXamlPath_.empty() || assetDb_.ProjectRoot().empty() ||
            std::isdigit(static_cast<unsigned char>(compName.front())) ||
            !std::all_of(compName.begin(), compName.end(), [](unsigned char ch) {
                return std::isalnum(ch) || ch == '_';
            })) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Component", "Select a project document and a valid component name.");
            return false;
        }
        const auto dir = assetDb_.ProjectRoot() / "ui" / "components";
        if (payload.GetExtraBool("uniqueName", false)) {
            const std::string base = compName;
            std::error_code ec;
            for (unsigned i = 2; std::filesystem::exists(dir / (compName + ".xaml"), ec); ++i) {
                compName = base + std::to_string(i);
            }
            if (ec) return false;
        }
        const auto file = dir / (compName + ".xaml");
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string ucXaml;
        std::string err;
        if (!XamlTemplateAndResourceService::ExtractElementToUserControl(
                working, elemId, compName, ucXaml, &err)) {
            if (!err.empty()) AppendConsoleLog(ConsoleSeverity::Warn, "Component", err);
            return false;
        }
        // Stamp once, before the asset scan, so ownership checks use exactly
        // the same bytes on first create, undo and redo.
        const auto rel = "ui/components/" + compName + ".xaml";
        const auto guid = realscript::text::AssetGuid::fromAssetPath(realscript::text::AssetGuid::normalizeAssetPath(rel));
        ucXaml = "<!-- @aero-asset guid=" + guid.toString() + " -->\n" + ucXaml;
        aero::XamlDomDocument probe;
        if (!aero::XamlDomDocument::Parse(ucXaml, probe, &err)) {
            AppendConsoleLog(ConsoleSeverity::Error, "Component", err);
            return false;
        }
        auto component = [this, file, rel, compName, owner = activeXamlPath_, bytes = std::move(ucXaml),
                          retained = false](bool forward) mutable {
            std::error_code ec;
            const auto parent = std::filesystem::weakly_canonical(file.parent_path(), ec);
            if (ec) return false;
            const auto root = std::filesystem::canonical(assetDb_.ProjectRoot(), ec);
            if (ec || parent != root / "ui" / "components") {
                AppendConsoleLog(ConsoleSeverity::Error, "Component", "Invalid component directory: " + rel);
                return false;
            }
            const bool watching = assetDb_.IsWatcherRunning();
            if (watching) assetDb_.StopBackgroundWatcher();
            bool ok = false;
            if (forward && !retained) {
                ok = CreateComponentFile(file, bytes);
            } else if (std::filesystem::is_regular_file(std::filesystem::symlink_status(file, ec)) &&
                       ReadFileUtf8(file) == bytes) {
                // Once the page has been saved the component is a dependency
                // of the on-disk page, not just a pending designer edit.
                if (!forward) {
                    retained = ReadFileUtf8(owner).find("<local:" + compName) != std::string::npos;
                }
                ok = retained || (std::find(openXamlTabs_.begin(), openXamlTabs_.end(), file) == openXamlTabs_.end() &&
                                   std::filesystem::remove(file, ec));
            }
            if (ok) (void)assetDb_.ScanWorkspace();
            if (watching) assetDb_.StartBackgroundWatcher();
            if (!ok) {
                AppendConsoleLog(ConsoleSeverity::Error, "Component",
                    (forward ? "Cannot create component; check name and permissions: "
                             : "Cannot undo: component is open, missing, or changed: ") + rel);
                return false;
            }
            if (!forward && !retained) {
                xamlBuffersByPath_.erase(ToUtf8GenericStr(file));
                xamlSavedBuffersByPath_.erase(ToUtf8GenericStr(file));
            }
            SyncAssetBrowserToUi();
            return true;
        };
        auto page = [this, owner = activeXamlPath_, before = xamlController_.SourceText(),
                     after = working.SourceText()](bool forward) {
            return ApplyXamlBufferPatch(owner, forward ? before : after, forward ? after : before);
        };
        std::vector<std::unique_ptr<IEditorCommand>> edits;
        edits.push_back(std::make_unique<TemplatePatch>("Create " + rel, std::move(component)));
        edits.push_back(std::make_unique<TemplatePatch>("Replace selection", std::move(page)));
        if (!transactionBus_.Commit(std::make_unique<BatchCompositeCommand>(
                "Make Into UserControl '" + compName + "'", std::move(edits)))) return false;
        xamlLanguageService_.IngestRawScriptSource("public class " + compName + " : UserControl {}");
        xamlLanguageService_.FinalizeSchema();
        transactionBus_.BreakCoalesceChain();
        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        AppendConsoleLog(ConsoleSeverity::Info, "Component", "Extracted reusable UserControl " + rel);
        return true;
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
        std::string rejectReason;
        if (xamlController_.ReparentOrReorderElement(elemId, newParentId, insertIdx, canvasW, canvasH, &rejectReason)) {
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncGameViewportHudToUi();
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        if (!rejectReason.empty()) {
            AppendConsoleLog(ConsoleSeverity::Warn, "XamlDesigner", rejectReason);
            if (const auto rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
                (void)appHost_.InvokeScriptMethod(rootObj, "HostShowToast",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"warning"}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{rejectReason}}}});
            }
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
            const auto recordScope = xaml_ops::NameScopeOf(working, elemId);
            std::string recordedTargetName;
            std::string undoLabel;
            std::string recErr;
            if (recordAttrDeltaToWorkingDom(
                    working, payload, elemId, "Rotation", angBuf,
                    recordedTargetName, undoLabel, recErr)) {
                if (xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), undoLabel)) {
                    reselectElementByNameAfterPatch(recordedTargetName, recordScope);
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
            const auto recordScope = xaml_ops::NameScopeOf(working, elemId);
            std::string recordedTargetName;
            std::string undoLabel;
            std::string recErr;
            bool recordedAny = false;
            auto recOne = [&](const char* prop, float val) {
                char buf[32]{};
                std::snprintf(buf, sizeof(buf), "%.2f", static_cast<double>(val));
                if (!recErr.empty()) return;
                const auto current = recordedTargetName.empty() ? elemId : FindRecordedTarget(working, recordedTargetName, recordScope);
                if (recordAttrDeltaToWorkingDom(working, payload, current, prop, buf, recordedTargetName, undoLabel, recErr)) {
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
            if (recordedAny && recErr.empty() && xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), undoLabel)) {
                reselectElementByNameAfterPatch(recordedTargetName, recordScope);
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

    reg("xaml_edit_transform_3d", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ ||
            xamlStoryboardRecEnabled_ || !activePreviewVsmGroup_.empty() || ActiveRuntimeBridge().IsRunning())
            return false;
        const auto selection = xaml_transform_3d::Inspect(xamlController_, ToUtf8GenericStr(activeXamlPath_));
        if (selection.token.empty() || selection.token != payload.GetExtraString("transform3DToken")) return false;
        auto working = xamlController_.Dom();
        if (!xaml_transform_3d::Edit(working, selection, payload.propPath, payload.textPayload)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "XAML", "3D transform needs a supported literal value; expressions stay in XAML.");
            return false;
        }
        if (working.SourceText() == xamlController_.SourceText()) return true;
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), "Edit XAML 3D Transform"))
            return false;
        transactionBus_.BreakCoalesceChain();
        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

#include "SessionXamlTransform3DGizmo.inl"

    auto xamlResourceRefusal = [this](std::string message) {
        AppendConsoleLog(ConsoleSeverity::Warn, "Resources", message);
        if (const auto root = appHost_.RootScriptObject(); root.valid()) {
            (void)appHost_.InvokeScriptMethod(root, "HostShowToast",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"warning"}}},
                 aero::UnifiedValue{aero::StringValue{message}}});
        }
        return false;
    };

    reg("xaml_apply_scoped_resource", [this, xamlResourceRefusal](const EditorCommandPayload& p) {
        const auto& dom = xamlController_.Dom();
        const auto version = XamlResourceGraphIndex::DocumentIdentity(activeXamlPath_, dom.SourceText());
        if (xamlInlinePreviewActive_ || ActiveRuntimeBridge().IsRunning() || xamlStoryboardRecEnabled_ ||
            (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay()) || p.GetExtraBool("recording", false))
            return xamlResourceRefusal("Stop preview or animation recording before applying a resource");
        if (activeEditorMode_ != EditorContextMode::Xaml || version.empty() || p.GetExtraString("document") != version)
            return xamlResourceRefusal("The XAML document changed; refresh the resource selection and try again");
        const auto id = static_cast<std::int32_t>(p.GetExtraInt("elementId", -1));
        const auto* target = dom.GetElement(id);
        const bool fromArtboardDrop = p.GetExtraBool("artboardDrop", false);
        if (!target || (!fromArtboardDrop && (id != xamlController_.SelectedElementId() || xamlController_.SelectedElementIds().size() != 1u)))
            return xamlResourceRefusal("Select one XAML element and choose its Brush or Style property");
        for (auto* owner = target; owner; owner = dom.GetElement(owner->parentId)) {
            if (xamlController_.IsElementLocked(owner->id)) return xamlResourceRefusal("The selected element is locked");
        }
        const auto& prop = p.propPath;
        const bool isStyleProp = (prop == "Style");
        if (!isStyleProp && prop != "Background" && prop != "BorderBrush" && prop != "Foreground" && prop != "Fill" && prop != "Stroke")
            return xamlResourceRefusal("Choose a supported Brush or Style property");
        const auto& index = xamlTemplateService_.ResourceIndex();
        const auto* row = index.FindByIdentity(p.GetExtraString("resourceRef"));
        if (!row) return xamlResourceRefusal("The resource row changed; select it again");
        if (isStyleProp) {
            if (row->kind != "Style" || (row->scopeLabel != "Local" && row->scopeLabel != "Merged"))
                return xamlResourceRefusal("Only local or merged Style definitions can be applied to Style");
        } else {
            const aero::ScopedXamlSemanticSchema schemaScope(&xamlLanguageService_.Schema());
            const auto reflected = xamlLanguageService_.InspectTypeSchema(target->localName);
            if (!aero::IsXamlDirectUIPropertyFor(target->localName, prop) ||
                std::none_of(reflected.properties.begin(), reflected.properties.end(), [&](const auto& field) {
                    return field.name == prop && field.kindStr == "Brush" && field.writable;
                })) return xamlResourceRefusal("This element does not expose that writable Brush property");
        }
        if (const auto authored = dom.GetAttributeValue(id, prop)) {
            const auto offset = authored->find_first_not_of(" \r\n\t");
            if (offset != std::string_view::npos && (*authored)[offset] == '{')
                return xamlResourceRefusal("The target uses a binding or resource reference. Remove it explicitly before applying another");
        }
        for (const auto child : target->children) {
            if (const auto* node = dom.GetElement(child); node && node->localName.find('.') != std::string::npos &&
                node->localName.substr(node->localName.rfind('.') + 1) == prop)
                return xamlResourceRefusal("The target already has an authored property element");
        }
        if (!isStyleProp) {
            std::string error;
            if (!XamlTemplateAndResourceService::ValidateScopedBrushReference(dom, target->id, *row, assetDb_.ProjectRoot(),
                    activeXamlPath_, xamlBuffersByPath_, index, &error)) return xamlResourceRefusal(std::move(error));
        }
        const std::string markup = "{StaticResource " + row->key + "}";
        if (!xamlController_.Session().SetAttributeFromDesigner(target->id, prop, markup))
            return xamlResourceRefusal("The property could not be patched");
        if (fromArtboardDrop) {
            xamlController_.SelectElement(target->id);
        }
        transactionBus_.BreakCoalesceChain();
        SyncXamlDesignerToUi(true);
        SyncGameViewportHudToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_update_resource_token", [this, xamlResourceRefusal](const EditorCommandPayload& payload) {
        std::string resKey = payload.propPath.empty() ? payload.GetExtraString("resourceKey") : payload.propPath;
        const std::string newVal = payload.textPayload;
        if ((newVal.size() != 4u && newVal.size() != 5u && newVal.size() != 7u && newVal.size() != 9u) ||
            newVal.front() != '#' || newVal.find_first_not_of("0123456789ABCDEFabcdef", 1) != std::string::npos)
            return xamlResourceRefusal("Expected a hexadecimal color literal");
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        std::int32_t exact = -1;
        if (const auto ref = payload.GetExtraString("resourceRef"); !ref.empty()) {
            if (xamlInlinePreviewActive_ || ActiveRuntimeBridge().IsRunning() || xamlStoryboardRecEnabled_ ||
                (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay()) || payload.GetExtraBool("recording", false))
                return xamlResourceRefusal("Stop preview or animation recording before editing a resource");
            const auto* row = xamlTemplateService_.ResourceIndex().FindByIdentity(ref);
            if (!row) return xamlResourceRefusal("The resource row changed; select it again");
            if (row->scopeLabel != "Local" || XamlResourceGraphIndex::DefinitionIdentity(
                    activeXamlPath_, working, row->elementId) != row->sourceIdentity)
                return xamlResourceRefusal("Shared definitions are read-only here. Open the source dictionary to edit it");
            resKey = row->key;
            exact = row->elementId;
        }
        if (resKey.empty()) return false;
        if (XamlTemplateAndResourceService::UpdateResourceValueInDom(working, resKey, newVal, &err, exact)) {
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
        if (!err.empty()) return xamlResourceRefusal(std::move(err));
        return false;
    });

    reg("xaml_create_resource_token", [this, xamlResourceRefusal](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ ||
            ActiveRuntimeBridge().IsRunning() || xamlStoryboardRecEnabled_)
            return xamlResourceRefusal("Stop preview or animation recording before creating a resource");
        const std::string key = payload.propPath;
        const std::string kind = payload.GetExtraString("kind", "SolidColorBrush");
        const std::string val = payload.textPayload;
        if (key.empty() || std::isdigit(static_cast<unsigned char>(key.front())) ||
            !std::all_of(key.begin(), key.end(), [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '.'; }))
            return xamlResourceRefusal("Resource key must be a valid identifier");
        aero::XamlDomDocument working = xamlController_.Dom();
        const std::int32_t rootId = working.RootElementId();
        const auto* root = working.GetElement(rootId);
        if (!root) return false;
        const bool isRdRoot = (root->localName == "ResourceDictionary");
        const std::string resTag = root->localName + ".Resources";
        std::int32_t resHostId = isRdRoot ? rootId : -1;
        if (!isRdRoot) {
            for (const std::int32_t cid : root->children) {
                if (const auto* ch = working.GetElement(cid); ch && ch->localName == resTag) {
                    resHostId = cid;
                    break;
                }
            }
        }
        if (resHostId >= 0) {
            if (const auto* hostEl = working.GetElement(resHostId)) {
                for (const std::int32_t cid : hostEl->children) {
                    if (working.GetAttributeValue(cid, "x:Key").value_or("") == key)
                        return xamlResourceRefusal("A resource with key '" + key + "' already exists in this document");
                }
            }
        }
        std::string snippet;
        if (kind == "SolidColorBrush") {
            const std::string col = val.empty() ? "#FF3B82F6" : val;
            if ((col.size() != 7u && col.size() != 9u) || col.front() != '#' ||
                col.find_first_not_of("0123456789ABCDEFabcdef", 1) != std::string::npos)
                return xamlResourceRefusal("Brush token requires a #RRGGBB or #AARRGGBB hex color");
            snippet = "<SolidColorBrush x:Key=\"" + key + "\" Color=\"" + col + "\"/>";
        } else if (kind == "Double") {
            const std::string num = val.empty() ? "14" : val;
            double parsed = 0.0;
            const auto r = std::from_chars(num.data(), num.data() + num.size(), parsed);
            if (r.ec != std::errc{} || r.ptr != num.data() + num.size() || !std::isfinite(parsed))
                return xamlResourceRefusal("Double token requires a finite numeric value");
            if (!working.FindAttribute(rootId, "xmlns:sys")) {
                (void)working.SetAttributeInPlace(rootId, "xmlns:sys", "clr-namespace:System;assembly=mscorlib");
            }
            snippet = "<sys:Double x:Key=\"" + key + "\">" + num + "</sys:Double>";
        } else if (kind == "String") {
            if (val.empty()) return xamlResourceRefusal("String token value cannot be empty");
            if (!working.FindAttribute(rootId, "xmlns:sys")) {
                (void)working.SetAttributeInPlace(rootId, "xmlns:sys", "clr-namespace:System;assembly=mscorlib");
            }
            snippet = "<sys:String x:Key=\"" + key + "\">" + aero::EncodeXmlAttributeValue(val) + "</sys:String>";
        } else {
            return xamlResourceRefusal("Unsupported resource token kind");
        }
        if (!working.FindAttribute(rootId, "xmlns:x")) {
            (void)working.SetAttributeInPlace(rootId, "xmlns:x", "http://schemas.microsoft.com/winfx/2006/xaml");
        }
        bool ok = false;
        if (resHostId >= 0) {
            ok = working.InsertChildInPlace(resHostId, snippet);
        } else {
            const std::string nl = working.SourceText().find("\r\n") != std::string::npos ? "\r\n" : "\n";
            const std::string block = "<" + resTag + ">" + nl + "        " + snippet + nl + "    </" + resTag + ">";
            ok = xaml_ops::InsertChildAtIndexInPlace(working, rootId, 0u, block, 4u, nullptr);
        }
        if (!ok || !xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), "Create Design Token '" + key + "'"))
            return xamlResourceRefusal("Failed to insert resource token");
        transactionBus_.BreakCoalesceChain();
        SyncXamlDesignerToUi(true);
        SyncGameViewportHudToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_delete_resource_token", [this, xamlResourceRefusal](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ ||
            ActiveRuntimeBridge().IsRunning() || xamlStoryboardRecEnabled_)
            return xamlResourceRefusal("Stop preview or animation recording before deleting a resource");
        const auto ref = payload.GetExtraString("resourceRef");
        const auto* row = xamlTemplateService_.ResourceIndex().FindByIdentity(ref);
        if (!row) return xamlResourceRefusal("The resource row changed; select it again");
        aero::XamlDomDocument working = xamlController_.Dom();
        if (row->scopeLabel != "Local" || XamlResourceGraphIndex::DefinitionIdentity(
                activeXamlPath_, working, row->elementId) != row->sourceIdentity)
            return xamlResourceRefusal("Shared definitions are read-only here");
        const int usageCount = XamlTemplateAndResourceService::CountResourceUsagesInDom(working, row->key);
        if (usageCount > 0 && !payload.GetExtraBool("force", false))
            return xamlResourceRefusal("Token '" + row->key + "' is still referenced (" + std::to_string(usageCount) + "x); remove usages first");
        if (!working.RemoveElementInPlace(row->elementId) ||
            !xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), "Delete Design Token '" + row->key + "'"))
            return xamlResourceRefusal("Failed to delete resource token");
        transactionBus_.BreakCoalesceChain();
        SyncXamlDesignerToUi(true);
        SyncGameViewportHudToUi();
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_set_locale_preview", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Xaml || activeXamlPath_.empty() ||
            xamlController_.IsResourceDictionaryRoot() || xamlInlinePreviewActive_ || ActiveRuntimeBridge().IsRunning() ||
            (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay())) return false;
        const auto document = ToUtf8GenericStr(activeXamlPath_);
        if (payload.GetExtraString("document") != document) return false;
        const auto change = payload.GetExtraString("change");
        if (change == "locale") {
            const auto& next = payload.textPayload;
            if (!next.empty()) {
                const auto choices = xaml_locale_preview::ListDictionaries(assetDb_);
                if (std::find(choices.begin(), choices.end(), next) == choices.end() ||
                    !xaml_locale_preview::ReadDictionary(assetDb_, next)) {
                    AppendConsoleLog(ConsoleSeverity::Warn, "XAML Locale",
                        "Could not preview the selected Language dictionary. Use a project ResourceDictionary with unique x:Key string entries.");
                    return false;
                }
            }
            xamlLocalePreviews_[document].dictionary = next;
        } else if (change == "rtl") {
            const auto value = payload.GetExtraString("rtl");
            if (value != "0" && value != "1") return false;
            xamlLocalePreviews_[document].rtl = value == "1";
        } else {
            return false;
        }
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        return true;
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
            const auto recordScope = xaml_ops::NameScopeOf(working, targetId);
            std::string recordedTargetName;
            std::string undoLabel;
            std::string recErr;
            if (recordAttrDeltaToWorkingDom(
                    working, payload, targetId, targetProp, sampledHex,
                    recordedTargetName, undoLabel, recErr)) {
                if (xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), undoLabel)) {
                    reselectElementByNameAfterPatch(recordedTargetName, recordScope);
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

    reg("xaml_set_gradient_brush", [this, drawingEditAllowed, drawingRefusal, syncDrawing](const EditorCommandPayload& p) {
        using namespace xaml_inspector_gradient;
        if (!drawingEditAllowed(p)) return drawingRefusal("Stop Preview or recording before editing an Inspector gradient.");
        const auto element = xamlController_.SelectedElementId();
        const auto& dom = xamlController_.Dom();
        if (element < 0 || element != p.GetExtraInt("elementId", -1) || p.propPath.empty()) return false;
        const auto identity = XamlResourceGraphIndex::DocumentIdentity(activeXamlPath_, dom.SourceText());
        const auto edit = Inspect(xamlController_, appHost_, identity, element, p.propPath);
        if (edit.token.empty() || edit.token != p.GetExtraString("gradientToken"))
            return drawingRefusal("The gradient selection or document changed. Reopen this brush slot.");
        const auto angle = p.GetExtraString("angleDeg");
        const auto stops = p.GetExtraString("stopsSpec");
        std::string next;
        if (edit.kind == Kind::Existing && p.GetExtraString("gradientAction") == "edit") {
            auto patch = Patch(dom, edit, stops, angle);
            if (!patch) return drawingRefusal("Keep the original stop order and geometry; use XAML source or the canvas tool for other gradient changes.");
            next = std::move(*patch);
        } else if (edit.kind == Kind::New && p.GetExtraString("gradientAction") == "create") {
            const auto newStops = ParseNew(stops);
            const auto newAngle = xaml_drawing::LiteralNumber(angle);
            if (!newStops || !newAngle || *newAngle < 0 || *newAngle >= 360)
                return drawingRefusal("Use at least two distinct, literal gradient stops.");
            aero::XamlDomDocument working = dom;
            std::string error;
            if (!XamlTemplateAndResourceService::SetGradientBrushOnElement(
                working, element, p.propPath, false, static_cast<float>(*newAngle), *newStops, &error))
                return drawingRefusal(error.empty() ? "This brush cannot be replaced safely." : error);
            next = working.SourceText();
        } else {
            return drawingRefusal("This brush is read-only in the Inspector. Edit its source or resource without replacing it.");
        }
        if (next == dom.SourceText()) return true;
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(next, "Apply Gradient " + p.propPath)) return false;
        syncDrawing();
        return true;
    });

    reg("xaml_extract_resource", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        if (elemId < 0 || payload.propPath.empty() || payload.textPayload.empty()) return false;
        const bool useDyn = payload.GetExtraBool("useDynamic", true);
        aero::XamlDomDocument working = xamlController_.Dom();
        std::string err;
        const aero::ScopedXamlSemanticSchema schemaScope(&xamlLanguageService_.Schema());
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
        const aero::ScopedXamlSemanticSchema schemaScope(&xamlLanguageService_.Schema());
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

    reg("xaml_goto_resource", [this, xamlResourceRefusal](const EditorCommandPayload& payload) {
        const auto* row = xamlTemplateService_.ResourceIndex().FindByIdentity(payload.GetExtraString("resourceRef"));
        if (!row) return xamlResourceRefusal("Choose an exact indexed definition");
        std::string error;
        if (!XamlTemplateAndResourceService::ValidateResourceRow(*row, xamlController_.Dom(), assetDb_.ProjectRoot(),
                activeXamlPath_, xamlBuffersByPath_, &error)) return xamlResourceRefusal(std::move(error));
        const auto target = U8Path(row->absPath);
        const auto line = row->line1Based;
        const auto element = row->elementId;
        const auto token = row->sourceIdentity;
        std::error_code ec;
        if (activeXamlPath_.empty() || !std::filesystem::equivalent(target, activeXamlPath_, ec))
            OpenXamlInTab(target, true);
        if (XamlResourceGraphIndex::DefinitionIdentity(activeXamlPath_, xamlController_.Dom(), element) != token)
            return xamlResourceRefusal("The resource file changed or could not be opened");
        xamlController_.SelectElement(element);
        SyncXamlDesignerToUi(false);
        if (const auto root = appHost_.RootScriptObject(); root.valid()) {
            (void)appHost_.InvokeScriptMethod(root, "HostActivateDockPane",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
            (void)appHost_.InvokeScriptMethod(root, "HostGotoXamlLine",
                {aero::UnifiedValue{static_cast<std::int64_t>(line)}, aero::UnifiedValue{static_cast<std::int64_t>(1)}});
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
            reselectElementByNameAfterPatch(prevSelName, hostId);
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
            reselectElementByNameAfterPatch(prevSelName, hostId);
            transactionBus_.BreakCoalesceChain();
            SyncXamlDesignerToUi(true);
            SyncUndoHistoryToUi();
            SyncStatusBarToUi();
            return true;
        }
        return false;
    });

#include "SessionXamlTimingCommands.inl"

    const auto syncAuthoringTarget = [this](std::string_view mode, std::string_view group,
                                               std::string_view name, bool recording) {
        if (const auto root = appHost_.RootScriptObject(); root.valid())
            (void)appHost_.InvokeScriptMethod(root, "HostSetXamlAnimationAuthoring",
                {aero::UnifiedValue{aero::StringValue{mode}}, aero::UnifiedValue{aero::StringValue{group}},
                 aero::UnifiedValue{aero::StringValue{name}}, aero::UnifiedValue{recording}});
    };
    reg("xaml_select_resource_storyboard", [this, syncAuthoringTarget, resolveActiveTemplateOrRootId](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ ||
            ActiveRuntimeBridge().IsRunning() || (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay())) return false;
        const auto& dom = xamlController_.Dom();
        const auto scope = resolveActiveTemplateOrRootId(xamlController_.SelectedElementId());
        const auto boards = XamlVsmAndStoryboardCodec::ParseStoryboardsFromDom(dom);
        const auto count = std::count_if(boards.begin(), boards.end(), [&](const auto& board) {
            return board.scopeElementId == scope && board.resourceStoryboard && board.name == payload.textPayload;
        });
        if (payload.textPayload.empty() || count != 1) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Storyboard", "Select a unique authored storyboard in the current template or document.");
            return false;
        }
        xamlAuthoringResourceStoryboard_ = payload.textPayload;
        activePreviewVsmGroup_.clear();
        activePreviewVsmState_.clear();
        activePreviewVsmGroupStates_.clear();
        xamlStoryboardPlaying_ = false;
        xamlStoryboardRecEnabled_ = true;
        syncAuthoringTarget("Storyboard", "", xamlAuthoringResourceStoryboard_, true);
        xamlBoundsDirty_ = true;
        SyncXamlDesignerToUi(false);
        SyncStatusBarToUi();
        return true;
    });
    reg("xaml_vsm_preview_state", [this, syncAuthoringTarget](const EditorCommandPayload& payload) {
        const std::string grp = payload.GetExtraString("groupName", "CommonStates");
        const std::string st = payload.textPayload;
        const bool authoringAction = payload.GetExtraBool("authoringAction");
        if (authoringAction && !st.empty() && st != "Base" &&
            (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ ||
             ActiveRuntimeBridge().IsRunning() || (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay())))
            return false;
        // Commands without a playback mode keep the original snapshot semantics.
        const bool play = !st.empty() && st != "Base" && !payload.GetExtraBool("snapInstant", true) &&
                          !payload.GetExtraBool("recording") && !xamlStoryboardRecEnabled_;
        std::string from = "Normal";
        for (const auto& entry : activePreviewVsmGroupStates_) {
            if (entry.first == grp) from = entry.second;
        }
        if (st.empty() || st == "Base") {
            xamlAuthoringResourceStoryboard_.clear();
            xamlStoryboardRecEnabled_ = false;
            xamlStoryboardPlaying_ = false;
            syncAuthoringTarget("Base", "", "", false);
            activePreviewVsmGroup_.clear();
            activePreviewVsmState_.clear();
            activePreviewVsmGroupStates_.clear();
        } else {
            if (authoringAction) {
                xamlAuthoringResourceStoryboard_.clear();
                xamlStoryboardRecEnabled_ = false;
                xamlStoryboardPlaying_ = false;
                syncAuthoringTarget("VisualState", grp, st, payload.GetExtraBool("recording"));
            }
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
        SyncXamlDesignerToUi(false, false, play ? std::string_view(st) : std::string_view{}, from);
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_edit_visual_effect", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ ||
            xamlStoryboardRecEnabled_ || !activePreviewVsmGroup_.empty() || ActiveRuntimeBridge().IsRunning())
            return false;
        const auto vfx = xaml_vfx::Inspect(xamlController_, ToUtf8GenericStr(activeXamlPath_));
        if (vfx.token.empty() || vfx.token != payload.GetExtraString("vfxToken")) return false;
        auto working = xamlController_.Dom();
        if (!xaml_vfx::Edit(working, vfx, payload.GetExtraString("vfxGroup"), payload.propPath, payload.textPayload)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "XAML", "This visual effect needs a supported literal value or must be edited in XAML source.");
            return false;
        }
        if (working.SourceText() == xamlController_.SourceText()) return true;
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), "Edit XAML Visual Effect"))
            return false;
        transactionBus_.BreakCoalesceChain();
        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

#include "SessionXamlDragDropCommands.inl"

    reg("xaml_edit_interaction", [this](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ ||
            xamlStoryboardRecEnabled_ || !activePreviewVsmGroup_.empty() || ActiveRuntimeBridge().IsRunning()) return false;
        const auto selection = xaml_interaction::Inspect(xamlController_, ToUtf8GenericStr(activeXamlPath_));
        if (selection.token.empty() || payload.GetExtraString("interactionToken") != selection.token) return false;
        const xaml_interaction::Action action{payload.GetExtraString("event"), payload.propPath,
            payload.textPayload, payload.GetExtraString("target")};
        auto working = xamlController_.Dom();
        if (!xaml_interaction::Edit(working, selection, payload.GetExtraString("operation"),
                payload.GetExtraInt("rowId", -2), action)) {
            AppendConsoleLog(ConsoleSeverity::Warn, "Interaction",
                "Check the event, literal value and unique target in the active namescope. Complex markup is source-only.");
            return false;
        }
        if (working.SourceText() == xamlController_.SourceText()) return true;
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), "Edit XAML Interaction"))
            return false;
        transactionBus_.BreakCoalesceChain();
        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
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
        const auto& dom = xamlController_.Dom();
        auto reject = [&](const char* reason) {
            AppendConsoleLog(ConsoleSeverity::Warn, "XamlBinding", reason);
            return false;
        };
        if (XamlDesignDataSynthesizer::HasPropertyElement(dom, elemId, payload.propPath)) {
            return reject("This property uses object-element syntax. Edit the binding in XAML code.");
        }
        const std::string_view original = dom.GetAttributeValue(elemId, payload.propPath).value_or("");
        const bool dialogPatch = payload.GetExtraBool("bindingPatch");
        if (dialogPatch && original != payload.GetExtraString("originalBinding")) {
            return reject("The binding changed after the builder was opened. Reopen it before applying.");
        }
        std::string_view trimmed = original;
        while (!trimmed.empty() && std::isspace(static_cast<unsigned char>(trimmed.front()))) trimmed.remove_prefix(1);
        if (trimmed.substr(0, 13) == "{MultiBinding" || trimmed.substr(0, 16) == "{PriorityBinding" ||
            trimmed.substr(0, 7) == "{x:Bind") {
            return reject("This binding uses a different markup extension. Edit it in XAML code.");
        }
        std::unordered_map<std::string, std::string> edits;
        const std::pair<const char*, const char*> keys[] = {
            {"path", "Path"}, {"mode", "Mode"}, {"fallbackValue", "FallbackValue"},
            {"stringFormat", "StringFormat"}, {"elementName", "ElementName"}, {"relativeSource", "RelativeSource"},
            {"converter", "Converter"}, {"converterParam", "ConverterParameter"}, {"updateSourceTrigger", "UpdateSourceTrigger"},
        };
        for (const auto& entry : keys) {
            if (payload.extras.count(entry.first)) edits.emplace(entry.second, payload.GetExtraString(entry.first));
        }
        if (!dialogPatch && !payload.textPayload.empty()) edits["Path"] = payload.textPayload;
        if (payload.extras.count("sourceKind")) {
            const auto source = payload.GetExtraString("sourceKind");
            if (source != "ExplicitSource") edits["Source"].clear();
            if (source != "ElementName") edits["ElementName"].clear();
            if (source != "RelativeSource") edits["RelativeSource"].clear();
        }
        const bool existingBinding = trimmed.substr(0, 8) == "{Binding";
        if (existingBinding && edits.empty()) return true;
        std::string markup;
        if (existingBinding || dialogPatch) {
            const auto patched = XamlDesignDataSynthesizer::PatchBindingMarkup(
                existingBinding ? original : std::string_view("{Binding}"), edits);
            if (!patched) return reject("The binding markup could not be parsed safely. Edit it in XAML code.");
            markup = *patched;
        } else {
            const auto path = edits.find("Path");
            if (path == edits.end() || path->second.empty()) return false;
            markup = XamlDesignDataSynthesizer::FormatBindingMarkupEx(
                path->second, edits["Mode"], edits["FallbackValue"], edits["StringFormat"],
                edits["ElementName"], edits["RelativeSource"], edits["Converter"],
                edits["ConverterParameter"], edits["UpdateSourceTrigger"]);
        }
        if (markup == original) return true;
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

    auto reportSampleDataError = [this](const std::string& error) {
        AppendConsoleLog(ConsoleSeverity::Warn, "SampleData", error);
        const auto root = appHost_.RootScriptObject();
        if (root.valid()) {
            (void)appHost_.InvokeScriptMethod(root, "HostShowToast",
                {aero::UnifiedValue{aero::StringValue{std::string_view{"warning"}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{error}}}});
        }
        SyncStatusBarToUi();
    };
    const auto currentSampleScope = [this] {
        return ToUtf8GenericStr(activeXamlPath_) + "\n" + activeDesignDataPreset_;
    };
    reg("xaml_generate_sample_data", [this, reportSampleDataError](const EditorCommandPayload&) {
        if (assetDb_.ProjectRoot().empty()) return false;
        if (activeXamlPath_.empty()) return false;
        const auto vmCands = XamlDesignDataSynthesizer::DiscoverViewModelBindingsInProject(
            assetDb_.ProjectRoot(), scriptBuffersByPath_);
        const std::string mockJson = XamlDesignDataSynthesizer::BuildPresetSampleJson(
            xamlController_.Dom(), vmCands, activeDesignDataPreset_, {}, assetDb_.ProjectRoot());
        std::filesystem::path savedPath;
        std::string err;
        if (!XamlDesignDataSynthesizer::CreateSampleDataJson(
                assetDb_.ProjectRoot(), activeXamlPath_, mockJson, &savedPath, &err, activeDesignDataPreset_)) {
            reportSampleDataError(err);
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

    reg("xaml_open_sample_data_json", [this, reportSampleDataError](const EditorCommandPayload&) {
        if (assetDb_.ProjectRoot().empty()) return false;
        if (activeXamlPath_.empty()) return false;
        std::filesystem::path targetJson =
            XamlDesignDataSynthesizer::ResolveSampleDataJsonPath(assetDb_.ProjectRoot(), activeXamlPath_, activeDesignDataPreset_);
        if (targetJson.empty()) return false;
        std::error_code ec;
        if (!std::filesystem::exists(targetJson, ec)) {
            const auto vmCands = XamlDesignDataSynthesizer::DiscoverViewModelBindingsInProject(
                assetDb_.ProjectRoot(), scriptBuffersByPath_);
            const std::string seedJson = XamlDesignDataSynthesizer::BuildPresetSampleJson(
                xamlController_.Dom(), vmCands, activeDesignDataPreset_, {}, assetDb_.ProjectRoot());
            std::string err;
            if (!XamlDesignDataSynthesizer::CreateSampleDataJson(
                    assetDb_.ProjectRoot(), activeXamlPath_, seedJson, &targetJson, &err, activeDesignDataPreset_)) {
                reportSampleDataError(err);
                return false;
            }
            AppendConsoleLog(ConsoleSeverity::Info, "SampleData",
                "Created sample dataset: " + ToUtf8GenericStr(targetJson.filename()));
        }
        if (!std::filesystem::is_regular_file(std::filesystem::symlink_status(targetJson, ec))) {
            reportSampleDataError("The sample dataset is not a regular file.");
            return false;
        }
        inspectorShowingAsset_ = false;
        inspectorShowingGraphNode_ = false;
        activeEditorMode_ = EditorContextMode::Script;
        OpenScriptInTab(targetJson, true);
        SyncStatusBarToUi();
        return true;
    });

    reg("xaml_set_sample_data_field", [this, currentSampleScope](const EditorCommandPayload& payload) {
        const std::string key = payload.propPath;
        if (key.empty() || activeEditorMode_ != EditorContextMode::Xaml || activeXamlPath_.empty() ||
            (payload.extras.count("sampleScope") && payload.GetExtraString("sampleScope") != currentSampleScope())) return false;
        const std::string val = payload.textPayload;
        const int phase = payload.extras.count("editPhase") > 0u
            ? static_cast<int>(payload.GetExtraInt("editPhase", 2))
            : (payload.editPhase > 0 ? payload.editPhase : 2);

        xamlSampleDataEnabled_ = true;
        xamlLiveSampleOverrides_[key] = val;

        // Inspector edits are temporary artboard values. Saving authored
        // sample data is a separate, explicit action in its JSON tab.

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

    reg("xaml_data_panel", [this, reportSampleDataError](const EditorCommandPayload& payload) {
        using namespace design_dataset;
        const auto op = payload.GetExtraString("operation");
        const bool inlineEdit = op == "edit" && payload.GetExtraBool("inlineEdit", false);
        const auto rejectRecord = [&](std::string_view message) {
            if (!inlineEdit) {
                reportSampleDataError(std::string(message));
                return false;
            }
            const auto shell = appHost_.RootScriptObject();
            const auto str = [](std::string_view value) { return aero::UnifiedValue{aero::StringValue{value}}; };
            if (shell.valid()) (void)appHost_.InvokeScriptMethod(shell, "HostRejectXamlDataInlineEdit",
                {str(payload.GetExtraString("sampleScope")), aero::UnifiedValue{payload.GetExtraInt("revision", -1)},
                 str(payload.GetExtraString("rowPointer")), str(message)});
            return false;
        };
        if (activeEditorMode_ != EditorContextMode::Xaml || activeXamlPath_.empty() ||
            assetDb_.ProjectRoot().empty() || xamlInlinePreviewActive_ || ActiveRuntimeBridge().IsRunning() ||
            (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay())) {
            return inlineEdit ? rejectRecord("Cannot edit sample data while the preview is running.") : false;
        }
        const auto dataset = ResolveXamlDatasetContext();
        if (dataset.ownerFile.empty()) {
            return rejectRecord("Open the shared template from its consumer to use the document dataset.");
        }
        const auto scope = ToUtf8GenericStr(dataset.ownerFile) + "\n" + activeDesignDataPreset_;
        if (payload.GetExtraString("sampleScope") != scope) {
            return rejectRecord("The active document or dataset preset changed. Reopen the Data Panel.");
        }
        const auto root = assetDb_.ProjectRoot();
        const auto snapshot = [&]() {
            XamlDatasetDraft draft;
            const auto document = dataset.ownerFile.lexically_normal().lexically_relative(root.lexically_normal());
            const auto preset = activeDesignDataPreset_;
            if (document.empty() || document.has_root_path() || *document.begin() == ".." ||
                preset.empty() || preset.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") != std::string::npos) {
                draft.error = "This document/preset has no valid dataset location.";
                return draft;
            }
            draft.target = root / "ui" / "SampleData" / document / (preset + ".json");
            // The selected target is always the document-owned authored slot.
            // An older cache, flat dataset or project preset is only a seed.
            const auto source = XamlDesignDataSynthesizer::ResolveSampleDataJsonPath(root, dataset.ownerFile, preset);
            std::error_code ec;
            const auto canonicalRoot = std::filesystem::canonical(root, ec);
            if (ec) { draft.error = "Cannot resolve the project directory."; return draft; }
            const auto safe = [&](const std::filesystem::path& file) {
                const auto rel = file.lexically_normal().lexically_relative(root.lexically_normal());
                const auto parent = std::filesystem::weakly_canonical(file.parent_path(), ec);
                return !ec && !rel.empty() && !rel.has_root_path() && *rel.begin() != ".." &&
                       parent == canonicalRoot / rel.parent_path();
            };
            if (!safe(draft.target)) {
                draft.error = "The authored dataset directory is redirected or unreadable.";
                return draft;
            }
            const auto readSeed = [&](const std::filesystem::path& path, std::optional<std::string>& out) {
                ec.clear();
                const auto status = std::filesystem::symlink_status(path, ec);
                if (ec == std::errc::no_such_file_or_directory) return true;
                if (ec) { draft.error = "The dataset could not be read."; return false; }
                if (!std::filesystem::exists(status)) return true;
                const auto actual = std::filesystem::canonical(path, ec);
                const auto relative = actual.lexically_relative(canonicalRoot);
                if (ec || relative.empty() || relative.has_root_path() || *relative.begin() == ".." ||
                    (path == draft.target && !std::filesystem::is_regular_file(status))) {
                    draft.error = "The dataset points outside this project or its authored file is redirected.";
                    return false;
                }
                if (!std::filesystem::is_regular_file(actual, ec) || ec) {
                    draft.error = "The dataset is not a regular file.";
                    return false;
                }
                const auto size = std::filesystem::file_size(actual, ec);
                if (ec || size > kMaxBytes) {
                    draft.error = "The dataset cannot be read or exceeds the Data Panel limit.";
                    return false;
                }
                std::ifstream file(actual, std::ios::binary);
                std::string input(static_cast<std::size_t>(size), '\0');
                if (!file.read(input.data(), static_cast<std::streamsize>(size)) ||
                    file.peek() != std::char_traits<char>::eof()) {
                    draft.error = "The dataset changed while reading. Reload the draft.";
                    return false;
                }
                out = std::move(input);
                return true;
            };
            std::optional<std::string> seed;
            if (!readSeed(source, seed)) return draft;
            if (seed && source == draft.target) draft.expected = *seed;
            if (!seed && !readSeed(root / "sampledata" / (preset + ".json"), seed)) return draft;
            if (!seed && !readSeed(root / "ui" / "SampleData" / (preset + ".json"), seed)) return draft;
            aero::XamlDomDocument ownerDom;
            const auto saved = xamlBuffersByPath_.find(ToUtf8GenericStr(dataset.ownerFile));
            const bool resolved = dataset.ownerFile != activeXamlPath_ && saved != xamlBuffersByPath_.end() &&
                aero::XamlDomDocument::Parse(saved->second, ownerDom);
            draft.seed = seed ? std::move(*seed) : XamlDesignDataSynthesizer::BuildPresetSampleJson(
                resolved ? ownerDom : xamlController_.Dom(), cachedXamlVmBindings_, preset);
            Index index(draft.seed);
            if (!index.Parse()) draft.invalidRaw = draft.seed;
            else draft.working = draft.seed;
            return draft;
        };
        auto it = xamlDatasetDrafts_.find(scope);
        bool updatePreview = false;
        std::string status;
        std::optional<std::string> selected;
        const bool staleRaw = op == "raw" && it != xamlDatasetDrafts_.end() &&
            (payload.GetExtraInt("revision", -1) != static_cast<std::int64_t>(it->second.revision) || !it->second.error.empty());
        if (staleRaw) {
            status = "JSON draft changed. Your pending text was not applied.";
            reportSampleDataError(status);
        } else if (op == "open" || op == "reload") {
            if (op == "reload" && (it == xamlDatasetDrafts_.end() ||
                payload.GetExtraInt("revision", -1) != static_cast<std::int64_t>(it->second.revision))) return false;
            if (it == xamlDatasetDrafts_.end() || op == "reload") {
                updatePreview = it != xamlDatasetDrafts_.end() && it->second.preview;
                auto fresh = snapshot();
                if (fresh.invalidRaw && it != xamlDatasetDrafts_.end()) {
                    fresh.working = it->second.working;
                    fresh.preview = it->second.preview && !fresh.working.empty();
                }
                fresh.revision = ++nextXamlDatasetRevision_;
                it = xamlDatasetDrafts_.insert_or_assign(scope, std::move(fresh)).first;
            }
        } else {
            if (it == xamlDatasetDrafts_.end() || !it->second.error.empty() ||
                payload.GetExtraInt("revision", -1) != static_cast<std::int64_t>(it->second.revision)) {
                return rejectRecord("The sample changed. Reopen this value before editing.");
            }
            auto& draft = it->second;
            const bool stopPreview = op == "preview" && !payload.GetExtraBool("enabled", false);
            if ((draft.invalidRaw || draft.working.empty()) && op != "raw" && op != "undo" && !stopPreview) {
                return rejectRecord("Fix the invalid JSON before saving, binding or editing records.");
            }
            const auto stage = [&](std::string bytes) {
                if (bytes == draft.working) return false;
                if (!draft.working.empty()) {
                    if (draft.undoStack.size() >= 32u) draft.undoStack.erase(draft.undoStack.begin());
                    draft.undoStack.push_back(draft.working);
                }
                draft.working = std::move(bytes);
                return true;
            };
            if (op == "raw") {
                // Keep malformed text for repair. All consumers continue to use
                // working until a complete valid object is accepted.
                std::string next = payload.textPayload;
                Index index(next);
                if (!index.Parse()) {
                    draft.invalidRaw = std::move(next);
                    status = draft.preview ? "JSON needs attention. Preview is showing the last valid draft." :
                                             "JSON needs attention before it can be used.";
                } else {
                    draft.invalidRaw.reset();
                    if (stage(std::move(next))) {
                        if (payload.GetExtraBool("autoPreview", false)) draft.preview = true;
                        updatePreview = draft.preview;
                    }
                    if (payload.extras.count("selectionPointer")) selected = payload.GetExtraString("selectionPointer");
                }
            } else if (op == "preview") {
                draft.preview = payload.GetExtraBool("enabled", false);
                updatePreview = true;
            } else if (op == "save") {
                const auto disk = snapshot();
                if (!disk.error.empty() || disk.target != draft.target || disk.expected != draft.expected ||
                    (!draft.expected && disk.seed != draft.seed)) {
                    reportSampleDataError("The dataset or its preset seed changed on disk. Reload before saving; nothing was overwritten.");
                    return false;
                }
                std::string error;
                const bool saved = draft.expected
                    ? XamlDesignDataSynthesizer::ReplaceSampleDataJson(root, draft.target, draft.working, *draft.expected, &error)
                    : XamlDesignDataSynthesizer::CreateAuthoredSampleDataJson(root, draft.target, draft.working, &error);
                if (!saved) {
                    reportSampleDataError(error);
                    return false;
                }
                draft.expected = draft.working;
                draft.seed = draft.working;
                updatePreview = draft.preview || xamlSampleDataEnabled_;
                status = "Saved document dataset.";
            } else if (op == "undo") {
                if (draft.invalidRaw) {
                    if (draft.working.empty()) {
                        reportSampleDataError("No valid draft is available. Fix the JSON or reload the file.");
                        return false;
                    }
                    draft.invalidRaw.reset();
                    status = "Restored the last valid JSON draft.";
                } else if (draft.undoStack.empty()) {
                    status = "Nothing to undo in draft.";
                } else {
                    draft.working = std::move(draft.undoStack.back());
                    draft.undoStack.pop_back();
                    updatePreview = draft.preview;
                    status = "Reverted last draft edit.";
                }
            } else if (op == "bind_control" || op == "bind_selected") {
                const auto reject = [&](std::string_view reason) {
                    reportSampleDataError(std::string(reason));
                    return false;
                };
                const auto& dom = xamlController_.Dom();
                if (payload.GetExtraString("targetToken") != XamlDatasetTargetIdentity(dataset))
                    return reject("The XAML document or template changed. Start a new binding drag.");
                Index data(draft.working);
                const auto node = payload.GetExtraInt("node", -1);
                const auto identity = payload.GetExtraString("rowPointer");
                if (!data.Parse() || node <= 0 || node >= static_cast<std::int64_t>(data.rows.size()) ||
                    identity.empty() || data.rows[static_cast<std::size_t>(node)].pointer != identity)
                    return reject("The dataset row changed. Start a new binding drag.");
                const auto& row = data.rows[static_cast<std::size_t>(node)];
                const auto rawTarget = payload.GetExtraInt("elementId", -1);
                if (rawTarget < 0 || rawTarget > static_cast<std::int64_t>(std::numeric_limits<std::int32_t>::max()))
                    return reject("Choose a visual element or an explicit container for the new control.");
                const auto targetId = static_cast<std::int32_t>(rawTarget);
                const auto* target = dom.GetElement(targetId);
                if (!target || xamlController_.IsElementLocked(targetId))
                    return reject("Select an existing unlocked visual element or container.");
                const std::string tag = target->localName;
                const auto context = InheritedDatasetPointer(dom, targetId, dataset.itemTemplate);
                if (!context)
                    return reject("This target has a different or unsupported binding context.");
                const bool itemTemplate = dataset.itemTemplate >= 0;
                const auto path = ResolveBindingPath(data, static_cast<std::size_t>(node), *context,
                                                     dataset.collectionPointer, itemTemplate);
                if (!path)
                    return reject(itemTemplate ? "Choose a field from this template's ItemsSource." :
                                    "Choose a field in this target's data context. A sample array ordinal is not a page binding.");
                const bool boolean = row.kind == Kind::Boolean;
                const bool number = row.kind == Kind::Number;
                const bool list = row.kind == Kind::List;
                const bool text = row.kind == Kind::String;
                const bool scalar = boolean || number || text;
                if (!scalar && !list) return reject("Objects and null are editable in JSON but cannot be dropped as a field.");
                if (list && itemTemplate) return reject("Nested list authoring requires an explicit XAML binding.");
                const std::string binding = path->empty() ? "{Binding}" : "{Binding " + *path + "}";
                const bool container = tag == "Grid" || tag == "Canvas" || tag == "StackPanel" ||
                    tag == "WrapPanel" || tag == "DockPanel" || tag == "UniformGrid" ||
                    tag == "Border" || tag == "ScrollViewer" || tag == "Viewbox" ||
                    tag == "UserControl" || tag == "Window" || tag == "Page";
                const bool items = tag == "ItemsControl" || tag == "ListBox" || tag == "ListView" || tag == "ComboBox";
                const std::string intent = payload.GetExtraString("bindIntent");
                if (intent != "existing" && intent != "insert")
                    return reject("Choose Bind property or Insert bound control explicitly.");
                if (intent == "existing") {
                    std::string defaultProperty;
                    if ((tag == "TextBlock" || tag == "TextBox") && scalar) defaultProperty = "Text";
                    else if ((tag == "Button" || tag == "ToggleButton" || tag == "RadioButton" || tag == "ContentControl" ||
                              tag == "Label") && scalar) defaultProperty = "Content";
                    else if (tag == "CheckBox" && (boolean || text)) defaultProperty = boolean ? "IsChecked" : "Content";
                    else if ((tag == "ProgressBar" || tag == "Slider") && number) defaultProperty = "Value";
                    else if (items && list) defaultProperty = "ItemsSource";
                    else if (tag == "Image" && text) defaultProperty = "Source";
                    else if (tag == "Expander" && text) defaultProperty = "Header";
                    std::string prop = payload.GetExtraString("targetProperty");
                    if (prop.empty()) prop = defaultProperty;
                    const bool extraToolTip = prop == "ToolTip" && scalar &&
                        (container || items || !defaultProperty.empty() || tag == "Image" || tag == "Rectangle" || tag == "Path");
                    if (prop.empty() || (prop != defaultProperty && !extraToolTip))
                        return reject("This field type cannot bind to that property.");
                    const auto existing = dom.GetAttributeValue(targetId, prop);
                    if (existing && *existing == binding) {
                        status = tag + "." + prop + " is already bound.";
                    } else {
                        const auto first = existing ? existing->find_first_not_of(" \t\r\n") : std::string_view::npos;
                        if (XamlDesignDataSynthesizer::HasPropertyElement(dom, targetId, prop) ||
                            (existing && first != std::string_view::npos && (*existing)[first] == '{'))
                            return reject("Keep the existing expression. Edit or clear it explicitly in Properties before binding another field.");
                        if (!xamlController_.Session().SetAttributeFromDesigner(targetId, prop, binding))
                            return reject("The selected property could not be bound.");
                        xamlController_.SelectElement(targetId);
                        status = "Bound " + tag + "." + prop + " to " + binding + ".";
                    }
                } else {
                    if (!container) return reject("Select an unlocked container for the new control.");
                    const auto buildSnippet = [&]() -> std::string {
                        if (boolean) return "<CheckBox IsChecked=\"" + binding + "\"/>";
                        if (number) return "<ProgressBar Minimum=\"0\" Maximum=\"100\" Value=\"" + binding + "\" Width=\"160\" Height=\"16\"/>";
                        if (list) return "<ItemsControl ItemsSource=\"" + binding + "\" Width=\"200\" Height=\"120\"/>";
                        return "<TextBlock Text=\"" + binding + "\" Foreground=\"#E5E7EB\" FontSize=\"14\"/>";
                    };
                    const auto snippet = buildSnippet();
                    const bool spatial = payload.GetExtraBool("useDropPos", false);
                    const bool inserted = spatial
                        ? xamlController_.InsertPaletteControlRect(
                            payload.xamlClickX, payload.xamlClickY, 0.0f, 0.0f, "", targetId,
                            SingleChildConflictMode::Reject, 800.0f, 600.0f, false, snippet)
                        : xamlController_.Session().InsertChildControlFromPalette(targetId, snippet);
                    if (!inserted) return reject("The selected container cannot accept a bound control.");
                    status = "Inserted a control bound to " + binding + ".";
                }
                if (draft.working != draft.seed) draft.preview = true;
                SyncXamlDesignerToUi(true);
                SyncUndoHistoryToUi();
                SyncStatusBarToUi();
            } else {
                const auto node = payload.GetExtraInt("node", -1);
                std::optional<Kind> inlineKind;
                if (inlineEdit) {
                    Index current(draft.working);
                    const auto address = payload.GetExtraString("rowPointer");
                    if (payload.GetExtraString("targetToken") != XamlDatasetTargetIdentity(dataset) ||
                        !current.Parse() || node <= 0 || node >= static_cast<std::int64_t>(current.rows.size()) ||
                        address.empty() || current.rows[static_cast<std::size_t>(node)].pointer != address) {
                        return rejectRecord("This value changed. Reopen it before editing.");
                    }
                    inlineKind = current.rows[static_cast<std::size_t>(node)].kind;
                }
                const auto to = payload.GetExtraInt("toIndex", -1);
                const auto exemplar = payload.GetExtraInt("templateRow", -1);
                std::string address;
                auto edited = node < 0 || to > static_cast<std::int64_t>(kMaxRows) ||
                    exemplar > static_cast<std::int64_t>(kMaxRows) ? std::optional<std::string>{} :
                    Edit(draft.working, static_cast<std::size_t>(node), op, payload.propPath,
                         payload.GetExtraString("kind"), payload.textPayload,
                         static_cast<int>(std::max<std::int64_t>(-1, to)),
                         static_cast<int>(std::max<std::int64_t>(-1, exemplar)), &address);
                if (!edited) {
                    if (inlineKind == Kind::Number) return rejectRecord("Enter a valid JSON number, e.g. -12.5.");
                    if (inlineKind == Kind::Boolean) return rejectRecord("Enter true or false.");
                    return rejectRecord(inlineEdit ? "This value cannot be saved in the draft." :
                        "Cannot change this record. Use a valid value, a unique key, or a row in this array.");
                }
                selected = std::move(address);
                if (stage(std::move(*edited))) {
                    if (payload.GetExtraBool("autoPreview", false)) draft.preview = true;
                    updatePreview = draft.preview;
                }
            }
            draft.revision = ++nextXamlDatasetRevision_;
        }
        if (updatePreview) {
            xamlBoundsDirty_ = true;
            SyncXamlDesignerToUi(false);
        }
        const auto shell = appHost_.RootScriptObject();
        if (!shell.valid()) return true;
        const auto& draft = it->second;
        const auto path = ToUtf8GenericStr(draft.target.lexically_relative(root));
        const auto string = [](std::string_view s) { return aero::UnifiedValue{aero::StringValue{s}}; };
        (void)appHost_.InvokeScriptMethod(shell, "HostBeginXamlDataPanel",
            {string(scope), aero::UnifiedValue{static_cast<std::int64_t>(draft.revision)}, string(path),
             string(draft.error.empty() ? status : draft.error), aero::UnifiedValue{draft.preview},
             aero::UnifiedValue{draft.invalidRaw ? *draft.invalidRaw != draft.seed : draft.working != draft.seed},
             aero::UnifiedValue{draft.expected.has_value()}});
        Index index(draft.working);
        const bool hasRecords = !draft.working.empty() && index.Parse();
        int selectedRow = -1;
        if (hasRecords && selected) {
            auto address = std::string_view(*selected);
            selectedRow = index.Find(address);
            while (selectedRow < 0 && !address.empty()) {
                address = address.substr(0, address.rfind('/'));
                selectedRow = index.Find(address);
            }
        }
        const auto& raw = draft.invalidRaw ? *draft.invalidRaw : draft.working;
        Diagnostic diagnostic{draft.error, 0, 0};
        if (draft.invalidRaw) {
            Index invalid(raw);
            (void)invalid.Parse();
            diagnostic = invalid.Error();
        }
        const auto token = XamlDatasetTargetIdentity(ResolveXamlDatasetContext());
        (void)appHost_.InvokeScriptMethod(shell, "HostXamlDataPanelJson",
            {string(raw), aero::UnifiedValue{hasRecords && !draft.invalidRaw && draft.error.empty()},
             string(diagnostic.message), aero::UnifiedValue{static_cast<std::int64_t>(diagnostic.line)},
             aero::UnifiedValue{static_cast<std::int64_t>(diagnostic.column)},
             aero::UnifiedValue{static_cast<std::int64_t>(selectedRow)}, string(token)});
        if (hasRecords) {
            for (const auto& row : index.rows) {
                const auto value = row.scalar.find('\0') == std::string::npos ? std::string_view(row.scalar) : std::string_view{};
                const auto label = row.label.find('\0') == std::string::npos ? std::string_view(row.label) : std::string_view{"[escaped key]"};
                (void)appHost_.InvokeScriptMethod(shell, "HostAddXamlDataPanelRow",
                    {string(label), string(KindName(row.kind)), string(value),
                     aero::UnifiedValue{static_cast<std::int64_t>(row.depth)},
                     aero::UnifiedValue{row.scalar.find('\0') == std::string::npos}});
                (void)appHost_.InvokeScriptMethod(shell, "HostAddXamlDataPanelRowMeta",
                    {string(row.pointer.find('\0') == std::string::npos ? std::string_view(row.pointer) : std::string_view{}),
                     aero::UnifiedValue{static_cast<std::int64_t>(row.parent)},
                     aero::UnifiedValue{static_cast<std::int64_t>(row.arrayIndex)}});
            }
        }
        (void)appHost_.InvokeScriptMethod(shell, "HostCommitXamlDataPanel");
        return true;
    });

    reg("xaml_reset_sample_data_overrides", [this, currentSampleScope](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Xaml || activeXamlPath_.empty() ||
            (payload.extras.count("sampleScope") && payload.GetExtraString("sampleScope") != currentSampleScope())) return false;
        if (xamlLiveSampleOverrides_.empty()) return true;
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
    reg("xaml_insert_rich_run", [this, resolvePayloadXamlElemId](const EditorCommandPayload& payload) {
        if (activeEditorMode_ != EditorContextMode::Xaml || ActiveRuntimeBridge().IsRunning()) return false;
        const std::int32_t elemId = resolvePayloadXamlElemId(payload, xamlController_.SelectedElementId());
        auto working = xamlController_.Dom();
        const auto* el = working.GetElement(elemId);
        if (!el || el->localName != "TextBlock") return false;
        std::string existingText;
        if (const auto t = working.GetAttributeValue(elemId, "Text"); t && !t->empty()) {
            existingText = std::string(*t);
            (void)working.RemoveAttributeInPlace(elemId, "Text", nullptr);
            (void)working.InsertChildInPlace(elemId, "<Run Text=\"" + aero::EncodeXmlAttributeValue(existingText) + "\"/>", 4u, nullptr);
        }
        const std::string runText = payload.textPayload.empty() ? "Accent" : payload.textPayload;
        if (!working.InsertChildInPlace(elemId,
                "<Run Text=\"" + aero::EncodeXmlAttributeValue(runText) + "\" Foreground=\"#FF38BDF8\" FontWeight=\"Bold\"/>",
                4u, nullptr)) return false;
        if (!xamlController_.Session().ApplySourcePatchFromDesigner(working.SourceText(), "Insert RichText Run")) return false;
        SyncXamlDesignerToUi(true);
        SyncUndoHistoryToUi();
        SyncStatusBarToUi();
        return true;
    });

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
                    ? XamlDesignDataSynthesizer::LoadSampleDataJson(assetDb_.ProjectRoot(), activeXamlPath_, nullptr, nullptr, activeDesignDataPreset_)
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
