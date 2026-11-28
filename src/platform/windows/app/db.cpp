#include "db.hpp"
#include "i18n.hpp"

#include <windows.h>
#include <objbase.h>

#include <random>

#include "json.hpp"
#include "schema_sql.h"
#include "sqlite3.h"

namespace bgtv::app {
namespace {

std::string u8(const std::wstring& w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
    return s;
}
std::wstring wz(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return {};
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
    return w;
}

class Stmt {
public:
    Stmt(sqlite3* db, const char* sql) { rc_ = sqlite3_prepare_v2(db, sql, -1, &s_, nullptr); }
    ~Stmt() { sqlite3_finalize(s_); }
    bool ok() const { return rc_ == SQLITE_OK && s_; }
    Stmt& bind(int i, const std::string& v) { sqlite3_bind_text(s_, i, v.c_str(), (int)v.size(), SQLITE_TRANSIENT); return *this; }
    Stmt& bindw(int i, const std::wstring& v) { return bind(i, u8(v)); }
    Stmt& bind(int i, std::int64_t v) { sqlite3_bind_int64(s_, i, v); return *this; }
    Stmt& bind(int i, double v) { sqlite3_bind_double(s_, i, v); return *this; }
    Stmt& null(int i) { sqlite3_bind_null(s_, i); return *this; }
    Stmt& opt(int i, const std::optional<bool>& b) { return b ? bind(i, (std::int64_t)(*b ? 1 : 0)) : null(i); }
    int step() { return sqlite3_step(s_); }
    std::string text(int c) const {
        auto p = sqlite3_column_text(s_, c);
        return p ? std::string(reinterpret_cast<const char*>(p), sqlite3_column_bytes(s_, c)) : std::string();
    }
    std::wstring wtext(int c) const { return wz(text(c)); }
    std::int64_t i64(int c) const { return sqlite3_column_int64(s_, c); }
    double dbl(int c) const { return sqlite3_column_double(s_, c); }
    bool is_null(int c) const { return sqlite3_column_type(s_, c) == SQLITE_NULL; }
    std::optional<bool> optb(int c) const { return is_null(c) ? std::nullopt : std::optional<bool>(i64(c) != 0); }

private:
    sqlite3_stmt* s_ = nullptr;
    int rc_;
};

const char* kind_id(MatchKind k) {
    return k == MatchKind::FullPath ? "full_path" : k == MatchKind::PackageFamily ? "package_family" : "exe_name";
}
MatchKind kind_from(const std::string& s) {
    return s == "full_path" ? MatchKind::FullPath : s == "package_family" ? MatchKind::PackageFamily : MatchKind::ExeName;
}
const char* adapter_str(AdapterMode a) {
    switch (a) {
        case AdapterMode::Tsf: return "tsf";
        case AdapterMode::Hook: return "hook";
        case AdapterMode::Floating: return "floating";
        case AdapterMode::Off: return "off";
        default: return "auto";
    }
}
AdapterMode adapter_from(const std::string& s) {
    return s == "tsf" ? AdapterMode::Tsf : s == "hook" ? AdapterMode::Hook : s == "floating" ? AdapterMode::Floating
         : s == "off" ? AdapterMode::Off : AdapterMode::Auto;
}

}  // namespace

std::wstring nfc(const std::wstring& s) {
    if (s.empty()) return s;
    int n = NormalizeString(NormalizationC, s.c_str(), (int)s.size(), nullptr, 0);
    for (int attempt = 0; attempt < 4 && n > 0; ++attempt) {
        std::wstring out(n, L'\0');
        int r = NormalizeString(NormalizationC, s.c_str(), (int)s.size(), out.data(), n);
        if (r > 0) {
            out.resize(r);
            return out;
        }
        if (GetLastError() != ERROR_INSUFFICIENT_BUFFER) break;
        n = -r;
    }
    return s;
}

std::wstring make_alias_key(const std::wstring& alias) {
    auto u = text::alias_key(text::u16_to_u32(std::u16string(alias.begin(), alias.end())));
    auto u16 = text::u32_to_u16(u);
    return std::wstring(u16.begin(), u16.end());
}

std::string new_id() {
    GUID g;
    CoCreateGuid(&g);
    wchar_t buf[64];
    StringFromGUID2(g, buf, 64);
    return u8(std::wstring(buf).substr(1, 36));
}

std::int64_t now_ms() {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER u{ft.dwLowDateTime, ft.dwHighDateTime};
    return (std::int64_t)((u.QuadPart - 116444736000000000ULL) / 10000ULL);
}

std::wstring validate_alias(const std::wstring& a) {
    if (a.empty()) return TR(L"Từ gõ tắt không được để trống.");
    auto u = text::u16_to_u32(std::u16string(a.begin(), a.end()));
    if (u.size() > 64) return TR(L"Từ gõ tắt dài tối đa 64 ký tự.");
    for (char32_t c : u)
        if (c <= 0x20 || c == 0x7F || (c >= 0x80 && c < 0xA0) || c == 0x2028 || c == 0x2029 || c == 0xFEFF)
            return TR(L"Từ gõ tắt không được chứa khoảng trắng hoặc ký tự điều khiển.");
    return {};
}
std::wstring validate_expansion(const std::wstring& e) {
    if (e.empty()) return TR(L"Nội dung mở rộng không được để trống.");
    auto u = text::u16_to_u32(std::u16string(e.begin(), e.end()));
    if (u.size() > 4096) return TR(L"Nội dung mở rộng dài tối đa 4096 ký tự.");
    for (char32_t c : u)
        if ((c < 0x20 && c != L'\n' && c != L'\r' && c != L'\t') || c == 0x7F) return TR(L"Nội dung chứa ký tự điều khiển không hợp lệ.");
    return {};
}

Database::~Database() { close(); }

void Database::close() {
    if (db_) {
        sqlite3_exec(db_, "PRAGMA wal_checkpoint(TRUNCATE);", nullptr, nullptr, nullptr);
        sqlite3_close_v2(db_);
        db_ = nullptr;
    }
}

DbResult Database::fail(int rc, const wchar_t* what) {
    DbResult r;
    r.error = (rc == SQLITE_CONSTRAINT) ? DbError::Duplicate : (rc == SQLITE_BUSY || rc == SQLITE_LOCKED) ? DbError::Busy
            : (rc == SQLITE_CORRUPT || rc == SQLITE_NOTADB) ? DbError::Corrupt : DbError::Io;
    r.message = std::wstring(what) + L" (SQLite " + std::to_wstring(rc) + L")";
    return r;
}

DbResult Database::exec(const char* sql) {
    char* err = nullptr;
    int rc = sqlite3_exec(db_, sql, nullptr, nullptr, &err);
    sqlite3_free(err);
    return rc == SQLITE_OK ? DbResult{} : fail(rc, TR(L"Lỗi truy vấn"));
}

DbResult Database::open(const std::wstring& path) {
    close();
    path_ = path;
    int rc = sqlite3_open16(path.c_str(), &db_);
    if (rc != SQLITE_OK) {
        DbResult r = fail(rc, TR(L"Không mở được cơ sở dữ liệu"));
        close();
        return r;
    }
    sqlite3_busy_timeout(db_, 2000);
    exec("PRAGMA foreign_keys=ON;");
    exec("PRAGMA journal_mode=WAL;");
    exec("PRAGMA synchronous=FULL;");
    Stmt ic(db_, "PRAGMA quick_check;");
    if (!ic.ok() || ic.step() != SQLITE_ROW || ic.text(0) != "ok") {
        close();
        return DbResult{DbError::Corrupt, TR(L"Cơ sở dữ liệu bị hỏng; dữ liệu được giữ nguyên, hãy khôi phục từ bản sao lưu.")};
    }
    return migrate();
}

int Database::schema_version() {
    Stmt s(db_, "PRAGMA user_version;");
    return s.step() == SQLITE_ROW ? (int)s.i64(0) : -1;
}

DbResult Database::migrate() {
    int v = schema_version();
    if (v < 0) return DbResult{DbError::Io, TR(L"Không đọc được phiên bản schema.")};
    if (v > kSchemaVersion) return DbResult{DbError::NewerSchema, TR(L"Dữ liệu thuộc phiên bản mới hơn; không mở để tránh hỏng dữ liệu.")};
    if (v == 0) {
        // Bootstrap 0 -> 1 exactly once, in the script's own transaction; explicit rollback on failure.
        char* err = nullptr;
        int rc = sqlite3_exec(db_, kSchemaSql, nullptr, nullptr, &err);
        sqlite3_free(err);
        if (rc != SQLITE_OK) {
            sqlite3_exec(db_, "ROLLBACK;", nullptr, nullptr, nullptr);
            return fail(rc, TR(L"Khởi tạo schema thất bại"));
        }
        const std::int64_t t = now_ms();
        Stmt a(db_, "UPDATE macro_entries SET created_at_ms=?1, updated_at_ms=?1 WHERE created_at_ms=0;");
        a.bind(1, t).step();
        Stmt b(db_, "UPDATE schema_migrations SET applied_at_ms=?1 WHERE version=1 AND applied_at_ms=0;");
        b.bind(1, t).step();
        v = 1;
    }
    if (v == 1) {
        // 1 -> 2: Screenshot palette (additive; macro/profile data untouched). One transaction.
        if (auto r = exec("BEGIN IMMEDIATE;"); !r.ok()) return r;
        DbResult r = exec(
            "CREATE TABLE screenshot_palette_colors ("
            " id INTEGER PRIMARY KEY,"
            " name TEXT NOT NULL DEFAULT '' CHECK(length(name) <= 80),"
            " rgb INTEGER NOT NULL UNIQUE CHECK(rgb BETWEEN 0 AND 16777215),"
            " sort_order INTEGER NOT NULL DEFAULT 0 CHECK(sort_order >= 0),"
            " created_at_ms INTEGER NOT NULL,"
            " updated_at_ms INTEGER NOT NULL);");
        if (r.ok()) {
            Stmt m(db_, "INSERT INTO schema_migrations(version, applied_at_ms, description) VALUES(2, ?1, 'screenshot_palette_colors');");
            const int rc = m.ok() ? m.bind(1, now_ms()).step() : SQLITE_ERROR;
            if (rc != SQLITE_DONE) r = fail(rc, TR(L"Ghi metadata migration thất bại"));
        }
        if (r.ok()) r = exec("PRAGMA user_version = 2;");
        if (r.ok()) r = exec("COMMIT;");
        if (!r.ok()) {
            exec("ROLLBACK;");
            return DbResult{r.error, TR(L"Nâng cấp dữ liệu lên phiên bản 2 thất bại: ") + r.message};
        }
    }
    return {};
}

// ---- screenshot palette + settings -----------------------------------------------------------
std::vector<PaletteColor> Database::list_palette() {
    std::vector<PaletteColor> out;
    Stmt s(db_, "SELECT id, name, rgb, sort_order FROM screenshot_palette_colors ORDER BY sort_order, id;");
    while (s.ok() && s.step() == SQLITE_ROW) out.push_back({s.i64(0), s.wtext(1), (std::uint32_t)s.i64(2), (int)s.i64(3)});
    return out;
}
DbResult Database::add_palette_color(std::uint32_t rgb, const std::wstring& name, std::int64_t* id) {
    rgb &= 0xFFFFFF;
    Stmt f(db_, "SELECT id FROM screenshot_palette_colors WHERE rgb=?1;");
    if (f.bind(1, (std::int64_t)rgb).step() == SQLITE_ROW) {  // duplicate colour selects the existing entry
        if (id) *id = f.i64(0);
        return {DbError::Duplicate, TR(L"Màu đã có trong bảng màu.")};
    }
    std::wstring n = nfc(name);
    if (n.size() > 80) n.resize(80);
    const std::int64_t t = now_ms();
    Stmt s(db_, "INSERT INTO screenshot_palette_colors(name, rgb, sort_order, created_at_ms, updated_at_ms) "
                "VALUES(?1, ?2, (SELECT IFNULL(MAX(sort_order)+1,0) FROM screenshot_palette_colors), ?3, ?3);");
    const int rc = s.bindw(1, n).bind(2, (std::int64_t)rgb).bind(3, t).step();
    if (rc != SQLITE_DONE) return fail(rc, TR(L"Không thêm được màu"));
    if (id) *id = sqlite3_last_insert_rowid(db_);
    return {};
}
DbResult Database::rename_palette_color(std::int64_t id, const std::wstring& name) {
    std::wstring n = nfc(name);
    if (n.size() > 80) return {DbError::Invalid, TR(L"Tên màu dài tối đa 80 ký tự.")};
    Stmt s(db_, "UPDATE screenshot_palette_colors SET name=?1, updated_at_ms=?2 WHERE id=?3;");
    const int rc = s.bindw(1, n).bind(2, now_ms()).bind(3, id).step();
    if (rc != SQLITE_DONE) return fail(rc, TR(L"Không đổi tên được màu"));
    return sqlite3_changes(db_) ? DbResult{} : DbResult{DbError::NotFound, TR(L"Không tìm thấy màu.")};
}
DbResult Database::delete_palette_color(std::int64_t id) {
    Stmt s(db_, "DELETE FROM screenshot_palette_colors WHERE id=?1;");
    const int rc = s.bind(1, id).step();
    return rc == SQLITE_DONE ? DbResult{} : fail(rc, TR(L"Không xóa được màu"));
}
DbResult Database::reorder_palette(const std::vector<std::int64_t>& ids) {
    if (auto r = exec("BEGIN IMMEDIATE;"); !r.ok()) return r;
    const std::int64_t t = now_ms();
    for (size_t i = 0; i < ids.size(); ++i) {
        Stmt s(db_, "UPDATE screenshot_palette_colors SET sort_order=?1, updated_at_ms=?2 WHERE id=?3;");
        const int rc = s.bind(1, (std::int64_t)i).bind(2, t).bind(3, ids[i]).step();
        if (rc != SQLITE_DONE) {
            exec("ROLLBACK;");
            return fail(rc, TR(L"Không sắp xếp được bảng màu"));
        }
    }
    return exec("COMMIT;");
}
std::map<std::string, std::string> Database::load_prefixed_settings(const char* prefix) {
    std::map<std::string, std::string> out;
    Stmt s(db_, "SELECT key, value_json FROM app_settings WHERE substr(key, 1, length(?1)) = ?1;");
    s.bind(1, std::string(prefix));
    while (s.ok() && s.step() == SQLITE_ROW) out[s.text(0)] = s.text(1);
    return out;
}
DbResult Database::save_settings_if_changed(const std::map<std::string, std::string>& kv) {
    for (const auto& [k, v] : kv) {
        auto cur = get_setting(k.c_str());
        if (cur && *cur == v) continue;  // write only when the value changed
        if (auto r = set_setting(k.c_str(), v); !r.ok()) return r;
    }
    return {};
}

// ---- macros ---------------------------------------------------------------------------------
std::vector<MacroRow> Database::list_macros() {
    std::vector<MacroRow> out;
    Stmt s(db_, "SELECT id, IFNULL(profile_id,''), alias, expansion, enabled, case_sensitive, case_policy, trigger_mask, "
                "description, revision FROM macro_entries ORDER BY alias_key, profile_id;");
    while (s.step() == SQLITE_ROW) {
        MacroRow r;
        r.id = s.text(0);
        r.profile_id = s.text(1);
        r.alias = s.wtext(2);
        r.expansion = s.wtext(3);
        r.enabled = s.i64(4) != 0;
        r.case_sensitive = s.i64(5) != 0;
        r.adapt_case = s.text(6) == "adapt";
        r.trigger_mask = (unsigned)s.i64(7);
        r.description = s.wtext(8);
        r.revision = s.i64(9);
        out.push_back(std::move(r));
    }
    return out;
}

DbResult Database::save_macro(MacroRow& r) {
    r.alias = nfc(r.alias);
    r.expansion = nfc(r.expansion);
    if (auto m = validate_alias(r.alias); !m.empty()) return {DbError::Invalid, m};
    if (auto m = validate_expansion(r.expansion); !m.empty()) return {DbError::Invalid, m};
    if (r.trigger_mask < 1 || r.trigger_mask > 15) r.trigger_mask = 1;
    if (r.description.size() > 1000) r.description.resize(1000);
    const std::wstring key = make_alias_key(r.alias);
    // Duplicate check in the same scope (explicit message instead of a raw constraint error).
    Stmt d(db_, "SELECT id FROM macro_entries WHERE alias_key=?1 AND IFNULL(profile_id,'')=?2 AND id<>?3;");
    d.bindw(1, key).bind(2, r.profile_id).bind(3, r.id);
    if (d.step() == SQLITE_ROW) return {DbError::Duplicate, TR(L"Đã có từ gõ tắt \"") + r.alias + TR(L"\" trong cùng phạm vi. Hãy sửa mục hiện có.")};
    const std::int64_t t = now_ms();
    if (r.id.empty()) {
        r.id = new_id();
        Stmt s(db_, "INSERT INTO macro_entries(id, profile_id, alias, alias_key, expansion, enabled, case_sensitive, case_policy, "
                    "trigger_mask, description, created_at_ms, updated_at_ms) VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?11);");
        s.bind(1, r.id);
        if (r.profile_id.empty()) s.null(2); else s.bind(2, r.profile_id);
        s.bindw(3, r.alias).bindw(4, key).bindw(5, r.expansion).bind(6, (std::int64_t)r.enabled).bind(7, (std::int64_t)r.case_sensitive)
            .bind(8, std::string(r.adapt_case ? "adapt" : "preserve")).bind(9, (std::int64_t)r.trigger_mask).bindw(10, r.description).bind(11, t);
        int rc = s.step();
        if (rc != SQLITE_DONE) {
            r.id.clear();
            return fail(rc, TR(L"Không lưu được mục gõ tắt"));
        }
    } else {
        Stmt s(db_, "UPDATE macro_entries SET profile_id=?2, alias=?3, alias_key=?4, expansion=?5, enabled=?6, case_sensitive=?7, "
                    "case_policy=?8, trigger_mask=?9, description=?10, updated_at_ms=?11, revision=revision+1 WHERE id=?1;");
        s.bind(1, r.id);
        if (r.profile_id.empty()) s.null(2); else s.bind(2, r.profile_id);
        s.bindw(3, r.alias).bindw(4, key).bindw(5, r.expansion).bind(6, (std::int64_t)r.enabled).bind(7, (std::int64_t)r.case_sensitive)
            .bind(8, std::string(r.adapt_case ? "adapt" : "preserve")).bind(9, (std::int64_t)r.trigger_mask).bindw(10, r.description).bind(11, t);
        int rc = s.step();
        if (rc != SQLITE_DONE) return fail(rc, TR(L"Không lưu được mục gõ tắt"));
        if (sqlite3_changes(db_) == 0) return {DbError::NotFound, TR(L"Mục không còn tồn tại.")};
    }
    return {};
}

DbResult Database::delete_macro(const std::string& id) {
    Stmt s(db_, "DELETE FROM macro_entries WHERE id=?1;");
    int rc = s.bind(1, id).step();
    return rc == SQLITE_DONE ? DbResult{} : fail(rc, TR(L"Không xóa được"));
}

DbResult Database::set_macro_enabled(const std::string& id, bool on) {
    Stmt s(db_, "UPDATE macro_entries SET enabled=?2, revision=revision+1, updated_at_ms=?3 WHERE id=?1;");
    int rc = s.bind(1, id).bind(2, (std::int64_t)on).bind(3, now_ms()).step();
    return rc == SQLITE_DONE ? DbResult{} : fail(rc, TR(L"Không cập nhật được"));
}

// ---- profiles -------------------------------------------------------------------------------
std::vector<ProfileRow> Database::list_profiles() {
    std::vector<ProfileRow> out;
    Stmt s(db_, "SELECT id, display_name, match_kind, match_value, enabled, exclude_input, vietnamese_enabled, input_method, "
                "adapter_mode, output_mode, teacher_enabled, macro_enabled, speech_enabled, reopen_previous, tone_placement, "
                "compatibility_delay_ms, notes, revision FROM app_profiles ORDER BY display_name;");
    while (s.step() == SQLITE_ROW) {
        ProfileRow r;
        auto& p = r.p;
        p.id = s.text(0);
        p.display_name = s.wtext(1);
        p.match_kind = kind_from(s.text(2));
        p.match_value = s.wtext(3);
        p.enabled = s.i64(4) != 0;
        p.exclude_input = s.i64(5) != 0;
        p.vietnamese_enabled = s.optb(6);
        if (!s.is_null(7)) p.method = method_from_id(s.text(7));
        p.adapter_mode = adapter_from(s.text(8));
        p.clipboard_output = s.text(9) == "clipboard";
        p.teacher_enabled = s.optb(10);
        p.macro_enabled = s.optb(11);
        p.speech_enabled = s.optb(12);
        p.reopen_previous = s.optb(13);
        if (!s.is_null(14)) p.tone_placement = s.text(14) == "modern" ? TonePlacement::Modern : TonePlacement::Traditional;
        p.compatibility_delay_ms = (int)s.i64(15);
        p.notes = s.wtext(16);
        r.revision = s.i64(17);
        out.push_back(std::move(r));
    }
    return out;
}

DbResult Database::save_profile(ProfileRow& r) {
    auto& p = r.p;
    if (p.display_name.empty()) p.display_name = p.match_value;
    if (p.match_value.empty()) return {DbError::Invalid, TR(L"Chưa chọn ứng dụng.")};
    if (p.display_name.size() > 120) p.display_name.resize(120);
    if (p.compatibility_delay_ms < 0 || p.compatibility_delay_ms > 100) return {DbError::Invalid, TR(L"Độ trễ tương thích phải từ 0 đến 100 ms.")};
    const std::wstring key = normalize_match_key(p.match_kind, p.match_value);
    Stmt d(db_, "SELECT id FROM app_profiles WHERE match_kind=?1 AND match_key=?2 AND id<>?3;");
    d.bind(1, std::string(kind_id(p.match_kind))).bindw(2, key).bind(3, p.id);
    if (d.step() == SQLITE_ROW) return {DbError::Duplicate, TR(L"Ứng dụng này đã có hồ sơ.")};
    const std::int64_t t = now_ms();
    const bool insert = p.id.empty();
    if (insert) p.id = new_id();
    Stmt s(db_, insert
        ? "INSERT INTO app_profiles(id, display_name, match_kind, match_value, match_key, enabled, exclude_input, vietnamese_enabled, "
          "input_method, adapter_mode, output_mode, teacher_enabled, macro_enabled, speech_enabled, reopen_previous, tone_placement, "
          "compatibility_delay_ms, notes, created_at_ms, updated_at_ms) VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15,?16,?17,?18,?19,?19);"
        : "UPDATE app_profiles SET display_name=?2, match_kind=?3, match_value=?4, match_key=?5, enabled=?6, exclude_input=?7, "
          "vietnamese_enabled=?8, input_method=?9, adapter_mode=?10, output_mode=?11, teacher_enabled=?12, macro_enabled=?13, "
          "speech_enabled=?14, reopen_previous=?15, tone_placement=?16, compatibility_delay_ms=?17, notes=?18, updated_at_ms=?19, "
          "revision=revision+1 WHERE id=?1;");
    s.bind(1, p.id).bindw(2, p.display_name).bind(3, std::string(kind_id(p.match_kind))).bindw(4, p.match_value).bindw(5, key)
        .bind(6, (std::int64_t)p.enabled).bind(7, (std::int64_t)p.exclude_input).opt(8, p.vietnamese_enabled);
    if (p.method) s.bind(9, std::string(method_id(*p.method))); else s.null(9);
    s.bind(10, std::string(adapter_str(p.adapter_mode))).bind(11, std::string(p.clipboard_output ? "clipboard" : "unicode"))
        .opt(12, p.teacher_enabled).opt(13, p.macro_enabled).opt(14, p.speech_enabled).opt(15, p.reopen_previous);
    if (p.tone_placement) s.bind(16, std::string(*p.tone_placement == TonePlacement::Modern ? "modern" : "traditional")); else s.null(16);
    s.bind(17, (std::int64_t)p.compatibility_delay_ms).bindw(18, p.notes.substr(0, 2000)).bind(19, t);
    int rc = s.step();
    if (rc != SQLITE_DONE) {
        if (insert) p.id.clear();
        return fail(rc, TR(L"Không lưu được hồ sơ"));
    }
    return {};
}

DbResult Database::delete_profile(const std::string& id) {
    Stmt s(db_, "DELETE FROM app_profiles WHERE id=?1;");  // scoped macros cascade
    int rc = s.bind(1, id).step();
    return rc == SQLITE_DONE ? DbResult{} : fail(rc, TR(L"Không xóa được hồ sơ"));
}

// ---- settings -------------------------------------------------------------------------------
std::optional<std::string> Database::get_setting(const char* key) {
    Stmt s(db_, "SELECT value_json FROM app_settings WHERE key=?1;");
    s.bind(1, std::string(key));
    if (s.step() == SQLITE_ROW) return s.text(0);
    return std::nullopt;
}
DbResult Database::set_setting(const char* key, const std::string& js) {
    Stmt s(db_, "INSERT INTO app_settings(key, value_json, updated_at_ms) VALUES(?1,?2,?3) "
                "ON CONFLICT(key) DO UPDATE SET value_json=excluded.value_json, updated_at_ms=excluded.updated_at_ms, revision=revision+1;");
    int rc = s.bind(1, std::string(key)).bind(2, js).bind(3, now_ms()).step();
    return rc == SQLITE_DONE ? DbResult{} : fail(rc, TR(L"Không lưu được cài đặt"));
}

EngineOptions Database::load_engine_options() {
    auto s = get_setting("engine_options");
    return s ? options_from_json(*s, EngineOptions{}) : EngineOptions{};
}
DbResult Database::save_engine_options(const EngineOptions& o) { return set_setting("engine_options", options_to_json(o)); }

GeneralSettings Database::load_general() {
    GeneralSettings g;
    auto s = get_setting("general");
    if (!s) return g;
    try {
        auto j = json::parse(*s);
        g.start_with_windows = j["start_with_windows"].as_bool();
        g.minimize_to_tray = j["minimize_to_tray"].as_bool(true);
        g.tray_notice_shown = j["tray_notice_shown"].as_bool();
        g.sound_on_toggle = j["sound_on_toggle"].as_bool();
        g.notifications = j["notifications"].as_bool(true);
        g.first_run_done = j["first_run_done"].as_bool();
        g.apps_hint_hidden = j["apps_hint_hidden"].as_bool();
        g.ui_language = i18n::normalize_code(j["ui_language"].as_string("vi"));
        auto t = j["toggle"].as_string();
        g.toggle = t == "alt_z" ? ToggleHotkey::AltZ : t == "none" ? ToggleHotkey::None : ToggleHotkey::CtrlShift;
    } catch (...) {
    }
    return g;
}
DbResult Database::save_general(const GeneralSettings& g) {
    json::Object o;
    o.emplace_back("start_with_windows", g.start_with_windows);
    o.emplace_back("minimize_to_tray", g.minimize_to_tray);
    o.emplace_back("tray_notice_shown", g.tray_notice_shown);
    o.emplace_back("sound_on_toggle", g.sound_on_toggle);
    o.emplace_back("notifications", g.notifications);
    o.emplace_back("first_run_done", g.first_run_done);
    o.emplace_back("apps_hint_hidden", g.apps_hint_hidden);
    o.emplace_back("ui_language", g.ui_language);
    o.emplace_back("toggle", g.toggle == ToggleHotkey::AltZ ? "alt_z" : g.toggle == ToggleHotkey::None ? "none" : "ctrl_shift");
    return set_setting("general", json::dump(json::Value(o), -1));
}

TeacherStyle Database::load_teacher_style() {
    auto s = get_setting("teacher_style");
    return s ? teacher_style_from_json(*s) : TeacherStyle{};
}
DbResult Database::save_teacher_style(const TeacherStyle& s) { return set_setting("teacher_style", teacher_style_to_json(s)); }

SpeechProviderRow Database::load_speech() {
    SpeechProviderRow r;
    Stmt s(db_, "SELECT id, kind, IFNULL(endpoint,''), IFNULL(voice_id,''), speed, volume, IFNULL(credential_ref,'') FROM speech_providers LIMIT 1;");
    if (s.step() == SQLITE_ROW) {
        r.id = s.text(0);
        r.kind = s.text(1);
        r.endpoint = s.wtext(2);
        r.voice_id = s.wtext(3);
        r.speed = s.dbl(4);
        r.volume = (int)s.i64(5);
        r.credential_ref = s.wtext(6);
    }
    if (auto x = get_setting("speech_extra")) {
        try { r.allow_local_http = json::parse(*x)["allow_local_http"].as_bool(); } catch (...) {}
    }
    return r;
}
DbResult Database::save_speech(const SpeechProviderRow& r) {
    if (r.speed < 0.5 || r.speed > 2.0) return {DbError::Invalid, TR(L"Tốc độ phải từ 0,5 đến 2,0.")};
    if (r.volume < 0 || r.volume > 100) return {DbError::Invalid, TR(L"Âm lượng phải từ 0 đến 100.")};
    Stmt s(db_, "INSERT INTO speech_providers(id, display_name, kind, endpoint, voice_id, speed, volume, credential_ref, enabled, updated_at_ms) "
                "VALUES(?1,?2,?3,?4,?5,?6,?7,?8,1,?9) ON CONFLICT(id) DO UPDATE SET kind=excluded.kind, endpoint=excluded.endpoint, "
                "voice_id=excluded.voice_id, speed=excluded.speed, volume=excluded.volume, credential_ref=excluded.credential_ref, "
                "updated_at_ms=excluded.updated_at_ms;");
    s.bind(1, r.id).bind(2, std::string(r.kind == "sapi" ? "Windows SAPI" : "HTTP gateway v1")).bind(3, r.kind).bindw(4, r.endpoint)
        .bindw(5, r.voice_id).bind(6, r.speed).bind(7, (std::int64_t)r.volume).bindw(8, r.credential_ref).bind(9, now_ms());
    int rc = s.step();
    if (rc != SQLITE_DONE) return fail(rc, TR(L"Không lưu được cấu hình giọng nói"));
    json::Object o;
    o.emplace_back("allow_local_http", r.allow_local_http);
    return set_setting("speech_extra", json::dump(json::Value(o), -1));
}

// ---- lessons --------------------------------------------------------------------------------
std::vector<LessonStat> Database::lesson_stats() {
    std::vector<LessonStat> out;
    Stmt s(db_, "SELECT lesson_id, best_accuracy, best_wpm, completed_runs FROM lesson_progress;");
    while (s.step() == SQLITE_ROW) out.push_back({s.text(0), s.dbl(1), s.dbl(2), (int)s.i64(3)});
    return out;
}
DbResult Database::clear_lessons() { return exec("DELETE FROM lesson_progress;"); }

DbResult Database::record_lesson(const std::string& id, double acc, double wpm) {
    acc = acc < 0 ? 0 : acc > 1 ? 1 : acc;
    Stmt s(db_, "INSERT INTO lesson_progress(lesson_id, best_accuracy, best_wpm, completed_runs, updated_at_ms) VALUES(?1,?2,?3,1,?4) "
                "ON CONFLICT(lesson_id) DO UPDATE SET best_accuracy=MAX(best_accuracy, excluded.best_accuracy), "
                "best_wpm=MAX(best_wpm, excluded.best_wpm), completed_runs=completed_runs+1, updated_at_ms=excluded.updated_at_ms;");
    int rc = s.bind(1, id).bind(2, acc).bind(3, wpm < 0 ? 0.0 : wpm).bind(4, now_ms()).step();
    return rc == SQLITE_DONE ? DbResult{} : fail(rc, TR(L"Không lưu được kết quả luyện tập"));
}

// ---- generation / snapshot --------------------------------------------------------------------
std::uint64_t Database::generation() {
    Stmt s(db_, "SELECT generation FROM config_generation WHERE singleton=1;");
    return s.step() == SQLITE_ROW ? (std::uint64_t)s.i64(0) : 1;
}
std::uint64_t Database::bump_generation() {
    Stmt s(db_, "UPDATE config_generation SET generation=generation+1 WHERE singleton=1;");
    s.step();
    return generation();
}

RuntimeSnapshot Database::build_snapshot(std::uint64_t gen) {
    RuntimeSnapshot s;
    s.generation = gen;
    s.options = load_engine_options();
    s.toggle = load_general().toggle;
    s.teacher_style = load_teacher_style();
    for (auto& m : list_macros()) {
        MacroEntry e;
        e.alias = text::u16_to_u32(std::u16string(m.alias.begin(), m.alias.end()));
        e.expansion = text::u16_to_u32(std::u16string(m.expansion.begin(), m.expansion.end()));
        e.app_id = m.profile_id;
        e.enabled = m.enabled;
        e.case_sensitive = m.case_sensitive;
        e.adapt_case = m.adapt_case;
        e.trigger_mask = m.trigger_mask;
        s.macros.push_back(std::move(e));
    }
    for (auto& p : list_profiles()) s.profiles.push_back(p.p);
    return s;
}

// ---- backup / restore -------------------------------------------------------------------------
DbResult Database::backup_to(const std::wstring& dest) {
    sqlite3* out = nullptr;
    int rc = sqlite3_open16(dest.c_str(), &out);
    if (rc != SQLITE_OK) {
        sqlite3_close_v2(out);
        return fail(rc, TR(L"Không tạo được file sao lưu"));
    }
    sqlite3_backup* b = sqlite3_backup_init(out, "main", db_, "main");
    if (!b) {
        rc = sqlite3_errcode(out);
        sqlite3_close_v2(out);
        return fail(rc, TR(L"Không khởi tạo được sao lưu"));
    }
    do {
        rc = sqlite3_backup_step(b, 256);
        if (rc == SQLITE_BUSY || rc == SQLITE_LOCKED) sqlite3_sleep(25);
    } while (rc == SQLITE_OK || rc == SQLITE_BUSY || rc == SQLITE_LOCKED);
    sqlite3_backup_finish(b);
    sqlite3_close_v2(out);
    return rc == SQLITE_DONE ? DbResult{} : fail(rc, TR(L"Sao lưu thất bại"));
}

DbResult Database::verify_file(const std::wstring& path, int* version, std::int64_t* macros) {
    WIN32_FILE_ATTRIBUTE_DATA fa{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa)) return {DbError::Io, TR(L"Không đọc được file.")};
    if (fa.nFileSizeHigh || fa.nFileSizeLow > 512u * 1024 * 1024) return {DbError::Invalid, TR(L"File quá lớn.")};
    sqlite3* d = nullptr;
    std::string p8 = u8(path);
    if (sqlite3_open_v2(p8.c_str(), &d, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
        sqlite3_close_v2(d);
        return {DbError::Corrupt, TR(L"Không phải cơ sở dữ liệu hợp lệ.")};
    }
    DbResult r;
    {
        Stmt ic(d, "PRAGMA integrity_check;");
        if (!ic.ok() || ic.step() != SQLITE_ROW || ic.text(0) != "ok") r = {DbError::Corrupt, TR(L"File sao lưu không vượt kiểm tra toàn vẹn.")};
    }
    if (r.ok()) {
        Stmt fk(d, "PRAGMA foreign_key_check;");
        if (fk.ok() && fk.step() == SQLITE_ROW) r = {DbError::Corrupt, TR(L"File sao lưu có liên kết dữ liệu hỏng.")};
    }
    int v = -1;
    if (r.ok()) {
        Stmt uv(d, "PRAGMA user_version;");
        if (uv.step() == SQLITE_ROW) v = (int)uv.i64(0);
        if (v < 1 || v > kSchemaVersion) r = {DbError::NewerSchema, TR(L"Phiên bản dữ liệu không được hỗ trợ.")};
    }
    if (r.ok() && macros) {
        Stmt c(d, "SELECT COUNT(*) FROM macro_entries;");
        *macros = c.ok() && c.step() == SQLITE_ROW ? c.i64(0) : -1;
        if (*macros < 0) r = {DbError::Invalid, TR(L"Thiếu bảng gõ tắt.")};
    }
    if (version) *version = v;
    sqlite3_close_v2(d);
    return r;
}

DbResult Database::restore_from(const std::wstring& src, const std::wstring& safety_copy) {
    int v = 0;
    std::int64_t n = 0;
    if (auto r = verify_file(src, &v, &n); !r.ok()) return r;
    if (auto r = backup_to(safety_copy); !r.ok()) return r;  // keep the current data first
    const std::wstring target = path_;
    close();
    const std::wstring tmp = target + L".restore";
    if (!CopyFileW(src.c_str(), tmp.c_str(), FALSE)) {
        open(target);
        return {DbError::Io, TR(L"Không sao chép được file khôi phục.")};
    }
    DeleteFileW((target + L"-wal").c_str());
    DeleteFileW((target + L"-shm").c_str());
    if (!MoveFileExW(tmp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        open(target);
        return {DbError::Io, TR(L"Không thay được cơ sở dữ liệu.")};
    }
    return open(target);
}

std::string Database::export_macros_json() {
    json::Object root;
    root.emplace_back("format", "bogotiengviet.macros");
    root.emplace_back("version", 1);
    json::Array arr;
    auto profiles = list_profiles();
    for (auto& m : list_macros()) {
        json::Object e;
        e.emplace_back("alias", u8(m.alias));
        e.emplace_back("expansion", u8(m.expansion));
        e.emplace_back("enabled", m.enabled);
        e.emplace_back("case_sensitive", m.case_sensitive);
        e.emplace_back("case_policy", m.adapt_case ? "adapt" : "preserve");
        json::Array trig;
        if (m.trigger_mask & 1) trig.emplace_back("space");
        if (m.trigger_mask & 2) trig.emplace_back("enter");
        if (m.trigger_mask & 4) trig.emplace_back("tab");
        if (m.trigger_mask & 8) trig.emplace_back("punctuation");
        e.emplace_back("triggers", std::move(trig));
        if (m.profile_id.empty()) {
            e.emplace_back("scope", "global");
        } else {
            e.emplace_back("scope", "app");
            for (auto& p : profiles)
                if (p.p.id == m.profile_id) e.emplace_back("app", u8(p.p.match_value));
        }
        if (!m.description.empty()) e.emplace_back("description", u8(m.description));
        arr.emplace_back(std::move(e));
    }
    root.emplace_back("entries", std::move(arr));
    return json::dump(json::Value(std::move(root)), 2) + "\n";
}

ImportPreview Database::preview_import(const std::string& utf8, bool is_json) {
    ImportPreview pv;
    auto profiles = list_profiles();
    auto existing = list_macros();
    auto add_item = [&](MacroRow row, std::wstring problem) {
        ImportItem it;
        it.row = std::move(row);
        if (problem.empty()) problem = validate_alias(nfc(it.row.alias));
        if (problem.empty()) problem = validate_expansion(nfc(it.row.expansion));
        if (!problem.empty()) {
            it.kind = ImportItem::Kind::Error;
            it.problem = problem;
            ++pv.errors;
        } else {
            const std::wstring key = make_alias_key(nfc(it.row.alias));
            for (auto& e : existing)
                if (e.profile_id == it.row.profile_id && make_alias_key(e.alias) == key) {
                    it.kind = ImportItem::Kind::Duplicate;
                    it.existing_id = e.id;
                }
            for (auto& prev : pv.items)
                if (prev.kind != ImportItem::Kind::Error && prev.row.profile_id == it.row.profile_id &&
                    make_alias_key(nfc(prev.row.alias)) == key && it.kind == ImportItem::Kind::Add) {
                    it.kind = ImportItem::Kind::Error;
                    it.problem = TR(L"Trùng với một mục khác trong file nhập.");
                }
            if (it.kind == ImportItem::Kind::Add) ++pv.adds;
            else if (it.kind == ImportItem::Kind::Duplicate) ++pv.duplicates;
            else ++pv.errors;
        }
        pv.items.push_back(std::move(it));
    };
    if (is_json) {
        json::Value root;
        try {
            root = json::parse(utf8);
        } catch (const std::exception& ex) {
            MacroRow r;
            add_item(r, TR(L"JSON không hợp lệ: ") + wz(ex.what()));
            return pv;
        }
        if (root["format"].as_string() != "bogotiengviet.macros" || (int)root["version"].as_number() != 1) {
            add_item(MacroRow{}, TR(L"Sai định dạng (cần format bogotiengviet.macros, version 1)."));
            return pv;
        }
        for (const auto& e : root["entries"].as_array()) {
            MacroRow r;
            r.alias = wz(e["alias"].as_string());
            r.expansion = wz(e["expansion"].as_string());
            r.enabled = e["enabled"].as_bool(true);
            r.case_sensitive = e["case_sensitive"].as_bool();
            std::wstring problem;
            auto cp = e["case_policy"].as_string("preserve");
            if (cp != "preserve" && cp != "adapt") problem = TR(L"case_policy không được hỗ trợ.");
            r.adapt_case = cp == "adapt";
            unsigned mask = 0;
            for (const auto& t : e["triggers"].as_array()) {
                auto s = t.as_string();
                if (s == "space") mask |= 1;
                else if (s == "enter") mask |= 2;
                else if (s == "tab") mask |= 4;
                else if (s == "punctuation") mask |= 8;
                else problem = TR(L"Trigger không được hỗ trợ.");
            }
            r.trigger_mask = mask ? mask : 1;
            r.description = wz(e["description"].as_string());
            if (e["scope"].as_string("global") == "app") {
                std::wstring app = wz(e["app"].as_string());
                for (auto& p : profiles)
                    if (normalize_match_key(p.p.match_kind, p.p.match_value) == normalize_match_key(p.p.match_kind, app)) r.profile_id = p.p.id;
                if (r.profile_id.empty()) problem = TR(L"Không tìm thấy hồ sơ ứng dụng cho mục này.");
            } else if (e["scope"].as_string("global") != "global") {
                problem = TR(L"Phạm vi không hợp lệ.");
            }
            add_item(std::move(r), problem);
        }
    } else {
        std::wstring all = wz(utf8);
        if (!all.empty() && all[0] == 0xFEFF) all.erase(0, 1);
        size_t start = 0;
        while (start <= all.size()) {
            size_t end = all.find(L'\n', start);
            std::wstring line = all.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
            if (!line.empty() && line.back() == L'\r') line.pop_back();
            if (!line.empty()) {
                auto eq = line.find(L'=');
                MacroRow r;
                if (eq == std::wstring::npos) add_item(r, TR(L"Dòng thiếu dấu '=': ") + line.substr(0, 40));
                else {
                    r.alias = line.substr(0, eq);
                    r.expansion = line.substr(eq + 1);
                    add_item(std::move(r), {});
                }
            }
            if (end == std::wstring::npos) break;
            start = end + 1;
        }
    }
    return pv;
}

DbResult Database::commit_import(const ImportPreview& p, bool replace, int* applied) {
    int n = 0;
    if (auto r = exec("BEGIN IMMEDIATE;"); !r.ok()) return r;
    for (const auto& it : p.items) {
        if (it.kind == ImportItem::Kind::Error) continue;
        if (it.kind == ImportItem::Kind::Duplicate && !replace) continue;
        MacroRow row = it.row;
        if (it.kind == ImportItem::Kind::Duplicate) row.id = it.existing_id;
        auto r = save_macro(row);
        if (!r.ok()) {
            exec("ROLLBACK;");
            return r;
        }
        ++n;
    }
    if (auto r = exec("COMMIT;"); !r.ok()) {
        exec("ROLLBACK;");
        return r;
    }
    if (applied) *applied = n;
    return {};
}

DbResult Database::reset_settings() {
    return exec("DELETE FROM app_settings WHERE key IN ('engine_options','general','teacher_style') OR key LIKE 'screenshot.%';");
}

DbResult Database::delete_all_user_data() {
    if (auto r = exec("BEGIN IMMEDIATE;"); !r.ok()) return r;
    auto r = exec("DELETE FROM macro_entries; DELETE FROM app_profiles; DELETE FROM app_settings; DELETE FROM speech_providers; "
                  "DELETE FROM lesson_progress; DELETE FROM screenshot_palette_colors;");
    if (!r.ok()) {
        exec("ROLLBACK;");
        return r;
    }
    return exec("COMMIT;");
}

}  // namespace bgtv::app
