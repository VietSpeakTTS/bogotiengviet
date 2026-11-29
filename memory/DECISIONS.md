---
type: decisions
tags: [enkey, memory, decisions]
aliases: [Quyết định, ADR]
updated: 2026-11-30
---
# DECISIONS

Lịch sử đầy đủ: `../DECISIONS.md` (D-USR-*) và `../docs/DECISIONS.md` (D-ENG, D-TSF, toolchain).
Quyết định mới: thêm `## <ID>` ở cuối file (và ở `../DECISIONS.md` nếu là quyết định sản phẩm).
Tìm nhanh: `grep -n "^## " memory/DECISIONS.md`.

## D-USR-5-6
2026-11-28 · Tab "Chụp ảnh"; module chụp màn hình, PrintScreen mặc định, overlay phủ toàn virtual desktop.

## D-USR-7
2026-11-28 · Thương hiệu Én Key, `enkey.exe`; giữ nguyên GUID, thư mục cài, DB, tên target kỹ thuật.

## D-USR-8-10
2026-11-28 · Luật chính tả cấu trúc, ngữ cảnh câu tiếng Anh + từ điển nhỏ, viết tắt chữ HOA.

## D-USR-11-12
2026-11-28 · i18n bằng TR() + `i18n_<mã>.inc`, 11 ngôn ngữ, không hỗ trợ RTL.

## D-USR-13
2026-11-28 · Port lõi + TSF + helper sang Rust (253/253 golden, 80.000 ca vi sai khớp C++).

## D-USR-14
2026-11-28 · **Đóng gói quay lại TIP C++** (`package.ps1 -Tip cpp` mặc định) vì [[BUGS#BUG-1]]. Tên bộ cài `EnKey-Setup-CPP-…` / `EnKey-Setup-Rust-…`.
Không đổi mặc định về Rust trước khi sửa + kiểm lại lỗi cmd. Commit `20d652d`.

## D-USR-15
2026-11-28 · TIP Rust có log chẩn đoán opt-in (`BGTV_DEBUG` hoặc `%TEMP%\bgtv_tip_debug.on` → `%TEMP%\bgtv_tip_debug.txt`); chỉ log luồng điều khiển/HRESULT/panic, không log ký tự gõ. Commit `20d652d`.


## D-USR-16
2026-11-30 · **Gỡ đọc giọng nói qua mạng** (HTTP gateway v1 + khóa API DPAPI + nút Kiểm tra kết nối). Chỉ dùng giọng Windows SAPI có sẵn, offline. Lý do: giảm hành vi dễ bị phần mềm diệt virus nghi ngờ (chữ gõ → mạng) và đơn giản hóa quyền riêng tư. `enkey.exe` không còn link WinHTTP/Crypt32/Winsock. App xóa file khóa cũ `secrets\speech-default.bin` khi khởi động; cột `endpoint`/`credential_ref` trong DB giữ nguyên (ghi rỗng) để không cần migration. Thay D-APP-4 (`docs/DECISIONS.md`).
