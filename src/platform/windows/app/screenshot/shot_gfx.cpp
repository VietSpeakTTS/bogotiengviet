#include "shot_gfx.hpp"
#include "i18n.hpp"

#include <dwmapi.h>
#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>

namespace bgtv::shot {

// =============================================================================================
// capture
// =============================================================================================
namespace {
struct ScreenDc {
    HDC dc = GetDC(nullptr);
    ~ScreenDc() { if (dc) ReleaseDC(nullptr, dc); }
};
struct MemDc {
    HDC dc;
    explicit MemDc(HDC ref) : dc(CreateCompatibleDC(ref)) {}
    ~MemDc() { if (dc) DeleteDC(dc); }
};
struct GdiObj {
    HGDIOBJ h = nullptr;
    ~GdiObj() { if (h) DeleteObject(h); }
};
struct Select {  // restores the previously selected object before the bitmap is deleted
    HDC dc;
    HGDIOBJ old;
    Select(HDC d, HGDIOBJ o) : dc(d), old(SelectObject(d, o)) {}
    ~Select() { if (old && old != HGDI_ERROR) SelectObject(dc, old); }
};

BOOL CALLBACK monitor_cb(HMONITOR mon, HDC, LPRECT, LPARAM lp) {
    auto* v = reinterpret_cast<std::vector<std::pair<RECT, unsigned>>*>(lp);
    MONITORINFO mi{sizeof mi};
    if (!GetMonitorInfoW(mon, &mi)) return TRUE;
    UINT dx = 96, dy = 96;
    if (FAILED(GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy))) dx = 96;
    v->push_back({mi.rcMonitor, dx});
    return TRUE;
}

struct EnumCtx {
    PointPx origin;
    const std::vector<HWND>* exclude;
    std::vector<WindowRect>* out;
};
BOOL CALLBACK window_cb(HWND h, LPARAM lp) {
    auto* c = reinterpret_cast<EnumCtx*>(lp);
    if (!IsWindowVisible(h) || IsIconic(h)) return TRUE;
    if (std::find(c->exclude->begin(), c->exclude->end(), h) != c->exclude->end()) return TRUE;
    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(h, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) && cloaked) return TRUE;
    wchar_t cls[64] = {};
    GetClassNameW(h, cls, 64);
    if (!lstrcmpW(cls, L"Progman") || !lstrcmpW(cls, L"WorkerW")) return TRUE;
    RECT r{};
    if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r))) GetWindowRect(h, &r);
    if (r.right - r.left < 8 || r.bottom - r.top < 8) return TRUE;
    WindowRect w;
    w.rect = {r.left - c->origin.x, r.top - c->origin.y, r.right - c->origin.x, r.bottom - c->origin.y};
    wchar_t t[128] = {};
    GetWindowTextW(h, t, 128);
    w.title = t;
    c->out->push_back(std::move(w));
    return c->out->size() < 512;
}
}  // namespace

CoordinateMapper current_desktop_map() {
    const PointPx origin{GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN)};
    const int w = GetSystemMetrics(SM_CXVIRTUALSCREEN), h = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    std::vector<std::pair<RECT, unsigned>> mons;
    EnumDisplayMonitors(nullptr, nullptr, monitor_cb, reinterpret_cast<LPARAM>(&mons));
    std::vector<MonitorInfo> mi;
    for (auto& [r, dpi] : mons) mi.push_back({{r.left - origin.x, r.top - origin.y, r.right - origin.x, r.bottom - origin.y}, dpi});
    return CoordinateMapper(origin, w, h, std::move(mi));
}

