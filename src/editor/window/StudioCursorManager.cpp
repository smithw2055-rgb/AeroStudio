#include "aero_studio/window/StudioCursorManager.hpp"

#include <algorithm>
#include <array>
#include <mutex>
#include <string_view>
#include <unordered_map>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace aero_studio {

namespace {

#ifdef _WIN32
struct CursorWindowHookEntry {
    WNDPROC originalProc = nullptr;
    HCURSOR activeCursor = nullptr;
};

std::mutex gCursorHookMutex;
std::unordered_map<HWND, CursorWindowHookEntry> gCursorHooks;

[[nodiscard]] LPCSTR Win32CursorResourceFor(StudioCursorShape shape) noexcept {
    switch (shape) {
        case StudioCursorShape::Arrow:            return IDC_ARROW;
        case StudioCursorShape::ResizeHorizontal: return IDC_SIZEWE;
        case StudioCursorShape::ResizeVertical:   return IDC_SIZENS;
        case StudioCursorShape::ResizeNwSe:       return IDC_SIZENWSE;
        case StudioCursorShape::ResizeNeSw:       return IDC_SIZENESW;
        case StudioCursorShape::IBeam:            return IDC_IBEAM;
        case StudioCursorShape::Hand:             return IDC_HAND;
        case StudioCursorShape::Move:             return IDC_SIZEALL;
        case StudioCursorShape::Crosshair:        return IDC_CROSS;
        case StudioCursorShape::Wait:             return IDC_WAIT;
        case StudioCursorShape::NotAllowed:       return IDC_NO;
        case StudioCursorShape::PathAnchor:
        case StudioCursorShape::PathSegment:      return IDC_ARROW;
    }
    return IDC_ARROW;
}

// Direct-selection pointer with a square anchor or a curved-path badge.
[[nodiscard]] HCURSOR CreatePathEditCursor(bool anchor) noexcept {
    constexpr std::string_view pointer[] = {
        "#",
        "##",
        "#.#",
        "#..#",
        "#...#",
        "#....#",
        "#.....#",
        "#......#",
        "#.......#",
        "#.....####",
        "#..#..#",
        "#.# #..#",
        "##  #..#",
        "#    #..#",
        "     ####",
    };
    constexpr std::string_view square[] = {
        "######",
        "#....#",
        "#....#",
        "#....#",
        "#....#",
        "######",
    };
    constexpr std::string_view curve[] = {
        "    #####",
        "  ###...#",
        " ##...###",
        "##..###",
        "#..##",
        "#.##",
        "###",
    };
    const int width = std::clamp(GetSystemMetrics(SM_CXCURSOR), 16, 128);
    const int height = std::clamp(GetSystemMetrics(SM_CYCURSOR), 16, 128);
    // Monochrome Win32 cursor masks: transparent, black outline, white fill.
    const int stride = ((width + 15) / 16) * 2;
    std::array<BYTE, 16 * 128> andMask;
    std::array<BYTE, 16 * 128> xorMask{};
    andMask.fill(0xff);
    const auto pixel = [&](int x, int y) {
        const int px = x * 32 / width - 1;
        const int py = y * 32 / height - 1;
        const auto get = [](const auto& icon, int ix, int iy) {
            if (iy < 0 || iy >= static_cast<int>(std::size(icon)) || ix < 0 ||
                ix >= static_cast<int>(icon[iy].size())) return ' ';
            return icon[iy][ix];
        };
        const char p = get(pointer, px, py);
        if (p != ' ') return p;
        return anchor ? get(square, px - 10, py - 10) : get(curve, px - 10, py - 10);
    };
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const char color = pixel(x, y);
            if (color == ' ') continue;
            const auto i = static_cast<std::size_t>(y * stride + x / 8);
            const auto bit = static_cast<BYTE>(0x80u >> (x % 8));
            andMask[i] &= static_cast<BYTE>(~bit);
            if (color == '.') xorMask[i] |= bit;
        }
    }
    return CreateCursor(GetModuleHandleW(nullptr), (width + 31) / 32, (height + 31) / 32,
                        width, height, andMask.data(), xorMask.data());
}

