// "Giới thiệu Én Key": native About window (Win32 + Direct2D/DirectWrite), created only when opened,
// one instance at a time, all text from AppInfo. Close: button "Đóng", title-bar X or Esc.
#include "about_window.hpp"
#include "i18n.hpp"

#include <windows.h>
#include <windowsx.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <commctrl.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "../common/app_info.hpp"
#include "website.hpp"
#include "resource.h"

namespace bgtv::app {
namespace {

constexpr wchar_t kClass[] = L"EnKey.About.v1";  // technical id
constexpr UINT32 kRed = AppInfo::PrimaryColorHex, kText = 0x202020, kSub = 0x606060, kMuted = 0x808080, kLine = 0xE5E5E5;
constexpr float kW = 420, kMinH = 520, kTitleH = 52;

template <class T>
void rel(T*& p) {
    if (p) {
        p->Release();
        p = nullptr;
    }
}

struct Line {
    std::wstring text;
    float size;
    DWRITE_FONT_WEIGHT weight;
    DWRITE_FONT_STYLE style;
    UINT32 color;
    float gap_before;
    std::vector<std::pair<UINT32, UINT32>> bold;  // ranges drawn bold
    std::pair<UINT32, UINT32> accent{0, 0};       // range drawn in the brand red
};

class About {
public:
    static About& get() {
        static About a;
        return a;
    }
    void show(HINSTANCE inst, HWND owner);

private:
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle(UINT, WPARAM, LPARAM);
    void build_lines();
    float layout(float width_dip);  // returns content height (DIP)
    bool device();
    void discard();
    void paint();
    void load_logo();
    float dip(int px) const { return px * 96.f / dpi_; }
    ID2D1SolidColorBrush* brush(UINT32 rgb);

