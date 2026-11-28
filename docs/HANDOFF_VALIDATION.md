# Kiểm tra bộ bàn giao

Ngày: 28/11/2026. Phạm vi: **tài liệu, schema, contracts và prototype**, không phải một bản Windows production đã build.

## Đã kiểm tra

| Hạng mục | Kết quả |
|---|---|
| Ảnh reference | Đã xem ảnh gotv.png, giữ bản gốc trong reference/; Home dùng bố cục ngang được chọn |
| Nội dung đặc tả | Review chéo core/adapter/SQLite/installer, đồng bộ default và receipt semantics |
| Golden fixtures | 151 ca: 100 core, 37 pipeline, 14 integration contract; parse JSON, ID duy nhất, expected document NFC |
| Advanced fixtures | 64 ca: 61 core, 3 pipeline; parse JSON, ID duy nhất, expected document NFC |
| Tổng fixture | 215 kết quả kỳ vọng; chưa được chạy trên production core |
| Prototype JavaScript | 21 nhóm kiểm tra logic bằng DOM model tối thiểu; kết quả thật trong prototype/qa-results.json |
| Import/export prototype | Đọc mẫu database/macro-import-example.json, round-trip canonical preserve/adapt/enabled; từ chối semantics chưa hỗ trợ |
| SQLite schema | Chạy trên SQLite in-memory: tạo bảng/seed, integrity, FK, global/scoped uniqueness, CHECK, rollback khi bootstrap bị chạy lại |
| C++ headers | Kiểm tra cú pháp C++20 với compiler hiện có; không có implementation Windows để link/run |
| HTTP gateway | Hợp đồng OpenAPI và interface được review; chưa gọi dịch vụ thật |

## Chưa kiểm tra được trong môi trường tạo bộ tài liệu

- Browser render screenshot: Chromium wrapper không có binary hoạt động. 21 nhóm DOM-model không xác nhận CSS, tọa độ, native browser focus hay file download.
- Windows TSF/COM/hook, caret liên ứng dụng, code signing và Inno Setup.
- Kết nối API TTS hoặc giọng SAPI thực tế.
- CPU/RAM/latency của binary production; con số trong SPEC là mục tiêu thiết kế.
- Mức tương thích với Chrome/Firefox/Word/terminal/game, app elevated hoặc AppContainer cụ thể.

## Cách dùng đúng bằng chứng

1. Không đổi “215 ca kỳ vọng” thành “215 test production đã pass”.
2. Không đổi “21 nhóm DOM-model pass” thành “giao diện đã được kiểm tra trên Windows”.
3. Claude Code cần tạo test runner thật, core thật, adapter thật và chạy các gate G0–G8.
4. Khi hoàn thành native build, tạo báo cáo mới có command, OS/app version, expected/actual và artifact hash. Giữ file này như lịch sử phạm vi bàn giao ban đầu.
