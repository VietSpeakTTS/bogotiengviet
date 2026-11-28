#include "controller.hpp"
#include "i18n.hpp"

#include <shellapi.h>

#include "../common/bgtv_win.h"
#include "resource.h"
#include "screenshot/shot_module.hpp"
#include "../common/app_info.hpp"
#include "website.hpp"

namespace bgtv::app {
using namespace bgtv::win;

Controller& controller() {
    static Controller c;
    return c;
}

// ---- DbWorker -------------------------------------------------------------------------------
void DbWorker::start(HWND notify) {
    notify_ = notify;
    th_ = std::thread([this] { loop(); });
}
void DbWorker::stop() {
    {
        std::lock_guard<std::mutex> g(m_);
        stop_ = true;
    }
    cv_.notify_all();
    if (th_.joinable()) th_.join();
}
void DbWorker::post(std::function<void(Database&)> t) {
    std::lock_guard<std::mutex> g(m_);
    q_.push_back(std::move(t));
    cv_.notify_one();
}
void DbWorker::run_sync(std::function<void(Database&)> t) {
    std::mutex m;
    std::condition_variable cv;
    bool done = false;
    post([&](Database& d) {
        t(d);
        std::lock_guard<std::mutex> g(m);
        done = true;
        cv.notify_one();
    });
    std::unique_lock<std::mutex> lk(m);
    cv.wait(lk, [&] { return done; });
}
void DbWorker::ui(std::function<void()> fn) {
    auto* p = new std::function<void()>(std::move(fn));
    if (!PostMessageW(notify_, WM_APP_UI_TASK, 0, reinterpret_cast<LPARAM>(p))) delete p;
}
void DbWorker::loop() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    for (;;) {
        std::function<void(Database&)> t;
        {
            std::unique_lock<std::mutex> lk(m_);
            cv_.wait(lk, [&] { return stop_ || !q_.empty(); });
            if (q_.empty() && stop_) break;
            t = std::move(q_.front());
            q_.pop_front();
        }
        try {
            t(db_);
        } catch (...) {
        }
    }
    db_.close();
    CoUninitialize();
}

// ---- Controller -----------------------------------------------------------------------------
bool Controller::init(HINSTANCE hinst, HWND broker_hwnd) {
    inst = hinst;
    broker = broker_hwnd;
    app_icon = static_cast<HICON>(LoadImageW(inst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE | LR_SHARED));
    CreateDirectoryW(user_data_dir().c_str(), nullptr);
    for (const wchar_t* sub : {L"data", L"backups", L"logs", L"runtime", L"secrets"}) CreateDirectoryW(user_data_dir(sub).c_str(), nullptr);
    st.db_path = user_data_dir(L"data") + L"\\bogotiengviet.db";
    db.start(broker);
    db.run_sync([this](Database& d) {
        auto r = d.open(st.db_path);
        if (!r.ok()) {
            st.db_error = r.message;
            return;
        }
        st.opts = d.load_engine_options();
        st.general = d.load_general();
        st.teacher_style = d.load_teacher_style();
        st.speech = d.load_speech();
        st.macros = d.list_macros();
        st.profiles = d.list_profiles();
        st.lessons = d.lesson_stats();
        st.generation = d.bump_generation();
        auto snap = d.build_snapshot(st.generation);
        write_file_atomic(snapshot_path(), snapshot_to_json(snap));
    });
    tsf.init([this](bool vn) { set_vietnamese(vn, true); });
    tsf.publish(st.opts.vietnamese_enabled, true, st.generation);
    speech.start([this](SpeechState s, const std::wstring& m) {
        db.ui([this, s, m] {
            st.speech_state = s;
            st.speech_status = m;
            if (on_changed) on_changed();
        });
    });
    std::wstring key;
    load_secret(st.speech.credential_ref, key);
    speech.configure({st.speech.kind, st.speech.endpoint, st.speech.voice_id, st.speech.speed, st.speech.volume, st.speech.allow_local_http}, key);
    SecureZeroMemory(key.data(), key.size() * sizeof(wchar_t));
    st.speech_state = SpeechState::Ready;
    st.speech_status = st.speech.kind == "sapi" ? (list_vietnamese_sapi_voices().empty() ? TR(L"SAPI: chưa có giọng tiếng Việt") : TR(L"SAPI: sẵn sàng"))
                                               : (st.speech.endpoint.empty() ? TR(L"Chưa cấu hình") : TR(L"Gateway đã cấu hình"));
    if (st.speech.kind == "sapi" && list_vietnamese_sapi_voices().empty()) st.speech_state = SpeechState::NotConfigured;
    if (st.speech.kind != "sapi" && st.speech.endpoint.empty()) st.speech_state = SpeechState::NotConfigured;
    refresh_tip_status();
    tray_add();
    RegisterHotKey(broker, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'U');
    return st.db_error.empty();
}

