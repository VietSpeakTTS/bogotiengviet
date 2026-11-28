# Prompt triển khai đầy đủ cho Claude Code

Sao chép nội dung từ “Bắt đầu prompt” đến “Kết thúc prompt” vào Claude Code sau khi giải nén toàn bộ thư mục bàn giao vào workspace dự án.

---

## Bắt đầu prompt

Bạn là kỹ sư C++ Windows chuyên về Text Services Framework, COM, Unicode, Win32, Direct2D/DirectWrite, SQLite và phát hành desktop application. Hãy triển khai phần mềm tên **Bộ gõ tiếng Việt**, executable chính **`bogotiengviet.exe`**, theo tài liệu trong workspace này.

Mục tiêu là một bộ gõ hệ thống Windows thật, có giao diện giống ảnh đã chốt, từ điển SQLite và file cài đặt. Hãy thực hiện công việc, không chỉ viết kế hoạch, trả lại ảnh mockup hoặc tạo một cửa sổ chỉ gõ được trong chính nó. Làm theo từng giai đoạn để có thể build/test, nhưng tiếp tục cho tới khi hoàn thành phạm vi hoặc gặp giới hạn môi trường cụ thể cần nêu rõ.

### 1. Đọc tài liệu trước khi sửa code

Đọc theo thứ tự:

1. `SPEC_BOGOTIENGVIET.md` — nguồn đặc tả sản phẩm và kiến trúc chính.
2. `reference/gotv.png` — chuẩn bố cục Home. Tên phát hành bỏ “02 · Thanh ngang”.
3. `spec/engine_contract.md` — hợp đồng core và state machine.
4. `spec/advanced_rules.md` — các tùy chọn nâng cao và thứ tự áp dụng.
5. `contracts/input_engine.hpp`, `contracts/speech_provider.hpp`, `contracts/speech_gateway.openapi.yaml`.
6. `database/schema.sql`, `database/macro-import-example.json`.
7. `tests/golden_cases.json`, `tests/advanced_cases.json` — fixtures kỳ vọng, chưa có production implementation.
8. `research/windows_architecture.md`, `installer/INSTALLER_SPEC.md`.
9. `prototype/bogotiengviet-prototype.html` và `prototype/README.md` — minh họa giao diện/luồng; không phải engine chuẩn.

Nếu đã có code, kiểm tra hiện trạng và giữ phần đúng; không xóa hay viết lại toàn bộ khi chưa có lý do. Tạo `docs/DECISIONS.md` ghi giả định, quyết định còn mở, và mọi khác biệt giữa prototype và bản native. Khi xung đột, ưu tiên yêu cầu mới của người dùng, SPEC/engine contract, rồi fixtures đã duyệt, rồi ảnh và prototype. Không tự đổi quy tắc chỉ để làm test xanh.

### 2. Các ràng buộc công nghệ

- C++20, Win32 API, Direct2D, DirectWrite, MSVC/Windows SDK, CMake.
- Giao diện production native; không Electron, WebView, Qt, JUCE hoặc React chạy trong EXE.
- SQLite lưu từ điển, profile, settings theo schema; one-writer broker, immutable snapshots cho input clients.
- Core là thư viện không phụ thuộc UI, SQLite, mạng, Win32 handles hay COM. Có thể thêm C ABI sau; không bắt buộc Rust/Python runtime.
- `bogotiengviet.exe` là UI/tray/broker, TSF là DLL riêng; build x64 và x86 TIP từ cùng source. Không thay TSF bằng một textbox demo.
- Windows 11 x64 là phạm vi phát hành đầu. Windows 10/app khác chỉ được ghi hỗ trợ khi đã test; ARM64 chưa nằm trong bộ cài này.
- Dependency phải có phiên bản/hash và giấy phép rõ. SQLite chọn bản có bản vá WAL-reset theo SPEC; không `latest` trôi nổi.
- Core/offline gõ không gửi mạng. Phần phát âm ngoài chỉ chạy khi user bật và cấu hình.

### 3. Giao diện bắt buộc

Dựa `gotv.png`: titlebar đỏ, nền xám sáng, bề mặt trắng, Segoe UI, icon nét đơn giản, bo góc nhỏ. Sáu tab ngang: **Tổng quan, Kiểu gõ, Tập gõ, Gõ tắt, Ứng dụng, Cài đặt**.

