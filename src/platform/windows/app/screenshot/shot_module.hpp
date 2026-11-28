#pragma once
// ScreenshotModule: entry points (tray, settings tab, global hotkeys), settings cache
// (app_settings "screenshot.*"), palette repository cache, pin windows, output-job routing.
// Runs in bogotiengviet.exe only — never inside the TSF TIP.
#include <windows.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "../db.hpp"
#include "shot_core.hpp"
#include "shot_session.hpp"

namespace bgtv::shot {

inline constexpr int kHotkeyCapture = 2, kHotkeyQuick = 3;  // 1 = Ctrl+Alt+U (app profiles)
inline constexpr UINT WM_SHOT_SAVE_DONE = WM_APP + 40;      // wp: job, lp: SaveDone*
inline constexpr UINT WM_SHOT_OPEN = WM_APP + 41;            // broker message: wp = SessionMode (automation)
inline constexpr UINT WM_SHOT_QUERY = WM_APP + 42;           // broker message: test status query (see module.cpp)

struct SaveDone {
    std::uint64_t session = 0, job = 0;
    SaveOutcome outcome;
    std::wstring path;
};

struct HotkeyStatus {
    bool enabled = false, registered = false;
    std::wstring message;
};

class PinWindow;

class ScreenshotModule {
public:
    static ScreenshotModule& get();
    void init(HINSTANCE inst, HWND broker);
    void shutdown();

    void open(SessionMode mode);
    void open_after(SessionMode mode, UINT ms);  // e.g. after a menu has faded out
    void on_hotkey(int id);
    bool session_active() const { return session_ && !session_->closed(); }
    CaptureSession* session() { return session_active() ? session_.get() : nullptr; }
    void session_closed(CaptureSession* s);  // deferred destruction
    HWND msg_hwnd() const { return msg_; }

    const ScreenshotSettings& settings() const { return settings_; }
    void set_settings(const ScreenshotSettings& s);  // clamp, persist changed keys, re-register hotkeys
    const HotkeyStatus& capture_status() const { return capture_status_; }
    const HotkeyStatus& quick_status() const { return quick_status_; }
    static bool snipping_uses_printscreen();
    std::wstring save_dir() const;  // configured or Pictures\Screenshots
    std::wstring next_quick_path(ImageFormat f) const;

    // palette (cached; writes go through the single DB writer)
    const std::vector<app::PaletteColor>& palette() const { return palette_; }
    void palette_add(std::uint32_t rgb);
    void palette_rename(std::int64_t id, const std::wstring& name);
    void palette_delete(std::int64_t id);
    void palette_move(std::int64_t id, int delta);

    // pins
    bool create_pin(Raster r, POINT desktop_pos, std::wstring* error);
    void pin_closed(PinWindow* p);
    void close_all_pins();
    std::size_t pin_count() const { return pins_.size(); }
    std::vector<HWND> pin_windows() const;

    std::function<void()> on_changed;  // settings page refresh
    void notify(const std::wstring& title, const std::wstring& text);

private:
    static LRESULT CALLBACK msg_proc(HWND, UINT, WPARAM, LPARAM);
    void register_hotkeys();
    void reload_palette();
    HINSTANCE inst_ = nullptr;
    HWND broker_ = nullptr, msg_ = nullptr;
    ScreenshotSettings settings_;
    HotkeyStatus capture_status_, quick_status_;
    std::vector<app::PaletteColor> palette_;
    std::unique_ptr<CaptureSession> session_;
    std::vector<std::unique_ptr<CaptureSession>> graveyard_;
    std::vector<std::unique_ptr<PinWindow>> pins_;
    std::uint64_t next_session_ = 0;
};

// Text input box used for palette names (modal, Unicode, IME-capable EDIT).
bool prompt_text(HWND owner, const std::wstring& title, const std::wstring& label, std::wstring& value);
bool choose_save_path(HWND owner, ImageFormat def, const std::wstring& dir, const std::wstring& name, std::wstring& path, ImageFormat& fmt);

}  // namespace bgtv::shot
