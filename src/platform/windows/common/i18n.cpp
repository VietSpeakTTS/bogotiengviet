#include "i18n.hpp"

#include <atomic>
#include <unordered_map>

namespace bgtv::i18n {
namespace {
struct Pair {
    const wchar_t* vi;
    const wchar_t* tr;
};
// Each table has the same keys in the same order (i18n_en.inc is the master list).
const Pair kEn[] = {
#include "i18n_en.inc"
};
const Pair kZh[] = {
#include "i18n_zh.inc"
};
const Pair kEs[] = {
#include "i18n_es.inc"
};
const Pair kFr[] = {
#include "i18n_fr.inc"
};
const Pair kDe[] = {
#include "i18n_de.inc"
};
const Pair kPt[] = {
#include "i18n_pt.inc"
};
const Pair kRu[] = {
#include "i18n_ru.inc"
};
const Pair kJa[] = {
#include "i18n_ja.inc"
};
const Pair kKo[] = {
#include "i18n_ko.inc"
};
const Pair kId[] = {
#include "i18n_id.inc"
};

struct LangInfo {
    const char* code;
    const wchar_t* native;
    const Pair* table;
    std::size_t size;
};
const LangInfo kLangs[kLangCount] = {
    {"vi", L"Tiếng Việt", nullptr, 0},
    {"en", L"English", kEn, std::size(kEn)},
    {"zh", L"中文 (简体)", kZh, std::size(kZh)},
    {"es", L"Español", kEs, std::size(kEs)},
    {"fr", L"Français", kFr, std::size(kFr)},
    {"de", L"Deutsch", kDe, std::size(kDe)},
    {"pt", L"Português", kPt, std::size(kPt)},
    {"ru", L"Русский", kRu, std::size(kRu)},
    {"ja", L"日本語", kJa, std::size(kJa)},
    {"ko", L"한국어", kKo, std::size(kKo)},
    {"id", L"Bahasa Indonesia", kId, std::size(kId)},
};

using Map = std::unordered_map<std::wstring_view, const wchar_t*>;
const Map& map_for(Lang l) {
    static const auto maps = [] {
        auto* m = new Map[kLangCount];
        for (int i = 0; i < kLangCount; ++i) {
            m[i].reserve(kLangs[i].size * 2);
            for (std::size_t k = 0; k < kLangs[i].size; ++k) m[i].emplace(kLangs[i].table[k].vi, kLangs[i].table[k].tr);
        }
        return m;
    }();
    return maps[static_cast<int>(l)];
}
int idx(Lang l) {
    const int i = static_cast<int>(l);
    return i >= 0 && i < kLangCount ? i : 0;
}
std::atomic<Lang> g_lang{Lang::Vi};
}  // namespace

void set_lang(Lang l) { g_lang = static_cast<Lang>(idx(l)); }
Lang lang() { return g_lang; }
const wchar_t* tr(const wchar_t* vi) {
    const Lang l = g_lang;
    if (!vi || l == Lang::Vi) return vi;
    const Map& m = map_for(l);
    auto it = m.find(vi);
    return it == m.end() ? vi : it->second;
}
const char* code(Lang l) { return kLangs[idx(l)].code; }
const wchar_t* native_name(Lang l) { return kLangs[idx(l)].native; }
Lang from_code(std::string_view c) {
    for (int i = 0; i < kLangCount; ++i)
        if (c == kLangs[i].code) return static_cast<Lang>(i);
    return Lang::Vi;
}
std::string normalize_code(std::string_view c) { return code(from_code(c)); }
std::size_t table_size(Lang l) { return kLangs[idx(l)].size; }
bool has(const wchar_t* vi, Lang l) { return vi && l != Lang::Vi && map_for(l).count(vi) != 0; }

}  // namespace bgtv::i18n
