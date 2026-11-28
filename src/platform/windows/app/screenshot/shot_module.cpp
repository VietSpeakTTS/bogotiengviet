#include "shot_module.hpp"
#include "i18n.hpp"

#include <windowsx.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shellapi.h>

#include <algorithm>

#include "../controller.hpp"
#include "../dialogs.hpp"
#include "../resource.h"

namespace bgtv::shot {

// =============================================================================================
// pin window: immutable raster of the exported revision, always on top, no taskbar button,
// never takes focus; drag to move, wheel / corner to scale (aspect kept), context menu.
// =============================================================================================
class PinWindow {
public:
    explicit PinWindow(Raster r) : r_(std::move(r)) {}
    ~PinWindow() {
        if (hwnd_) {
            SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
            DestroyWindow(hwnd_);
        }
    }
    bool create(HINSTANCE inst, POINT pos) {
        static bool reg = false;
        if (!reg) {
            WNDCLASSEXW wc{sizeof wc};
            wc.style = CS_DBLCLKS;
            wc.lpfnWndProc = proc;
            wc.hInstance = inst;
            wc.hCursor = LoadCursorW(nullptr, IDC_SIZEALL);
            wc.lpszClassName = L"BoGoTiengViet.Shot.Pin.v1";
            reg = RegisterClassExW(&wc) != 0;
        }
        // Fit inside the work area of the monitor at pos (display scale only; raster unchanged).
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(MonitorFromPoint(pos, MONITOR_DEFAULTTONEAREST), &mi);
        const double mw = (mi.rcWork.right - mi.rcWork.left) * 0.9, mh = (mi.rcWork.bottom - mi.rcWork.top) * 0.9;
        scale_ = std::min({1.0, mw / r_.width, mh / r_.height});
        const int w = std::max(8, static_cast<int>(r_.width * scale_)), h = std::max(8, static_cast<int>(r_.height * scale_));
        pos.x = std::clamp<LONG>(pos.x, mi.rcWork.left, std::max<LONG>(mi.rcWork.left, mi.rcWork.right - w));
        pos.y = std::clamp<LONG>(pos.y, mi.rcWork.top, std::max<LONG>(mi.rcWork.top, mi.rcWork.bottom - h));
        hwnd_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"BoGoTiengViet.Shot.Pin.v1", TR(L"Ảnh ghim"), WS_POPUP, pos.x, pos.y, w,
                                h, nullptr, nullptr, inst, this);
        if (!hwnd_) return false;
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
        return true;
    }
    HWND hwnd() const { return hwnd_; }
    const Raster& raster() const { return r_; }

private:
    static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
        if (m == WM_NCCREATE) SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
        auto* p = reinterpret_cast<PinWindow*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        if (!p) return DefWindowProcW(h, m, wp, lp);
        switch (m) {
            case WM_PAINT: {
                PAINTSTRUCT ps;
                HDC dc = BeginPaint(h, &ps);
                RECT rc;
                GetClientRect(h, &rc);
                BITMAPINFO bi{};
                bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
                bi.bmiHeader.biWidth = p->r_.width;
                bi.bmiHeader.biHeight = -p->r_.height;
                bi.bmiHeader.biPlanes = 1;
                bi.bmiHeader.biBitCount = 32;
                bi.bmiHeader.biCompression = BI_RGB;
                SetStretchBltMode(dc, HALFTONE);
                SetBrushOrgEx(dc, 0, 0, nullptr);
                StretchDIBits(dc, 0, 0, rc.right, rc.bottom, 0, 0, p->r_.width, p->r_.height, p->r_.px.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
                HBRUSH b = CreateSolidBrush(RGB(0xC8, 0x10, 0x2E));
                FrameRect(dc, &rc, b);
                DeleteObject(b);
                EndPaint(h, &ps);
                return 0;
            }
            case WM_NCHITTEST: {
                POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                ScreenToClient(h, &pt);
                RECT rc;
                GetClientRect(h, &rc);
                if (pt.x >= rc.right - 14 && pt.y >= rc.bottom - 14) return HTBOTTOMRIGHT;
                return HTCAPTION;  // drag anywhere to move
            }
            case WM_SIZING: {  // keep the aspect ratio
                auto* r = reinterpret_cast<RECT*>(lp);
                const double ar = static_cast<double>(p->r_.width) / p->r_.height;
                const int w = std::max<LONG>(16, r->right - r->left);
                r->bottom = r->top + static_cast<LONG>(w / ar);
                p->scale_ = static_cast<double>(w) / p->r_.width;
                return TRUE;
            }
            case WM_SIZE: InvalidateRect(h, nullptr, FALSE); return 0;
            case WM_MOUSEWHEEL: {
                const double f = GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 1.1 : 1 / 1.1;
                p->scale_ = std::clamp(p->scale_ * f, 0.1, 8.0);
                SetWindowPos(h, nullptr, 0, 0, std::max(16, static_cast<int>(p->r_.width * p->scale_)),
                             std::max(16, static_cast<int>(p->r_.height * p->scale_)), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
                return 0;
            }
            case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
            case WM_NCLBUTTONDBLCLK: ScreenshotModule::get().pin_closed(p); return 0;
            case WM_NCRBUTTONUP:
            case WM_RBUTTONUP: p->menu(); return 0;
            case WM_KEYDOWN:
                if (wp == VK_ESCAPE) ScreenshotModule::get().pin_closed(p);
                return 0;
            default: break;
        }
        return DefWindowProcW(h, m, wp, lp);
    }
    void menu() {
        HMENU m = CreatePopupMenu();
        AppendMenuW(m, MF_STRING, 1, TR(L"Sao chép ảnh"));
        AppendMenuW(m, MF_STRING, 2, TR(L"Lưu thành…"));
        AppendMenuW(m, MF_STRING, 3, TR(L"Kích thước gốc (100%)"));
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(m, MF_STRING, 4, TR(L"Đóng ảnh ghim"));
        AppendMenuW(m, MF_STRING, 5, TR(L"Đóng tất cả ảnh ghim"));
        POINT pt;
        GetCursorPos(&pt);
        SetForegroundWindow(hwnd_);
        const int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0, hwnd_, nullptr);
        DestroyMenu(m);
        auto& mod = ScreenshotModule::get();
        if (cmd == 1) {
            ClipPayload pl;
            pl.dib = make_cf_dib24(r_);  // the pinned raster, never the scaled display
            pl.png = encode_png_bytes(r_);
            ClipboardService::get().submit(std::move(pl), nullptr, [](bool ok, const std::wstring& err) {
                if (!ok && !err.empty()) ScreenshotModule::get().notify(TR(L"Chụp màn hình"), err);
            });
        } else if (cmd == 2) {
            const auto& st = mod.settings();
            SYSTEMTIME t;
            GetLocalTime(&t);
            std::wstring path;
            ImageFormat fmt = st.export_format;
            if (choose_save_path(hwnd_, st.export_format, mod.save_dir(),
                                 expand_file_pattern(st.file_pattern, {t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond}), path, fmt)) {
                const SaveOutcome o = save_atomic(r_, path, fmt, st.jpeg_quality, nullptr);
                mod.notify(o.ok ? TR(L"Đã lưu ảnh ghim") : TR(L"Lưu ảnh ghim thất bại"), o.ok ? path : o.error);
            }
        } else if (cmd == 3) {
            scale_ = 1.0;
            SetWindowPos(hwnd_, nullptr, 0, 0, r_.width, r_.height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        } else if (cmd == 4) {
            mod.pin_closed(this);  // destroys this
        } else if (cmd == 5) {
            mod.close_all_pins();
        }
    }
    Raster r_;
    HWND hwnd_ = nullptr;
    double scale_ = 1.0;
};

// =============================================================================================
ScreenshotModule& ScreenshotModule::get() {
    static ScreenshotModule m;
    return m;
}

void ScreenshotModule::init(HINSTANCE inst, HWND broker) {
    inst_ = inst;
    broker_ = broker;
    std::map<std::string, std::string> kv;
    std::vector<app::PaletteColor> pal;
    app::controller().db.run_sync([&](app::Database& d) {
        if (!d.is_open()) return;
        kv = d.load_prefixed_settings("screenshot.");
        pal = d.list_palette();
    });
    settings_ = settings_from_kv(kv);
    palette_ = std::move(pal);
    ClipboardService::get().init(inst);
    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = msg_proc;
    wc.hInstance = inst;
    wc.lpszClassName = L"BoGoTiengViet.Shot.Module.v1";
    RegisterClassExW(&wc);
    msg_ = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, inst, nullptr);
    register_hotkeys();
}