CaptureResult GdiCaptureBackend::capture(CapturedFrame& out, const std::vector<HWND>& exclude) {
    static std::atomic<std::uint64_t> ids{0};
    out = {};
    out.map = current_desktop_map();
    const int w = out.map.width(), h = out.map.height();
    if (w <= 0 || h <= 0 || out.map.monitors().empty()) return {false, TR(L"Không đọc được thông tin màn hình.")};
    Raster dst;
    if (!allocate_raster(dst, w, h)) return {false, TR(L"Màn hình quá lớn để chụp trong bộ nhớ (giới hạn 1 GB).")};

    ScreenDc screen;
    if (!screen.dc) return {false, TR(L"Không lấy được DC màn hình.")};
    MemDc mem(screen.dc);
    if (!mem.dc) return {false, TR(L"Không tạo được DC bộ nhớ.")};
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;  // top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    GdiObj dib;
    dib.h = CreateDIBSection(screen.dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!dib.h || !bits) return {false, TR(L"Không cấp phát được bộ đệm ảnh.")};
    {
        Select sel(mem.dc, dib.h);
        if (!sel.old || sel.old == HGDI_ERROR) return {false, TR(L"Không chọn được bộ đệm ảnh.")};
        if (!BitBlt(mem.dc, 0, 0, w, h, screen.dc, out.map.origin().x, out.map.origin().y, SRCCOPY | CAPTUREBLT))
            return {false, TR(L"BitBlt thất bại (mã ") + std::to_wstring(GetLastError()) + L")."};
        GdiFlush();  // GDI must finish before the DIB memory is read
        const auto* src = static_cast<const std::uint8_t*>(bits);
        const std::size_t sstride = static_cast<std::size_t>(w) * 4;
        // Copy only real monitor pixels; gaps between monitors stay opaque black.
        for (const auto& m : out.map.monitors()) {
            const RectPx r = clamp_rect(m.rect, w, h);
            for (int y = r.top; y < r.bottom; ++y)
                std::memcpy(dst.row(y) + static_cast<std::size_t>(r.left) * 4, src + sstride * y + static_cast<std::size_t>(r.left) * 4,
                            static_cast<std::size_t>(r.width()) * 4);
        }
    }
    normalize_alpha(dst);  // GDI alpha is undefined
    out.pixels = std::move(dst);
    EnumCtx ctx{out.map.origin(), &exclude, &out.windows};
    EnumWindows(window_cb, reinterpret_cast<LPARAM>(&ctx));
    out.capture_id = ++ids;
    return {true, {}};
}

// =============================================================================================
// drawing
// =============================================================================================
Gfx& Gfx::get() {
    static Gfx g = [] {
        Gfx x;
        D2D1_FACTORY_OPTIONS o{};
        D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, __uuidof(ID2D1Factory), &o, reinterpret_cast<void**>(&x.d2d));
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&x.dwrite));
        if (x.d2d) {
            D2D1_STROKE_STYLE_PROPERTIES p = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                                         D2D1_LINE_JOIN_ROUND);
            x.d2d->CreateStrokeStyle(p, nullptr, 0, &x.round);
            const FLOAT dashes[] = {4.f, 3.f};
            x.d2d->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_MITER, 10.f,
                                                                 D2D1_DASH_STYLE_CUSTOM, 0.f),
                                     dashes, 2, &x.dash);
        }
        return x;
    }();
    return g;
}

namespace {
D2D1_COLOR_F col(std::uint32_t rgb, double a) {
    return D2D1::ColorF(((rgb >> 16) & 0xFF) / 255.f, ((rgb >> 8) & 0xFF) / 255.f, (rgb & 0xFF) / 255.f, static_cast<float>(a));
}
D2D1_POINT_2F pt(const PointF& p) { return D2D1::Point2F(static_cast<float>(p.x), static_cast<float>(p.y)); }

bool make_layout(const Annotation& a, ComPtr<IDWriteTextLayout>& layout) {
    auto& g = Gfx::get();
    if (!g.dwrite) return false;
    ComPtr<IDWriteTextFormat> fmt;
    if (FAILED(g.dwrite->CreateTextFormat(a.font.c_str(), nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                          DWRITE_FONT_STRETCH_NORMAL, static_cast<float>(a.font_px), L"vi-VN", fmt.put())))
        return false;
    fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);  // explicit newlines only: preview == export
    return SUCCEEDED(g.dwrite->CreateTextLayout(a.text.c_str(), static_cast<UINT32>(a.text.size()), fmt.get(), 100000.f, 100000.f,
                                                layout.put()));
}
}  // namespace

bool measure_text(Annotation& a) {
    ComPtr<IDWriteTextLayout> l;
    if (!make_layout(a, l)) return false;
    DWRITE_TEXT_METRICS m{};
    if (FAILED(l->GetMetrics(&m))) return false;
    a.text_w = std::ceil(m.widthIncludingTrailingWhitespace);
    a.text_h = std::ceil(m.height);
    return true;
}

