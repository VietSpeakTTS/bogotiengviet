---
type: bugs
tags: [enkey, memory, bugs]
aliases: [Lỗi]
updated: 2026-11-30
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
- **Trạng thái:** đã sửa (C++) 2026-11-29 cùng [[BUGS#BUG-6]] · Rust: đã port 2026-11-30, chưa E2E
- **Triệu chứng:** click chuột khi đang soạn từ → 1 ca E2E Notepad lỗi (37/38), cả C++ và Rust.

## BUG-3
- **Trạng thái:** mở
- **Triệu chứng:** bước SHA256SUMS trong `package.ps1` lỗi trên Windows PowerShell của máy build (không có `Get-FileHash`).
- **Khắc phục tạm:** chạy bằng `pwsh` hoặc tính bằng `sha256sum`.

## BUG-4
- **Trạng thái:** mở — tái hiện trên cả Rust và C++ **chỉ khi Ctrl+A bấm tức thời** (4 phím trong 1 SendInput). Với nhịp người thật (giữ Ctrl ~120 ms/phím) bản C++ PASS 5/5. Chưa tái hiện được đúng thao tác của người dùng.
- **Dấu vết log người dùng (Rust):** gõ 8 phím → Ctrl+A (chốt OK) → Ctrl+C → chữ bị gấp đôi.
- **2026-11-29, bản C++ (bộ cài 1.0.0.2611281920):** chuỗi gõ → Ctrl+A → Ctrl+C → gõ / dán / Space: 10/10 PASS (`--ctrl`). Lỗi người dùng thấy là trên **TIP Rust debug**; bản C++ chỉ còn ca Ctrl+A bấm tức thời.
- **Hướng sửa ca tức thời (chưa làm):** trong `reinject`, nếu Ctrl/Alt đang giữ lúc nhận phím (GetKeyState) nhưng đã nhả lúc gửi (GetAsyncKeyState) thì gửi kèm modifier.
- **Lưu ý test:** đọc text khi còn đang soạn → WM_GETTEXT chưa có chữ (CUAS giữ composition); phải chốt (End/Space) trước khi đọc.
- **Triệu chứng:** Notepad, đang soạn từ (vd `25251325`, chưa Space) → Ctrl+A: từ được chốt nhưng **không chọn gì** (EM_GETSEL 8..8); gõ tiếp bị nối vào cuối (`25251325b`) thay vì thay vùng chọn. Người dùng thấy chữ bị nhân đôi.
- **Không lỗi:** Ctrl+A sau khi đã Space (chọn 0..9, gõ thay đúng).
- **Nguyên nhân (giả thuyết):** nhánh phím Foreign: `release_token` rồi `reinject` (SendInput) — phím A gửi lại đến sau khi Ctrl đã nhả hoặc bị Notepad/CUAS nuốt.
- **Phát hiện kèm:** máy dev đang đăng ký TIP Rust debug (`stage\rustdbg`), không phải C++ của bộ cài — đăng ký đè lúc 2026-11-28 19:33.
- **Test:** `bgtv_tsf_e2e.exe notepad.exe --ctrl` (ca `ctrl+a then type`, `ctrl+a then type digit`).

## BUG-5
- **Trạng thái:** đã sửa (C++) 2026-11-29 · Rust: đã port 2026-11-30, chưa E2E
- **Triệu chứng:** Notepad: bôi đen (Ctrl+A) rồi gõ → chữ cũ vẫn hiện, còn bôi xanh, phía trước chữ đang soạn; chỉ mất khi chốt từ.
- **Nguyên nhân:** ô EDIT kiểu cũ qua CUAS hiển thị composition cạnh vùng chọn, chỉ thay vùng chọn khi có result string. `ITfRange::SetText("")` lên vùng chọn trước StartComposition **không có tác dụng** dưới CUAS (đã thử).
- **Khắc phục:** `clear_legacy_edit_selection()` trong `text_service.cpp`: trước khi soạn phím chữ đầu tiên, nếu focus là class `Edit` và EM_GETSEL có vùng chọn → `WM_CLEAR`. Chỉ áp cho `Edit`.
- **Kiểm chứng:** `bgtv_tsf_e2e.exe notepad.exe --select <thư mục ảnh>` 2/2 (mid="" + ảnh chụp); hồi quy Notepad x64 47/48, x86 47/48, `--ctrl` 10/10. Ca sai duy nhất là [[BUGS#BUG-2]], sai y hệt với DLL trước khi sửa (A/B).

## BUG-6
- **Trạng thái:** đã sửa (C++) 2026-11-29 · Rust: đã port 2026-11-30, chưa E2E
- **Triệu chứng:** Notepad, đang soạn dở (`xin chaof`) rồi kéo chuột bôi đen → chỉ chọn được `xin `, gõ tiếp thì `chào` thành `chaoftieengs` (chữ nhảy).
- **Nguyên nhân:** (1) với EDIT kiểu cũ, hook chuột cố ý không chốt từ → token cũ sống tiếp; (2) chốt từ bằng `EndComposition` (TSF) từ trong hook làm mất chữ vì CUAS chốt chậm hơn cú click gửi lại; (3) nhấn ngay lên chữ đang soạn là nhấn vào cửa sổ composition riêng của CUAS (`WM_NCLBUTTONDOWN`, hwnd khác focus).
- **Khắc phục:** `commit_before_mouse` — với focus là class `Edit` đang soạn: chuột trái trên Edit hoặc trên cửa sổ composition (cùng thread, không phải khung app) → nuốt cú nhấn, `ImmNotifyIME(NI_COMPOSITIONSTR, CPS_COMPLETE)` (CUAS chốt đồng bộ), `release_token`, reset engine, gửi lại cú nhấn bằng SendInput (kèm cả nhả nếu nút đã nhả).
- **Kiểm chứng:** `--select` 6/6 trên Notepad x64 và x86 (kéo cả dòng / từ đầu / từ đang soạn, kèm ảnh chụp); hồi quy 48/48 x64 và x86; `--ctrl` 10/10.

## BUG-7
- **Trạng thái:** đã sửa (test) 2026-11-29
- **Triệu chứng:** `bgtv_shot_tests` sai ổn định ở `shot_tests.cpp` ca "gives up after kRetries" → `package.ps1` dừng.
- **Nguyên nhân:** test đợi cố định 1.400 ms; WM_TIMER 50 ms trên máy này chạy chậm hơn, 20 lần thử mất 1.375–1.453 ms. Code sản phẩm đúng, không đổi từ 1.0.0.
- **Khắc phục:** test đợi tới khi việc thử lại kết thúc (tối đa 10 s) và in thời gian thực tế. 175/175.

## BUG-8
- **Trạng thái:** đã sửa phần lớn (C++) 2026-11-29 · còn 1 ca hạn chế · Rust: đã port 2026-11-30, chưa E2E
- **Triệu chứng:** mRemoteNG (WinForms), ô Hostname/IP: gõ dở rồi bấm/kéo chuột → chữ nhảy (`chào` → `chaoftieengs`), giống [[BUGS#BUG-6]].
- **Nguyên nhân:** bản sửa BUG-5/6 chỉ nhận class `Edit`; TextBox WinForms là `WindowsForms10.EDIT.app…` và `RealGetWindowClassW` **không** trả về `Edit` cho nó.
- **Khắc phục:** `is_legacy_edit()` — RealGetWindowClass == `Edit` hoặc tên lớp `Edit` / chứa `.EDIT.`.
- **Kiểm chứng:** form `tests/windows/winforms_textbox.ps1` + `bgtv_tsf_e2e.exe <ps1> --select`: 7/8; Notepad `--select` 8/8. Gõ IP `192.168.1.10`, `server01.local` đúng.
- **Người dùng báo thêm:** gõ `190.168.1.1` rồi bấm-nhả chuột → `1190.168.1.` (số cuối đang soạn nhảy lên đầu). Với DLL đã sửa (`stage\cpp-winforms`): ca `ip click start/middle/far right` PASS 3/3. Lúc báo, mRemoteNG có thể còn nạp DLL cũ (mở trước khi đăng ký).
- **Còn lại:** WinForms, đang soạn rồi nhấn **thẳng lên chữ đang soạn**: cú nhấn không qua hook WH_MOUSE của thread (log xác nhận) → chưa chốt được. Cần hook toàn hệ thống — chưa làm.

## BUG-9
- **Trạng thái:** đã sửa (C++) 2026-11-29 · Rust: đã port 2026-11-30, chưa E2E
- **Triệu chứng:** mRemoteNG, ô Hostname/IP (PropertyGrid): gõ `192.168.1.1` **không Space** rồi bấm ra ngoài → chữ nhảy; có Space thì không sao.
- **Nguyên nhân:** PropertyGrid cài hook WH_MOUSE riêng khi bắt đầu sửa ô (sau hook của TIP) → được gọi trước, lưu giá trị khi số cuối còn đang soạn (`…168.1.`), rồi số đó mới được chèn sau.
- **Khắc phục:** `run_plan`: khi bắt đầu một composition mới, gỡ và cài lại hook chuột của TIP để đứng đầu chuỗi hook.
- **Kiểm chứng:** `tests/windows/winforms_propertygrid.ps1` + `bgtv_tsf_e2e.exe <ps1> --grid "192.168.1.1"`: trước `VALUE=…168.1.` rồi `…168.1.1`; sau: một lần `…168.1.1`. Hồi quy Notepad 48/48, WinForms 13/14 (ca còn lại của [[BUGS#BUG-8]]).
- **Phát hiện kèm (chưa sửa):** bắt đầu sửa ô PropertyGrid bằng cách gõ thẳng phím (không bấm vào ô trước) → mất ký tự đầu, lặp ký tự thứ hai (`192…` → `992…`).

## Đã sửa trước 2026-11-29
Chi tiết `docs/TEST_REPORT.md`.
- Seed bị ghi đè (`REOPEN-VERIFIED`).
- Backspace làm dời dấu (`tiỵa` → BS → `tịy`) → giữ seed sau BS (D-ENG-2).
- WinHTTP không áp timeout chờ header → thêm watchdog.
- Layout "Vietnamese" làm hỏng VNI / Shift+số → TIP dịch phím theo layout US (D-TSF-4).
- Gỡ cài sót khóa CTF category → `ITfInputProcessorProfiles::Unregister`.
