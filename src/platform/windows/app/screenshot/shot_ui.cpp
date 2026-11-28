// CaptureSession UI: overlay painting (Direct2D, physical-pixel target), compact toolbar
// ("Mẫu 01 tinh gọn"), "Pixel & màu" inspector, tooltips, menus. Nothing drawn here is ever part of
// the exported image: exports come only from render_final().
#include <windows.h>
#include "i18n.hpp"
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <map>

#include "shot_module.hpp"
#include "shot_session.hpp"

namespace bgtv::shot {

namespace {
constexpr UINT32 kAccent = 0xC8102E, kCharcoal = 0x1F2328, kMuted = 0x5E626A, kLine = 0xD6D9DE, kSel = 0x1E88E5, kHover = 0xF0F1F3,
                 kActive = 0xFDE7EA, kWhite = 0xFFFFFF;
enum Id { T_PEN = 1, T_ARROW, T_RECT, T_ELLIPSE, T_TEXT, T_HIGHLIGHT, T_MOSAIC, T_UNDO, T_COLOR, T_RULER, T_MAGNIFIER, T_EYEDROP, T_PIN,
          T_COPY, T_SAVE, T_DONE, T_CLOSE, T_MORE };
Tool tool_of(int id) {
    switch (id) {
        case T_PEN: return Tool::Pen;
        case T_ARROW: return Tool::Arrow;
        case T_RECT: return Tool::Rect;
        case T_ELLIPSE: return Tool::Ellipse;
        case T_TEXT: return Tool::Text;
        case T_HIGHLIGHT: return Tool::Highlighter;
        case T_MOSAIC: return Tool::Mosaic;
        case T_RULER: return Tool::Ruler;
        case T_EYEDROP: return Tool::Eyedropper;
        default: return Tool::None;
    }
}
bool inside(const D2D1_RECT_F& r, PointPx p) { return p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom; }
D2D1_RECT_F R(float l, float t, float r, float b) { return D2D1::RectF(l, t, r, b); }

IDWriteTextFormat* text_format(float px, bool bold) {
    static std::map<std::pair<int, bool>, IDWriteTextFormat*> cache;
    const auto key = std::make_pair(static_cast<int>(px * 4), bold);
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    IDWriteTextFormat* f = nullptr;
    if (auto* dw = Gfx::get().dwrite)
        dw->CreateTextFormat(L"Segoe UI", nullptr, bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                             DWRITE_FONT_STRETCH_NORMAL, px, L"vi-VN", &f);
    if (f) {
        f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
    cache[key] = f;
    return f;
}
float measure(const std::wstring& t, float px, bool bold) {
    auto* dw = Gfx::get().dwrite;
    IDWriteTextFormat* f = text_format(px, bold);
    if (!dw || !f) return t.size() * px * 0.55f;
    IDWriteTextLayout* l = nullptr;
    float w = t.size() * px * 0.55f;
    if (SUCCEEDED(dw->CreateTextLayout(t.c_str(), static_cast<UINT32>(t.size()), f, 10000.f, 100.f, &l))) {
        DWRITE_TEXT_METRICS m{};
        if (SUCCEEDED(l->GetMetrics(&m))) w = m.widthIncludingTrailingWhitespace;
        l->Release();
    }
    return w;
}
}  // namespace

// ---- device ----------------------------------------------------------------------------------
D2D1_RECT_F CaptureSession::rf(const RectPx& r) const {
    return R(static_cast<float>(r.left), static_cast<float>(r.top), static_cast<float>(r.right), static_cast<float>(r.bottom));
}

ID2D1SolidColorBrush* CaptureSession::brush(UINT32 rgb, float a) {
    const UINT64 key = (static_cast<UINT64>(rgb) << 8) | static_cast<UINT64>(std::clamp(a, 0.f, 1.f) * 255);
    for (auto& [k, b] : brushes_)
        if (k == key) return b;
    ID2D1SolidColorBrush* b = nullptr;
    rt_->CreateSolidColorBrush(D2D1::ColorF(((rgb >> 16) & 0xFF) / 255.f, ((rgb >> 8) & 0xFF) / 255.f, (rgb & 0xFF) / 255.f, a), &b);
    brushes_.push_back({key, b});
    return b;
}

void CaptureSession::release(std::vector<Tile>& v) {
    for (auto& t : v)
        if (t.bmp) t.bmp->Release();
    v.clear();
}

bool CaptureSession::upload(const Raster& src, PointPx at, std::vector<Tile>& out) {
    release(out);
    if (!rt_ || !src.valid()) return false;
    const int max = static_cast<int>(std::min<UINT32>(rt_->GetMaximumBitmapSize(), 4096));
    const auto props = D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96.f, 96.f);
    for (int y = 0; y < src.height; y += max)
        for (int x = 0; x < src.width; x += max) {
            const int w = std::min(max, src.width - x), h = std::min(max, src.height - y);
            Tile t;
            t.r = {at.x + x, at.y + y, at.x + x + w, at.y + y + h};
            if (FAILED(rt_->CreateBitmap(D2D1::SizeU(w, h), src.row(y) + static_cast<size_t>(x) * 4, static_cast<UINT32>(src.stride), props, &t.bmp))) {
                release(out);
                return false;
            }
            out.push_back(t);
        }
    return true;
}

bool CaptureSession::create_device() {
    if (rt_) return true;
    auto& g = Gfx::get();
    if (!g.d2d || !hwnd_) return false;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), 96.f, 96.f);
    const auto hp = D2D1::HwndRenderTargetProperties(hwnd_, D2D1::SizeU(rc.right, rc.bottom), D2D1_PRESENT_OPTIONS_NONE);
    HRESULT hr = g.d2d->CreateHwndRenderTarget(props, hp, &rt_);
    if (FAILED(hr)) {  // hardware unavailable: software rasteriser
        props.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE;
        hr = g.d2d->CreateHwndRenderTarget(props, hp, &rt_);
        software_rt_ = SUCCEEDED(hr);
    }
    if (FAILED(hr)) {
        rt_ = nullptr;
        return false;
    }
    rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    if (!upload(frame_.pixels, {0, 0}, src_tiles_)) {
        discard_device();
        return false;
    }
    comp_rev_ = 0;
    return true;
}

void CaptureSession::discard_device() {
    release(src_tiles_);
    release(comp_tiles_);
    for (auto& [k, b] : brushes_)
        if (b) b->Release();
    brushes_.clear();
    if (rt_) {
        rt_->Release();
        rt_ = nullptr;
    }
    comp_rev_ = 0;
}

