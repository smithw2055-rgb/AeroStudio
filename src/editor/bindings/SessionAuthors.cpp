#include "SessionInternal.hpp"
#include "XamlTimelineDraftIdentity.hpp"
#include "XamlValueCurve.hpp"
#include "XamlDatasetBinding.hpp"
#include "../editors/XamlIsolatedItemPreview.hpp"
#include "../editors/XamlTemplateProject.hpp"
#include "XamlVfxAuthoring.hpp"
#include "XamlTransform3DAuthoring.hpp"
#include "XamlTransform3DGizmo.hpp"
#include "XamlInteractivityAuthoring.hpp"
#include "XamlTransform3DAnimation.hpp"
#include "XamlDragDropAuthoring.hpp"
#include "XamlPathVertexEdit.hpp"
#include "XamlNativeDrawingTools.hpp"
#include "XamlInspectorGradient.hpp"
#include "XamlLocalePreview.hpp"
#include "XamlPreviewAssetUris.hpp"
#include "../editors/XamlNameScope.hpp"
#include "../editors/XamlTimingAuthoring.hpp"
#include "../editors/XamlComponentPropertySource.hpp"
#include "MotionValueCurve.hpp"
#include "SessionXamlTrace.hpp"
#include "aero_studio/motion/RiveToMotionCompiler.hpp"
#include "aero/compiler/XmlPullLexer.hpp"
#include "aero/motion/MotionBinaryCodec.hpp"
#include "aero/render/FontAtlas.hpp"
#include "aero/render/UIResourceStore.hpp"
#include <cctype>
#include "realscript/syntax/Syntax.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <string_view>
#include <system_error>
#include <unordered_set>

namespace aero_studio {

using namespace detail;

void StudioWorkbenchSession::ApplyTimelinePreviewSample(
    std::uint64_t entityId,
    std::string_view propPath,
    float value) {
    if (ActiveRuntimeBridge().IsRunning() ||
        (externalRuntimeBridge_ && externalRuntimeBridge_->IsStartingPlay())) return;
    ClearTimelinePreviewOnContextChange();
    const auto* node = schemaDoc_.FindTreeNode(entityId);
    const std::size_t slash = propPath.find('/');
    if (!node || slash == std::string_view::npos) return;
    const auto card = propPath.substr(0, slash);
    if (std::find(node->attachedCardIds.begin(), node->attachedCardIds.end(), card) ==
        node->attachedCardIds.end()) return;
    timelinePreviewScenePath_ = activeScenePath_;
    timelinePreviewClipPath_ = activeSequencerPath_;
    timelinePreviewMode_ = static_cast<int>(activeEditorMode_);
    char buf[48]{};
    std::snprintf(buf, sizeof(buf), "%.4f", value);
    auto& property = timelinePreviewProperties_[entityId][std::string(propPath)];
    if (property == buf) return;
    property = buf;
    ++timelinePreviewRevision_;
    schemaDoc_.SendPreviewProperty(entityId, propPath, property);
}

void StudioWorkbenchSession::ClearTimelinePreview() {
    if (timelinePreviewProperties_.empty()) return;
    // The daemon uses a separate scene. Restore authored values there; the editor
    // document itself has never been mutated by these samples.
    if (timelinePreviewScenePath_ == activeScenePath_) {
        for (const auto& [entityId, properties] : timelinePreviewProperties_) {
            if (!schemaDoc_.NodeExists(entityId)) continue;
            for (const auto& [path, value] : properties) {
                (void)value;
                const auto slash = path.find('/');
                const auto field = std::string_view(path).substr(slash + 1u);
                auto authored = schemaDoc_.GetPropertyValue(entityId, std::string_view(path).substr(0u, slash), field);
                if (authored.empty()) authored = field.rfind("Scale.", 0u) == 0u ? "1" : "0";
                schemaDoc_.SendPreviewProperty(entityId, path, authored);
            }
        }
    }
    timelinePreviewProperties_.clear();
    ++timelinePreviewRevision_;
}

void StudioWorkbenchSession::ClearTimelinePreviewOnContextChange() {
    if (timelinePreviewProperties_.empty()) return;
    if (timelinePreviewMode_ != static_cast<int>(activeEditorMode_) ||
        timelinePreviewScenePath_ != activeScenePath_ ||
        timelinePreviewClipPath_ != activeSequencerPath_) {
        sequencerEditor_.Pause();
        ClearTimelinePreview();
    }
}

bool StudioWorkbenchSession::TryAutoKeyPropertyCommit(
    std::uint64_t entityId,
    std::string_view propPath,
    float floatVal) {
    if (!sequencerEditor_.IsAutoKeyEnabled() || entityId == 0u || propPath.empty()) {
        return false;
    }
    const bool added = sequencerEditor_.OnPropertyMutated(entityId, propPath, floatVal);
    if (added) {
        transactionBus_.BreakCoalesceChain();
        SyncSequencerToUi();
    }
    return added;
}

void StudioWorkbenchSession::SyncVisualGraphToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const VisualGraphDomain dom = graphEditor_.Domain();
    const int domIdx = static_cast<int>(dom);
    const char* domLabel = (dom == VisualGraphDomain::BehaviorTree)
        ? "BT"
        : (dom == VisualGraphDomain::ShaderGraph ? "Shader" : "FSM");
    const bool showShaderPreview = (dom == VisualGraphDomain::ShaderGraph);

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetGraphDomain",
        {aero::UnifiedValue{static_cast<std::int64_t>(domIdx)},
         aero::UnifiedValue{aero::StringValue{std::string_view{domLabel}}},
         aero::UnifiedValue{showShaderPreview}});
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearStateGraph");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearGraphNodeCatalog");
    for (const auto& catEntry : VisualGraphEditorController::NodeCatalog(dom)) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddGraphNodeCatalogItem",
            {aero::UnifiedValue{aero::StringValue{std::string_view{catEntry.kind}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{catEntry.displayName}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{catEntry.category}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{catEntry.description}}}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitGraphNodeCatalog");

    const auto viewNodes = graphEditor_.BuildViewNodes();
    const auto viewLinks = graphEditor_.BuildViewLinks();

    std::unordered_map<std::string, const VisualGraphViewNode*> nodeMap;
    nodeMap.reserve(viewNodes.size());
    for (const auto& vn : viewNodes) {
        nodeMap[vn.id] = &vn;
    }

    auto joinPins = [](const std::vector<std::string>& pins) -> std::string {
        std::string out;
        for (std::size_t i = 0u; i < pins.size(); ++i) {
            if (i > 0u) out.push_back(',');
            out += pins[i];
        }
        return out;
    };

    for (const auto& vn : viewNodes) {
        const char* accentToken = "Theme.Accent";
        if (vn.isActiveRuntime) {
            accentToken = "Theme.Success";
        } else if (vn.isInitial) {
            accentToken = "Theme.Info";
        } else if (dom == VisualGraphDomain::BehaviorTree) {
            if (vn.category == "Selector") accentToken = "Theme.Accent";
            else if (vn.category == "Sequence") accentToken = "Theme.Info";
            else if (vn.category == "Condition") accentToken = "Theme.Warning";
            else accentToken = "Theme.Success";
        } else if (dom == VisualGraphDomain::ShaderGraph) {
            if (vn.category == "Output") accentToken = "Theme.Danger";
            else if (vn.category == "Math") accentToken = "Theme.Purple";
            else if (vn.category == "Constant") accentToken = "Theme.Success";
            else accentToken = "Theme.Accent";
        }

        const std::string insCsv = joinPins(vn.inputs);
        const std::string outsCsv = joinPins(vn.outputs);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddVisualGraphNode",
            {aero::UnifiedValue{aero::StringValue{std::string_view{vn.id}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{vn.title}}},
             aero::UnifiedValue{aero::FloatValue{vn.x}},
             aero::UnifiedValue{aero::FloatValue{vn.y}},
             aero::UnifiedValue{aero::StringValue{std::string_view{insCsv}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{outsCsv}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{accentToken}}},
             aero::UnifiedValue{vn.isActiveRuntime}});
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetLastGraphNodeCategory",
            {aero::UnifiedValue{aero::StringValue{std::string_view{vn.category}}},
             aero::UnifiedValue{vn.isInitial}});
    }

    for (const auto& vl : viewLinks) {
        int fromPinIdx = 0;
        int toPinIdx = 0;
        if (const auto it = nodeMap.find(vl.fromNodeId); it != nodeMap.end()) {
            const auto& outs = it->second->outputs;
            for (std::size_t i = 0u; i < outs.size(); ++i) {
                if (outs[i] == vl.fromPin) {
                    fromPinIdx = static_cast<int>(i);
                    break;
                }
            }
        }
        if (const auto it = nodeMap.find(vl.toNodeId); it != nodeMap.end()) {
            const auto& ins = it->second->inputs;
            for (std::size_t i = 0u; i < ins.size(); ++i) {
                if (ins[i] == vl.toPin) {
                    toPinIdx = static_cast<int>(i);
                    break;
                }
            }
        }
        const char* wireToken = vl.isHotRuntime ? "Theme.Warning" : "Theme.AccentHover";
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddVisualGraphLink",
            {aero::UnifiedValue{aero::StringValue{std::string_view{vl.fromNodeId}}},
             aero::UnifiedValue{static_cast<std::int64_t>(fromPinIdx)},
             aero::UnifiedValue{aero::StringValue{std::string_view{vl.toNodeId}}},
             aero::UnifiedValue{static_cast<std::int64_t>(toPinIdx)},
             aero::UnifiedValue{aero::StringValue{std::string_view{wireToken}}},
             aero::UnifiedValue{vl.isHotRuntime}});
    }

    std::string selCsv;
    for (std::size_t si = 0u; si < selectedGraphNodeIds_.size(); ++si) {
        if (si > 0u) selCsv.push_back(',');
        selCsv += selectedGraphNodeIds_[si];
    }
    if (selCsv.empty() && !selectedGraphNodeId_.empty()) {
        selCsv = selectedGraphNodeId_;
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetSelectedGraphNodes",
        {aero::UnifiedValue{aero::StringValue{std::string_view{selectedGraphNodeId_}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{selCsv}}}});

    if (showShaderPreview) {
        RenderShaderPreviewAndPublishTexture();
    }
}

void StudioWorkbenchSession::RenderShaderPreviewAndPublishTexture() {
    if (graphEditor_.Domain() != VisualGraphDomain::ShaderGraph) return;
    std::vector<std::uint8_t> rgba;
    std::string err;
    const float elapsedSec = static_cast<float>(frameCounter_) * (1.0f / 60.0f);
    if (graphEditor_.RenderShaderPreviewRgba(240u, 240u, rgba, elapsedSec, 25.0f, &err)) {
        (void)PublishCpuRgbaTexture(appHost_, "viewport://shader_preview", 240u, 240u, std::move(rgba));
    }
}

bool StudioWorkbenchSession::RefreshXamlVisualBounds() {
    if (xamlController_.Dom().ElementCount() == 0u) return false;

    aero::VisualNodeId previewRoot{};
    if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
        xamlCanvasHostNodeId_ = ResolveScriptElementVisualNode(appHost_, rootObj, "XamlLiveCanvasHost");
    }
    if (xamlCanvasHostNodeId_.IsValid() && appHost_.World().IsAlive(xamlCanvasHostNodeId_)) {
        if (const auto* hostNode = appHost_.World().GetNode(xamlCanvasHostNodeId_)) {
            for (const auto cid : hostNode->children) {
                if (cid.IsValid() && appHost_.World().IsAlive(cid)) {
                    previewRoot = cid;
                    break;
                }
            }
        }
    }

    // Ensure freshly mounted preview subtrees or toggled Visibility attributes have up-to-date
    // layout rects before we read them (without waiting for the next frame's render pass).
    if (previewRoot.IsValid() && appHost_.World().IsAlive(previewRoot)) {
        const auto* pNode = appHost_.World().GetNode(previewRoot);
        const bool needsLayout = appHost_.World().HasLayoutOrTransformDirty() ||
            (pNode != nullptr && !pNode->layout.hasValidArrange);
        if (needsLayout) {
            float vpW = static_cast<float>(std::max<std::uint32_t>(1u, appHost_.Config().viewportWidth));
            float vpH = static_cast<float>(std::max<std::uint32_t>(1u, appHost_.Config().viewportHeight));
            if (appHost_.WindowHost().IsInitialized() && !appHost_.WindowHost().IsHeadless() &&
                appHost_.WindowHost().Width() > 0u && appHost_.WindowHost().Height() > 0u) {
                const float dpi = std::max(0.25f, appHost_.WindowHost().DpiScale());
                vpW = static_cast<float>(appHost_.WindowHost().Width()) / dpi;
                vpH = static_cast<float>(appHost_.WindowHost().Height()) / dpi;
            }
            appHost_.World().UpdateLayout(vpW, vpH);
        }
    }

    bool usedLiveBounds = false;
    if (previewRoot.IsValid()) {
        const std::size_t synced = xamlController_.SyncVisualBoundsFromAppHost(
            appHost_, previewRoot, xamlCanvasHostNodeId_);
        if (synced > 0u) {
            std::size_t validRectCount = 0u;
            for (const auto& b : xamlController_.ElementBounds()) {
                if (b.width > 1.0f && b.height > 1.0f) {
                    ++validRectCount;
                }
            }
            usedLiveBounds = (validRectCount > 0u);
        } else {
            // If the root element itself is intentionally hidden/collapsed, empty bounds are accurate.
            const std::int32_t rootId = xamlController_.IsolatedScopeElementId() >= 0
                ? xamlController_.IsolatedScopeElementId()
                : xamlController_.Dom().RootElementId();
            if (rootId >= 0 && !xamlController_.IsElementEffectivelyVisible(rootId)) {
                usedLiveBounds = true;
            }
        }
    }
    if (!usedLiveBounds) {
        float fallbackW = 420.0f;
        float fallbackH = 360.0f;
        if (xamlCanvasHostNodeId_.IsValid() && appHost_.World().IsAlive(xamlCanvasHostNodeId_)) {
            const float hw = appHost_.World().GetLayoutRectScalar(xamlCanvasHostNodeId_, aero::VisualLayoutRectQuery::Width);
            const float hh = appHost_.World().GetLayoutRectScalar(xamlCanvasHostNodeId_, aero::VisualLayoutRectQuery::Height);
            if (hw > 40.0f) fallbackW = hw;
            if (hh > 40.0f) fallbackH = hh;
        }
        (void)xamlController_.ComputeFallbackVisualBounds(fallbackW, fallbackH);
    }
    return usedLiveBounds;
}

std::string StudioWorkbenchSession::BuildActiveXamlPreviewMarkup(std::string_view liveGroup) const {
    const std::string& rawSrc = xamlController_.SourceText();
    if (rawSrc.empty()) return rawSrc;
    const auto isoScopeId = xamlController_.IsolatedScopeElementId();
    if (isoScopeId < 0 && xamlController_.IsResourceDictionaryRoot()) {
        // Standalone dictionaries belong to the gallery. XamlReader.Parse would
        // otherwise merge a declared or namespace-prefixed root into the app.
        // Keep this nonempty so the shell does not fall back to authored markup.
        return "<!-- ResourceDictionary: gallery only -->";
    }

    const auto& baseDom = xamlController_.Dom();
    bool isolatedItem = false;
    const auto previewScope = isoScopeId >= 0 ? isoScopeId : xamlController_.SelectedElementId();
    std::string workingXaml = rawSrc;
    if (!liveGroup.empty()) {
        // Keep the live group's base values intact. Baking its destination before
        // GoTo would erase the start sample; orthogonal groups remain visible.
        auto others = activePreviewVsmGroupStates_;
        others.erase(std::remove_if(others.begin(), others.end(),
            [liveGroup](const auto& pair) { return pair.first == liveGroup; }), others.end());
        workingXaml = XamlVsmAndStoryboardCodec::BuildPreviewXamlForVisualStates(baseDom, others, previewScope);
    } else if (!activePreviewVsmGroupStates_.empty()) {
        workingXaml = XamlVsmAndStoryboardCodec::BuildPreviewXamlForVisualStates(
            baseDom, activePreviewVsmGroupStates_, previewScope);
    } else if (!activePreviewVsmState_.empty() &&
               activePreviewVsmState_ != "Normal" &&
               activePreviewVsmState_ != "Base") {
        workingXaml = XamlVsmAndStoryboardCodec::BuildPreviewXamlForVisualState(
            baseDom, activePreviewVsmGroup_, activePreviewVsmState_, previewScope);
    }

    if (isoScopeId >= 0) {
        aero::XamlDomDocument isoDom;
        if (aero::XamlDomDocument::Parse(workingXaml, isoDom, nullptr)) {
            std::int32_t targetIsoId = -1;
            if (isoDom.GetElement(isoScopeId) != nullptr &&
                isoDom.ElementCount() == baseDom.ElementCount()) {
                targetIsoId = isoScopeId;
            } else if (const auto* origEl = baseDom.GetElement(isoScopeId)) {
                if (const auto xk = baseDom.GetAttributeValue(isoScopeId, "x:Key"); xk && !xk->empty()) {
                    for (const auto& cand : isoDom.Elements()) {
                        if (const auto ck = isoDom.GetAttributeValue(cand.id, "x:Key"); ck && *ck == *xk) {
                            targetIsoId = cand.id;
                            break;
                        }
                    }
                }
                if (targetIsoId < 0) {
                    if (const auto xn = baseDom.GetAttributeValue(isoScopeId, "x:Name"); xn && !xn->empty()) {
                        targetIsoId = isoDom.FindElementByName(*xn);
                    }
                }
                if (targetIsoId < 0) {
                    const std::string origTag = origEl->localName.empty() ? origEl->rawName : origEl->localName;
                    for (const auto& cand : isoDom.Elements()) {
                        const std::string cTag = cand.localName.empty() ? cand.rawName : cand.localName;
                        if (cTag == origTag) {
                            targetIsoId = cand.id;
                            break;
                        }
                    }
                }
            }

            if (const auto* isoEl = isoDom.GetElement(targetIsoId)) {
                const std::string isoTag = isoEl->localName.empty() ? isoEl->rawName : isoEl->localName;
                isolatedItem = isoTag == "DataTemplate";
                std::unordered_map<std::string, std::string> styleSetterDefaults = {
                    {"Background", "#FF1E293B"},
                    {"Foreground", "#FFF8FAFC"},
                    {"BorderBrush", "#FF475569"},
                    {"BorderThickness", "1"},
                    {"Padding", "12,6"},
                    {"CornerRadius", "6"},
                    {"Content", "Template Preview"},
                };
                for (std::int32_t p = isoEl->parentId, depth = 0; p >= 0 && depth < 6; ++depth) {
                    const auto* pEl = isoDom.GetElement(p);
                    if (!pEl) break;
                    const std::string pTag = pEl->localName.empty() ? pEl->rawName : pEl->localName;
                    if (pTag == "Style") {
                        for (const std::int32_t sc : pEl->children) {
                            const auto* sEl = isoDom.GetElement(sc);
                            if (!sEl) continue;
                            const std::string sTag = sEl->localName.empty() ? sEl->rawName : sEl->localName;
                            if (sTag == "Setter") {
                                const auto sp = isoDom.GetAttributeValue(sc, "Property");
                                const auto sv = isoDom.GetAttributeValue(sc, "Value");
                                if (sp && sv && !sp->empty() && !sv->empty()) {
                                    styleSetterDefaults[std::string(*sp)] = std::string(*sv);
                                }
                            }
                        }
                        break;
                    }
                    p = pEl->parentId;
                }

                std::int32_t visualSubtreeRoot = targetIsoId;
                if (isoTag == "ControlTemplate" || isoTag == "DataTemplate") {
                    visualSubtreeRoot = -1;
                    for (const std::int32_t cid : isoEl->children) {
                        const auto* ch = isoDom.GetElement(cid);
                        if (!ch) continue;
                        const std::string cTag = ch->localName.empty() ? ch->rawName : ch->localName;
                        if (cTag.find('.') != std::string::npos ||
                            cTag == "VisualStateGroup" || cTag == "Trigger" || cTag == "DataTrigger") {
                            continue;
                        }
                        visualSubtreeRoot = cid;
                        break;
                    }
                }

                if (visualSubtreeRoot >= 0) {
                    std::string snippet = xaml_ops::ExtractElementNormalizedSnippet(isoDom, visualSubtreeRoot);
                    if (!snippet.empty()) {
                        // Only substitute attributes in this template, not comments, nested
                        // templates or literal text. Local values outrank style setters.
                        if (isoTag == "ControlTemplate" && snippet.find("{TemplateBinding") != std::string::npos) {
                            const aero::XamlDomElement* host = nullptr;
                            const auto type = XamlTemplateAndResourceService::ResolveTemplateTargetType(isoDom, targetIsoId);
                            for (const auto& candidate : isoDom.Elements()) {
                                if (candidate.id == targetIsoId || (!type.empty() && candidate.localName != type &&
                                    !isoDom.FindAttribute(candidate.id, "Template") && !isoDom.FindAttribute(candidate.id, "Style"))) continue;
                                if (XamlTemplateAndResourceService::ResolveAuthoredTemplate(isoDom, candidate.id, false) != targetIsoId)
                                    continue;
                                if (host) { host = nullptr; break; } // no unique instance to sample
                                host = &candidate;
                            }
                            if (host) {
                                for (const auto& attr : host->attributes) {
                                    if (attr.prefix.empty() && !attr.value.empty() && attr.value.front() != '{')
                                        styleSetterDefaults[attr.rawName] = attr.value;
                                }
                            }
                            aero::XamlDomDocument visual;
                            if (aero::XamlDomDocument::Parse(snippet, visual, nullptr)) {
                                std::vector<aero::XamlTextPatch> patches;
                                for (const auto& node : visual.Elements()) {
                                    if (xaml_ops::NameScopeOf(visual, node.id) != visual.RootElementId()) continue;
                                    for (const auto& attr : node.attributes) {
                                        const auto& expr = attr.value;
                                        constexpr std::string_view prefix = "{TemplateBinding";
                                        if (expr.size() <= prefix.size() || expr.compare(0, prefix.size(), prefix) != 0 ||
                                            expr.back() != '}' || !std::isspace(static_cast<unsigned char>(expr[prefix.size()]))) continue;
                                        const auto first = expr.find_first_not_of(" \t\r\n", prefix.size());
                                        const auto last = expr.find_first_of(" ,}\r\n\t", first);
                                        if (first == std::string::npos || last <= first) continue;
                                        auto name = expr.substr(first, last - first);
                                        if (name.rfind("Property=", 0) == 0) name.erase(0, 9);
                                        const auto it = styleSetterDefaults.find(name);
                                        // Without a known value use the property's default, not a fabricated "1".
                                        auto patch = it == styleSetterDefaults.end()
                                            ? visual.BuildRemoveAttributePatch(node.id, attr.rawName)
                                            : visual.BuildSetAttributePatch(node.id, attr.rawName, it->second);
                                        if (patch) patches.push_back(std::move(*patch));
                                    }
                                }
                                snippet = aero::XamlDomDocument::ApplyPatches(snippet, std::move(patches));
                            }
                        }

                        // Recreate the extracted subtree's original namespace context.
                        // Aliases declared on Window/ResourceDictionary (Toolkit, 3D,
                        // custom controls) are part of the isolated template too.
                        if (aero::XamlDomDocument visual; aero::XamlDomDocument::Parse(snippet, visual) && visual.RootElementId() >= 0) {
                            const auto root = visual.RootElementId();
                            std::unordered_set<std::string> declaredHere;
                            for (const auto& attr : visual.GetElement(root)->attributes)
                                if (attr.rawName == "xmlns" || attr.prefix == "xmlns") declaredHere.insert(attr.rawName);
                            for (const auto* owner = isoDom.GetElement(visualSubtreeRoot); owner; owner = isoDom.GetElement(owner->parentId)) {
                                for (const auto& attr : owner->attributes) {
                                    if ((attr.rawName == "xmlns" || attr.prefix == "xmlns") && declaredHere.insert(attr.rawName).second)
                                        (void)visual.SetAttributeInPlace(root, attr.rawName, attr.value, nullptr);
                                }
                            }
                            if (declaredHere.insert("xmlns").second)
                                (void)visual.SetAttributeInPlace(root, "xmlns", "http://schemas.microsoft.com/winfx/2006/xaml/presentation", nullptr);
                            if (declaredHere.insert("xmlns:x").second)
                                (void)visual.SetAttributeInPlace(root, "xmlns:x", "http://schemas.microsoft.com/winfx/2006/xaml", nullptr);
                            snippet = visual.SourceText();
                        }
                        workingXaml = std::move(snippet);
                    }
                }
            }
        }
    }

    const auto sampleFor = [&](const auto& ownerFile, const auto& ownerDom) {
        const auto draftScope = ToUtf8GenericStr(ownerFile) + "\n" + activeDesignDataPreset_;
        const auto draft = xamlDatasetDrafts_.find(draftScope);
        if (draft != xamlDatasetDrafts_.end() && draft->second.preview) return std::pair{draft->second.working, true};
        if (!xamlSampleDataEnabled_) return std::pair{std::string{}, false};
        std::string authoredSample;
        if (!assetDb_.ProjectRoot().empty() && !ownerFile.empty())
            authoredSample = XamlDesignDataSynthesizer::LoadSampleDataJson(
                assetDb_.ProjectRoot(), ownerFile, nullptr, nullptr, activeDesignDataPreset_);
        auto json = XamlDesignDataSynthesizer::BuildPresetSampleJson(
            ownerDom, cachedXamlVmBindings_, activeDesignDataPreset_, authoredSample, assetDb_.ProjectRoot());
        if (ownerFile == activeXamlPath_ && !xamlLiveSampleOverrides_.empty())
            json = XamlDesignDataSynthesizer::MergeOverridesIntoSampleJson(json, xamlLiveSampleOverrides_);
        return std::pair{std::move(json), true};
    };

    std::optional<std::string> itemPreview;
    if (isolatedItem) {
        const auto scopePath = xaml_drag_drop::ChildPath(baseDom, isoScopeId);
        const XamlTemplateReturn* origin = nullptr;
        for (auto it = xamlTemplateReturns_.rbegin(); it != xamlTemplateReturns_.rend(); ++it) {
            if (it->destinationFile == activeXamlPath_ && it->destinationScope == scopePath) { origin = &*it; break; }
        }
        if (origin) {
            aero::XamlDomDocument caller;
            const auto callerKey = ToUtf8GenericStr(origin->callerFile);
            const auto inMemory = xamlBuffersByPath_.find(callerKey);
            const bool local = origin->callerFile == activeXamlPath_;
            if (local || (inMemory != xamlBuffersByPath_.end() && aero::XamlDomDocument::Parse(inMemory->second, caller))) {
                const auto& consumerDoc = local ? baseDom : caller;
                const auto consumerId = xaml_drag_drop::ResolveChildPath(consumerDoc, origin->callerSelection);
                if (const auto* consumer = consumerDoc.GetElement(consumerId);
                    consumer && consumer->rawName == origin->callerSourceTag &&
                    ((!origin->callerName.empty() && consumerDoc.FindElementByName(origin->callerName) == consumerId) ||
                     XamlResourceGraphIndex::DocumentIdentity(origin->callerFile, consumerDoc.SourceText()) == origin->callerIdentity)) {
                    const auto [json, enabled] = sampleFor(origin->callerFile, consumerDoc);
                    if (enabled) itemPreview = xaml_ops::BuildIsolatedItemPreview(workingXaml, consumerDoc, consumerId, json);
                }
            }
        } else {
            // Copies or direct local-template navigation may have a single
            // unambiguous consumer. Never borrow a row from a different list.
            std::int32_t soleConsumer = -1;
            for (const auto& node : baseDom.Elements()) {
                if (!baseDom.FindAttribute(node.id, "ItemsSource") ||
                    XamlTemplateAndResourceService::ResolveAuthoredTemplate(baseDom, node.id, true) != isoScopeId) continue;
                if (soleConsumer >= 0) { soleConsumer = -1; break; }
                soleConsumer = node.id;
            }
            if (soleConsumer >= 0) {
                const auto [json, enabled] = sampleFor(activeXamlPath_, baseDom);
                if (enabled) itemPreview = xaml_ops::BuildIsolatedItemPreview(workingXaml, baseDom, soleConsumer, json);
            }
        }
    }

    std::string previewOut;
    if (isolatedItem) {
        previewOut = itemPreview ? std::move(*itemPreview) :
            XamlDesignDataSynthesizer::BuildDesignTimePreviewXaml(workingXaml, {}, false);
    } else {
        const auto [json, enabled] = sampleFor(activeXamlPath_, baseDom);
        const xaml_ops::TemplateProject project{
            assetDb_.ProjectRoot(), activeXamlPath_, xamlBuffersByPath_, xamlTemplateService_.ResourceIndex()};
        const auto projectPreviewTemplate = [&](const aero::XamlDomDocument& page, std::int32_t consumer) {
            const auto* control = page.GetElement(consumer);
            if (!control) return std::string{};
            const bool content = control->localName == "ContentControl";
            const bool scalarControl = control->localName == "Control";
            const bool fullTemplate = content || scalarControl;
            const auto site = content ? project.LocateContent(page, consumer) :
                scalarControl ? project.LocatePreviewControlTemplate(page, consumer) :
                project.Locate(page, consumer, true, nullptr);
            aero::XamlDomDocument dictionary;
            if (!site || (!fullTemplate && site->document == activeXamlPath_) ||
                !aero::XamlDomDocument::Parse(site->documentSource, dictionary)) return std::string{};
            const auto* tpl = dictionary.GetElement(site->templateId);
            if (!tpl || tpl->localName != (scalarControl ? "ControlTemplate" : "DataTemplate"))
                return std::string{};
            const auto* visual = fullTemplate ? tpl : nullptr;
            if (!fullTemplate) for (const auto id : tpl->children) {
                const auto* child = dictionary.GetElement(id);
                if (child && child->localName.find('.') == std::string::npos) { visual = child; break; }
            }
            if (!visual) return std::string{};
            auto snippet = xaml_ops::ExtractElementNormalizedSnippet(dictionary, visual->id);
            aero::XamlDomDocument mounted;
            if (!aero::XamlDomDocument::Parse(snippet, mounted) || mounted.RootElementId() < 0)
                return std::string{};
            std::unordered_set<std::string> names;
            for (const auto& attr : visual->attributes) names.insert(attr.rawName);
            for (const auto* owner = visual; owner; owner = dictionary.GetElement(owner->parentId)) {
                if (dictionary.FindAttribute(owner->id, "xml:base")) return std::string{};
                if (owner == visual) continue;
                for (const auto& attr : owner->attributes) {
                    if ((attr.rawName == "xmlns" || attr.prefix == "xmlns") && names.insert(attr.rawName).second)
                        (void)mounted.SetAttributeInPlace(mounted.RootElementId(), attr.rawName, attr.value, nullptr);
                }
            }
            if (scalarControl) {
                for (std::int32_t id = 0; static_cast<std::size_t>(id) < mounted.ElementCount(); ++id) {
                    if (mounted.GetElement(id)->localName != "TextBlock" ||
                        xaml_ops::NameScopeOf(mounted, id) != mounted.RootElementId()) continue;
                    for (const auto& [property, value] : site->previewTypography) {
                        if (!mounted.FindAttribute(id, property))
                            (void)mounted.SetAttributeInPlace(id, property, value, nullptr);
                    }
                }
            }
            // Literals authored in the dictionary remain dictionary-relative;
            // sample-bound asset strings are inserted later and remain page/project-relative.
            return xaml_preview_assets::Rewrite(mounted.SourceText(), project.root, site->document, true);
        };
        previewOut = XamlDesignDataSynthesizer::BuildDesignTimePreviewXaml(
            workingXaml, json, enabled, projectPreviewTemplate);
    }

    // Apply non-destructive Artboard Theme Dictionary override if active (`BuiltIn:*` or project `.xaml` dictionary)
    if (!activePreviewThemeDictPath_.empty() && activePreviewThemeDictPath_ != "Default") {
        std::unordered_map<std::string, std::string> themeBrushOverrides;
        if (activePreviewThemeDictPath_ == "BuiltIn:Light") {
            themeBrushOverrides = {
                {"Theme.BgDeep", "#FFF1F5F9"}, {"Theme.BgCanvas", "#FFF8FAFC"},
                {"Theme.BgPanel", "#FFFFFFFF"}, {"Theme.BgSurface", "#FFF1F5F9"},
                {"Theme.BgCard", "#FFFFFFFF"}, {"Theme.TextPrimary", "#FF0F172A"},
                {"Theme.TextSecondary", "#FF334155"}, {"Theme.Border", "#FFCBD5E1"},
                {"Theme.Accent", "#FF2563EB"}, {"#FF0B1120", "#FFF8FAFC"}, {"#FF1E293B", "#FFE2E8F0"}
            };
        } else if (activePreviewThemeDictPath_ == "BuiltIn:CyberNeon") {
            themeBrushOverrides = {
                {"Theme.BgDeep", "#FF090414"}, {"Theme.BgCanvas", "#FF0F0722"},
                {"Theme.BgPanel", "#FF170B33"}, {"Theme.BgSurface", "#FF211047"},
                {"Theme.Accent", "#FFF43F5E"}, {"Theme.Cyan", "#FF00F5D4"},
                {"#FF0B1120", "#FF0D061F"}, {"#FF1E293B", "#FF1E0E3F"}
            };
        } else if (activePreviewThemeDictPath_ == "BuiltIn:HighContrast") {
            themeBrushOverrides = {
                {"Theme.BgDeep", "#FF000000"}, {"Theme.BgCanvas", "#FF000000"},
                {"Theme.BgPanel", "#FF0A0A0A"}, {"Theme.TextPrimary", "#FFFFFFFF"},
                {"Theme.Accent", "#FFFFFF00"}, {"Theme.Border", "#FFFFFFFF"},
                {"#FF0B1120", "#FF000000"}, {"#FF1E293B", "#FF0A0A0A"}
            };
        } else if (!assetDb_.ProjectRoot().empty()) {
            const std::filesystem::path dictAbs = assetDb_.ProjectRoot() / U8Path(activePreviewThemeDictPath_);
            const std::string dictTxt = ReadFileUtf8(dictAbs);
            aero::XamlDomDocument dictDom;
            if (!dictTxt.empty() && aero::XamlDomDocument::Parse(dictTxt, dictDom, nullptr)) {
                for (const auto& el : dictDom.Elements()) {
                    const auto k = dictDom.GetAttributeValue(el.id, "x:Key");
                    const auto col = dictDom.GetAttributeValue(el.id, "Color");
                    if (k && col && !k->empty() && !col->empty()) {
                        themeBrushOverrides[std::string(*k)] = std::string(*col);
                    }
                }
            }
        }
        for (const auto& [keyOrHex, colHex] : themeBrushOverrides) {
            if (!keyOrHex.empty() && keyOrHex.front() == '#') {
                std::size_t pos = 0u;
                while ((pos = previewOut.find(keyOrHex, pos)) != std::string::npos) {
                    previewOut.replace(pos, keyOrHex.size(), colHex);
                    pos += colHex.size();
                }
            } else {
                const std::string dynTok = "{DynamicResource " + keyOrHex + "}";
                const std::string staTok = "{StaticResource " + keyOrHex + "}";
                for (const std::string* tok : {&dynTok, &staTok}) {
                    std::size_t pos = 0u;
                    while ((pos = previewOut.find(*tok, pos)) != std::string::npos) {
                        previewOut.replace(pos, tok->size(), colHex);
                        pos += colHex.size();
                    }
                }
            }
        }
    }
    return xaml_preview_assets::Rewrite(previewOut, assetDb_.ProjectRoot(), activeXamlPath_);
}

void StudioWorkbenchSession::SyncInspectorVmBindingsToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    if (xamlVmBindingsCacheValid_) {
        return;
    }
    cachedXamlVmBindings_.clear();
    if (!assetDb_.ProjectRoot().empty()) {
        cachedXamlVmBindings_ = XamlDesignDataSynthesizer::DiscoverViewModelBindingsInProject(
            assetDb_.ProjectRoot(), scriptBuffersByPath_);
    }
    xamlVmBindingsCacheValid_ = true;
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlBindingCandidates");
    for (const auto& cand : cachedXamlVmBindings_) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddXamlBindingCandidate",
            {aero::UnifiedValue{aero::StringValue{std::string_view{cand.vmClassName}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{cand.memberName}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{cand.memberKind}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{cand.valueTypeName}}}});
    }
}

void StudioWorkbenchSession::SyncDesignDataPresetToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetDesignDataPresets",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"Default|Empty|Legendary|LocalizationLong"}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{activeDesignDataPreset_}}},
         aero::UnifiedValue{xamlSampleDataEnabled_}});
}

std::string StudioWorkbenchSession::XamlDatasetTargetIdentity(const XamlDatasetContext& dataset) const {
    return XamlResourceGraphIndex::DocumentIdentity(activeXamlPath_, xamlController_.Dom().SourceText()) +
           ":" + std::to_string(xamlController_.IsolatedScopeElementId()) + ":" +
           std::to_string(dataset.consumer) + ":" + ToUtf8GenericStr(dataset.ownerFile) + ":" + dataset.collectionPointer;
}

StudioWorkbenchSession::XamlDatasetContext StudioWorkbenchSession::ResolveXamlDatasetContext() const {
    using namespace design_dataset;
    XamlDatasetContext result;
    if (activeXamlPath_.empty()) return result;
    const auto& dom = xamlController_.Dom();
    if (!xamlController_.IsResourceDictionaryRoot()) result.ownerFile = activeXamlPath_;
    const auto isolated = xamlController_.IsolatedScopeElementId();
    const auto* scope = dom.GetElement(isolated);
    if (!scope || (scope->localName != "DataTemplate" && scope->localName != "HierarchicalDataTemplate"))
        return result;
    result.itemTemplate = isolated;

    const auto path = xaml_drag_drop::ChildPath(dom, isolated);
    for (auto it = xamlTemplateReturns_.rbegin(); it != xamlTemplateReturns_.rend(); ++it) {
        if (it->destinationFile != activeXamlPath_ || it->destinationScope != path) continue;
        const auto& ref = *it;
        aero::XamlDomDocument caller;
        const bool local = ref.callerFile == activeXamlPath_;
        if (!local) {
            const auto buffer = xamlBuffersByPath_.find(ToUtf8GenericStr(ref.callerFile));
            if (buffer == xamlBuffersByPath_.end() || !aero::XamlDomDocument::Parse(buffer->second, caller))
                return result;
        }
        const auto& callerDom = local ? dom : caller;
        const auto id = xaml_drag_drop::ResolveChildPath(callerDom, ref.callerSelection);
        if (const auto* callerEl = callerDom.GetElement(id); callerEl && callerEl->rawName == ref.callerSourceTag &&
            ((!ref.callerName.empty() && callerDom.FindElementByName(ref.callerName) == id) ||
             XamlResourceGraphIndex::DocumentIdentity(ref.callerFile, callerDom.SourceText()) == ref.callerIdentity)) {
            if (const auto collection = CollectionPointer(callerDom, id)) {
                result.ownerFile = ref.callerFile;
                result.collectionPointer = *collection;
                result.consumer = id;
            }
        }
        return result; // A stale origin never falls back to some other list.
    }

    if (!result.ownerFile.empty()) {
        std::int32_t consumer = -1;
        for (const auto& node : dom.Elements()) {
            if (!dom.FindAttribute(node.id, "ItemsSource") ||
                XamlTemplateAndResourceService::ResolveAuthoredTemplate(dom, node.id, true) != isolated) continue;
            if (consumer >= 0) return result;
            consumer = node.id;
        }
        if (consumer >= 0) {
            if (const auto collection = CollectionPointer(dom, consumer)) {
                result.collectionPointer = *collection;
                result.consumer = consumer;
            }
        }
    }
    return result;
}

