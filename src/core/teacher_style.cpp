#include "bgtv/teacher_style.hpp"

#include <algorithm>
#include <cmath>
#include <cwctype>

#include "bgtv/vn_text.hpp"
#include "json.hpp"

namespace bgtv {
using namespace teacher_limits;

TeacherStyle apply_teacher_preset(TeacherStyle s, TeacherPreset p) {
    switch (p) {
        case TeacherPreset::Small: s.glyph_size = 18; s.formula_size = 11; s.gap = 4; s.radius = 4; break;
        case TeacherPreset::Standard: s.glyph_size = 28; s.formula_size = 14; s.gap = 6; s.radius = 6; break;
        case TeacherPreset::Learning: s.glyph_size = 42; s.formula_size = 18; s.gap = 8; s.radius = 8; break;
        case TeacherPreset::Huge: s.glyph_size = 64; s.formula_size = 26; s.gap = 10; s.radius = 10; break;
    }
    return clamp_teacher_style(s);
}

TeacherStyle teacher_preset(TeacherPreset p) { return apply_teacher_preset(TeacherStyle{}, p); }

TeacherStyle clamp_teacher_style(TeacherStyle s) {
    s.glyph_size = std::clamp(s.glyph_size, kGlyphMin, kGlyphMax);
    s.formula_size = std::clamp(s.formula_size, kFormulaMin, kFormulaMax);
    s.gap = std::clamp(s.gap, kGapMin, kGapMax);
    s.radius = std::clamp(s.radius, kRadiusMin, kRadiusMax);
    s.opacity = std::clamp(s.opacity, kOpacityMin, kOpacityMax);
    for (auto* c : {&s.glyph_color, &s.formula_color, &s.bg_color, &s.border_color}) *c &= 0xFFFFFF;
    // Font names come from the user/DB: keep them short and printable.
    std::wstring f;
    for (wchar_t ch : s.font_family)
        if (ch >= 0x20 && ch != 0x7F) f.push_back(ch);
    if (f.size() > 64) f.resize(64);
    s.font_family = f.empty() ? L"Segoe UI" : f;
    return s;
}

namespace {
std::string w2u(const std::wstring& w) { return text::u32_to_utf8(text::u16_to_u32(std::u16string(w.begin(), w.end()))); }
std::wstring u2w(const std::string& s) {
    auto u = text::u32_to_u16(text::utf8_to_u32(s));
    return std::wstring(u.begin(), u.end());
}
}  // namespace

std::wstring hex_color(std::uint32_t c) {
    wchar_t b[8];
    static const wchar_t* d = L"0123456789ABCDEF";
    b[0] = L'#';
    for (int i = 0; i < 6; ++i) b[1 + i] = d[(c >> (20 - 4 * i)) & 0xF];
    b[7] = 0;
    return b;
}

bool parse_hex_color(const std::wstring& in, std::uint32_t& out) {
    std::wstring s;
    for (wchar_t ch : in)
        if (!std::iswspace(ch)) s.push_back(ch);
    if (!s.empty() && s[0] == L'#') s.erase(0, 1);
    if (s.size() == 3) s = {s[0], s[0], s[1], s[1], s[2], s[2]};
    if (s.size() != 6) return false;
    std::uint32_t v = 0;
    for (wchar_t ch : s) {
        int d;
        if (ch >= L'0' && ch <= L'9') d = ch - L'0';
        else if (ch >= L'a' && ch <= L'f') d = ch - L'a' + 10;
        else if (ch >= L'A' && ch <= L'F') d = ch - L'A' + 10;
        else return false;
        v = (v << 4) | static_cast<std::uint32_t>(d);
    }
    out = v;
    return true;
}

std::string teacher_style_to_json(const TeacherStyle& in) {
    const TeacherStyle s = clamp_teacher_style(in);
    json::Object o;
    o.emplace_back("glyph_color", w2u(hex_color(s.glyph_color)));
    o.emplace_back("formula_color", w2u(hex_color(s.formula_color)));
    o.emplace_back("bg_color", w2u(hex_color(s.bg_color)));
    o.emplace_back("border_color", w2u(hex_color(s.border_color)));
    o.emplace_back("glyph_size", s.glyph_size);
    o.emplace_back("formula_size", s.formula_size);
    o.emplace_back("font_family", w2u(s.font_family));
    o.emplace_back("bold", s.bold);
    o.emplace_back("gap", s.gap);
    o.emplace_back("radius", s.radius);
    o.emplace_back("opacity", s.opacity);
    return json::dump(json::Value(std::move(o)), -1);
}

TeacherStyle teacher_style_from_json(const std::string& utf8) {
    TeacherStyle s;
    try {
        auto j = json::parse(utf8);
        auto col = [&](const char* k, std::uint32_t& dst) {
            std::uint32_t v = 0;
            if (j[k].is_string() && parse_hex_color(u2w(j[k].as_string()), v)) dst = v;
        };
        auto num = [&](const char* k, int& dst) {
            if (j[k].is_number()) dst = static_cast<int>(std::lround(j[k].as_number()));
        };
        col("glyph_color", s.glyph_color);
        col("formula_color", s.formula_color);
        col("bg_color", s.bg_color);
        col("border_color", s.border_color);
        num("glyph_size", s.glyph_size);
        num("formula_size", s.formula_size);
        if (j["font_family"].is_string()) s.font_family = u2w(j["font_family"].as_string());
        if (j["bold"].is_bool()) s.bold = j["bold"].as_bool();
        num("gap", s.gap);
        num("radius", s.radius);
        num("opacity", s.opacity);
    } catch (...) {
        return TeacherStyle{};
    }
    return clamp_teacher_style(s);
}

double contrast_ratio(std::uint32_t a, std::uint32_t b) {
    auto lum = [](std::uint32_t c) {
        auto ch = [](std::uint32_t v) {
            const double x = v / 255.0;
            return x <= 0.03928 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * ch((c >> 16) & 0xFF) + 0.7152 * ch((c >> 8) & 0xFF) + 0.0722 * ch(c & 0xFF);
    };
    double l1 = lum(a), l2 = lum(b);
    if (l1 < l2) std::swap(l1, l2);
    return (l1 + 0.05) / (l2 + 0.05);
}

}  // namespace bgtv
