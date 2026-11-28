# Bản mô phỏng tương tác — Bộ gõ tiếng Việt

Mở `bogotiengviet-prototype.html` bằng Microsoft Edge, Chrome hoặc Firefox. Tệp chứa sẵn CSS và JavaScript; không cần máy chủ, CDN, tài khoản hoặc kết nối mạng.

## Mục đích

Bản mô phỏng cho phép kiểm tra bố cục và các luồng thao tác trước khi Claude Code triển khai ứng dụng C++/Win32/Direct2D. Home bám ảnh `gotv.png`: thanh tiêu đề đỏ, sáu tab ngang, điều khiển bộ gõ ở phía trên, vùng gõ thử ở giữa, ba nhóm Gõ tắt/Giọng nói/Theo ứng dụng phía dưới và thanh trạng thái Unicode NFC.

Đây **không phải** bộ gõ hệ thống, `bogotiengviet.exe`, bộ cài, hoặc bằng chứng tương thích với các ứng dụng Windows. Mã JavaScript trong tệp là bộ mô phỏng nhỏ; không được chép thành engine production rồi mặc định đã đạt đặc tả.

## Luồng đã hoạt động

1. **Tổng quan:** bật/tắt tiếng Việt, chuyển Telex/VNI, bật/tắt hướng dẫn, bật/tắt gõ tắt. Hai checkbox Gõ tắt trên Home và checkbox tại tab Gõ tắt dùng chung trạng thái.
2. **Thanh hướng dẫn:** gõ `o`, `a`, `e`, `u`, `d` để hiện các công thức. Có công thức Telex/VNI, xử lý chữ hoa, tooltip hướng dẫn phím tiếp theo. Bấm gợi ý để nhập phím bổ sung vào ô đang gõ.
3. **Gõ thử:** mô phỏng một số quy tắc tạo chữ và dấu; chạy được `tieengs → tiếng`, `tie6ng1 → tiếng`, `dowwnload → download`, `mixx → mix`, `tooo → too`. Backspace trên `tiếng` cho `tiến`; Ctrl+Z hoàn tác trong ô nội bộ.
4. **Tập gõ:** chọn ví dụ để xem kết quả và nhật ký từng phím. Có ví dụ về Telex, VNI, thoát dấu, gõ tắt và Backspace.
5. **Từ điển:** thêm/sửa/xóa, tìm kiếm, bật/tắt từng mục, kiểm tra trùng từ khóa, nhập/xuất JSON. Nội dung nhập được hiển thị bằng text; không được thực thi như HTML. Dữ liệu mẫu gồm `tphcm`, `ko`, `vn`.
6. **Hồ sơ ứng dụng:** thêm/sửa/xóa tên tệp `.exe`; chọn kiểu gõ, cách nhập, gợi ý và gõ tắt theo ứng dụng. Danh sách chỉ là mẫu cấu hình, không tự phát hiện tiến trình hay áp dụng vào ứng dụng bên ngoài.
7. **Giọng nói:** nhập endpoint, API key được che, mã giọng đọc và tốc độ; xem trạng thái và sự kiện sau Space. Sự kiện dùng nội dung **sau** khi mở rộng gõ tắt. Không gửi yêu cầu API, kiểm tra khóa hoặc phát âm thanh.
8. **Cài đặt:** thay đổi lựa chọn và xem các luồng dự kiến. Các tùy chọn chưa được engine nhỏ hỗ trợ có chú thích minh họa ngay trong UI.

## Cách thử nhanh

- Chuyển bộ gõ của hệ điều hành sang English trước khi thử. Điều này tránh bộ gõ có sẵn và mô phỏng cùng xử lý một phím.
- Trên Home, nhập `o`, di chuột lên từng gợi ý; đổi sang VNI để thấy `ơ = o + 7`, `ô = o + 6`.
- Mở Tập gõ, chọn `dowwnload → download`. Quan sát `dow → dơ`, rồi phím `w` tiếp theo đưa từ về `dow`.
- Chọn `tphcm + Space`. Kiểm tra một cụm từ hoàn chỉnh và đúng một dấu cách cuối.
- Thêm `dc = địa chỉ` ở Gõ tắt, quay lại Home và gõ `dc` rồi Space.
- Bật “Đọc sau phím Space”, gõ `tphcm` rồi Space, xem sự kiện ở Tập gõ hoặc Cài đặt. Không có âm thanh thật trong bản mô phỏng.

## Giới hạn cần giữ nguyên khi bàn giao

- Bộ mô phỏng chữ dùng quy tắc đơn giản cho ví dụ minh họa, chưa kiểm tra toàn bộ âm tiết, phụ âm ghép, nguyên âm ghép, dấu cũ/mới, mọi vị trí sửa, mọi chuỗi escape hoặc tất cả biến thể Telex/VNI.
- Simple Telex, VIQR, Quick Telex, chuyển TCVN3/VNI Windows, khôi phục từ sai, tự viết hoa đầu câu, sửa từ ngoài ô hiện tại, tự khởi động cùng Windows, khay hệ thống và clipboard hệ thống chưa được thực thi trong HTML.
- Phím chuyển Việt/Anh và `Ctrl + Alt + U` chỉ được hiển thị như cấu hình sản phẩm. Prototype không đăng ký phím nóng hệ thống.
- Ô nhập hỗ trợ chính các thao tác nhập liên tiếp và Backspace. Khi người dùng chọn hoặc di chuyển con trỏ, trạng thái từ được dựng lại từ vùng đang hiển thị; đây không thay thế cơ chế range/selection của TSF.
- Không can thiệp sự kiện `composition` đang do một IME thật xử lý; dán văn bản được tiếp nhận như văn bản, không phát lại toàn bộ thành phím.
- Mô phỏng từ điển dùng JSON/localStorage. Phần mềm native phải dùng SQLite theo schema trong bộ tài liệu chính.
- Endpoint/key là dữ liệu cấu hình thử, chưa xác nhận hợp đồng API thực tế. Không có khẳng định nhà cung cấp nào đã tích hợp xong.
- Thanh tiêu đề và biểu tượng thu nhỏ/phóng to/đóng chỉ minh họa cửa sổ native; đóng trang HTML bằng trình duyệt.

