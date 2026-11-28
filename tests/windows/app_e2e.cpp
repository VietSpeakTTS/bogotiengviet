// Generic real-application E2E: launches an app (browser with a throw-away profile, WordPad…),
// waits for a window whose title contains a marker, activates "Bộ gõ tiếng Việt", sends key
// events with SendInput and reads the result back through the clipboard (Ctrl+A, Ctrl+C).
// The user's clipboard text is saved and restored. Never types unless the target is foreground.
//   bgtv_app_e2e --label NAME --title MARKER [--single-line] --cmd "<command line>"
#include <windows.h>
#include <msctf.h>
#include <objbase.h>

#include <cstdio>
#include <string>
#include <vector>

#include "../../src/platform/windows/common/bgtv_win.h"

using namespace bgtv::win;

static HWND g_wnd = nullptr;
static int g_fail = 0, g_pass = 0;
static std::wstring g_title;
static bool g_single = false;

static bool foreground() {
    for (int i = 0; i < 20; ++i) {
        if (GetForegroundWindow() == g_wnd) return true;
        DWORD fg = GetWindowThreadProcessId(GetForegroundWindow(), nullptr), me = GetCurrentThreadId();
        AttachThreadInput(me, fg, TRUE);
        SetForegroundWindow(g_wnd);
        AttachThreadInput(me, fg, FALSE);
        Sleep(100);
    }
    return GetForegroundWindow() == g_wnd;
}

static void send(std::vector<INPUT>& in) {
    SendInput(static_cast<UINT>(in.size()), in.data(), sizeof(INPUT));
    in.clear();
}
static INPUT kb(WORD vk, bool up) {
    INPUT i{};
    i.type = INPUT_KEYBOARD;
    i.ki.wVk = vk;
    i.ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    i.ki.dwFlags = (up ? KEYEVENTF_KEYUP : 0) |
                   ((vk == VK_END || vk == VK_DELETE || vk == VK_HOME || vk == VK_LEFT || vk == VK_RIGHT) ? KEYEVENTF_EXTENDEDKEY : 0);
    return i;
}
static bool key(WORD vk, WORD mod = 0) {
    if (!foreground()) return false;
    std::vector<INPUT> in;
    if (mod) in.push_back(kb(mod, false));
    in.push_back(kb(vk, false));
    in.push_back(kb(vk, true));
    if (mod) in.push_back(kb(mod, true));
    send(in);
    Sleep(40);
    return true;
}
static bool type(const char* s) {
    for (const char* p = s; *p; ++p) {
        const char c = *p;
        bool ok = true;
        if (c == ' ') ok = key(VK_SPACE);
        else if (c == '\b') ok = key(VK_BACK);
        else if (c == '\n') ok = key(VK_RETURN);
        else if (c >= 'a' && c <= 'z') ok = key(static_cast<WORD>('A' + (c - 'a')));
        else if (c >= 'A' && c <= 'Z') ok = key(static_cast<WORD>(c), VK_SHIFT);
        else if (c >= '0' && c <= '9') ok = key(static_cast<WORD>(c));
        else if (c == ',') ok = key(VK_OEM_COMMA);
        else if (c == '.') ok = key(VK_OEM_PERIOD);
        else if (c == '@') ok = key('2', VK_SHIFT);
        else if (c == '!') ok = key('1', VK_SHIFT);
        else if (c == '#') ok = key('3', VK_SHIFT);
        if (!ok) return false;
    }
    Sleep(200);
    return true;
}

static std::wstring clip_get() {
    std::wstring s;
    for (int i = 0; i < 10 && !OpenClipboard(nullptr); ++i) Sleep(50);
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        if (auto* p = static_cast<const wchar_t*>(GlobalLock(h))) {
            s = p;
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return s;
}
static void clip_set(const std::wstring& s) {
    for (int i = 0; i < 10 && !OpenClipboard(nullptr); ++i) Sleep(50);
    EmptyClipboard();
    if (!s.empty()) {
        HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (s.size() + 1) * sizeof(wchar_t));
        memcpy(GlobalLock(g), s.c_str(), (s.size() + 1) * sizeof(wchar_t));
        GlobalUnlock(g);
        SetClipboardData(CF_UNICODETEXT, g);
    }
    CloseClipboard();
}

