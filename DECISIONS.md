
## D-USR-5 (2026-11-28) — Tab thứ 7 'Chụp ảnh'
Người dùng yêu cầu thêm tab 'Chụp ảnh' sau 'Cài đặt' (lệch khỏi bất biến 6 tab của reference/gotv.png). Hiện là trang giữ chỗ; chức năng sẽ theo mô tả + ảnh người dùng gửi.


## D-USR-6 (2026-11-28) — Module Chụp màn hình
- Phím mặc định theo yêu cầu trực tiếp của người dùng: PrintScreen (chụp) và Shift+PrintScreen (lưu nhanh), bật sẵn, đổi được; lệch khỏi đặc tả (Ctrl+Alt+S, tắt mặc định). Xung đột được báo, không dùng hook.
- Tab "Chụp ảnh" là nút chụp nhanh; cấu hình nằm ở Cài đặt › Chụp màn hình.
- V1 dùng một overlay phủ toàn virtual desktop (đơn vị pixel vật lý), UI co giãn theo DPI của màn hình chứa vùng chọn, thay vì một HWND cho mỗi màn hình.
- Ô nhập chữ: RichEdit giữ focus/IME/TSF nhưng vùng vẽ rỗng; chữ, con trỏ, vùng chọn được vẽ trên overlay bằng chính layout DirectWrite dùng khi xuất (khung nét đứt, trong suốt — theo yêu cầu).
- Bộ gõ hiện không có cơ chế khôi phục clipboard; ClipboardService vẫn tăng generation/sequence cho mọi lần ghi để tương thích về sau.
- Schema SQLite v2: bảng screenshot_palette_colors (migration cộng thêm, có transaction).

## D-USR-7 (2026-11-28) — Nhận diện thương hiệu Én Key - Bộ gõ tiếng Việt
- Nguồn duy nhất: resources/app_info.h. C++ dùng src/platform/windows/common/app_info.hpp (namespace AppInfo); VERSIONINFO dùng resources/version.rc; package.ps1 đọc header và truyền /D cho Inno Setup; CMake đọc APPINFO_EXE_NAME làm OUTPUT_NAME.
- Đổi file chạy bogotiengviet.exe -> enkey.exe: không thành phần nào nhận diện tiến trình theo tên file; bộ cài xóa exe và shortcut cũ khi nâng cấp; app tự ghi lại khóa Run (khởi động cùng Windows) theo đường dẫn mới.
- Giữ nguyên định danh kỹ thuật: AppId Inno {C30FD174-...}, thư mục cài Program Files\BoGoTiengViet, dữ liệu %LOCALAPPDATA%\BoGoTiengViet\data\bogotiengviet.db, CLSID/profile TSF, class cửa sổ BoGoTiengViet.*, mutex, giá trị Run "BoGoTiengViet", target CMake "bogotiengviet", định dạng xuất từ điển "bogotiengviet.macros", tên file .iss.
- Phím chụp: giữ PrintScreen / Shift+PrintScreen người dùng đã chọn và đã lưu (yêu cầu thương hiệu nhắc Ctrl+P; không ghi đè cấu hình người dùng).
- Logo: dùng biểu tượng app hiện có làm placeholder trong cửa sổ Giới thiệu.

## D-USR-8 (2026-11-28) — Luật chính tả mạnh hơn (đo trên bộ kiểm thử VietTelex)
- Thêm luật cấu trúc, không dùng từ điển tiếng Anh: tiền tố vần phải khớp dấu mũ/móc; vần mở không nhận phụ âm cuối; i/y không đi với ng/c, nh/ch chỉ sau a/ê/i/y; âm tiết chưa trọn khi chốt từ thì trả phím gốc (trừ chữ cái/vần đứng riêng); phím thanh gõ đôi ở giữa từ rồi còn chữ thì trả phím gốc.
- Kết quả và cách đo: docs/BENCHMARK_VIETTELEX.md. Golden thêm 16 ca SPELL-*.

## D-USR-9 (2026-11-28) — Ngữ cảnh câu tiếng Anh + từ điển nhỏ
- Từ điển tự soạn (không lấy từ bộ đề VietTelex). Danh sách bảo vệ âm tiết Việt thông dụng. Từ ngắn ≤ 3 chữ chỉ khôi phục trong câu tiếng Anh. Hủy dấu có chủ ý luôn thắng từ điển. Chi tiết: docs/BENCHMARK_VIETTELEX.md (đợt 2).

