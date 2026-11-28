#include "shot_core.hpp"
#include "i18n.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <limits>

#include "json.hpp"

namespace bgtv::shot {

// ---- geometry ---------------------------------------------------------------------------------
RectPx intersect(const RectPx& a, const RectPx& b) {
    RectPx r{std::max(a.left, b.left), std::max(a.top, b.top), std::min(a.right, b.right), std::min(a.bottom, b.bottom)};
    if (r.empty()) return {};
    return r;
}
RectPx rect_from_drag(PointPx a, PointPx b) {
    return {std::min(a.x, b.x), std::min(a.y, b.y), std::max(a.x, b.x) + 1, std::max(a.y, b.y) + 1};
}
RectPx clamp_rect(const RectPx& r, int w, int h) { return intersect(r, {0, 0, w, h}); }

bool CoordinateMapper::is_pixel(PointPx p) const { return monitor_at(p) >= 0; }
int CoordinateMapper::monitor_at(PointPx p) const {
    if (p.x < 0 || p.y < 0 || p.x >= w_ || p.y >= h_) return -1;
    for (size_t i = 0; i < monitors_.size(); ++i)
        if (monitors_[i].rect.contains(p.x, p.y)) return static_cast<int>(i);
    return -1;
}
unsigned CoordinateMapper::dpi_at(PointPx p) const {
    const int m = monitor_at(p);
    return m >= 0 ? monitors_[m].dpi : 96;
}

// ---- raster -----------------------------------------------------------------------------------
bool allocate_raster(Raster& r, int width, int height) {
    r = {};
    if (width <= 0 || height <= 0) return false;
    const std::size_t stride = static_cast<std::size_t>(width) * 4;
    if (stride / 4 != static_cast<std::size_t>(width)) return false;
    if (static_cast<std::size_t>(height) > kMaxRasterBytes / stride) return false;
    r.width = width;
    r.height = height;
    r.stride = stride;
    r.px.assign(stride * static_cast<std::size_t>(height), 0);
    for (std::size_t i = 3; i < r.px.size(); i += 4) r.px[i] = 255;
    return true;
}
void normalize_alpha(Raster& r) {
    for (int y = 0; y < r.height; ++y) {
        std::uint8_t* p = r.row(y);
        for (int x = 0; x < r.width; ++x) p[x * 4 + 3] = 255;
    }
}
bool all_opaque(const Raster& r) {
    for (int y = 0; y < r.height; ++y) {
        const std::uint8_t* p = r.row(y);
        for (int x = 0; x < r.width; ++x)
            if (p[x * 4 + 3] != 255) return false;
    }
    return true;
}
Raster crop_raster(const Raster& src, const RectPx& crop) {
    Raster out;
    if (crop.empty() || !allocate_raster(out, crop.width(), crop.height())) return out;
    const RectPx in = intersect(crop, {0, 0, src.width, src.height});
    for (int y = in.top; y < in.bottom; ++y)
        std::memcpy(out.row(y - crop.top) + static_cast<std::size_t>(in.left - crop.left) * 4,
                    src.row(y) + static_cast<std::size_t>(in.left) * 4, static_cast<std::size_t>(in.width()) * 4);
    normalize_alpha(out);
    return out;
}
void fill_rect(Raster& r, const RectPx& rc, std::uint32_t rgb) {
    const RectPx c = intersect(rc, {0, 0, r.width, r.height});
    for (int y = c.top; y < c.bottom; ++y) {
        std::uint8_t* p = r.row(y);
        for (int x = c.left; x < c.right; ++x) {
            p[x * 4 + 0] = rgb & 0xFF;
            p[x * 4 + 1] = (rgb >> 8) & 0xFF;
            p[x * 4 + 2] = (rgb >> 16) & 0xFF;
            p[x * 4 + 3] = 255;
        }
    }
}
void mosaic(Raster& r, const RectPx& rc, int block, PointPx origin) {
    if (block < 2) block = 2;
    const RectPx c = intersect(rc, {0, 0, r.width, r.height});
    if (c.empty()) return;
    auto floor_div = [](int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); };
    const int bx0 = floor_div(c.left - origin.x, block), by0 = floor_div(c.top - origin.y, block);
    for (int by = by0;; ++by) {
        const int y0 = std::max(c.top, origin.y + by * block), y1 = std::min(c.bottom, origin.y + (by + 1) * block);
        if (y0 >= c.bottom) break;
        for (int bx = bx0;; ++bx) {
            const int x0 = std::max(c.left, origin.x + bx * block), x1 = std::min(c.right, origin.x + (bx + 1) * block);
            if (x0 >= c.right) break;
            std::uint64_t s[3] = {0, 0, 0}, n = 0;
            for (int y = y0; y < y1; ++y) {
                const std::uint8_t* p = r.row(y);
                for (int x = x0; x < x1; ++x) {
                    s[0] += p[x * 4]; s[1] += p[x * 4 + 1]; s[2] += p[x * 4 + 2];
                    ++n;
                }
            }
            if (!n) continue;
            const std::uint8_t b = static_cast<std::uint8_t>((s[0] + n / 2) / n), g = static_cast<std::uint8_t>((s[1] + n / 2) / n),
                               rr = static_cast<std::uint8_t>((s[2] + n / 2) / n);
            for (int y = y0; y < y1; ++y) {
                std::uint8_t* p = r.row(y);
                for (int x = x0; x < x1; ++x) {
                    p[x * 4] = b; p[x * 4 + 1] = g; p[x * 4 + 2] = rr; p[x * 4 + 3] = 255;
                }
            }
        }
    }
}

