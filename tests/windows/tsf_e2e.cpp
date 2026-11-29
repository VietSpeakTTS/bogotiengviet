// End-to-end Windows test: launches a real Notepad (x64 or SysWOW64 x86), activates the
// "Bộ gõ tiếng Việt" TIP, sends physical-like key events with SendInput and reads the Edit
// control text back. Aborts if Notepad is not the foreground window (never types elsewhere).
//   bgtv_tsf_e2e <notepad.exe path>
#include <windows.h>
#include <msctf.h>
#include <objbase.h>

#include <cstdio>
#include <string>
#include <vector>

#include "../../src/platform/windows/common/bgtv_win.h"

using namespace bgtv::win;

static HWND g_np = nullptr, g_edit = nullptr;
static int g_fail = 0, g_pass = 0;

static bool ensure_foreground() {
    for (int i = 0; i < 20; ++i) {
        if (GetForegroundWindow() == g_np) return true;
        DWORD fg = GetWindowThreadProcessId(GetForegroundWindow(), nullptr), me = GetCurrentThreadId();
        AttachThreadInput(me, fg, TRUE);
        SetForegroundWindow(g_np);
        AttachThreadInput(me, fg, FALSE);
        Sleep(100);
    }
    return GetForegroundWindow() == g_np;
}

static bool key(WORD vk, bool shift = false) {
    if (!ensure_foreground()) return false;
    std::vector<INPUT> in;
    auto push = [&](WORD v, bool up) {
        INPUT i{};
        i.type = INPUT_KEYBOARD;
        i.ki.wVk = v;
        i.ki.wScan = static_cast<WORD>(MapVirtualKeyW(v, MAPVK_VK_TO_VSC));
        i.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
        in.push_back(i);
    };
    if (shift) push(VK_SHIFT, false);
    push(vk, false);
    push(vk, true);
    if (shift) push(VK_SHIFT, true);
    SendInput(static_cast<UINT>(in.size()), in.data(), sizeof(INPUT));
    Sleep(35);
    return true;
}

static bool type(const char* s) {
    for (const char* p = s; *p; ++p) {
        char c = *p;
        bool ok;
        if (c == ' ') ok = key(VK_SPACE);
        else if (c == '\b') ok = key(VK_BACK);
        else if (c == '\n') ok = key(VK_RETURN);
        else if (c >= 'a' && c <= 'z') ok = key(static_cast<WORD>('A' + (c - 'a')));
        else if (c >= 'A' && c <= 'Z') ok = key(static_cast<WORD>(c), true);
        else if (c >= '0' && c <= '9') ok = key(static_cast<WORD>(c));
        else if (c == ',') ok = key(VK_OEM_COMMA);
        else if (c == '@') ok = key('2', true);
        else if (c == '!') ok = key('1', true);
        else if (c == '#') ok = key('3', true);
        else if (c == '$') ok = key('4', true);
        else if (c == '(') ok = key('9', true);
        else if (c == ')') ok = key('0', true);
        else if (c == '.') ok = key(VK_OEM_PERIOD);
        else ok = true;
        if (!ok) return false;
    }
    Sleep(250);
    return true;
}

static std::wstring text() {
    int n = static_cast<int>(SendMessageW(g_edit, WM_GETTEXTLENGTH, 0, 0));
    std::wstring s(static_cast<size_t>(n) + 1, L'\0');
    SendMessageW(g_edit, WM_GETTEXT, static_cast<WPARAM>(n) + 1, reinterpret_cast<LPARAM>(s.data()));
    s.resize(static_cast<size_t>(n));
    return s;
}