void ScreenshotModule::shutdown() {
    if (session_) session_->cancel();
    graveyard_.clear();
    session_.reset();
    pins_.clear();
    if (broker_) {
        UnregisterHotKey(broker_, kHotkeyCapture);
        UnregisterHotKey(broker_, kHotkeyQuick);
    }
    ClipboardService::get().shutdown();
    if (msg_) DestroyWindow(msg_);
    msg_ = nullptr;
}

LRESULT CALLBACK ScreenshotModule::msg_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    auto& mod = get();
    if (m == WM_SHOT_SAVE_DONE) {
        std::unique_ptr<SaveDone> d(reinterpret_cast<SaveDone*>(lp));
        // Callbacks of a destroyed session are dropped (the job itself honoured the commit gate).
        if (mod.session_ && !mod.session_->closed() && mod.session_->id() == d->session) mod.session_->on_save_done(d->job, d->outcome, d->path);
        return 0;
    }
    if (m == WM_TIMER && (wp == 7 || wp == 8 || wp == 9)) {
        KillTimer(h, wp);
        mod.open(wp == 8 ? SessionMode::QuickSave : wp == 9 ? SessionMode::ColorPick : SessionMode::Normal);
        return 0;
    }
    if (m == WM_APP + 43) {
        mod.graveyard_.clear();
        return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

void ScreenshotModule::open(SessionMode mode) {
    if (session_active()) {  // only one session: bring the current one back
        session_->bring_to_front();
        return;
    }
    graveyard_.clear();
    session_ = std::make_unique<CaptureSession>(mode, ++next_session_);
    std::wstring err;
    const std::vector<HWND> hide = settings_.exclude_own_pins ? pin_windows() : std::vector<HWND>{};
    if (!session_->start(inst_, hide, &err)) {
        session_.reset();
        notify(TR(L"Chụp màn hình"), err.empty() ? TR(L"Không chụp được màn hình.") : err);
    }
}

void ScreenshotModule::open_after(SessionMode mode, UINT ms) {
    if (msg_) SetTimer(msg_, mode == SessionMode::QuickSave ? 8 : mode == SessionMode::ColorPick ? 9 : 7, ms, nullptr);
}

void ScreenshotModule::session_closed(CaptureSession* s) {
    if (session_.get() == s) {
        graveyard_.push_back(std::move(session_));  // destroyed after the current message returns
        if (msg_) PostMessageW(msg_, WM_APP + 43, 0, 0);
    }
}

void ScreenshotModule::on_hotkey(int id) {
    if (id == kHotkeyCapture) open(SessionMode::Normal);
    else if (id == kHotkeyQuick) open(SessionMode::QuickSave);
}

bool ScreenshotModule::snipping_uses_printscreen() {
    DWORD v = 0, n = sizeof v;
    return RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Keyboard", L"PrintScreenKeyForSnippingEnabled", RRF_RT_REG_DWORD, nullptr, &v, &n) ==
               ERROR_SUCCESS &&
           v != 0;
}

void ScreenshotModule::register_hotkeys() {
    if (!broker_) return;
    UnregisterHotKey(broker_, kHotkeyCapture);
    UnregisterHotKey(broker_, kHotkeyQuick);
    auto reg = [&](int id, bool enabled, const Chord& c, HotkeyStatus& out, const Chord* other) {
        out = {};
        out.enabled = enabled;
        if (!enabled) {
            out.message = TR(L"Đang tắt");
            return;
        }
        if (c.empty()) {
            out.message = TR(L"Chưa chọn phím");
            return;
        }
        if (c == Chord{'U', Chord::kCtrl | Chord::kAlt}) {
            out.message = TR(L"Trùng Ctrl+Alt+U (hồ sơ ứng dụng). Hãy chọn phím khác.");
            return;
        }
        if (other && *other == c) {
            out.message = TR(L"Trùng với phím chụp còn lại. Hãy chọn phím khác.");
            return;
        }
        if (RegisterHotKey(broker_, id, c.mods | MOD_NOREPEAT, c.vk)) {  // never a hook: no forced takeover
            out.registered = true;
            out.message = TR(L"Đã đăng ký ") + format_chord(c);
        } else {
            const DWORD e = GetLastError();
            out.message = e == ERROR_HOTKEY_ALREADY_REGISTERED ? format_chord(c) + TR(L" đang được ứng dụng khác dùng. Hãy chọn phím khác.")
                                                               : TR(L"Không đăng ký được ") + format_chord(c) + TR(L" (mã ") + std::to_wstring(e) + L").";
        }
    };
    reg(kHotkeyCapture, settings_.capture_hotkey_enabled, settings_.capture_chord, capture_status_, nullptr);
    reg(kHotkeyQuick, settings_.quick_hotkey_enabled, settings_.quick_chord, quick_status_,
        settings_.capture_hotkey_enabled ? &settings_.capture_chord : nullptr);
}

void ScreenshotModule::set_settings(const ScreenshotSettings& in) {
    const ScreenshotSettings s = clamp_settings(in);
    const auto before = settings_to_kv(settings_), after = settings_to_kv(s);
    const bool hotkeys = s.capture_hotkey_enabled != settings_.capture_hotkey_enabled || !(s.capture_chord == settings_.capture_chord) ||
                         s.quick_hotkey_enabled != settings_.quick_hotkey_enabled || !(s.quick_chord == settings_.quick_chord);
    settings_ = s;
    if (before != after) {
        std::map<std::string, std::string> changed;
        for (const auto& [k, v] : after)
            if (auto it = before.find(k); it == before.end() || it->second != v) changed[k] = v;
        app::controller().db.post([changed](app::Database& d) {  // single writer; only changed keys
            if (d.is_open()) d.save_settings_if_changed(changed);
        });
    }
    if (hotkeys) register_hotkeys();
    if (on_changed) on_changed();
}

std::wstring ScreenshotModule::save_dir() const {
    if (!settings_.save_dir.empty()) return settings_.save_dir;
    PWSTR p = nullptr;
    std::wstring d;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Screenshots, KF_FLAG_CREATE, nullptr, &p)) && p) d = p;
    CoTaskMemFree(p);
    if (d.empty()) {
        p = nullptr;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Pictures, 0, nullptr, &p)) && p) d = std::wstring(p) + L"\\Screenshots";
        CoTaskMemFree(p);
    }
    return d;
}