bool text_geometry(const Annotation& a, UINT32 s, UINT32 e, TextGeometry& out) {
    out = {};
    if (a.pts.empty()) return false;
    ComPtr<IDWriteTextLayout> l;
    if (!make_layout(a, l)) return false;
    const float ox = static_cast<float>(a.pts[0].x), oy = static_cast<float>(a.pts[0].y);
    const UINT32 n = static_cast<UINT32>(a.text.size());
    e = std::min(e, n);
    s = std::min(s, n);
    FLOAT x = 0, y = 0;
    DWRITE_HIT_TEST_METRICS m{};
    if (FAILED(l->HitTestTextPosition(e, FALSE, &x, &y, &m))) return false;
    if (e > 0 && e <= n && a.text[e - 1] == L'\n') {  // caret after a newline: start of the next line
        DWRITE_HIT_TEST_METRICS m2{};
        FLOAT x2 = 0, y2 = 0;
        if (SUCCEEDED(l->HitTestTextPosition(e, TRUE, &x2, &y2, &m2)) && y2 > y) { x = x2; y = y2; m = m2; }
    }
    const float h = m.height > 0 ? m.height : static_cast<float>(a.font_px * 1.3);
    out.caret = D2D1::RectF(ox + x, oy + m.top, ox + x + std::max(1.5f, static_cast<float>(a.font_px / 16)), oy + m.top + h);
    if (s != e) {
        const UINT32 a0 = std::min(s, e), len = std::max(s, e) - a0;
        UINT32 count = 0;
        l->HitTestTextRange(a0, len, ox, oy, nullptr, 0, &count);
        std::vector<DWRITE_HIT_TEST_METRICS> ms(count);
        if (count && SUCCEEDED(l->HitTestTextRange(a0, len, ox, oy, ms.data(), count, &count)))
            for (UINT32 i = 0; i < count; ++i) out.selection.push_back(D2D1::RectF(ms[i].left, ms[i].top, ms[i].left + ms[i].width, ms[i].top + ms[i].height));
    }
    return true;
}

UINT32 text_position_at(const Annotation& a, PointF p) {
    if (a.pts.empty()) return 0;
    ComPtr<IDWriteTextLayout> l;
    if (!make_layout(a, l)) return 0;
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS m{};
    if (FAILED(l->HitTestPoint(static_cast<FLOAT>(p.x - a.pts[0].x), static_cast<FLOAT>(p.y - a.pts[0].y), &trailing, &inside, &m))) return 0;
    return std::min<UINT32>(m.textPosition + (trailing ? m.length : 0), static_cast<UINT32>(a.text.size()));
}

void draw_annotation(ID2D1RenderTarget* rt, const Annotation& a) {
    auto& g = Gfx::get();
    if (a.pts.empty() || a.type == Tool::Mosaic) return;
    ComPtr<ID2D1SolidColorBrush> br;
    if (FAILED(rt->CreateSolidColorBrush(col(a.color, a.type == Tool::Highlighter ? a.opacity : 1.0), br.put()))) return;
    const float w = static_cast<float>(a.width);
    switch (a.type) {
        case Tool::Pen:
        case Tool::Highlighter: {
            if (a.pts.size() == 1) {
                rt->FillEllipse(D2D1::Ellipse(pt(a.pts[0]), w / 2, w / 2), br.get());
                break;
            }
            ComPtr<ID2D1PathGeometry> path;
            ComPtr<ID2D1GeometrySink> sink;
            if (FAILED(g.d2d->CreatePathGeometry(path.put())) || FAILED(path->Open(sink.put()))) break;
            sink->BeginFigure(pt(a.pts[0]), D2D1_FIGURE_BEGIN_HOLLOW);
            for (size_t i = 1; i < a.pts.size(); ++i) sink->AddLine(pt(a.pts[i]));
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
            sink->Close();
            rt->DrawGeometry(path.get(), br.get(), w, g.round);  // one geometry: overlaps never darken twice
            break;
        }
        case Tool::Arrow: {
            if (a.pts.size() < 2) break;
            const PointF p0 = a.pts[0], p1 = a.pts[1];
            const double dx = p1.x - p0.x, dy = p1.y - p0.y, len = std::hypot(dx, dy);
            if (len < 0.5) break;
            const double head = std::min(std::max(a.width * 4.0, 10.0), len), ux = dx / len, uy = dy / len;
            const double half = head * 0.45;
            const PointF base{p1.x - ux * head, p1.y - uy * head};
            rt->DrawLine(pt(p0), pt({p1.x - ux * head * 0.6, p1.y - uy * head * 0.6}), br.get(), w, g.round);
            ComPtr<ID2D1PathGeometry> path;
            ComPtr<ID2D1GeometrySink> sink;
            if (FAILED(g.d2d->CreatePathGeometry(path.put())) || FAILED(path->Open(sink.put()))) break;
            sink->BeginFigure(pt(p1), D2D1_FIGURE_BEGIN_FILLED);
            sink->AddLine(pt({base.x - uy * half, base.y + ux * half}));
            sink->AddLine(pt({base.x + uy * half, base.y - ux * half}));
            sink->EndFigure(D2D1_FIGURE_END_CLOSED);
            sink->Close();
            rt->FillGeometry(path.get(), br.get());
            break;
        }
        case Tool::Rect:
        case Tool::Ellipse: {
            if (a.pts.size() < 2) break;
            const BoundsF b = geometry_box(a);
            const D2D1_RECT_F r = D2D1::RectF(static_cast<float>(b.l), static_cast<float>(b.t), static_cast<float>(b.r), static_cast<float>(b.b));
            if (a.type == Tool::Rect) rt->DrawRectangle(r, br.get(), w);
            else rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F((r.left + r.right) / 2, (r.top + r.bottom) / 2), (r.right - r.left) / 2, (r.bottom - r.top) / 2),
                                 br.get(), w);
            break;
        }
        case Tool::Text: {
            ComPtr<IDWriteTextLayout> l;
            if (!make_layout(a, l)) break;
            rt->DrawTextLayout(pt(a.pts[0]), l.get(), br.get(), D2D1_DRAW_TEXT_OPTIONS_NONE);
            break;
        }
        default: break;
    }
}

