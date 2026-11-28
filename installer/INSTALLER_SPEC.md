# Bộ cài và vòng đời — Bộ gõ tiếng Việt

## 1. Đầu ra cần tạo

- `dist/BoGoTiengViet-Setup-1.0.0-x64.exe`.
- EXE cài đặt: `bogotiengviet.exe`.
- `x64/bgtv_tsf.dll` và `x86/bgtv_tsf.dll`, cùng CLSID/profile GUID, đăng ký độc lập đúng registry view.
- Registration helper của từng bitness; license/notices, icon resources, version resources.
- `dist/SHA256SUMS.txt`, `docs/INSTALL_TEST_REPORT.md` có số build thực tế.

File này là đặc tả để code Inno Setup script và helper; chưa có Setup đã compile trong bộ bàn giao.

## 2. Quyết định cài đặt

1. Cài máy vào Program Files, yêu cầu quyền Administrator ở **Setup** để đăng ký COM/TIP đúng phạm vi; EXE chạy hằng ngày `asInvoker`.
2. Inno Setup chọn `ArchitecturesAllowed=x64os` và `ArchitecturesInstallIn64BitMode=x64os` theo phiên bản Inno hỗ trợ. Không dùng `x64compatible` để nhận luôn ARM64 khi chưa có TIP ARM64-native.
3. `AppName=Bo go tieng Viet` hoặc tên Unicode đầy đủ trong UI; DisplayName tiếng Việt đúng dấu. `OutputBaseFilename=BoGoTiengViet-Setup-1.0.0-x64`.
4. Sinh AppId installer một lần, lưu cố định trong repo; CLSID, profile GUID, category/compartment GUID của sản phẩm cũng sinh một lần, không đổi trên mỗi build hoặc lấy GUID của dự án khác.
5. Profile ngôn ngữ vi-VN, icon resource của chính sản phẩm. Không sửa Registry để ép bộ gõ này thành default của Windows.
6. Khởi động cùng Windows mặc định không bật. Nếu user chọn, áp theo tài khoản sử dụng ban đầu, không vô tình ghi vào tài khoản admin cung cấp UAC credential.

