#pragma once
// Screenshot module — platform-neutral core (no HWND, no COM): geometry in SnapshotPx, colour
// conversion, ruler, raster helpers (alpha, mosaic, CF_DIB), annotation document, undo/redo,
// hotkey chords, settings serialisation. Everything here is unit-tested in shot_core_tests.
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace bgtv::shot {

// ---- coordinate spaces ------------------------------------------------------------------------
// DesktopPx : physical pixels of the virtual desktop (may be negative).
// SnapshotPx: DesktopPx - virtual desktop origin (>= 0 inside the captured frame).
// WindowDip : UI layout unit of one window (px * 96 / dpi).
// CropPx    : SnapshotPx - crop origin (used only by the exporter).
struct PointPx {
    int x = 0, y = 0;
    bool operator==(const PointPx&) const = default;
};
struct PointF {
    double x = 0, y = 0;
    bool operator==(const PointF&) const = default;
};
// Half-open rectangle [left,right) x [top,bottom).
struct RectPx {
    int left = 0, top = 0, right = 0, bottom = 0;
    int width() const { return right - left; }
    int height() const { return bottom - top; }
    bool empty() const { return right <= left || bottom <= top; }
    bool contains(int x, int y) const { return x >= left && x < right && y >= top && y < bottom; }
    bool operator==(const RectPx&) const = default;
};
RectPx intersect(const RectPx& a, const RectPx& b);
// Rectangle covering both drag end pixels, any drag direction; a click yields 1x1.
RectPx rect_from_drag(PointPx a, PointPx b);
RectPx clamp_rect(const RectPx& r, int w, int h);

inline PointPx desktop_to_snapshot(PointPx desktop, PointPx virtual_origin) {
    return {desktop.x - virtual_origin.x, desktop.y - virtual_origin.y};
}
inline PointPx snapshot_to_desktop(PointPx snap, PointPx virtual_origin) {
    return {snap.x + virtual_origin.x, snap.y + virtual_origin.y};
}
inline double px_to_dip(double px, unsigned dpi) { return px * 96.0 / dpi; }
inline double dip_to_px(double dip, unsigned dpi) { return dip * dpi / 96.0; }

struct MonitorInfo {
    RectPx rect;  // SnapshotPx
    unsigned dpi = 96;
};
class CoordinateMapper {
public:
    CoordinateMapper() = default;
    CoordinateMapper(PointPx origin, int w, int h, std::vector<MonitorInfo> monitors)
        : origin_(origin), w_(w), h_(h), monitors_(std::move(monitors)) {}
    PointPx origin() const { return origin_; }
    int width() const { return w_; }
    int height() const { return h_; }
    const std::vector<MonitorInfo>& monitors() const { return monitors_; }
    // True when the SnapshotPx pixel belongs to a real monitor (gaps between monitors are not pixels).
    bool is_pixel(PointPx snap) const;
    int monitor_at(PointPx snap) const;  // -1 if none
    unsigned dpi_at(PointPx snap) const;

private:
    PointPx origin_{};
    int w_ = 0, h_ = 0;
    std::vector<MonitorInfo> monitors_;
};

// ---- raster -----------------------------------------------------------------------------------
// Top-down BGRA8, stride in bytes.
struct Raster {
    int width = 0, height = 0;
    std::size_t stride = 0;
    std::vector<std::uint8_t> px;
    bool valid() const { return width > 0 && height > 0 && px.size() >= stride * static_cast<std::size_t>(height); }
    const std::uint8_t* row(int y) const { return px.data() + stride * static_cast<std::size_t>(y); }
    std::uint8_t* row(int y) { return px.data() + stride * static_cast<std::size_t>(y); }
    std::uint32_t rgb_at(int x, int y) const {  // 0xRRGGBB
        const std::uint8_t* p = row(y) + static_cast<std::size_t>(x) * 4;
        return (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[1]) << 8) | p[0];
    }
};
inline constexpr std::size_t kMaxRasterBytes = std::size_t(1) << 30;  // 1 GiB guard
// Allocates width x height BGRA (opaque black). Returns false on overflow / over the limit.
bool allocate_raster(Raster& r, int width, int height);
void normalize_alpha(Raster& r);  // GDI leaves alpha undefined: force 255
bool all_opaque(const Raster& r);
Raster crop_raster(const Raster& src, const RectPx& crop);  // out-of-frame pixels are opaque black
void fill_rect(Raster& r, const RectPx& rc, std::uint32_t rgb);
// Pixelate rc (clipped) in place with block x block averages aligned to block_origin.
void mosaic(Raster& r, const RectPx& rc, int block, PointPx block_origin = {0, 0});
// CF_DIB: BITMAPINFOHEADER + 24bpp BGR, bottom-up, rows 4-byte aligned. No BITMAPFILEHEADER.
std::vector<std::uint8_t> make_cf_dib24(const Raster& r);
inline std::size_t dib24_stride(int width) { return ((static_cast<std::size_t>(width) * 3 + 3) / 4) * 4; }
// Decodes a CF_DIB (24 or 32 bpp, bottom-up or top-down) back to a raster (tests / pin paste).
std::optional<Raster> parse_dib(const std::uint8_t* data, std::size_t size);