namespace {
#pragma pack(push, 1)
struct DibHeader {  // == BITMAPINFOHEADER
    std::uint32_t biSize;
    std::int32_t biWidth, biHeight;
    std::uint16_t biPlanes, biBitCount;
    std::uint32_t biCompression, biSizeImage;
    std::int32_t biXPelsPerMeter, biYPelsPerMeter;
    std::uint32_t biClrUsed, biClrImportant;
};
#pragma pack(pop)
static_assert(sizeof(DibHeader) == 40);
}  // namespace

std::vector<std::uint8_t> make_cf_dib24(const Raster& r) {
    if (!r.valid()) return {};
    const std::size_t stride = dib24_stride(r.width);
    if (static_cast<std::size_t>(r.height) > (kMaxRasterBytes / stride)) return {};
    std::vector<std::uint8_t> out(sizeof(DibHeader) + stride * static_cast<std::size_t>(r.height), 0);
    DibHeader h{};
    h.biSize = sizeof(DibHeader);
    h.biWidth = r.width;
    h.biHeight = r.height;  // positive: bottom-up (most compatible)
    h.biPlanes = 1;
    h.biBitCount = 24;
    h.biCompression = 0;  // BI_RGB
    h.biSizeImage = static_cast<std::uint32_t>(stride * static_cast<std::size_t>(r.height));
    h.biXPelsPerMeter = h.biYPelsPerMeter = 3780;  // 96 DPI; metadata only
    std::memcpy(out.data(), &h, sizeof h);
    for (int y = 0; y < r.height; ++y) {
        const std::uint8_t* s = r.row(y);
        std::uint8_t* d = out.data() + sizeof(DibHeader) + stride * static_cast<std::size_t>(r.height - 1 - y);
        for (int x = 0; x < r.width; ++x) {
            d[x * 3] = s[x * 4];
            d[x * 3 + 1] = s[x * 4 + 1];
            d[x * 3 + 2] = s[x * 4 + 2];
        }
    }
    return out;
}

std::optional<Raster> parse_dib(const std::uint8_t* data, std::size_t size) {
    if (!data || size < sizeof(DibHeader)) return std::nullopt;
    DibHeader h;
    std::memcpy(&h, data, sizeof h);
    if (h.biSize < sizeof(DibHeader) || h.biWidth <= 0 || h.biHeight == 0) return std::nullopt;
    if (h.biBitCount != 24 && h.biBitCount != 32) return std::nullopt;
    if (h.biCompression != 0 && !(h.biCompression == 3 && h.biBitCount == 32)) return std::nullopt;
    const bool bottom_up = h.biHeight > 0;
    const int w = h.biWidth, ht = bottom_up ? h.biHeight : -h.biHeight;
    std::size_t off = h.biSize + (h.biCompression == 3 && h.biSize == 40 ? 12 : 0);
    const std::size_t stride = ((static_cast<std::size_t>(w) * h.biBitCount + 31) / 32) * 4;
    if (off + stride * static_cast<std::size_t>(ht) > size) return std::nullopt;
    Raster r;
    if (!allocate_raster(r, w, ht)) return std::nullopt;
    const int bpp = h.biBitCount / 8;
    for (int y = 0; y < ht; ++y) {
        const std::uint8_t* s = data + off + stride * static_cast<std::size_t>(bottom_up ? ht - 1 - y : y);
        std::uint8_t* d = r.row(y);
        for (int x = 0; x < w; ++x) {
            d[x * 4] = s[x * bpp];
            d[x * 4 + 1] = s[x * bpp + 1];
            d[x * 4 + 2] = s[x * bpp + 2];
            d[x * 4 + 3] = 255;
        }
    }
    return r;
}