Tài liệu chính thức: [Inno PrivilegesRequired](https://jrsoftware.org/ishelp/topic_setup_privilegesrequired.htm), [Inno architecture identifiers](https://jrsoftware.org/inno-setup/documentation/topic_archidentifiers.htm), [Microsoft TSF registration](https://learn.microsoft.com/en-us/windows/win32/tsf/text-service-registration), [Microsoft TSF 64-bit](https://learn.microsoft.com/en-us/windows/win32/tsf/64-bit-platform-considerations).

## 3. Staging và đăng ký

Build x64 và x86 vào hai thư mục riêng, copy artifact đã kiểm tra vào staging. Kiểm PE machine type của từng file trước đóng gói. Không gọi regsvr32 của một bitness để nạp DLL bitness còn lại. Nếu dùng registration helper, từng helper là binary phù hợp và nhận module từ thư mục cài đã xác thực.

Đề xuất CLI helper:

```text
bgtv_register.exe --register --scope machine --module <absolute-owned-dll-path>
bgtv_register.exe --unregister --scope machine --module <absolute-owned-dll-path>
bgtv_register.exe --verify --scope machine
```

Helper trả exit code rõ; stdout/log chỉ có bước và mã lỗi, không text đang gõ. Chỉ chấp nhận module thuộc install directory/version dự án, không biến helper elevated thành trình nạp DLL tùy ý.

Registration gồm COM class, TSF text service, language profile, categories và display attributes cần thiết. Helper verify phát hiện CLSID trỏ sai path, sai bitness hoặc file thiếu. Installer phải kiểm tra exit code từng bước; một lệnh đăng ký lỗi không được bị bỏ qua rồi hiển thị cài thành công.

## 4. Cài mới

1. Kiểm OS/architecture, quyền, đủ dung lượng, phiên bản đã cài.
2. Yêu cầu instance của chính sản phẩm thoát an toàn qua IPC. Không kill trình duyệt/Word của người dùng.
3. Ghi binary/resources, tạo shortcuts/uninstall metadata.
4. Đăng ký x64 và x86; verify cả hai.
5. Nếu bước sau thất bại, gỡ các đăng ký vừa tạo và hoàn tác file theo journal của installer.
6. Launch EXE theo user gốc, không Administrator. EXE mới tạo DB/user directories, seed ba macro **chỉ lần đầu**.
7. First-run cho thấy trạng thái đăng ký và hướng dẫn chọn Bộ gõ tiếng Việt bằng bộ chọn bàn phím Windows/Win+Space. Cho gõ thử và mở cài đặt ngôn ngữ khi cần.

Không tạo DB của user ở Program Files. Không tạo user DB trong profile admin từ tiến trình Setup elevated. Không launch việc đăng ký COM trong DllMain.

## 5. Nâng cấp

- Giữ AppId/GUID và nhận diện cùng sản phẩm.
- Backup DB bằng SQLite API trước migration; migration chạy ở EXE theo user khi mở lần đầu của bản mới.
- Không ghi đè `bogotiengviet.db` bằng DB mẫu trong `[Files]`.
- DLL có thể đang nạp trong app khác: dùng versioned deployment/path hoặc deferred replace đúng installer; thông báo cần đóng ứng dụng/đăng xuất khi cần. Không xóa DLL đang dùng rồi để Registry trỏ vào file mất.
- Cập nhật đăng ký tới phiên bản mới theo trình tự rollback được; nếu thất bại, restore paths/registration phiên bản trước.
- Chặn downgrade không hiểu schema mới, hoặc chỉ cho downgrade khi có quy trình phục hồi rõ; không âm thầm mở bằng version cũ.
- Cache/snapshot có schema version; client cũ từ chối snapshot không tương thích, không đọc struct khác layout.

## 6. Gỡ cài đặt

Ngừng session/hook/voice của chính sản phẩm; unregister đúng profile/category/COM x64 và x86; xóa binary, shortcuts và startup entry do sản phẩm tạo. Không xóa toàn bộ nhánh CTF/TIP, danh sách ngôn ngữ, keyboard layouts hoặc cấu hình của IME khác.

Mặc định **giữ từ điển và cấu hình user**. Một lựa chọn riêng cho phép xóa dữ liệu user hiện tại với đường dẫn hiển thị rõ. Không quét/xóa thư mục của các tài khoản Windows khác. API secret do app tạo được quản lý theo lựa chọn giữ/xóa và phải có hướng dẫn xóa thủ công nếu không thể chạy cleanup đúng tài khoản.

Unregister không đồng nghĩa DLL ngay lập tức unload khỏi mọi process; không gọi FreeLibrary từ nơi không sở hữu. Ghi hướng dẫn đóng app/đăng xuất nếu Windows giữ file đến khi process kết thúc.

## 7. Chữ ký và phát hành

Nếu có chứng thư publisher thật, ký EXE/DLL/helper trước khi đóng gói rồi ký Setup và timestamp theo policy dự án. Nếu không có chứng thư, ghi rõ unsigned; không tạo thông tin ký giả hoặc hứa SmartScreen không cảnh báo. Không tắt antivirus hay yêu cầu user tắt bảo vệ để cài.

## 8. Các ca bắt buộc trước phát hành

| Ca | Kỳ vọng |
|---|---|
| Windows VM sạch x64, user thường | Setup xin quyền; EXE chạy quyền thường; UI/DB/TSF sẵn sàng theo hướng dẫn |
| Notepad x64 và app x86 | Nạp DLL đúng bitness và gõ đúng |
| UAC dùng tài khoản admin khác | DB/startup thuộc user sử dụng, không thuộc admin |
| Cài lần hai | Repair/upgrade, không thêm profile/guid hoặc tray instance trùng |
| Upgrade có từ điển 10k mục | Không mất/sửa dữ liệu; migration có backup |
| Upgrade khi DLL đang nạp | Không crash app đích, có quy trình deferred/rollback |
| Mô phỏng lỗi đăng ký x86 | Không báo thành công đầy đủ; rollback phần mới |
| Gỡ giữ dữ liệu rồi cài lại | Dữ liệu còn, không reseed macro đã xóa |
| Gỡ có chọn xóa dữ liệu | Chỉ xóa phạm vi đã chọn, IME khác hoạt động |
| User cancel Setup/UAC | Không còn cài dở không kiểm soát |

Ghi thực tế PASS/FAIL/NOT RUN, OS build, binary hash và log cần thiết trong báo cáo. Máy không chạy Windows chỉ kiểm tra file, không được xác nhận installer đã nghiệm thu.
