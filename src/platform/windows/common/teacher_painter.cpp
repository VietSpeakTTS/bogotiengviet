#include "teacher_painter.hpp"

#include <algorithm>
#include <cmath>

namespace bgtv::win {
namespace {
D2D1_COLOR_F col(UINT32 c, float a) {
    return D2D1::ColorF(((c >> 16) & 0xFF) / 255.f, ((c >> 8) & 0xFF) / 255.f, (c & 0xFF) / 255.f, a);
}
float pad_x(const TeacherStyle& s) { return std::max(6.f, s.glyph_size * 0.28f); }
float pad_y(const TeacherStyle& s) { return std::max(3.f, s.glyph_size * 0.12f); }
}  // namespace

TeacherCell make_cell(const std::wstring& glyph, const std::wstring& full) {
    TeacherCell c;
    c.glyph = glyph;
    const auto eq = full.find(L"= ");
    c.formula = eq == std::wstring::npos ? full : full.substr(eq + 2);
    return c;
}

TeacherPainter::~TeacherPainter() {
    for (auto& [k, b] : brushes_) b->Release();
    for (auto& [k, f] : formats_)
        if (f) f->Release();
    if (dcrt_) dcrt_->Release();
    if (dw_) dw_->Release();
    if (d2d_) d2d_->Release();
}

bool TeacherPainter::init() {
    if (d2d_ && dw_) return true;
    if (!d2d_ && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &d2d_))) return false;
    if (!dw_ && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&dw_))))
        return false;
    return true;
}

bool TeacherPainter::font_installed(const std::wstring& family) {
    if (!init()) return false;
    IDWriteFontCollection* fc = nullptr;
    if (FAILED(dw_->GetSystemFontCollection(&fc))) return false;
    UINT32 idx = 0;
    BOOL exists = FALSE;
    fc->FindFamilyName(family.c_str(), &idx, &exists);
    fc->Release();
    return exists != FALSE;
}