// ---- colour -----------------------------------------------------------------------------------
namespace {
void rgb_d(std::uint32_t rgb, double& r, double& g, double& b) {
    r = ((rgb >> 16) & 0xFF) / 255.0;
    g = ((rgb >> 8) & 0xFF) / 255.0;
    b = (rgb & 0xFF) / 255.0;
}
double hue(double r, double g, double b, double mx, double d) {
    if (d <= 0) return 0;  // grey: hue defined as 0, never NaN
    double h;
    if (mx == r) h = std::fmod((g - b) / d, 6.0);
    else if (mx == g) h = (b - r) / d + 2.0;
    else h = (r - g) / d + 4.0;
    h *= 60.0;
    if (h < 0) h += 360.0;
    if (h >= 360.0) h -= 360.0;
    return h;
}
std::wstring fmt1(double v) {
    wchar_t b[32];
    swprintf_s(b, L"%.1f", v + 0.0);
    std::wstring s = b;
    if (s == L"-0.0") s = L"0.0";
    return s;
}
}  // namespace

Hsl rgb_to_hsl(std::uint32_t rgb) {
    double r, g, b;
    rgb_d(rgb, r, g, b);
    const double mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
    const double l = (mx + mn) / 2.0;
    const double s = d <= 0 ? 0.0 : d / (1.0 - std::fabs(2.0 * l - 1.0));
    return {hue(r, g, b, mx, d), s, l};
}
Hsv rgb_to_hsv(std::uint32_t rgb) {
    double r, g, b;
    rgb_d(rgb, r, g, b);
    const double mx = std::max({r, g, b}), mn = std::min({r, g, b}), d = mx - mn;
    return {hue(r, g, b, mx, d), mx <= 0 ? 0.0 : d / mx, mx};
}
std::wstring format_color(std::uint32_t rgb, ColorFormat f) {
    wchar_t b[96];
    const unsigned R = (rgb >> 16) & 0xFF, G = (rgb >> 8) & 0xFF, B = rgb & 0xFF;
    switch (f) {
        case ColorFormat::Rgb: swprintf_s(b, L"rgb(%u, %u, %u)", R, G, B); return b;
        case ColorFormat::Hsl: {
            const Hsl h = rgb_to_hsl(rgb);
            return L"hsl(" + fmt1(h.h) + L", " + fmt1(h.s * 100) + L"%, " + fmt1(h.l * 100) + L"%)";
        }
        case ColorFormat::Hsv: {
            const Hsv h = rgb_to_hsv(rgb);
            return L"HSV(" + fmt1(h.h) + TR(L"°, ") + fmt1(h.s * 100) + L"%, " + fmt1(h.v * 100) + L"%)";
        }
        default: swprintf_s(b, L"#%02X%02X%02X", R, G, B); return b;
    }
}
const wchar_t* color_format_name(ColorFormat f) {
    switch (f) {
        case ColorFormat::Rgb: return L"RGB";
        case ColorFormat::Hsl: return L"HSL";
        case ColorFormat::Hsv: return L"HSV";
        default: return L"HEX";
    }
}
std::optional<std::uint32_t> parse_hex(const std::wstring& in) {
    std::wstring s = in;
    while (!s.empty() && iswspace(s.front())) s.erase(s.begin());
    while (!s.empty() && iswspace(s.back())) s.pop_back();
    if (!s.empty() && s[0] == L'#') s.erase(s.begin());
    if (s.size() != 6) return std::nullopt;
    std::uint32_t v = 0;
    for (wchar_t c : s) {
        v <<= 4;
        if (c >= L'0' && c <= L'9') v |= c - L'0';
        else if (c >= L'a' && c <= L'f') v |= c - L'a' + 10;
        else if (c >= L'A' && c <= L'F') v |= c - L'A' + 10;
        else return std::nullopt;
    }
    return v;
}
std::wstring format_point(PointPx p) { return std::to_wstring(p.x) + L", " + std::to_wstring(p.y); }

