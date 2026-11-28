# Website Én Key — bogotiengviet.com

Website giới thiệu, hướng dẫn và tải bộ cài Én Key. PHP thuần (không framework), dữ liệu lưu SQLite, 11 ngôn ngữ, thân thiện SEO.

## Yêu cầu
- PHP 8.0+ với `pdo_sqlite` (có sẵn trong hầu hết bản PHP).
- Apache có `mod_rewrite` (dùng `.htaccess` kèm theo) hoặc Nginx (xem `nginx.conf.example`).
- Thư mục `data/` cho phép PHP ghi (tạo `data/enkey.sqlite` ở lần chạy đầu).

## Cài đặt
1. Chép cả thư mục `web/` lên máy chủ, trỏ document root vào `web/` (hoặc đặt trong thư mục con — đường dẫn tự nhận).
2. Đặt bộ cài vào `web/downloads/` đúng tên trong `config.php` (`download_file`). Dung lượng và SHA-256 tự tính.
3. Sửa `site_url` trong `config.php` nếu tên miền khác `https://bogotiengviet.com`.
4. Chạy thử trên máy: `php -S localhost:8080 index.php` trong thư mục `web/`, mở http://localhost:8080/

## Cấu trúc
| Đường dẫn | Nội dung |
|---|---|
| `index.php` | Front controller: `/{lang}/`, `/{lang}/features`, `guide`, `install`, `faq`, `download`, `/dl/{file}`, `/sitemap.xml`, `/robots.txt`, `/site.webmanifest` |
| `config.php` | Thông tin sản phẩm (khớp `resources/app_info.h` của phần mềm), danh sách ngôn ngữ |
| `lang/*.json` | Nội dung 11 ngôn ngữ (chuỗi giao diện, tính năng, hướng dẫn, cài đặt, FAQ) |
| `app/db.php` | SQLite: bảng `languages`, `strings`, `sections`, `faqs`, `downloads`, `meta` |
| `views/` | Giao diện từng trang |
| `assets/` | CSS, JS, logo, icon, ảnh chụp thật của phần mềm (`assets/img/app/`) |

## Nội dung và SQLite
- Sửa nội dung trong `lang/<mã>.json`. Lần truy cập kế tiếp tự nhập lại vào SQLite (so chữ ký thời gian/dung lượng file), không cần lệnh.
- Trang chỉ đọc từ SQLite. Bộ đếm tải về chỉ lưu ngày, tên tệp và ngôn ngữ trang — không lưu IP, không cookie, không analytics.
- Xem số lượt tải: `sqlite3 data/enkey.sqlite "SELECT day, lang, n FROM downloads ORDER BY day DESC"`.

## SEO
- Mỗi trang một URL cho từng ngôn ngữ, `<link rel="canonical">`, `hreflang` đủ 11 ngôn ngữ + `x-default`.
- `sitemap.xml` có alternate links; `robots.txt` trỏ tới sitemap.
- JSON-LD: `SoftwareApplication`, `BreadcrumbList`, `FAQPage`. Open Graph + Twitter card (`assets/img/og.png`).
- HTML ngữ nghĩa, ảnh có `width/height/alt`, lazy-load, không JS bắt buộc để đọc nội dung.

## Thêm ngôn ngữ
1. Tạo `lang/<mã>.json` cùng cấu trúc với `vi.json`.
2. Thêm mã vào `langs` trong `config.php` (kèm `hreflang`).