void StudioWorkbenchSession::SyncXamlDesignDataCardToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    if (!xamlVmBindingsCacheValid_ && !assetDb_.ProjectRoot().empty()) {
        cachedXamlVmBindings_ = XamlDesignDataSynthesizer::DiscoverViewModelBindingsInProject(
            assetDb_.ProjectRoot(), scriptBuffersByPath_);
        xamlVmBindingsCacheValid_ = true;
    }

    const auto& dom = xamlController_.Dom();
    std::string baseSampleJson;
    if (!assetDb_.ProjectRoot().empty() && !activeXamlPath_.empty()) {
        baseSampleJson = XamlDesignDataSynthesizer::LoadSampleDataJson(
            assetDb_.ProjectRoot(), activeXamlPath_, nullptr, nullptr, activeDesignDataPreset_);
    }
    std::string effectiveJson = XamlDesignDataSynthesizer::BuildPresetSampleJson(
        dom, cachedXamlVmBindings_, activeDesignDataPreset_, baseSampleJson, assetDb_.ProjectRoot());
    if (!xamlLiveSampleOverrides_.empty()) {
        effectiveJson = XamlDesignDataSynthesizer::MergeOverridesIntoSampleJson(
            effectiveJson, xamlLiveSampleOverrides_);
    }
    const auto sampleVals = XamlDesignDataSynthesizer::ParseSampleJsonValues(effectiveJson);

    // Collect active `{Binding Path}` references in the XAML DOM + target attribute hints
    std::unordered_map<std::string, std::string> boundPathAttrHint;
    std::vector<std::string> orderedKeys;
    std::unordered_set<std::string> seenKeys;
    auto pushKey = [&](const std::string& k) {
        if (k.empty() || k == "." || k.find('.') != std::string::npos) return;
        if (seenKeys.insert(k).second) {
            orderedKeys.push_back(k);
        }
    };

    for (const auto& el : dom.Elements()) {
        for (const auto& attr : el.attributes) {
            std::string_view v = attr.value;
            while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.remove_prefix(1u);
            if (v.size() < 9u || v.front() != '{') continue;
            if (v.compare(1u, 7u, "Binding") != 0 && v.compare(1u, 7u, "binding") != 0) continue;
            if (v.find("ElementName=") != std::string_view::npos || v.find("RelativeSource=") != std::string_view::npos) {
                continue;
            }
            std::string_view body = v.substr(8u, v.size() - 9u);
            while (!body.empty() && (body.front() == ' ' || body.front() == '\t')) body.remove_prefix(1u);
            if (body.empty()) continue;
            const std::size_t comma = body.find(',');
            std::string_view firstClause = (comma != std::string_view::npos) ? body.substr(0u, comma) : body;
            while (!firstClause.empty() && (firstClause.back() == ' ' || firstClause.back() == '\t')) firstClause.remove_suffix(1u);
            if (firstClause.compare(0u, 5u, "Path=") == 0) {
                firstClause.remove_prefix(5u);
            } else if (firstClause.find('=') != std::string_view::npos) {
                continue;
            }
            const std::string pathStr(firstClause);
            if (!pathStr.empty() && pathStr != ".") {
                boundPathAttrHint[pathStr] = attr.localName.empty() ? attr.rawName : attr.localName;
                pushKey(pathStr);
            }
        }
    }

    // Include reflected ViewModel properties (excluding ICommand/RelayCommand methods)
    std::unordered_map<std::string, std::string> vmTypeByMember;
    for (const auto& cand : cachedXamlVmBindings_) {
        if (cand.memberKind == "Command" || cand.valueTypeName.find("Command") != std::string::npos) {
            continue;
        }
        vmTypeByMember[cand.memberName] = cand.valueTypeName;
        pushKey(cand.memberName);
    }

    // Include top-level keys from sample JSON + live overrides
    std::vector<std::string> extraKeys;
    for (const auto& [k, _] : sampleVals) {
        if (k.find('.') == std::string::npos && seenKeys.count(k) == 0u) {
            extraKeys.push_back(k);
        }
    }
    std::sort(extraKeys.begin(), extraKeys.end());
    for (const auto& k : extraKeys) {
        pushKey(k);
    }

    auto inferFieldKind = [&](const std::string& key, const std::string& curVal) -> std::string {
        if (const auto vtIt = vmTypeByMember.find(key); vtIt != vmTypeByMember.end()) {
            std::string low = vtIt->second;
            for (char& ch : low) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (low == "bool" || low == "boolean") return "bool";
            if (low == "int" || low == "int32" || low == "int64" || low == "long") return "int";
            if (low == "float" || low == "double" || low == "number") return "float";
            if (low.find("color") != std::string::npos || low.find("brush") != std::string::npos) return "color";
            if (low == "string") return "string";
        }
        if (const auto ahIt = boundPathAttrHint.find(key); ahIt != boundPathAttrHint.end()) {
            const std::string& a = ahIt->second;
            if (a == "IsChecked" || a == "IsEnabled" || a == "Visibility") {
                if (curVal == "True" || curVal == "False" || curVal == "true" || curVal == "false") return "bool";
            }
            if (a == "Background" || a == "Foreground" || a == "BorderBrush" || a == "Fill" || a == "Stroke") {
                return "color";
            }
            if (a == "Value" || a == "Opacity" || a == "Width" || a == "Height") {
                return "float";
            }
        }
        if (curVal == "True" || curVal == "False" || curVal == "true" || curVal == "false") return "bool";
        if (curVal.size() >= 4u && curVal.front() == '#') return "color";
        if (!curVal.empty()) {
            char* ep = nullptr;
            const double dv = std::strtod(curVal.c_str(), &ep);
            if (ep == curVal.c_str() + curVal.size() && std::isfinite(dv)) {
                return (curVal.find('.') != std::string::npos) ? "float" : "int";
            }
        }
        return "string";
    };

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlDesignDataFields");
    constexpr std::size_t kMaxDesignFields = 24u;
    std::size_t emitted = 0u;
    for (const auto& k : orderedKeys) {
        if (emitted >= kMaxDesignFields) break;
        const auto vIt = sampleVals.find(k);
        const std::string valStr = (vIt != sampleVals.end()) ? vIt->second : std::string{};
        const std::string kindStr = inferFieldKind(k, valStr);
        const bool isBound = boundPathAttrHint.count(k) > 0u;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddXamlDesignDataField",
            {aero::UnifiedValue{aero::StringValue{std::string_view{k}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{kindStr}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{valStr}}},
             aero::UnifiedValue{isBound}});
        ++emitted;
    }
    const auto dataset = ResolveXamlDatasetContext();
    const auto dataScope = dataset.ownerFile.empty() ? std::string{} :
        ToUtf8GenericStr(dataset.ownerFile) + "\n" + activeDesignDataPreset_;
    const auto targetToken = XamlDatasetTargetIdentity(dataset);
    (void)appHost_.InvokeScriptMethod(rootObj, "HostXamlDataPanelTarget",
        {aero::StringValue{std::string_view{dataScope}}, aero::StringValue{std::string_view{targetToken}},
         aero::StringValue{std::string_view{dataset.collectionPointer}}});
    const auto sampleScope = ToUtf8GenericStr(activeXamlPath_) + "\n" + activeDesignDataPreset_;
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostCommitXamlDesignDataFields",
        {aero::UnifiedValue{xamlSampleDataEnabled_},
         aero::UnifiedValue{aero::StringValue{std::string_view{activeDesignDataPreset_}}},
         aero::UnifiedValue{!xamlLiveSampleOverrides_.empty()},
         aero::UnifiedValue{aero::StringValue{std::string_view{sampleScope}}}});
}

void StudioWorkbenchSession::ApplyMotionDesignDataPreset(std::string_view presetName) {
    if (!motionEditor_.IsLoaded()) return;
    const std::string normPreset = XamlDesignDataSynthesizer::NormalizeDesignDataPresetName(presetName);
    const auto inputs = motionEditor_.GetInputs();
    if (inputs.empty()) return;

    if (motionSavedPreviewInputs_.empty()) {
        for (const auto& in : inputs) {
            motionSavedPreviewInputs_[in.name] = in.currentValue;
        }
    }
    for (const auto& in : inputs) {
        float val = in.currentValue;
        if (normPreset == "Default") {
            const auto it = motionSavedPreviewInputs_.find(in.name);
            val = (it != motionSavedPreviewInputs_.end()) ? it->second : 0.0f;
        } else if (normPreset == "Empty") {
            val = 0.0f;
        } else if (normPreset == "Legendary") {
            val = (in.kind == 1u) ? 1.0f : 100.0f;
        } else if (normPreset == "LocalizationLong") {
            val = (in.kind == 1u) ? 1.0f : 88.0f;
        }
        (void)motionEditor_.SetInputFloat(in.index, val);
    }
    for (int step = 0; step < 6; ++step) {
        (void)motionEditor_.Step(1.0f / 30.0f, nullptr);
    }
}

static bool UsesPresentationNamespace(const aero::XamlDomDocument& doc,
                                      const aero::XamlDomElement& element) {
    const std::string decl = element.prefix.empty() ? "xmlns" : "xmlns:" + element.prefix;
    for (auto* node = &element; node; node = doc.GetElement(node->parentId)) {
        for (const auto& attr : node->attributes) {
            if (attr.rawName == decl)
                return attr.value == "http://schemas.microsoft.com/winfx/2006/xaml/presentation";
        }
    }
    return element.prefix.empty();
}

// AeroGUI2's RuntimeXaml reader inherits the script API's Cubic/EaseOut
// default for DoubleAnimation. XAML without easing is linear (including
// AeroGUI2's compiled-XAML path). ExponentialEase at exponent zero is
// exactly linear in this runtime. Apply it only to the mounted preview
// copy, and remove the shim when RuntimeXaml sets its XAML default.
static std::optional<aero::XamlTextPatch> BuildPreviewLinearEasingPatch(
    const aero::XamlDomDocument& doc, const aero::XamlDomElement& element) {
    if (element.localName != "DoubleAnimation" || !element.children.empty() ||
        element.innerText.find_first_not_of(" \t\r\n") != std::string::npos ||
        !UsesPresentationNamespace(doc, element)) return std::nullopt;
    for (const auto& attr : element.attributes) {
        if (attr.localName == "EasingFunction" || attr.localName == "DoubleAnimation.EasingFunction" ||
            attr.localName == "EdgeBehavior") return std::nullopt;
    }
    const std::string prefix = element.prefix.empty() ? "" : element.prefix + ":";
    const std::string easingProperty = prefix + "DoubleAnimation.EasingFunction";
    return doc.BuildInsertChildPatch(element.id, "<" + easingProperty + "><" + prefix +
        "ExponentialEase Exponent=\"0\"/></" + easingProperty + ">");
}

// The designer mounts XAML under its own shell. Runtime storyboard lookup can
// walk up through parents; require every named target to exist in the preview
// itself before playing any transition in the group. Check the *isolated*
// markup, not a global document search which could pick a sibling template.
static bool PreparePreviewStatePlayback(std::string& markup, std::string_view groupName,
                                        std::string_view stateName, std::string& targets) {
    aero::XamlDomDocument doc;
    if (!aero::XamlDomDocument::Parse(markup, doc, nullptr)) return false;
    const auto root = doc.RootElementId();
    const aero::XamlDomElement* group = nullptr;
    for (const auto& state : XamlVsmAndStoryboardCodec::ListVisualStates(doc, root)) {
        if (state.groupName != groupName || state.stateName != stateName) continue;
        if (group) return false;
        group = doc.GetElement(doc.GetElement(state.stateElementId)->parentId);
    }
    if (!group) return false;
    std::vector<std::int32_t> pending = group->children;
    std::unordered_set<std::string_view> uniqueNames;
    std::vector<aero::XamlTextPatch> easingPatches;
    while (!pending.empty()) {
        const auto* el = doc.GetElement(pending.back());
        pending.pop_back();
        if (!el) return false;
        const auto& tag = el->localName.empty() ? el->rawName : el->localName;
        // Unsupported RuntimeXaml forms must keep the old static preview.
        if (tag == "VisualState.Setters" || tag == "VisualState.Storyboard" ||
            tag == "VisualTransition.Storyboard" || tag == "StaticResource") return false;
        if (const auto* parent = doc.GetElement(el->parentId);
            parent && parent->localName == "Storyboard") {
            if (auto patch = BuildPreviewLinearEasingPatch(doc, *el)) {
                easingPatches.push_back(std::move(*patch));
            }
        }
        pending.insert(pending.end(), el->children.begin(), el->children.end());
        if (const auto name = doc.GetAttributeValue(el->id, "Storyboard.TargetName"); name && !name->empty()) {
            if (name->find('|') != std::string_view::npos) return false;
            if (!uniqueNames.insert(*name).second) continue;
            if (!targets.empty()) targets += '|';
            targets += *name;
        }
    }
    if (!easingPatches.empty()) markup = aero::XamlDomDocument::ApplyPatches(markup, std::move(easingPatches));
    return true;
}

void StudioWorkbenchSession::SyncXamlLocalePreviewToUi() {
    const auto shell = appHost_.RootScriptObject();
    if (!shell.valid()) return;
    const bool enabled = !activeXamlPath_.empty() && !xamlController_.IsResourceDictionaryRoot();
    const auto document = enabled ? ToUtf8GenericStr(activeXamlPath_) : std::string{};
    auto locale = xamlLocalePreviews_.find(document);
    const auto dictionary = locale != xamlLocalePreviews_.end() ? locale->second.dictionary : std::string{};
    const bool rtl = locale != xamlLocalePreviews_.end() && locale->second.rtl;
    std::string choices;
    if (enabled) {
        for (const auto& choice : xaml_locale_preview::ListDictionaries(assetDb_)) {
            if (!choices.empty()) choices += '|';
            choices += choice;
        }
    }
    xaml_locale_preview::Entries entries;
    const bool selected = !dictionary.empty();
    if (selected) {
        if (auto read = xaml_locale_preview::ReadDictionary(assetDb_, dictionary, &xamlBuffersByPath_)) entries = std::move(*read);
    }
    if (entries != xamlLocaleUiEntries_) {
        (void)appHost_.InvokeScriptMethod(shell, "HostBeginXamlLocaleResources");
        for (const auto& [k, v] : entries) {
            (void)appHost_.InvokeScriptMethod(shell, "HostAddXamlLocaleString",
                {aero::UnifiedValue{aero::StringValue{std::string_view{k}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{v}}}});
        }
        (void)appHost_.InvokeScriptMethod(shell, "HostCommitXamlLocaleResources", {aero::UnifiedValue{!entries.empty()}});
        xamlLocaleUiEntries_ = std::move(entries);
    }
    const auto display = selected ? ToUtf8GenericStr(U8Path(dictionary).stem()).substr(9u) : std::string{};
    (void)appHost_.InvokeScriptMethod(shell, "HostSetXamlLocalePreviewState",
        {aero::UnifiedValue{aero::StringValue{std::string_view{document}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{choices}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{dictionary}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{display}}},
         aero::UnifiedValue{rtl}, aero::UnifiedValue{selected && xamlLocaleUiEntries_.empty()}});
}

void StudioWorkbenchSession::SyncXamlDesignerToUi(bool pushSourceBuffer, bool deferValidation,
                                                   std::string_view playState, std::string_view fromState) {
    XamlOpenTrace trace("designer", deferValidation);
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    const std::string& src = xamlController_.SourceText();
    if (!activeXamlPath_.empty()) {
        xamlBuffersByPath_[ToUtf8GenericStr(activeXamlPath_)] = src;
    }

    if (xamlController_.IsolatedScopeElementId() >= 0 &&
        xamlController_.Dom().GetElement(xamlController_.IsolatedScopeElementId()) == nullptr) {
        xamlController_.ExitIsolationScope();
    }

    xamlTemplateService_.ResourceIndex().RebuildFromProject(
        assetDb_.ProjectRoot(), activeXamlPath_, src, xamlBuffersByPath_, &xamlController_.Dom());
    trace.Checkpoint("resources");
    SyncXamlLocalePreviewToUi();

    bool played = false;
    // A selection inside a template is not a unique mounted instance until
    // isolation. Never substitute a same-named group on the enclosing page.
    const auto selected = xamlController_.SelectedElementId();
    const bool mountedScope = xamlController_.IsolatedScopeElementId() >= 0 || selected < 0 ||
        xaml_ops::NameScopeOf(xamlController_.Dom(), selected) == xamlController_.Dom().RootElementId();
    if (!pushSourceBuffer && rootObj.valid() && !playState.empty() && !activePreviewVsmGroup_.empty() && mountedScope) {
        auto neutral = BuildActiveXamlPreviewMarkup(activePreviewVsmGroup_);
        aero::UnifiedValue result{};
        std::string targets;
        if (PreparePreviewStatePlayback(neutral, activePreviewVsmGroup_, playState, targets) &&
            appHost_.InvokeScriptMethod(rootObj, "HostPlayXamlState",
                {aero::UnifiedValue{aero::StringValue{std::string_view{neutral}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{activePreviewVsmGroup_}}},
                 aero::UnifiedValue{aero::StringValue{playState}},
                 aero::UnifiedValue{aero::StringValue{fromState}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{targets}}}}, &result)) {
            (void)result.tryGetBool(played);
        }
    }
    const std::string previewXaml = played ? std::string{} : BuildActiveXamlPreviewMarkup();
    if (played) {
        xamlBoundsDirty_ = true;
    } else if (pushSourceBuffer) {
        lastSyncedXamlSource_ = src;
        xamlBoundsDirty_ = true;
        if (rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetXamlSourceAndPreview",
                {aero::UnifiedValue{aero::StringValue{std::string_view{src}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{previewXaml}}}});
        }
    } else if (rootObj.valid()) {
        xamlBoundsDirty_ = true;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "MountLiveXamlPreviewTree",
            {aero::UnifiedValue{aero::StringValue{std::string_view{previewXaml}}}});
    }
    trace.Checkpoint("preview");

    if (rootObj.valid()) {
        SyncXamlTabsToUi();

        auto designSize = xamlController_.ResolveArtboardDesignSize(800.0f, 450.0f);
        const auto publishSize = [&] {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostSetXamlDesignSize",
                {aero::UnifiedValue{aero::FloatValue{designSize.width}},
                 aero::UnifiedValue{aero::FloatValue{designSize.height}},
                 aero::UnifiedValue{designSize.isResourceDictionary}});
        };
        const std::int32_t isoId = xamlController_.IsolatedScopeElementId();
        if (const auto* scope = xamlController_.Dom().GetElement(isoId); scope && scope->localName == "DataTemplate") {
            auto& world = appHost_.World();
            const auto hostId = ResolveScriptElementVisualNode(appHost_, rootObj, "XamlLiveCanvasHost");
            auto mounted = world.GetNode(hostId);
            // A resource dictionary in gallery mode starts with the Stage hidden.
            // Show it before measuring, only when first entering that isolation.
            if (mounted && mounted->layout.visibility != aero::Visibility::Visible && !xamlInlinePreviewActive_)
                publishSize();
            (void)RefreshXamlVisualBounds();
            mounted = world.GetNode(hostId);
            if (mounted && !mounted->children.empty()) {
                const auto child = mounted->children.front();
                // Use actual native desired size, not projected canvas bounds
                // which include current zoom/perspective. Respect explicit
                // Width/Height (including d: design size already substituted).
                const auto* node = world.GetNode(child);
                if (node && node->layout.hasValidArrange) {
                    const auto naturalW = world.GetLayoutRectScalar(child, aero::VisualLayoutRectQuery::DesiredWidth);
                    const auto naturalH = world.GetLayoutRectScalar(child, aero::VisualLayoutRectQuery::DesiredHeight);


                    auto explicitDimension = [&](const char* size, const char* design) {
                        const auto& dom = xamlController_.Dom();
                        if (dom.FindAttribute(isoId, design)) return true;
                        for (const auto childId : scope->children) {
                            const auto* el = dom.GetElement(childId);
                            if (!el || el->localName.find('.') != std::string::npos) continue;
                            const auto value = dom.GetAttributeValue(childId, size);
                            return dom.FindAttribute(childId, design) || (value && *value != "Auto" && !value->empty());
                        }
                        return false;
                    };
                    if (!explicitDimension("Width", "d:DesignWidth") && std::isfinite(naturalW) && naturalW > 16.f)
                        designSize.width = std::ceil(naturalW);
                    if (!explicitDimension("Height", "d:DesignHeight") && std::isfinite(naturalH) && naturalH > 16.f)
                        designSize.height = std::ceil(naturalH);
                }
            }
        }
        publishSize();

        const std::string isoTitle = xamlController_.IsolatedScopeTitle();
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlIsolationScope",
            {aero::UnifiedValue{isoId >= 0},
             aero::UnifiedValue{static_cast<std::int64_t>(isoId)},
             aero::UnifiedValue{aero::StringValue{std::string_view{isoTitle}}}});

        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlGalleryItems");
        if (designSize.isResourceDictionary) {
            const auto& dom = xamlController_.Dom();
            for (const auto& el : dom.Elements()) {
                if (el.id == dom.RootElementId()) continue;
                const std::string& tag = el.localName.empty() ? el.rawName : el.localName;
                if (tag.find('.') != std::string::npos || tag == "Setter" || tag == "GradientStop" ||
                    tag == "VisualStateGroup" || tag == "VisualState" || tag == "VisualTransition" ||
                    tag.find("KeyFrame") != std::string::npos) {
                    continue;
                }
                std::string resKey;
                std::string previewVal;
                for (const auto& a : el.attributes) {
                    if (a.rawName == "x:Key" || a.localName == "Key") resKey = a.value;
                    else if (a.localName == "Color" && previewVal.empty()) previewVal = a.value;
                    else if (a.localName == "TargetType" && previewVal.empty()) previewVal = a.value;
                }
                if (tag == "ControlTemplate" || (!resKey.empty() && el.parentId == dom.RootElementId())) {
                    if (resKey.empty() && el.parentId >= 0) {
                        for (std::int32_t p = el.parentId, d = 0; p >= 0 && d < 4; ++d) {
                            const auto* pe = dom.GetElement(p);
                            if (!pe) break;
                            if (const auto pk = dom.GetAttributeValue(p, "x:Key"); pk && !pk->empty()) {
                                resKey = std::string(*pk);
                                break;
                            }
                            p = pe->parentId;
                        }
                    }
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostAddXamlGalleryItem",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{resKey}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{tag}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{previewVal}}},
                         aero::UnifiedValue{static_cast<std::int64_t>(el.id)}});
                }
            }
        }
        (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitXamlGalleryItems");

        if (pushSourceBuffer || src != lastValidatedXamlSource_) {
            lastValidatedXamlSource_ = src;
            CancelPendingXamlValidation();
            auto knownKeys = xamlTemplateService_.ResourceIndex().AllKeys();
            if (deferValidation) {
                pendingXamlValidation_ = XamlValidationInput{src, std::move(knownKeys)};
                PublishXamlDiagnostics({});
            } else {
                PublishXamlDiagnostics(xamlLanguageService_.ValidateXaml(src, knownKeys));
            }
        }
    }

    trace.Checkpoint("chrome");
    SyncXamlDesignerBoundsAndAdornerToUi();
    trace.Checkpoint("bounds");
    if (activeEditorMode_ == EditorContextMode::Xaml) {
        SyncXamlContextInspectorToUi(false);
    }
    trace.Checkpoint("inspector");
}

void StudioWorkbenchSession::PublishXamlDiagnostics(const std::vector<XamlDiagnostic>& diagnostics) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlDiagnostics");
    for (const auto& d : diagnostics) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddXamlDiagnostic",
            {aero::UnifiedValue{static_cast<std::int64_t>(d.line1Based)},
             aero::UnifiedValue{static_cast<std::int64_t>(d.col1Based)},
             aero::UnifiedValue{static_cast<std::int64_t>(d.length)},
             aero::UnifiedValue{static_cast<std::int64_t>(d.severity)},
             aero::UnifiedValue{aero::StringValue{std::string_view{d.message}}}});
    }
}

void StudioWorkbenchSession::CancelPendingXamlValidation() {
    ++xamlValidationGeneration_;
    pendingXamlValidation_.reset();
}

void StudioWorkbenchSession::PollXamlValidation() {
    if (xamlValidationJob_.valid()) {
        if (xamlValidationJob_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        try {
            auto diagnostics = xamlValidationJob_.get();
            if (runningXamlValidationGeneration_ == xamlValidationGeneration_) {
                PublishXamlDiagnostics(diagnostics);
            }
        } catch (const std::exception& error) {
            AppendConsoleLog(ConsoleSeverity::Warn, "XAML", error.what());
        }
    }
    if (!pendingXamlValidation_) return;
    auto input = std::move(*pendingXamlValidation_);
    pendingXamlValidation_.reset();
    runningXamlValidationGeneration_ = xamlValidationGeneration_;
    try {
        xamlValidationJob_ = std::async(std::launch::async,
            [service = xamlLanguageService_, input = std::move(input)] {
                return service.ValidateXaml(input.source, input.resourceKeys);
            });
    } catch (const std::system_error&) {
        PublishXamlDiagnostics(xamlLanguageService_.ValidateXaml(
            xamlController_.SourceText(), xamlTemplateService_.ResourceIndex().AllKeys()));
    }
}

void StudioWorkbenchSession::SyncXamlDesignerSelectionToUi() {
    SyncXamlDesignerBoundsAndAdornerToUi();
    if (activeEditorMode_ == EditorContextMode::Xaml) {
        SyncXamlContextInspectorToUi(true);
    }
}

void StudioWorkbenchSession::SyncXamlDesignerBoundsAndAdornerToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (RefreshXamlVisualBounds()) {
        xamlBoundsDirty_ = false;
    }

    if (!rootObj.valid()) return;

    float canvasW = 420.0f;
    float canvasH = 360.0f;
    if (xamlCanvasHostNodeId_.IsValid() && appHost_.World().IsAlive(xamlCanvasHostNodeId_)) {
        const float hw = appHost_.World().GetLayoutRectScalar(xamlCanvasHostNodeId_, aero::VisualLayoutRectQuery::Width);
        const float hh = appHost_.World().GetLayoutRectScalar(xamlCanvasHostNodeId_, aero::VisualLayoutRectQuery::Height);
        if (hw > 40.0f) canvasW = hw;
        if (hh > 40.0f) canvasH = hh;
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlElementBounds");
    for (const auto& b : xamlController_.ElementBounds()) {
        const auto rect = b.canvas ? b.canvas->bounds : aero::Rect{b.x, b.y, b.width, b.height};
        const bool hitTestable = xamlController_.IsElementHitTestableInDom(b.elementId);
        const bool canMove = xamlController_.CanFreelyMoveElement(b.elementId);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddXamlElementBoundsEx",
            {aero::UnifiedValue{static_cast<std::int64_t>(b.elementId)},
             aero::UnifiedValue{aero::StringValue{std::string_view{b.tagName}}},
             aero::UnifiedValue{aero::FloatValue{rect.x}},
             aero::UnifiedValue{aero::FloatValue{rect.y}},
             aero::UnifiedValue{aero::FloatValue{rect.width}},
             aero::UnifiedValue{aero::FloatValue{rect.height}},
             aero::UnifiedValue{static_cast<std::int64_t>(b.depth)},
             aero::UnifiedValue{static_cast<std::int64_t>(b.zOrder)},
             aero::UnifiedValue{hitTestable},
             aero::UnifiedValue{canMove}});
        if (b.canvas) {
            const auto local = b.canvas->scrollVisibleLayoutRect.value_or(b.canvas->layoutRect);
            const auto& map = b.canvas->layoutToCanvas;
            const auto a = map.ProjectPoint2D({local.x, local.y});
            const auto c = map.ProjectPoint2D({local.x + local.width, local.y});
            const auto e = map.ProjectPoint2D({local.x + local.width, local.y + local.height});
            const auto f = map.ProjectPoint2D({local.x, local.y + local.height});
            (void)appHost_.InvokeScriptMethod(rootObj, "HostSetLastXamlProjectedQuad",
                {aero::UnifiedValue{aero::FloatValue{a.x}}, aero::UnifiedValue{aero::FloatValue{a.y}},
                 aero::UnifiedValue{aero::FloatValue{c.x}}, aero::UnifiedValue{aero::FloatValue{c.y}},
                 aero::UnifiedValue{aero::FloatValue{e.x}}, aero::UnifiedValue{aero::FloatValue{e.y}},
                 aero::UnifiedValue{aero::FloatValue{f.x}}, aero::UnifiedValue{aero::FloatValue{f.y}}});
        }
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlGuides");
    for (const auto& g : xamlController_.ActiveAlignmentGuides()) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddXamlGuideEx",
            {aero::UnifiedValue{g.vertical},
             aero::UnifiedValue{aero::FloatValue{g.position}},
             aero::UnifiedValue{aero::FloatValue{g.start}},
             aero::UnifiedValue{aero::FloatValue{g.end}},
             aero::UnifiedValue{aero::StringValue{std::string_view{g.kind}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{g.label}}}});
    }

    std::string selCsv;
    for (std::size_t i = 0u; i < xamlController_.SelectedElementIds().size(); ++i) {
        if (i > 0u) selCsv += ',';
        selCsv += std::to_string(xamlController_.SelectedElementIds()[i]);
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetXamlMultiSelection",
        {aero::UnifiedValue{aero::StringValue{std::string_view{selCsv}}},
         aero::UnifiedValue{static_cast<std::int64_t>(xamlController_.KeyObjectElementId())}});

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlGridTracks");
    const std::int32_t activeGridId = xamlController_.FindActiveGridContainerId(canvasW, canvasH);
    float scaleX = 1.0f;
    float scaleY = 1.0f;
    bool canDrawRails = true;
    if (const auto* grid = xamlController_.FindElementBounds(activeGridId); grid && grid->canvas) {
        const auto& m = grid->canvas->layoutToCanvas;
        // Rails are horizontal/vertical instruments. Hide them on a tilted or skewed
        // element until a projected rail widget is available, rather than writing
        // incorrect widths from its bounding box.
        canDrawRails = !m.HasPerspective() && std::fabs(m.m[0][1]) < 0.001f &&
            std::fabs(m.m[1][0]) < 0.001f && m.m[0][0] > 0.01f && m.m[1][1] > 0.01f;
        if (canDrawRails) {
            scaleX = m.m[0][0];
            scaleY = m.m[1][1];
        }
    }
    if (activeGridId >= 0 && canDrawRails) {
        (void)appHost_.InvokeScriptMethod(rootObj, "HostSetXamlRailScale",
            {aero::UnifiedValue{aero::FloatValue{scaleX}},
             aero::UnifiedValue{aero::FloatValue{scaleY}}});
        for (const auto& tr : xamlController_.InspectGridTracks(activeGridId, canvasW, canvasH)) {
            const float scale = tr.isColumn ? scaleX : scaleY;
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddXamlGridTrack",
                {aero::UnifiedValue{static_cast<std::int64_t>(activeGridId)},
                 aero::UnifiedValue{tr.isColumn},
                 aero::UnifiedValue{static_cast<std::int64_t>(tr.index)},
                 aero::UnifiedValue{aero::StringValue{std::string_view{tr.rawSpec}}},
                 aero::UnifiedValue{aero::FloatValue{tr.startPx * scale}},
                 aero::UnifiedValue{aero::FloatValue{tr.lengthPx * scale}}});
        }
    }

    if (const auto anch = xamlController_.GetMarginAnchorState(xamlController_.SelectedElementId(), canvasW, canvasH)) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlMarginAnchors",
            {aero::UnifiedValue{true},
             aero::UnifiedValue{anch->leftLocked},
             aero::UnifiedValue{anch->topLocked},
             aero::UnifiedValue{anch->rightLocked},
             aero::UnifiedValue{anch->bottomLocked},
             aero::UnifiedValue{aero::FloatValue{anch->distLeft}},
             aero::UnifiedValue{aero::FloatValue{anch->distTop}},
             aero::UnifiedValue{aero::FloatValue{anch->distRight}},
             aero::UnifiedValue{aero::FloatValue{anch->distBottom}},
             aero::UnifiedValue{aero::FloatValue{anch->refX}},
             aero::UnifiedValue{aero::FloatValue{anch->refY}},
             aero::UnifiedValue{aero::FloatValue{anch->refW}},
             aero::UnifiedValue{aero::FloatValue{anch->refH}}});
    } else {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlMarginAnchors",
            {aero::UnifiedValue{false},
             aero::UnifiedValue{false},
             aero::UnifiedValue{false},
             aero::UnifiedValue{false},
             aero::UnifiedValue{false},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}}});
    }

    // Build scope breadcrumb chain from root down to active element
    {
        const auto& dom = xamlController_.Dom();
        std::int32_t cur = xamlController_.SelectedElementId();
        if (cur < 0 || dom.GetElement(cur) == nullptr) cur = dom.RootElementId();
        std::vector<std::pair<std::int32_t, std::string>> chain;
        int guard = 0;
        while (cur >= 0 && guard++ < 32) {
            const auto* el = dom.GetElement(cur);
            if (!el) break;
            std::string lbl = el->localName.empty() ? el->rawName : el->localName;
            for (const auto& attr : el->attributes) {
                if ((attr.rawName == "x:Name" || attr.localName == "Name") && !attr.value.empty()) {
                    lbl = attr.value;
                    break;
                }
            }
            chain.emplace_back(el->id, std::move(lbl));
            cur = el->parentId;
        }
        std::reverse(chain.begin(), chain.end());
        std::string idsCsv;
        std::string labelsCsv;
        for (std::size_t i = 0u; i < chain.size(); ++i) {
            if (i > 0u) {
                idsCsv += '|';
                labelsCsv += '|';
            }
            idsCsv += std::to_string(chain[i].first);
            labelsCsv += chain[i].second;
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlScopeBreadcrumb",
            {aero::UnifiedValue{aero::StringValue{std::string_view{idsCsv}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{labelsCsv}}}});
    }

    {
        XamlElementTransform2D xf2d{};
        if (xamlController_.SelectedElementId() >= 0) {
            (void)xamlController_.GetElementTransform2D(xamlController_.SelectedElementId(), xf2d);
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlSelectionTransform",
            {aero::UnifiedValue{aero::FloatValue{xf2d.angleDeg}},
             aero::UnifiedValue{aero::FloatValue{xf2d.pivotX}},
             aero::UnifiedValue{aero::FloatValue{xf2d.pivotY}}});
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlSelectionTransformEx",
            {aero::UnifiedValue{aero::FloatValue{xf2d.translateX}},
             aero::UnifiedValue{aero::FloatValue{xf2d.translateY}},
             aero::UnifiedValue{aero::FloatValue{xf2d.scaleX}},
             aero::UnifiedValue{aero::FloatValue{xf2d.scaleY}},
             aero::UnifiedValue{aero::FloatValue{xf2d.skewX}},
             aero::UnifiedValue{aero::FloatValue{xf2d.skewY}},
             aero::UnifiedValue{aero::FloatValue{xf2d.angleDeg}},
             aero::UnifiedValue{aero::FloatValue{xf2d.pivotX}},
             aero::UnifiedValue{aero::FloatValue{xf2d.pivotY}}});
    }

    {
        std::string lockedCsv;
        for (const auto& el : xamlController_.Dom().Elements()) {
            if (xamlController_.IsElementLocked(el.id)) {
                if (!lockedCsv.empty()) lockedCsv += ',';
                lockedCsv += std::to_string(el.id);
            }
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlLockedElements",
            {aero::UnifiedValue{aero::StringValue{std::string_view{lockedCsv}}}});
        const bool selLocked = xamlController_.SelectedElementId() >= 0 &&
            xamlController_.IsElementLocked(xamlController_.SelectedElementId());
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlSelectionLocked",
            {aero::UnifiedValue{selLocked}});
        const std::int32_t selIdForMove = xamlController_.SelectedElementId();
        const bool canFreeMove = xamlController_.CanFreelyMoveElement(selIdForMove);
        const std::string parentTagForMove = xamlController_.GetParentContainerTag(selIdForMove);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlSelectionMovePolicy",
            {aero::UnifiedValue{canFreeMove},
             aero::UnifiedValue{aero::StringValue{std::string_view{parentTagForMove}}}});
    }

    const auto adorner = xamlController_.GetSelectionAdorner();
    (void)appHost_.InvokeScriptMethod(rootObj, "HostSetXamlSelectionScrollClip",
        {aero::UnifiedValue{adorner && adorner->handles.front().handleIndex < 0}});
    const auto path = activeEditorMode_ == EditorContextMode::Xaml && adorner &&
            !xamlInlinePreviewActive_ && !xamlStoryboardRecEnabled_ && activePreviewVsmGroup_.empty()
        ? path_vertex::Inspect(xamlController_, appHost_, xamlCanvasHostNodeId_,
              ToUtf8GenericStr(activeXamlPath_), adorner->elementId)
        : std::optional<path_vertex::Edit>{};
    const auto pathId = path ? adorner->elementId : -1;
    const bool drawingAllowed = activeEditorMode_ == EditorContextMode::Xaml && !xamlInlinePreviewActive_ &&
        !xamlStoryboardRecEnabled_ && activePreviewVsmGroup_.empty() && !ActiveRuntimeBridge().IsRunning();
    const auto docIdentity = XamlResourceGraphIndex::DocumentIdentity(activeXamlPath_, xamlController_.SourceText());
    {
        const auto sel = drawingAllowed && !xamlStoryboardPlaying_
            ? xaml_transform_3d::Inspect(xamlController_, ToUtf8GenericStr(activeXamlPath_))
            : xaml_transform_3d::Selection{};
        const auto gizmo = xaml_move_3d::Build(xamlController_, appHost_.World(), xamlCanvasHostNodeId_, sel);
        const auto token = gizmo ? xaml_move_3d::GestureToken(sel.token, *gizmo) : std::string{};
        auto f = [](float v) { return aero::UnifiedValue{aero::FloatValue{v}}; };
        (void)appHost_.InvokeScriptMethod(rootObj, "HostResetXaml3DMove",
            {aero::UnifiedValue{aero::StringValue{std::string_view{token}}},
             aero::UnifiedValue{static_cast<std::int64_t>(gizmo ? sel.owner : -1)}});
        if (gizmo) {
            for (const auto& p : gizmo->corners)
                (void)appHost_.InvokeScriptMethod(rootObj, "HostAddXaml3DMoveCorner", {f(p.x), f(p.y), f(p.w)});
            for (const auto& axis : gizmo->axes) {
                (void)appHost_.InvokeScriptMethod(rootObj, "HostAddXaml3DMoveAxis",
                    {f(axis.origin.x), f(axis.origin.y), f(axis.origin.w), f(axis.delta.x),
                     f(axis.delta.y), f(axis.delta.w), f(axis.value), aero::UnifiedValue{axis.editable}});
            }
        }
    }
    const auto pen = drawingAllowed
        ? xaml_drawing::PenTarget(xamlController_, appHost_, xamlCanvasHostNodeId_, docIdentity)
        : std::optional<xaml_drawing::Mapping>{};
    (void)appHost_.InvokeScriptMethod(rootObj, "HostSetXamlPenTarget",
        {aero::UnifiedValue{aero::StringValue{pen ? std::string_view{pen->token} : std::string_view{}}},
         aero::UnifiedValue{aero::FloatValue{pen ? pen->local.x : 0.0f}},
         aero::UnifiedValue{aero::FloatValue{pen ? pen->local.y : 0.0f}},
         aero::UnifiedValue{aero::FloatValue{pen ? pen->local.width : 0.0f}},
         aero::UnifiedValue{aero::FloatValue{pen ? pen->local.height : 0.0f}},
         aero::UnifiedValue{static_cast<std::int64_t>(pen ? pen->elemId : -1)},
         aero::UnifiedValue{aero::StringValue{pen ? std::string_view{pen->tagName} : std::string_view{}}}});
    const auto gradient = drawingAllowed && adorner
        ? xaml_drawing::InspectGradient(xamlController_, appHost_, xamlCanvasHostNodeId_, docIdentity, adorner->elementId)
        : std::optional<xaml_drawing::Gradient>{};
    (void)appHost_.InvokeScriptMethod(rootObj, "HostSetXamlGradientTarget",
        {aero::UnifiedValue{static_cast<std::int64_t>(gradient ? adorner->elementId : -1)},
         aero::UnifiedValue{aero::StringValue{gradient ? std::string_view{gradient->map.token} : std::string_view{}}},
         aero::UnifiedValue{aero::FloatValue{gradient ? static_cast<float>(gradient->x0) : 0.0f}},
         aero::UnifiedValue{aero::FloatValue{gradient ? static_cast<float>(gradient->y0) : 0.0f}},
         aero::UnifiedValue{aero::FloatValue{gradient ? static_cast<float>(gradient->x1) : 0.0f}},
         aero::UnifiedValue{aero::FloatValue{gradient ? static_cast<float>(gradient->y1) : 0.0f}}});
    if (gradient) {
        for (const auto& stop : gradient->stops) {
            const auto byte = [](float c) { return static_cast<std::int64_t>(std::lround(std::clamp(c, 0.0f, 1.0f) * 255.0f)); };
            (void)appHost_.InvokeScriptMethod(rootObj, "HostAddXamlGradientStop",
                {aero::UnifiedValue{aero::FloatValue{static_cast<float>(stop.t)}},
                 aero::UnifiedValue{byte(stop.color.a)}, aero::UnifiedValue{byte(stop.color.r)},
                 aero::UnifiedValue{byte(stop.color.g)}, aero::UnifiedValue{byte(stop.color.b)}});
        }
    }
    const auto gradCreate = drawingAllowed && adorner && !gradient
        ? xaml_drawing::InspectGradientCreateTarget(xamlController_, appHost_, xamlCanvasHostNodeId_, docIdentity, adorner->elementId)
        : std::optional<xaml_drawing::GradientCreateTarget>{};
    (void)appHost_.InvokeScriptMethod(rootObj, "HostSetXamlGradientCreateTarget",
        {aero::UnifiedValue{static_cast<std::int64_t>(gradCreate ? adorner->elementId : -1)},
         aero::UnifiedValue{aero::StringValue{gradCreate ? std::string_view{gradCreate->map.token} : std::string_view{}}},
         aero::UnifiedValue{aero::FloatValue{gradCreate ? gradCreate->map.local.x : 0.0f}},
         aero::UnifiedValue{aero::FloatValue{gradCreate ? gradCreate->map.local.y : 0.0f}},
         aero::UnifiedValue{aero::FloatValue{gradCreate ? gradCreate->map.local.width : 0.0f}},
         aero::UnifiedValue{aero::FloatValue{gradCreate ? gradCreate->map.local.height : 0.0f}}});
    (void)appHost_.InvokeScriptMethod(rootObj, "HostResetXamlPathVertexHandles",
        {aero::UnifiedValue{static_cast<std::int64_t>(pathId)},
         aero::UnifiedValue{aero::StringValue{path ? std::string_view{path->token} : std::string_view{}}}});
    if (path) {
        for (const auto& p : path->points) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostAddXamlPathVertexHandle",
                {aero::UnifiedValue{aero::FloatValue{path->x + static_cast<float>(p.x.value)}},
                 aero::UnifiedValue{aero::FloatValue{path->y + static_cast<float>(p.y.value)}}});
        }
        for (const auto& ch : path->handles) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostAddXamlPathControlHandle",
                {aero::UnifiedValue{aero::FloatValue{path->x + static_cast<float>(ch.x.value)}},
                 aero::UnifiedValue{aero::FloatValue{path->y + static_cast<float>(ch.y.value)}},
                 aero::UnifiedValue{static_cast<std::int64_t>(ch.anchorIdx)}});
        }
        std::vector<path_vertex::FigureSeg> tmpSegs;
        bool isClosed = false;
        if (path_vertex::ParseSingleFigure(path->attr->rawValueLiteral, tmpSegs, isClosed)) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostSetXamlPathClosed", {aero::UnifiedValue{isClosed}});
        }
    }
    if (adorner.has_value()) {
        int startLine1 = 1;
        int endLine1 = 1;
        if (const auto* el = xamlController_.Dom().GetElement(adorner->elementId)) {
            startLine1 = std::max(1, el->openTagSpan.startLine);
            endLine1 = std::max(startLine1, el->fullSpan.endLine);
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlSelectionAdornerEx",
            {aero::UnifiedValue{static_cast<std::int64_t>(adorner->elementId)},
             aero::UnifiedValue{aero::StringValue{std::string_view{adorner->tagName}}},
             aero::UnifiedValue{static_cast<std::int64_t>(startLine1)},
             aero::UnifiedValue{static_cast<std::int64_t>(endLine1)},
             aero::UnifiedValue{aero::FloatValue{adorner->x}},
             aero::UnifiedValue{aero::FloatValue{adorner->y}},
             aero::UnifiedValue{aero::FloatValue{adorner->w}},
             aero::UnifiedValue{aero::FloatValue{adorner->h}},
             aero::UnifiedValue{true}});
    } else {
        const std::int32_t selId = xamlController_.SelectedElementId();
        int startLine1 = 0;
        int endLine1 = 0;
        std::string selTag;
        if (const auto* el = xamlController_.Dom().GetElement(selId)) {
            selTag = el->localName.empty() ? el->rawName : el->localName;
            startLine1 = std::max(1, el->openTagSpan.startLine);
            endLine1 = std::max(startLine1, el->fullSpan.endLine);
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlSelectionAdornerEx",
            {aero::UnifiedValue{static_cast<std::int64_t>(selId)},
             aero::UnifiedValue{aero::StringValue{std::string_view{selTag}}},
             aero::UnifiedValue{static_cast<std::int64_t>(startLine1)},
             aero::UnifiedValue{static_cast<std::int64_t>(endLine1)},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{false}});
    }
}

