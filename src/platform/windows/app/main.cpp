// enkey.exe (Én Key - Bộ gõ tiếng Việt) — UI, tray and broker for the TSF text service. Runs asInvoker.
#include <windows.h>
#include "i18n.hpp"
#include <ole2.h>
#include <shellapi.h>

#include <string>

#include "../common/bgtv_win.h"
#include "controller.hpp"
#include "main_window.hpp"
#include "about_window.hpp"
#include "../common/app_info.hpp"
#include "screenshot/shot_module.hpp"

using namespace bgtv;
using namespace bgtv::app;

namespace {
UINT g_taskbar_created = 0;
void dbg(const char* s) {
    if (!GetEnvironmentVariableW(L"BGTV_DEBUG", nullptr, 0)) return;
    wchar_t p[MAX_PATH]; GetTempPathW(MAX_PATH, p); std::wstring f = std::wstring(p) + L"bgtv_debug.txt";
    HANDLE h = CreateFileW(f.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (h != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(h, s, (DWORD)strlen(s), &w, nullptr); WriteFile(h, "\r\n", 2, &w, nullptr); CloseHandle(h); }
}

LRESULT CALLBACK broker_proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    auto& c = controller();
    if (m == g_taskbar_created && g_taskbar_created) {
        c.tray_add();
        return 0;
    }
    switch (m) {
        case WM_COPYDATA:
            c.on_copydata(reinterpret_cast<const COPYDATASTRUCT*>(lp));
            return TRUE;
        case WM_APP_UI_TASK: {
            auto* fn = reinterpret_cast<std::function<void()>*>(lp);
            if (fn) {
                if (!c.exiting) (*fn)();
                delete fn;
            }
            return 0;
        }
        case WM_APP_ACTIVATE:
            main_window().show_page(kHome);
            return 0;
        case WM_APP_TRAY:
            if (LOWORD(lp) == WM_LBUTTONUP || LOWORD(lp) == WM_LBUTTONDBLCLK) main_window().show_page(kHome);
            else if (LOWORD(lp) == WM_RBUTTONUP || LOWORD(lp) == WM_CONTEXTMENU) c.tray_menu(main_window().hwnd());
            return 0;
        case WM_HOTKEY:
            if (wp == 1) main_window().open_profile_for_foreground(GetForegroundWindow());
            else if (wp == shot::kHotkeyCapture || wp == shot::kHotkeyQuick) shot::ScreenshotModule::get().on_hotkey(static_cast<int>(wp));
            return 0;
        case shot::WM_SHOT_OPEN:  // automation / second entry point
            shot::ScreenshotModule::get().open(wp == 1 ? shot::SessionMode::QuickSave : wp == 2 ? shot::SessionMode::ColorPick : shot::SessionMode::Normal);
            return 0;
        case shot::WM_SHOT_QUERY: {  // E2E status probe (read-only)
            auto& sm = shot::ScreenshotModule::get();
            auto* s = sm.session();
            switch (wp) {
                case 0: return s ? 1 : 0;
                case 1: return s ? MAKELONG(s->crop().width(), s->crop().height()) : 0;
                case 2: return s ? static_cast<LRESULT>(s->annotation_count()) : -1;
                case 3: return static_cast<LRESULT>(sm.pin_count());
                case 4: return s ? static_cast<LRESULT>(s->state()) : -1;
                case 5: sm.close_all_pins(); return 0;
                default: return 0;
            }
        }
        default: break;
    }
    return DefWindowProcW(h, m, wp, lp);
}
}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR cmd, int) {
    dbg("start");
    const bool background = cmd && wcsstr(cmd, L"--background") != nullptr;
    if (const wchar_t* rw = cmd ? wcsstr(cmd, L"--restart-wait=") : nullptr) {  // "Khởi động lại": wait for the old instance
        if (HANDLE old = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(_wtoi(rw + 15)))) {
            WaitForSingleObject(old, 15000);
            CloseHandle(old);
        }
    }
    HANDLE single = CreateMutexW(nullptr, TRUE, L"Local\\BoGoTiengViet.App.v1");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        // Second launch: bring the running instance's Home to front; never install a second broker.
        if (HWND other = FindWindowW(win::kBrokerWindowClass, nullptr)) PostMessageW(other, WM_APP_ACTIVATE, 0, 0);
        dbg("second instance");
        if (single) CloseHandle(single);
        return 0;
    }
    HANDLE broker_mutex = CreateMutexW(nullptr, FALSE, win::kBrokerMutex);
    OleInitialize(nullptr);
    g_taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = broker_proc;
    wc.hInstance = inst;
    wc.lpszClassName = win::kBrokerWindowClass;
    RegisterClassExW(&wc);
    HWND broker = CreateWindowExW(WS_EX_TOOLWINDOW, win::kBrokerWindowClass, L"BoGoTiengViet broker", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                                  inst, nullptr);
    ChangeWindowMessageFilterEx(broker, WM_COPYDATA, MSGFLT_ALLOW, nullptr);

    dbg("broker created");
    auto& c = controller();
    const bool db_ok = c.init(inst, broker);
    dbg(db_ok ? "init ok" : "init db error");
    i18n::set_lang(i18n::from_code(c.st.general.ui_language));  // before any window exists
    c.on_changed = [] { main_window().refresh(); };
    c.on_language_changed = [] { main_window().reset_natives(); };
    c.show_home = [] { main_window().show_page(kHome); };
    c.show_page = [](int p) { main_window().show_page(p); };
    c.show_settings = [](int section) { main_window().show_page(kSettings, section); };
    c.show_about = [inst] { show_about_window(inst, main_window().hwnd()); };
    shot::ScreenshotModule::get().init(inst, broker);
    shot::ScreenshotModule::get().on_changed = [] { main_window().refresh(); };
    const bool first_run = !c.st.general.first_run_done;
    if (!main_window().create(inst, !background || first_run || !db_ok)) {
        MessageBoxW(nullptr, TR(L"Không tạo được cửa sổ (Direct2D không khả dụng)."), AppInfo::c(AppInfo::ProductName), MB_ICONERROR);
        return 1;
    }
    if (first_run && db_ok) {
        auto g = c.st.general;
        g.first_run_done = true;
        // Installer task "start with Windows": applied here, as the original (non-admin) user.
        if (cmd && wcsstr(cmd, L"--set-startup")) g.start_with_windows = true;
        c.save_general(g);
    }
    // Upgrade from bogotiengviet.exe -> enkey.exe: keep "start with Windows" pointing at THIS executable.
    if (db_ok && c.st.general.start_with_windows) c.apply_startup(true);
    if (cmd && wcsstr(cmd, L"--add-keyboard")) {
        // Installer task: add to *this user's* input list (never made default). Runs as the original user.
        c.tsf.add_to_user_keyboards();
        c.refresh_tip_status();
        main_window().refresh();
    }
    if (!db_ok)
        MessageBoxW(main_window().hwnd(), (TR(L"Không mở được dữ liệu: ") + c.st.db_error + TR(L"\nBộ gõ vẫn chạy với cấu hình mặc định; dữ liệu cũ được giữ nguyên.")).c_str(),
                    AppInfo::c(AppInfo::ProductName), MB_ICONWARNING);

    dbg("window created");
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        HWND mw = main_window().hwnd();
        if (mw && IsDialogMessageW(mw, &msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    dbg("loop ended");
    if (!c.exiting) c.shutdown();
    DestroyWindow(broker);
    OleUninitialize();
    if (broker_mutex) CloseHandle(broker_mutex);
    if (single) CloseHandle(single);
    return 0;
}
