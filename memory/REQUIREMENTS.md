# REQUIREMENTS

Nguồn gốc: `SPEC_BOGOTIENGVIET.md`, `CLAUDE_CODE_PROMPT.md`, `CLAUDE.md`, danh sách tính năng `tinhnang.txt`.
Thứ tự ưu tiên khi mâu thuẫn: **yêu cầu người dùng → SPEC/engine contract → fixtures → ảnh → prototype**.

## Bất biến kỹ thuật
- C++20 / Win32 / Direct2D / DirectWrite; SQLite; TSF thật x64 + x86; không web runtime trong app.
- Một adapter sở hữu một context; không chạy song song TSF + hook.
- Backspace xóa theo grapheme hiển thị; `dowwnload` → `download`; macro mở rộng tại ranh giới từ.
- TTS chỉ nhận commit Space đã xác nhận sau khi resolve macro.
- Không log phím gõ thô toàn cục; không lưu API key dạng plaintext (DPAPI).
- Báo cáo build/test trung thực; fixture không phải là test đã pass.

## Yêu cầu người dùng đã chốt (lệch khỏi spec gốc)
- Tên: **Én Key - Bộ gõ tiếng Việt**, file `enkey.exe` (D-USR-7).
- 7 tab (thêm "Chụp ảnh"); PrintScreen / Shift+PrintScreen mặc định (D-USR-5, 6).
- 11 ngôn ngữ giao diện (D-USR-11, 12).
- **Bộ cài phải dùng TIP C++**; tên file bộ cài ghi rõ `-CPP` / `-Rust`.
- Mã nguồn công khai trên GitHub, website có link.
