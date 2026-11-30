#include "SessionInternal.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace aero_studio {

using namespace detail;

void StudioWorkbenchSession::ApplyTimelineSampleToSchema(
    std::uint64_t entityId,
    std::string_view propPath,
    float value) {
    if (entityId == 0u || propPath.empty() || !schemaDoc_.NodeExists(entityId)) return;
    const std::size_t slash = propPath.find('/');
    if (slash == std::string_view::npos) return;
    char buf[48]{};
    std::snprintf(buf, sizeof(buf), "%.4f", value);
    (void)schemaDoc_.SetPropertyDirectWithoutUndo(
        entityId,
        propPath.substr(0, slash),
        propPath.substr(slash + 1u),
        buf);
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

void StudioWorkbenchSession::RefreshXamlVisualBounds() {
    if (xamlController_.Dom().ElementCount() == 0u) return;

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

    bool usedLiveBounds = false;
    if (previewRoot.IsValid()) {
        std::size_t expectedVisualCount = 0u;
        for (const auto& el : xamlController_.Dom().Elements()) {
            const std::string& tag = el.localName.empty() ? el.rawName : el.localName;
            if (tag.find('.') != std::string::npos) continue;
            if (tag == "ResourceDictionary" || tag == "Style" || tag == "Setter" ||
                tag == "ControlTemplate" || tag == "DataTemplate" ||
                tag == "VisualStateGroup" || tag == "VisualState" || tag == "Storyboard" ||
                tag.find("Animation") != std::string::npos || tag.find("Trigger") != std::string::npos) {
                continue;
            }
            ++expectedVisualCount;
        }
        const std::size_t synced = xamlController_.SyncVisualBoundsFromAppHost(appHost_, previewRoot);
        if (synced > 0u && synced >= expectedVisualCount) {
            for (const auto& b : xamlController_.ElementBounds()) {
                if (b.width > 1.0f && b.height > 1.0f) {
                    usedLiveBounds = true;
                    break;
                }
            }
        }
    }
    if (!usedLiveBounds) {
        float fallbackW = 420.0f;
        float fallbackH = 360.0f;
        if (xamlCanvasHostNodeId_.IsValid() && appHost_.World().IsAlive(xamlCanvasHostNodeId_)) {
            const float hw = appHost_.World().GetLayoutRectScalar(xamlCanvasHostNodeId_, aero::VisualLayoutRectQuery::ViewportWidth);
            const float hh = appHost_.World().GetLayoutRectScalar(xamlCanvasHostNodeId_, aero::VisualLayoutRectQuery::ViewportHeight);
            if (hw > 40.0f) fallbackW = hw;
            if (hh > 40.0f) fallbackH = hh;
        }
        (void)xamlController_.ComputeFallbackVisualBounds(fallbackW, fallbackH);
    }
}

std::string StudioWorkbenchSession::BuildActiveXamlPreviewMarkup() const {
    const std::string& rawSrc = xamlController_.SourceText();
    if (rawSrc.empty() || xamlController_.IsResourceDictionaryRoot()) {
        return rawSrc;
    }

    const auto& baseDom = xamlController_.Dom();
    std::string workingXaml = rawSrc;
    if (!activePreviewVsmState_.empty() && activePreviewVsmState_ != "Normal") {
        workingXaml = XamlVsmAndStoryboardCodec::BuildPreviewXamlForVisualState(
            baseDom, activePreviewVsmGroup_, activePreviewVsmState_);
    }

    const std::int32_t isoScopeId = xamlController_.IsolatedScopeElementId();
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
                        // Replace `{TemplateBinding Prop}` with style setter defaults for standalone preview parsing
                        std::size_t searchPos = 0u;
                        while (searchPos < snippet.size()) {
                            const std::size_t tbStart = snippet.find("{TemplateBinding", searchPos);
                            if (tbStart == std::string::npos) break;
                            const std::size_t tbEnd = snippet.find('}', tbStart);
                            if (tbEnd == std::string::npos) break;
                            std::string propExpr = snippet.substr(tbStart + 16u, tbEnd - (tbStart + 16u));
                            while (!propExpr.empty() && std::isspace(static_cast<unsigned char>(propExpr.front()))) {
                                propExpr.erase(propExpr.begin());
                            }
                            while (!propExpr.empty() && std::isspace(static_cast<unsigned char>(propExpr.back()))) {
                                propExpr.pop_back();
                            }
                            if (const std::size_t comma = propExpr.find(','); comma != std::string::npos) {
                                propExpr = propExpr.substr(0u, comma);
                            }
                            std::string replacement = "1";
                            if (const auto dit = styleSetterDefaults.find(propExpr); dit != styleSetterDefaults.end()) {
                                replacement = dit->second;
                            }
                            snippet.replace(tbStart, (tbEnd - tbStart) + 1u, replacement);
                            searchPos = tbStart + replacement.size();
                        }

                        // Ensure standard XAML namespaces on isolated root element
                        const std::size_t firstGt = snippet.find('>');
                        if (firstGt != std::string::npos && snippet.substr(0u, firstGt).find("xmlns=") == std::string::npos) {
                            std::size_t insAt = firstGt;
                            if (insAt > 0u && snippet[insAt - 1u] == '/') --insAt;
                            snippet.insert(
                                insAt,
                                " xmlns=\"http://schemas.microsoft.com/winfx/2006/xaml/presentation\""
                                " xmlns:x=\"http://schemas.microsoft.com/winfx/2006/xaml\"");
                        }
                        workingXaml = std::move(snippet);
                    }
                }
            }
        }
    }

    std::string sampleJson;
    if (xamlSampleDataEnabled_ && !assetDb_.ProjectRoot().empty() && !activeXamlPath_.empty()) {
        sampleJson = XamlDesignDataSynthesizer::LoadSampleDataJson(
            assetDb_.ProjectRoot(), activeXamlPath_.stem().string());
    }
    return XamlDesignDataSynthesizer::BuildDesignTimePreviewXaml(
        workingXaml, sampleJson, xamlSampleDataEnabled_);
}