Home có công tắc tiếng Việt; Telex/VNI; checkbox gợi ý; checkbox gõ tắt; ô Gõ thử; bar công thức trên caret; ba nhóm dưới Gõ tắt/Giọng nói/Theo ứng dụng; footer Unicode NFC và phím tắt thật. Hai checkbox Gõ tắt của Home phải dùng cùng state. Các tab/action phải có hành vi thực và trạng thái lỗi/disabled khi chưa khả dụng.

Ưu tiên EDIT/RichEdit native cho ô text và selection; Direct2D vẽ chrome/controls theo khả năng. Có focus keyboard, labels, high DPI, WM_DPICHANGED, resizing và không render liên tục khi idle. Nút X thu về tray; Thoát hoàn toàn có trong menu và vô hiệu input adapters.

### 4. Quy tắc nhập liệu không được thay đổi

1. Telex/VNI là hai kiểu chính; Unicode NFC; raw-key replay chỉ trong current token và phải phối hợp semantic seed/range ownership.
2. `tieengs` và `tieesng` thành `tiếng`; VNI `tie6ng1` thành `tiếng`; thử cả dấu sớm/muộn theo corpus.
3. `dow → dơ`, thêm `w` thành `dow`; `dowwnload → download`.
4. `mix → mĩ`, `mixx → mix`; `too → tô`, `tooo → too`. Escape thành công giữ literal hết token, sau boundary trở lại Việt.
5. Backspace trên `tiếng` thành `tiến`, không thành `tiêng`; xóa grapheme hiển thị rồi rebase.
6. Mặc định cách đặt dấu `hòa/thúy`, tùy chọn `hoà/thuý`, nhãn phải có ví dụ.
7. `z`/`0` chỉ bỏ thanh theo quy ước dự án, giữ shape; đọc engine contract để xử lý trường hợp literal.
8. Di chuyển caret/selection/paste/focus change phải invalidation đúng; không sửa range đoán.
9. `tphcm` + Space thành `thành phố hồ chí minh ` với đúng một Space. Macro xét raw alias, đúng scope, case policy và boundary; không parse lại expansion như phím Telex.
10. `tiêng` + `s` trong token thành `tiếng`; không ăn `s` của từ mới sau Space để sửa từ trước.
11. Teacher bar khi gõ `o`: Telex `ơ = o + w`, `ô = o + o`; VNI `ơ = o + 7`, `ô = o + 6`. Công thức hiển thị ngay, tooltip giải thích phím tiếp theo; popup không giành focus.
12. Hai lựa chọn preserve case chữ gốc và bảo vệ acronym là khác nhau; đọc advanced contract, không gộp.

Không dựng engine bằng vài lệnh string replace/regex trên cả tài liệu, không chỉ chọn nguyên âm cuối để đặt thanh, không hardcode các ví dụ trên thay corpus.

### 5. Windows input và độ ổn định

- Có InputCoordinator bảo đảm một context chỉ thuộc TSF hoặc fallback, không cả hai.
- Implement COM lifecycle, TSF registration, key sinks, composition/range, edit sessions, focus/layout notifications thật.
- OnTestKeyDown không mutate. Xử lý sửa văn bản trong edit session hợp lệ; kiểm cả HRESULT và kết quả session.
- `prepare()` tạo plan có ID/context/expected text; adapter xác minh trước apply; `resolve()` chỉ accepted theo receipt hợp lệ.
- `Applied` là thực hiện được xác minh; `SubmittedUnverified` từ SendInput chỉ shadow. Không dùng timer hay số event injected làm “Chrome ACK”.
- Focus generation, document revision và pending plan guards chống stale/duplicate. Reset không tái sử dụng ID làm callback cũ khớp plan mới.
- Không SQL/HTTP/âm thanh/UI Automation chậm trong key hook/TSF key path; không giữ lock hoặc chặn message loop bằng worker.
- Hook fallback opt-in theo app, self-injection marker, xử lý keyup/modifier/repeat/UIPI, không chạy Administrator mặc định.
- Ô Gõ thử production chỉ có một engine path. Nếu TSF đã xử lý thì WM_CHAR không chuyển Telex lần nữa.
- Password/disabled/readonly context được bảo vệ; không keylogging. AppContainer/IPC giới hạn phải degrade rõ, không nới ACL rộng hay vượt security boundary.

### 6. SQLite và cấu hình

Schema bootstrap 0→1 trong file đi kèm; migration sau có version và transaction. Đường DB `%LOCALAPPDATA%\BoGoTiengViet\data\bogotiengviet.db`; không ghi vào Program Files. Dùng prepared statements. Alias key là NFC + case fold nhất quán; SQLite NOCASE không đủ cho tiếng Việt.