std::wstring ScreenshotModule::next_quick_path(ImageFormat f) const {
    const std::wstring dir = save_dir();
    if (dir.empty()) return {};
    SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    if (GetFileAttributesW(dir.c_str()) == INVALID_FILE_ATTRIBUTES) return {};
    SYSTEMTIME t;
    GetLocalTime(&t);
    const std::wstring base = dir + L"\\" + expand_file_pattern(settings_.file_pattern, {t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond});
    std::wstring p = base + image_format_ext(f);
    for (int i = 2; GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES && i < 1000; ++i) p = base + L"_" + std::to_wstring(i) + image_format_ext(f);
    return p;
}

void ScreenshotModule::notify(const std::wstring& title, const std::wstring& text) { app::controller().notify(title, text); }

// ---- palette ------------------------------------------------------------------------------------
void ScreenshotModule::reload_palette() {
    app::controller().db.post([](app::Database& d) {
        if (!d.is_open()) return;
        auto list = d.list_palette();
        app::controller().db.ui([list] {
            auto& m = get();
            m.palette_ = list;
            if (auto* s = m.session()) {
                if (s->hwnd()) InvalidateRect(s->hwnd(), nullptr, FALSE);
            }
        });
    });
}
void ScreenshotModule::palette_add(std::uint32_t rgb) {
    if (std::any_of(palette_.begin(), palette_.end(), [&](const app::PaletteColor& c) { return c.rgb == (rgb & 0xFFFFFF); })) return;  // no duplicate
    palette_.push_back({0, L"", rgb & 0xFFFFFF, static_cast<int>(palette_.size())});  // optimistic, replaced on reload
    app::controller().db.post([rgb](app::Database& d) {
        if (d.is_open()) d.add_palette_color(rgb, L"", nullptr);
    });
    reload_palette();
}
void ScreenshotModule::palette_rename(std::int64_t id, const std::wstring& name) {
    app::controller().db.post([id, name](app::Database& d) {
        if (d.is_open()) d.rename_palette_color(id, name);
    });
    reload_palette();
}
void ScreenshotModule::palette_delete(std::int64_t id) {
    palette_.erase(std::remove_if(palette_.begin(), palette_.end(), [&](const app::PaletteColor& c) { return c.id == id; }), palette_.end());
    app::controller().db.post([id](app::Database& d) {
        if (d.is_open()) d.delete_palette_color(id);
    });
    reload_palette();
}
void ScreenshotModule::palette_move(std::int64_t id, int delta) {
    auto it = std::find_if(palette_.begin(), palette_.end(), [&](const app::PaletteColor& c) { return c.id == id; });
    if (it == palette_.end()) return;
    const auto i = static_cast<long long>(it - palette_.begin()), j = i + delta;
    if (j < 0 || j >= static_cast<long long>(palette_.size())) return;
    std::swap(palette_[static_cast<size_t>(i)], palette_[static_cast<size_t>(j)]);
    std::vector<std::int64_t> ids;
    for (auto& c : palette_) ids.push_back(c.id);
    app::controller().db.post([ids](app::Database& d) {
        if (d.is_open()) d.reorder_palette(ids);
    });
    reload_palette();
}