    HWND hwnd_ = nullptr;
    HINSTANCE inst_ = nullptr;
    UINT dpi_ = 96;
    ID2D1Factory* d2d_ = nullptr;
    IDWriteFactory* dw_ = nullptr;
    ID2D1HwndRenderTarget* rt_ = nullptr;
    ID2D1Bitmap* logo_ = nullptr;
    std::vector<std::pair<UINT32, ID2D1SolidColorBrush*>> brushes_;
    std::vector<Line> lines_;
    std::vector<IDWriteTextLayout*> layouts_;
    std::vector<float> ys_;
    float divider_y_ = 0, button_y_ = 0, content_h_ = 0;
    D2D1_RECT_F close_x_{}, button_{}, link_{};
    int hover_ = 0, pressed_ = 0;  // 1 = X, 2 = Đóng, 3 = website link
    int focus_ = 0;                // keyboard focus: 0 none, 1 link, 2 Đóng (Tab cycles, Enter activates)
    bool tracking_ = false;
    HWND tip_ = nullptr;           // native tooltip for the link
    size_t web_line_ = 0;          // index of "Website: …" in lines_
    UINT32 web_start_ = 0, web_len_ = 0;
    void update_tooltip();
};

ID2D1SolidColorBrush* About::brush(UINT32 rgb) {
    for (auto& [k, b] : brushes_)
        if (k == rgb) return b;
    ID2D1SolidColorBrush* b = nullptr;
    rt_->CreateSolidColorBrush(D2D1::ColorF(((rgb >> 16) & 0xFF) / 255.f, ((rgb >> 8) & 0xFF) / 255.f, (rgb & 0xFF) / 255.f), &b);
    brushes_.push_back({rgb, b});
    return b;
}

void About::build_lines() {
    lines_.clear();
    const std::wstring brand = std::wstring(AppInfo::BrandFirst) + L" " + std::wstring(AppInfo::BrandSecond);
    Line b{brand, 32, DWRITE_FONT_WEIGHT_BOLD, DWRITE_FONT_STYLE_NORMAL, kText, 16};
    b.accent = {0, static_cast<UINT32>(AppInfo::BrandFirst.size())};  // "Én" red, "Key" #202020
    lines_.push_back(b);
    lines_.push_back({std::wstring(AppInfo::ProductSubtitle), 20, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, kText, 4});
    lines_.push_back({std::wstring(AppInfo::ProductDescription), 14, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, kSub, 10});
    lines_.push_back({L"Version " + std::wstring(AppInfo::Version), 13, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, kMuted, 4});
    lines_.push_back({std::wstring(AppInfo::Slogan), 16, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_ITALIC, kText, 18});
    // divider sits between the slogan and "Developed by"
    Line dev{L"Developed by " + std::wstring(AppInfo::Developer), 14, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, kText, 41};
    dev.bold = {{13, static_cast<UINT32>(AppInfo::Developer.size())}};
    lines_.push_back(dev);
    Line pow{L"Powered by " + std::wstring(AppInfo::TechnologyProvider), 14, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, kText, 8};
    pow.bold = {{11, static_cast<UINT32>(AppInfo::TechnologyProvider.size())}};
    lines_.push_back(pow);
    // "Website: bogotiengviet.com" — the domain part is a link (AppInfo::WebsiteDisplayName / WebsiteUrl)
    const std::wstring wl = L"Website:\u2003\u2002";  // em + en space: room for the globe icon before the domain
    web_start_ = static_cast<UINT32>(wl.size());
    web_len_ = static_cast<UINT32>(AppInfo::WebsiteDisplayName.size());
    Line web{wl + std::wstring(AppInfo::WebsiteDisplayName), 14, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, kText, 8};
    web.accent = {web_start_, web_len_};
    web_line_ = lines_.size();
    lines_.push_back(web);
    lines_.push_back({std::wstring(AppInfo::Copyright), 12, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, kMuted, 18});
    lines_.push_back({std::wstring(AppInfo::RightsReserved), 12, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, kMuted, 4});
}

float About::layout(float w) {
    for (auto* l : layouts_) rel(l);
    layouts_.clear();
    ys_.clear();
    float y = kTitleH + 28 + 76;  // logo 76 DIP
    for (size_t i = 0; i < lines_.size(); ++i) {
        const Line& ln = lines_[i];
        y += ln.gap_before;
        if (i == 5) divider_y_ = y - 21;
        IDWriteTextFormat* f = nullptr;
        IDWriteTextLayout* l = nullptr;
        dw_->CreateTextFormat(L"Segoe UI", nullptr, ln.weight, ln.style, DWRITE_FONT_STRETCH_NORMAL, ln.size, L"vi-VN", &f);
        if (f) {
            f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            f->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);  // never clip Vietnamese text: wrap instead
            dw_->CreateTextLayout(ln.text.c_str(), static_cast<UINT32>(ln.text.size()), f, w - 48, 1000.f, &l);
            f->Release();
        }
        if (l) {
            for (auto [s, n] : ln.bold) l->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, {s, n});
            DWRITE_TEXT_METRICS m{};
            l->GetMetrics(&m);
            ys_.push_back(y);
            if (i == web_line_) {  // clickable rect of the domain (plus the globe icon on its left)
                UINT32 cnt = 0;
                DWRITE_HIT_TEST_METRICS hm[4]{};
                if (SUCCEEDED(l->HitTestTextRange(web_start_, web_len_, 24, y, hm, 4, &cnt)) && cnt)
                    link_ = D2D1::RectF(hm[0].left - 20, hm[0].top - 2, hm[cnt - 1].left + hm[cnt - 1].width + 2, hm[0].top + hm[0].height + 2);
            }
            y += m.height;
        } else {
            ys_.push_back(y);
        }
        layouts_.push_back(l);
    }
    button_y_ = y + 24;
    return button_y_ + 40 + 24;
}

void About::load_logo() {
    rel(logo_);
    if (!rt_) return;
    HICON ic = static_cast<HICON>(LoadImageW(inst_, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 256, 256, LR_DEFAULTCOLOR));
    if (!ic) return;
    IWICImagingFactory* wic = nullptr;
    IWICBitmap* bmp = nullptr;
    IWICFormatConverter* conv = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) &&
        SUCCEEDED(wic->CreateBitmapFromHICON(ic, &bmp)) && SUCCEEDED(wic->CreateFormatConverter(&conv)) &&
        SUCCEEDED(conv->Initialize(bmp, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)))
        rt_->CreateBitmapFromWicBitmap(conv, nullptr, &logo_);
    rel(conv);
    rel(bmp);
    rel(wic);
    DestroyIcon(ic);
}