void StudioWorkbenchSession::SyncContextInspectorToUi() {
    switch (activeEditorMode_) {
    case EditorContextMode::AssetPreview:
        SyncAssetInspectorToUi();
        break;
    case EditorContextMode::Xaml:
        SyncXamlContextInspectorToUi();
        break;
    case EditorContextMode::Script:
        SyncScriptContextInspectorToUi();
        break;
    case EditorContextMode::Graph:
        SyncGraphOverviewInspectorToUi();
        break;
    case EditorContextMode::Sequencer:
        SyncSequencerContextInspectorToUi();
        break;
    case EditorContextMode::Motion:
        SyncMotionContextInspectorToUi();
        break;
    case EditorContextMode::Scene:
    default:
        ShowEntityInspectorMode();
        break;
    }
}

void StudioWorkbenchSession::SyncXamlContextInspectorToUi(bool selectionOnly) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    std::string relPath = ToUtf8GenericStr(activeXamlPath_);
    if (!activeXamlPath_.empty() && !assetDb_.ProjectRoot().empty()) {
        std::error_code ec;
        const auto rel = std::filesystem::relative(activeXamlPath_, assetDb_.ProjectRoot(), ec);
        if (!ec) relPath = ToUtf8GenericStr(rel);
    }
    if (relPath.empty()) relPath = "(Unsaved XAML)";

    const auto& dom = xamlController_.Dom();
    const std::int32_t isoScopeId = xamlController_.IsolatedScopeElementId();
    std::int32_t selId = xamlController_.SelectedElementId();
    if (selId < 0 || dom.GetElement(selId) == nullptr) {
        selId = (isoScopeId >= 0 && dom.GetElement(isoScopeId) != nullptr)
            ? isoScopeId
            : dom.RootElementId();
    }

    auto isInIsolatedSubtree = [&](std::int32_t candidateId) -> bool {
        if (isoScopeId < 0 || dom.GetElement(isoScopeId) == nullptr) return true;
        std::int32_t cur = candidateId;
        for (int depth = 0; depth < 64 && cur >= 0; ++depth) {
            if (cur == isoScopeId) return true;
            const auto* ce = dom.GetElement(cur);
            cur = ce ? ce->parentId : -1;
        }
        return false;
    };

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetXamlContextHeader",
        {aero::UnifiedValue{aero::StringValue{std::string_view{relPath}}},
         aero::UnifiedValue{static_cast<std::int64_t>(dom.ElementCount())},
         aero::UnifiedValue{static_cast<std::int64_t>(selId)}});

    bool updatedTreeInPlace = false;
    if (selectionOnly) {
        std::string selCsv;
        for (std::size_t i = 0u; i < xamlController_.SelectedElementIds().size(); ++i) {
            if (i > 0u) selCsv += ',';
            selCsv += std::to_string(xamlController_.SelectedElementIds()[i]);
        }
        aero::UnifiedValue fastRes{};
        if (appHost_.InvokeScriptMethod(
                rootObj, "HostUpdateXamlDomSelection",
                {aero::UnifiedValue{aero::StringValue{std::string_view{selCsv}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(selId)}},
                &fastRes)) {
            (void)fastRes.tryGetBool(updatedTreeInPlace);
        }
    }

    if (!updatedTreeInPlace) {
        const auto isNonVisualTag = [](std::string_view tag) {
            const auto suffix = [tag](std::string_view tail) {
                return tag.size() >= tail.size() && tag.substr(tag.size() - tail.size()) == tail;
            };
            return tag.find('.') != std::string_view::npos ||
                tag == "RowDefinition" || tag == "ColumnDefinition" ||
                tag == "ResourceDictionary" || tag == "Style" || tag == "Setter" ||
                tag == "DataTemplate" || tag == "ControlTemplate" || tag == "ItemsPanelTemplate" ||
                tag == "HierarchicalDataTemplate" || tag == "Trigger" || tag == "DataTrigger" ||
                tag == "MultiTrigger" || tag == "MultiDataTrigger" || tag == "EventTrigger" ||
                tag == "VisualStateGroup" || tag == "VisualState" || tag == "VisualTransition" ||
                tag == "Storyboard" || tag.find("Animation") != std::string_view::npos ||
                tag.find("KeyFrame") != std::string_view::npos || tag == "GradientStop" ||
                suffix("Binding") || suffix("Converter") || suffix("Transform") ||
                suffix("Transform3D") || tag == "TransformGroup" || suffix("Brush") ||
                suffix("Geometry") || suffix("EasingFunction") || suffix("Ease") ||
                tag == "PathFigure" || suffix("Segment") || tag == "StaticResource" ||
                tag == "DynamicResource" || tag == "x:String";
        };
        std::unordered_map<std::int32_t, std::unordered_set<std::string>> animatedNames;
        for (const auto& node : dom.Elements()) {
            const auto name = dom.GetAttributeValue(node.id, "Storyboard.TargetName");
            if (!name || name->empty()) continue;
            bool authoredStoryboard = false;
            for (const auto* ancestor = &node; ancestor; ancestor = dom.GetElement(ancestor->parentId)) {
                if (ancestor->localName == "Storyboard") { authoredStoryboard = true; break; }
            }
            if (authoredStoryboard) {
                animatedNames[xaml_ops::NameScopeOf(dom, node.id)].emplace(*name);
            }
        }
        std::string animatedIds;
        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlDomTree");
        for (const auto& el : dom.Elements()) {
            if (!isInIsolatedSubtree(el.id)) continue;
            const std::string& tagName = el.localName.empty() ? el.rawName : el.localName;
            std::string xName;
            std::string snippet;
            std::string visAttr;
            bool hasBinding = false;
            bool hasCustomTemplateOrStyle = false;
            for (const auto& attr : el.attributes) {
                if (attr.rawName == "x:Name" || attr.localName == "Name") {
                    xName = attr.value;
                } else if (snippet.empty() && (attr.localName == "Text" || attr.localName == "Content")) {
                    snippet = attr.value;
                } else if (attr.localName == "Visibility") {
                    visAttr = attr.value;
                }
                if (attr.value.find("{Binding") != std::string::npos || attr.value.find("{x:Bind") != std::string::npos) {
                    hasBinding = true;
                }
                if (attr.localName == "Style" || attr.localName == "Template" || attr.localName == "ItemTemplate") {
                    hasCustomTemplateOrStyle = true;
                }
            }
            if (snippet.size() > 24u) {
                snippet = snippet.substr(0u, 21u) + "...";
            }
            const bool isDesignHidden = xamlController_.IsElementDesignHidden(el.id);
            const bool isVisible = !isDesignHidden && (visAttr != "Collapsed" && visAttr != "Hidden");
            const bool isLocked = xamlController_.IsElementLocked(el.id);
            const bool isNonVisual = isNonVisualTag(tagName);
            if (!xName.empty() && !isNonVisual) {
                const auto it = animatedNames.find(xaml_ops::NameScopeOf(dom, el.id));
                if (it != animatedNames.end() && it->second.count(xName) != 0u) {
                    if (!animatedIds.empty()) animatedIds += ',';
                    animatedIds += std::to_string(el.id);
                }
            }
            std::int64_t visualChildCount = 0;
            for (const auto cid : el.children) {
                if (const auto* cel = dom.GetElement(cid)) {
                    const std::string& cTag = cel->localName.empty() ? cel->rawName : cel->localName;
                    if (!isNonVisualTag(cTag)) ++visualChildCount;
                }
            }
            const std::int32_t parentForTree = (isoScopeId >= 0 && el.id == isoScopeId) ? -1 : el.parentId;
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddXamlDomNodeEx",
                {aero::UnifiedValue{static_cast<std::int64_t>(el.id)},
                 aero::UnifiedValue{static_cast<std::int64_t>(parentForTree)},
                 aero::UnifiedValue{aero::StringValue{std::string_view{tagName}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{xName}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{snippet}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(std::max(1, el.openTagSpan.startLine))},
                 aero::UnifiedValue{xamlController_.IsElementSelected(el.id) || el.id == selId},
                 aero::UnifiedValue{isVisible},
                 aero::UnifiedValue{isLocked},
                 aero::UnifiedValue{isNonVisual},
                 aero::UnifiedValue{visualChildCount}});
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetLastXamlDomNodeBadges",
                {aero::UnifiedValue{isDesignHidden},
                 aero::UnifiedValue{hasBinding},
                 aero::UnifiedValue{hasCustomTemplateOrStyle}});
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlAnimatedDomIds",
            {aero::UnifiedValue{aero::StringValue{std::string_view{animatedIds}}}});
        (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitXamlDomTree");
    }

    std::string parentTag;
    if (const auto* selElForParent = dom.GetElement(selId)) {
        if (const auto* pEl = dom.GetElement(selElForParent->parentId)) {
            parentTag = pEl->localName.empty() ? pEl->rawName : pEl->localName;
        }
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetXamlParentContainerTag",
        {aero::UnifiedValue{aero::StringValue{std::string_view{parentTag}}}});

    // Push Sample Data status & reflected MVVM ViewModel binding candidates (cached across selection changes)
    if (!selectionOnly) {
        std::string datasetName;
        int sampleFieldCount = 0;
        if (!assetDb_.ProjectRoot().empty() && !activeXamlPath_.empty()) {
            (void)XamlDesignDataSynthesizer::LoadSampleDataJson(
                assetDb_.ProjectRoot(), activeXamlPath_, &datasetName, &sampleFieldCount, activeDesignDataPreset_);
        }
        if (datasetName.empty()) {
            int inlineDAttrs = 0;
            for (const auto& el : dom.Elements()) {
                for (const auto& a : el.attributes) {
                    if (a.prefix == "d") ++inlineDAttrs;
                }
            }
            if (inlineDAttrs > 0) {
                datasetName = "Inline d:*";
                sampleFieldCount = inlineDAttrs;
            }
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlSampleDataState",
            {aero::UnifiedValue{xamlSampleDataEnabled_},
             aero::UnifiedValue{aero::StringValue{std::string_view{datasetName}}},
             aero::UnifiedValue{static_cast<std::int64_t>(sampleFieldCount)}});
        SyncDesignDataPresetToUi();
        SyncInspectorVmBindingsToUi();
        SyncXamlDesignDataCardToUi();
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlSchemaProps");
    const auto componentProps = xamlController_.SelectedElementIds().size() > 1
        ? xaml_components::PropertyContext{}
        : xaml_components::GetPropertyContext(assetDb_.ProjectRoot(), dom, selId);
    const auto componentDoc = ToUtf8GenericStr(activeXamlPath_);
    (void)appHost_.InvokeScriptMethod(rootObj, "HostSetXamlComponentPropertyContext",
        {aero::UnifiedValue{aero::StringValue{std::string_view{componentProps.scriptRel}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{componentProps.stringProps}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{componentDoc}}},
         aero::UnifiedValue{selId == dom.RootElementId()}});
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlEvents");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlElementProps");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlInspectorGradientStates");

    std::string selTag = "None";
    int selLine1 = 1;
    const auto& multiIds = xamlController_.SelectedElementIds();
    auto computePropMixed = [&](std::string_view propName, std::string& outVal) -> bool {
        outVal.clear();
        if (const auto v0 = dom.GetAttributeValue(selId, propName)) {
            outVal = std::string(*v0);
        }
        if (multiIds.size() <= 1u) return false;
        bool first = true;
        std::string baseline;
        for (const std::int32_t mid : multiIds) {
            if (dom.GetElement(mid) == nullptr) continue;
            const auto mv = dom.GetAttributeValue(mid, propName);
            const std::string cur = mv ? std::string(*mv) : std::string{};
            if (first) {
                baseline = cur;
                first = false;
            } else if (cur != baseline) {
                return true;
            }
        }
        return false;
    };

    std::string objectProperties;
    if (const auto* owner = dom.GetElement(selId)) {
        for (const auto childId : owner->children) {
            const auto* child = dom.GetElement(childId);
            if (!child) continue;
            const auto dot = child->localName.find('.');
            if (dot == std::string::npos) continue;
            if (!objectProperties.empty()) objectProperties += '|';
            objectProperties += child->localName + "|" + child->localName.substr(dot + 1);
        }
    }
    const auto bindingType = XamlDesignDataSynthesizer::ResolveBindingContextType(dom, selId, cachedXamlVmBindings_);
    (void)appHost_.InvokeScriptMethod(rootObj, "HostSetXamlBindingContextType",
        {aero::UnifiedValue{aero::StringValue{std::string_view{bindingType}}}});
    (void)appHost_.InvokeScriptMethod(rootObj, "HostSetXamlPropertyElementNames",
        {aero::UnifiedValue{aero::StringValue{std::string_view{objectProperties}}}});
    if (const auto* selEl = dom.GetElement(selId)) {
        selTag = selEl->localName.empty() ? selEl->rawName : selEl->localName;
        selLine1 = std::max(1, selEl->openTagSpan.startLine);

        // Collect all VSM + Storyboard animated target property paths for `selId` once
        // so Inspector rows receive accurate `sourceKind = 5` (AnimatedOrVsm) without substring false positives.
        const auto animatedPropPaths = XamlVsmAndStoryboardCodec::CollectAnimatedPropertyPathsForElement(dom, selId);
        auto resolvePropSourceKind = [&](std::string_view propName) -> XamlValueSourceKind {
            for (const auto& animPath : animatedPropPaths) {
                if (XamlVsmAndStoryboardCodec::DoesTargetPropertyMatchAttr(animPath, propName)) {
                    return XamlValueSourceKind::AnimatedOrVsm;
                }
            }
            const auto baseKind = xamlController_.ClassifyPropertySource(selId, propName);
            if (baseKind == XamlValueSourceKind::AnimatedOrVsm) {
                // Re-classify cleanly when legacy substring check triggered a false positive (e.g. MaxWidth vs Width)
                const auto valOpt = dom.GetAttributeValue(selId, propName);
                if (!valOpt.has_value()) return XamlValueSourceKind::DefaultInherited;
                std::string_view v = *valOpt;
                while (!v.empty() && (v.front() == ' ' || v.front() == '\t' || v.front() == '\r' || v.front() == '\n')) {
                    v.remove_prefix(1);
                }
                while (!v.empty() && (v.back() == ' ' || v.back() == '\t' || v.back() == '\r' || v.back() == '\n')) {
                    v.remove_suffix(1);
                }
                if (v.size() >= 2u && v.front() == '{' && v.back() == '}') {
                    std::string low(v.substr(1u, v.size() - 2u));
                    for (char& ch : low) {
                        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
                    }
                    std::size_t s = 0u;
                    while (s < low.size() && (low[s] == ' ' || low[s] == '\t')) ++s;
                    const std::string_view inner = std::string_view(low).substr(s);
                    if (inner.rfind("templatebinding", 0) == 0) return XamlValueSourceKind::TemplateBinding;
                    if (inner.rfind("binding", 0) == 0 || inner.rfind("x:bind", 0) == 0 || inner.rfind("multibinding", 0) == 0) {
                        return XamlValueSourceKind::DataBinding;
                    }
                    if (inner.rfind("staticresource", 0) == 0 || inner.rfind("dynamicresource", 0) == 0 ||
                        inner.rfind("aero:loc", 0) == 0 || inner.rfind("noesis:loc", 0) == 0) {
                        return XamlValueSourceKind::ResourceRef;
                    }
                }
                return XamlValueSourceKind::LocalValue;
            }
            return baseKind;
        };

        // 1. Push Schema-Reflected Properties + Multi-Select `isMixed` (curated to Inspector-editable properties)
        const auto typeSchema = xamlLanguageService_.InspectTypeSchema(selTag);
        const std::string parentContainerTag = xamlController_.GetParentContainerTag(selId);
        std::unordered_set<std::string> pushedSchemaProps;
        for (const auto& sp : typeSchema.properties) {
            if (sp.name.empty()) continue;
            const bool explicitlySet = dom.GetAttributeValue(selId, sp.name).has_value();
            if (!sp.inspectorVisible && !explicitlySet) continue;
            if (!pushedSchemaProps.insert(sp.name).second) continue;
            std::string curVal;
            bool isMixed = computePropMixed(sp.name, curVal);
            if (sp.name == "IsTabStop") {
                // An empty Bool would render unchecked. Do not write any defaults
                // to the document, or offer a batch edit on non-Control elements.
                const auto initial = xamlLanguageService_.DefaultTabStop(selTag);
                if (!initial) continue;
                if (!explicitlySet) curVal = *initial ? "True" : "False";
                bool supported = true;
                isMixed = false;
                for (const auto mid : multiIds) {
                    if (mid == selId) continue;
                    const auto* other = dom.GetElement(mid);
                    if (!other) continue;
                    const auto def = xamlLanguageService_.DefaultTabStop(
                        other->localName.empty() ? other->rawName : other->localName);
                    if (!def) { supported = false; break; }
                    if (dom.GetAttributeValue(mid, sp.name).value_or(*def ? "True" : "False") != curVal)
                        isMixed = true;
                }
                if (!supported) continue;
            }
            const auto srcKind = resolvePropSourceKind(sp.name);
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddXamlSchemaProp",
                {aero::UnifiedValue{aero::StringValue{std::string_view{sp.name}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{sp.kindStr}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{sp.enumOptionsCsv}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{isMixed ? "—" : curVal}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(srcKind)},
                 aero::UnifiedValue{isMixed}});
        }

        // Supplement context-relevant attached & layout properties for multi-select mixed detection
        auto pushAttachedOrLayoutProp = [&](const char* propName, const char* kindStr, const char* enumCsv) {
            if (!pushedSchemaProps.insert(propName).second) return;
            std::string curVal;
            const bool isMixed = computePropMixed(propName, curVal);
            const auto srcKind = resolvePropSourceKind(propName);
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddXamlSchemaProp",
                {aero::UnifiedValue{aero::StringValue{std::string_view{propName}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{kindStr}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{enumCsv}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{isMixed ? "—" : curVal}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(srcKind)},
                 aero::UnifiedValue{isMixed}});
        };
        static constexpr const char* kUniversalLayoutProps[][2] = {
            {"Width", "Float"}, {"Height", "Float"},
            {"MinWidth", "Float"}, {"MaxWidth", "Float"},
            {"MinHeight", "Float"}, {"MaxHeight", "Float"},
            {"Margin", "Thickness"}, {"Padding", "Thickness"},
            {"Opacity", "Float"}, {"CornerRadius", "CornerRadius"},
        };
        for (const auto& lp : kUniversalLayoutProps) {
            pushAttachedOrLayoutProp(lp[0], lp[1], "");
        }
        if (selTag == "StackPanel" || selTag == "WrapPanel" || selTag == "UniformGrid") {
            pushAttachedOrLayoutProp("Spacing", "Float", "");
        }
        if (parentContainerTag == "Grid" ||
            dom.GetAttributeValue(selId, "Grid.Row").has_value() ||
            dom.GetAttributeValue(selId, "Grid.Column").has_value()) {
            pushAttachedOrLayoutProp("Grid.Row", "Int", "");
            pushAttachedOrLayoutProp("Grid.Column", "Int", "");
            pushAttachedOrLayoutProp("Grid.RowSpan", "Int", "");
            pushAttachedOrLayoutProp("Grid.ColumnSpan", "Int", "");
        }
        if (parentContainerTag == "Canvas" ||
            dom.GetAttributeValue(selId, "Canvas.Left").has_value() ||
            dom.GetAttributeValue(selId, "Canvas.Top").has_value() ||
            dom.GetAttributeValue(selId, "Canvas.Right").has_value() ||
            dom.GetAttributeValue(selId, "Canvas.Bottom").has_value()) {
            pushAttachedOrLayoutProp("Canvas.Left", "Float", "");
            pushAttachedOrLayoutProp("Canvas.Top", "Float", "");
            pushAttachedOrLayoutProp("Canvas.Right", "Float", "");
            pushAttachedOrLayoutProp("Canvas.Bottom", "Float", "");
        }
        if (!parentContainerTag.empty() ||
            dom.GetAttributeValue(selId, "Panel.ZIndex").has_value()) {
            pushAttachedOrLayoutProp("Panel.ZIndex", "Int", "");
        }
        if (parentContainerTag == "DockPanel" ||
            dom.GetAttributeValue(selId, "DockPanel.Dock").has_value()) {
            pushAttachedOrLayoutProp("DockPanel.Dock", "Enum", "Left,Top,Right,Bottom");
        }

        // 2. Push Routed Events + Paired RealScript Line Lookup + Existing Code-Behind Methods
        std::string pairedRsCode;
        const std::filesystem::path pairedRsPath = ResolvePairedXamlCodeBehindPath();
        if (!pairedRsPath.empty()) {
            const std::string rsKey = ToUtf8GenericStr(pairedRsPath);
            if (const auto bit = scriptBuffersByPath_.find(rsKey); bit != scriptBuffersByPath_.end()) {
                pairedRsCode = bit->second;
            } else {
                pairedRsCode = ReadFileUtf8(pairedRsPath);
            }
        }
        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlCodeBehindMethods");
        if (!pairedRsCode.empty()) {
            const auto cbMethods = XamlDesignDataSynthesizer::DiscoverCodeBehindMethods(pairedRsCode);
            for (const auto& cm : cbMethods) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddXamlCodeBehindMethod",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{cm.methodName}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{cm.signature}}},
                     aero::UnifiedValue{static_cast<std::int64_t>(cm.line1Based)}});
            }
        }
        for (const auto& evName : typeSchema.events) {
            std::string curHandler;
            if (const auto hv = dom.GetAttributeValue(selId, evName)) {
                curHandler = std::string(*hv);
            }
            const int line1 = (!curHandler.empty() && !pairedRsCode.empty())
                ? XamlDesignDataSynthesizer::FindEventHandlerLineInScript(pairedRsCode, curHandler)
                : 0;
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddXamlEventRow",
                {aero::UnifiedValue{aero::StringValue{std::string_view{evName}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{curHandler}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(line1)}});
        }

        const auto gradientDoc = XamlResourceGraphIndex::DocumentIdentity(activeXamlPath_, dom.SourceText());
        for (const char* prop : {"Background", "BorderBrush", "Foreground", "Fill", "Stroke"}) {
            using namespace xaml_inspector_gradient;
            const auto info = Inspect(xamlController_, appHost_, gradientDoc, selId, prop);
            const auto stops = info.kind == Kind::Existing ? StopsForUi(info) : std::string{};
            const std::string_view state = info.kind == Kind::Existing ? "edit" :
                (info.kind == Kind::New ? "create" : (info.kind == Kind::ReadOnly ? "readonly" : "unavailable"));
            (void)appHost_.InvokeScriptMethod(rootObj, "HostAddXamlInspectorGradientState", {
                aero::UnifiedValue{aero::StringValue{std::string_view{prop}}},
                aero::UnifiedValue{aero::StringValue{state}},
                aero::UnifiedValue{aero::StringValue{std::string_view{info.token}}},
                aero::UnifiedValue{aero::FloatValue{static_cast<float>(info.angle)}},
                aero::UnifiedValue{info.start != nullptr && info.end != nullptr},
                aero::UnifiedValue{aero::StringValue{std::string_view{stops}}}});
        }

        // 4. Push Base Element Props
        std::vector<std::string> emitted;
        for (const auto& attr : selEl->attributes) {
            if (attr.rawName.rfind("xmlns", 0) == 0) continue;
            emitted.push_back(attr.rawName);
            std::string curVal;
            const bool isMixed = computePropMixed(attr.rawName, curVal);
            const auto srcKind = resolvePropSourceKind(attr.rawName);
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddXamlElementPropEx",
                {aero::UnifiedValue{aero::StringValue{std::string_view{attr.rawName}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{isMixed ? "—" : attr.value}}},
                 aero::UnifiedValue{true},
                 aero::UnifiedValue{static_cast<std::int64_t>(srcKind)}});
        }

        std::vector<std::string> defaults = {
            "x:Name", "Visibility", "IsEnabled", "IsHitTestVisible", "Opacity", "ClipToBounds",
            "Width", "Height", "MinWidth", "MaxWidth", "MinHeight", "MaxHeight",
            "Margin", "Padding",
            "Background", "BorderBrush", "BorderThickness", "CornerRadius",
            "HorizontalAlignment", "VerticalAlignment",
            "RenderTransform", "RenderTransformOrigin", "Style", "ToolTip", "Cursor", "BlendMode"};
        const bool isShapeTag =
            selTag == "Path" || selTag == "Rectangle" || selTag == "Ellipse" ||
            selTag == "Line" || selTag == "Polygon" || selTag == "Polyline";
        const bool isTextOrControlTag =
            !isShapeTag && selTag != "Image" && selTag != "RenderTargetView" &&
            selTag != "Grid" && selTag != "StackPanel" && selTag != "Canvas" &&
            selTag != "WrapPanel" && selTag != "DockPanel" && selTag != "UniformGrid" &&
            selTag != "Border" && selTag != "ScrollViewer" && selTag != "Viewbox";
        if (isTextOrControlTag) {
            defaults.push_back("Foreground");
            defaults.push_back("FontSize");
            defaults.push_back("FontWeight");
        }
        if (selTag == "TextBlock" || selTag == "TextBox") {
            defaults.insert(defaults.begin() + 1, "Text");
            defaults.push_back("TextAlignment");
            defaults.push_back("TextWrapping");
        } else if (selTag == "Button" || selTag == "RepeatButton" || selTag == "ToggleButton" ||
                   selTag == "CheckBox" || selTag == "RadioButton" || selTag == "Label") {
            defaults.insert(defaults.begin() + 1, "Content");
            if (selTag != "Label") {
                defaults.push_back("Command");
            }
        } else if (selTag == "Slider" || selTag == "ProgressBar" || selTag == "ScrollBar") {
            defaults.push_back("Value");
            defaults.push_back("Minimum");
            defaults.push_back("Maximum");
        } else if (selTag == "Image") {
            defaults.insert(defaults.begin() + 1, "Source");
        } else if (selTag == "MotionView") {
            defaults.insert(defaults.begin() + 1, "Source");
            defaults.insert(defaults.begin() + 2, "StateMachine");
            defaults.push_back("Artboard");
            defaults.push_back("Speed");
            defaults.push_back("IsPaused");
            defaults.push_back("Glow");
        } else if (isShapeTag) {
            defaults.insert(defaults.begin() + 1, "Fill");
            defaults.insert(defaults.begin() + 2, "Stroke");
            if (selTag == "Path") {
                defaults.push_back("Data");
            }
        }
        if (selTag == "StackPanel" || selTag == "WrapPanel" || selTag == "UniformGrid") {
            defaults.push_back("Orientation");
            defaults.push_back("Spacing");
        }
        if (parentContainerTag == "Grid") {
            defaults.push_back("Grid.Row");
            defaults.push_back("Grid.Column");
            defaults.push_back("Grid.RowSpan");
            defaults.push_back("Grid.ColumnSpan");
        } else if (parentContainerTag == "Canvas") {
            defaults.push_back("Canvas.Left");
            defaults.push_back("Canvas.Top");
            defaults.push_back("Canvas.Right");
            defaults.push_back("Canvas.Bottom");
            defaults.push_back("Panel.ZIndex");
        } else if (parentContainerTag == "DockPanel") {
            defaults.push_back("DockPanel.Dock");
            defaults.push_back("Panel.ZIndex");
        } else if (!parentContainerTag.empty()) {
            defaults.push_back("Panel.ZIndex");
        }
        for (const auto& defAttr : defaults) {
            if (std::find(emitted.begin(), emitted.end(), defAttr) != emitted.end()) continue;
            std::string curVal;
            const bool isMixed = computePropMixed(defAttr, curVal);
            const auto srcKind = resolvePropSourceKind(defAttr);
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddXamlElementPropEx",
                {aero::UnifiedValue{aero::StringValue{std::string_view{defAttr}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{isMixed ? "—" : ""}}},
                 aero::UnifiedValue{false},
                 aero::UnifiedValue{static_cast<std::int64_t>(srcKind)}});
        }
    }
    {
        auto vfx = xaml_vfx::Inspect(xamlController_, ToUtf8GenericStr(activeXamlPath_));
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ ||
            xamlStoryboardRecEnabled_ || !activePreviewVsmGroup_.empty() || ActiveRuntimeBridge().IsRunning())
            vfx.token.clear();
        auto str = [](std::string_view value) { return aero::UnifiedValue{aero::StringValue{value}}; };
        (void)appHost_.InvokeScriptMethod(rootObj, "HostResetXamlVfx",
            {str(vfx.token), aero::UnifiedValue{static_cast<std::int64_t>(vfx.owner)}, aero::UnifiedValue{vfx.hasClip}});
        if (vfx.owner >= 0) {
            for (std::size_t index = 0; index < vfx.slots.size(); ++index) {
                const auto group = xaml_vfx::GroupName(static_cast<xaml_vfx::Group>(index));
                const auto& slot = vfx.slots[index];
                (void)appHost_.InvokeScriptMethod(rootObj, "HostAddXamlVfxSlot",
                    {str(group), str(slot.kind), aero::UnifiedValue{slot.sourceOnly}, aero::UnifiedValue{slot.canRemove}});
                for (const auto& f : slot.fields)
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostAddXamlVfxField",
                        {str(f.key), str(f.value)});
            }
        }
    }
    {
        const auto path = ToUtf8GenericStr(activeXamlPath_);
        auto transform = xaml_transform_3d::Inspect(xamlController_, path);
        auto key = xaml_3d_animation::Inspect(xamlController_, path);
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ ||
            !activePreviewVsmGroup_.empty() || ActiveRuntimeBridge().IsRunning())
            key.token.clear();
        const auto strKey = [](std::string_view value) { return aero::UnifiedValue{aero::StringValue{value}}; };
        (void)appHost_.InvokeScriptMethod(rootObj, "HostSetXaml3DKeyContext", {strKey(key.token), strKey(key.target)});
        if (!key.token.empty())
            for (const auto& field : key.transform.fields)
                (void)appHost_.InvokeScriptMethod(rootObj, "HostAddXaml3DKeyField",
                    {strKey(field.value), aero::UnifiedValue{field.editable}});
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ ||
            xamlStoryboardRecEnabled_ || !activePreviewVsmGroup_.empty() || ActiveRuntimeBridge().IsRunning())
            transform.token.clear();
        auto str = [](std::string_view value) { return aero::UnifiedValue{aero::StringValue{value}}; };
        (void)appHost_.InvokeScriptMethod(rootObj, "HostResetXamlTransform3D",
            {str(transform.token), aero::UnifiedValue{static_cast<std::int64_t>(transform.owner)},
             aero::UnifiedValue{static_cast<std::int64_t>(transform.kind)}});
        if (transform.kind == xaml_transform_3d::Kind::Composite)
            for (const auto& field : transform.fields)
                (void)appHost_.InvokeScriptMethod(rootObj, "HostAddXamlTransform3DField",
                    {str(field.value), aero::UnifiedValue{field.editable}});
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostCommitXamlElementProps",
        {aero::UnifiedValue{aero::StringValue{std::string_view{selTag}}},
         aero::UnifiedValue{static_cast<std::int64_t>(selId)},
         aero::UnifiedValue{static_cast<std::int64_t>(selLine1)}});

    // Selection-only refreshes must invalidate the previous owner's row IDs too.
    {
        auto interaction = xaml_interaction::Inspect(xamlController_, ToUtf8GenericStr(activeXamlPath_));
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ ||
            xamlStoryboardRecEnabled_ || !activePreviewVsmGroup_.empty() || ActiveRuntimeBridge().IsRunning()) interaction.token.clear();
        auto str = [](std::string_view v) { return aero::UnifiedValue{aero::StringValue{v}}; };
        (void)appHost_.InvokeScriptMethod(rootObj, "HostResetInteractions",
            {str(interaction.token), aero::UnifiedValue{interaction.click}, aero::UnifiedValue{interaction.drag}});
        for (const auto& row : interaction.rows) {
            const auto& a = row.action;
            (void)appHost_.InvokeScriptMethod(rootObj, "HostAddInteraction",
                {aero::UnifiedValue{static_cast<std::int64_t>(row.id)}, str(a.event), str(a.property),
                    str(a.value), str(a.target), str(row.readOnly)});
        }
        auto drop = xaml_drag_drop::Inspect(xamlController_, ToUtf8GenericStr(activeXamlPath_));
        if (activeEditorMode_ != EditorContextMode::Xaml || xamlInlinePreviewActive_ ||
            xamlStoryboardRecEnabled_ || !activePreviewVsmGroup_.empty() || ActiveRuntimeBridge().IsRunning())
            drop.token.clear();
        (void)appHost_.InvokeScriptMethod(rootObj, "HostResetXamlDragDrop",
            {str(drop.token), str(drop.caption), str(drop.chosenHost), aero::UnifiedValue{drop.collectionTarget}});
        for (const auto& field : drop.fields)
            (void)appHost_.InvokeScriptMethod(rootObj, "HostAddXamlDragDropField",
                {str(field.key), str(field.value), aero::UnifiedValue{field.editable}, aero::UnifiedValue{field.configured}});
        if (selectionOnly) (void)appHost_.InvokeScriptMethod(rootObj, "RebuildXamlTriggersUi");
    }

    if (!selectionOnly) {
        // Resolve enclosing <ControlTemplate> (from isolation scope or selected element) for PART_* validation & VSM
        std::int32_t activeTemplateId = -1;
        auto findEnclosingControlTemplate = [&](std::int32_t startId) -> std::int32_t {
            std::int32_t cur = startId;
            for (int depth = 0; depth < 32 && cur >= 0; ++depth) {
                const auto* ce = dom.GetElement(cur);
                if (!ce) break;
                const std::string& ct = ce->localName.empty() ? ce->rawName : ce->localName;
                if (ct == "ControlTemplate") return cur;
                cur = ce->parentId;
            }
            return -1;
        };
        if (isoScopeId >= 0) {
            activeTemplateId = findEnclosingControlTemplate(isoScopeId);
            if (activeTemplateId < 0) {
                if (const auto* ie = dom.GetElement(isoScopeId)) {
                    for (const std::int32_t cid : ie->children) {
                        if (const auto* ce = dom.GetElement(cid)) {
                            const std::string& ct = ce->localName.empty() ? ce->rawName : ce->localName;
                            if (ct == "ControlTemplate") {
                                activeTemplateId = cid;
                                break;
                            }
                        }
                    }
                }
            }
        }
        if (activeTemplateId < 0 && selId >= 0) {
            activeTemplateId = findEnclosingControlTemplate(selId);
        }

        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlTemplateParts");
        if (activeTemplateId >= 0) {
            const std::string targetCtrlType =
                XamlTemplateAndResourceService::ResolveTemplateTargetType(dom, activeTemplateId);
            const auto partStatuses =
                XamlTemplateAndResourceService::ValidateTemplateParts(dom, activeTemplateId);
            for (const auto& ps : partStatuses) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddXamlTemplatePart",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{ps.partName}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{ps.expectedType}}},
                     aero::UnifiedValue{ps.present},
                     aero::UnifiedValue{ps.typeMatches}});
            }
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostCommitXamlTemplateParts",
                {aero::UnifiedValue{aero::StringValue{std::string_view{targetCtrlType}}}});
        } else {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostCommitXamlTemplateParts",
                {aero::UnifiedValue{aero::StringValue{std::string_view{""}}}});
        }

        // Sync Cross-File Resources (Local + App.xaml + MergedDictionaries), VSM States, Triggers & Storyboard 2.0
        SyncXamlResourcesToUi();

        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlStates");
        const auto scope = xaml_ops::NameScopeOf(dom, isoScopeId >= 0 ? isoScopeId : (selId >= 0 ? selId : dom.RootElementId()));
        const auto vsmStates = XamlVsmAndStoryboardCodec::ListVisualStates(dom, scope);
        for (const auto& vs : vsmStates) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddXamlStateItem",
                {aero::UnifiedValue{aero::StringValue{std::string_view{vs.groupName}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{vs.stateName}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{vs.transitionLabel}}}});
        }

        const auto transitionScope = xaml_timeline_draft::Token(
            ToUtf8GenericStr(activeXamlPath_), dom.SourceText(), scope, -1, -1);
        (void)appHost_.InvokeScriptMethod(rootObj, "HostBeginXamlExactTransitions",
            {aero::StringValue{std::string_view{transitionScope}}});
        for (const auto& row : xaml_timing::ListTransitions(dom, scope)) {
            const auto str = [](std::string_view value) { return aero::UnifiedValue{aero::StringValue{value}}; };
            (void)appHost_.InvokeScriptMethod(rootObj, "HostAddXamlExactTransition",
                {str(row.ref.group), str(row.owner), str(row.ref.from), str(row.ref.to),
                 str(row.duration), str(xaml_timing::CurveName(row.curve.kind)),
                 str(xaml_timing::CurveModeName(row.curve.mode)),
                 aero::UnifiedValue{static_cast<std::int64_t>(row.ref.groupId)},
                 aero::UnifiedValue{static_cast<std::int64_t>(row.ref.transitionId)},
                 aero::UnifiedValue{row.editable}, aero::UnifiedValue{row.customStoryboard}});
        }

        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlTriggers");
        const std::int32_t trigScope = (selId >= 0) ? selId : activeTemplateId;
        auto domTriggers = XamlVsmAndStoryboardCodec::ListTriggers(dom, trigScope);
        if (domTriggers.empty() && trigScope != -1) {
            domTriggers = XamlVsmAndStoryboardCodec::ListTriggers(dom, -1);
        }
        for (const auto& trig : domTriggers) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddXamlTriggerItem",
                {aero::UnifiedValue{static_cast<std::int64_t>(trig.triggerIndex)},
                 aero::UnifiedValue{aero::StringValue{std::string_view{trig.kind}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{trig.conditionText}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{trig.settersSummary}}}});
        }
        (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitXamlTriggers");

        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlStoryboardChoices");
        // The timeline has one title/commit target. Never feed it a mixture of
        // unrelated states or same-named tracks from sibling templates.
        const auto boards = XamlVsmAndStoryboardCodec::ParseStoryboardsFromDom(dom);
        const XamlStoryboardSpec* selected = nullptr;
        const XamlStoryboardSpec* defaultBoard = nullptr;
        bool ambiguousStateBoard = false;
        for (const auto& board : boards) {
            if (board.scopeElementId != scope) continue;
            if (board.resourceStoryboard) {
                (void)appHost_.InvokeScriptMethod(rootObj, "HostAddXamlStoryboardChoice",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{board.name}}}});
                if (!defaultBoard || board.name == "Normal_Transition") defaultBoard = &board;
                if (!xamlAuthoringResourceStoryboard_.empty() && board.name == xamlAuthoringResourceStoryboard_)
                    selected = &board;
            } else if (!activePreviewVsmGroup_.empty() && board.visualStateGroup == activePreviewVsmGroup_ &&
                board.visualStateName == (activePreviewVsmState_.empty() ? "Normal" : activePreviewVsmState_)) {
                if (selected) ambiguousStateBoard = true;
                selected = &board;
            }
        }
        if (ambiguousStateBoard) selected = nullptr;
        if (!selected && !xamlAuthoringResourceStoryboard_.empty()) {
            xamlAuthoringResourceStoryboard_.clear();
            xamlStoryboardRecEnabled_ = false;
            xamlStoryboardPlaying_ = false;
            (void)appHost_.InvokeScriptMethod(rootObj, "HostResetXamlAnimationAuthoring");
        }
        if (!selected && activePreviewVsmGroup_.empty()) selected = defaultBoard;
        std::int32_t stateId = -1;
        float stateDuration = 0.f;
        for (const auto& state : vsmStates) {
            if (state.groupName != activePreviewVsmGroup_ ||
                state.stateName != (activePreviewVsmState_.empty() ? "Normal" : activePreviewVsmState_)) continue;
            if (stateId >= 0) { stateId = -1; break; }
            stateId = state.stateElementId;
            stateDuration = state.transitionSec;
        }
        if (ambiguousStateBoard) stateId = -1;
        const auto boardId = selected ? selected->elementId : -1;
        const float authoredDuration = selected ? selected->durationSec : 0.f;
        const float duration = authoredDuration > 0.f ? authoredDuration : (stateDuration > 0.f ? stateDuration : 1.f);
        const auto token = xaml_timeline_draft::Token(ToUtf8GenericStr(activeXamlPath_), dom.SourceText(), scope, boardId, stateId);
        aero::UnifiedValue keepValue;
        bool keepDraft = false;
        (void)appHost_.InvokeScriptMethod(rootObj, "HostBeginStoryboardTimelineSync",
            {aero::StringValue{std::string_view{token}}, aero::UnifiedValue{static_cast<std::int64_t>(boardId)},
             aero::UnifiedValue{static_cast<std::int64_t>(stateId)}, aero::FloatValue{duration}}, &keepValue);
        (void)keepValue.tryGetBool(keepDraft);
        if (!keepDraft) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostBeginXamlValueCurve",
                {aero::StringValue{std::string_view{token}}});
        }
        if (selected && !keepDraft) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostSetStoryboardNameForScope",
                {aero::UnifiedValue{aero::StringValue{std::string_view{selected->name}}}});
            for (const auto& tr : selected->tracks) {
                const char* kindStr = XamlVsmAndStoryboardCodec::TrackValueKindToString(tr.valueKind);
                const std::string keysSpec = XamlVsmAndStoryboardCodec::FormatTrackKeysSpec(tr);
                const std::string splineSpec = XamlVsmAndStoryboardCodec::FormatKeySplineSpec(tr.trackSpline);
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddXamlStoryboardTrackEx",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{tr.storyboardName}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{tr.targetName}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{tr.targetProperty}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{kindStr}}},
                     aero::UnifiedValue{static_cast<std::int64_t>(tr.keyFrames.size())},
                     aero::UnifiedValue{aero::StringValue{std::string_view{keysSpec}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{splineSpec}}},
                     aero::UnifiedValue{static_cast<std::int64_t>(tr.elementId)}});
                if (tr.valueKind == XamlTrackValueKind::Double) {
                    const auto curve = xaml_value_curve::Inspect(dom, scope, boardId, tr.elementId);
                    const std::string keys = xaml_value_curve::EncodePoints(curve, false);
                    const std::string samples = xaml_value_curve::EncodePoints(curve, true);
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostAddXamlValueCurveChannel",
                        {aero::UnifiedValue{static_cast<std::int64_t>(tr.elementId)},
                         aero::StringValue{std::string_view{tr.targetName}},
                         aero::StringValue{std::string_view{tr.targetProperty}},
                         aero::StringValue{std::string_view{keys}},
                         aero::StringValue{std::string_view{samples}},
                         aero::StringValue{std::string_view{curve.note}}});
                }
                if (!xaml_3d_animation::FieldOf(tr.targetProperty).empty()) {
                    std::string modes;
                    for (const auto& k : tr.keyFrames) {
                        if (!modes.empty()) modes += ';';
                        if (k.interp == XamlKeyFrameInterpKind::Linear) modes += 'L';
                        else if (k.interp == XamlKeyFrameInterpKind::Discrete) modes += 'D';
                        else if (k.interp == XamlKeyFrameInterpKind::Spline)
                            modes += "S" + XamlVsmAndStoryboardCodec::FormatKeySplineSpec(k.keySpline);
                        else modes += 'E';
                    }
                    (void)appHost_.InvokeScriptMethod(rootObj, "HostAddXaml3DTrackCurve",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{tr.targetName}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{tr.targetProperty}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{modes}}}});
                }
            }
        }
        (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitXamlStatesAndResources");
    }

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostShowContextInspector",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"Xaml"}}}});
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetHierarchyContext",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"xaml"}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{relPath}}}});
}

