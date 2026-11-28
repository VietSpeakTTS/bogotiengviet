// Screenshot module end-to-end test against the REAL running bogotiengviet.exe (installed or dev):
// opens sessions through the broker, drives the overlay with SendInput (mouse drags, keys), types
// Telex into the annotation editor through the real TIP, reads the real clipboard, checks pins,
// quick save files, leaks over 20 sessions, idle CPU, and the PrintScreen global hotkey.
// Usage: bgtv_shot_e2e.exe [--evidence <dir>]   (requires the app to be running)
#include <windows.h>
#include <msctf.h>
#include <psapi.h>
#include <shlobj.h>

#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "../../src/platform/windows/common/bgtv_win.h"

using namespace bgtv::win;

static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* what) {
    ok ? ++g_pass : ++g_fail;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
}
static HWND g_broker = nullptr;
constexpr UINT WM_SHOT_OPEN = WM_APP + 41, WM_SHOT_QUERY = WM_APP + 42;
constexpr wchar_t kOverlay[] = L"BoGoTiengViet.Shot.Overlay.v1";

static LRESULT query(int what) { return SendMessageW(g_broker, WM_SHOT_QUERY, what, 0); }
static HWND overlay() {
    HWND h = FindWindowW(kOverlay, nullptr);
    return h && IsWindowVisible(h) ? h : nullptr;
}
static bool wait_for(bool want_open, DWORD ms = 3000) {
    const ULONGLONG end = GetTickCount64() + ms;
    while (GetTickCount64() < end) {
        if ((overlay() != nullptr) == want_open && (query(0) != 0) == want_open) return true;
        Sleep(30);
    }
    return false;
}
static void force_fg(HWND h) {
    for (int i = 0; i < 10 && GetForegroundWindow() != h; ++i) {
        DWORD fg = GetWindowThreadProcessId(GetForegroundWindow(), nullptr), me = GetCurrentThreadId();
        AttachThreadInput(me, fg, TRUE);
        SetForegroundWindow(h);
        AttachThreadInput(me, fg, FALSE);
        Sleep(60);
    }
}
static void key(WORD vk, bool ctrl = false, bool shift = false) {
    std::vector<INPUT> in;
    auto push = [&](WORD v, bool up) {
        INPUT i{};
        i.type = INPUT_KEYBOARD;
        i.ki.wVk = v;
        i.ki.wScan = static_cast<WORD>(MapVirtualKeyW(v, MAPVK_VK_TO_VSC));
        i.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
        if (v == VK_SNAPSHOT || v == VK_DELETE || v == VK_LEFT || v == VK_RIGHT) i.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
        in.push_back(i);
    };
    if (ctrl) push(VK_CONTROL, false);
    if (shift) push(VK_SHIFT, false);
    push(vk, false);
    push(vk, true);
    if (shift) push(VK_SHIFT, true);
    if (ctrl) push(VK_CONTROL, true);
    SendInput(static_cast<UINT>(in.size()), in.data(), sizeof(INPUT));
    Sleep(60);
}
static void type(const char* s) {
    for (const char* p = s; *p; ++p) {
        const char c = *p;
        if (c == ' ') key(VK_SPACE);
        else if (c >= 'a' && c <= 'z') key(static_cast<WORD>('A' + (c - 'a')));
        else if (c >= 'A' && c <= 'Z') key(static_cast<WORD>(c), false, true);
        else if (c == ',') key(VK_OEM_COMMA);
    }
    Sleep(200);
}
static void mouse(DWORD flags) {
    INPUT i{};
    i.type = INPUT_MOUSE;
    i.mi.dwFlags = flags;
    SendInput(1, &i, sizeof i);
}
static void drag(int x0, int y0, int x1, int y1) {
    SetCursorPos(x0, y0);
    Sleep(40);
    mouse(MOUSEEVENTF_LEFTDOWN);
    Sleep(40);
    for (int k = 1; k <= 10; ++k) {
        SetCursorPos(x0 + (x1 - x0) * k / 10, y0 + (y1 - y0) * k / 10);
        Sleep(15);
    }
    Sleep(40);
    mouse(MOUSEEVENTF_LEFTUP);
    Sleep(150);
}
static void click(int x, int y) {
    SetCursorPos(x, y);
    Sleep(40);
    mouse(MOUSEEVENTF_LEFTDOWN);
    mouse(MOUSEEVENTF_LEFTUP);
    Sleep(200);
}
static bool clipboard_dib(int& w, int& h) {
    w = h = 0;
    for (int i = 0; i < 10 && !OpenClipboard(nullptr); ++i) Sleep(20);
    HANDLE d = GetClipboardData(CF_DIB);
    bool ok = false;
    if (d) {
        if (auto* bi = static_cast<const BITMAPINFOHEADER*>(GlobalLock(d))) {
            w = bi->biWidth;
            h = bi->biHeight < 0 ? -bi->biHeight : bi->biHeight;
            ok = bi->biBitCount == 24;
            GlobalUnlock(d);
        }
    }
    CloseClipboard();
    return ok;
}
static std::wstring clipboard_text() {
    std::wstring t;
    for (int i = 0; i < 10 && !OpenClipboard(nullptr); ++i) Sleep(20);
    if (HANDLE d = GetClipboardData(CF_UNICODETEXT))
        if (auto* p = static_cast<const wchar_t*>(GlobalLock(d))) {
            t = p;
            GlobalUnlock(d);
        }
    CloseClipboard();
    return t;
}
static std::string u8(const std::wstring& w) {
    std::string s(WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), -1, s.data(), static_cast<int>(s.size()), nullptr, nullptr);
    if (!s.empty()) s.pop_back();
    return s;
}
static std::set<std::wstring> list_files(const std::wstring& dir) {
    std::set<std::wstring> v;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return v;
    do
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) v.insert(fd.cFileName);
    while (FindNextFileW(h, &fd));
    FindClose(h);
    return v;
}
static void open_session(int mode = 0) {
    DWORD pid = 0;
    GetWindowThreadProcessId(g_broker, &pid);
    AllowSetForegroundWindow(pid);
    PostMessageW(g_broker, WM_SHOT_OPEN, mode, 0);
    wait_for(true);
    if (HWND o = overlay()) force_fg(o);
    Sleep(150);
}
struct Res { DWORD gdi, user, handles; SIZE_T priv; };
static Res resources(HANDLE p) {
    Res r{GetGuiResources(p, GR_GDIOBJECTS), GetGuiResources(p, GR_USEROBJECTS), 0, 0};
    GetProcessHandleCount(p, &r.handles);
    PROCESS_MEMORY_COUNTERS_EX m{sizeof m};
    GetProcessMemoryInfo(p, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m), sizeof m);
    r.priv = m.PrivateUsage;
    return r;
}

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    g_broker = FindWindowW(kBrokerWindowClass, nullptr);
    if (!g_broker) {
        std::printf("bogotiengviet.exe is not running\n");
        return 2;
    }
    DWORD pid = 0;
    GetWindowThreadProcessId(g_broker, &pid);
    HANDLE proc = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    query(5);  // close pins left from earlier runs

    // ---- 1. selection exactly 960 x 490 physical px, any drag direction ----
    open_session();
    check(overlay() != nullptr, "session opens; overlay visible");
    drag(1259, 689, 300, 200);  // bottom-right -> top-left
    const LRESULT c = query(1);
    std::printf("     crop = %d x %d\n", LOWORD(c), HIWORD(c));
    check(LOWORD(c) == 960 && HIWORD(c) == 490, "crop 960x490 from a reverse drag");
    check(query(4) == 3, "state Editing");

    // ---- 2. annotations + undo/redo ----
    key('R');
    drag(400, 260, 620, 380);
    check(query(2) == 1, "rectangle added");
    key('P');
    drag(350, 420, 700, 470);
    check(query(2) == 2, "pen stroke added");
    key('Z', true);
    check(query(2) == 1, "Ctrl+Z undoes the stroke");
    key('Y', true);
    check(query(2) == 2, "Ctrl+Y redoes it");
    key('M');
    drag(800, 300, 950, 380);
    check(query(2) == 3, "mosaic added");
    key('A');
    drag(1000, 600, 1150, 450);
    key('H');
    drag(700, 520, 1100, 520);
    check(query(2) == 5, "arrow + highlighter added");

    // ---- 3. Vietnamese text through the real TIP into the native editor ----
    ITfInputProcessorProfileMgr* mgr = nullptr;
    CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER, IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&mgr));
    key('T');
    click(320, 560);
    HWND ov = overlay();
    HWND ed = ov ? FindWindowExW(ov, nullptr, L"RICHEDIT50W", nullptr) : nullptr;
    check(ed != nullptr, "text tool opens a native RichEdit");
    if (ed) {
        if (mgr)
            mgr->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR, kLangId, CLSID_TextService, GUID_Profile, nullptr, TF_IPPMF_FORSESSION | TF_IPPMF_ENABLEPROFILE);
        PostMessageW(ov, WM_INPUTLANGCHANGEREQUEST, 0, reinterpret_cast<LPARAM>(reinterpret_cast<HKL>(static_cast<ULONG_PTR>(0x042A042A))));
        Sleep(600);
        type("Tieengs Vieetj aw aa ee oo ow uw dd, hoaf binhf, thanhf phoos Hoof Chis Minh");
        wchar_t buf[256] = {};
        SendMessageW(ed, WM_GETTEXT, 256, reinterpret_cast<LPARAM>(buf));
        const std::wstring want = L"Tiếng Việt ă â ê ô ơ ư đ, hòa bình, thành phố Hồ Chí Minh";
        std::printf("     editor: \"%s\"\n", u8(buf).c_str());
        check(want == buf, "Telex in the editor: no doubled letters or marks");
        key(VK_ESCAPE);  // commits the open word natively, then ends text entry (does NOT close the tool)
        Sleep(300);
        check(overlay() != nullptr && query(2) == 6, "Esc in the editor ends text entry only; text annotation added");
    }

    // ---- 4. Ctrl+C on the canvas copies the composed image; session stays open ----
    const DWORD seq0 = GetClipboardSequenceNumber();
    key('C', true);
    Sleep(400);
    int w = 0, h = 0;
    check(GetClipboardSequenceNumber() != seq0 && clipboard_dib(w, h) && w == 960 && h == 490, "Ctrl+C: CF_DIB 24bpp 960x490 on the clipboard");
    check(overlay() != nullptr, "session still open after copy");
    if (argc >= 3 && std::wstring(argv[1]) == L"--evidence") {
        std::printf("     (evidence pause 1.5 s)\n");
        Sleep(1500);
    }

    // ---- 5. F3 pins and closes; pin owns its raster ----
    key(VK_F3);
    check(wait_for(false), "F3 closes the session after the pin exists");
    check(query(3) == 1, "one pin window");
    check(FindWindowW(L"BoGoTiengViet.Shot.Pin.v1", nullptr) != nullptr, "pin window present after capture closed");

    // ---- 6. Enter = ✓ copies and closes ----
    open_session();
    drag(100, 100, 299, 149);
    const DWORD seq1 = GetClipboardSequenceNumber();
    key(VK_RETURN);
    check(wait_for(false), "Enter (✓) closes after a verified copy");
    check(GetClipboardSequenceNumber() != seq1 && clipboard_dib(w, h) && w == 200 && h == 50, "✓ copied 200x50");

    // ---- 7. Esc / X: no new clipboard write ----
    open_session();
    drag(100, 100, 400, 300);
    const DWORD seq2 = GetClipboardSequenceNumber();
    key(VK_ESCAPE);
    check(wait_for(false), "Esc cancels the session");
    Sleep(300);
    check(GetClipboardSequenceNumber() == seq2, "cancel: clipboard untouched");
    check(FindWindowW(kOverlay, nullptr) == nullptr, "no overlay window left behind");

    // ---- 9. quick save (Shift+PrintScreen mode): select -> file written at once ----
    PWSTR pics = nullptr;
    std::wstring dir;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Screenshots, KF_FLAG_CREATE, nullptr, &pics)) && pics) dir = pics;
    CoTaskMemFree(pics);
    const auto before = list_files(dir);
    open_session(1);
    drag(200, 200, 519, 439);
    Sleep(1200);
    const auto after = list_files(dir);
    std::wstring created;
    for (auto& f : after)
        if (!before.count(f)) created = f;
    check(!created.empty() && wait_for(false, 500), "quick save writes a file and closes");
    if (!created.empty()) {
        std::printf("     quick-saved: %s\n", u8(created).c_str());
        DeleteFileW((dir + L"\\" + created).c_str());  // remove the file this test created
    }

    // ---- 10. real PrintScreen global hotkey ----
    DWORD snip = 0, n = sizeof snip;
    RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Keyboard", L"PrintScreenKeyForSnippingEnabled", RRF_RT_REG_DWORD, nullptr, &snip, &n);
    key(VK_SNAPSHOT);
    const bool opened = wait_for(true, 2000);
    std::printf("     Windows 'PrtScn opens Snipping' = %lu\n", snip);
    check(opened, "PrintScreen opens a capture session (global hotkey)");
    if (opened) {
        key(VK_ESCAPE);
        wait_for(false);
    }

    // ---- 11. 20 sessions: no leak, no leftover overlay ----
    Sleep(500);
    const Res r0 = resources(proc);
    for (int i = 0; i < 20; ++i) {
        open_session();
        drag(300 + i, 300, 700, 600);
        key(VK_ESCAPE);
        wait_for(false);
    }
    Sleep(800);
    const Res r1 = resources(proc);
    std::printf("     GDI %lu->%lu  USER %lu->%lu  handles %lu->%lu  private %.1f->%.1f MB\n", r0.gdi, r1.gdi, r0.user, r1.user, r0.handles, r1.handles,
                r0.priv / 1048576.0, r1.priv / 1048576.0);
    check(r1.gdi <= r0.gdi + 4 && r1.user <= r0.user + 4, "20 sessions: GDI/USER objects stable");
    check(r1.handles <= r0.handles + 20, "20 sessions: kernel handles stable");
    check(r1.priv < r0.priv + 64ull * 1048576, "20 sessions: private memory stable (< +64 MB)");
    check(FindWindowW(kOverlay, nullptr) == nullptr, "no invisible overlay after 20 sessions");

    // ---- 12. pins: close all frees them ----
    query(5);
    Sleep(200);
    check(query(3) == 0 && FindWindowW(L"BoGoTiengViet.Shot.Pin.v1", nullptr) == nullptr, "close all pins");

    // ---- 13. idle: no capture / repaint loop ----
    FILETIME a, b, k0, u0, k1, u1;
    GetProcessTimes(proc, &a, &b, &k0, &u0);
    Sleep(3000);
    GetProcessTimes(proc, &a, &b, &k1, &u1);
    auto t = [](FILETIME f) { return (static_cast<ULONGLONG>(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
    const double cpu_ms = ((t(k1) - t(k0)) + (t(u1) - t(u0))) / 10000.0;
    std::printf("     idle CPU over 3 s: %.1f ms\n", cpu_ms);
    check(cpu_ms < 150, "idle: no polling / redraw loop");

    if (mgr) mgr->Release();
    CloseHandle(proc);
    std::printf("\nshot E2E: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail;
}
