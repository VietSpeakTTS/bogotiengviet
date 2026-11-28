// Trang Tập gõ › Giao diện thanh gợi ý: colours (palette / HEX / ChooseColorW RGB), sizes, font,
// bold, gap, radius, opacity, four presets, live preview drawn by the same Direct2D painter as
// the TIP overlay, contrast warnings and reset. Changes apply at once (debounced persist+publish).
#include <windows.h>
#include "i18n.hpp"
#include <commctrl.h>
#include <commdlg.h>

#include <algorithm>
#include <cwchar>

#include "controller.hpp"
#include "main_window.hpp"

namespace bgtv::app {
using namespace bgtv::ui;
using bgtv::win::make_cell;
using bgtv::win::TeacherCell;
using bgtv::win::TeacherLayout;

namespace {
constexpr UINT32 kPalette[] = {0xC60024, 0x161719, 0x0F6CBD, 0x107C10, 0x5E626A, 0xFFFFFF, 0xFFF0F3, 0xFFF4CE};
struct ColorField {
    const wchar_t* name;
    std::uint32_t TeacherStyle::*member;
};
constexpr ColorField kColors[] = {{L"Chữ gợi ý", &TeacherStyle::glyph_color},
                                  {L"Công thức gõ", &TeacherStyle::formula_color},
                                  {L"Nền ô", &TeacherStyle::bg_color},
                                  {L"Đường viền", &TeacherStyle::border_color}};
struct SliderField {
    const wchar_t* name;
    int TeacherStyle::*member;
    int lo, hi;
    const wchar_t* unit;
};
constexpr SliderField kSliders[] = {{L"Cỡ chữ gợi ý", &TeacherStyle::glyph_size, 16, 72, L" DIP"},
                                    {L"Cỡ công thức", &TeacherStyle::formula_size, 10, 32, L" DIP"},
                                    {L"Khoảng cách ô", &TeacherStyle::gap, 0, 24, L" DIP"},
                                    {L"Bo góc", &TeacherStyle::radius, 0, 24, L" DIP"},
                                    {L"Độ đục", &TeacherStyle::opacity, 30, 100, L" %"}};
const wchar_t* const kFonts[] = {L"Segoe UI", L"Arial", L"Tahoma", L"Verdana", L"Calibri", L"Cambria", L"Times New Roman",
                                 L"Georgia", L"Consolas", L"Roboto", L"Noto Sans", L"Be Vietnam Pro"};

COLORREF to_cr(UINT32 c) { return RGB((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF); }
UINT32 from_cr(COLORREF c) { return (static_cast<UINT32>(GetRValue(c)) << 16) | (static_cast<UINT32>(GetGValue(c)) << 8) | GetBValue(c); }
std::wstring w16(const std::u32string& s) {
    auto u = text::u32_to_u16(s);
    return std::wstring(u.begin(), u.end());
}
}  // namespace

void MainWindow::set_style(const TeacherStyle& s) {
    controller().st.teacher_style = clamp_teacher_style(s);
    refresh();                          // live preview right away
    SetTimer(hwnd_, 77, 300, nullptr);  // persist to app_settings + publish snapshot (debounced for sliders)
}

void MainWindow::on_hscroll(HWND ctl) {
    capture_hscroll(ctl);
    for (int i = 0; i < 5; ++i) {
        auto it = natives_.find("ts_tb_" + std::to_string(i));
        if (it == natives_.end() || it->second != ctl) continue;
        TeacherStyle s = controller().st.teacher_style;
        const int v = static_cast<int>(SendMessageW(ctl, TBM_GETPOS, 0, 0));
        if (s.*kSliders[i].member == v) return;
        s.*kSliders[i].member = v;
        set_style(s);
        return;
    }
}

void MainWindow::style_command(const std::string& key, int code) {
    TeacherStyle s = controller().st.teacher_style;
    if (key.rfind("ts_hex_", 0) == 0 && code == EN_CHANGE) {
        const int i = key.back() - '0';
        if (i < 0 || i > 3) return;
        std::uint32_t v = 0;
        if (parse_hex_color(native_text(key), v) && v != s.*kColors[i].member) {
            s.*kColors[i].member = v;
            set_style(s);
        }
    } else if (key == "ts_font" && code == CBN_SELCHANGE) {
        HWND cb = natives_[key];
        const int sel = static_cast<int>(SendMessageW(cb, CB_GETCURSEL, 0, 0));
        if (sel < 0) return;
        wchar_t name[128] = {};
        SendMessageW(cb, CB_GETLBTEXT, sel, reinterpret_cast<LPARAM>(name));
        s.font_family = name;
        set_style(s);
    }
}

float MainWindow::build_teacher_style(float y) {
    auto& c = controller();
    const TeacherStyle s = c.st.teacher_style;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const float W = dip(rc.right);
    label(24, y, W - 48, 32, TR(L"Giao diện thanh gợi ý"), 20, true);
    y += 40;

    struct Preset {
        TeacherPreset p;
        const wchar_t* text;
        int size;
    };
    const Preset presets[] = {{TeacherPreset::Small, TR(L"Nhỏ · 18"), 18},
                              {TeacherPreset::Standard, TR(L"Tiêu chuẩn · 28"), 28},
                              {TeacherPreset::Learning, TR(L"Học tập · 42"), 42},
                              {TeacherPreset::Huge, TR(L"Siêu lớn · 64"), 64}};
    for (int i = 0; i < 4; ++i) {
        Widget& seg = add(Kind::Segment, 24 + i * 166.f, y, 156, 38, presets[i].text);
        seg.size = 14;
        seg.checked = s.glyph_size == presets[i].size;
        const TeacherPreset p = presets[i].p;
        seg.on_click = [this, p] { set_style(apply_teacher_preset(controller().st.teacher_style, p)); };
    }
    y += 54;

    const float colw = (W - 72) / 2, x1 = 24, x2 = 48 + colw;
    float yl = y, yr = y;
    for (int i = 0; i < 4; ++i) {
        const auto member = kColors[i].member;
        const UINT32 cur = s.*member;
        label(x1, yl, 110, 32, kColors[i].name, 14);
        Widget& sw = add(Kind::Custom, x1 + 112, yl + 2, 40, 28);
        sw.focusable = true;
        sw.paint = [this, cur](ID2D1RenderTarget*, const D2D1_RECT_F& r) {
            r_.fill(r, cur, 4);
            r_.stroke(r, 0x8A8F98, 4, 1);
        };
        sw.on_click = [this, member] {  // native colour dialog with RGB / HSL entry
            static COLORREF custom[16];
            for (int k = 0; k < 8; ++k) custom[k] = to_cr(kPalette[k]);
            CHOOSECOLORW cc{sizeof cc};
            cc.hwndOwner = hwnd_;
            cc.rgbResult = to_cr(controller().st.teacher_style.*member);
            cc.lpCustColors = custom;
            cc.Flags = CC_FULLOPEN | CC_RGBINIT | CC_ANYCOLOR;
            if (ChooseColorW(&cc)) {
                TeacherStyle t = controller().st.teacher_style;
                t.*member = from_cr(cc.rgbResult);
                set_style(t);
            }
        };
        HWND hex = native("ts_hex_" + std::to_string(i), L"EDIT", WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_UPPERCASE, x1 + 160,
                          yl + 2, 96, 28, WS_EX_CLIENTEDGE);
        SendMessageW(hex, EM_SETLIMITTEXT, 7, 0);
        if (GetFocus() != hex && native_text("ts_hex_" + std::to_string(i)) != hex_color(cur))
            SetWindowTextW(hex, hex_color(cur).c_str());
        for (int j = 0; j < 8; ++j) {
            const UINT32 pc = kPalette[j];
            Widget& p = add(Kind::Custom, x1 + 268 + j * 27.f, yl + 5, 22, 22);
            p.focusable = true;
            p.paint = [this, pc, cur](ID2D1RenderTarget*, const D2D1_RECT_F& r) {
                r_.fill(r, pc, 3);
                r_.stroke(r, pc == cur ? 0x161719 : 0xB9BDC4, 3, pc == cur ? 2.f : 1.f);
            };
            p.on_click = [this, member, pc] {
                TeacherStyle t = controller().st.teacher_style;
                t.*member = pc;
                set_style(t);
            };
        }
        yl += 40;
    }
    label(x1, yl, 110, 32, TR(L"Font chữ"), 14);
    HWND cb = native("ts_font", WC_COMBOBOX, WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, x1 + 112, yl, 200, 300);
    if (SendMessageW(cb, CB_GETCOUNT, 0, 0) == 0)
        for (const wchar_t* f : kFonts)
            if (painter_.font_installed(f)) SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(f));
    const LRESULT idx = SendMessageW(cb, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(s.font_family.c_str()));
    if (idx >= 0 && SendMessageW(cb, CB_GETCURSEL, 0, 0) != idx) SendMessageW(cb, CB_SETCURSEL, idx, 0);
    check(x1 + 330, yl, 130, TR(L"In đậm"), s.bold, [this] {
        TeacherStyle t = controller().st.teacher_style;
        t.bold = !t.bold;
        set_style(t);
    });
    yl += 44;

