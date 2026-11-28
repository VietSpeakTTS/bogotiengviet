// Tab "Chụp ảnh": entry point and configuration of the Screenshot module (hotkeys, in-session keys,
// save folder / format / file-name pattern, inspector & pin options). The capture UI itself is the
// overlay in screenshot/.
#include <windows.h>
#include "i18n.hpp"
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <cwchar>

#include "controller.hpp"
#include "main_window.hpp"
#include "screenshot/shot_module.hpp"

namespace bgtv::app {
using namespace bgtv::ui;
using shot::Chord;
using shot::ScreenshotModule;
using shot::ScreenshotSettings;

namespace {
struct KeyField {
    const char* key;
    const wchar_t* label;
    Chord ScreenshotSettings::*member;
    std::initializer_list<const wchar_t*> presets;
};
const KeyField kGlobal[] = {
    {"shot_cap", TR(L"Chụp màn hình"), &ScreenshotSettings::capture_chord, {L"PrintScreen", L"Ctrl+PrintScreen", L"Ctrl+Alt+S", L"Ctrl+Shift+S", L"Ctrl+Alt+A"}},
    {"shot_quick", TR(L"Lưu nhanh"), &ScreenshotSettings::quick_chord, {L"Shift+PrintScreen", L"Alt+PrintScreen", L"Ctrl+Alt+Q", L"Ctrl+Shift+Q"}},
};
const KeyField kLocal[] = {
    {"shot_k_copy", TR(L"Sao chép ảnh"), &ScreenshotSettings::key_copy, {L"Ctrl+C", L"Ctrl+Shift+C"}},
    {"shot_k_save", TR(L"Lưu thành…"), &ScreenshotSettings::key_save, {L"Ctrl+S", L"Ctrl+Shift+S"}},
    {"shot_k_pin", L"Ghim", &ScreenshotSettings::key_pin, {L"F3", L"Ctrl+P", L"F4"}},
    {"shot_k_cancel", TR(L"Thoát"), &ScreenshotSettings::key_cancel, {L"Esc", L"Ctrl+W", L"Ctrl+Q"}},
};

bool pick_folder(HWND owner, std::wstring& path) {
    IFileOpenDialog* d = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return false;
    DWORD o = 0;
    d->GetOptions(&o);
    d->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    d->SetTitle(TR(L"Chọn thư mục lưu ảnh chụp"));
    bool ok = false;
    if (SUCCEEDED(d->Show(owner))) {
        IShellItem* it = nullptr;
        if (SUCCEEDED(d->GetResult(&it))) {
            PWSTR p = nullptr;
            if (SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &p)) && p) {
                path = p;
                CoTaskMemFree(p);
                ok = true;
            }
            it->Release();
        }
    }
    d->Release();
    return ok;
}
}  // namespace

void MainWindow::capture_command(const std::string& key, int code) {
    auto& mod = ScreenshotModule::get();
    ScreenshotSettings s = mod.settings();
    auto apply_chord = [&](const KeyField& f) {
        HWND cb = natives_[f.key];
        std::wstring t;
        if (code == CBN_SELCHANGE) {
            const int sel = static_cast<int>(SendMessageW(cb, CB_GETCURSEL, 0, 0));
            if (sel < 0) return;
            wchar_t b[64] = {};
            SendMessageW(cb, CB_GETLBTEXT, sel, reinterpret_cast<LPARAM>(b));
            t = b;
        } else {
            t = native_text(f.key);
        }
        const auto c = shot::parse_chord(t);
        if (!c) {
            message(TR(L"Không hiểu tổ hợp phím \"") + t + TR(L"\". Ví dụ hợp lệ: PrintScreen, Shift+PrintScreen, Ctrl+Alt+S, F3."), MB_ICONWARNING);
            SetWindowTextW(cb, shot::format_chord(s.*f.member).c_str());
            return;
        }
        if (*c == s.*f.member) return;
        s.*f.member = *c;
        mod.set_settings(s);
    };
    if (code == CBN_SELCHANGE || code == CBN_KILLFOCUS) {
        for (const auto& f : kGlobal)
            if (key == f.key) apply_chord(f);
        for (const auto& f : kLocal)
            if (key == f.key) apply_chord(f);
    }
    if (key == "shot_pattern" && code == EN_KILLFOCUS) {
        const std::wstring p = native_text("shot_pattern");
        if (!p.empty() && p != s.file_pattern) {
            s.file_pattern = p;
            mod.set_settings(s);
        }
    }
}

