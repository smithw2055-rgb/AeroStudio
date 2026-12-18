#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shobjidl.h>

#include "StartupHandoffWin32.hpp"
#include "aero_studio/project/RecentProjectDisplay.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cwchar>
#include <cwctype>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace aero_studio::startup {

// This Win32 window owns only launch controls and stays responsive on its
// own thread while the editor thread warms and opens the chosen project.
class Launcher final {
public:
    Launcher(const std::filesystem::path& hubDir, std::string_view language, bool isolated)
        : hub_(isolated ? std::filesystem::path{} : hubDir),
          recents_(hub_.RecentProjects()),
          chinese_(language == "zh" || (language.empty() && PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE)) {}

    Launcher(const Launcher&) = delete;
    Launcher& operator=(const Launcher&) = delete;

    ~Launcher() {
        if (window_) DestroyWindow(window_);
        DeleteObject(body_);
        DeleteObject(bold_);
        DeleteObject(title_);
        DeleteObject(heading_);
        DeleteObject(editBrush_);
        DeleteObject(listBrush_);
    }

    bool Run(Handoff& handoff) {
        handoff_ = &handoff;
        BuildRecentHints();
        if (!Create()) return false;
        ShowWindow(window_, SW_SHOWNORMAL);
        UpdateWindow(window_);
        SetFocus(controls_[Blank2D]);
        GdiFlush();
        handoff.Painted(window_);
        MSG msg{};
        while (window_) {
            const BOOL result = GetMessageW(&msg, nullptr, 0, 0);
            if (result == -1) return false;
            if (result == 0) return true;
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) {
                if (!loading_ && page_ != Page::Home) Back();
                else DestroyWindow(window_);
                continue;
            }
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) {
                if (loading_) continue;
                const HWND focus = GetFocus();
                if (focus == controls_[Recent]) Command(OpenSelected, BN_CLICKED);
                else if (page_ == Page::Create && (focus == controls_[Name] || focus == controls_[Folder])) ConfirmCreate();
                else if (focus && focus != controls_[RecentScroll] && IsChild(window_, focus)) SendMessageW(focus, BM_CLICK, 0, 0);
                continue;
            }
            if (!IsDialogMessageW(window_, &msg)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
        return true;
    }

    // The isolated smoke path draws the real first-page canvas, without opening
    // a window, dispatching input or reading the user's recent-project list.
    static bool Capture(std::string_view language, UINT width, UINT height, std::vector<std::uint8_t>& rgba) {
        if (width < 320 || height < 240) return false;
        Launcher launcher({}, language, true);
        // Capture-only synthetic MRU data; this never touches the actual recent-project file.
        wchar_t samples[8]{};
        const DWORD n = GetEnvironmentVariableW(L"AERO_STUDIO_CAPTURE_RECENTS", samples, 8);
        if (n > 0 && n < 8) {
            const auto count = (std::min)(24ul, std::wcstoul(samples, nullptr, 10));
            for (unsigned long i = 1; i <= count; ++i) {
                const auto name = "Sample project " + std::to_string(i);
                launcher.recents_.push_back({name, std::filesystem::path("C:/Sample projects") / name, {}, 0});
            }
        }
        HDC dc = CreateCompatibleDC(nullptr);
        if (!dc) return false;
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = static_cast<LONG>(width);
        info.bmiHeader.biHeight = -static_cast<LONG>(height);
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* pixels = nullptr;
        HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
        if (!bitmap || !pixels) {
            if (bitmap) DeleteObject(bitmap);
            DeleteDC(dc);
            return false;
        }

        launcher.BuildRecentHints();
        launcher.MakeFonts(96);
        const HGDIOBJ previous = SelectObject(dc, bitmap);
        launcher.SetLayout(static_cast<int>(width), static_cast<int>(height));
        launcher.Paint(dc);
        for (const Id id : {Blank2D, Blank3D, Templates, OpenFolder}) {
            launcher.PaintButton(dc, launcher.rects_[id], id, false, false);
        }
        launcher.PaintRecentSample(dc);
        GdiFlush();
        const auto* bgra = static_cast<const std::uint8_t*>(pixels);
        const auto size = static_cast<std::size_t>(width) * height * 4u;
        rgba.resize(size);
        for (std::size_t i = 0; i < size; i += 4) {
            rgba[i] = bgra[i + 2];
            rgba[i + 1] = bgra[i + 1];
            rgba[i + 2] = bgra[i];
            rgba[i + 3] = 255;
        }
        SelectObject(dc, previous);
        DeleteObject(bitmap);
        DeleteDC(dc);
        return true;
    }

private:
    enum Id : UINT {
        Unused, Blank2D, Blank3D, Templates, Template2D, Template3D, TemplateUI, BackButton,
        OpenFolder, Recent, OpenSelected, Name, Folder, ChooseFolder, Confirm, RecentScroll, Last,
    };
    enum class Page { Home, Templates, Create };
    static constexpr auto Surface = RGB(18, 22, 29);
    static constexpr auto Panel = RGB(27, 33, 43);
    static constexpr auto Line = RGB(54, 65, 81);
    static constexpr auto Button = RGB(37, 46, 60);
    static constexpr auto Accent = RGB(66, 126, 240);
    static constexpr auto ActiveAccent = RGB(48, 99, 196);
    static constexpr auto Primary = RGB(236, 240, 247);
    static constexpr auto Secondary = RGB(176, 190, 211);

