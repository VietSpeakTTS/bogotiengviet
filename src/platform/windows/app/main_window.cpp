#include "main_window.hpp"
#include "i18n.hpp"

#include <commctrl.h>
#include <dwmapi.h>
#include <richedit.h>
#include <windowsx.h>

#include <imm.h>

#include "controller.hpp"
#include "dialogs.hpp"
#include "lessons.hpp"
#include "resource.h"
#include "screenshot/shot_module.hpp"
#include "../common/app_info.hpp"
#include "website.hpp"

namespace bgtv::app {
using namespace bgtv::ui;

namespace {
constexpr wchar_t kMainClass[] = L"BoGoTiengViet.Main.v1";
constexpr float kTitleH = 40, kTabsH = 64, kBtnW = 46;
constexpr int kOwnedEditSubclass = 7;

// ---- Diagnostic "engine directly" edit: OwnedPreview adapter, bypasses TSF/IME entirely ----
struct OwnedEdit {
    InputEngine eng;
    bool owned = false;
    DWORD owned_start = 0, owned_len = 0;
};

std::wstring get_wtext(HWND h) {
    int n = GetWindowTextLengthW(h);
    std::wstring s(static_cast<size_t>(n) + 1, L'\0');
    GetWindowTextW(h, s.data(), n + 1);
    s.resize(static_cast<size_t>(n));
    return s;
}
std::wstring w16(const std::u32string& s) {
    auto u = text::u32_to_u16(s);
    return std::wstring(u.begin(), u.end());
}

LRESULT CALLBACK owned_edit_proc(HWND h, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) {
    auto* st = reinterpret_cast<OwnedEdit*>(ref);
    auto apply = [&](const EditPlan& plan) {
        ApplyReceipt rc{plan.plan_id, {}, ApplyStatus::StateOnly};
        if (plan.edit == EditKind::ReplaceOwnedRange || plan.edit == EditKind::CommitOwnedRange) {
            DWORD s = 0, e = 0;
            SendMessageW(h, EM_GETSEL, reinterpret_cast<WPARAM>(&s), reinterpret_cast<LPARAM>(&e));
            std::wstring all = get_wtext(h);
            const std::wstring expected = w16(plan.expected_owned_text);
            DWORD start = st->owned ? st->owned_start : e, len = st->owned ? st->owned_len : 0;
            bool ok = s == e && e == start + len && start + len <= all.size() && all.substr(start, len) == expected;
            if (ok) {
                const std::wstring repl = w16(plan.replacement_nfc);
                SendMessageW(h, EM_SETSEL, start, start + len);
                SendMessageW(h, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(repl.c_str()));
                if (plan.edit == EditKind::CommitOwnedRange || repl.empty()) st->owned = false;
                else {
                    st->owned = true;
                    st->owned_start = start;
                    st->owned_len = static_cast<DWORD>(repl.size());
                }
                rc.status = ApplyStatus::Applied;
            } else {
                rc.status = ApplyStatus::RejectedStaleContext;
                st->owned = false;
            }
        }
        st->eng.resolve(rc);
    };
    switch (m) {
        case WM_CHAR: {
            EmptyMacros none;
            InputEvent ev;
            ev.context.can_verify_owned_range = true;
            const wchar_t c = static_cast<wchar_t>(wp);
            if (c == 0x08) ev.kind = EventKind::Backspace;
            else if (c == L' ') { ev.kind = EventKind::Boundary; ev.boundary = BoundaryKind::Space; }
            else if (c == L'\r') { ev.kind = EventKind::Boundary; ev.boundary = BoundaryKind::Enter; }
            else if (c >= 0x20) { ev.kind = EventKind::Text; ev.text = std::u32string(1, c); }
            else break;
            st->eng.set_sentence_start(SentenceStart::Unknown);
            ScopedMacros view(std::make_shared<const MacroTable>(std::vector<MacroEntry>{}), "", &st->eng.options());
            EditPlan plan = st->eng.prepare(ev, view);
            if (plan.disposition == Disposition::Consume) {
                apply(plan);
                return 0;
            }
            st->owned = false;
            st->eng.resolve({plan.plan_id, {}, ApplyStatus::StateOnly});
            break;
        }
        case WM_KEYDOWN:
            if (wp == VK_LEFT || wp == VK_RIGHT || wp == VK_UP || wp == VK_DOWN || wp == VK_HOME || wp == VK_END || wp == VK_DELETE) {
                st->eng.reset();
                st->owned = false;
            }
            break;
        case WM_LBUTTONDOWN:
        case WM_PASTE:
        case WM_KILLFOCUS:
            st->eng.reset();
            st->owned = false;
            break;
        case WM_NCDESTROY:
            RemoveWindowSubclass(h, owned_edit_proc, kOwnedEditSubclass);
            delete st;
            break;
        default: break;
    }
    return DefSubclassProc(h, m, wp, lp);
}

LRESULT CALLBACK composer_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
        case WM_CREATE: {
            HFONT f = CreateFontW(-18, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
            HWND e = CreateWindowExW(WS_EX_CLIENTEDGE, MSFTEDIT_CLASS, L"", WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_WANTRETURN | WS_VSCROLL,
                                     10, 10, 420, 120, h, reinterpret_cast<HMENU>(1), nullptr, nullptr);
            SendMessageW(e, WM_SETFONT, reinterpret_cast<WPARAM>(f), TRUE);
            SendMessageW(e, EM_SETTEXTMODE, TM_PLAINTEXT, 0);
            HFONT bf = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
            const wchar_t* labels[] = {TR(L"Sao chép Unicode"), TR(L"Xóa"), TR(L"Đóng")};
            for (int i = 0; i < 3; ++i) {
                HWND b = CreateWindowExW(0, L"BUTTON", labels[i], WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 10 + i * 140, 140, 130, 30, h,
                                         reinterpret_cast<HMENU>(static_cast<INT_PTR>(10 + i)), nullptr, nullptr);
                SendMessageW(b, WM_SETFONT, reinterpret_cast<WPARAM>(bf), TRUE);
            }
            SetFocus(e);
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == 10) {
                std::wstring t = get_wtext(GetDlgItem(h, 1));
                std::wstring out;
                for (wchar_t c : t)
                    if (c != L'\r') out.push_back(c);
                if (OpenClipboard(h)) {
                    EmptyClipboard();
                    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (out.size() + 1) * sizeof(wchar_t));
                    if (g) {
                        memcpy(GlobalLock(g), out.c_str(), (out.size() + 1) * sizeof(wchar_t));
                        GlobalUnlock(g);
                        if (!SetClipboardData(CF_UNICODETEXT, g)) GlobalFree(g);
                    }
                    CloseClipboard();
                    SetWindowTextW(h, TR(L"Soạn nổi — đã sao chép, hãy dán (Ctrl+V) vào ứng dụng đích"));
                } else {
                    SetWindowTextW(h, TR(L"Soạn nổi — clipboard đang bận, thử lại"));
                }
            } else if (LOWORD(wp) == 11) {
                SetWindowTextW(GetDlgItem(h, 1), L"");
            } else if (LOWORD(wp) == 12) {
                ShowWindow(h, SW_HIDE);
            }
            return 0;
        case WM_CLOSE:
            ShowWindow(h, SW_HIDE);
            return 0;
        default: break;
    }
    return DefWindowProcW(h, m, wp, lp);
}
}  // namespace

