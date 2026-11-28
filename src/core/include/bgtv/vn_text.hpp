#pragma once
// Vietnamese character tables, composition/decomposition and case helpers.
// Pure C++20; no platform dependencies.
#include <cstdint>
#include <string>

namespace bgtv::text {

enum class Mod : std::uint8_t { None, Hat, Breve, Horn, Stroke };

// Tone index: 0 none, 1 sac, 2 huyen, 3 hoi, 4 nga, 5 nang.
struct Decomposed {
    char32_t base = 0;  // lowercase ASCII base letter if is_letter, else original scalar
    bool upper = false;
    Mod mod = Mod::None;
    int tone = 0;
    bool is_letter = false;  // ASCII letter or Vietnamese precomposed letter
};

bool is_ascii_letter(char32_t c);
bool is_vowel_base(char32_t lower_base);
char32_t ascii_lower(char32_t c);
char32_t ascii_upper(char32_t c);

// Decompose a single precomposed scalar (or ASCII letter).
Decomposed decompose(char32_t c);
// Compose base + mod + tone (+case). Returns 0 if no precomposed form exists.
char32_t compose(char32_t lower_base, Mod mod, int tone, bool upper);

// NFC for the Vietnamese repertoire: combines base + U+0300/0301/0302/0303/0306/0309/031B/0323
// sequences into precomposed scalars. Other text is left unchanged.
std::u32string to_nfc_vietnamese(const std::u32string& s);
// NFD for the Vietnamese repertoire (used by the optional NFD output/converter).
std::u32string to_nfd_vietnamese(const std::u32string& s);

char32_t to_lower(char32_t c);  // Vietnamese + ASCII + Latin-1 aware
char32_t to_upper(char32_t c);
std::u32string to_lower(const std::u32string& s);
std::u32string to_upper(const std::u32string& s);
// Canonical alias key: NFC + Vietnamese/ASCII case fold. Never locale dependent.
std::u32string alias_key(const std::u32string& s);

bool is_combining_mark(char32_t c);
// Index where the last grapheme starts (base + combining marks; CRLF kept together).
std::size_t last_grapheme_start(const std::u32string& s);

std::u32string utf8_to_u32(const std::string& s);
std::string u32_to_utf8(const std::u32string& s);
std::u16string u32_to_u16(const std::u32string& s);
std::u32string u16_to_u32(const std::u16string& s);

}  // namespace bgtv::text
