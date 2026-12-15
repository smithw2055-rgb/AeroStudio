#pragma once

#include "aero_studio/project/ProjectManager.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <chrono>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

namespace aero_studio::startup {

enum class LoadStage : WPARAM { Preparing = 1, Creating, Opening, FirstFrame, Failed, Ready };

struct ProjectRequest {
    std::filesystem::path directory;
    std::optional<TemplateKind> kind;
    std::string name;
    std::chrono::steady_clock::time_point submittedAt{};
};

// Only the launcher thread touches its controls. Only the editor thread
// owns the AeroGUI runtime, editor window, project services and GPU context.
class Handoff final {
public:
    static constexpr UINT StageMessage = WM_APP + 73;

    Handoff() : signal_(CreateEventW(nullptr, FALSE, FALSE, nullptr)) {}
    ~Handoff() { if (signal_) CloseHandle(signal_); }
    bool IsValid() const noexcept { return signal_ != nullptr; }

    void Painted(HWND window) {
        {
            std::lock_guard<std::mutex> lock{mutex_};
            window_ = window;
            painted_ = true;
        }
        (void)SetEvent(signal_);
    }

    bool WaitForFirstPaint() {
        for (;;) {
            {
                std::lock_guard<std::mutex> lock{mutex_};
                if (closed_) return false;
                if (painted_) return true;
            }
            if (WaitForSingleObject(signal_, INFINITE) != WAIT_OBJECT_0) return false;
        }
    }

    void Request(ProjectRequest request) {
        {
            std::lock_guard<std::mutex> lock{mutex_};
            if (closed_) return;
            request.submittedAt = std::chrono::steady_clock::now();
            request_ = std::move(request);
        }
        (void)SetEvent(signal_);
    }

    std::optional<ProjectRequest> WaitForRequest() {
        for (;;) {
            {
                std::lock_guard<std::mutex> lock{mutex_};
                if (closed_) return {};
                if (request_) {
                    auto result = std::move(request_);
                    request_.reset();
                    return result;
                }
            }
            // The editor HWND already exists (cloaked). Keep its owner thread
            // available for system broadcasts without polling or ticking UI.
            const DWORD wait = MsgWaitForMultipleObjectsEx(1u, &signal_, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            if (wait == WAIT_OBJECT_0) continue;
            if (wait != WAIT_OBJECT_0 + 1u) return {};
            MSG msg{};
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT) return {};
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
    }

    bool Publish(LoadStage stage, std::string why = {}) {
        std::lock_guard<std::mutex> lock{mutex_};
        if (closed_ || !window_) return false;
        if (stage == LoadStage::Failed) error_ = std::move(why);
        return PostMessageW(window_, StageMessage, static_cast<WPARAM>(stage), 0) != FALSE;
    }

    std::string Error() const {
        std::lock_guard<std::mutex> lock{mutex_};
        return error_;
    }

    bool IsForeground() const {
        std::lock_guard<std::mutex> lock{mutex_};
        return !closed_ && window_ && GetForegroundWindow() == window_;
    }

    void Close(bool error = false) {
        {
            std::lock_guard<std::mutex> lock{mutex_};
            window_ = nullptr;
            closed_ = true;
            failed_ = failed_ || error;
        }
        (void)SetEvent(signal_);
    }

    void RequestClose() {
        HWND win = nullptr;
        {
            std::lock_guard<std::mutex> lock{mutex_};
            win = window_;
        }
        if (win) {
            if (HWND popup = GetLastActivePopup(win); popup && popup != win) {
                (void)PostMessageW(popup, WM_CLOSE, 0, 0);
            }
            (void)PostMessageW(win, WM_CLOSE, 0, 0);
        }
    }

    bool IsClosed() const {
        std::lock_guard<std::mutex> lock{mutex_};
        return closed_;
    }

    bool Failed() const {
        std::lock_guard<std::mutex> lock{mutex_};
        return failed_;
    }

private:
    mutable std::mutex mutex_;
    HANDLE signal_ = nullptr;
    HWND window_ = nullptr;
    bool painted_ = false;
    bool closed_ = false;
    bool failed_ = false;
    std::optional<ProjectRequest> request_;
    std::string error_;
};

// The normal host reveals its window from its first present. Cloak the
// initially hidden Win32 surface before that call, without touching AeroGUI
// ABI or transferring any rendering object between threads.
class WindowHold final {
public:
    WindowHold() : dwm_(LoadLibraryW(L"dwmapi.dll")) {
        if (dwm_) setAttribute_ = reinterpret_cast<SetAttribute>(GetProcAddress(dwm_, "DwmSetWindowAttribute"));
    }

    WindowHold(const WindowHold&) = delete;
    WindowHold& operator=(const WindowHold&) = delete;

    ~WindowHold() {
        // An abandoned editor is destroyed still cloaked by its owner.
        if (dwm_) FreeLibrary(dwm_);
    }

    bool Install(HWND window) {
        if (!setAttribute_ || !window || IsWindowVisible(window)) return false;
        const BOOL cloak = TRUE;
        if (FAILED(setAttribute_(window, kCloak, &cloak, sizeof(cloak)))) return false;
        window_ = window;
        styles_ = GetWindowLongPtrW(window, GWL_EXSTYLE);
        // Avoid a taskbar entry or activation while AeroGUI presents offscreen.
        constexpr auto hiddenStyles = static_cast<LONG_PTR>(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE);
        SetWindowLongPtrW(window, GWL_EXSTYLE, (styles_ & ~static_cast<LONG_PTR>(WS_EX_APPWINDOW)) | hiddenStyles);
        return true;
    }

    bool Reveal() {
        if (!window_) return true; // No DWM: legacy desktop path after selection.
        const BOOL cloak = FALSE;
        SetWindowLongPtrW(window_, GWL_EXSTYLE, styles_);
        if (FAILED(setAttribute_(window_, kCloak, &cloak, sizeof(cloak)))) return false;
        SetWindowPos(window_, nullptr, 0, 0, 0, 0,
            SWP_NOSIZE | SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        window_ = nullptr;
        return true;
    }

    HWND Window() const noexcept { return window_; }
    void Forget() noexcept { window_ = nullptr; }

private:
    using SetAttribute = HRESULT (WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    static constexpr DWORD kCloak = 13u; // DWMWA_CLOAK
    HMODULE dwm_ = nullptr;
    SetAttribute setAttribute_ = nullptr;
    HWND window_ = nullptr;
    LONG_PTR styles_ = 0;
};

} // namespace aero_studio::startup