[[nodiscard]] HCURSOR LoadCursorCached(StudioCursorShape shape) noexcept {
    if (shape == StudioCursorShape::PathAnchor) {
        static const HCURSOR cursor = CreatePathEditCursor(true);
        if (cursor) return cursor;
    }
    if (shape == StudioCursorShape::PathSegment) {
        static const HCURSOR cursor = CreatePathEditCursor(false);
        if (cursor) return cursor;
    }
    const std::size_t idx = static_cast<std::size_t>(shape);
    static HCURSOR sCache[11] = {};
    if (idx < std::size(sCache)) {
        if (!sCache[idx]) {
            sCache[idx] = LoadCursorA(nullptr, Win32CursorResourceFor(shape));
        }
        return sCache[idx];
    }
    return LoadCursorA(nullptr, IDC_ARROW);
}

LRESULT CALLBACK StudioCursorSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) noexcept {
    WNDPROC origProc = nullptr;
    HCURSOR activeCursor = nullptr;
    {
        std::lock_guard<std::mutex> lock(gCursorHookMutex);
        const auto it = gCursorHooks.find(hwnd);
        if (it != gCursorHooks.end()) {
            origProc = it->second.originalProc;
            activeCursor = it->second.activeCursor;
        }
    }

    if (msg == WM_SETCURSOR && LOWORD(lParam) == HTCLIENT && activeCursor != nullptr) {
        ::SetCursor(activeCursor);
        return TRUE;
    }

    if (msg == WM_NCDESTROY) {
        {
            std::lock_guard<std::mutex> lock(gCursorHookMutex);
            const auto it = gCursorHooks.find(hwnd);
            if (it != gCursorHooks.end()) {
                origProc = it->second.originalProc;
                if (origProc && reinterpret_cast<WNDPROC>(GetWindowLongPtrW(hwnd, GWLP_WNDPROC)) == StudioCursorSubclassProc) {
                    SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(origProc));
                }
                gCursorHooks.erase(it);
            }
        }
        return origProc ? CallWindowProcW(origProc, hwnd, msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    return origProc ? CallWindowProcW(origProc, hwnd, msg, wParam, lParam) : DefWindowProcW(hwnd, msg, wParam, lParam);
}
#endif

} // namespace

const char* CursorShapeName(StudioCursorShape shape) noexcept {
    switch (shape) {
        case StudioCursorShape::Arrow:            return "Arrow";
        case StudioCursorShape::ResizeHorizontal: return "ResizeHorizontal";
        case StudioCursorShape::ResizeVertical:   return "ResizeVertical";
        case StudioCursorShape::ResizeNwSe:       return "ResizeNwSe";
        case StudioCursorShape::ResizeNeSw:       return "ResizeNeSw";
        case StudioCursorShape::IBeam:            return "IBeam";
        case StudioCursorShape::Hand:             return "Hand";
        case StudioCursorShape::Move:             return "Move";
        case StudioCursorShape::Crosshair:        return "Crosshair";
        case StudioCursorShape::Wait:             return "Wait";
        case StudioCursorShape::NotAllowed:       return "NotAllowed";
        case StudioCursorShape::PathAnchor:       return "PathAnchor";
        case StudioCursorShape::PathSegment:      return "PathSegment";
    }
    return "Arrow";
}

StudioCursorShape StudioCursorManager::FromAeroCursorKind(aero::CursorKind kind) noexcept {
    switch (kind) {
        case aero::CursorKind::Arrow:     return StudioCursorShape::Arrow;
        case aero::CursorKind::IBeam:     return StudioCursorShape::IBeam;
        case aero::CursorKind::Hand:      return StudioCursorShape::Hand;
        case aero::CursorKind::Crosshair: return StudioCursorShape::Crosshair;
        case aero::CursorKind::Wait:      return StudioCursorShape::Wait;
        case aero::CursorKind::SizeNS:    return StudioCursorShape::ResizeVertical;
        case aero::CursorKind::SizeWE:    return StudioCursorShape::ResizeHorizontal;
        case aero::CursorKind::SizeNWSE:  return StudioCursorShape::ResizeNwSe;
        case aero::CursorKind::SizeNESW:  return StudioCursorShape::ResizeNeSw;
        case aero::CursorKind::SizeAll:   return StudioCursorShape::Move;
        case aero::CursorKind::No:        return StudioCursorShape::NotAllowed;
    }
    return StudioCursorShape::Arrow;
}