void draw_mosaic_preview(ID2D1RenderTarget* rt, const Annotation& a, float s) {
    if (a.pts.size() < 2) return;
    const BoundsF b = geometry_box(a);
    const D2D1_RECT_F r = D2D1::RectF(static_cast<float>(std::floor(b.l)), static_cast<float>(std::floor(b.t)),
                                      static_cast<float>(std::floor(b.r) + 1), static_cast<float>(std::floor(b.b) + 1));
    ComPtr<ID2D1SolidColorBrush> fill, line;
    rt->CreateSolidColorBrush(D2D1::ColorF(0.5f, 0.5f, 0.5f, 0.35f), fill.put());
    rt->CreateSolidColorBrush(D2D1::ColorF(0.1f, 0.1f, 0.1f, 0.9f), line.put());
    if (fill) rt->FillRectangle(r, fill.get());
    if (line) rt->DrawRectangle(r, line.get(), s);
}

RenderResult render_final(const Raster& source, const RectPx& crop, const std::vector<Annotation>& items) {
    RenderResult res;
    if (crop.empty()) {
        res.error = TR(L"Chưa có vùng chọn hợp lệ.");
        return res;
    }
    Raster canvas = crop_raster(source, crop);
    if (!canvas.valid()) {
        res.error = TR(L"Vùng chọn quá lớn.");
        return res;
    }
    auto& g = Gfx::get();
    ComPtr<IWICImagingFactory> wic;
    size_t i = 0;
    while (i < items.size()) {
        if (items[i].type == Tool::Mosaic) {
            const Annotation& m = items[i++];
            if (m.pts.size() < 2) continue;
            RectPx r = rect_from_drag({static_cast<int>(std::floor(m.pts[0].x)), static_cast<int>(std::floor(m.pts[0].y))},
                                      {static_cast<int>(std::floor(m.pts[1].x)), static_cast<int>(std::floor(m.pts[1].y))});
            const PointPx origin{r.left - crop.left, r.top - crop.top};  // blocks anchored to the source, not the crop
            r = {r.left - crop.left, r.top - crop.top, r.right - crop.left, r.bottom - crop.top};
            mosaic(canvas, r, m.block, origin);  // pixelates what lies below it (already composed)
            continue;
        }
        size_t j = i;
        while (j < items.size() && items[j].type != Tool::Mosaic) ++j;
        if (!g.d2d) {
            res.error = TR(L"Direct2D không khả dụng.");
            return res;
        }
        if (!wic && FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic.put())))) {
            res.error = TR(L"WIC không khả dụng.");
            return res;
        }
        ComPtr<IWICBitmap> bmp;
        HRESULT hr = wic->CreateBitmapFromMemory(canvas.width, canvas.height, GUID_WICPixelFormat32bppPBGRA, static_cast<UINT>(canvas.stride),
                                                 static_cast<UINT>(canvas.px.size()), canvas.px.data(), bmp.put());
        ComPtr<ID2D1RenderTarget> rt;
        if (SUCCEEDED(hr)) {
            const auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                                                            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96.f, 96.f);
            hr = g.d2d->CreateWicBitmapRenderTarget(bmp.get(), props, rt.put());
        }
        if (SUCCEEDED(hr)) {
            rt->BeginDraw();
            rt->SetTransform(D2D1::Matrix3x2F::Translation(static_cast<float>(-crop.left), static_cast<float>(-crop.top)));
            rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
            for (size_t k = i; k < j; ++k) draw_annotation(rt.get(), items[k]);
            hr = rt->EndDraw();
        }
        if (SUCCEEDED(hr)) {
            WICRect wr{0, 0, canvas.width, canvas.height};
            hr = bmp->CopyPixels(&wr, static_cast<UINT>(canvas.stride), static_cast<UINT>(canvas.px.size()), canvas.px.data());
        }
        if (FAILED(hr)) {
            wchar_t b[64];
            swprintf_s(b, TR(L"Kết xuất ảnh thất bại (0x%08X)."), static_cast<unsigned>(hr));
            res.error = b;
            return res;
        }
        i = j;
    }
    normalize_alpha(canvas);  // source-over on an opaque base keeps 255; enforce the contract anyway
    res.raster = std::move(canvas);
    res.ok = true;
    return res;
}

