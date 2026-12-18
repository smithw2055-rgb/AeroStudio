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
#include <unordered_set>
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

struct DesignerCanvasProjection {
    // Layout coords are untransformed, absolute DIPs. Canvas coords exclude the editor's zoom/pan.
    aero::Rect layoutRect{};
    aero::Matrix4x4 layoutToCanvas{};
    aero::Rect bounds{};
    aero::Rect adornerBounds{};
    // Present only when an actual scrolling ancestor cuts this element. The
    // full layout rect/transform remain authoritative for edits and gizmos.
    std::optional<aero::Rect> scrollVisibleLayoutRect;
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
    int zOrder = 0;
    aero::VisualNodeId visualNodeId{};
    std::optional<DesignerCanvasProjection> canvas;
};

struct XamlCanvasCloneOffset {
    float x = 0.0f;
    float y = 0.0f;
};

struct PaletteControlTemplate {
    std::string kind;
    std::string displayName;
    std::string category;
    std::string xamlSnippet;
};

struct XamlAlignmentGuide {
    bool vertical = false;
    float position = 0.0f;
    float start = 0.0f;
    float end = 0.0f;
    std::string kind;
    std::string label;
};

// Blend Grid Rail Track Info (RowDefinitions / ColumnDefinitions)
struct XamlGridTrackInfo {
    bool isColumn = true;
    int index = 0;
    std::int32_t defElementId = -1;
    std::string rawSpec = "1*";
    float startPx = 0.0f;
    float lengthPx = 0.0f;
};

// Blend Margin & Alignment 4-Edge Anchor Chains
struct XamlMarginAnchorState {
    bool leftLocked = true;
    bool topLocked = true;
    bool rightLocked = false;
    bool bottomLocked = false;
    float distLeft = 0.0f;
    float distTop = 0.0f;
    float distRight = 0.0f;
    float distBottom = 0.0f;
    float refX = 0.0f;
    float refY = 0.0f;
    float refW = 0.0f;
    float refH = 0.0f;
};

struct XamlArtboardDesignSize {
    float width = 800.0f;
    float height = 450.0f;
    bool hasExplicitSize = false;
    bool isResourceDictionary = false;
};

struct XamlElementTransform2D {
    float translateX = 0.0f;
    float translateY = 0.0f;
    float scaleX = 1.0f;
    float scaleY = 1.0f;
    float skewX = 0.0f;
    float skewY = 0.0f;
    float angleDeg = 0.0f;
    float pivotX = 0.5f;
    float pivotY = 0.5f;
};

struct XamlFlowInsertSlot {
    std::int32_t parentId = -1;
    int domInsertIndex = 0;
    int visualSlotIndex = 0;
    bool horizontal = false;
    float indicatorPos = 0.0f;
    float indicatorStart = 0.0f;
    float indicatorEnd = 0.0f;
};

enum class XamlAlignMode : std::uint8_t {
    Left = 0,
    CenterH = 1,
    Right = 2,
    Top = 3,
    CenterV = 4,
    Bottom = 5,
};

enum class SingleChildConflictMode : std::uint8_t {
    AutoWrapInGrid = 0,
    ReplaceExisting = 1,
    Reject = 2,
};

// 8x8 Property Peg Value Provenance
enum class XamlValueSourceKind : std::uint8_t {
    DefaultInherited = 0, // Hollow grey
    LocalValue = 1,       // Solid white
    ResourceRef = 2,      // Solid green ({StaticResource}/{DynamicResource})
    DataBinding = 3,      // Solid gold ({Binding})
    TemplateBinding = 4,  // Solid cyan ({TemplateBinding})
    AnimatedOrVsm = 5,    // Solid purple/red (VSM / Storyboard)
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