StudioCursorManager::~StudioCursorManager() noexcept {
    Detach();
}

void StudioCursorManager::RebuildTypeMap(const aero::AeroAppHost& host) {
    typeMap_.clear();
    const auto program = host.Program();
    if (!program) return;

    for (const auto& mod : program->modules()) {
        for (const auto& t : mod.types) {
            const std::string_view n = t.name;
            ControlKind k = ControlKind::Other;
            if (n == "Thumb") k = ControlKind::Thumb;
            else if (n == "DockSplitNode") k = ControlKind::DockSplitNode;
            else if (n == "DockTabGroup") k = ControlKind::DockTabGroup;
            else if (n == "Grid") k = ControlKind::Grid;
            else if (n == "CodeEditorView") k = ControlKind::CodeEditorView;
            else if (n == "TextBox") k = ControlKind::TextBox;
            else if (n == "PasswordBox") k = ControlKind::PasswordBox;
            else if (n == "NumericScrubber") k = ControlKind::NumericScrubber;
            else if (n == "Slider") k = ControlKind::Slider;
            else if (n == "Button" || n == "ToggleButton" || n == "RepeatButton") k = ControlKind::Button;
            else if (n == "CheckBox") k = ControlKind::CheckBox;
            else if (n == "RadioButton") k = ControlKind::RadioButton;
            else if (n == "ComboBox") k = ControlKind::ComboBox;
            else if (n == "ComboBoxItem") k = ControlKind::ComboBoxItem;
            else if (n == "TabItem") k = ControlKind::TabItem;
            else if (n == "ViewportSurface") k = ControlKind::ViewportSurface;
            else if (n == "NodeGraphCanvas") k = ControlKind::NodeGraphCanvas;

            if (k != ControlKind::Other) {
                typeMap_[static_cast<std::uint64_t>(t.id)] = k;
            }
        }
    }
}

