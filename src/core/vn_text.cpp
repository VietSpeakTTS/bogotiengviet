#include "bgtv/vn_text.hpp"

#include <array>
#include <unordered_map>

namespace bgtv::text {
namespace {

// Row = vowel form, columns = tone 0..5 (none, sac, huyen, hoi, nga, nang).
struct VowelRow {
    char32_t base;
    Mod mod;
    std::array<char32_t, 6> lower;
    std::array<char32_t, 6> upper;
};

// Data table v1 (Unicode 15 code points, Vietnamese Latin repertoire).
const VowelRow kRows[] = {
    {U'a', Mod::None, {U'a', U'á', U'à', U'ả', U'ã', U'ạ'}, {U'A', U'Á', U'À', U'Ả', U'Ã', U'Ạ'}},
    {U'a', Mod::Breve, {U'ă', U'ắ', U'ằ', U'ẳ', U'ẵ', U'ặ'}, {U'Ă', U'Ắ', U'Ằ', U'Ẳ', U'Ẵ', U'Ặ'}},
    {U'a', Mod::Hat, {U'â', U'ấ', U'ầ', U'ẩ', U'ẫ', U'ậ'}, {U'Â', U'Ấ', U'Ầ', U'Ẩ', U'Ẫ', U'Ậ'}},
    {U'e', Mod::None, {U'e', U'é', U'è', U'ẻ', U'ẽ', U'ẹ'}, {U'E', U'É', U'È', U'Ẻ', U'Ẽ', U'Ẹ'}},
    {U'e', Mod::Hat, {U'ê', U'ế', U'ề', U'ể', U'ễ', U'ệ'}, {U'Ê', U'Ế', U'Ề', U'Ể', U'Ễ', U'Ệ'}},
    {U'i', Mod::None, {U'i', U'í', U'ì', U'ỉ', U'ĩ', U'ị'}, {U'I', U'Í', U'Ì', U'Ỉ', U'Ĩ', U'Ị'}},
    {U'o', Mod::None, {U'o', U'ó', U'ò', U'ỏ', U'õ', U'ọ'}, {U'O', U'Ó', U'Ò', U'Ỏ', U'Õ', U'Ọ'}},
    {U'o', Mod::Hat, {U'ô', U'ố', U'ồ', U'ổ', U'ỗ', U'ộ'}, {U'Ô', U'Ố', U'Ồ', U'Ổ', U'Ỗ', U'Ộ'}},
    {U'o', Mod::Horn, {U'ơ', U'ớ', U'ờ', U'ở', U'ỡ', U'ợ'}, {U'Ơ', U'Ớ', U'Ờ', U'Ở', U'Ỡ', U'Ợ'}},
    {U'u', Mod::None, {U'u', U'ú', U'ù', U'ủ', U'ũ', U'ụ'}, {U'U', U'Ú', U'Ù', U'Ủ', U'Ũ', U'Ụ'}},
    {U'u', Mod::Horn, {U'ư', U'ứ', U'ừ', U'ử', U'ữ', U'ự'}, {U'Ư', U'Ứ', U'Ừ', U'Ử', U'Ữ', U'Ự'}},
    {U'y', Mod::None, {U'y', U'ý', U'ỳ', U'ỷ', U'ỹ', U'ỵ'}, {U'Y', U'Ý', U'Ỳ', U'Ỷ', U'Ỹ', U'Ỵ'}},
};

struct Tables {
    std::unordered_map<char32_t, Decomposed> dec;
    Tables() {
        for (const auto& r : kRows) {
            for (int t = 0; t < 6; ++t) {
                dec[r.lower[t]] = Decomposed{r.base, false, r.mod, t, true};
                dec[r.upper[t]] = Decomposed{r.base, true, r.mod, t, true};
            }
        }
        dec[U'đ'] = Decomposed{U'd', false, Mod::Stroke, 0, true};
        dec[U'Đ'] = Decomposed{U'd', true, Mod::Stroke, 0, true};
    }
};

const Tables& tables() {
    static const Tables t;
    return t;
}

int tone_of_mark(char32_t m) {
    switch (m) {
        case 0x0301: return 1;
        case 0x0300: return 2;
        case 0x0309: return 3;
        case 0x0303: return 4;
        case 0x0323: return 5;
        default: return 0;
    }
}
Mod mod_of_mark(char32_t m) {
    switch (m) {
        case 0x0302: return Mod::Hat;
        case 0x0306: return Mod::Breve;
        case 0x031B: return Mod::Horn;
        default: return Mod::None;
    }
}
constexpr char32_t kToneMarks[6] = {0, 0x0301, 0x0300, 0x0309, 0x0303, 0x0323};

}  // namespace

bool is_ascii_letter(char32_t c) { return (c >= U'a' && c <= U'z') || (c >= U'A' && c <= U'Z'); }
bool is_vowel_base(char32_t b) {
    return b == U'a' || b == U'e' || b == U'i' || b == U'o' || b == U'u' || b == U'y';
}
char32_t ascii_lower(char32_t c) { return (c >= U'A' && c <= U'Z') ? c + 32 : c; }
char32_t ascii_upper(char32_t c) { return (c >= U'a' && c <= U'z') ? c - 32 : c; }

Decomposed decompose(char32_t c) {
    if (is_ascii_letter(c)) return Decomposed{ascii_lower(c), c >= U'A' && c <= U'Z', Mod::None, 0, true};
    const auto& d = tables().dec;
    auto it = d.find(c);
    if (it != d.end()) return it->second;
    return Decomposed{c, false, Mod::None, 0, false};
}

char32_t compose(char32_t base, Mod mod, int tone, bool upper) {
    if (base == U'd') {
        if (mod == Mod::Stroke) return upper ? U'Đ' : U'đ';
        if (mod == Mod::None && tone == 0) return upper ? U'D' : U'd';
        return 0;
    }
    if (tone < 0 || tone > 5) return 0;
    for (const auto& r : kRows) {
        if (r.base == base && r.mod == mod) return upper ? r.upper[tone] : r.lower[tone];
    }
    if (mod == Mod::None && tone == 0 && base >= U'a' && base <= U'z') return upper ? ascii_upper(base) : base;
    return 0;
}

bool is_combining_mark(char32_t c) {
    return (c >= 0x0300 && c <= 0x036F) || (c >= 0x1AB0 && c <= 0x1AFF) || (c >= 0x1DC0 && c <= 0x1DFF) ||
           (c >= 0x20D0 && c <= 0x20FF) || (c >= 0xFE20 && c <= 0xFE2F) || c == 0x200D ||
           (c >= 0xFE00 && c <= 0xFE0F);
}

std::u32string to_nfc_vietnamese(const std::u32string& s) {
    std::u32string out;
    out.reserve(s.size());
    std::size_t i = 0;
    while (i < s.size()) {
        char32_t c = s[i];
        Decomposed d = decompose(c);
        std::size_t j = i + 1;
        if (d.is_letter) {
            Mod mod = d.mod;
            int tone = d.tone;
            std::u32string leftovers;
            while (j < s.size() && is_combining_mark(s[j])) {
                char32_t m = s[j];
                int t = tone_of_mark(m);
                Mod mm = mod_of_mark(m);
                if (t != 0 && tone == 0) tone = t;
                else if (mm != Mod::None && mod == Mod::None) mod = mm;
                else leftovers.push_back(m);
                ++j;
            }
            char32_t composed = compose(d.base, mod, tone, d.upper);
            if (composed != 0) {
                out.push_back(composed);
                out += leftovers;
            } else {
                out.append(s, i, j - i);
            }
        } else {
            out.push_back(c);
        }
        i = j;
    }
    return out;
}

std::u32string to_nfd_vietnamese(const std::u32string& s) {
    std::u32string out;
    for (char32_t c : s) {
        Decomposed d = decompose(c);
        if (!d.is_letter || (d.mod == Mod::None && d.tone == 0) || d.mod == Mod::Stroke) {
            out.push_back(c);
            continue;
        }
        out.push_back(d.upper ? ascii_upper(d.base) : d.base);
        if (d.mod == Mod::Hat) out.push_back(0x0302);
        if (d.mod == Mod::Breve) out.push_back(0x0306);
        if (d.mod == Mod::Horn) out.push_back(0x031B);
        if (d.tone) out.push_back(kToneMarks[d.tone]);
    }
    return out;
}

char32_t to_lower(char32_t c) {
    if (c >= U'A' && c <= U'Z') return c + 32;
    Decomposed d = decompose(c);
    if (d.is_letter && d.upper) {
        char32_t r = compose(d.base, d.mod, d.tone, false);
        if (r) return r;
    }
    if ((c >= 0xC0 && c <= 0xDE && c != 0xD7)) return c + 32;
    return c;
}
char32_t to_upper(char32_t c) {
    if (c >= U'a' && c <= U'z') return c - 32;
    Decomposed d = decompose(c);
    if (d.is_letter && !d.upper) {
        char32_t r = compose(d.base, d.mod, d.tone, true);
        if (r) return r;
    }
    if ((c >= 0xE0 && c <= 0xFE && c != 0xF7)) return c - 32;
    return c;
}
std::u32string to_lower(const std::u32string& s) {
    std::u32string r(s);
    for (auto& c : r) c = to_lower(c);
    return r;
}
std::u32string to_upper(const std::u32string& s) {
    std::u32string r(s);
    for (auto& c : r) c = to_upper(c);
    return r;
}
std::u32string alias_key(const std::u32string& s) { return to_lower(to_nfc_vietnamese(s)); }

std::size_t last_grapheme_start(const std::u32string& s) {
    if (s.empty()) return 0;
    std::size_t i = s.size() - 1;
    if (s[i] == U'\n' && i > 0 && s[i - 1] == U'\r') return i - 1;
    while (i > 0 && is_combining_mark(s[i])) --i;
    // Keep emoji ZWJ sequences together (simplified UAX #29 GB11 handling).
    while (i >= 2 && s[i - 1] == 0x200D) {
        i -= 2;
        while (i > 0 && is_combining_mark(s[i])) --i;
    }
    return i;
}

std::u32string utf8_to_u32(const std::string& s) {
    std::u32string out;
    std::size_t i = 0;
    while (i < s.size()) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        char32_t cp;
        int extra;
        if (c < 0x80) { cp = c; extra = 0; }
        else if ((c >> 5) == 6) { cp = c & 0x1F; extra = 1; }
        else if ((c >> 4) == 14) { cp = c & 0x0F; extra = 2; }
        else if ((c >> 3) == 30) { cp = c & 0x07; extra = 3; }
        else { out.push_back(0xFFFD); ++i; continue; }
        bool bad = false;
        for (int k = 1; k <= extra; ++k) {
            if (i + k >= s.size()) { bad = true; break; }
            unsigned char cc = static_cast<unsigned char>(s[i + k]);
            if ((cc >> 6) != 2) { bad = true; break; }
            cp = (cp << 6) | (cc & 0x3F);
        }
        if (bad) { out.push_back(0xFFFD); ++i; continue; }
        out.push_back(cp);
        i += extra + 1;
    }
    return out;
}

