# LESSONS

- Golden/vi sai khớp 100% chưa đủ: TIP Rust pass 253/253 golden và E2E Notepad/WordPad/Chrome nhưng vẫn hỏng trong cmd.exe (console host). Luôn E2E thêm cmd/console trước khi đổi TIP mặc định.
- Ghi rõ biến thể vào tên artifact (`-CPP` / `-Rust`) để không nhầm bản đem phát hành.
- Log chẩn đoán trong TIP phải opt-in và không chứa ký tự gõ (quyền riêng tư).
- Property/fuzz test bắt được lỗi thật mà fixture không thấy (dời dấu sau Backspace).
- Layout bàn phím hiện hành (Vietnamese vs US) ảnh hưởng ký tự VNI/Shift+số — test với cả hai layout.
- Thư mục cha `gotiengviet/` không phải git repo; repo thật là `bogotiengviet_handoff/`.