    // Bidirectional single & multi-selection + Key Object
    std::int32_t SyncSelectionFromCodeCursor(std::int32_t line1Based, std::int32_t col1Based) noexcept;
    void SelectElement(std::int32_t elementId) noexcept;
    void ToggleSelectElement(std::int32_t elementId) noexcept;
    void PromoteKeyObject(std::int32_t elementId) noexcept;
    std::size_t SelectElementsInRect(
        float x0,
        float y0,
        float x1,
        float y1,
        bool additive = false);
    [[nodiscard]] std::int32_t SelectedElementId() const noexcept { return selectedElementId_; }
    [[nodiscard]] const std::vector<std::int32_t>& SelectedElementIds() const noexcept { return selectedElementIds_; }
    [[nodiscard]] std::int32_t KeyObjectElementId() const noexcept { return keyObjectElementId_; }
    [[nodiscard]] bool IsElementSelected(std::int32_t elementId) const noexcept;

    // Live Visual Canvas Layout Synchronization
    [[nodiscard]] static bool IsNonVisualXamlTag(std::string_view tag) noexcept;
    [[nodiscard]] bool IsElementEffectivelyVisible(std::int32_t elementId) const noexcept;
    [[nodiscard]] bool IsElementHitTestableInDom(std::int32_t elementId) const noexcept;
    [[nodiscard]] bool CanFreelyMoveElement(std::int32_t elementId) const noexcept;
    [[nodiscard]] std::string GetParentContainerTag(std::int32_t elementId) const;
    std::size_t SyncVisualBoundsFromAppHost(
        const aero::AeroAppHost& host,
        aero::VisualNodeId previewRootNode = {},
        aero::VisualNodeId originNode = {});

    // Deterministic attribute-driven fallback layout when no live host visual tree is mounted
    std::size_t ComputeFallbackVisualBounds(float canvasWidth = 800.0f, float canvasHeight = 600.0f);

    [[nodiscard]] const std::vector<DesignerElementBounds>& ElementBounds() const noexcept {
        return elementBounds_;
    }
    [[nodiscard]] const DesignerElementBounds* FindElementBounds(std::int32_t elementId) const noexcept;

    // Hit-testing & Selection Adorner (directLeafOnly = A tool leaf piercing)
    [[nodiscard]] bool HitTestCanvasPoint(
        float localX,
        float localY,
        std::int32_t& outElementId,
        SelectionAdornerRect* outAdorner = nullptr,
        bool directLeafOnly = false) const;
    [[nodiscard]] std::optional<SelectionAdornerRect> GetSelectionAdorner() const;
    [[nodiscard]] int HitTestAdornerHandle(float localX, float localY) const noexcept;

    // Design Size & ResourceDictionary Detection
    [[nodiscard]] bool IsResourceDictionaryRoot() const noexcept;
    [[nodiscard]] XamlArtboardDesignSize ResolveArtboardDesignSize(
        float fallbackW = 800.0f,
        float fallbackH = 450.0f) const noexcept;
    bool SetArtboardDesignSize(
        float width,
        float height,
        std::string mergeKey = {});
    static void EnsureDesignTimeNamespacesInDom(aero::XamlDomDocument& dom);

    // Template Scope Isolation
    bool EnterIsolationScope(std::int32_t elemId) noexcept;
    void ExitIsolationScope() noexcept;
    [[nodiscard]] std::int32_t IsolatedScopeElementId() const noexcept { return isolatedScopeElementId_; }
    [[nodiscard]] std::string IsolatedScopeTitle() const;

    // Surgical Undoable Resize / Move (handleIndex: -1 = Move, 0..7 = Resize handle)
    bool ResizeOrMoveSelectedElement(
        float dx,
        float dy,
        int handleIndex = -1,
        std::string mergeKey = {},
        bool snapToGuides = false,
        float canvasWidth = 800.0f,
        float canvasHeight = 600.0f,
        bool altMoveCell = false);

    // Container-Aware Flow Slot Feedback & Sibling Reorder (StackPanel / WrapPanel)
    [[nodiscard]] std::optional<XamlFlowInsertSlot> ComputeFlowInsertSlot(
        std::int32_t parentId,
        float localX,
        float localY,
        std::int32_t movingElementId = -1) const;
    bool ReorderElementToIndex(
        std::int32_t elementId,
        int targetChildIndex,
        std::string mergeKey = {});

