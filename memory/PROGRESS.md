---
type: progress
tags: [enkey, memory, progress]
aliases: [Tiến độ]
updated: 2026-12-01
---
# PROGRESS

Trạng thái hiện tại ở trên, nhật ký phiên ở dưới (mới nhất trước). Thay đổi theo phiên bản: [[CHANGELOG]]. Việc còn lại: [[TASKS]].

## Trạng thái hiện tại
- Bản phát hành: Én Key 1.0.0, TIP C++ (x64 + x86), bộ cài Inno Setup, chưa ký số. GitHub Release `v1.0.0` có bộ cài **cũ** (`a6b68dbf…`, còn giọng nói qua mạng); bộ cài mới nhất ở `dist/` (`2e550043…`, chỉ SAPI offline) chưa thay lên Release.
- Giọng nói: chỉ Windows SAPI offline ([[DECISIONS#D-USR-16]]); app không gửi gì qua mạng.
- TIP Rust: có trong repo, chưa ship ([[BUGS#BUG-1]]); đã port bản sửa BUG-2/5/6/8/9 nhưng chưa E2E.
- Test gần nhất (`docs/TEST_REPORT.md`): golden 215/215 (x64, x86); corpus 120/120; SQLite 24/24; speech 19/19; TSF E2E Notepad x64/x86 17/17; cài/nâng cấp/gỡ PASS; core p95 7,9 µs/phím.

## 2026-12-01
- Ghi nhớ phiên. Phiên 2026-11-30 tóm tắt: port bản sửa sang Rust (`10753ed`), GitHub Release `v1.0.0`, rà điểm dễ bị diệt virus nghi ngờ, gỡ giọng nói qua mạng (`6e540a8`), đóng gói lại bộ cài. Việc kế tiếp: thay bộ cài trên Release, E2E bản Rust, ký số.

## 2026-11-30
- Đóng gói lại `dist/EnKey-Setup-CPP-1.0.0-x64.exe` (3.214.065 byte, SHA-256 `2e550043…`) — bản không còn giọng nói qua mạng; ctest 5/5. GitHub Release `v1.0.0` **vẫn là file cũ** (`a6b68dbf…`).
- Rà mã nguồn tìm điểm dễ bị diệt virus nghi ngờ (chụp màn hình dùng RegisterHotKey + BitBlt chỉ khi người dùng bấm; rủi ro lớn nhất là chưa ký số). Theo yêu cầu: gỡ giọng nói qua mạng, chỉ còn SAPI ([[DECISIONS#D-USR-16]]). ctest 5/5 (speech test viết lại, không còn mock HTTP); `enkey.exe` không còn import WinHTTP/Crypt32/WS2_32. Bỏ 13 chuỗi dịch thừa × 10 ngôn ngữ; sửa USER_GUIDE + website.
- Phát hành GitHub Release `v1.0.0` (tag trên `10753ed`): https://github.com/VietSpeakTTS/bogotiengviet/releases/tag/v1.0.0 — bộ cài C++ 3.226.776 byte (GitHub báo đúng kích thước). Không có `gh`: dùng REST API + credential git.
- Port bản sửa BUG-2/5/6/8/9 sang TIP Rust (`rust/bgtv-tsf/src/text_service.rs`: `is_legacy_edit`, `clear_legacy_edit_selection`, `commit_before_mouse` chốt bằng IMM + gửi lại cú nhấn, cài lại hook chuột khi bắt đầu composition). Build x64/x86 sạch, unit 29/29. **Chưa E2E**; bộ cài vẫn dùng C++ ([[DECISIONS#D-USR-14]]).

## 2026-11-29
- Người dùng xác nhận mRemoteNG đã hết lỗi ([[BUGS#BUG-9]]). Đóng gói lại `dist/EnKey-Setup-CPP-1.0.0-x64.exe` (3.226.776 byte, SHA-256 `a6b68dbf…`) có bản sửa BUG-2/5/6/8/9: ctest 5/5, golden 253/253, PE OK; DLL x64 trùng hash bản người dùng đã thử. Đã push.
- Sửa [[BUGS#BUG-8]] (ô WinForms như mRemoteNG). Máy dev đang đăng ký `stage\cpp-winforms`. Bộ cài `dist\EnKey-Setup-CPP` **chưa** có bản sửa này.
- Chu trình bộ cài mới (`installer_cycle.ps1`): nâng cấp từ 1.0.0.2611281920 → 2611292301 exit=0, DLL đúng hash; gỡ exit=0, COM/CTF x64+x86 xóa, DB giữ, TIP 21→20; cài lại exit=0, DB còn. Còn sót `Program Files\BoGoTiengViet\tip\<bản cũ>\x64\bgtv_tsf.dll` do DLL cũ đang bị app nạp (thiết kế: xóa ở lần cài sau). E2E trên bản đã cài: Notepad x64 48/48, x86 48/48, `--select` 6/6, `--ctrl` 9/10 (ca sai do người dùng gõ phím trong lúc test).
- Đóng gói `dist/EnKey-Setup-CPP-1.0.0-x64.exe` (3.226.501 byte, SHA-256 `4abbe8c2…36d0fb`) có bản sửa BUG-2/5/6: ctest 5/5, golden 253/253, PE OK. DLL trong bộ cài trùng hash với DLL đã E2E. Sửa test chụp màn hình bị lệch thời gian ([[BUGS#BUG-7]]). Đã push.
- Sửa [[BUGS#BUG-6]] (kéo chuột bôi đen khi đang soạn → chữ nhảy) và kéo theo [[BUGS#BUG-2]] trong TIP C++. E2E Notepad x64/x86 48/48, `--select` 6/6, `--ctrl` 10/10. Chưa đóng gói bộ cài mới.
- Sửa [[BUGS#BUG-5]] (bôi đen rồi gõ: chữ cũ còn hiện) trong TIP C++; thêm E2E `--select` có chụp ảnh. Máy dev đang đăng ký `stage\cpp-fixselect` (C++ có bản sửa). Chưa đóng gói bộ cài mới.
- Điều tra lỗi "Ctrl+A rồi chữ bị nhân đôi" ([[BUGS#BUG-4]]): máy dev đang dùng TIP Rust debug; đăng ký lại TIP C++ của bộ cài. Thêm ca E2E `--ctrl` (Ctrl+A/C/V). C++: 10/10 PASS với nhịp người thật.
- Dựng bộ nhớ dài hạn `memory/` (8 file, tương thích Obsidian) + 10 quy tắc trong `CLAUDE.md` — [[DECISIONS#D-MEM-1]].

## 2026-11-28
- `20d652d` Đóng gói mặc định TIP C++, hậu tố CPP/Rust; log chẩn đoán TIP Rust. Đã push.
- `498d020` Website: link mã nguồn GitHub (11 ngôn ngữ).
- `1308a09` Benchmark độ trễ phím lõi Rust.
- `ae6725b` Port lõi + TSF + helper sang Rust.
- `b37739e` Én Key 1.0.0 (C++).
