---
type: bugs
tags: [enkey, memory, bugs]
aliases: [Lỗi]
updated: 2026-11-29
---
# BUGS

Mỗi lỗi: `## BUG-n` + Trạng thái / Triệu chứng / Nguyên nhân / Khắc phục. Lỗi mới thêm ở cuối phần "Mở".
Tìm nhanh: `grep -n "^## \|Trạng thái" memory/BUGS.md`. Liên quan: [[TASKS]] · [[LESSONS]]

## BUG-1
- **Trạng thái:** mở
- **Triệu chứng:** TIP Rust (`rust/bgtv-tsf`) không gõ được tiếng Việt trong cmd.exe.
- **Nguyên nhân:** chưa rõ.
- **Khắc phục:** tạm ship TIP C++ ([[DECISIONS#D-USR-14]]); đã có log chẩn đoán ([[DECISIONS#D-USR-15]]).

## BUG-2
- **Trạng thái:** mở
- **Triệu chứng:** click chuột khi đang soạn từ → 1 ca E2E Notepad lỗi (37/38), cả C++ và Rust.

## BUG-3
- **Trạng thái:** mở
- **Triệu chứng:** bước SHA256SUMS trong `package.ps1` lỗi trên Windows PowerShell của máy build (không có `Get-FileHash`).
- **Khắc phục tạm:** chạy bằng `pwsh` hoặc tính bằng `sha256sum`.

## Đã sửa trước 2026-11-29
Chi tiết `docs/TEST_REPORT.md`.
- Seed bị ghi đè (`REOPEN-VERIFIED`).
- Backspace làm dời dấu (`tiỵa` → BS → `tịy`) → giữ seed sau BS (D-ENG-2).
- WinHTTP không áp timeout chờ header → thêm watchdog.
- Layout "Vietnamese" làm hỏng VNI / Shift+số → TIP dịch phím theo layout US (D-TSF-4).
- Gỡ cài sót khóa CTF category → `ITfInputProcessorProfiles::Unregister`.