void StudioWorkbenchSession::SyncXamlDesignerToUi(bool pushSourceBuffer) {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    const std::string& src = xamlController_.SourceText();
    if (!activeXamlPath_.empty()) {
        xamlBuffersByPath_[activeXamlPath_.generic_string()] = src;
    }

    if (xamlController_.IsolatedScopeElementId() >= 0 &&
        xamlController_.Dom().GetElement(xamlController_.IsolatedScopeElementId()) == nullptr) {
        xamlController_.ExitIsolationScope();
    }

    xamlTemplateService_.ResourceIndex().RebuildFromProject(
        assetDb_.ProjectRoot(), activeXamlPath_, src, xamlBuffersByPath_);

    const std::string previewXaml = BuildActiveXamlPreviewMarkup();
    if (pushSourceBuffer) {
        lastSyncedXamlSource_ = src;
        xamlBoundsDirty_ = true;
        if (rootObj.valid()) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostSetXamlSourceAndPreview",
                {aero::UnifiedValue{aero::StringValue{std::string_view{src}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{previewXaml}}}});
        }
    } else if (rootObj.valid()) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "MountLiveXamlPreviewTree",
            {aero::UnifiedValue{aero::StringValue{std::string_view{previewXaml}}}});
    }

    if (rootObj.valid()) {
        SyncXamlTabsToUi();

        const auto designSize = xamlController_.ResolveArtboardDesignSize(800.0f, 450.0f);
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlDesignSize",
            {aero::UnifiedValue{aero::FloatValue{designSize.width}},
             aero::UnifiedValue{aero::FloatValue{designSize.height}},
             aero::UnifiedValue{designSize.isResourceDictionary}});

        const std::int32_t isoId = xamlController_.IsolatedScopeElementId();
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
            const auto knownKeys = xamlTemplateService_.ResourceIndex().AllKeys();
            const auto diags = xamlLanguageService_.ValidateXaml(src, knownKeys);
            (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlDiagnostics");
            for (const auto& d : diags) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddXamlDiagnostic",
                    {aero::UnifiedValue{static_cast<std::int64_t>(d.line1Based)},
                     aero::UnifiedValue{static_cast<std::int64_t>(d.col1Based)},
                     aero::UnifiedValue{static_cast<std::int64_t>(d.length)},
                     aero::UnifiedValue{static_cast<std::int64_t>(d.severity)},
                     aero::UnifiedValue{aero::StringValue{std::string_view{d.message}}}});
            }
        }
    }

    RefreshXamlVisualBounds();

    if (!rootObj.valid()) return;

    float canvasW = 420.0f;
    float canvasH = 360.0f;
    if (xamlCanvasHostNodeId_.IsValid() && appHost_.World().IsAlive(xamlCanvasHostNodeId_)) {
        const float hw = appHost_.World().GetLayoutRectScalar(xamlCanvasHostNodeId_, aero::VisualLayoutRectQuery::ViewportWidth);
        const float hh = appHost_.World().GetLayoutRectScalar(xamlCanvasHostNodeId_, aero::VisualLayoutRectQuery::ViewportHeight);
        if (hw > 40.0f) canvasW = hw;
        if (hh > 40.0f) canvasH = hh;
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlElementBounds");
    for (const auto& b : xamlController_.ElementBounds()) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddXamlElementBounds",
            {aero::UnifiedValue{static_cast<std::int64_t>(b.elementId)},
             aero::UnifiedValue{aero::StringValue{std::string_view{b.tagName}}},
             aero::UnifiedValue{aero::FloatValue{b.x}},
             aero::UnifiedValue{aero::FloatValue{b.y}},
             aero::UnifiedValue{aero::FloatValue{b.width}},
             aero::UnifiedValue{aero::FloatValue{b.height}}});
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
    if (activeGridId >= 0) {
        for (const auto& tr : xamlController_.InspectGridTracks(activeGridId, canvasW, canvasH)) {
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddXamlGridTrack",
                {aero::UnifiedValue{static_cast<std::int64_t>(activeGridId)},
                 aero::UnifiedValue{tr.isColumn},
                 aero::UnifiedValue{static_cast<std::int64_t>(tr.index)},
                 aero::UnifiedValue{aero::StringValue{std::string_view{tr.rawSpec}}},
                 aero::UnifiedValue{aero::FloatValue{tr.startPx}},
                 aero::UnifiedValue{aero::FloatValue{tr.lengthPx}}});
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
        float rotDeg = 0.0f;
        float pivX = 0.5f;
        float pivY = 0.5f;
        if (xamlController_.SelectedElementId() >= 0) {
            (void)xamlController_.GetElementRotationAndPivot(
                xamlController_.SelectedElementId(), rotDeg, pivX, pivY);
        }
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlSelectionTransform",
            {aero::UnifiedValue{aero::FloatValue{rotDeg}},
             aero::UnifiedValue{aero::FloatValue{pivX}},
             aero::UnifiedValue{aero::FloatValue{pivY}}});
    }

    const auto adorner = xamlController_.GetSelectionAdorner();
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
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostSetXamlSelectionAdornerEx",
            {aero::UnifiedValue{static_cast<std::int64_t>(-1)},
             aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
             aero::UnifiedValue{static_cast<std::int64_t>(0)},
             aero::UnifiedValue{static_cast<std::int64_t>(0)},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{aero::FloatValue{0.0f}},
             aero::UnifiedValue{false}});
    }
    if (activeEditorMode_ == EditorContextMode::Xaml) {
        SyncXamlContextInspectorToUi();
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
    case EditorContextMode::Scene:
    default:
        ShowEntityInspectorMode();
        break;
    }
}