// ---- ruler ------------------------------------------------------------------------------------
SegmentMeasure measure_segment(PointPx a, PointPx b) {
    const int dx = b.x - a.x, dy = b.y - a.y;
    return {dx, dy, std::sqrt(static_cast<double>(dx) * dx + static_cast<double>(dy) * dy)};
}
std::wstring describe_segment(const SegmentMeasure& m) {
    wchar_t b[96];
    swprintf_s(b, TR(L"ΔX %d · ΔY %d · %.2f px"), m.dx, m.dy, m.length);
    return b;
}
std::wstring describe_rect(const RectPx& r) {
    return std::to_wstring(r.width()) + TR(L" × ") + std::to_wstring(r.height()) + L" px";
}

// ---- annotations ------------------------------------------------------------------------------
const wchar_t* tool_name(Tool t) {
    switch (t) {
        case Tool::Pen: return TR(L"Bút");
        case Tool::Arrow: return TR(L"Mũi tên");
        case Tool::Rect: return TR(L"Hình chữ nhật");
        case Tool::Ellipse: return TR(L"Elip");
        case Tool::Text: return TR(L"Văn bản");
        case Tool::Highlighter: return TR(L"Tô sáng");
        case Tool::Mosaic: return TR(L"Mosaic");
        case Tool::Ruler: return TR(L"Thước");
        case Tool::Eyedropper: return TR(L"Ống hút màu");
        default: return TR(L"Chọn");
    }
}
bool is_annotation_tool(Tool t) { return t >= Tool::Pen && t <= Tool::Mosaic; }

BoundsF geometry_box(const Annotation& a) {
    if (a.pts.empty()) return {0, 0, 0, 0};
    if (a.type == Tool::Text) return {a.pts[0].x, a.pts[0].y, a.pts[0].x + a.text_w, a.pts[0].y + a.text_h};
    BoundsF b{a.pts[0].x, a.pts[0].y, a.pts[0].x, a.pts[0].y};
    for (const auto& p : a.pts) {
        b.l = std::min(b.l, p.x); b.t = std::min(b.t, p.y);
        b.r = std::max(b.r, p.x); b.b = std::max(b.b, p.y);
    }
    return b;
}
BoundsF bounds(const Annotation& a) {
    BoundsF b = geometry_box(a);
    double pad = 0;
    if (a.type == Tool::Arrow) pad = std::max(a.width * 4.0, 10.0);
    else if (a.type != Tool::Text && a.type != Tool::Mosaic) pad = a.width / 2.0 + 1;
    return {b.l - pad, b.t - pad, b.r + pad, b.b + pad};
}
namespace {
double dist_seg(PointF p, PointF a, PointF b) {
    const double vx = b.x - a.x, vy = b.y - a.y, wx = p.x - a.x, wy = p.y - a.y;
    const double l2 = vx * vx + vy * vy;
    double t = l2 > 0 ? (wx * vx + wy * vy) / l2 : 0;
    t = std::clamp(t, 0.0, 1.0);
    const double dx = a.x + t * vx - p.x, dy = a.y + t * vy - p.y;
    return std::sqrt(dx * dx + dy * dy);
}
}  // namespace
bool hit_test(const Annotation& a, PointF p, double tol) {
    if (a.pts.empty()) return false;
    const double w = a.width / 2.0 + tol;
    switch (a.type) {
        case Tool::Pen:
        case Tool::Highlighter: {
            if (a.pts.size() == 1) return std::hypot(p.x - a.pts[0].x, p.y - a.pts[0].y) <= w;
            for (size_t i = 1; i < a.pts.size(); ++i)
                if (dist_seg(p, a.pts[i - 1], a.pts[i]) <= w) return true;
            return false;
        }
        case Tool::Arrow: return a.pts.size() >= 2 && dist_seg(p, a.pts[0], a.pts[1]) <= std::max(w, a.width * 2 + tol);
        case Tool::Rect: {
            const BoundsF b = geometry_box(a);
            const bool inside_outer = p.x >= b.l - w && p.x <= b.r + w && p.y >= b.t - w && p.y <= b.b + w;
            const bool inside_inner = p.x > b.l + w && p.x < b.r - w && p.y > b.t + w && p.y < b.b - w;
            return inside_outer && !inside_inner;
        }
        case Tool::Ellipse: {
            const BoundsF b = geometry_box(a);
            const double cx = (b.l + b.r) / 2, cy = (b.t + b.b) / 2, rx = (b.r - b.l) / 2, ry = (b.b - b.t) / 2;
            if (rx < 1 || ry < 1) return std::fabs(p.x - cx) <= rx + w && std::fabs(p.y - cy) <= ry + w;
            const double nx = (p.x - cx) / rx, ny = (p.y - cy) / ry;
            const double r = std::sqrt(nx * nx + ny * ny);
            return std::fabs(r - 1.0) * std::min(rx, ry) <= w;
        }
        case Tool::Text:
        case Tool::Mosaic: {
            const BoundsF b = geometry_box(a);
            return p.x >= b.l - tol && p.x <= b.r + tol && p.y >= b.t - tol && p.y <= b.b + tol;
        }
        default: return false;
    }
}
void translate(Annotation& a, double dx, double dy) {
    for (auto& p : a.pts) { p.x += dx; p.y += dy; }
}
void resize_to(Annotation& a, const BoundsF& from, const BoundsF& to) {
    if (a.type == Tool::Text) {
        translate(a, to.l - from.l, to.t - from.t);
        return;
    }
    const double fw = from.r - from.l, fh = from.b - from.t;
    for (auto& p : a.pts) {
        const double u = fw > 0 ? (p.x - from.l) / fw : 0, v = fh > 0 ? (p.y - from.t) / fh : 0;
        p.x = to.l + u * (to.r - to.l);
        p.y = to.t + v * (to.b - to.t);
    }
}

