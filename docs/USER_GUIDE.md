# Én Key - Bộ gõ tiếng Việt 1.0.0 — Hướng dẫn sử dụng

> Smart Keyboard & Desktop Tools · Type smarter. Work faster.
> Developed by ÉN · Powered by ENXanh Labs · Copyright © 2026 ENXanh Labs. All rights reserved.

## Cài đặt và kích hoạt
1. Chạy `EnKey-Setup-1.0.0-x64.exe` (cần quyền quản trị để đăng ký bộ gõ với Windows). Chỉ hỗ trợ Windows x64. File chạy sau khi cài: `enkey.exe`.
2. Giữ tùy chọn “Thêm Én Key vào danh sách bàn phím của tôi” (không đặt làm mặc định).
3. Nhấn **Win + Space** và chọn **Bộ gõ tiếng Việt**. Biểu tượng **VI/EN** trên thanh tác vụ cho biết chế độ hiện tại; bấm vào để đổi.
4. Nếu đang dùng UniKey/EVKey, hãy tắt (hoặc chuyển sang E) để hai bộ gõ không cùng xử lý phím — nguyên nhân thường gặp của lỗi “naày”, “tiêếng”.

## Gõ
| Muốn có | Telex | VNI |
|---|---|---|
| â ê ô | aa ee oo | a6 e6 o6 |
| ă ơ ư | aw ow uw | a8 o7 u7 |
| đ | dd | d9 |
| sắc huyền hỏi ngã nặng | s f r x j | 1 2 3 4 5 |
| bỏ dấu thanh | z | 0 |

- Dấu có thể gõ cuối từ: `tieengs`, `tieesng` → **tiếng**; `hoafng`, `hoangf` → **hoàng**.
- Gõ tiếng Anh: lặp lại phím vừa tạo dấu — `doww` → dow, `dowwnload` → download, `mixx` → mix.
- Backspace xóa đúng một ký tự hiển thị: `tiếng` → `tiến`.
- Đổi Việt/Anh: **Ctrl + Shift** (nhấn rồi thả, không kèm phím khác) hoặc Alt + Z, đổi trong Cài đặt › Chung.

## Gõ tắt
Trang **Gõ tắt**: Thêm/Sửa/Xóa, bật tắt từng mục, phạm vi toàn cục hoặc theo ứng dụng, nhập JSON/TXT (`khóa=giá trị`) có xem trước, xuất JSON UTF-8. Mặc định mở rộng khi nhấn Space: `tphcm` + Space → “thành phố hồ chí minh ”.

## Tập gõ
Thanh gợi ý hiện công thức ngay trên con trỏ (ví dụ `ơ = o + w`, `ô = o + o`), không lấy focus. Trang **Tập gõ** có bài luyện, tính độ chính xác và WPM.

## Theo ứng dụng
Trang **Ứng dụng** hoặc **Ctrl + Alt + U** khi đang ở ứng dụng đó: loại trừ hoàn toàn, bật/tắt tiếng Việt, kiểu gõ, gợi ý, gõ tắt, giọng nói riêng.

## Giọng nói (đọc từ sau phím Space)
Cài đặt › Giọng nói: Windows SAPI (cần giọng vi-VN trên máy) hoặc HTTP gateway v1 (https). Khóa API được mã hóa bằng DPAPI theo tài khoản. Chỉ đọc chữ đã chốt sau Space; tắt là không gửi gì.

## Ô nhập khó tương thích
Menu khay › **Soạn nổi**: gõ trong cửa sổ riêng, bấm **Sao chép Unicode** rồi dán vào ứng dụng đích.

## Dữ liệu, sao lưu, gỡ cài đặt
- Dữ liệu: `%LOCALAPPDATA%\BoGoTiengViet\data\bogotiengviet.db`. Sao lưu/khôi phục: Cài đặt › Sao lưu.
- Nâng cấp giữ nguyên từ điển. Gỡ cài đặt mặc định giữ dữ liệu; chọn **No** ở câu hỏi cuối để xóa dữ liệu của tài khoản đang gỡ.
- Thoát hẳn: menu khay › **Thoát hoàn toàn** (nút X chỉ thu về khay).
