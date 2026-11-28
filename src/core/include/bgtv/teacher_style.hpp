#pragma once
// Appearance of the teacher (suggestion) bar. Pure data + validation; rendering lives in the
// platform layer. Colours are 0xRRGGBB. Sizes are DIPs.
#include <cstdint>
#include <string>

namespace bgtv {

struct TeacherStyle {
    std::uint32_t glyph_color = 0xC60024;    // màu chữ gợi ý (ơ, ô, à…)
    std::uint32_t formula_color = 0x5E626A;  // màu công thức gõ (o + w)
    std::uint32_t bg_color = 0xFFF0F3;       // màu nền ô
    std::uint32_t border_color = 0xEAB8C1;   // màu đường viền ô
    int glyph_size = 28;                     // 16..72 DIP
    int formula_size = 14;                   // 10..32 DIP
    std::wstring font_family = L"Segoe UI";
    bool bold = true;
    int gap = 6;          // 0..24 DIP between cells
    int radius = 6;       // 0..24 DIP
    int opacity = 100;    // 30..100 %
};

enum class TeacherPreset { Small, Standard, Learning, Huge };

namespace teacher_limits {
inline constexpr int kGlyphMin = 16, kGlyphMax = 72, kFormulaMin = 10, kFormulaMax = 32;
inline constexpr int kGapMin = 0, kGapMax = 24, kRadiusMin = 0, kRadiusMax = 24, kOpacityMin = 30, kOpacityMax = 100;
}

TeacherStyle teacher_preset(TeacherPreset p);  // keeps colours/font of a default style
// Applies only the size part of a preset to an existing style (colours/font kept).
TeacherStyle apply_teacher_preset(TeacherStyle s, TeacherPreset p);
TeacherStyle clamp_teacher_style(TeacherStyle s);
std::string teacher_style_to_json(const TeacherStyle& s);
TeacherStyle teacher_style_from_json(const std::string& utf8);  // invalid/missing fields -> defaults, clamped

// WCAG 2.x relative luminance contrast ratio (1..21). Readable text: >= 4.5.
double contrast_ratio(std::uint32_t a, std::uint32_t b);
// "#RRGGBB" / "RRGGBB" / "#RGB" -> colour; false if invalid.
bool parse_hex_color(const std::wstring& s, std::uint32_t& out);
std::wstring hex_color(std::uint32_t c);

}  // namespace bgtv