CRUD, search, enabled, case policy, global/profile scope, import preview/conflict handling và export JSON canonical phải thực sự hoạt động. Không seed lại dữ liệu đã xóa. Cài mới seed `tphcm`, `ko`, `vn`; update giữ dữ liệu. Backup bằng SQLite API; không copy riêng DB đang WAL. Secret/API key không plaintext trong SQLite.

Đổi settings phải publish một snapshot version nguyên tử. Profile cụ thể thắng global; loại trừ hoàn toàn thắng tất cả override. Preset trình duyệt/terminal chỉ bật sau khi được thử và ghi phiên bản.

### 7. Giọng nói và API ngoài

Checkbox **Đọc sau phím Space**, mặc định tắt. TTS nhận `confirmed_commit` cuối cùng sau macro/case/NFC; không raw key và không `EditPlan` chưa apply. Queue async, bounded, cancel/dedupe đúng; lỗi provider không ảnh hưởng gõ.

Implement `ISpeechProvider`, SAPI provider nếu máy có giọng Việt và HTTP gateway v1 theo OpenAPI. Đây là gateway contract của dự án, không được đoán mọi dịch vụ TTS nhận cùng body. Chưa có provider thật thì dùng HTTP fixture/mock để test failure paths và ghi rõ; không báo đã test live. Key lưu DPAPI theo user; không log key/header/text gõ. HTTPS, timeouts, WAV validation, voice unavailable và rate limit có UX đúng.

### 8. Chức năng nâng cao

Giữ trong roadmap đầy đủ: Simple Telex, VIQR, Quick Telex, w riêng, bracket shortcuts, uppercase protection, autocap, macro số, sửa owned previous token, clipboard/floating composer, NFC/NFD/TCVN3/VNI Windows. Implement theo advanced contract và tests sau core. Chưa có implementation thì capability false/disabled có lý do; không tạo nút giả rồi tính là hoàn thành.

### 9. Các giai đoạn và điểm kiểm chứng

Theo G0–G8 trong SPEC. Mỗi giai đoạn:

1. Nêu ngắn kết quả sẽ thực hiện và gate.
2. Viết code thực, build target liên quan.
3. Chạy test có ý nghĩa cho rủi ro của giai đoạn, ghi command và output.
4. Sửa lỗi trước khi tiếp tục; cập nhật docs/DECISIONS và checklist.
5. Tiếp tục giai đoạn sau, không dừng chỉ vì đã làm xong mock UI.

Test fixtures là yêu cầu, không phải bằng chứng pass. Core tests, pipeline tests và Windows app tests độc lập. Dùng actual expected/actual, không bỏ failing test để báo xong. Không làm production UI chỉ với mock data và service stub.

### 10. Bộ cài và bàn giao cuối

Tạo Inno Setup script và helper đúng bitness theo `installer/INSTALLER_SPEC.md`; output **`BoGoTiengViet-Setup-1.0.0-x64.exe`**. Setup elevated khi cần, runtime asInvoker. Không ép default keyboard bằng Registry, không thay GUID/đăng ký của IME khác. Upgrade giữ SQLite, uninstall mặc định giữ dữ liệu, startup opt-in.

Build/test installer trong môi trường Windows/VM dành cho phát triển. Không tự gỡ bộ gõ khác, kill app của người dùng hoặc xóa dữ liệu để “sửa” môi trường. Nếu không thể thử một hành vi nền tảng hoặc không có chứng thư/API credential, ghi NOT RUN/UNSIGNED/NOT CONFIGURED đúng sự thật và hoàn tất các phần còn làm được.

Cuối cùng cung cấp:

- Source hoàn chỉnh và hướng dẫn build tái tạo được.
- EXE, x64/x86 TIP DLL, registration helper và Setup đã build nếu môi trường cho phép.
- Test report core/pipeline/Windows, compatibility matrix và hiệu năng đo thật.
- Hướng dẫn cài, kích hoạt, sử dụng, backup, update, uninstall.
- Danh sách thiếu/bị chặn, không nhầm chúng với chức năng đã hoàn thành.

Hãy bắt đầu bằng kiểm tra workspace/toolchain và đọc tài liệu, sau đó triển khai G0 và tiến tới các giai đoạn tiếp theo. Chỉ hỏi khi một thông tin thiếu thực sự chặn việc thực hiện hoặc có thay đổi phá hủy chưa được cho phép; các lựa chọn code thông thường hãy quyết định có giải thích trong DECISIONS.

## Kết thúc prompt