void StudioWorkbenchSession::SyncXamlResourcesToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlResources");
    const auto resourceDocIdentity = XamlResourceGraphIndex::DocumentIdentity(activeXamlPath_, xamlController_.SourceText());
    (void)appHost_.InvokeScriptMethod(rootObj, "HostSetXamlResourceDocument",
        {aero::UnifiedValue{aero::StringValue{std::string_view{resourceDocIdentity}}}});
    const auto& indexedResources = xamlTemplateService_.ResourceIndex().Entries();
    std::string usageCountsCsv;
    for (std::size_t ri = 0u; ri < indexedResources.size(); ++ri) {
        const auto& res = indexedResources[ri];
        const std::string& fileLabel = !res.relPath.empty() ? res.relPath : res.absPath;
        if (ri > 0u) usageCountsCsv += ',';
        usageCountsCsv += std::to_string(
            XamlTemplateAndResourceService::CountResourceUsagesInDom(xamlController_.Dom(), res.key));
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddXamlResourceItemEx",
            {aero::UnifiedValue{aero::StringValue{std::string_view{res.key}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{res.kind}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{res.previewValue}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{res.scopeLabel}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{fileLabel}}},
             aero::UnifiedValue{static_cast<std::int64_t>(res.line1Based)},
             aero::UnifiedValue{aero::StringValue{std::string_view{res.sourceIdentity}}}});
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetXamlResourceUsageCounts",
        {aero::UnifiedValue{aero::StringValue{std::string_view{usageCountsCsv}}}});

    // Push discovered project UserControls (`ui/components/*.xaml`) & Theme Dictionaries
    {
        std::string userControlsPipe;
        std::string themesPipe = "Default|BuiltIn:Light|BuiltIn:CyberNeon|BuiltIn:HighContrast";
        if (!assetDb_.ProjectRoot().empty()) {
            for (const auto& rec : assetDb_.AllAssets()) {
                if (rec.kind != AssetKind::Xaml) continue;
                const std::string rel = rec.relativePath;
                if (rel.find("components/") != std::string::npos || rel.find("Components/") != std::string::npos) {
                    const std::string stem = U8Path(rel).stem().string();
                    if (!stem.empty()) {
                        if (!userControlsPipe.empty()) userControlsPipe += '|';
                        userControlsPipe += stem;
                    }
                } else if (rel.find("Theme") != std::string::npos || rel.find("theme") != std::string::npos) {
                    themesPipe += "|" + rel;
                }
            }
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlUserControls",
            {aero::UnifiedValue{aero::StringValue{std::string_view{userControlsPipe}}}});
        const std::string effTheme = activePreviewThemeDictPath_.empty() ? "Default" : activePreviewThemeDictPath_;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlThemeDictionaries",
            {aero::UnifiedValue{aero::StringValue{std::string_view{themesPipe}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{effTheme}}}});
    }
    if (indexedResources.empty()) {
        static constexpr const char* kDefaultTokens[][3] = {
            {"Theme.Accent", "SolidColorBrush", "#2563EB"},
            {"Theme.Cyan", "SolidColorBrush", "#06B6D4"},
            {"Theme.BgCard", "SolidColorBrush", "#1E2636"},
            {"Theme.Success", "SolidColorBrush", "#22C55E"},
        };
        for (const auto& tok : kDefaultTokens) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddXamlResourceItemEx",
                {aero::UnifiedValue{aero::StringValue{std::string_view{tok[0]}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{tok[1]}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{tok[2]}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{"Theme"}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(1)},
                 aero::UnifiedValue{aero::StringValue{std::string_view{}}}});
        }
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitXamlResources");
}

void StudioWorkbenchSession::SyncScriptContextInspectorToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    std::string relPath = ToUtf8GenericStr(activeScriptPath_);
    if (!activeScriptPath_.empty() && !assetDb_.ProjectRoot().empty()) {
        std::error_code ec;
        const auto rel = std::filesystem::relative(activeScriptPath_, assetDb_.ProjectRoot(), ec);
        if (!ec) relPath = ToUtf8GenericStr(rel);
    }
    if (relPath.empty()) relPath = "(No Script Open)";

    std::string extLow = ToUtf8GenericStr(activeScriptPath_.extension());
    for (char& ch : extLow) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    const bool isCSharp = (extLow == ".cs");
    const bool isSampleData = XamlDesignDataSynthesizer::IsSampleDataJsonFile(assetDb_.ProjectRoot(), activeScriptPath_);
    const std::string langTag = isSampleData ? "json" : (isCSharp ? "cs" : "rs");

    std::string code;
    const std::string key = ToUtf8GenericStr(activeScriptPath_);
    if (const auto it = scriptBuffersByPath_.find(key); it != scriptBuffersByPath_.end()) {
        code = it->second;
    } else if (!activeScriptPath_.empty()) {
        code = ReadFileUtf8(activeScriptPath_);
    }

    int lineCount = code.empty() ? 0 : 1;
    for (char c : code) {
        if (c == '\n') ++lineCount;
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostBeginScriptOutline",
        {aero::UnifiedValue{aero::StringValue{std::string_view{key}}}});
    std::string stemName = ToUtf8GenericStr(activeScriptPath_.stem());
    std::string detectedClassName;

    auto extractIdentAfter = [](std::string_view s, std::size_t pos) -> std::string {
        while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos]))) ++pos;
        std::string out;
        while (pos < s.size() && (std::isalnum(static_cast<unsigned char>(s[pos])) || s[pos] == '_' || s[pos] == '.')) {
            out.push_back(s[pos]);
            ++pos;
        }
        return out;
    };

    std::size_t pos = 0u;
    int lineNo = 1;
    int braceDepth = 0;
    int classBraceDepth = -1;
    auto trimSv = [](std::string_view sv) -> std::string_view {
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1);
        return sv;
    };
    auto detectVisibility = [](std::string_view sv) -> std::string_view {
        if (sv.rfind("public ", 0) == 0) return "public";
        if (sv.rfind("private ", 0) == 0) return "private";
        if (sv.rfind("protected ", 0) == 0) return "protected";
        if (sv.rfind("internal ", 0) == 0) return "internal";
        return "";
    };
    auto stripModifiers = [&](std::string_view sv) -> std::string_view {
        for (;;) {
            sv = trimSv(sv);
            bool stripped = false;
            for (const char* mod : {"public ", "private ", "protected ", "internal ", "static ", "virtual ", "override ", "abstract ", "sealed ", "partial ", "readonly ", "const ", "async "}) {
                const std::size_t mlen = std::char_traits<char>::length(mod);
                if (sv.rfind(mod, 0) == 0) {
                    sv.remove_prefix(mlen);
                    stripped = true;
                    break;
                }
            }
            if (!stripped) break;
        }
        return trimSv(sv);
    };
    auto emitSym = [&](std::string_view kind, const std::string& name, const std::string& detail,
                       std::string_view vis, int depth, int ln) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddScriptSymbolEx",
            {aero::UnifiedValue{aero::StringValue{kind}},
             aero::UnifiedValue{aero::StringValue{std::string_view{name}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{detail}}},
             aero::UnifiedValue{aero::StringValue{vis}},
             aero::UnifiedValue{static_cast<std::int64_t>(depth)},
             aero::UnifiedValue{static_cast<std::int64_t>(ln)}});
    };

    if (!isSampleData && !isCSharp) {
        // Use the tolerant syntax tree, not the semantic build: classes/members
        // remain available while typing, including multiline and attributed declarations.
        using namespace realscript::syntax;
        realscript::text::SourceText source(code, key);
        realscript::diagnostics::DiagnosticBag parseDiagnostics;
        Parser parser(source, parseDiagnostics);
        const auto unit = parser.parseCompilationUnit();
        auto visibility = [](const std::vector<SyntaxToken>& mods, std::string_view implicit) -> std::string_view {
            for (const auto& mod : mods) {
                switch (mod.kind) {
                case SyntaxKind::PublicKeyword: return "public";
                case SyntaxKind::PrivateKeyword: return "private";
                case SyntaxKind::ProtectedKeyword: return "protected";
                case SyntaxKind::InternalKeyword: return "internal";
                default: break;
                }
            }
            return implicit;
        };
        auto emit = [&](std::string_view kind, const SyntaxToken& name, const std::string& detail,
                        std::string_view access, int depth) {
            if (!name.missing && !name.text.empty()) {
                emitSym(kind, name.text, detail, access, depth,
                    static_cast<int>(source.linePosition(name.span.start).line + 1));
            }
        };
        auto signature = [&](const auto& declaration) {
            std::string sig = "(";
            for (const auto& p : declaration.parameters) {
                if (sig.size() > 1) sig += ", ";
                sig += std::string(source.view(p.type.span()));
            }
            sig += ")";
            return sig;
        };
        auto emitMethod = [&](const auto& m, std::string_view implicit, int depth) {
            auto detail = signature(m);
            const auto type = source.view(m.returnType.span());
            if (!type.empty() && type != "void") detail += " -> " + std::string(type);
            emit("fn", m.identifierToken, detail, visibility(m.modifiers, implicit), depth);
        };
        auto emitType = [&](std::string_view kind, const auto& type) {
            if (type.identifierToken.missing || type.identifierToken.text.empty()) return;
            emit(kind, type.identifierToken, "", visibility(type.modifiers, ""), 0);
            for (const auto& f : type.fields)
                emit("field", f.identifierToken, std::string(source.view(f.type.span())), visibility(f.modifiers, "private"), 1);
            for (const auto& p : type.properties)
                emit("prop", p.identifierToken, std::string(source.view(p.type.span())), visibility(p.modifiers, "private"), 1);
            for (const auto& m : type.methods) emitMethod(m, "private", 1);
            for (const auto& c : type.constructors)
                emit("ctor", c.identifierToken, signature(c), visibility(c.modifiers, "private"), 1);
            for (const auto& seq : type.sequences)
                emit("fn", seq.identifierToken, signature(seq), visibility(seq.modifiers, "private"), 1);
            for (const auto& e : type.events)
                emit("event", e.identifierToken, std::string(source.view(e.delegateType.span())), visibility(e.modifiers, "private"), 1);
        };
        if (unit.moduleDeclaration) {
            const auto& mod = *unit.moduleDeclaration;
            emitSym("mod", mod.fullName(), "", "", 0,
                static_cast<int>(source.linePosition(mod.moduleKeyword.span.start).line + 1));
        }
        // The parser stores types in separate arrays; walk their source order.
        struct TypeRow { const SyntaxNode* node; std::size_t offset; };
        std::vector<TypeRow> types;
        auto collect = [&](const auto& list) {
            for (const auto& t : list) {
                if (!t.identifierToken.missing && !t.identifierToken.text.empty())
                    types.push_back({&t, t.identifierToken.span.start});
            }
        };
        collect(unit.classes); collect(unit.structs); collect(unit.interfaces); collect(unit.enums);
        std::sort(types.begin(), types.end(), [](const auto& lhs, const auto& rhs) { return lhs.offset < rhs.offset; });
        for (const auto& row : types) {
            switch (row.node->kind()) {
            case SyntaxKind::ClassDeclaration: {
                const auto& t = static_cast<const ClassDeclarationSyntax&>(*row.node);
                if (detectedClassName.empty()) detectedClassName = t.identifierToken.text;
                emitType("class", t);
                break;
            }
            case SyntaxKind::StructDeclaration:
                emitType("struct", static_cast<const StructDeclarationSyntax&>(*row.node));
                break;
            case SyntaxKind::InterfaceDeclaration: {
                const auto& t = static_cast<const InterfaceDeclarationSyntax&>(*row.node);
                emit("iface", t.identifierToken, "", visibility(t.modifiers, ""), 0);
                for (const auto& m : t.methods) emitMethod(m, "public", 1);
                break;
            }
            case SyntaxKind::EnumDeclaration: {
                const auto& t = static_cast<const EnumDeclarationSyntax&>(*row.node);
                emit("enum", t.identifierToken, "", visibility(t.modifiers, ""), 0);
                for (const auto& item : t.members) emit("field", item.identifierToken, "", "public", 1);
                break;
            }
            default: break;
            }
        }
        for (const auto& fn : unit.functions) emitMethod(fn, "internal", 0);
        for (const auto& d : unit.delegates)
            emit("fn", d.identifierToken, signature(d), visibility(d.modifiers, "internal"), 0);
    } else {
        // Keep the lightweight fallback for external C# documents.
        while (pos <= code.size()) {
            const std::size_t nl = code.find('\n', pos);
            const std::string_view rawLine = (nl == std::string_view::npos)
                ? std::string_view(code).substr(pos)
                : std::string_view(code).substr(pos, nl - pos);
            pos = (nl == std::string_view::npos) ? code.size() + 1u : nl + 1u;

            const std::string_view line = trimSv(rawLine);
            const int lineStartDepth = braceDepth;
            const bool inClassBody = (classBraceDepth >= 0 && lineStartDepth == classBraceDepth);

            if (!line.empty() && line.rfind("//", 0) != 0 && line.rfind("/*", 0) != 0 && line.rfind("*", 0) != 0) {
                const std::string_view vis = detectVisibility(line);
                const std::string_view stripped = stripModifiers(line);
                bool addedSym = false;

                if (line.rfind("module ", 0) == 0 || line.rfind("namespace ", 0) == 0) {
                    const std::size_t sp = line.find(' ');
                    const std::string sym = sp != std::string_view::npos ? extractIdentAfter(line, sp + 1u) : std::string{};
                    if (!sym.empty()) {
                        emitSym("mod", sym, "", "", 0, lineNo);
                        addedSym = true;
                    }
                }

                if (!addedSym) {
                    struct TypeKw { const char* kw; const char* kind; };
                    constexpr TypeKw kTypeKws[] = {
                        {"class ", "class"}, {"struct ", "struct"}, {"interface ", "iface"}, {"enum ", "enum"}
                    };
                    for (const auto& tk : kTypeKws) {
                        const std::size_t kwLen = std::char_traits<char>::length(tk.kw);
                        if (stripped.rfind(tk.kw, 0) == 0) {
                            const std::string sym = extractIdentAfter(stripped, kwLen);
                            if (!sym.empty()) {
                                if (detectedClassName.empty() && std::string_view(tk.kind) == "class") {
                                    detectedClassName = sym;
                                }
                                std::string baseDetail;
                                const std::size_t colon = stripped.find(':', kwLen + sym.size());
                                if (colon != std::string_view::npos) {
                                    std::string_view rest = stripped.substr(colon + 1u);
                                    const std::size_t brace = rest.find('{');
                                    if (brace != std::string_view::npos) rest = rest.substr(0, brace);
                                    rest = trimSv(rest);
                                    if (!rest.empty()) baseDetail = ": " + std::string(rest);
                                }
                                emitSym(tk.kind, sym, baseDetail, vis, 0, lineNo);
                                classBraceDepth = lineStartDepth + 1;
                                addedSym = true;
                                break;
                            }
                        }
                    }
                }

                if (!addedSym && (inClassBody || classBraceDepth < 0)) {
                    const int memDepth = inClassBody ? 1 : 0;
                    if (stripped.rfind("event ", 0) == 0) {
                        std::string_view rest = trimSv(stripped.substr(6u));
                        const std::size_t sp = rest.find(' ');
                        if (sp != std::string_view::npos) {
                            const std::string evType(trimSv(rest.substr(0, sp)));
                            const std::string evName = extractIdentAfter(rest, sp + 1u);
                            if (!evName.empty()) {
                                emitSym("event", evName, evType, vis, memDepth, lineNo);
                                addedSym = true;
                            }
                        }
                    } else if (stripped.find('(') != std::string_view::npos &&
                               stripped.find('{') != std::string_view::npos &&
                               stripped.rfind("if", 0) != 0 && stripped.rfind("for", 0) != 0 &&
                               stripped.rfind("while", 0) != 0 && stripped.rfind("switch", 0) != 0 &&
                               stripped.rfind("catch", 0) != 0 && stripped.rfind("else", 0) != 0 &&
                               stripped.find("=>") == std::string_view::npos) {
                        const std::size_t paren = stripped.find('(');
                        const std::size_t closeParen = stripped.find(')', paren);
                        std::size_t endId = paren;
                        while (endId > 0u && std::isspace(static_cast<unsigned char>(stripped[endId - 1u]))) --endId;
                        std::size_t startId = endId;
                        while (startId > 0u && (std::isalnum(static_cast<unsigned char>(stripped[startId - 1u])) || stripped[startId - 1u] == '_')) --startId;
                        if (endId > startId) {
                            const std::string fnName(stripped.substr(startId, endId - startId));
                            const std::string retType(trimSv(stripped.substr(0, startId)));
                            std::string params = "()";
                            if (closeParen != std::string_view::npos && closeParen > paren) {
                                std::string_view rawParams = trimSv(stripped.substr(paren + 1u, closeParen - paren - 1u));
                                if (rawParams.size() > 28u) {
                                    params = "(" + std::string(rawParams.substr(0, 25u)) + "...)";
                                } else {
                                    params = "(" + std::string(rawParams) + ")";
                                }
                            }
                            const bool isCtor = retType.empty() || (!detectedClassName.empty() && fnName == detectedClassName);
                            std::string detail = params;
                            if (!isCtor && !retType.empty() && retType != "void") {
                                detail += " -> " + retType;
                            }
                            emitSym(isCtor ? "ctor" : "fn", fnName, detail, vis, memDepth, lineNo);
                            addedSym = true;
                        }
                    } else if (inClassBody && stripped.find('(') == std::string_view::npos &&
                               stripped.find('{') != std::string_view::npos &&
                               stripped.find("get") != std::string_view::npos) {
                        const std::size_t br = stripped.find('{');
                        std::string_view head = trimSv(stripped.substr(0, br));
                        const std::size_t lastSp = head.find_last_of(" \t");
                        if (lastSp != std::string_view::npos) {
                            const std::string pType(trimSv(head.substr(0, lastSp)));
                            const std::string pName = extractIdentAfter(head, lastSp + 1u);
                            if (!pName.empty()) {
                                emitSym("prop", pName, pType, vis, memDepth, lineNo);
                                addedSym = true;
                            }
                        }
                    } else if (inClassBody && stripped.find('(') == std::string_view::npos &&
                               stripped.find(';') != std::string_view::npos &&
                               stripped.rfind("return", 0) != 0 && stripped.rfind("import ", 0) != 0) {
                        std::string_view decl = stripped;
                        const std::size_t eq = decl.find('=');
                        if (eq != std::string_view::npos) decl = decl.substr(0, eq);
                        const std::size_t semi = decl.find(';');
                        if (semi != std::string_view::npos) decl = decl.substr(0, semi);
                        decl = trimSv(decl);
                        const std::size_t lastSp = decl.find_last_of(" \t");
                        if (lastSp != std::string_view::npos) {
                            const std::string fType(trimSv(decl.substr(0, lastSp)));
                            const std::string fName = extractIdentAfter(decl, lastSp + 1u);
                            if (!fName.empty() && !fType.empty()) {
                                emitSym("field", fName, fType, vis, memDepth, lineNo);
                                addedSym = true;
                            }
                        }
                    }
                }
            }

            // Track brace depth ignoring string literals and line comments
            bool inStr = false;
            for (std::size_t ci = 0u; ci < rawLine.size(); ++ci) {
                const char ch = rawLine[ci];
                if (!inStr && ch == '/' && ci + 1u < rawLine.size() && rawLine[ci + 1u] == '/') break;
                if (ch == '"' && (ci == 0u || rawLine[ci - 1u] != '\\')) {
                    inStr = !inStr;
                    continue;
                }
                if (!inStr) {
                    if (ch == '{') ++braceDepth;
                    else if (ch == '}' && braceDepth > 0) {
                        --braceDepth;
                        if (classBraceDepth >= 0 && braceDepth < classBraceDepth) {
                            classBraceDepth = -1;
                        }
                    }
                }
            }
            ++lineNo;
        }
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitScriptOutline");

    const auto diags = (!activeScriptPath_.empty() && !isCSharp && !isSampleData)
        ? langBridge_.OpenOrUpdateDocument(key, code)
        : std::vector<realscript::tooling::LanguageDiagnostic>{};
    scriptDiagnosticsDirty_ = false;
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearDiagnostics");
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetScriptDiagnosticsFile",
        {aero::UnifiedValue{aero::StringValue{std::string_view{relPath}}}});
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearScriptDiagnostics");
    for (const auto& d : diags) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddDiagnostic",
            {aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.line + 1u)},
             aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.column + 1u)},
             aero::UnifiedValue{static_cast<std::int64_t>(2)},
             aero::UnifiedValue{aero::StringValue{std::string_view{d.message}}}});
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddScriptDiagnostic",
            {aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.line + 1u)},
             aero::UnifiedValue{static_cast<std::int64_t>(d.location.range.start.column + 1u)},
             aero::UnifiedValue{aero::StringValue{std::string_view{d.message}}}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitScriptDiagnostics");

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearScriptEntityRefs");
    const std::string matchName = !detectedClassName.empty() ? detectedClassName : stemName;
    if (!matchName.empty()) {
        std::vector<bridge::SchemaTreeNode> tree;
        schemaDoc_.EnumerateTreeNodes(tree);
        for (const auto& tn : tree) {
            for (const auto& cid : tn.attachedCardIds) {
                if (cid == matchName || cid.find(matchName) != std::string::npos) {
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostAddScriptEntityRef",
                        {aero::UnifiedValue{static_cast<std::int64_t>(tn.nodeId)},
                         aero::UnifiedValue{aero::StringValue{std::string_view{tn.name}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{cid}}}});
                    break;
                }
            }
        }
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitScriptEntityRefs");

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetScriptContextHeader",
        {aero::UnifiedValue{aero::StringValue{std::string_view{relPath}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{langTag}}},
         aero::UnifiedValue{static_cast<std::int64_t>(lineCount)},
         aero::UnifiedValue{static_cast<std::int64_t>(code.size())},
         aero::UnifiedValue{static_cast<std::int64_t>(diags.size())}});
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostShowContextInspector",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"Script"}}}});
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetHierarchyContext",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"script"}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{relPath}}}});
}

void StudioWorkbenchSession::SyncGraphOverviewInspectorToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    std::string relPath = ToUtf8GenericStr(activeGraphPath_);
    if (!activeGraphPath_.empty() && !assetDb_.ProjectRoot().empty()) {
        std::error_code ec;
        const auto rel = std::filesystem::relative(activeGraphPath_, assetDb_.ProjectRoot(), ec);
        if (!ec) relPath = ToUtf8GenericStr(rel);
    }
    if (relPath.empty()) relPath = "MainGraph.agraph";

    const VisualGraphDomain dom = graphEditor_.Domain();
    const char* domLabel = (dom == VisualGraphDomain::BehaviorTree)
        ? "BT"
        : (dom == VisualGraphDomain::ShaderGraph ? "Shader" : "FSM");
    const auto viewNodes = graphEditor_.BuildViewNodes();
    const auto viewLinks = graphEditor_.BuildViewLinks();

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetGraphContextHeader",
        {aero::UnifiedValue{aero::StringValue{std::string_view{relPath}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{domLabel}}},
         aero::UnifiedValue{static_cast<std::int64_t>(viewNodes.size())},
         aero::UnifiedValue{static_cast<std::int64_t>(viewLinks.size())}});

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearGraphContextNodes");
    for (const auto& vn : viewNodes) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddGraphContextNode",
            {aero::UnifiedValue{aero::StringValue{std::string_view{vn.id}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{vn.title}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{vn.category}}},
             aero::UnifiedValue{vn.isInitial}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitGraphContextNodes");
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostShowContextInspector",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"Graph"}}}});
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetHierarchyContext",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"graph"}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{relPath}}}});
}

void StudioWorkbenchSession::SyncSequencerContextInspectorToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const auto& clip = sequencerEditor_.Clip();
    std::string relPath = ToUtf8GenericStr(activeSequencerPath_);
    if (!activeSequencerPath_.empty() && !assetDb_.ProjectRoot().empty()) {
        std::error_code ec;
        const auto rel = std::filesystem::relative(activeSequencerPath_, assetDb_.ProjectRoot(), ec);
        if (!ec) relPath = ToUtf8GenericStr(rel);
    }
    if (relPath.empty()) relPath = clip.Name();

    int totalKeys = 0;
    for (const auto& tr : clip.floatTracks) {
        totalKeys += static_cast<int>(tr.keys.size());
    }

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetSequencerContextHeader",
        {aero::UnifiedValue{aero::StringValue{std::string_view{relPath}}},
         aero::UnifiedValue{aero::FloatValue{static_cast<float>(sequencerEditor_.CurrentTime())}},
         aero::UnifiedValue{aero::FloatValue{static_cast<float>(clip.Duration())}},
         aero::UnifiedValue{sequencerEditor_.IsPlaying()},
         aero::UnifiedValue{sequencerEditor_.IsAutoKeyEnabled()},
         aero::UnifiedValue{static_cast<std::int64_t>(clip.floatTracks.size())},
         aero::UnifiedValue{static_cast<std::int64_t>(totalKeys)}});

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearSequencerContextTracks");
    for (std::size_t ti = 0u; ti < clip.floatTracks.size(); ++ti) {
        const auto& tr = clip.floatTracks[ti];
        const std::string lbl = "#" + std::to_string(tr.targetEntityId) + " " + tr.componentPropPath;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddSequencerContextTrack",
            {aero::UnifiedValue{static_cast<std::int64_t>(ti)},
             aero::UnifiedValue{static_cast<std::int64_t>(tr.targetEntityId)},
             aero::UnifiedValue{aero::StringValue{std::string_view{lbl}}},
             aero::UnifiedValue{static_cast<std::int64_t>(tr.keys.size())},
             aero::UnifiedValue{ti == activeSequencerTrackIdx_}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitSequencerContextTracks");
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostShowContextInspector",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"Sequencer"}}}});
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetHierarchyContext",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"seq"}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{relPath}}}});
}

void StudioWorkbenchSession::SyncSceneAssetInspectorToUi(std::string_view relPath) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;
    selectedSceneAssetPath_ = std::string(relPath);
    const AssetRecord* rec = assetDb_.FindByRelativePath(relPath);
    const bool isPrefab = (selectedSceneAssetPath_.find("prefab") != std::string::npos);
    std::error_code ec;
    const bool isActive = (rec != nullptr && !activeScenePath_.empty() &&
                           std::filesystem::equivalent(rec->absolutePath, activeScenePath_, ec));
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetSceneAssetContext",
        {aero::UnifiedValue{aero::StringValue{std::string_view{selectedSceneAssetPath_}}},
         aero::UnifiedValue{isPrefab},
         aero::UnifiedValue{isActive}});
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostShowContextInspector",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"SceneAsset"}}}});
}

