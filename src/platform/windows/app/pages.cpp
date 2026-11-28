#include <windows.h>
#include "i18n.hpp"
#include <algorithm>
#include <cmath>
#include <commctrl.h>
#include <richedit.h>
#include <shellapi.h>

#include "../common/bgtv_win.h"
#include "bgtv/converter.hpp"
#include "controller.hpp"
#include "dialogs.hpp"
#include "lessons.hpp"
#include "main_window.hpp"
#include "about_window.hpp"
#include "website.hpp"

namespace bgtv::app {
using namespace bgtv::ui;

namespace {
std::wstring w16(const std::u32string& s) {
    auto u = text::u32_to_u16(s);
    return std::wstring(u.begin(), u.end());
}
std::u32string u32(const std::wstring& w) { return text::u16_to_u32(std::u16string(w.begin(), w.end())); }
std::wstring method_name(Method m) {
    switch (m) {
        case Method::Telex: return L"Telex";
        case Method::Vni: return L"VNI";
        case Method::SimpleTelex: return L"Simple Telex";
        case Method::Viqr: return L"VIQR";
    }
    return L"Telex";
}
std::wstring tri_name(const std::optional<bool>& b) { return !b ? TR(L"Kế thừa") : (*b ? TR(L"Bật") : TR(L"Tắt")); }
void lv_columns(HWND lv, std::initializer_list<std::pair<const wchar_t*, int>> cols, UINT dpi) {
    if (Header_GetItemCount(ListView_GetHeader(lv)) > 0) return;
    ListView_SetExtendedListViewStyle(lv, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);
    int i = 0;
    for (auto& [name, w] : cols) {
        LVCOLUMNW c{};
        c.mask = LVCF_TEXT | LVCF_WIDTH;
        c.pszText = const_cast<wchar_t*>(name);
        c.cx = MulDiv(w, static_cast<int>(dpi), 96);
        ListView_InsertColumn(lv, i++, &c);
    }
}
void lv_set(HWND lv, int row, int col, const std::wstring& t) {
    if (col == 0) {
        LVITEMW it{};
        it.mask = LVIF_TEXT;
        it.iItem = row;
        it.pszText = const_cast<wchar_t*>(t.c_str());
        ListView_InsertItem(lv, &it);
    } else {
        ListView_SetItemText(lv, row, col, const_cast<wchar_t*>(t.c_str()));
    }
}
std::wstring one_line(const std::wstring& s, size_t max = 80) {
    std::wstring o;
    for (wchar_t c : s) o.push_back(c == L'\n' ? L'⏎' : c);
    if (o.size() > max) o = o.substr(0, max) + TR(L"…");
    return o;
}
std::wstring os_build() {
    wchar_t buf[64] = {};
    DWORD sz = sizeof buf;
    std::wstring b;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"CurrentBuild", RRF_RT_REG_SZ, nullptr, buf, &sz) == ERROR_SUCCESS)
        b = buf;
    DWORD ubr = 0, s2 = sizeof ubr;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"UBR", RRF_RT_REG_DWORD, nullptr, &ubr, &s2) == ERROR_SUCCESS)
        b += L"." + std::to_wstring(ubr);
    return b;
}
size_t graphemes(const std::u32string& s, std::vector<std::u32string>* out) {
    size_t n = 0;
    for (size_t i = 0; i < s.size();) {
        size_t j = i + 1;
        while (j < s.size() && text::is_combining_mark(s[j])) ++j;
        if (out) out->push_back(s.substr(i, j - i));
        ++n;
        i = j;
    }
    return n;
}
}  // namespace

// =============================================================================================
void MainWindow::build_home(float) {
    auto& c = controller();
    auto& st = c.st;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const float W = dip(rc.right);
    // Row 1: quick controls
    Widget& tg = add(Kind::Toggle, 28, 16, 290, 56, st.opts.vietnamese_enabled ? TR(L"Tiếng Việt đang bật") : TR(L"Tiếng Việt đang tắt"));
    tg.checked = st.opts.vietnamese_enabled;
    tg.size = 17;
    tg.on_click = [&c] { c.set_vietnamese(!c.st.opts.vietnamese_enabled); };
    add(Kind::Divider, 322, 26, 0, 36);
    const float seg_x = 344, seg_w = (std::min)(170.f, (W - 820) / 2 + 150);
    for (int i = 0; i < 2; ++i) {
        Widget& s = add(Kind::Segment, seg_x + i * (seg_w + 12), 20, seg_w, 50, i == 0 ? L"Telex" : L"VNI");  // 12 DIP gap
        s.checked = (i == 0 && st.opts.method == Method::Telex) || (i == 1 && st.opts.method == Method::Vni);
        s.size = 17;
        s.on_click = [&c, i] {
            auto o = c.st.opts;
            o.method = i == 0 ? Method::Telex : Method::Vni;
            c.set_options(o);
        };
    }
    if (st.opts.method == Method::SimpleTelex || st.opts.method == Method::Viqr)
        label(seg_x, 70, 2 * seg_w + 12, 16, TR(L"Đang dùng ") + method_name(st.opts.method) + TR(L" (đổi ở trang Kiểu gõ)"), 11.5f, false, color::kTextSub);
    const float rx = seg_x + 2 * seg_w + 12 + 20;
    add(Kind::Divider, rx, 26, 0, 36);
    const float cw = (W - rx - 40) / 2;
    Widget& t1 = check(rx + 24, 28, cw, TR(L"Gợi ý tập gõ"), st.opts.teacher_enabled, [&c] {
        auto o = c.st.opts;
        o.teacher_enabled = !o.teacher_enabled;
        c.set_options(o);
    });
    t1.size = 17;
    Widget& t2 = check(rx + 24 + cw, 28, cw, TR(L"Gõ tắt"), st.opts.macro_enabled, [&c] {
        auto o = c.st.opts;
        o.macro_enabled = !o.macro_enabled;
        c.set_options(o);
    });
    t2.size = 17;

    // Gõ thử card. The suggestion cells use the SAME painter and style as the bar shown in other
    // apps (Tập gõ › Giao diện thanh gợi ý), so both places look identical.
    const TeacherStyle ts = st.teacher_style;
    const auto lay = painter_.layout(ts, home_cells_, W - 80);
    const float chips_h = home_cells_.empty() ? 40.f : std::max(40.f, lay.height);
    const float edit_y = 138 + chips_h + 10;
    std::wstring hint;
    if (st.tip.x64_code != 0) hint = TR(L"Bộ gõ chưa đăng ký với Windows: hãy cài bằng Setup. Ô này đang nhận phím của bàn phím hiện tại.");
    else if (!st.tip.enabled_for_user) hint = TR(L"Chọn “") + std::wstring(AppInfo::ProductName) + TR(L"” trong danh sách bàn phím Windows (Win+Space) — xem Cài đặt › Tương thích.");
    else if (!st.tip.active_in_this_app) hint = TR(L"Nhấn Win+Space và chọn “") + std::wstring(AppInfo::ProductName) + TR(L"” để gõ thử bằng chính bộ gõ hệ thống.");
    const float card_h = std::max(262.f, edit_y + 96 + (hint.empty() ? 12 : 56) - 84);
    add(Kind::Card, 14, 84, W - 28, card_h);
    label(40, 98, 300, 32, TR(L"Gõ thử"), 22, true);
    if (!home_cells_.empty()) {
        Widget& pv = add(Kind::Custom, 40, 138, std::max(1.f, lay.width), std::max(1.f, lay.height));
        const auto cells = home_cells_;
        pv.paint = [this, ts, cells, lay](ID2D1RenderTarget* rt, const D2D1_RECT_F& r) {
            painter_.draw(rt, ts, cells, lay, D2D1::Point2F(r.left, r.top), ts.opacity / 100.f);
        };
    } else {
        label(40, 138, W - 80, 40, st.opts.teacher_enabled ? TR(L"Gõ một chữ cái (ví dụ o) để thấy công thức gõ.") : TR(L"Gợi ý tập gõ đang tắt."), 13,
              false, color::kTextSub);
    }
    native("home_test", MSFTEDIT_CLASS, WS_VISIBLE | WS_TABSTOP | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL, 40, edit_y,
           W - 80, 96, WS_EX_CLIENTEDGE);
    if (!hint.empty()) add(Kind::Banner, 40, edit_y + 106, W - 80, 36, hint);

    // Three groups
    const float y0 = 84 + card_h + 16, colw = (W - 28) / 3;
    for (int i = 1; i < 3; ++i) add(Kind::Divider, 14 + colw * i, y0 + 6, 0, 176);
    // Gõ tắt
    Widget& i1 = add(Kind::IconOnly, 34, y0, 28, 30);
    i1.icon = Icon::Doc;
    label(74, y0, colw - 80, 30, TR(L"Gõ tắt"), 21, true);
    Widget& m1 = check(34, y0 + 44, colw - 40, TR(L"Gõ tắt"), st.opts.macro_enabled, [&c] {
        auto o = c.st.opts;
        o.macro_enabled = !o.macro_enabled;
        c.set_options(o);
    });
    m1.size = 16;
    std::wstring sample = TR(L"tphcm  →  thành phố hồ chí minh");
    for (auto& m : st.macros)
        if (m.enabled && m.profile_id.empty()) {
            sample = one_line(m.alias, 12) + TR(L"  →  ") + one_line(m.expansion, 28);
            if (m.alias == L"tphcm") break;
        }
    Widget& sm = add(Kind::Chip, 34, y0 + 86, colw - 44, 38, sample);
    sm.primary = false;
    sm.size = 15;
    button(34, y0 + 138, 170, TR(L"Mở từ điển"), [this] {
        page_ = kMacros;
        scroll_ = 0;
        refresh();
        if (natives_.count("macro_search")) SetFocus(natives_["macro_search"]);
    });
    // Giọng nói
    const float x2 = 14 + colw + 20;
    Widget& i2 = add(Kind::IconOnly, x2, y0, 30, 30);
    i2.icon = Icon::Speaker;
    label(x2 + 40, y0, colw - 80, 30, TR(L"Giọng nói"), 21, true);
    Widget& sp = check(x2, y0 + 44, colw - 40, TR(L"Đọc sau phím Space"), st.opts.speech_enabled, [this, &c] {
        if (!c.st.opts.speech_enabled && c.st.speech_state == SpeechState::NotConfigured) {
            page_ = kSettings;
            section_ = 1;
            scroll_ = 0;
            refresh();
            message(TR(L"Chưa có nhà cung cấp giọng nói sẵn sàng. Hãy cấu hình ở Cài đặt › Giọng nói rồi bật lại."));
            return;
        }
        auto o = c.st.opts;
        o.speech_enabled = !o.speech_enabled;
        if (!o.speech_enabled) c.speech.cancel_all();
        c.set_options(o);
    });
    sp.size = 16;
    label(x2, y0 + 86, 90, 38, TR(L"Giọng nói:"), 15, false, color::kTextSub);
    Widget& ss = add(Kind::Chip, x2 + 86, y0 + 86, colw - 130, 38, st.speech_status);
    ss.primary = false;
    ss.size = 14;
    button(x2, y0 + 138, 170, TR(L"Cấu hình API"), [this] {
        page_ = kSettings;
        section_ = 1;
        scroll_ = 0;
        refresh();
    });
    // Theo ứng dụng
    const float x3 = 14 + 2 * colw + 20;
    Widget& i3 = add(Kind::IconOnly, x3, y0, 32, 30);
    i3.icon = Icon::Window;
    label(x3 + 42, y0, colw - 80, 30, TR(L"Theo ứng dụng"), 21, true);
    Widget& i4 = add(Kind::IconOnly, x3, y0 + 50, 30, 26);
    i4.icon = Icon::Keyboard;
    label(x3 + 40, y0 + 44, 140, 38, L"Ctrl + Alt + U", 16);
    add(Kind::Divider, x3 + 175, y0 + 50, 0, 26);
    Widget& lk = add(Kind::LinkButton, x3 + 190, y0 + 44, 90, 38, TR(L"Quản lý"));
    lk.size = 16;
    lk.on_click = [this] {
        page_ = kApps;
        scroll_ = 0;
        refresh();
        PostMessageW(hwnd_, WM_APP + 5, 0, 0);
    };
    label(x3, y0 + 90, colw - 30, 80, TR(L"Nhấn Ctrl + Alt + U khi đang ở một ứng dụng để mở cấu hình riêng cho ứng dụng đó."), 13, false,
          color::kTextSub)
        .sub = L"wrap";
}

