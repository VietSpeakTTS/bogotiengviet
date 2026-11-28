#include "bgtv/profiles.hpp"

#include <cwctype>

namespace bgtv {

std::wstring normalize_match_key(MatchKind kind, const std::wstring& v) {
    std::wstring s;
    s.reserve(v.size());
    for (wchar_t c : v) s.push_back(c == L'/' ? L'\\' : static_cast<wchar_t>(std::towlower(c)));
    if (kind == MatchKind::ExeName) {
        auto pos = s.find_last_of(L'\\');
        if (pos != std::wstring::npos) s = s.substr(pos + 1);
    }
    return s;
}

ResolvedProfile resolve_profile(const std::vector<AppProfile>& profiles, const AppIdentity& app) {
    ResolvedProfile r;
    const std::wstring path = normalize_match_key(MatchKind::FullPath, app.full_path);
    const std::wstring exe = normalize_match_key(MatchKind::ExeName, app.exe_name.empty() ? app.full_path : app.exe_name);
    const std::wstring pkg = normalize_match_key(MatchKind::PackageFamily, app.package_family);
    const AppProfile* specific = nullptr;
    const AppProfile* by_exe = nullptr;
    for (const auto& p : profiles) {
        if (!p.enabled) continue;
        const std::wstring key = normalize_match_key(p.match_kind, p.match_value);
        bool hit = false;
        switch (p.match_kind) {
            case MatchKind::FullPath: hit = !path.empty() && key == path; break;
            case MatchKind::PackageFamily: hit = !pkg.empty() && key == pkg; break;
            case MatchKind::ExeName: hit = !exe.empty() && key == exe; break;
        }
        if (!hit) continue;
        if (p.exclude_input) r.excluded = true;  // explicit exclusion beats every override
        if (p.match_kind == MatchKind::ExeName) {
            if (!by_exe) by_exe = &p;
        } else if (!specific) {
            specific = &p;
        }
    }
    r.profile = specific ? specific : by_exe;
    return r;
}

EngineOptions apply_profile(EngineOptions o, const AppProfile* p) {
    if (!p) return o;
    if (p->vietnamese_enabled) o.vietnamese_enabled = *p->vietnamese_enabled;
    if (p->method) o.method = *p->method;
    if (p->teacher_enabled) o.teacher_enabled = *p->teacher_enabled;
    if (p->macro_enabled) o.macro_enabled = *p->macro_enabled;
    if (p->speech_enabled) o.speech_enabled = *p->speech_enabled;
    if (p->reopen_previous) o.reopen_previous_owned_token = *p->reopen_previous;
    if (p->tone_placement) o.tone_placement = *p->tone_placement;
    return o;
}

const char* method_id(Method m) {
    switch (m) {
        case Method::Telex: return "telex";
        case Method::Vni: return "vni";
        case Method::SimpleTelex: return "simple_telex";
        case Method::Viqr: return "viqr";
    }
    return "telex";
}

std::optional<Method> method_from_id(const std::string& s) {
    if (s == "telex") return Method::Telex;
    if (s == "vni") return Method::Vni;
    if (s == "simple_telex") return Method::SimpleTelex;
    if (s == "viqr") return Method::Viqr;
    return std::nullopt;
}

}  // namespace bgtv