static bool clear_field() {
    // End first: commits any open word so Ctrl+A is never swallowed by a composition.
    return key(VK_END) && key('A', VK_CONTROL) && key(VK_DELETE);
}
static std::wstring read_field() {
    clip_set(L"\x1F" L"empty");
    key(VK_END);
    Sleep(200);
    key('A', VK_CONTROL);
    key('C', VK_CONTROL);
    Sleep(300);
    std::wstring s = clip_get(), o;
    if (s == L"\x1F" L"empty") return L"<nothing copied>";
    for (wchar_t c : s)
        if (c != L'\r') o.push_back(c == 0xA0 ? L' ' : c);
    while (!o.empty() && o.back() == L'\n') o.pop_back();  // editors/contenteditable may append a final newline
    return o;
}

static void click_center() {
    RECT r;
    GetWindowRect(g_wnd, &r);
    SetCursorPos((r.left + r.right) / 2, (r.top + r.bottom) / 2 + 40);
    INPUT m[2] = {};
    m[0].type = m[1].type = INPUT_MOUSE;
    m[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    m[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(2, m, sizeof(INPUT));
    Sleep(300);
}

static void expect_click(const char* name, const char* before, const char* after, const wchar_t* want) {
    if (!clear_field() || !type(before)) { ++g_fail; return; }
    click_center();  // mouse click while a word is still being composed
    if (!type(after)) { ++g_fail; return; }
    std::wstring got = read_field();
    const bool ok = got == want;
    ok ? ++g_pass : ++g_fail;
    std::printf("%s %-24s want=\"%s\" got=\"%s\"\n", ok ? "PASS" : "FAIL", name, wide_to_utf8(want).c_str(), wide_to_utf8(got).c_str());
}

static void expect(const char* name, const char* keys, const wchar_t* want) {
    if (!clear_field() || !type(keys)) {
        ++g_fail;
        std::printf("ABORT %s: target lost foreground\n", name);
        return;
    }
    std::wstring got = read_field();
    const bool ok = got == want;
    ok ? ++g_pass : ++g_fail;
    std::string k;
    for (const char* p = keys; *p; ++p) k += *p == '\n' ? std::string("\\n") : *p == '\b' ? std::string("<BS>") : std::string(1, *p);
    std::printf("%s %-24s keys=\"%s\" want=\"%s\" got=\"%s\"\n", ok ? "PASS" : "FAIL", name, k.c_str(), wide_to_utf8(want).c_str(),
                wide_to_utf8(got).c_str());
}

int wmain(int argc, wchar_t** argv) {
    SetConsoleOutputCP(CP_UTF8);
    std::wstring label, cmd;
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (a == L"--label" && i + 1 < argc) label = argv[++i];
        else if (a == L"--title" && i + 1 < argc) g_title = argv[++i];
        else if (a == L"--cmd" && i + 1 < argc) cmd = argv[++i];
        else if (a == L"--single-line") g_single = true;
    }
    if (cmd.empty() || g_title.empty()) return 2;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const std::wstring saved_clip = clip_get();
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        std::printf("cannot start: %s\n", wide_to_utf8(cmd).c_str());
        return 4;
    }
    for (int i = 0; i < 150 && !g_wnd; ++i) {
        EnumWindows([](HWND h, LPARAM) -> BOOL {
            wchar_t t[512];
            GetWindowTextW(h, t, 512);
            if (IsWindowVisible(h) && wcsstr(t, g_title.c_str())) {
                g_wnd = h;
                return FALSE;
            }
            return TRUE;
        }, 0);
        Sleep(100);
    }
    if (!g_wnd) {
        std::printf("window with title '%s' not found\n", wide_to_utf8(g_title).c_str());
        TerminateProcess(pi.hProcess, 0);
        return 5;
    }
    Sleep(1500);  // let the page/editor finish loading
    foreground();
    ITfInputProcessorProfileMgr* mgr = nullptr;
    CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER, IID_ITfInputProcessorProfileMgr, reinterpret_cast<void**>(&mgr));
    if (mgr) mgr->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR, kLangId, CLSID_TextService, GUID_Profile, nullptr,
                                  TF_IPPMF_FORSESSION | TF_IPPMF_ENABLEPROFILE);
    PostMessageW(g_wnd, WM_INPUTLANGCHANGEREQUEST, 0, reinterpret_cast<LPARAM>(reinterpret_cast<HKL>(static_cast<ULONG_PTR>(0x042A042A))));
    Sleep(600);
    // Click into the middle of the window so the text field has focus.
    RECT r;
    GetWindowRect(g_wnd, &r);
    foreground();
    SetCursorPos((r.left + r.right) / 2, (r.top + r.bottom) / 2);
    INPUT m[2] = {};
    m[0].type = m[1].type = INPUT_MOUSE;
    m[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    m[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    SendInput(2, m, sizeof(INPUT));
    Sleep(300);

    std::string snap;
    read_file_utf8(snapshot_path(), snap, 8u << 20);
    const bool vni = snap.find("\"method\":\"vni\"") != std::string::npos;
    std::printf("== %s (method %s) ==\n", wide_to_utf8(label).c_str(), vni ? "VNI" : "Telex");
    if (!vni) {
        expect("dau cuoi", "tieengs", L"tiếng");
        expect("dau giua", "tieesng", L"tiếng");
        expect("space mot lan", "vieetj nam ", L"việt nam ");
        expect("escape", "dowwnload", L"download");
        expect("uu tien viet", "mix too", L"mĩ tô");
        expect("backspace", "tieengs\b", L"tiến");
        expect("backspace rebase", "tieengs\bg", L"tiếng");
        expect("go tat", "tphcm ", L"thành phố hồ chí minh ");
        expect("duong", "dduowngf", L"đường");
        expect("chu hoa", "Nguyeenx", L"Nguyễn");
        expect("dau cau", "xin, chaof.", L"xin, chào.");
        if (!g_single) expect("enter", "vieetj\nnam", L"việt\nnam");
        expect("shift so", "abc@gmail.com !#", L"abc@gmail.com !#");
        expect("chong lap", "nafy looix tieengs vieetj", L"này lỗi tiếng việt");
        expect_click("chuot khi dang soan", "xin chaof", "X", L"xin chàoX");
    } else {
        expect("vni dau cuoi", "tie6ng1", L"tiếng");
        expect("vni space", "vie6t5 nam ", L"việt nam ");
        expect("vni duong", "d9u7o7ng2", L"đường");
        expect("vni backspace", "tie6ng1\b", L"tiến");
        expect("go tat", "tphcm ", L"thành phố hồ chí minh ");
        expect("vni chu hoa", "Nguye6n4", L"Nguyễn");
        if (!g_single) expect("vni enter", "vie6t5\nnam", L"việt\nnam");
        expect("shift so", "abc@gmail.com !#", L"abc@gmail.com !#");
        expect("vni chong lap", "na2y lo64i tie6ng1 vie6t5", L"này lỗi tiếng việt");
    }
    clear_field();
    std::printf("RESULT %s: %d passed, %d failed\n", wide_to_utf8(label).c_str(), g_pass, g_fail);
    clip_set(saved_clip);
    PostMessageW(g_wnd, WM_CLOSE, 0, 0);
    if (WaitForSingleObject(pi.hProcess, 3000) == WAIT_TIMEOUT) TerminateProcess(pi.hProcess, 0);
    if (mgr) mgr->Release();
    return g_fail ? 1 : 0;
}
