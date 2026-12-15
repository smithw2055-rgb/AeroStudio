#pragma once

#include "aero/app/AeroAppHost.hpp"

#include <cstdint>
#include <unordered_map>

namespace aero_studio {

enum class StudioCursorShape : std::uint8_t {
    Arrow = 0,            // IDC_ARROW    - 默认 / 空白 / 静态文本 / 空闲视口
    ResizeHorizontal = 1, // IDC_SIZEWE   - 左右分割条 (Splitter) / NumericScrubber 横向拖拽
    ResizeVertical = 2,   // IDC_SIZENS   - 上下分割条 (Splitter)
    ResizeNwSe = 3,       // IDC_SIZENWSE - 左上-右下对角缩放
    ResizeNeSw = 4,       // IDC_SIZENESW - 右上-左下对角缩放
    IBeam = 5,            // IDC_IBEAM    - CodeEditorView / TextBox / PasswordBox 文本输入
    Hand = 6,             // IDC_HAND     - Button / ComboBox / CheckBox / Slider / Tab / 悬停 Gizmo 轴
    Move = 7,             // IDC_SIZEALL  - 视口相机旋转/平移 / Gizmo 拖拽 / 节点图画布拖拽
    Crosshair = 8,        // IDC_CROSS    - 精准拾取 / 绘制模式
    Wait = 9,             // IDC_WAIT     - 耗时阻塞任务 (如 AOT Cook 导出)
    NotAllowed = 10,      // IDC_NO       - 禁用状态交互控件
    PathAnchor = 11,
    PathSegment = 12,
};

[[nodiscard]] const char* CursorShapeName(StudioCursorShape shape) noexcept;

struct CursorResolveContext {
    bool isCameraDragging = false;
    bool isGizmoDragging = false;
    bool hasHoveredGizmoAxis = false;
    bool isBusy = false;
};

class StudioCursorManager {
public:
    StudioCursorManager() = default;
    ~StudioCursorManager() noexcept;
    StudioCursorManager(const StudioCursorManager&) = delete;
    StudioCursorManager& operator=(const StudioCursorManager&) = delete;

    void RebuildTypeMap(const aero::AeroAppHost& host);
    [[nodiscard]] StudioCursorShape ResolveCursor(
        const aero::AeroAppHost& host,
        const CursorResolveContext& ctx = {}) const noexcept;

    bool AttachToWindowHandle(void* nativeHwnd) noexcept;
    bool AttachToWindowHost(const aero::NativeWindowHost& windowHost) noexcept;
    bool AttachToCurrentWglWindow() noexcept;
    void Detach() noexcept;

    [[nodiscard]] static StudioCursorShape FromAeroCursorKind(aero::CursorKind kind) noexcept;

    void ApplyCursor(StudioCursorShape shape) noexcept;
    [[nodiscard]] StudioCursorShape LastAppliedCursor() const noexcept { return lastApplied_; }
    [[nodiscard]] void* AttachedWindowHandle() const noexcept { return attachedHwnd_; }

private:
    enum class ControlKind : std::uint8_t {
        Other = 0,
        Thumb,
        DockSplitNode,
        DockTabGroup,
        Grid,
        CodeEditorView,
        TextBox,
        PasswordBox,
        NumericScrubber,
        Slider,
        Button,
        CheckBox,
        RadioButton,
        ComboBox,
        ComboBoxItem,
        TabItem,
        ViewportSurface,
        NodeGraphCanvas,
    };

    std::unordered_map<std::uint64_t, ControlKind> typeMap_;
    void* attachedHwnd_ = nullptr;
    StudioCursorShape lastApplied_ = StudioCursorShape::Arrow;
};

} // namespace aero_studio