static void click_at_start() {
    // Mouse click at the very beginning of the Edit control (like a user clicking/selecting with the mouse).
    POINT p{3, 8};
    ClientToScreen(g_edit, &p);
    SetCursorPos(p.x, p.y);
    INPUT m[2] = {};
    m[0].type = m[1].type = INPUT_MOUSE;
    m[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    m[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(2, m, sizeof(INPUT));
    Sleep(300);
}

static void expect_click(const char* name, const char* before, const char* after, const wchar_t* want) {
    SendMessageW(g_edit, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L""));
    Sleep(100);
    if (!type(before)) { ++g_fail; return; }
    click_at_start();
    if (!type(after)) { ++g_fail; return; }
    key(VK_END);
    Sleep(250);
    std::wstring got = text();
    const bool ok = got == want;
    ok ? ++g_pass : ++g_fail;
    std::printf("%s %-28s want=\"%s\" got=\"%s\"\n", ok ? "PASS" : "FAIL", name, wide_to_utf8(want).c_str(), wide_to_utf8(got).c_str());
}

static void chord(WORD mod, WORD vk) {
    if (!ensure_foreground()) return;
    INPUT in[4] = {};
    const WORD v[4] = {mod, vk, vk, mod};
    for (int i = 0; i < 4; ++i) {
        in[i].type = INPUT_KEYBOARD;
        in[i].ki.wVk = v[i];
        in[i].ki.wScan = static_cast<WORD>(MapVirtualKeyW(v[i], MAPVK_VK_TO_VSC));
        in[i].ki.dwFlags = i >= 2 ? KEYEVENTF_KEYUP : 0;
    }
    for (int i = 0; i < 4; ++i) {  // human timing: modifier held while the key goes down and up
        SendInput(1, &in[i], sizeof(INPUT));
        Sleep(120);
    }
    Sleep(200);
}

// Shortcut (Ctrl+<key>) while a word is still composing: the word must be committed exactly once.
static void expect_ctrl(const char* name, const char* before, WORD vk, const char* after, const wchar_t* want) {
    SendMessageW(g_edit, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L""));
    Sleep(100);
    if (!type(before)) { ++g_fail; return; }
    chord(VK_CONTROL, vk);
    DWORD s0 = 0, s1 = 0;
    SendMessageW(g_edit, EM_GETSEL, reinterpret_cast<WPARAM>(&s0), reinterpret_cast<LPARAM>(&s1));
    std::printf("     (after Ctrl: selection %lu..%lu)\n", static_cast<unsigned long>(s0), static_cast<unsigned long>(s1));
    if (*after && !type(after)) { ++g_fail; return; }
    if (*after) key(VK_END);
    Sleep(250);
    std::wstring got = text();
    const bool ok = got == want;
    ok ? ++g_pass : ++g_fail;
    std::printf("%s %-28s want=\"%s\" got=\"%s\"\n", ok ? "PASS" : "FAIL", name, wide_to_utf8(want).c_str(), wide_to_utf8(got).c_str());
}

// Screen capture of the Notepad window as a 24-bit BMP (what the user actually sees, incl. composition).
static void snap_bmp(const wchar_t* path) {
    RECT r{};
    GetWindowRect(g_np, &r);
    const int w = r.right - r.left, h = (r.bottom - r.top) / 3;  // top third: menu + first lines
    HDC scr = GetDC(nullptr), mem = CreateCompatibleDC(scr);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, h, 1, 24, BI_RGB};
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(scr, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(mem, bmp);
    BitBlt(mem, 0, 0, w, h, scr, r.left, r.top, SRCCOPY);
    SelectObject(mem, old);
    const DWORD stride = ((w * 3 + 3) & ~3), size = stride * h;
    BITMAPFILEHEADER fh{0x4D42, static_cast<DWORD>(sizeof fh + sizeof bi.bmiHeader + size), 0, 0, sizeof fh + sizeof bi.bmiHeader};
    if (FILE* f = _wfopen(path, L"wb")) {
        fwrite(&fh, sizeof fh, 1, f);
        fwrite(&bi.bmiHeader, sizeof bi.bmiHeader, 1, f);
        fwrite(bits, size, 1, f);
        fclose(f);
    }
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(nullptr, scr);
}

// Select all, then type: the selection must disappear as soon as typing starts (not only at commit).
static void expect_select_type(const char* name, const char* before, const char* typed, const wchar_t* want,
                               const wchar_t* shot) {
    SendMessageW(g_edit, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L""));
    Sleep(100);
    type(before);
    chord(VK_CONTROL, 'A');
    type(typed);
    Sleep(300);
    std::wstring mid = text();
    snap_bmp((std::wstring(shot) + L"_mid.bmp").c_str());
    key(VK_END);
    Sleep(300);
    std::wstring got = text();
    snap_bmp((std::wstring(shot) + L"_end.bmp").c_str());
    const bool ok = got == want;
    ok ? ++g_pass : ++g_fail;
    std::printf("%s %-28s mid=\"%s\" want=\"%s\" got=\"%s\"\n", ok ? "PASS" : "FAIL", name, wide_to_utf8(mid).c_str(),
                wide_to_utf8(want).c_str(), wide_to_utf8(got).c_str());
}

