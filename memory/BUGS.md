# BUGS

## Mở
| ID | Mô tả | Ghi chú |
|---|---|---|
| BUG-1 | TIP Rust không gõ được tiếng Việt trong cmd.exe | Vì vậy ship TIP C++. Đã thêm log chẩn đoán (D-USR-15) |
| BUG-2 | Click chuột khi đang soạn từ: 1 ca E2E lỗi | Cả C++ và Rust |
| BUG-3 | `package.ps1`: `Get-FileHash` không có trong Windows PowerShell trên máy build | Dùng `pwsh` / `sha256sum` |

## Đã sửa (tham khảo `docs/TEST_REPORT.md`)
- Seed bị ghi đè (`REOPEN-VERIFIED`); Backspace làm dời dấu (`tiỵa` → BS → `tịy`).
- WinHTTP không áp timeout chờ header → thêm watchdog.
- Layout "Vietnamese" làm hỏng VNI / Shift+số → TIP dịch phím theo layout US (D-TSF-4).
- Gỡ cài sót khóa CTF category → `ITfInputProcessorProfiles::Unregister`.
