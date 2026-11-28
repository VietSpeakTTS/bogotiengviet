#pragma once
// C++ view of resources/app_info.h (single source of product identity). All UI text that names the
// product, its version, slogan or copyright must come from here.
#include <cstdint>
#include <string_view>

#include "../../../../resources/app_info.h"

#define APPINFO_WIDEN2(x) L##x
#define APPINFO_WIDEN(x) APPINFO_WIDEN2(x)

namespace AppInfo {
inline constexpr std::wstring_view ProductName = APPINFO_WIDEN(APPINFO_PRODUCT_NAME);
inline constexpr std::wstring_view BrandName = APPINFO_WIDEN(APPINFO_BRAND_NAME);
inline constexpr std::wstring_view BrandFirst = APPINFO_WIDEN(APPINFO_BRAND_FIRST);
inline constexpr std::wstring_view BrandSecond = APPINFO_WIDEN(APPINFO_BRAND_SECOND);
inline constexpr std::wstring_view ProductNameAscii = APPINFO_WIDEN(APPINFO_PRODUCT_NAME_ASCII);
inline constexpr std::wstring_view ProductSubtitle = APPINFO_WIDEN(APPINFO_PRODUCT_SUBTITLE);
inline constexpr std::wstring_view ProductDescription = APPINFO_WIDEN(APPINFO_DESCRIPTION);
inline constexpr std::wstring_view ProductDescriptionVi = APPINFO_WIDEN(APPINFO_DESCRIPTION_VI);
inline constexpr int VersionMajor = APPINFO_VERSION_MAJOR;
inline constexpr int VersionMinor = APPINFO_VERSION_MINOR;
inline constexpr int VersionPatch = APPINFO_VERSION_PATCH;
inline constexpr std::wstring_view Version = APPINFO_WIDEN(APPINFO_VERSION);
inline constexpr std::wstring_view Slogan = APPINFO_WIDEN(APPINFO_SLOGAN);
inline constexpr std::wstring_view Developer = APPINFO_WIDEN(APPINFO_DEVELOPER);
inline constexpr std::wstring_view TechnologyProvider = APPINFO_WIDEN(APPINFO_TECH_PROVIDER);
inline constexpr std::wstring_view Copyright = APPINFO_WIDEN(APPINFO_COPYRIGHT);
inline constexpr std::wstring_view RightsReserved = APPINFO_WIDEN(APPINFO_RIGHTS);
inline constexpr std::wstring_view ExecutableName = APPINFO_WIDEN(APPINFO_EXE_NAME);
inline constexpr std::wstring_view WebsiteUrl = APPINFO_WIDEN(APPINFO_WEBSITE_URL);
inline constexpr std::wstring_view WebsiteDisplayName = APPINFO_WIDEN(APPINFO_WEBSITE_NAME);
inline constexpr std::uint32_t PrimaryColorHex = APPINFO_PRIMARY_COLOR;
// NUL-terminated pointers for Win32 APIs (string_view literals above are NUL-terminated).
inline const wchar_t* c(std::wstring_view v) { return v.data(); }
}  // namespace AppInfo
