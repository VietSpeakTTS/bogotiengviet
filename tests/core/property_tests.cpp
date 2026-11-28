// Property / fuzz / micro-benchmark tests for the core. Deterministic PRNG seeds.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "bgtv/converter.hpp"
#include "bgtv/input_engine.hpp"
#include "bgtv/snapshot.hpp"
#include "json.hpp"

using namespace bgtv;
static int g_fail = 0;
#define CHECK(cond, msg)                                       \
    do {                                                       \
        if (!(cond)) {                                         \
            ++g_fail;                                          \
            std::printf("FAIL %s (%s:%d)\n", msg, __FILE__, __LINE__); \
        }                                                      \
    } while (0)

static std::u32string all_vn_letters() {
    std::u32string s;
    for (char32_t b : {U'a', U'e', U'i', U'o', U'u', U'y'})
        for (auto m : {text::Mod::None, text::Mod::Hat, text::Mod::Breve, text::Mod::Horn})
            for (int t = 0; t < 6; ++t)
                for (bool up : {false, true})
                    if (char32_t c = text::compose(b, m, t, up)) s.push_back(c);
    s += U"đĐ";
    return s;
}

static void corpus(const char* path) {
    std::FILE* f = std::fopen(path, "rb");
    if (!f) {
        ++g_fail;
        std::printf("FAIL cannot open corpus %s\n", path);
        return;
    }
    std::string data;
    char buf[4096];
    while (std::size_t n = std::fread(buf, 1, sizeof buf, f)) data.append(buf, n);
    std::fclose(f);
    auto root = json::parse(data);
    int checked = 0;
    for (const auto& w : root["words"].as_array()) {
        const auto& a = w.as_array();
        std::u32string want = text::utf8_to_u32(a[0].as_string());
        for (int col = 1; col <= 2; ++col) {
            std::u32string keys = text::utf8_to_u32(a[col].as_string());
            if (keys.empty()) continue;
            ComposerOptions o;
            o.method = col == 1 ? Method::Telex : Method::Vni;
            o.allow_final_k = true;
            std::u32string out;
            TokenComposer t;
            t.set_options(o);
            for (char32_t c : keys) {
                if (c == U' ') {
                    out += t.rendered() + U" ";
                    t.reset();
                    continue;
                }
                t.push(c);
            }
            out += t.rendered();
            ++checked;
            if (out != want) {
                ++g_fail;
                std::printf("FAIL corpus %s %s -> %s (want %s)\n", col == 1 ? "telex" : "vni", a[col].as_string().c_str(),
                            text::u32_to_utf8(out).c_str(), a[0].as_string().c_str());
            }
        }
    }
    std::printf("corpus: %d inputs checked\n", checked);
}