    [[nodiscard]] const wchar_t* T(const wchar_t* en, const wchar_t* zh) const { return chinese_ ? zh : en; }

    [[nodiscard]] static std::wstring Wide(std::string_view utf8) {
        if (utf8.empty()) return {};
        const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
        if (n <= 0) return {};
        std::wstring out(static_cast<std::size_t>(n), L'\0');
        (void)MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), n);
        return out;
    }

    [[nodiscard]] static std::string Utf8(std::wstring_view wide) {
        if (wide.empty()) return {};
        const int n = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
        if (n <= 0) return {};
        std::string out(static_cast<std::size_t>(n), '\0');
        (void)WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), out.data(), n, nullptr, nullptr);
        return out;
    }

    [[nodiscard]] static std::wstring Input(HWND h) {
        const int n = GetWindowTextLengthW(h);
        if (n <= 0) return {};
        std::wstring value(static_cast<std::size_t>(n) + 1u, L'\0');
        const int count = GetWindowTextW(h, value.data(), n+1);
        value.resize(static_cast<std::size_t>(count));
        const auto begin = std::find_if_not(value.begin(), value.end(), [](wchar_t ch) { return std::iswspace(ch) != 0; });
        const auto end = std::find_if_not(value.rbegin(), value.rend(), [](wchar_t ch) { return std::iswspace(ch) != 0; }).base();
        return begin < end ? std::wstring(begin, end) : std::wstring{};
    }

    [[nodiscard]] int P(int logical) const { return MulDiv(logical, static_cast<int>(dpi_), 96); }

    static void Fill(HDC dc, RECT rect, COLORREF color) {
        SetDCBrushColor(dc, color);
        FillRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }

    static void Frame(HDC dc, RECT rect, COLORREF color) {
        SetDCBrushColor(dc, color);
        FrameRect(dc, &rect, static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }

    static void Label(HDC dc, RECT rect, std::wstring_view value, HFONT font, COLORREF color, UINT flags = 0) {
        const HGDIOBJ previous = SelectObject(dc, font);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, color);
        DrawTextW(dc, value.data(), static_cast<int>(value.size()), &rect, DT_NOPREFIX | flags);
        SelectObject(dc, previous);
    }

    static RECT Box(int x, int y, int w, int h) {
        return {x, y, x+(std::max)(0,w), y+(std::max)(0,h)};
    }

    void MakeFonts(UINT dpi) {
        dpi_ = dpi ? dpi : 96u;
        DeleteObject(body_); DeleteObject(bold_); DeleteObject(title_); DeleteObject(heading_);
        const wchar_t* face = chinese_ ? L"Microsoft YaHei UI" : L"Segoe UI";
        const auto font = [this, face](int px, int w) {
            return CreateFontW(-P(px), 0, 0, 0, w, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
        };
        body_ = font(14, FW_NORMAL); bold_ = font(15, FW_SEMIBOLD);
        title_ = font(29, FW_SEMIBOLD); heading_ = font(18, FW_SEMIBOLD);
        for (HWND control : controls_) {
            if (control) SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(body_), 0);
        }
    }

    [[nodiscard]] std::wstring Caption(Id id) const {
        switch (id) {
        case Blank2D: return T(L"Blank 2D", L"空白 2D");
        case Blank3D: return T(L"Blank 3D", L"空白 3D");
        case Templates: return T(L"From template", L"从模板创建");
        case Template2D: return T(L"Platformer 2D", L"2D 横版动作");
        case Template3D: return T(L"Action 3D", L"3D 动作冒险");
        case TemplateUI: return T(L"UI App", L"UI 桌面应用");
        case BackButton: return T(L"Back", L"返回");
        case OpenFolder: return T(L"Open from folder", L"从目录打开");
        case Recent: return T(L"Recent projects", L"最近打开的项目");
        case RecentScroll: return T(L"Scroll recent projects", L"滚动最近项目");
        case OpenSelected: return T(L"Open selected", L"打开所选项目");
        case Name: return T(L"Project name", L"项目名称");
        case Folder: return T(L"Project folder", L"项目目录");
        case ChooseFolder: return T(L"Browse", L"选择目录");
        case Confirm: return T(L"Create project", L"创建项目");
        default: return {};
        }
    }

    [[nodiscard]] std::wstring Description(Id id) const {
        if (id == Blank2D) return T(L"An empty orthographic scene", L"从空白二维场景开始");
        if (id == Blank3D) return T(L"An empty perspective scene", L"从空白三维场景开始");
        if (id == Templates) return T(L"2D, 3D, and UI starters", L"2D、3D 和 UI 起步项目");
        return {};
    }

    void PaintButton(HDC dc, RECT rect, Id id, bool down, bool focused) const {
        const bool primary = id == OpenFolder || id == Confirm;
        Fill(dc, rect, primary ? (down ? ActiveAccent : Accent) : (down ? Line : Button));
        if (focused || !primary) Frame(dc, rect, focused ? Primary : Line);
        const auto subtitle = Description(id);
        RECT label = rect;
        label.left += P(12); label.right -= P(12);
        if (subtitle.empty()) {
            Label(dc, label, Caption(id), bold_, Primary, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        } else {
            label.top += P(7); label.bottom = label.top + P(20);
            Label(dc, label, Caption(id), bold_, Primary, DT_SINGLELINE | DT_END_ELLIPSIS);
            label.top += P(22); label.bottom = rect.bottom;
            Label(dc, label, subtitle, body_, Secondary, DT_SINGLELINE | DT_END_ELLIPSIS);
        }
    }

    void Paint(HDC dc) const {
        Fill(dc, canvas_, Surface);
        Label(dc, titleRect_, L"AeroStudio", title_, Primary, DT_SINGLELINE);
        Label(dc, introRect_, T(L"Create a project or open one to continue.", L"新建项目，或打开已有项目继续。"), body_, Secondary, DT_SINGLELINE);
        Fill(dc, left_, Panel); Frame(dc, left_, Line);
        Fill(dc, right_, Panel); Frame(dc, right_, Line);
        const std::wstring heading = page_ == Page::Create ? Caption(kind_) : std::wstring(page_ == Page::Templates
            ? T(L"From template", L"从模板创建") : T(L"Create", L"新建"));
        Label(dc, leftTitle_, heading, heading_, Primary, DT_SINGLELINE | DT_END_ELLIPSIS);
        Label(dc, rightTitle_, T(L"Open", L"打开"), heading_, Primary, DT_SINGLELINE);
        Label(dc, recentTitle_, T(L"Recent projects", L"最近打开的项目"), bold_, Secondary, DT_SINGLELINE);
        if (recents_.empty()) {
            Label(dc, rects_[Recent], T(L"No recent projects.\nOpen a project folder to get started.", L"暂无最近项目。\n可从目录打开已有项目。"),
                  body_, Secondary, DT_WORDBREAK);
        }
        if (page_ == Page::Create) {
            Label(dc, nameLabel_, Caption(Name), body_, Secondary, DT_SINGLELINE);
            Label(dc, folderLabel_, Caption(Folder), body_, Secondary, DT_SINGLELINE);
            Label(dc, formHelp_, T(L"Choose an empty folder or enter a new path.", L"请选择空目录，或输入新目录的完整路径。"), body_, Secondary, DT_WORDBREAK);
        }
        if (!status_.empty()) Label(dc, statusRect_, status_, body_, loading_ ? Secondary : RGB(255,191,146), DT_SINGLELINE | DT_END_ELLIPSIS);
        if (loading_) PaintProgress(dc);
    }

    void SetLayout(int width, int height) {
        canvas_ = Box(0,0,width,height);
        const int targetWidth = (std::min)(width - P(40), P(760));
        const int targetHeight = (std::min)(height - P(24), P(365));
        const int left = (width-targetWidth)/2;
        const int top = (std::max)(P(8), (height-targetHeight)/2);
        const int panelTop = top + P(72);
        const int panelHeight = (std::max)(P(200), targetHeight-P(94));
        const int leftW = (targetWidth-P(12))/2;
        const int rx = left + leftW + P(12);
        const int rightW = targetWidth-leftW-P(12);
        const int lx = left + P(14);
        const int lw = leftW - P(28);
        const int ix = rx + P(14);
        const int iw = rightW - P(28);
        titleRect_ = Box(left,top,targetWidth,P(40));
        introRect_ = Box(left,top+P(40),targetWidth,P(24));
        left_ = Box(left,panelTop,leftW,panelHeight);
        right_ = Box(rx,panelTop,rightW,panelHeight);
        leftTitle_ = Box(lx,panelTop+P(11),lw,P(28));
        rightTitle_ = Box(ix,panelTop+P(11),iw,P(28));
        recentTitle_ = Box(ix,panelTop+P(92),iw,P(22));
        statusRect_ = Box(left,panelTop+panelHeight+P(4),targetWidth,P(22));
        const int step = (std::min)(P(63),(panelHeight-P(44))/3);
        for (const auto id : {Blank2D,Blank3D,Templates}) {
            rects_[id] = Box(lx,panelTop+P(40)+static_cast<int>(id-Blank2D)*step,lw,step-P(5));
        }
        for (const auto id : {Template2D,Template3D,TemplateUI}) {
            rects_[id] = Box(lx,panelTop+P(39)+static_cast<int>(id-Template2D)*P(35),lw,P(30));
        }
        rects_[OpenFolder] = Box(ix,panelTop+P(40),iw,P(40));
        rects_[Recent] = Box(ix,panelTop+P(118),iw,panelHeight-P(153));
        const RECT listArea = rects_[Recent];
        const bool overflow = static_cast<int>(recents_.size()) > RecentPageRows();
        const int gutter = overflow ? std::clamp(iw, 0, P(16)) : 0;
        rects_[Recent].right -= gutter;
        rects_[RecentScroll] = Box(
            listArea.right-gutter+P(2),listArea.top,gutter-P(2),listArea.bottom-listArea.top);
        rects_[OpenSelected] = Box(ix,panelTop+panelHeight-P(32),iw,P(25));
        nameLabel_ = Box(lx,panelTop+P(41),lw,P(18));
        rects_[Name] = Box(lx,panelTop+P(61),lw,P(24));
        folderLabel_ = Box(lx,panelTop+P(92),lw,P(18));
        rects_[Folder] = Box(lx,panelTop+P(112),lw-P(90),P(24));
        rects_[ChooseFolder] = Box(lx+lw-P(84),panelTop+P(111),P(84),P(27));
        formHelp_ = Box(lx,panelTop+P(141),lw,P(42));
        rects_[Confirm] = Box(lx+P(82),panelTop+panelHeight-P(42),lw-P(82),P(29));
        rects_[BackButton] = Box(lx,panelTop+panelHeight-P(42),P(72),P(29));
        for (std::size_t i=1; i<controls_.size(); ++i) {
            if (!controls_[i]) continue;
            const RECT r = rects_[i];
            MoveWindow(controls_[i],r.left,r.top,r.right-r.left,r.bottom-r.top,FALSE);
        }
        if (const HWND bar = controls_[RecentScroll]) {
            ShowWindow(bar, overflow ? SW_SHOWNA : SW_HIDE);
            if (overflow) {
                SetRecentTop(RecentTop());
                SyncRecentScrollbar(true);
            }
        }
    }

    void SetPage(Page page) {
        page_ = page;
        status_.clear();
        for (const Id id : {Blank2D, Blank3D, Templates}) ShowWindow(controls_[id],page==Page::Home ? SW_SHOW : SW_HIDE);
        for (const Id id : {Template2D, Template3D, TemplateUI}) ShowWindow(controls_[id],page==Page::Templates ? SW_SHOW : SW_HIDE);
        for (const Id id : {Name, Folder, ChooseFolder, Confirm}) ShowWindow(controls_[id],page==Page::Create ? SW_SHOW : SW_HIDE);
        ShowWindow(controls_[BackButton],page!=Page::Home ? SW_SHOW : SW_HIDE);
        SetFocus(controls_[page==Page::Home ? Blank2D : (page==Page::Templates ? Template2D : Name)]);
        InvalidateRect(window_, nullptr, TRUE);
    }

    void Back() {
        const bool blank = kind_ == Blank2D || kind_ == Blank3D;
        SetPage(page_ == Page::Create && !blank ? Page::Templates : Page::Home);
    }

    static std::filesystem::path PickFolder(HWND owner, const wchar_t* title) {
        std::filesystem::path path;
        const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        IFileOpenDialog* dialog = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog))) && dialog) {
            DWORD options = 0;
            if (SUCCEEDED(dialog->GetOptions(&options))) {
                (void)dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
            }
            (void)dialog->SetTitle(title);
            if (SUCCEEDED(dialog->Show(owner))) {
                IShellItem* item = nullptr;
                if (SUCCEEDED(dialog->GetResult(&item)) && item) {
                    PWSTR raw = nullptr;
                    if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw)) && raw) {
                        path = raw;
                        CoTaskMemFree(raw);
                    }
                    item->Release();
                }
            }
            dialog->Release();
        }
        if (SUCCEEDED(init)) CoUninitialize();
        return path;
    }

    void Status(std::wstring text) {
        status_ = std::move(text);
        InvalidateRect(window_, &statusRect_, TRUE);
    }

    void BeginLoad(ProjectRequest request) {
        if (!handoff_ || loading_) return;
        SetLoading(LoadStage::Preparing);
        // Draw the response before any disk or project work begins.
        UpdateWindow(window_);
        handoff_->Request(std::move(request));
    }

    RECT ProgressStrip() const {
        return Box(0, canvas_.bottom - P(4), canvas_.right, P(4));
    }

    void SetLoading(LoadStage stage) {
        if (stage == LoadStage::Ready) {
            DestroyWindow(window_);
            return;
        }
        const bool failed = stage == LoadStage::Failed;
        const bool showProgress = !failed;
        if (loading_ != showProgress) {
            loading_ = showProgress;
            for (auto control : controls_) {
                if (control) EnableWindow(control, loading_ ? FALSE : TRUE);
            }
            if (loading_) (void)SetTimer(window_, ProgressTimer, 24u, nullptr);
            else KillTimer(window_, ProgressTimer);
        }
        if (failed) {
            const auto detail = handoff_ ? handoff_->Error() : std::string{};
            std::wstring message = T(L"Could not load. ", L"未能加载。");
            if (chinese_) {
                message += T(L"", L"请检查项目目录或配置后重试。");
            } else {
                message += Wide(std::string_view{detail}.substr(0, detail.find_first_of("\r\n")));
            }
            Status(std::move(message));
            SetFocus(controls_[page_ == Page::Create ? Name : OpenFolder]);
        } else {
            switch (stage) {
                case LoadStage::Preparing: Status(T(L"Preparing the editor…", L"正在准备编辑器…")); break;
                case LoadStage::Creating: Status(T(L"Creating project…", L"正在创建项目…")); break;
                case LoadStage::Opening: Status(T(L"Reading project and startup scene…", L"正在读取项目和启动场景…")); break;
                case LoadStage::FirstFrame: Status(T(L"Rendering the first editor frame…", L"正在绘制编辑器首帧…")); break;
                default: break;
            }
        }
        const auto strip = ProgressStrip();
        InvalidateRect(window_, &strip, FALSE);
    }

    void PaintProgress(HDC dc) const {
        const auto strip = ProgressStrip();
        Fill(dc, strip, Line);
        const int width = (std::max)(P(48), static_cast<int>(canvas_.right) / 4);
        const int travel = static_cast<int>(canvas_.right) + width;
        if (travel <= 0) return;
        const int left = static_cast<int>((GetTickCount64() / 4u) % static_cast<ULONGLONG>(travel)) - width;
        Fill(dc, Box((std::max)(0, left), strip.top,
            (std::min)(static_cast<int>(canvas_.right), left + width) - (std::max)(0, left),
            strip.bottom - strip.top), Accent);
    }

    void Open(const std::filesystem::path& dir) {
        if (!dir.empty()) BeginLoad(ProjectRequest{dir, std::nullopt, {}});
    }

    void ConfirmCreate() {
        const auto name = Input(controls_[Name]);
        const auto dir = std::filesystem::path(Input(controls_[Folder]));
        if (name.empty() || !dir.is_absolute()) {
            Status(T(L"Enter a project name and an absolute folder path.", L"请输入项目名称和完整目录路径。"));
            SetFocus(controls_[name.empty() ? Name : Folder]);
            return;
        }
        const auto kind = kind_==Blank2D ? TemplateKind::Blank : kind_==Blank3D ? TemplateKind::Blank3D :
            kind_==Template2D ? TemplateKind::Platformer2D : kind_==Template3D ? TemplateKind::Action3D : TemplateKind::UiApp;
        BeginLoad(ProjectRequest{dir, kind, Utf8(name)});
    }

    void Command(Id id, UINT code) {
        if (loading_) return;
        if (id == OpenFolder) Open(PickFolder(window_, Caption(id).c_str()));
        else if (id == ChooseFolder) {
            const auto folder = PickFolder(window_, Caption(id).c_str());
            if (!folder.empty()) SetWindowTextW(controls_[Folder], folder.c_str());
        } else if (id == BackButton) Back();
        else if (id == Templates) SetPage(Page::Templates);
        else if (id == Blank2D || id == Blank3D || id == Template2D || id == Template3D || id == TemplateUI) {
            kind_ = id;
            SetPage(Page::Create);
        } else if (id == Confirm) ConfirmCreate();
        else if (id == OpenSelected || (id == Recent && code == LBN_DBLCLK)) {
            const LRESULT index = SendMessageW(controls_[Recent], LB_GETCURSEL, 0, 0);
            if (index >= 0 && static_cast<std::size_t>(index) < recents_.size()) Open(recents_[static_cast<std::size_t>(index)].projectDir);
        }
    }

    void MakeControls() {
        MakeFonts(GetDpiForWindow(window_));
        editBrush_ = CreateSolidBrush(Button);
        listBrush_ = CreateSolidBrush(Panel);
        for (const Id id : {Blank2D, Blank3D, Templates, Template2D, Template3D, TemplateUI, BackButton,
                            Name, Folder, ChooseFolder, Confirm, OpenFolder, Recent, RecentScroll, OpenSelected}) {
            const wchar_t* cls = L"BUTTON";
            DWORD style = WS_CHILD | WS_TABSTOP | BS_OWNERDRAW;
            DWORD ext = 0;
            const auto label = Caption(id);
            if (id == Name || id == Folder) {
                cls = L"EDIT";
                style = WS_CHILD | WS_TABSTOP | ES_AUTOHSCROLL;
                ext = WS_EX_CLIENTEDGE;
            } else if (id == Recent) {
                cls = L"LISTBOX";
                style = WS_CHILD | WS_TABSTOP | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT;
            } else if (id == RecentScroll) {
                cls = L"SCROLLBAR";
                style = WS_CHILD | WS_TABSTOP | SBS_VERT;
            }
            controls_[id] = CreateWindowExW(ext, cls, id==Name || id==Folder ? L"" : label.c_str(), style,
                0,0,0,0,window_,reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)),instance_,nullptr);
            if (controls_[id]) {
                SendMessageW(controls_[id], WM_SETFONT, reinterpret_cast<WPARAM>(body_), 0);
            }
        }
        if (controls_[Recent]) {
            recentProc_ = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
                controls_[Recent], GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&RecentListProc)));
            SendMessageW(controls_[Recent], LB_SETITEMHEIGHT, 0, static_cast<LPARAM>(P(42)));
            for (std::size_t index = 0; index < recents_.size(); ++index) {
                auto title = Wide(recents_[index].name);
                if (index < recentHints_.size()) title += L"  " + recentHints_[index];
                SendMessageW(controls_[Recent], LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(title.c_str()));
            }
            if (!recents_.empty()) {
                SendMessageW(controls_[Recent], LB_SETCURSEL, 0, 0);
                ShowWindow(controls_[Recent], SW_SHOW);
                if (controls_[OpenSelected]) ShowWindow(controls_[OpenSelected], SW_SHOW);
            }
        }
        if (controls_[RecentScroll]) scrollbarProc_ = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
            controls_[RecentScroll], GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&RecentScrollbarProc)));
        if (controls_[OpenFolder]) ShowWindow(controls_[OpenFolder], SW_SHOW);
        SetPage(Page::Home);
    }

    [[nodiscard]] int RecentPageRows() const {
        const auto& r = rects_[Recent];
        return (std::max)(1, static_cast<int>(r.bottom-r.top) / P(42));
    }

    [[nodiscard]] int RecentTop() const {
        return controls_[Recent] ? (std::max)(0, static_cast<int>(SendMessageW(controls_[Recent],LB_GETTOPINDEX,0,0))) : 0;
    }

    void SetRecentTop(int next) {
        const int last = (std::max)(0, static_cast<int>(recents_.size()) - RecentPageRows());
        next = std::clamp(next, 0, last);
        if (controls_[Recent] && RecentTop() != next)
            SendMessageW(controls_[Recent], LB_SETTOPINDEX, static_cast<WPARAM>(next), 0);
    }

    void SyncRecentScrollbar(bool resize = false) {
        const HWND bar = controls_[RecentScroll];
        if (!bar || static_cast<int>(recents_.size()) <= RecentPageRows()) return;
        SCROLLINFO scroll{};
        scroll.cbSize = sizeof(scroll);
        scroll.fMask = resize ? (SIF_RANGE | SIF_PAGE | SIF_POS) : SIF_POS;
        scroll.nMax = static_cast<int>(recents_.size())-1;
        scroll.nPage = static_cast<UINT>(RecentPageRows());
        scroll.nPos = RecentTop();
        (void)SetScrollInfo(bar, SB_CTL, &scroll, FALSE);
        InvalidateRect(bar, nullptr, FALSE);
    }

    void ScrollRecent(WORD command, WORD position) {
        int next = RecentTop();
        switch (command) {
        case SB_LINEUP: --next; break;
        case SB_LINEDOWN: ++next; break;
        case SB_PAGEUP: next -= RecentPageRows(); break;
        case SB_PAGEDOWN: next += RecentPageRows(); break;
        case SB_TOP: next = 0; break;
        case SB_BOTTOM: next = static_cast<int>(recents_.size()); break;
        case SB_THUMBPOSITION: next = position; break; // The MRU list is bounded well below 65536 rows.
        case SB_THUMBTRACK: {
            SCROLLINFO scroll{};
            scroll.cbSize = sizeof(scroll);
            scroll.fMask = SIF_TRACKPOS;
            next = GetScrollInfo(controls_[RecentScroll], SB_CTL, &scroll) ? scroll.nTrackPos : position;
            break;
        }
        default: return;
        }
        SetRecentTop(next);
    }

    void WheelRecent(WPARAM wp) {
        UINT lines = 3;
        (void)SystemParametersInfoW(SPI_GETWHEELSCROLLLINES,0,&lines,0);
        wheelDelta_ += GET_WHEEL_DELTA_WPARAM(wp);
        const int notches = wheelDelta_ / WHEEL_DELTA;
        wheelDelta_ %= WHEEL_DELTA;
        if (notches == 0 || lines == 0) return;
        const int step = lines == WHEEL_PAGESCROLL ? RecentPageRows() :
            static_cast<int>((std::min)(lines, static_cast<UINT>(recents_.size())));
        SetRecentTop(RecentTop() - notches*step);
    }

    void PaintRecentScrollbar(HDC dc, RECT r, int top, int bottom, int lineButton, bool focused, bool dragging) const {
        Fill(dc, r, Panel);
        const int x = (r.left+r.right)/2;
        const auto pill = [dc](RECT box, int diameter, COLORREF color) {
            const auto pen = SelectObject(dc, GetStockObject(NULL_PEN));
            const auto brush = SelectObject(dc, GetStockObject(DC_BRUSH));
            SetDCBrushColor(dc, color);
            RoundRect(dc, box.left, box.top, box.right, box.bottom, diameter, diameter);
            SelectObject(dc, brush);
            SelectObject(dc, pen);
        };
        const int trackWidth = P(5);
        if (r.bottom-r.top > lineButton*2) {
            pill(Box(x-trackWidth/2,r.top+lineButton,trackWidth,r.bottom-r.top-lineButton*2),
                 trackWidth, RGB(41,50,63));
        }
        const int thumbWidth = P(6);
        if (bottom > top) {
            pill(Box(x-thumbWidth/2,r.top+top,thumbWidth,bottom-top), thumbWidth,
                 focused || dragging ? Secondary : RGB(111,129,153));
        }
        // Faint chevrons show the native line-scroll targets at either end.
        const auto pen = SelectObject(dc, GetStockObject(DC_PEN));
        SetDCPenColor(dc, focused ? Secondary : RGB(92,107,128));
        const int xOff = P(2);
        for (const int direction : {-1, 1}) {
            const int y = direction < 0 ? r.top+lineButton/2 : r.bottom-lineButton/2;
            const POINT points[] = {{x-xOff,y-direction}, {x,y+direction*P(2)}, {x+xOff,y-direction}};
            (void)Polyline(dc, points, static_cast<int>(std::size(points)));
        }
        SelectObject(dc, pen);
        if (focused) Frame(dc,r,Secondary);
    }

    void BuildRecentHints() {
        recentHints_.clear();
        recentHints_.reserve(recents_.size());
        for (const auto& entry : recents_) {
            const auto manifest = ProjectHubService::FindProjectManifest(entry.projectDir);
            recentHints_.push_back(Wide(RecentProjectDisplayHint(entry, recents_, manifest)));
        }
    }

    void PaintRecentRow(HDC dc, RECT r, UINT index, bool selected, bool focused) const {
        Fill(dc,r,selected ? Button : Panel);
        if (index >= recents_.size()) return;
        if (focused) Frame(dc,r,Line);
        r.left+=P(6); r.right-=P(6);
        const auto& entry = recents_[index];
        Label(dc,Box(r.left,r.top+P(2),r.right-r.left,P(17)),Wide(entry.name),bold_,Primary,DT_SINGLELINE|DT_END_ELLIPSIS);
        const auto detail = index < recentHints_.size() ? recentHints_[index] : entry.projectDir.wstring();
        Label(dc,Box(r.left,r.top+P(20),r.right-r.left,P(17)),detail,body_,Secondary,DT_SINGLELINE|DT_PATH_ELLIPSIS);
    }

    void PaintRecentSample(HDC dc) const {
        if (recents_.empty()) return;
        const auto& list = rects_[Recent];
        const int saved = SaveDC(dc);
        IntersectClipRect(dc, list.left, list.top, list.right, list.bottom);
        for (UINT row=0; row<recents_.size() && int(row)*P(42)<list.bottom-list.top; ++row) {
            PaintRecentRow(dc,Box(list.left,list.top+int(row)*P(42),list.right-list.left,P(42)),row,row==0,false);
        }
        RestoreDC(dc, saved);
        PaintButton(dc,rects_[OpenSelected],OpenSelected,false,false);
        const RECT bar = rects_[RecentScroll];
        if (bar.right > bar.left) {
            const int arrows = P(17);
            const int track = (std::max)(0, static_cast<int>(bar.bottom-bar.top) - 2*arrows);
            const int thumb = (std::min)(track, (std::max)(P(12), MulDiv(track,RecentPageRows(),static_cast<int>(recents_.size()))));
            PaintRecentScrollbar(dc,bar,arrows,arrows+thumb,arrows,false,false);
        }
    }

    static Launcher* FromChild(HWND wnd) {
        return reinterpret_cast<Launcher*>(GetWindowLongPtrW(GetParent(wnd), GWLP_USERDATA));
    }

    static LRESULT CALLBACK RecentListProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
        auto* self = FromChild(wnd);
        if (!self || !self->recentProc_) return DefWindowProcW(wnd,msg,wp,lp);
        if (msg == WM_MOUSEWHEEL) {
            self->WheelRecent(wp);
            return 0;
        }
        const bool mayScroll = msg == WM_KEYDOWN || msg == WM_CHAR || msg == WM_LBUTTONDOWN ||
            msg == WM_LBUTTONUP || msg == WM_MOUSEMOVE || msg == WM_TIMER || msg == LB_SETTOPINDEX || msg == LB_SETCURSEL;
        const int before = mayScroll ? self->RecentTop() : 0;
        const auto result = CallWindowProcW(self->recentProc_,wnd,msg,wp,lp);
        if (mayScroll && self->RecentTop() != before) self->SyncRecentScrollbar();
        return result;
    }

    static LRESULT CALLBACK RecentScrollbarProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
        auto* self = FromChild(wnd);
        if (!self || !self->scrollbarProc_) return DefWindowProcW(wnd,msg,wp,lp);
        if (msg == WM_MOUSEWHEEL) {
            self->WheelRecent(wp);
            return 0;
        }
        if (msg == WM_ERASEBKGND) return TRUE;
        if (msg == WM_PAINT || msg == WM_PRINTCLIENT) {
            RECT r{};
            GetClientRect(wnd,&r);
            SCROLLBARINFO info{};
            info.cbSize = sizeof(info);
            (void)GetScrollBarInfo(wnd,OBJID_CLIENT,&info);
            PAINTSTRUCT paint{};
            const auto dc = msg == WM_PAINT ? BeginPaint(wnd,&paint) : reinterpret_cast<HDC>(wp);
            self->PaintRecentScrollbar(dc,r,info.xyThumbTop,info.xyThumbBottom,info.dxyLineButton,
                                       GetFocus()==wnd,GetCapture()==wnd);
            if (msg == WM_PAINT) EndPaint(wnd,&paint);
            return 0;
        }
        const auto result = CallWindowProcW(self->scrollbarProc_,wnd,msg,wp,lp);
        if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS || msg == WM_CAPTURECHANGED || msg == WM_LBUTTONUP)
            InvalidateRect(wnd,nullptr,FALSE);
        return result;
    }

    void DrawItem(const DRAWITEMSTRUCT& d) const {
        const bool selected = (d.itemState & (ODS_SELECTED | ODS_HOTLIGHT)) != 0;
        const bool focused = (d.itemState & ODS_FOCUS) != 0;
        if (d.CtlID == Recent) PaintRecentRow(d.hDC,d.rcItem,d.itemID,selected,focused);
        else PaintButton(d.hDC,d.rcItem,static_cast<Id>(d.CtlID),selected,focused);
    }

    [[nodiscard]] bool Create() {
        instance_ = GetModuleHandleW(nullptr);
        const wchar_t* cls = L"AeroStudioStartupWindow";
        WNDCLASSW wc{};
        wc.lpfnWndProc = &WndProc;
        wc.hInstance = instance_;
        wc.lpszClassName = cls;
        wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
        wc.hIcon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
        if (!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) return false;

        RECT area{};
        POINT cursor{};
        MONITORINFO mi{};
        mi.cbSize = sizeof(MONITORINFO);
        if (GetCursorPos(&cursor) && GetMonitorInfoW(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST), &mi)) area=mi.rcWork;
        else if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0)) area={0,0,1280,720};
        const int workW = static_cast<int>(area.right-area.left);
        const int workH = static_cast<int>(area.bottom-area.top);
        const int x = static_cast<int>(area.left) + (std::max)(0,(workW-820)/2);
        const int y = static_cast<int>(area.top) + (std::max)(0,(workH-425)/2);
        HWND hwnd = CreateWindowExW(WS_EX_CONTROLPARENT,cls,L"AeroStudio",
            WS_CAPTION|WS_SYSMENU|WS_CLIPCHILDREN, x,y,820,425,nullptr,nullptr,instance_,this);
        if (!hwnd) return false;
        const int w = (std::min)(workW,P(820));
        const int h = (std::min)(workH,P(425));
        SetWindowPos(hwnd, nullptr, area.left+(area.right-area.left-w)/2, area.top+(area.bottom-area.top-h)/2,
            w,h,SWP_NOZORDER|SWP_NOACTIVATE);
        RECT client{};
        GetClientRect(hwnd,&client);
        SetLayout(client.right,client.bottom);
        SetRecentTop(0);
        return true;
    }

    static LRESULT CALLBACK WndProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_NCCREATE) {
            const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lp);
            auto* launcher = static_cast<Launcher*>(cs->lpCreateParams);
            launcher->window_ = wnd;
            SetWindowLongPtrW(wnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(launcher));
        }
        auto* self = reinterpret_cast<Launcher*>(GetWindowLongPtrW(wnd,GWLP_USERDATA));
        if (!self) return DefWindowProcW(wnd,msg,wp,lp);
        switch (msg) {
        case WM_CREATE: self->MakeControls(); return 0;
        case WM_CLOSE: DestroyWindow(wnd); return 0;
        case WM_NCDESTROY:
            if (self->handoff_) self->handoff_->Close();
            self->window_ = nullptr;
            SetWindowLongPtrW(wnd,GWLP_USERDATA,0);
            break;
        case WM_SIZE:
            self->SetLayout(LOWORD(lp),HIWORD(lp));
            InvalidateRect(wnd,nullptr,TRUE);
            return 0;
        case WM_DPICHANGED: {
            self->MakeFonts(HIWORD(wp));
            SendMessageW(self->controls_[Recent],LB_SETITEMHEIGHT,0,static_cast<LPARAM>(self->P(42)));
            const auto& r = *reinterpret_cast<const RECT*>(lp);
            SetWindowPos(wnd,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);
            return 0;
        }
        case Handoff::StageMessage:
            self->SetLoading(static_cast<LoadStage>(wp));
            return 0;
        case WM_TIMER:
            if (wp == ProgressTimer && self->loading_) {
                const auto strip = self->ProgressStrip();
                InvalidateRect(wnd, &strip, FALSE);
                return 0;
            }
            break;
        case WM_ERASEBKGND: return TRUE;
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            const HDC dc = BeginPaint(wnd,&paint);
            self->Paint(dc);
            EndPaint(wnd,&paint);
            return 0;
        }
        case WM_VSCROLL:
            if (lp && reinterpret_cast<HWND>(lp) == self->controls_[RecentScroll]) {
                self->ScrollRecent(LOWORD(wp),HIWORD(wp));
                return 0;
            }
            break;
        case WM_MOUSEWHEEL: {
            POINT point{static_cast<short>(LOWORD(lp)),static_cast<short>(HIWORD(lp))};
            ScreenToClient(wnd,&point);
            if (PtInRect(&self->rects_[Recent],point) || PtInRect(&self->rects_[RecentScroll],point)) {
                self->WheelRecent(wp);
                return 0;
            }
            break;
        }
        case WM_COMMAND:
            self->Command(static_cast<Id>(LOWORD(wp)), HIWORD(wp));
            return 0;
        case WM_DRAWITEM:
            self->DrawItem(*reinterpret_cast<const DRAWITEMSTRUCT*>(lp));
            return TRUE;
        case WM_CTLCOLOREDIT:
            SetBkColor(reinterpret_cast<HDC>(wp),Button);
            SetTextColor(reinterpret_cast<HDC>(wp),Primary);
            return reinterpret_cast<LRESULT>(self->editBrush_);
        case WM_CTLCOLORLISTBOX:
            SetBkColor(reinterpret_cast<HDC>(wp),Panel);
            SetTextColor(reinterpret_cast<HDC>(wp),Primary);
            return reinterpret_cast<LRESULT>(self->listBrush_);
        }
        return DefWindowProcW(wnd,msg,wp,lp);
    }

    ProjectHubService hub_;
    std::vector<RecentProjectEntry> recents_;
    std::vector<std::wstring> recentHints_;
    bool chinese_ = false;
    HINSTANCE instance_ = nullptr;
    HWND window_ = nullptr;
    UINT dpi_ = 96;
    HFONT body_ = nullptr, bold_ = nullptr, title_ = nullptr, heading_ = nullptr;
    HBRUSH editBrush_ = nullptr, listBrush_ = nullptr;
    WNDPROC recentProc_ = nullptr, scrollbarProc_ = nullptr;
    int wheelDelta_ = 0;
    std::array<HWND, Last> controls_{};
    std::array<RECT, Last> rects_{};
    RECT canvas_{}, titleRect_{}, introRect_{}, left_{}, right_{}, leftTitle_{}, rightTitle_{}, recentTitle_{};
    RECT statusRect_{}, nameLabel_{}, folderLabel_{}, formHelp_{};
    Page page_ = Page::Home;
    Id kind_ = Blank2D;
    static constexpr UINT_PTR ProgressTimer = 1u;
    Handoff* handoff_ = nullptr;
    bool loading_ = false;
    std::wstring status_;
};

} // namespace aero_studio::startup