void StudioWorkbenchSession::SyncXamlContextInspectorToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    std::string relPath = activeXamlPath_.generic_string();
    if (!activeXamlPath_.empty() && !assetDb_.ProjectRoot().empty()) {
        std::error_code ec;
        const auto rel = std::filesystem::relative(activeXamlPath_, assetDb_.ProjectRoot(), ec);
        if (!ec) relPath = rel.generic_string();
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

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlDomTree");
    for (const auto& el : dom.Elements()) {
        if (!isInIsolatedSubtree(el.id)) continue;
        const std::string& tagName = el.localName.empty() ? el.rawName : el.localName;
        std::string xName;
        std::string snippet;
        std::string visAttr;
        for (const auto& attr : el.attributes) {
            if (attr.rawName == "x:Name" || attr.localName == "Name") {
                xName = attr.value;
            } else if (snippet.empty() && (attr.localName == "Text" || attr.localName == "Content")) {
                snippet = attr.value;
            } else if (attr.localName == "Visibility") {
                visAttr = attr.value;
            }
        }
        if (snippet.size() > 24u) {
            snippet = snippet.substr(0u, 21u) + "...";
        }
        const bool isVisible = (visAttr != "Collapsed" && visAttr != "Hidden");
        const bool isLocked = xamlController_.IsElementLocked(el.id);
        const bool isNonVisual =
            (tagName.find('.') != std::string::npos) ||
            tagName == "RowDefinition" || tagName == "ColumnDefinition" ||
            tagName == "ResourceDictionary" || tagName == "Style" || tagName == "Setter" ||
            tagName == "Trigger" || tagName == "DataTrigger" || tagName == "MultiTrigger" ||
            tagName == "VisualStateGroup" || tagName == "VisualState" || tagName == "VisualTransition" ||
            tagName == "Storyboard" || tagName.find("Animation") != std::string::npos ||
            tagName.find("KeyFrame") != std::string::npos ||
            tagName == "SolidColorBrush" || tagName == "LinearGradientBrush" ||
            tagName == "RadialGradientBrush" || tagName == "GradientStop";
        std::int64_t visualChildCount = 0;
        for (const auto cid : el.children) {
            if (const auto* cel = dom.GetElement(cid)) {
                const std::string& cTag = cel->localName.empty() ? cel->rawName : cel->localName;
                if (cTag.find('.') == std::string::npos &&
                    cTag != "RowDefinition" && cTag != "ColumnDefinition" &&
                    cTag != "ResourceDictionary" && cTag != "Storyboard" &&
                    cTag.find("Animation") == std::string::npos) {
                    ++visualChildCount;
                }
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
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitXamlDomTree");

    std::string parentTag;
    if (const auto* selElForParent = dom.GetElement(selId)) {
        if (const auto* pEl = dom.GetElement(selElForParent->parentId)) {
            parentTag = pEl->localName.empty() ? pEl->rawName : pEl->localName;
        }
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetXamlParentContainerTag",
        {aero::UnifiedValue{aero::StringValue{std::string_view{parentTag}}}});

    // Push Sample Data status & reflected MVVM ViewModel binding candidates
    {
        std::string datasetName;
        int sampleFieldCount = 0;
        if (!assetDb_.ProjectRoot().empty() && !activeXamlPath_.empty()) {
            (void)XamlDesignDataSynthesizer::LoadSampleDataJson(
                assetDb_.ProjectRoot(), activeXamlPath_.stem().string(), &datasetName, &sampleFieldCount);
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

        (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlBindingCandidates");
        if (!assetDb_.ProjectRoot().empty()) {
            const auto vmCandidates = XamlDesignDataSynthesizer::DiscoverViewModelBindingsInProject(
                assetDb_.ProjectRoot(), scriptBuffersByPath_);
            for (const auto& cand : vmCandidates) {
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostAddXamlBindingCandidate",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{cand.vmClassName}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{cand.memberName}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{cand.memberKind}}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{cand.valueTypeName}}}});
            }
        }
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlSchemaProps");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlEvents");
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlElementProps");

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

    if (const auto* selEl = dom.GetElement(selId)) {
        selTag = selEl->localName.empty() ? selEl->rawName : selEl->localName;
        selLine1 = std::max(1, selEl->openTagSpan.startLine);

        // 1. Push Schema-Reflected Properties + Multi-Select `isMixed`
        const auto typeSchema = xamlLanguageService_.InspectTypeSchema(selTag);
        std::unordered_set<std::string> pushedSchemaProps;
        for (const auto& sp : typeSchema.properties) {
            if (sp.name.empty() || !pushedSchemaProps.insert(sp.name).second) continue;
            std::string curVal;
            const bool isMixed = computePropMixed(sp.name, curVal);
            const auto srcKind = xamlController_.ClassifyPropertySource(selId, sp.name);
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddXamlSchemaProp",
                {aero::UnifiedValue{aero::StringValue{std::string_view{sp.name}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{sp.kindStr}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{sp.enumOptionsCsv}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{isMixed ? "—" : curVal}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(srcKind)},
                 aero::UnifiedValue{isMixed}});
        }

        // Supplement attached & layout properties for multi-select mixed detection
        static constexpr const char* kAttachedLayoutProps[][2] = {
            {"Width", "Float"}, {"Height", "Float"}, {"MinWidth", "Float"}, {"MaxWidth", "Float"},
            {"Margin", "Thickness"}, {"Padding", "Thickness"}, {"Opacity", "Float"},
            {"FontSize", "Float"}, {"Spacing", "Float"}, {"CornerRadius", "CornerRadius"},
            {"Grid.Row", "Int"}, {"Grid.Column", "Int"}, {"Grid.RowSpan", "Int"}, {"Grid.ColumnSpan", "Int"},
            {"Canvas.Left", "Float"}, {"Canvas.Top", "Float"}, {"Panel.ZIndex", "Int"},
        };
        for (const auto& lp : kAttachedLayoutProps) {
            if (!pushedSchemaProps.insert(lp[0]).second) continue;
            std::string curVal;
            const bool isMixed = computePropMixed(lp[0], curVal);
            const auto srcKind = xamlController_.ClassifyPropertySource(selId, lp[0]);
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddXamlSchemaProp",
                {aero::UnifiedValue{aero::StringValue{std::string_view{lp[0]}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{lp[1]}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{isMixed ? "—" : curVal}}},
                 aero::UnifiedValue{static_cast<std::int64_t>(srcKind)},
                 aero::UnifiedValue{isMixed}});
        }

        // 2. Push Routed Events + Paired RealScript Line Lookup
        std::string pairedRsCode;
        const std::filesystem::path pairedRsPath = ResolvePairedXamlCodeBehindPath();
        if (!pairedRsPath.empty()) {
            const std::string rsKey = pairedRsPath.generic_string();
            if (const auto bit = scriptBuffersByPath_.find(rsKey); bit != scriptBuffersByPath_.end()) {
                pairedRsCode = bit->second;
            } else {
                pairedRsCode = ReadFileUtf8(pairedRsPath);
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

        // 3. Sync Gradient Brush state if selected element has a property-element gradient brush
        for (const char* bProp : {"Background", "BorderBrush", "Foreground"}) {
            XamlGradientBrushSpec gradSpec{};
            if (XamlTemplateAndResourceService::TryParseGradientBrushOnElement(dom, selId, bProp, gradSpec)) {
                const std::string stopsSpec = XamlTemplateAndResourceService::FormatGradientStopsSpec(gradSpec.stops);
                (void)appHost_.InvokeScriptMethod(
                    rootObj, "HostSetXamlActiveGradientState",
                    {aero::UnifiedValue{aero::StringValue{std::string_view{bProp}}},
                     aero::UnifiedValue{gradSpec.isRadial},
                     aero::UnifiedValue{aero::FloatValue{gradSpec.angleDeg}},
                     aero::UnifiedValue{aero::StringValue{std::string_view{stopsSpec}}}});
                break;
            }
        }

        // 4. Push Base Element Props
        std::vector<std::string> emitted;
        for (const auto& attr : selEl->attributes) {
            if (attr.rawName.rfind("xmlns", 0) == 0) continue;
            emitted.push_back(attr.rawName);
            std::string curVal;
            const bool isMixed = computePropMixed(attr.rawName, curVal);
            const auto srcKind = xamlController_.ClassifyPropertySource(selId, attr.rawName);
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddXamlElementPropEx",
                {aero::UnifiedValue{aero::StringValue{std::string_view{attr.rawName}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{isMixed ? "—" : attr.value}}},
                 aero::UnifiedValue{true},
                 aero::UnifiedValue{static_cast<std::int64_t>(srcKind)}});
        }

        std::vector<std::string> defaults = {
            "x:Name", "Visibility", "Opacity", "IsHitTestVisible", "ClipToBounds",
            "Width", "Height", "MinWidth", "MaxWidth", "Margin", "Padding",
            "Background", "Foreground", "BorderBrush", "BorderThickness",
            "CornerRadius", "FontSize", "FontWeight", "TextAlignment", "TextWrapping",
            "HorizontalAlignment", "VerticalAlignment",
            "RenderTransform", "RenderTransformOrigin",
            "Style", "Command", "Value", "Minimum", "Maximum",
            "Grid.Row", "Grid.Column", "Grid.RowSpan", "Grid.ColumnSpan",
            "Canvas.Left", "Canvas.Top", "Panel.ZIndex", "Orientation", "Spacing"};
        if (selTag == "TextBlock" || selTag == "TextBox") {
            defaults.insert(defaults.begin() + 1, "Text");
        } else if (selTag == "Button" || selTag == "CheckBox" || selTag == "Label") {
            defaults.insert(defaults.begin() + 1, "Content");
        }
        for (const auto& defAttr : defaults) {
            if (std::find(emitted.begin(), emitted.end(), defAttr) != emitted.end()) continue;
            std::string curVal;
            const bool isMixed = computePropMixed(defAttr, curVal);
            const auto srcKind = xamlController_.ClassifyPropertySource(selId, defAttr);
            (void)appHost_.InvokeScriptMethod(
                rootObj, "HostAddXamlElementPropEx",
                {aero::UnifiedValue{aero::StringValue{std::string_view{defAttr}}},
                 aero::UnifiedValue{aero::StringValue{std::string_view{isMixed ? "—" : ""}}},
                 aero::UnifiedValue{false},
                 aero::UnifiedValue{static_cast<std::int64_t>(srcKind)}});
        }
    }
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostCommitXamlElementProps",
        {aero::UnifiedValue{aero::StringValue{std::string_view{selTag}}},
         aero::UnifiedValue{static_cast<std::int64_t>(selId)},
         aero::UnifiedValue{static_cast<std::int64_t>(selLine1)}});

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
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlResources");
    const auto& indexedResources = xamlTemplateService_.ResourceIndex().Entries();
    for (const auto& res : indexedResources) {
        const std::string& fileLabel = !res.relPath.empty() ? res.relPath : res.absPath;
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddXamlResourceItemEx",
            {aero::UnifiedValue{aero::StringValue{std::string_view{res.key}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{res.kind}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{res.previewValue}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{res.scopeLabel}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{fileLabel}}},
             aero::UnifiedValue{static_cast<std::int64_t>(res.line1Based)}});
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
                 aero::UnifiedValue{static_cast<std::int64_t>(1)}});
        }
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlStates");
    const auto vsmStates = XamlVsmAndStoryboardCodec::ListVisualStates(dom, activeTemplateId);
    for (const auto& vs : vsmStates) {
        (void)appHost_.InvokeScriptMethod(
            rootObj, "HostAddXamlStateItem",
            {aero::UnifiedValue{aero::StringValue{std::string_view{vs.groupName}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{vs.stateName}}},
             aero::UnifiedValue{aero::StringValue{std::string_view{vs.transitionLabel}}}});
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

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearXamlStoryboardDomTracks");
    const auto sbTracks = XamlVsmAndStoryboardCodec::ParseAllTracksFromDom(dom);
    for (const auto& tr : sbTracks) {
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
             aero::UnifiedValue{aero::StringValue{std::string_view{splineSpec}}}});
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitXamlStatesAndResources");

    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostShowContextInspector",
        {aero::UnifiedValue{aero::StringValue{std::string_view{"Xaml"}}}});
}

