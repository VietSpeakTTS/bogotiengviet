#include "langbar.h"

#include <ctffunc.h>
#include <olectl.h>

#include "../common/bgtv_win.h"
#include "text_service.h"

namespace bgtv::win {
namespace {

// Draws a small "VI"/"EN" badge icon at runtime (no third-party artwork).
HICON make_badge(bool vn) {
    const int sz = GetSystemMetrics(SM_CXSMICON) > 0 ? GetSystemMetrics(SM_CXSMICON) : 16;
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = sz;
    bi.bmiHeader.biHeight = -sz;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP color = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(dc, color);
    RECT rc{0, 0, sz, sz};
    HBRUSH bg = CreateSolidBrush(vn ? RGB(0xC6, 0x00, 0x24) : RGB(0x5E, 0x62, 0x6A));
    FillRect(dc, &rc, bg);
    DeleteObject(bg);
    HFONT f = CreateFontW(-(sz * 11 / 16), 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
    HGDIOBJ of = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    DrawTextW(dc, vn ? L"VI" : L"EN", 2, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, of);
    DeleteObject(f);
    SelectObject(dc, old);
    // Opaque alpha for every pixel.
    auto* px = static_cast<DWORD*>(bits);
    for (int i = 0; i < sz * sz; ++i) px[i] |= 0xFF000000;
    HBITMAP mask = CreateBitmap(sz, sz, 1, 1, nullptr);
    ICONINFO ii{TRUE, 0, 0, mask, color};
    HICON icon = CreateIconIndirect(&ii);
    DeleteObject(mask);
    DeleteObject(color);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    return icon;
}

}  // namespace

LangBarButton* LangBarButton::create(TextService* ts, ITfThreadMgr* tm) {
    auto* b = new LangBarButton(ts);
    b->vn_ = ts->vietnamese_on();
    ITfLangBarItemMgr* mgr = nullptr;
    if (tm && SUCCEEDED(tm->QueryInterface(IID_ITfLangBarItemMgr, reinterpret_cast<void**>(&mgr)))) {
        b->added_ = SUCCEEDED(mgr->AddItem(b));
        mgr->Release();
    }
    return b;
}

void LangBarButton::remove(ITfThreadMgr* tm) {
    ITfLangBarItemMgr* mgr = nullptr;
    if (added_ && tm && SUCCEEDED(tm->QueryInterface(IID_ITfLangBarItemMgr, reinterpret_cast<void**>(&mgr)))) {
        mgr->RemoveItem(this);
        mgr->Release();
    }
    added_ = false;
    ts_ = nullptr;
}

LangBarButton::~LangBarButton() {
    if (sink_) sink_->Release();
}

void LangBarButton::refresh(bool vn) {
    vn_ = vn;
    if (sink_) sink_->OnUpdate(TF_LBI_ICON | TF_LBI_TEXT | TF_LBI_TOOLTIP);
}

STDMETHODIMP LangBarButton::QueryInterface(REFIID riid, void** ppv) {
    if (!ppv) return E_INVALIDARG;
    *ppv = nullptr;
    if (riid == IID_IUnknown || riid == IID_ITfLangBarItem || riid == IID_ITfLangBarItemButton)
        *ppv = static_cast<ITfLangBarItemButton*>(this);
    else if (riid == IID_ITfSource)
        *ppv = static_cast<ITfSource*>(this);
    if (!*ppv) return E_NOINTERFACE;
    AddRef();
    return S_OK;
}
STDMETHODIMP_(ULONG) LangBarButton::AddRef() { return static_cast<ULONG>(++ref_); }
STDMETHODIMP_(ULONG) LangBarButton::Release() {
    long r = --ref_;
    if (!r) delete this;
    return static_cast<ULONG>(r);
}

STDMETHODIMP LangBarButton::GetInfo(TF_LANGBARITEMINFO* info) {
    if (!info) return E_INVALIDARG;
    info->clsidService = CLSID_TextService;
    info->guidItem = GUID_LBI_INPUTMODE;
    info->dwStyle = TF_LBI_STYLE_BTN_BUTTON | TF_LBI_STYLE_SHOWNINTRAY;
    info->ulSort = 0;
    lstrcpynW(info->szDescription, L"Chế độ gõ tiếng Việt", TF_LBI_DESC_MAXLEN);
    return S_OK;
}
STDMETHODIMP LangBarButton::GetStatus(DWORD* status) {
    if (!status) return E_INVALIDARG;
    *status = 0;
    return S_OK;
}
STDMETHODIMP LangBarButton::GetTooltipString(BSTR* tip) {
    if (!tip) return E_INVALIDARG;
    *tip = SysAllocString(vn_ ? L"Tiếng Việt đang bật — bấm để chuyển sang tiếng Anh"
                              : L"Tiếng Việt đang tắt — bấm để bật");
    return *tip ? S_OK : E_OUTOFMEMORY;
}
STDMETHODIMP LangBarButton::OnClick(TfLBIClick click, POINT, const RECT*) {
    if (click == TF_LBI_CLK_LEFT && ts_) ts_->toggle_vietnamese();
    return S_OK;
}
STDMETHODIMP LangBarButton::GetIcon(HICON* icon) {
    if (!icon) return E_INVALIDARG;
    *icon = make_badge(vn_);
    return *icon ? S_OK : E_FAIL;
}
STDMETHODIMP LangBarButton::GetText(BSTR* text) {
    if (!text) return E_INVALIDARG;
    *text = SysAllocString(vn_ ? L"VI" : L"EN");
    return *text ? S_OK : E_OUTOFMEMORY;
}
STDMETHODIMP LangBarButton::AdviseSink(REFIID riid, IUnknown* punk, DWORD* cookie) {
    if (riid != IID_ITfLangBarItemSink) return CONNECT_E_CANNOTCONNECT;
    if (sink_) return CONNECT_E_ADVISELIMIT;
    if (!punk || !cookie) return E_INVALIDARG;
    if (FAILED(punk->QueryInterface(IID_ITfLangBarItemSink, reinterpret_cast<void**>(&sink_)))) {
        sink_ = nullptr;
        return E_NOINTERFACE;
    }
    *cookie = 0x4247;
    return S_OK;
}
STDMETHODIMP LangBarButton::UnadviseSink(DWORD cookie) {
    if (cookie != 0x4247 || !sink_) return CONNECT_E_NOCONNECTION;
    sink_->Release();
    sink_ = nullptr;
    return S_OK;
}

}  // namespace bgtv::win