// =============================================================================================
// export
// =============================================================================================
HRESULT encode_to_stream(IWICImagingFactory* wic, const Raster& r, ImageFormat f, double q, IStream* out) {
    if (!wic || !out || !r.valid()) return E_INVALIDARG;
    if (!all_opaque(r)) return E_UNEXPECTED;  // contract: FinalRaster is opaque (no PBGRA relabelling)
    const GUID container = f == ImageFormat::Jpeg ? GUID_ContainerFormatJpeg : f == ImageFormat::Bmp ? GUID_ContainerFormatBmp : GUID_ContainerFormatPng;
    ComPtr<IWICBitmapEncoder> enc;
    HRESULT hr = wic->CreateEncoder(container, nullptr, enc.put());
    if (FAILED(hr)) return hr;
    if (FAILED(hr = enc->Initialize(out, WICBitmapEncoderNoCache))) return hr;
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> props;
    if (FAILED(hr = enc->CreateNewFrame(frame.put(), props.put()))) return hr;
    if (f == ImageFormat::Jpeg && props) {
        PROPBAG2 opt{};
        opt.pstrName = const_cast<LPOLESTR>(L"ImageQuality");
        VARIANT v;
        VariantInit(&v);
        v.vt = VT_R4;
        v.fltVal = static_cast<float>(std::clamp(q, 0.0, 1.0));
        if (FAILED(hr = props->Write(1, &opt, &v))) return hr;
    }
    if (FAILED(hr = frame->Initialize(props.get()))) return hr;
    if (FAILED(hr = frame->SetSize(static_cast<UINT>(r.width), static_cast<UINT>(r.height)))) return hr;
    if (FAILED(hr = frame->SetResolution(96.0, 96.0))) return hr;  // metadata only; pixel count unchanged
    WICPixelFormatGUID fmt = GUID_WICPixelFormat24bppBGR;
    if (FAILED(hr = frame->SetPixelFormat(&fmt))) return hr;
    const std::size_t stride = dib24_stride(r.width);
    std::vector<std::uint8_t> buf(stride * static_cast<std::size_t>(r.height));
    for (int y = 0; y < r.height; ++y) {
        const std::uint8_t* s = r.row(y);
        std::uint8_t* d = buf.data() + stride * y;
        for (int x = 0; x < r.width; ++x) { d[x * 3] = s[x * 4]; d[x * 3 + 1] = s[x * 4 + 1]; d[x * 3 + 2] = s[x * 4 + 2]; }
    }
    if (IsEqualGUID(fmt, GUID_WICPixelFormat24bppBGR)) {
        hr = frame->WritePixels(static_cast<UINT>(r.height), static_cast<UINT>(stride), static_cast<UINT>(buf.size()), buf.data());
    } else {  // encoder chose another format: convert explicitly
        ComPtr<IWICBitmap> src;
        ComPtr<IWICFormatConverter> conv;
        hr = wic->CreateBitmapFromMemory(r.width, r.height, GUID_WICPixelFormat24bppBGR, static_cast<UINT>(stride), static_cast<UINT>(buf.size()),
                                         buf.data(), src.put());
        if (SUCCEEDED(hr)) hr = wic->CreateFormatConverter(conv.put());
        if (SUCCEEDED(hr)) hr = conv->Initialize(src.get(), fmt, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom);
        if (SUCCEEDED(hr)) hr = frame->WriteSource(conv.get(), nullptr);
    }
    if (FAILED(hr)) return hr;
    if (FAILED(hr = frame->Commit())) return hr;
    return enc->Commit();
}