void CommandHistory::push(DocState before, DocState after) {
    if (before == after) return;
    cmds_.resize(pos_);  // drop the redo branch
    cmds_.push_back({std::move(before), std::move(after)});
    pos_ = cmds_.size();
    if (cmds_.size() > 500) {  // bounded memory
        cmds_.erase(cmds_.begin());
        pos_ = cmds_.size();
    }
}
std::optional<DocState> CommandHistory::undo() {
    if (!can_undo()) return std::nullopt;
    return cmds_[--pos_].before;
}
std::optional<DocState> CommandHistory::redo() {
    if (!can_redo()) return std::nullopt;
    return cmds_[pos_++].after;
}

void AnnotationDocument::apply(const DocState& next) {
    if (next == st_) return;
    hist_.push(st_, next);
    st_ = next;
    ++revision_;
}
void AnnotationDocument::set_initial_crop(const RectPx& r) {
    st_.crop = r;
    ++revision_;
}
bool AnnotationDocument::undo() {
    auto s = hist_.undo();
    if (!s) return false;
    st_ = *s;
    ++revision_;
    return true;
}
bool AnnotationDocument::redo() {
    auto s = hist_.redo();
    if (!s) return false;
    st_ = *s;
    ++revision_;
    return true;
}
const Annotation* AnnotationDocument::find(std::uint64_t id) const {
    const int i = index_of(id);
    return i >= 0 ? &st_.items[i] : nullptr;
}
int AnnotationDocument::index_of(std::uint64_t id) const {
    for (size_t i = 0; i < st_.items.size(); ++i)
        if (st_.items[i].id == id) return static_cast<int>(i);
    return -1;
}
int AnnotationDocument::hit(PointF p, double tol) const {
    for (int i = static_cast<int>(st_.items.size()) - 1; i >= 0; --i)
        if (hit_test(st_.items[i], p, tol)) return i;
    return -1;
}

