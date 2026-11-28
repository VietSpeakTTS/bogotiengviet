#include "ui_kit.hpp"

#include <cmath>

namespace bgtv::ui {
namespace {
D2D1_COLOR_F rgbf(UINT32 c, float a) {
    return D2D1::ColorF(((c >> 16) & 0xFF) / 255.f, ((c >> 8) & 0xFF) / 255.f, (c & 0xFF) / 255.f, a);
}
}  // namespace

bool Renderer::init() {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &f_))) return false;
    return SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&dw_)));
}

void Renderer::discard() {
    for (auto& [k, b] : brushes_) b->Release();
    brushes_.clear();
    if (rt_) rt_->Release();
    rt_ = nullptr;
}

bool Renderer::ensure_target(HWND hwnd, UINT dpi) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    D2D1_SIZE_U sz = D2D1::SizeU(static_cast<UINT32>(rc.right), static_cast<UINT32>(rc.bottom));
    if (rt_ && hwnd_ == hwnd) {
        rt_->Resize(sz);
        rt_->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
        return true;
    }
    discard();
    hwnd_ = hwnd;
    auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), static_cast<float>(dpi),
                                              static_cast<float>(dpi));
    if (FAILED(f_->CreateHwndRenderTarget(props, D2D1::HwndRenderTargetProperties(hwnd, sz), &rt_))) return false;
    rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
    return true;
}

ID2D1SolidColorBrush* Renderer::brush(UINT32 rgb, float a) {
    auto key = std::make_pair(rgb, static_cast<int>(a * 100));
    auto it = brushes_.find(key);
    if (it != brushes_.end()) return it->second;
    ID2D1SolidColorBrush* b = nullptr;
    rt_->CreateSolidColorBrush(rgbf(rgb, a), &b);
    brushes_[key] = b;
    return b;
}

IDWriteTextFormat* Renderer::font(float size, bool bold, bool center) {
    auto key = std::make_tuple(static_cast<int>(size * 10), bold, center);
    auto it = fonts_.find(key);
    if (it != fonts_.end()) return it->second;
    IDWriteTextFormat* tf = nullptr;
    dw_->CreateTextFormat(L"Segoe UI", nullptr, bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                          DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"vi-VN", &tf);
    if (tf) {
        tf->SetTextAlignment(center ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_LEADING);
        tf->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    }
    fonts_[key] = tf;
    return tf;
}