int main(int argc, char** argv) {
    if (argc > 1) corpus(argv[1]);
    std::mt19937 rng(20261128);
    const std::u32string telex_keys = U"aeiouydwsfrxjzqtnghcmplbvkAEOWDS0123[] ";
    const std::u32string vni_keys = U"aeiouydtnghcmpqA0123456789 ";
    const std::u32string viqr_keys = U"aeiouydtnghcm^(+'`?~.0\\ ";

    // P1 determinism + P2 NFC output + P3 backspace removes exactly one grapheme.
    for (Method m : {Method::Telex, Method::Vni, Method::Viqr, Method::SimpleTelex}) {
        const std::u32string& keys = m == Method::Vni ? vni_keys : (m == Method::Viqr ? viqr_keys : telex_keys);
        for (int iter = 0; iter < 3000; ++iter) {
            ComposerOptions o;
            o.method = m;
            o.quick_telex = iter % 3 == 0;
            o.protect_uppercase = iter % 5 == 0;
            o.spelling_check = iter % 7 != 0;
            TokenComposer a, b;
            a.set_options(o);
            b.set_options(o);
            int n = 1 + static_cast<int>(rng() % 12);
            for (int k = 0; k < n; ++k) {
                char32_t c = keys[rng() % keys.size()];
                if (c == U' ') continue;
                if (!a.accepts_key(c)) continue;
                a.push(c);
                b.push(c);
            }
            CHECK(a.rendered() == b.rendered(), "determinism");
            CHECK(text::to_nfc_vietnamese(a.rendered()) == a.rendered(), "output NFC");
            std::u32string before = a.rendered();
            if (!before.empty()) {
                a.backspace();
                std::u32string after = a.rendered();
                std::size_t cut = text::last_grapheme_start(before);
                if (after != before.substr(0, cut) && g_fail < 8)
                    std::printf("  method=%d before=%s after=%s\n", (int)m, text::u32_to_utf8(before).c_str(),
                                text::u32_to_utf8(after).c_str());
                CHECK(after == before.substr(0, cut), "backspace removes exactly the last grapheme");
            }
        }
    }

    // P4 fuzz with arbitrary scalars (combining marks, astral, controls): no crash, bounded.
    {
        InputEngine eng;
        EmptyMacros none;
        std::uniform_int_distribution<int> pick(0, 9);
        for (int i = 0; i < 200000; ++i) {
            InputEvent ev;
            int k = pick(rng);
            if (k < 6) {
                ev.kind = EventKind::Text;
                char32_t c;
                switch (k) {
                    case 0: c = 0x300 + rng() % 0x70; break;
                    case 1: c = 0x1F600 + rng() % 0x50; break;
                    case 2: c = rng() % 0x20; break;
                    default: c = telex_keys[rng() % telex_keys.size()];
                }
                ev.text = std::u32string(1, c);
            } else if (k == 6) {
                ev.kind = EventKind::Backspace;
            } else if (k == 7) {
                ev.kind = EventKind::Boundary;
                ev.boundary = BoundaryKind::Space;
            } else if (k == 8) {
                ev.kind = EventKind::FocusLost;
            } else {
                ev.kind = EventKind::Navigation;
            }
            EditPlan p = eng.prepare(ev, none);
            ApplyReceipt rc{p.plan_id, {}, (i % 13 == 0) ? ApplyStatus::RejectedStaleContext : ApplyStatus::Applied};
            eng.resolve(rc);
            CHECK(eng.active_text().size() <= TokenComposer::kMaxRawEvents * 4 + 16, "token bounded");
            if (g_fail > 20) break;
        }
    }

    // P5 plan ids never reused after reset; duplicate/unknown receipts not accepted.
    {
        InputEngine eng;
        EmptyMacros none;
        InputEvent ev;
        ev.kind = EventKind::Text;
        ev.text = U"a";
        std::vector<std::uint64_t> ids;
        for (int i = 0; i < 100; ++i) {
            auto p = eng.prepare(ev, none);
            ids.push_back(p.plan_id);
            if (i % 2) eng.reset();
            else eng.resolve({p.plan_id, {}, ApplyStatus::Applied});
            auto dup = eng.resolve({p.plan_id, {}, ApplyStatus::Applied});
            CHECK(!dup.accepted, "duplicate receipt rejected");
        }
        std::sort(ids.begin(), ids.end());
        CHECK(std::adjacent_find(ids.begin(), ids.end()) == ids.end(), "plan ids unique");
    }

    // P6 stale receipt cannot clear a newer pending plan.
    {
        InputEngine eng;
        EmptyMacros none;
        InputEvent ev;
        ev.kind = EventKind::Text;
        ev.text = U"a";
        auto p1 = eng.prepare(ev, none);
        auto p2 = eng.prepare(ev, none);  // supersedes p1
        auto r1 = eng.resolve({p1.plan_id, {}, ApplyStatus::Failed});
        CHECK(!r1.accepted, "superseded receipt ignored");
        CHECK(eng.has_pending_plan(), "newer plan still pending");
        auto r2 = eng.resolve({p2.plan_id, {}, ApplyStatus::Applied});
        CHECK(r2.accepted, "newer plan resolves");
    }

    // P7 converter round trips over the whole Vietnamese repertoire.
    {
        std::u32string all = all_vn_letters();
        CHECK(text::to_nfc_vietnamese(text::to_nfd_vietnamese(all)) == all, "NFD->NFC round trip");
        std::u32string sample = all + U" Đường phố, 1.5? a.b \\ dd";
        auto v = convert::convert(sample, convert::Encoding::UnicodeNFC, convert::Encoding::Viqr);
        auto back = convert::convert(v.text, convert::Encoding::Viqr, convert::Encoding::UnicodeNFC);
        CHECK(back.text == sample, "Unicode->VIQR->Unicode round trip");
        auto t3 = convert::convert(sample, convert::Encoding::UnicodeNFC, convert::Encoding::Tcvn3);
        CHECK(t3.status == convert::Status::Unsupported, "unverified TCVN3 reports Unsupported");
        for (char32_t c : all) {
            CHECK(text::to_upper(text::to_lower(c)) == text::to_upper(c), "case fold stable");
        }
        CHECK(text::alias_key(U"ĐC") == text::alias_key(U"đc"), "alias key folds Đ");
        CHECK(text::alias_key(text::to_nfd_vietnamese(U"Việt")) == text::alias_key(U"việt"), "alias key canonical");
    }

    // P8 teacher-bar appearance: presets, clamping, JSON round trip, contrast, hex.
    {
        CHECK(teacher_preset(TeacherPreset::Small).glyph_size == 18 && teacher_preset(TeacherPreset::Standard).glyph_size == 28 &&
                  teacher_preset(TeacherPreset::Learning).glyph_size == 42 && teacher_preset(TeacherPreset::Huge).glyph_size == 64,
              "four presets 18/28/42/64 DIP");
        TeacherStyle bad;
        bad.glyph_size = 500;
        bad.formula_size = 1;
        bad.opacity = 5;
        bad.radius = -3;
        bad.font_family = L"";
        auto c = clamp_teacher_style(bad);
        CHECK(c.glyph_size == 72 && c.formula_size == 10 && c.opacity == 30 && c.radius == 0 && c.font_family == L"Segoe UI", "clamped to limits");
        TeacherStyle s = apply_teacher_preset(TeacherStyle{}, TeacherPreset::Learning);
        s.glyph_color = 0x123456;
        s.font_family = L"Times New Roman";
        s.bold = false;
        auto back = teacher_style_from_json(teacher_style_to_json(s));
        CHECK(back.glyph_color == 0x123456 && back.glyph_size == 42 && back.font_family == L"Times New Roman" && !back.bold,
              "style JSON round trip");
        CHECK(teacher_style_from_json("{not json").glyph_size == 28, "corrupt style JSON falls back to defaults");
        CHECK(std::abs(contrast_ratio(0x000000, 0xFFFFFF) - 21.0) < 0.01 && std::abs(contrast_ratio(0x777777, 0x777777) - 1.0) < 1e-9,
              "WCAG contrast endpoints");
        CHECK(contrast_ratio(0xC60024, 0xFFF0F3) >= 4.5, "default glyph colour readable on default background");
        std::uint32_t v = 0;
        CHECK(parse_hex_color(L"#c60024", v) && v == 0xC60024 && parse_hex_color(L"fff", v) && v == 0xFFFFFF && !parse_hex_color(L"#12345", v),
              "hex parsing");
        RuntimeSnapshot snap;
        snap.teacher_style = s;
        auto sj = snapshot_from_json(snapshot_to_json(snap));
        CHECK(sj && sj->teacher_style.glyph_size == 42 && sj->teacher_style.glyph_color == 0x123456, "style travels in the snapshot");
    }

    // B1 core latency: per keystroke over realistic words (Release numbers are meaningful).
    {
        const char32_t* words[] = {U"tieengs", U"dduwowngf", U"nguyeenx", U"hoafng", U"khuyeenr", U"dowwnload", U"quas"};
        InputEngine eng;
        EmptyMacros none;
        std::vector<double> us;
        us.reserve(400000);
        for (int r = 0; r < 20000; ++r) {
            for (const char32_t* w : words) {
                for (const char32_t* p = w; *p; ++p) {
                    InputEvent ev;
                    ev.kind = EventKind::Text;
                    ev.text = std::u32string(1, *p);
                    auto t0 = std::chrono::steady_clock::now();
                    auto plan = eng.prepare(ev, none);
                    eng.resolve({plan.plan_id, {}, ApplyStatus::Applied});
                    auto t1 = std::chrono::steady_clock::now();
                    us.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
                }
                InputEvent sp;
                sp.kind = EventKind::Boundary;
                sp.boundary = BoundaryKind::Space;
                auto plan = eng.prepare(sp, none);
                eng.resolve({plan.plan_id, {}, ApplyStatus::Applied});
            }
        }
        std::sort(us.begin(), us.end());
        auto pct = [&](double p) { return us[static_cast<std::size_t>(p * (us.size() - 1))]; };
        std::printf("core keystroke latency (n=%zu): p50=%.2fus p95=%.2fus p99=%.2fus max=%.1fus\n", us.size(),
                    pct(0.5), pct(0.95), pct(0.99), us.back());
    }

    std::printf("property tests: %s (%d failures)\n", g_fail ? "FAILED" : "PASSED", g_fail);
    return g_fail ? 1 : 0;
}