void Controller::shutdown() {
    exiting = true;
    shot::ScreenshotModule::get().shutdown();  // cancels a session (no late output), closes pins, unregisters hotkeys
    UnregisterHotKey(broker, 1);
    // Order: stop accepting -> disabled generation -> cancel speech -> flush DB -> close broker.
    tsf.publish(st.opts.vietnamese_enabled, false, st.generation + 1);
    speech.stop();
    db.stop();
    tsf.shutdown();
    tray_remove();
}

void Controller::publish() {
    db.post([this](Database& d) {
        const auto gen = d.bump_generation();
        auto snap = d.build_snapshot(gen);
        const bool ok = write_file_atomic(snapshot_path(), snapshot_to_json(snap));
        auto macros = d.list_macros();
        auto profiles = d.list_profiles();
        db.ui([this, gen, ok, macros = std::move(macros), profiles = std::move(profiles)]() mutable {
            st.generation = gen;
            st.macros = std::move(macros);
            st.profiles = std::move(profiles);
            if (!ok) st.db_error = TR(L"Không ghi được snapshot cấu hình.");
            tsf.publish(st.opts.vietnamese_enabled, true, gen);
            tray_update();
            if (on_changed) on_changed();
        });
    });
}

void Controller::reload_all() {
    db.post([this](Database& d) {
        auto o = d.load_engine_options();
        auto g = d.load_general();
        auto ts = d.load_teacher_style();
        auto s = d.load_speech();
        auto l = d.lesson_stats();
        db.ui([this, o, g, ts, s, l] {
            st.opts = o;
            st.teacher_style = ts;
            st.general = g;
            st.speech = s;
            st.lessons = l;
            publish();
        });
    });
}

void Controller::set_options(const EngineOptions& o) {
    st.opts = o;
    db.post([o](Database& d) { d.save_engine_options(o); });
    publish();
    if (on_changed) on_changed();
}

void Controller::set_vietnamese(bool vn, bool from_tip) {
    if (st.opts.vietnamese_enabled == vn && !from_tip) return;
    st.opts.vietnamese_enabled = vn;
    auto o = st.opts;
    db.post([o](Database& d) { d.save_engine_options(o); });
    if (!from_tip) tsf.publish(vn, true, st.generation);
    if (st.general.sound_on_toggle) MessageBeep(vn ? MB_OK : MB_ICONASTERISK);
    tray_update();
    if (on_changed) on_changed();
}

void Controller::save_teacher_style(const TeacherStyle& s) {
    st.teacher_style = clamp_teacher_style(s);
    const TeacherStyle v = st.teacher_style;
    db.post([v](Database& d) { d.save_teacher_style(v); });
    publish();  // new generation -> TIPs reload the snapshot: effective immediately, no restart
}

void Controller::save_general(const GeneralSettings& g) {
    const bool startup_changed = g.start_with_windows != st.general.start_with_windows;
    const bool toggle_changed = g.toggle != st.general.toggle;
    const bool lang_changed = g.ui_language != st.general.ui_language;
    st.general = g;
    db.post([g](Database& d) { d.save_general(g); });
    if (startup_changed) apply_startup(g.start_with_windows);
    if (toggle_changed) publish();
    if (lang_changed) {
        i18n::set_lang(i18n::from_code(g.ui_language));
        tray_update();
        if (on_language_changed) on_language_changed();
    }
    if (on_changed) on_changed();
}