## D-USR-10 (2026-11-28) — Viết tắt chữ HOA (HĐND, UBĐ, BCHTƯ)
- Chuỗi toàn chữ HOA không phải âm tiết Việt: phím dấu áp dụng tại chỗ (DD→Đ, AA/EE/OO→Â/Ê/Ô, UW/OW/AW→Ư/Ơ/Ă), gõ lặp để hủy; không trả phím gốc khi gõ dở.
- Khi chốt từ: giữ nếu dài 2–8 chữ, nhiều nhất 1 nguyên âm, không dấu thanh và không phải từ tiếng Anh trong từ điển (SCHOOL, ADD, NEED vẫn giữ tiếng Anh). Tùy chọn EngineOptions::caps_abbreviations (mặc định bật). Golden thêm 8 ca CAPS-*.
- Chưa làm: tên + viết tắt dính liền (HungfNV → HùngNV).

## D-USR-11 (2026-11-28) — Giao diện tiếng Anh + chọn ngôn ngữ
- Chuỗi nguồn vẫn là tiếng Việt; mọi chuỗi tiếng Việt trong app được bọc TR() (tự động, kể cả chuỗi ghép nhiều dòng). Bảng dịch: src/platform/windows/common/i18n_en.inc (~580 mục), thư viện bgtv_i18n. Dịch ở thời điểm dùng, nên đổi ngôn ngữ có hiệu lực ngay; control native được tạo lại khi đổi.
- Lựa chọn lưu trong GeneralSettings.ui_language ("vi"/"en"), đặt ở Cài đặt › Chung. Hộp thoại app.rc được dịch lúc WM_INITDIALOG.
- Giữ tiếng Việt có chủ đích: tên sản phẩm "Én Key - Bộ gõ tiếng Việt", bài luyện gõ, câu đọc thử giọng tiếng Việt. Chưa dịch: tooltip nút VI/EN của TSF trên thanh tác vụ (trong DLL bộ gõ).

## D-USR-12 (2026-11-28) — 11 ngôn ngữ giao diện
- Thêm zh (giản thể), es, fr, de, pt (Brazil), ru, ja, ko, id: mỗi tiếng một file i18n_<mã>.inc, cùng 578 khóa và thứ tự như i18n_en.inc. Mã lưu trong ui_language; mã lạ → "vi".
- Bản dịch do AI làm từ bảng tiếng Anh, chưa có người bản ngữ duyệt. Script đã kiểm tra khóa, escape, printf và khoảng trắng đầu/cuối. Riêng zh/ko/fr cố ý khác khoảng trắng theo chính tả từng tiếng.
- Không làm tiếng Ả Rập/RTL vì giao diện Direct2D tự vẽ chưa hỗ trợ bố cục phải-sang-trái.
- Tên ngôn ngữ luôn hiện bằng chính tiếng đó (không qua TR).

## D-USR-13 (2026-11-28) — Lõi gõ + bộ gõ TSF viết lại bằng Rust
- rust\bgtv-core: port 1:1 của src\core (253/253 golden, 11 property tests, khớp 80.000/80.000 ca vi sai với bgtv_golden.exe C++).
- rust\bgtv-tsf (bgtv_tsf.dll x64/x86, windows-rs 0.62) + rust\bgtv-register (bgtv_register.exe): cùng CLSID/profile/compartment GUID, cùng snapshot JSON, cùng IPC broker → thay thế trực tiếp DLL C++. Giao diện enkey.exe vẫn là C++.
- Kiểm thử thật với DLL Rust: Notepad x64 37/38, Notepad x86 37/38 (lỗi duy nhất là ca click chuột khi đang soạn — giống bản C++), WordPad 15/15, Chrome 15/15.
- scripts\package.ps1 mặc định -Tip rust; -Tip cpp để đóng gói DLL C++ cũ. DLL Rust lớn hơn (~608 KB so với ~453 KB x64) do static CRT + windows-rs; hiệu năng phím tương đương (mã native cả hai).