void MainWindow::update_home_chips() {
    home_cells_.clear();
    auto& st = controller().st;
    if (st.opts.teacher_enabled && st.opts.vietnamese_enabled) {
        HWND e = natives_["home_test"];
        DWORD s = 0, en = 0;
        SendMessageW(e, EM_GETSEL, reinterpret_cast<WPARAM>(&s), reinterpret_cast<LPARAM>(&en));
        std::wstring t = native_text("home_test").substr(0, en);
        size_t b = t.find_last_of(L" \t\r\n.,;:!?()\"'");
        std::wstring tok = b == std::wstring::npos ? t : t.substr(b + 1);
        if (!tok.empty() && tok.size() <= 16) {
            InputEngine e2;  // analysis only: never writes to the box (TSF owns typing there)
            e2.set_options(st.opts);
            e2.reopen_owned(u32(tok), true);
            for (auto& sg : e2.suggestions()) home_cells_.push_back(bgtv::win::make_cell(w16(sg.result), w16(sg.full_formula)));
        }
    }
    refresh();
}

// =============================================================================================
void MainWindow::build_typing(float) {
    auto& c = controller();
    auto o = c.st.opts;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const float W = dip(rc.right), colw = (W - 72) / 2, x1 = 24, x2 = 48 + colw;
    auto set = [&c](auto fn) {
        return [&c, fn] {
            auto n = c.st.opts;
            fn(n);
            c.set_options(n);
        };
    };
    float y = 16;
    label(x1, y, colw, 32, TR(L"Kiểu gõ"), 20, true);
    y += 40;
    struct M { Method m; const wchar_t* t; const wchar_t* s; };
    const M ms[] = {{Method::Telex, L"Telex", TR(L"aa→â, aw→ă, ow→ơ, dd→đ; s f r x j = sắc huyền hỏi ngã nặng; z bỏ thanh")},
                    {Method::Vni, L"VNI", TR(L"a6→â, a8→ă, o7→ơ, d9→đ; 1–5 = sắc huyền hỏi ngã nặng; 0 bỏ thanh")},
                    {Method::SimpleTelex, L"Simple Telex", TR(L"Dấu mũ/móc chỉ áp vào chữ vừa gõ; gõ uwow → ươ")},
                    {Method::Viqr, L"VIQR", TR(L"a^ a( o+ dd; ' ` ? ~ . = sắc huyền hỏi ngã nặng; \\ để gõ ký tự nguyên dạng")}};
    for (auto& m : ms) {
        const Method mm = m.m;
        radio(x1, y, colw, m.t, o.method == mm, set([mm](EngineOptions& n) { n.method = mm; }), m.s);
        y += 56;
    }
    y += 6;
    label(x1, y, colw, 30, TR(L"Cách đặt dấu thanh"), 20, true);
    y += 38;
    radio(x1, y, colw, TR(L"Kiểu truyền thống: hòa, thúy, khỏe"), o.tone_placement == TonePlacement::Traditional,
          set([](EngineOptions& n) { n.tone_placement = TonePlacement::Traditional; }), TR(L"Mặc định. Vần có phụ âm cuối không đổi: hoàng, toán."));
    y += 56;
    radio(x1, y, colw, TR(L"Kiểu mới: hoà, thuý, khoẻ"), o.tone_placement == TonePlacement::Modern,
          set([](EngineOptions& n) { n.tone_placement = TonePlacement::Modern; }), TR(L"Chỉ khác ở vần mở oa, oe, uy."));
    float yl = y + 60;

    y = 16;
    label(x2, y, colw, 32, TR(L"Kiểm tra và sửa"), 20, true);
    y += 40;
    check(x2, y, colw, TR(L"Kiểm tra cấu trúc từ"), o.spell_filter, set([](EngineOptions& n) { n.spell_filter = !n.spell_filter; }),
          TR(L"Chỉ đặt dấu khi âm tiết có thể hợp lệ; không sửa nghĩa hay văn phong."));
    y += 54;
    check(x2, y, colw, TR(L"Cho phép gõ dấu linh hoạt"), o.free_typing, set([](EngineOptions& n) { n.free_typing = !n.free_typing; }),
          TR(L"Gõ dấu ở giữa hoặc cuối từ: tieesng, tieengs → tiếng."));
    y += 54;
    check(x2, y, colw, TR(L"Khôi phục phím khi từ không hợp lệ"), o.restore_invalid_on_commit,
          set([](EngineOptions& n) { n.restore_invalid_on_commit = !n.restore_invalid_on_commit; }),
          TR(L"Chỉ khi kết thúc từ và luật xác định chắc chắn sai: asq → asq."));
    y += 54;
    check(x2, y, colw, TR(L"Lặp phím để trả về chữ gốc"), o.repeated_modifier_escape,
          set([](EngineOptions& n) { n.repeated_modifier_escape = !n.repeated_modifier_escape; }), TR(L"doww → dow, mixx → mix, tooo → too."));
    y += 60;
    label(x2, y, colw, 30, TR(L"Nâng cao"), 20, true);
    y += 38;
    const bool telex = o.method == Method::Telex;
    const std::wstring only = TR(L" (chỉ Telex đầy đủ)");
    check(x2, y, colw, TR(L"Quick Telex: cc→ch, gg→gi, kk→kh, nn→ng, qq→qu, pp→ph, tt→th"), o.quick_telex,
          set([](EngineOptions& n) { n.quick_telex = !n.quick_telex; }), telex ? TR(L"Chỉ ở đầu từ; ccc → cc.") : TR(L"Không áp dụng cho kiểu gõ này") + only, telex);
    y += 54;
    check(x2, y, colw, TR(L"w đứng riêng → ư"), o.w_as_u, set([](EngineOptions& n) { n.w_as_u = !n.w_as_u; }),
          telex ? TR(L"w ở đầu từ thành ư; ww → w.") : TR(L"Không áp dụng cho kiểu gõ này") + only, telex);
    y += 54;
    check(x2, y, colw, TR(L"Phím [ → ư, ] → ơ"), o.bracket_shortcuts, set([](EngineOptions& n) { n.bracket_shortcuts = !n.bracket_shortcuts; }),
          telex ? TR(L"Tắt khi viết mã để giữ dấu ngoặc.") : TR(L"Không áp dụng cho kiểu gõ này") + only, telex);
    y += 54;
    check(x2, y, colw, TR(L"Giữ từ viết HOA nguyên dạng (API, HTTP)"), o.protect_uppercase_tokens,
          set([](EngineOptions& n) { n.protect_uppercase_tokens = !n.protect_uppercase_tokens; }),
          TR(L"Khi bật, muốn gõ TIẾNG phải tắt tùy chọn này."));
    y += 54;
    check(x2, y, colw, TR(L"Viết hoa chữ đầu câu"), o.auto_capitalize, set([](EngineOptions& n) { n.auto_capitalize = !n.auto_capitalize; }),
          TR(L"Chỉ khi biết chắc đang ở đầu câu; không đổi tên riêng."));
    y += 54;
    check(x2, y, colw, TR(L"Cho phép âm cuối k — ví dụ Đắk Lắk"), o.allow_final_k, set([](EngineOptions& n) { n.allow_final_k = !n.allow_final_k; }));
    y += 44;
    const float yb = (std::max)(y, yl) + 10;
    label(x1, yb, W - 48, 30, TR(L"Gõ thử với kiểu đang chọn"), 18, true);
    native("typing_test", MSFTEDIT_CLASS, WS_VISIBLE | WS_TABSTOP | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN, x1, yb + 38, W - 48, 70,
           WS_EX_CLIENTEDGE);
    button(x1, yb + 120, 260, TR(L"Khôi phục mặc định trang này"), [&c] {
        EngineOptions d;
        auto n = c.st.opts;
        n.method = d.method;
        n.tone_placement = d.tone_placement;
        n.spell_filter = d.spell_filter;
        n.free_typing = d.free_typing;
        n.restore_invalid_on_commit = d.restore_invalid_on_commit;
        n.repeated_modifier_escape = d.repeated_modifier_escape;
        n.quick_telex = d.quick_telex;
        n.w_as_u = d.w_as_u;
        n.bracket_shortcuts = d.bracket_shortcuts;
        n.protect_uppercase_tokens = d.protect_uppercase_tokens;
        n.auto_capitalize = d.auto_capitalize;
        n.allow_final_k = d.allow_final_k;
        c.set_options(n);  // dictionary is not touched
    }, false);
}