MainWindow& main_window() {
    static MainWindow w;
    return w;
}

bool MainWindow::create(HINSTANCE inst, bool show) {
    inst_ = inst;
    LoadLibraryExW(L"Msftedit.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    INITCOMMONCONTROLSEX icc{sizeof icc, ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES | ICC_BAR_CLASSES};
    InitCommonControlsEx(&icc);
    if (!r_.init()) return false;
    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = &MainWindow::wndproc;
    wc.hInstance = inst;
    wc.lpszClassName = kMainClass;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = controller().app_icon;
    wc.hIconSm = controller().app_icon;
    wc.style = CS_DBLCLKS;
    RegisterClassExW(&wc);
    WNDCLASSEXW cc{sizeof cc};
    cc.lpfnWndProc = composer_proc;
    cc.hInstance = inst;
    cc.lpszClassName = L"BoGoTiengViet.Composer";
    cc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    cc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    cc.hIcon = controller().app_icon;
    RegisterClassExW(&cc);

    POINT pt{};
    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(mon, &mi);
    UINT mdpi = 96;
    {
        HDC dc = GetDC(nullptr);
        mdpi = static_cast<UINT>(GetDeviceCaps(dc, LOGPIXELSY));
        ReleaseDC(nullptr, dc);
    }
    int w = MulDiv(1040, static_cast<int>(mdpi), 96), h = MulDiv(700, static_cast<int>(mdpi), 96);
    w = (std::min)(w, static_cast<int>(mi.rcWork.right - mi.rcWork.left));
    h = (std::min)(h, static_cast<int>(mi.rcWork.bottom - mi.rcWork.top));
    hwnd_ = CreateWindowExW(WS_EX_APPWINDOW | WS_EX_CONTROLPARENT, kMainClass, AppInfo::c(AppInfo::ProductName),
                            WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - w) / 2,
                            mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - h) / 2, w, h, nullptr, nullptr, inst, this);
    if (!hwnd_) return false;
    MARGINS m{0, 0, 1, 0};
    DwmExtendFrameIntoClientArea(hwnd_, &m);
    SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER);
    if (show) {
        ShowWindow(hwnd_, SW_SHOWNORMAL);
        UpdateWindow(hwnd_);
    }
    return true;
}

void MainWindow::bring_to_front() {
    if (IsIconic(hwnd_)) ShowWindow(hwnd_, SW_RESTORE);
    else ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
    refresh();
}

void MainWindow::show_page(int page, int section) {
    if (page < 0) {
        show_composer();
        return;
    }
    if (page != page_) scroll_ = 0;
    page_ = page;
    if (section >= 0) section_ = section;
    focus_ = -1;
    bring_to_front();
}

void MainWindow::show_composer() {
    if (!composer_) {
        composer_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"BoGoTiengViet.Composer", TR(L"Soạn nổi — gõ rồi Sao chép Unicode"),
                                    WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, CW_USEDEFAULT, CW_USEDEFAULT, 460, 230, nullptr, nullptr, inst_,
                                    nullptr);
    }
    ShowWindow(composer_, SW_SHOW);
    SetForegroundWindow(composer_);
    SetFocus(GetDlgItem(composer_, 1));
}