bool StudioWorkbenchSession::InsertXamlPaletteControl(std::string_view controlKind) {
    const auto& dom = xamlController_.Dom();
    if (dom.ElementCount() == 0u) return false;

    auto isMultiChildPanel = [](std::string_view tag) noexcept {
        return tag == "StackPanel" || tag == "Grid" || tag == "Canvas" ||
               tag == "DockPanel" || tag == "WrapPanel";
    };
    auto isContainerTag = [&](std::string_view tag) noexcept {
        return isMultiChildPanel(tag) || tag == "Border" || tag == "Window" ||
               tag == "UserControl" || tag == "ScrollViewer";
    };

    std::int32_t parentId = -1;
    const std::int32_t selId = xamlController_.SelectedElementId();
    if (const auto* selEl = dom.GetElement(selId)) {
        const std::string_view tag = selEl->localName.empty() ? std::string_view(selEl->rawName) : std::string_view(selEl->localName);
        if (isMultiChildPanel(tag) && !selEl->isSelfClosing) {
            parentId = selId;
        }
    }
    if (parentId < 0) {
        for (const auto& el : dom.Elements()) {
            const std::string_view tag = el.localName.empty() ? std::string_view(el.rawName) : std::string_view(el.localName);
            if (isMultiChildPanel(tag) && !el.isSelfClosing) {
                parentId = el.id;
                break;
            }
        }
    }
    if (parentId < 0) {
        if (const auto* selEl = dom.GetElement(selId)) {
            const std::string_view tag = selEl->localName.empty() ? std::string_view(selEl->rawName) : std::string_view(selEl->localName);
            if (isContainerTag(tag) && !selEl->isSelfClosing) {
                parentId = selId;
            }
        }
    }
    if (parentId < 0) {
        parentId = dom.RootElementId();
    }
    if (parentId < 0) return false;

    if (!xamlController_.InsertPaletteControl(parentId, controlKind)) {
        return false;
    }
    transactionBus_.BreakCoalesceChain();
    if (const auto* pEl = xamlController_.Dom().GetElement(parentId); pEl && !pEl->children.empty()) {
        xamlController_.SelectElement(pEl->children.back());
    }
    SyncXamlDesignerToUi(true);
    SyncGameViewportHudToUi();
    SyncStatusBarToUi();
    AppendConsoleLog(ConsoleSeverity::Info, "XAML", "Inserted palette control <" + std::string(controlKind) + ">");
    return true;
}

void StudioWorkbenchSession::SyncSequencerToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetMotionToolbarState",
        {aero::UnifiedValue{false},
         aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
         aero::UnifiedValue{false}});

    const auto& clip = sequencerEditor_.Clip();
    std::size_t keyCount = 0;
    for (const auto& tr : clip.floatTracks) {
        keyCount += tr.keys.size();
    }
    char buf[220]{};
    std::snprintf(
        buf,
        sizeof(buf),
        "Clip: %s | t=%.2fs / %.2fs | %s | AutoKey=%s | Tracks=%zu | Keys=%zu | Events=%zu",
        clip.Name().c_str(),
        sequencerEditor_.CurrentTime(),
        clip.Duration(),
        sequencerEditor_.IsPlaying() ? "PLAYING" : "PAUSED",
        sequencerEditor_.IsAutoKeyEnabled() ? "ON" : "OFF",
        clip.floatTracks.size(),
        keyCount,
        clip.eventKeys.size());
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetSequencerState",
        {aero::UnifiedValue{aero::FloatValue{static_cast<float>(sequencerEditor_.CurrentTime())}},
         aero::UnifiedValue{aero::FloatValue{static_cast<float>(clip.Duration())}},
         aero::UnifiedValue{sequencerEditor_.IsPlaying()},
         aero::UnifiedValue{aero::StringValue{std::string_view{buf}}}});
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetSequencerStageState",
        {aero::UnifiedValue{aero::StringValue{std::string_view{clip.Name()}}},
         aero::UnifiedValue{seqStageCamLocked_},
         aero::UnifiedValue{sequencerEditor_.IsPlaying()}});

    if (clip.floatTracks.empty()) {
        activeSequencerTrackIdx_ = 0u;
    } else if (activeSequencerTrackIdx_ >= clip.floatTracks.size()) {
        activeSequencerTrackIdx_ = clip.floatTracks.size() - 1u;
    }

    std::string trackLabel = "No Track";
    if (!clip.floatTracks.empty()) {
        const auto& activeTr = clip.floatTracks[activeSequencerTrackIdx_];
        trackLabel = "#" + std::to_string(activeTr.targetEntityId) + " " + activeTr.componentPropPath;
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearSequencerTracks");
    for (std::size_t ti = 0u; ti < clip.floatTracks.size(); ++ti) {
        const auto& tr = clip.floatTracks[ti];
        const std::string tLbl = "#" + std::to_string(tr.targetEntityId) + " " + tr.componentPropPath;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddSequencerTrack",
            {aero::UnifiedValue{static_cast<std::int64_t>(ti)},
             aero::UnifiedValue{aero::StringValue{std::string_view{tLbl}}},
             aero::UnifiedValue{ti == activeSequencerTrackIdx_}});
    }

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostBeginSequencerCurve",
        {aero::UnifiedValue{aero::StringValue{std::string_view{trackLabel}}},
         aero::UnifiedValue{aero::FloatValue{static_cast<float>(clip.Duration())}},
         aero::UnifiedValue{aero::FloatValue{static_cast<float>(sequencerEditor_.CurrentTime())}},
         aero::UnifiedValue{sequencerEditor_.IsAutoKeyEnabled()}});

    if (!clip.floatTracks.empty()) {
        std::vector<double> sampleTimes;
        std::vector<float> sampleValues;
        if (sequencerEditor_.SampleTrackCurvePoints(activeSequencerTrackIdx_, 64u, sampleTimes, sampleValues)) {
            const std::size_t n = std::min(sampleTimes.size(), sampleValues.size());
            for (std::size_t i = 0u; i < n; ++i) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddSequencerCurveSample",
                    {aero::UnifiedValue{aero::FloatValue{static_cast<float>(sampleTimes[i])}},
                     aero::UnifiedValue{aero::FloatValue{sampleValues[i]}}});
            }
        }
        const auto& activeKeys = clip.floatTracks[activeSequencerTrackIdx_].keys;
        for (std::size_t ki = 0u; ki < activeKeys.size(); ++ki) {
            const auto& k = activeKeys[ki];
            BezierTangentHandles handles{};
            (void)sequencerEditor_.ComputeKeyTangentHandles(activeSequencerTrackIdx_, ki, handles);
            bool isSel = false;
            for (const auto& sref : selectedSequencerKeys_) {
                if (sref.trackIdx == activeSequencerTrackIdx_ && sref.keyIdx == ki) {
                    isSel = true;
                    break;
                }
            }
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddSequencerKeyMarker",
                {aero::UnifiedValue{aero::FloatValue{static_cast<float>(k.time)}},
                 aero::UnifiedValue{aero::FloatValue{k.value}},
                 aero::UnifiedValue{static_cast<std::int64_t>(k.mode)}});
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddSequencerKeyEx",
                {aero::UnifiedValue{static_cast<std::int64_t>(activeSequencerTrackIdx_)},
                 aero::UnifiedValue{static_cast<std::int64_t>(ki)},
                 aero::UnifiedValue{aero::FloatValue{static_cast<float>(k.time)}},
                 aero::UnifiedValue{aero::FloatValue{k.value}},
                 aero::UnifiedValue{static_cast<std::int64_t>(k.mode)},
                 aero::UnifiedValue{aero::FloatValue{k.inTangent}},
                 aero::UnifiedValue{aero::FloatValue{k.outTangent}},
                 aero::UnifiedValue{aero::FloatValue{static_cast<float>(handles.inHandleTime)}},
                 aero::UnifiedValue{aero::FloatValue{handles.inHandleValue}},
                 aero::UnifiedValue{aero::FloatValue{static_cast<float>(handles.outHandleTime)}},
                 aero::UnifiedValue{aero::FloatValue{handles.outHandleValue}},
                 aero::UnifiedValue{isSel}});
        }
    }
    for (const auto& ev : clip.eventKeys) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddSequencerEventMarker",
            {aero::UnifiedValue{aero::FloatValue{static_cast<float>(ev.time)}},
             aero::UnifiedValue{aero::StringValue{std::string_view{ev.methodName}}}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitSequencerCurve");

    // Feed unified Animation Deck Timeline + Easing Curve for .aseq
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetAnimTimelineHeader",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"seq"}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{clip.Name()}}},
         aero::UnifiedValue{aero::FloatValue{static_cast<float>(sequencerEditor_.CurrentTime())}},
         aero::UnifiedValue{aero::FloatValue{static_cast<float>(std::max(0.1, clip.Duration()))}},
         aero::UnifiedValue{sequencerEditor_.IsPlaying()},
         aero::UnifiedValue{sequencerEditor_.IsAutoKeyEnabled()},
         aero::UnifiedValue{aero::StringValue{std::string_view{buf}}}});
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearAnimTimelineTracks");
    int selInterp = 2;
    float ep0 = 0.22f, ep1 = 1.00f, ep2 = 0.36f, ep3 = 1.00f;
    const int activeTrackIdx = clip.floatTracks.empty()
        ? -1
        : static_cast<int>(std::min<std::size_t>(activeSequencerTrackIdx_, clip.floatTracks.size() - 1u));
    int activeKeyIdx = -1;
    for (std::size_t ti = 0u; ti < clip.floatTracks.size(); ++ti) {
        const auto& tr = clip.floatTracks[ti];
        const std::string tLbl = "#" + std::to_string(tr.targetEntityId) + " " + tr.componentPropPath;
        const bool isAct = (ti == activeSequencerTrackIdx_);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddAnimTimelineTrack",
            {aero::UnifiedValue{static_cast<std::int64_t>(ti)},
             aero::UnifiedValue{static_cast<std::int64_t>(ti)},
             aero::UnifiedValue{aero::StringValue{std::string_view{tLbl}}},
             aero::UnifiedValue{isAct},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{1.0f}}});
        for (std::size_t ki = 0u; ki < tr.keys.size(); ++ki) {
            const auto& k = tr.keys[ki];
            bool isSel = false;
            for (const auto& sr : selectedSequencerKeys_) {
                if (sr.trackIdx == ti && sr.keyIdx == ki) {
                    isSel = true;
                    break;
                }
            }
            const float kp0 = (k.mode == KeyframeInterpMode::CubicBezier) ? std::clamp(0.25f + k.outTangent * 0.1f, 0.05f, 0.95f) : 0.33f;
            const float kp1 = (k.mode == KeyframeInterpMode::CubicBezier) ? std::clamp(0.5f + k.outTangent * 0.35f, -0.3f, 1.35f) : 0.33f;
            const float kp2 = (k.mode == KeyframeInterpMode::CubicBezier) ? std::clamp(0.75f - k.inTangent * 0.1f, 0.05f, 0.95f) : 0.67f;
            const float kp3 = (k.mode == KeyframeInterpMode::CubicBezier) ? std::clamp(0.5f + k.inTangent * 0.35f, -0.3f, 1.35f) : 0.67f;
            if (isAct && (isSel || (activeKeyIdx < 0 && ki == 0u))) {
                selInterp = static_cast<int>(k.mode);
                ep0 = kp0; ep1 = kp1; ep2 = kp2; ep3 = kp3;
                activeKeyIdx = static_cast<int>(ki);
            }
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddAnimTimelineKey",
                {aero::UnifiedValue{static_cast<std::int64_t>(ti)},
                 aero::UnifiedValue{static_cast<std::int64_t>(ki)},
                 aero::UnifiedValue{static_cast<std::int64_t>(ki)},
                 aero::UnifiedValue{aero::FloatValue{static_cast<float>(k.time)}},
                 aero::UnifiedValue{aero::FloatValue{k.value}},
                 aero::UnifiedValue{static_cast<std::int64_t>(k.mode)},
                 aero::UnifiedValue{aero::FloatValue{kp0}},
                 aero::UnifiedValue{aero::FloatValue{kp1}},
                 aero::UnifiedValue{aero::FloatValue{kp2}},
                 aero::UnifiedValue{aero::FloatValue{kp3}},
                 aero::UnifiedValue{isSel}});
        }
    }
    for (const auto& ev : clip.eventKeys) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddAnimTimelineEvent",
            {aero::UnifiedValue{aero::FloatValue{static_cast<float>(ev.time)}},
             aero::UnifiedValue{aero::StringValue{std::string_view{ev.methodName}}}});
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetAnimTimelineEasing",
        {aero::UnifiedValue{static_cast<std::int64_t>(selInterp)},
         aero::UnifiedValue{aero::FloatValue{ep0}},
         aero::UnifiedValue{aero::FloatValue{ep1}},
         aero::UnifiedValue{aero::FloatValue{ep2}},
         aero::UnifiedValue{aero::FloatValue{ep3}},
         aero::UnifiedValue{aero::FloatValue{0.0f}},
         aero::UnifiedValue{aero::FloatValue{0.0f}},
         aero::UnifiedValue{aero::FloatValue{1.0f}},
         aero::UnifiedValue{static_cast<std::int64_t>(activeTrackIdx)},
         aero::UnifiedValue{static_cast<std::int64_t>(activeKeyIdx)}});
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitAnimTimeline");
}

void StudioWorkbenchSession::SyncSequencerPlaybackTickToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const auto& clip = sequencerEditor_.Clip();
    std::size_t keyCount = 0u;
    for (const auto& tr : clip.floatTracks) keyCount += tr.keys.size();

    char buf[220]{};
    std::snprintf(
        buf,
        sizeof(buf),
        "Clip: %s | t=%.2fs / %.2fs | %s | AutoKey=%s | Tracks=%zu | Keys=%zu | Events=%zu",
        clip.Name().c_str(),
        sequencerEditor_.CurrentTime(),
        clip.Duration(),
        sequencerEditor_.IsPlaying() ? "PLAYING" : "PAUSED",
        sequencerEditor_.IsAutoKeyEnabled() ? "ON" : "OFF",
        clip.floatTracks.size(),
        keyCount,
        clip.eventKeys.size());
    const float curT = static_cast<float>(sequencerEditor_.CurrentTime());
    const float dur = static_cast<float>(std::max(0.1, clip.Duration()));
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetSequencerState",
        {aero::UnifiedValue{aero::FloatValue{curT}},
         aero::UnifiedValue{aero::FloatValue{dur}},
         aero::UnifiedValue{sequencerEditor_.IsPlaying()},
         aero::UnifiedValue{aero::StringValue{std::string_view{buf}}}});
    if (activeEditorMode_ == EditorContextMode::Sequencer) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetAnimPlayheadState",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"seq"}}},
             aero::UnifiedValue{aero::FloatValue{curT}},
             aero::UnifiedValue{aero::FloatValue{dur}},
             aero::UnifiedValue{sequencerEditor_.IsPlaying()},
             aero::UnifiedValue{aero::StringValue{std::string_view{buf}}}});
    }
}

bool StudioWorkbenchSession::CreateNewMotionAsset(
    std::string_view targetFolderRel,
    std::string_view assetName,
    float width,
    float height,
    bool openAfterCreate,
    std::filesystem::path* outCreatedAmobPath) {
    std::string folder(targetFolderRel);
    for (char& ch : folder) if (ch == '\\') ch = '/';
    while (!folder.empty() && folder.front() == '/') folder.erase(folder.begin());
    while (!folder.empty() && folder.back() == '/') folder.pop_back();
    if (folder == "." || folder == "Assets" || folder == "assets") {
        folder.clear();
    }

    std::string stem(assetName);
    const bool autoName = stem.empty();
    if (autoName) {
        stem = "NewMotion" + std::to_string(newAssetCounter_++);
    }
    if (stem.size() > 7u) {
        std::string tail = stem.substr(stem.size() - 7u);
        for (char& ch : tail) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (tail == ".anim2d") {
            return CreateNewAnim2dAsset(targetFolderRel, stem, 100.0f, 12.0f, openAfterCreate, outCreatedAmobPath);
        }
    }
    if (stem.size() > 5u && stem.substr(stem.size() - 5u) == ".amob") {
        stem.resize(stem.size() - 5u);
    }

    std::filesystem::path destDir = assetDb_.ProjectRoot().empty()
        ? (std::filesystem::temp_directory_path() / "aerostudio_motion")
        : assetDb_.ProjectRoot();
    if (!folder.empty()) {
        destDir /= folder;
    }
    std::error_code ec;
    if (stem.empty() || stem == "." || stem == ".." || stem.find_first_of("/\\:*?\"<>|") != std::string::npos) {
        AppendConsoleLog(ConsoleSeverity::Error, "Motion", "Choose a valid animation canvas file name.");
        return false;
    }
    std::filesystem::create_directories(destDir, ec);
    if (ec) {
        AppendConsoleLog(ConsoleSeverity::Error, "Motion", "Cannot create the animation canvas folder: " + ec.message());
        return false;
    }
    auto destAmob = destDir / U8Path(stem + ".amob");
    while (autoName && std::filesystem::exists(destAmob, ec) && !ec) {
        stem = "NewMotion" + std::to_string(newAssetCounter_++);
        destAmob = destDir / U8Path(stem + ".amob");
    }
    if (ec || std::filesystem::exists(destAmob, ec) || ec) {
        AppendConsoleLog(ConsoleSeverity::Error, "Motion", "Canvas already exists or cannot be checked: " + ToUtf8GenericStr(destAmob.filename()));
        return false;
    }

    // Create blank starter AMOB via temporary session or active motionEditor_
    EditorTransactionBus tmpBus;
    MotionAuthoringController creator(tmpBus);
    std::string err;
    if (!creator.CreateBlankDocument(stem, width, height, &err)) {
        AppendConsoleLog(ConsoleSeverity::Error, "Motion", err.empty() ? "Failed to create blank motion document" : err);
        return false;
    }
    if (!creator.SaveAmobFile(destAmob, &err)) {
        AppendConsoleLog(ConsoleSeverity::Error, "Motion", err.empty() ? "Failed to save new .amob asset" : err);
        return false;
    }

    if (outCreatedAmobPath) {
        *outCreatedAmobPath = destAmob;
    }
    if (!assetDb_.ProjectRoot().empty()) {
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        (void)assetDb_.ScanWorkspace(nullptr);
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        RefreshGitStatus();
        SyncAssetBrowserToUi();
    }
    AppendConsoleLog(ConsoleSeverity::Info, "Motion", "Created new motion asset: " + ToUtf8GenericStr(destAmob.filename()));
    if (openAfterCreate) {
        return OpenMotionAssetFile(destAmob, true);
    }
    return true;
}

bool StudioWorkbenchSession::CreateNewAnim2dAsset(
    std::string_view targetFolderRel,
    std::string_view assetName,
    float pixelsPerUnit,
    float defaultFps,
    bool openAfterCreate,
    std::filesystem::path* outCreatedPath) {
    std::string folder(targetFolderRel);
    for (char& ch : folder) if (ch == '\\') ch = '/';
    while (!folder.empty() && folder.front() == '/') folder.erase(folder.begin());
    while (!folder.empty() && folder.back() == '/') folder.pop_back();
    if (folder == "." || folder == "Assets" || folder == "assets") {
        folder.clear();
    }

    std::string stem(assetName);
    if (stem.empty()) {
        stem = "NewActor2D" + std::to_string(newAssetCounter_++);
    }
    if (stem.size() > 7u) {
        std::string tail = stem.substr(stem.size() - 7u);
        for (char& ch : tail) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        if (tail == ".anim2d") stem.resize(stem.size() - 7u);
    }

    std::filesystem::path destDir = assetDb_.ProjectRoot().empty()
        ? (std::filesystem::temp_directory_path() / "aerostudio_anim2d")
        : assetDb_.ProjectRoot();
    if (!folder.empty()) {
        destDir /= folder;
    }
    std::error_code ec;
    std::filesystem::create_directories(destDir, ec);
    const std::filesystem::path destAnim2d = destDir / (stem + ".anim2d");

    EditorTransactionBus tmpBus;
    MotionAuthoringController creator(tmpBus);
    std::string err;
    if (!creator.CreateBlankAnim2dDocument(stem, pixelsPerUnit, defaultFps, &err)) {
        AppendConsoleLog(ConsoleSeverity::Error, "Motion", err.empty() ? "Failed to create blank .anim2d document" : err);
        return false;
    }
    if (!creator.SaveAnim2dFile(destAnim2d, &err)) {
        AppendConsoleLog(ConsoleSeverity::Error, "Motion", err.empty() ? "Failed to save new .anim2d asset" : err);
        return false;
    }

    if (outCreatedPath) {
        *outCreatedPath = destAnim2d;
    }
    if (!assetDb_.ProjectRoot().empty()) {
        const bool wasWatching = assetDb_.IsWatcherRunning();
        if (wasWatching) assetDb_.StopBackgroundWatcher();
        (void)assetDb_.ScanWorkspace(nullptr);
        if (wasWatching) assetDb_.StartBackgroundWatcher();
        RefreshGitStatus();
        SyncAssetBrowserToUi();
    }
    AppendConsoleLog(ConsoleSeverity::Info, "Motion", "Created new 2D animation asset: " + ToUtf8GenericStr(destAnim2d.filename()));
    if (openAfterCreate) {
        return OpenMotionAssetFile(destAnim2d, true);
    }
    return true;
}

#include "MotionSvgImport.inl"

bool StudioWorkbenchSession::ImportExternalMotionFile(
    const std::filesystem::path& sourcePath,
    std::string_view targetFolderRel,
    bool openAfterImport,
    std::filesystem::path* outImportedAmobPath) {
    if (sourcePath.empty()) return false;
    std::filesystem::path absSource = sourcePath;
    if (!absSource.is_absolute()) {
        if (const auto* rec = assetDb_.FindByRelativePath(ToUtf8GenericStr(sourcePath))) {
            absSource = rec->absolutePath;
        } else if (!assetDb_.ProjectRoot().empty()) {
            absSource = assetDb_.ProjectRoot() / sourcePath;
        }
    }
    std::error_code ec;
    if (!std::filesystem::exists(absSource, ec)) {
        AppendConsoleLog(ConsoleSeverity::Error, "MotionImport", "Source file not found: " + ToUtf8GenericStr(absSource));
        return false;
    }

    std::string ext = ToUtf8GenericStr(absSource.extension());
    for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (ext != ".svg" && ext != ".riv" && ext != ".amob") {
        AppendConsoleLog(ConsoleSeverity::Error, "MotionImport", "Unsupported motion file extension: " + ext);
        return false;
    }

    std::string folder(targetFolderRel);
    for (char& ch : folder) if (ch == '\\') ch = '/';
    while (!folder.empty() && folder.front() == '/') folder.erase(folder.begin());
    while (!folder.empty() && folder.back() == '/') folder.pop_back();
    if (folder == "." || folder == "Assets" || folder == "assets") {
        folder.clear();
    }

    std::filesystem::path destDir = assetDb_.ProjectRoot().empty() ? absSource.parent_path() : assetDb_.ProjectRoot();
    if (!folder.empty()) {
        destDir /= U8Path(folder);
    }
    std::filesystem::create_directories(destDir, ec);

    std::filesystem::path destAmob = destDir / U8Path(ToUtf8GenericStr(absSource.stem()) + ".amob");
    if (ext == ".svg") {
        const auto len=std::filesystem::file_size(absSource,ec);
        if(ec||len==0||len>16u*1024u*1024u){
            AppendConsoleLog(ConsoleSeverity::Error,"MotionImport","SVG cannot be read or exceeds the 16 MiB import limit.");
            return false;
        }
        std::ifstream in(absSource,std::ios::binary);
        std::string xml(static_cast<std::size_t>(len),'\0');
        if(!in.read(xml.data(),static_cast<std::streamsize>(len)))return false;
        std::vector<std::uint8_t> bytes;
        auto* resourceStore=appHost_.World().ResourceStore();
        const auto report=CompileStudioSvg(xml,ToUtf8GenericStr(absSource.stem()),bytes,
            resourceStore?&resourceStore->Fonts():nullptr);
        for(const auto& msg:report.diagnostics)AppendConsoleLog(report.ok?ConsoleSeverity::Warn:ConsoleSeverity::Error,"MotionImport",msg);
        if(!report.ok||bytes.empty())return false;
        std::ofstream out(destAmob,std::ios::binary|std::ios::trunc);
        if(!out.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()))){
            AppendConsoleLog(ConsoleSeverity::Error,"MotionImport","Could not write imported SVG .amob.");
            return false;
        }
        AppendConsoleLog(report.skipped||!report.diagnostics.empty()?ConsoleSeverity::Warn:ConsoleSeverity::Info,
            "MotionImport","SVG import: "+std::to_string(report.shapes)+" editable shapes, "+std::to_string(report.skipped)+
            " skipped elements; "+std::to_string(report.diagnostics.size())+" reported warnings.");
    } else if (ext == ".riv") {
        std::ifstream inRiv(absSource, std::ios::binary | std::ios::ate);
        if (!inRiv.is_open()) {
            AppendConsoleLog(ConsoleSeverity::Error, "MotionImport", "Failed to read Rive file: " + ToUtf8GenericStr(absSource));
            return false;
        }
        const auto sz = inRiv.tellg();
        inRiv.seekg(0, std::ios::beg);
        std::vector<std::uint8_t> rivBytes(static_cast<std::size_t>(std::max<std::streamoff>(0, sz)));
        if (!rivBytes.empty()) {
            inRiv.read(reinterpret_cast<char*>(rivBytes.data()), static_cast<std::streamsize>(rivBytes.size()));
        }
        std::vector<std::uint8_t> amobBytes;
        const aero::motion::RiveCompileResult compileRes =
            aero::motion::CompileRiveBytesToAmob(rivBytes.data(), rivBytes.size(), amobBytes);
        for (const auto& d : compileRes.diagnostics) {
            const ConsoleSeverity sev = (d.severity == aero::motion::MotionDiagSeverity::Error)
                ? ConsoleSeverity::Error
                : (d.severity == aero::motion::MotionDiagSeverity::Warning ? ConsoleSeverity::Warn : ConsoleSeverity::Info);
            AppendConsoleLog(sev, "MotionImport", d.message);
        }
        if (!compileRes.ok || amobBytes.empty()) {
            AppendConsoleLog(ConsoleSeverity::Error, "MotionImport", "Failed to compile Rive asset: " + ToUtf8GenericStr(absSource.filename()));
            return false;
        }
        std::ofstream out(destAmob, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            AppendConsoleLog(ConsoleSeverity::Error, "MotionImport", "Failed to write baked .amob: " + ToUtf8GenericStr(destAmob));
            return false;
        }
        out.write(reinterpret_cast<const char*>(amobBytes.data()), static_cast<std::streamsize>(amobBytes.size()));
        if (!out.good()) {
            AppendConsoleLog(ConsoleSeverity::Error, "MotionImport", "I/O error writing baked .amob: " + ToUtf8GenericStr(destAmob));
            return false;
        }
        AppendConsoleLog(
            ConsoleSeverity::Info,
            "MotionImport",
            "Compiled Rive '" + ToUtf8GenericStr(absSource.filename()) + "' -> '" + ToUtf8GenericStr(destAmob.filename()) +
                "' (" + std::to_string(amobBytes.size()) + " bytes; " + std::to_string(compileRes.artboardCount) + " artboards, " + std::to_string(compileRes.clipCount) + " clips, " + std::to_string(compileRes.stateMachineCount) + " state machines; " + std::to_string(compileRes.unknownTypeKeyCount) + " unsupported objects)");
    } else {
        const auto canonSrc = std::filesystem::weakly_canonical(absSource, ec);
        const auto canonDst = std::filesystem::weakly_canonical(destAmob, ec);
        if (canonSrc != canonDst) {
            std::filesystem::copy_file(absSource, destAmob, std::filesystem::copy_options::overwrite_existing, ec);
            if (ec) {
                AppendConsoleLog(ConsoleSeverity::Error, "MotionImport", "Failed to copy .amob into project: " + ec.message());
                return false;
            }
        }
    }

    if (outImportedAmobPath) {
        *outImportedAmobPath = destAmob;
    }
    if (!assetDb_.ProjectRoot().empty()) {
        (void)assetDb_.ScanWorkspace(nullptr);
        SyncAssetBrowserToUi();
    }
    if (openAfterImport) {
        return OpenMotionAssetFile(destAmob, true);
    }
    return true;
}

bool StudioWorkbenchSession::OpenMotionAssetFile(const std::filesystem::path& absPath, bool activatePanes) {
    if (absPath.empty()) return false;
    std::string ext = ToUtf8GenericStr(absPath.extension());
    for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));

    std::string err;
    bool ok = false;
    motionEditor_.DetachLive();
    if (ext == ".anim2d") {
        ok = motionEditor_.LoadAnim2dFile(absPath, &err);
    } else if (ext == ".riv") {
        std::vector<MotionDiagnosticView> diags;
        ok = motionEditor_.ImportRiveFile(absPath, 0u, 0u, &diags, &err);
        for (const auto& d : diags) {
            const ConsoleSeverity sev = (d.severity >= 2u)
                ? ConsoleSeverity::Error
                : (d.severity == 1u ? ConsoleSeverity::Warn : ConsoleSeverity::Info);
            AppendConsoleLog(sev, "MotionImport", d.message);
        }
    } else {
        ok = motionEditor_.LoadAmobFile(absPath, 0u, 0u, &err);
    }

    if (!ok) {
        AppendConsoleLog(ConsoleSeverity::Error, "Motion",
            err.empty() ? ("Failed to open motion asset: " + ToUtf8GenericStr(absPath)) : err);
        return false;
    }

    activeMotionPath_ = absPath;
    {
        const std::string mKey = ToUtf8GenericStr(absPath);
        std::vector<std::uint8_t> curBytes;
        if (motionEditor_.ExportAmobBytes(curBytes, nullptr) && !curBytes.empty()) {
            motionBuffersByPath_[mKey] = curBytes;
            if (motionSavedBytesByPath_.find(mKey) == motionSavedBytesByPath_.end()) {
                motionSavedBytesByPath_[mKey] = curBytes;
            }
        }
    }
    inspectorShowingAsset_ = false;
    inspectorShowingGraphNode_ = false;
    inspectorShowingMotionState_ = false;
    selectedSequencerKeys_.clear();
    activeEditorMode_ = EditorContextMode::Motion;
    motionStageMode_ = motionEditor_.IsAnim2d() ? MotionStageMode::Animate : MotionStageMode::Design;
    if (motionEditor_.IsAnim2d()) {
        motionToolId_ = "select";
        anim2dCanvasKind_ = "clip";
        anim2dSelectedFocusKind_ = "clip";
        anim2dSelectedBlendSpaceStateIdx_ = -1;
        anim2dSelectedBlendPointIdx_ = -1;
    }
    motionCompanionCacheKey_.clear();
    motionCompanionSprite_ = {};
    lastSyncedMotionSmLayer_.clear();
    lastSyncedMotionSmActive_.clear();
    lastSyncedMotionSmPrev_.clear();
    lastSyncedMotionSmCurrent_.clear();
    lastMotionRenderedFrame_ = ~0ull;
    AttachMotionPreviewWorld();
    OpenOrFocusDocumentTab(absPath, DocumentAssetKind::Motion, activatePanes);
    SyncMotionToUi();
    if (activatePanes) {
        if (const aero::ObjectRef rootObj = appHost_.RootScriptObject(); rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"document_stage"}}}});
            (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"animation"}}}});
            (void)appHost_.InvokeScriptMethod(rootObj, "HostActivateDockPane", {aero::UnifiedValue{aero::StringValue{std::string_view{"inspector"}}}});
        }
    }
    const auto sum = motionEditor_.GetSummary();
    AppendConsoleLog(
        ConsoleSeverity::Info,
        "Motion",
        "Opened motion asset: " + ToUtf8GenericStr(absPath.filename()) +
            " (clips=" + std::to_string(sum.clipCount) +
            ", tracks=" + std::to_string(sum.trackCount) +
            ", colliders=" + std::to_string(sum.colliderCount) +
            ", layers=" + std::to_string(sum.layerCount) + ")");
    return true;
}

void StudioWorkbenchSession::SyncMotionStageToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid() || !motionEditor_.IsLoaded()) return;

    float abW = 512.0f, abH = 512.0f;
    (void)motionEditor_.GetArtboardSize(abW, abH);
    const std::string modeTag = (motionStageMode_ == MotionStageMode::StateMachine)
        ? "statemachine"
        : ((motionStageMode_ == MotionStageMode::Animate) ? "animate" : "design");
    const float zoomPct = motionStageZoom_ * 100.0f;
    const std::string backdropLbl = motionLiveBackdrop_ ? "HUD" : "OFF";
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetMotionStageState",
        {aero::UnifiedValue{aero::StringValue{std::string_view{modeTag}}},
         aero::UnifiedValue{aero::FloatValue{zoomPct}},
         aero::UnifiedValue{motionIkModeEnabled_},
         aero::UnifiedValue{motionShowHitboxes_},
         aero::UnifiedValue{motionLiveBackdrop_},
         aero::UnifiedValue{aero::StringValue{std::string_view{backdropLbl}}},
         aero::UnifiedValue{aero::FloatValue{abW}},
         aero::UnifiedValue{aero::FloatValue{abH}}});
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetMotionActiveTool",
        {aero::UnifiedValue{aero::StringValue{std::string_view{motionToolId_}}},
         aero::UnifiedValue{motionPenEditing_}});
    (void)InvokeShellMethod(
        appHost_, "HostSetMotionOnionSkin",
        {aero::UnifiedValue{motionOnionSkinEnabled_}});
    if (motionEditor_.IsAnim2d()) {
        std::string dirModeLabel = "Single";
        bool isMirroredDir = false;
        std::uint32_t dirSlotIdx = 0u;
        std::uint32_t dirTotalSlots = 1u;
        std::string docName = activeMotionPath_.empty()
            ? std::string("Untitled.anim2d")
            : ToUtf8GenericStr(activeMotionPath_.filename());
        std::string crumb = docName;
        if (const auto* a = motionEditor_.GetAnim2DAsset()) {
            const std::uint32_t ci = motionEditor_.ActiveClipIndex();
            const std::uint32_t li = motionEditor_.ActiveLayerIndex();
            const std::string layerNm = (li < a->layers.size()) ? a->layers[li].name : std::string("Base");
            if (ci < a->clips.size()) {
                const auto dm = a->clips[ci].dirMode;
                dirModeLabel = aero_engine::anim2d::DirectionModeToString(dm);
                isMirroredDir = motionEditor_.Anim2dIsCurrentDirMirrored(ci);
                dirSlotIdx = motionEditor_.Anim2dCurrentDirSlot(ci);
                dirTotalSlots = aero_engine::anim2d::Anim2DControllerAsset::ExpectedDirSlotCount(dm);
                if (dm == aero_engine::anim2d::Anim2DDirectionMode::Single ||
                    dm == aero_engine::anim2d::Anim2DDirectionMode::FlipX2Way) {
                    anim2dTurntableActive_ = false;
                }
            }
            if (anim2dCanvasKind_ == "actor" || anim2dSelectedFocusKind_ == "actor") {
                crumb += "  ›  " + (a->name.empty() ? std::string("Actor2D") : a->name) + " [Actor2D]";
            } else if (anim2dCanvasKind_ == "blendspace2d" &&
                       li < a->layers.size() &&
                       anim2dSelectedBlendSpaceStateIdx_ >= 0 &&
                       static_cast<std::size_t>(anim2dSelectedBlendSpaceStateIdx_) < a->layers[li].states.size()) {
                const auto& st = a->layers[li].states[static_cast<std::size_t>(anim2dSelectedBlendSpaceStateIdx_)];
                crumb += "  ›  " + layerNm + "  ›  State Machine  ›  " + st.name + " [BlendSpace2D]";
            } else if (anim2dCanvasKind_ == "tree" || motionStageMode_ == MotionStageMode::StateMachine) {
                crumb += "  ›  " + layerNm + "  ›  State Machine";
            } else {
                const std::string clipNm = (ci < a->clips.size()) ? a->clips[ci].name : std::string("Animation");
                crumb += "  ›  " + clipNm;
            }
        }
        (void)InvokeShellMethod(
            appHost_, "HostSetMotionAnim2dMode",
            {aero::UnifiedValue{true},
             aero::UnifiedValue{static_cast<std::int64_t>(motionEditor_.Anim2DDirectionIndex())},
             aero::UnifiedValue{aero::StringValue{std::string_view{dirModeLabel}}}});
        (void)InvokeShellMethod(
            appHost_, "HostSetAnim2dDirectionExtras",
            {aero::UnifiedValue{isMirroredDir},
             aero::UnifiedValue{static_cast<std::int64_t>(dirSlotIdx)},
             aero::UnifiedValue{static_cast<std::int64_t>(dirTotalSlots)},
             aero::UnifiedValue{anim2dTurntableActive_}});
        (void)InvokeShellMethod(
            appHost_, "HostSetAnim2dPreviewFlipX",
            {aero::UnifiedValue{anim2dPreviewFlipX_}});
        (void)InvokeShellMethod(
            appHost_, "HostSetAnim2dWorkspaceMode",
            {aero::UnifiedValue{true},
             aero::UnifiedValue{aero::StringValue{std::string_view{anim2dCanvasKind_}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{crumb}}}});
    } else {
        anim2dTurntableActive_ = false;
        (void)InvokeShellMethod(
            appHost_, "HostSetMotionAnim2dMode",
            {aero::UnifiedValue{false},
             aero::UnifiedValue{static_cast<std::int64_t>(16)},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}}});
        (void)InvokeShellMethod(
            appHost_, "HostSetAnim2dDirectionExtras",
            {aero::UnifiedValue{false},
             aero::UnifiedValue{static_cast<std::int64_t>(0)},
             aero::UnifiedValue{static_cast<std::int64_t>(1)},
             aero::UnifiedValue{false}});
        (void)InvokeShellMethod(
            appHost_, "HostSetAnim2dWorkspaceMode",
            {aero::UnifiedValue{false},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}}});
    }
    SyncDesignDataPresetToUi();
}