// ---- layout ----------------------------------------------------------------------------------
void CaptureSession::layout_ui() {
    if (!hwnd_) return;
    const auto& st = ScreenshotModule::get().settings();
    const RectPx crop = doc_.crop();
    const bool editing = state_ != State::Selecting && state_ != State::Idle && state_ != State::Acquiring && !crop.empty();
    const PointPx anchor = editing ? PointPx{(crop.left + crop.right) / 2, (crop.top + crop.bottom) / 2} : cur_;
    int mon = frame_.map.monitor_at(anchor);
    if (mon < 0) mon = frame_.map.monitor_at(cur_);
    const RectPx mr = mon >= 0 ? frame_.map.monitors()[mon].rect : RectPx{0, 0, frame_.map.width(), frame_.map.height()};
    ui_scale_ = (mon >= 0 ? frame_.map.monitors()[mon].dpi : 96) / 96.f;
    const float s = ui_scale_;

    // toolbar
    tb_.clear();
    tb_visible_ = editing;
    overflow_ = false;
    if (tb_visible_) {
        struct Spec { int id; float w; bool drop; bool sep; };
        auto build = [&](bool overflow) {
            std::vector<Spec> v = {{T_PEN, 34, false, false},     {T_ARROW, 34, false, false}, {T_RECT, 34, false, false},
                                   {T_ELLIPSE, 34, false, false}, {T_TEXT, 34, false, false},  {T_HIGHLIGHT, 34, false, false},
                                   {T_MOSAIC, 34, false, true},   {T_UNDO, 34, false, false},  {T_COLOR, 50, true, true}};
            if (overflow) v.push_back({T_MORE, 34, false, true});
            else {
                v.push_back({T_RULER, 34, false, false});
                v.push_back({T_MAGNIFIER, 34, false, false});
                v.push_back({T_EYEDROP, 34, false, false});
                v.push_back({T_PIN, 34, false, true});
            }
            const float cw = 40 + measure(TR(L"Sao chép"), 14, false) + 22, sw = 40 + measure(TR(L"Lưu"), 14, false) + 22;
            v.push_back({T_COPY, cw, true, false});
            v.push_back({T_SAVE, sw, true, true});
            v.push_back({T_DONE, 40, false, false});
            v.push_back({T_CLOSE, 34, false, false});
            return v;
        };
        auto total = [&](const std::vector<Spec>& v) {
            float w = 12;
            for (auto& x : v) w += x.w + (x.sep ? 17 : 4);
            return w;
        };
        auto specs = build(false);
        float W = total(specs) * s;
        if (W > mr.width() - 16 * s) {  // not enough width: secondary group goes to the overflow menu
            specs = build(true);
            W = total(specs) * s;
            overflow_ = true;
        }
        const float H = 46 * s, gap = 8 * s, foot = 26 * s;
        float x = std::clamp(static_cast<float>(crop.right) - W, mr.left + 8 * s, std::max(mr.left + 8 * s, mr.right - 8 * s - W));
        float y = crop.bottom + gap;
        tb_above_ = false;
        if (y + H + foot > mr.bottom - 4 * s) {
            if (crop.top - gap - H - foot >= mr.top + 4 * s) {
                y = crop.top - gap - H;
                tb_above_ = true;
            } else {
                y = std::clamp(static_cast<float>(crop.bottom) - gap - H - foot, mr.top + 8 * s, mr.bottom - H - foot - 8 * s);  // floats inside
            }
        }
        tb_rect_ = R(x, y, x + W, y + H);
        float cx = x + 6 * s;
        for (auto& sp : specs) {
            TbItem it;
            it.id = sp.id;
            it.r = R(cx, y + 6 * s, cx + sp.w * s, y + H - 6 * s);
            it.has_drop = sp.drop;
            if (sp.drop) it.drop = R(it.r.right - (sp.id == T_COLOR ? 16 : 22) * s, it.r.top, it.r.right, it.r.bottom);
            it.sep_after = sp.sep;
            tb_.push_back(it);
            cx += (sp.w + (sp.sep ? 17 : 4)) * s;
        }
        footer_rect_ = tb_above_ ? R(x, y - foot, x + W, y - 2 * s) : R(x, y + H + 2 * s, x + W, y + H + foot);
    }

    // inspector
    insp_rect_ = {};
    palette_cells_.clear();
    if (st.inspector_visible && state_ != State::Idle) {
        const float w = 330 * s, pad = 14 * s;
        const auto& pal = ScreenshotModule::get().palette();
        const int per_row = 10;
        const int rows = st.palette_expanded ? static_cast<int>((pal.size() + 1 + per_row - 1) / per_row) : 0;
        const float h = (296 + (st.palette_expanded ? rows * 30 + 28 : 0)) * s;
        float x, y;
        if (!editing) {  // follows the cursor while selecting, never under it
            x = cur_.x + 28 * s;
            if (x + w > mr.right - 8 * s) x = cur_.x - 28 * s - w;
            y = cur_.y + 28 * s;
            if (y + h > mr.bottom - 8 * s) y = cur_.y - 28 * s - h;
        } else {
            x = crop.right + 12 * s;
            if (x + w > mr.right - 8 * s) x = crop.left - 12 * s - w;
            if (x < mr.left + 8 * s) x = mr.right - 8 * s - w;  // no room outside: float inside
            y = static_cast<float>(crop.top);
        }
        x = std::clamp(x, mr.left + 8 * s, std::max(mr.left + 8 * s, mr.right - 8 * s - w));
        y = std::clamp(y, mr.top + 8 * s, std::max(mr.top + 8 * s, mr.bottom - 8 * s - h));
        D2D1_RECT_F ir = R(x, y, x + w, y + h);
        if (tb_visible_ && ir.left < tb_rect_.right && ir.right > tb_rect_.left && ir.top < footer_rect_.bottom && ir.bottom > tb_rect_.top) {
            const float up = std::min(tb_rect_.top, footer_rect_.top) - 8 * s - h;
            if (up >= mr.top + 8 * s) ir = R(x, up, x + w, up + h);
        }
        insp_rect_ = ir;
        x = ir.left;
        y = ir.top;
        const int zoom = st.magnifier_zoom;
        int cells = static_cast<int>(132 * s) / zoom;
        if (cells % 2 == 0) --cells;
        const float box = static_cast<float>(cells * zoom);
        mag_rect_ = R(x + pad, y + 56 * s, x + pad + box, y + 56 * s + box * 0.75f);
        fmt_rect_ = R(x + 54 * s, y + 204 * s, x + 128 * s, y + 236 * s);
        value_rect_ = R(x + 136 * s, y + 204 * s, x + 276 * s, y + 236 * s);
        copy_rect_ = R(x + 284 * s, y + 204 * s, x + 316 * s, y + 236 * s);
        palette_hdr_ = R(x + pad, y + 256 * s, x + w - pad, y + 288 * s);
        palette_add_ = {};
        if (st.palette_expanded) {
            for (size_t i = 0; i <= pal.size(); ++i) {
                const float cx = x + pad + (i % per_row) * 30 * s, cy = y + 294 * s + (i / per_row) * 30 * s;
                const D2D1_RECT_F c = R(cx, cy, cx + 24 * s, cy + 24 * s);
                if (i < pal.size()) palette_cells_.push_back(c);
                else palette_add_ = c;
            }
        }
    }
}

bool CaptureSession::in_ui(PointPx p) const {
    if (tb_visible_ && (inside(tb_rect_, p) || inside(footer_rect_, p))) return true;
    return insp_rect_.right > insp_rect_.left && inside(insp_rect_, p);
}

int CaptureSession::toolbar_hit(PointPx p, bool* on_drop) const {
    if (!tb_visible_) return 0;
    for (const auto& it : tb_)
        if (inside(it.r, p)) {
            if (on_drop) *on_drop = it.has_drop && inside(it.drop, p);
            return it.id;
        }
    return 0;
}

