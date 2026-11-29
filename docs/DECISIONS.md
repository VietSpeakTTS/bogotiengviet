# DECISIONS — Bộ gõ tiếng Việt 1.0.0

Thứ tự ưu tiên khi mâu thuẫn: yêu cầu người dùng → SPEC/engine contract → fixtures → ảnh → prototype.
Không có quyết định nào đổi expected của fixture để làm test xanh.

## Toolchain (thực tế trên máy build)
| Thành phần | Phiên bản |
|---|---|
| Windows build | 10.0.19042 x64 (không phải Windows 11 — xem Test report) |
| Visual Studio | Community 2026 (18.12.12412.261), MSVC 14.52.37025, cl 19.52.37029 |
| Windows SDK | 10.0.26100.0 |
| CMake / Ninja | bản đi kèm Visual Studio |
| SQLite | 3.54.1 amalgamation, SHA3-256 đã xác minh (`third_party/sqlite/VERSION.txt`) |
| Inno Setup | 6.x cài qua winget (JRSoftware.InnoSetup), per-user |
| CRT | static `/MT` cho mọi binary |

## Core (D-ENG)
- **D-ENG-1** Contract header được mở rộng (`src/core/include/bgtv/input_engine.hpp`): thêm option còn thiếu so với `contracts/input_engine.hpp` (restore_invalid, trigger Space/Enter/Tab/punct, case policy, undo_macro, protect_uppercase_tokens, allow_final_k, speech, reopen), `EventKind::ExternalEdit/ReopenOwnedRange`, `EditPlan::targets_last_commit`, `CommitCandidate::speech_text`. Ngữ nghĩa receipt giữ nguyên.
- **D-ENG-2** Token = seed + raw keys; mỗi phím replay toàn bộ raw từ seed (deterministic). Ngay sau Backspace, chữ hiển thị đúng bằng seed (không dời dấu); vị trí dấu tính lại khi có phím mới. (Bug thật bị property test bắt: `tiỵa` → BS → `tịy`.)
- **D-ENG-3** Telex `aa/ee/oo` chỉ áp vào chữ ngay trước (adjacent). Fixture `MACRO-NO-SUFFIX` yêu cầu `koto` giữ nguyên nên không đặt mũ xuyên phụ âm cuối. `w` và `dd` cho phép không liền kề (free order) khi cấu trúc âm tiết hợp lệ.
- **D-ENG-4** `z`/`0` chỉ xóa thanh khi đang có thanh; không có thanh thì là chữ thường (`tôz` → `tôz`).
- **D-ENG-5** Validator chỉ trả INVALID khi chắc chắn: onset/nucleus/coda không hợp lệ hoặc thanh huyền/hỏi/ngã với âm cuối tắc c/ch/p/t(k). Nucleus thiếu mũ/móc (`tieng`) là VALID_PREFIX, không bị phục hồi raw. Restore chỉ khi token có biến đổi.
- **D-ENG-6** Gõ tắt: tra raw alias trước, sau đó tra chữ hiển thị (để alias như `đc` nhập từ file vẫn dùng được). Trigger hiệu lực = cờ cấu hình; với Enter/Tab/punct thêm trigger_mask riêng của mục.
- **D-ENG-7** Phát âm dấu câu: commit ở dấu câu lưu "pending speech"; Space kế tiếp (token rỗng) được consume và chèn bởi adapter để có receipt Applied rồi mới đọc.
- **D-ENG-8** Undo macro chỉ khi adapter xác minh được range commit cuối (`can_verify_owned_range`) và mặc định tắt.
- **D-ENG-9** Simple Telex = định nghĩa trong `advanced_rules.md` §1; VIQR theo §4 (state machine riêng, không dùng escape cả token).
- **D-ENG-10** NFC trong core cho bảng chữ tiếng Việt (bảng dữ liệu `vn_text.cpp`, rule_version 1); phía EXE dùng `NormalizeString(NormalizationC)` cho alias/expansion.

## TSF adapter (D-TSF)
- **D-TSF-1** Token đang gõ là một TSF composition. Space/dấu câu được nuốt và chèn trong cùng edit session commit (không vừa chèn vừa trả phím).
- **D-TSF-2** Enter/Tab/phím điều hướng/tổ hợp Ctrl/Alt khi đang có composition: nuốt phím, chốt composition (đã xác minh), rồi chuyển tiếp **đúng phím đó** bằng SendInput gắn marker `dwExtraInfo='BGTV'`; TIP bỏ qua phím mang marker. Không dùng SendInput để ghi chữ.
- **D-TSF-3** `OnTestKeyDown` quyết định bằng **bản sao** engine (không mutate).
- **D-TSF-4** Bố cục bàn phím: Windows ghép TIP vi-VN với layout "Vietnamese" (hàng số ra ă â ê ô…). TIP dịch phím bằng layout US khi layout hiện hành là tiếng Việt; layout khác giữ nguyên. (Lỗi thật tìm ra bởi E2E VNI.)
- **D-TSF-5** Cấu hình tới TIP qua snapshot JSON bất biến `%LOCALAPPDATA%\BoGoTiengViet\runtime\snapshot.json` + global compartment `(generation<<2)|running<<1|vn`. Đọc file chỉ khi generation đổi (không theo phím). Liveness: mutex broker + bit running; mất broker → pass-through.
- **D-TSF-6** Đăng ký category: TIP_KEYBOARD + TIPCAP_SYSTRAYSUPPORT (có nút GUID_LBI_INPUTMODE VI/EN). Không khai báo IMMERSIVESUPPORT/SECUREMODE (chưa kiểm thử) ⇒ ứng dụng AppContainer/UWP chưa hỗ trợ.
- **D-TSF-7** Thanh gợi ý: popup GDI không kích hoạt trong tiến trình host, đặt theo `GetTextExt`; click chip không chèn chữ (thụ động).
- **D-TSF-8** Context nhạy cảm: compartment KEYBOARD_DISABLED/EMPTYCONTEXT hoặc InputScope password/PIN ⇒ pass-through hoàn toàn.

