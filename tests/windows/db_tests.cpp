// SQLite repository tests: bootstrap/seed once, restart persistence, no reseed after delete,
// Vietnamese case-fold uniqueness, scoped vs global, import preview/commit, export round trip,
// online backup + verify + restore, newer-schema refusal, snapshot round trip.
#include <windows.h>
#include <objbase.h>

#include <cstdio>
#include <string>

#include "../../src/platform/windows/app/db.hpp"
#include "sqlite3.h"

using namespace bgtv;
using namespace bgtv::app;

static int g_fail = 0;
#define CHECK(c, m)                                                    \
    do {                                                               \
        if (!(c)) {                                                    \
            ++g_fail;                                                  \
            std::printf("FAIL %s (line %d)\n", m, __LINE__);           \
        } else {                                                       \
            std::printf("ok   %s\n", m);                               \
        }                                                              \
    } while (0)

int wmain() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    std::wstring dir = std::wstring(tmp) + L"bgtv_db_tests_" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(dir.c_str(), nullptr);
    const std::wstring path = dir + L"\\bogotiengviet.db";

    {
        Database db;
        auto r = db.open(path);
        CHECK(r.ok(), "fresh open + bootstrap");
        CHECK(db.schema_version() == kSchemaVersion, "user_version = current (2)");
        auto ms = db.list_macros();
        CHECK(ms.size() == 3, "three seed macros");
        // delete one seed
        for (auto& m : ms)
            if (m.alias == L"ko") CHECK(db.delete_macro(m.id).ok(), "delete seed ko");
        MacroRow a;
        a.alias = L"ĐC";
        a.expansion = L"địa chỉ";
        CHECK(db.save_macro(a).ok(), "insert ĐC");
        MacroRow b;
        b.alias = L"đc";
        b.expansion = L"được";
        auto rb = db.save_macro(b);
        CHECK(rb.error == DbError::Duplicate, "đc duplicates ĐC (Vietnamese case fold)");
        MacroRow bad;
        bad.alias = L"a b";
        bad.expansion = L"x";
        CHECK(db.save_macro(bad).error == DbError::Invalid, "alias with space rejected");
        ProfileRow p;
        p.p.display_name = L"VS Code";
        p.p.match_kind = MatchKind::ExeName;
        p.p.match_value = L"Code.exe";
        CHECK(db.save_profile(p).ok(), "insert profile");
        MacroRow scoped;
        scoped.alias = L"ĐC";
        scoped.expansion = L"đoạn code";
        scoped.profile_id = p.p.id;
        CHECK(db.save_macro(scoped).ok(), "same alias allowed in app scope");
        ProfileRow p2 = p;
        p2.p.id.clear();
        p2.p.match_value = L"code.EXE";
        CHECK(db.save_profile(p2).error == DbError::Duplicate, "profile match key unique (case-insensitive)");
        auto gen = db.bump_generation();
        auto snap = db.build_snapshot(gen);
        auto js = snapshot_to_json(snap);
        auto back = snapshot_from_json(js);
        CHECK(back && back->macros.size() == snap.macros.size() && back->profiles.size() == 1, "snapshot JSON round trip");
        // import preview: one add, one duplicate, one error
        std::string txt = "xyz=xin chào\nvn=Việt Nam mới\nnoequals\n";
        auto pv = db.preview_import(txt, false);
        CHECK(pv.adds == 1 && pv.duplicates == 1 && pv.errors == 1, "TXT import preview counts");
        int applied = 0;
        CHECK(db.commit_import(pv, false, &applied).ok() && applied == 1, "commit import skipping duplicates");
        auto exp = db.export_macros_json();
        auto pv2 = db.preview_import(exp, true);
        CHECK(pv2.adds == 0 && pv2.errors == 0 && pv2.duplicates == (int)db.list_macros().size(), "export -> import round trip all duplicates");
        CHECK(db.backup_to(dir + L"\\backup.db").ok(), "online backup");
        int v = 0;
        std::int64_t n = 0;
        CHECK(Database::verify_file(dir + L"\\backup.db", &v, &n).ok() && v == kSchemaVersion && n == (std::int64_t)db.list_macros().size(),
              "verify backup file");
        // modify then restore
        auto all = db.list_macros();
        for (auto& m : all) db.delete_macro(m.id);
        CHECK(db.list_macros().empty(), "all macros deleted");
        CHECK(db.restore_from(dir + L"\\backup.db", dir + L"\\before-restore.db").ok(), "restore from backup");
        CHECK(db.list_macros().size() == all.size(), "restored macro count");
        EngineOptions o;
        o.method = Method::Vni;
        o.speech_enabled = true;
        CHECK(db.save_engine_options(o).ok(), "save engine options");
        TeacherStyle ts = apply_teacher_preset(TeacherStyle{}, TeacherPreset::Huge);
        ts.bg_color = 0x101010;
        CHECK(db.save_teacher_style(ts).ok(), "save teacher style to app_settings");
    }
    {
        Database db;
        CHECK(db.open(path).ok(), "reopen after restart");
        bool has_ko = false;
        for (auto& m : db.list_macros()) has_ko |= m.alias == L"ko";
        CHECK(!has_ko, "deleted seed is not reseeded");
        CHECK(db.load_engine_options().method == Method::Vni, "settings persisted");
        CHECK(db.load_teacher_style().glyph_size == 64 && db.load_teacher_style().bg_color == 0x101010, "teacher style restored after restart");
        CHECK(db.build_snapshot(1).teacher_style.glyph_size == 64, "teacher style published in snapshot");
    }
    {
        // newer schema must be refused without modification
        sqlite3* d = nullptr;
        std::wstring p2 = dir + L"\\newer.db";
        sqlite3_open16(p2.c_str(), &d);
        sqlite3_exec(d, "PRAGMA user_version=7; CREATE TABLE t(x);", nullptr, nullptr, nullptr);
        sqlite3_close(d);
        Database db;
        CHECK(db.open(p2).error == DbError::NewerSchema, "newer schema refused");
    }
    {
        // Migration 1 -> 2 on a real v1 database that already holds user macros: additive only.
        const std::wstring p3 = dir + L"\\v1.db";
        {
            Database db;
            CHECK(db.open(p3).ok(), "create db for v1 simulation");
            MacroRow m;
            m.alias = L"hcm";
            m.expansion = L"thành phố Hồ Chí Minh";
            CHECK(db.save_macro(m).ok(), "user macro before migration");
        }
        {
            sqlite3* d = nullptr;
            sqlite3_open16(p3.c_str(), &d);  // turn it back into an exact v1 file
            const int rc = sqlite3_exec(d, "DROP TABLE screenshot_palette_colors; DELETE FROM schema_migrations WHERE version=2; PRAGMA user_version=1;", nullptr, nullptr, nullptr);
            sqlite3_close(d);
            CHECK(rc == SQLITE_OK, "v1 file prepared");
        }
        std::vector<MacroRow> before;
        {
            sqlite3* d = nullptr;
            sqlite3_open16(p3.c_str(), &d);
            sqlite3_stmt* s = nullptr;
            sqlite3_prepare_v2(d, "SELECT COUNT(*) FROM macro_entries;", -1, &s, nullptr);
            sqlite3_step(s);
            const int n = sqlite3_column_int(s, 0);
            sqlite3_finalize(s);
            sqlite3_close(d);
            CHECK(n == 4, "v1 holds 3 seeds + 1 user macro");
        }
        {
            Database db;
            CHECK(db.open(p3).ok() && db.schema_version() == 2, "v1 -> v2 migration");
            auto ms = db.list_macros();
            bool kept = false;
            for (auto& m : ms) kept = kept || (m.alias == L"hcm" && m.expansion == L"thành phố Hồ Chí Minh");
            CHECK(ms.size() == 4 && kept, "macros untouched by migration (no reseed)");
            std::int64_t id1 = 0, id2 = 0, dup = 0;
            CHECK(db.add_palette_color(0xC8102E, L"Đỏ thương hiệu", &id1).ok(), "palette add");
            CHECK(db.add_palette_color(0x0F6CBD, L"", &id2).ok(), "palette add 2");
            CHECK(db.add_palette_color(0xC8102E, L"trùng", &dup).error == DbError::Duplicate && dup == id1, "duplicate colour selects existing");
            CHECK(db.rename_palette_color(id2, L"Xanh dương đậm").ok(), "palette rename (Vietnamese)");
            CHECK(db.rename_palette_color(id2, std::wstring(81, L'a')).error == DbError::Invalid, "name length limit");
            CHECK(db.reorder_palette({id2, id1}).ok(), "palette reorder");
            CHECK(db.save_settings_if_changed({{"screenshot.pen.color", "\"#123456\""}}).ok(), "screenshot setting saved");
        }
        {
            Database db;
            CHECK(db.open(p3).ok() && db.schema_version() == 2, "reopen v2 without re-running migrations");
            auto pal = db.list_palette();
            CHECK(pal.size() == 2 && pal[0].rgb == 0x0F6CBD && pal[0].name == L"Xanh dương đậm" && pal[1].name == L"Đỏ thương hiệu", "palette persists after restart");
            auto kv = db.load_prefixed_settings("screenshot.");
            CHECK(kv.size() == 1 && kv["screenshot.pen.color"] == "\"#123456\"", "prefixed settings load");
            CHECK(db.delete_palette_color(pal[0].id).ok() && db.list_palette().size() == 1, "palette delete");
            CHECK(db.list_macros().size() == 4, "palette work leaves macros alone");
        }
    }
    std::printf("db tests: %s (%d failures)\n", g_fail ? "FAILED" : "PASSED", g_fail);
    return g_fail ? 1 : 0;
}
