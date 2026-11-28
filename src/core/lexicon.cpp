#include "bgtv/lexicon.hpp"

#include <string>
#include <unordered_set>

#include "bgtv/vn_text.hpp"

namespace bgtv::lex {
namespace {
std::unordered_set<std::u32string> build(const char* utf8) {
    std::unordered_set<std::u32string> s;
    const std::u32string all = text::utf8_to_u32(utf8);
    std::u32string w;
    auto flush = [&] {
        if (!w.empty()) s.insert(w);
        w.clear();
    };
    for (char32_t c : all) {
        if (c == U' ' || c == U'\n' || c == U'\r' || c == U'\t') flush();
        else w.push_back(c);
    }
    flush();
    return s;
}
const std::unordered_set<std::u32string>& english() {
    static const auto s = build(
#include "lexicon_en.inc"
    );
    return s;
}
const std::unordered_set<std::u32string>& vietnamese() {
    static const auto s = build(
#include "lexicon_vi.inc"
    );
    return s;
}
std::u32string lower(const std::u32string& w) {
    std::u32string o;
    for (char32_t c : w) {
        const auto d = text::decompose(c);
        o.push_back(d.is_letter ? text::compose(d.base, d.mod, d.tone, false) : c);
    }
    return o;
}
}  // namespace

bool is_english_word(const std::u32string& w) {
    if (w.empty() || w.size() > 24) return false;
    std::u32string l;
    for (char32_t c : w) {
        if (!text::is_ascii_letter(c)) return false;
        l.push_back(text::ascii_lower(c));
    }
    if (english().count(l)) return true;
    // Regular plurals / 3rd person of words of 4+ letters: chairs, charts, users, watches. Short stems are\n    // excluded: stem(3)+s is exactly how Telex types a sắc tone (nuts = nút, toos = tố, cows = cớ).
    if (l.size() >= 5 && l.back() == U's') {
        if (english().count(l.substr(0, l.size() - 1))) return true;
        if (l.size() >= 6 && l[l.size() - 2] == U'e' && english().count(l.substr(0, l.size() - 2))) return true;
    }
    return false;
}

bool is_common_vietnamese(const std::u32string& w) {
    if (w.empty() || w.size() > 12) return false;
    return vietnamese().count(lower(text::to_nfc_vietnamese(w))) != 0;
}

std::size_t english_size() { return english().size(); }
std::size_t vietnamese_size() { return vietnamese().size(); }

}  // namespace bgtv::lex