void Renderer::text(const std::wstring& s, const D2D1_RECT_F& r, float size, UINT32 rgb, bool bold, bool center, bool vcenter) {
    if (s.empty()) return;
    IDWriteTextFormat* tf = font(size, bold, center);
    if (!tf) return;
    tf->SetParagraphAlignment(vcenter ? DWRITE_PARAGRAPH_ALIGNMENT_CENTER : DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    rt_->DrawTextW(s.c_str(), static_cast<UINT32>(s.size()), tf, r, brush(rgb), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

float Renderer::measure(const std::wstring& s, float size, bool bold) {
    IDWriteTextLayout* l = nullptr;
    if (FAILED(dw_->CreateTextLayout(s.c_str(), static_cast<UINT32>(s.size()), font(size, bold), 4000.f, 200.f, &l))) return 0;
    DWRITE_TEXT_METRICS m{};
    l->GetMetrics(&m);
    l->Release();
    return m.widthIncludingTrailingWhitespace;
}

float Renderer::measure_height(const std::wstring& s, float size, float width) {
    IDWriteTextFormat* f = font(size, false);
    IDWriteTextLayout* l = nullptr;
    if (!f || FAILED(dw_->CreateTextLayout(s.c_str(), static_cast<UINT32>(s.size()), f, width, 100000.f, &l))) return size * 1.5f;
    DWRITE_TEXT_METRICS m{};
    l->GetMetrics(&m);
    l->Release();
    return m.height;
}

void Renderer::fill(const D2D1_RECT_F& r, UINT32 rgb, float radius, float a) {
    if (radius > 0) rt_->FillRoundedRectangle(D2D1::RoundedRect(r, radius, radius), brush(rgb, a));
    else rt_->FillRectangle(r, brush(rgb, a));
}
void Renderer::stroke(const D2D1_RECT_F& r, UINT32 rgb, float radius, float w) {
    D2D1_RECT_F h{r.left + w / 2, r.top + w / 2, r.right - w / 2, r.bottom - w / 2};
    if (radius > 0) rt_->DrawRoundedRectangle(D2D1::RoundedRect(h, radius, radius), brush(rgb), w);
    else rt_->DrawRectangle(h, brush(rgb), w);
}
void Renderer::line(float x1, float y1, float x2, float y2, UINT32 rgb, float w) {
    rt_->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), brush(rgb), w);
}

void Renderer::icon(Icon ic, const D2D1_RECT_F& r, UINT32 rgb) {
    const float x = r.left, y = r.top, w = r.right - r.left, h = r.bottom - r.top, s = 1.6f;
    auto L = [&](float a, float b, float c, float d) { line(x + a * w, y + b * h, x + c * w, y + d * h, rgb, s); };
    auto R = [&](float a, float b, float c, float d, float rad = 2.f) { stroke({x + a * w, y + b * h, x + c * w, y + d * h}, rgb, rad, s); };
    switch (ic) {
        case Icon::Home:
            L(0.1f, 0.5f, 0.5f, 0.12f); L(0.5f, 0.12f, 0.9f, 0.5f); L(0.2f, 0.42f, 0.2f, 0.9f); L(0.8f, 0.42f, 0.8f, 0.9f);
            L(0.2f, 0.9f, 0.8f, 0.9f); R(0.4f, 0.62f, 0.6f, 0.9f, 1.f);
            break;
        case Icon::Keyboard:
            R(0.05f, 0.25f, 0.95f, 0.78f, 3.f);
            for (int i = 0; i < 5; ++i) L(0.2f + i * 0.15f, 0.42f, 0.22f + i * 0.15f, 0.42f);
            L(0.3f, 0.62f, 0.7f, 0.62f);
            break;
        case Icon::Cap:
            L(0.05f, 0.38f, 0.5f, 0.18f); L(0.5f, 0.18f, 0.95f, 0.38f); L(0.05f, 0.38f, 0.5f, 0.58f); L(0.5f, 0.58f, 0.95f, 0.38f);
            L(0.25f, 0.48f, 0.25f, 0.75f); L(0.75f, 0.48f, 0.75f, 0.75f); L(0.25f, 0.75f, 0.75f, 0.75f);
            break;
        case Icon::Doc:
        case Icon::File:
            R(0.2f, 0.08f, 0.8f, 0.92f, 2.f);
            if (ic == Icon::Doc) { L(0.35f, 0.35f, 0.65f, 0.35f); L(0.35f, 0.52f, 0.65f, 0.52f); L(0.35f, 0.69f, 0.65f, 0.69f); }
            break;
        case Icon::Grid:
            R(0.08f, 0.08f, 0.44f, 0.44f, 2.f); R(0.56f, 0.08f, 0.92f, 0.44f, 2.f); R(0.08f, 0.56f, 0.44f, 0.92f, 2.f);
            R(0.56f, 0.56f, 0.92f, 0.92f, 2.f);
            break;
        case Icon::Gear: {
            const float cx = x + w / 2, cy = y + h / 2;
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), w * 0.17f, h * 0.17f), brush(rgb), s);
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), w * 0.34f, h * 0.34f), brush(rgb), s);
            for (int i = 0; i < 8; ++i) {
                float a = i * 3.14159f / 4;
                line(cx + std::cos(a) * w * 0.34f, cy + std::sin(a) * h * 0.34f, cx + std::cos(a) * w * 0.46f,
                     cy + std::sin(a) * h * 0.46f, rgb, s * 1.6f);
            }
            break;
        }
        case Icon::Camera: {
            L(0.08f, 0.3f, 0.92f, 0.3f); L(0.92f, 0.3f, 0.92f, 0.82f); L(0.92f, 0.82f, 0.08f, 0.82f); L(0.08f, 0.82f, 0.08f, 0.3f);
            L(0.32f, 0.3f, 0.4f, 0.16f); L(0.4f, 0.16f, 0.6f, 0.16f); L(0.6f, 0.16f, 0.68f, 0.3f);
            rt_->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(x + w * 0.5f, y + h * 0.56f), w * 0.17f, h * 0.17f), brush(rgb), s);
            break;
        }
        case Icon::Speaker:
            L(0.1f, 0.38f, 0.28f, 0.38f); L(0.1f, 0.62f, 0.28f, 0.62f); L(0.1f, 0.38f, 0.1f, 0.62f);
            L(0.28f, 0.38f, 0.5f, 0.15f); L(0.28f, 0.62f, 0.5f, 0.85f); L(0.5f, 0.15f, 0.5f, 0.85f);
            L(0.65f, 0.35f, 0.72f, 0.5f); L(0.72f, 0.5f, 0.65f, 0.65f); L(0.8f, 0.22f, 0.92f, 0.5f); L(0.92f, 0.5f, 0.8f, 0.78f);
            break;
        case Icon::Window:
            R(0.05f, 0.15f, 0.95f, 0.85f, 2.f); L(0.05f, 0.33f, 0.95f, 0.33f);
            break;
        case Icon::Check:
            L(0.2f, 0.52f, 0.42f, 0.74f); L(0.42f, 0.74f, 0.82f, 0.28f);
            break;
        default: break;
    }
}

