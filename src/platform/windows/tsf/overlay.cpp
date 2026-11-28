#include "overlay.h"

#include <algorithm>
#include <cmath>

#include "text_service.h"

namespace bgtv::win {
namespace {
constexpr wchar_t kClass[] = L"BoGoTiengViet.TeacherBar.v2";

std::wstring w(const std::u32string& s) {
    auto u = text::u32_to_u16(s);
    return std::wstring(u.begin(), u.end());
}

// DPI to render with, matching how the host interprets screen coordinates:
// per-monitor aware hosts get the monitor DPI, system-aware the system DPI, unaware 96.
UINT render_dpi(HMONITOR mon) {
    DPI_AWARENESS a = GetAwarenessFromDpiAwarenessContext(GetThreadDpiAwarenessContext());
    if (a == DPI_AWARENESS_UNAWARE) return 96;
    if (a == DPI_AWARENESS_SYSTEM_AWARE) return GetDpiForSystem();
    using Fn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
    static Fn fn = [] {
        HMODULE m = LoadLibraryExW(L"shcore.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        return m ? reinterpret_cast<Fn>(GetProcAddress(m, "GetDpiForMonitor")) : nullptr;
    }();
    UINT x = 96, y = 96;
    if (fn && SUCCEEDED(fn(mon, 0 /*MDT_EFFECTIVE_DPI*/, &x, &y))) return y;
    return GetDpiForSystem();
}
}  // namespace

TeacherOverlay::TeacherOverlay() = default;
TeacherOverlay::~TeacherOverlay() {
    if (hwnd_) DestroyWindow(hwnd_);
}

void TeacherOverlay::ensure_window() {
    if (hwnd_) return;
    WNDCLASSEXW wc{sizeof wc};
    if (!GetClassInfoExW(g_module, kClass, &wc)) {
        wc = WNDCLASSEXW{sizeof wc};
        wc.lpfnWndProc = &TeacherOverlay::wndproc;
        wc.hInstance = g_module;
        wc.lpszClassName = kClass;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        RegisterClassExW(&wc);
    }
    // Layered + transparent to the mouse + never activated: the bar can never take focus or a click.
    hwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kClass, L"",
                            WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, g_module, nullptr);
}

void TeacherOverlay::show(const RECT& caret, const std::vector<Suggestion>& chips, const TeacherStyle& style) {
    if (chips.empty() || IsRectEmpty(&caret)) {
        hide();
        return;
    }
    ensure_window();
    if (!hwnd_) return;
    std::vector<TeacherCell> cells;
    for (const auto& c : chips) cells.push_back(make_cell(w(c.result), w(c.full_formula)));
    HMONITOR mon = MonitorFromRect(&caret, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(mon, &mi);
    const UINT dpi = render_dpi(mon);
    const float scale = dpi / 96.f;
    const float margin = 8;
    const float max_w = std::max(120.f, (mi.rcWork.right - mi.rcWork.left) / scale - 2 * margin);
    TeacherLayout lay = painter_.layout(style, cells, max_w);  // wraps into rows when the text is large
    const int bw = static_cast<int>(std::ceil(lay.width * scale)) + 1, bh = static_cast<int>(std::ceil(lay.height * scale)) + 1;
    const int off = static_cast<int>(7 * scale);
    int x = caret.left;
    int y = caret.top - bh - off;                                  // prefer above the caret
    if (y < mi.rcWork.top) y = caret.bottom + off;                 // not enough room: below
    if (y + bh > mi.rcWork.bottom) y = mi.rcWork.bottom - bh;      // never leave the work area
    if (y < mi.rcWork.top) y = mi.rcWork.top;
    if (x + bw > mi.rcWork.right) x = mi.rcWork.right - bw;
    if (x < mi.rcWork.left) x = mi.rcWork.left;
    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, bw, bh, SWP_NOACTIVATE);
    if (painter_.present_layered(hwnd_, POINT{x, y}, dpi, style, cells, lay))
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    else
        hide();
}

void TeacherOverlay::hide() {
    if (hwnd_ && IsWindowVisible(hwnd_)) ShowWindow(hwnd_, SW_HIDE);
}

LRESULT CALLBACK TeacherOverlay::wndproc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    return DefWindowProcW(h, m, wp, lp);
}

}  // namespace bgtv::win