StudioCursorShape StudioCursorManager::ResolveCursor(
    const aero::AeroAppHost& host,
    const CursorResolveContext& ctx) const noexcept {
    if (ctx.isBusy) {
        return StudioCursorShape::Wait;
    }

    const aero::VisualInputRouter& input = host.InputRouter();
    const aero::VisualNodeId captured = input.CapturedNode();
    const aero::VisualNodeId hovered = input.HoveredNode();
    const aero::VisualNodeId activeId = captured.IsValid() ? captured : hovered;
    if (!activeId.IsValid()) {
        return StudioCursorShape::Arrow;
    }

    const aero::VisualWorld& world = host.World();
    const auto& heap = host.Domains().uiHeap();

    bool foundThumb = false;
    aero::Rect thumbRect{};
    bool thumbEnabled = true;

    bool foundSplitNode = false;
    bool foundSlider = false;
    bool sliderEnabled = true;
    bool foundScrubber = false;
    bool scrubberEnabled = true;
    bool foundTextEdit = false;
    bool textEditEnabled = true;
    bool foundClickable = false;
    bool clickableEnabled = true;
    bool foundViewport = false;
    bool foundNodeGraph = false;
    bool inDockTabHeader = false;

    bool foundExplicitCursor = false;
    StudioCursorShape explicitCursor = StudioCursorShape::Arrow;
    std::int32_t lastRowBeforeGrid = -1;
    aero::VisualNodeId prevId{};
    aero::VisualNodeId curId = activeId;

    for (int depth = 0; depth < 32 && curId.IsValid(); ++depth) {
        const aero::VisualNode* node = world.GetNode(curId);
        if (!node || !node->alive) break;

        if (!foundExplicitCursor && node->layout.hasExplicitCursor) {
            foundExplicitCursor = true;
            explicitCursor = node->layout.isEnabled
                ? FromAeroCursorKind(node->cursor)
                : StudioCursorShape::NotAllowed;
        }

        ControlKind kind = ControlKind::Other;
        if (node->scriptOwner.valid()) {
            if (const auto tid = heap.objectTypeId(node->scriptOwner)) {
                const auto it = typeMap_.find(static_cast<std::uint64_t>(*tid));
                if (it != typeMap_.end()) {
                    kind = it->second;
                }
            }
        }

        if (kind == ControlKind::Grid && prevId.IsValid()) {
            if (const aero::VisualNode* prevNode = world.GetNode(prevId)) {
                lastRowBeforeGrid = prevNode->layout.gridRow;
            }
        } else if (kind == ControlKind::DockTabGroup && lastRowBeforeGrid == 0) {
            inDockTabHeader = true;
        } else if (kind == ControlKind::Thumb && !foundThumb) {
            foundThumb = true;
            thumbRect = node->layout.layoutRect;
            thumbEnabled = node->layout.isEnabled;
        } else if (kind == ControlKind::DockSplitNode) {
            foundSplitNode = true;
        } else if (kind == ControlKind::Slider) {
            foundSlider = true;
            sliderEnabled = node->layout.isEnabled;
        } else if (kind == ControlKind::NumericScrubber) {
            foundScrubber = true;
            scrubberEnabled = node->layout.isEnabled;
        } else if (kind == ControlKind::CodeEditorView ||
                   kind == ControlKind::TextBox ||
                   kind == ControlKind::PasswordBox) {
            foundTextEdit = true;
            textEditEnabled = node->layout.isEnabled;
        } else if (kind == ControlKind::Button ||
                   kind == ControlKind::CheckBox ||
                   kind == ControlKind::RadioButton ||
                   kind == ControlKind::ComboBox ||
                   kind == ControlKind::ComboBoxItem ||
                   kind == ControlKind::TabItem) {
            foundClickable = true;
            clickableEnabled = node->layout.isEnabled;
        } else if (kind == ControlKind::ViewportSurface) {
            foundViewport = true;
        } else if (kind == ControlKind::NodeGraphCanvas) {
            foundNodeGraph = true;
        }

        prevId = curId;
        curId = node->parent;
    }

    if (foundTextEdit) {
        return textEditEnabled ? StudioCursorShape::IBeam : StudioCursorShape::NotAllowed;
    }
    if (foundThumb && foundSplitNode) {
        if (!thumbEnabled) return StudioCursorShape::NotAllowed;
        return (thumbRect.height >= thumbRect.width)
            ? StudioCursorShape::ResizeHorizontal
            : StudioCursorShape::ResizeVertical;
    }
    if (foundThumb && foundSlider) {
        return sliderEnabled ? StudioCursorShape::Hand : StudioCursorShape::NotAllowed;
    }
    if (foundScrubber) {
        return scrubberEnabled ? StudioCursorShape::ResizeHorizontal : StudioCursorShape::NotAllowed;
    }
    if (foundSlider) {
        return sliderEnabled ? StudioCursorShape::Hand : StudioCursorShape::NotAllowed;
    }
    if (foundViewport) {
        if (ctx.isCameraDragging || ctx.isGizmoDragging) {
            return StudioCursorShape::Move;
        }
        if (ctx.hasHoveredGizmoAxis) {
            return StudioCursorShape::Hand;
        }
        return StudioCursorShape::Arrow;
    }
    if (foundNodeGraph) {
        return captured.IsValid() ? StudioCursorShape::Move : StudioCursorShape::Arrow;
    }
    if (foundClickable) {
        return clickableEnabled ? StudioCursorShape::Hand : StudioCursorShape::NotAllowed;
    }
    if (inDockTabHeader) {
        return StudioCursorShape::Hand;
    }
    if (foundExplicitCursor) {
        return explicitCursor;
    }
    return StudioCursorShape::Arrow;
}