void StudioWorkbenchSession::SyncScriptContextInspectorToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    std::string relPath = activeScriptPath_.generic_string();
    if (!activeScriptPath_.empty() && !assetDb_.ProjectRoot().empty()) {
        std::error_code ec;
        const auto rel = std::filesystem::relative(activeScriptPath_, assetDb_.ProjectRoot(), ec);
        if (!ec) relPath = rel.generic_string();
    }
    if (relPath.empty()) relPath = "(No Script Open)";

    std::string extLow = activeScriptPath_.extension().string();
    for (char& ch : extLow) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    const bool isCSharp = (extLow == ".cs");
    const std::string langTag = isCSharp ? "cs" : "rs";

    std::string code;
    const std::string key = activeScriptPath_.generic_string();
    if (const auto it = scriptBuffersByPath_.find(key); it != scriptBuffersByPath_.end()) {
        code = it->second;
    } else if (!activeScriptPath_.empty()) {
        code = ReadFileUtf8(activeScriptPath_);
    }

    int lineCount = code.empty() ? 0 : 1;
    for (char c : code) {
        if (c == '\n') ++lineCount;
    }

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearScriptOutline");
    std::string stemName = activeScriptPath_.stem().string();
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
    while (pos <= code.size()) {
        const std::size_t nl = code.find('\n', pos);
        const std::string_view rawLine = (nl == std::string_view::npos)
            ? std::string_view(code).substr(pos)
            : std::string_view(code).substr(pos, nl - pos);
        pos = (nl == std::string_view::npos) ? code.size() + 1u : nl + 1u;

        std::size_t first = 0u;
        while (first < rawLine.size() && std::isspace(static_cast<unsigned char>(rawLine[first]))) ++first;
        const std::string_view line = rawLine.substr(first);
        if (!line.empty() && line.rfind("//", 0) != 0) {
            bool addedSym = false;
            for (const char* kw : {"class ", "struct ", "interface ", "enum "}) {
                const std::size_t kwLen = std::char_traits<char>::length(kw);
                if (const std::size_t kp = line.find(kw); kp != std::string_view::npos &&
                    (kp == 0 || std::isspace(static_cast<unsigned char>(line[kp - 1])))) {
                    const std::string sym = extractIdentAfter(line, kp + kwLen);
                    if (!sym.empty()) {
                        if (detectedClassName.empty() && std::string_view(kw) == "class ") {
                            detectedClassName = sym;
                        }
                        (void)appHost_.InvokeScriptMethod(
                            rootObj, "HostAddScriptSymbol",
                            {aero::UnifiedValue{aero::StringValue{std::string_view{"class"}}},
                             aero::UnifiedValue{aero::StringValue{std::string_view{sym}}},
                             aero::UnifiedValue{static_cast<std::int64_t>(lineNo)}});
                        addedSym = true;
                        break;
                    }
                }
            }
            if (!addedSym && (line.rfind("module ", 0) == 0 || line.rfind("namespace ", 0) == 0)) {
                const std::size_t sp = line.find(' ');
                const std::string sym = sp != std::string_view::npos ? extractIdentAfter(line, sp + 1u) : std::string{};
                if (!sym.empty()) {
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostAddScriptSymbol",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{"ns"}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{sym}}},
                         aero::UnifiedValue{static_cast<std::int64_t>(lineNo)}});
                    addedSym = true;
                }
            }
            if (!addedSym && line.find('(') != std::string_view::npos && line.find('{') != std::string_view::npos &&
                line.rfind("if", 0) != 0 && line.rfind("for", 0) != 0 && line.rfind("while", 0) != 0 && line.rfind("switch", 0) != 0) {
                const std::size_t paren = line.find('(');
                std::size_t endId = paren;
                while (endId > 0u && std::isspace(static_cast<unsigned char>(line[endId - 1u]))) --endId;
                std::size_t startId = endId;
                while (startId > 0u && (std::isalnum(static_cast<unsigned char>(line[startId - 1u])) || line[startId - 1u] == '_')) --startId;
                if (endId > startId) {
                    const std::string fnName(line.substr(startId, endId - startId));
                    (void)appHost_.InvokeScriptMethod(
                        rootObj, "HostAddScriptSymbol",
                        {aero::UnifiedValue{aero::StringValue{std::string_view{"fn"}}},
                         aero::UnifiedValue{aero::StringValue{std::string_view{fnName}}},
                         aero::UnifiedValue{static_cast<std::int64_t>(lineNo)}});
                }
            }
        }
        ++lineNo;
    }
    (void)appHost_.InvokeScriptMethod(rootObj, "HostCommitScriptOutline");

    const auto diags = (!activeScriptPath_.empty() && !isCSharp)
        ? langBridge_.OpenOrUpdateDocument(key, code)
        : std::vector<realscript::tooling::LanguageDiagnostic>{};
    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearScriptDiagnostics");
    for (const auto& d : diags) {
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
}