std::vector<std::uint8_t> encode_png_bytes(const Raster& r) {
    ComPtr<IWICImagingFactory> wic;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic.put())))) return {};
    ComPtr<IStream> stm;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, stm.put()))) return {};
    if (FAILED(encode_to_stream(wic.get(), r, ImageFormat::Png, 0, stm.get()))) return {};
    STATSTG st{};
    if (FAILED(stm->Stat(&st, STATFLAG_NONAME)) || st.cbSize.HighPart) return {};
    HGLOBAL hg = nullptr;
    if (FAILED(GetHGlobalFromStream(stm.get(), &hg))) return {};
    std::vector<std::uint8_t> out(st.cbSize.LowPart);
    void* p = GlobalLock(hg);
    if (!p) return {};
    std::memcpy(out.data(), p, out.size());
    GlobalUnlock(hg);
    return out;
}

SaveOutcome save_atomic(const Raster& r, const std::wstring& dest, ImageFormat f, double q, const std::function<bool()>& gate) {
    SaveOutcome o;
    std::random_device rd;
    wchar_t suffix[32];
    swprintf_s(suffix, L".%08x.tmp", rd());
    const std::wstring tmp = dest + suffix;
    HRESULT hr;
    {
        ComPtr<IWICImagingFactory> wic;
        ComPtr<IWICStream> stm;
        hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic.put()));
        if (SUCCEEDED(hr)) hr = wic->CreateStream(stm.put());
        if (SUCCEEDED(hr)) hr = stm->InitializeFromFilename(tmp.c_str(), GENERIC_WRITE);
        if (SUCCEEDED(hr)) hr = encode_to_stream(wic.get(), r, f, q, stm.get());
    }  // stream closed before the rename
    if (FAILED(hr)) {
        DeleteFileW(tmp.c_str());
        wchar_t b[96];
        swprintf_s(b, TR(L"Không ghi được ảnh (0x%08X)."), static_cast<unsigned>(hr));
        o.error = b;
        return o;
    }
    if (gate && !gate()) {  // cancelled before the external effect
        DeleteFileW(tmp.c_str());
        o.cancelled = true;
        return o;
    }
    if (!MoveFileExW(tmp.c_str(), dest.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD e = GetLastError();
        DeleteFileW(tmp.c_str());
        o.error = TR(L"Không thay được file đích (mã ") + std::to_wstring(e) + L").";
        return o;
    }
    o.ok = true;
    return o;
}

