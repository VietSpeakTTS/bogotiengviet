#pragma once
#include "app_info.hpp"
// Shared Windows identifiers for the TIP, the registration helper and the broker EXE.
// GUIDs were generated once on 2026-11-28 and must never change between builds.
#include <windows.h>

#include <string>

namespace bgtv::win {

// {4581DF4B-F78B-4BCB-A4FB-259C615E3E1C}
inline constexpr GUID CLSID_TextService = {0x4581df4b, 0xf78b, 0x4bcb, {0xa4, 0xfb, 0x25, 0x9c, 0x61, 0x5e, 0x3e, 0x1c}};
// {191D0D6D-0FDC-467D-8EB1-2516901FE253}
inline constexpr GUID GUID_Profile = {0x191d0d6d, 0x0fdc, 0x467d, {0x8e, 0xb1, 0x25, 0x16, 0x90, 0x1f, 0xe2, 0x53}};
// {9830304A-3583-43A3-A780-A5F97B5DADE2} global compartment: (generation << 1) | enabled
inline constexpr GUID GUID_Compartment_State = {0x9830304a, 0x3583, 0x43a3, {0xa7, 0x80, 0xa5, 0xf9, 0x7b, 0x5d, 0xad, 0xe2}};
// {8C5BA27D-2CC2-4B43-BA95-431A27814387}
inline constexpr GUID GUID_LangBarItem = {0x8c5ba27d, 0x2cc2, 0x4b43, {0xba, 0x95, 0x43, 0x1a, 0x27, 0x81, 0x43, 0x87}};
// {E1C9577F-9C98-4132-8D8A-7548B17363E4}
inline constexpr GUID GUID_DisplayAttribute = {0xe1c9577f, 0x9c98, 0x4132, {0x8d, 0x8a, 0x75, 0x48, 0xb1, 0x73, 0x63, 0xe4}};

inline constexpr LANGID kLangId = MAKELANGID(LANG_VIETNAMESE, SUBLANG_VIETNAMESE_VIETNAM);  // 0x042A
// Display name (TSF keyboard list, registry descriptions) from the single identity source.
inline constexpr wchar_t kProductName[] = APPINFO_WIDEN(APPINFO_PRODUCT_NAME);
inline constexpr wchar_t kBrokerMutex[] = L"Local\\BoGoTiengViet.Broker.v1";
inline constexpr wchar_t kBrokerWindowClass[] = L"BoGoTiengViet.Broker.v1";
inline constexpr ULONG_PTR kInjectedMarker = 0x42475456;  // 'BGTV' in dwExtraInfo of our own SendInput

// WM_COPYDATA payloads sent from adapters to the broker window. Versioned, size bounded.
enum class IpcKind : ULONG_PTR { SpeechCommit = 0x42470001, ToggleRequest = 0x42470002 };
struct IpcHeader {
    DWORD magic = 0x56544742;  // 'BGTV'
    DWORD version = 1;
    DWORD kind = 0;
    DWORD length_chars = 0;    // UTF-16 code units following the header
    ULONGLONG commit_id = 0;
};
inline constexpr DWORD kMaxIpcChars = 4096;

// %LOCALAPPDATA%\BoGoTiengViet\<sub>
std::wstring user_data_dir(const wchar_t* sub = nullptr);
std::wstring snapshot_path();  // ...\runtime\snapshot.json
std::wstring guid_string(const GUID& g);
bool read_file_utf8(const std::wstring& path, std::string& out, size_t max_bytes);
bool write_file_atomic(const std::wstring& path, const std::string& data);
std::wstring utf8_to_wide(const std::string& s);
std::string wide_to_utf8(const std::wstring& s);

}  // namespace bgtv::win
