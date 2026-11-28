#pragma once
// SQLite repository. One connection, used only on the DB worker thread (single writer).
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "bgtv/snapshot.hpp"

struct sqlite3;

namespace bgtv::app {

struct MacroRow {
    std::string id;
    std::string profile_id;  // empty = global
    std::wstring alias;
    std::wstring expansion;
    bool enabled = true;
    bool case_sensitive = false;
    bool adapt_case = false;  // case_policy 'adapt'
    unsigned trigger_mask = 1;
    std::wstring description;
    std::int64_t revision = 1;
};

struct ProfileRow {
    AppProfile p;
    std::int64_t revision = 1;
};

struct SpeechProviderRow {
    std::string id = "default";
    std::string kind = "sapi";  // sapi | http_gateway_v1
    std::wstring endpoint;
    std::wstring voice_id;
    double speed = 1.0;
    int volume = 100;
    std::wstring credential_ref;  // file name of DPAPI blob, never the key itself
    bool allow_local_http = false;
};

struct LessonStat {
    std::string lesson_id;
    double best_accuracy = 0, best_wpm = 0;
    int runs = 0;
};

enum class DbError { None, Duplicate, Invalid, NotFound, Busy, Corrupt, NewerSchema, Io };
struct DbResult {
    DbError error = DbError::None;
    std::wstring message;
    bool ok() const { return error == DbError::None; }
};

struct ImportItem {
    MacroRow row;
    enum class Kind { Add, Duplicate, Error } kind = Kind::Add;
    std::wstring problem;
    std::string existing_id;
};
struct ImportPreview {
    std::vector<ImportItem> items;
    int adds = 0, duplicates = 0, errors = 0;
};

inline constexpr int kSchemaVersion = 2;  // 1: bootstrap, 2: screenshot_palette_colors

struct PaletteColor {
    std::int64_t id = 0;
    std::wstring name;
    std::uint32_t rgb = 0;  // 0xRRGGBB
    int sort_order = 0;
};

struct GeneralSettings {
    bool start_with_windows = false;
    bool minimize_to_tray = true;
    bool tray_notice_shown = false;
    bool sound_on_toggle = false;
    bool notifications = true;
    ToggleHotkey toggle = ToggleHotkey::CtrlShift;
    bool first_run_done = false;
    bool apps_hint_hidden = false;  // "Không hiện lại" on the Ctrl+Alt+U notice
    std::string ui_language = "vi";  // i18n code: vi en zh es fr de pt ru ja ko id
};

class Database {
public:
    ~Database();
    DbResult open(const std::wstring& path);
    void close();
    bool is_open() const { return db_ != nullptr; }
    int schema_version();
    std::wstring path() const { return path_; }

    // Macros
    std::vector<MacroRow> list_macros();
    DbResult save_macro(MacroRow& row);  // insert (empty id) or update; validates & detects duplicates
    DbResult delete_macro(const std::string& id);
    DbResult set_macro_enabled(const std::string& id, bool on);
    // Profiles
    std::vector<ProfileRow> list_profiles();
    DbResult save_profile(ProfileRow& row);
    DbResult delete_profile(const std::string& id);
    // Settings
    EngineOptions load_engine_options();
    DbResult save_engine_options(const EngineOptions& o);
    GeneralSettings load_general();
    DbResult save_general(const GeneralSettings& g);
    TeacherStyle load_teacher_style();
    DbResult save_teacher_style(const TeacherStyle& s);
    SpeechProviderRow load_speech();
    DbResult save_speech(const SpeechProviderRow& s);
    // Screenshot palette + prefixed settings (screenshot.*)
    std::vector<PaletteColor> list_palette();
    DbResult add_palette_color(std::uint32_t rgb, const std::wstring& name, std::int64_t* id);  // Duplicate -> *id = existing
    DbResult rename_palette_color(std::int64_t id, const std::wstring& name);
    DbResult delete_palette_color(std::int64_t id);
    DbResult reorder_palette(const std::vector<std::int64_t>& ids_in_order);
    std::map<std::string, std::string> load_prefixed_settings(const char* prefix);
    DbResult save_settings_if_changed(const std::map<std::string, std::string>& kv);
    // Lessons
    std::vector<LessonStat> lesson_stats();
    DbResult record_lesson(const std::string& id, double accuracy, double wpm);
    DbResult clear_lessons();
    // Generation + snapshot
    std::uint64_t bump_generation();
    std::uint64_t generation();
    RuntimeSnapshot build_snapshot(std::uint64_t generation);
    // Backup / restore / import / export
    DbResult backup_to(const std::wstring& dest);
    static DbResult verify_file(const std::wstring& path, int* version, std::int64_t* macro_count);
    DbResult restore_from(const std::wstring& src, const std::wstring& safety_copy);
    std::string export_macros_json();
    ImportPreview preview_import(const std::string& utf8, bool is_json);
    DbResult commit_import(const ImportPreview& p, bool replace_duplicates, int* applied);
    DbResult reset_settings();
    DbResult delete_all_user_data();

private:
    DbResult migrate();
    DbResult exec(const char* sql);
    DbResult set_setting(const char* key, const std::string& json);
    std::optional<std::string> get_setting(const char* key);
    DbResult fail(int rc, const wchar_t* what);
    sqlite3* db_ = nullptr;
    std::wstring path_;
};

std::wstring nfc(const std::wstring& s);  // full Unicode NFC via NormalizeString
std::wstring make_alias_key(const std::wstring& alias);
std::string new_id();
std::int64_t now_ms();
std::wstring validate_alias(const std::wstring& alias);      // empty = ok, else message
std::wstring validate_expansion(const std::wstring& exp);

}  // namespace bgtv::app
