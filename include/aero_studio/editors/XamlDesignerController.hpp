#pragma once

#include "aero/app/AeroAppHost.hpp"
#include "aero/compiler/XamlDom.hpp"
#include "aero/visual/VisualTree.hpp"
#include "aero_studio/core/EditorTransactionBus.hpp"
#include "aero_studio/lang/LanguageWorkbenchBridge.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace aero_studio {

// 8-point selection adorner resize handles:
// 0=TopLeft, 1=TopCenter, 2=TopRight, 3=MidLeft, 4=MidRight, 5=BottomLeft, 6=BottomCenter, 7=BottomRight
struct DesignerHandleRect {
    int handleIndex = 0;
    float x = 0.0f;
    float y = 0.0f;
    float w = 8.0f;
    float h = 8.0f;
};

struct SelectionAdornerRect {
    std::int32_t elementId = -1;
    std::string tagName;
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;
    std::array<DesignerHandleRect, 8> handles{};
};

struct DesignerElementBounds {
    std::int32_t elementId = -1;
    std::string tagName;
    std::string xName;
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    int depth = 0;
    aero::VisualNodeId visualNodeId{};
};

struct PaletteControlTemplate {
    std::string kind;
    std::string displayName;
    std::string category;
    std::string xamlSnippet;
};

class XamlDesignerController {
public:
    explicit XamlDesignerController(EditorTransactionBus& transactionBus);

    // XAML document lifecycle (delegating to XamlSplitDesignerSession)
    bool LoadSource(std::string xamlText, std::string* outError = nullptr);
    [[nodiscard]] const std::string& SourceText() const noexcept { return session_.SourceText(); }
    [[nodiscard]] const aero::XamlDomDocument& Dom() const noexcept { return session_.Dom(); }
    [[nodiscard]] XamlSplitDesignerSession& Session() noexcept { return session_; }
    [[nodiscard]] const XamlSplitDesignerSession& Session() const noexcept { return session_; }

    // Bidirectional selection
    std::int32_t SyncSelectionFromCodeCursor(std::int32_t line1Based, std::int32_t col1Based) noexcept;
    void SelectElement(std::int32_t elementId) noexcept { selectedElementId_ = elementId; }
    [[nodiscard]] std::int32_t SelectedElementId() const noexcept { return selectedElementId_; }

    // Live Visual Canvas Layout Synchronization
    std::size_t SyncVisualBoundsFromAppHost(
        const aero::AeroAppHost& host,
        aero::VisualNodeId previewRootNode = {});

    // Deterministic attribute-driven fallback layout when no live host visual tree is mounted
    std::size_t ComputeFallbackVisualBounds(float canvasWidth = 800.0f, float canvasHeight = 600.0f);

    [[nodiscard]] const std::vector<DesignerElementBounds>& ElementBounds() const noexcept {
        return elementBounds_;
    }
    [[nodiscard]] const DesignerElementBounds* FindElementBounds(std::int32_t elementId) const noexcept;

    // Hit-testing & Selection Adorner
    [[nodiscard]] bool HitTestCanvasPoint(
        float localX,
        float localY,
        std::int32_t& outElementId,
        SelectionAdornerRect* outAdorner = nullptr) const;
    [[nodiscard]] std::optional<SelectionAdornerRect> GetSelectionAdorner() const;
    [[nodiscard]] int HitTestAdornerHandle(float localX, float localY) const noexcept;

    // Surgical Undoable Resize / Move (handleIndex: -1 = Move, 0..7 = Resize handle)
    bool ResizeOrMoveSelectedElement(
        float dx,
        float dy,
        int handleIndex = -1,
        std::string mergeKey = {});

    // Control Palette
    [[nodiscard]] static const std::vector<PaletteControlTemplate>& PaletteControlTemplates();
    bool InsertPaletteControl(std::int32_t parentElementId, std::string_view controlKind);

    [[nodiscard]] static SelectionAdornerRect BuildAdornerForBounds(
        const DesignerElementBounds& bounds,
        float handleSize = 8.0f);

private:
    [[nodiscard]] int ComputeElementDepth(std::int32_t elementId) const noexcept;

    EditorTransactionBus& transactionBus_;
    XamlSplitDesignerSession session_;
    std::int32_t selectedElementId_ = -1;
    std::vector<DesignerElementBounds> elementBounds_;
    std::uint64_t transformOpSeq_ = 0u;
};

} // namespace aero_studio