// =============================================================================================
void MainWindow::build_learn(float) {
    auto& c = controller();
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const float W = dip(rc.right), lw = 330, rx = lw + 48, rw = W - rx - 24;
    // Two sub-tabs: practice (lessons) and settings (suggestion bar on/off + appearance).
    const wchar_t* kSub[] = {TR(L"Luyện gõ"), TR(L"Cài đặt")};
    for (int i = 0; i < 2; ++i) {
        Widget& t = add(Kind::Segment, 24 + i * 162.f, 14, 150, 38, kSub[i]);  // 12 DIP gap between the two tabs
        t.size = 15;
        t.checked = learn_tab_ == i;
        t.on_click = [this, i] {
            if (learn_tab_ == i) return;
            learn_tab_ = i;
            scroll_ = 0;
            refresh();
        };
    }
    if (learn_tab_ == 1) {
        float sy = 70;
        label(24, sy, W - 48, 30, TR(L"Gợi ý khi gõ ở ứng dụng"), 20, true);
        sy += 40;
        check(24, sy, W - 48, TR(L"Hiện thanh công thức cạnh con trỏ"), c.st.opts.teacher_enabled, [&c] {
            auto o = c.st.opts;
            o.teacher_enabled = !o.teacher_enabled;
            c.set_options(o);
        }, TR(L"Ví dụ khi gõ o: ơ = o + w, ô = o + o, ò = o + f… Thanh không nhận focus và không chặn chuột."));
        build_teacher_style(sy + 66);
        return;
    }
    float y = 70;
    label(24, y, lw, 30, TR(L"Bài luyện"), 20, true);
    y += 38;
    const auto& ls = lessons();
    // Owner-drawn list box with its own scroll bar: the lesson list scrolls independently.
    const float list_h = (std::max)(160.f, view_h_ - y - 64);
    HWND lb = native("lesson_list", L"LISTBOX",
                     WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_NOINTEGRALHEIGHT, 24, y, lw, list_h,
                     WS_EX_CLIENTEDGE);
    SendMessageW(lb, LB_SETITEMHEIGHT, 0, px(56));
    if (SendMessageW(lb, LB_GETCOUNT, 0, 0) != static_cast<LRESULT>(ls.size())) {
        SendMessageW(lb, LB_RESETCONTENT, 0, 0);
        for (const auto& l : ls) SendMessageW(lb, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(l.title.c_str()));
    }
    if (SendMessageW(lb, LB_GETCURSEL, 0, 0) != lesson_) SendMessageW(lb, LB_SETCURSEL, lesson_, 0);
    InvalidateRect(lb, nullptr, FALSE);  // refresh "Tốt nhất" lines
    y += list_h;
    button(24, y + 10, 220, TR(L"Xóa thống kê luyện gõ"), [this, &c] {
        if (!confirm(TR(L"Xóa toàn bộ kết quả luyện gõ đã lưu (độ chính xác, WPM, số lần)?"))) return;
        c.db.run_sync([](Database& d) { d.clear_lessons(); });
        c.st.lessons.clear();
        refresh();
    }, false);
    const auto& L = ls[static_cast<size_t>(lesson_)];
    std::vector<std::u32string> tg;
    graphemes(text::to_nfc_vietnamese(u32(L.target)), &tg);
    if (lesson_status_.size() != tg.size()) lesson_status_.assign(tg.size(), 0);
    float ry = 70;
    const size_t card_idx = widgets_.size();
    add(Kind::Card, rx - 12, ry - 4, rw + 12, 10);
    float yy = ry + 6;
    label(rx + 8, yy, rw - 16, 30, L.title, 18, true);
    yy += 36;
    const float tw = rw - 16;
    const float text_h = std::ceil(r_.measure_height(L.target, 20, tw)) + 8;  // real wrapped height
    label(rx + 8, yy, tw, 20, TR(L"Văn bản cần gõ"), 13, true, color::kTextSub);
    yy += 22;
    label(rx + 8, yy, tw, text_h, L.target, 20).sub = L"wrap";
    yy += text_h + 6;
    label(rx + 8, yy, tw, 20, TR(L"Ô gõ (gõ bằng ") + std::wstring(AppInfo::BrandName) + L")", 13, true, color::kTextSub);
    yy += 22;
    const float input_h = (std::min)(220.f, (std::max)(84.f, text_h + 12));  // taller box for long lessons
    native("lesson_input", L"EDIT", WS_VISIBLE | WS_TABSTOP | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL, rx + 8, yy, tw, input_h, WS_EX_CLIENTEDGE);
    yy += input_h + 8;
    label(rx + 8, yy, tw, 20, TR(L"So sánh  ·  xanh: đúng  ·  đỏ: sai  ·  xanh dương: đang gõ  ·  xám: chưa gõ"), 13, true, color::kTextSub);
    yy += 22;
    {
        // Grapheme -> UTF-16 ranges of the target, for per-character colouring.
        std::vector<std::pair<UINT32, UINT32>> ranges;
        UINT32 pos = 0;
        for (auto& g : tg) {
            const UINT32 n = static_cast<UINT32>(text::u32_to_u16(g).size());
            ranges.emplace_back(pos, n);
            pos += n;
        }
        Widget& cmp = add(Kind::Custom, rx + 8, yy, tw, text_h);
        const std::wstring target = w16(text::to_nfc_vietnamese(u32(L.target)));
        cmp.paint = [this, target, ranges](ID2D1RenderTarget*, const D2D1_RECT_F& r) {
            r_.draw_compare(target, ranges, lesson_status_, r, 20);
        };
    }
    yy += text_h + 8;
    Widget& stats = add(Kind::Custom, rx + 8, yy, tw, 70);
    stats.paint = [this](ID2D1RenderTarget*, const D2D1_RECT_F& r) {
        const ULONGLONG ms = lesson_running_ ? GetTickCount64() - lesson_start_ : lesson_elapsed_;
        wchar_t clock[32], start[48], line[200];
        swprintf_s(clock, TR(L"⏱ %02llu:%02llu.%llu"), ms / 60000, (ms / 1000) % 60, (ms / 100) % 10);
        if (lesson_running_ || lesson_done_)
            swprintf_s(start, TR(L"Bắt đầu lúc %02u:%02u:%02u"), lesson_wall_.wHour, lesson_wall_.wMinute, lesson_wall_.wSecond);
        else
            wcscpy_s(start, TR(L"Đồng hồ chạy khi gõ ký tự đầu tiên"));
        wchar_t score[48];
        swprintf_s(score, TR(L"Điểm: %d/100"), (std::max)(0, 100 - lesson_mistakes_));
        swprintf_s(line, TR(L"Số lỗi: %d  (mỗi lỗi trừ 1 điểm)"), lesson_mistakes_);
        r_.fill(r, color::kChipBg, 6);
        const float mid = r.top + 38, right = r.right - 250;
        r_.text(clock, {r.left + 14, r.top + 4, right, mid}, 24, color::kText, true);
        r_.text(start, {r.left + 14, mid, right, r.bottom - 4}, 13, color::kTextSub);
        r_.text(score, {right, r.top + 4, r.right - 12, mid}, 22, color::kRed, true);
        r_.text(line, {right, mid, r.right - 12, r.bottom - 4}, 13, color::kTextSub);
    };
    yy += 78;
    button(rx + 8, yy, 170, TR(L"Bắt đầu / Làm lại"), [this] {
        reset_lesson();
        SetFocus(natives_["lesson_input"]);
    });
    button(rx + 188, yy, 120, TR(L"Kết thúc"), [this] {
        if (lesson_running_) finish_lesson();
    }, false, lesson_running_);
    yy += 46;
    if (!lesson_result_.empty()) {
        label(rx + 8, yy, tw, 50, lesson_result_, 15, true).sub = L"wrap";
        yy += 54;
    }
    widgets_[card_idx].r.bottom = yy + 8;
    (void)W;
}