IDWriteTextFormat* TeacherPainter::format(const std::wstring& family, float size, bool bold) {
    const auto key = std::make_tuple(family, static_cast<int>(std::lround(size * 10)), bold);
    auto it = formats_.find(key);
    if (it != formats_.end()) return it->second;
    const std::wstring fam = font_installed(family) ? family : L"Segoe UI";  // fallback keeps Vietnamese glyphs
    IDWriteTextFormat* f = nullptr;
    dw_->CreateTextFormat(fam.c_str(), nullptr, bold ? DWRITE_FONT_WEIGHT_BOLD : DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                          DWRITE_FONT_STRETCH_NORMAL, size, L"vi-VN", &f);
    if (f) {
        f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    if (formats_.size() > 32) {  // bounded cache: sliders can create many sizes
        for (auto& [k, v] : formats_)
            if (v) v->Release();
        formats_.clear();
    }
    formats_[key] = f;
    return f;
}

D2D1_SIZE_F TeacherPainter::measure(const std::wstring& text, IDWriteTextFormat* f) {
    IDWriteTextLayout* l = nullptr;
    if (!f || FAILED(dw_->CreateTextLayout(text.c_str(), static_cast<UINT32>(text.size()), f, 10000.f, 10000.f, &l)))
        return D2D1::SizeF(0, 0);
    DWRITE_TEXT_METRICS m{};
    l->GetMetrics(&m);
    l->Release();
    return D2D1::SizeF(m.widthIncludingTrailingWhitespace, m.height);
}

TeacherLayout TeacherPainter::layout(const TeacherStyle& in, const std::vector<TeacherCell>& cells, float max_width) {
    TeacherLayout lay;
    if (!init() || cells.empty()) return lay;
    const TeacherStyle s = clamp_teacher_style(in);
    IDWriteTextFormat* gf = format(s.font_family, static_cast<float>(s.glyph_size), s.bold);
    IDWriteTextFormat* ff = format(s.font_family, static_cast<float>(s.formula_size), false);
    const float px = pad_x(s), py = pad_y(s), gap = static_cast<float>(s.gap);
    std::vector<D2D1_SIZE_F> sizes;
    float row_h_max = 0;
    for (const auto& c : cells) {
        const auto g = measure(c.glyph, gf), f = measure(c.formula, ff);
        D2D1_SIZE_F sz = D2D1::SizeF(std::ceil(std::max(g.width, f.width) + 2 * px), std::ceil(g.height + f.height + 2 * py));
        sizes.push_back(sz);
        row_h_max = std::max(row_h_max, sz.height);
    }
    // All cells share the tallest height; rows wrap when the next cell would exceed max_width.
    float x = 0, y = 0;
    for (const auto& sz : sizes) {
        if (x > 0 && x + sz.width > max_width) {
            x = 0;
            y += row_h_max + gap;
        }
        lay.cells.push_back(D2D1::RectF(x, y, x + sz.width, y + row_h_max));
        lay.width = std::max(lay.width, x + sz.width);
        x += sz.width + gap;
    }
    lay.height = y + row_h_max;
    return lay;
}

ID2D1SolidColorBrush* TeacherPainter::brush(ID2D1RenderTarget* rt, UINT32 rgb, float a) {
    if (rt != brush_owner_) {  // brushes are device resources of one render target
        for (auto& [k, b] : brushes_) b->Release();
        brushes_.clear();
        brush_owner_ = rt;
    }
    const auto key = std::make_pair(rgb, static_cast<int>(a * 1000));
    auto it = brushes_.find(key);
    if (it != brushes_.end()) return it->second;
    ID2D1SolidColorBrush* b = nullptr;
    rt->CreateSolidColorBrush(col(rgb, a), &b);
    brushes_[key] = b;
    return b;
}

void TeacherPainter::draw(ID2D1RenderTarget* rt, const TeacherStyle& in, const std::vector<TeacherCell>& cells, const TeacherLayout& lay,
                          D2D1_POINT_2F o, float alpha) {
    if (!rt || cells.size() != lay.cells.size()) return;
    const TeacherStyle s = clamp_teacher_style(in);
    IDWriteTextFormat* gf = format(s.font_family, static_cast<float>(s.glyph_size), s.bold);
    IDWriteTextFormat* ff = format(s.font_family, static_cast<float>(s.formula_size), false);
    const float r = static_cast<float>(s.radius), py = pad_y(s);
    for (size_t i = 0; i < cells.size(); ++i) {
        const auto& c = lay.cells[i];
        const D2D1_RECT_F rc = D2D1::RectF(o.x + c.left, o.y + c.top, o.x + c.right, o.y + c.bottom);
        const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(D2D1::RectF(rc.left + 0.5f, rc.top + 0.5f, rc.right - 0.5f, rc.bottom - 0.5f), r, r);
        rt->FillRoundedRectangle(rr, brush(rt, s.bg_color, alpha));
        rt->DrawRoundedRectangle(rr, brush(rt, s.border_color, alpha), 1.f);
        const auto g = measure(cells[i].glyph, gf);
        const auto f = measure(cells[i].formula, ff);
        const float content_h = g.height + f.height, top = rc.top + std::max(py, (rc.bottom - rc.top - content_h) / 2);
        if (gf)
            rt->DrawTextW(cells[i].glyph.c_str(), static_cast<UINT32>(cells[i].glyph.size()), gf,
                          D2D1::RectF(rc.left, top, rc.right, top + g.height), brush(rt, s.glyph_color, alpha));
        if (ff)
            rt->DrawTextW(cells[i].formula.c_str(), static_cast<UINT32>(cells[i].formula.size()), ff,
                          D2D1::RectF(rc.left, top + g.height, rc.right, top + g.height + f.height), brush(rt, s.formula_color, alpha));
    }
}

bool TeacherPainter::present_layered(HWND hwnd, POINT pos, UINT dpi, const TeacherStyle& s, const std::vector<TeacherCell>& cells,
                                     const TeacherLayout& lay) {
    if (!init() || !hwnd) return false;
    const int w = std::max(1, static_cast<int>(std::ceil(lay.width * dpi / 96.f)) + 1);
    const int h = std::max(1, static_cast<int>(std::ceil(lay.height * dpi / 96.f)) + 1);
    if (!dcrt_ || dcrt_dpi_ != dpi) {
        if (dcrt_) dcrt_->Release();
        dcrt_ = nullptr;
        auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,
                                                  D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
                                                  static_cast<float>(dpi), static_cast<float>(dpi));
        if (FAILED(d2d_->CreateDCRenderTarget(&props, &dcrt_))) return false;
        dcrt_dpi_ = dpi;
    }
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    BITMAPINFO bi{};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(mem, dib);
    RECT rc{0, 0, w, h};
    bool ok = SUCCEEDED(dcrt_->BindDC(mem, &rc));
    if (ok) {
        dcrt_->BeginDraw();
        dcrt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);  // ClearType is invalid on transparent pixels
        dcrt_->Clear(D2D1::ColorF(0, 0, 0, 0));
        draw(dcrt_, s, cells, lay, D2D1::Point2F(0, 0), 1.f);
        const HRESULT hr = dcrt_->EndDraw();
        if (hr == D2DERR_RECREATE_TARGET) {
            dcrt_->Release();
            dcrt_ = nullptr;
            ok = false;
        } else {
            ok = SUCCEEDED(hr);
        }
    }
    if (ok) {
        SIZE sz{w, h};
        POINT src{0, 0};
        BLENDFUNCTION bf{AC_SRC_OVER, 0, static_cast<BYTE>(clamp_teacher_style(s).opacity * 255 / 100), AC_SRC_ALPHA};
        ok = UpdateLayeredWindow(hwnd, screen, &pos, &sz, mem, &src, 0, &bf, ULW_ALPHA) != FALSE;
    }
    SelectObject(mem, old);
    DeleteObject(dib);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
    return ok;
}

}  // namespace bgtv::win
