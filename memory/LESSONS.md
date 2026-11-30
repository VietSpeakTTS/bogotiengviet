---
type: lessons
tags: [enkey, memory, lessons]
aliases: [Kinh nghiệm]
updated: 2026-12-01
---
# LESSONS

Kinh nghiệm kỹ thuật đáng giữ. Liên quan: [[BUGS]]

## Test
- Golden/vi sai khớp 100% chưa đủ: TIP Rust pass 253/253 và E2E Notepad/WordPad/Chrome nhưng hỏng trong cmd.exe ([[BUGS#BUG-1]]). Luôn E2E cả cmd/console trước khi đổi TIP mặc định.
- Property/fuzz test bắt lỗi mà fixture không thấy (dời dấu sau Backspace).
- Layout hiện hành (Vietnamese vs US) ảnh hưởng VNI/Shift+số — test với cả hai.

- Trước khi điều tra lỗi TIP: kiểm tra DLL nào đang đăng ký (`reg query HKCR\CLSID\{4581DF4B-...}\InprocServer32`) — dev_register có thể đã đè bản cài.
- Phím tổ hợp trong E2E phải gửi theo nhịp người (giữ modifier), nếu không sẽ ra lỗi giả do `reinject` đến sau khi Ctrl đã nhả.

- Test TIP phải kiểm cả **lúc đang soạn** (đọc text + chụp màn hình), không chỉ kết quả sau khi chốt — lỗi hiển thị CUAS chỉ thấy ở giữa chừng.
- CUAS (Notepad/EDIT) bỏ qua sửa đổi TSF ngoài composition; muốn tác động ngay thì gửi message trực tiếp cho control (TIP chạy cùng thread UI).
- Thay DLL TIP đang bị nạp mà không cần admin: đổi tên file cũ trong thư mục stage rồi chép file mới (đăng ký vẫn trỏ cùng đường dẫn; app mở mới nạp bản mới).
- Khi một ca cũ ra kết quả lạ: chạy A/B với DLL trước khi sửa trước khi kết luận là hồi quy.

- CUAS: muốn chốt composition từ hook chuột thì dùng `ImmNotifyIME(CPS_COMPLETE)` (đồng bộ); `ITfComposition::EndComposition` từ hook làm mất chữ.
- CUAS vẽ chữ đang soạn trên cửa sổ composition riêng: click lên chữ đó ra `WM_NCLBUTTONDOWN` với hwnd khác focus.
- Trong E2E, chữ đang soạn chưa có trong bộ đệm Edit: tính tọa độ bằng độ rộng ô chữ, đừng dùng EM_POSFROMCHAR cho phần đang soạn.

- E2E dùng bàn phím/chuột thật: báo người dùng trước và chỉ chạy bộ test cần thiết (1–2 lần); người dùng gõ phím giữa chừng làm test sai.

- Nhận diện ô EDIT kiểu cũ không chỉ bằng tên lớp `Edit`: WinForms (`WindowsForms10.EDIT…`), Delphi… cũng là EDIT; `RealGetWindowClassW` không nhận ra WinForms.
- Host WinForms cho E2E: `tests/windows/winforms_textbox.ps1` (bỏ qua cửa sổ `ConsoleWindowClass` cùng PID).

- Hook WH_MOUSE cài sau được gọi trước: control khác (PropertyGrid) có thể xử lý cú click trước TIP → cài lại hook khi bắt đầu soạn từ.
- Tái hiện lỗi app thật bằng host tối giản cùng loại control (TextBox, PropertyGrid qua PowerShell) và ghi giá trị app nhận được ra file.

- Rà điểm dễ bị diệt virus nghi ngờ: yếu tố lớn nhất là file chưa ký số; trong mã thì cụm "chữ gõ → mạng", DLL nạp vào mọi tiến trình + SendInput, `GetForegroundWindow`+`GetWindowText`+`BitBlt`, `SetWindowDisplayAffinity`, khóa `Run`. Chụp màn hình dùng `RegisterHotKey` (không hook) là đúng hướng.

## Phát hành
- Không có `gh`: tạo GitHub Release bằng REST API (`POST /releases`, upload lên `uploads.github.com`) với token lấy từ `git credential fill`, không in token.
- Ghi biến thể vào tên artifact (`-CPP` / `-Rust`) để không nhầm bản phát hành.
- Log chẩn đoán trong TIP phải opt-in và không chứa ký tự gõ.

## Môi trường
- Nhiều file nguồn (`i18n_*.inc`, `web/lang/*.json`, `docs/DECISIONS.md`) lẫn CRLF và LF: script Python phải đọc/ghi với `newline=''`, rồi kiểm `git diff --stat` (diff phình to = đã đổi kiểu xuống dòng).
- Thư mục cha `gotiengviet/` không phải git repo; repo thật là `bogotiengviet_handoff/`.
- Máy build không có `gh` CLI; push bằng `git` với credential sẵn có.
- Script bash dài nhiều heredoc dễ lỗi quote → ghi file bằng công cụ Write.