// Client point of a character in the Edit control (index == length -> just after the last char).
static POINT char_pos(int idx) {
    // Text still composing is not in the Edit buffer, so positions come from the monospace cell width.
    LRESULT r0 = SendMessageW(g_edit, EM_POSFROMCHAR, 0, 0), r1 = SendMessageW(g_edit, EM_POSFROMCHAR, 1, 0);
    const int x0 = static_cast<short>(LOWORD(r0)), y0 = static_cast<short>(HIWORD(r0));
    const int cw = std::max(4, static_cast<short>(LOWORD(r1)) - x0);
    return POINT{x0 + idx * cw + 1, y0 + 8};
}

// Human-like mouse drag selection between two character positions.
static void drag_select(int from, int to) {
    POINT a = char_pos(from), b = char_pos(to < 0 ? 0 : to);
    if (to < 0) {  // to the far right of the first line (covers text still composing)
        RECT rc{};
        GetClientRect(g_edit, &rc);
        b.x = rc.right / 2;
    }
    ClientToScreen(g_edit, &a);
    ClientToScreen(g_edit, &b);
    SetCursorPos(a.x, a.y);
    INPUT m{};
    m.type = INPUT_MOUSE;
    m.mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    SendInput(1, &m, sizeof m);
    Sleep(120);
    for (int i = 1; i <= 8; ++i) {
        SetCursorPos(a.x + (b.x - a.x) * i / 8, a.y);
        Sleep(30);
    }
    m.mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(1, &m, sizeof m);
    Sleep(400);
}

static void expect_drag(const char* name, const char* before, const wchar_t* kept, int from, int to, const char* typed, const wchar_t* want,
                        const std::wstring& shot) {
    SendMessageW(g_edit, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L""));
    Sleep(100);
    type(before);
    drag_select(from, to);
    std::wstring after_drag = text();
    DWORD s0 = 0, s1 = 0;
    SendMessageW(g_edit, EM_GETSEL, reinterpret_cast<WPARAM>(&s0), reinterpret_cast<LPARAM>(&s1));
    snap_bmp((shot + L"_1drag.bmp").c_str());
    type(typed);
    Sleep(300);
    std::wstring mid = text();
    snap_bmp((shot + L"_2typing.bmp").c_str());
    key(VK_END);
    Sleep(300);
    std::wstring got = text();
    snap_bmp((shot + L"_3end.bmp").c_str());
    // The drag must keep the word that was composing (committed, nothing lost), and the typed word
    // must replace exactly what the mouse selected.
    std::wstring expect_full = want;
    if (s0 <= s1 && s1 <= after_drag.size()) expect_full = after_drag.substr(0, s0) + want + after_drag.substr(s1);
    const bool ok = after_drag == kept && got == expect_full;
    ok ? ++g_pass : ++g_fail;
    std::printf("%s %-26s drag=\"%s\" sel=%lu..%lu typing=\"%s\" want=\"%s\" got=\"%s\"\n", ok ? "PASS" : "FAIL", name,
                wide_to_utf8(after_drag).c_str(), static_cast<unsigned long>(s0), static_cast<unsigned long>(s1),
                wide_to_utf8(mid).c_str(), wide_to_utf8(expect_full).c_str(), wide_to_utf8(got).c_str());
}

// Type, then a plain click (press + release) at a character position (-1: far right): nothing may move.
static void expect_click_at(const char* name, const char* before, int idx, const wchar_t* want) {
    SendMessageW(g_edit, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L""));
    Sleep(100);
    type(before);
    drag_select(idx, idx);
    const std::wstring after_click = text();
    key(VK_END);  // the user goes on: anything still composing is committed now
    Sleep(300);
    const std::wstring got = text();
    const bool ok = got == want;
    ok ? ++g_pass : ++g_fail;
    std::printf("%s %-26s after_click=\"%s\" want=\"%s\" got=\"%s\"\n", ok ? "PASS" : "FAIL", name,
                wide_to_utf8(after_click).c_str(), wide_to_utf8(want).c_str(), wide_to_utf8(got).c_str());
}