bool decode_file(const std::wstring& path, Raster& out) {
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmapDecoder> dec;
    ComPtr<IWICBitmapFrameDecode> fr;
    ComPtr<IWICFormatConverter> conv;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic.put())))) return false;
    if (FAILED(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, dec.put()))) return false;
    if (FAILED(dec->GetFrame(0, fr.put()))) return false;
    UINT w = 0, h = 0;
    fr->GetSize(&w, &h);
    if (FAILED(wic->CreateFormatConverter(conv.put()))) return false;
    if (FAILED(conv->Initialize(fr.get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return false;
    if (!allocate_raster(out, static_cast<int>(w), static_cast<int>(h))) return false;
    return SUCCEEDED(conv->CopyPixels(nullptr, static_cast<UINT>(out.stride), static_cast<UINT>(out.px.size()), out.px.data()));
}

// =============================================================================================
// clipboard
// =============================================================================================
ClipboardService& ClipboardService::get() {
    static ClipboardService s;
    return s;
}
void ClipboardService::init(HINSTANCE inst) {
    if (hwnd_) return;
    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.lpszClassName = L"BoGoTiengViet.Clipboard.v1";
    RegisterClassExW(&wc);
    hwnd_ = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, inst, nullptr);
}
void ClipboardService::shutdown() {
    while (!q_.empty()) {
        auto j = std::move(q_.front());
        q_.pop_front();
        if (j.done) j.done(false, L"");
    }
    if (hwnd_) DestroyWindow(hwnd_);
    hwnd_ = nullptr;
}
LRESULT CALLBACK ClipboardService::proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_TIMER && wp == 1) {
        KillTimer(h, 1);
        auto& s = get();
        s.timer_ = false;
        s.pump();
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}
void ClipboardService::submit(ClipPayload payload, std::function<bool()> still_valid, Done done) {
    q_.push_back({std::move(payload), std::move(still_valid), std::move(done), 0});
    if (!timer_) pump();
}
void ClipboardService::pump() {
    while (!q_.empty()) {
        Job& j = q_.front();
        if (j.still_valid && !j.still_valid()) {  // session cancelled: no late clipboard write
            auto d = std::move(j.done);
            q_.pop_front();
            if (d) d(false, L"");
            continue;
        }
        if (attempt(j) == Try::Busy) {
            if (++j.attempts >= kRetries) {
                auto d = std::move(j.done);
                q_.pop_front();
                if (d) d(false, TR(L"Clipboard đang bị ứng dụng khác giữ. Hãy thử lại."));
                continue;
            }
            timer_ = true;
            SetTimer(hwnd_, 1, kRetryMs, nullptr);
            return;
        }
    }
}
namespace {
HGLOBAL make_global(const void* data, std::size_t n) {
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, n);
    if (!g) return nullptr;
    void* p = GlobalLock(g);
    if (!p) {
        GlobalFree(g);
        return nullptr;
    }
    std::memcpy(p, data, n);
    GlobalUnlock(g);
    return g;
}
}  // namespace
ClipboardService::Try ClipboardService::attempt(Job& j) {
    // Prepare every handle before taking the clipboard lock.
    HGLOBAL hdib = j.payload.dib.empty() ? nullptr : make_global(j.payload.dib.data(), j.payload.dib.size());
    HGLOBAL hpng = j.payload.png.empty() ? nullptr : make_global(j.payload.png.data(), j.payload.png.size());
    HGLOBAL htxt = j.payload.text.empty() ? nullptr : make_global(j.payload.text.c_str(), (j.payload.text.size() + 1) * sizeof(wchar_t));
    auto free_all = [&] {
        if (hdib) GlobalFree(hdib);
        if (hpng) GlobalFree(hpng);
        if (htxt) GlobalFree(htxt);
        hdib = hpng = htxt = nullptr;
    };
    auto finish = [&](bool ok, const std::wstring& err) {
        auto d = std::move(j.done);
        q_.pop_front();  // j is dangling from here
        if (d) d(ok, err);
    };
    if ((!j.payload.dib.empty() && !hdib) || (!j.payload.text.empty() && !htxt)) {
        free_all();
        finish(false, TR(L"Không đủ bộ nhớ để sao chép."));
        return Try::Done;
    }
    if (!OpenClipboard(hwnd_)) {
        free_all();
        return Try::Busy;
    }
    if (j.still_valid && !j.still_valid()) {  // re-check inside the serialised region
        CloseClipboard();
        free_all();
        finish(false, L"");
        return Try::Done;
    }
    if (!EmptyClipboard()) {
        CloseClipboard();
        free_all();
        finish(false, TR(L"Không xóa được clipboard."));
        return Try::Done;
    }
    bool primary_ok = true;
    if (hdib) {
        if (SetClipboardData(CF_DIB, hdib)) hdib = nullptr;  // ownership transferred
        else primary_ok = false;
    }
    if (hpng) {
        static const UINT cf_png = RegisterClipboardFormatW(L"PNG");
        if (cf_png && SetClipboardData(cf_png, hpng)) hpng = nullptr;
    }
    if (htxt) {
        if (SetClipboardData(CF_UNICODETEXT, htxt)) htxt = nullptr;
        else primary_ok = false;
    }
    CloseClipboard();
    free_all();  // only handles Windows did not take
    if (primary_ok) {
        ++generation_;
        last_sequence_ = GetClipboardSequenceNumber();
    }
    finish(primary_ok, primary_ok ? L"" : TR(L"Sao chép vào clipboard thất bại."));
    return Try::Done;
}

}  // namespace bgtv::shot
