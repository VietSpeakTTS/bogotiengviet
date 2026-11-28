#pragma once
#include <windows.h>

#include <map>
#include <set>
#include <string>
#include <vector>

#include "bgtv/input_engine.hpp"
#include "teacher_painter.hpp"
#include "ui_kit.hpp"

namespace bgtv::app {

enum Page { kHome = 0, kTyping, kLearn, kMacros, kApps, kSettings, kCapture };

class MainWindow {
public:
    bool create(HINSTANCE inst, bool show);
    void show_page(int page, int section = -1);
    void bring_to_front();
    void refresh();  // state changed: relayout + repaint
    void open_profile_for_foreground(HWND fg);
    void show_apps_hint();
    void draw_lesson_item(const DRAWITEMSTRUCT* di);  // Ctrl+Alt+U notice when opening the Ứng dụng tab
    void show_composer();
    void reset_natives();  // language switch: recreate native controls (combo items, columns, texts)
    HWND hwnd() const { return hwnd_; }

private:
    static LRESULT CALLBACK wndproc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle(UINT, WPARAM, LPARAM);
    void layout();
    void paint();
    float dip(int px) const { return px * 96.f / static_cast<float>(dpi_); }
    int px(float d) const { return static_cast<int>(d * static_cast<float>(dpi_) / 96.f + 0.5f); }
    int hit(float x, float y) const;
    void activate(int idx);
    void on_command(int id, int code, HWND ctl);
    void on_notify(NMHDR* nm);
    void update_fonts();

    // layout helpers (page coordinates in DIP; y is relative to content top before scrolling)
    ui::Widget& add(ui::Kind k, float x, float y, float w, float h, const std::wstring& text = {});
    ui::Widget& label(float x, float y, float w, float h, const std::wstring& t, float size = 14, bool bold = false,
                      UINT32 c = ui::color::kText);
    ui::Widget& check(float x, float y, float w, const std::wstring& t, bool on, std::function<void()> fn,
                      const std::wstring& sub = {}, bool enabled = true);
    ui::Widget& radio(float x, float y, float w, const std::wstring& t, bool on, std::function<void()> fn,
                      const std::wstring& sub = {}, bool enabled = true);
    ui::Widget& button(float x, float y, float w, const std::wstring& t, std::function<void()> fn, bool primary = true,
                       bool enabled = true);
    HWND native(const std::string& key, const wchar_t* cls, DWORD style, float x, float y, float w, float h,
                DWORD ex = 0, const wchar_t* text = L"");
    int native_id(const std::string& key);
    std::wstring native_text(const std::string& key);

    void build_chrome();
    void build_home(float top);
    void build_typing(float top);
    void build_learn(float top);
    void build_macros(float top);
    void build_apps(float top);
    void build_settings(float top);
    void capture_command(const std::string& key, int code);
    void capture_hscroll(HWND ctl);
    void settings_general(float x, float y, float w, float& yy);
    void settings_speech(float x, float y, float w, float& yy);
    void settings_compat(float x, float y, float w, float& yy);
    void settings_convert(float x, float y, float w, float& yy);
    void settings_backup(float x, float y, float w, float& yy);
    void settings_diag(float x, float y, float w, float& yy);
    void settings_about(float x, float y, float w, float& yy);
    void settings_capture(float x, float y, float w, float& yy);
    void fill_macro_list();
    void fill_profile_list();
    void update_home_chips();
    void lesson_changed();
    void evaluate_lesson(bool finishing);
    void finish_lesson();
    void reset_lesson();
    float build_teacher_style(float y);
    void set_style(const TeacherStyle& s);
    void on_hscroll(HWND ctl);
    void style_command(const std::string& key, int code);
    void message(const std::wstring& text, UINT icon = MB_ICONINFORMATION);
    bool confirm(const std::wstring& text);

    HWND hwnd_ = nullptr;
    HINSTANCE inst_ = nullptr;
    UINT dpi_ = 96;
    ui::Renderer r_;
    HFONT font_ = nullptr, font_big_ = nullptr, font_small_ = nullptr;
    int page_ = kHome;
    int section_ = 0;
    float scroll_ = 0, content_h_ = 0, view_h_ = 0;
    float content_top_ = 0, footer_h_ = 36;
    std::vector<ui::Widget> chrome_, widgets_;
    int footer_link_ = -1;  // index in chrome_ of the footer website link
    int hover_ = -1, pressed_ = -1, focus_ = -1;  // indices: chrome < 1000 <= page
    bool tracking_ = false;
    std::map<std::string, HWND> natives_;
    std::map<std::string, int> native_ids_;
    std::set<std::string> used_;
    int next_id_ = 2000;

    // page state
    std::vector<bgtv::win::TeacherCell> home_cells_;  // Gõ thử suggestions (shared teacher painter)
    std::wstring macro_search_;
    int macro_filter_ = 0;  // 0 all, 1 global, 2 per-app
    std::vector<int> macro_rows_;  // listview row -> index into state.macros
    int lesson_ = 0;
    int learn_tab_ = 0;  // Tập gõ: 0 luyện gõ, 1 cài đặt
    bool lesson_running_ = false, lesson_done_ = false;
    ULONGLONG lesson_start_ = 0;
    std::wstring lesson_result_;
    int lesson_mistakes_ = 0;
    std::map<size_t, std::u32string> lesson_counted_;  // position -> wrong grapheme already penalised
    std::vector<uint8_t> lesson_status_;              // per target grapheme: 0 pending 1 ok 2 wrong 3 typing
    SYSTEMTIME lesson_wall_{};
    ULONGLONG lesson_elapsed_ = 0;
    std::wstring speech_key_input_;
    std::wstring convert_status_;
    bool shown_tray_notice_ = false;
    HWND composer_ = nullptr;
    bgtv::win::TeacherPainter painter_;
};

MainWindow& main_window();

}  // namespace bgtv::app
