# DECISIONS (tóm tắt)

Bản đầy đủ: `../DECISIONS.md` (D-USR-*) và `../docs/DECISIONS.md` (D-ENG, D-TSF, toolchain). Ghi quyết định mới ở đây + file gốc.

| ID | Ngày | Quyết định |
|---|---|---|
| D-USR-5/6 | 2026-11-28 | Tab "Chụp ảnh"; module chụp màn hình, PrintScreen mặc định, overlay toàn virtual desktop |
| D-USR-7 | 2026-11-28 | Thương hiệu Én Key, `enkey.exe`; giữ nguyên GUID/thư mục/DB kỹ thuật |
| D-USR-8/9/10 | 2026-11-28 | Luật chính tả mạnh hơn, ngữ cảnh câu tiếng Anh, viết tắt chữ HOA |
| D-USR-11/12 | 2026-11-28 | i18n: TR() + `i18n_<mã>.inc`, 11 ngôn ngữ, không RTL |
| D-USR-13 | 2026-11-28 | Port lõi + TSF sang Rust (253/253 golden, 80k ca vi sai khớp C++) |
| **D-USR-14** | 2026-11-28 | **Đóng gói quay lại TIP C++** (`package.ps1 -Tip cpp` mặc định) vì TIP Rust không gõ được tiếng Việt trong cmd.exe. Tên bộ cài: `EnKey-Setup-CPP-…` / `EnKey-Setup-Rust-…`. Không đổi mặc định về Rust trước khi sửa + kiểm lại lỗi cmd |
| D-USR-15 | 2026-11-28 | TIP Rust có log chẩn đoán opt-in (`BGTV_DEBUG` hoặc `%TEMP%\bgtv_tip_debug.on` → `%TEMP%\bgtv_tip_debug.txt`), chỉ log luồng điều khiển/HRESULT/panic, không log ký tự gõ |
| D-MEM-1 | 2026-11-29 | Lưu nhật ký dự án vào `memory/` (7 file này); cập nhật sau mỗi phiên làm việc |