void Controller::save_macro(MacroRow row, std::function<void(DbResult)> done) {
    db.post([this, row, done](Database& d) mutable {
        auto r = d.save_macro(row);
        db.ui([this, r, done] {
            if (done) done(r);
            if (r.ok()) publish();
        });
    });
}
void Controller::delete_macro(const std::string& id) {
    db.post([this, id](Database& d) {
        d.delete_macro(id);
        db.ui([this] { publish(); });
    });
}
void Controller::set_macro_enabled(const std::string& id, bool on) {
    db.post([this, id, on](Database& d) {
        d.set_macro_enabled(id, on);
        db.ui([this] { publish(); });
    });
}
void Controller::save_profile(ProfileRow row, std::function<void(DbResult)> done) {
    db.post([this, row, done](Database& d) mutable {
        auto r = d.save_profile(row);
        db.ui([this, r, done] {
            if (done) done(r);
            if (r.ok()) publish();
        });
    });
}
void Controller::delete_profile(const std::string& id) {
    db.post([this, id](Database& d) {
        d.delete_profile(id);
        db.ui([this] { publish(); });
    });
}

void Controller::save_speech(const SpeechProviderRow& row, const std::wstring* new_key, std::function<void(DbResult)> done) {
    SpeechProviderRow r = row;
    if (new_key) {
        if (new_key->empty()) {
            delete_secret(r.credential_ref);
            r.credential_ref.clear();
        } else {
            r.credential_ref = L"speech-default.bin";
            if (!save_secret(r.credential_ref, *new_key)) {
                if (done) done({DbError::Io, TR(L"Không lưu được khóa bằng DPAPI.")});
                return;
            }
        }
    }
    st.speech = r;
    std::wstring key;
    load_secret(r.credential_ref, key);
    speech.configure({r.kind, r.endpoint, r.voice_id, r.speed, r.volume, r.allow_local_http}, key);
    SecureZeroMemory(key.data(), key.size() * sizeof(wchar_t));
    const bool ok_cfg = r.kind == "sapi" ? !list_vietnamese_sapi_voices().empty() : !r.endpoint.empty();
    st.speech_state = ok_cfg ? SpeechState::Ready : SpeechState::NotConfigured;
    st.speech_status = r.kind == "sapi" ? (ok_cfg ? TR(L"SAPI: sẵn sàng") : TR(L"SAPI: chưa có giọng tiếng Việt"))
                                        : (ok_cfg ? TR(L"Gateway đã cấu hình") : TR(L"Chưa cấu hình"));
    db.post([this, r, done](Database& d) {
        auto res = d.save_speech(r);
        db.ui([this, res, done] {
            if (done) done(res);
            if (on_changed) on_changed();
        });
    });
}

void Controller::record_lesson(const std::string& id, double acc, double wpm) {
    db.post([this, id, acc, wpm](Database& d) {
        d.record_lesson(id, acc, wpm);
        auto l = d.lesson_stats();
        db.ui([this, l] {
            st.lessons = l;
            if (on_changed) on_changed();
        });
    });
}

void Controller::refresh_tip_status() { st.tip = tsf.status(); }

void Controller::on_copydata(const COPYDATASTRUCT* cds) {
    if (!cds || cds->dwData != static_cast<ULONG_PTR>(IpcKind::SpeechCommit) || cds->cbData < sizeof(IpcHeader)) return;
    IpcHeader h;
    memcpy(&h, cds->lpData, sizeof h);
    if (h.magic != 0x56544742 || h.version != 1 || h.kind != static_cast<DWORD>(IpcKind::SpeechCommit)) return;
    if (h.length_chars == 0 || h.length_chars > kMaxIpcChars || cds->cbData != sizeof h + h.length_chars * sizeof(wchar_t)) return;
    if (!st.opts.speech_enabled || !st.opts.vietnamese_enabled || st.speech_state == SpeechState::NotConfigured) return;
    std::wstring text(reinterpret_cast<const wchar_t*>(static_cast<const BYTE*>(cds->lpData) + sizeof h), h.length_chars);
    // commit_id = (sender pid << 32) | per-session commit counter: unique per confirmed commit.
    speech.enqueue(h.commit_id, text);
}

