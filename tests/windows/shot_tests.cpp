// Screenshot module tests: core geometry/colour/serialisation (pure), shared compositor (D2D on
// WIC, no window), WIC export round-trips, real clipboard (CF_DIB / text, busy retry, cancel),
// GDI capture smoke test. Exit code = number of failures.
#include <windows.h>
#include <objbase.h>

#include <cmath>
#include <cstdio>
#include <string>

#include "shot_core.hpp"
#include "shot_gfx.hpp"

using namespace bgtv::shot;

static int g_fail = 0, g_pass = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        if (c) ++g_pass;                                                      \
        else {                                                                \
            ++g_fail;                                                         \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c);          \
        }                                                                     \
    } while (0)
#define APPROX(a, b, eps) CHECK(std::fabs((a) - (b)) <= (eps))

static Raster gradient(int w, int h) {
    Raster r;
    allocate_raster(r, w, h);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            std::uint8_t* p = r.row(y) + x * 4;
            p[0] = static_cast<std::uint8_t>(x * 7 + y);  // B
            p[1] = static_cast<std::uint8_t>(y * 5);      // G
            p[2] = static_cast<std::uint8_t>(x * 3 + 40); // R
            p[3] = static_cast<std::uint8_t>((x + y) & 1 ? 0 : 17);  // garbage alpha like GDI
        }
    return r;
}
static bool same_pixels(const Raster& a, const Raster& b) {
    if (a.width != b.width || a.height != b.height) return false;
    for (int y = 0; y < a.height; ++y)
        for (int x = 0; x < a.width; ++x)
            if (a.rgb_at(x, y) != b.rgb_at(x, y)) return false;
    return true;
}
static std::wstring temp_dir() {
    wchar_t t[MAX_PATH];
    GetTempPathW(MAX_PATH, t);
    std::wstring d = std::wstring(t) + L"bgtv_shot_tests_ảnh";
    CreateDirectoryW(d.c_str(), nullptr);
    return d;
}
static int count_tmp(const std::wstring& dir) {
    WIN32_FIND_DATAW fd;
    int n = 0;
    HANDLE h = FindFirstFileW((dir + L"\\*.tmp").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do ++n;
    while (FindNextFileW(h, &fd));
    FindClose(h);
    return n;
}
static void pump(DWORD ms) {
    const ULONGLONG end = GetTickCount64() + ms;
    MSG m;
    while (GetTickCount64() < end) {
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        Sleep(5);
    }
}

static void test_geometry() {
    // drag in four directions -> same rect; click -> 1x1; half-open sizes
    const RectPx a = rect_from_drag({10, 20}, {969, 509}), b = rect_from_drag({969, 509}, {10, 20}), c = rect_from_drag({969, 20}, {10, 509}),
                 d = rect_from_drag({10, 509}, {969, 20});
    CHECK(a == b && b == c && c == d);
    CHECK(a.width() == 960 && a.height() == 490);
    const RectPx one = rect_from_drag({5, 5}, {5, 5});
    CHECK(one.width() == 1 && one.height() == 1 && one.contains(5, 5) && !one.contains(6, 5));
    CHECK(intersect({0, 0, 10, 10}, {20, 20, 30, 30}).empty());
    CHECK(clamp_rect({-5, -5, 5, 5}, 3, 3) == (RectPx{0, 0, 3, 3}));
    // monitor left/above the primary: negative desktop origin, gap between monitors
    const PointPx origin{-1920, -300};
    CoordinateMapper m(origin, 1920 + 2560, 1440 + 300,
                       {{{0, 300, 1920, 1380}, 96}, {{1920, 0, 1920 + 2560, 1440}, 144}});  // SnapshotPx
    CHECK(desktop_to_snapshot({-1920, 0}, origin) == (PointPx{0, 300}));
    CHECK(snapshot_to_desktop({0, 300}, origin) == (PointPx{-1920, 0}));
    CHECK(m.is_pixel({10, 310}));
    CHECK(!m.is_pixel({10, 100}));  // above monitor 0: gap -> "—"
    CHECK(m.dpi_at({2000, 10}) == 144 && m.monitor_at({2000, 10}) == 1);
    CHECK(!m.is_pixel({-1, 10}) && !m.is_pixel({5000, 10}));
    // DIP <-> px
    APPROX(px_to_dip(150, 144), 100.0, 1e-9);
    APPROX(dip_to_px(100, 120), 125.0, 1e-9);
    // portrait monitor + crop spanning monitors is plain SnapshotPx math
    CoordinateMapper p({0, 0}, 1080 + 1920, 1920, {{{0, 0, 1080, 1920}, 96}, {{1080, 0, 3000, 1080}, 96}});
    CHECK(p.is_pixel({1079, 1919}) && !p.is_pixel({1500, 1500}));
}

static void test_ruler() {
    const SegmentMeasure s = measure_segment({0, 0}, {3, 4});
    CHECK(s.dx == 3 && s.dy == 4);
    APPROX(s.length, 5.0, 1e-12);
    const SegmentMeasure n = measure_segment({10, 10}, {7, 6});
    CHECK(n.dx == -3 && n.dy == -4);
    APPROX(n.length, 5.0, 1e-12);
    const RectPx r = rect_from_drag({100, 200}, {109, 219});
    CHECK(describe_rect(r) == L"10 × 20 px");
    CHECK(describe_segment(s) == L"ΔX 3 · ΔY 4 · 5.00 px");
}

static void test_color() {
    const Hsl h = rgb_to_hsl(0xC8102E);
    APPROX(h.h, 350.217391, 1e-5);
    APPROX(h.s * 100, 85.185185, 1e-5);
    APPROX(h.l * 100, 42.352941, 1e-5);
    const Hsv v = rgb_to_hsv(0xC8102E);
    APPROX(v.h, 350.217391, 1e-5);
    APPROX(v.s * 100, 92.0, 1e-9);
    APPROX(v.v * 100, 78.431373, 1e-5);
    CHECK(format_color(0xC8102E, ColorFormat::Hex) == L"#C8102E");
    CHECK(format_color(0xC8102E, ColorFormat::Rgb) == L"rgb(200, 16, 46)");
    CHECK(format_color(0xC8102E, ColorFormat::Hsl) == L"hsl(350.2, 85.2%, 42.4%)");
    CHECK(format_color(0xC8102E, ColorFormat::Hsv) == L"HSV(350.2°, 92.0%, 78.4%)");
    CHECK(format_color(0x000000, ColorFormat::Hsl) == L"hsl(0.0, 0.0%, 0.0%)");
    CHECK(format_color(0xFFFFFF, ColorFormat::Hsv) == L"HSV(0.0°, 0.0%, 100.0%)");
    CHECK(format_color(0xFF0000, ColorFormat::Hsl) == L"hsl(0.0, 100.0%, 50.0%)");
    CHECK(format_color(0x00FF00, ColorFormat::Hsl) == L"hsl(120.0, 100.0%, 50.0%)");
    CHECK(format_color(0x0000FF, ColorFormat::Hsv) == L"HSV(240.0°, 100.0%, 100.0%)");
    for (std::uint32_t g : {0x000000u, 0x808080u, 0x7F7F7Fu, 0xFFFFFFu}) {  // greys: s = 0, h = 0, never NaN
        const Hsl a = rgb_to_hsl(g);
        const Hsv b = rgb_to_hsv(g);
        CHECK(a.s == 0 && a.h == 0 && !std::isnan(a.l));
        CHECK(b.s == 0 && b.h == 0 && !std::isnan(b.v));
    }
    bool rt = true;
    for (std::uint32_t c = 0; c <= 0xFFFFFF; c += 0x010307) {
        auto p = parse_hex(format_color(c, ColorFormat::Hex));
        rt = rt && p && *p == c;
    }
    CHECK(rt);
    CHECK(parse_hex(L"c8102e") == 0xC8102Eu && !parse_hex(L"#12345") && !parse_hex(L"#GG0000"));
    CHECK(format_point({984, 248}) == L"984, 248");
    CHECK(format_point({-1920, -5}) == L"-1920, -5");
}

static void test_raster_dib() {
    Raster big;
    CHECK(!allocate_raster(big, 100000, 100000));  // over the 1 GiB guard, no overflow
    Raster g = gradient(7, 5);
    CHECK(!all_opaque(g));
    normalize_alpha(g);
    CHECK(all_opaque(g));
    for (int w : {1, 2, 3, 5}) {  // stride / orientation traps
        Raster r = gradient(w, 3);
        normalize_alpha(r);
        const auto dib = make_cf_dib24(r);
        const std::size_t stride = dib24_stride(w);
        CHECK(stride % 4 == 0 && stride >= static_cast<std::size_t>(w) * 3);
        CHECK(dib.size() == 40 + stride * 3);
        BITMAPINFOHEADER h;
        memcpy(&h, dib.data(), sizeof h);
        CHECK(h.biSize == 40 && h.biWidth == w && h.biHeight == 3 && h.biBitCount == 24 && h.biCompression == BI_RGB);
        // bottom-up: the first stored row is the image's last row
        const std::uint8_t* first = dib.data() + 40;
        CHECK(first[0] == r.row(2)[0] && first[1] == r.row(2)[1] && first[2] == r.row(2)[2]);
        auto back = parse_dib(dib.data(), dib.size());
        CHECK(back && same_pixels(*back, r));
    }
    Raster m = gradient(40, 40);
    normalize_alpha(m);
    const Raster orig = m;
    mosaic(m, {4, 4, 28, 28}, 8, {4, 4});
    CHECK(!same_pixels(m, orig));
    CHECK(m.rgb_at(4, 4) == m.rgb_at(11, 11) && m.rgb_at(12, 4) != m.rgb_at(4, 4));  // real blocks
    CHECK(m.rgb_at(0, 0) == orig.rgb_at(0, 0) && m.rgb_at(30, 30) == orig.rgb_at(30, 30));  // outside untouched
    Raster c = crop_raster(orig, {-2, -2, 3, 3});
    CHECK(c.width == 5 && c.rgb_at(0, 0) == 0 && c.rgb_at(2, 2) == orig.rgb_at(0, 0) && all_opaque(c));
}

static void test_document() {
    AnnotationDocument d;
    d.set_initial_crop({0, 0, 100, 100});
    CHECK(!d.can_undo());
    DocState s = d.state();
    Annotation a;
    a.id = d.next_id();
    a.type = Tool::Rect;
    a.pts = {{10.5, 10.5}, {50.5, 30.5}};
    s.items.push_back(a);
    d.apply(s);
    CHECK(d.can_undo() && d.state().items.size() == 1);
    // one drag = one command: preview many times, commit once
    const DocState before = d.state();
    for (int i = 1; i <= 10; ++i) {
        DocState p = before;
        translate(p.items[0], i, i);
        d.preview(p);
    }
    d.commit(before);
    CHECK(d.state().items[0].pts[0].x == 20.5);
    CHECK(d.undo() && d.state().items[0].pts[0].x == 10.5);
    CHECK(d.redo() && d.state().items[0].pts[0].x == 20.5);
    CHECK(d.undo());
    // crop change is undoable and annotations stay anchored to the source
    DocState c = d.state();
    c.crop = {30, 30, 80, 80};
    d.apply(c);
    CHECK(d.state().items[0].pts[0].x == 10.5);
    CHECK(!d.can_redo());  // a new command after undo dropped the redo branch
    CHECK(d.undo() && d.state().crop == (RectPx{0, 0, 100, 100}));
    CHECK(d.undo() && d.state().items.empty());
    CHECK(!d.undo());
    // hit testing + resize
    CHECK(hit_test(a, {10.5, 20}, 2) && !hit_test(a, {30, 20}, 2));  // rectangle outline, not its inside
    Annotation e = a;
    e.type = Tool::Ellipse;
    CHECK(hit_test(e, {30.5, 10.5}, 2) && !hit_test(e, {30.5, 20.5}, 2));
    Annotation r = a;
    resize_to(r, geometry_box(r), {0, 0, 80, 40});
    CHECK(r.pts[0] == (PointF{0, 0}) && r.pts[1] == (PointF{80, 40}));
}

static void test_settings() {
    for (const wchar_t* k : {L"PrintScreen", L"Shift+PrintScreen", L"Ctrl+Alt+S", L"F3", L"Esc", L"Ctrl+Shift+C", L"Ctrl+PrintScreen"}) {
        auto c = parse_chord(k);
        CHECK(c && format_chord(*c) == k);
    }
    CHECK(parse_chord(L"ctrl + alt + s") == (bgtv::shot::Chord{'S', bgtv::shot::Chord::kCtrl | bgtv::shot::Chord::kAlt}));
    CHECK(!parse_chord(L"Ctrl+") && !parse_chord(L"Foo+S") && !parse_chord(L""));
    ScreenshotSettings d;
    CHECK(d.capture_chord == (bgtv::shot::Chord{VK_SNAPSHOT, 0}) && d.quick_chord == (bgtv::shot::Chord{VK_SNAPSHOT, bgtv::shot::Chord::kShift}));
    CHECK(d.pen_color == 0xC8102E && d.pen_width_px == 2 && d.magnifier_zoom == 8 && d.inspector_visible && !d.palette_expanded);
    CHECK(d.export_format == ImageFormat::Png && std::fabs(d.jpeg_quality - 0.9) < 1e-12 && d.exclude_own_pins);
    ScreenshotSettings s;
    s.capture_chord = {'S', bgtv::shot::Chord::kCtrl | bgtv::shot::Chord::kAlt};
    s.save_dir = L"D:\\Ảnh chụp\\Thư mục";
    s.color_format = ColorFormat::Hsv;
    s.export_format = ImageFormat::Jpeg;
    s.jpeg_quality = 0.75;
    s.pen_color = 0x123456;
    s.magnifier_zoom = 16;
    s.palette_expanded = true;
    const auto kv = settings_to_kv(s);
    for (const auto& [k, v] : kv) CHECK(k.rfind("screenshot.", 0) == 0);
    const ScreenshotSettings b = settings_from_kv(kv);
    CHECK(b.capture_chord == s.capture_chord && b.save_dir == s.save_dir && b.color_format == s.color_format && b.export_format == s.export_format);
    CHECK(std::fabs(b.jpeg_quality - 0.75) < 1e-12 && b.pen_color == 0x123456 && b.magnifier_zoom == 16 && b.palette_expanded);
    std::map<std::string, std::string> bad{{"screenshot.magnifier.zoom", "7"}, {"screenshot.export.jpeg_quality", "3"}, {"screenshot.pen.color", "\"xyz\""}};
    const ScreenshotSettings c = settings_from_kv(bad);
    CHECK(c.magnifier_zoom == 8 && std::fabs(c.jpeg_quality - 0.9) < 1e-12 && c.pen_color == 0xC8102E);
    CHECK(expand_file_pattern(L"BGTV_{yyyy}-{MM}-{dd}_{HH}{mm}{ss}", {2026, 11, 28, 9, 5, 7}) == L"BGTV_2026-11-28_090507");
    CHECK(expand_file_pattern(L"a<b>:c?{yyyy}", {2026, 1, 2, 3, 4, 5}) == L"abc2026");
}

static void test_compositor() {
    Raster src = gradient(1200, 700);
    normalize_alpha(src);
    const Raster pristine = src;
    const RectPx crop{100, 50, 1060, 540};  // 960 x 490
    RenderResult plain = render_final(src, crop, {});
    CHECK(plain.ok && plain.raster.width == 960 && plain.raster.height == 490);
    CHECK(plain.ok && all_opaque(plain.raster));
    CHECK(plain.ok && same_pixels(plain.raster, crop_raster(src, crop)));  // no annotations: exact source pixels (no RGB/BGR swap)
    CHECK(plain.ok && plain.raster.rgb_at(0, 0) == src.rgb_at(100, 50));

    std::vector<Annotation> items;
    Annotation r;
    r.id = 1; r.type = Tool::Rect; r.color = 0xC8102E; r.width = 2; r.pts = {{200.5, 100.5}, {400.5, 300.5}};
    items.push_back(r);
    Annotation pen;
    pen.id = 2; pen.type = Tool::Pen; pen.color = 0x0000FF; pen.width = 3; pen.pts = {{150.5, 400.5}, {300.5, 420.5}, {500.5, 380.5}};
    items.push_back(pen);
    Annotation hl;
    hl.id = 3; hl.type = Tool::Highlighter; hl.color = 0xFFFF00; hl.width = 16; hl.opacity = 0.3; hl.pts = {{600.5, 200.5}, {900.5, 200.5}};
    items.push_back(hl);
    Annotation tx;
    tx.id = 4; tx.type = Tool::Text; tx.color = 0x000000; tx.font_px = 28; tx.pts = {{600, 300}};
    tx.text = L"Tiếng Việt: ă â ê ô ơ ư đ, hòa bình";
    CHECK(measure_text(tx) && tx.text_w > 100 && tx.text_h > 20);
    items.push_back(tx);
    Annotation mz;
    mz.id = 5; mz.type = Tool::Mosaic; mz.block = 12; mz.pts = {{700.5, 420.5}, {819.5, 479.5}};
    items.push_back(mz);
    Annotation ar;
    ar.id = 6; ar.type = Tool::Arrow; ar.color = 0x00AA00; ar.width = 3; ar.pts = {{150.5, 150.5}, {250.5, 250.5}};
    items.push_back(ar);
    Annotation el;
    el.id = 7; el.type = Tool::Ellipse; el.color = 0x00AA00; el.width = 2; el.pts = {{450.5, 100.5}, {550.5, 160.5}};
    items.push_back(el);

    RenderResult out = render_final(src, crop, items);
    CHECK(out.ok && out.raster.width == 960 && out.raster.height == 490 && all_opaque(out.raster));
    if (!out.ok) {
        std::wprintf(L"render error: %s\n", out.error.c_str());
        return;
    }
    const Raster& o = out.raster;
    auto at = [&](int sx, int sy) { return o.rgb_at(sx - crop.left, sy - crop.top); };
    CHECK(at(300, 100) == 0xC8102E);                                       // rectangle top edge
    CHECK(at(300, 200) == src.rgb_at(300, 200));                           // inside the outline: untouched
    CHECK(at(150, 400) != src.rgb_at(150, 400));                           // pen
    const std::uint32_t h = at(750, 200), base = src.rgb_at(750, 200);     // highlighter blends, keeps content readable
    CHECK(h != base && h != 0xFFFF00);
    int text_px = 0;
    for (int y = 300; y < 300 + static_cast<int>(tx.text_h); ++y)
        for (int x = 600; x < 600 + static_cast<int>(tx.text_w); ++x) text_px += at(x, y) != src.rgb_at(x, y);
    CHECK(text_px > 500);                                                  // Vietnamese text really rendered
    CHECK(at(700, 420) == at(711, 431) && at(700, 420) != src.rgb_at(700, 420));  // mosaic: real blocks
    CHECK(at(200, 200) != src.rgb_at(200, 200));                           // arrow
    CHECK(at(450, 130) != src.rgb_at(450, 130));                           // ellipse left edge
    CHECK(same_pixels(src, pristine));                                     // source never modified
    // mosaic pixelates what is below it (layer order): text under a mosaic disappears into blocks
    std::vector<Annotation> order = {tx, mz};
    order[1].pts = {{600.5, 300.5}, {700.5, 330.5}};
    RenderResult o2 = render_final(src, crop, order);
    CHECK(o2.ok && o2.raster.rgb_at(600 - 100, 300 - 50) == o2.raster.rgb_at(611 - 100, 311 - 50));
    // deterministic: same input -> same output
    RenderResult again = render_final(src, crop, items);
    CHECK(again.ok && same_pixels(again.raster, o));
    // 1x1 crop and crop extending past the frame (black, opaque)
    RenderResult one = render_final(src, {5, 5, 6, 6}, {});
    CHECK(one.ok && one.raster.width == 1 && one.raster.height == 1 && one.raster.rgb_at(0, 0) == src.rgb_at(5, 5));
    RenderResult edge = render_final(src, {1190, 690, 1210, 710}, {});
    CHECK(edge.ok && edge.raster.rgb_at(19, 19) == 0 && all_opaque(edge.raster));
    CHECK(!render_final(src, {}, {}).ok);
}

static void test_export() {
    Raster src = gradient(321, 123);
    normalize_alpha(src);
    const std::wstring dir = temp_dir();
    const std::wstring png = dir + L"\\thử.png", jpg = dir + L"\\thử.jpg", bmp = dir + L"\\thử.bmp";
    DeleteFileW(png.c_str());
    SaveOutcome o = save_atomic(src, png, ImageFormat::Png, 0, [] { return true; });
    CHECK(o.ok);
    Raster back;
    CHECK(decode_file(png, back) && same_pixels(back, src));  // lossless
    o = save_atomic(src, jpg, ImageFormat::Jpeg, 0.9, nullptr);
    CHECK(o.ok && decode_file(jpg, back) && back.width == 321 && back.height == 123);
    long long err = 0;
    for (int y = 0; y < back.height; ++y)
        for (int x = 0; x < back.width; ++x) {
            const auto a = back.rgb_at(x, y), b = src.rgb_at(x, y);
            for (int k = 0; k < 24; k += 8) err += std::abs(static_cast<int>((a >> k) & 0xFF) - static_cast<int>((b >> k) & 0xFF));
        }
    CHECK(err / (321.0 * 123 * 3) < 12.0);  // reasonable quality, not pixel-equal
    o = save_atomic(src, bmp, ImageFormat::Bmp, 0, nullptr);
    CHECK(o.ok && decode_file(bmp, back) && same_pixels(back, src));
    // overwrite keeps the old file until the new one is complete; cancel leaves no file and no temp
    Raster other = gradient(10, 10);
    normalize_alpha(other);
    o = save_atomic(other, png, ImageFormat::Png, 0, [] { return false; });
    CHECK(o.cancelled && !o.ok);
    CHECK(decode_file(png, back) && back.width == 321);  // old file intact
    CHECK(count_tmp(dir) == 0);
    o = save_atomic(other, png, ImageFormat::Png, 0, nullptr);
    CHECK(o.ok && decode_file(png, back) && back.width == 10);
    o = save_atomic(src, dir + L"\\khong_co\\x.png", ImageFormat::Png, 0, nullptr);
    CHECK(!o.ok && !o.error.empty() && count_tmp(dir) == 0);
    Raster translucent = src;
    translucent.row(0)[3] = 10;  // contract: never encode a raster with alpha < 255
    CHECK(!save_atomic(translucent, dir + L"\\a.png", ImageFormat::Png, 0, nullptr).ok);
    CHECK(!encode_png_bytes(src).empty());
    DeleteFileW(png.c_str());
    DeleteFileW(jpg.c_str());
    DeleteFileW(bmp.c_str());
    DeleteFileW((dir + L"\\a.png").c_str());
    RemoveDirectoryW(dir.c_str());
}

static std::wstring read_clip_text() {
    std::wstring t;
    if (!OpenClipboard(nullptr)) return t;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT))
        if (auto* p = static_cast<const wchar_t*>(GlobalLock(h))) {
            t = p;
            GlobalUnlock(h);
        }
    CloseClipboard();
    return t;
}