void StudioWorkbenchSession::SyncMotionStateMachineToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid() || !motionEditor_.IsLoaded()) return;

    const auto proj = motionEditor_.BuildStateMachineGraphView(motionEditor_.ActiveLayerIndex());
    const std::string smName = proj.stateMachineName.empty() ? "StateMachine" : proj.stateMachineName;
    const std::string layerName = proj.layerName.empty() ? ("Layer " + std::to_string(proj.layerIndex)) : proj.layerName;

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostClearMotionSmGraph",
        {aero::UnifiedValue{aero::StringValue{std::string_view{smName}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{layerName}}}});

    for (const auto& vn : proj.nodes) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddMotionSmNode",
            {aero::UnifiedValue{aero::StringValue{std::string_view{vn.id}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{vn.title}}},
             aero::UnifiedValue{aero::FloatValue{vn.x}},
             aero::UnifiedValue{aero::FloatValue{vn.y}},
             aero::UnifiedValue{vn.isInitial},
             aero::UnifiedValue{vn.isActiveRuntime},
             aero::UnifiedValue{aero::StringValue{std::string_view{vn.category}}}});
    }
    for (const auto& vl : proj.links) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddMotionSmLink",
            {aero::UnifiedValue{aero::StringValue{std::string_view{vl.fromNodeId}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{vl.toNodeId}}},
             aero::UnifiedValue{vl.isHotRuntime},
             aero::UnifiedValue{aero::StringValue{std::string_view{vl.label}}}});
    }

    const auto clips = motionEditor_.GetClips();
    const auto* a2Asset = motionEditor_.IsAnim2d() ? motionEditor_.GetAnim2DAsset() : nullptr;
    std::string clipsCsv;
    std::string groupsCsv;
    std::string fpsCsv;
    std::string framesCsv;
    for (std::size_t i = 0u; i < clips.size(); ++i) {
        if (i > 0u) {
            clipsCsv.push_back('|');
            groupsCsv.push_back('|');
            fpsCsv.push_back('|');
            framesCsv.push_back('|');
        }
        clipsCsv += clips[i].name;
        groupsCsv += clips[i].groupName;
        char fbuf[24]{};
        std::snprintf(fbuf, sizeof(fbuf), "%.1f", clips[i].fps);
        fpsCsv += fbuf;
        if (a2Asset && i < a2Asset->clips.size() && !a2Asset->clips[i].visualTracks.empty()) {
            framesCsv += std::to_string(a2Asset->clips[i].visualTracks[0].frames.size());
        } else {
            framesCsv += "0";
        }
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetMotionSmClips",
        {aero::UnifiedValue{aero::StringValue{std::string_view{clipsCsv}}},
         aero::UnifiedValue{static_cast<std::int64_t>(motionEditor_.ActiveClipIndex())}});
    (void)InvokeShellMethod(
        appHost_, "HostSetMotionClipMeta",
        {aero::UnifiedValue{aero::StringValue{std::string_view{groupsCsv}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{fpsCsv}}}});
    (void)InvokeShellMethod(
        appHost_, "HostSetMotionClipFrameCounts",
        {aero::UnifiedValue{aero::StringValue{std::string_view{framesCsv}}}});

    std::string selId;
    std::string selTitle;
    std::string selClipName;
    bool selIsEntry = false;
    std::int64_t selKind = 3;
    std::int64_t selClipIndex = -1;
    std::string selBlendSummary;
    if (motionEditor_.SelectedStateIndex() != MOTION_EDITOR_INVALID_INDEX) {
        const std::uint32_t selIdx = motionEditor_.SelectedStateIndex();
        selId = "sm_l" + std::to_string(proj.layerIndex) + "_s" + std::to_string(selIdx);
        const auto states = motionEditor_.GetLayerStates(proj.layerIndex);
        if (selIdx < states.size()) {
            selTitle = states[selIdx].name;
            selIsEntry = states[selIdx].isEntry;
            selKind = static_cast<std::int64_t>(states[selIdx].kind);
            if (states[selIdx].clipIndex < clips.size()) {
                selClipIndex = static_cast<std::int64_t>(states[selIdx].clipIndex);
                selClipName = clips[states[selIdx].clipIndex].name;
            }
            if (states[selIdx].kind == 4u && a2Asset &&
                proj.layerIndex < a2Asset->layers.size() &&
                selIdx < a2Asset->layers[proj.layerIndex].states.size()) {
                const auto& bs = a2Asset->layers[proj.layerIndex].states[selIdx];
                selBlendSummary = bs.blendParamX + " / " + bs.blendParamY +
                    " (" + std::to_string(bs.blendPoints.size()) + " pts)";
            } else if (states[selIdx].kind >= 4u) {
                const auto blends = motionEditor_.GetStateBlendEntries(proj.layerIndex, selIdx);
                for (const auto& [bClip, bThresh] : blends) {
                    if (!selBlendSummary.empty()) selBlendSummary += ", ";
                    const std::string cName = (bClip < clips.size()) ? clips[bClip].name : ("Clip#" + std::to_string(bClip));
                    char bbuf[96]{};
                    std::snprintf(bbuf, sizeof(bbuf), "%s@%.2f", cName.c_str(), bThresh);
                    selBlendSummary += bbuf;
                }
                const std::uint32_t prevClip = motionEditor_.ResolveStatePreviewClipIndex(proj.layerIndex, selIdx);
                if (selClipName.empty() && prevClip < clips.size()) {
                    selClipName = clips[prevClip].name;
                }
            }
        }
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetMotionSmSelectedState",
        {aero::UnifiedValue{aero::StringValue{std::string_view{selId}}}});
    (void)InvokeShellMethod(
        appHost_, "HostSetMotionSmSelectedMeta",
        {aero::UnifiedValue{aero::StringValue{std::string_view{selId}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{selTitle}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{selClipName}}},
         aero::UnifiedValue{selIsEntry}});
    (void)InvokeShellMethod(
        appHost_, "HostSetMotionSmSelectedExtra",
        {aero::UnifiedValue{selKind},
         aero::UnifiedValue{selClipIndex},
         aero::UnifiedValue{aero::StringValue{std::string_view{selBlendSummary}}}});

    (void)InvokeShellMethod(appHost_, "HostClearMotionSmSelectedTransitions");
    if (motionEditor_.SelectedStateIndex() != MOTION_EDITOR_INVALID_INDEX) {
        const std::uint32_t selIdx = motionEditor_.SelectedStateIndex();
        const auto transitions = motionEditor_.GetLayerTransitions(proj.layerIndex);
        for (const auto& tr : transitions) {
            if (tr.fromStateIndex != selIdx) continue;
            (void)InvokeShellMethod(
                appHost_, "HostAddMotionSmSelectedTransition",
                {aero::UnifiedValue{static_cast<std::int64_t>(tr.globalIndex)},
                 aero::UnifiedValue{aero::StringValue{std::string_view{tr.toStateName}}},
                 aero::UnifiedValue{aero::FloatValue{tr.durationSec}},
                 aero::UnifiedValue{tr.hasExitTime},
                 aero::UnifiedValue{aero::FloatValue{tr.exitTimeNormalized}},
                 aero::UnifiedValue{tr.canInterrupt}});
            const auto conds = motionEditor_.GetTransitionConditions(tr.globalIndex);
            for (const auto& c : conds) {
                (void)InvokeShellMethod(
                    appHost_, "HostAddMotionSmTransitionCondition",
                    {aero::UnifiedValue{static_cast<std::int64_t>(tr.globalIndex)},
                     aero::UnifiedValue{static_cast<std::int64_t>(c.globalIndex)},
                     aero::UnifiedValue{static_cast<std::int64_t>(c.localIndex)},
                     aero::UnifiedValue{static_cast<std::int64_t>(c.inputIndex)},
                     aero::UnifiedValue{aero::StringValue{std::string_view{c.inputName}}},
                     aero::UnifiedValue{static_cast<std::int64_t>(c.op)},
                     aero::UnifiedValue{aero::StringValue{std::string_view{c.opLabel}}},
                     aero::UnifiedValue{aero::FloatValue{c.threshold}}});
            }
        }
    }

    (void)InvokeShellMethod(appHost_, "HostClearMotionSmParams");
    const auto smInputs = motionEditor_.GetInputs();
    for (const auto& in : smInputs) {
        std::string kindTag = "Float";
        if (in.kind == 3u && motionEditor_.IsAnim2d()) {
            kindTag = "Trigger";
        } else if (in.kind == 2u || (in.kind == 1u && !motionEditor_.IsAnim2d())) {
            kindTag = motionEditor_.IsAnim2d() ? "Bool" : ((in.kind == 2u) ? "Trigger" : "Bool");
        } else if (in.kind == 1u) {
            kindTag = "Int";
        }
        (void)InvokeShellMethod(
            appHost_, "HostAddMotionSmParam",
            {aero::UnifiedValue{static_cast<std::int64_t>(in.index)},
             aero::UnifiedValue{aero::StringValue{std::string_view{in.name}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{kindTag}}},
             aero::UnifiedValue{aero::FloatValue{in.currentValue}},
             aero::UnifiedValue{aero::FloatValue{in.defaultValue}}});
    }
    (void)InvokeShellMethod(appHost_, "HostCommitMotionSmParams");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitMotionSmGraph");
    if (motionEditor_.IsAnim2d()) {
        SyncAnim2dBlendSpaceToUi();
    }
}

void StudioWorkbenchSession::SyncAnim2dBlendSpaceToUi() {
    if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return;
    const auto* a2 = motionEditor_.GetAnim2DAsset();
    if (!a2) return;
    (void)InvokeShellMethod(appHost_, "HostClearAnim2dBlendSpace");

    const std::uint32_t li = motionEditor_.ActiveLayerIndex();
    if (li >= a2->layers.size() ||
        anim2dSelectedBlendSpaceStateIdx_ < 0 ||
        static_cast<std::size_t>(anim2dSelectedBlendSpaceStateIdx_) >= a2->layers[li].states.size()) {
        (void)InvokeShellMethod(appHost_, "HostCommitAnim2dBlendSpace");
        return;
    }
    const std::uint32_t si = static_cast<std::uint32_t>(anim2dSelectedBlendSpaceStateIdx_);
    const auto& st = a2->layers[li].states[si];
    if (st.kind != aero_engine::anim2d::Anim2DSmStateKind::BlendSpace2D &&
        st.kind != aero_engine::anim2d::Anim2DSmStateKind::BlendSpace1D) {
        (void)InvokeShellMethod(appHost_, "HostCommitAnim2dBlendSpace");
        return;
    }

    float curX = 0.0f;
    float curY = 0.0f;
    for (const auto& in : motionEditor_.GetInputs()) {
        if (in.name == st.blendParamX) curX = in.currentValue;
        if (in.name == st.blendParamY) curY = in.currentValue;
    }

    (void)InvokeShellMethod(
        appHost_, "HostSetAnim2dBlendSpaceMeta",
        {aero::UnifiedValue{static_cast<std::int64_t>(li)},
         aero::UnifiedValue{static_cast<std::int64_t>(si)},
         aero::UnifiedValue{aero::StringValue{std::string_view{st.name}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{st.blendParamX}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{st.blendParamY}}},
         aero::UnifiedValue{aero::FloatValue{curX}},
         aero::UnifiedValue{aero::FloatValue{curY}},
         aero::UnifiedValue{static_cast<std::int64_t>(anim2dSelectedBlendPointIdx_)}});

    int nearestIdx = -1;
    float bestD2 = 1e30f;
    for (int pi = 0; pi < static_cast<int>(st.blendPoints.size()); ++pi) {
        const auto& bp = st.blendPoints[static_cast<std::size_t>(pi)];
        const float dx = bp.x - curX;
        const float dy = bp.y - curY;
        const float d2 = dx * dx + dy * dy;
        if (d2 < bestD2) {
            bestD2 = d2;
            nearestIdx = pi;
        }
    }
    for (int pi = 0; pi < static_cast<int>(st.blendPoints.size()); ++pi) {
        const auto& bp = st.blendPoints[static_cast<std::size_t>(pi)];
        (void)InvokeShellMethod(
            appHost_, "HostAddAnim2dBlendPoint",
            {aero::UnifiedValue{static_cast<std::int64_t>(pi)},
             aero::UnifiedValue{aero::StringValue{std::string_view{bp.clipName}}},
             aero::UnifiedValue{aero::FloatValue{bp.x}},
             aero::UnifiedValue{aero::FloatValue{bp.y}},
             aero::UnifiedValue{bp.flipX},
             aero::UnifiedValue{pi == nearestIdx}});
    }
    (void)InvokeShellMethod(appHost_, "HostCommitAnim2dBlendSpace");
}

void StudioWorkbenchSession::SyncMotionTimelineToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid() || !motionEditor_.IsLoaded()) return;

    const auto sum = motionEditor_.GetSummary();
    const auto clips = motionEditor_.GetClips();
    const std::uint32_t clipIdx = motionEditor_.ActiveClipIndex();
    const std::string clipName = (clipIdx < clips.size()) ? clips[clipIdx].name : "NoClip";
    const float clipFps = (clipIdx < clips.size() && clips[clipIdx].fps > 0.5f) ? clips[clipIdx].fps : 60.0f;
    const float duration = (clipIdx < clips.size()) ? std::max(0.05f, clips[clipIdx].durationSec) : 1.0f;
    const auto spriteFrames = motionEditor_.GetSpriteFrames();
    const auto tracks = (clipIdx < clips.size()) ? motionEditor_.GetClipTracks(clipIdx) : std::vector<MotionTrackView>{};
    const auto events = (clipIdx < clips.size()) ? motionEditor_.GetClipEventKeys(clipIdx) : std::vector<MotionEventKeyView>{};

    std::size_t keyCount = 0u;
    for (const auto& tr : tracks) keyCount += tr.keyframeCount;

    char buf[260]{};
    std::snprintf(
        buf,
        sizeof(buf),
        "Motion: %s | t=%.2fs / %.2fs | %s | Tracks=%zu | Keys=%zu | Events=%zu | Colliders=%u",
        clipName.c_str(),
        motionEditor_.CurrentTime(),
        duration,
        motionEditor_.IsPlaying() ? "PLAYING" : "PAUSED",
        tracks.size(),
        keyCount,
        events.size(),
        sum.colliderCount);

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetAnimTimelineHeader",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"motion"}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{clipName}}},
         aero::UnifiedValue{aero::FloatValue{motionEditor_.CurrentTime()}},
         aero::UnifiedValue{aero::FloatValue{duration}},
         aero::UnifiedValue{motionEditor_.IsPlaying()},
         aero::UnifiedValue{motionEditor_.IsAutoKeyEnabled()},
         aero::UnifiedValue{aero::StringValue{std::string_view{buf}}}});
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearAnimTimelineTracks");
    if (!motionEditor_.IsAnim2d()) {
        (void)InvokeShellMethod(appHost_, "HostSetMotionValueCurveClip",
            {aero::UnifiedValue{clipIdx < clips.size() ? static_cast<std::int64_t>(clipIdx) : std::int64_t{-1}}});
    }
    (void)InvokeShellMethod(
        appHost_, "HostSetAnimTimelineFps",
        {aero::UnifiedValue{aero::FloatValue{clipFps}}});

    const std::uint32_t activeTrIdx = tracks.empty()
        ? 0u
        : std::min<std::uint32_t>(motionEditor_.ActiveLocalTrackIndex(), static_cast<std::uint32_t>(tracks.size() - 1u));

    int easeInterp = 2;
    float ep0 = 0.22f, ep1 = 1.00f, ep2 = 0.36f, ep3 = 1.00f;
    float spStiff = 0.0f, spDamp = 0.0f, spMass = 1.0f;
    int activeTrackGlobalIdx = -1;
    int activeKeyGlobalIdx = -1;

    for (std::size_t ti = 0u; ti < tracks.size(); ++ti) {
        const auto& tr = tracks[ti];
        const std::string tLbl = tr.targetNodeName + "." + tr.propTargetName;
        const bool isAct = (ti == activeTrIdx);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddAnimTimelineTrack",
            {aero::UnifiedValue{static_cast<std::int64_t>(ti)},
             aero::UnifiedValue{static_cast<std::int64_t>(tr.globalIndex)},
             aero::UnifiedValue{aero::StringValue{std::string_view{tLbl}}},
             aero::UnifiedValue{isAct},
             aero::UnifiedValue{aero::FloatValue{tr.springStiffness}},
             aero::UnifiedValue{aero::FloatValue{tr.springDamping}},
             aero::UnifiedValue{aero::FloatValue{tr.springMass}}});
        const bool isSpriteSlotTrack =
            (tr.propTarget == static_cast<std::uint16_t>(aero::motion::MotionPropTarget::SlotAttachment));
        const bool isFrameSetTrack =
            (tr.propTarget == static_cast<std::uint16_t>(aero::motion::MotionPropTarget::CustomScalar0)) &&
            (tr.targetNodeName.find("FrameSet") != std::string::npos || motionCompanionSprite_.valid);
        if (!motionEditor_.IsAnim2d() && IsMotionValueCurve(tr)) {
            (void)InvokeShellMethod(appHost_, "HostEnableMotionValueCurveTrack",
                {aero::UnifiedValue{static_cast<std::int64_t>(ti)}});
        }
        if (isSpriteSlotTrack || isFrameSetTrack) {
            (void)InvokeShellMethod(
                appHost_, "HostSetAnimTimelineTrackKind",
                {aero::UnifiedValue{static_cast<std::int64_t>(ti)}, aero::UnifiedValue{true}});
        }

        const auto keys = motionEditor_.GetTrackKeyframes(tr.globalIndex);
        if (isAct) {
            activeTrackGlobalIdx = static_cast<int>(tr.globalIndex);
            spStiff = tr.springStiffness;
            spDamp = tr.springDamping;
            spMass = tr.springMass;
        }
        for (std::size_t ki = 0u; ki < keys.size(); ++ki) {
            const auto& k = keys[ki];
            const bool isSel = std::any_of(
                selectedSequencerKeys_.begin(),
                selectedSequencerKeys_.end(),
                [ti, ki](const KeyframeRef& r) { return r.trackIdx == ti && r.keyIdx == ki; });
            if (isAct && (isSel || (activeKeyGlobalIdx < 0 && ki == 0u))) {
                easeInterp = static_cast<int>(k.interpKind);
                ep0 = k.p0;
                ep1 = k.p1;
                ep2 = k.p2;
                ep3 = k.p3;
                if (ep0 == 0.0f && ep1 == 0.0f && ep2 == 0.0f && ep3 == 0.0f) {
                    if (k.interpKind == 0u || k.interpKind == 1u) {
                        ep0 = 0.33f; ep1 = 0.33f; ep2 = 0.67f; ep3 = 0.67f;
                    } else {
                        ep0 = 0.22f; ep1 = 1.00f; ep2 = 0.36f; ep3 = 1.00f;
                    }
                }
                activeKeyGlobalIdx = static_cast<int>(k.globalIndex);
            }
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddAnimTimelineKey",
                {aero::UnifiedValue{static_cast<std::int64_t>(ti)},
                 aero::UnifiedValue{static_cast<std::int64_t>(ki)},
                 aero::UnifiedValue{static_cast<std::int64_t>(k.globalIndex)},
                 aero::UnifiedValue{aero::FloatValue{k.timeSec}},
                 aero::UnifiedValue{aero::FloatValue{k.scalarValue}},
                 aero::UnifiedValue{static_cast<std::int64_t>(k.interpKind)},
                 aero::UnifiedValue{aero::FloatValue{k.p0}},
                 aero::UnifiedValue{aero::FloatValue{k.p1}},
                 aero::UnifiedValue{aero::FloatValue{k.p2}},
                 aero::UnifiedValue{aero::FloatValue{k.p3}},
                 aero::UnifiedValue{isSel}});
            if (isSpriteSlotTrack) {
                const std::size_t sfIdx = static_cast<std::size_t>(std::max<long>(0L, std::lround(k.scalarValue)));
                if (sfIdx < spriteFrames.size() && !spriteFrames[sfIdx].sliceName.empty()) {
                    (void)InvokeShellMethod(
                        appHost_, "HostSetAnimTimelineKeyLabel",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{spriteFrames[sfIdx].sliceName}}}});
                } else {
                    (void)InvokeShellMethod(
                        appHost_, "HostSetAnimTimelineKeyLabel",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{"Frame"}}}});
                }
            } else if (isFrameSetTrack) {
                const long fsIdx = std::max<long>(0L, std::lround(k.scalarValue));
                const std::string fsLabel = "Set #" + std::to_string(fsIdx);
                (void)InvokeShellMethod(
                    appHost_, "HostSetAnimTimelineKeyLabel",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{fsLabel}}}});
            } else {
                (void)InvokeShellMethod(
                    appHost_, "HostSetAnimTimelineKeyLabel",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{""}}}});
            }
        }
    }
    for (const auto& ev : events) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddAnimTimelineEvent",
            {aero::UnifiedValue{aero::FloatValue{ev.timeSec}},
             aero::UnifiedValue{aero::StringValue{std::string_view{ev.name}}}});
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetAnimTimelineEasing",
        {aero::UnifiedValue{static_cast<std::int64_t>(easeInterp)},
         aero::UnifiedValue{aero::FloatValue{ep0}},
         aero::UnifiedValue{aero::FloatValue{ep1}},
         aero::UnifiedValue{aero::FloatValue{ep2}},
         aero::UnifiedValue{aero::FloatValue{ep3}},
         aero::UnifiedValue{aero::FloatValue{spStiff}},
         aero::UnifiedValue{aero::FloatValue{spDamp}},
         aero::UnifiedValue{aero::FloatValue{spMass}},
         aero::UnifiedValue{static_cast<std::int64_t>(activeTrackGlobalIdx)},
         aero::UnifiedValue{static_cast<std::int64_t>(activeKeyGlobalIdx)}});
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitAnimTimeline");
    if (motionEditor_.IsAnim2d()) {
        (void)InvokeShellMethod(appHost_, "HostClearAnim2dFrameStrip");
        if (const auto* a2 = motionEditor_.GetAnim2DAsset(); a2 && clipIdx < a2->clips.size()) {
            const auto& clip = a2->clips[clipIdx];
            const std::uint32_t curDirSlot = motionEditor_.Anim2dCurrentDirSlot(clipIdx);
            const bool isMirrored = motionEditor_.Anim2dIsCurrentDirMirrored(clipIdx);
            const std::string& activeSkin = motionEditor_.Anim2DPreviewSkin();

            auto findSlotTexPath = [&](const std::string& slotName) -> std::string {
                const std::string want = !slotName.empty()
                    ? slotName
                    : (!clip.defaultSlot.empty() ? clip.defaultSlot : a2->defaultSlot);
                if (!activeSkin.empty()) {
                    const std::uint32_t skIdx = a2->FindSkinIndex(activeSkin);
                    if (skIdx < a2->skins.size()) {
                        for (const auto& ov : a2->skins[skIdx].overrides) {
                            if (ov.slotName == want && !ov.baseColorPath.empty()) return ov.baseColorPath;
                        }
                    }
                }
                for (const auto& sl : a2->slots) {
                    if (sl.name == want && !sl.baseColorPath.empty()) return sl.baseColorPath;
                }
                for (const auto& sl : a2->slots) {
                    if (!sl.baseColorPath.empty()) return sl.baseColorPath;
                }
                return {};
            };

            const std::string clipTexPath = findSlotTexPath(clip.defaultSlot);
            const SoftwareViewportTexCacheEntry* clipTex = clipTexPath.empty()
                ? nullptr
                : LoadCachedViewportTexture(clipTexPath);
            const std::string clipUri = clipTexPath.empty() ? std::string{} : ("anim2d_atlas://" + clipTexPath);
            const float totalDur = std::max(0.05f, clip.cachedDurationSec);

            auto resolveSliceForDir = [&](const aero_engine::anim2d::Anim2DVisualTrackDef& vt,
                                          std::uint32_t fi,
                                          bool& outHasDirOv) -> std::string {
                outHasDirOv = false;
                std::string sl = (fi < vt.frames.size()) ? vt.frames[fi].sliceName : std::string{};
                if (!vt.slicePattern.empty()) {
                    sl = aero_engine::anim2d::Anim2DControllerAsset::ExpandSlicePattern(vt.slicePattern, fi, curDirSlot);
                }
                for (const auto& ov : vt.dirOverrides) {
                    if (ov.dirIndex == static_cast<std::int32_t>(curDirSlot) &&
                        (ov.frameIndex < 0 || ov.frameIndex == static_cast<std::int32_t>(fi))) {
                        outHasDirOv = true;
                        if (!ov.sliceName.empty()) sl = ov.sliceName;
                    }
                }
                return sl;
            };

            // Group 1: Visual Tracks (ALL tracks 0..N-1 emit equal per-frame thumbnail cards!)
            auto slotHasAnySkinOverride = [&](const std::string& slotName) -> bool {
                if (slotName.empty()) return false;
                for (const auto& sk : a2->skins) {
                    for (const auto& ov : sk.overrides) {
                        if (ov.slotName == slotName) return true;
                    }
                }
                return false;
            };

            if (!clip.visualTracks.empty()) {
                const auto& vt0 = clip.visualTracks[0];
                (void)InvokeShellMethod(
                    appHost_, "HostSetAnim2dPrimaryTrackName",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{vt0.name}}}});
                (void)InvokeShellMethod(
                    appHost_, "HostSetAnim2dPrimaryState",
                    {aero::UnifiedValue{vt0.visible},
                     aero::UnifiedValue{vt0.locked}});
            } else {
                (void)InvokeShellMethod(
                    appHost_, "HostSetAnim2dPrimaryTrackName",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{""}}}});
                (void)InvokeShellMethod(
                    appHost_, "HostSetAnim2dPrimaryState",
                    {aero::UnifiedValue{false}, aero::UnifiedValue{false}});
            }

            for (std::uint32_t vi = 0u; vi < static_cast<std::uint32_t>(clip.visualTracks.size()); ++vi) {
                const auto& vt = clip.visualTracks[vi];
                const std::string vtTexPath = findSlotTexPath(vt.slotName);
                const SoftwareViewportTexCacheEntry* vtTex = vtTexPath.empty()
                    ? clipTex
                    : LoadCachedViewportTexture(vtTexPath);
                const std::string vtUri = vtTexPath.empty() ? clipUri : ("anim2d_atlas://" + vtTexPath);
                const bool vtSel = (anim2dSelectedFocusKind_ == "visual_track" &&
                                    anim2dSelectedVisualTrackIdx_ == static_cast<std::int32_t>(vi));
                const bool hasSkinOv = slotHasAnySkinOverride(vt.slotName);
                (void)InvokeShellMethod(
                    appHost_, "HostAddAnim2dVisualTrack",
                    {aero::UnifiedValue{static_cast<std::int64_t>(vi)},
                     aero::UnifiedValue{aero::StringValue{std::string_view{vt.name}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{vt.slotName}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{vt.attachMountName}}},
                     aero::UnifiedValue{static_cast<std::int64_t>(static_cast<int>(vt.blendMode))},
                     aero::UnifiedValue{hasSkinOv},
                     aero::UnifiedValue{vt.visible},
                     aero::UnifiedValue{vt.locked},
                     aero::UnifiedValue{vtSel}});

                const std::uint32_t curFr = motionEditor_.Anim2dFrameIndexAtTime(clipIdx, motionEditor_.CurrentTime(), vi);
                for (std::uint32_t fi = 0u; fi < static_cast<std::uint32_t>(vt.frames.size()); ++fi) {
                    const auto& vf = vt.frames[fi];
                    const float effDur = std::max(0.01f, vf.durationSec);
                    bool hasDirOv = false;
                    const std::string effSlice = resolveSliceForDir(vt, fi, hasDirOv);
                    const SoftwareViewportTexCacheEntry* tex = vtTex;
                    std::string uri = vtUri;
                    if (!vf.texturePath.empty()) {
                        tex = LoadCachedViewportTexture(vf.texturePath);
                        uri = "anim2d_atlas://" + vf.texturePath;
                    }
                    float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
                    int texWpx = tex ? static_cast<int>(tex->img.width) : 0;
                    int texHpx = tex ? static_cast<int>(tex->img.height) : 0;
                    if (tex && !effSlice.empty()) {
                        for (const auto& sl : tex->imp.slices) {
                            if (sl.name == effSlice) { u0 = sl.u0; v0 = sl.v0; u1 = sl.u1; v1 = sl.v1; break; }
                        }
                    }
                    const bool frameFlipX = (vf.flipX != ((isMirrored || anim2dPreviewFlipX_) && vt.inheritFlipX));
                    const std::string cardSlice = hasDirOv ? (effSlice + " ●") : effSlice;
                    const bool frameSel = (fi == curFr) && (vtSel || vi == 0u);
                    (void)InvokeShellMethod(
                        appHost_, "HostAddAnim2dVisualFrameCard",
                        {aero::UnifiedValue{static_cast<std::int64_t>(vi)},
                         aero::UnifiedValue{static_cast<std::int64_t>(fi)},
                         aero::UnifiedValue{aero::StringValue{std::string_view{cardSlice}}},
                         aero::UnifiedValue{aero::FloatValue{vf.startTimeSec}},
                         aero::UnifiedValue{aero::FloatValue{effDur}},
                         aero::UnifiedValue{aero::FloatValue{u0}},
                         aero::UnifiedValue{aero::FloatValue{v0}},
                         aero::UnifiedValue{aero::FloatValue{u1}},
                         aero::UnifiedValue{aero::FloatValue{v1}},
                         aero::UnifiedValue{frameSel},
                         aero::UnifiedValue{aero::StringValue{std::string_view{uri}}},
                         aero::UnifiedValue{static_cast<std::int64_t>(texWpx)},
                         aero::UnifiedValue{static_cast<std::int64_t>(texHpx)},
                         aero::UnifiedValue{hasDirOv},
                         aero::UnifiedValue{frameFlipX}});
                    if (vi == 0u) {
                        (void)InvokeShellMethod(
                            appHost_, "HostAddAnim2dFrameCard",
                            {aero::UnifiedValue{static_cast<std::int64_t>(fi)},
                             aero::UnifiedValue{aero::StringValue{std::string_view{cardSlice}}},
                             aero::UnifiedValue{aero::FloatValue{vf.startTimeSec}},
                             aero::UnifiedValue{aero::FloatValue{effDur}},
                             aero::UnifiedValue{aero::FloatValue{u0}},
                             aero::UnifiedValue{aero::FloatValue{v0}},
                             aero::UnifiedValue{aero::FloatValue{u1}},
                             aero::UnifiedValue{aero::FloatValue{v1}},
                             aero::UnifiedValue{fi == curFr},
                             aero::UnifiedValue{aero::StringValue{std::string_view{uri}}},
                             aero::UnifiedValue{static_cast<std::int64_t>(hasDirOv ? 1 : 0)}});
                    }
                }
                if (vi > 0u) {
                    float vStart = 0.0f;
                    float vEnd = totalDur;
                    if (!vt.frames.empty()) {
                        vStart = vt.frames.front().startTimeSec;
                        vEnd = vt.frames.back().startTimeSec + std::max(0.01f, vt.frames.back().durationSec);
                    }
                    const std::string subLabel = vt.attachMountName.empty() ? vt.slotName : ("@" + vt.attachMountName);
                    (void)InvokeShellMethod(
                        appHost_, "HostAddAnim2dOverlaySpan",
                        {aero::UnifiedValue{static_cast<std::int64_t>(vi)},
                         aero::UnifiedValue{aero::StringValue{std::string_view{vt.name}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{subLabel}}},
                         aero::UnifiedValue{aero::FloatValue{vStart}},
                         aero::UnifiedValue{aero::FloatValue{std::max(vStart + 0.02f, vEnd)}},
                         aero::UnifiedValue{vt.visible}});
                }
            }

            // Group 2: Mount Tracks (Hitbox=0, Hurtbox=1, Trigger=2, AnchorPoint=3) + Key/Auto/Equip metadata
            for (std::uint32_t mi = 0u; mi < static_cast<std::uint32_t>(clip.mounts.size()); ++mi) {
                const auto& m = clip.mounts[mi];
                const float mEnd = (m.endTimeSec >= 0.0f) ? m.endTimeSec : totalDur;
                bool isKeyDir = false;
                if (m.byDir) {
                    for (const auto& dk : m.dirKeys) {
                        if (dk.dirIndex == static_cast<std::int32_t>(curDirSlot)) { isKeyDir = true; break; }
                    }
                }
                bool hasEquip = false;
                std::string equipName;
                for (const auto& eq : a2->equips) {
                    if (eq.mountName == m.name && !eq.assetPath.empty() && eq.visible) {
                        hasEquip = true;
                        equipName = U8Path(eq.assetPath).stem().string();
                        break;
                    }
                }
                const bool mSel = (anim2dSelectedFocusKind_ == "mount" &&
                                   anim2dSelectedMountIdx_ == static_cast<std::int32_t>(mi));
                (void)InvokeShellMethod(
                    appHost_, "HostAddAnim2dColliderSpan",
                    {aero::UnifiedValue{static_cast<std::int64_t>(mi)},
                     aero::UnifiedValue{aero::StringValue{std::string_view{m.name}}},
                     aero::UnifiedValue{static_cast<std::int64_t>(static_cast<int>(m.kind))},
                     aero::UnifiedValue{aero::FloatValue{m.startTimeSec}},
                     aero::UnifiedValue{aero::FloatValue{std::max(m.startTimeSec + 0.02f, mEnd)}},
                     aero::UnifiedValue{true}});
                (void)InvokeShellMethod(
                    appHost_, "HostAddAnim2dMountMeta",
                    {aero::UnifiedValue{static_cast<std::int64_t>(mi)},
                     aero::UnifiedValue{m.byDir},
                     aero::UnifiedValue{isKeyDir},
                     aero::UnifiedValue{hasEquip},
                     aero::UnifiedValue{aero::StringValue{std::string_view{equipName}}},
                     aero::UnifiedValue{mSel}});
            }

            (void)InvokeShellMethod(
                appHost_, "HostSetAnim2dTrackClipboard",
                {aero::UnifiedValue{aero::StringValue{std::string_view{anim2dTrackClipboardKind_}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{
                     anim2dTrackClipboardKind_ == "visual"
                         ? anim2dCopiedVisualTrack_.name
                         : (anim2dTrackClipboardKind_ == "mount"
                             ? anim2dCopiedMount_.name
                             : (anim2dTrackClipboardKind_ == "audio" ? anim2dCopiedAudio_.name : std::string{}))}}}});

            // Group 3: Audio Tracks (cached WAV duration + waveform, ZERO sync disk reads!)
            std::string waveCsv;
            std::string waveLabel;
            float waveStartSec = 0.0f;
            for (std::uint32_t ai = 0u; ai < static_cast<std::uint32_t>(clip.audios.size()); ++ai) {
                const auto& au = clip.audios[ai];
                const WavWaveformCacheEntry* wav = au.audioPath.empty() ? nullptr : LoadCachedWavWaveform(au.audioPath);
                const float durSec = (au.durationSec > 0.01f)
                    ? au.durationSec
                    : ((wav && wav->valid && wav->durationSec > 0.01f) ? std::min(wav->durationSec, totalDur) : std::clamp(0.25f, 0.08f, totalDur));
                const std::string trackNm = !au.name.empty()
                    ? au.name
                    : (!au.audioPath.empty() ? U8Path(au.audioPath).filename().string() : ("Audio_" + std::to_string(ai + 1u)));
                if (waveCsv.empty() && wav && wav->valid && !wav->peaksCsv.empty()) {
                    waveCsv = wav->peaksCsv;
                    waveLabel = wav->label;
                    waveStartSec = au.timeSec;
                }
                (void)InvokeShellMethod(
                    appHost_, "HostAddAnim2dScriptAction",
                    {aero::UnifiedValue{static_cast<std::int64_t>(ai)},
                     aero::UnifiedValue{aero::FloatValue{au.timeSec}},
                     aero::UnifiedValue{aero::FloatValue{durSec}},
                     aero::UnifiedValue{static_cast<std::int64_t>(0)}, // 0=Audio
                     aero::UnifiedValue{aero::StringValue{std::string_view{trackNm}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{trackNm}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{au.audioPath}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
                     aero::UnifiedValue{false}});
                (void)InvokeShellMethod(
                    appHost_, "HostSetAnim2dAudioBaseVolume",
                    {aero::UnifiedValue{static_cast<std::int64_t>(ai)},
                     aero::UnifiedValue{aero::FloatValue{au.volume}}});
                const std::string perTrackPeaks = (wav && wav->valid) ? wav->peaksCsv : std::string{};
                const bool audSel = (anim2dSelectedFocusKind_ == "audio" &&
                                     anim2dSelectedAudioIdx_ == static_cast<std::int32_t>(ai));
                (void)InvokeShellMethod(
                    appHost_, "HostSetAnim2dAudioTrackWaveform",
                    {aero::UnifiedValue{static_cast<std::int64_t>(ai)},
                     aero::UnifiedValue{aero::StringValue{std::string_view{perTrackPeaks}}},
                     aero::UnifiedValue{audSel}});
            }

            // Group 4: Combat Windows (emitted as kind=1 window spans)
            for (std::uint32_t wi = 0u; wi < static_cast<std::uint32_t>(clip.windows.size()); ++wi) {
                const auto& w = clip.windows[wi];
                const float wEnd = (w.endTimeSec >= 0.0f) ? w.endTimeSec : totalDur;
                const float wDur = std::max(0.02f, wEnd - w.startTimeSec);
                const std::string pill = w.tag.empty()
                    ? (std::string(aero_engine::anim2d::WindowKindToString(w.kind)) + ": " + w.name)
                    : (std::string(aero_engine::anim2d::WindowKindToString(w.kind)) + " [" + w.tag + "]");
                (void)InvokeShellMethod(
                    appHost_, "HostAddAnim2dScriptAction",
                    {aero::UnifiedValue{static_cast<std::int64_t>(wi)},
                     aero::UnifiedValue{aero::FloatValue{w.startTimeSec}},
                     aero::UnifiedValue{aero::FloatValue{wDur}},
                     aero::UnifiedValue{static_cast<std::int64_t>(1)}, // 1=CombatWindow
                     aero::UnifiedValue{aero::StringValue{std::string_view{w.name}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{pill}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{w.tag}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{aero_engine::anim2d::WindowKindToString(w.kind)}}},
                     aero::UnifiedValue{false}});
            }

            // Emit per-track visibility/lock flags & keyframes cleanly
            auto emitKfs = [&](std::string_view kKind, int rowIdx, const std::vector<aero_engine::anim2d::Anim2DTrackKeyframe>& kfs) {
                for (int ki = 0; ki < static_cast<int>(kfs.size()); ++ki) {
                    const auto& kf = kfs[static_cast<std::size_t>(ki)];
                    const bool isSel = (anim2dSelectedKeyframeIdx_ == ki) &&
                        ((kKind == "visual" && anim2dSelectedFocusKind_ == "visual_track" && anim2dSelectedVisualTrackIdx_ == rowIdx) ||
                         (kKind == "mount" && anim2dSelectedFocusKind_ == "mount" && anim2dSelectedMountIdx_ == rowIdx) ||
                         (kKind == "audio" && anim2dSelectedFocusKind_ == "audio" && anim2dSelectedAudioIdx_ == rowIdx));
                    (void)InvokeShellMethod(
                        appHost_, "HostAddAnim2dTrackKeyframe",
                        {aero::UnifiedValue{aero::StringValue{kKind}},
                         aero::UnifiedValue{static_cast<std::int64_t>(rowIdx)},
                         aero::UnifiedValue{false},
                         aero::UnifiedValue{static_cast<std::int64_t>(ki)},
                         aero::UnifiedValue{aero::FloatValue{kf.timeSec}},
                         aero::UnifiedValue{static_cast<std::int64_t>(static_cast<int>(kf.interp))},
                         aero::UnifiedValue{aero::FloatValue{kf.x}},
                         aero::UnifiedValue{aero::FloatValue{kf.y}},
                         aero::UnifiedValue{aero::FloatValue{kf.rotationDeg}},
                         aero::UnifiedValue{aero::FloatValue{kf.volume}},
                         aero::UnifiedValue{isSel}});
                }
            };
            for (int vi = 0; vi < static_cast<int>(clip.visualTracks.size()); ++vi) {
                const auto& vt = clip.visualTracks[static_cast<std::size_t>(vi)];
                (void)InvokeShellMethod(
                    appHost_, "HostSetAnim2dTrackFlags",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"visual"}}},
                     aero::UnifiedValue{static_cast<std::int64_t>(vi)},
                     aero::UnifiedValue{vt.visible},
                     aero::UnifiedValue{vt.locked}});
                emitKfs("visual", vi, vt.keyframes);
            }
            for (int mi = 0; mi < static_cast<int>(clip.mounts.size()); ++mi) {
                const auto& m = clip.mounts[static_cast<std::size_t>(mi)];
                (void)InvokeShellMethod(
                    appHost_, "HostSetAnim2dTrackFlags",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"mount"}}},
                     aero::UnifiedValue{static_cast<std::int64_t>(mi)},
                     aero::UnifiedValue{m.visible},
                     aero::UnifiedValue{m.locked}});
                emitKfs("mount", mi, m.keyframes);
            }
            for (int ai = 0; ai < static_cast<int>(clip.audios.size()); ++ai) {
                const auto& au = clip.audios[static_cast<std::size_t>(ai)];
                (void)InvokeShellMethod(
                    appHost_, "HostSetAnim2dTrackFlags",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"audio"}}},
                     aero::UnifiedValue{static_cast<std::int64_t>(ai)},
                     aero::UnifiedValue{au.visible},
                     aero::UnifiedValue{au.locked}});
                emitKfs("audio", ai, au.keyframes);
            }
            for (int ei = 0; ei < static_cast<int>(clip.events.size()); ++ei) {
                const auto& ev = clip.events[static_cast<std::size_t>(ei)];
                (void)InvokeShellMethod(
                    appHost_, "HostSetAnim2dTrackFlags",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"event"}}},
                     aero::UnifiedValue{static_cast<std::int64_t>(ei)},
                     aero::UnifiedValue{ev.visible},
                     aero::UnifiedValue{ev.locked}});
            }
            for (int wi = 0; wi < static_cast<int>(clip.windows.size()); ++wi) {
                const auto& w = clip.windows[static_cast<std::size_t>(wi)];
                (void)InvokeShellMethod(
                    appHost_, "HostSetAnim2dTrackFlags",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{"window"}}},
                     aero::UnifiedValue{static_cast<std::int64_t>(wi)},
                     aero::UnifiedValue{w.visible},
                     aero::UnifiedValue{w.locked}});
            }
            const std::string mirrorBanner = isMirrored
                ? ("Mirror of Dir " + std::to_string(curDirSlot))
                : std::string{};
            const auto wa = motionEditor_.GetAnim2dWorkArea();
            const float waStart = wa.enabled ? std::clamp(wa.startSec, 0.0f, totalDur) : 0.0f;
            const float waEnd = wa.enabled ? std::clamp(wa.endSec, waStart + 0.01f, totalDur) : totalDur;
            (void)InvokeShellMethod(
                appHost_, "HostSetAnim2dPlaybackState",
                {aero::UnifiedValue{static_cast<std::int64_t>(static_cast<int>(clip.loopMode))},
                 aero::UnifiedValue{aero::FloatValue{motionEditor_.PlaybackSpeed()}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{mirrorBanner}}},
                 aero::UnifiedValue{aero::FloatValue{waStart}},
                 aero::UnifiedValue{aero::FloatValue{waEnd}}});
            (void)InvokeShellMethod(
                appHost_, "HostSetAnim2dAudioWaveform",
                {aero::UnifiedValue{aero::StringValue{std::string_view{waveCsv}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{waveLabel}}},
                 aero::UnifiedValue{aero::FloatValue{waveStartSec}}});
            std::int32_t selFocusIdx = -1;
            if (anim2dSelectedFocusKind_ == "visual_track") selFocusIdx = anim2dSelectedVisualTrackIdx_;
            else if (anim2dSelectedFocusKind_ == "mount") selFocusIdx = anim2dSelectedMountIdx_;
            else if (anim2dSelectedFocusKind_ == "audio") selFocusIdx = anim2dSelectedAudioIdx_;
            else if (anim2dSelectedFocusKind_ == "event") selFocusIdx = anim2dSelectedEventIdx_;
            else if (anim2dSelectedFocusKind_ == "window") selFocusIdx = anim2dSelectedWindowIdx_;
            (void)InvokeShellMethod(
                appHost_, "HostSetAnim2dSelectedTrack",
                {aero::UnifiedValue{aero::StringValue{std::string_view{anim2dSelectedFocusKind_}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(selFocusIdx)}});

            // Push live F-Curve Graph data (active visual track curves + clip rootMotionCurves)
            const std::uint32_t curveVtIdx = (anim2dSelectedVisualTrackIdx_ >= 0 &&
                static_cast<std::size_t>(anim2dSelectedVisualTrackIdx_) < clip.visualTracks.size())
                ? static_cast<std::uint32_t>(anim2dSelectedVisualTrackIdx_)
                : 0u;
            const std::string curveTrackLbl = (curveVtIdx < clip.visualTracks.size())
                ? clip.visualTracks[curveVtIdx].name
                : std::string("Body");
            (void)InvokeShellMethod(
                appHost_, "HostClearAnim2dCurves",
                {aero::UnifiedValue{static_cast<std::int64_t>(curveVtIdx)},
                 aero::UnifiedValue{aero::StringValue{std::string_view{curveTrackLbl}}}});
            if (curveVtIdx < clip.visualTracks.size()) {
                for (const auto& ct : clip.visualTracks[curveVtIdx].curves) {
                    const char* chName = aero_engine::anim2d::CurveChannelToString(ct.channel);
                    for (std::size_t ki = 0u; ki < ct.keys.size(); ++ki) {
                        const auto& ck = ct.keys[ki];
                        (void)InvokeShellMethod(
                            appHost_, "HostAddAnim2dCurveKey",
                            {aero::UnifiedValue{aero::StringValue{std::string_view{chName}}},
                             aero::UnifiedValue{static_cast<std::int64_t>(ki)},
                             aero::UnifiedValue{aero::FloatValue{ck.timeSec}},
                             aero::UnifiedValue{aero::FloatValue{ck.value}},
                             aero::UnifiedValue{static_cast<std::int64_t>(static_cast<int>(ck.interp))},
                             aero::UnifiedValue{aero::FloatValue{ck.outTangentX}},
                             aero::UnifiedValue{aero::FloatValue{ck.outTangentY}},
                             aero::UnifiedValue{aero::FloatValue{ck.inTangentX}},
                             aero::UnifiedValue{aero::FloatValue{ck.inTangentY}}});
                    }
                }
            }
            for (const auto& ct : clip.rootMotionCurves) {
                const char* chName = aero_engine::anim2d::CurveChannelToString(ct.channel);
                for (std::size_t ki = 0u; ki < ct.keys.size(); ++ki) {
                    const auto& ck = ct.keys[ki];
                    (void)InvokeShellMethod(
                        appHost_, "HostAddAnim2dCurveKey",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{chName}}},
                         aero::UnifiedValue{static_cast<std::int64_t>(ki)},
                         aero::UnifiedValue{aero::FloatValue{ck.timeSec}},
                         aero::UnifiedValue{aero::FloatValue{ck.value}},
                         aero::UnifiedValue{static_cast<std::int64_t>(static_cast<int>(ck.interp))},
                         aero::UnifiedValue{aero::FloatValue{ck.outTangentX}},
                         aero::UnifiedValue{aero::FloatValue{ck.outTangentY}},
                         aero::UnifiedValue{aero::FloatValue{ck.inTangentX}},
                         aero::UnifiedValue{aero::FloatValue{ck.inTangentY}}});
                }
            }
            (void)InvokeShellMethod(appHost_, "HostCommitAnim2dCurves");

            // Push live Slot x Skin x Equip Matrix data
            (void)InvokeShellMethod(appHost_, "HostClearAnim2dMatrix");
            for (const auto& sl : a2->slots) {
                (void)InvokeShellMethod(
                    appHost_, "HostAddAnim2dMatrixSlot",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{sl.name}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{sl.baseColorPath}}},
                     aero::UnifiedValue{static_cast<std::int64_t>(static_cast<int>(sl.blendMode))},
                     aero::UnifiedValue{sl.lit2D}});
            }
            const std::string matrixActiveSkin = motionEditor_.Anim2DPreviewSkin().empty()
                ? a2->defaultSkin
                : motionEditor_.Anim2DPreviewSkin();
            for (const auto& sk : a2->skins) {
                (void)InvokeShellMethod(
                    appHost_, "HostAddAnim2dMatrixSkin",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{sk.name}}},
                     aero::UnifiedValue{sk.name == matrixActiveSkin}});
                for (const auto& ov : sk.overrides) {
                    (void)InvokeShellMethod(
                        appHost_, "HostAddAnim2dMatrixSkinOverride",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{sk.name}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{ov.slotName}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{ov.baseColorPath}}},
                         aero::UnifiedValue{ov.hasTint},
                         aero::UnifiedValue{aero::FloatValue{ov.tintR}},
                         aero::UnifiedValue{aero::FloatValue{ov.tintG}},
                         aero::UnifiedValue{aero::FloatValue{ov.tintB}},
                         aero::UnifiedValue{aero::FloatValue{ov.tintA}}});
                }
            }
            for (const auto& eq : a2->equips) {
                (void)InvokeShellMethod(
                    appHost_, "HostAddAnim2dMatrixEquip",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{eq.mountName}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{eq.assetPath}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{eq.sliceName}}},
                     aero::UnifiedValue{static_cast<std::int64_t>(eq.sortingOrderOffset)},
                     aero::UnifiedValue{eq.visible}});
            }
            (void)InvokeShellMethod(appHost_, "HostCommitAnim2dMatrix");
        }
        (void)InvokeShellMethod(appHost_, "HostCommitAnim2dFrameStrip");
    }
}