void MainWindow::refresh() {
    if (!hwnd_) return;
    layout();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::update_fonts() {
    if (font_) DeleteObject(font_);
    if (font_big_) DeleteObject(font_big_);
    if (font_small_) DeleteObject(font_small_);
    font_small_ = CreateFontW(-MulDiv(12, static_cast<int>(dpi_), 96), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                              L"Segoe UI");
    font_ = CreateFontW(-MulDiv(14, static_cast<int>(dpi_), 96), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                        L"Segoe UI");
    font_big_ = CreateFontW(-MulDiv(20, static_cast<int>(dpi_), 96), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                            CLEARTYPE_QUALITY, 0, L"Segoe UI");
    for (auto& [k, h] : natives_)
        SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>((k.find("test") != std::string::npos || k == "lesson_input") ? font_big_ : font_), TRUE);
}

// ---- widget helpers -------------------------------------------------------------------------
Widget& MainWindow::add(Kind k, float x, float y, float w, float h, const std::wstring& t) {
    Widget wd;
    wd.kind = k;
    wd.r = D2D1::RectF(x, y, x + w, y + h);
    wd.text = TR(t);  // central translation (covers strings from constant tables too)
    wd.focusable = k == Kind::Toggle || k == Kind::Segment || k == Kind::Checkbox || k == Kind::Radio || k == Kind::Button ||
                   k == Kind::LinkButton || k == Kind::Tab || k == Kind::NavItem;
    widgets_.push_back(std::move(wd));
    return widgets_.back();
}
Widget& MainWindow::label(float x, float y, float w, float h, const std::wstring& t, float size, bool bold, UINT32 c) {
    Widget& wd = add(Kind::Label, x, y, w, h, t);
    wd.size = size;
    wd.bold = bold;
    wd.fg = c;
    return wd;
}
Widget& MainWindow::check(float x, float y, float w, const std::wstring& t, bool on, std::function<void()> fn, const std::wstring& sub,
                          bool enabled) {
    Widget& wd = add(Kind::Checkbox, x, y, w, sub.empty() ? 30.f : 48.f, t);
    wd.checked = on;
    wd.on_click = std::move(fn);
    wd.sub = TR(sub);
    wd.enabled = enabled;
    return wd;
}
Widget& MainWindow::radio(float x, float y, float w, const std::wstring& t, bool on, std::function<void()> fn, const std::wstring& sub,
                          bool enabled) {
    Widget& wd = check(x, y, w, t, on, std::move(fn), sub, enabled);
    wd.kind = Kind::Radio;
    return wd;
}
Widget& MainWindow::button(float x, float y, float w, const std::wstring& t, std::function<void()> fn, bool primary, bool enabled) {
    Widget& wd = add(Kind::Button, x, y, w, 36, t);
    wd.on_click = std::move(fn);
    wd.primary = primary;
    wd.enabled = enabled;
    wd.size = 14;
    return wd;
}

int MainWindow::native_id(const std::string& key) {
    auto it = native_ids_.find(key);
    if (it != native_ids_.end()) return it->second;
    native_ids_[key] = next_id_;
    return next_id_++;
}

// A closed combo box must not change its value on mouse wheel (scrolling the page over a hotkey
// field silently changed settings): forward the wheel to the page instead.
static LRESULT CALLBACK combo_wheel_proc(HWND h, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
    if (m == WM_MOUSEWHEEL && !SendMessageW(h, CB_GETDROPPEDSTATE, 0, 0)) return SendMessageW(GetParent(h), m, wp, lp);
    return DefSubclassProc(h, m, wp, lp);
}