    for (int i = 0; i < 5; ++i) {
        const auto& f = kSliders[i];
        const int v = s.*f.member;
        label(x2, yr, 130, 32, f.name, 14);
        HWND tb = native("ts_tb_" + std::to_string(i), TRACKBAR_CLASSW, WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_NOTICKS, x2 + 130, yr,
                         colw - 210, 30);
        SendMessageW(tb, TBM_SETRANGE, FALSE, MAKELPARAM(f.lo, f.hi));
        if (SendMessageW(tb, TBM_GETPOS, 0, 0) != v) SendMessageW(tb, TBM_SETPOS, TRUE, v);
        label(x2 + colw - 72, yr, 72, 32, std::to_wstring(v) + f.unit, 14, true);
        yr += 40;
    }
    y = std::max(yl, yr) + 8;

    // Contrast check (WCAG): 4.5:1 for normal text, 3:1 for large text (>= 24 DIP).
    auto warn = [&](const wchar_t* what, std::uint32_t fg, int size) {
        const double cr = contrast_ratio(fg, s.bg_color), need = size >= 24 ? 3.0 : 4.5;
        if (cr >= need) return;
        wchar_t b[220];
        swprintf_s(b, TR(L"⚠ %s khó đọc trên màu nền: tương phản %.1f:1 (nên ≥ %.1f:1)."), what, cr, need);
        add(Kind::Banner, 24, y, W - 48, 34, b);
        y += 42;
    };
    warn(TR(L"Màu chữ gợi ý"), s.glyph_color, s.glyph_size);
    warn(TR(L"Màu công thức"), s.formula_color, s.formula_size);

    label(24, y, 300, 28, TR(L"Xem trước"), 16, true);
    y += 34;
    InputEngine probe;  // sample cells for the current method, same engine data as the real bar
    probe.set_options(c.st.opts);
    probe.reopen_owned(U"o", true);
    std::vector<TeacherCell> cells;
    for (auto& sg : probe.suggestions()) cells.push_back(make_cell(w16(sg.result), w16(sg.full_formula)));
    const float pw = W - 48;
    const TeacherLayout lay = painter_.layout(s, cells, pw - 32);
    add(Kind::Card, 24, y, pw, lay.height + 32);
    Widget& pv = add(Kind::Custom, 40, y + 16, std::max(1.f, lay.width), std::max(1.f, lay.height));
    pv.paint = [this, s, cells, lay](ID2D1RenderTarget* rt, const D2D1_RECT_F& r) {
        painter_.draw(rt, s, cells, lay, D2D1::Point2F(r.left, r.top), s.opacity / 100.f);
    };
    y += lay.height + 44;
    button(24, y, 210, TR(L"Khôi phục mặc định"), [this] { set_style(TeacherStyle{}); }, false);
    return y + 50;
}

}  // namespace bgtv::app