// ---- tray -----------------------------------------------------------------------------------
void Controller::tray_add() {
    NOTIFYICONDATAW n{sizeof n};
    n.hWnd = broker;
    n.uID = 1;
    n.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    n.uCallbackMessage = WM_APP_TRAY;
    n.hIcon = app_icon;
    lstrcpynW(n.szTip, tray_tip().c_str(), ARRAYSIZE(n.szTip));
    tray_added_ = Shell_NotifyIconW(NIM_ADD, &n) != FALSE;
}
void Controller::tray_update() {
    if (!tray_added_) return;
    NOTIFYICONDATAW n{sizeof n};
    n.hWnd = broker;
    n.uID = 1;
    n.uFlags = NIF_TIP;
    lstrcpynW(n.szTip, tray_tip().c_str(), ARRAYSIZE(n.szTip));
    Shell_NotifyIconW(NIM_MODIFY, &n);
}
std::wstring Controller::tray_tip() const {
    // Short brand in the tray: "Én Key — Tiếng Việt · Telex" / "· VNI" / "Én Key — English".
    std::wstring t = std::wstring(AppInfo::BrandName) + TR(L" — ");
    if (!st.opts.vietnamese_enabled) return t + L"English";
    return t + TR(L"Tiếng Việt · ") + (st.opts.method == Method::Vni ? L"VNI" : st.opts.method == Method::Viqr ? L"VIQR" : L"Telex");
}

