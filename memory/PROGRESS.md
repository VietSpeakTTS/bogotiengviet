# PROGRESS (nhật ký theo phiên, mới nhất ở trên)

## 2026-11-29
- Tạo cây `memory/` (ARCHITECTURE, REQUIREMENTS, DECISIONS, PROGRESS, TASKS, BUGS, LESSONS) và quy tắc cập nhật trong `CLAUDE.md`.

## 2026-11-28
- `20d652d` Đóng gói mặc định TIP C++, tên bộ cài có hậu tố CPP/Rust; thêm `rust/bgtv-tsf/src/debug.rs` (log opt-in), log panic tại các guard FFI. **Đã push** lên `origin/main`.
- `498d020` Website: link mã nguồn GitHub (thẻ trang tải + footer, 11 ngôn ngữ).
- `1308a09` Benchmark độ trễ phím cho lõi Rust (tương ứng B1 của C++).
- `ae6725b` Port lõi + TSF + helper đăng ký sang Rust.
- `b37739e` Én Key 1.0.0 (C++): lõi, TSF x64/x86, app 7 tab, SQLite, TTS, chụp màn hình, i18n, bộ cài.

## Kết quả test gần nhất (chi tiết `docs/TEST_REPORT.md`)
- Golden 215/215 (x64, x86); corpus 120/120; SQLite 24/24; speech 19/19.
- TSF E2E Notepad x64/x86 17/17 (Telex, bản cài); chu trình cài/nâng cấp/gỡ PASS.
- Core p95 7,9 µs/phím.