## EXE / dữ liệu (D-APP)
- **D-APP-1** Một thread DB worker (single writer). Hộp thoại Thêm/Sửa chờ đồng bộ worker để báo trùng ngay trong hộp thoại (thao tác ms, busy_timeout 2 s) — ngoại lệ có chủ đích với quy tắc "UI không chờ DB".
- **D-APP-2** UI: Direct2D/DirectWrite cho chrome & điều khiển tự vẽ; EDIT/RichEdit/ListView/ComboBox native cho nhập liệu và danh sách. Titlebar tự vẽ (WM_NCCALCSIZE/NCHITTEST). Widget tự vẽ có focus bằng Tab/Space nhưng **chưa có UI Automation provider** (known issue).
- **D-APP-3** WinHTTP đồng bộ không tôn trọng ổn định timeout chờ header ⇒ thêm watchdog đóng request handle khi quá hạn tổng (bug thật do test mock bắt).
- **D-APP-4** ~~Khóa API: DPAPI CurrentUser, file `secrets\speech-default.bin`; DB chỉ lưu tên file.~~ Bỏ 2026-11-30: gỡ HTTP gateway, chỉ còn Windows SAPI offline (memory/DECISIONS D-USR-16).
- **D-APP-5** Hook tương thích (WH_KEYBOARD_LL) **chưa triển khai** trong bản này: UI hiển thị "chưa khả dụng", hồ sơ không cho chọn. Có Soạn nổi (sao chép Unicode thủ công) thay thế.
- **D-APP-6** Chuyển bảng mã: NFC/NFD/VIQR khả dụng; TCVN3 và VNI Windows **disabled có lý do** vì chưa có bảng ánh xạ đã kiểm chứng.
- **D-APP-7** Tùy chỉnh cỡ chữ/vị trí thanh gợi ý chưa có (ghi rõ trên UI).

## Bộ cài (D-INS)
- **D-INS-1** TIP cài vào thư mục có phiên bản `tip\1.0.0.<build>\` (x64 trong Program Files, x86 trong Program Files (x86)) để nâng cấp không bị chặn bởi DLL đang nạp; thư mục cũ bị dọn khi không còn bị khóa.
- **D-INS-2** Đăng ký bằng `bgtv_register.exe` đúng bitness, kiểm exit code từng bước; lỗi ⇒ gỡ phần đã đăng ký và báo lỗi (không báo thành công).
- **D-INS-3** Gỡ cài đặt gọi `ITfInputProcessorProfiles::Unregister` + xóa đúng khóa CLSID/CTF của sản phẩm (đã kiểm: chỉ 1 TIP bị gỡ trong 21).
- **D-INS-4** Không có gói ngôn ngữ tiếng Việt chính thức của Inno ⇒ wizard tiếng Anh, các thông báo quan trọng tiếng Việt.
- **D-INS-5** Chưa ký số (UNSIGNED) — không có chứng thư publisher.

## Khác biệt so với prototype
Prototype JS chỉ minh họa; core C++ là chuẩn. Prototype không có VIQR/Quick Telex/acronym/final-k; bản native có và đã qua 64 ca advanced.

## Thay đổi theo yêu cầu người dùng (2026-11-28)
- **D-USR-1** Thanh gợi ý hiện thêm 5 dấu thanh cho mọi nguyên âm (a ă â e ê i o ô ơ u ư y) theo thứ tự à ả ã á ạ (huyền, hỏi, ngã, sắc, nặng), sau các chip hình dạng (ơ/ô, ă/â, ê, ư). Fixture `TEACHER-TELEX`/`TEACHER-VNI` được cập nhật theo yêu cầu này (ưu tiên yêu cầu mới của người dùng).
- **D-USR-2** Bấm chuột khi đang soạn một từ: app TSF-native (Chrome/Edge/Firefox/WordPad) chốt từ trước khi xử lý cú bấm (mouse hook theo thread). Ô EDIT kiểu cũ (Notepad qua CUAS): không can thiệp — mọi cách đã thử đều làm mất/lệch chữ; known issue: nhấn Space trước khi dùng chuột.
- **D-USR-3** Giao diện thanh gợi ý: `TeacherStyle` (core, có clamp/JSON/WCAG contrast) lưu ở `app_settings.teacher_style`, đi kèm snapshot RAM tới TIP; vẽ bằng `TeacherPainter` dùng chung (DirectWrite TextFormat/TextLayout + D2D brush cache). Overlay TIP là cửa sổ layered (UpdateLayeredWindow, alpha thật), click-through, không activate, DPI theo cách host nhận tọa độ, tự xuống hàng theo vùng làm việc. Cài đặt đổi trong UI có hiệu lực ngay (debounce 300 ms rồi publish).
- **D-USR-4** Trả về phím gốc **ngay khi** token đã biến đổi mà cấu trúc không thể thành âm tiết tiếng Việt (không còn là valid prefix), thay vì chờ commit: `dơnl` → `downl`. Áp dụng khi bật Kiểm tra cấu trúc + Khôi phục phím; không áp dụng cho VIQR (luật lặp riêng). Fixture `INVALID-RESTORE-ON-COMMIT` (assert trung gian) cập nhật theo yêu cầu; thêm 7 ca `LIVE-RESTORE-*`.