const StudioWorkbenchSession::WavWaveformCacheEntry* StudioWorkbenchSession::LoadCachedWavWaveform(
    const std::string& relPath) {
    if (relPath.empty()) return nullptr;
    std::filesystem::path audioPath = U8Path(relPath);
    if (!audioPath.is_absolute() && !assetDb_.ProjectRoot().empty()) {
        audioPath = assetDb_.ProjectRoot() / audioPath;
    }
    std::error_code ec;
    if (!std::filesystem::exists(audioPath, ec) && !assetDb_.ProjectRoot().empty() && relPath.find('/') == std::string::npos) {
        const std::filesystem::path fb = assetDb_.ProjectRoot() / "audio" / (relPath + ".wav");
        if (std::filesystem::exists(fb, ec)) audioPath = fb;
    }
    const auto mtime = std::filesystem::last_write_time(audioPath, ec);
    const std::int64_t ticks = ec ? 0 : static_cast<std::int64_t>(mtime.time_since_epoch().count());
    auto it = wavWaveformCache_.find(relPath);
    if (it != wavWaveformCache_.end() && it->second.mtimeTicks == ticks) {
        return it->second.valid ? &it->second : nullptr;
    }

    WavWaveformCacheEntry entry{};
    entry.mtimeTicks = ticks;
    std::ifstream wf(audioPath, std::ios::binary);
    if (wf.is_open()) {
        wf.seekg(0, std::ios::end);
        const std::streamoff sz = wf.tellg();
        if (sz > 44 && sz < 8 * 1024 * 1024) {
            std::vector<std::uint8_t> bytes(static_cast<std::size_t>(sz));
            wf.seekg(0, std::ios::beg);
            wf.read(reinterpret_cast<char*>(bytes.data()), sz);
            if (bytes[0] == 'R' && bytes[1] == 'I' && bytes[2] == 'F' && bytes[3] == 'F' &&
                bytes[8] == 'W' && bytes[9] == 'A' && bytes[10] == 'V' && bytes[11] == 'E') {
                std::uint16_t channels = 1u, bitsPerSample = 16u;
                std::uint32_t byteRate = 0u;
                std::size_t dataOff = 0u, dataSz = 0u;
                std::size_t pos = 12u;
                while (pos + 8u <= bytes.size()) {
                    const std::uint32_t csz = static_cast<std::uint32_t>(bytes[pos + 4u]) |
                        (static_cast<std::uint32_t>(bytes[pos + 5u]) << 8u) |
                        (static_cast<std::uint32_t>(bytes[pos + 6u]) << 16u) |
                        (static_cast<std::uint32_t>(bytes[pos + 7u]) << 24u);
                    if (bytes[pos] == 'f' && bytes[pos + 1] == 'm' && bytes[pos + 2] == 't' && bytes[pos + 3] == ' ' && pos + 24u <= bytes.size()) {
                        channels = static_cast<std::uint16_t>(bytes[pos + 10u] | (bytes[pos + 11u] << 8u));
                        byteRate = static_cast<std::uint32_t>(bytes[pos + 16u]) |
                            (static_cast<std::uint32_t>(bytes[pos + 17u]) << 8u) |
                            (static_cast<std::uint32_t>(bytes[pos + 18u]) << 16u) |
                            (static_cast<std::uint32_t>(bytes[pos + 19u]) << 24u);
                        bitsPerSample = static_cast<std::uint16_t>(bytes[pos + 22u] | (bytes[pos + 23u] << 8u));
                    } else if (bytes[pos] == 'd' && bytes[pos + 1] == 'a' && bytes[pos + 2] == 't' && bytes[pos + 3] == 'a') {
                        dataOff = pos + 8u;
                        dataSz = std::min<std::size_t>(csz, bytes.size() - dataOff);
                        break;
                    }
                    pos += 8u + static_cast<std::size_t>(csz) + (csz & 1u);
                }
                if (byteRate > 0u && dataSz > 0u) {
                    entry.durationSec = static_cast<float>(dataSz) / static_cast<float>(byteRate);
                }
                if (dataOff > 0u && dataSz > 0u && (bitsPerSample == 8u || bitsPerSample == 16u)) {
                    const std::size_t bytesPerFrame = std::max<std::size_t>(1u, static_cast<std::size_t>(channels) * (bitsPerSample / 8u));
                    const std::size_t totalFrames = dataSz / bytesPerFrame;
                    constexpr std::size_t kBuckets = 48u;
                    const std::size_t step = std::max<std::size_t>(1u, totalFrames / kBuckets);
                    std::vector<float> rawPeaks(kBuckets, 0.0f);
                    float globalMaxPeak = 0.0f;
                    for (std::size_t bi = 0u; bi < kBuckets; ++bi) {
                        const std::size_t fStart = bi * step;
                        const std::size_t fEnd = std::min(totalFrames, fStart + step);
                        float peak = 0.0f;
                        for (std::size_t f = fStart; f < fEnd; ++f) {
                            const std::size_t off = dataOff + f * bytesPerFrame;
                            float amp = 0.0f;
                            if (bitsPerSample == 16u && off + 1u < bytes.size()) {
                                const auto s16 = static_cast<std::int16_t>(bytes[off] | (bytes[off + 1u] << 8u));
                                amp = std::fabs(static_cast<float>(s16)) / 32768.0f;
                            } else if (bitsPerSample == 8u && off < bytes.size()) {
                                amp = std::fabs(static_cast<float>(bytes[off]) - 128.0f) / 128.0f;
                            }
                            if (amp > peak) peak = amp;
                        }
                        rawPeaks[bi] = peak;
                        if (peak > globalMaxPeak) globalMaxPeak = peak;
                    }
                    const float normDiv = (globalMaxPeak > 0.02f) ? globalMaxPeak : 1.0f;
                    for (std::size_t bi = 0u; bi < kBuckets; ++bi) {
                        if (bi > 0u) entry.peaksCsv.push_back(',');
                        char wbuf[16]{};
                        const float norm = std::clamp(rawPeaks[bi] / normDiv, 0.0f, 1.0f);
                        std::snprintf(wbuf, sizeof(wbuf), "%.2f", static_cast<double>(norm));
                        entry.peaksCsv += wbuf;
                    }
                    entry.label = audioPath.filename().string();
                    entry.valid = true;
                }
            }
        }
    }
    auto [insIt, _] = wavWaveformCache_.insert_or_assign(relPath, std::move(entry));
    return insIt->second.valid ? &insIt->second : nullptr;
}

void StudioWorkbenchSession::SyncMotionPlaybackTickToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid() || !motionEditor_.IsLoaded()) return;

    // Live audio playback sync during Anim2D timeline playback (skipped in headless automation)
    if (motionEditor_.IsAnim2d()) {
        const auto firedAudios = motionEditor_.ConsumePendingPreviewAudiosAnim2D();
        if (!config_.headless && !firedAudios.empty()) {
            const auto& lastAud = firedAudios.back();
            if (!lastAud.audioPath.empty()) {
                EditorCommandPayload ap{};
                ap.textPayload = lastAud.audioPath;
                (void)ExecuteCommand("anim2d_play_audio_preview", ap);
            }
        }
    }

    const auto sum = motionEditor_.GetSummary();
    const auto clips = motionEditor_.GetClips();
    const std::uint32_t clipIdx = motionEditor_.ActiveClipIndex();
    const std::string clipName = (clipIdx < clips.size()) ? clips[clipIdx].name : "NoClip";
    const float duration = (clipIdx < clips.size()) ? std::max(0.05f, clips[clipIdx].durationSec) : 1.0f;

    char buf[220]{};
    std::snprintf(
        buf,
        sizeof(buf),
        "Motion: %s | t=%.2fs / %.2fs | %s | Tracks=%u | Colliders=%u",
        clipName.c_str(),
        motionEditor_.CurrentTime(),
        duration,
        motionEditor_.IsPlaying() ? "PLAYING" : "PAUSED",
        sum.trackCount,
        sum.colliderCount);

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetAnimPlayheadState",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"motion"}}},
         aero::UnifiedValue{aero::FloatValue{motionEditor_.CurrentTime()}},
         aero::UnifiedValue{aero::FloatValue{duration}},
         aero::UnifiedValue{motionEditor_.IsPlaying()},
         aero::UnifiedValue{aero::StringValue{std::string_view{buf}}}});

    const std::uint32_t activeLayer = motionEditor_.ActiveLayerIndex();
    const auto layerStates = motionEditor_.QueryLayerStates();
    std::string activeNodeId;
    std::string hotFromId;
    std::string hotToId;
    if (activeLayer < layerStates.size()) {
        const auto& lr = layerStates[activeLayer];
        if (lr.currentStateIndex != MOTION_EDITOR_INVALID_INDEX) {
            activeNodeId = "sm_l" + std::to_string(activeLayer) + "_s" + std::to_string(lr.currentStateIndex);
        }
        if (lr.activeTransitionIndex != MOTION_EDITOR_INVALID_INDEX &&
            lr.previousStateIndex != MOTION_EDITOR_INVALID_INDEX &&
            !activeNodeId.empty()) {
            hotFromId = "sm_l" + std::to_string(activeLayer) + "_s" + std::to_string(lr.previousStateIndex);
            hotToId = activeNodeId;
        }
    }
    const std::string layerKey = std::to_string(activeLayer);
    if (layerKey != lastSyncedMotionSmLayer_ ||
        activeNodeId != lastSyncedMotionSmActive_ ||
        hotFromId != lastSyncedMotionSmPrev_ ||
        hotToId != lastSyncedMotionSmCurrent_) {
        lastSyncedMotionSmLayer_ = layerKey;
        lastSyncedMotionSmActive_ = activeNodeId;
        lastSyncedMotionSmPrev_ = hotFromId;
        lastSyncedMotionSmCurrent_ = hotToId;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetMotionSmActiveRuntime",
            {aero::UnifiedValue{aero::StringValue{std::string_view{activeNodeId}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{hotFromId}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{hotToId}}}});
    }
}

void StudioWorkbenchSession::SyncAnim2dAtlasSlicesToUi() {
    (void)InvokeShellMethod(appHost_, "HostClearAnim2dAtlasSlices");
    (void)InvokeShellMethod(appHost_, "HostSetAnim2dAtlasMultiSelect", {aero::UnifiedValue{true}});
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid() || !motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) {
        activeAtlasSlicerTexPath_.clear();
        (void)InvokeShellMethod(
            appHost_, "HostCommitAnim2dAtlasSlices",
            {aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{static_cast<std::int64_t>(0)},
             aero::UnifiedValue{static_cast<std::int64_t>(0)}});
        return;
    }
    const auto* a2 = motionEditor_.GetAnim2DAsset();
    if (!a2) {
        (void)InvokeShellMethod(
            appHost_, "HostCommitAnim2dAtlasSlices",
            {aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{static_cast<std::int64_t>(0)},
             aero::UnifiedValue{static_cast<std::int64_t>(0)}});
        return;
    }
    const std::uint32_t cIdx = motionEditor_.ActiveClipIndex();
    std::string wantSlot = a2->defaultSlot;
    if (cIdx < a2->clips.size()) {
        const auto& clip = a2->clips[cIdx];
        if (anim2dSelectedVisualTrackIdx_ >= 0 &&
            static_cast<std::size_t>(anim2dSelectedVisualTrackIdx_) < clip.visualTracks.size() &&
            !clip.visualTracks[static_cast<std::size_t>(anim2dSelectedVisualTrackIdx_)].slotName.empty()) {
            wantSlot = clip.visualTracks[static_cast<std::size_t>(anim2dSelectedVisualTrackIdx_)].slotName;
        } else if (!clip.defaultSlot.empty()) {
            wantSlot = clip.defaultSlot;
        }
    }
    std::string texPath;
    for (const auto& sl : a2->slots) {
        if (sl.name == wantSlot && !sl.baseColorPath.empty()) {
            texPath = sl.baseColorPath;
            break;
        }
    }
    if (texPath.empty()) {
        for (const auto& sl : a2->slots) {
            if (!sl.baseColorPath.empty()) {
                texPath = sl.baseColorPath;
                break;
            }
        }
    }
    activeAtlasSlicerTexPath_ = texPath;
    const SoftwareViewportTexCacheEntry* tex = texPath.empty() ? nullptr : LoadCachedViewportTexture(texPath);
    if (!tex || !tex->img.Valid()) {
        (void)InvokeShellMethod(
            appHost_, "HostCommitAnim2dAtlasSlices",
            {aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{static_cast<std::int64_t>(0)},
             aero::UnifiedValue{static_cast<std::int64_t>(0)}});
        return;
    }
    const std::string uri = "anim2d_atlas://" + texPath;
    const auto texSizeKey = static_cast<std::uintmax_t>(tex->mtimeTicks);
    const int texW = static_cast<int>(tex->img.width);
    const int texH = static_cast<int>(tex->img.height);
    if (!anim2dAtlasCache_ || anim2dAtlasCache_->uri != uri ||
        anim2dAtlasCache_->fileSize != texSizeKey ||
        anim2dAtlasCache_->width != texW || anim2dAtlasCache_->height != texH) {
        std::vector<std::uint8_t> rgbaCopy = tex->img.rgba;
        if (PublishCpuRgbaTexture(appHost_, uri, tex->img.width, tex->img.height, std::move(rgbaCopy), false)) {
            anim2dAtlasCache_ = PaletteAtlas{U8Path(texPath), uri, {}, texSizeKey, texW, texH};
        }
    }
    for (const auto& sl : tex->imp.slices) {
        (void)InvokeShellMethod(
            appHost_, "HostAddAnim2dAtlasSlice",
            {aero::UnifiedValue{aero::StringValue{std::string_view{sl.name}}},
             aero::UnifiedValue{aero::FloatValue{sl.u0}},
             aero::UnifiedValue{aero::FloatValue{sl.v0}},
             aero::UnifiedValue{aero::FloatValue{sl.u1}},
             aero::UnifiedValue{aero::FloatValue{sl.v1}},
             aero::UnifiedValue{static_cast<std::int64_t>(sl.pxW)},
             aero::UnifiedValue{static_cast<std::int64_t>(sl.pxH)}});
    }
    if (tex->imp.gridCols > 0 && tex->imp.gridRows > 0) {
        (void)InvokeShellMethod(
            appHost_, "HostSetAnim2dAtlasGrid",
            {aero::UnifiedValue{static_cast<std::int64_t>(tex->imp.gridCols)},
             aero::UnifiedValue{static_cast<std::int64_t>(tex->imp.gridRows)}});
    }
    const std::string texFileName = U8Path(texPath).filename().string();
    const float atlasPpu = (tex->imp.pixelsPerUnit > 0.5f) ? tex->imp.pixelsPerUnit : a2->pixelsPerUnit;
    (void)InvokeShellMethod(
        appHost_, "HostSetAnim2dAtlasMeta",
        {aero::UnifiedValue{aero::StringValue{std::string_view{texFileName}}},
         aero::UnifiedValue{aero::FloatValue{atlasPpu}},
         aero::UnifiedValue{static_cast<std::int64_t>(tex->imp.gridCols)},
         aero::UnifiedValue{static_cast<std::int64_t>(tex->imp.gridRows)}});
    (void)InvokeShellMethod(
        appHost_, "HostCommitAnim2dAtlasSlices",
        {aero::UnifiedValue{aero::StringValue{std::string_view{uri}}},
         aero::UnifiedValue{static_cast<std::int64_t>(texW)},
         aero::UnifiedValue{static_cast<std::int64_t>(texH)}});
}

void StudioWorkbenchSession::SyncAnim2dPanels(Anim2DSyncMask mask) {
    if (!motionEditor_.IsAnim2d()) {
        SyncMotionToUi();
        return;
    }
    if (HasSyncFlag(mask, Anim2DSyncMask::Stage)) {
        SyncMotionStageToUi();
    }
    if (HasSyncFlag(mask, Anim2DSyncMask::Navigator)) {
        SyncMotionHierarchyToUi();
    }
    if (HasSyncFlag(mask, Anim2DSyncMask::StateMachine)) {
        SyncMotionStateMachineToUi();
    }
    if (HasSyncFlag(mask, Anim2DSyncMask::Timeline)) {
        SyncMotionTimelineToUi();
    }
    if (HasSyncFlag(mask, Anim2DSyncMask::Slices)) {
        SyncAnim2dAtlasSlicesToUi();
    }
    if (HasSyncFlag(mask, Anim2DSyncMask::Inspector)) {
        SyncInspectorToUi();
    }
    if (HasSyncFlag(mask, Anim2DSyncMask::Stage)) {
        (void)RenderMotionViewportAndPublishTexture();
    }
}

void StudioWorkbenchSession::SyncMotionToUi() {
    if (motionEditor_.IsAnim2d()) {
        SyncAnim2dPanels(Anim2DSyncMask::All);
        return;
    }
    SyncMotionStageToUi();
    SyncMotionHierarchyToUi();
    SyncMotionStateMachineToUi();
    SyncMotionTimelineToUi();
    SyncInspectorToUi();
    (void)RenderMotionViewportAndPublishTexture();
}

void StudioWorkbenchSession::SyncMotionContextInspectorToUi() {
    if (!motionEditor_.IsLoaded()) return;
    // Unified single-source-of-truth Inspector for Anim2D (eliminates dual-inspector drag flicker)
    if (motionEditor_.IsAnim2d()) {
        SyncMotionNodeInspectorToUi();
        return;
    }
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    std::string docName = activeMotionPath_.empty()
        ? (motionEditor_.IsAnim2d() ? std::string("Untitled.anim2d") : std::string("Untitled.amob"))
        : ToUtf8GenericStr(activeMotionPath_.filename());

    const bool isAnim2dInit = motionEditor_.IsAnim2d();
    const bool isSmInit = (motionStageMode_ == MotionStageMode::StateMachine);
    (void)InvokeShellMethod(
        appHost_, "HostShowMotionInspector",
        {aero::UnifiedValue{isAnim2dInit && isSmInit}, aero::UnifiedValue{isAnim2dInit && !isSmInit}});
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetInspectorTargetHeader",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"Motion"}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{docName}}},
         aero::UnifiedValue{false}});
    (void)appHost_.InvokeScriptMethod(rootObj, "HostBeginInspector");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearInspectorExtras");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearBuiltInComponents");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearAvailableScripts");
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetPrefabActionBar",
        {aero::UnifiedValue{false}, aero::UnifiedValue{aero::StringValue{std::string_view{""}}}, aero::UnifiedValue{static_cast<std::int64_t>(0)}});
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetInspectorLockState",
        {aero::UnifiedValue{false}, aero::UnifiedValue{aero::StringValue{std::string_view{"Motion Document"}}}});

    auto pushMeta = [&](std::string_view card, bool readOnly) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetLastInspectorItemMeta",
            {aero::UnifiedValue{aero::StringValue{card}},
             aero::UnifiedValue{false},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{false},
             aero::UnifiedValue{readOnly}});
    };
    auto addStr = [&](std::string_view card, std::string_view path, std::string_view label, std::string_view val, bool ro = false) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorString",
            {aero::UnifiedValue{aero::StringValue{card}},
             aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{aero::StringValue{val}},
             aero::UnifiedValue{false}});
        pushMeta(card, ro);
    };
    auto addFlt = [&](std::string_view card, std::string_view path, std::string_view label, float val, float step) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorFloat",
            {aero::UnifiedValue{aero::StringValue{card}},
             aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{aero::FloatValue{val}},
             aero::UnifiedValue{aero::FloatValue{step}},
             aero::UnifiedValue{false}});
        pushMeta(card, false);
    };
    auto addBool = [&](std::string_view card, std::string_view path, std::string_view label, bool val) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorBool",
            {aero::UnifiedValue{aero::StringValue{card}},
             aero::UnifiedValue{aero::StringValue{path}},
             aero::UnifiedValue{aero::StringValue{label}},
             aero::UnifiedValue{val},
             aero::UnifiedValue{false}});
        pushMeta(card, false);
    };

    float abW = 512.0f, abH = 512.0f;
    (void)motionEditor_.GetArtboardSize(abW, abH);
    const auto sum = motionEditor_.GetSummary();
    addStr("MotionArtboard", "MotionDoc/File", "Asset", docName, true);
    addStr("MotionArtboard", "MotionDoc/Artboard", "Artboard",
           std::to_string(static_cast<int>(abW)) + " x " + std::to_string(static_cast<int>(abH)), true);
    addStr("MotionArtboard", "MotionDoc/Stats", "Summary",
           std::to_string(sum.nodeCount) + " nodes, " + std::to_string(sum.clipCount) + " clips", true);

    const bool isAnimateMode = (motionStageMode_ == MotionStageMode::Animate);

    const auto tracks = motionEditor_.GetClipTracks(motionEditor_.ActiveClipIndex());
    if (!tracks.empty()) {
        const std::size_t ti = std::min<std::size_t>(motionEditor_.ActiveLocalTrackIndex(), tracks.size() - 1u);
        const auto& spTr = tracks[ti];
        const std::string spPrefix = "MotionSpring/" + std::to_string(spTr.globalIndex) + "/";
        addStr("SpringPhysics", spPrefix + "Track", "Track", spTr.targetNodeName + "." + spTr.propTargetName, true);
        addFlt("SpringPhysics", spPrefix + "Stiffness", "Stiffness", spTr.springStiffness, 5.0f);
        addFlt("SpringPhysics", spPrefix + "Damping", "Damping", spTr.springDamping, 0.5f);
        addFlt("SpringPhysics", spPrefix + "Mass", "Mass", spTr.springMass, 0.1f);
    }

    {
        const auto inputs = motionEditor_.GetInputs();
        for (const auto& in : inputs) {
            const std::string path = "MotionInput/" + std::to_string(in.index);
            if (in.kind == 2u || in.kind == 1u) {
                addBool("State Machine Inputs", path, in.name, in.currentValue > 0.5f);
            } else {
                addFlt("State Machine Inputs", path, in.name, in.currentValue, 0.1f);
            }
        }
    }

    {
        const auto colliders = motionEditor_.GetColliders();
        for (const auto& col : colliders) {
            const std::string prefix = "MotionCollider/" + std::to_string(col.index) + "/";
            addStr("MotionCollider", prefix + "Name", "Collider", col.name, true);
            addFlt("MotionCollider", prefix + "HalfW", "Half W", col.halfW, 1.0f);
            addFlt("MotionCollider", prefix + "HalfH", "Half H", col.halfH, 1.0f);
        }
    }

    if (isAnimateMode) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddInspectorCustomHost",
            {aero::UnifiedValue{aero::StringValue{std::string_view{"Clips"}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{"Motion/ClipsPicker"}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{"Clips"}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{"anim_clips_picker"}}}});
        pushMeta("Clips", false);
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitInspector");
    if (isAnimateMode) {
        (void)InvokeShellMethod(appHost_, "HostSyncInspectorClipsPicker");
    }
}

void StudioWorkbenchSession::SyncAnim2dEventScriptsToUi() {
    if (!motionEditor_.IsLoaded() || !motionEditor_.IsAnim2d()) return;
    const auto* a2 = motionEditor_.GetAnim2DAsset();
    if (!a2) return;
    const std::uint32_t cIdx = motionEditor_.ActiveClipIndex();
    if (cIdx >= a2->clips.size()) return;
    const auto& clip = a2->clips[cIdx];

    (void)InvokeShellMethod(appHost_, "HostClearAnim2dEventScripts");

    for (std::uint32_t ei = 0u; ei < static_cast<std::uint32_t>(clip.events.size()); ++ei) {
        const auto& ev = clip.events[ei];
        (void)InvokeShellMethod(
            appHost_, "HostAddAnim2dEventChoice",
            {aero::UnifiedValue{static_cast<std::int64_t>(ei)},
             aero::UnifiedValue{aero::StringValue{std::string_view{ev.name}}},
             aero::UnifiedValue{aero::FloatValue{ev.timeSec}},
             aero::UnifiedValue{aero::StringValue{std::string_view{ev.stringArg}}}});
    }

    for (std::uint32_t ai = 0u; ai < static_cast<std::uint32_t>(clip.audios.size()); ++ai) {
        const auto& au = clip.audios[ai];
        (void)InvokeShellMethod(
            appHost_, "HostAddAnim2dInspectorAction",
            {aero::UnifiedValue{static_cast<std::int64_t>(ai)},
             aero::UnifiedValue{static_cast<std::int64_t>(0)},
             aero::UnifiedValue{aero::StringValue{std::string_view{"PlaySound"}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{au.name}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{au.audioPath}}},
             aero::UnifiedValue{aero::FloatValue{au.timeSec}},
             aero::UnifiedValue{aero::FloatValue{au.volume}},
             aero::UnifiedValue{aero::FloatValue{au.durationSec}},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}}});
    }

    std::string activeEvName;
    if (anim2dSelectedEventIdx_ >= 0 && static_cast<std::size_t>(anim2dSelectedEventIdx_) < clip.events.size()) {
        activeEvName = clip.events[static_cast<std::size_t>(anim2dSelectedEventIdx_)].name;
    } else if (!clip.events.empty()) {
        anim2dSelectedEventIdx_ = 0;
        activeEvName = clip.events[0].name;
    } else {
        activeEvName = "On" + clip.name;
    }

    std::string codePreview = "void " + activeEvName + "()\n{\n";
    bool anyLine = false;
    for (const auto& ev : clip.events) {
        if (!activeEvName.empty() && ev.name != activeEvName) continue;
        if (!ev.callMethod.empty()) {
            anyLine = true;
            codePreview += "    this." + ev.callMethod + "();\n";
        }
        if (!ev.spawnAsset.empty()) {
            anyLine = true;
            const std::string mnt = ev.spawnMount.empty() ? std::string("root") : ev.spawnMount;
            codePreview += "    SpawnAtSocket(\"" + mnt + "\", \"" + ev.spawnAsset + "\");\n";
        }
    }
    for (const auto& au : clip.audios) {
        if (!au.audioPath.empty()) {
            anyLine = true;
            codePreview += "    PlaySound(\"" + au.audioPath + "\");\n";
        }
    }
    if (!anyLine) {
        codePreview += "    // + Add Event or Audio on timeline\n";
    }
    codePreview += "}";

    // Introspect bound .rs controller script methods for zero-typo Event / CallMethod dropdowns (mtime-cached)
    std::string methodsPipe;
    if (!a2->controllerScript.empty()) {
        std::filesystem::path sp = U8Path(a2->controllerScript);
        if (!sp.is_absolute() && !assetDb_.ProjectRoot().empty()) {
            sp = (assetDb_.ProjectRoot() / sp).lexically_normal();
        }
        static std::filesystem::path sCachedScriptPath;
        static std::filesystem::file_time_type sCachedScriptMtime{};
        static bool sCachedScriptValid = false;
        static std::string sCachedMethodsPipe;
        std::error_code ec;
        const auto mtime = std::filesystem::last_write_time(sp, ec);
        if (!ec && sCachedScriptValid && sCachedScriptPath == sp && sCachedScriptMtime == mtime) {
            methodsPipe = sCachedMethodsPipe;
        } else {
            std::ifstream sf(sp);
            if (sf.is_open()) {
                std::vector<std::string> foundMethods;
                std::string line;
                while (std::getline(sf, line)) {
                    auto trimWs = [](std::string_view sv) -> std::string_view {
                        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1u);
                        while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) sv.remove_suffix(1u);
                        return sv;
                    };
                    std::string_view sv = trimWs(line);
                    if (sv.empty() || sv.rfind("//", 0) == 0) continue;
                    bool hasAccess = (sv.rfind("public ", 0) == 0 || sv.rfind("private ", 0) == 0 || sv.rfind("internal ", 0) == 0);
                    if (!hasAccess) continue;
                    const auto parenPos = sv.find('(');
                    if (parenPos == std::string_view::npos || parenPos == 0u) continue;
                    if (sv.find("class ") != std::string_view::npos) continue;
                    std::size_t endId = parenPos;
                    while (endId > 0u && std::isspace(static_cast<unsigned char>(sv[endId - 1u]))) --endId;
                    std::size_t startId = endId;
                    while (startId > 0u && (std::isalnum(static_cast<unsigned char>(sv[startId - 1u])) || sv[startId - 1u] == '_')) --startId;
                    if (startId >= endId) continue;
                    const std::string mName(sv.substr(startId, endId - startId));
                    if (mName == "OnStart" || mName == "OnUpdate" || mName == "OnFixedUpdate" || mName == "OnDestroy" ||
                        mName == "IntToStr" || mName == "if" || mName == "while" || mName == "for") {
                        continue;
                    }
                    if (std::find(foundMethods.begin(), foundMethods.end(), mName) == foundMethods.end()) {
                        foundMethods.push_back(mName);
                    }
                }
                for (std::size_t mi = 0u; mi < foundMethods.size(); ++mi) {
                    if (mi > 0u) methodsPipe += "|";
                    methodsPipe += foundMethods[mi];
                }
                if (!ec) {
                    sCachedScriptPath = sp;
                    sCachedScriptMtime = mtime;
                    sCachedScriptValid = true;
                    sCachedMethodsPipe = methodsPipe;
                }
            }
        }
    }
    (void)InvokeShellMethod(
        appHost_, "HostSetAnim2dScriptMethods",
        {aero::UnifiedValue{aero::StringValue{std::string_view{methodsPipe}}}});

    (void)InvokeShellMethod(
        appHost_, "HostCommitAnim2dEventScripts",
        {aero::UnifiedValue{static_cast<std::int64_t>(anim2dSelectedEventIdx_)},
         aero::UnifiedValue{aero::StringValue{std::string_view{a2->controllerScript}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{codePreview}}}});
}

