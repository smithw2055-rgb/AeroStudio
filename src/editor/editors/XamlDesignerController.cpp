#include "aero_studio/editors/XamlDesignerController.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <unordered_map>
#include <unordered_set>

namespace aero_studio {

namespace {

[[nodiscard]] std::uint64_t PackVisualId(aero::VisualNodeId id) noexcept {
    return (static_cast<std::uint64_t>(id.generation) << 32u) |
           static_cast<std::uint64_t>(id.index);
}

[[nodiscard]] std::string ToLowerCopy(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (const char ch : sv) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return out;
}

[[nodiscard]] std::string_view TrimSv(std::string_view s) noexcept {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
        s.remove_prefix(1u);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
        s.remove_suffix(1u);
    }
    return s;
}

[[nodiscard]] bool TryParseFloat(std::string_view sv, float& outVal) noexcept {
    const std::string trimmed(TrimSv(sv));
    if (trimmed.empty()) return false;
    char* endPtr = nullptr;
    const float v = std::strtof(trimmed.c_str(), &endPtr);
    if (endPtr == trimmed.c_str()) return false;
    outVal = v;
    return true;
}

struct ParsedThickness {
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
};

[[nodiscard]] ParsedThickness ParseThicknessAttr(std::string_view sv) noexcept {
    ParsedThickness t{};
    const std::string_view trimmed = TrimSv(sv);
    if (trimmed.empty()) return t;

    float vals[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    int count = 0;
    std::size_t pos = 0u;
    while (pos <= trimmed.size() && count < 4) {
        std::size_t sep = trimmed.find_first_of(", ", pos);
        const std::string_view token = (sep == std::string_view::npos)
            ? trimmed.substr(pos)
            : trimmed.substr(pos, sep - pos);
        if (!token.empty()) {
            float f = 0.0f;
            if (TryParseFloat(token, f)) {
                vals[count++] = f;
            }
        }
        if (sep == std::string_view::npos) break;
        pos = sep + 1u;
    }

    if (count == 1) {
        t.left = t.top = t.right = t.bottom = vals[0];
    } else if (count == 2) {
        t.left = t.right = vals[0];
        t.top = t.bottom = vals[1];
    } else if (count >= 4) {
        t.left = vals[0];
        t.top = vals[1];
        t.right = vals[2];
        t.bottom = vals[3];
    } else if (count == 3) {
        t.left = vals[0];
        t.top = vals[1];
        t.right = vals[2];
        t.bottom = vals[1];
    }
    return t;
}

[[nodiscard]] std::string FormatCompactNumber(float value) {
    if (std::fabs(value - std::round(value)) <= 1e-3f) {
        return std::to_string(static_cast<long long>(std::llround(value)));
    }
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%.2f", static_cast<double>(value));
    std::string out(buf);
    while (out.size() > 1u && out.back() == '0') out.pop_back();
    if (!out.empty() && out.back() == '.') out.pop_back();
    return out;
}

[[nodiscard]] std::string FormatThickness(const ParsedThickness& t) {
    return FormatCompactNumber(t.left) + "," +
           FormatCompactNumber(t.top) + "," +
           FormatCompactNumber(t.right) + "," +
           FormatCompactNumber(t.bottom);
}

[[nodiscard]] std::string GetElementNameAttr(
    const aero::XamlDomDocument& dom,
    std::int32_t elementId) {
    if (const auto xn = dom.GetAttributeValue(elementId, "x:Name"); xn.has_value() && !xn->empty()) {
        return std::string(*xn);
    }
    if (const auto n = dom.GetAttributeValue(elementId, "Name"); n.has_value() && !n->empty()) {
        return std::string(*n);
    }
    return {};
}

[[nodiscard]] float DefaultControlWidth(std::string_view localName) noexcept {
    if (localName == "Button") return 120.0f;
    if (localName == "TextBlock") return 140.0f;
    if (localName == "TextBox") return 180.0f;
    if (localName == "Slider") return 160.0f;
    if (localName == "CheckBox") return 120.0f;
    if (localName == "Image") return 96.0f;
    if (localName == "Border") return 220.0f;
    return 260.0f;
}

[[nodiscard]] float DefaultControlHeight(std::string_view localName) noexcept {
    if (localName == "Button") return 32.0f;
    if (localName == "TextBlock") return 22.0f;
    if (localName == "TextBox") return 28.0f;
    if (localName == "Slider") return 24.0f;
    if (localName == "CheckBox") return 24.0f;
    if (localName == "Image") return 96.0f;
    if (localName == "Border") return 120.0f;
    return 180.0f;
}

} // namespace

XamlDesignerController::XamlDesignerController(EditorTransactionBus& transactionBus)
    : transactionBus_(transactionBus), session_(transactionBus) {}

bool XamlDesignerController::LoadSource(std::string xamlText, std::string* outError) {
    selectedElementId_ = -1;
    elementBounds_.clear();
    return session_.LoadSource(std::move(xamlText), outError);
}

std::int32_t XamlDesignerController::SyncSelectionFromCodeCursor(
    std::int32_t line1Based,
    std::int32_t col1Based) noexcept {
    selectedElementId_ = session_.SyncSelectionFromCodeCursor(line1Based, col1Based);
    return selectedElementId_;
}

int XamlDesignerController::ComputeElementDepth(std::int32_t elementId) const noexcept {
    int depth = 0;
    std::int32_t cur = elementId;
    int guard = 0;
    while (cur >= 0 && guard++ < 128) {
        const auto* el = session_.Dom().GetElement(cur);
        if (!el || el->parentId < 0) break;
        ++depth;
        cur = el->parentId;
    }
    return depth;
}

std::size_t XamlDesignerController::SyncVisualBoundsFromAppHost(
    const aero::AeroAppHost& host,
    aero::VisualNodeId previewRootNode) {
    elementBounds_.clear();

    const aero::VisualWorld& world = host.World();
    const aero::VisualNodeId effectiveRoot = previewRootNode.IsValid()
        ? previewRootNode
        : host.RootVisualNode();
    if (!effectiveRoot.IsValid() || !world.IsAlive(effectiveRoot)) {
        return 0u;
    }

    const auto& dom = session_.Dom();
    if (dom.ElementCount() == 0u) {
        return 0u;
    }

    // Collect every VisualNodeId in the preview subtree so name matches stay scoped to previewRootNode
    std::unordered_set<std::uint64_t> subtreeVisuals;
    std::vector<aero::VisualNodeId> bfs;
    bfs.push_back(effectiveRoot);
    subtreeVisuals.insert(PackVisualId(effectiveRoot));
    for (std::size_t i = 0u; i < bfs.size(); ++i) {
        const aero::VisualNode* n = world.GetNode(bfs[i]);
        if (!n) continue;
        for (const aero::VisualNodeId childId : n->children) {
            if (!childId.IsValid() || !world.IsAlive(childId)) continue;
            if (subtreeVisuals.insert(PackVisualId(childId)).second) {
                bfs.push_back(childId);
            }
        }
    }

    const float rootOriginX = world.GetLayoutRectScalar(effectiveRoot, aero::VisualLayoutRectQuery::ViewportX);
    const float rootOriginY = world.GetLayoutRectScalar(effectiveRoot, aero::VisualLayoutRectQuery::ViewportY);

    std::unordered_map<std::int32_t, aero::VisualNodeId> elemToVisual;
    std::unordered_set<std::uint64_t> claimedVisuals;

    // Pass 1: Exact x:Name / Name match via AeroAppHost::FindVisualByOwnerName
    for (const auto& el : dom.Elements()) {
        const std::string name = GetElementNameAttr(dom, el.id);
        if (name.empty()) continue;
        const aero::VisualNodeId visId = host.FindVisualByOwnerName(name);
        if (!visId.IsValid() || !world.IsAlive(visId)) continue;
        if (previewRootNode.IsValid() && subtreeVisuals.count(PackVisualId(visId)) == 0u) {
            continue;
        }
        elemToVisual[el.id] = visId;
        claimedVisuals.insert(PackVisualId(visId));
    }

    // Pass 2: Root fallback + structural child matching for unnamed elements
    const std::int32_t domRootId = dom.RootElementId();
    if (domRootId >= 0 && elemToVisual.find(domRootId) == elemToVisual.end()) {
        elemToVisual[domRootId] = effectiveRoot;
        claimedVisuals.insert(PackVisualId(effectiveRoot));
    }

    auto findNextUnclaimedChildVisual = [&](aero::VisualNodeId parentVis) -> aero::VisualNodeId {
        const aero::VisualNode* pNode = world.GetNode(parentVis);
        if (!pNode) return aero::VisualNodeId{};

        // First look among direct children with script owners, then any direct children, then BFS descendants
        std::vector<aero::VisualNodeId> q;
        for (const auto cid : pNode->children) {
            if (cid.IsValid() && world.IsAlive(cid)) q.push_back(cid);
        }
        for (const auto cid : q) {
            if (claimedVisuals.count(PackVisualId(cid)) != 0u) continue;
            const aero::VisualNode* cn = world.GetNode(cid);
            if (cn && cn->hasScriptOwner) return cid;
        }
        for (const auto cid : q) {
            if (claimedVisuals.count(PackVisualId(cid)) != 0u) continue;
            const float w = world.GetLayoutRectScalar(cid, aero::VisualLayoutRectQuery::ViewportWidth);
            const float h = world.GetLayoutRectScalar(cid, aero::VisualLayoutRectQuery::ViewportHeight);
            if (w > 0.0f && h > 0.0f) return cid;
        }
        for (std::size_t qi = 0u; qi < q.size(); ++qi) {
            const aero::VisualNode* cur = world.GetNode(q[qi]);
            if (!cur) continue;
            for (const auto gc : cur->children) {
                if (!gc.IsValid() || !world.IsAlive(gc)) continue;
                if (claimedVisuals.count(PackVisualId(gc)) == 0u) {
                    const aero::VisualNode* gcn = world.GetNode(gc);
                    if (gcn && gcn->hasScriptOwner) return gc;
                }
                q.push_back(gc);
            }
        }
        return aero::VisualNodeId{};
    };

    for (const auto& el : dom.Elements()) {
        if (elemToVisual.find(el.id) != elemToVisual.end()) continue;
        if (el.parentId < 0) continue;
        const auto pIt = elemToVisual.find(el.parentId);
        if (pIt == elemToVisual.end()) continue;
        const aero::VisualNodeId matched = findNextUnclaimedChildVisual(pIt->second);
        if (matched.IsValid()) {
            elemToVisual[el.id] = matched;
            claimedVisuals.insert(PackVisualId(matched));
        }
    }

    elementBounds_.reserve(elemToVisual.size());
    for (const auto& el : dom.Elements()) {
        const auto it = elemToVisual.find(el.id);
        if (it == elemToVisual.end()) continue;
        const aero::VisualNodeId visId = it->second;

        DesignerElementBounds b{};
        b.elementId = el.id;
        b.tagName = el.localName.empty() ? el.rawName : el.localName;
        b.xName = GetElementNameAttr(dom, el.id);
        b.x = world.GetLayoutRectScalar(visId, aero::VisualLayoutRectQuery::ViewportX) - rootOriginX;
        b.y = world.GetLayoutRectScalar(visId, aero::VisualLayoutRectQuery::ViewportY) - rootOriginY;
        b.width = world.GetLayoutRectScalar(visId, aero::VisualLayoutRectQuery::ViewportWidth);
        b.height = world.GetLayoutRectScalar(visId, aero::VisualLayoutRectQuery::ViewportHeight);
        b.depth = ComputeElementDepth(el.id);
        b.visualNodeId = visId;
        elementBounds_.push_back(std::move(b));
    }

    return elementBounds_.size();
}

std::size_t XamlDesignerController::ComputeFallbackVisualBounds(float canvasWidth, float canvasHeight) {
    elementBounds_.clear();
    const auto& dom = session_.Dom();
    const std::int32_t rootId = dom.RootElementId();
    if (rootId < 0) return 0u;

    std::function<void(std::int32_t, float, float, float, float, int)> layoutRec =
        [&](std::int32_t elId, float slotX, float slotY, float availW, float availH, int depth) {
            const auto* el = dom.GetElement(elId);
            if (!el) return;

            const std::string tag = el->localName.empty() ? el->rawName : el->localName;
            ParsedThickness margin{};
            if (const auto mAttr = dom.GetAttributeValue(elId, "Margin")) {
                margin = ParseThicknessAttr(*mAttr);
            }
            ParsedThickness padding{};
            if (const auto pAttr = dom.GetAttributeValue(elId, "Padding")) {
                padding = ParseThicknessAttr(*pAttr);
            }

            float w = availW - margin.left - margin.right;
            float h = availH - margin.top - margin.bottom;
            bool explicitW = false;
            bool explicitH = false;
            if (const auto wAttr = dom.GetAttributeValue(elId, "Width")) {
                if (TryParseFloat(*wAttr, w)) explicitW = true;
            }
            if (const auto hAttr = dom.GetAttributeValue(elId, "Height")) {
                if (TryParseFloat(*hAttr, h)) explicitH = true;
            }

            if (!explicitW && el->parentId >= 0) {
                w = std::min(std::max(16.0f, w), DefaultControlWidth(tag));
            }
            if (!explicitH && el->parentId >= 0) {
                h = std::min(std::max(16.0f, h), DefaultControlHeight(tag));
            }
            w = std::max(8.0f, w);
            h = std::max(8.0f, h);

            float x = slotX + margin.left;
            float y = slotY + margin.top;
            if (const auto cl = dom.GetAttributeValue(elId, "Canvas.Left")) {
                float clVal = 0.0f;
                if (TryParseFloat(*cl, clVal)) x = slotX + clVal;
            }
            if (const auto ct = dom.GetAttributeValue(elId, "Canvas.Top")) {
                float ctVal = 0.0f;
                if (TryParseFloat(*ct, ctVal)) y = slotY + ctVal;
            }

            DesignerElementBounds b{};
            b.elementId = elId;
            b.tagName = tag;
            b.xName = GetElementNameAttr(dom, elId);
            b.x = x;
            b.y = y;
            b.width = w;
            b.height = h;
            b.depth = depth;
            elementBounds_.push_back(b);

            const float innerX = x + padding.left;
            const float innerY = y + padding.top;
            const float innerW = std::max(8.0f, w - padding.left - padding.right);
            const float innerH = std::max(8.0f, h - padding.top - padding.bottom);

            const bool isStack = (tag == "StackPanel");
            bool isHorizontal = false;
            float spacing = 0.0f;
            if (isStack) {
                if (const auto ori = dom.GetAttributeValue(elId, "Orientation")) {
                    isHorizontal = (ToLowerCopy(*ori) == "horizontal");
                }
                if (const auto sp = dom.GetAttributeValue(elId, "Spacing")) {
                    (void)TryParseFloat(*sp, spacing);
                }
            }

            float cursorX = innerX;
            float cursorY = innerY;
            for (const std::int32_t childId : el->children) {
                const std::size_t beforeCount = elementBounds_.size();
                layoutRec(childId, cursorX, cursorY, innerW, innerH, depth + 1);
                if (isStack && elementBounds_.size() > beforeCount) {
                    const auto& childBounds = elementBounds_[beforeCount];
                    if (isHorizontal) {
                        cursorX = childBounds.x + childBounds.width + spacing;
                    } else {
                        cursorY = childBounds.y + childBounds.height + spacing;
                    }
                }
            }
        };

    layoutRec(rootId, 0.0f, 0.0f, std::max(16.0f, canvasWidth), std::max(16.0f, canvasHeight), 0);
    return elementBounds_.size();
}

const DesignerElementBounds* XamlDesignerController::FindElementBounds(std::int32_t elementId) const noexcept {
    for (const auto& b : elementBounds_) {
        if (b.elementId == elementId) return &b;
    }
    return nullptr;
}

SelectionAdornerRect XamlDesignerController::BuildAdornerForBounds(
    const DesignerElementBounds& bounds,
    float handleSize) {
    SelectionAdornerRect adorner{};
    adorner.elementId = bounds.elementId;
    adorner.tagName = bounds.tagName;
    adorner.x = bounds.x;
    adorner.y = bounds.y;
    adorner.w = bounds.width;
    adorner.h = bounds.height;

    const float half = handleSize * 0.5f;
    const float cx = bounds.x + bounds.width * 0.5f;
    const float cy = bounds.y + bounds.height * 0.5f;
    const float rx = bounds.x + bounds.width;
    const float by = bounds.y + bounds.height;

    const float coords[8][2] = {
        {bounds.x, bounds.y}, // 0: Top-Left
        {cx,       bounds.y}, // 1: Top-Center
        {rx,       bounds.y}, // 2: Top-Right
        {bounds.x, cy},       // 3: Middle-Left
        {rx,       cy},       // 4: Middle-Right
        {bounds.x, by},       // 5: Bottom-Left
        {cx,       by},       // 6: Bottom-Center
        {rx,       by},       // 7: Bottom-Right
    };

    for (int i = 0; i < 8; ++i) {
        adorner.handles[static_cast<std::size_t>(i)] = DesignerHandleRect{
            i,
            coords[i][0] - half,
            coords[i][1] - half,
            handleSize,
            handleSize};
    }
    return adorner;
}

bool XamlDesignerController::HitTestCanvasPoint(
    float localX,
    float localY,
    std::int32_t& outElementId,
    SelectionAdornerRect* outAdorner) const {
    outElementId = -1;
    const DesignerElementBounds* best = nullptr;

    for (const auto& b : elementBounds_) {
        if (b.width <= 0.0f || b.height <= 0.0f) continue;
        if (localX < b.x || localX > b.x + b.width || localY < b.y || localY > b.y + b.height) {
            continue;
        }
        if (!best) {
            best = &b;
            continue;
        }
        // Prefer innermost (deepest) element; on tie prefer smaller bounding area, then later elementId
        if (b.depth > best->depth) {
            best = &b;
        } else if (b.depth == best->depth) {
            const float areaB = b.width * b.height;
            const float areaBest = best->width * best->height;
            if (areaB < areaBest - 1e-3f ||
                (std::fabs(areaB - areaBest) <= 1e-3f && b.elementId > best->elementId)) {
                best = &b;
            }
        }
    }

    if (!best) {
        return false;
    }

    outElementId = best->elementId;
    if (outAdorner) {
        *outAdorner = BuildAdornerForBounds(*best);
    }
    return true;
}

std::optional<SelectionAdornerRect> XamlDesignerController::GetSelectionAdorner() const {
    if (selectedElementId_ < 0) return std::nullopt;
    const DesignerElementBounds* b = FindElementBounds(selectedElementId_);
    if (!b) return std::nullopt;
    return BuildAdornerForBounds(*b);
}

int XamlDesignerController::HitTestAdornerHandle(float localX, float localY) const noexcept {
    if (selectedElementId_ < 0) return -1;
    const DesignerElementBounds* b = FindElementBounds(selectedElementId_);
    if (!b) return -1;
    const SelectionAdornerRect adorner = BuildAdornerForBounds(*b);
    for (const auto& h : adorner.handles) {
        if (localX >= h.x && localX <= h.x + h.w && localY >= h.y && localY <= h.y + h.h) {
            return h.handleIndex;
        }
    }
    return -1;
}

bool XamlDesignerController::ResizeOrMoveSelectedElement(
    float dx,
    float dy,
    int handleIndex,
    std::string mergeKey) {
    if (selectedElementId_ < 0) return false;
    const auto* el = session_.Dom().GetElement(selectedElementId_);
    if (!el) return false;

    const DesignerElementBounds* cachedBounds = FindElementBounds(selectedElementId_);
    const std::string tag = el->localName.empty() ? el->rawName : el->localName;

    float curW = cachedBounds && cachedBounds->width > 0.0f
        ? cachedBounds->width
        : DefaultControlWidth(tag);
    float curH = cachedBounds && cachedBounds->height > 0.0f
        ? cachedBounds->height
        : DefaultControlHeight(tag);
    if (const auto wAttr = session_.Dom().GetAttributeValue(selectedElementId_, "Width")) {
        (void)TryParseFloat(*wAttr, curW);
    }
    if (const auto hAttr = session_.Dom().GetAttributeValue(selectedElementId_, "Height")) {
        (void)TryParseFloat(*hAttr, curH);
    }

    ParsedThickness margin{};
    if (const auto mAttr = session_.Dom().GetAttributeValue(selectedElementId_, "Margin")) {
        margin = ParseThicknessAttr(*mAttr);
    }

    const bool hasCanvasPos =
        session_.Dom().GetAttributeValue(selectedElementId_, "Canvas.Left").has_value() ||
        session_.Dom().GetAttributeValue(selectedElementId_, "Canvas.Top").has_value();

    bool patchWidth = false;
    bool patchHeight = false;
    bool patchMargin = false;
    bool patchCanvas = false;

    float newW = curW;
    float newH = curH;
    ParsedThickness newMargin = margin;
    float newCanvasLeft = 0.0f;
    float newCanvasTop = 0.0f;
    if (hasCanvasPos) {
        if (const auto cl = session_.Dom().GetAttributeValue(selectedElementId_, "Canvas.Left")) {
            (void)TryParseFloat(*cl, newCanvasLeft);
        }
        if (const auto ct = session_.Dom().GetAttributeValue(selectedElementId_, "Canvas.Top")) {
            (void)TryParseFloat(*ct, newCanvasTop);
        }
    }

    constexpr float kMinDim = 8.0f;
    if (handleIndex < 0 || handleIndex > 7) {
        // Move element via Margin (or Canvas.Left/Canvas.Top if positioned on a Canvas)
        if (hasCanvasPos) {
            newCanvasLeft += dx;
            newCanvasTop += dy;
            patchCanvas = true;
        } else {
            newMargin.left = std::max(0.0f, margin.left + dx);
            newMargin.top = std::max(0.0f, margin.top + dy);
            patchMargin = true;
        }
    } else {
        const bool affectsLeft = (handleIndex == 0 || handleIndex == 3 || handleIndex == 5);
        const bool affectsRight = (handleIndex == 2 || handleIndex == 4 || handleIndex == 7);
        const bool affectsTop = (handleIndex == 0 || handleIndex == 1 || handleIndex == 2);
        const bool affectsBottom = (handleIndex == 5 || handleIndex == 6 || handleIndex == 7);

        if (affectsRight) {
            newW = std::max(kMinDim, curW + dx);
            patchWidth = true;
        } else if (affectsLeft) {
            newW = std::max(kMinDim, curW - dx);
            const float actualDx = curW - newW;
            patchWidth = true;
            if (hasCanvasPos) {
                newCanvasLeft += actualDx;
                patchCanvas = true;
            } else {
                newMargin.left = std::max(0.0f, margin.left + actualDx);
                patchMargin = true;
            }
        }

        if (affectsBottom) {
            newH = std::max(kMinDim, curH + dy);
            patchHeight = true;
        } else if (affectsTop) {
            newH = std::max(kMinDim, curH - dy);
            const float actualDy = curH - newH;
            patchHeight = true;
            if (hasCanvasPos) {
                newCanvasTop += actualDy;
                patchCanvas = true;
            } else {
                newMargin.top = std::max(0.0f, margin.top + actualDy);
                patchMargin = true;
            }
        }
    }

    const bool callerProvidedMergeKey = !mergeKey.empty();
    const std::string effectiveMergeKey = callerProvidedMergeKey
        ? std::move(mergeKey)
        : ("XamlDesigner.Transform." + std::to_string(++transformOpSeq_));

    if (!callerProvidedMergeKey) {
        transactionBus_.BreakCoalesceChain();
    }

    bool anyApplied = false;
    if (patchWidth) {
        anyApplied = session_.SetAttributeFromDesigner(
            selectedElementId_, "Width", FormatCompactNumber(newW), effectiveMergeKey) || anyApplied;
    }
    if (patchHeight) {
        anyApplied = session_.SetAttributeFromDesigner(
            selectedElementId_, "Height", FormatCompactNumber(newH), effectiveMergeKey) || anyApplied;
    }
    if (patchMargin) {
        anyApplied = session_.SetAttributeFromDesigner(
            selectedElementId_, "Margin", FormatThickness(newMargin), effectiveMergeKey) || anyApplied;
    }
    if (patchCanvas) {
        anyApplied = session_.SetAttributeFromDesigner(
            selectedElementId_, "Canvas.Left", FormatCompactNumber(newCanvasLeft), effectiveMergeKey) || anyApplied;
        anyApplied = session_.SetAttributeFromDesigner(
            selectedElementId_, "Canvas.Top", FormatCompactNumber(newCanvasTop), effectiveMergeKey) || anyApplied;
    }

    if (!callerProvidedMergeKey) {
        transactionBus_.BreakCoalesceChain();
    }

    // Keep cached element bounds synced for immediate subsequent interactions
    if (anyApplied) {
        for (auto& b : elementBounds_) {
            if (b.elementId != selectedElementId_) continue;
            if (patchWidth) b.width = newW;
            if (patchHeight) b.height = newH;
            if (patchMargin) {
                b.x += (newMargin.left - margin.left);
                b.y += (newMargin.top - margin.top);
            } else if (patchCanvas) {
                b.x += dx;
                b.y += dy;
            }
            break;
        }
    }

    return anyApplied;
}

const std::vector<PaletteControlTemplate>& XamlDesignerController::PaletteControlTemplates() {
    static const std::vector<PaletteControlTemplate> kTemplates = {
        {"Button", "Button", "Controls", "<Button Content=\"Button\" Width=\"120\" Height=\"32\" />"},
        {"TextBlock", "TextBlock", "Controls", "<TextBlock Text=\"TextBlock\" Foreground=\"#E5E7EB\" FontSize=\"14\" />"},
        {"StackPanel", "StackPanel", "Layout", "<StackPanel Orientation=\"Vertical\" Spacing=\"6\"></StackPanel>"},
        {"Grid", "Grid", "Layout", "<Grid></Grid>"},
        {"Slider", "Slider", "Controls", "<Slider Minimum=\"0\" Maximum=\"100\" Value=\"50\" Width=\"160\" />"},
        {"Border", "Border", "Layout", "<Border Background=\"#1E293B\" BorderBrush=\"#334155\" BorderThickness=\"1\" CornerRadius=\"4\" Padding=\"8\"></Border>"},
        {"CheckBox", "CheckBox", "Controls", "<CheckBox Content=\"CheckBox\" IsChecked=\"False\" />"},
        {"TextBox", "TextBox", "Controls", "<TextBox Text=\"\" Width=\"180\" Height=\"28\" />"},
        {"Image", "Image", "Media", "<Image Width=\"96\" Height=\"96\" Stretch=\"Uniform\" />"},
    };
    return kTemplates;
}

bool XamlDesignerController::InsertPaletteControl(
    std::int32_t parentElementId,
    std::string_view controlKind) {
    const std::string kindLow = ToLowerCopy(TrimSv(controlKind));
    for (const auto& tpl : PaletteControlTemplates()) {
        if (ToLowerCopy(tpl.kind) == kindLow) {
            return session_.InsertChildControlFromPalette(parentElementId, tpl.xamlSnippet);
        }
    }
    return false;
}

} // namespace aero_studio