bool About::device() {
    if (rt_) return true;
    if (!d2d_) D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2d_);
    if (!dw_) DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&dw_));
    if (!d2d_ || !dw_) return false;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), static_cast<float>(dpi_), static_cast<float>(dpi_));
    if (FAILED(d2d_->CreateHwndRenderTarget(props, D2D1::HwndRenderTargetProperties(hwnd_, D2D1::SizeU(rc.right, rc.bottom)), &rt_))) return false;
    rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
    load_logo();
    return true;
}

void About::discard() {
    for (auto& [k, b] : brushes_) rel(b);
    brushes_.clear();
    rel(logo_);
    rel(rt_);
}

void About::paint() {
    if (!device()) return;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const float W = dip(rc.right), H = dip(rc.bottom);
    rt_->BeginDraw();
    rt_->Clear(D2D1::ColorF(1, 1, 1, 1));
    // title bar
    rt_->FillRectangle(D2D1::RectF(0, 0, W, kTitleH), brush(kRed));
    {  // small keyboard glyph + title
        const float x = 20, y = kTitleH / 2;
        rt_->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x, y - 7, x + 18, y + 7), 2, 2), brush(0xFFFFFF), 1.4f);
        for (int i = 0; i < 4; ++i) rt_->FillRectangle(D2D1::RectF(x + 3 + i * 3.4f, y - 3.5f, x + 4.6f + i * 3.4f, y - 2), brush(0xFFFFFF));
        rt_->FillRectangle(D2D1::RectF(x + 5, y + 2, x + 13, y + 3.5f), brush(0xFFFFFF));
        IDWriteTextFormat* f = nullptr;
        dw_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 16, L"vi-VN", &f);
        if (f) {
            f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            const std::wstring t = TR(L"Giới thiệu ") + std::wstring(AppInfo::BrandName);
            rt_->DrawTextW(t.c_str(), static_cast<UINT32>(t.size()), f, D2D1::RectF(48, 0, W - 56, kTitleH), brush(0xFFFFFF));
            f->Release();
        }
    }
    close_x_ = D2D1::RectF(W - 48, 6, W - 8, kTitleH - 6);
    if (hover_ == 1) rt_->FillRoundedRectangle(D2D1::RoundedRect(close_x_, 4, 4), brush(0xA80D26));
    {
        const float cx = (close_x_.left + close_x_.right) / 2, cy = (close_x_.top + close_x_.bottom) / 2;
        rt_->DrawLine(D2D1::Point2F(cx - 6, cy - 6), D2D1::Point2F(cx + 6, cy + 6), brush(0xFFFFFF), 1.6f);
        rt_->DrawLine(D2D1::Point2F(cx + 6, cy - 6), D2D1::Point2F(cx - 6, cy + 6), brush(0xFFFFFF), 1.6f);
    }
    // logo (the existing app icon as placeholder until an official logo is approved)
    const D2D1_RECT_F lr = D2D1::RectF(W / 2 - 38, kTitleH + 28, W / 2 + 38, kTitleH + 28 + 76);
    if (logo_) rt_->DrawBitmap(logo_, lr, 1.f, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    else rt_->FillRoundedRectangle(D2D1::RoundedRect(lr, 12, 12), brush(kRed));
    // text
    for (size_t i = 0; i < lines_.size() && i < layouts_.size(); ++i) {
        IDWriteTextLayout* l = layouts_[i];
        if (!l) continue;
        if (lines_[i].accent.second) l->SetDrawingEffect(brush(kRed), {lines_[i].accent.first, lines_[i].accent.second});
        if (i == web_line_) l->SetUnderline(hover_ == 3 || focus_ == 1, {web_start_, web_len_});  // underline on hover / focus
        rt_->DrawTextLayout(D2D1::Point2F(24, ys_[i]), l, brush(lines_[i].color), D2D1_DRAW_TEXT_OPTIONS_NONE);
    }
    if (link_.right > link_.left) {  // globe icon before the domain
        const float cx = link_.left + 8, cy = (link_.top + link_.bottom) / 2, r = 6.5f;
        ID2D1SolidColorBrush* b = brush(kRed);
        rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), b, 1.2f);
        rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r * 0.45f, r), b, 1.f);
        rt_->DrawLine(D2D1::Point2F(cx - r, cy), D2D1::Point2F(cx + r, cy), b, 1.f);
        rt_->DrawLine(D2D1::Point2F(cx - r * 0.85f, cy - r * 0.5f), D2D1::Point2F(cx + r * 0.85f, cy - r * 0.5f), b, 0.8f);
        rt_->DrawLine(D2D1::Point2F(cx - r * 0.85f, cy + r * 0.5f), D2D1::Point2F(cx + r * 0.85f, cy + r * 0.5f), b, 0.8f);
        if (focus_ == 1) rt_->DrawRoundedRectangle(D2D1::RoundedRect(link_, 3, 3), brush(0x0F6CBD), 1.2f);
    }
    rt_->DrawLine(D2D1::Point2F(32, divider_y_), D2D1::Point2F(W - 32, divider_y_), brush(kLine), 1.f);
    // button
    button_ = D2D1::RectF(W / 2 - 70, button_y_, W / 2 + 70, button_y_ + 40);
    rt_->FillRoundedRectangle(D2D1::RoundedRect(button_, 5, 5), brush(hover_ == 2 ? 0xA80D26 : kRed));
    if (focus_ == 2) rt_->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(button_.left - 3, button_.top - 3, button_.right + 3, button_.bottom + 3), 7, 7), brush(0x0F6CBD), 1.5f);
    {
        IDWriteTextFormat* f = nullptr;
        dw_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 16, L"vi-VN", &f);
        if (f) {
            f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            rt_->DrawTextW(TR(L"Đóng"), 4, f, button_, brush(0xFFFFFF));
            f->Release();
        }
    }
    rt_->DrawRectangle(D2D1::RectF(0.5f, 0.5f, W - 0.5f, H - 0.5f), brush(0xC8C8C8), 1.f);
    if (rt_->EndDraw() == D2DERR_RECREATE_TARGET) discard();
}