std::wstring CaptureSession::tooltip_for(int id) const {
    const auto& st = ScreenshotModule::get().settings();
    switch (id) {
        case T_PEN: return TR(L"Bút (P)");
        case T_ARROW: return TR(L"Mũi tên (A)");
        case T_RECT: return TR(L"Hình chữ nhật (R) · Shift: hình vuông");
        case T_ELLIPSE: return TR(L"Elip (E) · Shift: hình tròn");
        case T_TEXT: return TR(L"Văn bản (T) · Ctrl+Enter hoặc Esc: xong");
        case T_HIGHLIGHT: return TR(L"Tô sáng (H)");
        case T_MOSAIC: return TR(L"Mosaic — làm mờ vùng (M)");
        case T_UNDO: return TR(L"Hoàn tác (Ctrl+Z) · Làm lại: Ctrl+Y");
        case T_COLOR: return TR(L"Màu nét vẽ · ▾ độ dày, cỡ chữ");
        case T_RULER: return TR(L"Thước đo pixel (L) · Shift: đo hình chữ nhật");
        case T_MAGNIFIER: return TR(L"Kính lúp pixel — bật/tắt bảng Pixel & màu (N)");
        case T_EYEDROP: return TR(L"Ống hút màu (I)");
        case T_PIN: return TR(L"Ghim ảnh lên màn hình (") + format_chord(st.key_pin) + L")";
        case T_COPY: return TR(L"Sao chép ảnh (") + format_chord(st.key_copy) + TR(L") · ▾ tọa độ, mã màu");
        case T_SAVE: return TR(L"Lưu (") + format_chord(st.key_save) + TR(L") · ▾ lưu nhanh, định dạng");
        case T_DONE: return TR(L"Hoàn tất — sao chép ảnh và đóng (Enter)");
        case T_CLOSE: return TR(L"Thoát (") + format_chord(st.key_cancel) + L")";
        case T_MORE: return TR(L"Công cụ khác");
        default: return {};
    }
}

