#pragma once
// UI language. Source strings are Vietnamese; TR() returns the translation for the selected language
// from the built-in tables (unknown strings fall back to the Vietnamese source).
// Strings are looked up at use time, so switching language takes effect on the next repaint.
#include <cstddef>
#include <string>
#include <string_view>

namespace bgtv::i18n {
enum class Lang { Vi, En, Zh, Es, Fr, De, Pt, Ru, Ja, Ko, Id, Count };
inline constexpr int kLangCount = static_cast<int>(Lang::Count);

void set_lang(Lang l);
Lang lang();
const wchar_t* tr(const wchar_t* vi);

const char* code(Lang l);                  // "vi", "en", "zh", ...
Lang from_code(std::string_view code);     // unknown -> Vi
const wchar_t* native_name(Lang l);        // "Tiếng Việt", "English", "中文 (简体)", ...
std::string normalize_code(std::string_view code);  // unknown -> "vi"

std::size_t table_size(Lang l = Lang::En);
bool has(const wchar_t* vi, Lang l = Lang::En);  // tests: is this source string translated?
}  // namespace bgtv::i18n

inline const wchar_t* TR(const wchar_t* vi) { return bgtv::i18n::tr(vi); }
inline std::wstring TR(const std::wstring& vi) { return bgtv::i18n::tr(vi.c_str()); }