void MainWindow::reset_lesson() {
    lesson_running_ = lesson_done_ = false;
    lesson_mistakes_ = 0;
    lesson_counted_.clear();
    lesson_elapsed_ = 0;
    lesson_result_.clear();
    lesson_status_.clear();
    KillTimer(hwnd_, 78);
    if (natives_.count("lesson_input")) SetWindowTextW(natives_["lesson_input"], L"");
    refresh();
}

// Scoring: a word is judged only once it is finished (a space or punctuation follows it), because
// Telex/VNI legitimately pass through "wrong" intermediate letters (a -> â). Each wrong position
// costs 1 point once per distinct wrong character; score = 100 - mistakes (min 0).
void MainWindow::lesson_changed() { evaluate_lesson(false); }

void MainWindow::finish_lesson() { evaluate_lesson(true); }

void MainWindow::evaluate_lesson(bool finishing) {
    if (lesson_done_) return;
    const auto& L = lessons()[static_cast<size_t>(lesson_)];
    std::wstring in;
    for (wchar_t ch : native_text("lesson_input")) in.push_back(ch == L'\r' ? L'\0' : ch == L'\n' ? L' ' : ch);
    in.erase(std::remove(in.begin(), in.end(), L'\0'), in.end());
    if (in.empty() && !lesson_running_ && !finishing) return;
    bool started = false;
    if (!lesson_running_) {
        lesson_running_ = true;
        lesson_start_ = GetTickCount64();
        GetLocalTime(&lesson_wall_);
        SetTimer(hwnd_, 78, 100, nullptr);  // live clock only while a run is active
        started = true;
    }
    std::vector<std::u32string> tg, got;
    graphemes(text::to_nfc_vietnamese(u32(L.target)), &tg);
    graphemes(text::to_nfc_vietnamese(u32(in)), &got);
    size_t final_upto = 0;  // graphemes before this index belong to finished words
    for (size_t i = got.size(); i-- > 0;) {
        const char32_t c = got[i].empty() ? 0 : got[i][0];
        if (!text::decompose(c).is_letter && !(c >= U'0' && c <= U'9')) {
            final_upto = i + 1;
            break;
        }
    }
    bool done = finishing;
    if (!done && got.size() >= tg.size()) done = final_upto >= tg.size() || std::equal(tg.begin(), tg.end(), got.begin());
    if (done) final_upto = got.size();
    for (size_t i = 0; i < final_upto; ++i) {
        const bool ok = i < tg.size() && got[i] == tg[i];
        if (!ok && lesson_counted_[i] != got[i]) {
            ++lesson_mistakes_;
            lesson_counted_[i] = got[i];
        }
    }
    lesson_status_.assign(tg.size(), 0);
    size_t correct = 0;
    for (size_t i = 0; i < tg.size(); ++i) {
        if (i < final_upto && i < got.size()) {
            lesson_status_[i] = got[i] == tg[i] ? 1 : 2;
            if (got[i] == tg[i]) ++correct;
        } else if (i < got.size()) {
            lesson_status_[i] = 3;
        }
    }
    if (done) {
        if (got.size() < tg.size()) {  // ended early: every missing character counts as a mistake
            for (size_t i = got.size(); i < tg.size(); ++i) lesson_status_[i] = 2;
            lesson_mistakes_ += static_cast<int>(tg.size() - got.size());
        }
        lesson_done_ = true;
        lesson_running_ = false;
        lesson_elapsed_ = GetTickCount64() - lesson_start_;
        KillTimer(hwnd_, 78);
        const double acc = static_cast<double>(correct) / static_cast<double>(tg.size());
        const double minutes = (std::max)(1.0 / 60, lesson_elapsed_ / 60000.0);
        const double wpm = static_cast<double>(correct) / 5.0 / minutes;
        const int score = (std::max)(0, 100 - lesson_mistakes_);
        wchar_t buf[220];
        swprintf_s(buf, TR(L"Hoàn thành: %d/100 điểm  ·  %d lỗi  ·  thời gian %llu:%02llu  ·  %.0f WPM  ·  chính xác %d%%"), score,
                   lesson_mistakes_, lesson_elapsed_ / 60000, (lesson_elapsed_ / 1000) % 60, wpm, static_cast<int>(acc * 100 + 0.5));
        lesson_result_ = buf;
        controller().record_lesson(L.id, acc, wpm);
        refresh();
        return;
    }
    if (started) refresh();  // enables the Kết thúc button
    else InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::build_macros(float) {
    auto& c = controller();
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const float W = dip(rc.right);
    Widget& en = check(24, 14, 170, TR(L"Bật gõ tắt"), c.st.opts.macro_enabled, [&c] {
        auto o = c.st.opts;
        o.macro_enabled = !o.macro_enabled;
        c.set_options(o);
    });
    en.size = 15;
    label(200, 14, 50, 32, TR(L"Tìm:"), 14, false, color::kTextSub);
    HWND s = native("macro_search", L"EDIT", WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 240, 14, 230, 32, WS_EX_CLIENTEDGE);
    SendMessageW(s, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(TR(L"từ gõ tắt hoặc nội dung")));
    const wchar_t* filters[] = {TR(L"Tất cả"), TR(L"Toàn cục"), TR(L"Theo ứng dụng")};
    for (int i = 0; i < 3; ++i) {
        Widget& f = add(Kind::Segment, 486 + i * 112, 14, 104, 32, filters[i]);
        f.size = 13;
        f.checked = macro_filter_ == i;
        f.on_click = [this, i] {
            macro_filter_ = i;
            fill_macro_list();
            refresh();
        };
    }
    button(W - 150, 12, 126, TR(L"Thêm mục"), [this, &c] {
        MacroRow row;
        if (edit_macro_dialog(hwnd_, row)) c.publish();
    });
    const float lh = (std::max)(200.f, view_h_ - 130);
    HWND lv = native("macro_list", WC_LISTVIEW, WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS, 24, 60, W - 48, lh,
                     WS_EX_CLIENTEDGE);
    lv_columns(lv, {{TR(L"Từ gõ tắt"), 150}, {TR(L"Nội dung mở rộng"), 360}, {TR(L"Phạm vi"), 170}, {TR(L"Trạng thái"), 90}, {TR(L"Kích hoạt"), 120}}, dpi_);
    fill_macro_list();
    const float by = 60 + lh + 12;
    auto selected = [this, lv]() -> int {
        int i = ListView_GetNextItem(lv, -1, LVNI_SELECTED);
        return (i >= 0 && static_cast<size_t>(i) < macro_rows_.size()) ? macro_rows_[static_cast<size_t>(i)] : -1;
    };
    button(24, by, 90, TR(L"Sửa"), [this, &c, selected] {
        int i = selected();
        if (i < 0) return message(TR(L"Chọn một mục trong danh sách."));
        MacroRow row = c.st.macros[static_cast<size_t>(i)];
        if (edit_macro_dialog(hwnd_, row)) c.publish();
    }, false);
    button(124, by, 90, TR(L"Xóa"), [this, &c, selected] {
        int i = selected();
        if (i < 0) return message(TR(L"Chọn một mục trong danh sách."));
        const auto& m = c.st.macros[static_cast<size_t>(i)];
        if (confirm(TR(L"Xóa mục gõ tắt \"") + m.alias + L"\"?")) c.delete_macro(m.id);
    }, false);
    button(224, by, 110, TR(L"Bật / Tắt"), [this, &c, selected] {
        int i = selected();
        if (i < 0) return message(TR(L"Chọn một mục trong danh sách."));
        const auto& m = c.st.macros[static_cast<size_t>(i)];
        c.set_macro_enabled(m.id, !m.enabled);
    }, false);
    button(344, by, 100, TR(L"Nhập…"), [this, &c] {
        std::wstring path;
        if (!pick_file(hwnd_, false, TR(L"Từ điển (*.json;*.txt)\0*.json;*.txt\0"), L"json", path)) return;
        std::string data;
        if (!win::read_file_utf8(path, data, 16u << 20)) return message(TR(L"Không đọc được file (tối đa 16 MB)."), MB_ICONWARNING);
        const bool is_json = path.size() > 5 && _wcsicmp(path.c_str() + path.size() - 5, L".json") == 0;
        ImportPreview pv;
        c.db.run_sync([&](Database& d) { pv = d.preview_import(data, is_json); });
        int choice = import_dialog(hwnd_, pv);
        if (!choice) return;
        DbResult res;
        int applied = 0;
        c.db.run_sync([&](Database& d) { res = d.commit_import(pv, choice == 2, &applied); });
        if (!res.ok()) return message(TR(L"Nhập thất bại, không có thay đổi nào được ghi: ") + res.message, MB_ICONWARNING);
        c.publish();
        message(TR(L"Đã nhập ") + std::to_wstring(applied) + TR(L" mục."));
    }, false);
    button(454, by, 100, TR(L"Xuất…"), [this, &c] {
        std::wstring path = L"enkey-tu-dien.json";
        if (!pick_file(hwnd_, true, L"JSON (*.json)\0*.json\0", L"json", path)) return;
        std::string data;
        c.db.run_sync([&](Database& d) { data = d.export_macros_json(); });
        if (win::write_file_atomic(path, data)) message(TR(L"Đã xuất từ điển (UTF-8)."));
        else message(TR(L"Không ghi được file."), MB_ICONWARNING);
    }, false);
    label(W - 220, by, 196, 36, std::to_wstring(macro_rows_.size()) + L" / " + std::to_wstring(c.st.macros.size()) + TR(L" mục"), 14, false,
          color::kTextSub);
}

void MainWindow::fill_macro_list() {
    auto it = natives_.find("macro_list");
    if (it == natives_.end()) return;
    HWND lv = it->second;
    auto& c = controller();
    SendMessageW(lv, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(lv);
    macro_rows_.clear();
    const std::wstring q = make_alias_key(macro_search_);
    for (size_t i = 0; i < c.st.macros.size(); ++i) {
        const auto& m = c.st.macros[i];
        if (macro_filter_ == 1 && !m.profile_id.empty()) continue;
        if (macro_filter_ == 2 && m.profile_id.empty()) continue;
        if (!q.empty() && make_alias_key(m.alias).find(q) == std::wstring::npos && make_alias_key(m.expansion).find(q) == std::wstring::npos)
            continue;
        const int row = static_cast<int>(macro_rows_.size());
        std::wstring scope = TR(L"Toàn cục");
        for (auto& p : c.st.profiles)
            if (p.p.id == m.profile_id) scope = TR(L"Ứng dụng: ") + p.p.display_name;
        std::wstring trig;
        if (m.trigger_mask & 1) trig += L"Space ";
        if (m.trigger_mask & 2) trig += L"Enter ";
        if (m.trigger_mask & 4) trig += L"Tab ";
        if (m.trigger_mask & 8) trig += TR(L"Dấu câu");
        lv_set(lv, row, 0, m.alias);
        lv_set(lv, row, 1, one_line(m.expansion));
        lv_set(lv, row, 2, scope);
        lv_set(lv, row, 3, m.enabled ? TR(L"Bật") : TR(L"Tắt"));
        lv_set(lv, row, 4, trig);
        macro_rows_.push_back(static_cast<int>(i));
    }
    SendMessageW(lv, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(lv, nullptr, TRUE);
}

// =============================================================================================
void MainWindow::build_apps(float) {
    auto& c = controller();
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const float W = dip(rc.right);
    add(Kind::Banner, 24, 10, W - 48, 36, TR(L"💡 Nhấn Ctrl + Alt + U khi đang ở một ứng dụng để mở cấu hình riêng cho ứng dụng đó."));
    label(24, 50, W - 48, 22,
          TR(L"Thứ tự áp dụng: loại trừ → hồ sơ theo đường dẫn/package → hồ sơ theo tên EXE → mặc định. Nhận diện theo file chương trình, "
          L"không theo tiêu đề cửa sổ."),
          12.5f, false, color::kTextSub);
    const float lh = (std::max)(180.f, view_h_ - 196);
    HWND lv = native("profile_list", WC_LISTVIEW, WS_VISIBLE | WS_TABSTOP | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS, 24, 80, W - 48,
                     lh, WS_EX_CLIENTEDGE);
    lv_columns(lv, {{TR(L"Ứng dụng"), 170}, {TR(L"Nhận diện"), 230}, {TR(L"Loại trừ"), 80}, {TR(L"Tiếng Việt"), 90}, {TR(L"Kiểu gõ"), 100}, {TR(L"Đường nhập"), 120}}, dpi_);
    fill_profile_list();
    const float by = 80 + lh + 12;
    auto selected = [lv]() { return ListView_GetNextItem(lv, -1, LVNI_SELECTED); };
    auto add_for = [this, &c](const std::wstring& path) {
        ProfileRow row;
        const std::wstring exe = path.substr(path.find_last_of(L'\\') + 1);
        row.p.display_name = exe;
        row.p.match_kind = MatchKind::ExeName;
        row.p.match_value = exe;
        if (edit_profile_dialog(hwnd_, row)) c.publish();
    };
    button(24, by, 250, TR(L"Thêm từ ứng dụng đang mở…"), [this, add_for] {
        std::wstring p;
        if (pick_running_app(hwnd_, p)) add_for(p);
    });
    button(284, by, 160, TR(L"Thêm file .exe…"), [this, add_for] {
        std::wstring p;
        if (pick_file(hwnd_, false, TR(L"Ứng dụng (*.exe)\0*.exe\0"), L"exe", p)) add_for(p);
    }, false);
    button(454, by, 90, TR(L"Sửa"), [this, &c, selected] {
        int i = selected();
        if (i < 0 || static_cast<size_t>(i) >= c.st.profiles.size()) return message(TR(L"Chọn một hồ sơ."));
        ProfileRow row = c.st.profiles[static_cast<size_t>(i)];
        if (edit_profile_dialog(hwnd_, row)) c.publish();
    }, false);
    button(554, by, 90, TR(L"Xóa"), [this, &c, selected] {
        int i = selected();
        if (i < 0 || static_cast<size_t>(i) >= c.st.profiles.size()) return message(TR(L"Chọn một hồ sơ."));
        if (confirm(TR(L"Xóa hồ sơ \"") + c.st.profiles[static_cast<size_t>(i)].p.display_name + TR(L"\" và các mục gõ tắt riêng của nó?")))
            c.delete_profile(c.st.profiles[static_cast<size_t>(i)].p.id);
    }, false);
    label(24, by + 46, W - 48, 44,
          TR(L"Đường nhập đã triển khai: TSF. Hook tương thích: chưa khả dụng trong bản này. Soạn nổi: menu khay › Soạn nổi (sao chép Unicode). "
          L"Chưa có preset trình duyệt/terminal đã kiểm chứng."),
          12.5f, false, color::kTextSub)
        .sub = L"wrap";
}

void MainWindow::fill_profile_list() {
    HWND lv = natives_["profile_list"];
    auto& c = controller();
    SendMessageW(lv, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(lv);
    const wchar_t* adapters[] = {TR(L"Tự động (TSF)"), L"TSF", L"Hook", TR(L"Soạn nổi"), TR(L"Tắt")};
    const wchar_t* kinds[] = {L"EXE: ", TR(L"Đường dẫn: "), L"Package: "};
    for (size_t i = 0; i < c.st.profiles.size(); ++i) {
        const auto& p = c.st.profiles[i].p;
        const int r = static_cast<int>(i);
        lv_set(lv, r, 0, p.display_name + (p.enabled ? L"" : TR(L" (tắt)")));
        lv_set(lv, r, 1, kinds[static_cast<int>(p.match_kind)] + p.match_value);
        lv_set(lv, r, 2, p.exclude_input ? TR(L"Có") : TR(L"Không"));
        lv_set(lv, r, 3, tri_name(p.vietnamese_enabled));
        lv_set(lv, r, 4, p.method ? method_name(*p.method) : TR(L"Kế thừa"));
        lv_set(lv, r, 5, adapters[static_cast<int>(p.adapter_mode)]);
    }
    SendMessageW(lv, WM_SETREDRAW, TRUE, 0);
}

// =============================================================================================
void MainWindow::build_settings(float) {
    const wchar_t* sections[] = {TR(L"Chung"),TR(L"Giọng nói"), TR(L"Tương thích"), TR(L"Chuyển bảng mã"), TR(L"Sao lưu"), TR(L"Chẩn đoán"), TR(L"Chụp màn hình"), TR(L"Giới thiệu")};
    for (int i = 0; i < 8; ++i) {
        Widget& n = add(Kind::NavItem, 14, 14 + i * 46, 190, 40, sections[i]);
        n.checked = section_ == i;
        n.size = 15;
        n.on_click = [this, i] {
            section_ = i;
            scroll_ = 0;
            refresh();
        };
    }
    RECT rc;
    GetClientRect(hwnd_, &rc);
    const float W = dip(rc.right), x = 232, w = W - x - 24;
    add(Kind::Divider, 218, 14, 0, 366);
    float yy = 14;
    switch (section_) {
        case 0: settings_general(x, 14, w, yy); break;
        case 1: settings_speech(x, 14, w, yy); break;
        case 2: settings_compat(x, 14, w, yy); break;
        case 3: settings_convert(x, 14, w, yy); break;
        case 4: settings_backup(x, 14, w, yy); break;
        case 5: settings_diag(x, 14, w, yy); break;
        case 6: settings_capture(x, 14, w, yy); break;
        default: settings_about(x, 14, w, yy); break;
    }
}

void MainWindow::settings_general(float x, float y, float w, float& yy) {
    auto& c = controller();
    auto g = c.st.general;
    auto set = [&c](auto fn) {
        return [&c, fn] {
            auto n = c.st.general;
            fn(n);
            c.save_general(n);
        };
    };
    label(x, y, w, 30, TR(L"Chung"), 20, true);
    y += 42;
    check(x, y, w, TR(L"Chạy cùng Windows"), g.start_with_windows, set([](GeneralSettings& n) { n.start_with_windows = !n.start_with_windows; }),
          TR(L"Chỉ cho tài khoản hiện tại, chạy nền (--background). Mặc định tắt."));
    y += 54;
    check(x, y, w, TR(L"Thu về khay khi đóng cửa sổ"), g.minimize_to_tray, set([](GeneralSettings& n) { n.minimize_to_tray = !n.minimize_to_tray; }),
          TR(L"Tắt tùy chọn này thì nút X sẽ thoát hoàn toàn."));
    y += 54;
    check(x, y, w, TR(L"Âm báo khi chuyển Việt/Anh"), g.sound_on_toggle, set([](GeneralSettings& n) { n.sound_on_toggle = !n.sound_on_toggle; }),
          TR(L"Khác với chức năng đọc từ."));
    y += 54;
    check(x, y, w, TR(L"Hiển thị thông báo"), g.notifications, set([](GeneralSettings& n) { n.notifications = !n.notifications; }));
    y += 46;
    label(x, y, w, 30, TR(L"Phím đổi Việt/Anh"), 17, true);
    y += 36;
    radio(x, y, w, TR(L"Ctrl + Shift (nhấn rồi thả, không kèm phím khác)"), g.toggle == ToggleHotkey::CtrlShift,
          set([](GeneralSettings& n) { n.toggle = ToggleHotkey::CtrlShift; }), TR(L"Ctrl+Shift+C và các tổ hợp khác không đổi chế độ."));
    y += 54;
    radio(x, y, w, L"Alt + Z", g.toggle == ToggleHotkey::AltZ, set([](GeneralSettings& n) { n.toggle = ToggleHotkey::AltZ; }));
    y += 36;
    radio(x, y, w, TR(L"Không dùng phím tắt (dùng nút VI/EN trên thanh tác vụ)"), g.toggle == ToggleHotkey::None,
          set([](GeneralSettings& n) { n.toggle = ToggleHotkey::None; }));
    y += 46;
    label(x, y, w, 26, TR(L"Mở cấu hình cho ứng dụng hiện tại: Ctrl + Alt + U"), 13, false, color::kTextSub);
    y += 40;
    label(x, y, w, 30, TR(L"Ngôn ngữ giao diện"), 17, true);
    y += 36;
    // Language names are shown in their own language so anyone can find theirs.
    {
        const std::string cur = i18n::normalize_code(g.ui_language);
        const float cw = (w - 20) / 3;
        for (int i = 0; i < i18n::kLangCount; ++i) {
            const auto l = static_cast<i18n::Lang>(i);
            const std::string code = i18n::code(l);
            radio(x + (i % 3) * (cw + 10), y + (i / 3) * 36, cw - 10, L"", cur == code,
                  set([code](GeneralSettings& n) { n.ui_language = code; }))
                .text = i18n::native_name(l);  // set after add() so the central TR never translates it
        }
        y += ((i18n::kLangCount + 2) / 3) * 36;
    }
    label(x, y, w, 26, TR(L"Áp dụng ngay cho cửa sổ, menu khay và công cụ chụp màn hình. Bài luyện gõ luôn bằng tiếng Việt."), 13, false,
          color::kTextSub);
    yy = y + 30;
}

void MainWindow::settings_speech(float x, float y, float w, float& yy) {
    auto& c = controller();
    auto sp = c.st.speech;
    label(x, y, w, 30, TR(L"Giọng nói (đọc từ sau phím Space)"), 20, true);
    y += 40;
    label(x, y, w, 40,
          TR(L"Chỉ đọc chữ đã chốt thành công sau Space (sau gõ tắt, dấu, chữ hoa). Không gửi gì khi chức năng tắt. Hàng đợi tối đa 12 mục; "
          L"gõ nhanh hơn tốc độ đọc thì bỏ mục cũ nhất."),
          12.5f, false, color::kTextSub)
        .sub = L"wrap";
    y += 50;
    const bool sapi = sp.kind == "sapi";
    radio(x, y, w / 2 - 10, TR(L"Windows SAPI (giọng có sẵn trên máy)"), sapi, [this, &c] {
        auto r = c.st.speech;
        r.kind = "sapi";
        c.save_speech(r, nullptr, nullptr);
    });
    radio(x + w / 2, y, w / 2, TR(L"HTTP gateway v1 (dịch vụ ngoài)"), !sapi, [this, &c] {
        auto r = c.st.speech;
        r.kind = "http_gateway_v1";
        c.save_speech(r, nullptr, nullptr);
    });
    y += 44;
    if (sapi) {
        auto voices = list_vietnamese_sapi_voices();
        label(x, y, 120, 32, TR(L"Giọng vi-VN:"), 14);
        HWND cb = native("sp_voice_combo", WC_COMBOBOX, WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL, x + 120, y, w - 120, 200);
        SendMessageW(cb, CB_RESETCONTENT, 0, 0);
        int sel = 0;
        for (size_t i = 0; i < voices.size(); ++i) {
            SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(voices[i].second.c_str()));
            if (voices[i].first == sp.voice_id) sel = static_cast<int>(i);
        }
        SendMessageW(cb, CB_SETCURSEL, sel, 0);
        EnableWindow(cb, !voices.empty());
        y += 42;
        if (voices.empty()) {
            add(Kind::Banner, x, y, w, 36, TR(L"Chưa có giọng tiếng Việt phù hợp. Cài giọng “Vietnamese” trong Windows hoặc dùng HTTP gateway."));
            y += 46;
        }
    } else {
        label(x, y, 120, 32, L"Endpoint:", 14);
        HWND e = native("sp_endpoint", L"EDIT", WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, x + 120, y, w - 120, 32, WS_EX_CLIENTEDGE,
                        sp.endpoint.c_str());
        SendMessageW(e, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(TR(L"https://…/v1/speech")));
        y += 42;
        label(x, y, 120, 32, TR(L"Khóa API:"), 14);
        HWND k = native("sp_key", L"EDIT", WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD, x + 120, y, w - 260, 32, WS_EX_CLIENTEDGE);
        SendMessageW(k, EM_SETCUEBANNER, TRUE,
                     reinterpret_cast<LPARAM>(sp.credential_ref.empty() ? TR(L"chưa lưu khóa") : TR(L"đã lưu (mã hóa DPAPI) — nhập để thay")));
        Widget& show = check(x + w - 130, y, 130, TR(L"Hiện"), false, [k] {
            const bool hidden = SendMessageW(k, EM_GETPASSWORDCHAR, 0, 0) != 0;
            SendMessageW(k, EM_SETPASSWORDCHAR, hidden ? 0 : L'•', 0);
            InvalidateRect(k, nullptr, TRUE);
        });
        show.checked = SendMessageW(k, EM_GETPASSWORDCHAR, 0, 0) == 0;
        y += 42;
        label(x, y, 120, 32, L"Voice ID:", 14);
        native("sp_voice_id", L"EDIT", WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, x + 120, y, w - 120, 32, WS_EX_CLIENTEDGE, sp.voice_id.c_str());
        y += 42;
        check(x, y, w, TR(L"Cho phép http://localhost (gateway nội bộ hoặc thử nghiệm)"), sp.allow_local_http, [&c] {
            auto r = c.st.speech;
            r.allow_local_http = !r.allow_local_http;
            c.save_speech(r, nullptr, nullptr);
        });
        y += 40;
    }
    label(x, y, 120, 32, TR(L"Tốc độ (0,5–2):"), 14);
    native("sp_speed", L"EDIT", WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, x + 120, y, 80, 32, WS_EX_CLIENTEDGE);
    label(x + 220, y, 120, 32, TR(L"Âm lượng (0–100):"), 14);
    native("sp_volume", L"EDIT", WS_VISIBLE | WS_TABSTOP | ES_NUMBER, x + 345, y, 80, 32, WS_EX_CLIENTEDGE);
    if (native_text("sp_speed").empty()) {
        wchar_t b[32];
        swprintf_s(b, L"%.2g", sp.speed);
        SetWindowTextW(natives_["sp_speed"], b);
        SetWindowTextW(natives_["sp_volume"], std::to_wstring(sp.volume).c_str());
    }
    y += 50;
    auto collect = [this, &c, sapi]() {
        auto r = c.st.speech;
        r.speed = _wtof(native_text("sp_speed").c_str());
        r.volume = _wtoi(native_text("sp_volume").c_str());
        if (sapi) {
            auto voices = list_vietnamese_sapi_voices();
            int i = static_cast<int>(SendMessageW(natives_["sp_voice_combo"], CB_GETCURSEL, 0, 0));
            if (i >= 0 && static_cast<size_t>(i) < voices.size()) r.voice_id = voices[static_cast<size_t>(i)].first;
        } else {
            r.endpoint = native_text("sp_endpoint");
            r.voice_id = native_text("sp_voice_id");
        }
        return r;
    };
    button(x, y, 100, TR(L"Lưu"), [this, &c, collect, sapi] {
        auto r = collect();
        std::wstring key = sapi ? std::wstring() : native_text("sp_key");
        c.save_speech(r, key.empty() ? nullptr : &key, [this](DbResult res) {
            message(res.ok() ? TR(L"Đã lưu cấu hình giọng nói.") : res.message, res.ok() ? MB_ICONINFORMATION : MB_ICONWARNING);
        });
        SecureZeroMemory(key.data(), key.size() * sizeof(wchar_t));
        if (!sapi) SetWindowTextW(natives_["sp_key"], L"");
    });
    button(x + 110, y, 160, TR(L"Kiểm tra kết nối"), [&c] { c.speech.test_connection(); }, false);
    button(x + 280, y, 110, TR(L"Đọc thử"), [&c] { c.speech.speak_sample(TR(L"Xin chào, đây là Én Key, bộ gõ tiếng Việt.")); }, false);
    button(x + 400, y, 110, TR(L"Dừng đọc"), [&c] { c.speech.cancel_all(); }, false);
    y += 50;
    label(x, y, w, 30, TR(L"Trạng thái: ") + c.st.speech_status + TR(L" · bỏ qua do hàng đợi đầy: ") + std::to_wstring(c.speech.dropped()), 14, true,
          c.st.speech_state == SpeechState::Error ? color::kRed : color::kText);
    yy = y + 36;
}

void MainWindow::settings_compat(float x, float y, float w, float& yy) {
    auto& c = controller();
    c.refresh_tip_status();
    const auto& t = c.st.tip;
    label(x, y, w, 30, TR(L"Tương thích và kích hoạt"), 20, true);
    y += 42;
    auto line = [&](const std::wstring& name, bool ok, const std::wstring& detail) {
        label(x, y, 26, 28, ok ? TR(L"✔") : TR(L"✖"), 15, true, ok ? color::kOk : color::kRed);
        label(x + 28, y, w - 28, 28, name + (detail.empty() ? L"" : TR(L" — ") + detail), 14);
        y += 32;
    };
    line(TR(L"Bộ gõ TSF 64-bit đã đăng ký"), t.x64_code == 0, t.x64_code == 0 ? t.x64_path : TR(L"mã ") + std::to_wstring(t.x64_code));
    line(TR(L"Bộ gõ TSF 32-bit đã đăng ký (cho ứng dụng x86)"), t.x86_registered, L"");
    line(TR(L"Có trong danh sách bàn phím của tài khoản này"), t.enabled_for_user, L"");
    line(TR(L"Đang là bàn phím hoạt động trong cửa sổ này"), t.active_in_this_app, TR(L"nhấn Win+Space để chọn"));
    y += 8;
    button(x, y, 330, TR(L"Thêm ") + std::wstring(AppInfo::BrandName) + TR(L" vào danh sách bàn phím"), [this, &c] {
        const bool ok = c.tsf.add_to_user_keyboards();
        c.refresh_tip_status();
        refresh();
        message(ok ? TR(L"Đã thêm. Nhấn Win+Space để chọn “") + std::wstring(AppInfo::ProductName) + TR(L"”.") : TR(L"Windows không thêm được bàn phím. Hãy kiểm tra bộ gõ đã được cài bằng Setup."),
                ok ? MB_ICONINFORMATION : MB_ICONWARNING);
    }, c.st.tip.x64_code == 0, c.st.tip.x64_code == 0);
    button(x + 340, y, 250, TR(L"Mở cài đặt ngôn ngữ Windows"), [] { TsfBridge::open_language_settings(); }, false);
    y += 52;
    label(x, y, w, 90,
          TR(L"Bộ gõ không tự đặt mình làm mặc định và không sửa cài đặt của bộ gõ khác. Nếu chữ bị lặp kiểu “naày”, “tiêếng”, có thể đang có hai bộ "
          L"gõ cùng xử lý phím: hãy tạm tắt bộ gõ kia (UniKey/EVKey…) để kiểm tra.\nĐường hook tương thích: chưa khả dụng trong bản này. "
          L"Soạn nổi: menu khay › Soạn nổi, gõ rồi Sao chép Unicode và dán vào ứng dụng khó tương thích."),
          13, false, color::kTextSub)
        .sub = L"wrap";
    yy = y + 96;
}

void MainWindow::settings_convert(float x, float y, float w, float& yy) {
    label(x, y, w, 30, TR(L"Chuyển bảng mã"), 20, true);
    y += 40;
    const auto& caps = convert::capabilities();
    label(x, y, 50, 32, TR(L"Từ:"), 14);
    HWND from = native("cv_from", WC_COMBOBOX, WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, x + 40, y, 220, 200);
    label(x + 280, y, 50, 32, L"Sang:", 14);
    HWND to = native("cv_to", WC_COMBOBOX, WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST, x + 330, y, 220, 200);
    if (SendMessageW(from, CB_GETCOUNT, 0, 0) == 0) {
        for (auto& cp : caps) {
            std::wstring l = std::wstring(cp.label) + (cp.available ? L"" : TR(L" (chưa khả dụng)"));
            SendMessageW(from, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(l.c_str()));
            SendMessageW(to, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(l.c_str()));
        }
        SendMessageW(from, CB_SETCURSEL, 0, 0);
        SendMessageW(to, CB_SETCURSEL, 2, 0);
    }
    y += 44;
    native("cv_in", L"EDIT", WS_VISIBLE | WS_TABSTOP | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL | ES_WANTRETURN, x, y, w, 90, WS_EX_CLIENTEDGE);
    y += 100;
    button(x, y, 110, TR(L"Chuyển"), [this, from, to] {
        const auto& cp = convert::capabilities();
        int a = static_cast<int>(SendMessageW(from, CB_GETCURSEL, 0, 0)), b = static_cast<int>(SendMessageW(to, CB_GETCURSEL, 0, 0));
        if (a < 0 || b < 0) return;
        if (!cp[static_cast<size_t>(a)].available || !cp[static_cast<size_t>(b)].available) {
            convert_status_ = cp[static_cast<size_t>(!cp[static_cast<size_t>(a)].available ? a : b)].reason;
            refresh();
            return;
        }
        std::wstring in;
        for (wchar_t ch : native_text("cv_in"))
            if (ch != L'\r') in.push_back(ch);
        auto r = convert::convert(u32(in), cp[static_cast<size_t>(a)].encoding, cp[static_cast<size_t>(b)].encoding);
        std::wstring out;
        for (wchar_t ch : w16(r.text)) {
            if (ch == L'\n') out += L"\r\n";
            else out.push_back(ch);
        }
        SetWindowTextW(natives_["cv_out"], out.c_str());
        convert_status_ = r.status == convert::Status::Unrepresentable
                              ? TR(L"Có ") + std::to_wstring(r.unrepresentable) + TR(L" ký tự không biểu diễn được, được giữ nguyên.")
                              : TR(L"Đã chuyển. Clipboard chưa bị thay đổi.");
        refresh();
    });
    button(x + 120, y, 170, TR(L"Sao chép kết quả"), [this] {
        std::wstring t = native_text("cv_out");
        if (t.empty() || !OpenClipboard(hwnd_)) return;
        EmptyClipboard();
        HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (t.size() + 1) * sizeof(wchar_t));
        if (g) {
            memcpy(GlobalLock(g), t.c_str(), (t.size() + 1) * sizeof(wchar_t));
            GlobalUnlock(g);
            if (!SetClipboardData(CF_UNICODETEXT, g)) GlobalFree(g);
        }
        CloseClipboard();
        convert_status_ = TR(L"Đã sao chép kết quả vào clipboard.");
        refresh();
    }, false);
    label(x + 300, y, w - 300, 36, convert_status_, 13, false, color::kTextSub);
    y += 46;
    native("cv_out", L"EDIT", WS_VISIBLE | WS_TABSTOP | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL | ES_READONLY, x, y, w, 90, WS_EX_CLIENTEDGE);
    y += 100;
    label(x, y, w, 40, TR(L"TCVN3 và VNI Windows là bảng mã, khác kiểu gõ VNI; chúng chỉ được bật khi có bảng ánh xạ đã kiểm chứng."), 12.5f, false,
          color::kTextSub)
        .sub = L"wrap";
    yy = y + 44;
}

void MainWindow::settings_backup(float x, float y, float w, float& yy) {
    auto& c = controller();
    label(x, y, w, 30, TR(L"Sao lưu và khôi phục"), 20, true);
    y += 42;
    label(x, y, w, 26, TR(L"Dữ liệu: ") + c.st.db_path, 13, false, color::kTextSub);
    y += 34;
    button(x, y, 260, TR(L"Sao lưu cấu hình + từ điển…"), [this, &c] {
        SYSTEMTIME t;
        GetLocalTime(&t);
        wchar_t name[64];
        swprintf_s(name, L"enkey-%04d%02d%02d-%02d%02d.db", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute);
        std::wstring path = win::user_data_dir(L"backups") + L"\\" + name;
        if (!pick_file(hwnd_, true, TR(L"Sao lưu (*.db)\0*.db\0"), L"db", path)) return;
        DbResult r;
        c.db.run_sync([&](Database& d) { r = d.backup_to(path); });  // SQLite online backup API, safe with WAL
        message(r.ok() ? TR(L"Đã sao lưu. File không chứa khóa API.") : r.message, r.ok() ? MB_ICONINFORMATION : MB_ICONWARNING);
    });
    y += 46;
    button(x, y, 260, TR(L"Khôi phục từ bản sao lưu…"), [this, &c] {
        std::wstring path = win::user_data_dir(L"backups") + L"\\";
        if (!pick_file(hwnd_, false, TR(L"Sao lưu (*.db)\0*.db\0"), L"db", path)) return;
        int v = 0;
        std::int64_t n = 0;
        auto chk = Database::verify_file(path, &v, &n);
        if (!chk.ok()) return message(TR(L"Không thể khôi phục: ") + chk.message, MB_ICONWARNING);
        if (!confirm(TR(L"Bản sao lưu hợp lệ (schema ") + std::to_wstring(v) + L", " + std::to_wstring(n) +
                     TR(L" mục gõ tắt). Dữ liệu hiện tại sẽ được giữ một bản an toàn trước khi thay. Tiếp tục?")))
            return;
        SYSTEMTIME t;
        GetLocalTime(&t);
        wchar_t name[80];
        swprintf_s(name, L"\\before-restore-%04d%02d%02d-%02d%02d%02d.db", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        DbResult r;
        c.db.run_sync([&](Database& d) { r = d.restore_from(path, win::user_data_dir(L"backups") + name); });
        if (!r.ok()) return message(r.message, MB_ICONWARNING);
        c.reload_all();
        message(TR(L"Đã khôi phục."));
    }, false);
    y += 46;
    button(x, y, 260, TR(L"Khôi phục cài đặt mặc định"), [this, &c] {
        if (!confirm(TR(L"Đặt lại kiểu gõ và cài đặt chung về mặc định? Từ điển và hồ sơ ứng dụng được giữ nguyên."))) return;
        c.db.run_sync([](Database& d) { d.reset_settings(); });
        c.reload_all();
    }, false);
    y += 46;
    button(x, y, 260, TR(L"Xóa toàn bộ dữ liệu người dùng…"), [this, &c] {
        if (!confirm(TR(L"Xóa TOÀN BỘ từ điển gõ tắt, hồ sơ ứng dụng, cài đặt và thống kê luyện gõ của tài khoản này?\n"
                     L"Một bản sao lưu tự động sẽ được tạo trong thư mục backups trước khi xóa.")))
            return;
        DbResult r;
        c.db.run_sync([&](Database& d) {
            r = d.backup_to(win::user_data_dir(L"backups") + L"\\before-delete-all.db");
            if (r.ok()) r = d.delete_all_user_data();
        });
        delete_secret(c.st.speech.credential_ref);
        c.reload_all();
        message(r.ok() ? TR(L"Đã xóa dữ liệu.") : r.message, r.ok() ? MB_ICONINFORMATION : MB_ICONWARNING);
    }, false);
    y += 52;
    label(x, y, w, 40, TR(L"Xuất/nhập riêng từ điển ở trang Gõ tắt. Bản sao lưu không chứa khóa API; nội dung đã gõ không bao giờ được ghi lại."),
          12.5f, false, color::kTextSub)
        .sub = L"wrap";
    yy = y + 44;
}

void MainWindow::settings_diag(float x, float y, float w, float& yy) {
    auto& c = controller();
    label(x, y, w, 30, TR(L"Chẩn đoán"), 20, true);
    y += 40;
    std::wstring info = TR(L"Phiên bản: 1.0.0 (core 1.0.0, rule_version 1)\nWindows build: ") + os_build() + TR(L"\nDPI cửa sổ: ") +
                        std::to_wstring(dpi_) + TR(L"\nKiến trúc EXE: x64 · TIP x64: ") +
                        (c.st.tip.x64_code == 0 ? L"OK" : TR(L"mã ") + std::to_wstring(c.st.tip.x64_code)) + TR(L" · TIP x86: ") +
                        (c.st.tip.x86_registered ? L"OK" : TR(L"chưa đăng ký")) + TR(L"\nThế hệ cấu hình: ") + std::to_wstring(c.st.generation) +
                        TR(L" · Số mục gõ tắt: ") + std::to_wstring(c.st.macros.size()) + TR(L" · Hồ sơ: ") + std::to_wstring(c.st.profiles.size()) +
                        L"\nDB: " + c.st.db_path + TR(L"\nGiọng nói: ") + c.st.speech_status;
    label(x, y, w, 150, info, 13).sub = L"wrap";
    y += 156;
    button(x, y, 220, TR(L"Xuất thông tin chẩn đoán…"), [this, info] {
        std::wstring path = L"enkey-chan-doan.txt";
        if (!pick_file(hwnd_, true, TR(L"Văn bản (*.txt)\0*.txt\0"), L"txt", path)) return;
        win::write_file_atomic(path, "\xEF\xBB\xBF" + win::wide_to_utf8(info + TR(L"\n(Không chứa nội dung đã gõ hay khóa API.)\n")));
    }, false);
    y += 54;
    label(x, y, w, 28, TR(L"Ô thử engine trực tiếp (không qua TSF/IME, dùng kiểu gõ đang chọn):"), 15, true);
    y += 34;
    native("diag_owned", L"EDIT", WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, x, y, w, 40, WS_EX_CLIENTEDGE);
    y += 48;
    label(x, y, w, 26, TR(L"Dùng để phân biệt lỗi lõi gõ với lỗi tích hợp của ứng dụng. Không ghi lại bất kỳ phím nào."), 12.5f, false, color::kTextSub);
    yy = y + 30;
}

void MainWindow::settings_about(float x, float y, float w, float& yy) {
    label(x, y, w, 34, std::wstring(AppInfo::ProductName), 22, true);
    y += 40;
    label(x, y, w, 24, std::wstring(AppInfo::ProductDescription) + TR(L" · ") + std::wstring(AppInfo::ProductDescriptionVi), 14, false, color::kTextSub);
    y += 28;
    label(x, y, w, 24, L"Version " + std::wstring(AppInfo::Version) + TR(L" · ") + std::wstring(AppInfo::Slogan), 14, false, color::kTextSub);
    y += 40;
    button(x, y, 220, TR(L"Giới thiệu ") + std::wstring(AppInfo::BrandName), [this] { show_about_window(inst_, hwnd_); });
    y += 56;
    label(x, y, w, 24, L"Developed by " + std::wstring(AppInfo::Developer) + TR(L" · Powered by ") + std::wstring(AppInfo::TechnologyProvider), 14);
    y += 26;
    label(x, y, w, 24, std::wstring(AppInfo::Copyright) + L" " + std::wstring(AppInfo::RightsReserved), 13, false, color::kTextSub);
    y += 40;
    label(x, y, w, 26, TR(L"Website chính thức"), 17, true);
    y += 32;
    label(x, y, 260, 36, std::wstring(AppInfo::WebsiteDisplayName), 15, false, AppInfo::PrimaryColorHex);
    button(x + 270, y, 200, TR(L"Truy cập website"), [this] { OpenOfficialWebsite(hwnd_); }, false);
    y += 52;
    label(x, y, w, 200,
          TR(L"Bộ gõ Telex/VNI/Simple Telex/VIQR cho Windows (TSF), từ điển gõ tắt SQLite, thanh gợi ý tập gõ, hồ sơ theo ứng dụng, đọc từ sau Space và công cụ chụp màn hình.\n\n"
          L"Quyền riêng tư: lõi gõ hoạt động offline; không ghi lại phím đã gõ; chỉ gửi chữ đã chốt tới dịch vụ giọng nói khi bạn bật và cấu hình.\n\n"
          L"Thành phần bên thứ ba: SQLite 3.54.1 (public domain)."),
          14)
        .sub = L"wrap";
    yy = y + 210;
}

// =============================================================================================
void MainWindow::on_command(int id, int code, HWND) {
    std::string key;
    for (auto& [k, v] : native_ids_)
        if (v == id) key = k;
    if (key == "home_test" && code == EN_CHANGE) update_home_chips();
    else if (key == "macro_search" && code == EN_CHANGE) {
        macro_search_ = native_text("macro_search");
        fill_macro_list();
        InvalidateRect(hwnd_, nullptr, FALSE);
    } else if (key == "lesson_input" && code == EN_CHANGE) {
        lesson_changed();
    } else if (key == "lesson_list" && code == LBN_SELCHANGE) {
        const int sel = static_cast<int>(SendMessageW(natives_[key], LB_GETCURSEL, 0, 0));
        if (sel >= 0 && sel != lesson_) {
            lesson_ = sel;
            reset_lesson();
        }
    } else if (key.rfind("ts_", 0) == 0) {
        style_command(key, code);
    } else if (key.rfind("shot_", 0) == 0) {
        capture_command(key, code);
    }
}

void MainWindow::on_notify(NMHDR* nm) {
    std::string key;
    for (auto& [k, v] : native_ids_)
        if (v == static_cast<int>(nm->idFrom)) key = k;
    auto& c = controller();
    if (nm->code == NM_DBLCLK && key == "macro_list") {
        int i = ListView_GetNextItem(nm->hwndFrom, -1, LVNI_SELECTED);
        if (i >= 0 && static_cast<size_t>(i) < macro_rows_.size()) {
            MacroRow row = c.st.macros[static_cast<size_t>(macro_rows_[static_cast<size_t>(i)])];
            if (edit_macro_dialog(hwnd_, row)) c.publish();
        }
    } else if (nm->code == NM_DBLCLK && key == "profile_list") {
        int i = ListView_GetNextItem(nm->hwndFrom, -1, LVNI_SELECTED);
        if (i >= 0 && static_cast<size_t>(i) < c.st.profiles.size()) {
            ProfileRow row = c.st.profiles[static_cast<size_t>(i)];
            if (edit_profile_dialog(hwnd_, row)) c.publish();
        }
    }
}

}  // namespace bgtv::app