// ---- painting --------------------------------------------------------------------------------
void CaptureSession::text(ID2D1RenderTarget* rt, const std::wstring& t, const D2D1_RECT_F& r, float size, UINT32 c, bool bold,
                          DWRITE_TEXT_ALIGNMENT align) {
    IDWriteTextFormat* f = text_format(size * S(), bold);
    if (!f || t.empty()) return;
    f->SetTextAlignment(align);
    rt->DrawTextW(t.c_str(), static_cast<UINT32>(t.size()), f, r, brush(c), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void CaptureSession::pill(ID2D1RenderTarget* rt, const std::wstring& t, float x, float y, bool above) {
    const float s = S(), w = measure(t, 13 * s, false) + 16 * s, h = 24 * s;
    const float top = above ? y - h - 4 * s : y + 4 * s;
    const float l = std::clamp(x, 0.f, std::max(0.f, frame_.map.width() - w));
    const D2D1_RECT_F r = R(l, std::max(0.f, top), l + w, std::max(0.f, top) + h);
    rt->FillRoundedRectangle(D2D1::RoundedRect(r, 4 * s, 4 * s), brush(0x16181C, 0.88f));
    text(rt, t, R(r.left + 8 * s, r.top, r.right - 4 * s, r.bottom), 13, kWhite);
}

void CaptureSession::paint() {
    if (!create_device()) return;
    rt_->BeginDraw();
    rt_->SetTransform(D2D1::Matrix3x2F::Identity());
    rt_->Clear(D2D1::ColorF(0, 0, 0, 1));
    for (auto& t : src_tiles_) rt_->DrawBitmap(t.bmp, rf(t.r), 1.f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    const float s = S();
    const bool selecting = state_ == State::Selecting;
    RectPx crop = doc_.crop();
    if (selecting && mode_ == SessionMode::ColorPick) crop = {};
    else if (selecting) crop = (sub_ == Sub::Selecting && moved_) ? clamp_rect(rect_from_drag(down_, cur_), frame_.map.width(), frame_.map.height())
                                                             : hover_window_.value_or(RectPx{});
    const float W = static_cast<float>(frame_.map.width()), H = static_cast<float>(frame_.map.height());
    ID2D1SolidColorBrush* dim = brush(0x000000, 0.45f);
    if (crop.empty()) {
        rt_->FillRectangle(R(0, 0, W, H), dim);
    } else {
        const D2D1_RECT_F c = rf(crop);
        rt_->FillRectangle(R(0, 0, W, c.top), dim);
        rt_->FillRectangle(R(0, c.bottom, W, H), dim);
        rt_->FillRectangle(R(0, c.top, c.left, c.bottom), dim);
        rt_->FillRectangle(R(c.right, c.top, W, c.bottom), dim);
    }
    if (!selecting && !crop.empty()) {
        // Preview == export: the same compositor output, drawn 1:1.
        if (const Raster* fr = final_raster()) {
            if (comp_rev_ != final_rev_ || !(comp_crop_ == crop)) {
                upload(*fr, {crop.left, crop.top}, comp_tiles_);
                comp_rev_ = final_rev_;
                comp_crop_ = crop;
            }
            for (auto& t : comp_tiles_) rt_->DrawBitmap(t.bmp, rf(t.r), 1.f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
        }
        rt_->PushAxisAlignedClip(rf(crop), D2D1_ANTIALIAS_MODE_ALIASED);
        if (has_live_) {
            if (live_.type == Tool::Mosaic) draw_mosaic_preview(rt_, live_, s);
            else draw_annotation(rt_, live_);
        }
        if (edit_) paint_editor(rt_);  // live text over the image (export layout), clipped like the export
        rt_->PopAxisAlignedClip();
        if (selected_) {
            if (const Annotation* a = doc_.find(selected_)) {
                const BoundsF b = geometry_box(*a);
                const D2D1_RECT_F r = R(static_cast<float>(b.l) - 2, static_cast<float>(b.t) - 2, static_cast<float>(b.r) + 2, static_cast<float>(b.b) + 2);
                rt_->DrawRectangle(r, brush(kSel), 1.f);
                if (a->type != Tool::Text) {
                    const float xs[3] = {static_cast<float>(b.l), static_cast<float>((b.l + b.r) / 2), static_cast<float>(b.r)};
                    const float ys[3] = {static_cast<float>(b.t), static_cast<float>((b.t + b.b) / 2), static_cast<float>(b.b)};
                    for (int i = 0; i < 3; ++i)
                        for (int j = 0; j < 3; ++j) {
                            if (i == 1 && j == 1) continue;
                            const D2D1_RECT_F hr = R(xs[i] - 3 * s, ys[j] - 3 * s, xs[i] + 3 * s, ys[j] + 3 * s);
                            rt_->FillRectangle(hr, brush(kWhite));
                            rt_->DrawRectangle(hr, brush(kSel), 1.f);
                        }
                }
            }
        }
    }
    if (!crop.empty()) {
        const D2D1_RECT_F c = rf(crop);
        rt_->DrawRectangle(R(c.left - 0.5f, c.top - 0.5f, c.right + 0.5f, c.bottom + 0.5f), brush(kSel), 1.f);
        if (!selecting) {
            const float xs[3] = {c.left, (c.left + c.right) / 2, c.right}, ys[3] = {c.top, (c.top + c.bottom) / 2, c.bottom};
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j) {
                    if (i == 1 && j == 1) continue;
                    const float hs = 4 * s;
                    const D2D1_RECT_F hr = R(xs[i] - hs, ys[j] - hs, xs[i] + hs, ys[j] + hs);
                    rt_->FillRectangle(hr, brush(kWhite));
                    rt_->DrawRectangle(hr, brush(kSel), 1.f);
                }
        }
        pill(rt_, describe_rect(crop), c.left, c.top - 6 * s, c.top > 34 * s);
    }
    if (selecting && sub_ != Sub::Selecting) {
        const int m = std::max(0, frame_.map.monitor_at(cur_));
        const RectPx mr = frame_.map.monitors().empty() ? RectPx{0, 0, frame_.map.width(), frame_.map.height()} : frame_.map.monitors()[m].rect;
        const std::wstring hint = mode_ == SessionMode::QuickSave   ? TR(L"Lưu nhanh: kéo hoặc click để chọn vùng — ảnh được lưu ngay · Esc: Thoát")
                                  : mode_ == SessionMode::ColorPick ? TR(L"Lấy mã màu: click vào điểm ảnh để sao chép mã màu · ←↑→↓ dịch 1 pixel · Esc: Thoát")
                                                                    : TR(L"Kéo để chọn vùng · Click để chọn cửa sổ · Esc: Thoát");
        pill(rt_, hint, (mr.left + mr.right) / 2.f - measure(hint, 13 * s, false) / 2, mr.top + 16 * s, false);
    }
    if (ruler_has_) {
        const D2D1_POINT_2F a = D2D1::Point2F(ruler_a_.x + 0.5f, ruler_a_.y + 0.5f), b = D2D1::Point2F(ruler_b_.x + 0.5f, ruler_b_.y + 0.5f);
        std::wstring label;
        if (ruler_rect_) {
            const RectPx r = rect_from_drag(ruler_a_, ruler_b_);
            rt_->DrawRectangle(R(r.left + 0.5f, r.top + 0.5f, r.right - 0.5f, r.bottom - 0.5f), brush(0xFF00C8), 1.f);
            label = describe_rect(r);
        } else {
            rt_->DrawLine(a, b, brush(0x000000, 0.6f), 3.f);
            rt_->DrawLine(a, b, brush(0xFF00C8), 1.f);
            label = describe_segment(measure_segment(ruler_a_, ruler_b_));
        }
        pill(rt_, label, b.x + 12 * s, b.y + 8 * s, false);
    }
    if (tb_visible_) paint_toolbar(rt_);
    if (insp_rect_.right > insp_rect_.left) paint_inspector(rt_);
    if (tooltip_on_ && hover_id_) {
        for (const auto& it : tb_)
            if (it.id == hover_id_) {
                const std::wstring t = tooltip_for(it.id);
                pill(rt_, t, it.r.left, tb_above_ ? tb_rect_.top - 4 * s : tb_rect_.bottom + 28 * s, tb_above_);
            }
    }
    if (!toast_.empty()) {
        const float tw = measure(toast_, 13 * s, false) + 16 * s;
        float x, y;
        if (tb_visible_) {
            x = tb_rect_.left;
            y = tb_above_ ? tb_rect_.top - 34 * s : tb_rect_.bottom + 30 * s;
        } else {
            x = cur_.x - tw / 2;
            y = cur_.y + 30 * s;
        }
        const D2D1_RECT_F r = R(x, y, x + tw, y + 26 * s);
        rt_->FillRoundedRectangle(D2D1::RoundedRect(r, 5 * s, 5 * s), brush(toast_error_ ? 0xB00020 : 0x16181C, 0.92f));
        text(rt_, toast_, R(r.left + 8 * s, r.top, r.right, r.bottom), 13, kWhite);
    }
    const HRESULT hr = rt_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {  // device lost: rebuild from the frame / document we still own
        discard_device();
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void CaptureSession::paint_editor(ID2D1RenderTarget* rt) {
    DWORD s0 = 0, s1 = 0;
    const Annotation a = editor_annotation(&s0, &s1);
    const float sc = S();
    const float w = static_cast<float>(std::max(a.text_w, a.font_px)), h = static_cast<float>(std::max(a.text_h, a.font_px * 1.3));
    const float x = static_cast<float>(edit_at_.x), y = static_cast<float>(edit_at_.y), pad = 4 * sc;
    // Transparent box with a dashed frame (UI only, like Lightshot): white under black dashes so the
    // frame reads on light and dark backgrounds; the image inside stays fully visible.
    const float minw = static_cast<float>(a.font_px * 4);
    const D2D1_RECT_F box = R(std::floor(x - pad) + 0.5f, std::floor(y - pad) + 0.5f, std::floor(x + std::max(w, minw) + pad) + 0.5f,
                              std::floor(y + h + pad) + 0.5f);
    rt->DrawRectangle(box, brush(kWhite, 0.9f), 1.f);
    rt->DrawRectangle(box, brush(0x000000), 1.f, Gfx::get().dash);
    TextGeometry g;
    text_geometry(a, s0, s1, g);
    for (const auto& r : g.selection) rt->FillRectangle(r, brush(kSel, 0.35f));
    if (!a.text.empty()) draw_annotation(rt, a);
    if (caret_on_ && GetFocus() == edit_ && g.caret.bottom > g.caret.top) {
        rt->FillRectangle(R(g.caret.left - 1, g.caret.top - 1, g.caret.right + 1, g.caret.bottom + 1), brush(kWhite, 0.9f));
        rt->FillRectangle(g.caret, brush(a.color));
    }
}

void CaptureSession::paint_icon(ID2D1RenderTarget* rt, int id, const D2D1_RECT_F& box, UINT32 color) {
    const float s = S(), sz = 20 * s;
    const float ox = (box.left + box.right) / 2 - sz / 2, oy = (box.top + box.bottom) / 2 - sz / 2, u = sz / 20;
    auto P = [&](float x, float y) { return D2D1::Point2F(ox + x * u, oy + y * u); };
    ID2D1SolidColorBrush* b = brush(color);
    const float sw = 1.6f * s;
    auto L = [&](float x0, float y0, float x1, float y1) { rt->DrawLine(P(x0, y0), P(x1, y1), b, sw, Gfx::get().round); };
    auto poly = [&](std::initializer_list<std::pair<float, float>> pts, bool closed) {
        auto it = pts.begin();
        auto prev = *it;
        for (++it; it != pts.end(); ++it) {
            L(prev.first, prev.second, it->first, it->second);
            prev = *it;
        }
        if (closed) L(prev.first, prev.second, pts.begin()->first, pts.begin()->second);
    };
    switch (id) {
        case T_PEN: poly({{5, 15}, {14, 6}, {16.5f, 8.5f}, {7.5f, 17.5f}, {4, 18}}, true); L(12, 8, 14.5f, 10.5f); break;
        case T_ARROW: L(4, 16, 15.5f, 4.5f); L(15.5f, 4.5f, 9, 4.5f); L(15.5f, 4.5f, 15.5f, 11); break;
        case T_RECT: rt->DrawRectangle(R(P(3, 5).x, P(3, 5).y, P(17, 15).x, P(17, 15).y), b, sw); break;
        case T_ELLIPSE: rt->DrawEllipse(D2D1::Ellipse(P(10, 10), 7 * u, 5.5f * u), b, sw); break;
        case T_TEXT: L(4.5f, 4.5f, 15.5f, 4.5f); L(10, 4.5f, 10, 16.5f); L(7.5f, 16.5f, 12.5f, 16.5f); break;
        case T_HIGHLIGHT:
            poly({{6.5f, 12.5f}, {13, 6}, {16, 9}, {9.5f, 15.5f}}, true);
            poly({{6.5f, 12.5f}, {5, 16}, {9.5f, 15.5f}}, false);
            rt->DrawLine(P(3, 18.5f), P(17, 18.5f), brush(0xF2B705), 2.2f * s);
            break;
        case T_MOSAIC:
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j) {
                    const D2D1_RECT_F c = R(P(3 + i * 4.7f, 3 + j * 4.7f).x, P(3 + i * 4.7f, 3 + j * 4.7f).y, P(3 + (i + 1) * 4.7f, 3 + (j + 1) * 4.7f).x,
                                            P(3 + (i + 1) * 4.7f, 3 + (j + 1) * 4.7f).y);
                    if ((i + j) % 2 == 0) rt->FillRectangle(c, b);
                    else rt->DrawRectangle(c, b, 1.f * s);
                }
            break;
        case T_UNDO: {
            L(4, 8, 8, 4.5f); L(4, 8, 8, 11.5f);
            ID2D1PathGeometry* g = nullptr;
            if (SUCCEEDED(Gfx::get().d2d->CreatePathGeometry(&g))) {
                ID2D1GeometrySink* k = nullptr;
                if (SUCCEEDED(g->Open(&k))) {
                    k->BeginFigure(P(4, 8), D2D1_FIGURE_BEGIN_HOLLOW);
                    k->AddLine(P(12, 8));
                    k->AddBezier(D2D1::BezierSegment(P(17.5f, 8), P(17.5f, 16), P(12, 16)));
                    k->AddLine(P(7, 16));
                    k->EndFigure(D2D1_FIGURE_END_OPEN);
                    k->Close();
                    k->Release();
                    rt->DrawGeometry(g, b, sw, Gfx::get().round);
                }
                g->Release();
            }
            break;
        }
        case T_RULER:
            poly({{2.5f, 13}, {13, 2.5f}, {17.5f, 7}, {7, 17.5f}}, true);
            L(6, 9.5f, 7.8f, 11.3f); L(8.5f, 7, 9.7f, 8.2f); L(11, 4.5f, 12.8f, 6.3f);
            break;
        case T_MAGNIFIER:
            rt->DrawEllipse(D2D1::Ellipse(P(8.5f, 8.5f), 5.5f * u, 5.5f * u), b, sw);
            L(12.5f, 12.5f, 17, 17); L(6, 8.5f, 11, 8.5f); L(8.5f, 6, 8.5f, 11);
            break;
        case T_EYEDROP:
            L(4, 16, 11.5f, 8.5f); L(4, 16, 3.5f, 16.5f);
            poly({{10, 7}, {13, 10}}, false);
            rt->DrawEllipse(D2D1::Ellipse(P(14, 6), 2.8f * u, 2.8f * u), b, sw);
            break;
        case T_PIN:
            poly({{11, 3}, {17, 9}, {14.5f, 10}, {11.5f, 13}, {10, 15.5f}, {4.5f, 10}, {7, 8.5f}, {10, 5.5f}}, true);
            L(7.2f, 12.8f, 3, 17);
            break;
        case T_COPY:
            rt->DrawRoundedRectangle(D2D1::RoundedRect(R(P(4.5f, 4).x, P(4.5f, 4).y, P(15.5f, 17.5f).x, P(15.5f, 17.5f).y), 1.5f * s, 1.5f * s), b, sw);
            rt->FillRectangle(R(P(7.5f, 2.5f).x, P(7.5f, 2.5f).y, P(12.5f, 5.5f).x, P(12.5f, 5.5f).y), b);
            break;
        case T_SAVE:
            poly({{4, 4}, {14, 4}, {16, 6}, {16, 16}, {4, 16}}, true);
            poly({{7, 4}, {7, 8}, {13, 8}, {13, 4}}, false);
            rt->DrawRectangle(R(P(7, 11).x, P(7, 11).y, P(13, 16).x, P(13, 16).y), b, sw);
            break;
        case T_DONE: rt->DrawLine(P(5, 10.5f), P(8.5f, 14), b, 2.2f * s, Gfx::get().round); rt->DrawLine(P(8.5f, 14), P(15.5f, 6.5f), b, 2.2f * s, Gfx::get().round); break;
        case T_CLOSE: L(5, 5, 15, 15); L(15, 5, 5, 15); break;
        case T_MORE:
            for (int i = 0; i < 3; ++i) rt->FillEllipse(D2D1::Ellipse(P(5 + i * 5.f, 10), 1.6f * u, 1.6f * u), b);
            break;
        default: break;
    }
}

void CaptureSession::paint_toolbar(ID2D1RenderTarget* rt) {
    const float s = S();
    const auto& st = ScreenshotModule::get().settings();
    rt->FillRoundedRectangle(D2D1::RoundedRect(R(tb_rect_.left + 1 * s, tb_rect_.top + 2 * s, tb_rect_.right + 1 * s, tb_rect_.bottom + 3 * s), 8 * s, 8 * s),
                             brush(0x000000, 0.18f));
    rt->FillRoundedRectangle(D2D1::RoundedRect(tb_rect_, 8 * s, 8 * s), brush(kWhite));
    rt->DrawRoundedRectangle(D2D1::RoundedRect(tb_rect_, 8 * s, 8 * s), brush(kLine), 1.f);
    auto chevron = [&](const D2D1_RECT_F& r, UINT32 c) {
        const float cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2;
        rt->DrawLine(D2D1::Point2F(cx - 3.5f * s, cy - 1.5f * s), D2D1::Point2F(cx, cy + 2 * s), brush(c), 1.5f * s);
        rt->DrawLine(D2D1::Point2F(cx, cy + 2 * s), D2D1::Point2F(cx + 3.5f * s, cy - 1.5f * s), brush(c), 1.5f * s);
    };
    for (const auto& it : tb_) {
        const bool active = (tool_of(it.id) != Tool::None && tool_ == tool_of(it.id)) || (it.id == T_MAGNIFIER && st.inspector_visible);
        const bool hover = hover_id_ == it.id;
        const bool enabled = it.id != T_UNDO || doc_.can_undo();
        const auto rr = D2D1::RoundedRect(it.r, 5 * s, 5 * s);
        if (it.id == T_DONE) {
            rt->FillRoundedRectangle(rr, brush(hover ? 0xA80D26 : kAccent));
            paint_icon(rt, it.id, it.r, kWhite);
        } else if (it.id == T_COPY || it.id == T_SAVE) {
            if (hover) rt->FillRoundedRectangle(rr, brush(kHover));
            rt->DrawRoundedRectangle(rr, brush(kLine), 1.f);
            paint_icon(rt, it.id, R(it.r.left + 2 * s, it.r.top, it.r.left + 30 * s, it.r.bottom), kCharcoal);
            text(rt, it.id == T_COPY ? TR(L"Sao chép") : TR(L"Lưu"), R(it.r.left + 32 * s, it.r.top, it.drop.left, it.r.bottom), 14, kCharcoal);
            chevron(it.drop, kCharcoal);
        } else if (it.id == T_COLOR) {
            if (hover) rt->FillRoundedRectangle(rr, brush(kHover));
            const D2D1_RECT_F sw = R(it.r.left + 7 * s, it.r.top + 7 * s, it.drop.left - 3 * s, it.r.bottom - 7 * s);
            rt->FillRoundedRectangle(D2D1::RoundedRect(sw, 3 * s, 3 * s), brush(st.pen_color));
            rt->DrawRoundedRectangle(D2D1::RoundedRect(sw, 3 * s, 3 * s), brush(0x000000, 0.25f), 1.f);
            chevron(it.drop, kCharcoal);
        } else {
            if (active) rt->FillRoundedRectangle(rr, brush(kActive));
            else if (hover && enabled) rt->FillRoundedRectangle(rr, brush(kHover));
            paint_icon(rt, it.id, it.r, !enabled ? 0xB0B4BA : active ? kAccent : kCharcoal);
        }
        if (it.sep_after) {
            const float x = it.r.right + 8.5f * s;
            rt->DrawLine(D2D1::Point2F(x, it.r.top + 4 * s), D2D1::Point2F(x, it.r.bottom - 4 * s), brush(kLine), 1.f);
        }
    }
    const std::wstring foot = format_chord(st.key_copy) + TR(L": Sao chép ảnh · ") + format_chord(st.key_save) + TR(L": Lưu · ") + format_chord(st.key_pin) +
                              TR(L": Ghim · ") + format_chord(st.key_cancel) + TR(L": Thoát");
    const float fw = measure(foot, 12 * s, false) + 16 * s;
    const D2D1_RECT_F fr = R(footer_rect_.left, footer_rect_.top + 2 * s, footer_rect_.left + fw, footer_rect_.bottom - 2 * s);
    rt->FillRoundedRectangle(D2D1::RoundedRect(fr, 4 * s, 4 * s), brush(0x16181C, 0.72f));
    text(rt, foot, R(fr.left + 8 * s, fr.top, fr.right, fr.bottom), 12, 0xF3F4F6);
}

void CaptureSession::paint_inspector(ID2D1RenderTarget* rt) {
    const float s = S(), pad = 14 * s;
    const auto& st = ScreenshotModule::get().settings();
    const D2D1_RECT_F& r = insp_rect_;
    rt->FillRoundedRectangle(D2D1::RoundedRect(R(r.left + 1 * s, r.top + 2 * s, r.right + 1 * s, r.bottom + 3 * s), 8 * s, 8 * s), brush(0x000000, 0.18f));
    rt->FillRoundedRectangle(D2D1::RoundedRect(r, 8 * s, 8 * s), brush(kWhite));
    rt->DrawRoundedRectangle(D2D1::RoundedRect(r, 8 * s, 8 * s), brush(kLine), 1.f);
    text(rt, TR(L"Pixel & màu"), R(r.left + pad, r.top + 10 * s, r.right - pad, r.top + 40 * s), 16, kCharcoal, true);
    rt->DrawLine(D2D1::Point2F(r.left + pad, r.top + 46 * s), D2D1::Point2F(r.right - pad, r.top + 46 * s), brush(0xE6E8EB), 1.f);

    // magnifier: nearest-neighbour cells read from the frozen source (never GetPixel / BitBlt)
    const int zoom = st.magnifier_zoom;
    const int cols = static_cast<int>(std::lround((mag_rect_.right - mag_rect_.left) / zoom));
    const int rows = std::max(1, static_cast<int>((mag_rect_.bottom - mag_rect_.top) / zoom) | 1);
    const float mh = static_cast<float>(rows * zoom);
    const D2D1_RECT_F box = R(mag_rect_.left, mag_rect_.top, mag_rect_.left + cols * zoom, mag_rect_.top + mh);
    const PointPx c = sample_.p;
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < cols; ++i) {
            const PointPx sp{c.x + i - cols / 2, c.y + j - rows / 2};
            const D2D1_RECT_F cell = R(box.left + i * zoom, box.top + j * zoom, box.left + (i + 1) * zoom, box.top + (j + 1) * zoom);
            if (!topology_stale_ && frame_.map.is_pixel(sp)) rt->FillRectangle(cell, brush(frame_.pixels.rgb_at(sp.x, sp.y)));
            else rt->FillRectangle(cell, brush(((i + j) & 1) ? 0xE9EAEC : 0xF6F7F8));  // no pixel here
        }
    if (zoom >= 8) {
        for (int i = 1; i < cols; ++i) rt->DrawLine(D2D1::Point2F(box.left + i * zoom, box.top), D2D1::Point2F(box.left + i * zoom, box.bottom), brush(0x000000, 0.12f), 1.f);
        for (int j = 1; j < rows; ++j) rt->DrawLine(D2D1::Point2F(box.left, box.top + j * zoom), D2D1::Point2F(box.right, box.top + j * zoom), brush(0x000000, 0.12f), 1.f);
    }
    const D2D1_RECT_F cc = R(box.left + (cols / 2) * zoom, box.top + (rows / 2) * zoom, box.left + (cols / 2 + 1) * zoom, box.top + (rows / 2 + 1) * zoom);
    rt->DrawRectangle(R(cc.left - 1, cc.top - 1, cc.right + 1, cc.bottom + 1), brush(0x000000), 1.f);
    rt->DrawRectangle(cc, brush(kWhite), 1.f);
    rt->DrawLine(D2D1::Point2F((cc.left + cc.right) / 2, box.top), D2D1::Point2F((cc.left + cc.right) / 2, cc.top), brush(kWhite, 0.6f), 1.f);
    rt->DrawLine(D2D1::Point2F((cc.left + cc.right) / 2, cc.bottom), D2D1::Point2F((cc.left + cc.right) / 2, box.bottom), brush(kWhite, 0.6f), 1.f);
    rt->DrawLine(D2D1::Point2F(box.left, (cc.top + cc.bottom) / 2), D2D1::Point2F(cc.left, (cc.top + cc.bottom) / 2), brush(kWhite, 0.6f), 1.f);
    rt->DrawLine(D2D1::Point2F(cc.right, (cc.top + cc.bottom) / 2), D2D1::Point2F(box.right, (cc.top + cc.bottom) / 2), brush(kWhite, 0.6f), 1.f);
    rt->DrawRectangle(box, brush(0x8A8F98), 1.f);

    const float tx = box.right + 16 * s;
    const PointPx dp = snapshot_to_desktop(c, frame_.map.origin());  // physical desktop coordinates (may be negative)
    const bool v = sample_.valid;
    text(rt, v ? L"X: " + std::to_wstring(dp.x) : TR(L"X: —"), R(tx, box.top, r.right - pad, box.top + 26 * s), 16, kCharcoal);
    text(rt, v ? L"Y: " + std::to_wstring(dp.y) : TR(L"Y: —"), R(tx, box.top + 28 * s, r.right - pad, box.top + 54 * s), 16, kCharcoal);
    text(rt, std::to_wstring(zoom) + TR(L"× · lăn chuột để đổi"), R(tx, box.top + 58 * s, r.right - pad, box.top + 80 * s), 12, kMuted);
    if (topology_stale_) text(rt, TR(L"Màn hình đã đổi"), R(tx, box.top + 80 * s, r.right - pad, box.top + 100 * s), 12, 0xB00020);

    rt->DrawLine(D2D1::Point2F(r.left + pad, r.top + 166 * s), D2D1::Point2F(r.right - pad, r.top + 166 * s), brush(0xE6E8EB), 1.f);
    text(rt, TR(L"Màu điểm ảnh"), R(r.left + pad, r.top + 172 * s, r.right - pad, r.top + 198 * s), 15, kCharcoal, true);
    const D2D1_RECT_F sw = R(r.left + pad, fmt_rect_.top, r.left + pad + 32 * s, fmt_rect_.bottom);
    if (v) rt->FillRoundedRectangle(D2D1::RoundedRect(sw, 4 * s, 4 * s), brush(sample_.rgb));
    rt->DrawRoundedRectangle(D2D1::RoundedRect(sw, 4 * s, 4 * s), brush(kLine), 1.f);
    rt->DrawRoundedRectangle(D2D1::RoundedRect(fmt_rect_, 4 * s, 4 * s), brush(kLine), 1.f);
    text(rt, std::wstring(color_format_name(st.color_format)), R(fmt_rect_.left + 10 * s, fmt_rect_.top, fmt_rect_.right - 18 * s, fmt_rect_.bottom), 14,
         kCharcoal);
    {
        const float cx = fmt_rect_.right - 12 * s, cy = (fmt_rect_.top + fmt_rect_.bottom) / 2;
        rt->DrawLine(D2D1::Point2F(cx - 3.5f * s, cy - 1.5f * s), D2D1::Point2F(cx, cy + 2 * s), brush(kCharcoal), 1.5f * s);
        rt->DrawLine(D2D1::Point2F(cx, cy + 2 * s), D2D1::Point2F(cx + 3.5f * s, cy - 1.5f * s), brush(kCharcoal), 1.5f * s);
    }
    rt->DrawRoundedRectangle(D2D1::RoundedRect(value_rect_, 4 * s, 4 * s), brush(kLine), 1.f);
    const std::wstring val = v ? format_color(sample_.rgb, st.color_format) : TR(L"—");
    const float vs = measure(val, 14 * s, false) > (value_rect_.right - value_rect_.left - 14 * s) ? 11.f : 14.f;
    text(rt, val, R(value_rect_.left + 8 * s, value_rect_.top, value_rect_.right - 4 * s, value_rect_.bottom), vs, kCharcoal);
    rt->DrawRoundedRectangle(D2D1::RoundedRect(copy_rect_, 4 * s, 4 * s), brush(kLine), 1.f);
    paint_icon(rt, T_COPY, copy_rect_, v ? kCharcoal : 0xB0B4BA);

    rt->DrawLine(D2D1::Point2F(r.left + pad, r.top + 248 * s), D2D1::Point2F(r.right - pad, r.top + 248 * s), brush(0xE6E8EB), 1.f);
    text(rt, st.palette_expanded ? TR(L"Bảng màu ▾") : TR(L"Bảng màu ▸"), palette_hdr_, 15, kCharcoal, true);
    if (st.palette_expanded) {
        const auto& pal = ScreenshotModule::get().palette();
        for (size_t i = 0; i < palette_cells_.size() && i < pal.size(); ++i) {
            const auto rr = D2D1::RoundedRect(palette_cells_[i], 4 * s, 4 * s);
            rt->FillRoundedRectangle(rr, brush(pal[i].rgb));
            rt->DrawRoundedRectangle(rr, brush(pal[i].rgb == st.pen_color ? kCharcoal : kLine), pal[i].rgb == st.pen_color ? 2.f : 1.f);
        }
        if (palette_add_.right > palette_add_.left) {
            rt->DrawRoundedRectangle(D2D1::RoundedRect(palette_add_, 4 * s, 4 * s), brush(0x8A8F98), 1.f);
            text(rt, L"+", palette_add_, 16, kCharcoal, true, DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        text(rt, TR(L"Click: dùng làm màu nét · chuột phải: đổi tên, sắp xếp, xóa · +: thêm màu đang lấy"),
             R(r.left + pad, r.bottom - 26 * s, r.right - pad, r.bottom - 6 * s), 11, kMuted);
    }
}

// ---- commands --------------------------------------------------------------------------------
void CaptureSession::click_toolbar(int id, bool drop) {
    auto& mod = ScreenshotModule::get();
    switch (id) {
        case T_PEN: case T_ARROW: case T_RECT: case T_ELLIPSE: case T_TEXT: case T_HIGHLIGHT: case T_MOSAIC: case T_RULER: case T_EYEDROP:
            set_tool(tool_of(id));
            break;
        case T_MAGNIFIER: {
            auto st = mod.settings();
            st.inspector_visible = !st.inspector_visible;
            mod.set_settings(st);
            layout_ui();
            break;
        }
        case T_UNDO:
            if (doc_.undo()) {
                if (selected_ && !doc_.find(selected_)) selected_ = 0;
                layout_ui();
            }
            break;
        case T_COLOR:
            if (drop) show_menu_color();
            else {
                static COLORREF custom[16];
                const auto& pal = mod.palette();
                for (size_t k = 0; k < 16 && k < pal.size(); ++k) custom[k] = RGB((pal[k].rgb >> 16) & 0xFF, (pal[k].rgb >> 8) & 0xFF, pal[k].rgb & 0xFF);
                const std::uint32_t c = mod.settings().pen_color;
                CHOOSECOLORW cc{sizeof cc};
                cc.hwndOwner = hwnd_;
                cc.rgbResult = RGB((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
                cc.lpCustColors = custom;
                cc.Flags = CC_FULLOPEN | CC_RGBINIT | CC_ANYCOLOR;
                if (ChooseColorW(&cc) && !closed_)
                    set_pen_color((static_cast<std::uint32_t>(GetRValue(cc.rgbResult)) << 16) | (GetGValue(cc.rgbResult) << 8) | GetBValue(cc.rgbResult), true);
            }
            break;
        case T_PIN: do_pin(); break;
        case T_COPY: if (drop) show_menu_copy(); else do_copy_image(false); break;
        case T_SAVE: if (drop) show_menu_save(); else do_save_as(); break;
        case T_DONE: do_copy_image(true); break;
        case T_CLOSE: cancel(); break;
        case T_MORE: show_menu_overflow(); break;
        default: break;
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

bool CaptureSession::click_inspector(PointPx p, bool right) {
    if (!(insp_rect_.right > insp_rect_.left) || !inside(insp_rect_, p)) return false;
    auto& mod = ScreenshotModule::get();
    auto st = mod.settings();
    if (inside(mag_rect_, p) && !right) {
        st.magnifier_zoom = st.magnifier_zoom == 4 ? 8 : st.magnifier_zoom == 8 ? 16 : 4;
        mod.set_settings(st);
        layout_ui();
    } else if (inside(fmt_rect_, p)) {
        show_menu_format();
    } else if (inside(copy_rect_, p) || inside(value_rect_, p)) {
        if (sample_.valid) do_copy_text(format_color(sample_.rgb, st.color_format), TR(L"mã màu"));  // LastValidSample: unchanged by this click
    } else if (inside(palette_hdr_, p)) {
        st.palette_expanded = !st.palette_expanded;
        mod.set_settings(st);
        layout_ui();
    } else if (palette_add_.right > palette_add_.left && inside(palette_add_, p)) {
        if (!sample_.valid) toast(TR(L"Chưa có màu điểm ảnh hợp lệ để thêm."), true);
        else {
            const auto& pal = mod.palette();
            const bool dup = std::any_of(pal.begin(), pal.end(), [&](const app::PaletteColor& c) { return c.rgb == sample_.rgb; });
            mod.palette_add(sample_.rgb);
            toast(dup ? TR(L"Màu đã có trong bảng màu.") : TR(L"Đã thêm ") + format_color(sample_.rgb, ColorFormat::Hex) + TR(L" vào bảng màu."));
        }
    } else {
        for (size_t i = 0; i < palette_cells_.size(); ++i)
            if (inside(palette_cells_[i], p)) {
                if (right) palette_menu(i);
                else if (i < mod.palette().size()) set_pen_color(mod.palette()[i].rgb, true);
                break;
            }
    }
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

namespace {
int track(HWND owner, HMENU m, PointPx at, PointPx origin) {
    const int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, at.x + origin.x, at.y + origin.y, 0, owner, nullptr);
    DestroyMenu(m);
    return cmd;
}
PointPx below(const D2D1_RECT_F& r) { return {static_cast<int>(r.left), static_cast<int>(r.bottom)}; }
}  // namespace

void CaptureSession::show_menu_copy() {
    const TbItem* it = nullptr;
    for (auto& t : tb_)
        if (t.id == T_COPY) it = &t;
    HMENU m = CreatePopupMenu();
    const auto& st = ScreenshotModule::get().settings();
    AppendMenuW(m, MF_STRING, 1, (TR(L"Ảnh\t") + format_chord(st.key_copy)).c_str());
    const PointPx dp = snapshot_to_desktop(sample_.p, frame_.map.origin());
    AppendMenuW(m, MF_STRING | (sample_.valid ? 0 : MF_GRAYED), 2, (TR(L"Tọa độ  (") + format_point(dp) + L")").c_str());
    AppendMenuW(m, MF_STRING | (sample_.valid ? 0 : MF_GRAYED), 3,
                (TR(L"Mã màu  (") + (sample_.valid ? format_color(sample_.rgb, st.color_format) : std::wstring(TR(L"—"))) + L")").c_str());
    const int cmd = track(hwnd_, m, it ? below(it->r) : cur_, frame_.map.origin());
    if (closed_) return;
    if (cmd == 1) do_copy_image(false);  // each item runs once; Ctrl+C keeps meaning "image"
    else if (cmd == 2) do_copy_text(format_point(dp), TR(L"tọa độ"));
    else if (cmd == 3) do_copy_text(format_color(sample_.rgb, st.color_format), TR(L"mã màu"));
}

void CaptureSession::show_menu_save() {
    const TbItem* it = nullptr;
    for (auto& t : tb_)
        if (t.id == T_SAVE) it = &t;
    auto& mod = ScreenshotModule::get();
    auto st = mod.settings();
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, 1, (TR(L"Lưu thành…\t") + format_chord(st.key_save)).c_str());
    AppendMenuW(m, MF_STRING, 2, TR(L"Lưu nhanh vào thư mục"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | (st.export_format == ImageFormat::Png ? MF_CHECKED : 0), 10, TR(L"Định dạng PNG (không mất chất lượng)"));
    AppendMenuW(m, MF_STRING | (st.export_format == ImageFormat::Jpeg ? MF_CHECKED : 0), 11, TR(L"Định dạng JPEG"));
    AppendMenuW(m, MF_STRING | (st.export_format == ImageFormat::Bmp ? MF_CHECKED : 0), 12, TR(L"Định dạng BMP"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, 20, TR(L"Mở thư mục lưu"));
    const int cmd = track(hwnd_, m, it ? below(it->r) : cur_, frame_.map.origin());
    if (closed_) return;
    if (cmd == 1) do_save_as();
    else if (cmd == 2) do_quick_save(false);
    else if (cmd >= 10 && cmd <= 12) {
        st.export_format = cmd == 10 ? ImageFormat::Png : cmd == 11 ? ImageFormat::Jpeg : ImageFormat::Bmp;
        mod.set_settings(st);
    } else if (cmd == 20) {
        const std::wstring d = mod.save_dir();
        CreateDirectoryW(d.c_str(), nullptr);
        ShellExecuteW(nullptr, L"open", d.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
}

void CaptureSession::show_menu_color() {
    const TbItem* it = nullptr;
    for (auto& t : tb_)
        if (t.id == T_COLOR) it = &t;
    auto& mod = ScreenshotModule::get();
    auto st = mod.settings();
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, 1, TR(L"Chọn màu…"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    const int widths[] = {1, 2, 3, 4, 6, 8, 12};
    for (int w : widths) AppendMenuW(m, MF_STRING | (st.pen_width_px == w ? MF_CHECKED : 0), 100 + w, (TR(L"Nét ") + std::to_wstring(w) + L" px").c_str());
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    const int sizes[] = {14, 18, 24, 32, 48, 64};
    for (int z : sizes) AppendMenuW(m, MF_STRING | (st.text_size_px == z ? MF_CHECKED : 0), 200 + z, (TR(L"Cỡ chữ ") + std::to_wstring(z) + L" px").c_str());
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    const int ops[] = {20, 30, 45};
    for (int o : ops)
        AppendMenuW(m, MF_STRING | (std::lround(st.highlighter_opacity * 100) == o ? MF_CHECKED : 0), 300 + o, (TR(L"Tô sáng ") + std::to_wstring(o) + L"%").c_str());
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    const int blocks[] = {6, 8, 12, 16, 24};
    for (int b : blocks) AppendMenuW(m, MF_STRING | (st.mosaic_block_px == b ? MF_CHECKED : 0), 400 + b, (TR(L"Ô mosaic ") + std::to_wstring(b) + L" px").c_str());
    const int cmd = track(hwnd_, m, it ? below(it->r) : cur_, frame_.map.origin());
    if (closed_ || !cmd) return;
    if (cmd == 1) click_toolbar(T_COLOR, false);
    else if (cmd > 100 && cmd < 200) set_pen_width(cmd - 100);
    else if (cmd > 200 && cmd < 300) { st.text_size_px = cmd - 200; mod.set_settings(st); }
    else if (cmd > 300 && cmd < 400) { st.highlighter_opacity = (cmd - 300) / 100.0; mod.set_settings(st); }
    else if (cmd > 400) { st.mosaic_block_px = cmd - 400; mod.set_settings(st); }
}

void CaptureSession::show_menu_overflow() {
    const TbItem* it = nullptr;
    for (auto& t : tb_)
        if (t.id == T_MORE) it = &t;
    const auto& st = ScreenshotModule::get().settings();
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | (tool_ == Tool::Ruler ? MF_CHECKED : 0), T_RULER, TR(L"Thước đo pixel\tL"));
    AppendMenuW(m, MF_STRING | (st.inspector_visible ? MF_CHECKED : 0), T_MAGNIFIER, TR(L"Kính lúp pixel (bảng Pixel & màu)\tN"));
    AppendMenuW(m, MF_STRING | (tool_ == Tool::Eyedropper ? MF_CHECKED : 0), T_EYEDROP, TR(L"Ống hút màu\tI"));
    AppendMenuW(m, MF_STRING, T_PIN, (L"Ghim\t" + format_chord(st.key_pin)).c_str());
    const int cmd = track(hwnd_, m, it ? below(it->r) : cur_, frame_.map.origin());
    if (!closed_ && cmd) click_toolbar(cmd, false);
}

void CaptureSession::show_menu_format() {
    auto& mod = ScreenshotModule::get();
    auto st = mod.settings();
    HMENU m = CreatePopupMenu();
    const ColorFormat fs[] = {ColorFormat::Hex, ColorFormat::Rgb, ColorFormat::Hsl, ColorFormat::Hsv};
    for (int i = 0; i < 4; ++i) AppendMenuW(m, MF_STRING | (st.color_format == fs[i] ? MF_CHECKED : 0), i + 1, color_format_name(fs[i]));
    const int cmd = track(hwnd_, m, below(fmt_rect_), frame_.map.origin());
    if (closed_ || !cmd) return;
    st.color_format = fs[cmd - 1];
    mod.set_settings(st);
}

void CaptureSession::palette_menu(std::size_t i) {
    auto& mod = ScreenshotModule::get();
    if (i >= mod.palette().size()) return;
    const app::PaletteColor pc = mod.palette()[i];
    HMENU m = CreatePopupMenu();
    const std::wstring title = (pc.name.empty() ? format_color(pc.rgb, ColorFormat::Hex) : pc.name + L"  " + format_color(pc.rgb, ColorFormat::Hex));
    AppendMenuW(m, MF_STRING | MF_GRAYED, 0, title.c_str());
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, 1, TR(L"Dùng làm màu nét vẽ"));
    AppendMenuW(m, MF_STRING, 2, TR(L"Đổi tên…"));
    AppendMenuW(m, MF_STRING | (i == 0 ? MF_GRAYED : 0), 3, TR(L"Đưa lên trước"));
    AppendMenuW(m, MF_STRING | (i + 1 >= mod.palette().size() ? MF_GRAYED : 0), 4, TR(L"Đưa ra sau"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, 5, TR(L"Xóa khỏi bảng màu"));
    const int cmd = track(hwnd_, m, below(palette_cells_[i]), frame_.map.origin());
    if (closed_) return;
    if (cmd == 1) set_pen_color(pc.rgb, true);
    else if (cmd == 2) {
        std::wstring name = pc.name;
        if (prompt_text(hwnd_, TR(L"Đổi tên màu"), TR(L"Tên màu ") + format_color(pc.rgb, ColorFormat::Hex) + TR(L" (tối đa 80 ký tự):"), name) && !closed_)
            mod.palette_rename(pc.id, name);
    } else if (cmd == 3) mod.palette_move(pc.id, -1);
    else if (cmd == 4) mod.palette_move(pc.id, +1);
    else if (cmd == 5) mod.palette_delete(pc.id);
}

}  // namespace bgtv::shot
