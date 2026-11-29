---
type: requirements
tags: [enkey, memory, requirements]
aliases: [Yêu cầu]
updated: 2026-11-30
---
# REQUIREMENTS

Nguồn: `SPEC_BOGOTIENGVIET.md`, `CLAUDE_CODE_PROMPT.md`, `tinhnang.txt`. Liên quan: [[ARCHITECTURE]] · [[DECISIONS]]
Ưu tiên khi mâu thuẫn: **yêu cầu người dùng → SPEC/engine contract → fixtures → ảnh → prototype**.

## Bất biến kỹ thuật
- C++20 / Win32 / Direct2D / DirectWrite; SQLite; TSF thật x64 + x86; không web runtime trong app.
- Một adapter sở hữu một context; không chạy song song TSF + hook.
- Backspace theo grapheme hiển thị; `dowwnload` → `download`; macro mở rộng tại ranh giới từ.
- TTS chỉ nhận commit Space đã xác nhận sau khi resolve macro.
- Không log phím gõ thô toàn cục. Giọng nói chỉ dùng Windows SAPI offline — app không gửi gì qua mạng ([[DECISIONS#D-USR-16]]).
- Báo cáo build/test trung thực; fixture không phải là test đã pass.

## Yêu cầu người dùng đã chốt
- Tên **Én Key - Bộ gõ tiếng Việt**, file `enkey.exe` — [[DECISIONS#D-USR-7]].
- 7 tab (thêm "Chụp ảnh"); PrintScreen / Shift+PrintScreen — [[DECISIONS#D-USR-5-6]].
- 11 ngôn ngữ giao diện — [[DECISIONS#D-USR-11-12]].
- **Bộ cài dùng TIP C++**; tên bộ cài có `-CPP` / `-Rust` — [[DECISIONS#D-USR-14]].
- Bộ nhớ dài hạn dạng Markdown + Git, tương thích Obsidian, đọc có chọn lọc — [[DECISIONS#D-MEM-1]].