// ---- hotkeys ----------------------------------------------------------------------------------
namespace {
struct KeyName { unsigned vk; const wchar_t* name; };
constexpr KeyName kKeys[] = {{0x2C, L"PrintScreen"}, {0x1B, L"Esc"},    {0x0D, L"Enter"},  {0x20, L"Space"}, {0x09, L"Tab"},
                             {0x2D, L"Insert"},      {0x2E, L"Delete"}, {0x24, L"Home"},   {0x23, L"End"},   {0x21, L"PageUp"},
                             {0x22, L"PageDown"},    {0x13, L"Pause"},  {0x91, L"ScrollLock"}};
}  // namespace
std::wstring format_chord(const Chord& c) {
    if (c.empty()) return L"";
    std::wstring s;
    if (c.mods & Chord::kCtrl) s += L"Ctrl+";
    if (c.mods & Chord::kAlt) s += L"Alt+";
    if (c.mods & Chord::kShift) s += L"Shift+";
    if (c.mods & Chord::kWin) s += L"Win+";
    for (const auto& k : kKeys)
        if (k.vk == c.vk) return s + k.name;
    if ((c.vk >= 'A' && c.vk <= 'Z') || (c.vk >= '0' && c.vk <= '9')) return s + static_cast<wchar_t>(c.vk);
    if (c.vk >= 0x70 && c.vk <= 0x87) return s + L"F" + std::to_wstring(c.vk - 0x6F);
    wchar_t b[16];
    swprintf_s(b, L"VK%02X", c.vk);
    return s + b;
}
std::optional<Chord> parse_chord(const std::wstring& in) {
    Chord c;
    size_t i = 0;
    while (i <= in.size()) {
        size_t j = in.find(L'+', i);
        if (j == std::wstring::npos) j = in.size();
        std::wstring t = in.substr(i, j - i);
        while (!t.empty() && iswspace(t.front())) t.erase(t.begin());
        while (!t.empty() && iswspace(t.back())) t.pop_back();
        std::wstring u;
        for (wchar_t ch : t) u += static_cast<wchar_t>(towupper(ch));
        if (j < in.size()) {
            if (u == L"CTRL") c.mods |= Chord::kCtrl;
            else if (u == L"ALT") c.mods |= Chord::kAlt;
            else if (u == L"SHIFT") c.mods |= Chord::kShift;
            else if (u == L"WIN") c.mods |= Chord::kWin;
            else return std::nullopt;
        } else {
            for (const auto& k : kKeys) {
                std::wstring n;
                for (const wchar_t* p = k.name; *p; ++p) n += static_cast<wchar_t>(towupper(*p));
                if (n == u) c.vk = k.vk;
            }
            if (!c.vk && u.size() == 1 && ((u[0] >= L'A' && u[0] <= L'Z') || (u[0] >= L'0' && u[0] <= L'9'))) c.vk = u[0];
            if (!c.vk && u.size() >= 2 && u[0] == L'F') {
                const int n = _wtoi(u.c_str() + 1);
                if (n >= 1 && n <= 24) c.vk = 0x6F + n;
            }
            if (!c.vk && u.size() == 4 && u.rfind(L"VK", 0) == 0) c.vk = wcstoul(u.c_str() + 2, nullptr, 16);
            if (!c.vk) return std::nullopt;
            return c;
        }
        i = j + 1;
    }
    return std::nullopt;
}

// ---- settings ---------------------------------------------------------------------------------
const wchar_t* image_format_ext(ImageFormat f) {
    return f == ImageFormat::Jpeg ? L".jpg" : f == ImageFormat::Bmp ? L".bmp" : L".png";
}
namespace {
std::string u8(const std::wstring& w) {
    std::string o;
    for (size_t i = 0; i < w.size(); ++i) {
        std::uint32_t c = w[i];
        if (c >= 0xD800 && c < 0xDC00 && i + 1 < w.size()) c = 0x10000 + ((c - 0xD800) << 10) + (w[++i] - 0xDC00);
        if (c < 0x80) o += static_cast<char>(c);
        else if (c < 0x800) { o += static_cast<char>(0xC0 | (c >> 6)); o += static_cast<char>(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { o += static_cast<char>(0xE0 | (c >> 12)); o += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); o += static_cast<char>(0x80 | (c & 0x3F)); }
        else { o += static_cast<char>(0xF0 | (c >> 18)); o += static_cast<char>(0x80 | ((c >> 12) & 0x3F)); o += static_cast<char>(0x80 | ((c >> 6) & 0x3F)); o += static_cast<char>(0x80 | (c & 0x3F)); }
    }
    return o;
}
std::wstring w16(const std::string& s) {
    std::wstring o;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i];
        std::uint32_t cp; int n;
        if (c < 0x80) { cp = c; n = 1; }
        else if ((c >> 5) == 6) { cp = c & 0x1F; n = 2; }
        else if ((c >> 4) == 14) { cp = c & 0x0F; n = 3; }
        else { cp = c & 0x07; n = 4; }
        for (int k = 1; k < n && i + k < s.size(); ++k) cp = (cp << 6) | (s[i + k] & 0x3F);
        i += n;
        if (cp >= 0x10000) { cp -= 0x10000; o += static_cast<wchar_t>(0xD800 + (cp >> 10)); o += static_cast<wchar_t>(0xDC00 + (cp & 0x3FF)); }
        else o += static_cast<wchar_t>(cp);
    }
    return o;
}
std::string js_str(const std::wstring& w) { return json::dump(json::Value(u8(w)), -1); }
std::string js_bool(bool b) { return b ? "true" : "false"; }
std::string js_num(double d) { return json::dump(json::Value(d), -1); }
std::wstring hex(std::uint32_t c) { return format_color(c, ColorFormat::Hex); }
}  // namespace