void Renderer::draw_compare(const std::wstring& t, const std::vector<std::pair<UINT32, UINT32>>& ranges,
                            const std::vector<uint8_t>& status, const D2D1_RECT_F& r, float size) {
    IDWriteTextFormat* f = font(size, false);
    if (!f || t.empty()) return;
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    IDWriteTextLayout* l = nullptr;
    if (FAILED(dw_->CreateTextLayout(t.c_str(), static_cast<UINT32>(t.size()), f, r.right - r.left, r.bottom - r.top, &l))) return;
    for (size_t i = 0; i < ranges.size() && i < status.size(); ++i) {
        const DWRITE_TEXT_RANGE tr{ranges[i].first, ranges[i].second};
        const UINT32 c = status[i] == 1 ? color::kOk : status[i] == 2 ? color::kRed : status[i] == 3 ? color::kFocus : 0x9A9EA6;
        l->SetDrawingEffect(brush(c), tr);
        if (status[i] == 3) l->SetUnderline(TRUE, tr);
        if (status[i] == 2) {  // pink background behind wrong characters
            DWRITE_HIT_TEST_METRICS m[4];
            UINT32 n = 0;
            if (SUCCEEDED(l->HitTestTextRange(tr.startPosition, tr.length, r.left, r.top, m, 4, &n)))
                for (UINT32 k = 0; k < n; ++k) fill({m[k].left, m[k].top, m[k].left + m[k].width, m[k].top + m[k].height}, 0xFDE2E7, 2);
        }
    }
    rt_->DrawTextLayout(D2D1::Point2F(r.left, r.top), l, brush(0x9A9EA6), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    l->Release();
}

void Renderer::draw(const Widget& wd, bool hover, bool pressed, bool focused) {
    const auto& r = wd.r;
    const UINT32 fg = wd.enabled ? wd.fg : color::kDisabled;
    switch (wd.kind) {
        case Kind::Label:
            text(wd.text, r, wd.size, fg, wd.bold, false, wd.sub.empty());
            break;
        case Kind::Card:
            fill(r, color::kSurface, 6);
            stroke(r, color::kLine, 6);
            break;
        case Kind::Banner:
            fill(r, color::kWarnBg, 4);
            text(wd.text, {r.left + 12, r.top, r.right - 12, r.bottom}, 13, color::kWarn);
            break;
        case Kind::Divider:
            line(r.left, r.top, r.right, r.bottom, color::kLine, 1.f);
            break;
        case Kind::Toggle: {
            const float h = 30, wdt = 56, cy = (r.top + r.bottom) / 2;
            D2D1_RECT_F t{r.left, cy - h / 2, r.left + wdt, cy + h / 2};
            fill(t, wd.checked ? (wd.enabled ? color::kRed : color::kDisabled) : 0xC8CBD0, h / 2);
            const float kx = wd.checked ? t.right - h / 2 : t.left + h / 2;
            rt_->FillEllipse(D2D1::Ellipse(D2D1::Point2F(kx, cy), h / 2 - 4, h / 2 - 4), brush(0xFFFFFF));
            text(wd.text, {t.right + 14, r.top, r.right, r.bottom}, wd.size, fg, true);
            if (focused) stroke({t.left - 3, t.top - 3, t.right + 3, t.bottom + 3}, color::kFocus, h / 2 + 3, 1.5f);
            break;
        }
        case Kind::Segment: {
            const bool on = wd.checked;
            fill(r, on ? color::kRed : (hover ? color::kHover : color::kSurface), 6);
            if (!on) stroke(r, color::kLine, 6);
            text(wd.text, r, wd.size, on ? 0xFFFFFF : fg, true, true);
            if (focused) stroke({r.left - 2, r.top - 2, r.right + 2, r.bottom + 2}, color::kFocus, 7, 1.5f);
            break;
        }
        case Kind::Checkbox:
        case Kind::Radio: {
            const float b = 22, cy = wd.sub.empty() ? (r.top + r.bottom) / 2 : r.top + 13;
            D2D1_RECT_F box{r.left, cy - b / 2, r.left + b, cy + b / 2};
            if (wd.kind == Kind::Checkbox) {
                if (wd.checked) {
                    fill(box, wd.enabled ? color::kRed : color::kDisabled, 4);
                    icon(Icon::Check, {box.left + 2, box.top + 2, box.right - 2, box.bottom - 2}, 0xFFFFFF);
                } else {
                    fill(box, 0xFFFFFF, 4);
                    stroke(box, hover ? color::kRed : 0x8A8F98, 4, 1.5f);
                }
            } else {
                const D2D1_POINT_2F c = D2D1::Point2F((box.left + box.right) / 2, cy);
                rt_->FillEllipse(D2D1::Ellipse(c, b / 2, b / 2), brush(0xFFFFFF));
                rt_->DrawEllipse(D2D1::Ellipse(c, b / 2 - 0.75f, b / 2 - 0.75f),
                                 brush(wd.checked ? (wd.enabled ? color::kRed : color::kDisabled) : (hover ? color::kRed : 0x8A8F98)), 1.5f);
                if (wd.checked) rt_->FillEllipse(D2D1::Ellipse(c, 6, 6), brush(wd.enabled ? color::kRed : color::kDisabled));
            }
            if (wd.sub.empty()) {
                text(wd.text, {box.right + 10, r.top, r.right, r.bottom}, wd.size, fg, wd.bold);
            } else {
                text(wd.text, {box.right + 10, r.top, r.right, r.top + 26}, wd.size, fg, wd.bold);
                text(wd.sub, {box.right + 10, r.top + 26, r.right, r.bottom}, 12.5f, wd.enabled ? color::kTextSub : color::kDisabled,
                     false, false, false);
            }
            if (focused) stroke({box.left - 3, box.top - 3, box.right + 3, box.bottom + 3}, color::kFocus, 5, 1.5f);
            break;
        }
        case Kind::Button: {
            UINT32 bg = wd.primary ? (wd.enabled ? (pressed ? 0x9E001C : hover ? 0xD6143A : color::kRed) : color::kDisabled)
                                   : (hover ? color::kHover : color::kSurface);
            fill(r, bg, 5);
            if (!wd.primary) stroke(r, wd.enabled ? color::kLine : 0xE4E6EA, 5);
            text(wd.text, r, wd.size, wd.primary ? 0xFFFFFF : (wd.enabled ? color::kRed : color::kDisabled), true, true);
            if (focused) stroke({r.left - 3, r.top - 3, r.right + 3, r.bottom + 3}, color::kFocus, 7, 1.5f);
            break;
        }
        case Kind::LinkButton:
            text(wd.text, r, wd.size, wd.enabled ? color::kRed : color::kDisabled, true);
            if (hover) line(r.left, r.bottom - 6, r.left + measure(wd.text, wd.size, true), r.bottom - 6, color::kRed, 1);
            if (focused) stroke(r, color::kFocus, 3, 1.2f);
            break;
        case Kind::Chip: {
            fill(r, wd.primary ? color::kChipBg : 0xEEF0F2, 6);
            if (wd.primary) stroke(r, color::kChipLine, 6);
            text(wd.text, r, wd.size, wd.primary ? color::kRed : color::kText, wd.bold, true);
            break;
        }
        case Kind::IconOnly:
            icon(wd.icon, r, fg);
            break;
        case Kind::Custom:
            if (wd.paint) wd.paint(rt_, r);
            if (focused) stroke({r.left - 2, r.top - 2, r.right + 2, r.bottom + 2}, color::kFocus, 4, 1.5f);
            break;
        case Kind::Tab: {
            const UINT32 c = wd.checked ? color::kRed : (hover ? color::kText : 0x2A2C30);
            const float tw = measure(wd.text, wd.size, wd.checked);
            const float total = 26 + 12 + tw, x0 = (r.left + r.right - total) / 2;
            icon(wd.icon, {x0, (r.top + r.bottom) / 2 - 13, x0 + 26, (r.top + r.bottom) / 2 + 13}, c);
            text(wd.text, {x0 + 38, r.top, r.right, r.bottom}, wd.size, c, wd.checked);
            if (wd.checked) fill({r.left + 12, r.bottom - 4, r.right - 12, r.bottom}, color::kRed);
            if (focused) stroke({r.left + 4, r.top + 6, r.right - 4, r.bottom - 8}, color::kFocus, 4, 1.5f);
            break;
        }
        case Kind::NavItem:
            if (wd.checked) fill(r, color::kChipBg, 5);
            else if (hover) fill(r, 0xEDEEF0, 5);
            if (wd.checked) fill({r.left, r.top + 8, r.left + 3, r.bottom - 8}, color::kRed, 1.5f);
            text(wd.text, {r.left + 16, r.top, r.right, r.bottom}, wd.size, wd.checked ? color::kRed : fg, wd.checked);
            if (focused) stroke(r, color::kFocus, 5, 1.5f);
            break;
    }
}

}  // namespace bgtv::ui