void MainWindow::capture_hscroll(HWND ctl) {
    auto it = natives_.find("shot_jpeg");
    if (it == natives_.end() || it->second != ctl) return;
    ScreenshotSettings s = ScreenshotModule::get().settings();
    const int v = static_cast<int>(SendMessageW(ctl, TBM_GETPOS, 0, 0));
    if (static_cast<int>(s.jpeg_quality * 100 + 0.5) == v) return;
    s.jpeg_quality = v / 100.0;
    ScreenshotModule::get().set_settings(s);
}

void MainWindow::settings_capture(float x, float y, float w, float& yy) {
    auto& mod = ScreenshotModule::get();
    const ScreenshotSettings s = mod.settings();
    const float lx = x + 170;  // control column
    label(x, y, w - 180, 30, TR(L"Chụp màn hình"), 20, true);
    button(x + w - 170, y - 2, 170, TR(L"Chụp ngay"), [] { ScreenshotModule::get().open_after(shot::SessionMode::Normal, 250); });
    y += 40;
    label(x, y, w, 22, TR(L"Bấm tab \"Chụp ảnh\" ở trên, phím tắt dưới đây hoặc menu khay hệ thống để chụp."), 13, false, color::kTextSub);
    y += 32;
    if ((s.capture_hotkey_enabled && s.capture_chord.vk == 0x2C || s.quick_hotkey_enabled && s.quick_chord.vk == 0x2C) &&
        ScreenshotModule::snipping_uses_printscreen()) {
        add(Kind::Banner, x, y, w, 44, TR(L"⚠ Windows đang dùng phím PrintScreen để mở Snipping Tool, nên bộ gõ có thể không nhận được phím này."));
        y += 50;
        button(x, y, 240, TR(L"Mở cài đặt bàn phím Windows"),
               [] { ShellExecuteW(nullptr, L"open", L"ms-settings:easeofaccess-keyboard", nullptr, nullptr, SW_SHOWNORMAL); }, false);
        y += 48;
    }

    label(x, y, w, 30, TR(L"Phím tắt toàn hệ thống"), 17, true);
    y += 38;
    for (int i = 0; i < 2; ++i) {
        const auto& f = kGlobal[i];
        const bool on = i == 0 ? s.capture_hotkey_enabled : s.quick_hotkey_enabled;
        check(x, y, 165, f.label, on, [i] {
            auto t = ScreenshotModule::get().settings();
            (i == 0 ? t.capture_hotkey_enabled : t.quick_hotkey_enabled) ^= true;
            ScreenshotModule::get().set_settings(t);
        });
        HWND cb = native(f.key, WC_COMBOBOX, WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWN | WS_VSCROLL, lx, y, 190, 220);
        if (SendMessageW(cb, CB_GETCOUNT, 0, 0) == 0)
            for (const wchar_t* p : f.presets) SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(p));
        const std::wstring cur = shot::format_chord(s.*f.member);
        if (GetFocus() != cb && GetFocus() != GetWindow(cb, GW_CHILD) && native_text(f.key) != cur) SetWindowTextW(cb, cur.c_str());
        EnableWindow(cb, on);
        const auto& stt = i == 0 ? mod.capture_status() : mod.quick_status();
        label(lx + 204, y, w - 374, 30, stt.message, 13, false, stt.enabled && !stt.registered ? 0xB00020 : color::kTextSub);
        y += 42;
    }
    label(x, y, w, 22, TR(L"Lưu nhanh: chọn vùng xong là ảnh được lưu ngay vào thư mục bên dưới."), 12, false, color::kTextSub);
    y += 34;

    label(x, y, w, 30, TR(L"Phím trong lúc chụp"), 17, true);
    y += 36;
    label(x, y, w, 22, TR(L"Chỉ có tác dụng khi cửa sổ chụp đang mở; không chiếm phím của ứng dụng khác."), 12, false, color::kTextSub);
    y += 30;
    const float colw = w / 2;
    for (int i = 0; i < 4; ++i) {
        const auto& f = kLocal[i];
        const float cx = x + (i % 2) * colw, cy = y + (i / 2) * 42;
        label(cx, cy, 120, 30, f.label, 14);
        HWND cb = native(f.key, WC_COMBOBOX, WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWN | WS_VSCROLL, cx + 124, cy, std::min(180.f, colw - 140), 200);
        if (SendMessageW(cb, CB_GETCOUNT, 0, 0) == 0)
            for (const wchar_t* p : f.presets) SendMessageW(cb, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(p));
        const std::wstring cur = shot::format_chord(s.*f.member);
        if (GetFocus() != cb && GetFocus() != GetWindow(cb, GW_CHILD) && native_text(f.key) != cur) SetWindowTextW(cb, cur.c_str());
    }
    y += 94;

    label(x, y, w, 30, TR(L"Lưu ảnh"), 17, true);
    y += 38;
    label(x, y, 160, 30, TR(L"Thư mục"), 14);
    HWND dir = native("shot_dir", L"EDIT", WS_VISIBLE | ES_AUTOHSCROLL | ES_READONLY, lx, y + 1, std::max(120.f, w - 170 - 216), 28, WS_EX_CLIENTEDGE);
    const std::wstring d = mod.save_dir();
    if (native_text("shot_dir") != d) SetWindowTextW(dir, d.c_str());
    button(x + w - 206, y - 3, 100, TR(L"Chọn…"), [this] {
        std::wstring p;
        if (pick_folder(hwnd_, p)) {
            auto t = ScreenshotModule::get().settings();
            t.save_dir = p;
            ScreenshotModule::get().set_settings(t);
        }
    }, false);
    button(x + w - 96, y - 3, 96, TR(L"Mở"), [] {
        const std::wstring p = ScreenshotModule::get().save_dir();
        SHCreateDirectoryExW(nullptr, p.c_str(), nullptr);
        ShellExecuteW(nullptr, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }, false);
    y += 44;
    label(x, y, 160, 30, TR(L"Định dạng"), 14);
    const wchar_t* fmts[] = {L"PNG", L"JPEG", L"BMP"};
    for (int i = 0; i < 3; ++i) {
        Widget& seg = add(Kind::Segment, lx + i * 100.f, y - 2, 92, 34, fmts[i]);
        seg.size = 14;
        seg.checked = static_cast<int>(s.export_format) == i;
        seg.on_click = [i] {
            auto t = ScreenshotModule::get().settings();
            t.export_format = static_cast<shot::ImageFormat>(i);
            ScreenshotModule::get().set_settings(t);
        };
    }
    y += 44;
    label(x, y, 160, 30, TR(L"Chất lượng JPEG"), 14);
    HWND tb = native("shot_jpeg", TRACKBAR_CLASSW, WS_VISIBLE | WS_TABSTOP | TBS_HORZ | TBS_NOTICKS, lx, y, std::max(120.f, std::min(320.f, w - 170 - 70)), 30);
    SendMessageW(tb, TBM_SETRANGE, FALSE, MAKELPARAM(0, 100));
    const int q = static_cast<int>(s.jpeg_quality * 100 + 0.5);
    if (SendMessageW(tb, TBM_GETPOS, 0, 0) != q) SendMessageW(tb, TBM_SETPOS, TRUE, q);
    EnableWindow(tb, s.export_format == shot::ImageFormat::Jpeg);
    label(lx + std::max(120.f, std::min(320.f, w - 170 - 70)) + 8, y, 60, 30, std::to_wstring(q) + L"%", 14, true);
    y += 44;
    label(x, y, 160, 30, TR(L"Mẫu tên file"), 14);
    HWND pat = native("shot_pattern", L"EDIT", WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, lx, y + 1, std::min(340.f, w - 170), 28, WS_EX_CLIENTEDGE);
    if (GetFocus() != pat && native_text("shot_pattern") != s.file_pattern) SetWindowTextW(pat, s.file_pattern.c_str());
    y += 36;
    SYSTEMTIME t;
    GetLocalTime(&t);
    const std::wstring ex = shot::expand_file_pattern(s.file_pattern, {t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond}) +
                            shot::image_format_ext(s.export_format);
    label(lx, y, w - 170, 22, TR(L"Ví dụ: ") + ex, 13, false, color::kTextSub);
    y += 24;
    label(lx, y, w - 170, 22, TR(L"{yyyy} {MM} {dd} {HH} {mm} {ss} = ngày giờ; trùng tên sẽ thêm _2, _3…"), 12, false, color::kTextSub);
    y += 36;

    label(x, y, w, 30, TR(L"Tùy chọn"), 17, true);
    y += 38;
    check(x, y, w, TR(L"Hiện bảng \"Pixel & màu\" (kính lúp, tọa độ, mã màu) khi chụp"), s.inspector_visible, [] {
        auto t = ScreenshotModule::get().settings();
        t.inspector_visible = !t.inspector_visible;
        ScreenshotModule::get().set_settings(t);
    });
    y += 36;
    check(x, y, w, TR(L"Ẩn ảnh ghim của công cụ khi chụp ảnh mới"), s.exclude_own_pins, [] {
        auto t = ScreenshotModule::get().settings();
        t.exclude_own_pins = !t.exclude_own_pins;
        ScreenshotModule::get().set_settings(t);
    });
    y += 42;
    label(x, y, 260, 30, TR(L"Ảnh ghim đang mở: ") + std::to_wstring(mod.pin_count()), 14);
    button(x + 270, y - 3, 200, TR(L"Đóng tất cả ảnh ghim"), [] { ScreenshotModule::get().close_all_pins(); }, false, mod.pin_count() > 0);
    yy = y + 50;
}

}  // namespace bgtv::app