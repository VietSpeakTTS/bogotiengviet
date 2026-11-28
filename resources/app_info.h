/* Én Key - Bộ gõ tiếng Việt: the ONE source of product identity (UTF-8).
   Used by C++ (src/platform/windows/common/app_info.hpp), every .rc VERSIONINFO (resources/version.rc)
   and the installer (scripts/package.ps1 parses the APPINFO_* lines and passes them to ISCC /D).
   Only plain "#define NAME value" lines: keep it parseable by rc.exe, cl.exe and the packaging script.
   Technical identifiers (window classes, mutexes, TSF CLSID/profile GUID, data folder, registry
   value names, installer AppId) are intentionally NOT derived from these display strings. */
#ifndef ENKEY_APP_INFO_H
#define ENKEY_APP_INFO_H

#define APPINFO_PRODUCT_NAME "Én Key - Bộ gõ tiếng Việt"
#define APPINFO_BRAND_NAME "Én Key"
#define APPINFO_BRAND_FIRST "Én"
#define APPINFO_BRAND_SECOND "Key"
#define APPINFO_PRODUCT_NAME_ASCII "EnKey"
#define APPINFO_PRODUCT_SUBTITLE "Bộ gõ tiếng Việt"
#define APPINFO_DESCRIPTION "Smart Keyboard & Desktop Tools"
#define APPINFO_DESCRIPTION_VI "Bộ gõ thông minh & công cụ tiện ích"
#define APPINFO_VERSION_MAJOR 1
#define APPINFO_VERSION_MINOR 0
#define APPINFO_VERSION_PATCH 0
#define APPINFO_VERSION "1.0.0"
#define APPINFO_FILE_VERSION "1.0.0.0"
#define APPINFO_VERSION_RC 1,0,0,0
#define APPINFO_SLOGAN "Type smarter. Work faster."
#define APPINFO_DEVELOPER "ÉN"
#define APPINFO_TECH_PROVIDER "ENXanh Labs"
#define APPINFO_COPYRIGHT "Copyright © 2026 ENXanh Labs."
#define APPINFO_RIGHTS "All rights reserved."
#define APPINFO_COPYRIGHT_FULL "Copyright © 2026 ENXanh Labs. All rights reserved."
#define APPINFO_PRIMARY_COLOR 0xC8102E
#define APPINFO_WEBSITE_URL "https://bogotiengviet.com"
#define APPINFO_WEBSITE_NAME "bogotiengviet.com"
#define APPINFO_EXE_NAME "enkey.exe"
#define APPINFO_SETUP_BASENAME "EnKey-Setup"

#endif