    // Alignment / Snap Guides (Edges, Centers, Text Baselines & Equal Spacing)
    void ComputeAlignmentGuides(
        std::int32_t elementId,
        float x,
        float y,
        float w,
        float h,
        float canvasW = 800.0f,
        float canvasH = 600.0f,
        float threshold = 6.0f,
        float* outSnappedX = nullptr,
        float* outSnappedY = nullptr,
        bool checkLeft = true,
        bool checkRight = true,
        bool checkTop = true,
        bool checkBottom = true);
    [[nodiscard]] const std::vector<XamlAlignmentGuide>& ActiveAlignmentGuides() const noexcept {
        return activeGuides_;
    }
    void ClearAlignmentGuides() noexcept { activeGuides_.clear(); }

    // Blend Grid Track Rails (Inspect, Split & 1* / px / Auto Cycling)
    [[nodiscard]] std::int32_t FindActiveGridContainerId(float canvasW = 800.0f, float canvasH = 600.0f) const noexcept;
    [[nodiscard]] std::vector<XamlGridTrackInfo> InspectGridTracks(
        std::int32_t gridElementId,
        float canvasW = 800.0f,
        float canvasH = 600.0f) const;
    bool SplitGridTrackAt(
        std::int32_t gridElementId,
        bool isColumn,
        float localOffsetPx,
        float canvasW = 800.0f,
        float canvasH = 600.0f);
    bool CycleGridTrackMode(
        std::int32_t gridElementId,
        bool isColumn,
        int trackIndex,
        float canvasW = 800.0f,
        float canvasH = 600.0f);
    bool ResizeGridTrack(
        std::int32_t gridElementId,
        bool isColumn,
        int trackIndex,
        float newLengthPx,
        float canvasW = 800.0f,
        float canvasH = 600.0f,
        std::string mergeKey = {});
    bool SetGridTrackSpec(
        std::int32_t gridElementId,
        bool isColumn,
        int trackIndex,
        std::string_view rawSpec,
        float canvasW = 800.0f,
        float canvasH = 600.0f);
    bool AppendGridTrack(
        std::int32_t gridElementId,
        bool isColumn,
        std::string_view rawSpec = "1*");
    bool DeleteGridTrack(
        std::int32_t gridElementId,
        bool isColumn,
        int trackIndex);
    bool MoveElementToGridCell(
        std::int32_t elemId,
        float localX,
        float localY,
        float canvasW = 800.0f,
        float canvasH = 600.0f,
        std::string mergeKey = {});

    // 2D Rotate, Full RenderTransform & Pivot (RenderTransformOrigin)
    bool SetElementRotationAndPivot(
        std::int32_t elemId,
        float angleDeg,
        float pivotNormX = 0.5f,
        float pivotNormY = 0.5f,
        std::string mergeKey = {});
    bool GetElementRotationAndPivot(
        std::int32_t elemId,
        float& outAngleDeg,
        float& outPivotNormX,
        float& outPivotNormY) const noexcept;
    bool GetElementTransform2D(
        std::int32_t elemId,
        XamlElementTransform2D& outTransform) const noexcept;
    bool SetElementTransform2D(
        std::int32_t elemId,
        const XamlElementTransform2D& transform,
        std::string mergeKey = {});

    // Eyedropper Brush Sampling
    [[nodiscard]] std::optional<std::string> PickElementBrushAtPoint(
        float localX,
        float localY) const;

    // Hierarchy drop slots are indices in the destination before removal.
    bool ReparentOrReorderElement(
        std::int32_t elemId,
        std::int32_t newParentId,
        int insertIndex = -1,
        float canvasW = 800.0f,
        float canvasH = 600.0f,
        std::string* outError = nullptr);
    bool RenameElementXName(
        std::int32_t elemId,
        std::string_view newName);

