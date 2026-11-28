# Én Key - Bộ gõ tiếng Việt (EnKey) 1.0.0

Smart Keyboard & Desktop Tools — Type smarter. Work faster. Developed by ÉN · Powered by ENXanh Labs.
Copyright © 2026 ENXanh Labs. All rights reserved.

Thông tin thương hiệu, phiên bản, tên file chạy: một nguồn duy nhất `resources/app_info.h` (C++, VERSIONINFO và bộ cài cùng đọc).
File chạy `enkey.exe`; bộ cài `dist/EnKey-Setup-1.0.0-x64.exe`.

---

# Bộ bàn giao ban đầu cho Claude Code

## Dùng bộ tài liệu này

1. Giải nén toàn bộ thư mục vào workspace dự án Windows.
2. Mở `prototype/bogotiengviet-prototype.html` để xem sáu trang và các luồng mẫu. Đổi bộ gõ hệ điều hành sang English khi thử mô phỏng phím để tránh xử lý hai lần.
3. Mở Claude Code ở thư mục này. Dán prompt trong `CLAUDE_CODE_PROMPT.md`, hoặc yêu cầu Claude đọc file đó và bắt đầu thực hiện.
4. Claude Code cần toolchain C++/Windows SDK để build native; chỉ môi trường Windows/VM thực mới nghiệm thu TSF và installer được.

Prompt ngắn để bắt đầu:

```text
Hãy đọc CLAUDE_CODE_PROMPT.md và toàn bộ tài liệu được chỉ định trong đó.
Triển khai Bộ gõ tiếng Việt theo SPEC_BOGOTIENGVIET.md và ảnh reference/gotv.png.
Tên chương trình bogotiengviet.exe; C++20/Win32/Direct2D, SQLite, TSF x64/x86.
Thực hiện lần lượt G0–G8, build/test từng giai đoạn, sửa lỗi và tiếp tục đến bộ cài.
Đừng dừng ở prototype, skeleton hoặc kế hoạch; báo chính xác những phần chưa chạy được.
```

## Các file chính

| File/thư mục | Dùng để làm gì |
|---|---|
| `SPEC_BOGOTIENGVIET.md` | Toàn bộ mô tả sản phẩm, UI, cách dùng, kiến trúc, roadmap và nghiệm thu |
| `CLAUDE_CODE_PROMPT.md`, `CLAUDE.md` | Chỉ dẫn triển khai và điểm vào cho Claude Code |
| `prototype/` | Bản mô phỏng offline, README và kiểm tra logic DOM |
| `reference/gotv.png` | Ảnh Home được người dùng chọn |
| `spec/engine_contract.md` | Quy tắc lõi Telex/VNI, escape, Backspace và pipeline |
| `spec/advanced_rules.md` | Simple Telex, VIQR, Quick Telex và tùy chọn mở rộng |
| `tests/golden_cases.json` | Ca nghiệm thu core/pipeline/adapter contract |
| `tests/advanced_cases.json` | Ca nghiệm thu tùy chọn nâng cao |
| `database/` | Schema SQLite và mẫu import gõ tắt |
| `contracts/` | Header C++ và API speech gateway |
| `installer/INSTALLER_SPEC.md` | Tạo Setup, đăng ký, upgrade, rollback, uninstall |
| `research/windows_architecture.md` | Nguồn chính thức và ràng buộc Windows/SQLite |
| `docs/HANDOFF_VALIDATION.md` | Phần nào của bộ bàn giao đã kiểm tra, phần nào chưa |

## Phạm vi bản mô phỏng

Có điều hướng sáu tab, đổi Telex/VNI, gợi ý công thức, các chuỗi gõ mẫu, dictionary CRUD/import/export, profile mẫu, checkbox đồng bộ và sự kiện TTS sau Space. Prototype sử dụng bộ nhớ/localStorage khi được phép, không SQLite. Không gọi mạng, không phát âm thật, không đăng ký bộ gõ hệ thống và không có installer.

## Sản phẩm cần Claude Code hoàn thiện

`bogotiengviet.exe` native, hai TIP DLL x64/x86, dữ liệu SQLite, các chức năng theo đặc tả, và `BoGoTiengViet-Setup-1.0.0-x64.exe`. Các file EXE/Setup chưa nằm trong bộ bàn giao này. Tài liệu không khẳng định tương thích mọi app, đã đo hiệu năng native hoặc đã kiểm thử TSF/Windows trên môi trường tạo tài liệu.

Tên hiển thị chính thức trong đặc tả là **Bộ gõ tiếng Việt**. Không dùng tên ViFastKey/UniKey hay nhận diện của sản phẩm tham khảo cho binary, GUID, resource hoặc thương hiệu của dự án.