HWND MainWindow::native(const std::string& key, const wchar_t* cls, DWORD style, float x, float y, float w, float h, DWORD ex,
                        const wchar_t* text) {
    HWND hw = nullptr;
    auto it = natives_.find(key);
    if (it == natives_.end()) {
        hw = CreateWindowExW(ex, cls, text, WS_CHILD | style, 0, 0, 10, 10, hwnd_,
                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(native_id(key))), inst_, nullptr);
        SendMessageW(hw, WM_SETFONT,
                     reinterpret_cast<WPARAM>((key.find("test") != std::string::npos || key == "lesson_input") ? font_big_ : font_), TRUE);
        natives_[key] = hw;
        if (lstrcmpiW(cls, WC_COMBOBOX) == 0) SetWindowSubclass(hw, combo_wheel_proc, 0x57EE, 0);
        if (lstrcmpW(cls, MSFTEDIT_CLASS) == 0) {
            SendMessageW(hw, EM_SETTEXTMODE, TM_PLAINTEXT, 0);
            SendMessageW(hw, EM_SETEVENTMASK, 0, ENM_CHANGE | ENM_SELCHANGE);
        }
        if (key == "diag_owned") {
            auto* st = new OwnedEdit();
            st->eng.set_options(controller().st.opts);
            ImmAssociateContextEx(hw, nullptr, 0);  // this box tests the engine directly, never through an IME
            SetWindowSubclass(hw, owned_edit_proc, kOwnedEditSubclass, reinterpret_cast<DWORD_PTR>(st));
        }
    } else {
        hw = it->second;
    }
    used_.insert(key);
    const float top = content_top_ + y - scroll_;
    // Combo boxes are created with their drop-down height; only the closed field must fit.
    const float vis_h = lstrcmpiW(cls, WC_COMBOBOX) == 0 ? (std::min)(h, 36.f) : h;
    // Partially visible controls stay visible, clipped to the content area with a window region.
    const float bottom = top + vis_h, area_top = content_top_, area_bottom = content_top_ + view_h_;
    const bool visible = bottom > area_top + 1 && top < area_bottom - 1;
    SetWindowPos(hw, nullptr, px(x), px(top), px(w), px(h), SWP_NOZORDER | SWP_NOACTIVATE | (visible ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
    if (visible && (top < area_top || bottom > area_bottom)) {
        const int clip_top = (std::max)(0, px(area_top - top)), clip_bottom = (std::min)(px(vis_h), px(area_bottom - top));
        SetWindowRgn(hw, CreateRectRgn(0, clip_top, px(w), clip_bottom), TRUE);  // the system owns the region
    } else {
        SetWindowRgn(hw, nullptr, TRUE);
    }
    return hw;
}

void MainWindow::reset_natives() {
    for (auto& [k, h] : natives_)
        if (h) DestroyWindow(h);
    natives_.clear();
    native_ids_.clear();
    used_.clear();
    focus_ = -1;
    refresh();
}

std::wstring MainWindow::native_text(const std::string& key) {
    auto it = natives_.find(key);
    return it == natives_.end() ? std::wstring() : get_wtext(it->second);
}

void MainWindow::message(const std::wstring& t, UINT icon) { MessageBoxW(hwnd_, t.c_str(), AppInfo::c(AppInfo::ProductName), MB_OK | icon); }
bool MainWindow::confirm(const std::wstring& t) {
    return MessageBoxW(hwnd_, t.c_str(), AppInfo::c(AppInfo::ProductName), MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
}

// ---- chrome ---------------------------------------------------------------------------------
void MainWindow::build_chrome() {
    chrome_.clear();
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const float W = dip(rc.right), H = dip(rc.bottom);
    const wchar_t* names[] = {TR(L"Tổng quan"), TR(L"Kiểu gõ"), TR(L"Tập gõ"), TR(L"Gõ tắt"), TR(L"Ứng dụng"), TR(L"Cài đặt"), TR(L"Chụp ảnh")};
    static const Icon icons[] = {Icon::Home, Icon::Keyboard, Icon::Cap, Icon::Doc, Icon::Grid, Icon::Gear, Icon::Camera};
    constexpr int kTabCount = 7;  // 7th tab "Chụp ảnh" added on user request 2026-11-28
    const float tw = W / kTabCount;
    for (int i = 0; i < kTabCount; ++i) {
        Widget t;
        t.kind = Kind::Tab;
        t.r = D2D1::RectF(i * tw, kTitleH, (i + 1) * tw, kTitleH + kTabsH);
        t.text = names[i];
        t.icon = icons[i];
        t.size = 17;
        t.checked = page_ == i;
        t.focusable = true;
        t.on_click = [this, i] {
            if (i == kCapture) {  // the 'Chụp ảnh' tab is a quick-capture button; settings live in Cài đặt
                shot::ScreenshotModule::get().open_after(shot::SessionMode::Normal, 250);
                return;
            }
            if (page_ != i) scroll_ = 0;
            page_ = i;
            focus_ = -1;
            refresh();
            if (i == kApps) PostMessageW(hwnd_, WM_APP + 5, 0, 0);  // notice after the page is painted
        };
        chrome_.push_back(t);
    }
    {  // footer, right side: "Én Key V1.0.0  |  bogotiengviet.com" (domain clickable, brand red)
        const std::wstring pre = std::wstring(AppInfo::BrandName) + L" V" + std::wstring(AppInfo::Version) + L"  |  ";
        const std::wstring dom(AppInfo::WebsiteDisplayName);
        const float pw = r_.measure(pre, 13), dw = r_.measure(dom, 13);
        Widget t;
        t.kind = Kind::Custom;
        t.r = D2D1::RectF(W - 18 - pw - dw, H - footer_h_, W - 18, H);
        t.focusable = true;
        t.on_click = [this] { OpenOfficialWebsite(hwnd_); };
        const int idx = static_cast<int>(chrome_.size());
        t.paint = [this, pre, dom, pw, dw, idx](ID2D1RenderTarget*, const D2D1_RECT_F& r) {
            r_.text(pre, {r.left, r.top, r.left + pw + 2, r.bottom}, 13, color::kTextSub);
            r_.text(dom, {r.left + pw, r.top, r.right + 2, r.bottom}, 13, AppInfo::PrimaryColorHex);
            if (hover_ == idx || focus_ == idx) r_.line(r.left + pw, r.bottom - 9, r.left + pw + dw, r.bottom - 9, AppInfo::PrimaryColorHex, 1);
        };
        footer_link_ = idx;
        chrome_.push_back(t);
    }
}

void MainWindow::layout() {
    if (!hwnd_) return;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const float H = dip(rc.bottom);
    content_top_ = kTitleH + kTabsH + 1;
    view_h_ = H - content_top_ - footer_h_;
    widgets_.clear();
    used_.clear();
    build_chrome();
    const float top = 0;
    switch (page_) {
        case kHome: build_home(top); break;
        case kTyping: build_typing(top); break;
        case kLearn: build_learn(top); break;
        case kMacros: build_macros(top); break;
        case kApps: build_apps(top); break;
        default: build_settings(top); break;
    }
    content_h_ = 0;
    for (auto& w : widgets_) content_h_ = (std::max)(content_h_, w.r.bottom + 20);
    const float max_scroll = (std::max)(0.f, content_h_ - view_h_);
    if (scroll_ > max_scroll) {
        scroll_ = max_scroll;
        layout();
        return;
    }
    for (auto& [k, h] : natives_)
        if (!used_.count(k)) ShowWindow(h, SW_HIDE);
}

void MainWindow::paint() {
    PAINTSTRUCT ps;
    BeginPaint(hwnd_, &ps);
    if (!r_.ensure_target(hwnd_, dpi_)) {
        EndPaint(hwnd_, &ps);
        return;
    }
    auto* rt = r_.rt();
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const float W = dip(rc.right), H = dip(rc.bottom);
    rt->BeginDraw();
    rt->Clear(D2D1::ColorF(0xF3F4F6));
    // page content (scrolled, clipped)
    rt->PushAxisAlignedClip(D2D1::RectF(0, content_top_, W, H - footer_h_), D2D1_ANTIALIAS_MODE_ALIASED);
    rt->SetTransform(D2D1::Matrix3x2F::Translation(0, content_top_ - scroll_));
    for (size_t i = 0; i < widgets_.size(); ++i)
        r_.draw(widgets_[i], hover_ == static_cast<int>(1000 + i), pressed_ == static_cast<int>(1000 + i), focus_ == static_cast<int>(1000 + i));
    rt->SetTransform(D2D1::Matrix3x2F::Identity());
    rt->PopAxisAlignedClip();
    if (content_h_ > view_h_) {
        const float bar_h = view_h_ * view_h_ / content_h_, bar_y = content_top_ + (view_h_ - bar_h) * scroll_ / (content_h_ - view_h_);
        r_.fill({W - 6, bar_y, W - 2, bar_y + bar_h}, 0xB9BDC4, 2);
    }
    // title bar
    r_.fill({0, 0, W, kTitleH}, color::kRedDark);
    r_.icon(Icon::Keyboard, {14, 9, 40, 31}, 0xFFFFFF);
    r_.text(std::wstring(AppInfo::ProductName), {52, 0, W - 3 * kBtnW, kTitleH}, 15, 0xFFFFFF);
    POINT cur;
    GetCursorPos(&cur);
    ScreenToClient(hwnd_, &cur);
    const float cx = dip(cur.x), cy = dip(cur.y);
    for (int b = 0; b < 3; ++b) {
        const float x0 = W - (3 - b) * kBtnW;
        const bool hov = cy >= 0 && cy < kTitleH && cx >= x0 && cx < x0 + kBtnW;
        if (hov) r_.fill({x0, 0, x0 + kBtnW, kTitleH}, b == 2 ? 0xE81123 : 0xFFFFFF, 0, b == 2 ? 1.f : 0.18f);
        const float mx = x0 + kBtnW / 2, my = kTitleH / 2;
        if (b == 0) r_.line(mx - 6, my, mx + 6, my, 0xFFFFFF, 1.2f);
        if (b == 1) {
            if (IsZoomed(hwnd_)) {
                r_.stroke({mx - 6, my - 4, mx + 4, my + 6}, 0xFFFFFF, 0, 1.2f);
                r_.line(mx - 4, my - 6, mx + 6, my - 6, 0xFFFFFF, 1.2f);
                r_.line(mx + 6, my - 6, mx + 6, my + 4, 0xFFFFFF, 1.2f);
            } else {
                r_.stroke({mx - 6, my - 6, mx + 6, my + 6}, 0xFFFFFF, 0, 1.2f);
            }
        }
        if (b == 2) {
            r_.line(mx - 6, my - 6, mx + 6, my + 6, 0xFFFFFF, 1.2f);
            r_.line(mx + 6, my - 6, mx - 6, my + 6, 0xFFFFFF, 1.2f);
        }
    }
    // tabs
    r_.fill({0, kTitleH, W, kTitleH + kTabsH}, color::kSurface);
    r_.line(0, kTitleH + kTabsH + 0.5f, W, kTitleH + kTabsH + 0.5f, color::kLine);
    for (size_t i = 0; i < chrome_.size(); ++i)
        if (static_cast<int>(i) != footer_link_)
            r_.draw(chrome_[i], hover_ == static_cast<int>(i), pressed_ == static_cast<int>(i), focus_ == static_cast<int>(i));
    // footer
    auto& st = controller().st;
    r_.fill({0, H - footer_h_, W, H}, color::kSurface);
    r_.line(0, H - footer_h_ + 0.5f, W, H - footer_h_ + 0.5f, color::kLine);
    r_.icon(Icon::File, {18, H - footer_h_ + 8, 38, H - 8}, color::kText);
    r_.text(L"Unicode NFC", {46, H - footer_h_, 200, H}, 14, color::kText);
    r_.line(190, H - footer_h_ + 8, 190, H - 8, color::kLine);
    r_.icon(Icon::Keyboard, {204, H - footer_h_ + 8, 230, H - 8}, color::kText);
    const std::wstring hk = st.general.toggle == ToggleHotkey::AltZ ? L"Alt + Z" : st.general.toggle == ToggleHotkey::None ? TR(L"Không dùng phím tắt") : L"Ctrl + Shift";
    r_.text(hk, {240, H - footer_h_, 420, H}, 14, color::kText);
    std::wstring warn;
    if (!st.db_error.empty()) warn = TR(L"⚠ ") + st.db_error;
    else if (st.tip.x64_code != 0) warn = TR(L"⚠ Bộ gõ chưa được đăng ký với Windows (chạy Setup hoặc bgtv_register).");
    else if (!st.tip.enabled_for_user) warn = TR(L"⚠ Chưa thêm ") + std::wstring(AppInfo::BrandName) + TR(L" vào danh sách bàn phím Windows.");
    const float link_left = footer_link_ >= 0 && footer_link_ < static_cast<int>(chrome_.size()) ? chrome_[footer_link_].r.left : W;
    if (!warn.empty()) r_.text(warn, {430, H - footer_h_, link_left - 12, H}, 13, color::kWarn);
    if (footer_link_ >= 0 && footer_link_ < static_cast<int>(chrome_.size()))
        r_.draw(chrome_[footer_link_], hover_ == footer_link_, pressed_ == footer_link_, focus_ == footer_link_);
    HRESULT hr = rt->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) r_.discard();
    EndPaint(hwnd_, &ps);
}

int MainWindow::hit(float x, float y) const {
    for (size_t i = 0; i < chrome_.size(); ++i) {
        const auto& r = chrome_[i].r;
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return static_cast<int>(i);
    }
    if (y < content_top_ || y >= content_top_ + view_h_) return -1;
    const float py = y - content_top_ + scroll_;
    for (size_t i = widgets_.size(); i-- > 0;) {
        const auto& w = widgets_[i];
        if (!w.on_click || !w.enabled) continue;
        if (x >= w.r.left && x < w.r.right && py >= w.r.top && py < w.r.bottom) return static_cast<int>(1000 + i);
    }
    return -1;
}

void MainWindow::activate(int idx) {
    std::function<void()> fn;
    if (idx >= 1000 && static_cast<size_t>(idx - 1000) < widgets_.size()) fn = widgets_[static_cast<size_t>(idx - 1000)].on_click;
    else if (idx >= 0 && static_cast<size_t>(idx) < chrome_.size()) fn = chrome_[static_cast<size_t>(idx)].on_click;
    if (fn) fn();
}

LRESULT CALLBACK MainWindow::wndproc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    MainWindow* self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(h, GWLP_USERDATA));
    if (m == WM_NCCREATE) {
        self = static_cast<MainWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = h;
        self->dpi_ = GetDpiForWindow(h);
        self->update_fonts();
    }
    return self ? self->handle(m, wp, lp) : DefWindowProcW(h, m, wp, lp);
}

