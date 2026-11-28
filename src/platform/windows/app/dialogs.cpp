#include "dialogs.hpp"
#include "i18n.hpp"

#include <commdlg.h>
#include <psapi.h>

#include <algorithm>
#include <set>

#include "controller.hpp"
#include "resource.h"

namespace bgtv::app {
namespace {

std::wstring get_text(HWND d, int id) {
    HWND h = GetDlgItem(d, id);
    int n = GetWindowTextLengthW(h);
    std::wstring s(static_cast<size_t>(n) + 1, L'\0');
    GetWindowTextW(h, s.data(), n + 1);
    s.resize(static_cast<size_t>(n));
    return s;
}
std::wstring to_crlf(const std::wstring& s) {
    std::wstring o;
    for (wchar_t c : s) {
        if (c == L'\n') o += L"\r\n";
        else o.push_back(c);
    }
    return o;
}
std::wstring from_crlf(const std::wstring& s) {
    std::wstring o;
    for (wchar_t c : s)
        if (c != L'\r') o.push_back(c);
    return o;
}
void combo(HWND d, int id, std::initializer_list<const wchar_t*> items, int sel) {
    HWND h = GetDlgItem(d, id);
    for (auto* i : items) SendMessageW(h, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(i));
    SendMessageW(h, CB_SETCURSEL, sel, 0);
}
int combo_sel(HWND d, int id) { return static_cast<int>(SendDlgItemMessageW(d, id, CB_GETCURSEL, 0, 0)); }
int tri(const std::optional<bool>& b) { return !b ? 0 : (*b ? 1 : 2); }
std::optional<bool> from_tri(int i) { return i == 1 ? std::optional<bool>(true) : i == 2 ? std::optional<bool>(false) : std::nullopt; }

// ---- macro ----------------------------------------------------------------------------------
// Dialog templates are authored in Vietnamese (app.rc): translate caption and every child text.
void translate_dialog_impl(HWND d) {
    auto fix = [](HWND h) {
        wchar_t buf[512] = {};
        GetWindowTextW(h, buf, 512);
        if (!buf[0]) return;
        const wchar_t* t = TR(buf);
        if (t != buf) SetWindowTextW(h, t);
    };
    fix(d);
    EnumChildWindows(d, [](HWND c, LPARAM) -> BOOL {
        wchar_t cls[32] = {};
        GetClassNameW(c, cls, 32);
        if (lstrcmpiW(cls, L"Edit") != 0 && lstrcmpiW(cls, L"ComboBox") != 0) {  // never touch user text
            wchar_t buf[512] = {};
            GetWindowTextW(c, buf, 512);
            if (buf[0]) {
                const wchar_t* t = TR(buf);
                if (t != buf) SetWindowTextW(c, t);
            }
        }
        return TRUE;
    }, 0);
}
INT_PTR CALLBACK macro_proc(HWND d, UINT m, WPARAM wp, LPARAM lp) {
    auto* row = reinterpret_cast<MacroRow*>(GetWindowLongPtrW(d, DWLP_USER));
    auto& c = controller();
    switch (m) {
        case WM_INITDIALOG: {
            translate_dialog_impl(d);
            SetWindowLongPtrW(d, DWLP_USER, lp);
            row = reinterpret_cast<MacroRow*>(lp);
            SetDlgItemTextW(d, IDC_ALIAS, row->alias.c_str());
            SetDlgItemTextW(d, IDC_EXPANSION, to_crlf(row->expansion).c_str());
            HWND sc = GetDlgItem(d, IDC_SCOPE);
            SendMessageW(sc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(TR(L"Toàn cục (mọi ứng dụng)")));
            int sel = 0;
            for (size_t i = 0; i < c.st.profiles.size(); ++i) {
                std::wstring label = TR(L"Ứng dụng: ") + c.st.profiles[i].p.display_name;
                SendMessageW(sc, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
                if (c.st.profiles[i].p.id == row->profile_id) sel = static_cast<int>(i) + 1;
            }
            SendMessageW(sc, CB_SETCURSEL, sel, 0);
            combo(d, IDC_CASE, {TR(L"Giữ nguyên nội dung đã lưu (vn → Việt Nam)"), TR(L"Thích nghi theo cách viết hoa của từ gõ tắt")}, row->adapt_case ? 1 : 0);
            CheckDlgButton(d, IDC_CASESENS, row->case_sensitive ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(d, IDC_TRIG_SPACE, (row->trigger_mask & 1) ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(d, IDC_TRIG_ENTER, (row->trigger_mask & 2) ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(d, IDC_TRIG_TAB, (row->trigger_mask & 4) ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(d, IDC_TRIG_PUNCT, (row->trigger_mask & 8) ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(d, IDC_ENABLED, row->enabled ? BST_CHECKED : BST_UNCHECKED);
            SetDlgItemTextW(d, IDC_DESC, row->description.c_str());
            return TRUE;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK) {
                MacroRow r = *row;
                r.alias = get_text(d, IDC_ALIAS);
                r.expansion = from_crlf(get_text(d, IDC_EXPANSION));
                int sc = combo_sel(d, IDC_SCOPE);
                r.profile_id = sc <= 0 ? std::string() : c.st.profiles[static_cast<size_t>(sc - 1)].p.id;
                r.adapt_case = combo_sel(d, IDC_CASE) == 1;
                r.case_sensitive = IsDlgButtonChecked(d, IDC_CASESENS) == BST_CHECKED;
                r.trigger_mask = (IsDlgButtonChecked(d, IDC_TRIG_SPACE) ? 1u : 0u) | (IsDlgButtonChecked(d, IDC_TRIG_ENTER) ? 2u : 0u) |
                                 (IsDlgButtonChecked(d, IDC_TRIG_TAB) ? 4u : 0u) | (IsDlgButtonChecked(d, IDC_TRIG_PUNCT) ? 8u : 0u);
                if (!r.trigger_mask) {
                    SetDlgItemTextW(d, IDC_ERROR, TR(L"Chọn ít nhất một phím kích hoạt."));
                    return TRUE;
                }
                r.enabled = IsDlgButtonChecked(d, IDC_ENABLED) == BST_CHECKED;
                r.description = get_text(d, IDC_DESC);
                std::wstring err = validate_alias(r.alias);
                if (err.empty()) err = validate_expansion(r.expansion);
                if (!err.empty()) {
                    SetDlgItemTextW(d, IDC_ERROR, err.c_str());
                    return TRUE;
                }
                // Modal save: wait briefly for the single DB writer so duplicates are reported inline.
                DbResult res;
                c.db.run_sync([&](Database& db) { res = db.save_macro(r); });
                if (!res.ok()) {
                    SetDlgItemTextW(d, IDC_ERROR, res.message.c_str());
                    return TRUE;
                }
                *row = r;
                EndDialog(d, IDOK);
                return TRUE;
            }
            if (LOWORD(wp) == IDCANCEL) {
                EndDialog(d, IDCANCEL);
                return TRUE;
            }
            break;
        default: break;
    }
    return FALSE;
}

// ---- profile --------------------------------------------------------------------------------
INT_PTR CALLBACK profile_proc(HWND d, UINT m, WPARAM wp, LPARAM lp) {
    auto* row = reinterpret_cast<ProfileRow*>(GetWindowLongPtrW(d, DWLP_USER));
    switch (m) {
        case WM_INITDIALOG: {
            translate_dialog_impl(d);
            SetWindowLongPtrW(d, DWLP_USER, lp);
            row = reinterpret_cast<ProfileRow*>(lp);
            const auto& p = row->p;
            SetDlgItemTextW(d, IDC_P_NAME, p.display_name.c_str());
            combo(d, IDC_P_MATCHKIND, {TR(L"Tên file EXE"), TR(L"Đường dẫn đầy đủ"), L"Package family"}, static_cast<int>(p.match_kind));
            SetDlgItemTextW(d, IDC_P_MATCH, p.match_value.c_str());
            CheckDlgButton(d, IDC_P_ENABLED, p.enabled ? BST_CHECKED : BST_UNCHECKED);
            CheckDlgButton(d, IDC_P_EXCLUDE, p.exclude_input ? BST_CHECKED : BST_UNCHECKED);
            combo(d, IDC_P_VN, {TR(L"Kế thừa mặc định"), TR(L"Bật"), TR(L"Tắt")}, tri(p.vietnamese_enabled));
            int ms = !p.method ? 0 : (*p.method == Method::Telex ? 1 : *p.method == Method::Vni ? 2 : *p.method == Method::SimpleTelex ? 3 : 4);
            combo(d, IDC_P_METHOD, {TR(L"Kế thừa mặc định"), L"Telex", L"VNI", L"Simple Telex", L"VIQR"}, ms);
            combo(d, IDC_P_TEACHER, {TR(L"Kế thừa mặc định"), TR(L"Bật"), TR(L"Tắt")}, tri(p.teacher_enabled));
            combo(d, IDC_P_MACRO, {TR(L"Kế thừa mặc định"), TR(L"Bật"), TR(L"Tắt")}, tri(p.macro_enabled));
            combo(d, IDC_P_SPEECH, {TR(L"Kế thừa mặc định"), TR(L"Bật"), TR(L"Tắt")}, tri(p.speech_enabled));
            combo(d, IDC_P_REOPEN, {TR(L"Kế thừa mặc định"), TR(L"Bật"), TR(L"Tắt")}, tri(p.reopen_previous));
            combo(d, IDC_P_ADAPTER,
                  {TR(L"Tự động (TSF đã kiểm chứng)"), L"TSF", TR(L"Hook tương thích — chưa khả dụng trong bản này"), TR(L"Soạn nổi (sao chép thủ công)"), TR(L"Tắt bộ gõ")},
                  static_cast<int>(p.adapter_mode));
            SetDlgItemInt(d, IDC_P_DELAY, static_cast<UINT>(p.compatibility_delay_ms), FALSE);
            SetDlgItemTextW(d, IDC_P_NOTES, p.notes.c_str());
            return TRUE;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == IDC_P_BROWSE) {
                std::wstring path;
                if (pick_file(d, false, TR(L"Ứng dụng (*.exe)\0*.exe\0"), L"exe", path)) {
                    SetDlgItemTextW(d, IDC_P_MATCH, path.c_str());
                    SendDlgItemMessageW(d, IDC_P_MATCHKIND, CB_SETCURSEL, 0, 0);
                    std::wstring name = path.substr(path.find_last_of(L'\\') + 1);
                    SetDlgItemTextW(d, IDC_P_MATCH, name.c_str());
                    if (get_text(d, IDC_P_NAME).empty()) SetDlgItemTextW(d, IDC_P_NAME, name.c_str());
                }
                return TRUE;
            }
            if (LOWORD(wp) == IDOK) {
                ProfileRow r = *row;
                auto& p = r.p;
                p.display_name = get_text(d, IDC_P_NAME);
                p.match_kind = static_cast<MatchKind>(std::max(0, combo_sel(d, IDC_P_MATCHKIND)));
                p.match_value = get_text(d, IDC_P_MATCH);
                p.enabled = IsDlgButtonChecked(d, IDC_P_ENABLED) == BST_CHECKED;
                p.exclude_input = IsDlgButtonChecked(d, IDC_P_EXCLUDE) == BST_CHECKED;
                p.vietnamese_enabled = from_tri(combo_sel(d, IDC_P_VN));
                int ms = combo_sel(d, IDC_P_METHOD);
                p.method = ms == 1 ? std::optional<Method>(Method::Telex) : ms == 2 ? std::optional<Method>(Method::Vni)
                         : ms == 3 ? std::optional<Method>(Method::SimpleTelex) : ms == 4 ? std::optional<Method>(Method::Viqr) : std::nullopt;
                p.teacher_enabled = from_tri(combo_sel(d, IDC_P_TEACHER));
                p.macro_enabled = from_tri(combo_sel(d, IDC_P_MACRO));
                p.speech_enabled = from_tri(combo_sel(d, IDC_P_SPEECH));
                p.reopen_previous = from_tri(combo_sel(d, IDC_P_REOPEN));
                int ad = combo_sel(d, IDC_P_ADAPTER);
                if (ad == 2) {
                    SetDlgItemTextW(d, IDC_P_ERROR, TR(L"Hook tương thích chưa khả dụng trong bản này. Hãy dùng TSF hoặc Soạn nổi."));
                    return TRUE;
                }
                p.adapter_mode = static_cast<AdapterMode>(std::max(0, ad));
                BOOL ok = FALSE;
                p.compatibility_delay_ms = static_cast<int>(GetDlgItemInt(d, IDC_P_DELAY, &ok, FALSE));
                p.notes = get_text(d, IDC_P_NOTES);
                DbResult res;
                controller().db.run_sync([&](Database& db) { res = db.save_profile(r); });
                if (!res.ok()) {
                    SetDlgItemTextW(d, IDC_P_ERROR, res.message.c_str());
                    return TRUE;
                }
                *row = r;
                EndDialog(d, IDOK);
                return TRUE;
            }
            if (LOWORD(wp) == IDCANCEL) {
                EndDialog(d, IDCANCEL);
                return TRUE;
            }
            break;
        default: break;
    }
    return FALSE;
}

INT_PTR CALLBACK import_proc(HWND d, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
        case WM_INITDIALOG: {
            translate_dialog_impl(d);
            const auto* pv = reinterpret_cast<const ImportPreview*>(lp);
            std::wstring s = TR(L"Sẽ thêm: ") + std::to_wstring(pv->adds) + TR(L" mục\r\nTrùng với mục đã có: ") + std::to_wstring(pv->duplicates) +
                             TR(L" mục\r\nLỗi (sẽ bỏ qua): ") + std::to_wstring(pv->errors) + TR(L" mục\r\n\r\n");
            int shown = 0;
            for (const auto& it : pv->items) {
                if (shown++ > 200) {
                    s += TR(L"…\r\n");
                    break;
                }
                const wchar_t* tag = it.kind == ImportItem::Kind::Add ? TR(L"[thêm] ") : it.kind == ImportItem::Kind::Duplicate ? TR(L"[trùng] ") : TR(L"[lỗi] ");
                s += tag + it.row.alias.substr(0, 64) + TR(L" → ") + it.row.expansion.substr(0, 60);
                if (!it.problem.empty()) s += L"  (" + it.problem + L")";
                s += L"\r\n";
            }
            SetDlgItemTextW(d, IDC_I_SUMMARY, s.c_str());
            CheckDlgButton(d, IDC_I_SKIP, BST_CHECKED);
            if (pv->adds + pv->duplicates == 0) EnableWindow(GetDlgItem(d, IDOK), FALSE);
            return TRUE;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK) EndDialog(d, IsDlgButtonChecked(d, IDC_I_REPLACE) ? 2 : 1);
            else if (LOWORD(wp) == IDCANCEL) EndDialog(d, 0);
            return TRUE;
        default: break;
    }
    return FALSE;
}

INT_PTR CALLBACK apps_proc(HWND d, UINT m, WPARAM wp, LPARAM lp) {
    auto fill = [d] {
        HWND l = GetDlgItem(d, IDC_A_LIST);
        SendMessageW(l, LB_RESETCONTENT, 0, 0);
        for (auto& p : running_app_paths()) SendMessageW(l, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(p.c_str()));
    };
    switch (m) {
        case WM_INITDIALOG:
            translate_dialog_impl(d);
            SetWindowLongPtrW(d, DWLP_USER, lp);
            fill();
            return TRUE;
        case WM_COMMAND:
            if (LOWORD(wp) == IDC_A_REFRESH) fill();
            else if (LOWORD(wp) == IDOK || (LOWORD(wp) == IDC_A_LIST && HIWORD(wp) == LBN_DBLCLK)) {
                HWND l = GetDlgItem(d, IDC_A_LIST);
                int i = static_cast<int>(SendMessageW(l, LB_GETCURSEL, 0, 0));
                if (i < 0) return TRUE;
                int n = static_cast<int>(SendMessageW(l, LB_GETTEXTLEN, i, 0));
                std::wstring s(static_cast<size_t>(n) + 1, L'\0');
                SendMessageW(l, LB_GETTEXT, i, reinterpret_cast<LPARAM>(s.data()));
                s.resize(static_cast<size_t>(n));
                *reinterpret_cast<std::wstring*>(GetWindowLongPtrW(d, DWLP_USER)) = s;
                EndDialog(d, IDOK);
            } else if (LOWORD(wp) == IDCANCEL) {
                EndDialog(d, IDCANCEL);
            }
            return TRUE;
        default: break;
    }
    return FALSE;
}

}  // namespace

std::vector<std::wstring> running_app_paths() {
    std::set<std::wstring> seen;
    std::vector<std::wstring> out;
    EnumWindows(
        [](HWND h, LPARAM lp) -> BOOL {
            if (!IsWindowVisible(h) || GetWindow(h, GW_OWNER)) return TRUE;
            DWORD pid = 0;
            GetWindowThreadProcessId(h, &pid);
            if (pid == GetCurrentProcessId()) return TRUE;
            HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (!p) return TRUE;
            wchar_t path[MAX_PATH * 2];
            DWORD n = ARRAYSIZE(path);
            if (QueryFullProcessImageNameW(p, 0, path, &n)) reinterpret_cast<std::set<std::wstring>*>(lp)->insert(path);
            CloseHandle(p);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&seen));
    out.assign(seen.begin(), seen.end());
    return out;
}

bool edit_macro_dialog(HWND parent, MacroRow& row) {
    return DialogBoxParamW(controller().inst, MAKEINTRESOURCEW(IDD_MACRO), parent, macro_proc, reinterpret_cast<LPARAM>(&row)) == IDOK;
}
bool edit_profile_dialog(HWND parent, ProfileRow& row) {
    return DialogBoxParamW(controller().inst, MAKEINTRESOURCEW(IDD_PROFILE), parent, profile_proc, reinterpret_cast<LPARAM>(&row)) == IDOK;
}
int import_dialog(HWND parent, const ImportPreview& pv) {
    return static_cast<int>(DialogBoxParamW(controller().inst, MAKEINTRESOURCEW(IDD_IMPORT), parent, import_proc,
                                            reinterpret_cast<LPARAM>(&pv)));
}
bool pick_running_app(HWND parent, std::wstring& path) {
    return DialogBoxParamW(controller().inst, MAKEINTRESOURCEW(IDD_APPS), parent, apps_proc, reinterpret_cast<LPARAM>(&path)) == IDOK;
}
bool pick_file(HWND parent, bool save, const wchar_t* filter, const wchar_t* def_ext, std::wstring& path) {
    wchar_t buf[MAX_PATH * 2] = {};
    if (!path.empty()) lstrcpynW(buf, path.c_str(), ARRAYSIZE(buf));
    OPENFILENAMEW of{sizeof of};
    of.hwndOwner = parent;
    of.lpstrFilter = filter;
    of.lpstrFile = buf;
    of.nMaxFile = ARRAYSIZE(buf);
    of.lpstrDefExt = def_ext;
    of.Flags = OFN_NOCHANGEDIR | (save ? OFN_OVERWRITEPROMPT : (OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST));
    BOOL ok = save ? GetSaveFileNameW(&of) : GetOpenFileNameW(&of);
    if (ok) path = buf;
    return ok != FALSE;
}

void translate_dialog(HWND d) { translate_dialog_impl(d); }

}  // namespace bgtv::app