// ---- colour -----------------------------------------------------------------------------------
struct Hsl { double h, s, l; };  // h in degrees [0,360), s,l in [0,1]
struct Hsv { double h, s, v; };
Hsl rgb_to_hsl(std::uint32_t rgb);
Hsv rgb_to_hsv(std::uint32_t rgb);
enum class ColorFormat { Hex, Rgb, Hsl, Hsv };
std::wstring format_color(std::uint32_t rgb, ColorFormat f);  // #C8102E / rgb(200, 16, 46) / hsl(...) / HSV(...)
const wchar_t* color_format_name(ColorFormat f);
std::optional<std::uint32_t> parse_hex(const std::wstring& s);  // "#RRGGBB" or "RRGGBB"
std::wstring format_point(PointPx p);                            // "984, 248"

// ---- ruler ------------------------------------------------------------------------------------
struct SegmentMeasure { int dx, dy; double length; };
SegmentMeasure measure_segment(PointPx a, PointPx b);  // between pixel centres
std::wstring describe_segment(const SegmentMeasure& m);
std::wstring describe_rect(const RectPx& r);  // "960 × 490 px"

// ---- annotations ------------------------------------------------------------------------------
enum class Tool { None, Pen, Arrow, Rect, Ellipse, Text, Highlighter, Mosaic, Ruler, Eyedropper };
const wchar_t* tool_name(Tool t);
bool is_annotation_tool(Tool t);

struct Annotation {
    std::uint64_t id = 0;
    Tool type = Tool::Pen;
    std::vector<PointF> pts;   // SnapshotPx; Pen/Highlighter: path; others: [p0, p1]; Text: [origin]
    std::uint32_t color = 0xC8102E;
    double width = 2;          // stroke width in source pixels
    double opacity = 1.0;      // Highlighter < 1
    int block = 12;            // Mosaic block size (source px)
    std::wstring text;         // Text
    std::wstring font = L"Segoe UI";
    double font_px = 24;       // source pixels
    double text_w = 0, text_h = 0;  // measured layout size (set by the renderer when committed)
    bool operator==(const Annotation&) const = default;
};
struct BoundsF { double l, t, r, b; };
BoundsF bounds(const Annotation& a);  // includes stroke half-width
bool hit_test(const Annotation& a, PointF p, double tolerance);
void translate(Annotation& a, double dx, double dy);
// Maps every point from the annotation's geometric box to `to` (resize handles). Text only moves.
void resize_to(Annotation& a, const BoundsF& from, const BoundsF& to);
BoundsF geometry_box(const Annotation& a);  // box of the points (no stroke), text box for Text

struct DocState {
    RectPx crop;
    std::vector<Annotation> items;  // bottom -> top
    bool operator==(const DocState&) const = default;
};

// Memento commands: each user action stores (before, after). New command after undo drops redo.
class CommandHistory {
public:
    void push(DocState before, DocState after);
    bool can_undo() const { return pos_ > 0; }
    bool can_redo() const { return pos_ < cmds_.size(); }
    std::optional<DocState> undo();
    std::optional<DocState> redo();
    void clear() { cmds_.clear(); pos_ = 0; }
    std::size_t size() const { return cmds_.size(); }

private:
    struct Cmd { DocState before, after; };
    std::vector<Cmd> cmds_;
    std::size_t pos_ = 0;
};