LRESULT MainWindow::handle(UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
        case WM_NCCALCSIZE:
            if (wp) {
                auto* p = reinterpret_cast<NCCALCSIZE_PARAMS*>(lp);
                if (IsZoomed(hwnd_)) {
                    const int f = GetSystemMetricsForDpi(SM_CXFRAME, dpi_) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi_);
                    p->rgrc[0].left += f;
                    p->rgrc[0].right -= f;
                    p->rgrc[0].top += f;
                    p->rgrc[0].bottom -= f;
                }
                return 0;
            }
            break;
        case WM_NCHITTEST: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(hwnd_, &pt);
            RECT rc;
            GetClientRect(hwnd_, &rc);
            const int b = px(6);
            if (!IsZoomed(hwnd_)) {
                const bool l = pt.x < b, r = pt.x >= rc.right - b, t = pt.y < b, bt = pt.y >= rc.bottom - b;
                if (t && l) return HTTOPLEFT;
                if (t && r) return HTTOPRIGHT;
                if (bt && l) return HTBOTTOMLEFT;
                if (bt && r) return HTBOTTOMRIGHT;
                if (l) return HTLEFT;
                if (r) return HTRIGHT;
                if (t) return HTTOP;
                if (bt) return HTBOTTOM;
            }
            if (dip(pt.y) < kTitleH && dip(pt.x) < dip(rc.right) - 3 * kBtnW) return HTCAPTION;
            return HTCLIENT;
        }
        case WM_NCRBUTTONUP:
            if (wp == HTCAPTION) {
                HMENU sys = GetSystemMenu(hwnd_, FALSE);
                int cmd = TrackPopupMenu(sys, TPM_RETURNCMD, GET_X_LPARAM(lp), GET_Y_LPARAM(lp), 0, hwnd_, nullptr);
                if (cmd) PostMessageW(hwnd_, WM_SYSCOMMAND, cmd, 0);
                return 0;
            }
            break;
        case WM_GETMINMAXINFO: {
            auto* mm = reinterpret_cast<MINMAXINFO*>(lp);
            mm->ptMinTrackSize.x = px(800);
            mm->ptMinTrackSize.y = px(560);
            return 0;
        }
        case WM_DPICHANGED: {
            dpi_ = HIWORD(wp);
            update_fonts();
            auto* r = reinterpret_cast<RECT*>(lp);
            SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            refresh();
            return 0;
        }
        case WM_SIZE:
            if (wp != SIZE_MINIMIZED) refresh();
            return 0;
        case WM_PAINT:
            paint();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEMOVE: {
            if (!tracking_) {
                TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, hwnd_, 0};
                TrackMouseEvent(&t);
                tracking_ = true;
            }
            int h = hit(dip(GET_X_LPARAM(lp)), dip(GET_Y_LPARAM(lp)));
            static bool in_title = false;
            const bool title = dip(GET_Y_LPARAM(lp)) < kTitleH;
            if (h != hover_ || title || in_title) {
                hover_ = h;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            in_title = title;
            SetCursor(LoadCursorW(nullptr, h >= 0 ? IDC_HAND : IDC_ARROW));
            return 0;
        }
        case WM_MOUSELEAVE:
            tracking_ = false;
            hover_ = -1;
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_LBUTTONDOWN:
            SetFocus(hwnd_);
            pressed_ = hit(dip(GET_X_LPARAM(lp)), dip(GET_Y_LPARAM(lp)));
            SetCapture(hwnd_);
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_LBUTTONUP: {
            ReleaseCapture();
            const float x = dip(GET_X_LPARAM(lp)), y = dip(GET_Y_LPARAM(lp));
            RECT rc;
            GetClientRect(hwnd_, &rc);
            const float W = dip(rc.right);
            if (y < kTitleH && x >= W - 3 * kBtnW) {
                const int b = static_cast<int>((x - (W - 3 * kBtnW)) / kBtnW);
                if (b == 0) ShowWindow(hwnd_, SW_MINIMIZE);
                else if (b == 1) ShowWindow(hwnd_, IsZoomed(hwnd_) ? SW_RESTORE : SW_MAXIMIZE);
                else PostMessageW(hwnd_, WM_CLOSE, 0, 0);
                pressed_ = -1;
                return 0;
            }
            int h = hit(x, y);
            const int was = pressed_;
            pressed_ = -1;
            if (h >= 0 && h == was) {
                focus_ = h;
                activate(h);
            }
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            const float delta = -static_cast<float>(GET_WHEEL_DELTA_WPARAM(wp)) / WHEEL_DELTA * 60.f;
            const float max_scroll = (std::max)(0.f, content_h_ - view_h_);
            const float ns = (std::min)(max_scroll, (std::max)(0.f, scroll_ + delta));
            if (ns != scroll_) {
                scroll_ = ns;
                refresh();
            }
            return 0;
        }
        case WM_KEYDOWN: {
            const int total = static_cast<int>(chrome_.size() + widgets_.size());
            auto idx_of = [&](int k) { return k < static_cast<int>(chrome_.size()) ? k : 1000 + (k - static_cast<int>(chrome_.size())); };
            auto pos_of = [&](int idx) { return idx >= 1000 ? static_cast<int>(chrome_.size()) + idx - 1000 : idx; };
            auto focusable = [&](int k) {
                if (k < static_cast<int>(chrome_.size())) return true;
                const auto& w = widgets_[static_cast<size_t>(k - static_cast<int>(chrome_.size()))];
                return w.focusable && w.enabled && static_cast<bool>(w.on_click);
            };
            if (wp == VK_TAB && total > 0) {
                const bool back = GetKeyState(VK_SHIFT) < 0;
                int k = focus_ < 0 ? (back ? 0 : -1) : pos_of(focus_);
                for (int n = 0; n < total; ++n) {
                    k = (k + (back ? total - 1 : 1)) % total;
                    if (focusable(k)) break;
                }
                focus_ = idx_of(k);
                if (focus_ >= 1000) {  // keep focused widget visible
                    const auto& w = widgets_[static_cast<size_t>(focus_ - 1000)];
                    if (w.r.top < scroll_) scroll_ = (std::max)(0.f, w.r.top - 10);
                    if (w.r.bottom > scroll_ + view_h_) scroll_ = w.r.bottom - view_h_ + 10;
                    layout();
                }
                InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
            if ((wp == VK_SPACE || wp == VK_RETURN) && focus_ >= 0) {
                activate(focus_);
                return 0;
            }
            if (wp == VK_ESCAPE) {
                focus_ = -1;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            break;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == 0xBEEF) {  // tray: exit completely
                controller().shutdown();
                if (composer_) DestroyWindow(composer_);
                DestroyWindow(hwnd_);
                PostQuitMessage(0);
                return 0;
            }
            on_command(LOWORD(wp), HIWORD(wp), reinterpret_cast<HWND>(lp));
            return 0;
        case WM_NOTIFY:
            on_notify(reinterpret_cast<NMHDR*>(lp));
            return 0;
        case WM_MEASUREITEM: {
            auto* mi = reinterpret_cast<MEASUREITEMSTRUCT*>(lp);
            if (mi->CtlType == ODT_LISTBOX) {
                mi->itemHeight = static_cast<UINT>(px(56));
                return TRUE;
            }
            break;
        }
        case WM_DRAWITEM: {
            auto* di = reinterpret_cast<DRAWITEMSTRUCT*>(lp);
            if (di->CtlType == ODT_LISTBOX && natives_.count("lesson_list") && di->hwndItem == natives_["lesson_list"]) {
                draw_lesson_item(di);
                return TRUE;
            }
            break;
        }
        case WM_APP + 5:
            show_apps_hint();
            return 0;
        case WM_HSCROLL:
            if (lp) on_hscroll(reinterpret_cast<HWND>(lp));
            return 0;
        case WM_TIMER:
            if (wp == 78) {  // lesson stopwatch: repaint only, no relayout
                InvalidateRect(hwnd_, nullptr, FALSE);
                return 0;
            }
            if (wp == 77) {  // debounced persist + publish of the suggestion-bar style
                KillTimer(hwnd_, 77);
                controller().save_teacher_style(controller().st.teacher_style);
                return 0;
            }
            break;
        case WM_CTLCOLORSTATIC: {
            SetBkColor(reinterpret_cast<HDC>(wp), RGB(255, 255, 255));
            return reinterpret_cast<LRESULT>(GetStockObject(WHITE_BRUSH));
        }
        case WM_CLOSE: {
            auto& c = controller();
            if (c.st.general.minimize_to_tray) {
                ShowWindow(hwnd_, SW_HIDE);
                if (!c.st.general.tray_notice_shown) {
                    c.notify(std::wstring(AppInfo::BrandName) + TR(L" vẫn đang chạy"), TR(L"Cửa sổ đã thu về khay hệ thống. Chọn \"Thoát hoàn toàn\" trong menu khay để dừng hẳn."));
                    auto g = c.st.general;
                    g.tray_notice_shown = true;
                    c.save_general(g);
                }
            } else {
                PostMessageW(hwnd_, WM_COMMAND, 0xBEEF, 0);
            }
            return 0;
        }
        default: break;
    }
    return DefWindowProcW(hwnd_, m, wp, lp);
}