// Type, then click somewhere else in the window (focus leaves the field), then read the field.
static void expect_click_away(const char* name, const char* before, const wchar_t* want) {
    SendMessageW(g_edit, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L""));
    Sleep(100);
    RECT rc{};
    GetWindowRect(g_edit, &rc);
    {  // focus the field under test with a click (SetFocus does not work across processes)
        SetCursorPos(rc.right - 20, (rc.top + rc.bottom) / 2);
        INPUT c[2] = {};
        c[0].type = c[1].type = INPUT_MOUSE;
        c[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        c[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        SendInput(2, c, sizeof(INPUT));
        Sleep(300);
    }
    type(before);
    SetCursorPos(rc.left + 40, rc.bottom + 45);  // the second field below (WinForms host) / empty area
    INPUT m[2] = {};
    m[0].type = m[1].type = INPUT_MOUSE;
    m[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    m[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(1, &m[0], sizeof(INPUT));
    Sleep(120);
    SendInput(1, &m[1], sizeof(INPUT));
    Sleep(600);
    const std::wstring got = text();
    wchar_t fc[64] = {};
    GUITHREADINFO gi{sizeof gi};
    if (GetGUIThreadInfo(GetWindowThreadProcessId(g_np, nullptr), &gi) && gi.hwndFocus) GetClassNameW(gi.hwndFocus, fc, 64);
    const bool ok = got == want;
    ok ? ++g_pass : ++g_fail;
    std::printf("%s %-26s focus_now=%S want=\"%s\" got=\"%s\"\n", ok ? "PASS" : "FAIL", name, fc,
                wide_to_utf8(want).c_str(), wide_to_utf8(got).c_str());
    SetCursorPos(rc.right - 20, (rc.top + rc.bottom) / 2);  // give focus back to the field under test
    SendInput(2, m, sizeof(INPUT));
    Sleep(300);
}

static void clear() {
    SendMessageW(g_edit, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L""));
    Sleep(100);
}

static void expect(const char* name, const char* keys, const wchar_t* want) {
    clear();
    if (!type(keys)) {
        ++g_fail;
        std::printf("ABORT %s: Notepad lost foreground\n", name);
        return;
    }
    key(VK_END);  // like a user moving the caret: the TIP commits the open word, then forwards End
    Sleep(250);
    std::wstring got = text();
    std::wstring w = want;
    const bool ok = got == w;
    ok ? ++g_pass : ++g_fail;
    std::string g8 = wide_to_utf8(got), w8 = wide_to_utf8(w);
    std::printf("%s %-28s keys=\"%s\" want=\"%s\" got=\"%s\"\n", ok ? "PASS" : "FAIL", name, keys, w8.c_str(), g8.c_str());
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return 2;
    SetConsoleOutputCP(CP_UTF8);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    // Make sure the TIP is in the user's input list, then activate it for the session.
    ITfInputProcessorProfileMgr* mgr = nullptr;
    if (FAILED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER, IID_ITfInputProcessorProfileMgr,
                                reinterpret_cast<void**>(&mgr)))) {
        std::printf("cannot create profile manager\n");
        return 3;
    }
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"\"" + std::wstring(argv[1]) + L"\"";
    const std::wstring a1 = argv[1];
    if (a1.size() > 4 && _wcsicmp(a1.c_str() + a1.size() - 4, L".ps1") == 0)  // WinForms host script
        cmd = L"powershell.exe -NoProfile -ExecutionPolicy Bypass -File \"" + a1 + L"\"";
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        std::printf("cannot start notepad\n");
        return 4;
    }
    WaitForInputIdle(pi.hProcess, 5000);
    for (int i = 0; i < 200 && !g_np; ++i) {  // a PowerShell/WinForms host needs a few seconds
        EnumWindows([](HWND h, LPARAM lp) -> BOOL {
            DWORD pid = 0;
            GetWindowThreadProcessId(h, &pid);
            wchar_t wc[32] = {};
            GetClassNameW(h, wc, 32);
            if (pid == static_cast<DWORD>(lp) && IsWindowVisible(h) && _wcsicmp(wc, L"ConsoleWindowClass") != 0) {
                g_np = h;
                return FALSE;
            }
            return TRUE;
        }, static_cast<LPARAM>(pi.dwProcessId));
        Sleep(100);
    }
    g_edit = g_np ? FindWindowExW(g_np, nullptr, L"Edit", nullptr) : nullptr;
    if (g_np && !g_edit) {  // superclassed EDIT (WinForms TextBox): match the real base class
        EnumChildWindows(g_np, [](HWND h, LPARAM) -> BOOL {
            wchar_t c[64] = {}, n[96] = {};
            GetClassNameW(h, n, 96);
            if ((RealGetWindowClassW(h, c, 64) && _wcsicmp(c, L"Edit") == 0) || wcsstr(n, L".EDIT.")) {
                std::printf("edit control class: %S (real: %S)\n", n, c);
                g_edit = h;
                return FALSE;
            }
            return TRUE;
        }, 0);
    }
    const bool grid = argc > 3 && std::wstring(argv[2]) == L"--grid";  // PropertyGrid host: argv[3] = keys
    if (!g_edit && !grid) {
        wchar_t wc[64] = {}, wt[64] = {};
        if (g_np) GetClassNameW(g_np, wc, 64), GetWindowTextW(g_np, wt, 64);
        std::printf("notepad Edit control not found (top window: %S \"%S\")\n", wc, wt);
        TerminateProcess(pi.hProcess, 0);
        return 5;
    }
    ensure_foreground();
    HRESULT hr = mgr->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR, kLangId, CLSID_TextService, GUID_Profile, nullptr,
                                      TF_IPPMF_FORSESSION | TF_IPPMF_ENABLEPROFILE);
    std::printf("ActivateProfile(for session) hr=0x%08lX\n", static_cast<unsigned long>(hr));
    // Also ask the Notepad thread itself to switch to the Vietnamese input language.
    PostMessageW(g_np, WM_INPUTLANGCHANGEREQUEST, 0, reinterpret_cast<LPARAM>(reinterpret_cast<HKL>(static_cast<ULONG_PTR>(0x042A042A))));
    Sleep(800);
    ensure_foreground();
    SetFocus(g_edit);

    std::string snap;
    read_file_utf8(snapshot_path(), snap, 8u << 20);
    if (grid) {
        // Hostname row is selected: typing starts editing it. Then click the TextBox below the grid
        // (focus leaves the cell, the grid commits) and read what the grid stored.
        const std::string keys = wide_to_utf8(argv[3]);
        type(keys.c_str());
        POINT p{40, 210};
        ClientToScreen(g_np, &p);
        SetCursorPos(p.x, p.y);
        INPUT m[2] = {};
        m[0].type = m[1].type = INPUT_MOUSE;
        m[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        m[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        SendInput(1, &m[0], sizeof(INPUT));
        Sleep(150);
        SendInput(1, &m[1], sizeof(INPUT));
        Sleep(1000);
        wchar_t tp[MAX_PATH];
        GetTempPathW(MAX_PATH, tp);
        std::string log;
        read_file_utf8(std::wstring(tp) + L"bgtv_pg.txt", log, 1 << 20);
        std::printf("grid keys=\"%s\" committed values:\n%s\n", keys.c_str(), log.c_str());
        PostMessageW(g_np, WM_CLOSE, 0, 0);
        Sleep(500);
        TerminateProcess(pi.hProcess, 0);
        mgr->Release();
        return 0;
    }
    const bool vni = snap.find("\"method\":\"vni\"") != std::string::npos;
    std::printf("configured method: %s\n", vni ? "VNI" : "Telex");
    if (vni) {
        expect("shift digits", "abc@gmail.com !#$()", L"abc@gmail.com !#$()");
        expect("vni tiếng (dấu cuối)", "tie6ng1", L"tiếng");
        expect("vni tiếng (dấu giữa)", "tie61ng", L"tiếng");
        expect("vni space commits once", "vie6t5 nam ", L"việt nam ");
        expect("vni escape a66", "a66", L"a6");
        expect("vni duong", "d9u7o7ng2", L"đường");
        expect("vni backspace grapheme", "tie6ng1\b", L"tiến");
        expect("vni backspace rebase", "tie6ng1\bg", L"tiếng");
        expect("macro tphcm", "tphcm ", L"thành phố hồ chí minh ");
        expect("macro ko", "ko ", L"không ");
        expect("vni uppercase", "Nguye6n4", L"Nguyễn");
        expect("vni punctuation", "xin, chao2.", L"xin, chào.");
        expect("vni enter forwarded", "vie6t5\nnam", L"việt\r\nnam");
        expect("vni no leading digit", "1a", L"1a");
        expect("vni anti double", "na2y lo64i tie6ng1 vie6t5", L"này lỗi tiếng việt");
        std::printf("\nE2E %S: %d passed, %d failed\n", argv[1], g_pass, g_fail);
        SendMessageW(g_edit, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L""));
        PostMessageW(g_np, WM_CLOSE, 0, 0);
        Sleep(500);
        TerminateProcess(pi.hProcess, 0);
        mgr->Release();
        return g_fail ? 1 : 0;
    }
    if (argc > 3 && std::wstring(argv[2]) == L"--select") {  // argv[3] = folder for screenshots
        const std::wstring dir = argv[3];
        expect("ip address", "192.168.1.10", L"192.168.1.10");
        expect("hostname", "server01.local", L"server01.local");
        expect_click_away("ip then click away", "192.168.1.1", L"192.168.1.1");
        expect_click_away("ip+space then click away", "192.168.1.1 ", L"192.168.1.1 ");
        expect_click_away("word then click away", "xin chaof", L"xin chào");
        expect_click_at("ip click start", "190.168.1.1", 0, L"190.168.1.1");
        expect_click_at("ip click middle", "190.168.1.1", 4, L"190.168.1.1");
        expect_click_at("ip click far right", "190.168.1.1", -1, L"190.168.1.1");
        expect_select_type("select committed, type", "xin chaof ", "tieengs", L"tiếng", (dir + L"\\a").c_str());
        expect_select_type("select composing, type", "25251325", "tieengs", L"tiếng", (dir + L"\\b").c_str());
        expect_drag("drag all after space", "xin chaof ", L"xin chào ", 0, -1, "tieengs", L"tiếng", dir + L"\\m1");
        expect_drag("drag all while composing", "xin chaof", L"xin chào", 0, -1, "tieengs", L"tiếng", dir + L"\\m2");
        expect_drag("drag first word composing", "xin chaof", L"xin chào", 0, 3, "tieengs", L"tiếng", dir + L"\\m3");
        expect_drag("drag last word composing", "xin chaof", L"xin chào", 4, -1, "tieengs", L"tiếng", dir + L"\\m4");
        std::printf("\nE2E %S: %d passed, %d failed\n", argv[1], g_pass, g_fail);
        SendMessageW(g_edit, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L""));
        PostMessageW(g_np, WM_CLOSE, 0, 0);
        Sleep(500);
        TerminateProcess(pi.hProcess, 0);
        mgr->Release();
        return g_fail ? 1 : 0;
    }
    expect_ctrl("ctrl+a digits", "25251325", 'A', "", L"25251325");
    expect_ctrl("ctrl+a word", "xin chaof", 'A', "", L"xin chào");
    expect_ctrl("ctrl+a then type", "25251325", 'A', "b", L"b");
    expect_ctrl("ctrl+a after space, type", "xin chaof ", 'A', "b", L"b");
    expect_ctrl("ctrl+a then type digit", "25251325", 'A', "7", L"7");
    {  // user report: type, Ctrl+A, Ctrl+C (then type / paste)
        auto seq = [&](const char* name, const char* after, bool paste, const wchar_t* want) {
            clear();
            type("25251325");
            chord(VK_CONTROL, 'A');
            chord(VK_CONTROL, 'C');
            std::wstring mid = text();
            if (*after) type(after);
            if (paste) chord(VK_CONTROL, 'V');
            key(VK_END);  // commit whatever is still composing before reading
            Sleep(300);
            std::wstring got = text();
            const bool ok = got == want;
            ok ? ++g_pass : ++g_fail;
            std::printf("%s %-28s mid=\"%s\" want=\"%s\" got=\"%s\"\n", ok ? "PASS" : "FAIL", name, wide_to_utf8(mid).c_str(),
                        wide_to_utf8(want).c_str(), wide_to_utf8(got).c_str());
        };
        seq("ctrl+a ctrl+c", "", false, L"25251325");
        seq("ctrl+a ctrl+c type", "7", false, L"7");
        seq("ctrl+a ctrl+c ctrl+v", "", true, L"25251325");
        seq("ctrl+a ctrl+c type space", "7 ", false, L"7 ");
        seq("ctrl+a ctrl+c type ctrl+v", "7", true, L"725251325");
    }
    if (argc > 2 && std::wstring(argv[2]) == L"--ctrl") {
        std::printf("\nE2E %S: %d passed, %d failed\n", argv[1], g_pass, g_fail);
        SendMessageW(g_edit, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L""));
        PostMessageW(g_np, WM_CLOSE, 0, 0);
        Sleep(500);
        TerminateProcess(pi.hProcess, 0);
        mgr->Release();
        return g_fail ? 1 : 0;
    }
    expect_click("mouse click while composing", "xin chaof", "X", L"Xxin chào");
    expect_click("mouse click after space", "xin chaof ", "X", L"Xxin chào ");
    if (argc > 3 && std::wstring(argv[2]) == L"--demo") {  // show the bar for a screenshot, then close
        type(wide_to_utf8(argv[3]).c_str());
        Sleep(5000);
        SendMessageW(g_edit, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L""));
        PostMessageW(g_np, WM_CLOSE, 0, 0);
        Sleep(300);
        TerminateProcess(pi.hProcess, 0);
        return 0;
    }
    expect("shift digits", "abc@gmail.com !#$()", L"abc@gmail.com !#$()");
    expect("telex digits", "so 12345", L"so 12345");
    expect("live restore downl", "downl", L"downl");
    expect("live restore download", "download ", L"download ");
    expect("live restore case", "case ", L"case ");
        expect("double tone key office", "office ", L"office ");
        expect("marked nucleus power", "power ", L"power ");
        expect("incomplete user", "user ", L"user ");
        expect("open nucleus coins", "coins ", L"coins ");
        expect("vn nguoi still ok", "nguwowif ", L"người ");
        expect("vn thich still ok", "thichs ", L"thích ");
        expect("english sentence keeps this", "I love this game ", L"I love this game ");
        expect("vn thi alone", "this ", L"thí ");
        expect("dictionary more", "more ", L"more ");
        expect("protected hai", "hair ", L"hải ");
        expect("protected quen", "queen ", L"quên ");
        expect("escape honoured in english", "love off ", L"love of ");
        expect("caps abbreviation HDND", "HDDND ", L"HĐND ");
        expect("caps abbreviation BCHTU", "BCHTUW ", L"BCHTƯ ");
        expect("caps english stays", "SCHOOL ", L"SCHOOL ");
        expect("caps vietnamese word", "VIEETJ NAM ", L"VIỆT NAM ");
    expect("telex tiếng (dấu cuối)", "tieengs", L"tiếng");
    expect("telex tiếng (dấu giữa)", "tieesng", L"tiếng");
    expect("space commits once", "vieetj nam ", L"việt nam ");
    expect("escape dowwnload", "dowwnload", L"download");
    expect("viet priority mix", "mix too", L"mĩ tô");
    expect("backspace grapheme", "tieengs\b", L"tiến");
    expect("backspace rebase", "tieengs\bg", L"tiếng");
    expect("macro tphcm", "tphcm ", L"thành phố hồ chí minh ");
    expect("macro ko", "ko ", L"không ");
    expect("duowng uow", "dduowngf", L"đường");
    expect("uppercase", "Nguyeenx", L"Nguyễn");
    expect("punctuation commits", "xin, chaof.", L"xin, chào.");
    expect("enter forwarded", "vieetj\nnam", L"việt\r\nnam");
    expect("no reopen after space", "tieeng s", L"tiêng s");
    expect("anti double naay", "nafy looix tieengs vieetj", L"này lỗi tiếng việt");

    std::printf("\nE2E %S: %d passed, %d failed\n", argv[1], g_pass, g_fail);
    SendMessageW(g_edit, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L""));
    PostMessageW(g_np, WM_CLOSE, 0, 0);
    Sleep(500);
    TerminateProcess(pi.hProcess, 0);
    mgr->Release();
    return g_fail ? 1 : 0;
}