    // Blend Margin & Alignment Anchor Chains (0=Left, 1=Top, 2=Right, 3=Bottom)
    [[nodiscard]] std::optional<XamlMarginAnchorState> GetMarginAnchorState(
        std::int32_t elementId,
        float canvasW = 800.0f,
        float canvasH = 600.0f) const;
    bool ToggleMarginAnchorChain(
        std::int32_t elementId,
        int edgeIndex,
        float canvasW = 800.0f,
        float canvasH = 600.0f);

    // Dual-Mode Semantic Alignment (Single vs. Multi-Select Key Object) & Equal Distribution
    bool AlignSelectedElements(
        XamlAlignMode mode,
        float canvasW = 800.0f,
        float canvasH = 600.0f,
        std::string* outHint = nullptr);
    bool DistributeSelectedElements(
        bool horizontal,
        std::string* outHint = nullptr);

    // Control Palette, Container-Aware Drop/Draw Insertion & Zero-Jump Ctrl+G Wrap
    [[nodiscard]] static const std::vector<PaletteControlTemplate>& PaletteControlTemplates();
    bool InsertPaletteControl(std::int32_t parentElementId, std::string_view controlKind);
    bool InsertPaletteControlAt(
        float localX,
        float localY,
        std::string_view controlKind,
        std::int32_t explicitParentId = -1);
    bool InsertPaletteControlRect(
        float localX,
        float localY,
        float drawW,
        float drawH,
        std::string_view controlKind,
        std::int32_t explicitParentId = -1,
        SingleChildConflictMode conflictMode = SingleChildConflictMode::AutoWrapInGrid,
        float canvasW = 800.0f,
        float canvasH = 600.0f,
        bool lineRising = false,
        std::string_view authoredSnippet = {});
    bool WrapSelectedInContainer(
        std::string_view wrapperTag = "Grid",
        float canvasW = 800.0f,
        float canvasH = 600.0f);
    bool UnwrapSelectedContainer();
    bool DuplicateSelectedElement(std::optional<XamlCanvasCloneOffset> canvasOffset = std::nullopt);
    bool DeleteSelectedElements();
    bool ReorderSelectedElement(int siblingDelta);

    // Snap Grid & Design-Time Element Hidden / Lock (d:IsHidden / d:IsLocked)
    void SetSnapGridStep(float stepPx) noexcept { snapGridStep_ = stepPx >= 0.0f ? stepPx : 0.0f; }
    [[nodiscard]] float SnapGridStep() const noexcept { return snapGridStep_; }
    [[nodiscard]] bool IsElementDesignHidden(std::int32_t elementId) const noexcept;
    bool ToggleElementDesignHidden(std::int32_t elementId);
    [[nodiscard]] bool IsElementLocked(std::int32_t elementId) const noexcept;
    void SetElementLocked(std::int32_t elementId, bool locked);
    bool ToggleElementLocked(std::int32_t elementId);
    bool ToggleElementDesignLocked(std::int32_t elementId);

    // 8x8 Property Peg Value Provenance
    [[nodiscard]] XamlValueSourceKind ClassifyPropertySource(
        std::int32_t elementId,
        std::string_view attrName) const noexcept;

    [[nodiscard]] static SelectionAdornerRect BuildAdornerForBounds(
        const DesignerElementBounds& bounds,
        float handleSize = 8.0f);

private:
    [[nodiscard]] int ComputeElementDepth(std::int32_t elementId) const noexcept;

    EditorTransactionBus& transactionBus_;
    XamlSplitDesignerSession session_;
    std::int32_t selectedElementId_ = -1;
    std::vector<std::int32_t> selectedElementIds_;
    std::int32_t keyObjectElementId_ = -1;
    std::int32_t isolatedScopeElementId_ = -1;
    float snapGridStep_ = 1.0f;
    std::vector<DesignerElementBounds> elementBounds_;
    std::vector<XamlAlignmentGuide> activeGuides_;
    std::uint64_t transformOpSeq_ = 0u;
};

} // namespace aero_studio