// ---- pins -----------------------------------------------------------------------------------------
bool ScreenshotModule::create_pin(Raster r, POINT pos, std::wstring* error) {
    constexpr size_t kMaxPins = 32;
    constexpr size_t kMaxPinBytes = size_t(512) << 20;
    size_t total = r.px.size();
    for (auto& p : pins_) total += p->raster().px.size();
    if (pins_.size() >= kMaxPins) {
        if (error) *error = TR(L"Đã có 32 ảnh ghim. Hãy đóng bớt ảnh ghim cũ.");
        return false;
    }
    if (total > kMaxPinBytes) {
        if (error) *error = TR(L"Ảnh ghim chiếm quá nhiều bộ nhớ. Hãy đóng bớt ảnh ghim cũ.");
        return false;
    }
    auto pin = std::make_unique<PinWindow>(std::move(r));
    if (!pin->create(inst_, pos)) {
        if (error) *error = TR(L"Không tạo được cửa sổ ảnh ghim.");
        return false;
    }
    pins_.push_back(std::move(pin));
    if (on_changed) on_changed();
    return true;
}
void ScreenshotModule::pin_closed(PinWindow* p) {
    auto it = std::find_if(pins_.begin(), pins_.end(), [&](const std::unique_ptr<PinWindow>& x) { return x.get() == p; });
    if (it == pins_.end()) return;
    std::unique_ptr<PinWindow> dead = std::move(*it);  // raster + window released here
    pins_.erase(it);
    if (on_changed) on_changed();
}
void ScreenshotModule::close_all_pins() {
    pins_.clear();
    if (on_changed) on_changed();
}
std::vector<HWND> ScreenshotModule::pin_windows() const {
    std::vector<HWND> v;
    for (auto& p : pins_)
        if (p->hwnd()) v.push_back(p->hwnd());
    return v;
}