std::map<std::string, std::string> settings_to_kv(const ScreenshotSettings& s) {
    std::map<std::string, std::string> kv;
    kv["screenshot.capture_hotkey.enabled"] = js_bool(s.capture_hotkey_enabled);
    kv["screenshot.capture_hotkey.chord"] = js_str(format_chord(s.capture_chord));
    kv["screenshot.quick_hotkey.enabled"] = js_bool(s.quick_hotkey_enabled);
    kv["screenshot.quick_hotkey.chord"] = js_str(format_chord(s.quick_chord));
    kv["screenshot.key.copy"] = js_str(format_chord(s.key_copy));
    kv["screenshot.key.save"] = js_str(format_chord(s.key_save));
    kv["screenshot.key.pin"] = js_str(format_chord(s.key_pin));
    kv["screenshot.key.cancel"] = js_str(format_chord(s.key_cancel));
    kv["screenshot.pen.color"] = js_str(hex(s.pen_color));
    kv["screenshot.pen.width_px"] = js_num(s.pen_width_px);
    kv["screenshot.highlighter.opacity"] = js_num(s.highlighter_opacity);
    kv["screenshot.mosaic.block_px"] = js_num(s.mosaic_block_px);
    kv["screenshot.text.size_px"] = js_num(s.text_size_px);
    kv["screenshot.magnifier.zoom"] = js_num(s.magnifier_zoom);
    kv["screenshot.inspector.visible"] = js_bool(s.inspector_visible);
    kv["screenshot.palette.expanded"] = js_bool(s.palette_expanded);
    kv["screenshot.color.format"] = js_str(color_format_name(s.color_format));
    kv["screenshot.export.format"] = js_str(s.export_format == ImageFormat::Jpeg ? L"JPEG" : s.export_format == ImageFormat::Bmp ? L"BMP" : L"PNG");
    kv["screenshot.export.jpeg_quality"] = js_num(s.jpeg_quality);
    kv["screenshot.export.dir"] = js_str(s.save_dir);
    kv["screenshot.export.pattern"] = js_str(s.file_pattern);
    kv["screenshot.capture.exclude_own_pins"] = js_bool(s.exclude_own_pins);
    return kv;
}
ScreenshotSettings settings_from_kv(const std::map<std::string, std::string>& kv) {
    ScreenshotSettings s;
    auto get = [&](const char* k) -> std::optional<json::Value> {
        auto it = kv.find(k);
        if (it == kv.end()) return std::nullopt;
        try {
            return json::parse(it->second);
        } catch (...) {
            return std::nullopt;
        }
    };
    auto b = [&](const char* k, bool& out) { if (auto v = get(k); v && v->is_bool()) out = v->as_bool(); };
    auto n = [&](const char* k, auto& out) {
        if (auto v = get(k); v && v->is_number()) out = static_cast<std::remove_reference_t<decltype(out)>>(v->as_number());
    };
    auto str = [&](const char* k) -> std::optional<std::wstring> {
        if (auto v = get(k); v && v->is_string()) return w16(v->as_string());
        return std::nullopt;
    };
    auto chord = [&](const char* k, Chord& out) {
        if (auto t = str(k)) {
            if (t->empty()) out = {};
            else if (auto c = parse_chord(*t)) out = *c;
        }
    };
    b("screenshot.capture_hotkey.enabled", s.capture_hotkey_enabled);
    chord("screenshot.capture_hotkey.chord", s.capture_chord);
    b("screenshot.quick_hotkey.enabled", s.quick_hotkey_enabled);
    chord("screenshot.quick_hotkey.chord", s.quick_chord);
    chord("screenshot.key.copy", s.key_copy);
    chord("screenshot.key.save", s.key_save);
    chord("screenshot.key.pin", s.key_pin);
    chord("screenshot.key.cancel", s.key_cancel);
    if (auto t = str("screenshot.pen.color"))
        if (auto c = parse_hex(*t)) s.pen_color = *c;
    n("screenshot.pen.width_px", s.pen_width_px);
    n("screenshot.highlighter.opacity", s.highlighter_opacity);
    n("screenshot.mosaic.block_px", s.mosaic_block_px);
    n("screenshot.text.size_px", s.text_size_px);
    n("screenshot.magnifier.zoom", s.magnifier_zoom);
    b("screenshot.inspector.visible", s.inspector_visible);
    b("screenshot.palette.expanded", s.palette_expanded);
    if (auto t = str("screenshot.color.format"))
        s.color_format = *t == L"RGB" ? ColorFormat::Rgb : *t == L"HSL" ? ColorFormat::Hsl : *t == L"HSV" ? ColorFormat::Hsv : ColorFormat::Hex;
    if (auto t = str("screenshot.export.format"))
        s.export_format = *t == L"JPEG" ? ImageFormat::Jpeg : *t == L"BMP" ? ImageFormat::Bmp : ImageFormat::Png;
    n("screenshot.export.jpeg_quality", s.jpeg_quality);
    if (auto t = str("screenshot.export.dir")) s.save_dir = *t;
    if (auto t = str("screenshot.export.pattern")) s.file_pattern = *t;
    b("screenshot.capture.exclude_own_pins", s.exclude_own_pins);
    return clamp_settings(s);
}
ScreenshotSettings clamp_settings(ScreenshotSettings s) {
    s.pen_color &= 0xFFFFFF;
    s.pen_width_px = std::clamp(s.pen_width_px, 1, 64);
    if (!(s.highlighter_opacity >= 0.05 && s.highlighter_opacity <= 0.9)) s.highlighter_opacity = 0.30;
    s.mosaic_block_px = std::clamp(s.mosaic_block_px, 2, 128);
    s.text_size_px = std::clamp(s.text_size_px, 8, 200);
    if (s.magnifier_zoom != 4 && s.magnifier_zoom != 8 && s.magnifier_zoom != 16) s.magnifier_zoom = 8;
    if (!(s.jpeg_quality >= 0.0 && s.jpeg_quality <= 1.0)) s.jpeg_quality = 0.90;
    if (s.file_pattern.empty() || s.file_pattern.size() > 120) s.file_pattern = ScreenshotSettings{}.file_pattern;
    if (s.save_dir.size() > 1024) s.save_dir.clear();
    return s;
}
std::wstring expand_file_pattern(const std::wstring& pattern, const LocalTime& t) {
    auto two = [](int v, int w) {
        wchar_t b[16];
        swprintf_s(b, w == 4 ? L"%04d" : L"%02d", v);
        return std::wstring(b);
    };
    const std::pair<const wchar_t*, std::wstring> tok[] = {{L"{yyyy}", two(t.year, 4)}, {L"{MM}", two(t.month, 2)}, {L"{dd}", two(t.day, 2)},
                                                           {L"{HH}", two(t.hour, 2)},   {L"{mm}", two(t.minute, 2)}, {L"{ss}", two(t.second, 2)}};
    std::wstring out;
    for (size_t i = 0; i < pattern.size();) {
        bool done = false;
        for (const auto& [k, v] : tok) {
            const size_t n = wcslen(k);
            if (pattern.compare(i, n, k) == 0) {
                out += v;
                i += n;
                done = true;
                break;
            }
        }
        if (done) continue;
        const wchar_t c = pattern[i++];
        if (c < 0x20 || wcschr(L"<>:\"/\\|?*", c)) continue;
        out += c;
    }
    while (!out.empty() && (out.back() == L'.' || out.back() == L' ')) out.pop_back();
    if (out.empty()) out = L"BGTV_" + two(t.year, 4) + two(t.month, 2) + two(t.day, 2) + L"_" + two(t.hour, 2) + two(t.minute, 2) + two(t.second, 2);
    return out;
}

}  // namespace bgtv::shot
