---
type: tasks
tags: [enkey, memory, tasks]
aliases: [Nhiệm vụ]
updated: 2026-11-29
---
# TASKS

Checkbox Obsidian. Liên quan: [[BUGS]] · [[PROGRESS]]

## Đang mở
- [ ] PropertyGrid: gõ thẳng phím để bắt đầu sửa ô → `192…` thành `992…` (xem [[BUGS#BUG-9]]).
- [ ] WinForms: nhấn thẳng lên chữ đang soạn (phần còn lại của BUG-8).
- [ ] Đưa bộ cài lên nơi tải (website / GitHub Release).
- [ ] Gỡ cài: hẹn xóa DLL TIP cũ đang bị khóa khi khởi động lại (`RestartReplace`), để không sót thư mục trong Program Files.
- [ ] Nâng cấp im lặng (/VERYSILENT): mở lại `enkey.exe` nếu trước đó đang chạy (hiện bộ gõ tắt tới khi người dùng tự mở app).
- [ ] Port các bản sửa BUG-5/6/2 sang TIP Rust.
- [ ] Kiểm thử chuột/bôi đen trên app khác dùng ô Edit kiểu cũ (hộp thoại Windows, app Win32 cũ).
- [ ] Ca Ctrl+A bấm tức thời ([[BUGS#BUG-4]]) — sửa `reinject` gửi kèm modifier.
- [ ] Sửa [[BUGS#BUG-1]] (TIP Rust trong cmd.exe): bật `BGTV_DEBUG`, đọc log, sửa, E2E lại cả cmd → mới cân nhắc ship Rust.
- [ ] Sửa [[BUGS#BUG-3]] (SHA256SUMS trong `package.ps1`).
- [ ] Tên + viết tắt dính liền: `HungfNV` → `HùngNV`.
- [ ] Dịch tooltip nút VI/EN của TSF trên thanh tác vụ.
- [ ] Người bản ngữ duyệt 10 bản dịch (AI dịch).
- [ ] Kiểm thử bộ cài: clean VM, UAC admin khác, lỗi đăng ký x86, hủy Setup giữa chừng, nâng cấp khi DLL bị khóa.
- [ ] Ký số bộ cài.
- [ ] Logo thật cho cửa sổ Giới thiệu.
- [ ] Chủ dự án quyết định repo GitHub public hay private (hiện đang public).

## Xong
- [x] 2026-11-29 Sửa WinForms/PropertyGrid (mRemoteNG) — người dùng xác nhận; đóng gói lại bộ cài; push.
- [x] 2026-11-29 Đóng gói bộ cài C++ có bản sửa BUG-2/5/6; push.
- [x] 2026-11-29 Bộ nhớ dài hạn `memory/` + quy tắc `CLAUDE.md`.
- [x] 2026-11-28 Đóng gói mặc định C++ + hậu tố tên bộ cài; push GitHub.
- [x] 2026-11-28 Link GitHub trên website.
- [x] 2026-11-28 Port Rust (core/tsf/register) + benchmark.