// =============================================================================================
// dialogs
// =============================================================================================
namespace {
struct PromptCtx {
    std::wstring title, label, value;
};
INT_PTR CALLBACK prompt_proc(HWND d, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_INITDIALOG) {
        app::translate_dialog(d);
        auto* c = reinterpret_cast<PromptCtx*>(lp);
        SetWindowLongPtrW(d, DWLP_USER, lp);
        SetWindowTextW(d, c->title.c_str());
        SetDlgItemTextW(d, IDC_SHOT_LABEL, c->label.c_str());
        SetDlgItemTextW(d, IDC_SHOT_NAME, c->value.c_str());
        SendDlgItemMessageW(d, IDC_SHOT_NAME, EM_SETLIMITTEXT, 80, 0);
        SetWindowPos(d, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
        return TRUE;
    }
    if (m == WM_COMMAND && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL)) {
        if (LOWORD(wp) == IDOK) {
            auto* c = reinterpret_cast<PromptCtx*>(GetWindowLongPtrW(d, DWLP_USER));
            wchar_t b[128] = {};
            GetDlgItemTextW(d, IDC_SHOT_NAME, b, 128);
            c->value = b;
        }
        EndDialog(d, LOWORD(wp));
        return TRUE;
    }
    return FALSE;
}
}  // namespace

