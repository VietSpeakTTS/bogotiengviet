#include "bgtv/converter.hpp"

#include "bgtv/vn_text.hpp"

namespace bgtv::convert {
using text::Mod;

const std::vector<Capability>& capabilities() {
    static const std::vector<Capability> caps = {
        {Encoding::UnicodeNFC, "unicode_nfc", L"Unicode dựng sẵn (NFC)", true, L""},
        {Encoding::UnicodeNFD, "unicode_nfd", L"Unicode tổ hợp (NFD)", true, L""},
        {Encoding::Viqr, "viqr", L"VIQR (RFC 1456)", true, L""},
        {Encoding::Tcvn3, "tcvn3", L"TCVN3 (ABC)", false,
         L"Chưa khả dụng trong bản này: chưa có bảng ánh xạ TCVN3 đã kiểm chứng và test round-trip."},
        {Encoding::VniWindows, "vni_windows", L"VNI Windows", false,
         L"Chưa khả dụng trong bản này: chưa có bảng ánh xạ VNI Windows đã kiểm chứng và test round-trip."},
    };
    return caps;
}

bool is_available(Encoding e) {
    for (const auto& c : capabilities())
        if (c.encoding == e) return c.available;
    return false;
}

namespace {
char32_t tone_symbol(int t) {
    static const char32_t s[6] = {0, U'\'', U'`', U'?', U'~', U'.'};
    return s[t];
}
bool is_mark_char(char32_t c) {
    return c == U'\'' || c == U'`' || c == U'?' || c == U'~' || c == U'.' || c == U'^' || c == U'(' || c == U'+' ||
           c == U'\\';
}
}  // namespace

std::u32string unicode_to_viqr(const std::u32string& in, std::size_t* unrep) {
    std::u32string s = text::to_nfc_vietnamese(in);
    std::u32string out;
    bool prev_vowel = false;
    char32_t prev_d = 0;
    for (char32_t c : s) {
        auto d = text::decompose(c);
        if (d.is_letter) {
            char32_t base = d.upper ? text::ascii_upper(d.base) : d.base;
            if (d.base == U'd' && d.mod == Mod::Stroke) {
                out.push_back(base);
                out.push_back(d.upper ? U'D' : U'd');
                prev_vowel = false;
                prev_d = 0;
                continue;
            }
            if (d.base == U'd' && prev_d) out.push_back(U'\\');  // literal "dd"
            out.push_back(base);
            if (d.mod == Mod::Hat) out.push_back(U'^');
            if (d.mod == Mod::Breve) out.push_back(U'(');
            if (d.mod == Mod::Horn) out.push_back(U'+');
            if (d.tone) out.push_back(tone_symbol(d.tone));
            prev_vowel = text::is_vowel_base(d.base);
            prev_d = d.base == U'd' ? c : 0;
            continue;
        }
        if (text::is_combining_mark(c) && unrep) ++*unrep;
        if (is_mark_char(c) && (prev_vowel || c == U'\\')) out.push_back(U'\\');
        out.push_back(c);
        prev_vowel = false;
        prev_d = 0;
    }
    return out;
}

std::u32string viqr_to_unicode(const std::u32string& s) {
    std::u32string out;
    std::size_t i = 0;
    while (i < s.size()) {
        char32_t c = s[i];
        if (c == U'\\' && i + 1 < s.size()) {
            out.push_back(s[i + 1]);
            i += 2;
            continue;
        }
        if (text::is_ascii_letter(c)) {
            char32_t base = text::ascii_lower(c);
            bool upper = c != base;
            if (base == U'd' && i + 1 < s.size() && text::ascii_lower(s[i + 1]) == U'd') {
                out.push_back(upper ? U'Đ' : U'đ');
                i += 2;
                continue;
            }
            Mod mod = Mod::None;
            int tone = 0;
            std::size_t j = i + 1;
            if (text::is_vowel_base(base)) {
                if (j < s.size()) {
                    char32_t m = s[j];
                    if (m == U'^' && (base == U'a' || base == U'e' || base == U'o')) { mod = Mod::Hat; ++j; }
                    else if (m == U'(' && base == U'a') { mod = Mod::Breve; ++j; }
                    else if (m == U'+' && (base == U'o' || base == U'u')) { mod = Mod::Horn; ++j; }
                }
                if (j < s.size()) {
                    switch (s[j]) {
                        case U'\'': tone = 1; break;
                        case U'`': tone = 2; break;
                        case U'?': tone = 3; break;
                        case U'~': tone = 4; break;
                        case U'.': tone = 5; break;
                        default: break;
                    }
                    if (tone) ++j;
                }
            }
            char32_t r = text::compose(base, mod, tone, upper);
            if (r == 0) {
                out.push_back(c);
                ++i;
                continue;
            }
            out.push_back(r);
            i = j;
            continue;
        }
        out.push_back(c);
        ++i;
    }
    return text::to_nfc_vietnamese(out);
}

Result convert(const std::u32string& input, Encoding from, Encoding to) {
    Result r;
    if (!is_available(from) || !is_available(to)) {
        r.status = Status::Unsupported;
        return r;
    }
    std::u32string uni;
    switch (from) {
        case Encoding::Viqr: uni = viqr_to_unicode(input); break;
        default: uni = text::to_nfc_vietnamese(input); break;
    }
    switch (to) {
        case Encoding::UnicodeNFC: r.text = uni; break;
        case Encoding::UnicodeNFD: r.text = text::to_nfd_vietnamese(uni); break;
        case Encoding::Viqr: r.text = unicode_to_viqr(uni, &r.unrepresentable); break;
        default: r.status = Status::Unsupported; return r;
    }
    if (r.unrepresentable) r.status = Status::Unrepresentable;
    return r;
}

}  // namespace bgtv::convert