void StudioWorkbenchSession::SyncTilemapPaletteToUi() {
    if (IsTilemapEditingLocked()) return;
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    (void)appHost_.InvokeScriptMethod(rootObj, "HostBeginTilemapPaletteUpdate");
    std::string previousMetadataRevision;
    aero::UnifiedValue revisionValue{};
    if (appHost_.InvokeScriptMethod(rootObj, "HostGetTilemapPaletteMetadataRevision", {}, &revisionValue)) {
        (void)ReadUnifiedValueString(appHost_, revisionValue, previousMetadataRevision);
    }
    std::string metadataRevision;
    bool metadataReset = false;
    bool metadataPublished = true;
    const auto clearMetadata = [&]() {
        metadataReset = true;
        metadataPublished = appHost_.InvokeScriptMethod(rootObj, "HostClearTilemapPaletteSlices");
        metadataPublished &= InvokeShellMethod(appHost_, "HostClearTilemapPaletteMeta");
    };
    const auto beginAtlasMetadata = [&](const std::filesystem::path& metadataPath, std::string_view kind) {
        std::error_code timeError, sizeError;
        const auto modified = std::filesystem::last_write_time(metadataPath, timeError);
        const auto size = std::filesystem::file_size(metadataPath, sizeError);
        if (!timeError && !sizeError) {
            metadataRevision = kind;
            const auto appendField = [&](std::string_view field) {
                metadataRevision += ":" + std::to_string(field.size()) + ":";
                metadataRevision.append(field);
            };
            appendField(ToUtf8GenericStr(metadataPath));
            appendField(std::to_string(modified.time_since_epoch().count()));
            appendField(std::to_string(size));
            appendField(std::to_string(tilemapActiveSourceId_));
            appendField(tilemapSearchFilter_);
            appendField(tilemapTagFilter_);
            if (metadataRevision == previousMetadataRevision) return false;
        }
        // Unknown disk revision should not leave a stale cache hit on the next refresh.
        clearMetadata();
        return true;
    };

    bool hasTilemap = false;
    bool autoTile = false;
    std::string entityName;
    std::string tilesetPath;
    std::string tilesetUri;
    int cols = 4;
    int rows = 4;
    int texW = 0;
    int texH = 0;
    int layerCount = 1;

    const auto resolveAtlas = [&](const std::filesystem::path& path, const std::string& relativePath) {
        const std::string uri = "tileset://" + relativePath;
        std::error_code error;
        const auto modified = std::filesystem::last_write_time(path, error);
        const bool hasModified = !error;
        const auto fileSize = std::filesystem::file_size(path, error);
        const bool cacheable = hasModified && !error;
        if (cacheable && tilemapPaletteAtlas_ && tilemapPaletteAtlas_->path == path &&
            tilemapPaletteAtlas_->uri == uri && tilemapPaletteAtlas_->modified == modified &&
            tilemapPaletteAtlas_->fileSize == fileSize) {
            tilesetUri = uri;
            texW = tilemapPaletteAtlas_->width;
            texH = tilemapPaletteAtlas_->height;
            return;
        }
        bridge::StudioImageData image{};
        if (!bridge::StudioImageLoader::LoadRgbaFromFile(path, image, nullptr) || !image.Valid()) return;
        texW = static_cast<int>(image.width);
        texH = static_cast<int>(image.height);
        if (!PublishCpuRgbaTexture(appHost_, uri, image.width, image.height, std::move(image.rgba), false)) return;
        tilesetUri = uri;
        if (std::find(registeredTilesetUris_.begin(), registeredTilesetUris_.end(), uri) == registeredTilesetUris_.end()) {
            registeredTilesetUris_.push_back(uri);
        }
        tilemapPaletteAtlas_.reset();
        if (cacheable) tilemapPaletteAtlas_ = PaletteAtlas{path, uri, modified, fileSize, texW, texH};
    };

    bool tmLocked = false;
    bool entityBackedLayers = false;
    std::uint64_t activeTargetLayerId = 0u;
    std::uint64_t activeGridId = 0u;

    if (activeEditorMode_ == EditorContextMode::Scene && selectedEntityId_ != 0u) {
        if (const auto* tn = schemaDoc_.FindTreeNode(selectedEntityId_)) {
            const TilemapDocInfo selInfo = ReadTilemapDocInfo(schemaDoc_, selectedEntityId_);
            if (selInfo.present) {
                hasTilemap = true;
                activeTargetLayerId = ResolveTilemapPaintTargetId(schemaDoc_, selectedEntityId_);
                const std::uint64_t effectiveId = (activeTargetLayerId != 0u) ? activeTargetLayerId : selectedEntityId_;
                const TilemapDocInfo tmInfo = (effectiveId != selectedEntityId_)
                    ? ReadTilemapDocInfo(schemaDoc_, effectiveId)
                    : selInfo;
                tmLocked = IsNodeOrAncestorLocked(schemaDoc_, effectiveId);
                autoTile = tmInfo.autoTile;
                activeGridId = tmInfo.gridEntityId;
                entityBackedLayers = (tmInfo.isLayerEntity || selInfo.isGridEntity);

                if (const auto* effTn = schemaDoc_.FindTreeNode(effectiveId)) {
                    if (activeGridId != 0u && activeGridId != effectiveId) {
                        if (const auto* gTn = schemaDoc_.FindTreeNode(activeGridId)) {
                            entityName = gTn->name + " / " + effTn->name;
                        } else {
                            entityName = effTn->name;
                        }
                    } else {
                        entityName = effTn->name;
                    }
                } else {
                    entityName = tn->name;
                }
                const std::string effTsRef = !tmInfo.tileSetPath.empty() ? tmInfo.tileSetPath : tmInfo.tilesetPath;
                tilesetPath = effTsRef;
                cols = std::clamp(tmInfo.tilesetCols, 1, 128);
                rows = std::clamp(tmInfo.tilesetRows, 1, 128);
                layerCount = std::clamp(tmInfo.layerCount, 1, 16);

                TileSetDocument tsDoc{};
                std::filesystem::path tsAbsPath;
                std::string tsRelPath;
                const bool hasTileSetAsset = ResolveActiveTileSetDocument(tsDoc, tsAbsPath, tsRelPath);

                std::string sourcesCsv;
                std::string terrainsCsv;
                std::string doodadsCsv;
                std::string tagsCsv;
                std::set<std::string> uniqueTags;
                auto cleanCsvTok = [](std::string s) {
                    for (char& ch : s) {
                        if (ch == ':' || ch == ';' || ch == '|') ch = '_';
                    }
                    return s;
                };

                if (hasTileSetAsset) {
                    const TileSetSource* activeSrc = tsDoc.FindSource(tilemapActiveSourceId_);
                    if (activeSrc) {
                        tilemapActiveSourceId_ = activeSrc->id;
                        cols = std::clamp(activeSrc->cols, 1, 128);
                        rows = std::clamp(activeSrc->rows, 1, 128);
                        if (!activeSrc->path.empty()) {
                            std::filesystem::path absTexPath;
                            std::string normRel = activeSrc->path;
                            if (const AssetRecord* rec = assetDb_.FindByRelativePath(activeSrc->path)) {
                                absTexPath = rec->absolutePath;
                                normRel = rec->relativePath;
                            } else if (!assetDb_.ProjectRoot().empty()) {
                                absTexPath = assetDb_.ProjectRoot() / U8Path(activeSrc->path);
                            }
                            std::error_code ec;
                            if (!absTexPath.empty() && std::filesystem::exists(absTexPath, ec)) {
                                resolveAtlas(absTexPath, normRel);
                            }
                        }
                    }
                    for (std::size_t si = 0u; si < tsDoc.sources.size(); ++si) {
                        if (si > 0u) sourcesCsv.push_back(';');
                        const auto& s = tsDoc.sources[si];
                        const std::string nm = cleanCsvTok(std::filesystem::path(s.path).stem().string());
                        sourcesCsv += std::to_string(s.id) + ":" + (nm.empty() ? ("Source" + std::to_string(s.id)) : nm) +
                                      " (" + std::to_string(s.cols) + "x" + std::to_string(s.rows) + ")";
                    }
                    const int effTsetId = tmInfo.terrainSetId > 0 ? tmInfo.terrainSetId : tilemapActiveTerrainSetId_;
                    if (const auto* tset = tsDoc.FindTerrainSet(effTsetId)) {
                        tilemapActiveTerrainSetId_ = tset->id;
                        for (std::size_t ti = 0u; ti < tset->terrains.size(); ++ti) {
                            if (ti > 0u) terrainsCsv.push_back(';');
                            const auto& te = tset->terrains[ti];
                            terrainsCsv += std::to_string(te.id) + ":" + cleanCsvTok(te.name) + ":" +
                                           te.colorHex + ":" + std::to_string(te.baseTileId);
                        }
                    }
                    for (std::size_t di = 0u; di < tsDoc.doodads.size(); ++di) {
                        if (di > 0u) doodadsCsv.push_back(';');
                        const auto& d = tsDoc.doodads[di];
                        doodadsCsv += std::to_string(d.id) + ":" + cleanCsvTok(d.name) + ":" +
                                      std::to_string(d.iconTileId) + ":" + std::to_string(d.footprintW) + "x" + std::to_string(d.footprintH);
                    }
                    const bool publishMetadata = beginAtlasMetadata(tsAbsPath, "tileset");
                    std::string searchLower;
                    if (publishMetadata) {
                        for (unsigned char c : tilemapSearchFilter_) searchLower.push_back(static_cast<char>(std::tolower(c)));
                    }
                    for (const auto& td : tsDoc.tiles) {
                        if (!td.terrainTag.empty()) uniqueTags.insert(cleanCsvTok(td.terrainTag));
                        if (!publishMetadata || td.sourceId != tilemapActiveSourceId_) continue;
                        if (!tilemapTagFilter_.empty() && td.terrainTag != tilemapTagFilter_) continue;
                        if (!tilemapSearchFilter_.empty()) {
                            std::string hay = td.name + " " + td.terrainTag + " #" + std::to_string(td.id);
                            std::string hLow;
                            for (unsigned char c : hay) hLow.push_back(static_cast<char>(std::tolower(c)));
                            if (hLow.find(searchLower) == std::string::npos) continue;
                        }
                        if (td.id > 0) {
                            metadataPublished &= InvokeShellMethod(
                                appHost_,
                                "HostAddTilemapPaletteTileMeta",
                                {aero::UnifiedValue{static_cast<std::int64_t>(td.id)},
                                 aero::UnifiedValue{static_cast<std::int64_t>(static_cast<int>(td.collisionKind))},
                                 aero::UnifiedValue{static_cast<std::int64_t>(static_cast<int>(td.PackFlagsMask()))},
                                 aero::UnifiedValue{aero::FloatValue{td.colBox[0]}},
                                 aero::UnifiedValue{aero::FloatValue{td.colBox[1]}},
                                 aero::UnifiedValue{aero::FloatValue{td.colBox[2]}},
                                 aero::UnifiedValue{aero::FloatValue{td.colBox[3]}}});
                        }
                    }
                } else if (!tilesetPath.empty()) {
                    std::filesystem::path absTexPath;
                    std::string normRel = tilesetPath;
                    if (const AssetRecord* rec = assetDb_.FindByRelativePath(tilesetPath)) {
                        absTexPath = rec->absolutePath;
                        normRel = rec->relativePath;
                    } else if (!assetDb_.ProjectRoot().empty()) {
                        absTexPath = assetDb_.ProjectRoot() / U8Path(tilesetPath);
                    }
                    std::error_code ec;
                    if (!absTexPath.empty() && std::filesystem::exists(absTexPath, ec)) {
                        resolveAtlas(absTexPath, normRel);
                        std::filesystem::path importPath = absTexPath;
                        importPath += ".import";
                        TextureImportSettings imp{};
                        if (SpriteSheetSlicer::LoadTextureImportSidecar(importPath, imp, nullptr)) {
                            if (texW <= 0 && imp.texW > 0) texW = imp.texW;
                            if (texH <= 0 && imp.texH > 0) texH = imp.texH;
                            const bool publishMetadata = beginAtlasMetadata(importPath, "texture-import");
                            if (publishMetadata) for (const auto& sl : imp.slices) {
                                metadataPublished &= appHost_.InvokeScriptMethod(
                                    rootObj,
                                    "HostAddTilemapPaletteSlice",
                                    {aero::UnifiedValue{aero::StringValue{std::string_view{sl.name}}},
                                     aero::UnifiedValue{aero::FloatValue{sl.u0}},
                                     aero::UnifiedValue{aero::FloatValue{sl.v0}},
                                     aero::UnifiedValue{aero::FloatValue{sl.u1}},
                                     aero::UnifiedValue{aero::FloatValue{sl.v1}}});
                            }
                            for (const auto& tm : imp.tiles) {
                                if (!tm.terrainTag.empty()) uniqueTags.insert(cleanCsvTok(tm.terrainTag));
                                if (!publishMetadata) continue;
                                if (!tilemapTagFilter_.empty() && tm.terrainTag != tilemapTagFilter_) continue;
                                if (tm.tileId <= 0 || tm.IsDefault()) continue;
                                metadataPublished &= InvokeShellMethod(
                                    appHost_,
                                    "HostAddTilemapPaletteTileMeta",
                                    {aero::UnifiedValue{static_cast<std::int64_t>(tm.tileId)},
                                     aero::UnifiedValue{static_cast<std::int64_t>(static_cast<int>(tm.collisionShape))},
                                     aero::UnifiedValue{static_cast<std::int64_t>(static_cast<int>(tm.PackFlagsMask()))},
                                     aero::UnifiedValue{aero::FloatValue{tm.colBoxX}},
                                     aero::UnifiedValue{aero::FloatValue{tm.colBoxY}},
                                     aero::UnifiedValue{aero::FloatValue{tm.colBoxW}},
                                     aero::UnifiedValue{aero::FloatValue{tm.colBoxH}}});
                            }
                            const std::string colsProp = tmInfo.isLayerEntity
                                ? schemaDoc_.GetPropertyValue(effectiveId, "TilemapLayer", "TilesetCols")
                                : schemaDoc_.GetPropertyValue(effectiveId, "Tilemap2D", "TilesetCols");
                            const std::string layerTsOverride = tmInfo.isLayerEntity
                                ? schemaDoc_.GetPropertyValue(effectiveId, "TilemapLayer", "TilesetPath")
                                : std::string{};
                            const std::string gridColsProp = (activeGridId != 0u && layerTsOverride.empty())
                                ? schemaDoc_.GetPropertyValue(activeGridId, "TilemapGrid", "TilesetCols")
                                : std::string{};
                            if ((colsProp.empty() || colsProp == "0") &&
                                (gridColsProp.empty() || gridColsProp == "0") &&
                                schemaDoc_.GetPropertyValue(effectiveId, "Tilemap2D", "tileset_grid").empty()) {
                                if (imp.gridCols >= 1 && imp.gridRows >= 1) {
                                    cols = std::clamp(imp.gridCols, 1, 128);
                                    rows = std::clamp(imp.gridRows, 1, 128);
                                } else if (!imp.slices.empty() && imp.slices.front().pxW > 0 && imp.slices.front().pxH > 0 &&
                                           imp.texW > 0 && imp.texH > 0) {
                                    const int infCols = imp.texW / imp.slices.front().pxW;
                                    const int infRows = imp.texH / imp.slices.front().pxH;
                                    if (infCols >= 1 && infRows >= 1 &&
                                        static_cast<std::size_t>(infCols * infRows) == imp.slices.size()) {
                                        cols = std::clamp(infCols, 1, 128);
                                        rows = std::clamp(infRows, 1, 128);
                                    }
                                }
                            }
                        }
                    }
                }
                for (const auto& tg : uniqueTags) {
                    if (!tagsCsv.empty()) tagsCsv.push_back(',');
                    tagsCsv += tg;
                }
                (void)InvokeShellMethod(
                    appHost_, "HostSetTilemapPaletteExtended",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{sourcesCsv}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{terrainsCsv}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{doodadsCsv}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{tagsCsv}}},
                     aero::UnifiedValue{static_cast<std::int64_t>(tilemapActiveSourceId_)},
                     aero::UnifiedValue{static_cast<std::int64_t>(tilemapActiveTerrainId_)},
                     aero::UnifiedValue{static_cast<std::int64_t>(tilemapActiveDoodadId_)},
                     aero::UnifiedValue{tilemapPlaceFlipH_},
                     aero::UnifiedValue{tilemapPlaceFlipV_},
                     aero::UnifiedValue{static_cast<std::int64_t>(tilemapPlaceRot90_)},
                     aero::UnifiedValue{static_cast<std::int64_t>(tilemapPlaceElevation_)},
                     aero::UnifiedValue{tilemapDimInactiveLayers_},
                     aero::UnifiedValue{static_cast<std::int64_t>(tilemapDebugOverlayMode_)},
                     aero::UnifiedValue{static_cast<std::int64_t>(tmInfo.gridShape)},
                     aero::UnifiedValue{aero::StringValue{std::string_view{tilemapSearchFilter_}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{tilemapTagFilter_}}}});

                // Schematic minimap from authored visual cells; works without the runtime host.
                constexpr int miniW = 24;
                constexpr int miniH = 16;
                const auto miniInfo = activeGridId != 0u
                    ? ReadTilemapDocInfo(schemaDoc_, activeGridId) : tmInfo;
                std::string miniCells(miniW * miniH, '0');
                const auto rasterLayer = [&](std::uint64_t lid, int idx, const TilemapDocInfo& li) {
                    if (li.width <= 0 || li.height <= 0 || li.width * li.height > 262144 ||
                        !IsNodeHierarchyActive(schemaDoc_, lid)) return;
                    const auto cells = ReadTilemapLayerCellsOrChunks(schemaDoc_, lid, idx, li.width, li.height);
                    for (int y = 0; y < li.height; ++y) {
                        for (int x = 0; x < li.width; ++x) {
                            const auto cell = static_cast<std::size_t>(y * li.width + x);
                            if (cell >= cells.size() || cells[cell] <= 0) continue;
                            const int x0 = x * miniW / miniInfo.width;
                            const int y0 = y * miniH / miniInfo.height;
                            const int x1 = std::min(miniW, ((x + 1) * miniW + miniInfo.width - 1) / miniInfo.width);
                            const int y1 = std::min(miniH, ((y + 1) * miniH + miniInfo.height - 1) / miniInfo.height);
                            for (int my = y0; my < y1; ++my) {
                                for (int mx = x0; mx < x1; ++mx) {
                                    miniCells[static_cast<std::size_t>((miniH - 1 - my) * miniW + mx)] =
                                        static_cast<char>('1' + cells[cell] % 3);
                                }
                            }
                        }
                    }
                };
                if (activeGridId != 0u) {
                    auto layerIds = CollectGridTilemapLayerIds(schemaDoc_, activeGridId);
                    std::stable_sort(layerIds.begin(), layerIds.end(), [&](std::uint64_t a, std::uint64_t b) {
                        return ReadTilemapDocInfo(schemaDoc_, a).sortingOrder <
                               ReadTilemapDocInfo(schemaDoc_, b).sortingOrder;
                    });
                    for (const auto lid : layerIds) {
                        const auto li = ReadTilemapDocInfo(schemaDoc_, lid);
                        if (li.layerKind == 0) rasterLayer(lid, 0, li);
                    }
                } else if (tmInfo.layerKind == 0) {
                    rasterLayer(effectiveId, tmInfo.isLegacyTilemap2D ? tilemapActiveLayer_ : 0, tmInfo);
                }
                (void)InvokeShellMethod(appHost_, "HostSetViewportTilemapMinimapCells",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{miniCells}}}});
                float tmOx = 0.0f, tmOy = 0.0f, tmOz = 0.0f;
                (void)ComputeNodeWorldPos(schemaDoc_, activeGridId != 0u ? activeGridId : effectiveId, tmOx, tmOy, tmOz);
                (void)InvokeShellMethod(
                    appHost_, "HostSetViewportTilemapMinimap",
                    {aero::UnifiedValue{true},
                     aero::UnifiedValue{static_cast<std::int64_t>(0)},
                     aero::UnifiedValue{static_cast<std::int64_t>(0)},
                     aero::UnifiedValue{static_cast<std::int64_t>(miniInfo.width)},
                     aero::UnifiedValue{static_cast<std::int64_t>(miniInfo.height)},
                     aero::UnifiedValue{aero::FloatValue{cameraTarget_.x}},
                     aero::UnifiedValue{aero::FloatValue{cameraTarget_.y}},
                     aero::UnifiedValue{aero::FloatValue{cameraOrthoHalfHeight_}},
                     aero::UnifiedValue{aero::FloatValue{tmOx}},
                     aero::UnifiedValue{aero::FloatValue{tmOy}},
                     aero::UnifiedValue{aero::FloatValue{miniInfo.EffectiveCellW()}},
                     aero::UnifiedValue{aero::FloatValue{miniInfo.EffectiveCellH()}}});
            }
        }
    }

    auto sanitizeLayerLabel = [](std::string s) {
        for (char& ch : s) {
            if (ch == ':' || ch == ';') ch = '_';
        }
        return s;
    };

    std::string layersCsv;
    int uiActiveLayerToken = 0;
    if (entityBackedLayers) {
        std::vector<std::uint64_t> layerIds;
        if (activeGridId != 0u) {
            layerIds = CollectGridTilemapLayerIds(schemaDoc_, activeGridId);
        } else if (activeTargetLayerId != 0u) {
            layerIds.push_back(activeTargetLayerId);
        }
        uiActiveLayerToken = static_cast<int>(activeTargetLayerId);
        for (std::size_t i = 0u; i < layerIds.size(); ++i) {
            if (i > 0u) layersCsv.push_back(';');
            const std::uint64_t lid = layerIds[i];
            const auto* ltn = schemaDoc_.FindTreeNode(lid);
            const TilemapDocInfo li = ReadTilemapDocInfo(schemaDoc_, lid);
            const bool vis = ltn ? IsNodeHierarchyActive(schemaDoc_, lid) : true;
            const bool lck = IsNodeOrAncestorLocked(schemaDoc_, lid);
            const std::string lName = sanitizeLayerLabel(ltn ? ltn->name : ("Layer " + std::to_string(i)));
            layersCsv += std::to_string(lid) + ":" + (vis ? "1" : "0") + ":" +
                         std::to_string(li.sortingOrder) + ":" + lName + ":" +
                         TilemapLayerKindShortTag(li.layerKind) + ":1:" + (lck ? "1" : "0");
        }
    } else {
        tilemapActiveLayer_ = std::clamp(tilemapActiveLayer_, 0, std::max(0, layerCount - 1));
        uiActiveLayerToken = tilemapActiveLayer_;
        for (int li = 0; li < layerCount; ++li) {
            if (li > 0) layersCsv.push_back(';');
            bool vis = true;
            if (const auto it = tilemapLayerVisibleByIdx_.find(li); it != tilemapLayerVisibleByIdx_.end()) {
                vis = it->second;
            } else if (li == 0) {
                vis = tilemapLayerVisible_;
            }
            std::string lName = "Layer " + std::to_string(li);
            if (hasTilemap && selectedEntityId_ != 0u) {
                const std::string visProp = schemaDoc_.GetPropertyValue(
                    selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "Visible");
                if (!visProp.empty()) {
                    vis = (visProp == "true" || visProp == "1" || visProp == "True");
                    tilemapLayerVisibleByIdx_[li] = vis;
                    if (li == 0) tilemapLayerVisible_ = vis;
                }
                const std::string nmProp = schemaDoc_.GetPropertyValue(
                    selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "Name");
                if (!nmProp.empty()) {
                    lName = sanitizeLayerLabel(nmProp);
                }
                std::string sortProp = schemaDoc_.GetPropertyValue(
                    selectedEntityId_, "Tilemap2D", "Layer" + std::to_string(li) + "SortingOrder");
                if (sortProp.empty() && li == 0) {
                    sortProp = schemaDoc_.GetPropertyValue(selectedEntityId_, "Tilemap2D", "SortingOrder");
                }
                const int sortOrd = !sortProp.empty() ? std::atoi(sortProp.c_str()) : li;
                layersCsv += std::to_string(li) + ":" + (vis ? "1" : "0") + ":" + std::to_string(sortOrd) + ":" + lName;
            } else {
                layersCsv += std::to_string(li) + ":" + (vis ? "1" : "0") + ":" + std::to_string(li) + ":" + lName;
            }
        }
    }

    const int brushRadius = std::max(0, std::max(tilemapStampCols_, tilemapStampRows_) - 1);
    (void)InvokeShellMethod(
        appHost_, "HostSetTilemapPaletteTexSize",
        {aero::UnifiedValue{static_cast<std::int64_t>(texW)},
         aero::UnifiedValue{static_cast<std::int64_t>(texH)}});
    if (metadataRevision.empty() && !metadataReset) {
        metadataRevision = "none";
        if (metadataRevision != previousMetadataRevision) clearMetadata();
    }
    if (metadataReset) {
        const std::string_view publishedRevision = metadataPublished ? std::string_view{metadataRevision} : std::string_view{};
        (void)InvokeShellMethod(appHost_, "HostSetTilemapPaletteMetadataRevision",
            {aero::UnifiedValue{aero::StringValue{publishedRevision}}});
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetTilemapPaletteState",
        {aero::UnifiedValue{hasTilemap},
         aero::UnifiedValue{aero::StringValue{std::string_view{entityName}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{tilesetPath}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{tilesetUri}}},
         aero::UnifiedValue{static_cast<std::int64_t>(cols)},
         aero::UnifiedValue{static_cast<std::int64_t>(rows)},
         aero::UnifiedValue{static_cast<std::int64_t>(tilemapActiveTileId_)},
         aero::UnifiedValue{static_cast<std::int64_t>(tilemapStampCols_)},
         aero::UnifiedValue{static_cast<std::int64_t>(tilemapStampRows_)},
         aero::UnifiedValue{aero::StringValue{std::string_view{tilemapStampCsv_}}},
         aero::UnifiedValue{static_cast<std::int64_t>(uiActiveLayerToken)},
         aero::UnifiedValue{aero::StringValue{std::string_view{layersCsv}}},
         aero::UnifiedValue{static_cast<std::int64_t>(tilemapBrushMode_)},
         aero::UnifiedValue{static_cast<std::int64_t>(brushRadius)}});
    (void)InvokeShellMethod(appHost_, "HostSetTilemapAutoTile", {aero::UnifiedValue{autoTile}});
    (void)InvokeShellMethod(appHost_, "HostSetTilemapEntityLocked", {aero::UnifiedValue{tmLocked}});

    // Navigation / Override / Selected Cell semantic context for Inspector Tilemap Brushes
    int navLayerKind = 0;
    int navLayerMode = 0;
    bool hasOvSibling = false;
    bool editCellInvert = (tilemapNavInvert_ || (tilemapActiveTileId_ == 2));
    std::string editCellPolyCsv;
    int selCellTileId = 0;
    int selCellRot90 = 0;
    bool selCellFlipH = false;
    bool selCellFlipV = false;
    int selCellElev = 0;
    int selCellNavShape = 0;
    std::string selCellTileName;
    const bool selectedCellEditActive = (tilemapBrushMode_ == 11 || tilemapBrushMode_ == 10);
    if (hasTilemap && activeTargetLayerId != 0u) {
        const TilemapDocInfo targetInfo = ReadTilemapDocInfo(schemaDoc_, activeTargetLayerId);
        navLayerKind = targetInfo.layerKind;
        navLayerMode = targetInfo.layerMode;
        if (activeGridId != 0u) {
            for (const auto lid : CollectGridTilemapLayerIds(schemaDoc_, activeGridId)) {
                const TilemapDocInfo li = ReadTilemapDocInfo(schemaDoc_, lid);
                if (li.layerKind == targetInfo.layerKind && li.layerMode == 2) {
                    hasOvSibling = true;
                    break;
                }
            }
        }
        bool usedSelectedCellPoly = false;
        if (tilemapHasEditCell_) {
            int cTid = 0;
            std::uint32_t cFlg = 0u;
            const int effLayer = targetInfo.isLayerEntity ? 0 : std::clamp(tilemapActiveLayer_, 0, std::max(0, targetInfo.layerCount - 1));
            ReadTilemapLayerCellAndFlags(schemaDoc_, activeTargetLayerId, effLayer, targetInfo.width, targetInfo.height, tilemapEditCellTx_, tilemapEditCellTy_, cTid, cFlg);
            selCellTileId = cTid;
            selCellRot90 = TileCellFlagBits::Rot90(cFlg);
            selCellFlipH = TileCellFlagBits::FlipH(cFlg);
            selCellFlipV = TileCellFlagBits::FlipV(cFlg);
            selCellElev = TileCellFlagBits::Elevation(cFlg);
            selCellNavShape = TileCellFlagBits::NavShape(cFlg);
            if (targetInfo.isLayerEntity &&
                !schemaDoc_.GetPropertyValue(activeTargetLayerId, "TilemapLayer", NavPolyPropKey(tilemapEditCellTx_, tilemapEditCellTy_)).empty()) {
                selCellNavShape = 5;
            }
            if (selectedCellEditActive) {
                const auto pts = ReadCellEffectiveNavPolygon(schemaDoc_, activeTargetLayerId, tilemapEditCellTx_, tilemapEditCellTy_, cFlg, editCellInvert);
                char pbuf[24]{};
                for (std::size_t pi = 0u; pi < pts.size(); ++pi) {
                    if (!editCellPolyCsv.empty()) editCellPolyCsv.push_back(',');
                    std::snprintf(pbuf, sizeof(pbuf), "%.3f,%.3f", pts[pi].x, pts[pi].y);
                    editCellPolyCsv += pbuf;
                }
                usedSelectedCellPoly = true;
            }
            if (cTid > 0) {
                TileSetDocument cellTsDoc{};
                std::filesystem::path cellTsAbs;
                std::string cellTsRel;
                if (ResolveActiveTileSetDocument(cellTsDoc, cellTsAbs, cellTsRel)) {
                    if (const TileSetTileDef* ctd = cellTsDoc.FindTile(cTid)) {
                        selCellTileName = !ctd->name.empty() ? ctd->name : ctd->terrainTag;
                    }
                }
            }
        }
        if (!usedSelectedCellPoly) {
            editCellInvert = tilemapNavInvert_ || (navLayerMode == 2 && tilemapActiveTileId_ == 2);
            const auto pts = BuildNavShapeNormPolygon(
                std::clamp(tilemapNavShape_, 0, 4),
                tilemapPlaceFlipH_,
                tilemapPlaceFlipV_,
                tilemapPlaceRot90_);
            char pbuf[24]{};
            for (std::size_t pi = 0u; pi < pts.size(); ++pi) {
                if (!editCellPolyCsv.empty()) editCellPolyCsv.push_back(',');
                std::snprintf(pbuf, sizeof(pbuf), "%.3f,%.3f", pts[pi].x, pts[pi].y);
                editCellPolyCsv += pbuf;
            }
        }
    }
    (void)InvokeShellMethod(
        appHost_, "HostSetTilemapNavContext",
        {aero::UnifiedValue{static_cast<std::int64_t>(navLayerKind)},
         aero::UnifiedValue{static_cast<std::int64_t>(navLayerMode)},
         aero::UnifiedValue{hasOvSibling},
         aero::UnifiedValue{static_cast<std::int64_t>(tilemapNavShape_)},
         aero::UnifiedValue{tilemapNavInvert_},
         aero::UnifiedValue{tilemapHasEditCell_},
         aero::UnifiedValue{static_cast<std::int64_t>(tilemapEditCellTx_)},
         aero::UnifiedValue{static_cast<std::int64_t>(tilemapEditCellTy_)},
         aero::UnifiedValue{editCellInvert},
         aero::UnifiedValue{aero::StringValue{std::string_view{editCellPolyCsv}}}});
    (void)InvokeShellMethod(
        appHost_, "HostSetTilemapSelectedCellState",
        {aero::UnifiedValue{hasTilemap && tilemapHasEditCell_},
         aero::UnifiedValue{static_cast<std::int64_t>(tilemapEditCellTx_)},
         aero::UnifiedValue{static_cast<std::int64_t>(tilemapEditCellTy_)},
         aero::UnifiedValue{static_cast<std::int64_t>(selCellTileId)},
         aero::UnifiedValue{static_cast<std::int64_t>(selCellRot90)},
         aero::UnifiedValue{selCellFlipH},
         aero::UnifiedValue{selCellFlipV},
         aero::UnifiedValue{static_cast<std::int64_t>(selCellElev)},
         aero::UnifiedValue{static_cast<std::int64_t>(selCellNavShape)},
         aero::UnifiedValue{editCellInvert},
         aero::UnifiedValue{aero::StringValue{std::string_view{selCellTileName}}}});
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitTilemapPaletteUpdate");
    if (!hasTilemap) {
        (void)InvokeShellMethod(
            appHost_, "HostSetViewportTilemapMinimap",
            {aero::UnifiedValue{false},
             aero::UnifiedValue{static_cast<std::int64_t>(0)},
             aero::UnifiedValue{static_cast<std::int64_t>(0)},
             aero::UnifiedValue{static_cast<std::int64_t>(0)},
             aero::UnifiedValue{static_cast<std::int64_t>(0)},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{4.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{1.0f}},
             aero::UnifiedValue{aero::FloatValue{1.0f}}});
    }
}

bool CompileSvgFileToAmob(
    const std::filesystem::path& svgPath,
    const std::filesystem::path& amobPath,
    std::string* outError,
    std::vector<std::string>* outDiagnostics) {
    std::error_code ec;
    const auto len = std::filesystem::file_size(svgPath, ec);
    if (ec || len == 0u || len > 16u * 1024u * 1024u) {
        if (outError) *outError = "SVG file missing, empty, or exceeds 16 MiB limit: " + svgPath.string();
        return false;
    }
    std::ifstream in(svgPath, std::ios::binary);
    std::string xml(static_cast<std::size_t>(len), '\0');
    if (!in.read(xml.data(), static_cast<std::streamsize>(len))) {
        if (outError) *outError = "Failed to read SVG file: " + svgPath.string();
        return false;
    }
    std::vector<std::uint8_t> bytes;
    const auto report = CompileStudioSvg(xml, ToUtf8GenericStr(svgPath.stem()), bytes, nullptr);
    if (outDiagnostics) *outDiagnostics = report.diagnostics;
    if (!report.ok || bytes.empty()) {
        if (outError) {
            *outError = report.diagnostics.empty()
                ? "SVG compile produced no valid AMOB bytes."
                : report.diagnostics.front();
        }
        return false;
    }
    if (amobPath.has_parent_path()) {
        std::filesystem::create_directories(amobPath.parent_path(), ec);
    }
    std::ofstream out(amobPath, std::ios::binary | std::ios::trunc);
    if (!out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
        if (outError) *outError = "Failed to write AMOB file: " + amobPath.string();
        return false;
    }
    return true;
}

bool CompileRivFileToAmob(
    const std::filesystem::path& rivPath,
    const std::filesystem::path& amobPath,
    std::string* outError,
    std::vector<std::string>* outDiagnostics) {
    std::ifstream in(rivPath, std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
        if (outError) *outError = "Failed to open Rive file: " + rivPath.string();
        return false;
    }
    const auto sz = in.tellg();
    in.seekg(0, std::ios::beg);
    std::vector<std::uint8_t> rivBytes(static_cast<std::size_t>(std::max<std::streamoff>(0, sz)));
    if (!rivBytes.empty() && !in.read(reinterpret_cast<char*>(rivBytes.data()), static_cast<std::streamsize>(rivBytes.size()))) {
        if (outError) *outError = "Failed to read Rive file: " + rivPath.string();
        return false;
    }
    std::vector<std::uint8_t> amobBytes;
    const auto res = aero::motion::CompileRiveBytesToAmob(rivBytes.data(), rivBytes.size(), amobBytes);
    if (outDiagnostics) {
        for (const auto& d : res.diagnostics) {
            outDiagnostics->push_back(d.message);
        }
    }
    if (!res.ok || amobBytes.empty()) {
        if (outError) {
            *outError = res.diagnostics.empty() ? "Rive compile failed." : res.diagnostics.front().message;
        }
        return false;
    }
    std::error_code ec;
    if (amobPath.has_parent_path()) {
        std::filesystem::create_directories(amobPath.parent_path(), ec);
    }
    std::ofstream out(amobPath, std::ios::binary | std::ios::trunc);
    if (!out.write(reinterpret_cast<const char*>(amobBytes.data()), static_cast<std::streamsize>(amobBytes.size()))) {
        if (outError) *outError = "Failed to write AMOB file: " + amobPath.string();
        return false;
    }
    return true;
}

} // namespace aero_studio