void About::show(HINSTANCE inst, HWND owner) {
    if (hwnd_ && IsWindow(hwnd_)) {  // one About at a time: bring it back
        ShowWindow(hwnd_, SW_SHOWNORMAL);
        SetForegroundWindow(hwnd_);
        return;
    }
    inst_ = inst;
    static bool reg = false;
    if (!reg) {
        WNDCLASSEXW wc{sizeof wc};
        wc.lpfnWndProc = proc;
        wc.hInstance = inst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(IDI_APP));
        wc.lpszClassName = kClass;
        wc.style = CS_DROPSHADOW;
        reg = RegisterClassExW(&wc) != 0;
    }
    if (!d2d_) D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2d_);
    if (!dw_) DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&dw_));
    if (!dw_) return;
    // DPI of the monitor that will host the window (owner's monitor, else the cursor's).
    POINT pt;
    GetCursorPos(&pt);
    HMONITOR mon = owner && IsWindowVisible(owner) ? MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST) : MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    UINT dx = 96, dy = 96;
    using Fn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
    if (HMODULE sh = LoadLibraryW(L"shcore.dll"))
        if (auto f = reinterpret_cast<Fn>(GetProcAddress(sh, "GetDpiForMonitor"))) f(mon, 0, &dx, &dy);
    dpi_ = dx;
    build_lines();
    content_h_ = std::max(kMinH, layout(kW));
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(mon, &mi);
    const int w = MulDiv(static_cast<int>(kW), dpi_, 96);
    const int h = std::min<int>(MulDiv(static_cast<int>(content_h_), dpi_, 96), mi.rcWork.bottom - mi.rcWork.top);
    const int x = mi.rcWork.left + (mi.rcWork.right - mi.rcWork.left - w) / 2, y = mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - h) / 2;
    const HWND own = owner && IsWindowVisible(owner) ? owner : nullptr;
    const std::wstring title = TR(L"Giới thiệu ") + std::wstring(AppInfo::BrandName);
    hwnd_ = CreateWindowExW(own ? 0 : WS_EX_APPWINDOW, kClass, title.c_str(), WS_POPUP | WS_SYSMENU, x, y, w, h, own, nullptr, inst, this);
    if (!hwnd_) return;
    focus_ = 0;
    tip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, 0, 0, 0, 0, hwnd_, nullptr, inst, nullptr);
    if (tip_) {
        TTTOOLINFOW ti{sizeof ti};
        ti.uFlags = TTF_SUBCLASS;
        ti.hwnd = hwnd_;
        ti.uId = 1;
        ti.lpszText = const_cast<wchar_t*>(TR(L"Truy cập website chính thức của Én Key"));
        SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&ti));
        update_tooltip();
    }
    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
}

