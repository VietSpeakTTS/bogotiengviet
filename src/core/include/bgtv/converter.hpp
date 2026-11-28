#pragma once
// TextConverter: separate from the key mapper. Only encodings with a verified mapping are
// enabled; others report Unsupported instead of silently returning unchanged text.
#include <string>
#include <vector>

namespace bgtv::convert {

enum class Encoding { UnicodeNFC, UnicodeNFD, Viqr, Tcvn3, VniWindows };

struct Capability {
    Encoding encoding;
    const char* id;
    const wchar_t* label;
    bool available;
    const wchar_t* reason;  // why unavailable
};

const std::vector<Capability>& capabilities();
bool is_available(Encoding e);

enum class Status { Ok, Unsupported, Unrepresentable };
struct Result {
    Status status = Status::Ok;
    std::u32string text;
    std::size_t unrepresentable = 0;  // count of scalars that could not be mapped (kept as-is)
};

// Text in any supported encoding (as Unicode scalars for VIQR/Unicode forms) -> target encoding.
Result convert(const std::u32string& input, Encoding from, Encoding to);

// Unicode <-> VIQR (RFC 1456 mnemonics). Unicode output is NFC.
std::u32string unicode_to_viqr(const std::u32string& s, std::size_t* unrepresentable = nullptr);
std::u32string viqr_to_unicode(const std::u32string& s);

}  // namespace bgtv::convert
