---
type: lessons
tags: [enkey, memory, lessons]
aliases: [Kinh nghiệm]
updated: 2026-11-29
---
# LESSONS

Kinh nghiệm kỹ thuật đáng giữ. Liên quan: [[BUGS]]

## Test
- Golden/vi sai khớp 100% chưa đủ: TIP Rust pass 253/253 và E2E Notepad/WordPad/Chrome nhưng hỏng trong cmd.exe ([[BUGS#BUG-1]]). Luôn E2E cả cmd/console trước khi đổi TIP mặc định.
- Property/fuzz test bắt lỗi mà fixture không thấy (dời dấu sau Backspace).
- Layout hiện hành (Vietnamese vs US) ảnh hưởng VNI/Shift+số — test với cả hai.

- Trước khi điều tra lỗi TIP: kiểm tra DLL nào đang đăng ký (`reg query HKCR\CLSID\{4581DF4B-...}\InprocServer32`) — dev_register có thể đã đè bản cài.
- Phím tổ hợp trong E2E phải gửi theo nhịp người (giữ modifier), nếu không sẽ ra lỗi giả do `reinject` đến sau khi Ctrl đã nhả.

## Phát hành
- Ghi biến thể vào tên artifact (`-CPP` / `-Rust`) để không nhầm bản phát hành.
- Log chẩn đoán trong TIP phải opt-in và không chứa ký tự gõ.

## Môi trường
- Thư mục cha `gotiengviet/` không phải git repo; repo thật là `bogotiengviet_handoff/`.
- Máy build không có `gh` CLI; push bằng `git` với credential sẵn có.
- Script bash dài nhiều heredoc dễ lỗi quote → ghi file bằng công cụ Write.