bool StudioCursorManager::AttachToWindowHandle(void* nativeHwnd) noexcept {
#ifdef _WIN32
    HWND hwnd = static_cast<HWND>(nativeHwnd);
    if (!hwnd || !IsWindow(hwnd)) return false;
    if (attachedHwnd_ == nativeHwnd) return true;
    Detach();

    std::lock_guard<std::mutex> lock(gCursorHookMutex);
    CursorWindowHookEntry entry{};
    entry.activeCursor = LoadCursorCached(lastApplied_);
    const auto curProc = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(hwnd, GWLP_WNDPROC));
    if (curProc != StudioCursorSubclassProc) {
        entry.originalProc = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(StudioCursorSubclassProc)));
    } else {
        const auto existing = gCursorHooks.find(hwnd);
        if (existing != gCursorHooks.end()) {
            entry.originalProc = existing->second.originalProc;
        }
    }
    gCursorHooks[hwnd] = entry;
    attachedHwnd_ = nativeHwnd;
    return true;
#else
    (void)nativeHwnd;
    return false;
#endif
}

bool StudioCursorManager::AttachToWindowHost(const aero::NativeWindowHost& windowHost) noexcept {
    if (const aero::IDisplaySurface* surface = windowHost.DisplaySurface()) {
        const aero::NativeSurfaceHandle nh = surface->NativeHandle();
        if (nh.kind == aero::DisplaySurfaceKind::Win32 && nh.windowHandle != nullptr) {
            return AttachToWindowHandle(nh.windowHandle);
        }
    }
    return AttachToCurrentWglWindow();
}

bool StudioCursorManager::AttachToCurrentWglWindow() noexcept {
#ifdef _WIN32
    if (HDC dc = wglGetCurrentDC()) {
        if (HWND hwnd = WindowFromDC(dc)) {
            return AttachToWindowHandle(hwnd);
        }
    }
    return false;
#else
    return false;
#endif
}

void StudioCursorManager::Detach() noexcept {
#ifdef _WIN32
    if (!attachedHwnd_) return;
    HWND hwnd = static_cast<HWND>(attachedHwnd_);
    attachedHwnd_ = nullptr;

    std::lock_guard<std::mutex> lock(gCursorHookMutex);
    const auto it = gCursorHooks.find(hwnd);
    if (it != gCursorHooks.end()) {
        if (IsWindow(hwnd) && it->second.originalProc &&
            reinterpret_cast<WNDPROC>(GetWindowLongPtrW(hwnd, GWLP_WNDPROC)) == StudioCursorSubclassProc) {
            SetWindowLongPtrW(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(it->second.originalProc));
        }
        gCursorHooks.erase(it);
    }
#else
    attachedHwnd_ = nullptr;
#endif
}

void StudioCursorManager::ApplyCursor(StudioCursorShape shape) noexcept {
    lastApplied_ = shape;
#ifdef _WIN32
    if (!attachedHwnd_) return;
    HWND hwnd = static_cast<HWND>(attachedHwnd_);
    HCURSOR target = LoadCursorCached(shape);
    bool changed = false;
    {
        std::lock_guard<std::mutex> lock(gCursorHookMutex);
        const auto it = gCursorHooks.find(hwnd);
        if (it != gCursorHooks.end() && it->second.activeCursor != target) {
            it->second.activeCursor = target;
            changed = true;
        }
    }
    if (changed && target && IsWindow(hwnd)) {
        POINT pt{};
        if (GetCursorPos(&pt) && WindowFromPoint(pt) == hwnd) {
            POINT clientPt = pt;
            RECT cr{};
            if (ScreenToClient(hwnd, &clientPt) && GetClientRect(hwnd, &cr) && PtInRect(&cr, clientPt)) {
                ::SetCursor(target);
            }
        }
    }
#endif
}

} // namespace aero_studio