void MainWindow::draw_lesson_item(const DRAWITEMSTRUCT* di) {
    if (di->itemID == static_cast<UINT>(-1)) return;
    const auto& ls = lessons();
    if (di->itemID >= ls.size()) return;
    const auto& l = ls[di->itemID];
    std::wstring best = TR(L"Chưa luyện");
    for (auto& s : controller().st.lessons)
        if (s.lesson_id == l.id)
            best = TR(L"Tốt nhất: ") + std::to_wstring(static_cast<int>(s.best_accuracy * 100 + 0.5)) + L"%, " +
                   std::to_wstring(static_cast<int>(s.best_wpm + 0.5)) + TR(L" WPM · ") + std::to_wstring(s.runs) + TR(L" lần");
    const bool sel = (di->itemState & ODS_SELECTED) != 0;
    HDC dc = di->hDC;
    RECT rc = di->rcItem;
    HBRUSH bg = CreateSolidBrush(sel ? RGB(0xFF, 0xF0, 0xF3) : RGB(0xFF, 0xFF, 0xFF));
    FillRect(dc, &rc, bg);
    DeleteObject(bg);
    if (sel) {
        RECT bar{rc.left, rc.top + px(8), rc.left + px(3), rc.bottom - px(8)};
        HBRUSH red = CreateSolidBrush(RGB(0xC6, 0x00, 0x24));
        FillRect(dc, &bar, red);
        DeleteObject(red);
    }
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ old = SelectObject(dc, font_);
    SetTextColor(dc, sel ? RGB(0xC6, 0x00, 0x24) : RGB(0x16, 0x17, 0x19));
    RECT t{rc.left + px(14), rc.top + px(7), rc.right - px(6), rc.top + px(30)};
    DrawTextW(dc, l.title.c_str(), -1, &t, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, font_small_);
    SetTextColor(dc, RGB(0x5E, 0x62, 0x6A));
    RECT s{rc.left + px(14), rc.top + px(31), rc.right - px(6), rc.bottom - px(4)};
    DrawTextW(dc, best.c_str(), -1, &s, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, old);
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(0xE6, 0xE8, 0xEB));
    HGDIOBJ op = SelectObject(dc, pen);
    MoveToEx(dc, rc.left + px(10), rc.bottom - 1, nullptr);
    LineTo(dc, rc.right - px(10), rc.bottom - 1);
    SelectObject(dc, op);
    DeleteObject(pen);
    if (di->itemState & ODS_FOCUS) DrawFocusRect(dc, &rc);
}