bool prompt_text(HWND owner, const std::wstring& title, const std::wstring& label, std::wstring& value) {
    PromptCtx c{title, label, value};
    if (DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_SHOT_NAME), owner, prompt_proc, reinterpret_cast<LPARAM>(&c)) != IDOK) return false;
    value = c.value;
    return true;
}

bool choose_save_path(HWND owner, ImageFormat def, const std::wstring& dir, const std::wstring& name, std::wstring& path, ImageFormat& fmt) {
    IFileSaveDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileSaveDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return false;
    const COMDLG_FILTERSPEC types[] = {{TR(L"Ảnh PNG (*.png)"), L"*.png"}, {TR(L"Ảnh JPEG (*.jpg; *.jpeg)"), L"*.jpg;*.jpeg"}, {TR(L"Ảnh BMP (*.bmp)"), L"*.bmp"}};
    dlg->SetFileTypes(3, types);
    const UINT idx = def == ImageFormat::Jpeg ? 2 : def == ImageFormat::Bmp ? 3 : 1;
    dlg->SetFileTypeIndex(idx);
    dlg->SetDefaultExtension(def == ImageFormat::Jpeg ? L"jpg" : def == ImageFormat::Bmp ? L"bmp" : L"png");
    dlg->SetFileName(name.c_str());
    dlg->SetTitle(TR(L"Lưu ảnh chụp màn hình"));
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_OVERWRITEPROMPT | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_NOREADONLYRETURN);
    if (!dir.empty()) {
        SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
        IShellItem* folder = nullptr;
        if (SUCCEEDED(SHCreateItemFromParsingName(dir.c_str(), nullptr, IID_PPV_ARGS(&folder)))) {
            dlg->SetFolder(folder);
            folder->Release();
        }
    }
    bool ok = false;
    if (SUCCEEDED(dlg->Show(owner))) {
        IShellItem* item = nullptr;
        if (SUCCEEDED(dlg->GetResult(&item))) {
            PWSTR p = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &p)) && p) {
                path = p;
                CoTaskMemFree(p);
                UINT sel = idx;
                dlg->GetFileTypeIndex(&sel);
                fmt = sel == 2 ? ImageFormat::Jpeg : sel == 3 ? ImageFormat::Bmp : ImageFormat::Png;
                // The extension decides the content so that name and bytes always agree.
                const size_t dot = path.find_last_of(L'.');
                std::wstring ext = dot == std::wstring::npos ? L"" : path.substr(dot);
                for (auto& ch : ext) ch = static_cast<wchar_t>(towlower(ch));
                if (ext == L".png") fmt = ImageFormat::Png;
                else if (ext == L".jpg" || ext == L".jpeg") fmt = ImageFormat::Jpeg;
                else if (ext == L".bmp") fmt = ImageFormat::Bmp;
                else path += image_format_ext(fmt);
                ok = true;
            }
            item->Release();
        }
    }
    dlg->Release();
    return ok;
}

}  // namespace bgtv::shot