static void test_clipboard() {
    const std::wstring saved = read_clip_text();  // best-effort restore of the user's text afterwards
    auto& cs = ClipboardService::get();
    cs.init(GetModuleHandleW(nullptr));
    Raster r = gradient(5, 3);
    normalize_alpha(r);
    bool done = false, ok = false;
    const auto gen0 = cs.generation();
    ClipPayload p;
    p.dib = make_cf_dib24(r);
    p.png = encode_png_bytes(r);
    cs.submit(std::move(p), [] { return true; }, [&](bool k, const std::wstring&) { done = true; ok = k; });
    pump(50);
    CHECK(done && ok && cs.generation() == gen0 + 1);
    if (OpenClipboard(nullptr)) {
        HANDLE h = GetClipboardData(CF_DIB);
        bool match = false;
        if (h) {
            const void* d = GlobalLock(h);
            auto back = parse_dib(static_cast<const std::uint8_t*>(d), GlobalSize(h));
            match = back && same_pixels(*back, r);
            GlobalUnlock(h);
        }
        CHECK(match);
        CHECK(IsClipboardFormatAvailable(RegisterClipboardFormatW(L"PNG")));
        CloseClipboard();
    }
    // text: UTF-16 with terminator
    done = false;
    ClipPayload t;
    t.text = L"#C8102E · tọa độ 984, 248";
    cs.submit(std::move(t), nullptr, [&](bool k, const std::wstring&) { done = true; ok = k; });
    pump(50);
    CHECK(done && ok && read_clip_text() == L"#C8102E · tọa độ 984, 248");
    // busy clipboard: bounded retry on a timer, submit() returns at once
    HWND blocker = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    CHECK(OpenClipboard(blocker));
    done = false;
    ClipPayload b;
    b.text = L"sau khi bận";
    const ULONGLONG t0 = GetTickCount64();
    cs.submit(std::move(b), nullptr, [&](bool k, const std::wstring&) { done = true; ok = k; });
    CHECK(!done && GetTickCount64() - t0 < 30);
    pump(200);
    CHECK(!done);
    CloseClipboard();
    pump(200);
    CHECK(done && ok && read_clip_text() == L"sau khi bận");
    // cancelled while busy: no late write
    CHECK(OpenClipboard(blocker));
    done = false;
    bool alive = true;
    ClipPayload c;
    c.text = L"không được ghi";
    cs.submit(std::move(c), [&] { return alive; }, [&](bool k, const std::wstring&) { done = true; ok = k; });
    pump(120);
    alive = false;  // user pressed X
    CloseClipboard();
    pump(200);
    CHECK(done && !ok && read_clip_text() == L"sau khi bận");
    // gives up after kRetries
    CHECK(OpenClipboard(blocker));
    done = false;
    std::wstring err;
    ClipPayload g;
    g.text = L"x";
    cs.submit(std::move(g), nullptr, [&](bool k, const std::wstring& e) { done = true; ok = k; err = e; });
    // WM_TIMER can run slower than its nominal period (timer coalescing / power plan): wait for the
    // give-up itself, bounded, instead of a fixed nominal budget.
    const ULONGLONG give_t0 = GetTickCount64();
    while (!done && GetTickCount64() - give_t0 < 10000) pump(50);
    std::printf("  clipboard give-up after %llu ms (nominal %d ms)\n", GetTickCount64() - give_t0,
                ClipboardService::kRetries * ClipboardService::kRetryMs);
    CloseClipboard();
    CHECK(done && !ok && !err.empty());
    DestroyWindow(blocker);
    if (!saved.empty()) {
        ClipPayload s;
        s.text = saved;
        cs.submit(std::move(s), nullptr, nullptr);
        pump(50);
    }
    cs.shutdown();
}

static void test_capture() {
    GdiCaptureBackend be;
    CapturedFrame f;
    const CaptureResult r = be.capture(f, {});
    CHECK(r.ok);
    if (!r.ok) return;
    CHECK(f.pixels.width == GetSystemMetrics(SM_CXVIRTUALSCREEN) && f.pixels.height == GetSystemMetrics(SM_CYVIRTUALSCREEN));
    CHECK(f.map.origin().x == GetSystemMetrics(SM_XVIRTUALSCREEN) && !f.map.monitors().empty());
    CHECK(all_opaque(f.pixels));
    std::printf("  capture: %dx%d, %zu monitor(s), %zu windows\n", f.pixels.width, f.pixels.height, f.map.monitors().size(), f.windows.size());
}

int main() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    test_geometry();
    test_ruler();
    test_color();
    test_raster_dib();
    test_document();
    test_settings();
    test_compositor();
    test_export();
    test_clipboard();
    test_capture();
    CoUninitialize();
    std::printf("shot tests: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail;
}