void StudioWorkbenchSession::SyncGraphOverviewInspectorToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    std::string relPath = activeGraphPath_.generic_string();
    if (!activeGraphPath_.empty() && !assetDb_.ProjectRoot().empty()) {
        std::error_code ec;
        const auto rel = std::filesystem::relative(activeGraphPath_, assetDb_.ProjectRoot(), ec);
        if (!ec) relPath = rel.generic_string();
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
}

void StudioWorkbenchSession::SyncSequencerContextInspectorToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    const auto& clip = sequencerEditor_.Clip();
    std::string relPath = activeSequencerPath_.generic_string();
    if (!activeSequencerPath_.empty() && !assetDb_.ProjectRoot().empty()) {
        std::error_code ec;
        const auto rel = std::filesystem::relative(activeSequencerPath_, assetDb_.ProjectRoot(), ec);
        if (!ec) relPath = rel.generic_string();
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
}

void StudioWorkbenchSession::SyncTilemapPaletteToUi() {
    const aero::ObjectRef rootObj = appHost_.RootScriptObject();
    if (!rootObj.valid()) return;

    (void)appHost_.InvokeScriptMethod(rootObj, "HostClearTilemapPaletteSlices");
    (void)appHost_.InvokeScriptMethod(
        rootObj, "HostSetTilemapPaletteState",
        {aero::UnifiedValue{false},
         aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
         aero::UnifiedValue{aero::StringValue{std::string_view{""}}},
         aero::UnifiedValue{static_cast<std::int64_t>(4)},
         aero::UnifiedValue{static_cast<std::int64_t>(4)},
         aero::UnifiedValue{static_cast<std::int64_t>(1)},
         aero::UnifiedValue{static_cast<std::int64_t>(1)},
         aero::UnifiedValue{static_cast<std::int64_t>(1)},
         aero::UnifiedValue{aero::StringValue{std::string_view{"1"}}},
         aero::UnifiedValue{static_cast<std::int64_t>(0)},
         aero::UnifiedValue{aero::StringValue{std::string_view{"0:1:0:Layer 0"}}},
         aero::UnifiedValue{static_cast<std::int64_t>(0)},
         aero::UnifiedValue{static_cast<std::int64_t>(1)}});
}

} // namespace aero_studio
