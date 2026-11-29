---
type: changelog
tags: [enkey, memory, changelog]
aliases: [Nhật ký thay đổi]
updated: 2026-11-30
---
# CHANGELOG

Theo Keep a Changelog. Chỉ ghi thay đổi mà người dùng/nhà phát triển thấy được. Nhật ký làm việc chi tiết: [[PROGRESS]].

## Unreleased
### Thêm
- Bộ nhớ dự án `memory/` (tương thích Obsidian) và quy tắc trong `CLAUDE.md`.
- TIP Rust: log chẩn đoán opt-in (`BGTV_DEBUG`).
- Website: link mã nguồn GitHub (11 ngôn ngữ).
- Benchmark độ trễ phím lõi Rust.

### Sửa lỗi
- Notepad: bôi đen rồi gõ, chữ cũ không còn hiện phía trước chữ đang gõ (TIP C++).
- Notepad: click hoặc kéo chuột khi đang gõ dở một từ không còn làm mất dấu / nhảy chữ (TIP C++).
- Các ô nhập WinForms (vd. mRemoteNG): áp dụng cùng bản sửa bôi đen / chuột.
- mRemoteNG / PropertyGrid: gõ IP không nhấn Space rồi bấm ra ngoài không còn bị nhảy chữ.

### Thay đổi
- Giọng nói: bỏ tùy chọn HTTP gateway / khóa API; chỉ dùng giọng Windows (SAPI) offline, app không gửi gì qua mạng.
- `package.ps1` mặc định đóng gói TIP C++; bộ cài đổi tên thành `EnKey-Setup-CPP-1.0.0-x64.exe` / `EnKey-Setup-Rust-1.0.0-x64.exe`.

## 1.0.0 - 2026-11-28
### Thêm
- Én Key - Bộ gõ tiếng Việt: TSF x64/x86 (Telex, VNI, Simple Telex, VIQR), gõ tắt SQLite, đọc giọng nói, chụp màn hình, 11 ngôn ngữ giao diện, bộ cài Inno Setup.
- Bản port Rust của lõi, TSF và helper đăng ký (chưa ship).
