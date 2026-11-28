#pragma once
#include <windows.h>

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

#include "db.hpp"
#include "speech.hpp"
#include "tsf_bridge.hpp"

namespace bgtv::app {

inline constexpr UINT WM_APP_UI_TASK = WM_APP + 1;   // lParam: std::function<void()>* to run on UI thread
inline constexpr UINT WM_APP_TRAY = WM_APP + 2;
inline constexpr UINT WM_APP_ACTIVATE = WM_APP + 3;
inline constexpr UINT WM_APP_STATE = WM_APP + 4;     // state changed -> refresh views

// Single SQLite writer thread. Tasks run in order; completions are marshalled to the UI thread.
class DbWorker {
public:
    void start(HWND notify);
    void stop();
    void post(std::function<void(Database&)> task);
    void run_sync(std::function<void(Database&)> task);
    void ui(std::function<void()> fn);  // queue a UI-thread callback
private:
    void loop();
    Database db_;
    HWND notify_ = nullptr;
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<std::function<void(Database&)>> q_;
    std::thread th_;
    bool stop_ = false;
};

struct AppState {
    EngineOptions opts;
    TeacherStyle teacher_style;  // loaded once; the TIP reads it from the snapshot, never per key
    GeneralSettings general;
    SpeechProviderRow speech;
    std::vector<MacroRow> macros;
    std::vector<ProfileRow> profiles;
    std::vector<LessonStat> lessons;
    std::uint64_t generation = 1;
    std::wstring db_error;
    std::wstring speech_status = L"Chưa cấu hình";
    SpeechState speech_state = SpeechState::NotConfigured;
    TipStatus tip;
    std::wstring db_path;
};

class Controller {
public:
    bool init(HINSTANCE inst, HWND broker_hwnd);
    void shutdown();  // "Thoát hoàn toàn"

    AppState st;
    DbWorker db;
    TsfBridge tsf;
    SpeechService speech;
    std::function<void()> on_changed;  // UI refresh
    std::function<void()> show_home;
    std::function<void(int)> show_page;
    std::function<void(int)> show_settings;  // section index in Cài đặt
    std::function<void()> show_about;
    std::function<void()> on_language_changed;  // UI rebuilds native controls with the new language

    // Commands (UI thread)
    void set_options(const EngineOptions& o);
    void set_vietnamese(bool vn, bool from_tip = false);
    void save_general(const GeneralSettings& g);
    void save_teacher_style(const TeacherStyle& s);
    void save_macro(MacroRow row, std::function<void(DbResult)> done);
    void delete_macro(const std::string& id);
    void set_macro_enabled(const std::string& id, bool on);
    void save_profile(ProfileRow row, std::function<void(DbResult)> done);
    void delete_profile(const std::string& id);
    void save_speech(const SpeechProviderRow& row, const std::wstring* new_key, std::function<void(DbResult)> done);
    void record_lesson(const std::string& id, double acc, double wpm);
    void refresh_tip_status();
    void reload_all();
    void publish();
    void on_copydata(const COPYDATASTRUCT* cds);

    // Tray
    void tray_add();
    void tray_update();
    void tray_remove();
    void tray_menu(HWND owner);
    std::wstring tray_tip() const;
    void restart(HWND owner);
    void notify(const std::wstring& title, const std::wstring& text);
    void apply_startup(bool on);

    HINSTANCE inst = nullptr;
    HWND broker = nullptr;
    HICON app_icon = nullptr;
    bool exiting = false;

private:
    bool tray_added_ = false;
};

Controller& controller();

}  // namespace bgtv::app
