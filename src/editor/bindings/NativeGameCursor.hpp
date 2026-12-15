#pragma once
#ifdef _WIN32
#include <windows.h>
#include <cstddef>
#include <cstdint>

namespace aero_bridge {
inline HCURSOR CreateGameCursorRGBA(const std::uint8_t* rgba, std::uint32_t w, std::uint32_t h,
                                    std::uint32_t x, std::uint32_t y) noexcept {
    if (!rgba || !w || !h || w > 128 || h > 128 || x >= w || y >= h) return nullptr;
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = static_cast<LONG>(w);
    info.bmiHeader.biHeight = -static_cast<LONG>(h);
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* pixels = nullptr;
    HBITMAP color = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    // One-bit mask scanlines are aligned to 16 bits.
    std::uint8_t zeros[16 * 128]{};
    HBITMAP mask = CreateBitmap(static_cast<int>(w), static_cast<int>(h), 1, 1, zeros);
    HCURSOR cursor = nullptr;
    if (color && mask && pixels) {
        auto* dest = static_cast<std::uint8_t*>(pixels);
        for (std::size_t i = 0; i < static_cast<std::size_t>(w)*h*4u; i += 4u) {
            const unsigned a = rgba[i+3];
            dest[i] = static_cast<std::uint8_t>((rgba[i+2]*a + 127)/255);
            dest[i+1] = static_cast<std::uint8_t>((rgba[i+1]*a + 127)/255);
            dest[i+2] = static_cast<std::uint8_t>((rgba[i]*a + 127)/255);
            dest[i+3] = static_cast<std::uint8_t>(a);
        }
        ICONINFO bits{};
        bits.fIcon = FALSE;
        bits.xHotspot = x;
        bits.yHotspot = y;
        bits.hbmMask = mask;
        bits.hbmColor = color;
        cursor = reinterpret_cast<HCURSOR>(CreateIconIndirect(&bits));
    }
    if (mask) DeleteObject(mask);
    if (color) DeleteObject(color);
    return cursor;
}
inline void ReleaseGameCursor(HCURSOR cursor) noexcept {
    if (!cursor) return;
    if (GetCursor() == cursor) SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)));
    DestroyCursor(cursor);
}
} // namespace aero_bridge
#endif