void About::update_tooltip() {
    if (!tip_) return;
    TTTOOLINFOW ti{sizeof ti};
    ti.hwnd = hwnd_;
    ti.uId = 1;
    const float k = dpi_ / 96.f;
    ti.rect = {static_cast<LONG>(link_.left * k), static_cast<LONG>(link_.top * k), static_cast<LONG>(link_.right * k), static_cast<LONG>(link_.bottom * k)};
    SendMessageW(tip_, TTM_NEWTOOLRECTW, 0, reinterpret_cast<LPARAM>(&ti));
}

LRESULT CALLBACK About::proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    About& a = get();
    if (m == WM_NCCREATE) a.hwnd_ = h;
    if (h != a.hwnd_) return DefWindowProcW(h, m, wp, lp);
    return a.handle(m, wp, lp);
}

LRESULT About::handle(UINT m, WPARAM wp, LPARAM lp) {
    auto hit = [&](LPARAM l) {
        const float x = dip(GET_X_LPARAM(l)), y = dip(GET_Y_LPARAM(l));
        auto in = [&](const D2D1_RECT_F& r) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; };
        return in(close_x_) ? 1 : in(button_) ? 2 : in(link_) ? 3 : 0;
    };
    switch (m) {
        case WM_NCHITTEST: {
            POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(hwnd_, &p);
            const float x = dip(p.x), y = dip(p.y);
            if (y < kTitleH && !(x >= close_x_.left && x < close_x_.right)) return HTCAPTION;  // drag by the red title bar
            return HTCLIENT;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(hwnd_, &ps);
            paint();
            EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_MOUSEMOVE: {
            if (!tracking_) {
                TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, hwnd_, 0};
                tracking_ = TrackMouseEvent(&t) != FALSE;
            }
            const int h = hit(lp);
            if (h != hover_) {
                hover_ = h;
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            SetCursor(LoadCursorW(nullptr, h ? IDC_HAND : IDC_ARROW));
            return 0;
        }
        case WM_MOUSELEAVE:
            tracking_ = false;
            hover_ = 0;
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_LBUTTONDOWN: pressed_ = hit(lp); return 0;
        case WM_LBUTTONUP: {
            const int p = pressed_;
            pressed_ = 0;
            if (p && p == hit(lp)) {
                if (p == 3) OpenOfficialWebsite(hwnd_);  // explicit click only
                else DestroyWindow(hwnd_);               // X or "Đóng"
            }
            return 0;
        }
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) DestroyWindow(hwnd_);
            else if (wp == VK_TAB) {  // keyboard: link <-> Đóng
                focus_ = (GetKeyState(VK_SHIFT) < 0) ? (focus_ == 1 ? 2 : 1) : (focus_ == 1 ? 2 : 1);
                InvalidateRect(hwnd_, nullptr, FALSE);
            } else if (wp == VK_RETURN) {
                if (focus_ == 1) OpenOfficialWebsite(hwnd_);
                else if (focus_ == 2) DestroyWindow(hwnd_);
            }
            return 0;
        case WM_DPICHANGED: {
            dpi_ = HIWORD(wp);
            discard();
            layout(kW);
            update_tooltip();
            auto* r = reinterpret_cast<RECT*>(lp);
            SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_SIZE:
            if (rt_) rt_->Resize(D2D1::SizeU(LOWORD(lp), HIWORD(lp)));
            InvalidateRect(hwnd_, nullptr, FALSE);
            return 0;
        case WM_CLOSE: DestroyWindow(hwnd_); return 0;
        case WM_DESTROY:  // free everything created for the window: nothing stays alive in the background
            if (tip_) DestroyWindow(tip_);
            tip_ = nullptr;
            focus_ = 0;
            discard();
            for (auto* l : layouts_) rel(l);
            layouts_.clear();
            hwnd_ = nullptr;
            hover_ = pressed_ = 0;
            tracking_ = false;
            return 0;
        default: break;
    }
    return DefWindowProcW(hwnd_, m, wp, lp);
}

}  // namespace

void show_about_window(HINSTANCE inst, HWND owner) { About::get().show(inst, owner); }
HWND about_window_handle() { return FindWindowW(kClass, nullptr); }

}  // namespace bgtv::app