void Controller::tray_remove() {
    if (!tray_added_) return;
    NOTIFYICONDATAW n{sizeof n};
    n.hWnd = broker;
    n.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &n);
    tray_added_ = false;
}
void Controller::notify(const std::wstring& title, const std::wstring& text) {
    if (!tray_added_ || !st.general.notifications) return;
    NOTIFYICONDATAW n{sizeof n};
    n.hWnd = broker;
    n.uID = 1;
    n.uFlags = NIF_INFO;
    lstrcpynW(n.szInfoTitle, title.c_str(), ARRAYSIZE(n.szInfoTitle));
    lstrcpynW(n.szInfo, text.c_str(), ARRAYSIZE(n.szInfo));
    n.dwInfoFlags = NIIF_INFO | NIIF_NOSOUND;
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

void Controller::tray_menu(HWND owner) {
    auto& shots = shot::ScreenshotModule::get();
    const auto& ss = shots.settings();
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING, 1, (TR(L"Mở ") + std::wstring(AppInfo::ProductName)).c_str());
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING | (st.opts.vietnamese_enabled ? MF_CHECKED : 0), 2, TR(L"Bật tiếng Việt"));
    AppendMenuW(m, MF_STRING | (st.opts.method == Method::Telex ? MF_CHECKED : 0), 3, L"Telex");
    AppendMenuW(m, MF_STRING | (st.opts.method == Method::Vni ? MF_CHECKED : 0), 4, L"VNI");
    AppendMenuW(m, MF_STRING | (st.opts.teacher_enabled ? MF_CHECKED : 0), 10, TR(L"Gợi ý tập gõ"));
    AppendMenuW(m, MF_STRING | (st.opts.macro_enabled ? MF_CHECKED : 0), 11, TR(L"Gõ tắt"));
    AppendMenuW(m, MF_STRING | (st.opts.speech_enabled ? MF_CHECKED : 0), 12, TR(L"Phát âm (đọc sau phím Space)"));
    AppendMenuW(m, MF_STRING, 5, TR(L"Soạn nổi (sao chép Unicode)…"));
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    std::wstring cap = TR(L"Chụp ảnh màn hình");
    if (ss.capture_hotkey_enabled && !ss.capture_chord.empty()) cap += L"\t" + shot::format_chord(ss.capture_chord);
    AppendMenuW(m, MF_STRING, 6, cap.c_str());
    AppendMenuW(m, MF_STRING, 13, TR(L"Lấy mã màu"));
    const std::size_t pins = shots.pin_count();
    AppendMenuW(m, MF_STRING | (pins ? 0 : MF_GRAYED), 14, (TR(L"Đóng tất cả ảnh ghim (") + std::to_wstring(pins) + L")").c_str());
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, 15, TR(L"Cài đặt"));
    AppendMenuW(m, MF_STRING, 18, TR(L"Website chính thức"));
    AppendMenuW(m, MF_STRING, 16, (TR(L"Giới thiệu ") + std::wstring(AppInfo::BrandName)).c_str());
    AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(m, MF_STRING, 17, TR(L"Khởi động lại"));
    AppendMenuW(m, MF_STRING, 9, TR(L"Thoát hoàn toàn"));
    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(owner);
    int cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0, owner, nullptr);
    DestroyMenu(m);
    switch (cmd) {
        case 1: if (show_home) show_home(); break;
        case 2: set_vietnamese(!st.opts.vietnamese_enabled); break;
        case 3: { auto o = st.opts; o.method = Method::Telex; set_options(o); break; }
        case 4: { auto o = st.opts; o.method = Method::Vni; set_options(o); break; }
        case 10: { auto o = st.opts; o.teacher_enabled = !o.teacher_enabled; set_options(o); break; }
        case 11: { auto o = st.opts; o.macro_enabled = !o.macro_enabled; set_options(o); break; }
        case 12:
            if (!st.opts.speech_enabled && st.speech_state == SpeechState::NotConfigured) {
                if (show_settings) show_settings(1);  // no provider yet: open Cài đặt › Giọng nói
            } else {
                auto o = st.opts;
                o.speech_enabled = !o.speech_enabled;
                if (!o.speech_enabled) speech.cancel_all();
                set_options(o);
            }
            break;
        case 5: if (show_page) show_page(-1); break;
        case 6: shots.open_after(shot::SessionMode::Normal, 200); break;  // let the menu fade out first
        case 13: shots.open_after(shot::SessionMode::ColorPick, 200); break;
        case 14: shots.close_all_pins(); break;
        case 15: if (show_settings) show_settings(0); break;
        case 18: OpenOfficialWebsite(owner); break;
        case 16: if (show_about) show_about(); break;
        case 17: restart(owner); break;
        case 9: PostMessageW(owner, WM_COMMAND, 0xBEEF, 0); break;
        default: break;
    }
}

void Controller::restart(HWND owner) {
    // Start a new instance that waits for this process to exit (single-instance mutex), then exit cleanly.
    wchar_t exe[MAX_PATH * 2] = {};
    GetModuleFileNameW(nullptr, exe, ARRAYSIZE(exe));
    std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --background --restart-wait=" + std::to_wstring(GetCurrentProcessId());
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        PostMessageW(owner, WM_COMMAND, 0xBEEF, 0);
    }
}
void Controller::apply_startup(bool on) {
    HKEY k = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k,
                        nullptr) != ERROR_SUCCESS)
        return;
    if (on) {
        wchar_t exe[MAX_PATH * 2] = {};
        GetModuleFileNameW(nullptr, exe, ARRAYSIZE(exe));
        std::wstring v = L"\"" + std::wstring(exe) + L"\" --background";
        RegSetValueExW(k, L"BoGoTiengViet", 0, REG_SZ, reinterpret_cast<const BYTE*>(v.c_str()), static_cast<DWORD>((v.size() + 1) * 2));
    } else {
        RegDeleteValueW(k, L"BoGoTiengViet");
    }
    RegCloseKey(k);
}

}  // namespace bgtv::app