void MainWindow::show_apps_hint() {
    auto& c = controller();
    if (c.st.general.apps_hint_hidden) return;
    TASKDIALOGCONFIG td{sizeof td};
    td.hwndParent = hwnd_;
    td.hInstance = inst_;
    td.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
    td.dwCommonButtons = TDCBF_OK_BUTTON;
    td.pszWindowTitle = AppInfo::c(AppInfo::ProductName);
    td.pszMainIcon = TD_INFORMATION_ICON;
    td.pszMainInstruction = TR(L"Cấu hình riêng cho từng ứng dụng");
    td.pszContent = TR(L"Nhấn Ctrl + Alt + U khi đang ở một ứng dụng để mở cấu hình riêng cho ứng dụng đó.\n\n"
                    L"Ví dụ: đang gõ trong Chrome, nhấn Ctrl + Alt + U → phần mềm mở hồ sơ của Chrome để bạn bật/tắt tiếng Việt, "
                    L"chọn kiểu gõ hoặc loại trừ bộ gõ chỉ riêng cho Chrome.");
    td.pszVerificationText = TR(L"Không hiện lại thông báo này");
    BOOL dont_show = FALSE;
    if (SUCCEEDED(TaskDialogIndirect(&td, nullptr, nullptr, &dont_show)) && dont_show) {
        auto g = c.st.general;
        g.apps_hint_hidden = true;
        c.save_general(g);
    }
}

void MainWindow::open_profile_for_foreground(HWND fg) {
    std::wstring path;
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    if (pid && pid != GetCurrentProcessId()) {
        if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
            wchar_t buf[MAX_PATH * 2];
            DWORD n = ARRAYSIZE(buf);
            if (QueryFullProcessImageNameW(p, 0, buf, &n)) path = buf;
            CloseHandle(p);
        }
    }
    show_page(kApps);
    if (path.empty()) return;
    const std::wstring exe = path.substr(path.find_last_of(L'\\') + 1);
    auto& c = controller();
    ProfileRow row;
    bool found = false;
    for (auto& p : c.st.profiles)
        if (normalize_match_key(p.p.match_kind, p.p.match_value) == normalize_match_key(p.p.match_kind, p.p.match_kind == MatchKind::ExeName ? exe : path)) {
            row = p;
            found = true;
        }
    if (!found) {
        row.p.display_name = exe;
        row.p.match_kind = MatchKind::ExeName;
        row.p.match_value = exe;
    }
    if (edit_profile_dialog(hwnd_, row)) c.publish();
}

}  // namespace bgtv::app