class AnnotationDocument {
public:
    const DocState& state() const { return st_; }
    std::uint64_t revision() const { return revision_; }
    const RectPx& crop() const { return st_.crop; }
    // Every mutation goes through apply(): records undo and bumps the revision.
    void apply(const DocState& next);
    void set_initial_crop(const RectPx& r);  // selection phase: no undo entry
    // Drag preview: replaces the state without an undo entry; commit(before) records one command
    // for the whole drag (before -> current). cancel_preview(before) restores.
    void preview(const DocState& s) { if (!(s == st_)) { st_ = s; ++revision_; } }
    void commit(const DocState& before) { hist_.push(before, st_); }
    bool undo();
    bool redo();
    bool can_undo() const { return hist_.can_undo(); }
    bool can_redo() const { return hist_.can_redo(); }
    std::uint64_t next_id() { return ++last_id_; }
    const Annotation* find(std::uint64_t id) const;
    int index_of(std::uint64_t id) const;
    int hit(PointF p, double tolerance) const;  // topmost item index or -1

private:
    DocState st_;
    CommandHistory hist_;
    std::uint64_t revision_ = 1, last_id_ = 0;
};

// ---- hotkeys ----------------------------------------------------------------------------------
struct Chord {
    unsigned vk = 0;     // virtual-key code
    unsigned mods = 0;   // kCtrl | kAlt | kShift | kWin
    static constexpr unsigned kAlt = 1, kCtrl = 2, kShift = 4, kWin = 8;  // == MOD_* values
    bool empty() const { return vk == 0; }
    bool operator==(const Chord&) const = default;
};
std::wstring format_chord(const Chord& c);           // "Ctrl+Alt+S", "Shift+PrintScreen"
std::optional<Chord> parse_chord(const std::wstring& s);

// ---- settings ---------------------------------------------------------------------------------
enum class ImageFormat { Png, Jpeg, Bmp };
const wchar_t* image_format_ext(ImageFormat f);  // L".png"
struct ScreenshotSettings {
    bool capture_hotkey_enabled = true;               // user request: PrintScreen is the usual key
    Chord capture_chord{0x2C, 0};                     // VK_SNAPSHOT
    bool quick_hotkey_enabled = true;
    Chord quick_chord{0x2C, Chord::kShift};           // Shift+PrintScreen: select then save at once
    Chord key_copy{'C', Chord::kCtrl};
    Chord key_save{'S', Chord::kCtrl};
    Chord key_pin{0x72, 0};                           // F3
    Chord key_cancel{0x1B, 0};                        // Esc
    std::uint32_t pen_color = 0xC8102E;
    int pen_width_px = 2;
    double highlighter_opacity = 0.30;
    int mosaic_block_px = 12;
    int text_size_px = 24;
    int magnifier_zoom = 8;
    bool inspector_visible = true;
    bool palette_expanded = false;
    ColorFormat color_format = ColorFormat::Hex;
    ImageFormat export_format = ImageFormat::Png;
    double jpeg_quality = 0.90;
    bool exclude_own_pins = true;
    std::wstring save_dir;                            // empty = Pictures\Screenshots
    std::wstring file_pattern = L"BGTV_{yyyy}-{MM}-{dd}_{HH}{mm}{ss}";
};
// Serialised as app_settings rows "screenshot.<name>" with JSON scalar values.
std::map<std::string, std::string> settings_to_kv(const ScreenshotSettings& s);
ScreenshotSettings settings_from_kv(const std::map<std::string, std::string>& kv);
ScreenshotSettings clamp_settings(ScreenshotSettings s);
struct LocalTime { int year, month, day, hour, minute, second; };
// Expands {yyyy} {MM} {dd} {HH} {mm} {ss}; strips characters invalid in Windows file names.
std::wstring expand_file_pattern(const std::wstring& pattern, const LocalTime& t);

}  // namespace bgtv::shot
