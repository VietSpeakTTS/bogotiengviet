#pragma once
// Small built-in word lists used at word boundaries only (never per key on the hot path):
//  * common English words  — a Telex token whose raw keys spell one may be committed as typed;
//  * common Vietnamese syllables — protected: their Vietnamese form wins outside English context.
#include <cstddef>
#include <string>

namespace bgtv::lex {
bool is_english_word(const std::u32string& ascii_word);    // case-insensitive, ASCII letters only
bool is_common_vietnamese(const std::u32string& syllable);  // case-insensitive, NFC
std::size_t english_size();
std::size_t vietnamese_size();
}  // namespace bgtv::lex
