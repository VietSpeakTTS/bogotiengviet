# TASKS

## Đang mở
- [ ] Sửa TIP Rust không gõ được tiếng Việt trong cmd.exe (bật `BGTV_DEBUG`, đọc `%TEMP%\bgtv_tip_debug.txt`) → kiểm lại → mới cân nhắc ship bản Rust.
- [ ] Bước SHA256SUMS trong `package.ps1` hỏng trên Windows PowerShell (thiếu `Get-FileHash`) — chạy bằng `pwsh` hoặc dùng fallback.
- [ ] Ca click chuột khi đang soạn từ (Notepad 37/38, cả C++ và Rust).
- [ ] Tên + viết tắt dính liền: `HungfNV` → `HùngNV`.
- [ ] Dịch tooltip nút VI/EN của TSF trên thanh tác vụ.
- [ ] Người bản ngữ duyệt bản dịch 10 ngôn ngữ (do AI dịch).
- [ ] Kiểm thử bộ cài: clean VM, UAC tài khoản admin khác, lỗi đăng ký x86, hủy Setup giữa chừng, nâng cấp khi DLL bị khóa (NOT RUN).
- [ ] Ký số bộ cài (hiện UNSIGNED).
- [ ] Logo thật cho cửa sổ Giới thiệu (đang dùng placeholder).

## Xong
- [x] 2026-11-28 Đóng gói mặc định C++ + hậu tố tên bộ cài; push GitHub.
- [x] 2026-11-28 Link GitHub trên website.
- [x] 2026-11-28 Port Rust (core/tsf/register) + benchmark.
