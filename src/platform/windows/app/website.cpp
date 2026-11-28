#include "website.hpp"
#include "i18n.hpp"

#include <shellapi.h>

#include <string>

#include "../common/app_info.hpp"

namespace bgtv::app {

bool OpenOfficialWebsite(HWND owner) {
    const HINSTANCE r = ShellExecuteW(owner, L"open", AppInfo::c(AppInfo::WebsiteUrl), nullptr, nullptr, SW_SHOWNORMAL);
    const INT_PTR code = reinterpret_cast<INT_PTR>(r);
    if (code > 32) return true;
    std::wstring why = code == SE_ERR_NOASSOC || code == SE_ERR_ASSOCINCOMPLETE ? TR(L"Windows chưa có trình duyệt mặc định để mở liên kết.")
                     : code == SE_ERR_ACCESSDENIED                               ? TR(L"Windows từ chối mở liên kết.")
                                                                                 : TR(L"Không mở được trình duyệt (mã ") + std::to_wstring(code) + L").";
    MessageBoxW(owner, (why + TR(L"\n\nBạn có thể tự mở địa chỉ: ") + std::wstring(AppInfo::WebsiteUrl)).c_str(), AppInfo::c(AppInfo::ProductName),
                MB_OK | MB_ICONWARNING);
    return false;
}

}  // namespace bgtv::app
