// Benchmark against VietTelex's public regression suite (telex_test_suite.csv, MIT License,
// (c) 2026 Phil Trinh — https://github.com/ptrinh/VietTelex). The CSV is NOT shipped; pass its path.
// Replays each row like a real editor: every character is one key event through the same
// FakeAdapter the golden runner uses (letters compose, other characters are boundaries), then a
// final Space commits the word; the document (minus that trailing space) is compared to
// expected_output. Results per bucket (transform / keep_as_typed / restore_raw /
// ambiguous_needs_context / cancel_keep_composed). Options = the app's defaults (Telex, spelling
// check + restore on, macros off, no auto-capitalisation).
//   bgtv_suite_bench <telex_test_suite.csv> [failures_out.tsv] [--free]
#define main golden_runner_main
#include "golden_runner.cpp"
#undef main

#include <chrono>
#include "bgtv/lexicon.hpp"
#include <cstdio>
#include <map>

namespace {
std::vector<std::string> csv_split(const std::string& line) {
    std::vector<std::string> out;
    std::string cur;
    bool q = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char ch = line[i];
        if (q) {
            if (ch == '"' && i + 1 < line.size() && line[i + 1] == '"') { cur += '"'; ++i; }
            else if (ch == '"') q = false;
            else cur += ch;
        } else if (ch == '"') q = true;
        else if (ch == ',') { out.push_back(cur); cur.clear(); }
        else cur += ch;
    }
    out.push_back(cur);
    return out;
}
struct Tally { int pass = 0, total = 0; };
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::printf("usage: bgtv_suite_bench <telex_test_suite.csv> [failures.tsv] [--free]\n");
        return 2;
    }
    if (std::string(argv[1]) == "--vn" && argc >= 3) {  // Vietnamese safety: every word of the given UTF-8 texts round-trips
        std::map<std::u32string, int> words;
        for (int i = 2; i < argc; ++i) {
            const std::u32string s = utf8_to_u32(read_file(argv[i]));
            std::u32string w;
            auto flush = [&] {
                bool vn = false;
                for (char32_t ch : w) vn = vn || (ch > 0x7F);
                if (vn && w.size() <= 12) ++words[w];
                w.clear();
            };
            for (char32_t ch : s) {
                const auto d = text::decompose(ch);
                if (d.is_letter) w.push_back(ch);
                else flush();
            }
            flush();
        }
        int ok = 0, bad = 0;
        auto table = std::make_shared<const MacroTable>(std::vector<MacroEntry>{}, 1);
        for (const auto& [w, n] : words) {
            std::u32string keys;  // Telex: base letters + mark keys, tone key at the end
            int tone = 0;
            for (char32_t ch : w) {
                const auto d = text::decompose(ch);
                const bool up = ch != text::compose(d.base, d.mod, d.tone, false);
                auto put = [&](char32_t c) { keys.push_back(up ? static_cast<char32_t>(c - 32) : c); };
                put(d.base);
                if (d.mod == text::Mod::Hat) put(d.base);
                else if (d.mod == text::Mod::Breve || d.mod == text::Mod::Horn) put(U'w');
                else if (d.mod == text::Mod::Stroke) put(U'd');
                if (d.tone) tone = d.tone;
            }
            if (tone) keys.push_back(U" sfrxj"[tone]);
            EngineOptions o;
            o.macro_enabled = false;
            FakeAdapter a(o, table, "bench");
            a.eng.set_sentence_start(SentenceStart::Unknown);
            for (char32_t ch : keys) a.key(text_event(ch));
            a.key(text_event(U' '));
            std::u32string got = a.ed().doc;
            if (!got.empty() && got.back() == U' ') got.pop_back();
            if (got == w) ++ok;
            else {
                ++bad;
                std::printf("VN FAIL %s keys=%s got=%s\n", u32_to_utf8(w).c_str(), u32_to_utf8(keys).c_str(), u32_to_utf8(got).c_str());
            }
        }
        std::printf("Vietnamese words: %d ok, %d failed (distinct words with diacritics)\n", ok, bad);
        return bad ? 1 : 0;
    }
    if (std::string(argv[1]) == "--collisions" && argc >= 3) {  // English words whose Telex form is a valid Vietnamese syllable
        std::string words = read_file(argv[2]);
        std::u32string w;
        auto flush = [&] {
            if (w.empty()) return;
            ComposerOptions co;
            TokenComposer t;
            t.set_options(co);
            for (char32_t ch : w) t.push(ch);
            const auto shown = t.rendered();
            if (shown != w && t.phase() == Phase::Composing && t.validate() == Validity::Valid)
                std::printf("%s=%s%s\n", u32_to_utf8(w).c_str(), u32_to_utf8(shown).c_str(), lex::is_common_vietnamese(shown) ? " [protected]" : "");
            w.clear();
        };
        for (char32_t ch : utf8_to_u32(words)) {
            if (ch >= U'a' && ch <= U'z') w.push_back(ch);
            else flush();
        }
        flush();
        return 0;
    }
    if (std::string(argv[1]) == "--probe") {  // debug: composer state for words
        for (int i = 2; i < argc; ++i) {
            for (bool spell : {true}) {
                ComposerOptions co;
                co.spelling_check = spell;
                TokenComposer t;
                t.set_options(co);
                for (char32_t ch : utf8_to_u32(argv[i])) t.push(ch);
                std::printf("%-12s -> %-12s phase=%s validity=%s\n", argv[i], u32_to_utf8(t.rendered()).c_str(), phase_name(t.phase()),
                            validity_name(t.validate()));
            }
            EngineOptions o;
            o.macro_enabled = false;
            auto table = std::make_shared<const MacroTable>(std::vector<MacroEntry>{}, 1);
            FakeAdapter a(o, table, "bench");
            for (char32_t ch : utf8_to_u32(argv[i])) a.key(text_event(ch));
            std::printf("   engine before space: active=%s doc=%s\n", u32_to_utf8(a.eng.active_text()).c_str(), u32_to_utf8(a.ed().doc).c_str());
            a.key(text_event(U' '));
            std::printf("   engine after space : doc=%s\n", u32_to_utf8(a.ed().doc).c_str());
        }
        return 0;
    }
    bool free_typing = false;
    for (int i = 2; i < argc; ++i)
        if (std::string(argv[i]) == "--free") free_typing = true;
    std::ifstream f(argv[1], std::ios::binary);
    if (!f) {
        std::printf("cannot open %s\n", argv[1]);
        return 3;
    }
    std::FILE* fo = (argc >= 3 && argv[2][0] != '-') ? std::fopen(argv[2], "wb") : nullptr;
    if (fo) std::fputs("bucket\tcategory\tinput\texpected\tgot\n", fo);
    std::string line;
    std::getline(f, line);  // header
    std::map<std::string, Tally> by_bucket, by_suite;
    auto table = std::make_shared<const MacroTable>(std::vector<MacroEntry>{}, 1);
    long long keys = 0;
    const auto t0 = std::chrono::steady_clock::now();
    while (std::getline(f, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        const auto c = csv_split(line);
        if (c.size() < 7) continue;
        const std::string& suite = c[0];
        const std::u32string input = utf8_to_u32(c[1]), want = utf8_to_u32(c[4]);
        const std::string& bucket = c[5];
        EngineOptions o;  // app defaults
        o.method = Method::Telex;
        o.macro_enabled = false;
        o.auto_capitalize = false;
        o.free_typing = free_typing;
        FakeAdapter a(o, table, "bench");
        a.eng.set_sentence_start(SentenceStart::Unknown);
        for (char32_t ch : input) a.key(text_event(ch));
        a.key(text_event(U' '));  // commit at a word boundary, as the controller does
        keys += static_cast<long long>(input.size()) + 1;
        std::u32string got = a.ed().doc;
        if (!got.empty() && got.back() == U' ') got.pop_back();
        bool ok = got == want;  // the suite lists accepted alternatives as "hóa / hoá"
        for (std::size_t p = 0, q; !ok && p <= want.size(); p = q + 3) {
            q = want.find(U" / ", p);
            if (q == std::u32string::npos) q = want.size();
            ok = got == want.substr(p, q - p);
            if (q == want.size()) break;
        }
        if (bucket == "ambiguous_needs_context") {  // same row typed after an English word (context)
            FakeAdapter a2(o, table, "bench");
            a2.eng.set_sentence_start(SentenceStart::Unknown);
            const std::u32string pre = U"please ";
            for (char32_t ch : pre + input) a2.key(text_event(ch));
            a2.key(text_event(U' '));
            std::u32string g2 = a2.ed().doc;
            if (!g2.empty() && g2.back() == U' ') g2.pop_back();
            auto& bc = by_bucket["ambiguous (after an English word)"];
            ++bc.total;
            if (g2 == pre + want) ++bc.pass;
        }
        auto& b = by_bucket[bucket];
        auto& s = by_suite[suite];
        ++b.total;
        ++s.total;
        if (ok) {
            ++b.pass;
            ++s.pass;
        } else if (fo) {
            std::fprintf(fo, "%s\t%s\t%s\t%s\t%s\n", bucket.c_str(), c[6].c_str(), c[1].c_str(), c[4].c_str(), u32_to_utf8(got).c_str());
        }
    }
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
    if (fo) std::fclose(fo);
    int pass = 0, total = 0;
    std::printf("VietTelex suite (%s) — Én Key engine, Telex, free typing %s\n", argv[1], free_typing ? "ON" : "OFF");
    for (const char* k : {"transform", "keep_as_typed", "restore_raw", "ambiguous_needs_context", "cancel_keep_composed", "ambiguous (after an English word)"}) {
        auto it = by_bucket.find(k);
        if (it == by_bucket.end()) continue;
        std::printf("  %-26s %5d / %5d  (%.1f%%)\n", k, it->second.pass, it->second.total, 100.0 * it->second.pass / it->second.total);
        if (std::string(k).rfind("ambiguous (", 0) == 0) continue;  // extra view, not part of the total
        pass += it->second.pass;
        total += it->second.total;
    }
    std::printf("  %-26s %5d / %5d  (%.1f%%)\n", "TOTAL", pass, total, 100.0 * pass / std::max(1, total));
    std::printf("  by suite:");
    for (auto& [k, v] : by_suite) std::printf(" %s %d/%d;", k.c_str(), v.pass, v.total);
    std::printf("\n  %.3f us per key (whole harness incl. fake editor, %lld keys)\n", us / std::max(1LL, keys), keys);
    return 0;
}