## Dữ liệu và riêng tư

Nếu trình duyệt cho phép, lựa chọn, từ điển và hồ sơ mẫu được lưu trong `localStorage` với khóa `bogotiengviet-prototype-v1`. Nếu không, UI báo dữ liệu chỉ được giữ trong phiên hiện tại. Khi mở tệp ở trình duyệt khác hoặc đổi đường dẫn, vùng dữ liệu có thể khác.

Không lưu nội dung gõ thử, nhật ký sau Space hoặc API key. Cấu hình giọng nói được giữ trong bộ nhớ phiên. Không có `fetch`, XHR, WebSocket, gọi API hoặc tài nguyên bên ngoài. Nút “Khôi phục dữ liệu mẫu” chỉ tác động dữ liệu của bản mô phỏng này và có bước xác nhận.

Nhập từ điển chấp nhận JSON dạng:

```json
{
  "format": "bogotiengviet.macros",
  "version": 1,
  "entries": [
    {
      "alias": "tphcm",
      "expansion": "thành phố hồ chí minh",
      "enabled": true,
      "case_sensitive": false,
      "case_policy": "preserve",
      "triggers": ["space"],
      "scope": "global"
    }
  ]
}
```

Định dạng xuất này đồng bộ với `database/macro-import-example.json` trong bộ bàn giao. `case_policy: preserve` giữ nội dung đã lưu. `case_policy: adapt` áp dụng toàn bộ chữ hoa hoặc viết hoa ký tự đầu nếu từ khóa được nhập theo kiểu tương ứng. Từ khóa không có khoảng trắng, tối đa 64 ký tự; nội dung tối đa 4.096 ký tự. Bản mô phỏng giới hạn 1.000 mục và tệp nhập 2 MB. Khi nhập, mục trùng được cập nhật sau xác nhận; các mục khác được giữ lại.

Prototype chỉ hỗ trợ `scope: global`, `case_sensitive: false` và đúng một trigger `space`. Tệp có phạm vi theo ứng dụng, trigger bổ sung, phân biệt chữ hoa/thường hoặc trường chưa hỗ trợ sẽ **bị từ chối toàn bộ với thông báo**, không được âm thầm bỏ dữ liệu. Phần mềm native phải thực thi phạm vi đầy đủ trong đặc tả.

Để tương thích bản mô phỏng cũ, bộ nhập còn nhận `format: bogotiengviet-macros`, `version: 1`, `items` với `key/value/case/enabled`, hoặc một mảng các mục tương tự. `case: stored` được đổi thành `preserve`; `case: match` thành `adapt`. Bộ xuất luôn dùng định dạng canonical `bogotiengviet.macros` với `entries` như ví dụ ở trên.

## Dành cho Claude Code

1. Dùng HTML để hiểu giao diện, cấu trúc trạng thái và các luồng. Dùng đặc tả chính và golden tests làm chuẩn hành vi engine.
2. Giữ thuật ngữ tiếng Việt, thứ tự sáu tab và các hành động tương ứng khi triển khai native.
3. Tách UI khỏi engine, SQLite repository, profile resolver và TTS queue.
4. Mỗi điều khiển cùng một ý nghĩa phải đọc/ghi cùng một state property; không tạo các checkbox độc lập chỉ trông giống nhau.
5. Không đưa JavaScript/browser runtime vào ứng dụng production. Direct2D vẽ giao diện; control nhập văn bản, accessibility, keyboard navigation và TSF phải được triển khai bằng thành phần Windows phù hợp.

## Kiểm tra đã thực hiện

Chạy `node qa-prototype.cjs` để tái hiện các nhóm kiểm tra bằng mô hình DOM tối thiểu; số lượng và kết quả nằm trong `qa-results.json`. Bao gồm khởi tạo sáu tab, công thức gợi ý, các chuỗi gõ mẫu, Backspace/undo, đồng bộ checkbox, CRUD từ điển, hồ sơ, sự kiện TTS sau macro, không lưu key và không chặn composition của IME khác. Bộ kiểm tra còn đọc tệp mẫu thật `database/macro-import-example.json`, xác minh nhập/xuất canonical giữ nguyên dữ liệu và từ chối các ngữ nghĩa chưa được prototype hỗ trợ. Vì vậy khi chạy QA cần giữ cấu trúc thư mục bộ bàn giao.

Đây không phải kiểm thử render bằng trình duyệt. Môi trường tạo tài liệu không có binary Chromium hoạt động, nên bố cục CSS, thao tác nhập/xuất tệp và hành vi riêng của Edge/Chrome/Firefox cần kiểm tra trực quan trên máy phát triển. Không có kiểm thử Windows-native hoặc bộ cài nào được thực hiện bởi prototype này.