std::string u32_to_utf8(const std::u32string& s) {
    std::string out;
    for (char32_t c : s) {
        if (c < 0x80) out.push_back(static_cast<char>(c));
        else if (c < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (c >> 6)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        } else if (c < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (c >> 12)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (c >> 18)));
            out.push_back(static_cast<char>(0x80 | ((c >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
        }
    }
    return out;
}

std::u16string u32_to_u16(const std::u32string& s) {
    std::u16string out;
    for (char32_t c : s) {
        if (c >= 0x10000) {
            c -= 0x10000;
            out.push_back(static_cast<char16_t>(0xD800 + (c >> 10)));
            out.push_back(static_cast<char16_t>(0xDC00 + (c & 0x3FF)));
        } else {
            out.push_back(static_cast<char16_t>(c));
        }
    }
    return out;
}

std::u32string u16_to_u32(const std::u16string& s) {
    std::u32string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        char16_t c = s[i];
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < s.size() && s[i + 1] >= 0xDC00 && s[i + 1] <= 0xDFFF) {
            out.push_back(0x10000 + ((static_cast<char32_t>(c) - 0xD800) << 10) + (s[i + 1] - 0xDC00));
            ++i;
        } else {
            out.push_back(c);
        }
    }
    return out;
}

}  // namespace bgtv::text
